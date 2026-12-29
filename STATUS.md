# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.8 (versionCode 156, protocol 37: plays with v0.6.7, servers need no
update), 2026-12-29, tag on 411f4537 ([notes](docs/releases/v0.6.8.md); the batch's log:
[status-2026-12-28](docs/archive/status-2026-12-28.md)).
- **In it:** every lobby is folder pages, for one player or four, and Open and LAN Games a
  table with pings (#447; [lobby](docs/match-lobby.md), [menus](docs/in-game-launcher.md));
  GoldenEye's crosshair on every menu page, Menu sounds, 144 Hz on Quest 3 (120 with Bean);
  co-op keys named and everyone's (#446; [co-op](docs/issue-94-coop.md)); Dam drawn from its
  island (#448, gevr_viewroom.c); the Steam Frame's ROM from Downloads (#445;
  [platforms](docs/pc-platforms.md)); a guest that froze returns to its host, slow loads are
  waited for; pad taps survive a stutter; loading screens in the Screen shape.
- **Threads:** in play the game's thread asks nothing of the drive: logs (gevr_log.c), control
  files (gevrControlOpen, gevr_control.c), saves (gevrSaveSoon) and XBLA files
  (gevr_bean_ahead.c) have threads of their own. Use them for new code
  (test_game_thread_files.py).
- **Validation:** the full list on 1bc740f7 (only tests, README and the version number changed
  since): Linux 424 of 424, the server gate, 252 Java tests, the web and Apple builds; Windows
  437 passed, 2 failed, both the tests' own and fixed (test_coop_tracers_play passes again;
  test_skin_shader is Linux's). All 17 co-op scenarios (latejoin on a second run: the Mac's
  drive stood still as the first one quit). Quest 3 smoke test of the
  tagged APK: Dam in stereo with XBLA art, 118 to 121 fps, no crash.
- **Not checked:** a real Steam Frame or Apple TV; co-op with a second real device; pings of a
  real listed game; an Xbox pad's trigger taps on Windows; PC VR in a headset.
- **TestFlight uploads:** iOS 166, visionOS 41, tvOS 28.
- **Browser game:** play.goldeneyevr.com runs v0.6.8, from the tag.

**Next numbers:** versionCode 157, TestFlight iOS 167 / visionOS 42 / tvOS 29.

**Known and left from it:** a guest whose own network is out over 10 s, its game running on, has a
second host elected, and a host that stands still over 10 s is replaced; a browser's pad and a
headset's controllers cannot tell of a tap inside a stop; an XBLA model the level did not load and
nobody picked (Horde's later guards) is still read as it appears; an item a ROM hack made of a
gadget's number is every player's in co-op, as the gadget is; one Linux test copy crashed in malloc a second after the file select
came up with XBLA art (not seen again in 140 checked runs; the next logs its registers, crash.c). A quit
that waits over 5 s for a slow drive logs the watchdog's "no retrace" (turn it off as the game shuts
down, main.c).
In Bean's art the far end of Dam's lake is open sea: the release left GoldenEye's cliff there out
(room 31), and so do we.

**Next batch:** the mod-system branch's NET_MSG 76/77 clash
with PLAYER_DROP / COOP_WOUND (renumber when merged); Floating follow-ups
(left-hand gun first-person, GE-X side view, static hand pose); guards'
bullet sparks and ricochets on co-op clients (host only); a bot's shot passed
through the host player up close on the host in test_online_tracers_play
(maybe its invincible cheat; unverified); GE-X short sleeve; N64 mip LOD.
(found testing 0.6.7) a frame past ~117 ms steps the game 1 tick, not up to 4 (gevr_engine_shim.c's
nextRetraceUs reset, as from the start): below about 8 fps the game runs slower than it must.
Intel Chrome translated on Windows on Arm hung in the browser tests when a page running the
game closed or reloaded (Arm Edge and Linux Chrome do not); the page ends no worker threads as
it unloads, which may help. A gameplay feature is tested with player 2 as well.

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
