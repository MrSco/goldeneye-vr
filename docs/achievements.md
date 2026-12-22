# Achievements

Branch claude/elegant-ptolemy-uvm47u, 2026-12-13; review fixes 2026-12-14
(see "Who gets the credit"). Built and unit-tested; not yet played on a
device.

The owner's idea (2026-12-13): the 2023 Xbox release's achievements in the
game. The sideloaded builds have no store service (no Steam, Meta or Game
Center SDK), so the game keeps its own: the list, what is unlocked, a message
when one unlocks, a page to browse them and a picture to share.

## Decisions (owner, 2026-12-13)

- **The Xbox list's requirements, our own names and wording, plus VR
  extras.** The Xbox release has 55 (1,000 G): 20 missions, 3 story
  difficulties, 21 cheats and 11 multiplayer. No points (no gamerscore), some
  hidden until unlocked ("???"). Badges only: nothing unlocks a cheat or a
  mission the original rules wouldn't.
- **Kept in the player's own files**, carried by the existing syncs (Google
  Drive, iCloud). No server, no account.
- **What counts:** GoldenEye's own campaign. Co-op counts for every player in
  the mission. Cheats, GoldenEye X's guns, the other campaigns (Goldfinger 64,
  Tomorrow Never Dies, Mirror Mode, Mario Characters) and deathmatches against
  bots alone don't.
- **The first run gives what the saves already show:** every mission
  completed, the story on each difficulty and every cheat the saves have.
  One message says how many ("12 achievements from your saves"), not one each.
- **Multiplayer is in the first version** (not campaign first): its 11 need
  only the match's end and one kill check.
- **On an unlock:** the game's top message, a chime, a buzz of both
  controllers. The debrief lists the mission's.
- **Browse in the game's own menus** (owner, 2026-12-15): the mode select's
  fourth row, ACHIEVEMENTS with the count, opens the list in four pages of
  fifteen, turned as the briefing's are (NEXT and PREVIOUS, or left and right:
  the d-pad, L and R, the C buttons; owner: pages, not scrolling), the
  highlighted one's description under it. PREVIOUS or B on page 1 goes back. **And in the in-game panel** (hold
  Menu): an Achievements button beside Resume, to browse mid-mission. Two
  views of the one list; the rules and the data are gevr_achievements.c's. **Share:** a picture of the progress, saved beside the saves.
- **Every game build;** the dedicated server compiles the rules and keeps
  nothing. The VR extras say "[VR]" and only unlock in a headset.

## The list

Names are ours. Keys (the ini's) never change once shipped.

| Kind | Count | Earned by | Hook |
|---|---|---|---|
| Missions | 20 | Each mission completed on any difficulty (Aztec and Egyptian hidden) | `file.c end_of_mission_briefing` |
| Story | 3 | Dam to Cradle all completed on Agent, Secret Agent, 00 Agent (a harder difficulty counts, as the save marks the easier ones done) | the same, with the save |
| Cheats | 21 | Each cheat's target time (front.c `solo_target_time_array`, the cartridge's), and Golden Gun for finishing Egyptian | the same: `var1`, the time the game itself checks |
| Multiplayer | 11 | Every map, 10 matches, every weapon set, every scenario, 5 in a row, a kill of an unarmed player, 100 kills, Remote Mines on Complex, Slappers Only on Complex in Licence to Kill, Mostly Harmless, playing Oddjob | `mpmenu.c mpCalculateAwards`, `bondview2.c record_damage_kills` |
| VR extras | 5 | Disarm a guard with force pull; catch a live grenade with force pull; kill a guard with a thrown knife; kill a guard with a hand's melee blow; reload a gun by hand | `gevr_forcepull.c`, `chraction.c triggered_on_shot_hit`, `bondview2.c` (the hand blow, `gevrHandReloadFire`) |

Multiplayer's sets, decided here (not the Xbox's, whose maps differ):
- **Every map:** the 13 maps with the cartridge's multiplayer setup (the
  online list's first 13, net_match.c: Facility, Complex, Temple, Stack,
  Caverns, Library, Basement, Caves, Egypt, Bunker II, Archives, Statue,
  Cradle). A "(Full)" map counts as that map. A couch match offers 11 of
  them (not Statue or Cradle), so the last two need an online match.
- **Every scenario:** GoldenEye's six kinds: Normal, You Only Live Twice, The
  Living Daylights, The Man with the Golden Gun, Licence to Kill, and the
  teams (2v2, 3v1, 2v1 and the port's team sizes, CTF and Search and Destroy
  as one). Gun Game, Oddjob Hats and Catch Oddjob count for no kind.
- **Every weapon set:** GoldenEye's 14, not Custom. Gun Game (its pads read
  as Slappers Only) counts for none.
- **Five in a row:** finished matches, the online lobby between them
  allowed; a solo mission, co-op or Horde ends the run, and so does leaving a
  match online (the game restarts). Not kept between runs of the game.
- **Who counts as a player:** two or more humans in the match (online:
  `netGetHumanPlayerCount`; a couch match: its seats). Practice and bots-only
  matches don't count. A kill of a bot doesn't count for Low Blow.
- **Quitting a couch match** (pause, Quit) runs the award screen like a
  finished match; it counts for nothing and ends the run of five.

## Who gets the credit (review, 2026-12-14)

- **This machine's own player only.** Online that is `netGetLocalSlot()`,
  offline slot 0: a match's end counts once per device, never once per seat,
  and a split-screen guest or a spectator earns nothing on the host's file.
  Online, the human count is the slots in the round that are not bots.
- **Cheats spoil the mission or match while they are on**, and so do GE-X's
  guns: the solo menu's cheats (offline) and the cheat bits of this machine's
  players, except DK mode, Paintball and Line mode (looks only). Turning one
  off mid-mission doesn't clear it; the next stage does. The first run's scan
  of the saves runs with GE-X on too (the saves are the campaign's).
- **The Diorama spoils the mission too** (owner, 2026-12-22): over 3 s of play in it, in a headset
  or on a flat screen (`gevr_diorama.c`, docs/mixed-reality.md).
- **Low Blow** (an unarmed player's kill) waits for the match's end: a quit
  or the warm-up drops it. Unarmed means both hands empty or fists; for a
  remote player's copy, the weapon the owner last showed alive
  (`netCopyWasArmed`), as the copy is disarmed when it dies.
- **Sharp Arm** (thrown knife) only for a knife the arm threw
  (`gevrAchGameKnifeThrown`), not the trigger's throw. **The hand blow** counts
  a guard that dies within 3 s of the blow. Civilians count for none. A co-op
  guest gets no VR guard feats (the guard dies on the host; no message carries
  it), and the host no longer gets the guest's.
- **Reload by hand** counts a reload that started from idle, a fresh magazine
  that raised the ammo, or a round inserted.
- **The log** (logcat on a headset, the game log elsewhere) has a line for each
  unlock (`achievements: unlocked vr.reload "Old School"`, marked when the
  first run credits it from the saves), and for each VR feat that did not
  count: unlocked already, or why not (not in VR, another campaign, GE-X guns,
  a cheat, or either earlier in the mission).
- **Mostly Harmless** reads the award screen's own pick, after it is made.
- **The debrief** lists this mission's unlocks (by unlock order, not by
  matching names), one row lower in co-op and under the speedrun stamp,
  shortened to the width with ", +N more", one chime. A toast waits while the
  game's top message shows.

## Code

- `port/src/gevr_achievements.c`, `port/include/gevr_achievements.h`: the
  list and the rules, no game state. What is unlocked (a time each), the
  multiplayer progress, the toast queue, the ini's lines.
- `src/game/gevr_achievements_game.c`: reads the game and decides what counts
  (the campaign, GE-X, cheats, `gevrMpRules`, humans, a local player), then
  posts to the rules. The toast (`gevrAchGameToastFrame`, from
  `gevrStereoFrame`, flat too) and the debrief's line
  (`gevrAchGameDebriefDraw`, from front.c's statistics page, under the
  speedrun stamp's room).
- `port/src/gevr_achievements_card.c`: the 1200 x 630 picture, in the name
  tag's 5x7 letters (`gevr_bitmap_font.h`), written by `gevrPngWrite` as
  `achievements.png` in the save folder (`fsFullPath("$S/...")`; the web
  build syncs its storage after).
- `src/game/front.c` `init_menu_achievements` (`MENU_ACHIEVEMENTS`): the native
  page, beside the mode select it opens from. The mode select's rows sit
  0x1C apart (`MODE_ROW_Y`), not GoldenEye's 0x20, so the fourth fits.
  `port/tests/test_achievements_page_play.py` plays it.
- `port/vr/gevr_achievements_ui.h`: the panel's page (ImGui), included by
  `vr_pause_menu.cpp`. `gevr_panel_ui.h` has the button (`drawAchievements`,
  null in the layout tests' panels).

## Kept in goldeneye-vr.ini

```
AchScanned=1
Ach.m.dam=1765650000
Ach.c.invincible=1765650400
AchP.matches=7
AchP.kills=57
AchP.mapCount=13
AchP.map.1=1
```

- One line per unlock (when, seconds since 1970) and per item of progress.
  The syncs merge this file key by key with the newest device winning, except
  for these keys (`gevr_sync_keys.h iniMergeRule`, used by Drive and
  iCloud): an `Ach.` stamp keeps the earlier one, an `AchP.` value the
  larger, and a number beats a broken value. So an unlock is never lost to
  another device's older file. `AchScanned` is per device.
- Counters (matches, kills) are the larger device's, not a sum: matches
  played on two devices between syncs count once. Fine for 10 matches and 100
  kills; a sum would need a per-device key. Values are read strictly (the
  whole value a number) and clamped to the target.
- Written by `vrSettingsSave` before `[Haptics]`, read by `vrSettingsLoad`; an
  unlock saves the file (`gevrAchSetSaver`). A key from a newer version is
  dropped until that version's device writes it again.

## Tests

`port/tests/test_achievements.py`:
- the rules (`achievements_native.c`, with AddressSanitizer and UBSan): the
  list's counts, keys and names; the first run from a save; a mission's
  completion (mission, cheat, story, Golden Gun, bad input); multiplayer
  (sets, counters, the streak, the special matches, Low Blow, out-of-range
  indexes); the ini written, read back identically and merged with another
  device's lines; malformed lines; the toast ring; the card's squares.
- the game side (`achievements_game_native.c`, the real
  `gevr_achievements_game.c` on stubs): split screen, spectators and bots,
  cheats and GE-X, Low Blow (quit, warm-up, guest seat), the streak, the
  guard feats (arm and trigger knives, the delayed blow death), the toast and
  the debrief.
- the page (`achievements_ui_native.cpp`, ImGui at the panel's 2.2x font and
  1244-wide box): every row fits, nothing asserts, a click on Save picture
  writes once to the save folder.
- the merge: `sync_native.cpp` (Drive's core) and `icloud_native.mm`
  (`iniMergeDecide`, on the Mac).

Built: the Linux flat and VR games (clang) and the dedicated server.

## Not done, and why

- **The watch.** The plan had the latest unlock on Bond's watch. Neither the
  VR wrist readout (`gevr_watch_status.h`: arcs and radar blips, no text) nor
  the Apple Watch's packet (`gevr_companion.h`: no free text field; a new one
  bumps `GEVR_COMPANION_VERSION` and the Swift reader) can show a line today.
- **The online match screen** (`gevr_pause_widgets.h`, hard-coded tabs) has
  no Achievements button; the solo panel, which co-op and the title's Options
  also use, has it.
- **Sharing.** The picture is a file: the PC's game folder, the iPhone's
  Files app (Documents), the Quest's `Android/data/com.gevr.port/files`. No
  share sheet; the web build keeps it in the browser's storage, where the
  player can't reach it.

## To check on a device

- An unlock's message, chime and buzz in VR and flat; two quick unlocks (4.5 s
  apart); the first run's summary after the legal screen.
- The debrief's line under the stamp, with the speedrun stamp on and off and
  in co-op (the team kills take a row); a debrief whose stats page is skipped
  (the next level shows them).
- Co-op: a guest's mission and cheat unlocks. (A co-op finishing time is
  the guest's own clock; the host's isn't sent with the result.)
- A couch deathmatch (2 seats) and an online one: map, scenario and weapon
  set progress, Mostly Harmless, Oddjob, Low Blow; quitting a couch match.
- The panel's button and page with a controller in the headset (the rows
  scroll with the stick) and the picture on each platform.
- Two devices on Drive: an unlock on each, both kept.
