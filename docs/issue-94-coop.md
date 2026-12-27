# Issue #94: online co-op campaign missions (2-4 players)

Branch `issue-94-coop`, on `issue-95-ge-plus-fixes` (the four #95 fixes).
Protocol 16. Built and signed (2026-10-02); first headset test, the host
alone, played Dam from the launcher. Decisions recorded on #94: downed
players are revived, each player keeps their own save, GE Plus findings go
to #95.

User decisions after that test (2026-10-03): co-op is the solo campaign
through the game's own menus (mission select, briefings, cutscenes), the
host driving them; the pause is the solo watch and the world keeps running
(that player stands, can be shot); each player skips their own intro,
scripted and ending cutscenes follow the host; keep the teammate radar.

Headset-accepted, host alone (2026-10-03, build 1a2808d): Launch to the
folders, mission select, briefing, Start; the Dam intro (captions at the
bottom) and its skip; the watch; the radar with its health and armour arcs
in stereo and 2D; the menus' music. Not yet played: two headsets (menus
followed, Start, debrief and statistics on a teammate's headset, revive),
and scripted/ending cutscenes on a teammate's headset (host only so far).

Lessons from that test: a stage's network settings must apply at its load
(boss.c), not when the reset arrives, or the frame under way runs the next
stage's code in the old one (the Dam start crashed in the title stage);
matrix_4x4_f32_to_s32 multiplies by the level's world scale, so an
unscaled HUD matrix needs matrix_4x4_7F058C64/C88 round it (the radar arcs
on solo Dam); four player slots lay out the HUD as a four-way split screen
unless co-op asks for solo's layout.

## How it works

- **Lobby.** Host Lobby > Mode: Co-op mission. Friendly fire is the only
  Match option. A listed co-op game shows "Co-op campaign, in the menus" or
  "Co-op campaign: <mission>, <difficulty>"; its stage byte is
  `0x80 | LEVELID` (90 = the menus). Up to four players.
- **Menus** (port/src/net/net_coop_menu.c). Launch takes every headset into
  the solo front end (the title stage; the session lasts through it). Each
  player picks their own folder, which leads straight to mission select.
  From there the host drives: mission, difficulty, 007 options, briefing,
  debrief, statistics. The others show the host's screen, cursor and
  choices (NET_MSG_COOP_MENU, 10 Hz, a screen change reliable) drawn from
  their own saves, and take no input of their own. The host's Start loads
  the mission everywhere as a round reset (netCoopHostStartMission).
- **Intro.** Each headset plays the solo intro (the same camera everywhere,
  from the party's seed), driven by its own player: its own skip, then the
  swirl and first person. The mission timer is each headset's own.
- **Pause.** START opens the solo watch. Nothing freezes: that player
  stands still and can be shot. The host's Abort ends the mission for the
  party; a teammate's leaves the party.
- **Mission.** Every headset loads the solo mission (solo memory split, fog,
  sky, ammo, AI health and damage rules) with `gamemode` still MULTI so all
  four player structs exist. `gevrMpRules()` and `gevrSoloRules()` replace
  the retail player-count tests. Players 2-4 start 70 units right, left and
  behind Bond's pad, in multiplayer characters.
- **Guards** (port/src/net/net_coop.c). Only the host runs guard AI and
  background scripts. Ten times a second it sends each guard that changed
  (position, facing, animation and frame, aim, guns, fire, fade, hurt); the
  others play it as a puppet through the game's own animation code. Spawns
  and removals are reliable. Each guard acts on one player at a time
  (`set_cur_player`): the nearest one, or for ten seconds whoever shot it.
- **Combat.** A guard's damage to another player goes to that player's
  headset. A client's hit on a guard goes to the host as a report (the
  shooter hears the grunt at once). Explosions hurt guards on the host only.
  A guard's grenade or rocket is nobody's blast, reported by the host and
  shown everywhere. Auto-aim ignores teammates.
- **Mission state.** The host sends stage flags, the alarm, who is down and
  each objective's status; clients show the host's objectives. Clients report
  rooms entered, deposits, photographs, the key copy and the objective items
  they hold (a teammate's key counts for the team). Script messages and doors
  that guards or scripts move or lock reach every headset.
- **End.** The host's mission end (complete, failed, everyone down,
  aborted) ends it for everyone, with every player's kills and hits as the
  host counted them. Each headset saves a completion to its own folder;
  after 4 s the party is back in the menus at the debrief (KIA when everyone
  went down), then statistics (each player's own, plus a team kill line),
  and the host's Next goes on as solo does (Cradle to Cuba).
- **Revive.** At zero health a player is down, not dead: they can look but
  not move, fire or use, and take no damage; guards ignore them and the
  others see them crouched. A teammate within 160 units for 3 s revives
  them on half health. Everyone down fails the mission.
- **Drop in / out.** A joiner gets the world snapshot, then a roster of the
  guards the host removed and spawned. Once a mission has run 15 s, a joiner
  starts beside a teammate. A leaver just leaves; the guards retarget.
- **Host change.** The host sends every guard's AI state (list, offset,
  timers, presets, flags) and the background scripts' every 2 s. The new
  host applies it and runs the guards from where they stand. Returning
  players get a slot remap, then the roster.

## Couch co-op (flat builds, 2026-11-25)

The campaign for the players at one screen. On flat builds, offline,
Multiplayer opens a first screen in its folder: **1. Versus** (the
deathmatch options, as before) or **2. Co-op** (front.c gevrModePickDraw;
owner, 2026-11-25: both are multiplayer modes, and the title's mode select
keeps the game's rows). Multiplayer can be chosen with one device; Versus
asks for a second. Co-op opens the join page headed CO-OP, where one
player is enough: START plays; B goes back to Versus or Co-op. That starts this party on this machine only
(net_core.c `netCouchCoopStart`): the ENet host listens on the loopback at a
port the system picks, and nothing lists it (no LAN beacon, lobby service,
ICE; friends presence says "local", never joinable; vr_menus.cpp skips the
lobby keepalive). The joined players become its local seats with the devices
they joined with (input.c `inputCouchCoopAdopt`), and the party's menus open
at mission select with player 1 driving. Everything after is online co-op's
with local players: split screen by seat, the solo watch per view, revives,
and a pad's START drops in during a mission (Select Character in its view
first). Back to the folders or the mode select ends the party
(front.c `gevrCouchCoopLeave`; the title stage is not reloaded). Not
tested by script yet: a mission's end back to the party's menus.

## Headset test plan

0. One headset, the host alone: Launch shows the folders; pick one, then
   Dam / Agent / briefing / Start. The intro plays and skips; START opens
   the watch (objectives, abort) while guards keep shooting; the radar and
   its health/armour arcs sit together. Abort: debrief "aborted",
   statistics, Next.
1. Two headsets: host Co-op; the other joins. Each picks a folder, then
   follows the host's mission select, briefing and Start. Both spawn near
   the start; guards move, shoot and die the same on both.
2. Client shoots, punches and grenades guards; host does the same. Guards
   fire at whichever player is nearest; both players take damage.
3. Complete an objective on each headset (Dam: a room, the alarms). Both
   see "Objective X: completed"; the watch shows the same list.
4. Let one player go down; the other stands beside them for 3 s. Then let
   both go down: "MISSION FAILED", the mission reloads after 8 s.
5. Finish Dam: "MISSION COMPLETE" on both; Facility loads; check each save.
6. Mid-mission, a third headset joins: it appears beside a teammate, dead
   guards lie dead, removed ones are gone.
7. The host quits mid-fight: a client takes over within seconds, and guards
   carry on (patrols may restart their list from where they stand).

## Enemy gun drops (#114, 2026-10-04)

The joining player could not see or collect a dead guard's gun. Client
guards bypass the host's death code, which calls `propobjSetDropped` to
prepare a projectile before `chrTick` detaches the weapon. `coopSyncHand`
only set `CHRHIDDEN_DROP_HELD_ITEMS`; without that preparation, `objDrop`
returned false and left the gun attached to the guard.

The client now calls `propobjSetDropped(prop, DROPTYPE_DEFAULT)` before
queuing the drop for each disappearing hand weapon on a dying/dead guard.
The normal character tick detaches and activates it, using the held gun's
world position when visible, or the guard's position when off screen.
Ordinary pickups remain per headset, and protocol 18 is unchanged. Live
guards putting away or replacing a gun still use the existing paths.

Validation at code commit `88c978e`:

- The new native regression failed on the original code: the client gun
  stayed attached after the drop tick. It passes with the preparation call.
- `python port/tests/test_multiplayer.py`: all 63 tests pass. The drop
  fixture extracts the production hand sync, projectile preparation,
  `objDrop`, detach/active-list functions and the character's drop loop.
  It covers both hands and dual guns, dying/dead states, visible/off-screen
  placement, repeated updates, local removal without recreation, separate
  host/client copies, and live hand removal/replacement. World services and
  collection removal are stubbed; this does not test inventory awards or
  headset rendering.
- `android/gradlew.bat :app:assembleDebug --console=plain`: successful,
  arm64-v8a with NDK 25.1.8937393; the APK identifies code commit `88c978e`.

**Pending acceptance:** two headsets, Dam or Facility. Have the host and
client each kill guards with bullets and explosions; both should see the
guns fall and collect their own weapon/ammo. Picking up one headset's copy
must leave the other's available. Repeat with a guard dying outside the
client's view, then look back and collect the drop. Watch through several
guard updates to confirm a collected gun does not reappear.

Historical drops from guards already removed, or dynamically spawned
guards that died before joining, are not reconstructed by this fix.

## Mission gadgets and the tank (#128, #129)

A host-only script can give Bond an item with `AI_BondCollectObject`, and
Dr Doak can instead drop the door decoder. Either way the pickup landed in
one slot, on the host, and the other headsets' watch never listed it.
Guard guns stay per headset. A mission gadget does not: bomb case through
the watch magnets, plus the DAT tape. The Golden Gun and the flag token are
unchanged (they already use `netSendSpecialTaken`); keys and mission items are
shared too since #446 (below).

`gevrCoopGrantItem` adds that gadget to every occupied, non-spectator slot
and tells the party (`NET_COOP_EVENT_GRANT` up, `NET_MSG_COOP_GRANT` back
down). A second grant does not add a second copy.

Background lists have no guard slot, so "Bond" was the host. A list with a
prop runs as the nearest living player, the same choice a guard already
makes. A client standing with Dr Doak is who the script sees.

## The whole party in background lists (#356, #357)

Most background lists have no prop, so their "Bond" was whoever happened to
be the current player when the lists ran. Egypt's Golden Gun room counted
one player's steps on the floor pattern; the others walked through without
setting off the guns or opening the case. `tools/audit_coop_player_tests.py`
lists every such test in the 20 missions: background lists hold 190 room
tests, 243 held-item tests, 34 near-pad tests, 4 far-from-pad tests and 5
height tests.

Each of those tests now asks the party (chrai.c `GEVR_PARTY_TEST`,
net_coop.c `gevrCoopPartyTest*`): the list's own player first, then every
other player who can be targeted (not down, not a spectator, not still
choosing a character). "In this room", "near this pad", "holding this" and
"below this height" pass when anyone does, and that player is the list's
Bond for the rest of its run, so the next step (a door, an item, a held
gadget) acts on them, and the run's later tests ask only them: Cradle's
"in the shaft room" then "below this height" is one player, never one in the
room and another fallen elsewhere (which killed the party), and Surface 1's
exit needs the same player in the room and low. The next run asks everyone
again. "Far from this pad" passes only when everyone is: the
lists use it to wait until nobody can see a spawn or hear a sound.
`chrlvAllChrTick` puts the current player back after every list. Guard
lists keep their target. A held-item test just after a gadget use still
asks the user's hands (#241).

A client's press of a console or switch set `RUNTIMEBITFLAG_ACTIVATED` on
its own headset only, and only the host runs the scripts that ask "was it
activated?" (24 tests: Aztec's disk drive, launch mainframe and exhaust bay
switch; Dam, Facility, Runway, Surfaces, Frigate, Caverns). The client now
reports the object's tag (`NET_COOP_EVENT_ACTIVATE`); the host sets the
flag, and the list that takes it treats the presser as Bond. An older host
ignores the new event; protocol 29 is unchanged.

Using a gadget on an object (door decoder, bomb defuser, data thief,
explosive floppy, DAT tape) did not depend on co-op at all: the use starts in
the move tick, where the on-screen props were the last barrel pass's (lv.c,
traced along the gun), not the player's view. The floppy found nothing in
front of Aztec's drive, host or client, while the B press at the same spot
found it. In a headset the barrel follows the hand, so a use worked or not
depending on where the hand pointed. The use now queues
(`gevrGadgetUseQueue`) and the search runs after the frame's own view, where
the B press runs (`gevrGadgetUseFlush`, chrprop.c).

A wall switch linked to a door (setup "LinkProps": Dam's gate switches,
Facility, Aztec) moved its door on the presser's headset only: a script or
host door goes out from `doorActivate`, a used door from `propdoorInteract`,
but a switch's door from neither. The player's own press now sends the
linked door's state as a used door (chrprop.c `gevrInteractObjectOnline`);
each receiver already runs the switch link itself, so a received door is
never sent on.

Checked with two hidden PC copies (host + client over 127.0.0.1, the level
hook, warps), each against the build before the fix:
- Egypt: the client alone on the last tile of the floor pattern opens the
  Golden Gun case (the host's script closes the room behind them and opens
  door 1); before, nothing. A wrong tile under the client springs the trap.
- Aztec: the client's press of the disk drive shows "This disk drive is
  connected..."; before, nothing. The floppy, by the host or the client,
  uploads Q's guidance data and completes objective A; before, nothing for
  either. The client's DAT tape on the launch console starts the countdown,
  their press of the exhaust bay switch opens it, and the shuttle launches
  ("Launch shuttle: Completed").

Using the door decoder, data thief, bomb defuser, explosive floppy or DAT
tape sets `PROPSTATE_ACTIVATED` on that headset only. A client reports the
object's tag (`NET_COOP_EVENT_GADGET`); the host sets the bit, and
`AI_IFBondUsedGadgetOnObject` opens the door. Protocol 18 is unchanged:
an older build ignores the new message and event numbers.

The tank on Runway and Streets keeps one set of globals
(`g_WorldTankProp`, `g_PlayerTankProp`, `g_PlayerIsInTank`,
`g_PlayerTankYOffset`, `g_BondCanEnterTank`). Co-op ticks every player
through `MoveBond`, and another player's tick cleared those globals, so
the rider fell through the hull. A remote tick now borrows a cleared copy
and puts the rider's state back. Leaving the deck re-enables hull
collision even when the pointer is dropped. Enter, exit and tank shells
stay on this headset's player.

Only the driver's headset moved the tank, so the others saw it parked
where it started. The driver's headset now sends its tank's pose
(`NET_MSG_COOP_TANK`): position, hull heading, turret heading and pitch,
and whether the gun flash shows. It goes 20 times a second, unreliably,
while the player drives, and once more reliably when they get out. The
host poses its own tank and relays the message to the others. Every
headset poses the same tank as the driver's `MoveBond` does: hull matrix,
tile, rooms, collision and the turret the model is drawn with. A tank a
teammate drove in the last second cannot be entered here. Older builds
ignore the new message type; protocol 18 is unchanged.

## The Surface 2 mine (#130)

Surface 2's background list watches the remote mine. Stuck to the tagged
helicopter, it starts a ten-second countdown and then the script destroys
the aircraft. Any other settled remote mine fails that objective ("Bomb
incorrectly placed"). Shooting the mine does not: the helicopter stays
invincible until that countdown.

Co-op was taking the multiplayer weapon path, which hangs a world copy of
the equipped item on the player. That copy is a settled remote mine, so
equipping the mine failed the objective before it was thrown. The hand
keeps the solo mine (no world copy). Guns still get one, so other players
can see them.

A thrown mine is simulated on every headset. The list runs only on the
host, and the host's copy of someone else's mine can land somewhere the
thrower's did not. The host now leaves that mine in the air until the
thrower's headset reports where it stuck (`NET_COOP_EVENT_MINE`: the
object's tag, or -1 if it landed free). The host parents its copy there,
and the list sees the same thing solo would. A co-op mission also uses
the solo fuse on a thrown mine. Protocol 18 is unchanged.

## Five reports from one session (#374, 2026-11-29)

A Windows client with an Android host, v0.5.29.

**Dropped guns.** The copies lay metres apart and one player's pickup did or
did not take a teammate's depending on the guard (a setup guard's gun has an
index every machine shares, a spawned guard's is a pool slot that does not).
The user's call: one gun for the party, as in Perfect Dark's co-op, where a gun
is one object and whoever touches it takes it, ammo and all (PD has no ammo
sharing). So `net_coop.c` names each copy by the guard's slot as the host
numbers it and the hand (`gevrCoopGuardDropped`, from `objDrop`):

- Every machine still drops its own copy, but it flies as the host's does, the
  way a guard's grenade's copy does (`NET_MSG_COOP_SHOT`): as the host's copy
  drops, the host sends its throw (`NET_MSG_COOP_GUN` 67, `NET_COOP_GUN_FLY`:
  where it starts, its orientation, speed, acceleration and spin, the
  projectile's flags), and each client's copy starts from that
  (`propobj.c gevrCoopGunFly`) and flies through the same projectile code. A
  throw that arrives when the copy has already flown 6 ticks is left alone, so
  a copy never jumps back to the hand. The shared seed
  (`gevrCoopGuardDropSeed`) still makes a late copy's own throw like the host's.
- When the host's copy comes to rest (`gevrCoopGuardGunRested`, from the
  projectile's landing and, for any other end of its flight, `coopGunHostTick`),
  the host sends its place and rotation (`NET_COOP_GUN_REST`). Each client's
  copy, once it lies still, slides the rest of the way there over 0.3 s
  (`coopGunClientTick`, eased; `propobj.c gevrCoopGunPlace` finds the tile,
  rooms and light for each step). It never jumps; with the same throw the
  slide is 0.0 units.
- A pickup anywhere (`netSendObjectPickup` -> `gevrCoopGuardGunTaken`) sends
  `NET_COOP_GUN_TAKEN`; the host removes its copy and passes it on, and every
  other machine removes its own. The game frees a collected object before it
  reports the pickup, so the copy is found by the object, not by whether it
  still lies there (that was the first version's bug: no word went out).
- A word about a guard whose slot has since been reused (spawned guards reuse
  slots) is ignored after five seconds.
- Only guns: keys, documents, gadgets (`gevrCoopSharedGadget`), mines and the
  Golden Gun keep their own paths, a setup pickup or the special item path.
- A v0.5.29 peer ignores message 67: its copies lie where they fell.
- A shot that knocks one (#377). `objHit`'s bounce threw only the shooter's
  copy, so on a client the gun moved away on its own screen while the host's
  stayed, and its next shots seemed to hit the floor. Now the host knocks its
  copy (`propobj.c gevrCoopGunKick`, `objBounce`'s knock with no owner, as an
  ammo crate's) and sends that flight as it sent the throw
  (`NET_COOP_GUN_KNOCKED`, the FLY payload); every copy flies it from there,
  wherever it lay or flew, and rests and slides as after the drop (the host
  says its place again). A client's own shot asks the host
  (`NET_COOP_GUN_SHOT`, the shot's direction in the world) and its copy moves
  when the host's word comes; a teammate's shot played on another screen moves
  nothing there (`gevrCoopGuardGunShot`, from `objBounce`). Both ops are new
  in v0.5.32; v0.5.30 and v0.5.31 drop them (their sizes are not their ops').
  With an older host a new client's shot moves nothing, and the host's shots
  move its own copy only, as before; an older client knocks its own copy only.

Two PC copies on Dam (the test hooks `spawn3`, `arm`, `kill600`): every client
copy flew from the host's throw and came to rest 0.0 units from the host's; the
client walked onto one and the host's copy went, and a gun the host took went
from the client's screen. Tests: `coop_drop_native.c` (the throw, the slide,
taken, items, with the production tracking and `objDrop`) and
`coop_world_native.c`.

**Destroyed objects.** Each machine kept its own health for a drone gun, a
crate or a console, and saw a teammate's shots only through that teammate's
copy. A client's drone gun went off on its screen and went on shooting the
host, whose own gun was still alive (each machine's drone gun aims at and hurts
its own player). `objExplode` now tells the party (`NET_OBJECT_DESTROYED`,
action 6 of `NET_MSG_OBJECT_STATE`): the attacker's machine for its own player,
the host for anyone's. A receiver destroys its copy the way a script does
(`gevrNetObjectDestroyed`, the damage that is left through `objApplyDamage`)
as that player's, so the blast is its owner's and shown once. A client may
speak only for itself; glass and doors keep their own paths. Protocol 30 is
unchanged: a v0.5.29 host relays the action and a v0.5.29 receiver ignores it.
Two PC copies on Jungle: the client's destruction of the drone gun on pad 481
(and ten props beside it) arrived on the host, whose log shows the gun "off".
A late joiner is not told what was destroyed before it arrived.

**No controls in the next mission.** Reported after the host's End mission
from the pause window, never after the watch's Abort; both run the same code
(`netCoopMissionEnded`). Not reproduced: two PC copies of v0.5.29 came through
End mission, the menus and a second Dam with the client walking. A lockout
with the same symptoms was found and fixed: `joyCheckStatusThreadSafe` pauses
the N64's controller thread with two queued requests, which the port's
`joyPoll` answered on later calls; a second stage load after exactly one poll
lost its enable request and left `g_ContPollDisableCount` at 1, so no pad, key
or button was read again (the mouse still turned the view) until a restart.
The port now runs the check directly, and logs a load that close to the last
(`joy: a stage load N controller polls after the last one`). What would bring
two loads that close for a client is not known, so the report is open until a
client's log says.

**Aim mode on a client.** The mouse's and a finger's crosshair offset was
kept in player 1's tick only (bondview2.c), while the mouse belongs to the
local slot online: for any player in another slot, nothing moved while aiming.
The same slip as the look fix of 2026-11-09.

**Down on a flat screen.** A downed player crouched on the other machines
only. Their own crouch now reads as a squat while down (`gevrDownedCrouch`,
flat screens only), so the view drops and returns on the revive, and a couch
seat's body crouches too. The reporter's suggestion, a lying pose for a downed
teammate, is not done.

## The shared gun audit (after #377, 2026-11-29)

**A full weapon pool.** `weaponCreate` has 30 slots; when they are full it frees
a gun lying on the floor, an off-screen one first. Each machine's pool is its
own (its teammates' guns in hand, the guards it arms, the spawns), so each
freed a different gun: a gun the party shares went from one screen only. Its
record then still named the slot, so a REST or a knock for that guard's gun
moved whatever gun the pool put there next. Now a shared gun is freed only
when the pool has nothing else to give, and then from every screen: the
machine that needs the slot says so as a pickup does (`NET_COOP_GUN_TAKEN`,
`gevrCoopWeaponEvicted`). Never freeing one would leave a full floor with no
slot for a spawned guard's gun or a thrown grenade. `objFree` tells the
records whatever it frees (`gevrCoopObjectFreed`), so a record never names a
freed object; a pickup, which frees its copy before it reports it, is still
told once. `setupFindObjForReuse` never frees a setup pickup for a gun (its
`PROP_TYPE_SMOKE` test is `PROPDEF_COLLECTABLE`'s number), so setup pickups
are left as they were. Tests: `test_coop_shared_gun_not_evicted`,
`test_coop_freed_gun_forgets_its_record`.

**A living guard's drop.** A guard that surrenders, is hit hard enough, or is
told to by its list (`AI_DropObject`, `AI_ChrDropAllHeldItems`) drops its gun
while standing. Only the host runs guard AI, and `objDrop` named only the
default drop type's gun, so the host's surrender throw was its own and a
client, seeing the hand empty, freed its copy: the gun lay on the host's
floor only. Now `objDrop` names the gun for every drop type (a guard's grenade
and its hat keep their own paths), seeded as before. On a client the host's
throw (`NET_COOP_GUN_FLY`) drops the copy from the guard's hand
(`coopGunDropHeld`) and it flies from there; a hand the host's state shows
empty keeps its gun for up to 0.5 s waiting for that throw
(`coopGunLetGo`), so a gun put away or swapped still makes no floor gun.
Test: `test_coop_live_guard_drop`.

**A guard's key on a client (#379).** v0.5.32, flat co-op: "keycard, keys
dropped from NPC are totally invisible and unpickable by the client". A guard
carries its key as a setup object fixed to it, out of sight; the host drops it
with `chrDropItems` (at its death, its surrender, a script's command). A
client runs no guard AI, so its copy of the guard kept the key, hidden and out
of reach, until the body was removed and the key with it. Now `objDrop` names
a carried setup object by its setup index, the one `NET_MSG_OBJECT_STATE`
uses, and the host sends its throw and its place as for a gun, with
`NET_COOP_GUN_ITEM` (0x10) or'd into the op and the object's setup type in
the hand byte. The client's guard lets go of its copy when the throw comes
(`coopGunDropHeld`); it flies from the host's throw and slides to the host's
place. Taking it is still the setup pickup's word (`NET_OBJECT_PICKUP` by
index), so the other copies go and an objective counts once. An older peer
drops the new ops (no op of its own; their hand byte is not a hand). Keys a
script makes at the moment it drops them (`AI_TRYDroppingItem`, a pool object
with no setup index) are not covered. Test: `test_coop_guard_key_drop`.

**A shot setup pickup.** A setup gun, armour, a magazine or a key lying on
the floor bounced, when shot, on the shooter's screen only and with its own
random numbers (ammo crates and guards' guns were already routed). Now it has
the shared gun's treatment by its setup index (`NET_COOP_GUN_ITEM` with SHOT,
KNOCKED and REST): the host knocks its copy, every copy flies that knock and
slides to where the host's comes to rest, and a teammate's shot played on
another screen moves nothing there. The object stays the setup's pickup, so
taking it (`NET_OBJECT_PICKUP`) and the objectives that ask for it are as
before. A runtime object with no setup index (a thrown knife, a hat knocked
off a guard) keeps the game's own knock. `test_coop_world.py` now lists every
function that gives an object a flight of its own (`PROJECTILE_SITES`, with
the reason each is the same on every screen): a new one fails the test until
someone decides whether it needs routing. It also checks that `objBounce`
routes all of `objIsCollectable`'s types. Known gap from that list: an object
falling because its support was destroyed (`objFall`) falls with each
machine's own random numbers. Test: `test_coop_pickup_shot`.

**A late joiner.** A player who loads the mission after guns have dropped (a
late join, a rejoin after a drop) heard none of the throws, places or pickups
before it. Its copies of dead guards' guns lay where its own copies fell,
guns already taken lay there again, and where the host had removed a guard
the joiner's copy went with the guard's body. The host's roster now begins
with the party's guns, to that player only and reliably
(`coopGunSendRoster`): `NET_COOP_GUN_TAKEN` for each one taken, and for each
one lying still `NET_COOP_GUN_LIES` (op 6, new: REST and then the item). The
joiner's copy slides to that place if it is on the floor; a guard there still
holding it lets go of it there; where the guard is gone a copy of that item is
made there. Items (a key, a shot pickup) come the same way with
`NET_COOP_GUN_ITEM`. To be able to say what was taken, a taken gun now keeps
its record (marked taken) instead of freeing it. A gun still in flight when
the roster goes out is told when it lands, as for everyone. An older joiner
ignores op 6 and keeps its own copies. Test: `test_coop_late_join_guns`.

## v0.5.32 co-op reports (#379, #380)

**Mission outros, on a client: black and could not be skipped.** Skipping:
the last scene's list sets `stop_time_flag` (`AI_TriggerFadeAndExitLevelOnButtonPress`)
and only the host runs lists, so only the host's press faded the scene out
and ended the stage. A teammate's press (A, B, Z, Start, R, L, a new press)
while its seat follows the host's scene now sends `NET_COOP_EVENT_SKIP` (12)
to the host, which, if a scene is waiting on a press, runs the same fade-out
on its own player (`bondviewOutroFadeOut`, the solo press's code moved into
one function). The stage's end then reaches everyone as the host's does. An
older host ignores the event. Test: `coop_items_native.c test_outro_skip`.
Black: not found by reading. Two reads of `s_gevrCinemaOn`, one flag per
local seat, tested the array itself (always true): the host's cutscene
camera was used for every seat and every teammate's copy was hidden in any
`POSEND` view. Both now ask the seat being drawn. That keeps a split-screen
seat that is not following in its own view, but would not black a lone
client's screen. Logs that should settle it: the host logs once a second
during a scene or an outro (`coop: host view: camera mode, fade, timer,
stop_time_flag, pad`); a client logs each seat's start and end of following
and once a second while it does (`coop: seat N cutscene ...: camera mode,
fade (and the host's), eye, pad, camera tile room`).

**Facility's decoder door: open for one player only.** A client used Dr.
Doak's door decoder on the locked door (tag 0x26, door 102, lock 0x08, shuts
itself after 900 frames). The host's list took the use and opened the door on
every screen, but the door then shut itself, still locked (only Agent's
branch unlocks it), before the teammate arrived, and no player could open it
again; guards' own `doorActivate` ignores locks, so it only opened again for
them. The class: a locked door a host list opens for a player. Now
`AI_DoorOpen` on a locked door, opened for a player within 4 m (the gadget's
user, else the list's Bond), holds it open (`PROPFLAG_DOOR_KEEPOPEN`) while
any standing player is still on the side that player stood
(`gevrCoopHoldScriptDoor`, `coopHeldDoorTick`). Then it shuts itself as solo,
still locked. Each machine runs the door's own timer, so the host tells the
others to hold it and to let go (`NET_OBJECT_DOOR_HOLD`, action 7 of
`NET_MSG_OBJECT_STATE`, new; an older machine ignores it and its door shuts
on its own timer). A downed player does not hold the door. A door opened for
guards (no player near it) is as solo. A late joiner is not told of a hold.
Test: `coop_items_native.c test_script_door_hold` (the client's gadget event,
the list's bytes, one door message, the timer passing with a player still
outside).

**Client pickups that fail (#380).** "Walk over a gun several times and the
client won't pick it up." No client-only refusal was found in
`objTickPlayer` by reading. One was found in the shared gun's copy:
`objTickPlayer` takes a pickup only if the walk from the player's floor tile
to the gun ends on the gun's own tile. `gevrCoopGunPlace` (each step of the
slide to the host's place) and `gevrCoopGunFly` (the host's throw) found the
copy's tile by searching down from the point. On a slide up a step, the
point is below the step, so no tile was found and the copy kept the one it
had left: a player standing at it could not take it. Now the tile is the one
a walk over the floor from where it lay reaches, as the projectile's own
flight and the pickup test find it, falling back to a search from 30 units
above (`gevrCoopGunTile`). A settled copy on a flat floor was already
pickable; the native test shows both. For what is left, every refusal of a
shared or setup gun within 1.5 m of a co-op machine's own player is logged,
at most every 1.5 s a gun, naming the check: `coop: player N does not pick up
item I (guard G, settled): <check>; distance across and up; the player's,
the gun's and the walk's floor tiles and rooms`. The checks: marked
uncollectable, not a pickup, still flying, in a safe, full ammo, a force
pull has it, looking down (more than 45 degrees), out of reach (1 m across,
2 m up), a wall between, the walk ends on another floor tile. Test:
`test_coop_shared_gun_pickup`.

**Played (2026-11-29): a background list's door never reached the others.** Two
copies on Facility (Secret Agent): the client's decoder use reached the host,
whose list 0x1007 opened door 102 (setup index 0x66) 180 ticks later, but no
door message went out, so the client's door stayed shut. The host's door,
lock and destroyed words were gated on `netPlayersWereTicked`, which says
"the players ran since the last netPoll". A background list runs before the
frame's players, so for it the flag was always clear. The sends now ask
`netStagePlayersTicked`: the players have run since the stage loaded. That
still holds a stage that is loading. Receiving keeps the per-poll flag. Test:
`coop_world_native.c test_list_words`.

**Played: the decoder door's hold named the wrong player.** Facility's list
takes the decoder's use, plays its sounds, waits 180 ticks and then opens the
door. By then the use's user (`gevrCoopGadgetUser`, that tick only) was gone,
the list's Bond was the host 8 m off, and the 4 m rule let the door shut
itself. The last use a list took is now kept for that list and object for
30 s, once (`coopListGadgetUser`), and the door is held for that player. Logs:
`coop: player N uses a gadget on tagged object T` (the user's machine) and
`used a gadget on` (the host). Played after both fixes, the door was open on
both screens 22 s on (0.95 of the way, both), and shut on both, still locked
(`keyflags 0x8`), once the host had walked through.

**Played, two hidden PC copies (`tools/gevr_coop_playtest.py --scenario`).**
New test hooks in `gevr_cheat.txt` make this possible: `surrender<R>`,
`dropheld<R>`, `carried`, `lists`, `list<ID>`, `tag<N>`, `guns`, `knockidx<N>`
and `objdone`. Every run passed after the two fixes above:
- `surrender` (Dam): two guards gave up alive; their guns lay 0.0 from the
  host's on the client; the client took one and it went from the host.
- `keydrop` (Facility, Secret Agent): guard 36 carries key 437. It died on the
  host; the client's guard let go of its key, which lay 0.0 from the host's.
  The client's shot knocked it, it settled 0.0 from the host's, the client took
  it (`NET_OBJECT_PICKUP` index 0x01b5) and the host's copy went. No #379 key
  comes from `AI_TRYDroppingItem`: the probe of all 20 missions found that
  command only on Cradle, where it drops a grenade. Every guard-carried key
  (Facility, Surface, Surface 2, Bunker 1 and 2, Silo, Archives, Train,
  Control, Aztec) is a setup object.
- `shotpickup` (Facility): armour 314, shot by the host and then the client:
  the same flight, and it settled 0.0 from the host's both times.
- `latejoin` (Dam): four guns dropped and two taken before the client joined;
  the joiner's two copies lie where the host's do, and the taken ones are not there.
- `pickup` (Dam): the client knocks each gun and steps onto it: taken each
  time; the only refusal logged near a gun was "out of reach". The hooks react
  every 0.5 s, so the step landed after the 0.3 s slide each time; the slide
  itself is covered by `test_coop_shared_gun_pickup`.
- `door` (Facility): see above.
- `outro`: on Dam (`--at "pad 330"`, the bungee) both screens are black after
  the jump, the host's too: Dam's list fades to black and waits for the press,
  as solo does. On Facility (`pad 309`) both screens showed the same ending
  scene (shots `outro*_host/client`). The client's B ended it for both. A
  client's own black was not seen.

## A list's guard takes a setup object (2026-12-10)

The release gate's `keydrop` scenario on Facility failed every time: "the same
things lying on both screens: host 4, client 5". The warp to the key's guard
(2e30067f made the warp land there) sets off Dr. Doak's spawn, and his list's
first command, `chr_equip_object(0x00, 0xfd)`, gives him the door decoder
(setup object 376). Only the host runs the lists, so the client's decoder
stayed on the floor. v0.5.34 has the same gap.

Every list command that changes a setup object's place or owner now reaches the
others (`test_coop_equip.py` audits the class in chrai.c):

| Command | Retail uses | How the others hear of it |
| --- | --- | --- |
| `AI_ChrEquipObject` | Facility | new: `NET_COOP_GUN_EQUIP` (setup index; the guard's host slot, body, head); the teammate's guard takes its copy through the same code (`chraiEquipObject`), waits up to 10 s for a guard not made there yet, and a joiner's roster says it again |
| `AI_BondCollectObject` | Facility (Doak hands the decoder over) | new: the host's `NET_OBJECT_PICKUP` frees or hides the others' copy, taking it out of their guard's hands first; the gadget is the grant's (#128) |
| `AI_DropObject`, `AI_ChrDropAllConcealedItems`, `AI_ChrDropAllHeldItems` | Silo, Frigate, Caverns, Facility, Control | the guard's tick drops it through `objDrop`, which tells the party (`gevrCoopGuardDropped`, #377/#379) |
| `AI_DestroyObject`, `AI_MoveObject` | 12 missions | `NET_MSG_COOP_SCRIPT` (#216) |
| `AI_TRYDroppingItem` | Cradle (a grenade) | not a setup object: the item is made for the drop (known limit below) |

The keydrop scenario now also checks that the guards carry the same setup
objects on both screens.

A review found two holes, fixed the same day. The decoder Doak hands over is
tagged, so the host's pickup is `TICKOP_GIVETOPLAYER`, and a teammate only hid
an enabled copy: its Doak kept his (held, disabled), and his death dropped a
second decoder. A pickup that reaches a screen where a guard holds the object
now takes it out of his hands first (`objDetach`, as the host's own pickup
does). And an equip still waiting for its guard came before the pickup on the
host (one reliable channel, the host's order), so a pickup, received or the
local player's own, voids it (`gevrCoopObjectCollected`); an equip never takes
an object a player there holds.

## What a guest hears of the guards (2026-12-23)

Owner, a PC host and a Quest guest on Dam: the guest "could not hear any of the gun fire from the
enemies". Measured on two PCs before the fix: 605 of the guards' shots heard on the host, 2 on the
guest, each guard's first. A guard's gun sounds once, sets `CHRHIDDEN_FIRE_TRACER`, and his own fire
code lets that go every tick; a guest runs none of it (`netCoopPuppetTick`), so it stayed set for
life. The puppet now lets it go each tick and asks for the sound as the host does: all through an
automatic's fire, at the gun's own rate, and once a shot for the rest.

Two more of his sounds came from code only the host runs, and are heard on a guest now:
- **his cry** when somebody else shoots him, from the wound the host sends (`gevrPuppetCry`; the
  shooter hears it as the shot lands, not twice);
- **his body landing**, from the tables his death's animation is in (`gevrPuppetDied`).

The same round, the guest went down and took the dead trigger for a fault: told once, for two
seconds. `YOU ARE DOWN / A TEAMMATE BESIDE YOU REVIVES YOU` now stays up until he is revived.

Tests: `test_coop_guard_tracers_play` (each machine's count of the guards' shots),
`test_coop_blood` (cry and fall), `test_coop_diorama_play` (down, told again, revived),
`test_coop_spawns` (the rule, natively).

## A gun dropped and picked up, and the last round (2026-12-23)

Owner, the same round: "not sure if it was after i dropped and picked up my gun that caused the issue".
Played by script on his Quest as the guest of a PC (`gevr_vrpress.txt` below), and it was a fault, with
two more beside it:
- **A gun dropped with hand reload on came back empty.** The drop clears the gun's magazine record, but
  the hand's switch away from it then filed the same gun as holstered with 0 rounds, and picking it up
  drew that: the trigger only clicked. The switch now files nothing for a gun just dropped
  (`bondview2.c` s_gevrDroppedGun), and the pickup loads as a new gun does.
- **The last round of a magazine was fired by its owner alone.** A move said "no shot" at an empty
  magazine (net_fire_rule.h, so dry pulls show none), and the last shot has emptied it by the time the
  move goes out: every seventh shot of a PP7 was neither seen nor heard by the others, on every
  platform. A shot fired within the last three ticks is now sent.
- **A pull during a reload** showed as a shot to the others from a headset. It is none now.
- In the VR Diorama a gun could not be dropped: the gun hand's Grip and B do it there now.

`trigger:` lines in the log say what each pull fired, or why it fired nothing (magazine, spare rounds,
gun state, hand reload).

A headset on the desk is played with `files/gevr_vrpress.txt`, a line a press: `hand button from held`
(hand 0 off, 1 gun; get_button_state's names; ms), e.g. `1 grip 100 1200` and `1 b 300 900` to drop.

Tests: `test_hand_reload`, `test_drop_weapon_vr`, `test_net_dry_fire` (a2), `test_drop_weapon_sync` (7).

## Names of keys and mission items (#446, 2026-12-26)
A setup's rename records (`PROPDEF_RENAME`) give a key, card or mission item its name, its
pickup line and the item it is in the hand. The original keeps them on the player current
while the level loads; the port's `proplvreset2` leaves the last of the four places current
there, so on everyone's watch, the host's too, such a thing was "-" and could not be chosen.
Aztec's launch protocol data has to be in the hand at the launch computer, so co-op could not finish
Aztec. A new life lost the names as well. They are now the level's: one list for every player
(bondinv.c `s_gevrLevelNames`), couch co-op's players 2 to 4 included.

## Keys and mission items are the party's (#446, 2026-12-27)
When anyone takes a key, a card or a mission item (setup types KEY and PROP: Aztec's launch
protocol data, Silo's boards, the papers), every player has it, as with the mission gadgets.
Owner's choice, over dropping keys for each other: of the 20 missions' locks one takes two keys,
Bunker II's safe (flags 0x30, on two guards), and with one each it stayed locked for both; and a
player who left took theirs along. Guns stay with whoever took them. No mission asks for one of
these to be given up again (its objectives' deposits are gadgets).

- `NET_OBJECT_PICKUP` already names the setup object to every machine: each gives it to its own
  players (net_coop.c `gevrCoopItemTaken`), with the pickup's own line. A list's (Archives) too.
- A new life, or a spectator back in play: every machine tops up its own players twice a second.
- A late joiner's roster names each one (`NET_COOP_GUN_TAKEN` with `ITEM`, before the guards it
  removes); an older version drops the message, so the protocol number stays.

`test_coop_items.py` (`party_items`), `test_multiplayer.py` (coop_drop_native), `test_level_names.py`
(four players, two lives, two levels) and `test_coop_keys_play.py`: `gevr_coop_playtest.py`
`--scenario keys` and `keysjoin` on Bunker II, `launchdata` on Aztec.

## Known limits (best effort)

- Guard shots make no wall sparks on clients.
- Scripts that test "Bond" (rooms, items, cutscene control) test the
  player the guard is targeting; a background list asks the whole party
  (#356). When a client sets a list off, the list's commands on "Bond"
  (lock the controls, equip or hide weapons, Dam's bungee push) land on the
  host's copy of that client, not on the client: Dam's jump still ends the
  mission, but the client is not pushed off. A list started by one player
  in a loop (Cradle's shaft) may be ended by another standing where it
  checks.
- A driven tank is seen moving, but its engine and tread sounds play only
  on the driver's headset.
- A co-op player's held mine, bug, camera, plastique or bomb case has no
  world model, so other headsets do not see it in the hand. Guns still do.
- After a host change, objective events only the old host had (a client's
  photo or deposit) are not carried over; the stage flags are.
- Guards a host spawned show the old chrnum on clients for a clone (cosmetic).
- Scripted and ending cutscenes (branch coop-cutscenes, not yet played on
  two headsets): the host streams its cutscene camera (eye, target, the pad
  that places it among the rooms), its screen fade and "no control"
  (NET_MSG_COOP_CINEMA, 20 Hz, a change of state reliable). The others watch
  through the host's camera, their own player standing; every other
  player's copy is out of the shot except the host's, who is Bond. Bond's
  cinema animations reach the others only as the host's moving copy; script
  music is now relayed with the world effects (see [#216](issue-216-coop-world.md)).
- A dead guard's gun is one for the party (#374), with the keys it carried (#379);
  an item a script makes as it drops it (`AI_TRYDroppingItem`) is still per headset.
- Shooting a gun out of a guard's hand, or its held grenade, does nothing
  (the hit is the host's to apply, and that path skips it).
- Scripted destruction, movement, flags, monitors, gas and sound now have
  shared effect/state paths; see the [20-mission audit](issue-216-coop-world.md)
  for remaining vehicle, physics and late-join audiovisual limits.
