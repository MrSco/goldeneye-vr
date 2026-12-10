# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (everything up to the 0.5.34 batch, v0.5.15 to v0.5.33 and
the unreleased branches of the time, is
[status-2026-12-03](docs/archive/status-2026-12-03.md)); features keep their
own notes. No game data is shipped; building publishes nothing.

**Release:** v0.5.34 (versionCode 147, protocol 31), 2026-12-03, tag on
66472b90 ([notes](docs/releases/v0.5.34.md)), batch PR #390. Does not play
online with 0.5.33. Closed #384, #385, #386, #389, #391, #392; #393 left open
for its item 3 (guards going braindead with players far apart, not reproduced).
- **Browser play** (#389): play.goldeneyevr.com, a Release web build of the
  tag (docs/web-platform.md). Crossplay both ways: every native build carries
  libdatachannel + Mbed TLS on the game's libjuice (GEVR_BROWSER_CROSSPLAY);
  invite links, Quick Play, spectating a public lobby.
- **Spectating everywhere** (docs/spectator.md): the Diorama of the arena on
  every screen, names, a standings board, follow, a player's eyes (on the
  virtual screen in a headset, never stereo: nausea), floors stepped by F /
  pad X / a short right-stick click, the arena's sound from the table. In a
  headset: point and trigger to follow, grip plucks a live copy held as solo's
  statue (shared vr_mr.cpp mr_statue_grab/pose), the working hand shows its arm
  (hand 1 = the watch arm mirrored, watch hidden). WATCH NEXT ROUND / PLAY
  NEXT ROUND (deathmatch, host's Allow spectators).
- **Mixed Reality Diorama** in the room (Quest): Space Setup table snap,
  scanned room mesh, a figure on the palm (docs/mixed-reality.md). The Window
  mode is gone (every version made the owner queasy).
- **Dynamic lights** (#386), **high refresh** (frames between the 60 Hz ticks,
  docs/high-refresh.md; VR A/B showed no cost), **throwing** (#384, peak
  release + Throw aim help 35%), **the watch in front of the view** (#385),
  flat fog (DAB's N64 scheme, Graphics -> Fog), Curve as an amount, the
  loading screen kept moving, one stage load per online launch.
- **Fixes:** #391/#393 split screen (watch per player, world per view, one
  guard speed, pad seats); #393 dropped player named, PC clients joining as
  players, Train's panel for clients, XBLA chase list in every campaign and
  Horde, round radar, PC window display/refresh; #392 phone dialogue indent;
  a lone host + spectator is one player; Windows mic; Index trackpad START.
- **Gates:** suite 164/164 on Windows with every ROM, WSL 20/20, Java, the
  co-op play test and every scenario (12924ca1), the web build, the server
  gate on the release server, Quest 3 smoke test of the release APK (Dam, Bean,
  no errors). 9 downloads from 66472b90. TestFlight iOS 157 and tvOS 19 (from
  68775717, the bump; neither compiles the files fixed after it), visionOS 32
  (15e53da4).
- **Release trap:** the server and the native Vision Pro app failed to link at
  the release (`gfx_opengl_set_diorama_clip`, `gfx_set_fog_suppressed`,
  `xrEnumerateEnvironmentBlendModes`: stand-ins missing), so the tag was made
  twice. The release README now links both before the bump; nothing in the
  suite links them.

**Next numbers:** versionCode 148, TestFlight iOS 158 / visionOS 33 / tvOS 20.

**This batch's release, beyond the README order:** the Quest 1 APK
GoldenEyeVR-$VER-quest1.apk (win_release.sh builds it; keep the name, the
updaters read its -quest1.apk suffix; four APKs, 10 files); the Frame's APK is
now GoldenEyeVR-$VER-steam-frame.apk (win_release.sh, fill_notes.py; still ends
in -frame.apk for the updater and the site; 25961286); deploy the lobby
service (goldeneyevr.com t3/lobby-spectators-scenario); after the GitHub
release, deploy goldeneyevr.com 9f4f077 (the Quest 1 button) and redeploy the
play page (protocol bump); close as MrSco, naming the release: reports #58
(06fa5cd5), main #403 (e2efdf0b), #400 (TND64 hooks), #401 (374b46ff) and
PR #402 (in the batch, so redundant unless GitHub marks it merged).

**Batch in progress:** t3/mobile-safari-touch-support (unpushed; plan and
decisions in docs/in-game-launcher.md): Safari, web touch, the launcher in the
game's menus, Practice, Gun Game, Oddjob Hats, Catch Oddjob, Capture the
flag and Search and destroy (scenarios 10-14, NET_MSG_CATCH_STATE,
NET_MSG_CTF_STATE, NET_MSG_SND_STATE and NET_MSG_SND_ACT: the release must
bump the protocol), bots' thrown and launched weapons (and their throwing
knives and grenades thrown again: the throw waits for the trigger's release),
an owner's reported death past the damage rules, team sides that balance
themselves (a pick only if it stays even), the match's music (Practice's
Music row, the host's SOUNDTRACK: the level's own, Random, or one of GoldenEye's
43 multiplayer tracks; a new match config byte), a player's look (the Face
page's Head and Outfit over the character, a 3D preview, the look in the lobby
slot and NET_MSG_LOBBY_LOOK), photos on the head and portrait (FACE's Front and
Side photo; synced by Drive and iCloud) and over the match connection
(NET_MSG_LOBBY_PHOTO, 74), Others' faces Show/Hide, and no launcher frame:
Add your ROM is the one screen before the game; its questions (the crash
report, the save check, a failed campaign, an unranked run's START) are asked
in the panel at the title; vr_launcher.cpp is vr_menus.cpp; the web page is the
ROM and PLAY (a ?join=/?watch= link's code goes to the game, which opens that
lobby); Google Drive sync runs in the browser too (in-game-launcher.md
step 7). Since then (steps 8-9): the regressions against 0.5.34 restored, and
the GE32 audit: Host Options on the folder paper (the host's Faces rule, a
match config byte), the mode on Open Games rows, the late-join notice, the
kill feed (the killer in the dead byte), PRESS START, the lobby in the window
title, the dead watching as spectators in every mode, GE32's first page and
GoldenEye's flat pause page, hints named for the input, the web stop card,
controller picker, zip and dropped ROMs, phones' full screen and upright play,
ten saved faces with GE32's photo line-up, bots in saved faces with
personalities and names, and push-to-talk with a Talk binding everywhere.
Also folded in: PR #402 (#401, no black wedges at the screen edges in the flat
high refresh: the sky built past the edges, the turn kept within what was drawn).
Also: real multiview only with GL_OVR_multiview2 listed (reports #58-#61), and an
unsupported Quest 1 APK, the quest1 flavor (#403; release scripts and the site
button 9f4f077 are ready outside the repo).
The owner's headset round of 2026-12-07, fixed: hollow hands in one-player
matches (near plane), Horde guards leaving the start room, proximity mines
through walls, Horde back inside Multiplayer (Practice's Mode row; no fourth
first-page row), guards on the radar in PvE (teammates' colour still open), and
Horde buying and ammo crates in Your House (a standing player was out of every
station's reach: its pads lie on the floor; the nearest station; crates no
longer refused for furniture; all logged, docs/horde-mode.md).
A recenter in Your House still threw the house off the room: the house now follows
the scan's own anchors, not the runtime's event (396b7366; headset-tested with
data/gevr_recenter.txt, the owner's real Meta-button recenter not yet), and a room
query right after a wake that finds no rooms asks again (259dfb33).
Online Horde in Your House (Quest host, PC joiner; owner 2026-12-07): joiners
start at the host's start, a teammate's tick no longer unseats the host's Bond,
watch/play switches at Horde's next break, one join at a time (the PC couldn't
rejoin), and radar floor carets in every multiplayer mode (owner request). PC
tests pass (test_house_net_start). The owner's staircase is found now (the
mesh's gap under the main floor bridged, the floor above the flight no landing,
pads at each stair's top), so the first floor joins the second floor. Headset round
done 2026-12-07 22:00: stair found live, shared start, PC rejoin, carets (a VR
head held low read under its floor; carets now use the ground, 14748b12).
House pads changed: bump the protocol at release. docs/house-mixed-reality.md.
The owner's house Horde round of 2026-12-08 (scan pulled to the private tools repo),
fixed, PC-tested, headset not yet: no guard came (every way in beside the player:
a last resort, 6ffe628a; a door out and a doorway side by side cut the living room
off, 724b12c4); guards popped in (the first floor's breaches crowded out the second
floor's, plan distance across floors: 7aed534f); the PC spectator's Diorama showed
Facility beside the house (a844e090); the right stick closed the comfort ring with
nothing turning (358b57d1); blood on the real walls banded with the head (the
impacts' depth band, 386696b2); a toggle's blocked reason cut off (ae05828c).
Still open there: window spawns after the first come in with no glass effect.
The owner's second 12-08 round (Quest host, PC joiner on the 12-07 20:43 build):
stairs "a mangled mess", guards and the PC player not climbing. The same stair
joined its floors on one launch and not the next, by the angle the house came in
at: houses are squared with the axes first (a42a6bb6), the bottom tread keeps its
cell, holes are filled and steep cells join (b98f3ca1), and pad groups the tiles
join are chained along them (f7a94558), and the floor above keeps its floor over
the stair's foot (3cc956f1). The owner's three stair scans join their floors at
all 72 angles and offsets tried. Every door and window out of the scan shows the
level now, on the Quest and the PC joiner (9378750a; the owner asked). Horde's
spawn spread test checks the least-used rule, not a share (0b34591f). Apple
Watch: leaving the iPhone app mid-relay starts the watch's workout (333ce74a).
PC rebuilt and the house suite passes. Headset (16:05, owner's live scan): stair
found, 2 joins, the start reaches all 6 rooms; wave 1's 4 first-floor guards all
climbed to Bond's room; guards seen in passthrough. Radar carets: the PC build
predated them.
The owner's third 12-08 round (18:08, Quest host, PC joiner on the 15:52 build):
the PC made 1 of 9 guards (unseen, off its radar, still shooting it): a guard on a
house floor sits a rounding under its tile, and the joiner's floor search missed it
(ccedb1a3, test_house_net_guards; the owner's scan lost 7 of 8 before). Horde's
Player tab hid WATCH NEXT ROUND and READY (3cda2e40; the hooks now use the rows).
The Quest's room depth hid the level through windows (1c32043c). The pause header ran
off the window (deeca030). Headset check of the windows not seen: the headset was
in the dark, no rooms (18:52). Then (owner): Horde's WATCH and PLAY at once, mid-wave
too; one that went to watch while down plays again only at the wave's end (no free
revive, owner's rule); rows read WATCH NOW / PLAY NOW / PLAY AT WAVE END (ac867538,
test_horde_watch_now). Found by it: a player back from watching stayed unhurt and
unarmed until the next load (c2429db2). Quitting the game while down and joining
again is held the same way (host remembers name and address; test_horde_rejoin_down,
mutation fails at its hold check). The owner's fourth round (21:00): the PC client
walked out through doors (28828555, stub floor refused to players), no Play/Watch
choice (29049757), Escape in play is START (f56775bb). Step 10, the house in the
level (docs/house-mixed-reality.md), parts 1-2 built: the house stands at the
level's best open spot (gevr_house_spot.c, native test), every way out shows one
level moved by one translation, rooms drawn once. A window that showed nothing in
half the runs: house rooms read past the BG room list (Bond's model position
garbage); the list now holds them (bg.c, test_house_holes). Part 3 built
(2026-12-09): the house stands at its spot, the level's floor under it cut out
(gevr_house_cut.c, house_cut_native), its front door's stub joined to the level's
floor piece by piece and its pad to the level's paths (straight, or a chain of pads
round corners), level pads under it gone, split halls made their own (Facility hung
loading in GoldenEye's path check; that check now logs instead of freezing), Horde
spawns on the level's pads round it (two ways in per joined door, so windows and
breaches keep turns), level guards draw where they stand (test_house_walk_in:
Facility and Archives, a guard walks in by the door). A cut level path that splits
the level's paths gets a way of pads round the house (test_house_rooms split case),
and with the house in the level the game's floor search tests a cut piece whole (a
co-op joiner could not make guards on some level pads). House suite 23/23 on PC.
Owner's part 3 round (2026-12-09, "working pretty well"), three fixes installed on
the owner's Quest 11:01: a host alone mid-round is listed as warmup, so the PC can find it
(c1b8b55a, test_lobby_alone_listed; the service refuses in_progress with one player),
Horde crates 48/36/12/9 at wave 1 growing with guard health (c34dc997), the pause
re-placed after a load and blank views kept out of the head pose (53531afe; cause of
"pause at my start spot" not confirmed, the screen log now says the head and its age).
Their next report, installed 12:00 (Quest launch-checked, PC copy rebuilt): a Horde
buy hold fills only when the buy would go through, the prompt names the shortfall
("NEED 380 MORE PTS"), owned guns and full armor/explosives the same (1cb370a6); a
join under way has the online folder's Joining page (game, status, seconds, Cancel;
B cancels from any page, A keeps it; 7a6aab86, test_online_folder u). The slow join
was likely the Quest joining the PC's game (its log is private to the release app).
Then: a spectator joining a lost Horde run saw a black void until the host retried:
the stage's opening fade from black ran on game time, which a lost run stops; a fade
that clears now runs on frames while the world is stopped (3eab57aa,
test_horde_defeat_spectator, Facility and Your House). Installed 12:59, PC rebuilt.
The joining spectator also gets the defeat's pause window (left as is).
Then (owner: "should it frame it like it actual sits... in the map level geometry?"):
the Your House Diorama table draws the level round the house standing in it, framed
on the house and the level's pads guards come out of (fixture on Facility: 24 x 26 m,
was the house's 10 x 5 m on black). Not on the headset yet.
Their spectator round (Quest host, PC spectator, Your House Horde), installed 16:42, PC rebuilt:
an empty gun's trigger pull showed as shots on the others' screens (a headset sends its
raw trigger; now only a pull that fires, net_fire_rule.h, a7de2364, test_net_dry_fire);
the pause window's footer has Watch now / Play now (Play at wave end when held) beside
Resume in Horde (24918165, test_horde_watch_now b2); every spectator view shows each
player's health over armour bars (labels, scoreboard, card; a headset's board and tags;
the card's HEALTH/ARMOR line; test_spectator, test_spectator_vitals); paused in Your
House the eye is the real head, so the house stays on the room (6676f6e8,
house_native test_eye_is_head); over passthrough a scope draws the house plain instead
of black (VR_SCOPE_ONLY / VR_SCOPE_SKIP). The last two need the headset to check.
Their retest (2026-12-09 evening), four fixes, not installed yet: a player who watches
mid-wave, up or down, plays again only at the wave's end, and so does one who quits
mid-wave and rejoins (owner's pick; d72a2309, net_core_native 7, test_horde_watch_now
g/h); the host's own seat may watch too, its house round included, and a watching
headset draws the house as the model, not over passthrough (6e58cca9, test_horde_watch_now
i, mixed_reality_native); over passthrough a scope draws the furniture boxes too, as the
PC sees them (b7ee0b6b); a house round's Diorama knows both scanned floors from the start
(it learned a floor only once someone stood on it; the host stayed upstairs) (31a5602c,
spectator_native 7d, test_spectator_house_floors). Regression run: all passed but
test_house_rooms split, a flake from before this round (one guard 47 s at 16:04; mine
2 of 4 in 50 s). Headset check: the scope's furniture, the host's house Diorama.
Installed 21:10. The owner's next round (2026-12-09 night), four fixes, not installed:
in a Horde house round over passthrough the off hand's arm sits on the real hand (the gun
fit's GunOffZ had put the wrist at the trigger finger; c1172f6f, test_offhand_wrist); a
headset spectator's board says the floor and the stick click that steps it (c7776096,
spectator_native); glass and chrome in the Diorama reflect with the world, not the ridden
player's turn (the #30 truck fix's yaw, 0 in the Diorama; 52a4ff3f, test_diorama_glass);
nobody left fighting a Horde wave loses the run with Retry Horde, and START WAVE waits for a
player (owner's pick; e0303b90, test_horde_watch_now j, net_core_native). Horde, spectator
and multiplayer tests pass. Installed 22:20. Then the owner, solo VR: the off hand was off
there too (the fit's GunOffZ moved the empty arm in every mode): now the empty hand's palm is
on the grip everywhere, the bat's and the two-handed grab's off palm keep the old base so the
saved holds stay (8b085e12, test_offhand_wrist; test_two_hand and test_watch_grip fixed, broken
by c1172f6f). Not installed. test_hand_reload and test_frame_timing already failed at
a6f07098 (fixture names missing), not this round. Installed 04:44 12-10.
The owner's 12-10 round (all unpushed, none installed yet): a room's glass reflects the world
in stereo (rooms take the camera in the projection, so #30's view-space axes twisted with the
head; 19275bf0, test_room_reflections); a plucked figure animates in the hand (41c82ae3);
Horde's buy prompt stands over the station on lines of its own, and long bottom lines wrap
(99831927, test_horde_buy_prompt); the Diorama board: a watch clears play's HUD messages
(1aa74b35), the controls on the one grey board (64ff99f1), the two grips' gestures told
(9585c2a8), a grip moves the board, saved as MrSpectatorBoard* (27df5cf3); menus: big scroll
arrows + mouse wheel (3a406285), FACE preview framed per figure with its own depth (768fa116),
Open Games has no WATCH tab, A asks Play or Watch (61de1fd0; the old "WATCH tab is START's
label" note is gone), Character opens the portrait grid (aa3bb680), any row of 3+ values opens
a list (c421d2ae); #410 co-op guards' torso aims from the rifle's real place (70f27419,
test_coop_guard_aim); test_campaign_items builds again (31921205). Headset check: all of it,
glass first. Owner questions open: a far short prompt in Horde, split screen's shared top line
for a watching seat, the green label with the board hidden, a bot's Look grid, BOTS' All rows.
Next: the owner's retest; headset check (windows from their own room, guards coming
in by the front door; one guard took 35 s to walk round outside to a kitchen door).
Open from the round before: an online round with the owner's PC joiner on this build
(guards unseen through walls did not show solo; the spectator switch worked in
the 09:23 round), and whether the main floor's hallway has a stair-shaped hole
over the flight down to the first floor (needs someone walking it).
Hosting on Linux failed ("Failed to create ENet host on port 27007") when
another program held the port (a dedicated server on the same computer):
a host now takes the first free port from 27050, logs why, and its LAN
beacon names that port (443f2008, test_host_port_busy).
Reports #69-#71 (v0.5.34): every runtime without Meta's passthrough layer
(SteamVR, Steam Frame, the Frame APK on a Quest 3S) recursed between
vr_passthrough_supported and vr_mr_backend until the stack ran out, wherever
the Passthrough row or the Diorama asked (eeef352c). On Windows a stack
overflow left no FATAL line and no record; its report now runs on a helper
thread (8242bd72, test_crash_windows). The PC watchdog logs the game thread's
stack at a stall (74c3d754, test_pc_watchdog). That #70/#71 were this
overflow is likely (SteamVR, silent ends), not proven.
The lobby service needs goldeneyevr.com branch t3/lobby-spectators-scenario
deployed at release. Next: the owner's test of the whole batch.

**Apple Watch companion:** merged into the batch 2026-12-06 (from
t3/apple-watch-game-companion; docs/apple-watch.md): the HUD on a watch app
inside the iOS app, Bond's Watch page (the designer's face, readings picked in
Settings, black or gradient background, its own dotless pager),
complications, taps, the pause from the watch, the Action Button for the
in-game watch, a workout that keeps the phone's LAN relay up for a
Quest/PC/TV game. Owner-tested on an iPhone + Ultra (iPhone direct; PC through
a locked phone's background relay). Bond's Watch hides watchOS's clock with
SwiftUI's private `_statusBarHidden` (owner's call, App Review risk). Then
(8fbe4890 and the three before it): pages side by side under a tab strip at
the bottom, the crown a page a click, the magazine as a bar, one battery
percent everywhere, and GoldenEye's own watch pages after Bond's Watch
(status + abort, weapons + equip from the inventory, controls, options,
objectives + briefing), turned together with the game's watch both ways
(test_companion_pages.py; on the owner's iPhone + Ultra, not yet tried there).
On the watch branch since (287613fa, 41a4610d; not yet in the batch): long
objective lists fit, and 3D models captured from the game's own draw (the
gun on Weapons and in the inventory sheet, the controller on Controls: Touch
pair in a headset, N64 controller otherwise; test_companion_model.py).
Left: the Touch pair seen on a watch, the Quest on the real relay, the
Action Button by hand, the TestFlight profiles for the two watch ids.

**Not headset-verified in 0.5.34:** the VR spectator's beam, statue hold and
arms (the arm has one open pose, no grip curl; Bean's HD arm may keep the
watch on the mirrored arm); spectator sound (unit-tested only); Curve to 180
degrees. Not played: a browser and a headset player in one long deathmatch,
the room Diorama on a Quest 2, gesture throws by a real arm.

**Open after 0.5.34:**
- Solo and spectator still pick figures with different pointer code.
- High refresh: a browser/device run of the staged ring, retiring #274's
  camera-only names, a per-prop teleport epoch.
- The split-view watch's page text is slightly wider than the dial.
- Unmerged: the mod-system branches (excluded from 0.5.34 by the owner).
- From before: the mod system (#292), host rule against teleporting, bolts
  that move on the meshes, the iCloud dev profiles remade (INVALID since
  Push), Bean throat gaps, the round-at-a-time Bean reloads, phase 2 of split
  screen (local guests online), true drop-in mid-match.

## Platforms (docs/pc-platforms.md, docs/mobile-platforms.md)

- **Quest** (main target): `quest` flavor, com.gevr.port.
- **Windows:** GoldenEyeVR.exe (flat) and GoldenEyeVR-VR.exe (OpenXR: Link,
  Virtual Desktop/VDXR, SteamVR), user-tested over Virtual Desktop.
- **Browser:** play.goldeneyevr.com (Chrome, Edge, Firefox; no Safari yet).
- **Apple:** iPhone/iPad and Apple TV (IPA downloads, TestFlight with iCloud),
  Vision Pro native (TestFlight only, personal team).
- **Experimental, untested on real hardware:** Linux (flat checked in WSLg),
  Android phone (`mobile` flavor), Steam Frame (`frame` flavor).
- **Dedicated servers:** Linux x86-64 and ARM64 tarballs, one-line setup
  (tools/gevr-server-setup.sh/.ps1); must match the clients' protocol.

## Help wanted

- Two headsets: voice in a real round, force pull online, co-op guards'
  grenades and rockets, Horde co-op (revives, late join, host loss).
- Real hardware: an Android phone, a Steam Frame, Linux with a headset, an
  iPad, Quest Link, SteamVR with other headsets, a Quest 2 room Diorama.
- Couch play with real pads; trigger feedback on Xbox and DualSense pads.

## Known issues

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
  testReleaseUnitTest. Server gate: tools/gevr_server_test.sh ROM BIN in WSL.
  Never build or run the suite while the user plays.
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
  launcher, MR; port/pc PC services; port/flat flat window and touch;
  port/web browser; port/ios, port/visionos; port/server headless stand-ins;
  port/fast3d renderer; android/ Java; tools/ scripts.
