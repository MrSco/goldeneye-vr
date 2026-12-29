# Boot into the game: Safari, touch, the launcher in the menus, custom heads

Batch on `t3/mobile-safari-touch-support` (started 2026-12-03). The model is
play.ge32.net: the game boots straight to its own front end, and the lobby
and options live in the game's menus. One release at the end.

## Owner decisions (2026-12-03)

1. **Shape:** folders for the flow, one Options panel for settings. The game
   boots to the file select. The mode folder gets Coop / Online / Local; the
   lobby list, Host, a private code and voice are folder pages, drawn by the
   in-game match setup's renderer (`front.c` frontMpOptions*). Every setting
   opens from an **Options** entry on the file select, as the existing
   in-game settings panel (the one settings table, `port/src/gevr_settings.c`).
   The pre-game launcher is then deleted.
2. **Every platform** boots this way: Quest, PC VR, Vision Pro, Android and
   iOS phones, Apple TV, PC, Linux, the browser.
3. **Restart Game:** a choice that needs a fresh boot (campaign or hack ROM,
   art set N64/Bean/GE-X, packs) asks "Restart now?" and the game comes back
   to the folder it was on (web: save, then reload; Android: the existing
   activity restart).
4. **One release at the end** of the batch.
5. **First run:** one small "Add your ROM" screen is the only pre-game screen
   (on the web, the page's drop box). Bean import, hack ROMs and packs move
   to Options > Mods.
6. **The web page** shrinks to ROM + PLAY. `?join=CODE` and `?watch=CODE`
   go to the game, which opens that lobby.
7. **Characters, all of GE32's:** a rotating 3D preview, head and outfit
   grids, a front and a side photo on the head (ported from Perfect Dark's
   Perfect Head, `camdraw.c` in Dab's Mod), and "Others' faces".
   - Photos travel **over the match connection** when a player joins, as
     the name and character do. Nothing is stored on our servers.
   - "Others' faces" defaults to **Show**.
   - **Full colour.**
   - Applies in **every multiplayer mode**: online, Horde, co-op (the
     partner), local split screen. The solo campaign's Bond stays Bond.
8. **Fit window** (the fork's Fill screen done properly) is **opt-in** on
   flat screens only, never in a headset. The default stays 16:9. It's saved
   as its own setting, so older builds read 16:9. It's allowed online, up to
   a measured cap.
9. **Bug:** hosting a private game no longer shows its code in the
   pre-match lobby or the pause menu.

## Steps

1. **Safari** (`-sMEMORY64=2`). GE32 ships the same game twice:
   `ge007.wasm64.wasm` and `ge007.compat.wasm`. Their JS glue is the same
   except for the memory's `address: "i64"`, which is Emscripten's
   memory64 lowering. Pointers stay 64-bit in C, so the LP64 layouts don't
   change. The page picks a build with
   `WebAssembly.validate([0,97,115,109,1,0,0,0,5,3,1,4,0])` (a memory64
   memory section); `?compat=1` forces the 32-bit one.
2. **Touch on the web:** reuse `port/flat/window/flat_touch.cpp`, the C
   overlay already shared by Android and iOS, rather than GE32's HTML pad.
   In a menu, a tap points the front end's pointer there and chooses
   (`frontPanelPointer`, which the mouse and the VR laser already drive).
   It comes to the phone apps too. Plus iOS Safari's own needs: audio
   unlock, a home-screen web app for full screen, real viewport size,
   portrait.
3. The private code bug.
4. **Fit window (done):** Screen shape's third choice on a flat game
   (`port/include/gevr_screen_fit.h`, `ScreenFit`). The cap is 64:27, a 21:9
   monitor, under the 2.4 where the fork saw the game cull in view. On Dam at
   64:27 nothing is culled at the edges and the HUD keeps to the edges.
   Online it is just a wider view, as 16:9 already is.
   `tools/gevr_fit_playtest.py` plays it.
5. Boot into the game, then delete the launcher.
   - **Done: the boot.** Every platform boots to the title; the launcher opens
     only for what still needs it (`vr_menus.cpp` launcherWanted): no
     good ROM, a restart back to it (`gevr_resume.h`, the panel's Back to
     launcher), a crash report to offer, a newer save on another device (the
     START save check, run at boot, asks only then), or `--launcher`.
     `port/tests/test_boot_straight.py` plays each.
   - **Done: Options.** The file select's top right (`front.c`,
     gevrOnOptions) opens the in-game panel, which at the title draws the
     launcher's tabs but Online (`vr_menus.cpp` gevrOptionsDraw, the one
     page dispatch gevrOptionsPage both call). Options > Mods has the
     campaign and its hack ROMs (gevrCampaignCombo, gevrCampaignsTick,
     shared with the START row).
   - **Done: one cheat page (owner, 2026-12-15).** GoldenEye's own Cheat
     Options (`front.c` gevrCheatRowsBuild) is the only place cheats are
     chosen; the launcher's Cheats tab and Multiplayer's own cheat sheets
     are gone. From the mode select (always there now): Unlock All and Gun
     Size, then the file's earned cheats, every cheat with Unlock all (the
     hidden 2x/10x Health, 2x Armor, Max Ammo, Extra Weapons and Line Mode
     with them), and any cheat still on. In GoldenEye's campaign these are
     the saved `Cheats`, `UnlockAll` and `GunSizeCheat`, so the file
     select's "Starts with" counts what the page shows; Unlock all opens and
     re-locks missions and 007 at once (read live, nothing written to the
     saves). A hack campaign keeps the game's per-session ticks under the
     two rows. Host Options' and Practice's Cheats rows open the same page
     with their rules (`gevr_online.c` gevrOnlineCheat*), PREVIOUS back to
     the folder. Gun size is also in the in-game settings for a mission
     under way. `test_cheats_page.py`, `test_cheats_page_play.py`.
   - **Done: Restart Game.** The texture pack, the campaign and Bean's
     Community Edition apply at a fresh boot (Bean and GE-X switch live).
     When one differs from the boot's, Options offers Restart now
     (`gevrRestartTo(GEVR_RESUME_OPTIONS)`); the new run opens at the file
     select with Options open.
   - **Done: the online engine.** The launcher's online tick is
     `gevrOnlineTick` (`vr_menus.cpp`): the lobby service's events, the
     list, Quick Play, hosting, a join by code, friends' joins, the web
     page's ?join/?watch and the ICE exchange. The launcher's pages and the
     game drive the same one (`port/include/gevr_online.h`); at the title
     the game runs it every frame (gevrOnlineFrontTick) until a session
     begins. A match it starts loads as round resets do (bossNetLoadRound:
     the config applied at the load, not mid-frame).
   - **Done: the Online folder** (`src/game/gevr_online.c`): Multiplayer's
     Online Multiplayer (see the Coop and Local folders below). Sheets drawn
     on the folder's paper (`frontFolderOptionsDraw`): Quick Play, Host a Game (mode, who can join,
     lobby first, VR only, hand reload only, spectators), Open Games (the
     list, Join on A, Watch on START), Join with a Code (typed: the game's
     text box, a keyboard or a phone's), Your Name, Voice (the settings
     table's MP audio rows), Cancel while joining. Pointer, pad and laser.
   - **Done: back to the folder.** Leaving a match (the pause menu, the
     lobby's Leave, the watch's quit, a co-op teammate's abort, a kick, the
     idle kick) is one call, gevrLeaveMatch: the goodbye, then a restart to
     `GEVR_RESUME_ONLINE`, which opens the folder on Multiplayer's page
     (couch co-op's goes to the launcher). An invite taken in a match, a
     join link and ?join/?watch are the engine's at the title, which opens
     the folder for them. `port/tests/test_online_folder.py` plays the
     folder, a host, a typed code, PREVIOUS and the restart.
   - **Done: LAN Games and Join by Address** (not on the web, which reaches
     neither): the beacons heard, A joins, START watches; a typed name or
     IP (:port optional), Join, Watch, the recent servers (START forgets
     one). One direct join and one LAN list with the launcher's pages.
   - **Done: review fixes (2026-12-03, a second model's review).** The
     server links (the folder's stand-ins, no online engine there); a web
     restart reloads only once IndexedDB has its files; a campaign chosen
     in a running game waits for Restart Game (`VrCampaignNext`); a
     cancelled join, Quick Play or address lookup stays cancelled; a text
     box is left by a pad's B, a headset's B, Return on nothing or a
     click; every way a session ends lets go of the engine's join
     (`gevrMpForgetSession`). test_online_folder clicks the hosted
     lobby's Leave match and its Leave (the rig's `point`, in the panel's
     canvas units) through to the folder again.
   - **Done: other campaigns' games.** With that campaign's ROM installed,
     A (START: watch) chooses it for the next start and restarts with the
     code on the resume marker (`gevrResumeSetArg`, "join:CODE"); the new
     run joins at the title, the folder open. Without the ROM the info line
     says to add it in Options > Mods.
   - **Done: the soft keyboard.** One call opens the platform's keyboard
     for every text box, the game's and the panels' (`input.c`
     inputKeyboardShow): SDL's on Android, iPhone and the Quest; Vision
     Pro's window (`vosKeyboardOpen`, whose whole text replaces the box's,
     inputTextReplace); in a phone's browser a hidden field the touch
     focuses (`app.js` gevrKeyboard), its edits sent as SDL key and text
     events (`web_host.c` gevrWebType). `tools/webtest/touch_playtest.mjs`
     taps into Join with a Code and types one.
   - **Done: the Coop and Local folders.** Multiplayer opens one folder on
     every platform, its first page GE32's three: 1. Coop Campaign,
     2. Online Multiplayer, 3. Local Multiplayer (`gevr_online.c`, the same
     sheets, drawer and input as Online; front.c's own pick and its drawing
     are gone).
     - **Coop Campaign:** each row goes where it says. On This Screen is couch
       co-op: the join page (each player presses a button), then the party's
       mission select. Host Online opens Host Options, on Co-op: the one page
       of a host's rules, as from Online Multiplayer; HOST hosts, and the host
       picks the missions in the game's own mission select. Then Open Games,
       Join with a Code and Your Name. A headset's co-op is online: no first
       row. No tab: START is A, on the row. Until 0.6.7 a Play: row was
       stepped between This Screen and Online, the page's other rows changed
       with it, and it had its own copy of the host's rules; players did not
       find the way on (#443).
     - **Local Multiplayer:** versus on this screen, the join page as
       before. Dim on a headset ("needs a flat screen") and with one device.
     - PREVIOUS goes back to the page a page came from (the Coop page's Open
       Games back to the Coop page), and from the first page out to the mode
       select. A join page's PREVIOUS comes back to the Coop page, or the
       first page on Local Multiplayer.
     - `port/tests/test_online_folder.py` cases o, p and q play them.
   - **Done: Names.** The first page's fourth row (GE32 has the name on its
     multiplayer pages; ours also has three more players on a screen): Your
     Name, and on a flat game Player 2 to 4, the names the split-screen
     guests get when they join (`VrGuestName`, which the launcher's local
     players table typed; empty is "<Your Name> (2)", net_core's own). Saved
     at once and handed to the seats (`vrSyncGuestSeatConfigs`). Your Name is
     on the Coop page too, as GE32's. A box being typed into has GE32's dim
     "Type, Enter" row under it. Return is the keyboard's A, so a box just
     closed waits for its key to be let go before the page takes A again (it
     had opened again at once). `test_online_folder.py` case r types both,
     and player 2 joins couch co-op with the name.
   - **Done: Hosting (co-op), and copying the code** (GE32's host page). An
     online co-op host gets a Hosting page right after HOST (the save is
     the one chosen on the way to Multiplayer, so not the folders again).
     Since 2026-12-28 it is laid out as the pre-match lobby is
     (docs/match-lobby.md): Choose the Mission, Invite (A or a click copies
     the join link), Voice, Settings and Friends, Faces, Drop Weapon, Stop
     Hosting, and under them the table of who is in; START goes
     on to the party's mission select (`front.c` GEVR_MPFOLDER_MISSIONS),
     whose PREVIOUS comes back to Hosting. Hosting's PREVIOUS and Stop
     Hosting end it and put the Coop Campaign page it was hosted from back
     up, with no restart (`front.c` gevrCoopPartyEnd: the others' goodbye,
     the session torn down, the menus go on); with anyone joined they ask
     first, "Stop Hosting?" (Stop Hosting, Keep Hosting; B keeps). Until
     2026-12-20 PREVIOUS went to the folders still hosting, and a folder
     chosen there was the Hosting page again: no way back to Solo or
     Multiplayer but Stop Hosting's restart. Couch co-op's mission select
     PREVIOUS ends its party the same way, back on the Coop page. No route
     goes to the folders with a party live (`frontChangeMenu` logs one as
     an error; `test_coop_back.py`). The others see only the
     mission screens mirrored (`net_coop_menu.c`), so the host's folder
     pages are the host's own. Anywhere online, the pause window's header
     code and the lobby's Invite copy on a click, tap or the laser
     (`gevr_pause_widgets.h` gevrPauseHeader, GEVR_PAUSE_COPY_CODE). The
     copy is `input.c` inputCopyText: SDL's clipboard, the browser's on
     the web; a test's run writes it to GEVR_TEST_CLIPBOARD's file, not the
     owner's clipboard. `test_online_folder.py` case s plays it with the
     fake lobby service's code.
   - **Done: Practice** (GE32's, owner 2026-12-03: eight players at most,
     so up to seven bots). The first page's fifth row: Scenario, Level,
     Bots (1 to 7; a team scenario's size caps them), Bot Skill, Weapons,
     Length, then START. The choices are the Host page's own saved ones
     (scenario, map, weapons, length, bot count and skill), stepped by the
     host's rules (`net_core.c` netPracticeStep: a scenario's own weapons
     and length); Practice keeps the Host page's player count, bot mode,
     lobby and warmup as they were, the pause window's changes included.
     It is hosted like couch co-op (the loopback, never listed or
     joinable) as a deathmatch with Fixed bots, no lobby and no warmup:
     START loads the map once, straight into play (netPracticeLaunch, a
     round reset that starts on load), and every next round does the same
     (the match's end, the pause window's Restart match, which replaces
     Next warmup there; no Request votes, no Return to lobby). Leave match
     restarts onto the Practice page (gevr_resume "online", arg
     "practice"). Found on the way, for every online match: clicks in the
     pause window counted as the keyboard playing, so a pad player's next
     START joined a second player instead of pausing (`input.c`
     inputOnlineTickDropIn now ignores presses made under the window).
     Its seventh row, Cheats, opens GE32's page: DK Mode, Paintball,
     Turbo mode, No radar, each On or Off, saved as `PracticeCheats`
     apart from the Host page's rules (`MpFunFlags`). The first, second
     and fourth are the match's own rules; Turbo mode is GoldenEye's
     fast Bond (`lv.c`, each stage's start; the stage's end turns it off
     as it does a cheat's). `test_online_folder.py` case t plays all of
     it, Cheats included. In the browser the stage's load restarted
     forever, with no error (it never got past the loading screen's fade,
     which waits on the page's thread): on the web the fade now
     draws one picture and never waits (`gevr_loading.cpp`), and
     `touch_playtest.mjs` plays Practice by touch into the match, the
     stage loaded once, on both web builds. The Music row is the match's
     music (below). Practice never idles out (the 5-minute kick is for a
     seat someone else could take; `test_idle_activity.py`).
   - **Done: Gun Game** (GE32's scenario list; its ladder is not in its
     page's strings, so the ladder is ours, `net_match.c` s_gun_game:
     RC-P90, AR33, KF7 Soviet, ZMG, D5K, Klobb, Automatic Shotgun, Grenade
     Launcher, Sniper Rifle, Cougar Magnum, PP7, Golden Gun).
     Scenario 10 (`net_rules.h` NET_SCENARIO_GUN_GAME, deathmatch rules).
     A player's rung is their points (a kill +1, a suicide -1), so it
     needs no new message: kills are synced already. The rung's gun is the
     loadout's first (`net_core.c` netActiveLoadoutItem: given at each
     spawn, preloaded); `mp_weapon.c` gevrGunGameTick hands over the next
     gun mid-life on the machine that owns the player (its own humans, the
     host's bots), tops up its ammo and takes the others away. The point
     limit is the ladder's length (`front.c` get_mp_pointlimit), so the
     game's own first-to-N ends the match on the last gun's kill. The
     pads stay empty (weapon set 0); lengths are time limits only
     (netScenarioWeaponSet, netScenarioLengthCount: the Host page, the
     pause window's rows and Practice share them). Found on the way, for
     every match with bots: a bot's thrown or launched item never left
     its hand (grenade launcher, rockets, grenades, throwing knives; the
     launch is in `gunUpdateAndFire`, which runs for a drawn view only):
     a Gun Game bot reloaded the empty launcher for four minutes.
     `gunfire.c` gevrUnseenHandFire launches theirs from their pass
     (`lv.c` gevrViewPass) and lets a fired rocket go;
     `test_bot_projectiles.py` plays each item against seven bots.
   - **Done: Watch bots, Watch gun game** (GE32's scenario list): the
     Practice page's Scenario row has each after its scenario (Normal, Gun
     Game). The host's own seat watches from the first round as #396's
     host spectator (the Diorama, following the bots), the bot count the
     players. A Practice choice saved with its Cheats (`PracticeCheats`
     0x200, `net_rules.h` NET_PRACTICE_WATCH), no match rule, so no
     protocol change. `net_core_native` test_core_practice_watch steps the
     row; `test_watch_bots_play.py` plays Watch gun game.
   - **Done: Oddjob Hats** (GE32: hats thrown like knives, hitting
     players, picked up again; Dab's Mod has no such scenario). Scenario
     11 (`net_rules.h` NET_SCENARIO_ODDJOB_HATS): the game's Normal rules
     on the throwing knives (weapon set 2, netScenarioWeaponSet; the
     Weapons row shows "Oddjob's hats" and does not step), every spawn
     starting with them (`net_core.c` netActiveLoadoutItem, the pads'
     count of 10). The hat, owner 2026-12-04: the cartridge's own with
     Bean off, Bean's Oddjob's with Bean on, the Nightfire pack (Mods >
     Oddjob's hat) over either; outside the scenario only the pack draws.
     Built at run time from the player's own files, nothing shipped: see
     docs/oddjob-hat.md, "Oddjob Hats". The starting hats are my choice
     (GE32 does not say; reversible: the loadout line). Found on the way,
     for every match with bots: a bot never threw its second knife (the
     knife leaves the hand on the trigger's release, and bots held it) and
     held grenades until they went off; `gevr_bot.c` gevrBotCanFire lets
     go once wound up, and bots throw knives from 2-15 m with two or more
     in hand (Dab's Mod's rule). `test_bot_projectiles.py` now needs a
     third launch; `test_oddjob_hats_play.py` plays all four hat cases
     against seven bots.
   - **Done: Catch Oddjob** (GE32's; Dab's Mod has none). Scenario 12,
     the game's Normal with the host's weapons, time limits only. GE32's
     strings give its look ("ROUND %d    ODDJOB: %s", "YOU ARE ODDJOB",
     "ODDJOB %dm %s    %d:%02d", "%s CAUGHT ODDJOB", "ODDJOB ESCAPED",
     "ODDJOB IS DOWN"); the rules beyond them are mine (`net_rules.h`):
     rounds of 60 s, the next player in slot order is Oddjob, redressed as
     Oddjob (his body follows as a changed character does:
     `gevrNetSlotChr`) and unarmed; only he can be hurt, by the hunters,
     after a 5 s head start; a kill is the catch and the hunter's point, the
     clock running out his escape and his point (`get_points_for_mp_player`).
     The host runs the rounds (`gevr_catch.c` gevrCatchHostTick) and sends
     them (NET_MSG_CATCH_STATE, on each change and every 2 s); the line
     along the top is the round notice's place (`net_player_sync.c`). Bot
     hunters go after Oddjob alone (`gevrNetBotFoes`); a bot Oddjob runs to
     the start pad farthest from the nearest hunter, as with the flag.
     Found on the way, for every match: a copy whose owner reported it dead
     is killed through `record_damage_kills`, which applied this machine's
     damage rules; a rule changed since (the next round, Horde's setup
     break) refused it and the copy stood, retried each frame. An owner's
     death now passes them (`g_gevrNetOwnerDeath`). Tests:
     `net_core_native` test_core_catch_oddjob, `test_catch_oddjob_play.py`
     (seven bots; an escape), `test_catch_oddjob_sync.py` (two copies).
   - **Done: Capture the flag** (GE32's; the rules its strings do not
     give are PD's Capture the Case, Dab's Mod `capturethecase.inc` and
     `scenarios.c`). Scenario 13 (`net_rules.h` NET_SCENARIO_CTF), the
     game's team play (game scenario 5) with captures as the score
     (`netTeamScore`, so First to N counts captures). The sides keep the
     lobby's Red and Blue, the flags tinted to match, not GE32's MI6 and
     JANUS (its "MI6 %d - %d JANUS"): every other team scenario here says
     Red and Blue. The sides split the host's player count, red the odd
     one; a side of one is enough to START; the game places each human
     (below). The bases are the two start
     pads farthest apart; each side starts and respawns on the pads nearer
     its base (a respawn: the first with no foe within 10 m). The rules
     (`net_ctf.h`, pure): touch the other side's flag to take it, bring it
     to your own base while your flag is there to score; a carrier who
     dies, leaves or changes side drops it; your side's touch returns
     yours, and a dropped flag goes home after 30 s by itself; the carrier
     keeps their guns. The host runs them (`gevr_ctf.c` gevrCtfHostTick)
     and sends the state (NET_MSG_CTF_STATE, on each change and every 2 s).
     The flag is GoldenEye's own Flag Tag flag (PflagZ, 1.5 times its
     size), stood upright (the model lies on its side), turning once in
     8 s at rest so its flat cloth shows from every side, on the carrier's
     back while carried. The line along the top gives GE32's words ("%s
     took the %s flag", "YOU HAVE THE FLAG", "%s HAS YOUR FLAG", "YOUR
     FLAG IS DOWN") with the way and distance (`gevrHudDirection`, shared
     with Catch). Bots: PD's (home with the flag; after their own flag's
     carrier; to their own flag down; every third of a side defends, the
     rest attack, home when a teammate carries), armed first. Found on the
     way: a team scenario's Practice left the host on no side (the host
     is red now). Test hooks: the warp file's "slot N reach" stands behind
     a player, the net hook's "team N" asks for a side. Tests:
     `net_core_native` test_core_ctf (the rules, sizes, the message),
     `test_ctf_play.py` (seven bots; a warped take and capture, both
     flags' colours counted in shots, a bot seen carrying),
     `test_ctf_sync.py` (two copies: the joiner's take and capture as the
     host has them, every event on both).
   - **Done: the sides balance themselves** (owner, 2026-12-04: "all
     team mode should auto balance and also let players choose their
     sides, but only if it doesn't unbalance"). Every team scenario
     online: the host places each human with no side on the side with
     the most room (a side's size less its humans; a tie goes to the
     side with fewer humans, then red), at the join, at Teams' NONE and
     every host tick. A human may pick the other side on Teams only if
     that side has room and it stays even: its room plus the humans not
     yet placed must be at least the other side's room (`net_rules.h`
     netTeamPickAllowed); a refused pick keeps the side and the Teams
     panel says "THAT TEAM IS FULL" or "THE TEAMS WOULD BE UNEVEN". When
     players leave and one side has two or more fewer humans than its
     share, the host moves the latest joiner across (never the host
     unless alone there) and clears their READY. A late joiner takes a
     bot's side only if that keeps it even. Tests: `net_core_native`
     test_core_team_balance, `test_ctf_sync.py` (the two copies are
     placed red and blue, the joiner's ask for red is refused).
   - **Done: Search and destroy** (GE32's strings: plant at A or B,
     defuse, rounds; the rest is ours). Scenario 14 (`net_rules.h`
     NET_SCENARIO_SND), team play like Capture the flag, with rounds won
     as the score (`netTeamScore`). Red attacks and blue defends every
     round, so the sides never swap. The sides, starts and respawns are
     CTF's (`gevrSidesBases`, `gevrSidesPads`, shared). The sites are the
     two start pads farthest apart on the defenders' half, A the one
     nearer red. If that half has fewer than two pads, any two pads except
     red's base are used. The online pad list grows with the player count,
     so the sites change with it but agree on every machine. The rules
     (`net_snd.h`, pure): 3 s to get ready (no plant, nobody eliminated),
     120 s to plant, 40 s on the bomb, 5 s on the result. Red wins when
     blue is all dead (planted or not) or the bomb goes off. Blue wins
     when red is all dead before a plant, the time runs out unplanted, or
     the bomb is defused. A side with nobody on it is never eliminated.
     Holding the use button (the game's B: E on the keyboard, B on a pad
     or Touch, USE on the web pad) plants within 3 m of a site, taking 3 s,
     or defuses within 1.5 m of the bomb, taking 6 s. The hold is timed on
     the player's own machine. A joiner's machine then asks the host
     (NET_MSG_SND_ACT), which checks its own copy of that player with
     1.5 times the reach. The host's players and bots act at once. The
     host sends the state (NET_MSG_SND_STATE, on each change and every
     2 s). The dead wait for the next round: at its start each machine
     respawns the players it owns, on their side. The bomb is GoldenEye's
     bomb case (PchrbombcaseZ, twice its size, lying on the floor, its
     bounds lifting it out). When it goes off, the grenade's blast plays
     on every screen with its damage off, since the round is already
     decided. The line along the top: "ROUND 2    RED 1 - 0 BLUE", then the
     side's task, the clock with the sites' way and distance, "HOLD B TO
     PLANT", "PLANTING 48%", "BOMB PLANTED AT A 0:34 3m AHEAD", "ROUND
     LOST - bomb defused", "DEAD - you're back next round". Bots: the
     attackers make for the round's site (B in odd rounds, A in even) and stand on
     it to plant, then guard the bomb. Each defender guards one site; once
     the bomb is down they go to it and stand on it to defuse. Test hook:
     the script's "pad b MS" holds B. Tests: `net_core_native`
     test_core_snd (the rules, the message sizes), `test_multiplayer.py`
     test_snd_rules, `test_snd_play.py` (seven bots for three rounds in
     order, scored, everyone back each round, nobody twice; a warped plant
     at A, the bomb drawn, the round over, the host back), and
     `test_snd_sync.py` (two copies: the host plants, the joiner defuses
     through the host, every event on both). Found on the way: the online
     sync tests' "the host hosts" check passed on the title demo's stage
     load when hosting had failed (port 27007 taken). They now need the
     host's "hosted on port" line.
   - **Done: the match's music** (GE32's Music row: "Level's own",
     "Random", a track by name; Perfect Dark's Soundtrack, Dab's Mod
     `mplayer.c` mpChooseTrack). The tracks are GoldenEye's own
     multiplayer pool, the 43 of `music_0D2720.c` random_tracks, listed in
     mission order with GE32's names (`src/game/gevr_mpmusic.c`). Practice's
     row is "Music:"; the host's pause menu has SOUNDTRACK in the MATCH
     group (MUSIC is already the volume). The choice is the match config's
     `music` byte (0 the level's own, 1 Random, 2 and up a track; saved as
     MpMusic; a server's `--list` names them), so every machine plays the
     same. Random walks the pool from the launch's seed by the round's
     epoch (`net_core.c` netActiveMusicTrack): 43 is prime, so every
     track plays once before any comes again and two rounds never repeat.
     Only an online deathmatch's stage changes (Practice is one); co-op,
     Horde and the pre-match lobby keep their music. The hook is the top
     of getmusictrack_or_randomtrack. Logs: "mpmusic: stage 27 plays
     Citadel (track 6, chosen)" and `music.c`'s "music: track 1 plays N".
     Tests: `net_core_native` test_core_music (the row's wrap and save,
     clamping, offline and co-op keep their own, Random's 43-round walk for
     many seeds), `test_mpmusic_tracks.py` (the list is exactly the pool,
     each once, named), `test_mpmusic_play.py` (Practice on Bunker II with
     Citadel, Random and the level's own: the track that really starts).
   - **Done: the launcher frame deleted (2026-12-04).**
     - Add your ROM (decision 5) is the one screen before the game, only
       while there is no good ROM: the ROM box and PLAY under it. Its
       tabs, Online page, START row, friends sidebar and update line are
       gone. `vr_launcher.cpp` is `vr_menus.cpp` (the online engine,
       Options' pages, the notices, Add your ROM).
     - What it asked is asked in the panel at the title (stage 90), one
       notice at a time, in place of Options (`gevrTitleNoticeDraw`):
       the crash report offer, a newer save elsewhere (the save check,
       asked at boot; closing keeps this one), a campaign that failed to
       load (`gevr_campaign_failed.txt` in the base folder), and Options'
       Send debug log. B or Resume lets a notice go. Logs: "notice: the
       campaign failed", "notice: closed", "notice: answered".
     - The unranked warning (ghost race or the speedrun timer with a rule
       that doesn't count): the solo briefing's START asks it in the panel
       (`front.c`, `gevrUnrankedAsk`); "Start anyway" or "Turn off and
       start" starts the mission, B stays at the briefing.
     - The update offer (owner, 2026-12-21): the boot's update check
       answering "available" while the game is at the title raises a
       notice once a run (`gevrUpdateOfferTick`; not in a run Restart Game
       began). OK is Options' Update and the notice then shows its
       progress (the update line) with Close; Cancel, B or Resume let it
       be until the next start. While an update waits, the file select's
       Options has a red dot (`front.c`, `gevrUpdateWaiting`). None on iOS.
       Logs: "notice: an update to offer", "notice: update vX accepted" /
       "declined". `gevr_run_tests.py` points every test at a dead update
       URL so a newer release never pops it over a play test. Test:
       `test_update_offer.py`.
     - The update line and Send debug log sit under Options' pages. The
       panel's header says "Options"; its leave button in a mission is
       "Back to title" (a restart to the title, `GEVR_RESUME_TITLE`).
       Leaving a match goes back to Multiplayer's folder, couch co-op too.
     - Tests: `test_boot_straight.py` (c: a restart to the title; h: a
       failed campaign's notice opens the panel, B lets it go, the file is
       used up; i: the briefing's START asks twice with Ghost race and
       Teleport on, B stays, and with the original rules it starts with
       nothing asked), `test_options_fit.py` (was `test_launcher_frame`:
       every Options page in the panel, 98 in seven states, and the bar
       under them; it found Spectating, Game rules and Cheats 15 px too
       tall and a long update note under Send debug log, both fixed).
   - **Done: the web page is the ROM and PLAY (decision 6, 2026-12-04).**
     The card (`port/web/shell/index.html`) has the ROM box and one PLAY;
     its lobby list, code box, Quick Play, Join and Spectate are gone (the
     game's Online folder has them). A `?join=CODE` or `?watch=CODE` link
     names its game on the button ("PLAY: join game CODE", the code cleaned
     to letters and digits), and PLAY hands the code to the game
     (`gevrWebSetJoinCode` / `gevrWebSetWatchCode`), which joins or watches
     it from the title ("online: join CODE"). Test: `test_web_page.py`
     (`tools/webtest/page_test.mjs`, headless Chrome: the card, a join link
     before and after the ROM, a watch link with the ROM kept, no code).
   - **Done: sync on the web (step 7, 2026-12-04)**, below.
6. **Custom characters and photos** (decision 7; GE32's FACE, HEAD and
   OUTFIT pages, from the owner's screenshots). A player's *look* is an
   outfit and a head on top of their character: "Outfit: Custom" and
   "Head: Custom" keep the character's own until a photo is set.
   - **The lists are ours** (GE32's rules aren't in its strings). Outfits:
     the 33 bodies GoldenEye's multiplayer characters wear, in the
     character table's order, each named and pictured as its first
     character ("Mishkin", the "?" silhouette when it has no portrait).
     Heads: the heads of characters whose body has none (33), named
     for the model ("Dave", "Brosnan (Boiler)"). An outfit that carries
     its own head (Natalya, Jaws, ...; hasHead) shows "Head: Outfit's
     own". Height and voice follow the outfit's character; a head
     changes only the head.
   - **Bond's outfits and Hands (#405, 2026-12-11; owner's picks, Dab's Mod as
     the guide).** GoldenEye's own campaign adds Bond's four mission outfits
     after the roster's (34 to 37: Boiler Suit, Suit, Parka, Jungle), each with
     the Brosnan head its mission gives it when the head is Brosnan's
     (`gevr_look.c` s_bondOutfits); a hack's campaign keeps its table's list.
     - **Solo wears the look** (`gevrLookSoloBond`), as Dab's Customize
       Character goes over Joanna: no look keeps the mission's Bond; an outfit
       replaces his body, a head alone goes on the mission's body. Bond's
       height stays.
     - **One sleeve rule, every mode, flat and VR** (`bondview2.c`
       gevrPlayerCuff, the gun hands and the watch arm): FACE's **Hands** row
       (Auto, Tuxedo, Blue Suit, Boiler Suit, Jungle, Parka; MpHands,
       Guest<N>Hands, Face<i>Hands) when not Auto; else the sleeve GoldenEye
       made for the body worn (Dab's `gewatch.c` watchCuffForChr table, plus
       ours: Trevelyan, scientists and Moonraker Elite the boiler, Ourumov and
       the Janus/Russian soldiers the jungle, Baron Samedi the snow); else the
       mission's (solo, co-op) or the blue suit (a match). Solo with no look
       keeps the mission's outright. A spectator in someone's eyes wears theirs.
     - Online the hands are the lobby slot's third look byte (NET_MSG_LOBBY_LOOK
       is 11 bytes; NET_HANDS_MAX): a protocol change for the next release.
     - Per-character arms (Natalya's, Xenia's) would need new models: not done.
   - **6a: Head and Outfit. Done (2026-12-04).**
     - The lists (`src/game/gevr_look.c`): outfits are the distinct bodies
       in the character table's order (33 in GoldenEye). Heads are the
       distinct heads of characters whose body has none (33). They are
       named from the model file ("CheadbrosnanboilerZ": Brosnan (Boiler)),
       and a hack's own table gives its own lists. 0, "Custom", keeps
       the character's own until 6b's photo is set.
     - Saved per seat (MpOutfit, MpHead; Guest2Outfit...), synced with
       the settings.
     - Online, the look travels in the lobby slot (two bytes; the lobby
       state is now 538 bytes at eight players). A client asks the host
       once per change (NET_MSG_LOBBY_LOOK, 73; the release bumps the
       protocol). A change mid-match rebuilds the body as a character
       change does (`gevrNetBodyFollowsCharacter`).
     - `front.c` get_player_mp_char_body/head/height/gender read it, so
       every mode that dresses players from the character table wears it:
       online and local split screen (each seat its own). Your own body
       wears your look in every match, alone or not (owner, 2026-12-04):
       a match always has four player slots or more (Practice always
       has bots), so `bondview2.c` dresses it as multiplayer, never as
       the solo Bond. Solo missions dress Bond as the mission does.
       Horde loads its stage at START with no lobby, so the host puts its
       own look in its slot as the match launches
       (`netLobbyHostLaunchMatch` netSyncLocalLooks); its first spawn
       wore no look before.
     - Pages: the first page's **Face** row opens FACE (Player when
       several seats, Head, Outfit). It has a 3D preview: the look stands
       as GE32's, turned three quarters (LOOK_PREVIEW_POSE_TURN, 35
       degrees) with its arms at its sides (frame 155 of
       ANIM_holster_one_handed_weapon_and_adjust_suit, held; the unarmed
       idle held its fists up), and its rows have no numbers
       (`frontFolderUnnumbered`); framed as GE32's: head
       to hips, and cut by the screen's foot (owner, 2026-12-04: ours
       floated small in a box above the info line; `gevr_online.c`
       LOOK_BOX_*, front.c LOOK_PREVIEW_EYE_Y/DIST). GE32's page has no
       hint; ours keeps it (owner, 2026-12-04: keep the hints, just fit
       them): it, or a note (the picture window, an outfit with its own
       head), goes on the left in up to two lines, clear of the figure
       (`frontFolderInfoBefore`). Loaded as the cast screen loads its actor
       and drawn as title.c's Bond (`frontLookPreviewDraw`). The root keeps
       its height from draw to draw: reset to the floor, each loop of the
       idle blended it back in and dropped the figure a hip's height for
       two frames ("face: preview root jumped" if it ever moves again). It turns only when asked
       (owner, 2026-12-04), with controls free on every platform: L and
       R held (shoulders; F/X and the right mouse button on a keyboard),
       or a press on the figure dragged sideways (mouse, touch, VR laser;
       `frontLookPreviewInput`, FRONT_HIT_VIEW). The d-pad, C buttons and
       stick stay the rows'. Head and Outfit open GE32's grids: 8 by 3
       portraits a page, the Custom tile first with GoldenEye's "?" until
       a photo is set (the character's own portrait there looked like a
       second Bond), the pointed one's name below, "More 1/2".
     - Traps found: the portraits are intensity textures (drawn with
       FADEA their darks were see-through); a draw that sets its own
       combiner must hand the text's back (`microcode_constructor`); on a
       wide screen the pillarboxed front end squeezes 2D draws and
       vertices but not a viewport, so the preview maps its box into the
       4:3 middle with the aspect mode off.
     - Tests: `test_look.py` (the lists, names, models, seats and slots
       on a small table), `net_core_native` test_core_look (the slot,
       the message, its refusals, the client's ask once per change),
       `test_face_page.py` (the pages played: the preview, both grids,
       the saved choices, clean labels, the figure centred on 16:9, the
       Custom tile's "?", no turn by itself, L/R and drag turns),
       `test_look_sync.py` (two copies: the joiner's look on both, the
       body changed, each player dressed the same), `test_look_own.py`
       (alone in a deathmatch and in Horde you wear your look; a solo
       mission dresses Bond).
     - Not yet: co-op's partner unchecked.
   - **6b: Photos** (Perfect Dark's Perfect Head: a front and a side
     photo on the head). Choose a picture with the platform's picker
     (the ROM picker's). Line the face up (move, zoom, PD's camdraw
     page), then keep it as two small full-colour images in the save
     folder. Drawn by projecting the front photo onto the head's
     front-facing triangles and the side photo onto its sides, in
     place of the head's own texture (fast3d texture override).
     - The front photo is your **portrait** wherever your look is
       pictured: the FACE page, the grids' Custom tile, the
       character page's tile and the lobby. Without a photo, the
       character's own portrait (or GoldenEye's "?").
     - The photos **sync with the settings** (owner, 2026-12-04): the
       cross-platform sync (Drive) and iCloud carry them as they carry
       the saves. Head and Outfit are settings lines (MpOutfit, MpHead)
       and sync already.
   - **6b done (2026-12-04).**
     - FACE has Front photo and Side photo rows (Set/None), and Remove
       photos when one is set. A row opens the platform's picker, polled
       (`gevrPhotoPickOpen`): Android/Quest `MainActivity.openPhotoPicker`
       (a Quest 1: the game's own file list, in the panel over the page,
       `gevr_file_list_ui.h`),
       Klepton's own (native services), the PC's file chooser, the web's
       file input. The picture opens the line-up page: the stick moves it,
       L and R zoom, the front's face in the oval with the eyes on the line,
       the side facing left with the ear on the cross. Keep cuts the square
       into `$S/photos/player<N>.png` (256 x 128: front left, side right;
       a saved face's `face<i>.png` since, below)
       and sets the head to Custom; a photo needs the Custom head and an
       outfit without its own head (`gevrLookPhotoShows`).
     - On the head (`port/src/gevr_photohead.c`): each list of an N64 head
       is copied once per photo change, its triangles that face forward
       (and those facing up or down well inside the face: the nose, the
       lips) drawn with the front photo, the sides' with the side photo,
       inside the line-up's oval; the rest keep the head's texture. The
       frame: the head's height, the chin nine tenths down the photo, the
       ear halfway. Bean's heads (the XBLA art) are skinned and drawn by the
       GPU, so the same triangles are drawn over the head after it, with
       its matrix loaded, pushed out a hundredth from its middle
       (`gevrPhotoHeadOverlay`, `gevr_bean_pose.inc.h` beanPhotoOver); a
       corner that also follows the back is posed again at each draw. A cut
       head wears none.
     - The pictures reach fast3d as 16 x 16 stand-ins (`gevrPhotoPicture`)
       with a version in the texture key, so a new photo is a new upload.
       Traps: fast3d adds half a stand-in texel to filtered triangles
       (`gevrPhotoTexel` takes it back), and the strip's portraits draw with
       texture persp off, which halves s and t (G_TP_PERSP set).
     - The portrait: FACE, the grids' Custom tile, the Select Character
       strip and the lobby (`frontRenderCharacterPortrait`; a bot never
       wears a seat's photo).
     - Sync: Drive device records carry each photo (base64 and its time),
       a removal as a record with no data, newest wins; iCloud keeps
       `photo2:playerN.png` ({d, t}; up to 256 KB) merged at launch against
       `last-photos.txt`.
     - Tests: `test_photo.py` (+ `photo_native.c`: the file, the cut, the
       stand-ins), `test_face_photo.py` (pick, line-up, keep, the Custom tile,
       red on the N64 head, the side turned, removal), `test_face_photo_bean.py`
       (the same photos on a Bean head, none without them),
       `test_photo_portrait.py` (the strip and the lobby), `sync_native`
       testPhotos and `test_sync.py` (Drive: newest wins, removal, joiners).
     - Not checked yet: the Apple builds (iCloud code and the picker on
       iOS/tvOS/visionOS), photos in VR on the headset.
   - **6b line-up as GE32's (2026-12-05).** FACE's photo rows read Line up
     (or Choose without a photo) and open LINE UP FRONT/SIDE again at any
     time: Mark points, Size < n >, Turn < n >, Mirror (side), Photo:
     Choose, Done. A new picture asks for its points at once, one click
     each ("Click the mouth"): the eyes, nose and mouth; the side's ear,
     nose tip and chin. A similarity fit (`gevrPhotoFitMarks`) places the
     square, and the coloured crosses stay drawn. Mouse, touch and the VR
     laser click; a pad moves a cross and places it with A; Size/Turn step
     with left/right (held: repeats), L/R zoom, the stick or a drag moves.
     The box shows a dark checkerboard where the picture ends; beside it a
     still 3D preview wears the live cut (`GEVR_PHOTO_LIVE`; front at 20
     degrees, side in profile: `frontLookPreviewHold`). Done keeps the
     picture (`face<i>-front.jpg` / `-side.jpg`) and its fit (`.txt`,
     with the cut's CRC) beside the cut; sync and matches still carry only
     the 256 x 128 cut. Our targets are anthropometric (GE32's own weren't
     readable); the oval guide and the hints stay. Tests:
     `photo_native.c` (fit, crop, keep, reopen), `test_face_lineup.py`.
   - **Saved faces (2026-12-05, owner: ten).** GE32 keeps one face ("My
     face"); ours is a library of `GEVR_FACES` 10 (`port/src/gevr_photo.c`).
     Face i is `$S/photos/face<i>.png` (the cut) with its line-ups' pictures
     and fits beside it, and `Face<i>Name/Chr/Outfit/Head` in the ini (an
     empty name is a free place). Each seat wears one (`MpFace`,
     `Guest2Face`..`Guest4Face`, -1 none): its photos are that face's cut,
     choosing one puts its look on the seat, and the look the seat changes
     stays on it. A photo kept for a seat wearing none makes a face. FACE's
     last row, Face: < name >, steps them (None among them); A opens the
     Faces page: New face, Name (typed), Remove photos, Delete face (A
     twice), No face, then each face to wear. An older build's
     `photos/player<N>.png` becomes a face its seat wears, once the settings
     are read (a cut a face has already is that face). API for others (bots):
     `gevrFaceUsed/Name/Look/Path` in `gevr_photo.h`.
     - Sync: the cuts travel as the seat photos did (Drive records, iCloud
       `photo2:face<i>.png`); `isPhotoName`/`isPhotoFile` now take
       `face0..9.png` and no longer `player<N>.png`, so an older build and a
       newer one each keep their own (no removal is sent for a migrated
       file). The keys sync as settings (Face*, MpFace shared; Guest*Face
       stay on the device as the other Guest keys). iCloud's key-value
       store is 1 MB in all: ten photo cuts may not all fit (unchecked on
       Apple).
     - Matches still carry the worn cut alone (6c); the library is never
       sent.
     - Tests: `photo_native.c` k-r, `sync_native` testPhotos (old names),
       `test_sync.py`, `test_face_library.py`, `test_face_photo.py`.
   - **6c: Photos over the match connection.** Chunked reliable
     messages when a player joins or changes them, cached per slot,
     never stored on a server. "Others' faces: Show" (default) or Hide
     (others' photos not drawn, their heads their own).
   - **6c done (2026-12-04).**
     - A seat's photos go only while its player wears them (the Custom head
       on an outfit without its own: `gevrPhotoShared`), packed as one JPEG
       of the 256 x 128 picture (`gevrPhotoPack`, stb_image_write, quality
       85 down to 30 until it fits 48 KB; a real face is about 10 KB) and a
       byte of which halves are set.
     - NET_MSG_LOBBY_PHOTO (74; the release bumps the protocol) carries it
       in reliable chunks of 1000 bytes (`port/src/net/net_photo.h`: id, the
       hash of the bytes; total, 0 for a removal; offset; halves). A client
       sends its seats' to the host once per change; the host takes chunks
       only for slots the sender owns and sends every slot's to each peer
       but the peer's own, once per change and again to a new connection.
       A slot that leaves goes as a removal. Every machine keeps them all in
       memory, so a new host after a migration has them to send; a client
       forgets them when it leaves. A server relays them and draws none.
     - Others' photos are ids 5..12 (`GEVR_PHOTO_OTHER(slot)`) beside the
       seats' and the line-up's: the same stand-ins, heads and portraits.
       `gevrPhotoIdOfPlayer` picks a player's: this screen's seat, else the
       slot's while Others' faces shows them.
     - FACE's last row, **Others' faces: Show/Hide** (`OthersFaces` in the
       ini, synced with the settings). Hide draws others' heads and
       portraits as their own; the photos still arrive.
     - Local split screen needs nothing sent: each seat wears its own.
     - Tests: `net_core_native` test_core_photo (the chunks put together,
       out of place, damaged, too big; a client's upload once per change and
       its removal; the host's refusals, relay once per peer and never back,
       a new connection, a slot leaving; a server relays without drawing),
       `test_photo_sync.py` (two copies: each photo reaches the other, the
       joiner sees the host's red photo on their face, the host hiding
       others' faces sees none, the joiner gone the host forgets it).
   - **6d: Bots in a saved face (2026-12-05).** Owner: "make sure in our version
     we can use an uploaded face/character as a bot to fight against too", with
     the face library (up to ten saved faces, `gevr_photo.h` gevrFace*: a name, a
     character, outfit and head, and a 256 x 128 cut `$S/photos/face<i>.png`).
     - GE32 (its wasm's strings, read 2026-12-05): a BOTS page of rows "Bot N:
       look, personality", an EDIT BOT page with Look and Personality, "All looks"
       and "All personalities" rows, and "My face" among the looks ("bots' face",
       `--botfaces`, `GE32.HostFaces`). The bot's name rule isn't in its strings:
       a bot in a face has the face's name (6e: first "<face name> (Bot)").
     - The pick: the host's Select Character on a bot (#397's ^ and v) has the
       saved faces after the characters, one tile each, named for the face and
       pictured as its character (the bot's own photo on the tile of the face it
       wears; `front.c` frontCharSelectSetFaces, frontCharSelTile). **Bot Looks**
       (GE32's All looks; the BOTS page since 6e, the Bots sheet and the
       lobby's rules) puts one face on every bot, or "Their own" characters
       (`MpBotFace` in the ini, shown once a face is saved). A character picked for a
       bot takes its face off; the place keeps its pick for its next bots.
     - The bot slot takes the face's character, outfit and head as a player's look
       and the face's cut as its photo (`net_core.c` netBotWearFace:
       gevrPhotoPackFile packs it as a seat's), drawn on the host as
       `GEVR_PHOTO_OTHER(slot)` (whatever Others' faces says there: the host chose
       it) and sent to every peer by the slot photos' own relay, a late joiner
       too. **Nothing new on the wire** (the lobby slot and NET_MSG_LOBBY_PHOTO as
       they are); only a face a bot wears travels, never the library. A bot that
       leaves takes its photo with it. After a host migration the new host keeps
       relaying the bot's photo it has and the slot keeps its look; it does not
       re-dress the bot. A server has no library: no faces there.
     - The library is the saved faces' (`gevr_photo.h` gevrFaceUsed, gevrFaceName,
       gevrFaceLook, gevrFacePath: the ini's Face<i>Name/Chr/Outfit/Head and the
       cuts in $S/photos/face<i>.png).
     - Tests: `net_core_native` test_core_bot_face (the slot's look, name and photo,
       two bots in one face, the relay to a joiner and to a late one, the place
       keeping it, a character pick taking it off, Bot Looks on and off, a leaving
       bot, client and server refused), `test_bot_face_play.py` (Practice offline
       and a two-copy online match: two bots in two faces, each head its own photo).
   - **6e: The bot editor, personalities and names (2026-12-05, owner approved).**
     - GE32's BOTS and EDIT BOT on the folder's paper (`gevr_online.c`
       ONLINE_BOTS, ONLINE_EDITBOT): "Bot N: look, personality" per bot (the bots a
       hosted match has, else the count the match would play), All looks and All
       personalities; A on a bot: its Look (As All looks, each character, each
       saved face) and Personality (As all, then each). A on Practice's Bots row
       opens it (left and right still count them), and so does `gevrOnlineOpenBotEditor()` (`gevr_online.h`)
       for the host's options page. A hosted match takes a change at once. Each
       bot is numbered as it comes in (the smallest free, `net_core.c`
       s_bot_number), its look and personality the number's: `MpBot<N>Look`
       (0 All looks, 1 + a face, 100 + a character), `MpBot<N>Personality` (0 As
       all, else 1 + one), `MpBotPersonality` for all. The strip's pick on a bot
       (6d) is written to its number's look too. The in-match lobby's rules and
       Bots sheet have Bot Personality beside Bot Looks.
     - Personalities (`gevr_bot.c`'s header; "port, don't invent": Dab's Mod's PD
       simulant code, `bot.c`, `botcmd.c`, `botinv.c`; Perfect Dark VR isn't on
       this machine): **Normal** PD's GeneralSim as before; **Rusher** KazeSim
       (attacks on sight whatever it was fetching, distances 150 to 250);
       **Sniper** FarSight's distances (1000 to 2000) and RocketSim's weapon
       weighting moved to the long guns (sniper rifle, AR33, KF7 Soviet, RC-P90);
       **Vengeful** VengeSim (its target the player who killed it last, seen or
       not: bondview2.c's kill calls gevrBotNoteKill); **Camper** has no PD type:
       TurtleSim's pace (3.5 of Normal's 7.6) with PD's distance mode OK held at
       the spot it stands on once armed, back to it when pushed off, looking round.
       Only the host runs bots, so only the host needs them: **nothing on the
       wire**. After a host migration the new host's bots play its own settings.
     - Names: our own list of thirty (`net_core.c` s_bot_names, in the spirit of
       GE32's), none twice in a match, a session starting it somewhere new; a
       character pick keeps the name; a bot in a saved face has the face's name.
       The pause window's player list fits each name to its column with "..."
       (`port/vr/gevr_fit_text.h`; a fixed 14-letter cut made "Trevelyan (B").
     - Tests: `net_core_native` test_core_bot_personality (numbers, each and All
       personalities, a client's Normal, the editor's looks taken at once, the
       next bot of a number), `test_bot_personality_play.py` (Practice watching
       four Hard bots: bot 1 made a Camper on the pages, the others by the ini;
       the camper holds its spot; with a target 300 to 1000 off the rusher's own
       steps close in and the sniper's back off; the vengeful bot, killed by the camper through the cheat hook's `kill V K`,
       chases it; the names our list's), `test_fit_names.py`.
7. **Sync on the web** (owner, 2026-12-03: every platform has the same
   features): the cross-platform sync's Google Drive, which the web build
   lacked (`gevr_sync.h` stubbed it out), with a browser transport.
   - **Done (2026-12-04).** The PC's sync code, unchanged, over the
     browser's HTTP (`port/web/web_http.cpp`, a synchronous request, which
     only a worker may send): the launch's sync runs on a thread the page
     waits for (`port/src/main.c`), the rest on the sync's own threads.
     Google's sign-in and Drive answer the page with CORS; Drive's upload
     hides `Location`, so the resumable session's address is made from
     `X-GUploader-UploadID`. The device is a "Browser"; its files are
     `/data`'s, in IndexedDB. Two traps on the way, both fixed for the
     whole web build: no C++ exceptions (every throw aborted the game) and
     fsync (it waits for the page's thread: the launch hung), in
     `docs/web-platform.md`. Details in `docs/cloud-sync.md`. Test:
     `test_web_sync.py` (two browsers, one account, against
     `fake_google.py` with Google's CORS).

8. **Regressions against v0.5.34 restored (2026-12-05).** An audit of the
   batch against the release (deletions, deleted tests, settings, controls)
   found 13 jobs the deleted launcher frame did with no new home. Each is
   back in the game's menus, one commit and one test each:
   - Add your ROM: Play > Sync's Drive sign-in (and iCloud on Apple), so a
     fresh device can bring a synced ROM down (`test_sync_rombox.py`).
   - The boot's save check runs beside the title, never cut short: the file
     select says it is checking; a newer save or no answer in the sync's 8 s
     raises the notice, with Try again (`test_savecheck_boot.py`).
   - Friends' Invite at the title hosts a private lobby with the saved
     online settings (`test_friends_ui.py`).
   - Options > Mods: BASE ROM Change... (a restart to `GEVR_RESUME_ROM`, the
     ROM screen with a good ROM; `test_boot_straight.py` j).
   - The file select's "Starts with: ..." line (art set, GE-X, Oddjob's hat,
     cheats; "Next start:" while a campaign waits for Restart Game;
     `test_boot_straight.py` k).
   - The host's share copies the invite link (`?join=CODE`), "Link copied".
   - Open Games and LAN Games: Hide Button Reload, and Hide Flat Players for
     VR players; 16 games a page with More. Flat clients list VR-only games
     as Watch only (the old web page did; now every flat client does).
   - FACE: a Character row for the shown seat (`MpChr`, `Guest2Chr`..). A on
     it opens a page of every character's portrait, as Head and Outfit do
     (owner, 2026-12-10; `gevr_online.c` ONLINE_CHARS, GoldenEye's own "?"
     for the characters it has no photo of; `test_face_characters.py`).
   - Host delay cap 0 to 80 ms in 5 ms steps, a saved odd value kept
     (`test_host_delay_cap.py`).
   - Host a Game's last row, Favorites: every map, then every weapon set,
     Yes/No (`MpFavStages`, `MpFavSets`).
   - Join by Address, recents and the join take 127 characters.
   Folder tests: `test_mpfolder_restored.py` (1, 2, 3, 5, 6, 7).
   Deliberate (owner): the launcher frame, the old web lobby controls, the
   Diorama's own room AI (plucked guards run the real AI; their ragdoll,
   hat, gun and blood now stay in the room), unbalanced team picks.

9. **GE32 audit items (2026-12-05).**
   - Web, the game stops: Emscripten's abort (`onAbort`) or a WebAssembly
     trap (an uncaught `RuntimeError`) shows a stop card, "GoldenEye VR
     stopped: ...", with RELOAD, and opens the log. No WebGL draw 25 s after
     PLAY (the first `drawArrays`/`drawElements`, then the methods go back)
     opens the log by itself. The log has Copy log (all of it) and Hide.
     A local page's `?env=GEVR_WEB_TEST_CRASH=abort|trap|stall` stands in
     for a crash (`web_host.c`); `test_web_page.py` g.
   - Web controllers (GE32's picker and notes): under PLAY, "Controller:
     press any button", and after 5 s with none "Not showing? Restart your
     browser (chrome://restart)"; the picker skips headsets, keyboards,
     receivers and Corsair devices, and moves beside Fullscreen in the game.
     The game asks the page for each pad it would open (`web_host.c`
     pcTestInputPadAllowed) and rescans on a change (`input.c`
     inputPadsRescan). Auto takes every real controller (couch split
     screen), a pick that one alone (kept in the browser). Notes: "Controller
     ready: X", "X connected (not the chosen controller)", "Controller seen,
     not picked up by the game". Rumble goes to the pad the game names.
     Found on the way: the web game never opened any pad (SDL's controllers
     and haptics were started together, the browser's SDL has no haptics,
     and the failure took the controllers down too); now each starts on its
     own. `test_web_page.py` h (made-up browser gamepads).
   - Web ROM: dropped anywhere on the page (the box lights while a file is
     dragged over), and a `.zip` of it opened on the page: the largest
     .z64/.v64/.n64/.rom/.bin inside, stored or deflated (the browser's
     `DecompressionStream`, else a small inflate in `app.js` for Safari
     before 16.4). "Forget my ROM" under the box deletes `/data/ge.z64`
     (and a game's `picked.z64`) and syncs IndexedDB. `test_web_page.py` i.
   - Web on phones: the card's "Full screen (no browser bar)" shows an
     iPhone or iPad in Safari the Share > Add to Home Screen steps, and on
     Android opens the browser's install prompt once it offers one
     (`beforeinstallprompt`; the manifest is the site repo's, which already
     asks for fullscreen and landscape). Held upright, the stage is turned a
     quarter (GE32's way) instead of "Turn your phone sideways": the canvas
     reports its own landscape box (`getBoundingClientRect`), and a touch on
     it is handed to SDL as a copy in the turned stage's coordinates. The
     screen's safe area pads the stage, turned with it, so the touch
     controls clear the notch and home bar. `test_web_touch_playtest.py`'s
     third run (upright) and `test_web_page.py` j.
   - **K4, the title names the lobby** (GE32's "GE32 lobby - 2/8 - mode - map -
     starting in 10 s"): online the PC window's and the browser tab's title is
     "GoldenEye VR lobby - 2/8 - Normal - Bunker II", then where the match is
     (joining, lobby, warmup, waiting for players, starting in 10 s, watching;
     nothing more in play, as GE32's), "practice" for Practice (`net_core.c`
     netLobbyTitleText). The PC window keeps its frame rate after it
     (tools/gevr_coop_playtest.py reads it); the tab is set by `web_host.c`
     gevrWebSetTitle and goes back to the page's own offline. Tests:
     `test_window_title.py`, `touch_playtest.mjs`'s last check.
   - **K2, the kill feed** (GE32's "%s killed %s", "%s killed themselves", "%s
     died"): up to four lines in each view's top-left corner for 5 s (under the
     stats when they show; a headset's HUD panel, upper left), every mode with
     match rules, every screen; gold when you made the kill, red when you died
     (`src/game/gevr_killfeed.c`). Noted where the game counts the death
     (`record_damage_kills`): the owner for its players and the host's bots,
     every other machine when the owner reports it. The owner names its killer
     in its state's dead byte (`net_rules.h` netDeadCode: bit 0 dead, above it
     0 unsaid, 1 no attacker, 2 + the killer's slot; a payload change, same
     size), so every machine credits and words the death as the owner counted
     it; before, a copy credited the last damage it had seen, which could be a
     shot from an earlier life. Test hooks: gevr_cheat.txt "die", "suicide",
     "killedby<N>". Tests: `net_core_native` test_core_dead_code,
     `test_kill_feed_sync.py` (two copies: the three lines on both, in order,
     the copy credited as the owner named it, shots).
   - **K3, PRESS START** (GE32's "Press Start"; GoldenEye's own match start has
     only the swirl round Bond, and its "press start" is the death screen's): when
     a stage with match rules loads (`lv.c`), each of this machine's players
     waits behind a pulsing "PRESS <START's key>" ("PRESS TRIGGER" in a headset),
     standing still, firing nothing and taking no harm, until a new press of
     START, A or the trigger, made after every button was let go
     (`src/game/gevr_pressstart.c`, read in `input.c`). That press is the
     prompt's alone (START opens no pause). Online only the local players wait;
     the match and the others go on; after 15 s a player goes by itself, so
     nobody away from the screen holds up a round. Not in the match lobby or the
     menus. The tests' runner turns it off (`GEVR_TEST_NO_PRESS_START=1`, its
     `test_env`) so the play tests drive a match from its first frame. Test:
     `test_press_start.py` (the stick held moves nothing, START lets go once,
     then it walks; no bot waits; a shot of the prompt).
   - **K1, the dead watch** (GE32's: whoever waits spectates): a player out of
     the round (`bondview2.c` gevrSlotOut: Search and destroy's dead till the
     next round, You Only Live Twice's out of lives) and a late joiner waiting
     for the next round get the whole spectator suite once the fall's fade is
     done: the Diorama first, the players with the spectator's keys, pad and
     Touch buttons, their eyes and back, the death screen's black and its green
     PRESS START gone (`net_core.c` gevrLocalWatches, `gevr_spectator.c`,
     `net_player_sync.c` netSpectatorFrame). In a team game the out follow their
     own side only and their Diorama hides the other side's figures and names
     (netCanFollow, netSpectatorHides); their own body rides along unseen here
     and stays where it fell on other machines. Flat and headset (stereo stays
     on for the Diorama while dead). docs/spectator.md has it. Test:
     `test_spectate_out.py` (S&D: the side shown and hidden, steps through
     teammates only, their eyes and back, back in play at round 2; YOLT: out of
     lives, anyone; shots).
   - Hosting and the online list:
     - **Host Options** (GE32's HOST OPTIONS) is Host a Game's page on the
       folder paper: Mode; for a deathmatch Scenario, Level, Game Length,
       Weapons (Custom adds a Custom Weapons row: its WEAPONS page sets the
       four guns, `MpCustom1..4`), Music, Cheats (DK Mode, Paintball, No
       radar, Line mode, No teleport), Players, Bots (Off, Fill, 1..), Bot
       Skill, Bot Looks; Horde its Level; then Faces, Who Can Join, Lobby
       First, VR Players Only, Hand Reload Only, Spectators, Favorites and
       Start Hosting, START hosts too. Every choice is saved
       (`net_core.c netHostStep`) and the match that starts is the one set
       up (`online: hosting ...` and `config applied: ...` say the same
       line). Bot Looks waits for the bot editor
       (`gevrOnlineOpenBotEditor`, a stub). The pause window keeps its
       match rows. Test: `test_host_options.py`; `test_multiplayer.py`
       host options page.
     - **Open Games and LAN Games say the mode**: a row is GE32's
       "name, mode, map, count" ("Ops  CTF Streets 0/8"; Co-op and its
       mission, Horde and its map), the weapon set (a co-op game's
       difficulty) on the info line. The host sends the game as it is now
       with each heartbeat (`match|stage|weapons|scenario`: PC, Apple,
       Quest, web and the dedicated server's bridge) and LAN beacons carry
       a scenario tail ('C'). The lobby Worker must store `stage`,
       `weapons` and `scenario` from the heartbeat and list `scenario`;
       until it does, rows show the map only, as before. Test:
       `test_open_games_mode.py` (4:3 and 16:9 shots), `test_pc_lobby.py`,
       `LobbyClientTest`.
     - **Late joiners are told**: once in, the top message says
       "JOINED IN PROGRESS, 3:20 LEFT", or "3:20 LEFT - YOU PLAY NEXT
       ROUND" while they watch; co-op and Horde's wave have their own
       words. Test: `test_late_join_notice.py`.
     - **Faces** (host rule, default On): Off shows no player's photo face
       to anyone in the room; the photos still travel, so On brings them
       back at once. In Host Options, the Hosting page and the pause
       window's rules (`MpFaces`, `NetMatchConfig.faces_off`). Test:
       `test_host_faces_sync.py`.
   - **Hints name the keys in use** (GE32: "{A}/Enter: Select"). One helper,
     `port/src/input.c` gevrHint (gevrHintKeys for a match's player), fills
     {A} {B} {START} {LR} {STICK} (and the watch pages' {ROW} {VAL}) for the
     device used last: a pad (its family: A/Cross, Start/Options/+, LB RB),
     the keyboard and mouse (Click, E, Enter, F and R-Click, the arrows), touch
     (Tap, PREVIOUS, START), a headset's controllers (A, B, Menu). Open Games
     says "Click: Play or watch" there. A or a click on a game one may watch
     opens **Play or Watch** (Play, Watch; Play dimmed where there is no place),
     and joins nothing until one is chosen (owner, 2026-12-08: a PC's click had
     joined a Horde round as a player, "It should let me join as a spectator
     or as a player"; `gevr_online.c` ONLINE_JOINAS, test_mpfolder_restored
     2c); a watch-only game is watched at once, as before. Open Games and LAN
     Games have no WATCH tab (START) any more: the page asks (owner,
     2026-12-10: "not sure why the top right tab says WATCH when joining a
     game"; test_mpfolder_restored 2d). Another campaign's game, which A
     joined at once and only the tab watched, asks too. The folder's lines use it
     (Practice, Hosting, Open Games, LAN Games, More, Favorites), the watch
     pages' legends too (`mpmenu.c` gevrWatchKeys: the headset's words as
     written, a pad's d-pad and stick, W/S and the arrows). FACE and the photo
     line-up keep their lines for the photo work. The game's own screens'
     footers ("A:OK  B:BACK") stay: they are the buttons a click or tap
     presses. `test_folder_hints.py`.
   - **Multiplayer's first page is GE32's** (gevr_online.c ONLINE_PICK, drawn
     by `front.c` frontFolderFirstPageDraw). It has big numbered rows:
     1. Coop Campaign, 2. Online Multiplayer, 3. Local Multiplayer. They use
     the mode select's font, numbers and band, under the folder's
     paper-clipped Bond photo (the wallet's SW_PHOTOBOND, the file's own
     Bond, as the mode select shows it). The rows sit 0x1C apart from 0xCC,
     where the mode select has 0x20 from 0xDC, so the info line keeps the
     folder's foot. Local is dim with one controller ("needs a second
     controller"). Practice, Name and Face moved to Online, after its
     online rows, as GE32's Online page: Quick Play, Host a Game, Open
     Games, Join with a Code, Practice, Name, Face, then LAN Games, Join by
     Address, Voice. Name opens the Names page on a flat screen (players
     2 to 4's too); a headset types it in place. Online always opens, and
     with no network only its online rows are dim. A practice left comes
     back to Practice, with PREVIOUS going to Online.
     `test_mp_first_page.py`; the other tests reach Practice, Names and
     FACE through Online (`test_online_folder.py` to_online_row).
   - **Solo Horde, list pages and the level grid** (owner, 2026-12-06: "solo
     first and foremost"; "see them all at once and choose").
     - Solo Horde is **Practice's Mode: Horde** (2026-12-07; owner: "I like how we
       used to have the horde mode in multiplayer, not a separate option").
       From 2026-12-06 to 12-07 it was a fourth first-page row, 4. Horde; that
       row is gone and the first page has GE32's three again. Practice's first
       row is Mode (Deathmatch or Horde, saved as `PracticeMode`; a ROM hack's
       campaign keeps Deathmatch). A folder page shows eight rows; a longer
       list moves up into the room under the title and shows ten (`front.c`
       FOLDER_LIFT, 2026-12-15), so Online's ten and Practice's nine are one
       page. Longer lists (Scenario, Music) turn in pages of ten by the wheel,
       the arrows or the pad (`test_folder_scroll.py`).
     - On Horde, Practice has Level, Start Wave, and Your House when there is a
       room scan. While the house is on, a Theme row picks the map the house's
       guards and doors come from.
     - START hosts Horde as Practice does (`net_core.c` netHordeSoloHost): on
       the loopback, in no list, joinable only by this screen's players. It
       goes into the run's setup break. Leaving the run comes back to
       Practice, still on Horde.
     - A on a **Mode, Scenario, Weapons or Music** row (Practice, Host a Game)
       opens a list page with every choice; the current one is marked and A
       sets it (`netPracticeSet` / `netHostSet`, by the steps' rules).
     - A on a **Level** row (Practice, Host a Game, Horde) opens the in-match
       MAP picker's photo grid (`front.c` frontStageSelect*). Horde's grid
       has **Your House** first when there is a scan. Picking it asks the
       safety notice the first time; picking a map turns the house off.
     - A on **any other row of more than two values** opens the same list
       page (owner, 2026-12-10: "any option with more then two options should
       have a screen to see all the choices... like the game servers option";
       `gevr_online.c` onlineListOpenRow): Servers, Who Can Join, the seat,
       Start Wave, Game Length, Players, Bots, Bot Skill, the Custom guns, a
       bot's Personality, the Voice page's choices. Its values are read off
       the row (stepped through once and back, nothing saved) and listed from
       the row's first, or the settings table's. A row of two still turns
       over. A on a bot's Look opens a page of portraits instead, as
       FACE's Character (owner, 2026-12-10): As All looks, every character,
       each saved face (its character's portrait), built from those, not
       stepped: picked, the bot takes it; B changes nothing
       (`onlineBotLookOpen`, `test_bot_look_page.py`). BOTS' All looks opens
       the same page (their own characters, each saved face) and All
       personalities a list (the personalities' table), never by stepping
       (each step sets every bot, each one's own lost): a pick sets every
       bot, B changes nothing, and while bots have their own the first is
       Mixed, the one it is on, picked changing nothing (owner, 2026-12-10:
       "cycling through them without knowing what the choices are sucks";
       `test_bot_all_pages.py`). The page shows the list as the folder logs
       it ("folder: list shows").
       `test_folder_choices.py` (its e guards the class in the source).
     - Left and right still step every row. `test_folder_lists.py`.
   - **The flat pause is GoldenEye's MP pause** (`mpmenu.c` gevrPauseFaceUp).
     It applies to one player online on a flat screen, with no headset
     stereo, Horde or co-op. START opens the watch's SCORES page instead of
     the pause window: the green "< PLAY >", "Rank: 1st", SCORES, and
     everyone in the match in two columns of name, points and ping (up to
     sixteen). Under them are OPTIONS and its keys ("A: OPTIONS   START:
     PLAY", named for the input in use). A on SCORES, or a click on OPTIONS,
     opens the pause window (`port/vr/vr_pause_menu.cpp`), which still has
     every function: rules, players, Restart match, Leave match, Settings,
     Friends. The stick pages the watch as the N64's does. START or B plays
     on, and so does a click on PLAY. `input.c` gevrNativePauseOpen waits
     while the page is up, and the mouse is free on it (front.c
     frontPanelNote for the page's own hits). A split screen keeps each
     view's watch, as before and as the N64's. The headset keeps its pause
     window. `test_pause_face.py`; `test_online_folder.py`'s Practice opens
     the window with START then A.
   - Voice chat's Talk (Options > Voice, beside Mute mic): Open mic (the
     default, unchanged), Push to talk (sends while Talk is held, a quarter
     second's tail) or Toggle. The capture stays open; unsent audio is
     dropped before the encoder. The HUD (and the VR HUD) says TALKING
     while it sends. Ini `VoiceTalk`, synced (`test_talk_play.py`).
   - Talk is a binding everywhere, defaults free of every other: T, a pad's
     left stick click (Back is the panel's), the touch screen's TALK under
     START (only while a Talk mode needs it online; movable in the layout
     editor), and in a headset a hand held at the mouth (Gestures > Talk
     gesture: off hand, gun hand, either, none; `TalkGesture`), since every
     Touch button is play's; the watch's raise and it exclude each other.
     The Siri Remote has no free button; Apple TV pads use L3. The web
     reads the key and the touch button but has no mic yet (listen only)
     (`test_talk_binds.py`, `pc_keybinds_native.cpp`).
   - Mute everyone (GE32's): the other players' voices silent on this
     machine (they still hear you), in Options > Voice and beside the
     pause panel's players header. Ini `MuteOthers`, synced
     (`test_mute_everyone_play.py`, `pause_ui_native.cpp`).

## The menus' own pages, enhanced (issue #447, owner 2026-12-28)

The issue asked for the old launcher's server browser back beside the game's
menus. Owner: "we don't want to put the lobby back in the launcher... we want
less and less in that launcher menu and more in the native game... we could
just enhance the screens in native menus to be better".

- **Open Games and LAN Games are a table** (`front.c` frontFolderTableDraw,
  `gevr_online.c` onlineGamesDraw), on the folder's own paper: Game, Mode, Map,
  State, Players, Ping. The page's own rows (Servers, Hide Button Reload) stay
  above it. Every column has the width its words need, measured over the whole
  list so that it does not move as the pages turn; the game's name has the
  rest, and the map gives way to it. State is Lobby, Warmup, Playing or Open,
  or what stops this player: Full, Watch (only to watch), No ROM (another
  campaign's). At the foot: the lit game's name and map in full, its weapons
  and what A does, the page and its arrows. Eight games a page. Play or Watch
  has the game's name for its title. (`test_games_table.py`)
- **Ping** is a column as in Dab's Mod's list: milliseconds, `--` where it is
  not known.
  - *Open Games*: the lobby service estimates it for each player who asks, from
    each side's measured round trip to Cloudflare and the distance between the
    two (goldeneyevr.com `services/lobbies/src/ping.ts`), and sends it as
    `ping`. Dab's sum (me to the lobby and the lobby to the host) would mislead
    here: every lobby of ours lives in one place. The foot says "about". It
    works for hosts of any version. A service that sends no `ping` leaves the
    column out.
  - *LAN Games*: measured. The list sends a small packet to each host it hears
    and takes the least of the last five answers (`net_discovery.c`
    discoveryPing). A host from before this does not answer: `--`.
    (`test_games_table.py`, `test_online_folder.py`)
- **GoldenEye's crosshair is on every page** with lines or portraits
  (`front.c` frontCrosshairDraw, frontPanelPointer; `input.c`
  inputStickMenuPush): the folder's pages, a split screen's lobby and a running
  match's folder, each player their own. It rests beside the lit line and goes
  with it as the d-pad, the keys or the other stick step; the left stick moves
  it at the folder's speed, and so do the mouse, a finger and a headset's
  laser; A or the trigger takes what is under it, or the lit line where there
  is nothing. Round and one size on the screen, whatever the page is drawn in.
  Select Character's strip has the stick to itself, as GoldenEye's does.
  (`test_menu_crosshair.py`, `test_menu_crosshair_play.py`)
- **Menu sounds** (Options > Audio, ini `MenuSounds`, on as GoldenEye's) turns
  off every menu's clicks and beeps, the panel's too; the game's own sounds and
  the music play on. A new click in a menu file goes through
  `gevr_menusound.h`. (`test_menu_sounds.py`)

## GE32 reference (play.ge32.net, read 2026-12-03)

- Touch is an HTML pad presented as a standard gamepad in slot 3.
  - Left half: move stick. Right half: look stick, inverted. FIRE also
    aims by dragging.
  - In a menu, a tap sends `mousemove` to the point, then A 250 ms later.
- Networking runs over WebSockets in a worker (`net-worker.js`); ours is
  WebRTC, which Safari has.
- Their memory is 2.5 GB initial and 4 GB max. Ours is 512 MB growing to
  1.28 GB.
