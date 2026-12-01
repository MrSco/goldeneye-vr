# Mixed reality Window: the rework (0.5.34)

Owner, 2026-11-30, after playing the 0.5.34 batch's Window on a Quest 3: the Window
should feel like a hole in your wall into the level, with the depth of Lucas
Martinic's Super Mario 64 mixed reality port (characters and objects come a little
out of the window, and you can reach in), not a picture in a frame. First planned for
the release after, then folded into 0.5.34 the same day ("make this polished and
good").

## Decisions

- **A fixed portal, first or third person (revised the same day).** The first build put
  Stereo VR behind the window (your head was Bond's head), and the owner found it "the
  regular stereo VR mode, but with a permanent vignette". Now the Window is anchored as
  Mario 64 MR's is: the game's camera (Bond's eye in first person, the stick-steered
  camera behind him in third) stands at the spot in front of the window you placed it
  from, and your head only moves and turns the view from there (parallax, a real
  window); the stick turns and walks Bond, the head never does. Look away and you see
  your room. Display > Window view picks first or third person (first by default).
  In first person your hands and guns are in your room and aim through the glass.
- **Pop-out, about a metre.** Only the level's rooms and sky stay inside the window.
  Guards, props, pickups, weapons, effects and smoke may come up to 1 m in front of
  it, fading out at that limit, so a guard rushing the window leans into your room.
- **Every flat screen shows in the window.** Cutscenes and mission intros play in 3D
  through it from their own cameras. The flat screens (folders, briefings, the watch
  and pause pages, the launcher) show as a picture on the Window, curved with Curve.
  The virtual screen never shows anywhere else in Window mode.
- **Billboards face your head** in stereo (all modes): explosion flames, smoke and the
  muzzle flash's star (owner: the volumetric smoke doesn't cover the muzzle flash
  sprites).

## How it works

- **The portal** (gfx_opengl.cpp `s_mrWinGlsl` `gevrMrWin`, vr_mr.cpp
  `vr_mr_window_shader`). No stencil mask any more: every draw's fragment knows its
  point in the Window's frame (game camera space through `uMrWinMat`, built each eye
  pass from the head the game frame was drawn from, `vr_world_scale` units to the
  metre) and the eye's. The line from the eye through the point is crossed with the
  Window's surface (a plane, or the Curve setting's arc, axis toward you):
  - the level (room geometry, `gevrRoomDl`; and anything behind the window) shows only
    where that crossing is inside the window, feathered over its last few centimetres
    (the feather the old post-pass drew, now per fragment);
  - the rest (guards, props, effects, the volumetric smoke) also shows in front of it,
    up to `VR_MR_WINDOW_POP_OUT_M` (1 m) out and `VR_MR_WINDOW_SIDE_M` (35 cm) past
    its sides, fading over 20 cm;
  - your own hands, guns and body (the hand tag, `gfx_vr_eye_hand` 0..2) anywhere in
    front of it.
  Each draw's part (`gevr_mr_win_kind`) is set on the live draws, the replayed
  in-between frames, the GPU meshes and the smoke. Menus, the HUD and the room pass
  are never tested. Head through the window: the test is off (all VR), and the
  frame behind you still shows your room.
- **The portal camera** (bondview2.c `gevrStereoApplyHead` and the camera setup,
  `vr_mr_window_portal`, `vr_mr_window_cutscene_camera`): Bond's heading is the stick's
  (`s_gevrBaseYaw`), the camera level along it, then moved to the head's place and turn
  relative to the spot (world centimetres; the spot at the eye height the Window was
  placed from). Head walk is off in the Window. The level's background fill is skipped
  in the Window (gfx_pc.cpp `gfx_dp_fill_rectangle`), so where the level draws nothing
  you see your room.
- **First person** (`vr_mr_wants_third_person`, `VrMrWindowThirdPerson`): the game's
  MR gates (touch controls, motion throw, hand reload, body slots, force pull, the
  scope, the sight, locomotion, the speedrun's third-person flag) mean a third-person
  MR view now, so a first-person Window is Stereo VR's own play.
- **Cutscenes** (bondview2.c `gevrStereoFrame` `cine`, vr_mr.cpp
  `vr_mr_window_cutscene_camera`): with the Window placed, a cutscene camera
  (`cameramode == 1`: intros, the mission end) is drawn in stereo. The camera stands
  where you stood when the Window was placed (its distance in front, at its centre's
  height); your head's offset and turn from there move and turn the view, so the scene
  stays put behind the window as you lean. The head never turns Bond in one.
- **Flat screens** (vr_openxr.cpp `vr_screen_follow_window`, vr_mr.cpp
  `vr_mr_window_screen`): each XR frame the virtual screen takes the Window's place,
  turn and curve, the picture fitted inside it; the laser's hit test reads the same
  values. The recenters, the screen grab and a resize leave it there. The Window is
  placed in the menus too.
- **Billboards** (explosion.c `gevrBillboardFacing`, gunfire.c
  `gevrMuzzleStarFaceEye`): square to the line from the sprite to the eye, level.

Cost (Quest 3, 120 Hz, Bean, Dam start, same spot): the Window 113.6 fps average
(app 5.8 ms, GPU about 90 %), Stereo VR 115.3 (3.9 ms, about 80 %); the curve costs
nothing (flat 112.5).

Tests: port/tests/mixed_reality_native.cpp `test_window_portal_popout_cutscene_screen`
(the shader's test transliterated to C++, the matrix, flat and curved, the cutscene
camera's lean and turn, the screen on the Window, the Diorama keeping its own).

## Phase 2 (next release): the cartridge and the room

Owner, 2026-11-30: the cartridge, and everything Mario 64 MR does with your room that
ours does not yet, go in the next release as one phase: the cartridge, the room's
scanned mesh, the Diorama snapping onto a table, and standing on your palm.

### The cartridge

Owner, 2026-11-30: "I think we want this too. Or at least a plan for it." Mario 64
MR's Window starts as a cartridge in your room that you stretch open.

- **What it is.** A GoldenEye cartridge in your room, an object: grey N64 cartridge
  shape (a mesh made in code: the body, the grip ridges, the label recess), its label
  the title screen's GoldenEye 007 logo taken from the player's ROM at run time, as
  every other picture is (no Rare art in the repo). About 11.5 x 7.5 x 2 cm.
- **Where it starts.** Choosing Window (the launcher, the pause panel) puts the
  cartridge 45 cm in front of you at chest height, or on the nearest table from the
  scene surfaces (`vr_mr_scene_support_y`, Space Setup), lying flat.
- **Opening.** Grip it with both hands (either end) and pull apart: past 20 cm it
  stretches into the Window, its width your hands' spread (the existing two-grip
  resize, `vr_mr_grab`, from the cartridge's size), facing you; let go to leave it
  there. One grip picks it up and moves it; letting go mid-swing throws it (it lands
  on the scene surfaces).
- **Closing.** Squeeze the Window's frame with both hands below 20 cm and it folds
  back into the cartridge; or Window > Close in the pause panel.
- **States.** `s_winState`: cartridge (no portal, no screens on it: the virtual screen
  as normal), opening (width follows the hands), open (today's Window). The game is
  paused while the cartridge is closed. Saved: the last open width (as now).
- **Pieces.** vr_mr.cpp: the state, the grab rules, the cartridge's pose; the mesh
  drawn in the room pass like the plucked figures (its own GL program in
  `vr_mr_end_eye_pass`), the label texture from gevr_rarelogo.c's way of reading a
  ROM picture. Haptics on grab and on the snap open. Tests: the state machine and the
  grab thresholds in mixed_reality_native.cpp; a headset check of open, move, throw,
  close.

### The room's shape: the scanned mesh

Today plucked figures, dropped items and debris stand on Space Setup's labelled boxes
and planes (vr_openxr.cpp's scene pass, `vr_mr_scene_add_platform` / `_add_wall`,
`vr_mr_scene_support_y`): a couch is a flat-topped box, and anything unlabelled is not
there. Mario 64 MR walks on the room's scanned triangle mesh (unity_room.inc.h
`sm64unity_room_mesh`, loaded as the game's own surfaces), so any surface works:
slopes, cushions, clutter.

- **The mesh.** On a Quest 3 / 3S, the scene's global mesh (the `GLOBAL_MESH` anchor,
  `XR_META_spatial_entity_mesh`, under the USE_SCENE permission we already ask for);
  on other headsets with a room mesh (PICO 4 Ultra), theirs. No mesh: today's boxes
  and planes, then the floor only.
- **Use.** Room-space triangles in a grid of cells (play space, metres), queried by
  `vr_mr_scene_support_y` (the highest triangle under a point within the step-up) and
  `vr_mr_scene_resolve_walls` (push out of steep triangles), so every user of those
  calls (plucked figures, chr.c drops, explosion.c debris) gets the mesh at once.
- **Tests.** A mixed_reality_native.cpp fixture mesh (a sloped cushion, a table with a
  lamp): a figure stands on the slope, steps onto the lamp's base, is stopped by the
  lamp; the boxes still answer when no mesh is loaded.

### The Diorama snaps onto a table

Mario's window, held by its lower part and brought down near a table, desk or the
floor, shows a glowing circle on the surface below; let go over it and the level rises
out of it, the circle staying as its base. Ours appears 65 cm below eye level in front
of you and moves with both grips.

- **Placing.** Holding the Diorama (or the cartridge) low, the surface under it (the
  mesh, else Space Setup's tops) gets a glowing ring; letting go over it sets
  `s_dioPos` on that surface. First placement: the nearest table top in front of you,
  else today's spot.
- **The ring stays** as the base: grab it to slide, two hands to turn and scale (our
  two-grip grab, moved onto the ring). Lifting the base up off the surface by 25 cm
  folds the Diorama back into the cartridge.

### Standing on your palm

Mario stands on a flat palm held under him and falls off when it tilts (unity_room.inc.h
`sm64unity_room_hands`: the hands' meshes as moving surfaces, `sm64unity_displace`
carrying him with them).

- **Ours.** Each tracked hand (or controller) is a moving platform for plucked figures:
  a palm-sized disc at the hand, its normal the palm's; a figure on it moves with it and
  slides off past 35 degrees of tilt. `vr_mr_scene_support_y` takes the hands as
  platforms after the room, so drops land on a palm too.
- **Tests.** A figure on a level palm follows it; a tilted palm drops it to the table
  below; a closed fist (grip) is not a platform.

## What we took from Mario 64 MR

Reference: github.com/lucas-martinic/mario64mr (cloned read-only at
other_projects/mario64mr, HEAD 8b99dce). Only the game side is public
(native/fullgame: unity_bridge.c, unity_mr.c, unity_hands.inc.h, unity_room.inc.h,
patch_sm64ex.py); its Unity renderer, with its portal mask, is not. Its depth comes
from drawing the game's triangles in room space from the head's two eyes, as ours
does; what it adds is in what the game stops leaving out.

1. **No culling for the game camera** (patch_sm64ex.py ~195-226). Still to audit for
   us: GoldenEye's room visibility from Bond's eye covers what Stereo VR sees, which
   is what a first-person Window shows; a third-person Window or a head through it
   may show missing rooms at the edges. Check on the headset; a test can count drawn
   rooms.
2. **The sky round the game** (skybox.c). Ours: the Window keeps GoldenEye's sky
   (`vr_mr_skip_sky` is the Diorama's), drawn as Stereo VR draws it, so leaning in
   shows sky all round.
3. **Billboards face your head** (unity_billboard). Done, see above.
4. **The camera holds while a hand reaches in** (sm64unity_hold_camera). Third person
   only; not done.
5. **Zoom further out** (unity_zoom_further). Third person only; not done (the flat
   third person's distance rows could show for the Window).
6. **Hands touch pickups** (unity_hands.inc.h). Not done: in a first-person Window
   your hands are Bond's, so pickups are walked over as in VR.
7. **Tagged draws** (unityTag). Ours: the room tag and the hand tag sort each draw for
   the portal.

Not taken: carrying Mario out into the room (the Diorama's plucking does this for us;
the Window no longer plucks).
