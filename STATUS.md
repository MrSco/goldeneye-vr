# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (0.6.0's batch log is
[status-2026-12-10](docs/archive/status-2026-12-10.md)); features keep their own
notes. No game data is shipped; building publishes nothing.

**Release:** v0.6.7 (versionCode 155, protocol 37: plays with v0.6.6, servers need no
update), 2026-12-25, tag on 361dc5c6 ([notes](docs/releases/v0.6.7.md)).
- **In it:** a hotfix. The Dam speedboat drives with keys, a gamepad and a finger (#442).
  Couch co-op (#443): each device plays its own player whatever was rebound; a player who
  is down cannot act and does not hold the other; sounds for every player at the screen;
  player 2 drives the tank, buys in Horde, skips the intro; the START that joins opens no
  watch, and a new pad counts from the frame they join. Coop Campaign is a plain list with
  one Host Options page. The save is read at every start and an unreadable one is never
  written over. Slaps land in front; a dropped gun is taken while looking down (the level's
  own keep the original rule); a spectator drops no gun; bots with launchers back off and
  fire.
- **Validation:** the first release tested and built on the Mac mini. Every test of the
  full list has passed on Windows (Arm VM) and Linux, over several runs, but for ones a
  machine lacks the tools for, passed on another (test_skin_shader on Linux,
  test_quest1_flavor on the Mac). 17 co-op scenarios; the server gate (19 kills); 252 Java
  tests; four browser tests on the tag's build. Quest 3 smoke test of the tagged APK: Dam
  at 120 fps in stereo, 106 to 108 in the Diorama, no crash.
- **Not checked:** PC VR in a headset, couch co-op with real pads, the browser build on
  Windows from the tag (the one before it passed in Edge).
- **TestFlight uploads:** iOS 165, visionOS 40, tvOS 27.
- **Browser game:** play.goldeneyevr.com runs v0.6.7, from the tag.

**Next numbers:** versionCode 156, TestFlight iOS 166 / visionOS 41 / tvOS 28.

**The full suite on the branch below, 2026-12-28 (b7a9a936; since then only tests, their tools and a
test's log line changed):** Linux 411 passed, 4 failed; Windows 427 passed, 3 failed; all 17 co-op
scenarios; the server gate; 252 Java tests; the web, iOS, tvOS and visionOS apps build, and iOS and
tvOS start in their simulators. Each failure was the test's or its machine's and passes now;
test_skin_shader runs on Linux only (it needs WSL on Windows). The Linux VM's hidden screen was gone
for part of the run, so those 97 tests ran again. 63b46a9e is on the owner's Quest: menus, Dam in
stereo, no crash.

**#447 and report #100, on the same branch since then (2026-12-28; [notes](docs/in-game-launcher.md)):**
144 Hz on Quest 3 with the N64 and HD art, 120 with Bean; Menu sounds (Options > Audio) turns off
every menu's clicks; GoldenEye's crosshair is on every menu page, for the stick, the mouse, a finger
and the laser; Open Games and LAN Games are a table with a ping column. Internet pings come from the
lobby service (goldeneyevr.com a4ee4ba, deployed 2026-12-28, not pushed). Report #100 was no crash: a stop of 0.97 s on a Quest 2 as the folders came back after a
mission, the HD pack's 299 backdrop lines each a texture; now one picture (Quest 3: that frame 268 ms,
now 31). The full suite has not run since b7a9a936.

**Every lobby is folder pages (owner, 2026-12-28; [notes](docs/match-lobby.md)):** the pre-match lobby
was the pause window for one player and a half-screen folder each on a split screen; it is now laid out
and worked as Practice and Host a Game are, for one player or four, and the co-op party's Hosting page
is the same page. Enter is the START tab there; it chose the lit row in the old window. Escape goes back
on every folder page and closes the settings panel.

**The branch's code review (2026-12-28, three reviewers; the owner: "changes and code review first"),
fixed since:** a host or guest whose level loads slowly is waited for on both sides (a guest took its
host's long load for a departure and lost the match); a round starts without a guest gone quiet, whose
place is kept (it waited up to 35 s); a late joiner no longer finds what was taken before they came;
the Steam Frame's file access page opens on Android 11 and up; eight rows on the Controls page.
In the lobby: a watcher's pad works its pages (it could not leave them), a host who watches can ask to
play again, Kick is about the player it named, not whoever has their slot since, votes close with
START, volumes go down by a click too, Talk is on Sound, a page of a split screen takes no click meant
for another, no row's name or hint is cut. The fixes were reviewed again and corrected: a guest whose
own computer stood still goes back to its host; the last items of a crate stay when one is taken; a file
list the Frame shows in part asks for the rest; a row is refused only if it, not its page, has changed
since it was drawn; a vote sent before the match was loaded does not count in it. test_slow_host_load_play.py, test_round_goes_on_play.py and
test_lobby_pages_play.py play it. Known and left: a guest whose own network is out over 10 s, its game
running on, still has a second host elected.
e55fda89 is on the owner's Quest: the lobby's pages, a match started from them, and Dam's island each
way, no crash (quest_lobby_island.sh). In Bean's art the far end of Dam's lake is open sea under the
sky behind the mountains: the release left GoldenEye's cliff there out (room 31), and so do we.

**#448:** from Dam's island only the island was drawn, there and on the way back: a room no portal leads
out of is looked out of from the room that sees it now (gevr_viewroom.c; Dam 81, Depot 87 and 88 are the
only ones). test_dam_boat_play.py checks the picture out, there and back; 0.6.7 fails it.

**On t3/fix-coop-controls-ammo (local, not pushed), from the owner's Quest + Apple TV co-op
test of 2026-12-26:** a guest whose host stops hosting is no longer stuck on "Joining"
(gevr_coop_playtest.py --scenario hoststops); X on a flat game's pad is Previous weapon; a pad's
left stick moves a crosshair on the panel and the folder's rows; one d-pad tap is one step of a
slider's number; a gun put away gives its magazine to the hand that draws it next (hand reload).
Played on the PC build, the reload on the Quest (0.6.7 fails it, this passes); the tvOS
simulator app builds. #446: keys, cards and mission items have their names in co-op and can be
chosen (Aztec could not be finished), and one anyone takes is everyone's (Bunker II's safe takes
two keys; [notes](docs/issue-94-coop.md)). #445: the Steam Frame's launcher lists ROMs from the Frame's Downloads or
beside the APK (its system file window opens out of sight; [notes](docs/pc-platforms.md)): seen on
an Android 11 emulator given Lepton's grant, not on a Frame. The headset's loading screens have the
Screen shape's 16:9 as the menus and cutscenes do (were 4:3), and so has a cutscene's or the
watch's first frame out of stereo play (seen on the Quest). Three weak spots the full suite showed,
fixed 2026-12-27: (1) a pad's tap inside a stutter is a press, each of two quick ones too
(input.c, `struct taps`); (2) a guest whose own game stands still goes back to its host instead of
hosting a second match (net_core.c netReturnToHost, scenario `gueststall`); (3) in play the game's
thread asks nothing of the drive: logs (gevr_log.c), control files (gevr_control.c, use
`gevrControlOpen` for a new one), saves (vr_settings.cpp gevrSaveSoon) and XBLA files
(gevr_bean_ahead.c) have threads of their own, and Oddjob's hat mod is looked for only as a level
loads; each press for another gun counts while one's file is awaited; test_game_thread_files.py
plays it on a drive that takes 1.5 s an answer. A closed window says goodbye in a match, as Quit
does. Found by the same suite: a Windows host heard a player rejoin late or never while it still
sent to the address they had left (each closed port's answer hid a packet; gevr_udp.h, for every
UDP socket), and an Apple device hosting on the local network never read its guests
(external/enet.h); test_net_dead_port.py plays both. A full texture cache no longer drops a
picture still in use (gfx_texture_cache_evict); the watch's Controls page has B / Y (Action) and V
(View) again; a thrown grenade, knife or mine no longer writes past a variable. Open: one Linux
test copy crashed in malloc a second after the file select came up with XBLA art (2026-12-28), a
free block's four bytes overwritten; 140 checked runs since found nothing, 45 play tests with the
memory checker only the grenade's write and a room's unpacking a byte past its block (both fixed),
and the next such crash
logs its registers (crash.c). Known: a host that stands still over 10 s is still replaced; a browser's pad
and a headset's controllers cannot tell of a tap inside a stop; an XBLA model the level did not load
and nobody picked (Horde's later guards) is still read as it appears. Owed: a real Apple TV; co-op
with a second real device on this build; a Steam Frame; an Xbox pad's trigger taps on Windows.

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
