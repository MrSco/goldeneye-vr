/*
 * The multiplayer match's tables, shared by the launcher (C++), the net
 * layer and the game's lobby page: one list each of the stages, the weapon
 * sets, the scenarios, the game lengths, the health steps, the characters
 * and the guns a custom set or a loadout may hold. The game's own text for
 * these lives in the ROM, which the launcher runs before; these are the
 * English names, used by every screen so they read the same everywhere.
 */
#ifndef _NET_MATCH_H
#define _NET_MATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All gameplay stages, in stable launcher/favourites order: name and LEVELID.
 * A map with a retail multiplayer setup is listed twice: as the multiplayer
 * map, and its campaign level whole as "(Full)", whose stage code is the
 * LEVELID | NET_STAGE_FULL (tester, 2026-10-27: Facility and Archives
 * stayed shut in Deathmatch while Horde had them open). */
#define NET_STAGE_FULL 0x40 /* every LEVELID the list names is below it */
/* Horde in the player's scanned home (docs/house-mixed-reality.md): the theme
 * level's LEVELID | NET_STAGE_HOUSE. The level loads (its guards, guns, music);
 * the house's tiles and pads are where the run is played. */
#define NET_STAGE_HOUSE 0x80
typedef struct { const char *name; uint8_t level_id; } NetMatchStage;
int netStageCount(void);
const NetMatchStage *netStage(int idx);
const char *netStageName(int idx);
int netStageIndexOf(uint8_t level_id);      /* -1 unknown */
int netStageIsFull(unsigned code);          /* a listed "(Full)" stage code */
unsigned netStageLevelId(unsigned code);    /* the LEVELID a stage code loads */
int netStageIsHouse(unsigned code);         /* a Horde stage code played in the house */
int netStageHasMpSetup(unsigned level_id); /* a retail Ump_setup file exists */
int netStageUsesMpSetup(unsigned level_id, int mode);
/* The campaign's cartridge has the setup file the stage code loads in that
 * mode: a ROM hack lacks some (Goldfinger 64 has no Statue multiplayer
 * setup, TND64 no Facility one and no Control mission). Every map list,
 * picker, vote, rotation and joiner offers or takes only these. */
int netStagePlayable(unsigned code, int mode);
void netStageSetSetupCheck(int (*check)(int level_id, int mp));   /* the game's (prop.c) */
/* net_core.c: the Deathmatch round being played is a "(Full)" stage */
int netRoundFullMap(void);

/*
 * The match's mode (NetMatchConfig.mode). Co-op plays a solo mission, the
 * config's stage then being the mission's LEVELID and its difficulty the
 * solo difficulty (DIFFICULTY_AGENT .. DIFFICULTY_007).
 */
enum { NET_MODE_DEATHMATCH = 0, NET_MODE_COOP = 1, NET_MODE_HORDE = 2 };
#define NET_HORDE_STAGE 24 /* Archives, the default */
/* Every gameplay stage: the same catalogue as Deathmatch, less the "(Full)"
 * entries (Horde plays a campaign level whole already). Horde uses a
 * mission's guard paths, or builds paths for multiplayer-only arenas. */
int netHordeStageCount(void);   /* the list's first entries */
int netHordeStageValid(unsigned stage);
const char *netHordeStageName(unsigned stage);
#define NET_HORDE_MAX_START_WAVE 50 /* horde_rules.h HORDE_MAX_START_WAVE */
#define NET_LOBBY_HORDE_STAGE 0x7f /* distinct from campaign stage-byte encoding */
#define NET_COOP_MAX_PLAYERS 4
static inline int netModePve(int mode) { return mode == NET_MODE_COOP || mode == NET_MODE_HORDE; }
#define NET_LOBBY_COOP_STAGE 0x80   /* a game list's stage byte: 0x80 | the co-op mission's LEVELID */
#define NET_DIFFICULTY_COUNT 4

/* Co-op missions, in the game's mission folder order (front.c mission_folder_setup_entries) */
typedef struct { const char *name; uint8_t level_id; } NetCoopMission;
int netCoopMissionCount(void);
const NetCoopMission *netCoopMission(int idx);
const char *netCoopMissionName(int idx);
int netCoopMissionIndexOf(uint8_t level_id);   /* -1 not a co-op mission */
/*
 * A co-op party plays the solo campaign through the game's own menus: the
 * config's stage is then the title stage (LEVELID_TITLE), and Cradle's
 * success leads to Cuba (LEVELID_CUBA, the credits), as front.c's
 * statistics page has it.
 */
#define NET_COOP_FRONT_STAGE 90
#define NET_COOP_CUBA_STAGE 54
int netCoopStageValid(uint8_t level_id);       /* a mission, the menus or Cuba */
const char *netCoopStageName(uint8_t level_id); /* where the party is: "in the menus", a mission */
/* How a co-op mission ended (NET_MSG_COOP_END), for the debrief (front.c) */
enum { NET_COOP_RESULT_FAILED = 0, NET_COOP_RESULT_COMPLETE = 1, NET_COOP_RESULT_ALL_DOWN = 2, NET_COOP_RESULT_ABORTED = 3 };
const char *netDifficultyName(int difficulty);

/* Weapon sets: GoldenEye's fourteen (mp_weapon.c) and the host's custom one */
#define NET_WEAPON_SET_CUSTOM 14
int netWeaponSetCount(void);
const char *netWeaponSetName(int idx);

/* Scenarios: the five for any party size, SCENARIO_NORMAL..SCENARIO_LTK, then
 * the team ones: the game's 2v2, 3v1 and 2v1 and online 3v3 and 4v4, then Gun
 * Game and Oddjob Hats (net_rules.h) */
int netScenarioCount(void);
const char *netScenarioName(int idx);
const char *netScenarioShortName(int idx);   /* "CTF", "DM": a games list's row */
/* What a player who came into a running match is told (net_player_sync.c): how long is left
 * (clock: the pause menu's "3:20 left", "" untimed), that the next round is theirs, Horde's wave */
void netLateJoinText(char *out, int size, int mode, int watching, int over, const char *clock, unsigned wave);

/* Game lengths: front.c multi_game_lengths, 0 unlimited .. 7 last one standing */
int netGameLengthCount(void);
const char *netGameLengthName(int idx);

/* Health: front.c MP_handicap_table, 0 (Hero, x10 damage) .. 10 (Rookie); 5 is normal */
int netHealthCount(void);
const char *netHealthName(int idx);

/* Characters: front.c mp_chr_setup, all 64 */
int netCharacterCount(void);
const char *netCharacterName(int idx);

/* Guns a custom set or a loadout may hold: a name and its ITEM_IDS value */
typedef struct { const char *name; uint8_t item; } NetMatchItem;
int netItemCount(void);
const NetMatchItem *netItem(int idx);
int netItemIndexOf(int item);              /* -1 not offered */
const char *netItemName(int item);         /* by item id; "" when not offered */
/* Gun Game's ladder: its length, and a rung's gun (clamped to the ladder) */
int netGunGameRungs(void);
int netGunGameItem(int rung);

/* The modes of the lobby's DUAL WIELD and NEXT ROUND rows */
enum { NET_DUAL_OFF = 0, NET_DUAL_DOUBLES = 1, NET_DUAL_ANY = 2 };
enum { NET_NEXT_VOTE = 0, NET_NEXT_SHUFFLE = 1, NET_NEXT_PLAYLIST = 2 };
/*
 * The pre-match lobby (NetMatchConfig.lobby, docs/match-lobby.md): the party
 * gathers on the title stage, no map loaded, until the host's START; then the
 * map loads, with a warmup first when the host's Warmup rule asks for one.
 */
enum { NET_WARMUP_RULE_OFF = 0, NET_WARMUP_RULE_30 = 1, NET_WARMUP_RULE_60 = 2, NET_WARMUP_RULE_120 = 3, NET_WARMUP_RULE_COUNT = 4 };
static inline int netWarmupRuleSeconds(int rule) { return rule == NET_WARMUP_RULE_30 ? 30 : rule == NET_WARMUP_RULE_60 ? 60 : rule == NET_WARMUP_RULE_120 ? 120 : 0; }
const char *netWarmupRuleName(int rule);
const char *netDualWieldName(int mode);
const char *netNextRoundName(int mode);
const char *netVoiceModeName(int mode);
const char *netTeamName(int team);

/*
 * Bots (NetMatchConfig.bot_mode/bot_count/bot_difficulty): player slots the
 * host runs with AI input (gevr_bot.c), for any deathmatch scenario. Fill
 * takes every slot no human holds; Fixed keeps bot_count of them. The
 * difficulty steps are Perfect Dark's simulants' (bot.c g_BotDifficulties).
 */
enum { NET_BOT_OFF = 0, NET_BOT_FILL = 1, NET_BOT_FIXED = 2, NET_BOT_MODE_COUNT = 3 };
enum { NET_BOT_MEAT = 0, NET_BOT_EASY = 1, NET_BOT_NORMAL = 2, NET_BOT_HARD = 3,
       NET_BOT_PERFECT = 4, NET_BOT_DARK = 5, NET_BOT_DIFF_COUNT = 6 };
const char *netBotModeName(int mode);
const char *netBotDifficultyName(int difficulty);
/* A bot's character for the n-th bot (the eight leads), -1 past them */
int netBotCharacter(int n);

#ifdef __cplusplus
}
#endif

#endif /* _NET_MATCH_H */
