# GoldenEye VR multiplayer

This is an experimental native Quest multiplayer mode. It uses ENet and borrows command and serialization ideas from the Perfect Dark PC port. Each headset simulates the match locally; the host relays player state and resolves reported player damage. The launcher can browse public internet games, join an unlisted private game by code, or join a friend's game from the Friends panel ([friends and invites](docs/friends-and-invites.md)). LAN and direct IP remain available.

## Network setup

- Use the same APK version on every headset. The game and discovery protocol in this source is **26** (force pull, catch and disarm; 25 added Horde's briefcase powers, 24 all 26 maps in Horde and Deathmatch, #219). Earlier builds cannot join; LAN discovery and the internet lobby list filter by protocol.
- The host's lobby is **Public** (listed for everyone under Join > Public), **Friends** (unlisted, offered to the host's friends on their Friends panel; anyone else needs the code) or **Private** (the code or an invite). The friends service and its invites do not touch the game protocol.
- Join > Public has a **Servers** choice: All games (the default), Dedicated servers (keyed servers, `docs/dedicated-server-operators.md` "Server keys"), Player-hosted games, or **Custom server**, which joins a server by name or IP (`host[:port]`, default port 27007) and remembers the last eight. Direct IP takes names and ports the same way.
- The host listens for ENet game traffic on UDP `27007`. If another program on that computer holds 27007 (a GoldenEye VR dedicated server, another copy of the game), the host takes the first free port from `27050` instead and logs why: `net: Hosting on UDP port 27050 instead of 27007: ...`. LAN beacons name the port the host holds, and internet games do not use it; Direct IP players add `:27050`. A server's `--port` is that port or an error.
- LAN discovery broadcasts on UDP `27008`. If discovery does not work on the Wi-Fi network, connect to the host's local IP directly.
- Internet games use the lobby service at `lobbies.goldeneyevr.com` for discovery and ICE signaling. Native libjuice carries ENet datagrams directly where possible and through Cloudflare TURN when needed, so players do not configure router forwarding. The host can have a mix of LAN and internet players in the same lobby of up to eight.
- TURN is a fallback, not a gate. A headset publishes its session once STUN has found its public address; a relay candidate is added when the lobby service issues credentials (UDP 3478, with UDP 443 as a second server for networks that block 3478). If the relay is refused or unreachable, the join still goes ahead and only fails against peers that hole punching cannot reach (symmetric or carrier-grade NAT, typically phone hotspots). The log line `net: ice <id>: no relay candidate` records a direct-only session. "No internet path found" means STUN itself failed.
- Internet hosting requires the lobby Worker in [goldeneyevr.com `services/lobbies`](https://github.com/MrSco/goldeneyevr.com/tree/main/services/lobbies); the Cloudflare TURN key is optional and capped per month there. If the Worker is unavailable, LAN and direct IP still work.
- Signaling is pushed over a WebSocket to the Worker (`/v1/lobbies/:code/socket`) where the client has one: the Quest (`LobbySocket.java`), the PC (WinHTTP; libcurl 7.86+ with WebSockets on Linux and the Android flat builds) and dedicated servers (`tools/gevr_lobby_bridge.py`). A join request reaches the host in well under a second instead of on its next 4 s poll, the answer reaches the joiner at once, and the host's heartbeat rides the socket, so a hosted lobby makes no HTTP requests while it waits. Without a socket (iOS, Ubuntu's own libcurl, a refused upgrade, a heartbeat unanswered for 10 s) the client polls as before and tries the socket again after 60 s. The log says `Lobby socket open` or `lobby: socket open`, and why when it polls instead.
- The host picks the stage (all 26 campaign maps and multiplayer arenas, including Statue and Cradle, and in Deathmatch the whole mission level of Facility, Caverns, Egypt, Bunker II, Archives, Statue and Cradle as "(Full)"; see [Full Deathmatch maps](docs/full-deathmatch-maps.md)), the player count, a character and the weapons (the game's own multiplayer weapon sets, Slappers only to Golden Gun). The LAN list on the Join tab shows each game's stage, weapons and players.
- A match supports up to eight player slots (protocol 16, issue #88). The host picks the count, two to eight, on any stage: the launcher's **Players** beside the stage, or the **Players** row on the pause screen's **Rules** tab (default four, saved as `MpMaxPlayers`). It travels in the match config (`max_players`); a team scenario takes its own size instead. The count cannot drop below the connected players or a connected slot; in a match a new count applies from the next load. The host launcher requires at least two players, all ready, before launch.

## Horde

Mode **Horde** lets the host pick any of the 26 campaign maps and multiplayer
arenas under **Host > Match > Map**, including Statue. Play endless waves with
regular armed guards, solo or
with up to four humans. Hits and kills earn points for the Mystery Box and Wall Buys.
Everyone down ends the run; the host can retry from the pause menu. An optional AI ally joins the party (Rules > AI ally). Enemy ammo drops replace
wave/shop refills. Every headset needs the same build.
See [Horde mode](docs/horde-mode.md) for
implementation details and remaining hardware acceptance. Older protocol notes
below describe prior releases.

## Co-op campaign

Choose **Co-op mission** in the launcher for up to four players. Each player
uses their own local save folder; the host selects the mission and difficulty.
v0.4.7 includes these fixes:

- Dead guards' hand weapons drop on joining headsets, with independent
  pickups for each player. Taking your copy leaves teammates' copies available.
- Mission start preserves your chosen save folder. If the host starts before
  you finish choosing one, the first local folder is used; a missing save
  reports no recorded best time instead of crashing mission Statistics.

The reported invisible Bunker ending cutscene on a joiner remains unresolved.
Two-headset acceptance for the new gun-drop behavior is pending. See
[co-op notes](docs/issue-94-coop.md),
[debrief crash analysis](docs/crash-a16b05b5-coop-debrief.md) and
[v0.4.7 changes](docs/releases/v0.4.7.md) for validation and limits.
Protocol 18 is unchanged by these fixes.

GE-X gun and arm replacements are local options. Only a player enabling them
needs the additional prepared ROM; everyone still needs their own GoldenEye
ROM and the same APK version. See [GE-X setup](docs/gex-setup.md).

## Implemented messages

- `NET_MSG_HELLO`, `NET_MSG_WELCOME`, `NET_MSG_LOBBY_STATE`, `NET_MSG_LOBBY_READY`, and `NET_MSG_LOBBY_CHARACTER` manage the lobby. A player whose name is already in a slot on a dead connection takes that slot back. After a host migration `HELLO` names the slot the player had and `WELCOME` names the host's slot (protocol 8).
- `NET_MSG_LOBBY_HANDOFF` (protocol 8) gives each client the internet lobby's code and owner token, the LAN beacon's name and the party size, so an elected host can carry the match on (see below).
- `NET_MSG_STAGE_VOTE` and `NET_MSG_STAGE_VOTES` (protocol 8) carry each player's next-map vote to the host and the tally back. `NET_MSG_ROUND_RESET` then names the next round's stage.
- `NET_MSG_START_MATCH` sends stage settings, character choices, player count, and the initial random seed.
- `NET_MSG_PLAYER_STATE` sends position, movement, head angle, stance, weapon ID, firing input, controller pose, (protocol 7) the right gun's barrel in world space and (protocol 10) the owner's health, armour and death. Remote movement and held weapon models use this state; the copy's shots leave the owner's barrel; the copy's life follows its owner: a copy takes no damage of its own (the host's damage events are applied to the local player only; a copy just plays the hit sound), it dies when its owner reports dead, credited to whoever last hurt it on that headset, and a copy dead where its owner lives respawns. So every headset counts the same deaths and the score agrees. Remote 6DoF hand posing is not yet applied to character models.
- `NET_MSG_HIT_REPORT` sends a locally detected hit to the host. The host applies it and sends `NET_MSG_DAMAGE_EVENT` to the clients.
- `NET_MSG_RESPAWN` sends the respawning player's spawn pad and facing angle through the host. Each receiving headset runs GoldenEye's respawn routine for that player.
- `NET_MSG_PROJECTILE` (protocol 7) sends a thrown or launched projectile (grenade, knife, mine or other thrown object, launcher round, rocket) with its spawn point, velocity and orientation. Each receiving headset runs the same spawner for that player's copy, so the projectile flies and bounces everywhere.
- `NET_MSG_EXPLOSION` (protocol 7) sends a damaging explosion the player caused. Receivers create it where it happened, remove that player's nearest projectile, and damage objects; hits on players still come only from the owner's hit reports. Bullet puffs and world explosions stay local.
- `NET_MSG_OBJECT_STATE` (protocol 7) sends a door the player used (its new state) or a pickup the player collected. Receivers animate the door or remove the pickup on the same regeneration timer.
- `NET_MSG_VOIP_FRAME` carries sequenced 20 ms Opus voice frames on the unreliable voice channel. The host validates and relays client frames.
- `NET_MSG_FORCE_PULL` (protocol 26) carries a force pull's phases (fly, hold, release, done, cancel, disarm) from the puller to the host, which settles claims on the same pickup and relays it. See [Force pull online](#force-pull-protocol-26).

The host relays every player event to the other clients. `NET_MSG_FIRE_EVENT` and `NET_MSG_MATCH_END` are protocol scaffolding. Discovery uses a separate UDP beacon rather than these game messages.

## Remote players on this headset

Each other player is a local player slot whose position is overwritten from the network each tick (`port/src/net/net_player_sync.c`). Its stand tile is walked along with the position (or found below it after a snap), because the copy's rooms and its model's height come from that tile; a stale tile filed the body in a room the view never draws (v0.3.4). The copy's gun is kept loaded so its trigger pulls fire instead of clicking and reloading. Each copy then gets its own view pass without the drawing (`lv.c` gevrRemotePlayerPass: a camera on the owner's barrel, room visibility, the on-screen prop list and the props' matrices for that camera, its projectiles stepped there, as split screen does for every player), and its shots are traced in that pass from the owner's barrel, with impacts and object damage but no player damage; their sound is placed by distance and direction. Your own shots get the same treatment when a hand fires more than 35 degrees from where you look (round a corner, beside or behind you): that hand gets a pass with the camera on its barrel before your head pass, so a player outside your view can be hit without looking. Solo keeps the head pass alone, as Perfect Dark VR does. Only the local player's gun reaches the controllers' haptics or the motion-throw state.

The copy's body aims where its owner's barrel points: its torso pitch and its turn off the view are computed from the barrel each tick (`field_2A08/field_2A0C`, what `playerTick` reads for a drawn view), since online the copy's own view is never built. The chr's `aimendback` is `playerTick`'s alone: written elsewhere in degrees it stood whenever an animation blend skipped that write, and the torso pitched through whole turns each time the copy changed step. The turn toward a strafe step advances once a frame, not once per view pass. A copy's crouch comes with the state, not as a C-down press (which stepped it back or turned its look, by control style).

Melee: the copies swing when their owner does, on the trigger or on a swing of either hand (`gevrHandChopTick`): the swing is heard from where they stand, a landed slap plays its punch on the player hit, and the damage still comes only from the owner's hit report. The ROM has no third-person slap animation (GoldenEye's split screen shows none either), so the copy's arm does not move.

Known limits of protocol 8: guns dropped by a dying player and picked up are not mirrored (they live in a per-headset pool, so only setup objects carry a shared identity, in events and in the late-join snapshot). A copy's mine tripped by a moving object goes off locally without its owner's explosion. Glass another player breaks is broken here when their copy's traced shot hits it, which can differ from their own headset by a frame of position. Explosions caused by shooting another player's live grenade or mine can happen twice, once from the shooter and once from its owner's fuse. Other players' hands do not move (the held gun models are the ROM's third-person `PROP_CHR*` models; there are no better ones).

## In-level lobby, voting, and host migration

**In-level lobby.** Online, a tap of Menu opens the pause screen (`port/vr/gevr_pause_widgets.h`) on its **Match** tab and a hold opens it on **Settings**; the match goes on underneath. Its tabs, drawn by the launcher's settings renderer from `mpmenu.c`'s live fields and the settings table (`port/src/gevr_settings.c`, [launcher-unify](docs/launcher-unify.md)):
- **Match:** the scoreboard (with Kick for the host) or the co-op party and objectives; Map, Weapons and Scenario; the Next map and Next weapons ballots, and Request votes.
- **Rules:** the host's match options (Players, Bots, Bot count, Bot difficulty, Length, Health, Dual wield, Loadouts, Custom 1–4 and the rest) and the Fun rows (DK mode, Paintball, Line mode, No radar, Hit immunity, Gun size). A client sees them greyed, "Host's choice".
- **Player:** Next round ready, team, character (all 64), personal spawn loadout (Loadout 1–4), Fav map and Fav set.
- **Audio:** Mute mic, Music, Sound effects, Voices, and the host's Voice mode.
- **Settings:** the in-game panel's seven VR settings sections, HD textures and Reset sound.

The footer has Resume; Ready up / Unready, or the host's start button (Request ready, Start match, Next warmup); Return to lobby (Cancel start during a countdown); and Leave match... (co-op: Retry Horde or End mission... for the host, and Leave party...).

**Round transitions.** Settings edits made in the lobby take effect at the next match load; the active round stays frozen on its latched settings. Results screen: host A/START initiates a 20-second countdown; host B returns to an indefinite warmup lobby on the current map; after 30 seconds without host input, continue begins automatically. From warmup, START MATCH initiates a 10-second countdown. At countdown zero, ballots/rotations resolve, and the game reloads once directly into play.

**Spectators.** Late joiners entering during active play or results spectate until the next round. The spectator camera rides a living player's position while preserving independent 6DoF headset yaw. Pressing A/B cycles between living players. Spectators cannot shoot, interact, pick up items, or appear on radar/tags.

**Online dual wielding & spawn loadouts.** Dual wielding supports Off, Doubles (picking up a second copy of a dual-wieldable weapon creates a pair), and Any Two (the left-hand weapon panel allows selecting any held weapon for the left hand). Both hands synchronize aim and firing over the network, with dual view passes for remote copies. Spawn loadouts grant the applied 4-gun kit at initial spawn and respawn. Co-op and Horde leave the host's Dual wield choice behind, and each player's hands work as in solo: in a headset the left hand takes any gun carried and a second copy of a gun makes a pair; on a flat screen a second copy is ammo, and a pair comes only from linked guns (a guard's two), as in the original game (#365). The rule follows the screen, not the device: a headset in its screen mode plays by the flat rule, so a pair it made from a second copy is put away there and comes back in VR, in solo as well.

**Host migration.** If the host quits (the pause menu's exit, or holding Menu) or vanishes (about 6 s of silence), the match goes on: the lowest remaining slot becomes the host and serves the same match from its own slot; the others rejoin it the way they came in, through the same internet lobby or LAN beacon. Slots, characters and scores are preserved for 20 s.

## Eight players (protocol 16)

Issue #88 raises the slots from four to eight. Every slot is still a game player number on every headset (`MAX_PLAYER_COUNT` 8 under `GEVR`; split screen keeps its four, since the front end counts controllers and lays its menus out 2x2).

- **Packets.** WELCOME, the ballot tally (VOTES) and the late-join MATCH_SNAPSHOT outgrew their buffers at eight (67, 17 and 715 bytes); the buffers are larger and a WELCOME or snapshot that does not fit is logged instead of sent short. The combat epoch keeps the host's slot in four low bits. The host's ENet peer pool has one spare for a rejoin, and an internet host takes seven ICE peers.
- **Start pads.** Every headset still deals the start pads from the match seed. Any stage takes any count (the game capped Egypt at two and Caverns, Bunker II and Archives at three, for split screen). A stage with fewer start pads than players gains more at its ammo spots, one per missing pad, each the farthest from every start pad so far (11 to 40 m on the ROM's maps that need them, in line with Rare's own spacing there; the old fallback stood a player 1 m from another). A spot must sit on its floor (not on a table or crate), with floor a player's width around it and no solid object within 1.5 m; a blocked spot tries 60 cm off it in eight directions, as Perfect Dark's `chrAdjustPosForSpawn` does (`bondview_r.c gevrAddOnlineStartPads`, log `spawn: N players, M start pads; K more at ammo spots`). Ammo, not weapon or armour spots, so standing on one hands out nothing that matters. Respawns pick among the added pads too, with the game's own 10 m rule. Only if no ammo spot qualifies does a later slot share a pad, standing a metre off it per earlier sharer (`gevrSpreadStartPad`, log `spawn: slot N shares its start pad`). The pads each stage has are logged at load (`stage: intro cams=... pads=...`).
- **Teams.** Team 3v3 and Team 4v4 (scenarios 8 and 9) play by the game's 2v2 rules with our team sizes. A team is ranked first or second whatever its size.
- **Thrown objects.** An object's owner had two bits (players 0..3); the owner's third bit is bit 20 of the runtime flags (`RUNTIME_OWNER` in `bondconstants.h`), so grenades, mines and rockets of players 5..8 credit and detonate correctly.
- **Controllers.** The N64 had four ports, and the ramrom demos record four. Slots 4..7 read their pads once a frame through `src/joy.c gevrReadSlotPads` (the local headset's controllers, or a copy's trigger), so a headset in slot 5..8 has its controls.
- **Stage look.** Past four players a stage loads its objects, fog, glass and debris budgets as for four (the setup files and fog tables stop at four). Each player past four adds a share to the vertex/matrix buffer that the view passes draw from.
- **Not yet done** (from the issue's plan): batching the host's relayed player states into one packet per client, running the other players' view passes only when they fire, spawn protection, and binaural voice for only the nearest speakers. At eight players the host relays about 6 Mbit/s of player state at 90 Hz, and every headset runs up to fourteen view passes a frame; measure both on a Quest before deciding.

## Bots (protocol 19)

The host can fill a deathmatch with bots: **Bots** in the launcher's match options and on the pause window's **Rules** tab (lobby and warmup only). The choices are **Off**, **Fill empty slots** (every place no human holds, up to the player count) and **Fixed count** (1 to 7). A single **Bot difficulty** covers them all, with Perfect Dark's six steps: Meat, Easy, Normal, Hard, Perfect, Dark. A host can start alone with bots. Co-op has none.

- **What a bot is.** A bot is a real player slot that the host runs the way GoldenEye runs a split-screen player. An AI fills in its controller (`src/game/gevr_bot.c`, 1.1 Honey's layout), and its view is set directly. The game moves it (walls, steps, doors), fires its gun and judges the shot in the bot's own view pass. The game hurts, kills, respawns and scores it. The host owns its slot as a player owns their own (`net_core.c netSlotOwned`): damage applies there, and its moves, hit reports, respawns, projectiles, explosions and pickups go out under its slot. The other headsets see an ordinary remote player. It counts on the scoreboard and can win.
- **Brain.** Perfect Dark's simulants (`bot.c`, `botcmd.c`, `botinv.c`):
  - Choosing a target: one line-of-sight check a tick, round the players. Sight is GoldenEye's own, as a guard sees Bond.
  - Reaction time before the first shot.
  - Aim error: wide while a target is fresh, settling as it stays in sight.
  - Firing only within 45 degrees.
  - Attack distances by the gun in hand.
  - Weapon preferences from PD's rows for its copies of GoldenEye's guns.
  - Pickups: a better gun, ammo when short, armour when hurt.
  - Flag Tag and Golden Gun: the prize on the floor first; a foe holding it is the target; with the flag, run from the nearest foe.
- **Routes.** Multiplayer setups have no path tables, so bots route over the stage's floor tiles (`gevr_botnav.c`: A* over the stan links, corners cut by the game's own straight-walk test). A bot that walks without moving presses B (a closed door), then sidesteps and plans again (log `bots: slot N stuck at ...`).
- **Joins and departures.**
  - In the lobby or warmup, a joiner takes a free slot or a bot's, and a leaver's place goes back to the bots (Fill).
  - Mid-round, with every place taken, the lowest-scoring bot leaves and the joiner drops in on its side at once.
  - Kicking a bot sticks: Fill becomes Fixed with one fewer.
  - Host migration never elects a bot. The new host adopts the bots and plays on, even alone with them.
  - The LAN beacon and the internet lobby count humans, so a game full of bots is still joinable.

## Voice chat

Allow microphone access when hosting or joining to talk. Denying it leaves voice receive available. The lobby uses full-volume voice; in a match voices pan with direction and fade from 2 m to silence at 20 m. Spectators speak and hear only other spectators, without positional attenuation. In play, hold **Menu + physical right B** to toggle microphone mute (displays "MIC MUTED" / "MIC ON"). The mute choice is remembered. Leaving the game or opening the Quest system menu stops capture and transmission.

## Two-headset test

1. Install the same debug APK on both Quest headsets and connect them to the same LAN.
2. On one headset open the launcher's **Multiplayer** tab, stay on **Host** and press **Start Hosting**.
3. On the other choose **Multiplayer** > **Join** > **LAN** (or **Direct IP**). Select the discovered host or enter its LAN IP and press **Connect**.
4. Choose a character on the **Player** tab, tick **Ready**, then on the host press **Launch**.
5. Check movement through doorways, weapon models, shooting in both directions, explosive damage, stereo view while the other player dies or uses the watch, and health and scores after a respawn.
6. Check lobby voice, distance and direction in the match, both mute controls, and continued voice after a death. Repeat with microphone permission denied on one headset to check listen-only mode. The log shows `voice: microphone permission granted` and `voice: capture open, 16000 Hz 1 ch` when the microphone is live, or `voice: capture open failed` with SDL's reason.
7. Protocol 7 checks, on both headsets:
   - Bodies: the other player is visible after spawn, after walking through several rooms, up and down stairs and ramps, and after a death and respawn; the walk animation plays, the name tag shows, bullets hit. The log prints `net: remote N at x,y,z tile room R, prop rooms ... on screen` every 5 s per remote slot.
   - Speed: forward walking speed is the same hosting solo and with two players; strafing is normal in both.
   - Gunfire: remote shots sound like the gun, fade and pan with distance, show a muzzle flash, and hit walls where the shooter aimed. No reload clicking. Your controllers do not buzz when they shoot.
   - Shooting without looking: aim the gun at the other player while looking elsewhere (beside you, behind you, round a doorframe with only the gun through it). They take damage and the impacts land where the gun pointed, on both headsets.
   - Throws and explosions: thrown grenades and knives fly, rockets fly, and explosions appear once at the true spot. Barrels and crates break on both headsets. Log: `projectile tx/rx`, `explosion tx/rx`.
   - World: doors the other player opens open for you; pickups they take vanish for you and come back on the same timer. Log: `object tx/rx`.
   - A v0.3.5 headset cannot see or join a protocol 7 game.
8. Protocol 8 checks (the 2026-09-29 report's fixes), on both headsets:
   - Start: the players spawn on different pads at the match start and after every round reset.
   - Body: strafe left and right with the left stick in front of the other player; their view of your body turns with the step and stays upright, no pitching or twitching. Their torso follows where your gun points.
   - Melee: slap the other player (trigger, or a swing of the hand) with fists; on their headset they hear the swing from you, the hit's punch when it lands, and take the damage; slapping the air is heard as a whiff from where you stand.
   - Countdown: a player joining a warmup starts a 10 s countdown on every headset, the round fades out at its end and in on the reload; after the results, 15 s.
   - Sounds: only the player hit hears their own hurt sound at full volume; the others hear it from that player's position.
   - Doors: the wall over a vertical door does not flicker while the door is up.
   - Quit: leave the match through the pause menu (or hold Menu, then Leave to launcher). On the host the player is gone within a second (log `Peer disconnected`), and a rejoin from the launcher works at once (`is back on a new connection` if the old connection was still listed). Force-quit the app instead: the host drops the player after about 6 s.
   - Next map: pick a map on the NEXT MAP row on one headset, another on the other; the value shows each player's own pick with its count. After the results and the host's exit to the warmup, the reload is on the most voted map (host log `Next map: ...`), and the tie goes to the lowest slot.
    - Host migration: with two players in a match, the host quits through the pause menu. On the other headset the match continues: log `Host left: this headset (slot 1) takes the match over`, then `Hosting the match from slot 1`; alone, the warmup starts. With three players, the host quits: slot 1 hosts, slot 2 logs `Host left: slot 1 takes over; rejoining as slot 2`, `launcher: rejoining ...`, and the new host logs `... is back in slot 2 after the host change`; the match goes on with scores kept, and slot 2 stands where it stood. Repeat with the old host force-quit instead (about 6 s later the same happens). Repeat over the internet lobby (the new host logs `took the match over with the internet lobby`).
9. Protocol 9 checks (the full punch list), on both headsets:
   - In-level lobby: the pause screen's **Rules** tab shows the match options; they change on the host and are greyed "Host's choice" on clients.
   - Ballots & Rotation: both map and weapon ballots are available; in shuffle/playlist modes, next map/set picks are generated from host favorites.
   - Results & Warmup: host pressing A on results triggers 20s countdown; B returns to warmup lobby; START MATCH triggers 10s countdown. The round reloads once directly into live play.
   - Spectators: a late joiner during live play spectates a living player; A/B buttons cycle between living players; spectator voice is heard only by other spectators.
   - Dual wielding: with dual wield enabled (doubles or any-two), both hands fire with independent aim and view passes, and gunfire sounds originate from the firing hand.
   - Loadouts: players spawn with their selected 4-gun kit, equipped with their primary weapon.

10. Bots (protocol 19). Solo first, on one headset:
   - Host with **Bots: Fill empty slots**, 4 players, Normal: the roster shows three bots ("Natalya (Bot)" and so on, state **Bot**, ping —). **Launch** with no one else.
   - In the match the bots roam, fetch guns and ammo, open doors, fight you and each other, die, respawn after their fall, and score. Try Facility, Complex, Caverns and Temple. Log: `bots: floor graph, N tiles, M links` once per stage, and `bots: slot N stuck at ...` for any bot that gets stuck (report the place).
   - Difficulty: Meat misses a lot and is slow to react; Dark reacts at once and rarely misses.
   - Lower the player count to 2 in the lobby: two bots leave. Kick a bot: the mode becomes Fixed with one fewer.
   - Team 2v2: the bots fill the sides you leave open; pick the other side and a bot moves over.
   - Flag Tag: bots go for the flag, chase its holder, and run with it. Golden Gun: they go for the gun.

   Then with two headsets: the client sees the bots move smoothly and fire. Shots and kills land both ways, and the scores agree. A client joining a full game mid-round replaces the lowest-scoring bot at once. A client joining the warmup takes a bot's slot, and the bot comes back when the client leaves. When the host quits, the client takes the match over with the bots (`... bot(s) adopted`).

The mode still needs a two-headset playtest of steps 8 and 9. Also test two separate home networks, a phone hotspot, a four-player and an eight-player game with mixed LAN and internet joins, private code visibility, and reconnecting after a disconnect. Confirm that damage and respawn state agree on all headsets after several kills.

## Tracked head and arm poses

Protocol 22 adds remote headset rotation and both controller poses, including
the empty offhand. Living VR avatars use two-bone arm IK and an independent
torso heading; guns follow their wrists, including left-handed mode. Bots
and players without tracking keep their animations. All players need an
updated build. See [behavior, validation and limits](docs/multiplayer-ik.md).

## Force pull (protocol 26)

Force pull (off by default, `ForcePull` in the ini) works in every online mode.
`NET_MSG_FORCE_PULL` goes from the puller to the host, which relays it:

- **Others see it fly.** Each headset flies its own copy of the prop to the
  puller's tracked palm (a flat player's or a bot's chest). A setup pickup is
  named by its index; a dropped gun or grenade by item and position.
- **Claims.** Two pulls on one setup pickup resolve at the host: the first wins,
  and the other player's pull is refused and drops where it is. Known gaps
  (review, 2026-11-07): dropped guns, guards' guns and grenades (each
  headset's own pool copy) are not settled at the host yet, and a refusal that
  reaches a client after its catch (a round trip over ~0.2 s) comes too late,
  so both players can keep the item or one grenade can blow twice.
- **Catches.** A caught grenade follows the catcher's hand on every headset and
  becomes theirs, so the blast and the kill are theirs.
- **Disarm** is co-op only, not Horde, and decided by the host. A human
  player's gun is never pulled; bots are players, so they can't be disarmed.
- **Guards' grenades, rockets and launcher rounds** (co-op and Horde) now fly
  on the clients as copies that wait for the host's blast; a client can catch
  a guard's grenade.
- A disarmed guard runs for another gun or punches, on the host. Online he only
  punches: a gun on the floor is each headset's own copy.

See [force pull](docs/force-pull.md) for the phases, the test sheet and limits.
