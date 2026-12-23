# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.5 (versionCode 153, protocol 36), 2026-12-21, tag on
38e3fdea ([notes](docs/releases/v0.6.5.md)). Update all players and servers.
- **In it:** drop weapon in Co-op/Horde (#409, host rule on by default, G / R3
  flat / touch DROP / wheel B / Grip+B/Y); GEVR MENU watch row and paused
  teammates' watch animation (#409); Character IK rework and the optional
  Floating arms (RemoteVrArms, off), which draw another player's own
  first-person hands (#423); teammates', bots' and co-op guards' tracers online;
  Turok-style blood spurts and headshot neck pulses (host-confirmed in co-op);
  Back on the co-op Hosting page stops hosting; hack campaigns offer only their
  cartridge's maps (15 v0.6.4 Practice crashes); imported hacks quit to vanilla
  with a GitHub-issue modal and send no crash report (built-in campaigns still
  report); HD bezel painter's order (#440); Tower fixes (#439); file select
  attract timeout; Windows safe saves; Linux texpack quit hang.
- **Validation:** full suites on 3a0a9814 + 6383c418 (four tests the merges
  left stale): Linux 373/373, Windows every test (the 2 h run stopped at the
  r tests; the rest 97/97). Android unit tests (four flavors), server link
  (x86-64 + ARM64), Vision Pro app link, 13 co-op scenarios; release server
  gate (19 kills); Quest 3 smoke test of the tagged APK (Dam, 120 fps). Owner headset
  rounds 2026-12-20: drop, IK, tracers, Floating arms, Hosting Back, blood all
  OK; guard tracers on a Quest client not yet seen by the owner.
- **TestFlight uploads:** iOS 163, visionOS 38, tvOS 25.

**Next numbers:** versionCode 154, TestFlight iOS 164 / visionOS 39 / tvOS 26.

**0.6.6 batch (t3/prepare-release-0-6-6, unmerged):** Diorama figures on the
game's ragdoll (held, thrown, standing when set down gently, the level on the
table solid as drawn; docs/mixed-reality.md), the update dialog + Options dot.
Four-model code review 2026-12-21: every confirmed finding fixed with a test
(table collision follows Bond, square/Dollhouse clip, prop doubles, toy order,
furniture, spectator hands and grips, house in every online headset mode, held
fallback draw, wrist twist, table rooms/bounds, Ragdolls-off rebuilds). Then a
spectator's Diorama hands made the one pluck (vr_mr_pluck_input; gevr_spectator.c
keeps only trigger-follow, pull-to-face eyes, the board's busy hand). Second
review (Opus 5.6) fixed: the spectator's hands in house rounds and at the board,
co-op teammates' shots and aim at the Diorama, split screen's 360 pad. Owner
round 2026-12-22 OK; his reports fixed since: keyboard and mouse Controls page,
Bean's intro fog, watch still when shot in co-op, toys' gravity / pluck / going
with the map, the laser from the muzzle, the table's turn
zoomed out, Drop weapon's cut-off key. New the same day: the Diorama played on a
flat screen (Play > Diorama, all flat builds), no fog in any Diorama, Diorama
missions earn no achievements, cheats or best times (gevr_diorama.c), a dropped
figure gets up (gevr_ragdoll_rise.c), and online a pluck is a copy with its own
AI fighting in the room, nothing of it in the match (gevr_toys.c). Remote VR arms
hold through late packets (gevrPoseSample); the updater reads a download's signer on
Android 9/10 (reports #95: Quest 1 players must install 0.6.6 by hand once, say so in
the notes; then answer #95 and close #87-#94). The Quest 1 build lists files itself
(gevr_file_list_ui.h, every picker, a FACE photo's in the panel; #403's comment of 2026-12-20: its system file window
gave no ROM): checked on an Android 10 emulator (the storage rule) and on the owner's
Quest 3 by files/gevr_filelist.txt (the list, a first run's pick, a photo to the line-up), never on a Quest 1. PC VR has the
same list in place of Windows' dialog (docs/pc-platforms.md "File pickers in PC VR";
test_file_list_play): run on Monado's simulated headset, not yet in a real one. Owner round
2026-12-23 (PC host, Quest guest), fixed: a co-op guest heard only each guard's first shot, and
neither cries nor falls (docs/issue-94-coop.md); a downed player is told so until revived; the flat
Diorama has the aim line and says its controls. Then: a pad's Diorama controls and view switch
(right stick click held, V), a dropped gun came back empty with hand reload, others missed the last
round of a magazine, the Diorama's zoom/tilt and ScreenCurve were not read back at launch. Owner OK on the
Quest 2026-12-23 (PC build not tried by them). Final review (three reviewers over 78afb7a8..126d46a1) fixed: Horde
hosted or joined from a headset crashed at the load (the figures' room taken for the round's house), copies' guns from
the match's 30 slots, a spectator's table turning when the followed player died, a flat Diorama's shots drawn level by
the others, a PC guest's Controls page, V for a headset build's guest, PC VR's file list on a drive that is gone.

**Next batch:** t3/smooth-coop-guard-aim and t3/stairwell-ragdoll-collision
(done, not merged, ~500 lines); the mod-system branch's NET_MSG 76/77 clash
with PLAYER_DROP / COOP_WOUND (renumber when merged); Floating follow-ups
(left-hand gun first-person, GE-X side view, static hand pose); guards'
bullet sparks and ricochets on co-op clients (host only); a bot's shot passed
through the host player up close on the host in test_online_tracers_play
(maybe its invincible cheat; unverified); GE-X short sleeve; N64 mip LOD.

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
