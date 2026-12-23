# Mixed reality: the Window scrapped, the Diorama kept (0.5.34)

## The Window: scrapped (2026-12-01)

The mixed reality Window (a portal in your room onto the level) was built and reworked
three times on 2026-11-30, all in the 0.5.34 batch, and then scrapped. Owner, after
each round on a Quest 3:

1. **The first version** put a third-person view inside a frame: "a picture in a frame",
   with no depth.
2. **The rework** (3fa1116e, a24e2acf) made it first person, with guards and effects
   coming up to a metre out of it, cutscenes in 3D through it, every flat screen on it,
   and a shader portal in place of the stencil mask. Owner: "the regular stereo VR mode,
   but with a permanent vignette".
3. **The fixed portal** (8e776b8f) anchored it as Mario 64 MR's is: the game's camera
   stood in front of the window and the head only gave parallax. In first person: "the
   head movement is horrible", nauseating. Third person: not liked either.

Decision: scrap the Window altogether and focus on the Diorama. Removed on 2026-12-01:
- the mode;
- its renderer paths: the stencil portal, the shader portal and the background-fill skip;
- the screens on the Window;
- the cutscene and portal cameras;
- its settings (MrWindowDist, MrWindowWidth, MrWindowHeight, MrWindowThirdPerson);
- its tests.

A saved Window (MixedReality=1) loads as Stereo VR. `GEVR_MR_WINDOW` stays in the enum
only so a saved 2 still means the Diorama.

Kept from that work, because it helps every mode:
- **Head-facing billboards** in stereo (explosion.c `gevrBillboardFacing`, gunfire.c
  `gevrMuzzleStarFaceEye`).
- **The Curve setting** for the virtual screen and its cutscenes.
- **The MR gates** (`vr_mr_wants_third_person`): now the Diorama alone.

Lessons, for any future portal idea:
- **Head-anchored or play-space-anchored:** it plays as Stereo VR, and the frame is only
  a vignette.
- **Window-anchored game camera with head parallax:** nauseating in first person. It
  suits a game whose camera is already outside the hero (Mario's Lakitu), not an FPS.

## The Diorama in your room (0.5.34)

Owner, 2026-11-30 and 2026-12-01: Mario 64 MR's room features, for the Diorama, first
planned for the next release and then taken into this batch.

### Space Setup was never read on a Quest (fixed)

Plucked figures, dropped items and debris were meant to stand on Space Setup's furniture
from the start (vr_openxr.cpp's scene pass), but on a Quest 3 they never did:
1. **The extensions were hidden.** Horizon OS lists `XR_FB_spatial_entity`, `_query`,
   `_container` and `XR_FB_scene` only to an app that declares
   `com.oculus.permission.USE_ANCHOR_API`; USE_SCENE alone isn't enough. The manifest
   now declares it.
2. **The room query failed** with XR_ERROR_VALIDATION_FAILURE: the runtime wants to be
   told where the room is kept. Each query now chains `XrSpaceStorageLocationFilterInfoFB`
   (local), as Meta's XrSceneModel sample does, with `XR_FB_spatial_entity_storage`.
3. **The room was read too early**, at the first entity that located (1 of 114). The
   pass now waits until all of them locate, up to 2 s.
4. **Several rooms.** Space Setup can hold two rooms a floor apart (the owner's: one
   3.4 m below). The last floor read won, so figures could fall to the room downstairs.
   The floor is now the one nearest the play space's own (y = 0).

On the owner's Quest 3: 114 entities, 43 platforms (their desk is a DESK top at 0.79 m,
1.65 x 0.85 m), 58 walls. The log lists the furniture once (`scene:   DESK top ...`).

### The room's shape: the scanned mesh

Space Setup's boxes make a couch a flat-topped box, and anything unlabelled is not there.
Mario 64 MR walks on the room's scanned triangle mesh (unity_room.inc.h
`sm64unity_room_mesh`). Ours:
- **The mesh.** The room's `GLOBAL_MESH` entity, read with `XR_META_spatial_entity_mesh`
  (vr_openxr.cpp `vr_scene_load_mesh`; its component is switched on if it isn't), into
  play space, then `vr_mr_scene_set_mesh`.
- **Use.** Up to 60,000 triangles in a grid of 25 cm cells (vr_mr.cpp). With a mesh:
  - `vr_mr_scene_support_y`: the highest gently sloped triangle (under ~56 degrees) under
    the feet (the middle and four points 2 cm round it), within the step-up;
  - `vr_mr_scene_resolve_walls`: pushes a figure out of steep triangles between its knees
    and its head; anything lower is a step;
  - `vr_mr_scene_export_mesh`: the ragdolls' room is the mesh within 3 m (up to 8,192
    triangles, gevr_ragdoll.c).

  Every user of those calls gets it: plucked figures, chr.c drops, explosion.c debris.
  With no mesh, the boxes and planes answer as before.
- **On the owner's Quest 3 there is no `GLOBAL_MESH`** in Space Setup's room (its labels:
  WALL_FACE, DOOR_FRAME, WINDOW_FRAME, FLOOR, DESK, COUCH, OTHER), so it plays on the
  boxes. Re-running Space Setup with a scan should add the mesh; untested on a headset.
  `XR_META_spatial_entity_room_mesh`, also offered, is only the room's shell (walls,
  floor, ceiling), not the furniture.
- **Tests** (mixed_reality_native.cpp `test_room_mesh`): a fixture room with a sloped
  cushion and a table with a lamp. A figure stands on the slope and walks up it, steps
  onto the lamp's 3 cm base, is stopped by its stem and by the table's side, is not
  pushed off the table top by its own sides; the ragdolls get the mesh; two rooms a
  floor apart keep our floor; with no mesh the boxes answer.

### The Diorama sits on a table

Mario's level, brought down near a table, shows a glowing circle on the surface below and
settles there when let go. Ours:
- **First placement**: along your view, the first stretch of one flat top (25 cm over the
  floor at least, 30 cm under your eyes at least, flat 8 cm round the point, so not a lamp
  or a bottle); the usual distance if the top reaches it. Else 65 cm below your eyes as
  before. The room's scene arrives a moment after the Diorama appears, so an untouched
  Diorama moves onto the table it finds then.
- **Moving it** (both grips): when a table top is within 30 cm under (or over) it, a
  glowing ring shows on the top. Let go and it settles there; elsewhere it stays where
  you left it.
- **The base ring.** On a table a ring under Bond (half the Diorama's size, 15 to 45 cm)
  shows only as the off hand comes within 20 cm of it (owner: a ring always round it was
  clutter). Grip it, with nothing to pluck under the hand, and it slides along the table
  top; two grips turn and scale it as before.
- **Turning it with the stick** (right grip held): about Bond where he has his usual place on the
  table, a little behind its middle; he stays there. Where a stage's edge has him elsewhere
  (zoomed far out), about the table's own middle, a turntable, so the map stays on it
  (`vr_mr_diorama_orbit`). The framing that keeps the empty void off the table
  (`vr_mr_diorama_set_focus`) differs at every angle, and followed as it turned it threw him up to
  2.4 m across the table; his place now moves to it only as he walks or the table is resized.
  Test: `test_table_turn` in `test_mixed_reality`, on Dam's bounds.
- **Tests** (`test_table_snap`): no table, 65 cm below the eyes; the scene arrives and the
  untouched Diorama moves onto the table, straight ahead, past a floor lamp too small to
  hold it; let go over the floor it stays in the air, let go 12 cm over the table it
  settles; a grip on the ring slides it 20 cm along the top and plucks nobody.
- **A plucked figure keeps moving in the hand** (owner, 2026-12-10: "make sure all
  characters you pluck stay animated"). In the hand it neither thinks nor walks, but its
  animation plays on, Bond firing or a guard mid-stride: `chr.c` gevrHeldAnim,
  `test_pluck_animates`. A spectator's plucked player already was a live copy.

### Pinched by the collar

Owner, 2026-12-21, after the same demo's pluck, then: "it should dangle like you're picking
them up by the collar, the character's collar". A figure is held by his collar between the
drawn hand's thumb and index and hangs there (`vr_mr.cpp` mr_pinch_pose): solo's plucked
figures, an online pluck's copy and a spectator's held player alike.
- The pinch is where the drawn hand's thumb meets its index: 60% of the way from the palm,
  on the grip, to the fingertips along the pointer, measured once from the hand's mesh
  (`bondview2.c` gevrMrRenderWatchArm, `vr_mr_set_pinch_reach`; 4 cm until then).
- The collar is 82% of his height up, his head above the fingers. His height is his own:
  `chr.c` measures each copy's posed model as it draws him (the top of his parts' hit boxes
  over his feet, against Bond's 180 units; `vr_mr_copy_set_tall`), so Jaws hangs lower from
  his collar and Oddjob higher (owner: "Jaws versus Oddjob versus Bond"). Solo's figures and a
  spectator's player take Bond's.
- He hangs as the game's own ragdoll (`gevr_ragdoll.c` on pdphysics/Jolt, the one dead guards
  use): his collar held at the pinch (`gevrRagdollFigureHold`), his limbs loose under it, so a
  moving hand swings him and a still one lets him hang straight down. With no figures' house
  to drop into, he hangs from the hand as he stands.
- Every grab pinches him the same way, hanging straight down facing you, however he stood,
  lay or hung before (owner: "the user will just naturally turn their hand to hold them").
  His heading then follows the hand's turn about the vertical ("they should follow my wrist
  twist"): a wrist turned about the line he hangs on turns him.
- One hand points at a time (owner: "like how we only have one laser pointer in the
  menus"): the one whose grip was squeezed last, or the one moving while the other is still
  and neither grip is held. Squeezing the other grip makes it the pointing hand at once.
- Online, a copy let go over the other hand's open, level palm stands on it and rides it;
  that hand closing on him pinches him up again, and the other hand can point at him there and
  pluck him off it. Solo's figures land on a palm as below.
- **Tests** (`test_mixed_reality`): his feet hang 82% of his height below the pinch, a taller
  figure's lower; a rolled or turned-over hand leaves him hanging, a hand turned about the vertical
  turns him; he swings on a sweep and comes back in line; one hand points; the copy stands on either palm, rides it, is
  pinched up again and falls off when the palm tilts.

### The toy: the game's ragdoll

Owner, 2026-12-21: "they shouldn't just immediately disappear after you let them go... You
should be able to throw them around... They're a ragdoll toy that I just plucked out", then,
on a first hand-made version: "Why are you duplicating shit? We need to be reusing all these
systems". So a figure off the table is the game's own ragdoll, no lookalike physics:
- **One slot system** (`vr_mr.cpp` `s_copyEntity`, `VR_MR_COPY_SLOTS`): slots 0 and 1 are the
  hands, 2 to 5 the toys. Solo, online (a copy; the figure stays in the game) and a
  spectator's held player share it, and `chr.c` draws and names every slot
  (`gevrMrFigurePanels`, `gevrMrDrawFigure`). A fifth toy takes the place of the one let go
  longest ago (each let-go stamps a sequence). A held figure no body could be made for is drawn
  hanging from the hand, never an empty hand.
- **Lying still he gets up** (owner, 2026-12-22: "unless they're dead, they will eventually get back
  up and they should use their regular animation, their getup animation"; before that he faded):
  1.5 s of the game's time after a toy comes to rest (`vr_mr_toy_rested`) he gets up with the game's
  own `ANIM_standing_up`, flat on his back, over on to his knees and up (`gevr_ragdoll_rise.c`: the
  body's own copy of his model plays it, his joints easing from the ragdoll's last pose; from his
  front it starts with his hands under him). One way for Bond, guards and copies, solo, online and
  spectating. Then, by where he lay (`vr_mr_fig_rise`): in the room he is on his own AI there, on an
  open palm he stands on it, on the table's level he goes back (solo into the level where he was).
  Still means within 5 cm of where he lay, in the room or on the table's map, so a body that wakes
  and settles again, or rides the map as Bond walks, still counts. A hand can take him any time. The
  dead stay down and go as the game's dead do.
- **One pluck** (`vr_mr_pluck_input` from `chr.c` `gevrMrRoomTick`, solo, online and
  spectating; owner, 2026-12-21: "everything's the same, except for slight variations"): the
  pointing hand, the ring, the grip, a figure on a palm, a toy caught by a closing hand, the palms
  (`mr_hand_figure`, `mr_hands_finish`). Solo plucks the figure out; online and a spectator take a
  copy. A spectator's own, in `gevr_spectator.c` on top of it: the trigger follows the player the
  ring is on (`vr_mr_pluck_pointed`), a player held and pulled to the face is their eyes, and a
  hand on the board is busy (`vr_mr_pluck_hand_busy`) and plucks no one. Both hands' speeds are
  read every frame, so a flick as the grip opens is a throw.
  The other grip while a hand holds a figure takes no table and drops nothing, for a player and a
  spectator alike.
- **The bridge** (`gevr_house_figures.c` `gevrHouseFigureBodies`, every tick, solo, online and
  spectating): one ragdoll body per plucked figure, made in the figures' house at his size
  (`gevrMrFigureBodyMake`), held by the collar, let go with the hand's speed (at most 3 m/s
  in the room's metres), and its pose reported back (`vr_mr_figure_body`). A fresh pluck of the
  same figure replaces his body ("don't make duplicate copies of the same character").
- **Ragdoll while held; standing when set down gently** (owner: "if placed on other hand or
  surface gently, they stand up and play animations like normal. if they get dropped then they
  go ragdoll until they are placed up right nicely"): let go upright (his body's up within 37
  degrees of vertical) and with the hand under 0.6 m/s, he stands: on the other palm he rides it,
  over the table he goes back, on a surface within 4 cm he stands there (a room actor,
  walking as the game drives him on the room's floor; on furniture over it, a desk or a shelf, he
  stands where he was put and waits, as on a palm, until he is put on the floor). Otherwise he drops or flies as a ragdoll toy, until
  he gets up or a hand picks him up and sets him down nicely.
- **What he lands on** (owner: "fallback to table, floor and palms only but either way also the
  map itself should provide a surface", then: "All of its surfaces, all of its geometry should
  interact with the rag dolls, just like their level does in normal non diorama mode with ragdols
  on"): the figures' house's floors, walls and furniture (the scanned room, `rdHouseUpdate`), each
  open, level palm (a 10 cm box under the hand, `gevrRagdollFigureBox`), and the level shown on
  the table: the level's own ragdoll collision, the very shapes its dead fall on (stan floors,
  the rooms' walls, ceilings and terrain, and its doors and objects near a figure, as
  `rdMoversUpdate` finds them by his spot on the table), scaled and placed as the table shows it
  in one moving body in the house (`pdphysLevelViewSet`), no copy of a triangle. Solid exactly
  where the table draws the level (`vr_mr_diorama_solid`, shared with the renderer's clip): its
  square, turned with the table, from the cutaway's bottom to its top, the level's rooms cut at
  the Dollhouse roof (each contact checked, `viewValidate`, with the level's own contact rules).
  Followed every tick as the table slides and turns and Bond walks (the shapes kept about the
  spot they were gathered at); a resize puts a new scale round the same shapes; gathered anew only
  as the level's rooms load, waking what lay on it. Doors and objects are found by a figure's
  reach on the table, so a zoomed-out table still finds the crate under his feet. Taking a
  surface away wakes him to fall: a prop's double goes with the prop, its riders woken at once.
- **As a toy, not a giant** (owner, 2026-12-21: "the gravity and physics is way to floaty"): the
  house is six times the room, so the world's gravity there was a sixth of the room's. Each figure
  falls at the room's own (`pdphysRagdollSetToy`, `gevrHousePlaceCm` / 100), and a held one keeps
  up with the hand's own speed instead of trailing it.
- **Plucked clean** (owner: "they stretch and are stuck to the map before the pluck out"): his body
  is made hanging from the hand, his legs down in the table's level. Until he hangs clear of
  everything he is a ghost: nothing touches him. So again when something holds him back from the
  hand, so he is never stretched between the two. Let go still in the level, he is lifted out on
  to it (`pdphysRagdollRelease`).
- **He goes with the map** (owner: "they rest on an invisible level floor above where the level map
  floor is"): Bond walking up a slope sinks the map under a figure lying on it, too slowly to wake
  him, and he was left up to 17 cm over it. Asleep on it he now moves with it, sideways and turned
  too (`pdphysLevelViewSet`, `viewCarryToys`); where his spot is no longer shown he wakes and falls.
- **The level over the room's furniture**: inside the square the table shows, where the level is under a figure,
  the room's own floor, couch or desk standing up through it is not there for him; elsewhere it is.
- **Turning with the wrist**: held, his heading is the hand's turn about the vertical since the
  hold began (`vr_mr_figure_state`), and the ragdoll's chest and pelvis are steered to it
  (`gevrRagdollFigureHold`, at most 12 rad/s), his limbs following.
- **The table stays the level's**: a figure in the figures' house never makes the table show the
  house or frame on it (`bg.c` `gevrDioramaRoomShown`, `bgGetStageBoundsXZ`: a Your House round's
  house only).
- **The figures' house online** (owner: "turn the house on online since its just for the player
  in diorama's view anyway"): in a headset in every mode (co-op, Horde, a spectator, and a PvP
  player, who can come to watch mid-round, out of the round in Search and destroy or YOLT); never
  split screen; online its paths and furniture are in a setup of its own (`gevr_house_setup.c`
  `gevrHouseOwnSetup`), so it changes no other machine's game. House rounds (netRoundHouse) have no figures' house: no plucks there.
- **Ragdolls off** in the options changes nothing here: the figures always use the ragdoll (GE
  has no other physics to fall back to); the option governs dead guards. With it off, the
  physics world waits between plucks while the Diorama is on, rather than being made again each
  time; it goes with the Diorama off or the stage's load.
- **Tests**: `test_mixed_reality` (slots, gentle and rough put-downs, palms, online,
  spectator), `test_ragdolls` (a real Jolt figure held, dropped, on a palm box, on and lifted with
  the table's mesh, falling when each is taken away, another room's mesh ignored),
  `test_figure_surfaces` (the palms' boxes and the table's mesh placed, moved and remade),
  `test_house_figure_furniture` (standing on furniture), `test_house_figures_online` (the house in
  every online headset mode; the table stays the level's), `test_diorama_online_body`,
  `test_spectator` (a spectator's hands step, the other grip), and in `test_ragdolls` the wrist's
  turn, Bond walking, a prop going, and Ragdolls off between plucks.

### Copies: toy matches online

Owner, 2026-12-22: online "it should just work just like solo... you could just fuck around with your
little ragdoll toys and play and shoot and whatever... none of what we're doing in mixed reality has
any effect on his game... when you copy it, just copy his same AI and everything over too", and of
the players: "just as if they were a deathmatch opponent". `src/game/gevr_toys.c`:
- **A pluck online or while spectating makes a character**, as the game clones a guard
  (`AI_TRYCloningChr`): his body, guns, pair and hat. The hand has him; whoever he was made from
  plays on. From there on all of solo's flow is his, by his own entity id (`VR_MR_TOY_ENTITY` + n).
  One of each: plucking the same figure again replaces his copy. Eight out at once, the oldest goes.
- **In the room they fight**: guards against the players' copies; those against the guards, and each
  other when no guard is about. All on the game's own guard AI, the list Horde's guards run, round
  the scanned furniture. A player's copy cannot run the online bots' AI: a bot is a whole player, in
  a seat of the match. He takes five times a guard's wounds. Launchers become the KF7 (their blasts
  would be reported to the others); an unarmed figure stands.
- **They touch nothing of the match**: their slots lie past `g_NumChrSlots`, so the network, Horde,
  alarms and spawns never meet them; each ticks between `gevrToyEnter` and `gevrToyLeave`, where
  "Bond" is a stand-in record holding the one he fights, kills and hits are written to it and
  thrown away, and the setup is the room's own. If a player's copy dies, the player plays on. Their
  guns and hats are records of their own (`gevrToyObject`), never the game's 30 and 10: those are a
  wave's guards' and the party's. The room is no house of the round either: Horde, which asks a house
  for its start and stations, is told there is none (`gevrHouseSetupPadCount`; it crashed there until
  the final review of 0.6.6, `test_horde_figures_house_play`).
- **Sound**: what happens in the figures' room is heard by the player's own head there, solo too
  (`gevrHouseFigureListener`, `gevr_sndpath.c`), not by Bond a level away.
- **Tests**: `test_figure_copies_play` (getting up, a match, solo's rig), `test_figure_copies_online_play`
  (co-op and a deathmatch on two copies of the game: the same guards, no kill, no wound, nothing on the
  other machine), `test_mixed_reality`. On the headset `files/gevr_figure.txt` drops figures:
  `copy 0 -0.9 1.9 1 @;-1 -0.3 2 1 ~0.5 @` (a guard, Bond let go half a metre up; metres right and ahead of
  the head, floor 1).

### Standing on your palm

Mario stands on a flat palm held under him and falls off when it tilts
(unity_room.inc.h `sm64unity_room_hands` and `sm64unity_displace`). Ours:
- Each hand is a palm-sized disc (7.5 cm) 3.5 cm off the controller's grip on the palm
  side: +X on a left hand, -X on a right one (vr_input.cpp's watch raise), by the
  physical hand in left-handed mode.
- It holds figures while it is open and level: not gripped (a fist), not holding a
  figure, and tilted under 35 degrees.
- A figure on it moves and turns with the hand. Tilt past 35 degrees or close the hand
  and it slides off downhill with the hand's motion.
- `vr_mr_scene_support_y` takes the palms after the room, so a figure dropped on your
  hand lands there, and so do dead ones.
- **Tests** (`test_palm`): a fist is not ground and an open palm is, palm-sized; Bond
  dropped on the palm lands on it, rides it 10 cm across and 5 cm up, turns 90 degrees
  with it, and a 45 degree tilt drops him to the table below.

### On a flat screen

Owner, 2026-12-22: "the diorama view on the flat PC build that should work too... played as a
twin-stick shooter... you'd use the mouse to aim around and point the crosshair, and then you just
have to hold down a key like shift or something to move the mouse, the map around or resize with
control". Play > General > **Diorama** (every flat build: PC, phones, TV, browser), with Zoom and
Tilt under it; solo, online co-op and Horde, as the headset's; never where players fight each other
nor in a split screen. It is the headset's Diorama, not a second one:
- **What it shares**: the table, its framing and turn (`vr_mr.cpp`), the twin stick
  (`bondview2.c` gevrDioTwinStick, one function for both), Bond's body (`gevr_thirdperson.c`),
  his aim, snap and shots (`gevrMrDioramaShot`). Code that asks "is a Diorama played in here"
  asks `vr_mr_diorama_playing` (a headset's, or a flat screen's player's; a flat spectator's
  is only watched); `vr_mr_diorama_active` is any of them drawn.
- **What it adds**: the spectator's virtual head over it (`vr_mr_flat_play`), and the devices
  (`gevr_flat_diorama.h`, `input.c` inputFlatDioRead, `bondview2.c` gevrFlatDioramaFrame).

| | Keyboard and mouse | Pad | Touch |
|---|---|---|---|
| Move | walk keys, by the view | left stick | the stick |
| Aim | the mouse moves the crosshair; Bond faces what it is on, a guard before the floor | right stick | drag |
| Turn, tilt the table | hold Aim (right button) or Shift, and move | hold LT: right stick | hold AIM and drag |
| Zoom | Ctrl and the mouse or its wheel | hold LB and LT: right stick up and down | the Zoom row |
| Ceilings' height, roofs on or off, all set back | | hold LB and LT: left stick up and down, A, B | |
| Into the Diorama and back | V | hold the right stick's click 1 s | the Diorama row |
| Crouch | C (Ctrl is the zoom's here) | as bound | CROUCH |

- **The aim line** is the headset's (Play > Aim line), drawn into the picture by the game itself
  (`bondview2.c` gevrFlatDioLineDraw, the force pull's line: `gevrDrawViewLine`): the headset draws
  its own over its eyes, which a flat screen has none of, so until 2026-12-23 it had no line.
- **A pad's grips** (owner, 2026-12-23: "left and right triggers translate to how vr grips work so the
  same grip and stick click combos should work right?") are Aim (LT, RB) and Alt aim (LB). RT stays the
  trigger: a hand that aims with LT and fires with RT would lose its shots to a two-trigger hold. So
  one grip and the right stick turn and tilt the table, both zoom it, and the headset's stick click
  holds work on a pad in every view (`input.c` inputStickHolds, one function for both): the right
  click alone the next view, with one grip Bean's models, with both the in-game panel, the left click
  with both a restart (solo). A tap of the right click still drops the gun, as it is let go.
- **The controls** are said once a mission as it starts in the Diorama or first goes into it, for what
  is in the hands (`input.c` inputFlatDioHint: a pad's own button names): the owner did not know how to
  raise or lower the view.
- **Its zoom and tilt** came up wrong at each launch until 2026-12-23: the ini's decimals were read
  among its whole numbers, so the view started at 25 degrees, as low as it goes, whatever was saved
  (`test_settings_reload.py` checks every saved setting; ScreenCurve had it too, since 0.6.3).
- **The watch, a death, cutscenes and the tank** are the ordinary screen's; the table is as it was
  left when he is back.
- **The roofs**: the level's own geometry over 2.5 m from Bond's floor is not drawn, indoors and
  out, guards and objects whole: the headset's Dollhouse, per draw (`gfx_opengl.cpp`
  gfx_opengl_diorama_room). Bean's rooms are meshes with programs of their own, which never had
  the table's box: a flat spectator with Bean on saw them past its edge. They have it now.
- **Tests**: `test_flat_diorama` (the crosshair, natively), `test_flat_diorama_play` (Dam, played),
  `test_flat_diorama_pad` (a pad and V), `test_coop_diorama_play` (a host and a guest),
  `test_mixed_reality` test_flat_play.

### In every Diorama (2026-12-22)

- **No fog** (owner: "whatever we do has to be consistent and polished across spectator mode too"):
  a level's fog is measured from Bond's eye, the table seen from far over it, so zoomed out the
  whole map was the fog's flat blue. Off in every Diorama, played or watched (`bgfog.c`
  gevrFogDepthColor, `gfx_set_fog_suppressed`); the flat spectator's was already.
- **What a mission in it counts for** (owner: "we have to disqualify achievements and unlocks when
  using diorama modes"; asked, his pick: missions still count): over 3 s of play in it and the
  mission earns no achievement, no cheat, no best time and no place on the ghost boards; it is
  still completed and opens the next. Said once on the screen. `src/game/gevr_diorama.c`.
- **What leaves his hand** (grenades, mines, knives, rockets, tracers, shells, the flash's light)
  leaves the gun he holds on the table: it left the first-person gun, by the camera or in the
  giant's own hand (`gevrDioHandPlace`).
- **Point blank**: a guard nearer than the gun's tip, a metre before him, could not be hit, and a
  gun put through a wall shot its far side: there the shot starts at Bond (`gevrDioPointBlank`).
- **A ceiling lower than the roofs' cut** (Facility's vents) hid him: the cut goes under it while
  he is there (`vr_mr_diorama_set_ceiling`).

### The cartridge (optional, next release)

Mario's cartridge stretched into a window. With the Window gone, a cartridge could hold
the Diorama instead: a GoldenEye cartridge in your room (the label from the player's
ROM), set on a table and opened into the Diorama there. It's only worth building if the
table snap above feels good on its own.

## Done for the Diorama in 0.5.34

- **Running while aiming** (60217dfc). GoldenEye moves Bond by his walk animation:
  backpedalling never gets the sprint boost, and strafing runs at half the walk's speed.
  With the twin stick the aim turns Bond, so aiming against the run split the run into
  those slower moves. Now:
  - the twin stick walks him as a forward run at the stick's whole speed, turned to
    where the stick points;
  - the body still plays its backpedal and strafe animations;
  - the sprint builds running any way.
- **The aim line** (Display > Aim line, Diorama, on by default) is part of the crosshair:
  it shows only while the sight does (the right stick aiming, or firing), from Bond's gun
  hand to the sight's point, where the shot lands (no dot: the crosshair is there). Bond is
  posed every tick wherever the viewer looks, so the tip is always read; and only from this
  headset's own Bond (a guest's headset also ran the host's pass, whose gun stood for ours, too
  far off to be believed, and the line left the head: owner, 2026-12-21). Its first version
  came out of his eye and pointed one way whatever the aim: it read the sight's cached
  point, which is view space, as a world position (fixed in 4d96e971).
- **Glass and chrome reflections** stay with the world in the Diorama (after 0.5.34).
  Stereo play keys them to the body's facing (#30); the Diorama has none, and the
  player's facing turned with Bond's stick, or with whoever a spectator rides along
  with, so Facility's glass swept as on the Dam before #30 (owner, 2026-12-09).
  `bondview2.c` gevrReflectYawDeg, `test_diorama_glass`.
  The rooms' own glass still twisted with the head (owner, 2026-12-10: "just like the
  truck and guardhouse on Dam were before"): a room takes the camera in its projection,
  not its modelview, so the view-space axes landed as world ones. fast3d now figures a
  room's reflection through its modelview x the camera, in every stereo view, not only the
  Diorama: `gfx_pc.cpp` gevr_reflect_mv, `test_room_reflections`.

## What we took from Mario 64 MR

Reference: github.com/lucas-martinic/mario64mr, cloned read-only at
other_projects/mario64mr (HEAD 8b99dce).
- Only the game side is public (native/fullgame: unity_bridge.c, unity_mr.c,
  unity_hands.inc.h, unity_room.inc.h, patch_sm64ex.py).
- Billboards facing the head (unity_billboard) are in, for stereo.
- Its room mesh, its table placement and standing on a palm are in (above).
- Carrying Mario out into the room is our Diorama's plucking.
