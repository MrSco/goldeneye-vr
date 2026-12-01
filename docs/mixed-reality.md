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

## The Diorama: phase 2 (next release)

Owner, 2026-11-30 and 2026-12-01: Mario 64 MR's room features, for the Diorama.

### The room's shape: the scanned mesh

Today plucked figures, dropped items and debris stand on Space Setup's labelled boxes
and planes. These come from vr_openxr.cpp's scene pass and are used through:
- `vr_mr_scene_add_platform` and `vr_mr_scene_add_wall`;
- `vr_mr_scene_support_y`.

So a couch is a flat-topped box, and anything unlabelled is not there. Mario 64 MR walks
on the room's scanned triangle mesh (unity_room.inc.h `sm64unity_room_mesh`, loaded as
the game's own surfaces).

- **The mesh.**
  - On a Quest 3 or 3S, the scene's global mesh: the `GLOBAL_MESH` anchor,
    `XR_META_spatial_entity_mesh`, under the USE_SCENE permission we already ask for.
  - On other headsets with a room mesh (PICO 4 Ultra), theirs.
  - With no mesh, today's boxes and planes, then the floor only.
- **Use.** Room-space triangles go into a grid of cells (play space, metres). Two calls
  query them:
  - `vr_mr_scene_support_y`: the highest triangle under a point, within the step-up;
  - `vr_mr_scene_resolve_walls`: pushes a figure out of steep triangles.

  So every user of those calls gets the mesh at once: plucked figures, chr.c drops and
  explosion.c debris.
- **Tests.** A fixture mesh in mixed_reality_native.cpp (a sloped cushion, a table with a
  lamp):
  - a figure stands on the slope;
  - it steps onto the lamp's base, and the lamp stops it;
  - the boxes still answer when no mesh is loaded.

### The Diorama snaps onto a table

Mario's level, held by its lower part and brought down near a table, desk or the floor,
shows a glowing circle on the surface below. Let go over it and the level rises out of
it, the circle staying as its base. Ours appears 65 cm below eye level in front of you
and moves with both grips.

- **Placing.** Holding the Diorama low, the surface under it gets a glowing ring: the
  mesh, else Space Setup's tops. Letting go over it sets `s_dioPos` on that surface.
  The first placement goes to the nearest table top in front of you, else today's spot.
- **The ring stays** as the base. Grab it to slide; use two hands to turn and scale (our
  two-grip grab, moved onto the ring).

### Standing on your palm

Mario stands on a flat palm held under him and falls off when it tilts
(unity_room.inc.h `sm64unity_room_hands` and `sm64unity_displace`).

- **Ours.** Each tracked hand (or controller) is a moving platform for plucked figures.
  - It's a palm-sized disc at the hand, its normal the palm's.
  - A figure on it moves with it and slides off past 35 degrees of tilt.
  - `vr_mr_scene_support_y` takes the hands as platforms after the room, so drops land
    on a palm too.
- **Tests.**
  - A figure on a level palm follows it.
  - A tilted palm drops it to the table below.
  - A closed fist (grip) is not a platform.

### The cartridge (optional)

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
- **The aim line** (Display > Aim line, Diorama, on by default). A faint line from Bond's
  eye, where the Diorama's shot leaves, to where the right gun's trace lands (the 3D
  sight), with a dot there.

## What we took from Mario 64 MR

Reference: github.com/lucas-martinic/mario64mr, cloned read-only at
other_projects/mario64mr (HEAD 8b99dce).
- Only the game side is public (native/fullgame: unity_bridge.c, unity_mr.c,
  unity_hands.inc.h, unity_room.inc.h, patch_sm64ex.py).
- Billboards facing the head (unity_billboard) are in, for stereo.
- Its room mesh, its table placement and standing on a palm are phase 2 above.
- Carrying Mario out into the room is our Diorama's plucking.
