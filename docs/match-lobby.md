# The pre-match lobby

An online deathmatch party gathers in a quiet lobby before each match: no
map loaded, no character models or guns, the file select's music quietly
under it, every player's Multiplayer Options folder up. Everyone sets their
character, health, team and loadout and readies up; the host sets the match
and presses START; then the map loads for everyone at once. After the match
everyone comes back to it for the next map's vote. It is GoldenEye's own
multiplayer setup in the front end, played online.

Owner decisions (2026-11-25):

1. The lobby is the default; the host can turn it off (the old drop-in
   warmup).
2. In the lobby nothing is drawn but the menus: no map, music, character
   models or guns. The map and everyone's choices load when the match starts.
3. An optional warmup (practice on the map) after the lobby's START: Off by
   default, the host picks 30 s, 60 s or 2 min.
4. Music: the file select's music, quietly.
5. The lobby is pages of the folder, like the menus before it, for one player
   or four, flat or in a headset (owner, 2026-12-28: "we should normalize all
   the lobbies... we want consistancy like all these was built into the native
   game and screens"). Until then it was the pause window for one player and a
   half-screen folder each on a split screen.
6. Dedicated servers run the lobby too.

## The host's rules

Two lines of the lobby's Rules page, the pause window's Rules tab and a
match's folder (the host's; dimmed elsewhere), saved in
`goldeneye-vr.ini` and in the match config (`NetMatchConfig.lobby` and
`.warmup`, protocol 29, which is unreleased, so no bump):

| Row | Values | What |
| --- | --- | --- |
| Lobby: | On (default) / Off | `MpLobby`. Off: hosting and RETURN TO LOBBY go to the live warmup on the map, as before |
| Warmup: | Off (default) / 30 s / 60 s / 2 min | `MpWarmup`. Shown with the lobby on: the practice between the lobby's START and the match |

The launcher's Host page has the same Lobby switch ("Lobby before each
match") for hosting with it off.

## How it runs

`port/src/net/net_core.c`. The lobby is a round whose stage is the title
stage: `NetRoundSettings.lobby` (one byte at the end of the round settings,
in every message that carries them), so `netRoundLoadStage` loads
`LEVELID_TITLE`, as co-op's menus do. The phase stays `NET_PHASE_WARMUP`,
so READY, the votes, START MATCH, the countdown and joining are the
warmup's.

- **Hosting** (`netLobbyHostLaunchMatch`): with the rule on, the first round
  is the lobby. Joiners land in it.
- **The clock**: none in the lobby (`netWarmupClockSeconds`); the host
  starts it. A dedicated server starts once every player is READY, or 60 s
  after the first one is (`port/server/server_host.c`). A headless test
  client READYs by itself.
- **START** (`netTryHostStartRequest`): everyone READY, a 5 s countdown in the
  lobby (`NET_LOBBY_COUNTDOWN_SECONDS`); then the map loads with the latched
  choices (`netHostRoundTick`), straight into the match, or into the Warmup
  rule's practice, after which the match starts as a warmup's does. Alone in
  the lobby, START practices on the map.
- **After a match** (`netHostContinue`, at the end of the results): everyone
  back to the lobby (`netHostEnterLobby`). Shuffle and Playlist turn then, so
  the lobby shows the next map; a vote goes on in the lobby until START.
- **RETURN TO LOBBY** during a round or the practice: the lobby. During the
  lobby's countdown the row is Cancel Start.
- **A dedicated server left empty**: back to the lobby (`netHostIdleReset`).
- The silence and idle clocks don't run in the lobby (nothing sends poses).

Joining mid-match still drops straight into the match.

## The pages

`src/game/front.c` `MENU_MP_LOBBY` on the title stage (`menu_init` sends the
title stage there whenever the round is the lobby), the file select's music
quietly. `src/game/gevr_lobby.inc.h` (part of `mpmenu.c`: its rows, screens
and authority) draws them with the folder's own pages (`front.c`
`frontFolderPageBegin`), so they look, sound and are worked as Practice and
Host a Game are.

| Page | What is on it |
| --- | --- |
| Lobby | Match, You, Invite (A copies the join link; the code stands there), Settings and Friends (the panel), then a table of who is here: Player, Character, Device, State (Host, Ready, Waiting, Watching), Ping, and Team in a team mode. The title counts them: "Lobby (3 of 8, 1 watching)". A vote that is owed is the first line |
| Multiplayer Options | GoldenEye's own: players, scenario, level, length, weapons, health, teams, bots, music, and Rules. Only the host's to change; dim, with "The host sets this", for everyone else. While the next round is voted on, each player's Map Vote and Weapons Vote too; the host's Level and Weapons are played when nobody votes |
| Rules | Handicaps, faces, dual wield, loadouts, next round, Lobby and Warmup, Ask for Votes Now, the fun rules. Two pages |
| Player Options | This player's character, team, health, loadout, watching the next round (a host who watches: playing it), the favorite map and weapons, and Sound |
| Sound | Music, effects and voices as on the watch (a click on an arrow of "< 80% >" steps it down or up), the microphone, Talk (Open mic, Push to talk, Toggle) and Mute Everyone |
| A player | From the table: their character, device, ping, state and friend code, then Add Friend and (the host's) Kick, which asks first. A bot: its character. The page is that player's, not their slot's: should they leave, it goes, whoever has their place (`netSlotOccupant`) |
| Leave the Match? | What PREVIOUS on the first page asks, on Stay |

- **START tab**: the host's START (alone: Practice on the map), CANCEL while
  the match is counted down; for everyone else READY and NOT READY.
- **PREVIOUS**: a page back, B's as everywhere. On the first page it cancels
  the host's countdown, or asks before leaving.
- **Select Character, Select Stage, Handicaps and Teams** are the game's own
  screens; the page that opened one comes back.
- **A split screen**: each local player has a page of their own, two side by
  side, three or four in the quarters, each 4:3 (`gevrLobbyPageBox`), driven
  by their own pad. The mouse, the finger and the wheel are the first
  player's; over another player's page they are nobody's (`front.c`
  `frontPointerElsewhere`). A new pad's START joins and is READY; Leave there
  is that player's alone.
- **A vote** (Next Round on Vote, or the host's Ask for Votes Now) takes each
  player who owes one to Map Vote; leaving it without voting puts "Vote
  for the next map" first on the Lobby page. The host's START closes the vote
  as its countdown begins (`netBallotOpen`), for a photo page left open too;
  a countdown stopped opens it again. A host alone has no vote.
- **Settings and Friends** opens the panel over the lobby; B, Escape or Back
  closes it, and nothing under it takes the press.

`gevr_mpoptions.c` has the pages' shape with no game in it (which row is on
which page, what PREVIOUS goes back to, the parts of the screen;
`mpoptions_rows_native.c`). The lobby's state is per slot
(`gevrSeatMenu`, `s_lobbyView`), as the title stage has no players.
`gevr.log` says what each page shows ("lobby: slot 0 sees ..."), which
`test_lobby_pages_play.py` plays by.

**The co-op party's lobby** (`gevr_online.c`, the Hosting page) is the same
page: Choose the Mission, Invite, Voice, Settings and Friends, Faces, Drop
Weapon, Stop Hosting, and the same table under them. START goes to the
missions. Its guests see the host's mission screens.

## The keys

As on every folder page: a click or Q is A, a right click, E or Escape is B,
Enter or Tab is the START tab (what a pad's START is), the arrows step the
lines, the wheel moves a line or turns a page. Escape did nothing on the
folder's pages until 2026-12-28.

## The pointer on the game's screens

Select Character, the Select Stage photos, Handicap and Teams take the
headset's laser (a flat window's mouse) as the pages do, in the lobby and
in a match where the screen is on the virtual screen (owner, 2026-11-25:
"consistent and polished"): `front.c frontPanelPointer`. Each screen notes
where it drew what may be pointed at (`frontPanelHit`); the pointer takes
over when it moves and gives way to the stick or the d-pad, and the trigger
(Z) or a click (A) chooses:

- Select Character: a side portrait slides the strip to it, the centre one
  chooses it (the strip moving under a still pointer would run on if the
  hover moved it).
- The photos: the hover moves the highlight, a click chooses; the scroll
  arrows step a row.
- Handicap: the arrows step the health; the host's seat picks a player's row.
- Teams: a side's column picks it.
- Every footer's A: and B: words are its buttons.

The photos and portraits are the textures the HD pack replaces (the "HD +
AI" pack has them).

## The internet game list

The game reports the lobby as its own phase, `lobby` (`vr_menus.cpp
gevrLobbyPhaseName`, `port/server/server_lobby.c`), which the lobby service
(goldeneyevr.com `services/lobbies`) lists as "In lobby" and idles as warmup:
30 minutes alone from its last phase change. The launcher's list says
"(in lobby)". The service must have it before a game sends it: an older one
refuses the phase, and the game's lobby would drop from the list.
