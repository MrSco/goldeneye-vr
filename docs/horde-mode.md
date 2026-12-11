# Horde mode (#189)

First playable implementation, not yet headset-accepted. Horde uses ordinary
armed GoldenEye guards and their existing movement, animations and gun combat.
The wave structure is the Zombies reference; enemy behavior stays GoldenEye's.

## Playing

Choose **Online → Host → Game → Mode: Horde**, then **Host**: it goes straight
into the run's setup break. You can play alone, or with up to four humans, who
join the running game. LAN/direct-IP hosting uses the existing transport; an
internet lobby is optional for LAN play. The host picks any of the 26 original
GoldenEye campaign maps and multiplayer arenas, including Statue, and the
starting wave (1-50) in the game, on Multiplayer Options (see
[The setup break](#the-setup-break)); Agent difficulty. A later start brings the points the skipped
waves would have paid (500 + 400 per skipped wave). The launcher disables
multiplayer for other campaigns.

- Friendly fire defaults off and has its own saved Horde preference.
- Start with a PP7, 42 starting rounds and **500 points (credits)**. Each wave break lasts 15 seconds.
- **The run waits for the host (setup break).** See [The setup break](#the-setup-break).
- Eliminate the whole wave, including enemies still queued to spawn, to advance.
- Every door the level lets open is open and stays open; locked and padlocked
  doors stay shut. Wall buys and the box stand clear of doors.
- **Special rounds:** waves 5, 15, 25... are an **Oddjob swarm** (half again as
  many, small, fast, weak, pistols); waves 10, 20... are **boss rounds** (one
  to three of Jaws, Xenia, Oddjob, Trevelyan and Ourumov, ten times a guard's
  health and more per player, AR33 or RC-P90). Bosses take damage without
  hit stun or flinching; lethal hits still kill them. Xenia carries a grenade
  launcher and switches to an AR33 at close range or near obstructing scenery.
  Swarm Oddjobs run at 288% normal guard speed on wave 5, rising to 320%.
- **Enemy kinds:** from wave 4 about a quarter are armoured Janus marines
  (175% health), from wave 8 about a fifth Janus special forces (150%); both
  carry the next gun up. Guards run 2% faster each wave (up to 140%) and their
  accuracy starts at 1.0 and climbs 2% a wave.
- **Two guns:** you carry two (the PP7 is the first). A third gun from a wall
  buy or the box replaces the one in your hand, or the older one; the prompt
  says which (`... FOR PP7`). The Moonraker Laser has a 20-shot pool (two on
  pickup, ten more per crate).
- **Call of Duty Point System (per-player credits):**
  - **Non-lethal hit:** `+10 PTS`
  - **Standard body/limb kill:** `+60 PTS`
  - **Critical headshot kill (`HIT_HEAD`):** `+100 PTS`
  - A kill no player is known to have caused (no player hit the guard) pays nobody.
- **Call of Duty Mystery Box (`950 PTS`):**
  - Located at one of four candidate box pads in the arena, shown by an ammo crate that moves with it. Stand near the crate and hold **B / Reload-Activate** for **1.5 seconds**, or reach a hand to it and hold **Grip** for **1.5 seconds**, to spend `950 PTS`. A grip away from a station (a holster, a pickup, a door) buys nothing.
  - Claiming a rolled weapon, wall guns, armour and explosive buys use the
    same hold. A tap still reloads. Each hold buys once and requires release.
    Out of reach a moment (the hand off the gun, a step back) pauses it, the time
    kept, and back at the same station it goes on (owner 2026-12-07: buying felt
    "kinda janky"). Another station, losing tracking, opening a menu or being
    downed cancels it. The game log has each hold: `horde: hold on ...`, where it
    paused and how far the hand was, and what a station answered (`horde: station
    says ...`). Ammo crates log as they drop, are reached, and are taken or refused
    with the reason (`horde: crate N ...`).
  - The prompt, B, the grip and a hold all take the nearest station in reach, so the
    prompt names the station B or a grip would buy (the box used to come first: beside a
    wall buy it showed the box). A body is measured to the station's pad, from 150 cm below
    to 150 above it on a level. Your House's pads lie on its floor, so there it counts from
    30 below to 250 above: a standing player's eyes are ~167 up, and with 150 a player
    standing at a station lost its prompt, B and the host's yes (the test headset lay on a
    desk). A hand in Your House is measured to the thing it sees, the marker on its wall,
    table or floor, within 50 cm across and from 50 below to 80 above it. The host takes a
    buy from a body within the prompt's reach and a quarter, or a hand's reach plus a
    metre of arm, whichever is more, and logs a refusal (`horde: KLOBB for slot 0 refused:
    ...`). The prompt's station is logged as it comes and goes (`horde: slot 0 at ...`). A grip at no station logs the nearest one and
    how far the hand was (`horde: the gun hand's grip at no station: ...`), and each
    station's pad and marker are logged when placed (`horde: station N, ...`).
  - Cycles through 12 GoldenEye weapons (Cougar Magnum, ZMG 9mm, Phantom, RC-P90, Auto Shotgun, Sniper Rifle, Silver PP7, Gold PP7, Moonraker Laser, Golden Gun, Grenade Launcher, Rocket Launcher) for 3 seconds, then presents the rolled weapon for 8 seconds for the buyer to claim.
  - **Teddy Bear relocation:** After 4+ uses at a location, rolls have a 20% chance (guaranteed by the 10th use) to trigger a Teddy Bear relocation, refunding `950 PTS` to the buyer and moving the Mystery Box to another room's box location.
- **Wall Buys:** Eight stations sell weapons, full Body Armor or explosives: Klobb
  `500 PTS`, Shotgun `750 PTS`, KF7 Soviet `1200 PTS`, D5K Deutsche
  `1400 PTS`, AR33 Assault Rifle `1800 PTS`, Body Armor `1500 PTS`,
  two grenades `500 PTS`, and two proximity mines `750 PTS`.
  Grenades and mines are consumables outside the two-gun limit; buying them
  leaves both guns equipped/carried. Full explosive pools cannot be bought locally.
  Armour stays at 1500 pending full-lobby balance feedback.
  A newly acquired gun comes with one magazine, added to any rounds you hold. Owned weapons cannot be
  repurchased for ammo, and rolling an owned Mystery Box gun gives no ammo.
- **Ourumov's briefcase:** Each Ourumov boss death drops one shared briefcase,
  expiring after 60 gameplay seconds. The host rolls a team-wide **Nuke**
  (kills current wave enemies; queued spawns remain), **Max Ammo** (fills each
  player's owned reserve ammo pools, including carried explosives), or
  **30 seconds of Insta-Kill** (positive player hits kill wave enemies,
  including bosses). A second Insta-Kill refreshes the timer. Pickup checks
  distance, floor and intervening scenery; only one player can claim it.
  At most four briefcases exist, with old drops replaced when necessary.
- **Enemy ammo drops:** One in three actual enemy deaths drops a shared crate;
  bosses always drop one. Walk
  over it to collect ammo for each ammo pool used by your owned weapons, once
  per pool: 32 pistol/SMG rounds, 24 rifle rounds, 8 shells or 6 magnum rounds.
  Special ammo grants one round per two crates collected. A crate goes to
  one player; both players cannot claim it. The host validates distance,
  doors and floor connectivity; objects do not stop it (they once did, so a player in a
  house desk's box, or a level crate or station marker on the way, was refused unseen).
  The `crate<D>` cheat hook (gevr_cheat.txt) drops a test crate D cm from Bond
  (test_house_horde.py). At most 24 crates exist, expiring after 60
  gameplay seconds; old crates give way to new ones. There is no automatic
  intermission resupply or purchasable ammo refill. These quantities are
  initial tuning values pending multiplayer balance testing.
- **Guard Health & Weapon Progression:**
  - Guard health (`chr->maxdamage`) scales by `+15%` per wave from `100%` on Wave 1 up to `400%` on Wave 21+.
  - Guard loadouts progress across waves from DD44 Dostovei (Waves 1–2) to Klobb (Waves 3–4), D5K Deutsche (Waves 5–6), KF7 Soviet (Waves 7–9), AR33 (Waves 10–12) and RC-P90 (Waves 13+). Guards' guns stay with their bodies so dropped weapons cannot accumulate.
- Stand beside a downed teammate for three seconds to revive them at half
  health. Horde checks intervening scenery/doors and floor height. Everyone
  down ends the run; a solo down ends it immediately.
- A HUD message announces each wave with its enemy count, player points and defeat;
  during a break the countdown stays on screen until it ends. Standing near
  the Mystery Box or a Wall Buy shows its prompt in the world, over the station
  (gunfire.c `gevrDrawWorldLabel`), facing you, not on the screen's bottom line:
  the thing and its price on top, what B or the grip does, or why not (`NEED 250
  MORE PTS`), on a line of its own, every line wrapped to fit (owner 2026-12-10:
  "pinned in my view" and cut off at "NEED"). Each view draws its own player's,
  a headset's in the room at the station; the log has each one as drawn (`horde:
  slot 0 prompt over SHOTGUN at ..., 3 lines, 41 of 41 letters: ...`). Each Wall Buy is marked by its gun,
  enlarged and turning above its pad; body armour by a vest. Station models
  cannot be picked up.
  The pause menu shows points, cleared waves, time, total kills and revives. Once the
  run ends, the host can select **Retry Horde**. **Leave party** returns to the
  launcher. Campaign saves, completion times and unlocks are not awarded.
- Players in the launcher party enter the setup break together; a countdown
  waits for their maps to load. An arrival plays as soon as its map has loaded,
  mid-wave too (it watches while loading; owner, 2026-12-08: "be able to join at any
  time"). A player can watch and play again at any time (docs/spectator.md); one
  that was down when it went to watch, or quit the game while down and joined
  again, plays again only at the wave's end. The
  wave's player scaling is fixed when that wave begins. A player leaving does
  not reset the run.
- A solo host's pause menu freezes gameplay. With teammates, gameplay continues
  while a player has their menu open. Defeat freezes gameplay for everyone.

All participants must use this build (protocol **29** adds the setup break); protocol **25** added briefcase powers and
consumable grants to Horde snapshots, alongside the full map catalogue in Horde
and Deathmatch. Older builds are incompatible. Shared ammo drops, guard generations and
the optional AI ally remain supported. The companion
follows the party without counting as a wave enemy or a human survivor; see
[AI ally](ai-ally.md). The app release number has
not been bumped or published by this change.

## The setup break

Owner decision, 2026-11-24: "the first wave waits for the host". Every fresh
run (the launch, Retry Horde, a restart on another map) loads in a **setup
break**: the preparation with its clock held.

- Players spawn, walk around and can buy from the box and wall buys with their
  starting points. No guard spawns, and nothing hurts anyone, friendly fire and
  the world included (`net_core.c` `netDamageAllowed`). The run's time does not
  count. A box roll still finishes.
- The bottom line says who starts it, refreshed each second: the host's own
  seat reads `HORDE SETUP - MENU: START WAVE n`, everyone else
  `HORDE SETUP - WAITING FOR HOST`. A quarter split-screen view gets the short
  forms (`MENU: START WAVE n`, `WAITING FOR HOST`), as the deathmatch notices
  do (`horde_rules.h` `hordeSetupStatus`).
- **START WAVE** (the host): the first wave comes after a 5 s countdown
  (`HORDE_START_TICKS`). With another map chosen it reads **Restart on new
  map** and reloads the run there, latched as a retry is, into a new setup break.
- **Host settings, in the game.** The host sets the map (Horde's own 26 maps;
  A on the row, or the window's Map photos, opens the Select Stage photos
  filtered to them) and the starting wave (1-50). They are pending match config
  (`CFG_HORDE_STAGE`, `CFG_HORDE_START_WAVE`) and saved as the launcher's
  `HordeStage` and `HordeStartWave`. In the setup break a new wave applies at
  once, its points with it (the skipped waves' 400 each, up or down, on top of
  whatever the players spent or earned since); a new map applies at START
  WAVE. During a run both wait for Retry Horde.
- **Where: the Multiplayer Options folder** (`docs/in-game-match-setup.md`),
  GoldenEye's own, in each player's view (on the headset, the HUD panel). It
  opens by itself in every setup break (arriving, Retry Horde, a restart on a
  new map), for every local player, once per load. Its rows: **Level** (A
  opens the photos filtered to Horde's maps), **Starting Wave**, **Friendly
  Fire** and **AI Ally**, the host's and dimmed for everyone else, then the
  player's **Characters** (Select Character), then Drop Out (a split screen's
  guest) or Full Menu (the pause window). No handicaps: PvE. Its START tab is
  **START WAVE n** for the host (**RESTART ON NEW MAP** with another map
  chosen) and WAITING FOR HOST, dimmed, for the others; START WAVE closes the
  folders for the countdown. Outside the setup break there is no tab, and the
  host's changes wait for Retry Horde.
- **START.** In the setup break a pad's START (the headset's Menu) opens the
  folder, and in it START is the START tab. With a split screen every seat's
  START is its own folder at any time (`input.c` `inputHordeStart`; a new seat
  in the setup break gets it on Select Character). One player's START in a
  run is the online pause window, as before: its Match tab has a
  **Multiplayer Options** button, and **Start wave n** and **Retry Horde**
  beside Resume. Not the campaign watch, which has nothing for a Horde run.
  The rows are `mpmenu.c`'s `s_lobbyRows` entries HORDE MAP, STARTING WAVE,
  FRIENDLY FIRE, AI ALLY and START WAVE, which the folder views.
- **Late joiners** arrive in the setup break and play at once, as in any
  break; the snapshot tells them it is held.
- **Host migration.** The new host inherits the held break from the last
  snapshot, its line changes to `MENU: START WAVE n`, and START WAVE is its own.
- **Dedicated server.** Nobody plays on the server, so nobody can press START
  WAVE: its break ends once a player is in and loaded, into the full 15 s
  preparation (`net_horde.c` `netHordeTick`), as its deathmatch warmups start
  by themselves. (`gevr-server` still refuses Horde: not yet tried on a server.)

Protocol 29 (the version the per-player handicaps bumped, not yet released)
carries it: one more byte, `HordeState.setup`, at the end of
`NET_MSG_HORDE_STATE`. A snapshot holding the break outside the preparation, or
with a value other than 0 or 1, is refused.

Co-op's host rules are in the pause window's Rules tab: **Friendly fire**
(live) and **AI ally** (the host's `VrAlly`, GoldenEye's campaign only; from
the next mission or retry). Fast reinforcements was already the Settings tab's
Game rules row. Horde's are the folder's (above). The launcher no longer has
either: its Host page goes straight into the match.

## Implementation

`src/game/gevr_arena.c` and `gevr_horde.c` derive the arena from the player's ROM.
Campaign maps use their existing guard pads, navigation and common guard body.
Multiplayer-only maps load their retail multiplayer setup and gain native guard
waypoints/groups from floor tiles, linked through shared edge midpoints. Those
maps use Russian soldiers for ordinary waves. The intro inventory/cameras,
mission actors/objectives and background mission AI are replaced or suppressed.
Doors' key requirements are cleared; doors that can open are opened and held
open during stage load. Held doors reject normal movement requests before
those requests clear the keep-open flag or play sounds. This fixes Horde's
repeated-close loop; the similar campaign report still needs a reproducible
location/build. Facility doors that leave dead ends are unchanged. Spawn and station candidates must connect to the start
through both guard navigation and floor collision, including closed doors and
path blockers. This filtering runs before world snapshots so late joiners derive
the same stations. Stations prefer pads at least 320 units from a door.

The launcher, saved settings, validation and map labels share the catalogue in
`net_match.c`: Horde lists its first 26 entries, and Deathmatch also lists the
seven "(Full)" campaign levels of the multiplayer maps that have a mission
(stage code `LEVELID | NET_STAGE_FULL`). Protocol 25 separates it from older
builds' smaller map lists. See [all-map support](issue-219-all-maps.md) for the map checklist and
validation limits.

Wave guards use the existing persistent chase-and-attack AI. Spawn candidates
must be away from every living player, outside direct sight on the same height,
and connected to a player's navigation waypoint. If no hidden spawn succeeds
for five seconds (for example on an open outdoor map), visible spawns are
allowed for that wave while keeping the player exclusion distance. Native spawn collision checks
still apply. Failed spawns retry without spending the wave quota. Guards request nearby blocking doors once a second. Guards stalled
out of sight get a path retry after six seconds and a replacement after
eighteen seconds without a kill reward.

The director advances on the gameplay clock once per simulation tick. Initial
concurrency targets are 8/12/16 for one/two/three-or-four players. Actor storage
is reserved at stage load; dying actors have separate cleanup time. Wave quotas
flatten after wave 40 and arithmetic is bounded. These caps need device tuning.
Ragdoll snapshots keep their separate cosmetic limits and settings. With
ragdolls on, Bodies stay is local to each headset, including Horde: the host
cannot force another client's count. With ragdolls off, animated body retention
is disabled online; Horde's dead actor cleanup runs separately after five seconds.
Snapshots skip duplicate native pose/hit-list work and cull against the current
render view. Forty-eight detailed physics bodies still require Quest frame-time
measurement; see [playtest fixes](horde-playtest-fixes.md).

The host owns phases, spawning, damage resolution and run statistics. Regular
co-op guard replication, hit routing and downed-player behavior are reused;
campaign menus and mission endings remain separate. Horde snapshots include the
run epoch, revision, phase clock, quota, RNG, next enemy ID and statistics.
Each guard's network token combines the run epoch and spawn generation. Spawn,
state, hit, removal and AI messages carry that identity, preventing an old
slot's traffic from affecting its replacement. Pending spawns can be cancelled
by removal before a client has a free actor slot.

Late joins receive the director and guard roster. Host takeover retains local
enemy identities through the existing slot remap and reconciles outstanding
quota against adopted actors. A run retry advances the world epoch. Mode
discovery uses a distinct listing value, 127, rather than a campaign flag.
The lobby service's `create` validation accepts stage bytes 0–255 and filters
joins by protocol, so this first playable mode needs no service deployment.

## Validation

- Android `assembleDebug` and 31 JVM unit tests passed during implementation.
- `python3 port/tests/test_horde.py`: production director, production adapter
  against a synthetic map/world, 45 simulated minutes, slot exhaustion,
  repeated death accounting, despawn replacement, safe pads, finalized armed
  spawns, ammo drops/defeat, snapshots, malformed/old-epoch rejection, guard
  identities, seeded continuation and mode validation. Feedback regressions
  cover 90-tick B/grip holds and cancellation, separate explosive counters,
  boss identification, Xenia's near/blocked/clear fallback, Ourumov's once-only
  drop and all three powers. Extracted production engine hooks verify scaled
  camera-to-world grip conversion, boss flinch suppression and held-door sounds.
- `python3 port/tests/test_coop_spawns.py`: existing 40-guard reinforcement burst
  across three clients, plus Horde slot reuse, stale state rejection, duplicate
  roster handling and cancelled pending generations.
- Existing launcher layout, co-op start, intro, debrief, item and reinforcement
  regressions, four guard-weapon lifecycle checks and 33 production multiplayer
  core checks passed, including solo
  Horde readiness, PvE rules and prevention of deathmatch resets. Linux
  execution of the Windows-oriented core, item and
  reinforcement harnesses used a temporary compiler wrapper for system headers,
  pointer-conversion warnings and `libm`; production/test sources were retained.

No ROM or Quest is attached to this environment. This synthetic run does not
measure headset performance or establish that every map route feels good.
Before merging/releasing, play solo and two/four headsets: check starts, doors,
stairways, spawn visibility, both players' gun damage, revives, join/admission,
host loss in each phase, defeat/retry, and at least 45 minutes of combat on
Quest 2/3 with optional HD/Bean/ragdoll settings. In particular, tune swarm
speed, explosive prices and armour with a full lobby, and verify Xenia's
projectiles in tight rooms. Shared team currency remains a future milestone.
