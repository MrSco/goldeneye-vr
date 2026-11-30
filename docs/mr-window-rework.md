# Mixed reality Window: the rework (after 0.5.34)

Owner, 2026-11-30, after playing the 0.5.34 batch's Window on a Quest 3: the Window
should feel like a hole in your wall into the level, with the depth of Lucas
Martinic's Super Mario 64 mixed reality port (characters and objects come a little
out of the window, and you can reach in), not a picture in a frame.

Already in 0.5.34: no plucking in the Window (the Diorama keeps it), and the Window
takes the Curve setting.

## Decisions

- **First person by default, third person kept.** In first person the Window is VR
  through a portal: the level sits behind the window at full scale, your tracked
  hands and guns are in your room (outside the portal mask), and you aim and shoot
  into the window as in VR mode; the stick moves you through the level behind it.
  Third person (the stick-aimed crosshair) stays as the 1st/3rd person setting has it.
- **Pop-out, about a metre.** Only the level's rooms and sky are kept inside the
  window. Guards, props, pickups, weapons, bullets, blood and effects may come up to
  ~1 m in front of the frame, fading out at that limit; so a guard rushing the window
  leans into your room, and your hands can reach in.
- **Every flat screen shows in the window.** Cutscenes and mission intros play in 3D
  through the window from their own cameras. The flat screens (folders, briefings,
  the watch and pause pages, the launcher) show as a picture filling the window frame,
  curved with Curve. The flat virtual screen never appears in Window mode.

## Pieces (port/vr/vr_mr.cpp, fast3d)

1. Mask: the portal stencil (GEVR_STENCIL_PORTAL_BIT) applies to room geometry and
   the sky only (isRoomGeom draws, the sky pass); prop and character draws skip it
   and are clipped instead against a plane ~1 m in front of the window, with a soft
   fade over the last 20 cm (a shader uniform, like the diorama's clip box).
2. First person: the eye views come from the head as in Stereo VR, the level placed
   so the player's spawn stands behind the window; the hands and held guns drawn in
   the room pass (VR_MR_ROOM_PASS, 0x5667), unmasked.
3. Cutscenes: while an intro or cutscene camera drives the view, render it through
   the window (the camera's pose anchored at the window) instead of handing the frame
   to the virtual screen (vr_openxr.cpp's screen layer).
4. Flat screens: draw the screen texture (vr_screen_target_tex) on the window's
   surface (mr_emit_window_rect, so it curves), and point the laser at it there.
5. Tests: test_mixed_reality for the mask rules and pop-out depth; a headset check
   of Dam (guards at the window), an intro and the watch.

## What to take from Mario 64 MR

Reference: github.com/lucas-martinic/mario64mr (cloned read-only at
other_projects/mario64mr, HEAD 8b99dce). Only the game side is public
(native/fullgame: unity_bridge.c, unity_mr.c, unity_hands.inc.h,
unity_room.inc.h, patch_sm64ex.py). The Unity renderer, including its portal mask,
is not, so the mask and pop-out above stay ours to build.

Where its depth comes from: the bridge hands Unity every batch with that batch's
projection and the game camera's matrix (sm64unity_batches / _projections /
_camera). Unity undoes the game camera and draws the triangles in room space from
the head's two eyes. So the level is real geometry behind the window, not a picture
of it. Our Window already works this way. The difference you see is in what the
game leaves out when it thinks only its own camera is looking:

1. **No culling for the game camera in MR** (patch_sm64ex.py around lines 195-226).
   With mr_geometry on, it skips the triangle clip rejection, back-face culling and
   the object frustum test (geo_process_object returns TRUE). Seen from the side of
   the window or with your head through it, nothing is missing.
   For us: audit GoldenEye's per-camera culling while the Window is on: the room
   portal visibility (bg/room selection), prop and chr on-screen tests, fast3d clip
   rejection, and back-face culls that assume the game camera. Draw at least the
   rooms next to the current one. A test can count drawn rooms with the Window on
   and off.
2. **The sky drawn around the game, not only behind it** (skybox.c patch, lines
   ~425-445). It adds three extra rings of sky tiles round the usual 3x3 so the
   window can be looked into from the side, and Unity draws the whole panorama as a
   dome (sm64unity_sky / _sky_tile). With your head through the window, the sky is
   all around you and your room shows through a hole behind you.
   For us: the Window keeps the sky (vr_mr_skip_sky is Diorama-only already). Make
   it a full sphere centred on the eye, inside the portal mask, so leaning in or
   looking from the side never shows the room through the sky.
3. **Billboards face your head, not the game camera** (unity_mr.c
   unity_billboard). Trees, coins and particles turn about the game's up toward the
   head position the host passes in each tick. From an angle they no longer look
   like cards.
   For us: GoldenEye's billboarded sprites (explosions, smoke, sparks, muzzle
   flashes, glow halos, some tree props) take the head in game space while the
   Window is on, in both 1P and 3P.
4. **The game holds still while a hand is in the window**
   (sm64unity_hold_camera, unity_camera_frozen). Only the camera holds. It starts
   again from where Mario is now if he was moved.
   For us, third person only: freeze the 3P camera while a tracked hand is past
   the window plane. In 1P the camera is your head, so there is nothing to do.
5. **Zoom further out in MR** (unity_zoom_further, lines 212-236). Up to three more
   C-down steps, each 40 % further from the focus. It only changes the drawing,
   not collisions.
   For us: a 3P distance setting for the Window.
6. **Hands as surfaces in the game** (unity_room.inc.h sm64unity_game_hands,
   unity_hands.inc.h). The hand meshes are loaded as moving collision surfaces each
   frame. Mario can stand on a palm. A coin or 1-up the hand touches is put on
   Mario's collided list, and the game collects it its own way.
   For us, with 1P hands reaching in: a hand touching a pickup (ammo, a gun, body
   armour) collects it through the game's own pickup path. That is a ported idea,
   not a new mechanic. Standing on hands has no GoldenEye use.
7. **Tagged draws** (the 0xD2 command, unityTag). Mario's draws and his shadow are
   tagged so the renderer can treat them apart, the way our display-list tags
   already do (0x5667 room pass). The pop-out rule in Pieces 1 needs the same split:
   tag room and sky draws, not props and chrs.

Not taken: carrying Mario out into the room (the Diorama's plucking already does
this for us, and the Window no longer plucks), and the cartridge that stretches
into a window (our Window placement stays).
