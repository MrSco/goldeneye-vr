# GoldenEye VR: status

Rewrite this file in place and keep it under about 120 lines. Older logs are
in docs/archive/ (the v0.5.15 batch as it stood before release is
[status-2026-11-10](docs/archive/status-2026-11-10.md)); features keep their
own notes. No game data is shipped; building publishes nothing.

**Release:** v0.5.33 (versionCode 146, protocol 30), 2026-11-29, tag on
a07fa282 ([notes](docs/releases/v0.5.33.md)): #379, #380, #381 and the #377
audit's bug classes (PR #383). Reports: rising doors' folded part took another
face's texture coordinates (05bcf8e6 reverted to the quad walk; ROM census of 8
models in test_door_clip.py); a lowercase k drew as an f (the texture cache kept
an earlier stage's pictures by address: mempResetBank drops the pool's); co-op
used the deathmatch aim table (gevrSoloRules); a host list's door, lock and
blast never went out (per-poll flag), and a list-opened locked door is held open
for the gadget's user; guards' keys and living guards' drops on every screen;
a client skips the ending scene; a sliding gun's floor tile. Audit: views on the
screen, not players in the game (ammo counter, pickup text, glass/debris; guard
test_view_count_checks.py); writes to time-varying game values
(test_game_state_writes.py); radar disc span (Dab's Mod) and CI4 rectangle
upload; shared guns kept from pool eviction, stale records cleared, shot setup
pickups host-knocked, late joiners told where guns lie (test_coop_world.py
guards). Play test tools/gevr_coop_playtest.py (two hidden PC copies; scenarios
surrender, keydrop, shotpickup, latejoin, door, outro, pickup) is a release gate
step; test copies bind 127.0.0.1 (GEVR_TEST_LOOPBACK: no firewall prompt per
run). Gates: suite 146 tests on Windows with every ROM (suite.py's argument table
fixed: Bean folder/images and the Mario/Mirror checks now run), WSL 20/20, Java,
server gate; play test 9/9 x3 and all 8 scenarios on the final build; Quest 3 on
the branch APK (Dam caption, Bunker) and the release APK (Dam at 120 fps, closed
at once). Not played: an online deathmatch (lobby automation unfinished), the
rising door opening in VR. 9 downloads from one commit; TestFlight iOS 156,
visionOS 31, tvOS 18. Next numbers: versionCode 147, TestFlight iOS 157 /
visionOS 32 / tvOS 19.
**Unreleased, branch t3/improve-throwing-and-watch-pause (2026-11-30):** #385
the watch opens on a screen placed in front of the head (once; left alone
within 30 degrees of the view); Index controllers' left trackpad click is Menu
(the Index profile bound none, its system button is SteamVR's). #384 throwing,
designed from Perfect Dark VR's vr_throw, SteamVR/Half-Life: Alyx's peak
estimate and the XR Interaction Toolkit's gaze assistance, then put through a
five-advisor review: release from the wind-up's fastest 0.25 s sample averaged
with its neighbours (port/src/gevr_throw.c), room velocity turned by the
camera's head (not the controller's steadied turn), head's level velocity off
(Bond's walk is added by gun.c); Throw aim help 35% (ini ThrowAimHelp, solo and
co-op only, gaze point traced while winding up); Throw pitch off the game's
atan2f (ini ThrowPitch); a held trigger-throwable shows the sight where its
arc lands (tank sight's arc trace, from the hand), hidden while a grip winds
up. An independent review's seven points fixed (sky gaze, Index has
trackpad/force not click, arc start, cooked drop, kept screen faced, traces only
while the sight shows). Gates: suite 147 on Windows (0 failed), Java, Quest,
phone and Frame APKs, both PC exes; Quest 3 driven:
the sight on a held knife, a trigger throw, the watch log. Not tested: gesture
throws by a real arm (need the owner: 20 knives at 3 m and 8 m, overhand and
sidearm, read the "throw release" log lines), the watch after turning round,
Index hardware.
**Unreleased, branch t3/high-refresh (2026-12-01, for 0.5.35, on top of
t3/release-0.5.34, draft PR #394):** real frames above 60 Hz
([docs/high-refresh.md](docs/high-refresh.md)). The game still ticks at 60. The
renderer keeps the last three game frames and blends each prop, joint, bone and
camera between them, matched by tags the game writes (props, models, views,
cameras, ragdolls, glass, explosion flares, smoke, debris, sparks). Works on
the PC: flat single view, split screen and spectators (each view's camera
blended), Bean skins (bones blended), effects, and the staged vertex ring the
web, iPhone and Apple TV draw with. Tests: interp_native, locomotion_native,
tools/gevr_interp_capture.py (two hidden copies at 144 Hz on Dam: single,
`--split`, `--bean`, `--staged`, with a grenade-blast burst; pairing 99.7%+ per
tick) and the two-copy co-op play test (11/11) all pass; the Quest build
compiles. VR is wired (XR display clock) but not yet checked on the headset.
2026-12-02: the PR #394 review's ten findings fixed, one commit each, each with
a test that fails without it (prop 0, the split-screen clock, the staged ring
uploading only what is new and only while wanted, recycled pool slots sent
FRESH with a class guard, the two broken tests, the VR screen pass, sticky
cuts, props whole at the slot cap, the old path when off, effect quads taking
no matrix when off); rebased onto t3/release-0.5.34 1740509b; all captures
(now with a sustained-fire burst) and co-op pass again. Headset round
(Quest 3, 120 Hz, plugged in): VR draws between ticks and pairs 99.9%, at
no cost: on/off pairs of the same build in three scenes match in fps, GPU
time and draws per replay (the first round's "1.3 ms" was a scene
difference; that view drops in 0.5.33 too). The capture now holds each
burst's draws to the control's (check f).
Still open: a browser and device run of the staged ring,
retiring the #274 camera-only names, a per-prop teleport epoch (review nit).
**Before it:** v0.5.32 (versionCode 145, protocol 30), 2026-11-29, tag on
971bf4db ([notes](docs/releases/v0.5.32.md)): #377's four reports (PR #378):
shot guard guns sync, the flat game's fast-screen redraws online, the watch's
per-pause speed-up, the radar disc.
**Earlier:** v0.5.31 (versionCode 144, protocol 30), 2026-11-29, tag on
c3f6cca8 ([notes](docs/releases/v0.5.31.md)): hotfix for report ecbc2428 (PR
#376): closing the app on Android hung until Android killed it (nativeDestroy's
audioShutdown joined SDL's audio thread, waiting on an OpenSL buffer a paused
player never returns); now it only pauses. Every Android flavor.
**Earlier:** v0.5.30 (versionCode 143, protocol 30), 2026-11-29, tag on
c5886128 ([notes](docs/releases/v0.5.30.md)): the co-op hotfix for #374 (PR
#375), below.
**In v0.5.30 (t3/coop-hotfix-374, issue #374, 2026-11-29; details in
[the co-op notes](docs/issue-94-coop.md)):** five co-op reports from a Windows
client with an Android host. (1) A guard's dropped gun is one gun for the
party, as in Perfect Dark's co-op (user's call, 2026-11-29): each copy is named
by the guard's host slot and hand; the host sends each copy's throw as it
drops and every client's copy flies from it through the same physics
(`NET_MSG_COOP_GUN` 67, `FLY`), then slides the rest of the way to where the
host's came to rest (`REST`, 0.3 s, never a jump); a pickup anywhere removes
every other copy (`TAKEN`). Keys, documents, gadgets, mines and the Golden Gun keep
their own paths. A v0.5.29 peer ignores the message (each copy then lies where
it fell, as before). Two PC copies on Dam: each client copy flew the host's
path and came to rest 0.0 units from the host's; a pickup on either removed the
other's.
(2) A setup object destroyed on one machine (a drone gun, a crate, a console)
is destroyed on all (`NET_OBJECT_DESTROYED`, action 6; protocol 30 stays, a
v0.5.29 peer relays and ignores it); the host's screen shows the client's drone
gun blow up (its explosion arrives from the client). (3) Clients with no controls in the
mission after the host's pause-window End mission: **not reproduced** (two PC
copies of v0.5.29 came through it); a lockout with exactly those symptoms is
fixed (joy.c: a stage load one controller poll after another left polling off
until a restart) and such loads are now logged (`joy: a stage load N controller
polls after the last one`), so the cause is unconfirmed. (4) Aim mode's mouse
and touch crosshair worked for player 1's slot only: every online player in
another slot. (5) On a flat screen a downed player's own view crouches. Played
with two PC copies: 1, 2, 4 and 5, each against v0.5.29 where that applied, and
v0.5.29 with this build as host and as client (Jungle, no errors). `port/tests`
136/136 on Windows and in WSL with every ROM. Not on a headset, and no Android,
Apple or Linux game build yet. Not done: the reporter's lying-down pose for a
downed teammate.
**v0.5.29** (versionCode 142, protocol 30), 2026-11-28, tag on 44bf9ecc
([notes](docs/releases/v0.5.29.md)): Blood patch splats (PRs #363, #367),
dismemberment rework, multi-ROM pick (#361), co-op scripts ask the whole party
(#359), #365's pairing rule (PRs #372, #373).
**Earlier:** v0.5.28 (versionCode 141, protocol 29), 2026-11-26, tag on
3ebff7ea ([notes](docs/releases/v0.5.28.md)): online match setup in the game
and the pre-match lobby (PR #343), online split screen (PR #332), couch co-op,
sync over Google Drive, Vision Pro drawing each eye whole.
**Help wanted:** couch play with real pads, two headsets with the lobby,
Apple hardware, Steam Frame, PC VR, the START save check by hand.
**In v0.5.29 (t3/address-new-issues, PR #359):** co-op background lists ask the whole
party (#356 Egypt's Golden Gun floor counted one player; #357 Aztec): room,
near-pad, held-item and height tests pass for anyone, far-from-pad for
everyone, and a client's console press reaches the host's scripts
(`NET_COOP_EVENT_ACTIVATE`, protocol unchanged). A gadget used on an object
(floppy, DAT, decoder, defuser, data thief) searched a barrel pass's props,
not the view, so it failed host or client: it now searches after the view.
A switch's door (Dam gates, Facility, Aztec) pressed online moved for the
presser only: the press now sends it.
Audit of all 20 missions: `tools/audit_coop_player_tests.py`; notes in
[docs/issue-94-coop.md](docs/issue-94-coop.md). Played with two hidden PC
copies against the pre-fix build (Egypt case, Aztec drive, floppy, DAT,
exhaust bay, launch); not on headsets. The PC level hook reads
gevr_level.txt. Asked the #356 reporter what confused them in the controls.
**Next:** the mod system (`mod-system`, #292), host rule against teleporting,
bolts that move on the meshes, the iCloud dev profiles remade (INVALID since
Push).
**In v0.5.29 (t3/check-report-duplicate, PR #364, reports #47 / 33ea72b8):** PC VR
over Virtual Desktop offered a crash after a launcher-only run: the session
went VISIBLE (VD's menu or the headset off), then the process was gone with
no log. The launcher runs before main.c's cleanup is registered, so its
exits skipped vr_shutdown, which VDXR aborts (c0000409, 9a371078). Now every
PC VR exit ends the session (atexit hooked at instance creation, the marker
cleared first, "exit: ending the XR session" in gevr.log), and the crash
marker follows the headset's focus as on Quest (onPause) and Klepton. Built
on Windows; not tried on a headset (needs VD connected).
**In v0.5.29 (PR #363, #342 blood on the floor):** the
Blood patch also leaves Perfect Dark's splats, ported from Dab's Mod
(splat.c/wallhit.c): 0-2 per wound on the level within 180 units behind it,
drips from wounded guards, a six-splat pool under each body (a Ragdolls body
where it rests), each growing in. Drawn as GoldenEye's own wall hits with the
Paintball splat tinted gBloodColour, in a ring of 96 of their own
(src/game/gevr_blood.c), never the game's random sequence. A shot's splats
land on objects, doors and guns too (PD's objTestHit pass, through the shot's
own object test), on the object's matrix in the bullet holes' ring, sized to
the face they hit (a big one hung over a door panel's edge and the band cut
it). Tactical's pack blood on
`mod-system` (gevr_modblood.c) was not used: its sheets come from a Unity
store bundle. When `mod-system` merges, a pack's `mod.effect.blood` should
replace these splats. PC-tested in Dam with and without Bean (rock-wall
splat, pools; at `at 20167 60 16893 180`; the sliding door at `... 0`, where
a splat on the rear leaf is hidden behind the front leaf, as a hole is);
test_blood_splats.py. On the Quest
the build runs, but no scripted shot hit a guard, so the VR draw is still
unchecked (it shares the bullet holes' path). The `kill` test hook removes
spawned bodies, so it makes no pools. Also in #363, for the release notes:
a shot's hit node stays a pointer through chrpropAddBulletHit (64-bit cut it),
so a CCTV camera's glass takes the N64's 100x damage again and a door
window's holes clear when it breaks - a gameplay change, protocol 30 covers it.
**In v0.5.29 (PR #367, t3/melee-blood, headset rounds 2026-11-28):** Bean
ragdoll fixes from the user's Quest rounds: no head inside the head (the body
keeps its own head section collapsed under a head file, Dab's headsecskel); a
beheading takes it with the head, so the cap fills the collar flat; a coat
splits along the cut's plane; cap rims weld by bone + local or bind position
(a shoulder's rim was open chains: slivers); bodies draw after bullet holes;
wall splats inside the impact band, floor ones after it, shrunk to fit rock. Cut pieces
rest (CE Resting Bodies, as sleep); MP bodies turn solid. CE ports: DK sizes,
Paintball cuts, pelvis shared hole, settings 512, sound limits x4 (Dam truck
cut-outs). Dab's: Cradle railing decal, Doak's face, unknown GBI opcode not
fatal. Dam tower guard: a prop hull's corner list overran on ARM64 (rem[4], GE PC
D490) and a window's phantom edge blocked pad 304; also an unseen patrol
skips ahead by the N64's rooms (both Codex; Quest check pending). Cut pieces
rocking in place sleep after 1 s; a body awake past 8 s logs why ("ragdoll:
body N awake"). Later rounds the same day (grenade launcher on bodies, Bodies
Stay 24): a cut body draws both faces (the see-through torso: the ground
through a culled inside); pieces sleep together; walls of unjoined rooms
collide; a door or the truck fades a body for its biggest piece, inside its
outline only. Caps: fanned from the cut's joint, an arc along an unjoined
piece from the cut on the way, two fans of one opening bridged across their
joints, each body its own rims (the cache was by skin and cuts: bodies shared
them). Thrown pieces shook with physics asleep: a cut skin and its caps are
now measured from the anchor as the GPU gets it (fixed point at the level's
scale; gevrBeanAnchorAsDrawn, cut bodies only - for every skin with the scale
left in it scattered living guards, 5da123ad, reverted). Also: reload-spot
and weapon-wheel haptics, the pump's ring on hover, the loading screen's
build on its own thread, the Horde stand crash (#370). Suite at 5ac30193:
Windows 135/135, WSL 134/135 (test_sync_drive: no libcurl headers there).
Open: a shimmer of a millimetre or less on caps of pieces far from their
pelvis (whole model units in the anchor's space; an anchor per piece would
end it); the shaking-in-place rule (rdJitter) has not fired in a headset log;
melee blood unchecked in-game on the PC; interpolation on in-between frames
not started.

**In v0.5.29, pairs from a second gun (#365, PRs #372 #373, 2026-11-28):** the missions latched the
deathmatch rule Doubles, so a flat screen's second gun of a kind made a pair
and took both hands (the original gives ammo; a pair comes from linked guns:
a setup's link record, a guard's two), and a headset's left hand took only
the right's gun. Now NET_DUAL_ANY there (a headset's hands as solo's) and
netActiveCopiesPair() keeps the second-copy pair on a flat screen to
deathmatch (bondinv.c bondinvAddWeaponByProp). Solo was already so.
The owner's rule (2026-11-28): flat or not decides, whatever the mode. A
headset can go to its screen mode mid-mission with a copy pair made in VR
(his test: KF7/KF7 on the flat screen): the copy pairs are flagged per
player and gevrCopyPairsTick (the gun hand's tick) takes them out of the
inventory, with the left hand's gun, while g_gevrFlatScreen (no headset, or
the play mode switch; not a pause or a cutscene) and gives them back in VR.
Linked guns' pairs are the game's own and stay.
**In v0.5.29 (t3/separate-dual-hat-models, PR #360):** dual throwing knives with
Oddjob's hat on a flat screen: each hand eases 10 units out so the brims no
longer overlap (`flat` in gevr_oddjobhat.txt, docs/oddjob-hat.md); PC-tested
with the N64, Bean and GE-X hands at 16:9 and 4:3 (4:3 brims under the ammo
counters: user OK), not yet on the Quest's 2D screen. GE-X's held hat sits mostly
below the flat screen's bottom edge (one knife or two): user OK, left as is.
**In v0.5.29 (t3/bulk-rom-import, PR #361):** e-ee's request: the main Choose ROM file... takes
several files or one zip of everything. gevr_romimport.c reads each in place (seeking,
zips in zips one level): ROMs sorted by header (GE -> ge.z64, GE-X -> Mods page, hacks
-> campaign files, no campaign switch); the XBLA copy (any form, incl. the retail zip
inside a zip: gevr_bean_import.c zipRunNested) to the Bean import; the CE updater (or
its zip inside) applied after that import (applyCeWhenReady). Play page shows the
outcome and Bean/CE progress. test_rom_import.py, test_bean_import.py; Windows hidden
runs with the real ROM + retail zip + CE zip (one zip, and 3 files): all three land.
Quest APK builds; not yet tried on the headset. One flaky Windows 'could not finish
importing' (pc_mods movePath, passed on rerun).
**Earlier:** v0.5.27 (versionCode 140, protocol 27), tag on 37cd0d7a
([notes](docs/releases/v0.5.27.md)): volumetric explosions (#249), scrolling
monitors (#309), Steam Frame scope (#321).
**Earlier:** v0.5.26 (versionCode 139, protocol 27), tag on e8ca03bd
([notes](docs/releases/v0.5.26.md)), PR #295 (hand reload default, Graphics tab
with per-headset Auto defaults, reload mode in multiplayer, Add friend, doors/truck
`CHRFLAG_HIDDEN`, iCloud sync on TestFlight); v0.5.25 (versionCode 138), tag on
c4218068 ([notes](docs/releases/v0.5.25.md)), PR #278; v0.5.24 (versionCode 137),
tag on e73c2a4f ([notes](docs/releases/v0.5.24.md)), PR #272.
**In v0.5.23 (from t3/discuss-issue-269):** #269's Apple TV
list: the Info.plist's GCSupportsMultipleMicroGamepads + DirectionalGamepad
(tvOS 26 merged a 2nd generation remote into a ring-less "Coalesced Remote";
the HD's 1st generation remote checked after it), Pad vibration 30%, Trigger
feedback / Look speed / Look deadzone / Invert look rows, Head bob, Frame
rate Auto/Full/Half (Auto tries the full rate again, nothing saved) and at
half rate two game steps a frame (HD A/B: steps 1/2/3+ 5/21/5 before, 0/30/0
after). Then a flat online report: a guest now reads slot 0's keyboard
binds (it couldn't move), and Upright look is the real default with a
once-per-folder fix (the mouse was inverted in matches). Bullet holes
(#9): corners stored in eighths of a unit (whole units tilted a hole ~8 deg
into Dam's walls) and flat shaders get the decal band's uDecalBias nudge
(RenderDoc: it was multiview-only, so on PC/phones/Apple TV a decal drew
only where it matched the wall's depth exactly); PC and the HD with Bean
checked. #7 on the HD: every settings save took ~130 ms (vrHapticsDumpCTable's
~60 vr_log lines, a file open each, ~115 ms; the file 12-14 ms), longer than
the ~100 ms of queued sound, so the menus' saves (folding Friends) broke the
sound up: the dump is gone from saves and the file is written on a thread of
its own (vrSettingsFlush at load, background, restart, exit); HD folds now
clean. The perf line has AUDIO/VOICES: Frigate's engine room mixes at ~1-1.7
ms a frame on the HD (peaks 5-6 ms, ~4x upstairs) and holds ~55-60 at full
rate; the deck and big rooms are draw-bound (41-55). Reset all settings
(#10, launcher Play tab). #8 (Dam's grates, Bean): Bean's own grate faces
fought its wall; the wall's long diagonal triangles pass the decal grid's
4096-cell limit (DAB's too), so levelBigBases() now takes solid faces as well
(only Dam's 16 grate faces change; HD checked by the user). #6 texture size
cap measured on the HD (512: +3-7% at Dam Bean, 256 breaks the grate):
dropped (user). #11 skipped (user). Flicker checks need frame bursts, not
stills. Loading (user asked: everything, every platform): one loading screen
(port/vr/gevr_loading.cpp, logo + gold bar, fades) at START until the title
and at every level, Bean on or off, headsets on their screen quad (engine
shim gevrVrLoadingFrameBegin/End; Quest 3 checked); flat screens hold it over
a level's slow first frames (HD: 0.96-1.8 s hidden). Behind it: Bean's level,
sky, pictures to the GPU and the watch arm built at stage load
(boss.c gevrStageFrontLoad, before net*StageLoaded); shaders from
$S/gevr_shaders_*.txt compiled at boot; Bean's level passes and room matching
cached in $S/gevr_cache (build-stamped, input-hashed, 8 files): Dam Bean
front-load PC 1.83 -> 1.23 s, Quest 3.4 -> 1.8 s, HD 6.3 -> 3.7 s. The first
menu open no longer loads the watch arm (HD 137 ms). Not done: Bean guns and
hands kept across levels (memory on HD/phones/Quest).
**In v0.5.24 (from t3/multiplayer-teleport-locomotion):** teleport locomotion
([docs/teleport.md](docs/teleport.md)), Comfort > Movement: Teleport, headset
only, off by default. The move stick aims an arc from its hand, letting go
jumps behind a 0.17 s blink, a flick hops 1 m. A jump goes only where the
walk's own collision test passes in 20 cm steps (no doors, glass, objects,
edges) and is paid from a 6 m stamina filling at 90% of the forward run, so
it never out-travels running; no protocol change (others see a dash). Played
on a Quest 3 by the user ("works really well"); the doc's test sheet (stairs,
two headsets) has not been gone through item by item.
Also in v0.5.24: hand reload's rack
([docs/hand-reload-rack.md](docs/hand-reload-rack.md)), part of Hand reload
WIP. A pistol, a submachine gun or a rifle fired dry needs its slide or bolt
racked by the off hand after the new magazine (rounds wait in GevrRack until
then; a magazine changed with rounds left needs none; the belt's touch and
dual wielding skip it). Also the AR33, RC-P90, sniper rifle and automatic
shotgun (its pump, once dry); the pump shotgun is pumped for every shot. The
two-handed hold lets go while a gun waits, so the off hand slides on it.
With a magazine out the free hand has no hip or belt holster; a Bean
shotgun's shells are taken from its own saddle, not the belt. Bean's sniper rifle has a magazine made for it
(gevr_beanmag.c made). The gun gives 1.2 cm with the pull; only the pistols'
slides move. A ring shows the place; Gun fit's reload page sets it (the off
hand's grip; ini Rack*, GexRack*, BeanRack*). test_rack.py, test_hand_reload.py
(rackReload, pumpReload). Played on a Quest 3 with Bean by the user through
2026-11-21 ("going pretty good"): the KF7's and AR33's places are theirs.
GE-X's guns and left-handed mode were not played.
**Next:** device checks: split screen with two real pads on an Apple TV and
a phone, 3-4 players on a slow device; trigger feedback on Xbox and
DualSense pads; a pad in the Quest and PC VR headsets; Vision Pro's ghosting
fix on the device; the 1st generation remote on the HD; the half rate on
Android and PC. Then: phase 2 of split screen (local guests in online
matches, a protocol bump); true drop-in mid-match; Bean throat gaps (Dab's
beanAddNeckTube); the round-at-a-time Bean reloads.

Dev installs without TestFlight: the iPhone and both Apple TVs are paired to
the Mac (gevr-dev-ios/tvos(-hd).command build ~/src/gevr-vos-kb); unattended
benchmarks with `--boot-stage 33 --perf-log`. Scripted PC tests drive up to
four virtual pads (`pad2`..`pad4`, port/pc/pc_testinput.c); the game runs in
the exe's folder, so give `--input-script` an absolute path.

## Platforms (docs/pc-platforms.md, docs/mobile-platforms.md)

- **Quest** (main target): `quest` flavor, com.gevr.port.
- **Windows:** GoldenEyeVR.exe (flat) and GoldenEyeVR-VR.exe (OpenXR: Link,
  Virtual Desktop/VDXR, SteamVR). User-tested over Virtual Desktop on VDXR
  and SteamVR. SteamVR: in-game quads drawn as a projection layer
  (vr_hud_layer_render), beam and spot as quads; the desktop mirror shows
  the screen's picture.
- **Experimental, untested on real hardware:** Linux (flat checked in WSLg),
  Android phone (`mobile` flavor, emulator only), Steam Frame (`frame`
  flavor, Khronos loader), iOS (simulator and one development iPhone).
- **Crossplay:** NET_INPUT classes in HELLO and NET_MSG 59/60 (additive), VR
  players only / hide flat (Worker), LAN beacon tail.
- **Device** (v0.5.21): each player's device (Quest, Quest flat, PC VR, PC,
  Android, iPhone/iPad, Apple TV, Vision Pro, Steam Frame) in the launcher
  roster and the in-game pause table (NET_MSG_PLATFORMS 62, additive); the
  lobby service gets `devices|key@build,...` and presence carries device,
  build and input for its anonymous daily totals ("Who's playing" on
  lobbies.goldeneyevr.com; goldeneyevr.com #13, #14 deployed 2026-11-19).

## Help wanted (listed in the v0.5.15 and v0.5.16 notes)

- Two headsets (v0.5.18): voice in a real round (echo with the speakers,
  FEC and the jitter buffer: `voice: slot N ran dry` lines), the co-op
  Frigate defuser by a client.
- Speedrun: LiveSplit against a real LiveSplit from a Quest; the debrief
  stamp's VR values (turning, display rate, SpaceWarp); a long walked run's
  ghost animation.

- Two headsets: force pull online (and on a dedicated server), co-op guards'
  grenades and rockets; the online match screen's tabs as host and client.
- Force pull's feel (GEVR_PULL_FLICK_*); Bean doorways (Statue hedge,
  Control lift); Jungle remote mines by a cycle tap; goldeneyevr.com/join and
  goldeneyevr:// from the Quest browser.
- Real hardware: an Android phone (Bean import too), a Steam Frame, Linux
  with a headset, an iPad, Quest Link, SteamVR with other headsets.

## Known issues (v0.5.15)

- Force pull online: the host settles only setup pickups; pool guns and
  grenades are each headset's copy and a grenade is owned at the catch, so
  two players can keep one gun, or one grenade blows twice.
- The Worker (goldeneyevr.com social.ts) answers any failed Discord call
  with 401, read as an expired link: a Discord outage unlinks players.
- gevr_player.json (secret, Discord refresh token) sits in external app
  storage on Android; getFilesDir() needs a migration.
- SteamVR through Virtual Desktop: the left Menu tap (START) also opens
  SteamVR's dashboard (later: another START button under SteamVR); no curved
  screen (SteamVR has no cylinder layers; later: the game draws the screen).
- iOS: no Steam Audio library, no LAN discovery (multicast entitlement),
  "Restart to launcher" closes the app.
- GE-X manual reloading: a cycle tap still skips the sniper beside a KF7.
- Older, still open: Horde co-op two-headset checks (revives, late join,
  host loss, swarm/boss rounds), the ally after host takeover, #216, #164,
  #161-#163, #95, bots on a client, #88 at 5+ headsets; Runway autoguns after
  a timed mine; Surface I sky and Frigate engine-room judder with Bean; #30
  water lines; #85 Egypt door; Statue's Natalya at the helicopter.

## Releases

Each has docs/releases/vX.Y.Z.md; v0.5.22 back to v0.4.20 (hack campaigns,
Project Bean, [PR #172](docs/pr172-handoff.md)) are summarised there.

## What it is

Native port of n64decomp/007 with Perfect Dark VR's port layer and GEVR PC
presentation, now one codebase for the Quest, PC (flat and VR), Android, the
Steam Frame and iOS; the player supplies an owned NTSC-U ROM. Releases reach
players through the in-game updaters, SideQuest and goldeneyevr.com (own
repository; "Other platforms" links the latest release's files). Solo stereo
VR and a flat or curved screen; experimental multiplayer to eight (bots,
co-op and Horde to four, internet lobbies, voice, host migration, dedicated
server, Friends). README.md and MULTIPLAYER.md describe it all.

## How to work on it

- Build (Quest): android/gradlew.bat assembleQuestRelease with
  JAVA_HOME=C:/Program Files/Java/jdk-20; signing from gitignored
  android/keystore.properties and the .jks (preserve the key). NDK
  25.1.8937393, CMake 3.22.1. A fresh .cxx can't download opus (xiph.org,
  HTTP/2): add `-DFETCHCONTENT_SOURCE_DIR_OPUS=<opus-src>` to build.gradle's
  arguments for the build with `git update-index --assume-unchanged` on it
  (the build id stays clean), then restore. PC: `python tools/build_pc.py`.
- Suite: every port/tests/test_*.py, Windows python first, WSL on failure,
  with the GE/GF64/TND ROMs and build/xbla-files; Java: gradlew
  testReleaseUnitTest. Server gate: tools/gevr_server_test.sh ROM BIN in WSL.
  Never build or run the suite while the user plays (it starves the game).
- Release (all from the tagged bump commit, each binary's build id clean):
  Quest `GoldenEye-VR-vX.Y.Z.apk`; `assembleMobileRelease`/`assembleFrameRelease`
  as `GoldenEyeVR-X.Y.Z-android.apk`/`-frame.apk` (never GoldenEye-VR-*:
  older Quest updaters take that); `python tools/package_pc.py`;
  Linux and servers in WSL from a plain clone (`tools/package_linux.sh X.Y.Z
  --build-dir <new>`, `tools/gevr_package_server.sh X.Y.Z` with
  GEVR_SERVER_BUILD/_ARM); iOS on the Mac (`bash tools/build_ios.sh device
  --app`, unsigned; Payload/GoldenEyeVR.app zipped as
  `GoldenEyeVR-X.Y.Z-ios.ipa`; Apple TV the same with tools/build_tvos.sh as
  `-tvos.ipa`). Notes list every file's SHA-256 (the server
  setup reads them). Symbols (APK zips, .debug files) to the reports repo's
  `symbols` release. Never install to a headset unasked.
- A batch is one branch; a new branch gets its own worktree. Commit before
  building. The user reviews in the headset and says merge. Prefer Dab's
  Mod, GEVR PC and Perfect Dark VR precedents.
- ROMs and model exports stay local. Mixed line endings (* -text): keep
  each file's endings (msys `sed -i` strips CRs); compare
  `git diff --stat` with `--ignore-cr-at-eol`.
- Code: src/ game; port/src platform/input/audio/net; port/vr OpenXR and
  launcher; port/pc PC services; port/flat flat window and touch; port/ios;
  port/fast3d renderer; android/ Java; tools/ scripts. References beside the
  repo: pdvr, gepc-ref, GoldenEye-007-HD, dabs-mod, perfect-dark-ios.
