#ifndef GEVR_ACHIEVEMENTS_H
#define GEVR_ACHIEVEMENTS_H
/*
 * Achievements (docs/achievements.md): the 2023 Xbox release's 55, in our own
 * words, and VR extras. No store's service: the sideloaded builds have none, so
 * the list, what is unlocked and the progress toward it live in this module.
 *
 * port/src/gevr_achievements.c is the rules, with no game state
 * (port/tests/test_achievements.py); src/game/gevr_achievements_game.c reads
 * the game (the save, the match, force pull) and posts what happened.
 *
 * Kept in goldeneye-vr.ini, one line per unlock ("Ach.m.dam=1734100000", when)
 * and per item of progress ("AchP.map.3=1", "AchP.kills=57"). The cloud syncs
 * (Drive, iCloud) merge that file key by key, so an unlock on one device and
 * another on a second both survive: a key only ever goes from absent to set.
 * These keys merge by value, not by time (gevr_sync_keys.h iniMergeRule): an
 * unlock keeps the earliest stamp, a counter or a set's mark the largest, so
 * a device behind can never take progress back. Counters do not add up across
 * devices (each counts its own, the largest shows). AchScanned is each
 * device's own (its saves are its own).
 */
#ifdef __cplusplus
extern "C" {
#endif

/* what an achievement is earned by */
enum {
    GEVR_ACH_MISSION,   /* a mission completed on any difficulty (arg: the solo mission, 0 Dam .. 19 Egyptian) */
    GEVR_ACH_STORY,     /* every mission Dam..Cradle completed on a difficulty or harder (arg: 0 Agent .. 2 00 Agent) */
    GEVR_ACH_CHEAT,     /* a mission's cheat earned by its target time (arg: the mission) */
    GEVR_ACH_GOLDENGUN, /* Egyptian completed (its only difficulty is 00 Agent): the Golden Gun cheat */
    GEVR_ACH_MP,        /* a multiplayer condition (arg: GEVR_ACH_MP_*) */
    GEVR_ACH_VR         /* a VR feat (arg: GEVR_ACH_VR_*) */
};

enum {
    GEVR_ACH_MP_EVERY_MAP,
    GEVR_ACH_MP_MATCHES,
    GEVR_ACH_MP_EVERY_WEAPON_SET,
    GEVR_ACH_MP_EVERY_SCENARIO,
    GEVR_ACH_MP_STREAK,
    GEVR_ACH_MP_UNARMED_KILL,
    GEVR_ACH_MP_KILLS,
    GEVR_ACH_MP_MINES_COMPLEX,
    GEVR_ACH_MP_SLAPPERS_COMPLEX_LTK,
    GEVR_ACH_MP_MOST_HARMLESS,
    GEVR_ACH_MP_ODDJOB
};

enum {
    GEVR_ACH_VR_DISARM,        /* force pull took a gun out of a guard's hand */
    GEVR_ACH_VR_CATCH_GRENADE, /* force pull caught a live grenade */
    GEVR_ACH_VR_THROWN_KNIFE,  /* a guard killed by a throwing knife thrown with the arm */
    GEVR_ACH_VR_MELEE,         /* a guard killed by a melee blow of the hand */
    GEVR_ACH_VR_HAND_RELOAD    /* a gun reloaded by hand (Hand reload) */
};

/* the multiplayer targets */
#define GEVR_ACH_MP_MATCHES_NEEDED 10
#define GEVR_ACH_MP_STREAK_NEEDED  5
#define GEVR_ACH_MP_KILLS_NEEDED   100

/* flags */
#define GEVR_ACH_HIDDEN 0x01   /* "???" until unlocked */
#define GEVR_ACH_VRONLY 0x02   /* only in VR (the page says "VR") */

typedef struct GevrAchDef {
    const char *key;    /* the ini's name, never changed once shipped: "m.dam" */
    const char *name;
    const char *desc;
    unsigned char kind; /* GEVR_ACH_* */
    signed char arg;
    unsigned char flags;
} GevrAchDef;

int gevrAchCount(void);
const GevrAchDef *gevrAchDef(int i);
/* the index of the achievement of this kind and arg, -1 none */
int gevrAchFind(int kind, int arg);
/* when it was unlocked (seconds since 1970), 0 locked */
long long gevrAchUnlockedAt(int i);
int gevrAchUnlockedCount(void);
/* progress toward a counted one, for the page: "7 / 10"; 0 have, 0 need when it has none */
void gevrAchProgress(int i, int *have, int *need);

/* Unlock one (no-op when unlocked): stamps it, queues its toast and calls the
 * saver. 1 when it was new. */
int gevrAchUnlock(int i);

/* goldeneye-vr.ini. Read: 1 when the line was one of ours (taken). Write: each
 * line (no newline) to emit, in a stable order. */
int gevrAchIniRead(const char *line);
void gevrAchIniWrite(void (*emit)(void *ctx, const char *line), void *ctx);
/* forget everything (tests; and a settings reset never calls it) */
void gevrAchReset(void);
/* whether the first run's look at the saves was done (AchScanned) */
int gevrAchScanned(void);
void gevrAchSetScanned(void);

/* Called after an unlock or progress changes, to save goldeneye-vr.ini (the
 * game sets it; the tests count calls). Not called during an ini read. */
void gevrAchSetSaver(void (*save)(void));
/* the time source (tests) */
void gevrAchSetClock(long long (*now)(void));
/* the log (the game's vr_log; the tests capture it): each unlock, and why a
 * VR feat did not count (gevr_achievements_game.c), one line each */
void gevrAchSetLog(void (*log)(const char *format, ...));
void gevrAchLogf(const char *format, ...);

/*
 * The campaign. A save, as the rules need it: completed[mission][difficulty]
 * (difficulty 0 Agent, 1 Secret Agent, 2 00 Agent; the save marks the easier
 * ones done with a harder one), cheat[mission] (the cheat bit the mission's
 * target time earns). Missions 0..19.
 */
#define GEVR_ACH_MISSIONS 20
#define GEVR_ACH_STORY_MISSIONS 18   /* Dam..Cradle: Aztec and Egyptian are the bonus missions */
typedef struct GevrAchSave {
    unsigned char completed[GEVR_ACH_MISSIONS][3];
    unsigned char cheat[GEVR_ACH_MISSIONS];
} GevrAchSave;

/* What a save already shows (the first run's credit, docs/achievements.md):
 * the missions, the story and the cheats, counted for one summary toast
 * (gevrAchToastCredited) instead of a toast each. Returns how many it unlocked. */
int gevrAchFromSave(const GevrAchSave *save);
/* A mission completed now, counting (file.c end_of_mission_briefing), with
 * the save as it is after it: the mission, the story on that difficulty, the
 * cheat when beatTarget (the run met the target time), Golden Gun for Egyptian. */
void gevrAchMissionComplete(const GevrAchSave *save, int mission, int difficulty, int beatTarget);

/*
 * Multiplayer. A finished match, for one player on this screen; the game
 * decides it counts (two or more humans, a deathmatch, no cheats) before it
 * posts. Indexes are the game's own; counts are how many of each there are
 * to play (at most GEVR_ACH_MP_SET_MAX).
 */
#define GEVR_ACH_MP_SET_MAX 32
typedef struct GevrAchMatch {
    int map, mapCount;
    int scenario, scenarioCount;
    int weaponSet, weaponSetCount;
    int kills;
    int complex;          /* the map is Complex */
    int remoteMines;      /* the weapon set is Remote Mines */
    int slappersOnly;     /* the weapon set is Slappers Only */
    int licenceToKill;    /* the scenario is Licence to Kill */
    int oddjob;           /* this player played Oddjob */
    int mostHarmless;     /* this player got the Mostly Harmless award */
} GevrAchMatch;
void gevrAchMatchEnd(const GevrAchMatch *m);
/* The streak: a match that ends without the next starting from the same
 * session (back to the title, quit, solo) ends it. */
void gevrAchMatchStreakBreak(void);
/* A multiplayer kill of another human player by this screen's player,
 * counting; victimUnarmed: the victim held no weapon. */
void gevrAchMpKill(int victimUnarmed);

/* a VR feat (GEVR_ACH_VR_*), the game having checked it counts */
void gevrAchVrFeat(int feat);

/* The toasts, oldest first: the next unlock to show, -1 none (taken). */
int gevrAchToastNext(void);
/* ... the same, left queued (a message that has no room yet) */
int gevrAchToastPeek(void);
/* The unlocks played this session, in order (not the first run's credit):
 * how many so far, and one's place in that order (0: not this session). A
 * mission's unlocks are those past the count its start saw. */
int gevrAchSeq(void);
int gevrAchSeqOf(int i);
/* How many the first run's look at the saves unlocked (gevrAchFromSave: no
 * toast each), for one summary toast; taken. */
int gevrAchToastCredited(void);
/* the latest unlock, for the watch: -1 none */
int gevrAchLatest(void);

#ifdef __cplusplus
}
#endif
#endif
