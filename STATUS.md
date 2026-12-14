# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.1 (versionCode 149, protocol 33), 2026-12-12, tag on
52f17bab ([notes](docs/releases/v0.6.1.md)), main fast-forwarded to the batch
branch t3/prepare-v0-6-1-release (PR #419, with #411 and #413). Does not play
online with 0.6.0.
- **In:** Bond's mission outfits and the Face page's Hands row (#405, #413:
  the lobby slot's third look byte, hence protocol 33); dynamic lights only on
  guns (#404, #411); the #418 crash hosting co-op from the save folders
  (3fbc9455; reports 78 and 79 were the same crash, on PC and Quest 3); launch
  syncs no longer hold the start (iCloud decides the next launch, with a
  first-device claim keyed to the iCloud account; Drive has a whole-request
  8 s budget on every HTTP backend); the Apple Watch theme on by default and
  fetched at the menus, the theme's file carrying its hash, Settings as a menu
  of screens; #416's fixes that don't need the mod system (a9f65ec7).
- **Not in 0.6.1 (owner 2026-12-11):** the mod system (draft #331, branch
  mod-system), #412 and #366 (they target it), and t3/rom-hack-packs (#417,
  needs gevr_modpack.c) go out together in a later release.
- **Review:** gpt-6.3-astra code review of the batch, 4 findings: the protocol
  bump (done at the bump), the iCloud first-device race (37687aec), Drive's
  trickling answers (f18d663b, test_sync_drive trickle step), the watch theme
  stored under the wrong hash (f488294a).
- **Gates:** Windows suite with every ROM, each failure fixed (634c54ed,
  79782375) or passing alone (two clashed with another session's games) except
  test_house_rooms (below); WSL 20/20; Java (quest, mobile, frame, quest1); the
  Release web build and its browser tests; the server and visionOS links; the
  co-op play test and all scenarios; test_multiplayer and test_look_sync after
  the bump; Quest 3 smoke test of the release APK (Dam, 115-120/120 fps, no
  errors). 10 downloads from 52f17bab, digests checked; symbols on the reports repo.
- **TestFlight:** iOS 159, visionOS 34, tvOS 21, all from the tag.
- **Deployed:** the play page with the tag's game (protocol 33, both wasm builds),
  on the website-overhaul thread's launch page that was live since 12-11 23:55.
  Trap: goldeneyevr.com main's play/stage.mjs still lacks the gevr-compat files
  (only in the overhaul worktree, uncommitted); staging from main drops Safari's
  build (it happened once today, redeployed within minutes).
- **Closed as MrSco:** #404, #405, #418, reports #78 and #79.

**Next numbers:** versionCode 150, TestFlight iOS 160 / visionOS 35 / tvOS 22.

**In progress:** achievements (owner 2026-12-13; branch claude/elegant-ptolemy-uvm47u,
[docs/achievements.md](docs/achievements.md)): the Xbox release's 55 in our words
plus 5 VR extras, kept in goldeneye-vr.ini, the panel's page and a picture. Built
on Linux with its tests; not yet played on a device (the doc's checklist).

**Owed on devices (not checked before release):** a signed iCloud build on two
devices (a new device's first and second launch, the first-device claim); the
new watch build on a real Apple Watch (theme at the menus, Settings screens);
each #405 sleeve in VR and the watch arm's; Dynamic lights on the Quest. From
0.6.0: the room depth test for opaque walls and guards in Your House (afecb943)
and the depth-occlusion portal mark (072c29ac); the scope's furniture over
passthrough; the host's house Diorama; window spawns with no glass effect; the
owner's real Meta-button recenter in Your House; an online house round with the
PC joiner.

**Open:**
- test_house_rooms flakes: 1 pass in 4 runs on 2026-12-11/12, failing a
  different way each time, even with the PC quiet. It times guards by wall
  clock; move it to game ticks.
- The owner's own house scans fail two tests at 0.5.34's batch base too:
  owner-2026-12-03 (house_pads_native: pads walkable between, not linked, floor
  -3.34) and owner-2026-12-08 (house_stan_native.c:1078 found == tried). Newer
  scans pass. Scans stay in goldeneye-vr-tools/house (private).
- Perf question for the owner: the MR clip discards are in every multiview
  program since 0.5.34, which may cost LRZ on the Quest; measure before changing.
- Owner questions from the 12-10 round: a far short prompt in Horde, split
  screen's shared top line for a watching seat, the green label with the board
  hidden, a bot's Look grid, BOTS' All rows.
- From before: solo and spectator pick figures with different pointer code; high
  refresh's staged ring on a browser/device; the split-view watch text slightly
  wider than the dial; bolts on the meshes; the iCloud dev profiles (INVALID
  since Push); Bean throat gaps; the round-at-a-time Bean reloads; local guests
  online; true drop-in mid-match; #405's per-character arms (new models; not planned).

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
