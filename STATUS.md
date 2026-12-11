# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (the 0.6.0 batch's day-by-day log, t3/mobile-safari-touch-support
from 0.5.34 to the release, is [status-2026-12-10](docs/archive/status-2026-12-10.md));
features keep their own notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.0 (versionCode 148, protocol 32), 2026-12-10, tag on
ff695cdc ([notes](docs/releases/v0.6.0.md)), main fast-forwarded to the batch
branch t3/mobile-safari-touch-support. Does not play online with 0.5.34.
- **New:** Safari and touch on play.goldeneyevr.com; the launcher inside the
  game's menus (docs/in-game-launcher.md); Practice, Gun Game, Oddjob Hats,
  Catch Oddjob, Capture the Flag, Search and Destroy; Your House on the Quest 3
  (docs/house-mixed-reality.md); Horde buy prompts, PvE radar, watch/play
  mid-run; Head/Outfit, photo faces, ten saved faces; bot looks,
  personalities, names, thrown and launched weapons; match music, balanced
  teams, Host Options, kill feed, late-join notice, the host watching;
  push-to-talk; couch co-op watches (#399); the Apple Watch companion
  (docs/apple-watch.md); the unsupported Quest 1 APK (#403); the Diorama board.
- **Review before release:** two Gemini code reviews since 0.5.34, every
  finding fixed or ruled out. Among them: net_ice peers as shared_ptr (a browser
  player leaving could crash the host; ASan test), host migration prefers a
  native player and a browser host switches the lobby to WebRTC (lobby service
  `transport` on heartbeats; owner's picks), a resumed lobby never listed
  in_progress with one player, a migrated host never writes the local house save,
  the house reach checked on unpack and at the source, co-op guards' mission
  equips (Doak's decoder) and collected held objects replicated (test_coop_equip,
  keydrop scenario), photo seats dropped with their face file.
- **Gates (6a5bb621, the bump's code):** suite 309/314 on Windows with every
  ROM (test_frame_timing and test_hand_reload fail at 0.5.34 too; test_house_rooms
  flakes about 1 in 3 there too; test_bot_face_play and test_bot_personality_play
  failed under the suite's load and passed twice each alone), WSL 20/20, Java
  (quest, mobile, frame, quest1), the Release web build, the server and visionOS
  links, the co-op play test and all 15 scenarios (guardaim failed once with one
  guard in view, passed twice after), Quest 3 smoke test of the release APK
  (Dam, 120/120 fps, no errors). 10 downloads from ff695cdc, digests checked;
  symbols on the reports repo.
- **TestFlight:** visionOS 33 and tvOS 20 from the tag; iOS 158 from cd25e52a
  (same game code; the iOS archive needed the signing fix below).
- **Deployed:** lobby service (goldeneyevr.com a382f19, the spectators/scenario/
  transport fields), the site's Quest 1 button, the play page from the tag.
- **Closed as MrSco:** #399, #400, #403, #408, #410, reports #58 (#401, #396,
  #397 earlier). #404 stays open for the watch detonator glowing with dynamic lights.
- **Release trap:** the iOS archive gave the app's App Store profile to the Apple
  Watch app and widgets too, and that profile predated HealthKit. Three App Store
  profiles now ("GoldenEye VR iOS App Store", "... Watch App Store", "... Watch
  Widgets App Store", made with the team ASC key); project.yml gives each target its
  own (tools/build_ios.sh); the private mac_release.sh passes them.

**Next numbers:** versionCode 149, TestFlight iOS 159 / visionOS 34 / tvOS 21.

**v0.6.1 batch (branch t3/prepare-v0-6-1-release, from main 73ebc841):**
- In: #411 (dynamic lights only on guns; watch detonator glow, #404), #413
  (#405 outfits + Hands row; changes the lobby look bytes: bump the protocol to 33).
- Sync launches no longer hold the start (owner asked 2026-12-11): iCloud's first
  sync looks beside the game and decides the next launch (1cf699d8; was up to 17 s
  each launch while iCloud was unreachable); Drive's launch reads have an 8 s
  budget (1448fb17). Still one sync per Apple device. Needs a signed iCloud build
  on a device: a new device's first and second launch.
- Watch theme (owner 2026-12-11: no speaker, no music on the v0.6.0 watch):
  Pause music was off by default and the theme was asked for only in a level
  (a minute to render, so short missions never brought it; the owner's watch
  got it at 11:39 once on long enough). Now on by default, muted in a game,
  80% (58ca7c0e), and asked for at the game's menus too (idle state carries
  musicHash; test_companion_menu_music). Settings is now a short menu of
  screens with Link + "From the game" (each asset Here/Coming/Not yet) on it.
  Watch app compiles, Settings shot on the Ultra sim; device unchecked.
- #418 / report 26c5e098 (v0.6.0 PC crash hosting co-op online from the folder):
  the folder update jumped to Hosting before the folders had matrices and the
  draw read a stale render_pos (matrix_4x4_copy in constructor_menu05). Fixed in
  3fbc9455; test_online_folder s crashes the same way without it (render_pos now
  zeroed, so the old order fails every time, not by luck).
- Waiting: the mod system (draft #331, branch mod-system, 159 commits) when its
  thread finishes; #412 (ROM hack converter) and #366 (pack hands, conflicting)
  target mod-system and come with it. So does t3/rom-hack-packs (ROM hack packs,
  6 commits on top of all of mod-system, local in its thread's worktree; it
  calls gevr_modpack.c): owner 2026-12-11 chose to wait and merge it with the
  mod system, not take it alone.
- Reports (2026-12-11): all open reports triaged and closed; none from v0.6.0 yet.
  The 0.5.34 PC VR silent ends (SteamVR, VDXR, all in the launcher) fit the
  passthrough recursion (eeef352c); #62/#63 died after taking a match over through
  the internet link, likely the net_ice freed-peer write (508a55b2). New guard:
  test_coop_host_leave (host killed mid-mission and at the briefing: passes on 0.6.0).

**Needs the headset (not checked before release):** the room depth test for
opaque walls and guards in Your House (afecb943) and the depth-occlusion portal
mark (072c29ac); the scope's furniture over passthrough; the host's house
Diorama; window spawns with no glass effect; the owner's real Meta-button
recenter in Your House; an online house round with the PC joiner on this build.

**In the v0.6.1 batch, #411 (t3/watch-detonator-dyna-lights):** #404's last item. The detonator
glowed like a muzzle with Dynamic lights On: the game fires it through the guns'
path, and the lights lit every item they did not list. Now only guns light
(gevr_dlights.c gevrDlightGunKind, a ROM hack's item as the item it behaves as).
Tests: test_dlight.py (every item), test_detonator_light_play.py (PC, Facility:
detonator +0.02 room brightness vs the PP7's +53; the old rule gave +54.7).
Cheat hook "dlstat". Quest build not run; flat PC only.

**In the v0.6.1 batch, #413 (t3/review-issue-405-v060):** #405, Bond's
mission outfits and selectable hands (docs/in-game-launcher.md step 6, owner's
picks 2026-12-11: Dab's sleeve table plus ours, the look dresses solo Bond as
Dab's Customize Character does, sleeves follow the outfit flat too). Outfits 34-37
add Bond's Boiler Suit, Suit, Parka, Jungle; FACE's Hands row (Auto or a sleeve)
is saved per seat and face, and travels online as the lobby slot's third look
byte (**protocol change: the next release bumps it**). Tests: test_look,
test_look_own (solo look, Dam's own Bond, Bond's jungle outfit, Hands), test_look_sync
(boiler suit + jungle hands on both copies), the sleeve unit test, net core and
photos; look/face/photo/multiplayer suite 20/20 (test_bot_face_play flaked once
under load, passed alone). test_protocol had expected protocol 31 since the 0.6.0
bump: fixed. Needs the headset: each sleeve in VR, the watch arm's.

**Open after 0.6.0:**
- The owner's own house scans fail two tests at 0.5.34's batch base too:
  owner-2026-12-03 (house_pads_native: pads walkable between, not linked, floor
  -3.34) and owner-2026-12-08 (house_stan_native.c:1078 found == tried). Newer
  scans pass. Scans stay in goldeneye-vr-tools/house (private).
- test_house_rooms flakes (a guard slow to reach the kitchen); test_frame_timing
  and test_hand_reload need their fixture names.
- Perf question for the owner: the MR clip discards are in every multiview
  program since 0.5.34, which may cost LRZ on the Quest; measure before changing.
- Owner questions from the 12-10 round: a far short prompt in Horde, split
  screen's shared top line for a watching seat, the green label with the board
  hidden, a bot's Look grid, BOTS' All rows.
- From before: solo and spectator pick figures with different pointer code; high
  refresh's staged ring on a browser/device; the split-view watch text slightly
  wider than the dial; the mod system (#292, unmerged branches); bolts on the
  meshes; the iCloud dev profiles (INVALID since Push); Bean throat gaps; the
  round-at-a-time Bean reloads; local guests online; true drop-in mid-match;
  #405's per-character arms (new models; not planned).

## Platforms (docs/pc-platforms.md, docs/mobile-platforms.md)

- **Quest** (main target): `quest` flavor, com.gevr.port; Quest 1 unsupported
  (`quest1` flavor, its own -quest1.apk download).
- **Windows:** GoldenEyeVR.exe (flat) and GoldenEyeVR-VR.exe (OpenXR: Link,
  Virtual Desktop/VDXR, SteamVR), user-tested over Virtual Desktop.
- **Browser:** play.goldeneyevr.com (Chrome, Edge, Firefox, Safari incl. iPhone
  and iPad, touch controls); no Apple Watch.
- **Apple:** iPhone/iPad (+ Apple Watch companion) and Apple TV (IPA downloads,
  TestFlight with iCloud), Vision Pro native (TestFlight only, personal team).
- **Experimental, untested on real hardware:** Linux (flat checked in WSLg),
  Android phone (`mobile` flavor), Steam Frame (`frame` flavor).
- **Dedicated servers:** Linux x86-64 and ARM64 tarballs, one-line setup
  (tools/gevr-server-setup.sh/.ps1); must match the clients' protocol.

## Help wanted

- Two headsets: voice in a real round, force pull online, co-op guards'
  grenades and rockets, Horde co-op (revives, late join, host loss), CTF and
  Search and Destroy with real players.
- Real hardware: an Android phone, a Steam Frame, Linux with a headset, an
  iPad, Quest Link, SteamVR with other headsets, a Quest 2 room Diorama, a Quest 1.
- Couch play with real pads; trigger feedback on Xbox and DualSense pads.

## Known issues

- Your House needs a Quest 3 room scan; odd houses may still confuse the guards.
- Force pull online: pool guns and grenades are each headset's copy.
- The Worker answers any failed Discord call with 401 (an outage unlinks).
- gevr_player.json sits in external app storage on Android.
- SteamVR through Virtual Desktop: the left Menu tap also opens SteamVR's
  dashboard; no curved screen there.
- iOS: no Steam Audio, no LAN discovery, the panel's "Close the game" closes the app.
- Older: #216, #164, #161-#163, #95, bots on a client, #88 at 5+ headsets,
  Runway autoguns after a timed mine, #30 water lines, #85 Egypt door.

## What it is

Native port of n64decomp/007 with Perfect Dark VR's port layer and GEVR PC
presentation, one codebase for the Quest, PC (flat and VR), browser, Android,
Apple platforms and the Steam Frame; the player supplies an owned NTSC-U ROM.
Releases reach players through the in-game updaters, SideQuest and
goldeneyevr.com (own repository). Solo stereo VR and a flat or curved screen;
multiplayer to eight (bots, co-op and Horde to four, internet lobbies, voice,
host migration, dedicated servers, Friends, spectators). README.md and
MULTIPLAYER.md describe it all.

## How to work on it

- Build (Quest): android/gradlew.bat assembleQuestRelease with
  JAVA_HOME=C:/Program Files/Java/jdk-20; signing from gitignored
  android/keystore.properties and the .jks. PC: `python tools/build_pc.py`.
  Web: `tools/build_web.ps1 -BuildDir build\web-release -BuildType Release`.
- Tests: `python tools/gevr_run_tests.py` before merging anything into a
  batch, and build the web game (the tests never link it). Java: gradlew
  testQuestReleaseUnitTest testMobileReleaseUnitTest testFrameReleaseUnitTest
  testQuest1ReleaseUnitTest. Server gate: tools/gevr_server_test.sh ROM BIN in WSL.
  The runner builds into goldeneye-vr-builds/<hash>; a GEVR_PC_BUILD override
  must point at a build of the same commit. Never build or run the suite while
  the user plays.
- Release: the private release scripts (goldeneye-vr-tools/release, README
  order); every download from the tagged bump commit with a clean build id;
  notes list each file's SHA-256 (the server setup reads them); symbols to the
  reports repo's `symbols` release; a protocol bump redeploys the play page.
- A batch is one branch; a new branch gets its own worktree. The user reviews
  in the headset and says merge. Prefer Dab's Mod, GEVR PC and Perfect Dark VR
  precedents.
- Mixed line endings (* -text): keep each file's endings (msys `sed -i`
  strips CRs); compare `git diff --stat` with `--ignore-cr-at-eol`.
- Code: src/ game; port/src platform/input/audio/net; port/vr OpenXR,
  menus, MR; port/pc PC services; port/flat flat window and touch;
  port/web browser; port/ios, port/watchos, port/visionos; port/server headless
  stand-ins; port/fast3d renderer; android/ Java; tools/ scripts.
