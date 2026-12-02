# Watching a match (0.5.34)

Owner, 2026-12-01: "we want anyone to be able to easily watch multiplayer games
in action and their starting point should be the diorama view". The browser and
PC spectator could move its own camera and showed its own crosshair on a right
click: "it should just be whatever the player they are viewing sees or does".

A **permanent spectator** (Spectate on a game in Online > Join, the page's
Spectate, or `play.goldeneyevr.com/?watch=CODE`) has two views, on every platform:

- **The Diorama**, where everyone starts: the whole arena from above, its roofs cut
  away, the players named over their heads, a scoreboard beside it. Pick a player
  to follow them (the table moves to them and closes in, their card shows their
  place, points, kills, deaths, device and ping).
- **A player's eyes**: exactly what they see, their gun in hand on a flat screen. A
  headset shows it on its virtual screen too; held right stick click, it stands you
  where they stand instead, in stereo, your head free.
  Back out a step at a time: their eyes, then the Diorama following them, then the
  whole arena.

A late joiner waiting for the next round (a temporary spectator) still follows
players in first person, as before; the Diorama is for the permanent spectator.

## Controls

| | Keyboard & mouse | Gamepad | Headset (Touch) |
|---|---|---|---|
| Follow a player | click them, or their scoreboard row | LB / RB, then A | point at them (or touch them), trigger |
| Into their eyes | click them again; Space or V | A on the one followed; Y | point (or touch), grip, and pull toward your face; X |
| Their eyes on a screen / around you | | | hold the right stick click a second |
| Next / previous | E / Q; in their eyes a left click too | RB / LB | A / B |
| Back out a step | right click; Backspace, Mouse 4 | B | X (eyes to the table); trigger off the players, or the left stick (the arena) |
| Orbit, tilt | right drag; look keys | right stick | right stick (and table size) |
| Pan | walk keys; middle drag | left stick | left stick |
| Zoom | wheel | triggers | right stick |
| Clean HUD (recording) | H | Back | Y |

At the arena, Back once more frames the view again (where the players have been).
The flat bindings are `CK_SPEC_*` (`port/include/input.h`), read only while
watching, so they share keys with play; rebind them on Controls > Keyboard & mouse
and Gamepad under "Watching a match" (the in-game pause shows that table alone
while watching, to fit). Controls > Spectating lists every device's controls.

**Prompts** name the buttons of the device used last (`inputLastDevice`,
`inputPromptName`): keys and mouse, or a pad's own names, Xbox (A, B, LB, LT),
PlayStation (Cross, Circle, L1, L2) or Nintendo (L, ZL, -, +). The Controls pages
show a pad's binds in its own names too.

## How it works

- **The view** (`port/src/gevr_spectator.c`): the spectator's moves from every
  device, whom the table follows (`netSpectatorFollow`, `net_player_sync.c`), the
  flat screen's mouse, keys and pad, and the overlay's picture. It runs once a
  frame after the stereo decision (`lv.c`).
- **The Diorama everywhere** (`port/vr/vr_mr.cpp`): `vr_mr_spectator_diorama`
  turns it on whatever the Play mode and the multiplayer block (which keeps a
  *player* online out of it). Every flat build compiles `vr_mr.cpp` without its GL;
  a virtual head orbits the table (`vr_mr_flat_view`: its pitch and distance). The
  flat camera is the same Diorama camera as the headset's, at the world's own size,
  so the single-view shaders' cutaway box (`gfx_opengl_set_diorama_clip`) rebuilds
  each vertex's view position from the projection's scales; the level's fog is off
  for those frames (`gfx_set_fog_suppressed`, `bgfog.c`) and the far plane past
  the arena (`lv.c`).
- **Framing**: following a player, the table's middle moves to them
  (`vr_mr_diorama_spectator_pan_to`) and the view closes in (a headset's table
  scales in). The flat arena frames the ground the players have covered and is cut
  at the floor most of them stand on, a new one taken once it has held two seconds
  (`gevrSpecArenaFloor`), not at the floor of whoever the spectator rides along with.
- **A player's eyes**: on a flat screen the spectator takes the watched player's
  view every frame (`netSpectatorTakeView`) and their gun in hand; no mouse look,
  no aim, no crosshair or radar of its own (`input.c` keeps only START).
- **Picking**: the Diorama camera is noted each frame (`gevrSpecNoteCamera`); a
  body is picked along its feet-to-head stretch on the picture, widened to a
  finger's reach. The scoreboard's rows pick too (`gevrSpecSetRowRects`).
- **A headset's pointer** (owner, 2026-12-02: "laser point like i can with mouse on
  web"): each hand points along its grip's -Y, as the gun's barrel and the menu laser
  (`gevrSpecGripPointing`; until then it used -Z, up out of the fist, and never hit a
  figure). A gold line runs to the figure it points at with a ring round it, and
  nothing is drawn when it points at no one (owner: lines out of the hands all the time
  were too much; `vr_mr_spectator_pointer`, drawn in `vr_mr_end_eye_pass`); the HUD
  names it. The trigger follows that player and the HUD shows their card (place,
  points, kills, deaths, device, ping: `gevrSpecCardText`); off the players it backs
  out to the arena, and there frames it afresh. The grip plucks the figure: pulled
  15 cm toward the face, or up to it, the view goes into that player's eyes.
- **Roofs**: a spectator's Diorama cuts every ceiling at the arena's floor plus the
  default 2.5 m, on every screen, whatever the viewer's own Diorama roofs are (a Quest
  with View at 6.6 m kept its roofs on; `mr_roof_cut` in vr_mr.cpp). The two-grip roof
  controls change it for that match only.
- **A headset in a player's eyes** (owner, 2026-12-02: "should be like their
  first-person view"): their view on the virtual screen, their gun in hand, as a flat
  screen's (`gevrSpecEyesOnScreen` turns the stereo decision off, `bondview2.c`); the
  right stick click held a second (the Play mode's own gesture) switches to standing
  where they stand in stereo and back, for that spectator only. Either way the viewer's
  own Diorama stays off (`vr_mr_spectator_eyes`): a spectator is not under the
  multiplayer block, and a Quest with Diorama as its Play mode saw a table at its own
  size round the player instead of their view.
- **A headset's arena** is framed as the browser's: the players' ground across the
  table (never more than the whole stage), until the sticks or both grips move it.
- **The overlay** (`port/flat/window/flat_spectator.cpp`): ImGui draw lists over the
  game's frame in the window, as the touch controls'.
- **Arriving**: a permanent spectator skips the match folder that opens for a
  player on arriving (`mpmenu.c`).

## Tests

- `port/tests/test_spectator.py` (`spectator_native.c`): the real module over
  stand-ins: starts at the Diorama on every screen; a click follows, a second goes
  into the eyes; one right click is one step (its release used to step again);
  GoldenEye's handedness and picking; prompts by device; the arena's floor; a
  headset's grab to the face, and both grips take no figure.
- `port/tests/test_mixed_reality.py`: a spectator's Diorama on any screen (the
  virtual head looks at the table from above, nearer is nearer, pan_to, back off).
- `port/tests/test_pc_keybinds.py`: the pause's binds pages fit with either table.
- `port/tests/test_launcher_frame.py`: Controls > Spectating fits without scrolling.
- Live: two hidden PC copies on the loopback (a bot deathmatch host and a
  spectator) with scripted clicks and keys and screenshots.
