# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.4 (versionCode 152, protocol 35), 2026-12-18, tag on
9778a2d3 ([notes](docs/releases/v0.6.4.md)). Update all players and servers.
- **Campaigns:** import IPS, BPS, xdelta, patched ROMs or ZIP files in Options
  > Mods > Campaigns. Quest and PC also support RAR and 7z. Select a variant
  in multi-file archives. Matching built-in releases share their original
  saves. Community campaigns have separate saves and co-op content checks.
- **Validation:** the full suites passed on the backport before archive
  support (340 Windows and 333 Linux, including reruns). The release passed
  14 targeted Windows checks, pack co-op and runtime, all 14 co-op scenarios
  (leave rerun), 20 WSL checks, the server gate, web Release and four Android
  unit test tasks. Earlier Quest 3 testing covered two ZIP patches. The
  tagged APK, RAR and 7z on headset and two-headset co-op remain untested.
- **TestFlight uploads:** iOS 162, visionOS 37, tvOS 24.

**Next numbers:** versionCode 153, TestFlight iOS 163 / visionOS 38 / tvOS 25.

**Unreleased batch** (t3/review-discussion-suggestions, 2026-12-19, not
pushed): #423 Character IK overhaul + optional Floating arms (RemoteVrArms,
off) with networked grip/trigger; #409 GEVR MENU watch row, paused teammates
play the watch animation, drop weapon (host rule, G/R3/touch/wheel/Grip+B);
#440 bezel painter's order + gadget test vs GLideN64 (LOD off); community-hack
"hack data" quits to vanilla once with a GitHub-issue modal and sends no crash
report ("hack note" lines play on) -- imported packs only: vanilla and the
built-in campaigns (GF64, TND64, Mirror, Mario, Bean/GE-X/CE) stop and report as
v0.6.4; hack campaigns offer only maps their cartridge has a setup for, start pads
and doors on no floor are left out (15 v0.6.4 Practice crashes in GF64/TND64/Mirror;
test_campaign_level_sweep plays every stage and map of every campaign and art set);
audit fixes: R3 no drop on headsets, drop defaults yield to bound keys, PLAYER_STATE
headroom, langGet NULL again, lost CRs restored; Store/RickrollEye/Tower/Mario fixes;
EEPROM save via MoveFileEx on Windows; script "wait <text>", fair port lock;
Bean watch laser/detonator pressing hand rebuilt in Blender (three loose
pieces joined, knuckles, release skin; also Floating arms' Bean point); file select keeps the cartridge's 30 s
attract timeout, but pointer, VR controller (laser, buttons, movement), mouse, keys and touch count as activity, and it
waits under its open Options panel (pawps: folder theme cut to the intro music; head pose doesn't count; every menu
idled 70 s in both art sets, the theme never falls through). Full suite
2026-12-20: Windows 369/371 then fixed (Horde door prop, server hook); Linux
356/362 then fixed (misaligned bank item, crash-handler note, gradlew +x, a
texpack quit hang on glibc, gadget test waits for the intro); open: Linux
llvmpipe (software GL) drops the HD bezel ring on the in-hand watch laser /
detonator (GPU Mesa, Windows and Quest fine; agent on it). Headset 2026-12-20:
Game Options 9 rows fit, HD bezel clean in VR; drop chord and hack modal not
injectable on device (PC-tested). Owed: protocol bump to 36 at release. Follow-ups: GE-X short
sleeve in Floating arms (plan in raPrepareGexHand), N64 mip LOD decision.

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
