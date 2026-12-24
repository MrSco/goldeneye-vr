# Watching a match (0.5.34)

Owner, 2026-12-01: "we want anyone to be able to easily watch multiplayer games
in action and their starting point should be the diorama view". The browser and
PC spectator could move its own camera and showed its own crosshair on a right
click: "it should just be whatever the player they are viewing sees or does".

A **permanent spectator** (Spectate on a game in Online > Join, the page's
Spectate, or `play.goldeneyevr.com/?watch=CODE`) has two views, on every platform:

- **The Diorama**, where everyone starts: the whole arena from above, its roofs cut
  away, the players named over their heads, a scoreboard beside it. Pick a player
  to follow them (the table moves to them and closes in, their card shows their
  place, points, kills, deaths, device and ping).
- **A player's eyes**: exactly what they see, their gun in hand on a flat screen. A
  headset shows it on its virtual screen too (never in stereo where they stand: the
  world moving under a still body sickens).
  Back out a step at a time: their eyes, then the Diorama following them, then the
  whole arena.

Everyone who waits watches the same way (GE32's, 2026-12-05 audit): a late joiner
waiting for the next round (a temporary spectator), and a player out of the round
(`bondview2.c` gevrSlotOut): Search and destroy's dead, who come back next round,
and You Only Live Twice's out of lives. Once the fall and its fade are done they
start at the Diorama, the death screen's black lifted, with the same keys, pad and
Touch buttons, their eyes and back (`net_core.c` gevrLocalWatches). Out of a team
game's round they follow their own side only (`net_player_sync.c` netCanFollow),
and their Diorama hides the other side's figures and names (netSpectatorHides);
through a teammate's eyes they see what the teammate sees. Their own body, ridden
along with the player followed, is never drawn on this machine; other machines
keep it where it fell (a dead copy takes no moves). Respawned, the watch ends.

**Joining in**: a spectator's READY (the match folder's START tab, PLAY NEXT ROUND, or
its NEXT ROUND READY row) asks to play the next round. When that round's roster is
taken (`netAdmitWatchers`, where `netLatchRoundSettings` freezes it) they play if there
is room, or take a bot's place and side, as a joiner does; with neither they keep
watching. A warmup's START reloads for them (`netWarmupSettingsChanged`). The READY
travels as everyone's (`NET_MSG_LOBBY_READY`, no new message); a match's end clears
everyone's READY but a spectator's, which is its PLAY NEXT ROUND for the round after
(`netHostRoundEnded`); a spectator changing their mind stops no one's countdown. Owner,
2026-12-02: "I hit ready up, but when the next round started, I was still a spectator".

**Watching instead**: a player's WATCH NEXT ROUND (a row of the match folder and of the
pause window's Player tab) asks the reverse: from the next round they are a permanent
spectator, and their READY then asks to play again. The host keeps the ask in the slot
(`NetLobbySlot.watch_next`; a client's comes as `NET_MSG_LOBBY_WATCH`) and takes it where
the roster is latched (`netRetireWatchers`, before `netAdmitWatchers`); a warmup's START
reloads without them. The place stays theirs: a spectator holds its slot, so no bot
takes it. Never a split screen's seat (a spectator brings no guests, as at the join), a
bot's or a dedicated server's; deathmatch and Horde only, and only while the host allows
spectators (`netSlotMayWatch`; a client knows the host's rule from the match config's
`spectators` byte, so the row is hidden under a host that refuses them).

**Horde: at once** (owner, 2026-12-07: "someone in a match can switch to spectating or
join as spectator and then join as teammate to fight together"; 2026-12-08: "if the player
goes down. They don't have to wait to get brought back up or for the round to end, to become
a spectator, they should be able to quit and become a spectator, at any time, and be able to
join at any time. back in"). A run is one long round, so both switches are made during it,
mid-wave too (`net_core.c` netHordeSwitchTick and netHordeMaySwitch; until 2026-12-08 they
waited for the wave's end): a player's WATCH NOW watches at once, a watcher's PLAY NOW plays
at once, placed beside a teammate as a joiner is, unless its watch began in this wave (below). A player arriving mid-wave watches while its
stage loads (its load must not pause the waves), then plays. After a defeat, or while the host
still loads the run, the switches wait for the retry. The rows say NOW in Horde (`mpmenu.c`
gevrRowName; deathmatch's still say NEXT ROUND). Only Horde's four player places can play. The
host's own seat may watch too (owner, 2026-12-09: the Quest host "couldn't switch to being a
spectator to watch the PC client play in my house"): it still runs the run and its START WAVE,
and its switch is in the pause window's footer where Retry Horde waits for a defeat. A headset
watching its own house round has the Diorama and players' eyes as anywhere, the house drawn
plain as a screen without passthrough sees it (`vr_mr.cpp` mr_house_round).

A player who goes to watch **in a wave**, down or up, plays again only at the wave's end
(netHordeHeldOut, worked out on every machine from the slot's own switch, `net_coop.c`
netCoopReviveTick; the row reads PLAY AT WAVE END). It is not a way round a revive (owner,
2026-12-08: "We gotta be careful that you can't exploit it by leaving as a spectator and then
rejoining. If you're down"), nor a way out of a tight spot (owner, 2026-12-09: a player still
up came back at once, beside a teammate). At a break both switches are made at once. One that
went to watch **down** is down no more (no BACK UP, no revive counted), the run's "every player
is down" counts only those fighting, and it comes back on a revive's half health. Watching takes a live player's guns and makes it unhurt;
playing again in the same stage gives both back (`net_player_sync.c` netSpectatorFrame: until
2026-12-08 a player back from watching stayed unhurt and empty-handed until the next load).
Quitting the game outright mid-wave is held the same way, down or up (owner, 2026-12-08: "if
they leave the game entirely and then rejoin the match, it will make them wait until the next
wave, right?"; up too since 2026-12-09): the host notes a player dropped mid-wave by name and address
(`net_core.c` netHordeNoteLeftDown, read before the peer is detached), and an arrival matching
either watches until the wave's end (netHordeRejoinHeld). The list empties at every break.
If **nobody is left fighting** a wave that someone fought (the last one up went to watch), the
run is lost as when every player is down, with its defeat window and Retry Horde (owner,
2026-12-09: the Quest host watched alone mid-wave and the wave ran on with nobody in it; the
owner's pick, "Nobody fighting = run lost"; `net_coop.c` netCoopReviveTick). At a break with every place
watching, START WAVE does nothing until someone plays (`net_core.c` netHordeHostCanStart).
`test_house_net_start` plays it in a house round; `test_horde_watch_now` at a break, the host's own seat, then mid-wave up and down and the last one fighting;
`test_horde_rejoin_down` quits a downed joiner's game and joins it again mid-wave.

**The host watching** (#396, owner 2026-12-03: "host on device x, enter spectator mode,
capture overall gameplay, play on VR as an active participant"): the host's own seat
has WATCH NEXT ROUND too. It still runs the match and keeps its START and the match
settings, as a dedicated server's seat watches; its Allow spectators rule is for the
others. Its way back is the READY every watcher has: the Player tab's NEXT ROUND READY
(PLAY), shown to the host only while it watches, since its START is its READY.
Owner, 2026-12-02: "anyway for a player to become a spectator?" (before, only the
join's Spectate made one).

**The viewer's own settings**: a watch has its own table size, width and roofs
(`vr_mr_spectator_session`), starting from the viewer's own; the arena's framing,
the sticks and the stage fit change only those, so the viewer's saved Diorama
(MrDioramaScale, MrDioramaRadius, also cloud-synced) is as they left it, and a trip
into a player's eyes and back keeps the table as the spectator had it.

**Hearing it**: the level's music plays as for everyone. The game's sounds
(`src/game/gevr_sndpath.c`, through `gevrSpecListener`): at the whole arena they
are heard from the table's middle, by straight lines (the roofs are cut away),
every distance scaled so the edge of the view sounds 12 m off, turned with the
camera or the head; following a player at the Diorama, from where they stand,
turned the same way; in their eyes, as they hear it. Owner, 2026-12-02: the arena
was heard from whichever player it last followed, so a fight in view across the
map was quiet. Voice chat stays at full volume for a spectator, with direction.

## Controls

| | Keyboard & mouse | Gamepad | Headset (Touch) |
|---|---|---|---|
| Follow a player | click them, or their scoreboard row | LB / RB, then A | point at them (or touch them), trigger |
| Into their eyes | click them again; Space or V | A on the one followed; Y | point (or touch), grip, and pull toward your face; X |
| Play the next round | the pause: PLAY NEXT ROUND | the pause: PLAY NEXT ROUND | Menu: PLAY NEXT ROUND |
| Watch from the next round (a player) | the pause: WATCH NEXT ROUND | the pause: WATCH NEXT ROUND | Menu: WATCH NEXT ROUND |
| Next / previous | E / Q; in their eyes a left click too | RB / LB | A / B |
| Back out a step | right click; Backspace, Mouse 4 | B | X (eyes to the table); trigger off the players, or the left stick (the arena) |
| Orbit, tilt | right drag; look keys | right stick | right stick (and table size) |
| Pan | walk keys; middle drag | left stick | left stick |
| Zoom | wheel | triggers | right stick |
| Clean HUD (recording) | H | Back | Y |
| Next floor up (the arena) | F | X | right stick click |

At the arena, Back once more frames the view again (where the players have been).
The flat bindings are `CK_SPEC_*` (`port/include/input.h`), read only while
watching, so they share keys with play; rebind them on Controls > Keyboard & mouse
and Gamepad under "Watching a match" (the in-game pause shows that table alone
while watching, to fit). Controls > Spectating lists every device's controls.

**Prompts** name the buttons of the device used last (`inputLastDevice`,
`inputPromptName`): keys and mouse, or a pad's own names, Xbox (A, B, LB, LT),
PlayStation (Cross, Circle, L1, L2) or Nintendo (L, ZL, -, +). The Controls pages
show a pad's binds in its own names too.

## How it works

- **The view** (`port/src/gevr_spectator.c`): the spectator's moves from every
  device, whom the table follows (`netSpectatorFollow`, `net_player_sync.c`), the
  flat screen's mouse, keys and pad, and the overlay's picture. It runs once a
  frame after the stereo decision (`lv.c`).
- **The Diorama everywhere** (`port/vr/vr_mr.cpp`): `vr_mr_spectator_diorama`
  turns it on whatever the Play mode and the multiplayer block (which keeps a
  *player* online out of it). Every flat build compiles `vr_mr.cpp` without its GL;
  a virtual head orbits the table (`vr_mr_flat_view`: its pitch and distance). The
  flat camera is the same Diorama camera as the headset's, at the world's own size,
  so the single-view shaders' cutaway box (`gfx_opengl_set_diorama_clip`) rebuilds
  each vertex's view position from the projection's scales; the level's fog is off
  in every Diorama, a headset's too, (`gfx_set_fog_suppressed`, `bgfog.c`) and the far plane past
  the arena (`lv.c`).
- **Framing**: following a player, the table's middle moves to them
  (`vr_mr_diorama_spectator_pan_to`) and the view closes in (a headset's table
  scales in). The flat arena frames the ground the players have covered and is cut
  at the floor most of them stand on, a new one taken once it has held two seconds
  (`gevrSpecArenaFloor`), not at the floor of whoever the spectator rides along with.
- **Floors over floors** (owner, 2026-12-02: "the second floors aren't handled well in
  diorama modes... since we don't have a player in world view it doesn't know what floor
  we are looking at"): the floors the players have stood on this stage are kept, a
  storey (1.5 m) apart, lowest first; one counts once someone has stood within 40 cm of
  a height for a second and a half, so a stair climbed is not one. The floor key
  (`CK_SPEC_FLOOR`, a headset's short right stick click) cuts the whole arena at the
  next floor up, past the top the lowest (`gevrSpecFloorNext`); from a player followed,
  the arena at the floor over theirs. The HUD says which ("Floor 2 of 3"), and a player
  on a floor over the cut is named with a "^" (their body is cut away with the roofs).
  Backing out at the arena (framed afresh) gives it the players' floor again. A headset's
  board says the floor and the click under its rows ("FLOOR 1 OF 2 R-STICK CLICK: NEXT";
  owner, 2026-12-09: "how do you switch the floor... there doesn't seem to be a way"). A house
  round's floors are the scan's from the start (`gevr_house_level.c`
  gevrHouseRoundFloorsWorld; owner, 2026-12-09: "it just says it's one floor, even though
  there's two floors": nobody had been upstairs); `test_spectator_house_floors`.
- **A player's eyes**: on a flat screen the spectator takes the watched player's
  view every frame (`netSpectatorTakeView`) and their gun in hand; no mouse look,
  no aim, no crosshair or radar of its own (`input.c` keeps only START).
- **Picking**: the Diorama camera is noted each frame (`gevrSpecNoteCamera`); a
  body is picked along its feet-to-head stretch on the picture, widened to a
  finger's reach. The scoreboard's rows pick too (`gevrSpecSetRowRects`).
- **A headset's hands** (owner, 2026-12-02: "laser point like i can with mouse on web... the
  same pluck mechanic but with a trigger pull to get stats or follow... then grab mechanic to
  jump to their view"; 2026-12-21: "everything's the same, except for slight variations"): the
  Diorama's one pluck (`vr_mr.cpp` `vr_mr_pluck_input`, run by `chr.c` `gevrMrRoomTick` for a
  spectator as for anyone; docs/mixed-reality.md). The pointing hand puts the pluck's ring on a
  player; the grip takes a copy of them into the fist, as online does (the one on the table plays
  on), the game's ragdoll by the collar, with the figures' panel (`gevrMrFigurePanels`); let go
  gently over the other open palm they stand on it, a flick makes a toy. A spectator's own, in
  `gevr_spectator.c` `gevrSpecVrHands`: the trigger follows the player the ring is on
  (`vr_mr_pluck_pointed`) and the HUD shows their card (place, points, kills, deaths, device,
  ping: `gevrSpecCardText`); at no player (a guard too) it backs out to the arena, and there
  frames it afresh. The other hand's trigger makes that hand the pointing one and does the same. A player held and pulled 15 cm toward the face, or up to it, is their
  eyes (the copy let go, `vr_mr_copy_release`). Pointing at no one, the pointing hand shows a
  faint laser to a dot where it meets the arena's floor (lines out of both hands all the time
  were too much, none at all made aiming hard: owner). A hand on the board beside the table
  takes it with its grip and plucks no one (`vr_mr_pluck_hand_busy`); the board hides the figures
  past it, not one before it (`vr_mr_pluck_hand_board`). All this in a "Your House" round too,
  which has no figures' house: a copy hangs from the hand there, and let go in the air it goes. A spectator's sticks and
  trigger are never "playing" (input.c `vr_mr_pluck_note_play`): they move the table and follow.
- **A headset spectator's arms**: the hand that points (its laser or the ring on a figure)
  or holds a player shows its arm, as the off hand's watch arm shows over the table
  (vr_mr.cpp `vr_mr_hand_state`, gunfire.c `gevrMrRenderOffHand`). The off hand has the
  watch arm; the other hand the same arm mirrored, without the watch (owner, 2026-12-03:
  "only the offhand has the watch"; bondview2.c `gevrWatchArmHideWatch` puts every list
  but the hand's and the sleeves' aside for the draw). Both arms are in their one open
  pose: the watch arm has no gripping one.
- **Names and standings in a headset** (owner, 2026-12-02: "i really like the UI of the
  web spectator mode can we use the same for in vr... its nice seeing the player names
  all the time"): every figure is named in a small panel over its head
  (`vr_mr_spectator_tag_add`, a 5x7 font of its own in vr_mr.cpp), two close together
  stacked as the browser's labels; the one pointed at or followed is gold with their
  kills, deaths and points under the name (the browser's label under the pointer or
  followed has that line too). The standings stand on a board of their own to the
  right of the table, a little below the eyes (`vr_mr_spectator_board_*`): the stage,
  the clock, and every player's kills, deaths and points, best first. On the HUD panel
  they showed six and covered the toast under it. The clean HUD (Y) leaves only the
  name pointed at. The game's own name tags (`gevrDrawNameTags`) are off at a
  spectator's Diorama: up close they doubled the spectator's labels.
- **One board** (owner, 2026-12-10: "redundant r-stick and floor x of x tips. we also seem
  to have two fighting hud styles going on ... the grey with yellow accent should be the
  standard and the green text hud should be moved into it"): the controls stand on the
  standings' board, under a gold rule beneath the rows (`gevrSpecVrTipsText`,
  `vr_mr_spectator_board_tips`); the green lines on the head's HUD panel come back only
  while no board is up. The floor and its click are said once, on the board's floor line;
  the floor key's toast is not shown in a headset while the board says it (the clean HUD
  still toasts). The board tells the two grips' real gestures (owner: "the tips in hud
  don't mention that you can two grip and resize and change height and view types"): both
  grips move, raise and twist the table, spread or pinch zooms, the stick of the second
  hand sizes it, the first hand's stick sets the roof height (Dollhouse) or the View cut's
  size, A steps the roofs (Dollhouse, View, Off; the one on is named) and B resets; the
  sticks are named by the swap and left-handed settings.
- **Moving the board** (owner: "you should also be able to grab with a grip and move the
  hud panel around maybe since it could hinder users view of map at times"): pointed at,
  the board ends the laser and is in front of any figure further along; a grip on it holds
  it on the pointer at the distance it was taken (40 cm to 3 m from the head) and plucks
  no one, and while it is held the other grip does not take the table (`input.c`). Let go,
  it stays in the room (never on the head), kept beside the table: moving or turning the
  table carries it. Its place is saved (`MrSpectatorBoardPlaced`, `MrSpectatorBoardX/Y/Z`
  in `vr_settings.cpp`, the table's frame, within 3 m).
- **Messages from play** (owner, 2026-12-10: "the diorama hud has ghost left over ammo
  collected message in it"): the HUD's message timers run on the game's clock, which stops
  in a Horde defeat or a lone host's pause, so a pickup line stood over the Diorama for
  good. Every watch's start (a spectator's arrival, WATCH NOW, out of the round) clears the
  top line and the local players' bottom lines (`bondview2.c gevrHudMessagesClear`, logged
  "hud: the watch begins"). Split screen still shares one top line between its seats, as
  the cartridge does.
- **Health and armour** (owner, 2026-12-09: "why can't we see the health of players in
  spectator diorama views? seems like an important stat about their status (armor
  too)"): every name label, scoreboard row and the card draw a health bar (green, red
  at a quarter or less) over a thinner armour bar (blue), as do a headset's tags and
  its board's HEALTH column; the cards say HEALTH and ARMOR in numbers. A copy carries
  its owner's health and armour from each move (`net_player_sync.c`);
  `gevrSpecPlayerVitals` (`bondview2.c`) reads them, and the watch logs each change
  ("spectator: slot N health H armour A", `test_spectator_vitals.py`).
- **Roofs**: a spectator's Diorama cuts every ceiling at the arena's floor plus the
  default 2.5 m, on every screen, whatever the viewer's own Diorama roofs are (a Quest
  with View at 6.6 m kept its roofs on; `mr_roof_cut` in vr_mr.cpp). The two-grip roof
  controls change it for that match only.
- **A headset in a player's eyes** (owner, 2026-12-02: "should be like their
  first-person view"): their view on the virtual screen, their gun in hand, as a flat
  screen's (`gevrSpecEyesOnScreen` turns the stereo decision off, `bondview2.c`). The
  viewer's own Diorama stays off (`vr_mr_spectator_eyes`): a spectator is not under
  the multiplayer block, and a Quest with Diorama as its Play mode saw a table at its
  own size round the player instead of their view. A stereo "around you" view was
  tried and dropped the same day (owner: it would sicken).
- **A headset's arena** is framed as the browser's: the players' ground across the
  table (never more than the whole stage), until the sticks or both grips move it.
- **The overlay** (`port/flat/window/flat_spectator.cpp`): ImGui draw lists over the
  game's frame in the window, as the touch controls'.
- **Arriving**: a permanent spectator skips the match folder that opens for a
  player on arriving (`mpmenu.c`).

## Tests

- `port/tests/test_spectator.py` (`spectator_native.c`): the real module over
  stand-ins: starts at the Diorama on every screen; a click follows, a second goes
  into the eyes; one right click is one step (its release used to step again);
  GoldenEye's handedness and picking; prompts by device; the arena's floor; a
  headset's grab to the face, and both grips take no figure; the board's lines (no floor
  or click twice, the two grips' gestures by roof and hand), a grip on the board moves it
  and plucks no one, the play messages cleared at every watch's start.
- `port/tests/test_multiplayer.py` (`test_core_watcher_joins`): a spectator's READY
  plays the next round with room or a bot's place, keeps watching without;
  `test_core_player_watches`: a player's WATCH NEXT ROUND makes a spectator at the
  latch, the place kept, and a READY plays again; the host's seat too (#396); never a split
  screen's, a bot's or co-op's, or against the host's Allow spectators (Horde's host seat may,
  2026-12-09);
  `test_core_horde_switch_now`: Horde's at once, mid-wave, a PLAY from a mid-wave watch at the
  wave's end, and one that dropped out mid-wave, down or up, held on its return (same name or
  same address).
- `port/tests/test_mixed_reality.py`: a spectator's Diorama on any screen (the
  virtual head looks at the table from above, nearer is nearer, pan_to, back off); the
  board's lines, its hit (not from behind, not past reach), its hold and place, kept
  when the head moves, carried with the table.
- `port/tests/test_vr_display.py`: the board's saved place round-trips and clamps.
- `port/tests/test_horde_watch_now.py` (step j, two hidden PC copies): a top line up as
  the last fighter goes to watch is cleared then.
- `port/tests/test_mp_options_rows.py`: the Multiplayer Options folder's Watch Next
  Round row, the host's seat included (#396).
- `tools/gevr_spectate_playtest.py --host-watches` (two hidden PC copies, played): the
  host asks to watch and STARTs, watches the round from the Diorama while it runs the
  match, then its READY and START bring it back into play; screenshots of both kept
  with `--keep`.
- `port/tests/test_pc_keybinds.py`: the pause's binds pages fit with either table.
- `port/tests/test_options_fit.py`: Controls > Spectating fits Options in the in-game panel without scrolling.
- Live: two hidden PC copies on the loopback (a bot deathmatch host and a
  spectator) with scripted clicks and keys and screenshots.
