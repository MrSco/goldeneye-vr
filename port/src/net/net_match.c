#include "net_match.h"
#include "net_rules.h"
#include <stdio.h>
#include <ultra64.h>
#include <bondtypes.h>
#include "bondconstants.h"

/* The launcher's order; the level ids are the ROM's LEVELID values. Online
 * every stage takes the host's player count, two to eight (issue #88; the
 * game's front.c multi_stage_setups capped the smaller maps at 3 or 2 for
 * split screen). A map with fewer start pads than players stands the extra
 * ones beside a pad (bondview_r.c gevrSpreadStartPad). Statue and Cradle
 * (#95) are the ROM's own MP setups (Ump_setupstatueZ, Ump_setupcradZ),
 * eight pads each, cut from the game's menu. The original thirteen
 * positions stay fixed because favorites and ballots use list positions.
 * Campaign-only arenas follow them (#219). */
static const NetMatchStage s_stages[] = {
    { "Facility",  34 }, { "Complex",   31 }, { "Temple",    38 }, { "Stack",    46 },
    { "Caverns",   39 }, { "Library",   48 }, { "Basement",  45 }, { "Caves",    50 },
    { "Egypt",     32 }, { "Bunker II", 27 }, { "Archives",  24 }, { "Statue",    22 },
    { "Cradle",    41 },
    /* Append: favourites and ballots persist the original thirteen indices. */
    { "Dam",       33 }, { "Runway",    35 }, { "Surface I", 36 }, { "Bunker I",   9 },
    { "Silo",      20 }, { "Frigate",   26 }, { "Surface II",43 }, { "Streets",   29 },
    { "Depot",     30 }, { "Train",     25 }, { "Jungle",    37 }, { "Control",   23 },
    { "Aztec",     28 },
    /* Append: the campaign levels whole of the multiplayer maps above (Horde lists none) */
    { "Facility (Full)",  34 | NET_STAGE_FULL }, { "Caverns (Full)", 39 | NET_STAGE_FULL },
    { "Egypt (Full)",     32 | NET_STAGE_FULL }, { "Bunker II (Full)", 27 | NET_STAGE_FULL },
    { "Archives (Full)",  24 | NET_STAGE_FULL }, { "Statue (Full)",  22 | NET_STAGE_FULL },
    { "Cradle (Full)",    41 | NET_STAGE_FULL },
};
#define HORDE_STAGES 26

/* The twenty missions (front.c mission_folder_setup_entries), the ROM's LEVELID values */
static const NetCoopMission s_coop_missions[] = {
    { "Dam", 33 }, { "Facility", 34 }, { "Runway", 35 }, { "Surface I", 36 }, { "Bunker I", 9 },
    { "Silo", 20 }, { "Frigate", 26 }, { "Surface II", 43 }, { "Bunker II", 27 }, { "Statue", 22 },
    { "Archives", 24 }, { "Streets", 29 }, { "Depot", 30 }, { "Train", 25 }, { "Jungle", 37 },
    { "Control", 23 }, { "Caverns", 39 }, { "Cradle", 41 }, { "Aztec", 28 }, { "Egyptian", 32 },
};

static const char *const s_difficulties[] = { "Agent", "Secret Agent", "00 Agent", "007" };

/* mp_weapon.c mp_weapon_set_text_table's order, as the ROM's LmpweaponsE names them */
static const char *const s_weapon_sets[] = {
    "Slappers only", "Pistols", "Throwing Knives", "Automatics", "Power Weapons",
    "Sniper Rifles", "Grenades", "Remote Mines", "Grenade Launchers", "Timed Mines",
    "Proximity Mines", "Rockets", "Lasers", "Golden Gun", "Custom",
};

static const char *const s_scenarios[] = {
    "Normal", "You Only Live Twice", "The Living Daylights", "The Man With The Golden Gun", "Licence To Kill", "Team 2v2", "Team 3v1", "Team 2v1",
    "Team 3v3", "Team 4v4",   /* net_rules.h: online only, by the game's 2v2 rules */
    "Gun Game",               /* GE32's: each kill, the ladder's next gun (below) */
    "Oddjob Hats",            /* GE32's: the throwing knives, drawn as Oddjob's hat */
    "Catch Oddjob",           /* GE32's: rounds, one player Oddjob, the rest after him */
    "Capture the Flag",       /* GE32's: two sides, a flag each (net_ctf.h) */
    "Search and Destroy",     /* GE32's: rounds, red plants a bomb at A or B, blue defuses it (net_snd.h) */
};

/* front.c multi_game_lengths */
static const char *const s_lengths[] = {
    "No limit", "5 minutes", "10 minutes", "20 minutes", "First to 5", "First to 10", "First to 20", "Last one standing",
};

/* front.c MP_handicap_table: the damage taken, as the game's menu words it */
static const char *const s_health[] = {
    "-10 (Hero)", "-4 (Veteran)", "-3 (Veteran)", "-2 (Veteran)", "-1 (Veteran)", "Normal",
    "+1 (Novice)", "+2 (Novice)", "+3 (Novice)", "+4 (Novice)", "+10 (Rookie)",
};

/* front.c mp_chr_setup, all 64: the game's own, then Rare's staff heads on Bond's tuxedo */
static const char *const s_characters[] = {
    "James Bond", "Natalya", "Trevelyan", "Xenia", "Ourumov", "Boris", "Valentin", "Mishkin",
    "Mayday", "Jaws", "Oddjob", "Baron Samedi",
    "Russian Soldier", "Russian Infantry", "Scientist", "Female Scientist", "Russian Commandant",
    "Janus Marine", "Naval Officer", "Helicopter Pilot", "St. Petersburg Guard", "Female Civilian",
    "Civilian", "Civilian 2", "Civilian 3", "Siberian Guard", "Arctic Commando", "Siberian Guard 2",
    "Siberian Special Forces", "Jungle Commando", "Janus Special Forces", "Moonraker Elite",
    "Female Moonraker Elite", "Rosika",
    "Karl", "Martin", "Mark", "Dave", "Duncan", "B", "Steve E", "Grant", "Graeme", "Ken", "Alan", "Pete",
    "Shaun", "Dwayne", "Des", "Chris", "Lee", "Neil", "Jim", "Robin", "Steve H", "Terrorist", "Biker",
    "Joel", "Scott", "Joe", "Sally", "Marion", "Mandy", "Vivien",
};

/* Every gun of the fourteen sets, plus the four that have a third-person
 * model of their own (player.c getPropForHeldItem): the knife, the shotgun,
 * the Phantom and the silenced D5K. */
static const NetMatchItem s_items[] = {
    { "PP7",                ITEM_WPPK },
    { "PP7 (Silenced)",     ITEM_WPPKSIL },
    { "DD44 Dostovei",      ITEM_TT33 },
    { "Cougar Magnum",      ITEM_RUGER },
    { "Golden Gun",         ITEM_GOLDENGUN },
    { "Klobb",              ITEM_SKORPION },
    { "ZMG (9mm)",          ITEM_UZI },
    { "D5K Deutsche",       ITEM_MP5K },
    { "D5K (Silenced)",     ITEM_MP5KSIL },
    { "Phantom",            ITEM_SPECTRE },
    { "KF7 Soviet",         ITEM_AK47 },
    { "AR33 Assault Rifle", ITEM_M16 },
    { "RC-P90",             ITEM_FNP90 },
    { "Shotgun",            ITEM_SHOTGUN },
    { "Automatic Shotgun",  ITEM_AUTOSHOT },
    { "Sniper Rifle",       ITEM_SNIPERRIFLE },
    { "Moonraker Laser",    ITEM_LASER },
    { "Grenade Launcher",   ITEM_GRENADELAUNCH },
    { "Rocket Launcher",    ITEM_ROCKETLAUNCH },
    { "Hand Grenade",       ITEM_GRENADE },
    { "Throwing Knife",     ITEM_THROWKNIFE },
    { "Hunting Knife",      ITEM_KNIFE },
    { "Remote Mine",        ITEM_REMOTEMINE },
    { "Timed Mine",         ITEM_TIMEDMINE },
    { "Proximity Mine",     ITEM_PROXIMITYMINE },
};

/* Gun Game's ladder: a player holds the gun of their points (each kill one, a
 * suicide one back), the last one's kill wins. GE32's own ladder cannot be read
 * from its game, so this one is ours: the automatics down to the pistols, the
 * Golden Gun last. */
static const uint8_t s_gun_game[] = {
    ITEM_FNP90, ITEM_M16, ITEM_AK47, ITEM_UZI, ITEM_MP5K, ITEM_SKORPION,
    ITEM_AUTOSHOT, ITEM_GRENADELAUNCH, ITEM_SNIPERRIFLE, ITEM_RUGER, ITEM_WPPK, ITEM_GOLDENGUN,
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
_Static_assert(COUNT(s_stages) <= 64, "stage favourites and ballots hold 64 maps");

int netStageCount(void) { return COUNT(s_stages); }
const NetMatchStage *netStage(int idx) { return idx >= 0 && idx < COUNT(s_stages) ? &s_stages[idx] : &s_stages[0]; }
const char *netStageName(int idx) { return idx >= 0 && idx < COUNT(s_stages) ? s_stages[idx].name : ""; }
int netStageIndexOf(uint8_t level_id) {
    for (int i = 0; i < COUNT(s_stages); i++)
        if (s_stages[i].level_id == level_id) return i;
    return -1;
}
int netStageIsFull(unsigned code) {
    return code <= UINT8_MAX && (code & NET_STAGE_FULL) && netStageIndexOf((uint8_t)code) >= HORDE_STAGES;
}
unsigned netStageLevelId(unsigned code) {
    if (netStageIsHouse(code)) return code & ~(unsigned)NET_STAGE_HOUSE;
    return netStageIsFull(code) ? code & ~(unsigned)NET_STAGE_FULL : code;
}
int netStageIsHouse(unsigned code) {
    return code <= UINT8_MAX && (code & NET_STAGE_HOUSE) != 0;
}

int netStageHasMpSetup(unsigned level_id) {
    int idx = level_id <= UINT8_MAX ? netStageIndexOf((uint8_t)level_id) : -1;
    return idx >= 0 && idx < 13;
}
int netStageUsesMpSetup(unsigned level_id, int mode) {
    if (!netStageHasMpSetup(level_id)) return 0;
    return mode == NET_MODE_DEATHMATCH ||
        (mode == NET_MODE_HORDE && netCoopMissionIndexOf((uint8_t)level_id) < 0);
}
/* The game's check that the campaign's cartridge has a setup file (prop.c
 * gevrStageSetupInRom), set as the ROM loads (gevr_romload.c romdataInit).
 * Unset, as in the tests that build this file alone: every stage. */
static int (*s_setup_in_rom)(int level_id, int mp);
void netStageSetSetupCheck(int (*check)(int level_id, int mp)) { s_setup_in_rom = check; }
int netStagePlayable(unsigned code, int mode) {
    const unsigned level = netStageLevelId(code);
    /* prop.c proplvreset2's choice: a "(Full)" stage its mission's, the house its theme level's */
    const int mp = !netStageIsFull(code) && netStageUsesMpSetup(level, mode);
    if (code > UINT8_MAX || netStageIndexOf((uint8_t)level) < 0) return 0;
    return !s_setup_in_rom || s_setup_in_rom((int)level, mp);
}
int netHordeStageCount(void) { return HORDE_STAGES; }
int netHordeStageValid(unsigned stage) {
    /* "Your House": any Horde map as its theme */
    if (netStageIsHouse(stage)) stage &= ~(unsigned)NET_STAGE_HOUSE;
    int idx = stage <= UINT8_MAX ? netStageIndexOf((uint8_t)stage) : -1;
    return idx >= 0 && idx < HORDE_STAGES;
}
const char *netHordeStageName(unsigned stage) {
    return netHordeStageValid(stage) ? netStageName(netStageIndexOf((uint8_t)netStageLevelId(stage))) : "";
}

int netCoopMissionCount(void) { return COUNT(s_coop_missions); }
const NetCoopMission *netCoopMission(int idx) { return idx >= 0 && idx < COUNT(s_coop_missions) ? &s_coop_missions[idx] : &s_coop_missions[0]; }
const char *netCoopMissionName(int idx) { return idx >= 0 && idx < COUNT(s_coop_missions) ? s_coop_missions[idx].name : ""; }
int netCoopMissionIndexOf(uint8_t level_id) {
    for (int i = 0; i < COUNT(s_coop_missions); i++)
        if (s_coop_missions[i].level_id == level_id) return i;
    return -1;
}
int netCoopStageValid(uint8_t level_id) {
    return netCoopMissionIndexOf(level_id) >= 0 || level_id == NET_COOP_FRONT_STAGE || level_id == NET_COOP_CUBA_STAGE;
}
const char *netCoopStageName(uint8_t level_id) {
    if (level_id == NET_COOP_FRONT_STAGE) return "in the menus";
    if (level_id == NET_COOP_CUBA_STAGE) return "Cuba";
    return netCoopMissionName(netCoopMissionIndexOf(level_id));
}
const char *netDifficultyName(int difficulty) {
    return difficulty >= 0 && difficulty < COUNT(s_difficulties) ? s_difficulties[difficulty] : "";
}

int netWeaponSetCount(void) { return COUNT(s_weapon_sets); }
const char *netWeaponSetName(int idx) { return idx >= 0 && idx < COUNT(s_weapon_sets) ? s_weapon_sets[idx] : ""; }

int netScenarioCount(void) { return COUNT(s_scenarios); }
const char *netScenarioName(int idx) { return idx >= 0 && idx < COUNT(s_scenarios) ? s_scenarios[idx] : ""; }
/* a scenario in a few letters, for a games list's row (GE32's "Ops CTF Streets 0/16") */
const char *netScenarioShortName(int idx) {
    static const char *const names[] = { "DM", "YOLT", "Flag Tag", "Golden Gun", "LTK", "2v2", "3v1", "2v1", "3v3", "4v4",
                                         "Gun Game", "Hats", "Catch", "CTF", "S&D" };
    _Static_assert(COUNT(names) == COUNT(s_scenarios), "a short name for every scenario");
    return idx >= 0 && idx < COUNT(names) ? names[idx] : "";
}

void netLateJoinText(char *out, int size, int mode, int watching, int over, const char *clock, unsigned wave) {
    char when[24];
    int i = 0;
    if (!out || size <= 0) return;
    for (; clock && clock[i] && i < (int)sizeof(when) - 1; i++)
        when[i] = clock[i] >= 'a' && clock[i] <= 'z' ? (char)(clock[i] - 'a' + 'A') : clock[i];
    when[i] = '\0';
    if (over)
        snprintf(out, size, "MATCH OVER - YOU PLAY THE NEXT ONE");
    else if (mode == NET_MODE_COOP)
        snprintf(out, size, "JOINED THE MISSION IN PROGRESS");
    else if (mode == NET_MODE_HORDE && watching)
        snprintf(out, size, wave ? "WAVE %u UNDER WAY - YOU PLAY AFTER IT" : "WAVE UNDER WAY - YOU PLAY AFTER IT", wave);
    else if (mode == NET_MODE_HORDE)
        snprintf(out, size, wave ? "JOINED IN PROGRESS - WAVE %u" : "JOINED IN PROGRESS", wave);
    else if (watching)
        snprintf(out, size, "%s%sYOU PLAY NEXT ROUND", when[0] ? when : "MATCH UNDER WAY", " - ");
    else
        snprintf(out, size, "JOINED IN PROGRESS%s%s", when[0] ? ", " : "", when);
}

int netGameLengthCount(void) { return COUNT(s_lengths); }
const char *netGameLengthName(int idx) { return idx >= 0 && idx < COUNT(s_lengths) ? s_lengths[idx] : ""; }

int netHealthCount(void) { return COUNT(s_health); }
const char *netHealthName(int idx) { return idx >= 0 && idx < COUNT(s_health) ? s_health[idx] : ""; }

int netCharacterCount(void) { return COUNT(s_characters); }
const char *netCharacterName(int idx) { return idx >= 0 && idx < COUNT(s_characters) ? s_characters[idx] : ""; }

int netItemCount(void) { return COUNT(s_items); }
const NetMatchItem *netItem(int idx) { return idx >= 0 && idx < COUNT(s_items) ? &s_items[idx] : &s_items[0]; }
int netItemIndexOf(int item) {
    for (int i = 0; i < COUNT(s_items); i++)
        if (s_items[i].item == item) return i;
    return -1;
}
int netGunGameRungs(void) { return COUNT(s_gun_game); }
int netGunGameItem(int rung) { return s_gun_game[rung < 0 ? 0 : rung >= COUNT(s_gun_game) ? COUNT(s_gun_game) - 1 : rung]; }
const char *netItemName(int item) {
    int idx = netItemIndexOf(item);
    return idx >= 0 ? s_items[idx].name : "";
}

const char *netDualWieldName(int mode) {
    return mode == NET_DUAL_DOUBLES ? "Doubles" : mode == NET_DUAL_ANY ? "Any two guns" : "Off";
}

const char *netNextRoundName(int mode) {
    return mode == NET_NEXT_SHUFFLE ? "Shuffle" : mode == NET_NEXT_PLAYLIST ? "Playlist" : "Vote";
}

const char *netWarmupRuleName(int rule) {
    return rule == NET_WARMUP_RULE_30 ? "30 s" : rule == NET_WARMUP_RULE_60 ? "60 s" : rule == NET_WARMUP_RULE_120 ? "2 min" : "Off";
}

const char *netVoiceModeName(int mode) { return mode == NET_VOICE_COUCH ? "Couch" : "Proximity"; }
const char *netTeamName(int team) { return team == NET_TEAM_RED ? "Red" : team == NET_TEAM_BLUE ? "Blue" : "Unassigned"; }
const char *netBotModeName(int mode) {
    return mode == NET_BOT_FILL ? "Fill empty slots" : mode == NET_BOT_FIXED ? "Fixed count" : "Off";
}
const char *netBotDifficultyName(int difficulty) {
    static const char *const names[NET_BOT_DIFF_COUNT] = { "Meat", "Easy", "Normal", "Hard", "Perfect", "Dark" };
    return difficulty >= 0 && difficulty < NET_BOT_DIFF_COUNT ? names[difficulty] : "";
}
/* s_characters indices: Natalya, Trevelyan, Xenia, Ourumov, Boris, Valentin, Jaws, Baron Samedi */
int netBotCharacter(int n) {
    static const uint8_t leads[] = { 1, 2, 3, 4, 5, 6, 9, 11 };
    return n >= 0 && n < (int)sizeof(leads) ? leads[n] : -1;
}
