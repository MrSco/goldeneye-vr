# Boot into the game: Safari, touch, the launcher in the menus, custom heads

Batch on `t3/mobile-safari-touch-support` (started 2026-12-03). The model is
play.ge32.net: the game boots straight to its own front end, and the lobby
and options live in the game's menus. One release at the end.

## Owner decisions (2026-12-03)

1. **Shape:** folders for the flow, one Options panel for settings. The game
   boots to the file select. The mode folder gets Coop / Online / Local; the
   lobby list, Host, a private code and voice are folder pages, drawn by the
   in-game match setup's renderer (`front.c` frontMpOptions*). Every setting
   opens from an **Options** entry on the file select, as the existing
   in-game settings panel (the one settings table, `port/src/gevr_settings.c`).
   The pre-game launcher is then deleted.
2. **Every platform** boots this way: Quest, PC VR, Vision Pro, Android and
   iOS phones, Apple TV, PC, Linux, the browser.
3. **Restart Game:** a choice that needs a fresh boot (campaign or hack ROM,
   art set N64/Bean/GE-X, packs) asks "Restart now?" and the game comes back
   to the folder it was on (web: save, then reload; Android: the existing
   activity restart).
4. **One release at the end** of the batch.
5. **First run:** one small "Add your ROM" screen is the only pre-game screen
   (on the web, the page's drop box). Bean import, hack ROMs and packs move
   to Options > Mods.
6. **The web page** shrinks to ROM + PLAY. `?join=CODE` and `?watch=CODE`
   go to the game, which opens that lobby.
7. **Characters, all of GE32's:** a rotating 3D preview, head and outfit
   grids, a front and a side photo on the head (ported from Perfect Dark's
   Perfect Head, `camdraw.c` in Dab's Mod), and "Others' faces".
   - Photos travel **over the match connection** when a player joins, as
     the name and character do. Nothing is stored on our servers.
   - "Others' faces" defaults to **Show**.
   - **Full colour.**
   - Applies in **every multiplayer mode**: online, Horde, co-op (the
     partner), local split screen. The solo campaign's Bond stays Bond.
8. **Fit window** (the fork's Fill screen done properly) is **opt-in** on
   flat screens only, never in a headset. The default stays 16:9. It's saved
   as its own setting, so older builds read 16:9. It's allowed online, up to
   a measured cap.
9. **Bug:** hosting a private game no longer shows its code in the
   pre-match lobby or the pause menu.

## Steps

1. **Safari** (`-sMEMORY64=2`). GE32 ships the same game twice:
   `ge007.wasm64.wasm` and `ge007.compat.wasm`. Their JS glue is the same
   except for the memory's `address: "i64"`, which is Emscripten's
   memory64 lowering. Pointers stay 64-bit in C, so the LP64 layouts don't
   change. The page picks a build with
   `WebAssembly.validate([0,97,115,109,1,0,0,0,5,3,1,4,0])` (a memory64
   memory section); `?compat=1` forces the 32-bit one.
2. **Touch on the web:** reuse `port/flat/window/flat_touch.cpp`, the C
   overlay already shared by Android and iOS, rather than GE32's HTML pad.
   In a menu, a tap points the front end's pointer there and chooses
   (`frontPanelPointer`, which the mouse and the VR laser already drive).
   It comes to the phone apps too. Plus iOS Safari's own needs: audio
   unlock, a home-screen web app for full screen, real viewport size,
   portrait.
3. The private code bug.
4. **Fit window (done):** Screen shape's third choice on a flat game
   (`port/include/gevr_screen_fit.h`, `ScreenFit`). The cap is 64:27, a 21:9
   monitor, under the 2.4 where the fork saw the game cull in view. On Dam at
   64:27 nothing is culled at the edges and the HUD keeps to the edges.
   Online it is just a wider view, as 16:9 already is.
   `tools/gevr_fit_playtest.py` plays it.
5. Boot into the game, then delete the launcher.
   - **Done: the boot.** Every platform boots to the title; the launcher opens
     only for what still needs it (`vr_launcher.cpp` launcherWanted): no
     good ROM, a restart back to it (`gevr_resume.h`, leaving an online
     match), a join waiting, a crash report to offer, a newer save on
     another device (the START save check, run at boot, asks only then), or
     `--launcher`. `port/tests/test_boot_straight.py` plays each.
   - **Done: Options.** The file select's top right (`front.c`,
     gevrOnOptions) opens the in-game panel, which at the title draws the
     launcher's tabs but Online (`vr_launcher.cpp` gevrOptionsDraw, the one
     page dispatch gevrOptionsPage both call). Options > Mods has the
     campaign and its hack ROMs (gevrCampaignCombo, gevrCampaignsTick,
     shared with the START row).
   - **Done: Restart Game.** The texture pack, the campaign and Bean's
     Community Edition apply at a fresh boot (Bean and GE-X switch live).
     When one differs from the boot's, Options offers Restart now
     (`gevrRestartTo(GEVR_RESUME_OPTIONS)`); the new run opens at the file
     select with Options open.
   - Next: **the Online, Coop and Local folders** (mode select), on one
     online engine moved out of the launcher (its s_mp state, lobby
     commands, host, join, list, Quick Play, LAN, voice permission), then
     ?join/?watch and pending joins into the game.
   - Then delete the launcher frame (what remains: Add your ROM and the
     save check's question), rename the rest of `vr_launcher.cpp`.
   - Not yet in the game: the unranked warning at START (ghost race, the
     speedrun timer), the failed-campaign note, the crash report offer.
6. Custom characters and photos.
7. **Sync on the web** (owner, 2026-12-03: every platform has the same
   features): the cross-platform sync's Google Drive, which the web build
   lacks (`gevr_sync.h` stubs it out), with a browser transport.

## GE32 reference (play.ge32.net, read 2026-12-03)

- Touch is an HTML pad presented as a standard gamepad in slot 3.
  - Left half: move stick. Right half: look stick, inverted. FIRE also
    aims by dragging.
  - In a menu, a tap sends `mousemove` to the point, then A 250 ms later.
- Networking runs over WebSockets in a worker (`net-worker.js`); ours is
  WebRTC, which Safari has.
- Their memory is 2.5 GB initial and 4 GB max. Ours is 512 MB growing to
  1.28 GB.
