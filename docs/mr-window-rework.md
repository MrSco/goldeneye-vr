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
