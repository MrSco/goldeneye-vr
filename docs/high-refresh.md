# High refresh: real frames above 60 Hz

Status: design agreed on the evidence (2026-12-01), branch `t3/high-refresh`,
stacked on the 0.5.34 batch. Target release 0.5.35.

## The problem

GoldenEye's world steps in whole 1/60 s ticks. Since #274 a faster screen has
drawn the frames between ticks again with only the local camera turned
(`g_gevrFlatLook`, `flatRedrawFrame` in `port/flat/flat_headset.c`), and the
local player's walk presented on a one-tick-delayed timeline
(`port/src/gevr_locomotion.c`). Everything else (guards, doors, other players,
thrown things, the second to fourth split-screen views) still moves at 60, and
split screen gets no frames between ticks at all. The owner called that hacky;
the goal is that everything that moves moves on every refresh, on every screen
and mode: flat PC and mobile at 90 to 240 Hz, every split-screen view, co-op,
spectators and VR at 72/90/120 Hz.

## Two ways, and the evidence

**A. A real variable timestep (Perfect Dark's way).** PD counts time in 1/240 s
(`g_Vars.lvupdate240`) where GoldenEye counts 1/60 s (`g_ClockTimer`,
`speedgraphframes`). Dab's Mod's "Uncap Tickrate" (Game.TickRateDivisor 0)
simulates every displayed frame by letting `lvupdate240` take 1-3 per frame.
What we found in `other_projects/dabs-mod`:

- PD was built on the 1/240 unit, and the PC port still needed about 950
  references in 62 files plus gates to keep 60 Hz-only logic on whole 60ths:
  AI lists (`chraction.c:15916`), the background prop round robin
  (`prop.c:2231`), guard bursts, autoguns, explosions, weather, the gun's
  frame counts, outro timers. Its patch notes list the bugs that took: outros
  stuck on black, autoguns firing four times as fast, off-screen AI too often,
  arm twitch at 73 fps. Known ones remain (the robot's burst plays in a
  quarter of the time at 240 fps).
- **Netplay does not use it.** Inside a stage Dab's Mod runs a fixed integer
  60 Hz tick (`pdmain.c:658`, `mainNetFrame`, `timing.c:96-184`) and draws the
  frames between as present-only passes, with remote players interpolated
  between snapshots by an alpha (`netpuppets.c`, `frametimeNetAlpha()`).
- Uncapped runs are not repeatable (`--fixed-fps` exists for that).

For GoldenEye this would mean converting ~220 `g_ClockTimer` /
`g_GlobalTimerDelta` uses in 26 game files and all our own per-tick code
(co-op sync, bots, body slots, force pull, throwing, ghosts, the speedrun
timer), every ROM-data timer counted in 60ths, and then still falling back to
a fixed tick online, which is where our co-op lives. Every per-tick random roll
and integer timer would change behaviour at a new rate, across 20 missions and
the ROM hack campaigns.

**B. Interpolation (upstream GEVR's RT64 way, and the GoldenEye PC port's).**
The game keeps its 60 Hz tick; the renderer shows each refresh between the last
two game frames.

- Upstream GEVR (`no6969el/GEVR`, `docs/04-interpolation.md`) tags matrices
  with stable ids: rooms by room id, props by PropRecord with the pass folded
  in, bullet impacts in their own id band; untagged world geometry is drawn as
  is; HUD and short-lived effects step. Its hard-won rules: content matching
  pairs unrelated objects (ghosts, swimming), a tag leaks onto everything drawn
  after it unless closed, and each kind of thing needs its own id space.
- The GoldenEye PC port (`jkdansereau/goldeneye-pc-port`, MIT; D578, D583,
  D1216, D1217, from f1zz1ec0ke's PR #137) re-runs each game display list
  per refresh with every `G_MTX` blended against the previous frame's,
  matched by the geometry it transforms. Matching by content drew stall doors
  and sinks between two instances, so its shipped version blends only the
  camera and the gun: guards and doors still step at 60. The lesson is the
  same as upstream's: identity has to come from the game.
- Cost: up to one tick (16.7 ms) of extra latency on what is blended. We
  already pay exactly that for the local walk (the locomotion timeline), and
  mouse and head look stay latest-input.

**Decision: B, with explicit identity tags from the game.** It leaves game
logic, co-op, ghosts, the speedrun timer and determinism alone by
construction; it works the same for every view and platform because it lives
in the one renderer they share; and the engine's own author (Dab's Mod) uses
the same idea for its online play. A is not ruled out for ever, but it is a
rewrite of the game's timing with a long bug tail and still needs B online.

## Design

### Timeline

One timeline for everything presented: the locomotion history's delayed
target (`now - delay`, delay = one tick rounded up to the display period,
`gevrLocomotionDelay`). The camera position already uses it. Objects use the
same target and the same clock (`gevrInterpAlign` hands the flat camera's
history anchor over each frame). The camera's rotation stays the latest input
(mouse peek, pad rate, head pose), as today.

The delay is longer than a tick wherever the period does not divide it: three
refreshes, 20.8 ms, at 144 Hz. The tick's own frame then shows a moment before
the frame before last, so the last **three** game frames are kept (N-2, N-1,
N), as the camera's history keeps eight. A slot is placed between N-1 and N, or
between N-2 and N-1 through its previous match, and held at the oldest it was
seen at, never extrapolated. The timeline position each frame shows is logged
from -1 (N-2) through 0 (N-1) to 1 (N).

The clock maps a game frame's retrace sequence to a time from an anchor. A
tick runs at most the pump's 2 ms slack early, so a frame arriving earlier than
that shows the anchor was seeded by a late frame (the first after a teleport
or a load): the anchor and what it has timed move back to it
(`gevrLocomotionSnapshot`, and the same rule for the interpolator's own clock).
Found by the capture test: seeded late after a warp, every frame showed the
world up to a tick further back, the objects held at N-2 and then jumped.

### Identity tags (game side)

`G_NOOP` tags with prefix `0x5668` (`port/include/gevr_interp.h`):

- `GEVR_INTERP_PROP(index, withalpha)` before a prop's draw in
  `chrpropRender` (`src/game/chrprop.c`), the one dispatch every prop type
  passes through (guards, objects, doors, weapons, explosions, smoke), and
  `GEVR_INTERP_NONE` after it. The pass is in the id (a prop draws in the
  opaque and the alpha pass).
- `GEVR_INTERP_VIEW(n)` at the start of each player's view (split screen,
  spectators), so each draw knows whose camera it was seen from.
- `GEVR_INTERP_TAG_MODEL(id)` before each model of a prop's joint list
  (`objecthandler.c`): an id from the model instance, so a model's joints pair
  with its own whatever order the sorted list draws the models in, and
  whichever model a frame leaves out (a muzzle flash). Keyed by a count
  instead, every model after a missing one took another's number, and its
  joints jumped a tick and a third ahead on that tick (88% of slots paired on
  those ticks; 99.7% or more with ids).
- Effects that are no prop, each part with a tag of its own past the props'
  1600 indices: explosion flares, smoke puffs, flying debris flecks, bullet
  sparks (`explosion.c`, `glass2.c`), glass shards and ragdoll bodies.
- Untagged draws are world-still: they move only with the camera. That is
  exactly right for rooms, bullet holes, scorch and splats.
- `GEVR_INTERP_TAG_FRESH` straight after a prop's or an effect's tag: this
  index was handed to a new thing since it was last drawn in this view and
  pass (a recycled flare, spark, fleck, shard, prop slot or ragdoll body), so
  its slots are kept but not paired with the previous frame. Each pool keeps a
  mask of the (view, pass) pairs that have drawn its slot since it was filled
  (`gevrInterpFirstShow`, the view from `g_gevrInterpDrawView`) and clears it
  when it fills the slot. Without it a recycled slot whose old and new places
  were within the plausibility limits streaked from one to the other.
- Prop index 0 is a prop like any other (the tag keeps the `0x4000` bit, so
  index 0 is not "no prop").
- A matrix is keyed as a joint (its place in segment 3) only once the open tag
  has set a model's matrices: an effect's matrix from the frame's pool can lie
  in the window past a stale segment 3, and was keyed by where the pool put
  it, so it never paired.

### Slots (fast3d, `port/fast3d/gfx_pc.cpp`)

While a prop tag is open, every modelview `G_MTX` opens a slot keyed by
(prop, pass, joint). The joint is the matrix's index in the model's segment 3
block (`mdl->render_pos`), so a node hidden this frame cannot shift the keys
of the others; matrices outside that block take their order within the tag.
A pop restores the slot with the matrix. Each loaded vertex carries its slot,
so a triangle across two joints (GoldenEye skins characters with matrices per
joint) gets each corner's own joint. A GPU mesh draw carries the slot that was
current.

A frame has 4096 slots (`GEVR_INTERP_SLOTS`). A prop is opened only while 256
are left (`GEVR_INTERP_PROP_RESERVE`, more than the joints of any one model),
so a prop is interpolated whole or drawn as it is whole, never torn at the
cap. The game log says how many slots a frame peaked at (`interp: up to N
slots a frame`, at each 512 passed) and how many props were refused (at powers
of two). Measured 2026-12-02 on the PC: one view on Dam with six guards spawned
in front and two grenade blasts peaked at 551; four local views on Dam (the
co-op play test's `padjoin`, pads joining to four players) stayed under 512.
Four views each as busy as that blast would need about 2200.

Each slot stores its model-to-eye transform for this frame, E = C * MP (MP the
model-to-clip matrix, C the eye-from-clip map the replay already uses:
x / P00, y / P11, -w). With the view's camera-to-world transform (from the
game, per view, per tick) that gives the slot's world placement W.

### Blend (replay, `port/fast3d/gfx_opengl.cpp`)

For each slot with a match in the previous frame, the placement at the target
is the matched W blended (translation lerp; each basis axis lerped and
rescaled to its lerped length, the PC port's fix for the cos(theta/2) shrink).
A pair that cannot be one object one tick apart (a respawn, a teleport, a prop
index reused by a new prop: over about 35 degrees of turn, a change of size,
or 8 m a tick) is drawn as it is.

- The tick's own frame is drawn live, as today, with each slot's correction
  (blended W, in this frame's eye space) x W^-1 folded into fast3d's
  model-to-clip matrix (`gevr_interp_fix_mp`), so the vertices it keeps are
  already where the tick frame showed them.
- Each refresh after it replays the kept frame; a slot's correction is then
  W(target now) x W(target of the tick frame)^-1.

- Ring draws with any moving slot: their vertices are kept on the CPU at the
  record (with their slots) and each refresh writes corrected copies into
  fresh space in the same ring segment (fenced with it), then draws those.
  The rewrite runs once per refresh (keyed by `gevrInterpRedrawSerial` and the
  recording; both eyes of a stereo replay share it), not at all when nothing
  moved (`gevrInterpRedrawMoving`), and all or nothing: if the segment cannot
  hold every moved draw's copy, the refresh draws the kept frame as it is and
  the log says so, rather than moving some props and not others.
- GPU mesh draws: the draw's model-to-clip matrix is corrected (one matrix).
- GPU skinned meshes (Bean's bodies): the body is a slot like any other, and
  its pose, 64 bones relative to it, is kept with the slot
  (`gevrInterpSkin`) and blended bone by bone on the same timeline, for the
  tick's frame (the palette it draws with) and each refresh (the kept draw's
  palette replaced). Several skins at one slot are told apart by order; the
  same rows again are another run of the same skin. A body the CPU poses (a
  fading one) still steps its pose at 60.
- The camera's own move (turn, delayed walk, head pose) stays the per-draw
  `uReprojVP` it is today.

### Views

Each recorded draw has its view (the `GEVR_INTERP_VIEW` tag; one view on a
single screen; fast3d flushes its batch when the view changes). Each view has
its own camera and projection (`gevrInterpCamera` takes the whole
`g_viProjectionMatrixF`), so split screen and spectators interpolate like the
single view.

Two ways to move the camera between ticks:

- **The mouse's view** (one view, first person, `g_gevrFlatLook.ok`): as #274
  did, the look since the tick (mouse peek, stick rate, the 7 degree clamp)
  and the delayed walk. No added latency on the mouse.
- **A views frame** (everything else: split screen, a spectator, third
  person, a cutscene): each view's camera is blended on the delayed timeline
  like a prop (`gevrInterpViewDelta`, prev2/prev/cur, never extrapolated), and
  its draws are reprojected with that view's move and its own projection
  (`gfx_flat_view_moves`; the tick's frame and every refresh, the portal
  scissors and the smoke batches too). A camera that jumps (a spectator
  switching whom it follows, a respawn: past 35 degrees or 8 m a tick) or a
  cut is shown where the game put it. A cut is kept until a frame consumes
  it, so a tick drawn without a frame cannot lose it. The frame pump asks for
  frames between ticks whenever a view's camera moved on (`flatRedrawable`).
  The flat clock is aligned to the walk history only when its newest pose is
  this tick's (`gevrInterpAlignFresh`): split screen and spectators do not
  feed the walk history, and aligning to its frozen anchor held their views a
  tick behind.

The screen pass of VR (the virtual screen's menus and HUD) begins the
interpolator with no view like any other pass, so it never pairs against the
eye pass's frame.

In VR the head's own history (`vr_openxr.cpp`, counted in game frames) is the
timeline: the interpolator is aligned to its newest pose's time
(`gevrInterpAlignLatest`) on the XR frame's display clock, the stereo eye pass
begins it (`gevr_vr_interp_begin`, when the display is faster than 60), and
each XR frame between ticks prepares the refresh at its predicted display
time before the replay.

### Effects

Explosion flares, smoke puffs and bullet sparks are camera-facing quads the
game builds around each part's place every tick, under the room's matrix, so
nothing but their corners said where they were. `gevrEffectQuadBegin`
(`explosion.c`) draws each under a matrix of its own instead: the room's,
moved to the quad's centre and scaled to its size, the corners rewritten as
offsets at a fixed radius (within 1/8192 of the size). Tagged with the part
(`GEVR_INTERP_FLARE_BASE`, `_PUFF_`, `_SPARK_`), each moves and grows on every
refresh. Flying debris flecks already had a matrix each and are tagged by
index (`_FLECK_`); so are ragdoll bodies (`gevr_ragdoll.c`, joint by joint,
cut caps included) and the shards of broken glass (`glass.c`). The
volumetric explosions (off by default) keep their own batch. With high
refresh off a quad is built as before, under the room's matrix, with no matrix
of its own from the frame's pool.

### What steps at 60 on purpose

HUD and menus (screen-locked), the flat first-person gun (screen-fixed, moved
by the game each tick), an effect's flipbook frame and fade (a flame's new
frame is a new picture, not a place), and new flames, which appear whole on
their tick. Gun animation and the aim sight can be added later the way the PC
port did (D1216, D1217). The N64 dither noise also changes only with a game
frame (it is seeded per game frame); the capture test leaves it out by
measuring only what the frames between ticks move.

### Web, iPhone, Apple TV: the staged ring

A frame between ticks replays the game frame's kept draws, which needs their
vertices kept. Without `GL_EXT_buffer_storage` / `ARB_buffer_storage` (WebGL2,
ANGLE on Metal) there was no mapped ring and nothing was kept, so these drew
nothing between ticks. The staged ring written for the Vision Pro (three
segments in memory) now serves every GL without a mapped ring, but only while
a flat frame wants frames between ticks (`gfx_opengl_staged_ring_want`): with
high refresh off or a 60 Hz screen these GLs draw with `glBufferData` per draw
as before and the ring is freed. The Vision Pro keeps it always. Each
segment's buffer grows by half again when it must and a replay uploads only
what was written since the last upload (`glBufferSubData`), so neither the
refreshes nor the second eye send the segment again. `GEVR_GL_STAGED=1`
forces it on a PC for tests.

## Retiring #274

`flatRedrawFrame` and `g_gevrFlatLook` become the generic present: the replay
with alpha and the look delta. The look delta code (mouse peek, pad rate,
7 degree clamp to what the game drew past the edges) is kept: it is what keeps
mouse look at zero added latency.

### What the frame draws past the edges (#401)

A look refresh can show only what the game frame drew. Everything drawn for
the screen reaches an eighth of the view past each edge while these frames
are wanted: the portal test (`bg.c`), fast3d's clip margin (0.3, more), and
the sky, which the game builds in screen space to the screen's edges exactly.
`skyRender` (`sky.c`) widens the player's screen fields by
`GEVR_SKY_OVERSCAN` for the sky pass (same centre, same pixels a degree) and
turns pixels into clip space against the real screen (`SKY_REAL_*`); the box
below the horizon is drawn as the stereo one is (`skyPortRenderFill`), so it
turns too. Without it every turn showed black wedges past the sky's edges.

The 7 degree clamp alone let corners past that reach: a yaw while looking up
or down also turns the picture about its middle, and on a wide view 7 degrees
of yaw carries the edge more than an eighth. `flatTurnShare`
(`flat_headset.c`) cuts the turn until every corner of the turned view lands
within `FLAT_REDRAW_REACH` (1.2 half views) of the frame's; the next game
frame takes the camera the rest. `port/tests/test_flat_redraw_reach.py`
checks the clamp over pitches and views, and that each margin covers the
reach.

## Tests

- `port/tests/interp_native.c` (+ `test_interp.py`): tag encoding (and its
  neighbours' prefixes), the blend (no shrink, 0 and 1 exact), plausibility,
  a guard walking seen from an origin camera and from a turned, scaled, wide
  one (tick frame and refreshes land where the timeline says), still things
  and cuts and gaps and reused indices and stalls, joints keyed by their place
  in segment 3 (a hidden joint shifts nothing), barrel-pass views kept out,
  two split-screen views with their own cameras and projections, the anchor
  handed over, and the three-frame reach at 144 Hz; a debris fleck whose
  pool matrix looks like a different joint each frame still pairs; a guard's
  models drawn in another order with one left out pair by their ids; the
  effect tag ranges sit between the props and the shards.
- `port/tests/locomotion_native.cpp`: a clock seeded by a late frame moves
  back past the slack, and stays within it.
- `interp_native.c` also: each view's camera blended (a view walking and
  turning, another turning the other way, at the tick and a refresh), a
  spectator's jump and a cut not blended, the views a frame pairs, the
  headset's alignment by its newest pose, and skins (two at one slot, another
  run of one, each bone at the tick and a refresh).
- `interp_native.c`, from the PR #394 review (each fails without its fix):
  prop 0's opaque pass pairs (`test_prop_zero`); a FRESH slot is kept but not
  paired, its next frame pairs, per view and pass (`test_fresh`); a prop past
  the reserve is refused whole and counted, the peak is kept
  (`test_slot_cap`); a cut sent on a tick with no frame survives to the next;
  a stale walk anchor is not aligned to.
- `test_interp_passes.py`: every display-list run in `gfx_pc.cpp` begins the
  interpolator first (the VR screen pass did not).
- `test_staged_ring.py`: against a counting GL, a replay uploads its segment
  once a game frame and then only what each refresh appends, the buffer grows
  within the segment, and the ring exists (and holds memory) only while
  wanted; the Vision Pro keeps it always and only it allocates at init.
- `test_interp_rewrite.py`: the production rewrite against stand-ins: a
  second eye at the same refresh writes nothing again, a new refresh or a new
  recording writes anew, a refresh where nothing moved writes nothing, and a
  segment that holds one of two moved draws moves neither (and logs).
- `test_effect_quads.py`: with high refresh off an effect quad takes no
  matrix and draws under the room's as before; interpolating it is tagged,
  FRESH when asked, its corners at a fixed radius.
- `test_interp_fresh_pools.py` (the class guard): every object tag the game
  sends (props, effects, shards, bodies, any kind added later) is followed by
  a FRESH send gated on a shown mask, each mask is cleared where its pool
  fills a slot, and an effect quad passing 0 says why (flares and smoke are
  never drawn on the tick their slot is filled). On the code before the fix
  it names all nine sites.
- `test_bean_joint_draw.py` and `test_locomotion.py` know the interpolator's
  tags and clock (they were broken by it).
- Hidden PC frame capture (`tools/gevr_interp_capture.py`): Dam at 144 Hz,
  armed guards spawned in front of Bond, shot at (one reacts, the others
  stand), then thrown by the kill hook (their guns fly). Every frame shown is
  kept by the input script's `burst` (in memory, written after) with its kind,
  timeline position and the timeline time it shows. A control copy runs with
  `GEVR_INTERP_OFF`. While something moves: every frame between ticks changes
  (the control repeats every one exactly: the test sees the difference), no
  step is out of proportion to the time it shows passing, and the timeline
  climbs between ticks. A hidden window's swap does not wait for the screen,
  so the copies run `VSync=0` with `FrameRate=144` (Auto measured ~70 fps and
  stepped down to 60, drawing nothing between ticks). A snap is judged
  against the steps around it (what moves speeds up and slows down over a
  burst) and against the step before it (motion that stops after speeding
  up). A third burst sets off two grenade blasts (`boom2`): fire, smoke and
  debris move on every refresh (before, 15 of 96 frames stood still); its
  steps are logged, not judged, as new flames appear on ticks. `--split`:
  couch co-op of two on Dam, both players turning, then backing away and
  turning the other way; each half of the screen is checked on its own, and
  the control draws nothing between ticks. A fourth burst (`firing`) holds
  the trigger for a second with the view pitched at the floor: sparks and
  flecks recycle their slots while it is captured. Boom and firing are judged
  on frames between ticks (no step over 4x the median); a repeat counts only
  among frames where something else moved. Check f: each burst's frames keep
  no more draws (the joined list every replay issues, a `draws` column in the
  burst's lines) than the control's, within 5% and 2; with joins between
  tagged draws broken on purpose, `--bean` failed it (212 a frame against the
  control's 191), while the N64 art's tagged draws rarely join at all. Not
  judged in `--split`: its control never replays and keeps one view's draws on
  some frames, both on others (210 or 412; the interpolated copy 414).
  `--bean DIR`: the XBLA art (GPU
  skinned guards). `--staged`: the staged vertex ring the web and ANGLE builds
  draw with. Each run also logs how many slots paired on each tick.
- Co-op play test with two hidden PC copies: both screens' worlds match on
  every present (sync motion, slide never snap).
- Quest: by hand on the headset (lock files), then purge media and sleep it.
  The game's log says `interp: VR frames between ticks on (display period
  11.11 ms)` at 90 Hz, and every 30 s how many slots a frame keeps and how many
  paired; these lines are in logcat (tag `GoldenEye`), though `files/gevr.log`
  cannot be pulled. 2026-12-02 (Quest 3, plugged in, `DisplayHz=120`, Dam):
  it turns on (8.33 ms) and pairs 99.9-100% of 94-129 slots a frame. Its cost,
  each pair the same build with VR interpolation on and forced off (a local
  patch), the same scene, VrApi's FPS and App (GPU) over ~30 s:

  | Scene | on | off | 0.5.33 |
  |---|---|---|---|
  | Diorama (`MixedReality=2`), level start | 120.4 fps, 6.22 ms | 120.5, 6.26 | 120, 6.3 |
  | Diorama, Bond warped beside a guard | 97.3 fps, 7.57 ms | 96.8, 7.56 | 95.9, 7.64 |
  | MR off, six armed guards, ten grenade blasts | 72.5 fps, 12.42 ms | 68.8, 12.55 | |

  None. A first round had compared an interpolated run that warped beside a
  guard with unwarped runs and read the scene's cost as interpolation's; that
  view drops below 120 in 0.5.33 too. With `ShowStats=1` the renderer logs
  each replay's draws and binds (`eye-replay`) and how many joins only the
  slots refused (`eye-merge`): on and off issue the same, 283 vs 284 draws a
  replay in the Diorama (115 vs 116 program binds, 342 vs 344 texture binds),
  171 vs 173 in the blasts, and the slots refused no join. (The stats readout
  itself costs about 1 ms of GPU: time with it off.)

## Status

- [x] Study (Dab's Mod, upstream GEVR, GoldenEye PC port) and decision
- [x] Slice 1: tags, slots, CPU vertex blend, flat single view, tests
  (2026-12-01: unit tests, locomotion tests, and the 144 Hz capture pass on
  the PC build; Quest build checked; the headset round is next)
- [x] Slice 2: views (split screen, spectators, third person, cutscenes): each
  view's camera blended on the timeline (2026-12-01: unit test, and the
  `--split` capture passes at 144 Hz on the PC build)
- [ ] Slice 3: VR (Quest, PC VR, visionOS) wired (the eye pass begins the
  interpolator on the XR clock, refreshes prepare at their display time);
  2026-12-02 headset rounds: it draws between ticks, pairs 99.9%, and costs
  no GPU time or draws against the same build with it off (see Tests). Web
  and mobile share the flat code; the staged ring
  now serves the web, iPhone and Apple TV (the `--staged` capture passes on
  the PC; not yet run in a browser or on the devices)
- [x] Slice 4: GPU skinned meshes (Bean) blend their bones (unit test, and
  the `--bean` capture passes at 144 Hz)
- [x] Ragdoll bodies and glass shards tagged; the two-copy co-op play test
  (tools/gevr_coop_playtest.py) passes 11/11 with redraws on
- [x] Effects (flares, smoke, debris, sparks) move between ticks; models
  pair by id (2026-12-01: unit tests; single, `--split`, `--bean` and
  `--staged` captures pass at 144 Hz)
- [ ] Retire the #274 names
