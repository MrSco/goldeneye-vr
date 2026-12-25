# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.6 (versionCode 154, protocol 37), 2026-12-23, tag on
c351da79 ([notes](docs/releases/v0.6.6.md)). Update all players and servers.
- **In it:** Diorama figures on the game's own ragdoll (held, thrown, stood,
  they get up; the level on the table is solid); the Diorama in online co-op and
  Horde, where a pluck is a copy that fights in the room and never touches the
  match (gevr_toys.c), and on every flat build (V, or right stick click held);
  Diorama missions earn no achievements, cheats or best times (gevr_diorama.c;
  docs/mixed-reality.md); the watch's Controls page shows a 360 pad or the
  keyboard and mouse; the XBLA watch's lit dial and floor shade (#441) and intro
  fog as the release; co-op guests hear every guard shot, cry and fall
  (docs/issue-94-coop.md); a dropped gun keeps its rounds; every shot shows to a
  machine that draws slower than the shooter (net_fire_rule.h); update dialog and
  Options dot; the game's own file list on the Quest 1 (#403) and in PC VR; the
  updater's signer check on Android 9/10 (reports #95: those players install
  0.6.6 by hand once).
- **Validation:** full suites on a44eb43b, Windows 408 of 413, Linux 393 of 399:
  two real faults fixed after (lost single shots online; the Apple Watch got no
  controller with a gamepad connected), two stale tests updated, and three timing
  misses (test_watch_bean_face_play, test_blood_spurts, test_spectate_out) passed
  3 of 3 alone: the PC was in use, cause not proven. Then 89 of 89 online tests,
  16 co-op play runs, server and Vision Pro links, the release server gate (22
  kills). Quest 3 smoke test of the tagged APK: Dam at 120 fps in stereo, 106 to
  113 in the Diorama by table size (as before the batch), Horde hosted with the
  room scan loaded (the last build crashed there). Owner OK on the Quest
  2026-12-23, before the final review's fixes.
- **Not checked:** the PC build by the owner, a real gamepad, PC VR's file list in
  a real headset, a real Quest 1.
- **TestFlight uploads:** iOS 164, visionOS 39, tvOS 26.

**Next numbers:** versionCode 155, TestFlight iOS 165 / visionOS 40 / tvOS 27.

**Waiting for 0.6.7** (the owner says when; branch t3/prepare-release-0-6-6,
protocol unchanged; close #442 and #443 then):
- The Dam speedboat drives with keys, a gamepad and a finger (#442).
- Couch co-op (#443): each device plays its own player whatever was rebound; a
  player who is down cannot act and does not hold the other; slaps land in front;
  every player at the screen is measured for sounds; a dropped gun is taken while
  looking down (the level's own keep the original rule); the save's options and
  missions are read at every start; leaving a party comes back to Coop Campaign;
  player 2 drives the tank, buys in Horde and skips the intro. YOU ARE DOWN in the downed player's view alone: checked by eye.
- Coop Campaign is a plain list (On This Screen, Host Online, Open Games, Join with
  a Code, Your Name): no Play: switch, one Host Options page. A page that comes up
  under a still pointer keeps the band on its own row.
- From the review of the batch: a spectator drops no gun; down or watching, no walk
  in the Diorama and no weapon change queued; an old ini's third and fourth pad
  buttons kept; offline split screen's empty seats hear nothing; who takes a leaver's
  slot is not in their tank; an unreadable save is never written over.
- From its second round: a downed headset changes no weapon and nobody down crouches;
  a driver who drops out leaves the tank its shells; an unreadable save is waited for
  and read again at the file select; Host Online keeps Host a Game's own mode; the last
  guest gone, player 1 keeps their device and the leaver's START joins again.
- The START that joins a co-op game, or chooses the character there, no longer opens
  that player's watch too (they stood still; padjoin in gevr_coop_playtest.py holds it).
- A new player's pad counts from the frame they join: an empty online seat read as a pad at
  rest, so joy.c saw theirs only at its next 120th poll, up to 2 s on, and their first presses
  (choosing the character) were lost. test_couch_second_player_play presses A at once.
- Bots with a rocket or grenade launcher back off and fire (they stood still).
- A gameplay feature is tested with player 2 as well: test_couch_kbm_play,
  test_couch_second_player_play (17 of their checks fail on v0.6.6).

**Next batch:** the mod-system branch's NET_MSG 76/77 clash
with PLAYER_DROP / COOP_WOUND (renumber when merged); Floating follow-ups
(left-hand gun first-person, GE-X side view, static hand pose); guards'
bullet sparks and ricochets on co-op clients (host only); a bot's shot passed
through the host player up close on the host in test_online_tracers_play
(maybe its invincible cheat; unverified); GE-X short sleeve; N64 mip LOD.
(found testing 0.6.7) a frame past ~117 ms steps the game 1 tick, not up to 4 (gevr_engine_shim.c's
nextRetraceUs reset, as from the start): below about 8 fps the game runs slower than it must.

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
- test_house_rooms times guards by wall clock; the kitchen-corner spot
  (0af0685a) passed 5 of 5 and two suites, but game ticks would be sturdier.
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
  JAVA_HOME=C:/Program Files/Eclipse Adoptium/jdk-17.0.21.10002-hotspot; signing from gitignored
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
