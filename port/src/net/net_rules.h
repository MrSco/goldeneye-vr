/* Pure multiplayer rules shared with native regression checks. */
#ifndef GEVR_NET_RULES_H
#define GEVR_NET_RULES_H

/* Hit immunity, a hit ignored for a while after the last. Neither bit (the
 * default, the user's pick, 2026-10-08): a quarter second
 * (NET_HIT_SHORT_TICKS). NET_FUN_HIT_IMMUNITY: GoldenEye's, the red flash's
 * half second to a second. NET_FUN_HIT_EVERY: none, every hit counts, as in
 * Perfect Dark. The default needs no bit, so a saved 0 (every setup that
 * never touched the rule) gets it. Builds 0.4.11-0.4.13 (protocol 19) know
 * neither bit, so v0.4.14 is protocol 20. */
enum { NET_FUN_DK = 1, NET_FUN_PAINTBALL = 2, NET_FUN_LINE = 4, NET_FUN_NO_RADAR = 16, NET_FUN_HIT_IMMUNITY = 32,
       NET_FUN_HIT_EVERY = 64, NET_FUN_NO_TELEPORT = 128, NET_FUN_MASK = 247 };
/* Practice's Cheats page (GE32's: DK Mode, Paintball, Turbo mode, No radar; VrPracticeCheats):
 * the match's own fun bits, and GoldenEye's Turbo mode cheat, which is no match rule (the
 * machine's fast Bond, cheat.c CHEAT_TURBO_MODE: Practice is on one machine) */
#define NET_PRACTICE_TURBO 0x100
#define NET_PRACTICE_FUN (NET_FUN_DK | NET_FUN_PAINTBALL | NET_FUN_NO_RADAR)
#define NET_PRACTICE_CHEATS (NET_PRACTICE_FUN | NET_PRACTICE_TURBO)
#define NET_HIT_SHORT_TICKS 15
/* 0 every hit counts, 1 short, 2 GoldenEye's */
static inline int netHitImmunity(int flags) {
    return (flags & NET_FUN_HIT_IMMUNITY) ? 2 : (flags & NET_FUN_HIT_EVERY) ? 0 : 1;
}
static inline int netWithHitImmunity(int flags, int immunity) {
    flags &= ~(NET_FUN_HIT_IMMUNITY | NET_FUN_HIT_EVERY);
    return flags | (immunity == 2 ? NET_FUN_HIT_IMMUNITY : immunity == 0 ? NET_FUN_HIT_EVERY : 0);
}
/* Co-op-only rule in the existing config byte; no packet layout changes. */
#define NET_COOP_FAST_REINFORCEMENTS 8
#define NET_COOP_FUN_MASK (NET_FUN_MASK | NET_COOP_FAST_REINFORCEMENTS)
/* Drop weapon host rule (#409, next protocol): default ON in Co-op and Horde, off in Deathmatch. */
static inline int netDropWeaponRuleActive(int mode, int drop_weapon) {
    return (mode == 1 /* NET_MODE_COOP */ || mode == 2 /* NET_MODE_HORDE */) && drop_weapon != 0;
}
/* Zero is normal so existing saved preferences and zeroed configs stay normal. */
enum { NET_MOVE_NORMAL, NET_MOVE_50, NET_MOVE_75, NET_MOVE_125,
       NET_MOVE_150, NET_MOVE_175, NET_MOVE_200, NET_MOVE_COUNT };
static inline int netMovementSpeedPercent(int mode) {
    static const int percent[NET_MOVE_COUNT] = {100, 50, 75, 125, 150, 175, 200};
    return mode >= 0 && mode < NET_MOVE_COUNT ? percent[mode] : 100;
}
static inline int netMovementSpeedMode(int percent) {
    percent = percent < 50 ? 50 : percent > 200 ? 200 : percent;
    percent = ((percent + 12) / 25) * 25;
    for (int i = 0; i < NET_MOVE_COUNT; i++)
        if (netMovementSpeedPercent(i) == percent) return i;
    return NET_MOVE_NORMAL;
}
static inline float netMovementSpeedFactor(int mode) {
    return netMovementSpeedPercent(mode) * 0.01f;
}

enum { NET_GUN_NORMAL, NET_GUN_TINY, NET_GUN_BIG };
static inline float netGunSizeFactor(int mode) { return mode == NET_GUN_TINY ? 0.2f : mode == NET_GUN_BIG ? 2.0f : 1.0f; }
#include <stdint.h>
enum { NET_VOICE_PROXIMITY, NET_VOICE_COUCH };
enum { NET_TEAM_RED, NET_TEAM_BLUE, NET_TEAM_NONE };
#define NET_PING_UNKNOWN UINT16_MAX
#define NET_RADAR_BRIGHT_RANGE 4000.0f
static inline uint16_t netLatencyValue(uint32_t rtt, uint32_t last_receive, uint32_t now) {
    if (!last_receive || (uint32_t)(now-last_receive) > 5000) return NET_PING_UNKNOWN;
    return rtt >= NET_PING_UNKNOWN ? NET_PING_UNKNOWN-1 : (uint16_t)rtt;
}
/* A joiner whose name a connected player has: the same player back on a new
 * connection (a crash, a quit without a goodbye) only when the earlier one has
 * gone quiet. A live one is someone else with that name: two devices of one
 * player, whose name the cross-platform sync carries (docs/cloud-sync.md), both
 * play, the newcomer numbered ("Rocco 2"). ENet pings every half second. */
static inline int netSameNameIsReconnect(uint32_t last_receive, uint32_t now) {
    return !last_receive || (uint32_t)(now-last_receive) > 2000;
}
/* The scenarios: the game's own eight (MPSCENARIOS, 0..7: 5..7 its 2v2, 3v1
 * and 2v1), then two online team sizes past four players (protocol 16), then
 * GE32's: Gun Game (each kill the next gun of a ladder, net_match.c), Oddjob
 * Hats (throwing knives drawn as Oddjob's hat, gevr_oddjobhat.c), Catch
 * Oddjob (rounds, one player Oddjob, the rest after him, gevr_catch.c),
 * Capture the flag (two sides, a flag each, net_ctf.h and gevr_ctf.c) and
 * Search and destroy (rounds: red plants a bomb, blue defuses it, net_snd.h
 * and gevr_snd.c). */
enum { NET_SCENARIO_MWTGG_RULE = 3, NET_SCENARIO_TLD_RULE = 2, NET_SCENARIO_3V3 = 8, NET_SCENARIO_4V4 = 9,
       NET_SCENARIO_GUN_GAME = 10, NET_SCENARIO_ODDJOB_HATS = 11, NET_SCENARIO_CATCH_ODDJOB = 12,
       NET_SCENARIO_CTF = 13, NET_SCENARIO_SND = 14 };
/* The match's music (NetMatchConfig.music; GE32's Music row, PD's Soundtrack):
 * the level's own (GoldenEye's way, the default), random (a track each round,
 * the same on every machine, never the last round's again), or one track of
 * GoldenEye's multiplayer pool (music_0D2720.c random_tracks, 43 tracks; the
 * names and order are gevr_mpmusic.c's). */
enum { NET_MUSIC_OWN = 0, NET_MUSIC_RANDOM = 1, NET_MUSIC_FIRST_TRACK = 2 };
#define NET_MUSIC_TRACKS 43
#define NET_MUSIC_CHOICES (NET_MUSIC_FIRST_TRACK + NET_MUSIC_TRACKS)
/* the mp_weapon.c set of Oddjob Hats: the throwing knives */
#define NET_WEAPON_SET_KNIVES 2
/* 2v2 .. 4v4: a size of their own; Capture the flag's and Search and destroy's
 * sides split the match's players */
static inline int netScenarioFixedTeams(int scenario) { return scenario >= 5 && scenario <= NET_SCENARIO_4V4; }
static inline int netScenarioSplitsSides(int scenario) { return scenario == NET_SCENARIO_CTF || scenario == NET_SCENARIO_SND; }
static inline int netScenarioHasTeams(int scenario) { return netScenarioFixedTeams(scenario) || netScenarioSplitsSides(scenario); }
/* The game's scenario for a net one: 3v3, 4v4 and the split sides play by its
 * 2v2 rules (teams set per player, set_players_team_or_scenario_item_flag);
 * the sizes are ours. Gun Game and Oddjob Hats are the game's Normal with
 * their own weapons. */
static inline int netGameScenario(int scenario) {
    return scenario == NET_SCENARIO_3V3 || scenario == NET_SCENARIO_4V4 || netScenarioSplitsSides(scenario) ? 5
         : scenario == NET_SCENARIO_GUN_GAME || scenario == NET_SCENARIO_ODDJOB_HATS ||
           scenario == NET_SCENARIO_CATCH_ODDJOB ? 0 : scenario;
}
/* A scenario's own weapon set (the mp_weapon.c index), -1 when the host chooses:
 * the Golden Gun's (13), Gun Game's ladder with nothing on the pads (0, Slappers
 * only), Oddjob Hats' throwing knives (2). Every weapons choice, row and ballot
 * goes by this. */
static inline int netScenarioWeaponSet(int scenario) {
    return scenario == NET_SCENARIO_MWTGG_RULE ? 13 : scenario == NET_SCENARIO_GUN_GAME ? 0
         : scenario == NET_SCENARIO_ODDJOB_HATS ? NET_WEAPON_SET_KNIVES : -1;
}
/* The lengths a scenario takes, the first n of front.c's eight: The Living
 * Daylights the time limits only, as the game's own menu has it; Gun Game too,
 * the ladder's top being its point limit; Catch Oddjob, played in rounds */
static inline int netScenarioLengthCount(int scenario) {
    return scenario == NET_SCENARIO_TLD_RULE || scenario == NET_SCENARIO_GUN_GAME ||
           scenario == NET_SCENARIO_CATCH_ODDJOB ? 4 : 7;
}
/*
 * Catch Oddjob (GE32's; the rules are ours where its strings do not say):
 * rounds of NET_CATCH_ROUND_MS, each with one player redressed as Oddjob,
 * unarmed, and the rest hunting him. A hunter who kills him has caught him
 * (the kill is the point); if the clock runs out he has escaped (a point of
 * his own). For the first NET_CATCH_HEAD_START_MS nobody can hurt him. Only
 * Oddjob can be hurt, and he hurts no one. The next round's Oddjob is the
 * next player after the last, in slot order. The host runs the rounds and
 * says them (NET_MSG_CATCH_STATE); NET_CATCH_NONE: no round.
 */
#define NET_CATCH_ROUND_MS 60000u
#define NET_CATCH_HEAD_START_MS 5000u
#define NET_CATCH_NONE 0xFF
enum { NET_CATCH_RESULT_NONE, NET_CATCH_RESULT_CAUGHT, NET_CATCH_RESULT_ESCAPED, NET_CATCH_RESULT_DOWN };
/* the next Oddjob: the first player after prev (slot order, round the end) in
 * eligible, a bit per slot; NET_CATCH_NONE if fewer than two can play */
static inline int netCatchNextOddjob(int prev, unsigned eligible, int slots) {
    int n = 0;
    for (int i = 0; i < slots; i++) n += (eligible >> i) & 1;
    if (n < 2) return NET_CATCH_NONE;
    for (int k = 1; k <= slots; k++) {
        const int s = ((prev < 0 || prev >= slots ? -1 : prev) + k + slots) % slots;
        if ((eligible >> s) & 1) return s;
    }
    return NET_CATCH_NONE;
}
/* whether attacker may hurt target in a round with this Oddjob (attacker < 0:
 * the world, which hurts anyone; in its head start Oddjob is hurt by nothing) */
static inline int netCatchDamageAllowed(int oddjob, int attacker, int target, int head_start) {
    if (oddjob == NET_CATCH_NONE) return 1;
    if (attacker < 0) return target != oddjob || !head_start;
    return target == oddjob && attacker != oddjob && !head_start;
}
/* Practice's Scenario row also offers GE32's Watch bots and Watch gun game: the
 * deathmatch or Gun Game with the host's own seat watching (#396's spectator,
 * net_core.c netPracticeHost), the bot count the players. Practice's own choice,
 * saved with its Cheats (VrPracticeCheats); no match rule. */
#define NET_PRACTICE_WATCH 0x200
#define NET_PRACTICE_SAVED (NET_PRACTICE_CHEATS | NET_PRACTICE_WATCH)
static inline int netScenarioWatchable(int scenario) { return scenario == 0 || scenario == NET_SCENARIO_GUN_GAME; }
/* A side's places: the scenario's own, or a split scenario's half of the
 * match's players (the host's count, 2..8; red takes the odd one) */
static inline int netTeamCapacity(int scenario, int players, int team) {
    static const unsigned char caps[][2] = { {2,2}, {3,1}, {2,1}, {3,3}, {4,4} };   /* red, blue */
    if (!netScenarioHasTeams(scenario) || team < 0 || team > 1) return 0;
    if (netScenarioSplitsSides(scenario)) {
        players = players < 2 ? 2 : players > 8 ? 8 : players;
        return team == 0 ? (players + 1) / 2 : players / 2;
    }
    return caps[scenario - 5][team];
}
static inline int netTeamRequiredPlayers(int scenario, int players) {
    return netTeamCapacity(scenario, players, 0) + netTeamCapacity(scenario, players, 1);
}
/*
 * The sides are full: each holds its scenario's count. held: the places a
 * watcher (permanent spectator, a dedicated server's seat) takes out of the
 * ones the players need, as every connection holds one of the eight. That
 * many may stay empty, on either side, so 4v4 with a spectator plays 4 v 3;
 * the exact rule had the host's START wait for an eighth player who could
 * never come (2026-12-03 report: Quest host, browser spectator, "Waiting for
 * ready" with everyone ready).
 */
/* fill: bots still to come (the next round's latch, net_core.c netUpdateBots),
 * each to the side with more room, as netUpdateBots places them */
/* A split scenario (players: the host's count) needs a player a side, not every place */
static inline int netTeamRosterComplete(int scenario, int players, int slots, const uint8_t *connected, const uint8_t *team, int held, int fill) {
    int counts[2] = {0,0};
    if (!netScenarioHasTeams(scenario)) return 1;
    for (int i=0;i<slots;i++) if (connected[i]) {
        if (team[i] > 1) return 0;
        counts[team[i]]++;
    }
    const int cap0 = netTeamCapacity(scenario,players,0), cap1 = netTeamCapacity(scenario,players,1);
    if (counts[0] > cap0 || counts[1] > cap1) return 0;
    for (; fill > 0 && counts[0] + counts[1] < cap0 + cap1; fill--) {
        if (cap0 - counts[0] >= cap1 - counts[1]) counts[0]++;
        else counts[1]++;
    }
    if (netScenarioSplitsSides(scenario)) return counts[0] > 0 && counts[1] > 0;
    if (held <= 0) return counts[0] == cap0 && counts[1] == cap1;
    return counts[0] > 0 && counts[1] > 0 && (cap0 - counts[0]) + (cap1 - counts[1]) <= held;
}
/*
 * Even sides (owner, 2026-12-04: "all team mode should auto balance and also
 * let players choose their sides, but only if it doesn't unbalance"). A side's
 * room is its capacity less its humans (bots fill what is left), so a 3v1's
 * sides are even at their own sizes. A human with no side goes where there is
 * more room (the fewer humans on a tie, then red); a human's own pick stands
 * when that side has room and is left with no less room than the other, the
 * humans not yet placed counted toward evening it. The humans are counted
 * without the one placed or picking.
 */
enum { NET_SIDE_OK, NET_SIDE_FULL, NET_SIDE_UNEVEN };
static inline int netTeamBalancedSide(int scenario, int players, int humans0, int humans1) {
    const int room0 = netTeamCapacity(scenario, players, 0) - humans0;
    const int room1 = netTeamCapacity(scenario, players, 1) - humans1;
    if (room0 <= 0 && room1 <= 0) return NET_TEAM_NONE;
    if (room0 != room1) return room0 > room1 ? 0 : 1;
    return humans1 < humans0 ? 1 : 0;
}
static inline int netTeamPickAllowed(int scenario, int players, int team, int humans_there, int humans_other, int unplaced) {
    const int room = netTeamCapacity(scenario, players, team) - humans_there;
    if (room <= 0) return NET_SIDE_FULL;
    /* the humans not yet on a side go where there is more room: they can even it out */
    return room + unplaced < netTeamCapacity(scenario, players, 1 - team) - humans_other ? NET_SIDE_UNEVEN : NET_SIDE_OK;
}
/* Proximity: full volume to 8 m, a cubic fade to silence at 25 m (world units are cm).
 * The old 30 m / 60 m curve with a 10% floor carried voices across whole MP maps. */
#define NET_VOICE_FULL_CM 800.0f
#define NET_VOICE_SILENT_CM 2500.0f
static inline float netVoiceDistanceGain(int mode, float horizontal_distance) {
    if (mode == NET_VOICE_COUCH || horizontal_distance <= NET_VOICE_FULL_CM) return 1.0f;
    if (horizontal_distance >= NET_VOICE_SILENT_CM) return 0.0f;
    float remaining = 1.0f - (horizontal_distance - NET_VOICE_FULL_CM) / (NET_VOICE_SILENT_CM - NET_VOICE_FULL_CM);
    return remaining * remaining * remaining;
}
static inline int netVoiceGroupsMatch(int running, int scenario, int a_spectator, int b_spectator, int a_team, int b_team) {
    if (!running) return 1;
    if (a_spectator || b_spectator) return a_spectator && b_spectator;
    return 1; /* Active opponents remain audible with proximity attenuation. */
}
static inline int netVoicePairMode(int scenario, int selected, int a_team, int b_team) {
    if (!netScenarioHasTeams(scenario)) return selected;
    return a_team < 2 && a_team == b_team ? NET_VOICE_COUCH : NET_VOICE_PROXIMITY;
}
/*
 * A player's own health (protocol 29): the lobby slot's handicap, 0
 * (NET_HANDICAP_MATCH) the host's match health, otherwise one more than a
 * front.c MP_handicap_table index (1 Hero, x10 damage .. 11 Rookie), so a
 * cleared slot plays at the match's. NET_HANDICAP_HOST marks the host's pick
 * for that player, which always counts; a player's own pick counts only while
 * the host's Handicaps rule is on (NetMatchConfig.handicaps), so a stranger
 * cannot make themselves tougher in a match that did not ask for it.
 * Deathmatch only: co-op's difficulty and Horde's waves set the damage.
 */
#define NET_HANDICAP_MATCH 0
#define NET_HANDICAP_HOST  0x80
static inline int netHandicapValid(int value, int count) {
    return value == NET_HANDICAP_MATCH || (value > 0 && value <= 0xFF && (value & 0x7F) >= 1 && (value & 0x7F) <= count);
}
static inline int netHandicapIsHosts(int value) { return value != NET_HANDICAP_MATCH && (value & NET_HANDICAP_HOST) != 0; }
/* A table index as a slot's value (without the host's mark) */
static inline int netHandicapOf(int index) { return index + 1; }
/* The health a player plays with: an index into the table */
static inline int netHandicapResolve(int value, int rule, int match, int count) {
    if (match < 0 || match >= count) match = count > 5 ? 5 : 0;
    if (!netHandicapValid(value, count) || value == NET_HANDICAP_MATCH) return match;
    return netHandicapIsHosts(value) || rule ? (value & 0x7F) - 1 : match;
}
/* May the player change their own: the rule on, and the host has not set it */
static inline int netHandicapOwnEditable(int value, int rule) { return rule && !netHandicapIsHosts(value); }
/* The value for table index shown: the match's health is the match's again (it follows the host's) */
static inline int netHandicapPick(int index, int match, int count) {
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    return index == match ? NET_HANDICAP_MATCH : netHandicapOf(index);
}
/* One step along the table from the health shown */
static inline int netHandicapStep(int value, int rule, int match, int count, int dir) {
    return netHandicapPick(netHandicapResolve(value, rule, match, count) + (dir < 0 ? -1 : dir > 0 ? 1 : 0), match, count);
}
static inline int netTeamKillPoints(int shooter_team, int victim_team, int kills) {
    return shooter_team == victim_team ? -kills : kills;
}
static inline int netTeamDamageAllowed(int scenario, int friendly_fire, int self,
                                      int attacker_team, int target_team) {
    return self || friendly_fire || !netScenarioHasTeams(scenario) ||
        attacker_team == NET_TEAM_NONE || target_team == NET_TEAM_NONE ||
        attacker_team != target_team;
}
/*
 * A player state's dead byte (2026-12-05, the kill feed): bit 0 the owner's player
 * is dead; above it who killed them as the owner counted it, so every machine
 * credits and announces the owner's own: 0 not said, 1 no attacker (a fall, gas),
 * 2 + the killer's slot (their own slot: they killed themselves). Receivers that
 * test the byte for a death still do.
 */
static inline int netDeadCode(int dead, int killer, int no_attacker) {
    if (!dead) return 0;
    return 1 | ((no_attacker ? 1 : killer >= 0 && killer < 100 ? 2 + killer : 0) << 1);
}
/* the killer a dead byte names: their slot, -1 for none (*no_attacker set) or unsaid */
static inline int netDeadKiller(int code, int *no_attacker) {
    const int who = (code & 0xff) >> 1;
    if (no_attacker) *no_attacker = (code & 1) && who == 1;
    return (code & 1) && who >= 2 ? who - 2 : -1;
}
#endif
