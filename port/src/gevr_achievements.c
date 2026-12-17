/*
 * Achievements (docs/achievements.md, port/include/gevr_achievements.h): the
 * list, what is unlocked, the progress toward the counted ones, and the rules
 * that turn what happened into unlocks. No game state: the game posts what
 * happened (src/game/gevr_achievements_game.c) and the tests drive this alone
 * (port/tests/test_achievements.py).
 *
 * The list follows the 2023 Xbox release's 55 achievements (owner,
 * 2026-12-13: its requirements, our own names and wording), then the VR
 * extras. A key is the ini's name for it and never changes once shipped; the
 * order is the page's.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gevr_achievements.h"

#define M(key, name, desc, mission, flags) { key, name, desc, GEVR_ACH_MISSION, mission, flags }
#define C(key, name, desc, mission, flags) { key, name, desc, GEVR_ACH_CHEAT, mission, flags }

static const GevrAchDef s_defs[] = {
    /* the missions, on any difficulty */
    M("m.dam",       "Over the Edge",     "Finish Dam on any difficulty.", 0, 0),
    M("m.facility",  "Bottled Up",        "Finish Facility on any difficulty.", 1, 0),
    M("m.runway",    "Wheels Up",         "Finish Runway on any difficulty.", 2, 0),
    M("m.surface1",  "Cold Front",        "Finish Surface 1 on any difficulty.", 3, 0),
    M("m.bunker1",   "Camera Shy",        "Finish Bunker 1 on any difficulty.", 4, 0),
    M("m.silo",      "Lift Off",          "Finish Silo on any difficulty.", 5, 0),
    M("m.frigate",   "Shipshape",         "Finish Frigate on any difficulty.", 6, 0),
    M("m.surface2",  "Second Winter",     "Finish Surface 2 on any difficulty.", 7, 0),
    M("m.bunker2",   "Jailbreak",         "Finish Bunker 2 on any difficulty.", 8, 0),
    M("m.statue",    "Old Friends",       "Finish Statue Park on any difficulty.", 9, 0),
    M("m.archives",  "Paper Trail",       "Finish Archives on any difficulty.", 10, 0),
    M("m.streets",   "Rush Hour",         "Finish Streets on any difficulty.", 11, 0),
    M("m.depot",     "Freight Yard",      "Finish Depot on any difficulty.", 12, 0),
    M("m.train",     "End of the Line",   "Finish Train on any difficulty.", 13, 0),
    M("m.jungle",    "Into the Green",    "Finish Jungle on any difficulty.", 14, 0),
    M("m.control",   "Guardian Angel",    "Finish Control on any difficulty.", 15, 0),
    M("m.caverns",   "Deep Down",         "Finish Caverns on any difficulty.", 16, 0),
    M("m.cradle",    "For England",       "Finish Cradle on any difficulty.", 17, 0),
    M("m.aztec",     "Launch Window",     "Finish the secret mission Aztec.", 18, GEVR_ACH_HIDDEN),
    M("m.egypt",     "Gold Standard",     "Finish the secret mission Egyptian.", 19, GEVR_ACH_HIDDEN),

    /* the story: Dam to Cradle on a difficulty (or a harder one) */
    { "story.agent",  "Licensed",        "Finish every mission from Dam to Cradle on Agent or harder.", GEVR_ACH_STORY, 0, 0 },
    { "story.secret", "Classified",      "Finish every mission from Dam to Cradle on Secret Agent or harder.", GEVR_ACH_STORY, 1, 0 },
    { "story.00",     "Double-O Status", "Finish every mission from Dam to Cradle on 00 Agent.", GEVR_ACH_STORY, 2, 0 },

    /* the cheats, each earned by a mission's target time (front.c solo_target_time_array) */
    C("c.paintball",  "Messy Work",       "Earn Paintball Mode: Dam on Secret Agent in 2:40 or less.", 0, 0),
    C("c.invincible", "Untouchable",      "Earn Invincibility: Facility on 00 Agent in 2:05 or less.", 1, 0),
    C("c.dk",         "Big Head Day",     "Earn DK Mode: Runway on Agent in 5:00 or less.", 2, 0),
    C("c.2xgl",       "Double Lob",       "Earn 2x Grenade Launchers: Surface 1 on Secret Agent in 3:30 or less.", 3, 0),
    C("c.2xrl",       "Loud Exit",        "Earn 2x Rocket Launchers: Bunker 1 on 00 Agent in 4:00 or less.", 4, 0),
    C("c.turbo",      "Fast Forward",     "Earn Turbo Mode: Silo on Agent in 3:00 or less.", 5, 0),
    C("c.noradar",    "Off the Grid",     "Earn No Radar (multiplayer): Frigate on Secret Agent in 4:30 or less.", 6, 0),
    C("c.tiny",       "Small Target",     "Earn Tiny Bond: Surface 2 on 00 Agent in 4:15 or less.", 7, 0),
    C("c.2xtknife",   "Quick Release",    "Earn 2x Throwing Knives: Bunker 2 on Agent in 1:30 or less.", 8, 0),
    C("c.fast",       "Double Time",      "Earn Fast Animation: Statue Park on Secret Agent in 3:15 or less.", 9, 0),
    C("c.invisible",  "Now You Don't",    "Earn Invisibility: Archives on 00 Agent in 1:20 or less.", 10, 0),
    C("c.enemyrl",    "Heavy Traffic",    "Earn Enemy Rockets: Streets on Agent in 1:45 or less.", 11, 0),
    C("c.slow",       "Slow Motion",      "Earn Slow Animation: Depot on Secret Agent in 1:40 or less.", 12, 0),
    C("c.silverpp7",  "Silver Service",   "Earn the Silver PP7: Train on 00 Agent in 5:25 or less.", 13, 0),
    C("c.2xhknife",   "Twin Blades",      "Earn 2x Hunting Knives: Jungle on Agent in 3:45 or less.", 14, 0),
    C("c.infammo",    "Bottomless Clip",  "Earn Infinite Ammo: Control on Secret Agent in 10:00 or less.", 15, 0),
    C("c.2xrcp90",    "Spray and Pray",   "Earn 2x RC-P90s: Caverns on 00 Agent in 9:30 or less.", 16, 0),
    C("c.goldpp7",    "Gilded",           "Earn the Gold PP7: Cradle on Agent in 2:15 or less.", 17, 0),
    C("c.2xlaser",    "Light Show",       "Earn 2x Lasers: Aztec on Secret Agent in 9:00 or less.", 18, GEVR_ACH_HIDDEN),
    C("c.allguns",    "Armoury",          "Earn All Guns: Egyptian on 00 Agent in 6:00 or less.", 19, GEVR_ACH_HIDDEN),
    { "c.goldengun",  "The Man with the Gun", "Earn the Golden Gun: finish Egyptian.", GEVR_ACH_GOLDENGUN, 19, GEVR_ACH_HIDDEN },

    /* multiplayer: two or more human players, a deathmatch (not co-op or Horde), no cheats */
    { "mp.maps",      "Every Arena",      "Play a multiplayer match on every map.", GEVR_ACH_MP, GEVR_ACH_MP_EVERY_MAP, 0 },
    { "mp.matches",   "Regular",          "Play 10 multiplayer matches.", GEVR_ACH_MP, GEVR_ACH_MP_MATCHES, 0 },
    { "mp.weapons",   "Quartermaster",    "Play a multiplayer match with every weapon set.", GEVR_ACH_MP, GEVR_ACH_MP_EVERY_WEAPON_SET, 0 },
    { "mp.scenarios", "Rulebook",         "Play every multiplayer scenario at least once.", GEVR_ACH_MP, GEVR_ACH_MP_EVERY_SCENARIO, 0 },
    { "mp.streak",    "Marathon",         "Play five multiplayer matches in a row.", GEVR_ACH_MP, GEVR_ACH_MP_STREAK, 0 },
    { "mp.unarmed",   "Low Blow",         "Kill a player who is holding no weapon.", GEVR_ACH_MP, GEVR_ACH_MP_UNARMED_KILL, 0 },
    { "mp.kills",     "Centurion",        "Get 100 kills in multiplayer matches.", GEVR_ACH_MP, GEVR_ACH_MP_KILLS, 0 },
    { "mp.mines",     "Remote Control",   "Play a Remote Mines match on Complex.", GEVR_ACH_MP, GEVR_ACH_MP_MINES_COMPLEX, 0 },
    { "mp.slappers",  "Hand to Hand",     "Play Slappers Only on Complex in Licence to Kill.", GEVR_ACH_MP, GEVR_ACH_MP_SLAPPERS_COMPLEX_LTK, 0 },
    { "mp.harmless",  "Wallflower",       "Get the Mostly Harmless award in a multiplayer match.", GEVR_ACH_MP, GEVR_ACH_MP_MOST_HARMLESS, GEVR_ACH_HIDDEN },
    { "mp.oddjob",    "Hat Trick",        "Play a multiplayer match as Oddjob.", GEVR_ACH_MP, GEVR_ACH_MP_ODDJOB, 0 },

    /* VR extras */
    { "vr.disarm",    "Butterfingers",    "Pull a gun out of a guard's hand with force pull.", GEVR_ACH_VR, GEVR_ACH_VR_DISARM, GEVR_ACH_VRONLY },
    { "vr.catch",     "Return to Sender", "Catch a live grenade with force pull.", GEVR_ACH_VR, GEVR_ACH_VR_CATCH_GRENADE, GEVR_ACH_VRONLY },
    { "vr.knife",     "Sharp Arm",        "Kill a guard with a throwing knife you threw with your arm.", GEVR_ACH_VR, GEVR_ACH_VR_THROWN_KNIFE, GEVR_ACH_VRONLY },
    { "vr.melee",     "Hands On",         "Kill a guard with a blow of your hand.", GEVR_ACH_VR, GEVR_ACH_VR_MELEE, GEVR_ACH_VRONLY },
    { "vr.reload",    "Old School",       "Reload a gun by hand.", GEVR_ACH_VR, GEVR_ACH_VR_HAND_RELOAD, GEVR_ACH_VRONLY },
};

#undef M
#undef C

#define ACH_COUNT ((int) (sizeof(s_defs) / sizeof(s_defs[0])))

static long long s_unlocked[ACH_COUNT];
static int s_scanned;

/* multiplayer progress: what has been played (sets) and the counters */
enum { SET_MAP, SET_SCENARIO, SET_WEAPONS, SET_COUNT };
static const char *const s_setKey[SET_COUNT] = { "map", "scenario", "weapons" };
static unsigned char s_set[SET_COUNT][GEVR_ACH_MP_SET_MAX];
static int s_setNeed[SET_COUNT];   /* how many there are, from the latest match (0 not seen) */
static int s_matches, s_kills;
static int s_streak;               /* not kept: back-to-back is one session's */

/* the toasts: a small ring, oldest first */
#define TOAST_MAX 8
static int s_toast[TOAST_MAX];
static int s_toastHead, s_toastLen;
static int s_latest = -1;

static void (*s_saver)(void);
static long long (*s_clock)(void);
static void (*s_log)(const char *format, ...);

int gevrAchCount(void) { return ACH_COUNT; }

const GevrAchDef *gevrAchDef(int i)
{
    return i >= 0 && i < ACH_COUNT ? &s_defs[i] : NULL;
}

int gevrAchFind(int kind, int arg)
{
    int i;

    for (i = 0; i < ACH_COUNT; i++) {
        if (s_defs[i].kind == kind && s_defs[i].arg == arg) {
            return i;
        }
    }
    return -1;
}

long long gevrAchUnlockedAt(int i)
{
    return i >= 0 && i < ACH_COUNT ? s_unlocked[i] : 0;
}

int gevrAchUnlockedCount(void)
{
    int i, n = 0;

    for (i = 0; i < ACH_COUNT; i++) {
        n += s_unlocked[i] != 0;
    }
    return n;
}

static int setHave(int set)
{
    int i, n = 0, need = s_setNeed[set] > 0 ? s_setNeed[set] : GEVR_ACH_MP_SET_MAX;

    for (i = 0; i < need && i < GEVR_ACH_MP_SET_MAX; i++) {
        n += s_set[set][i] != 0;
    }
    return n;
}

void gevrAchProgress(int i, int *have, int *need)
{
    *have = 0;
    *need = 0;
    if (i < 0 || i >= ACH_COUNT || s_defs[i].kind != GEVR_ACH_MP) {
        return;
    }
    switch (s_defs[i].arg) {
        case GEVR_ACH_MP_EVERY_MAP:        *have = setHave(SET_MAP); *need = s_setNeed[SET_MAP]; break;
        case GEVR_ACH_MP_EVERY_SCENARIO:   *have = setHave(SET_SCENARIO); *need = s_setNeed[SET_SCENARIO]; break;
        case GEVR_ACH_MP_EVERY_WEAPON_SET: *have = setHave(SET_WEAPONS); *need = s_setNeed[SET_WEAPONS]; break;
        case GEVR_ACH_MP_MATCHES:          *have = s_matches; *need = GEVR_ACH_MP_MATCHES_NEEDED; break;
        case GEVR_ACH_MP_KILLS:            *have = s_kills; *need = GEVR_ACH_MP_KILLS_NEEDED; break;
        case GEVR_ACH_MP_STREAK:           *have = s_streak; *need = GEVR_ACH_MP_STREAK_NEEDED; break;
        default: break;
    }
    if (*need > 0 && *have > *need) {
        *have = *need;
    }
}

static long long now(void)
{
    long long t = s_clock ? s_clock() : (long long) time(NULL);
    return t > 0 ? t : 1;   /* 0 is "locked" */
}

static void saveIni(void)
{
    if (s_saver) {
        s_saver();
    }
}

static int s_quiet;     /* the first run's credit: one summary toast, not one each */
static int s_credited;  /* that summary's count, until shown */
static int s_seq;                 /* unlocks played this session, counted */
static int s_seqOf[ACH_COUNT];    /* each one's place in that count, 0 not this session */

static int unlock(int i)
{
    if (i < 0 || i >= ACH_COUNT || s_unlocked[i]) {
        return 0;
    }
    s_unlocked[i] = now();
    s_latest = i;
    gevrAchLogf("achievements: unlocked %s \"%s\"%s", s_defs[i].key, s_defs[i].name,
                s_quiet ? " (credited from the saves)" : "");
    if (!s_quiet) {
        s_seqOf[i] = ++s_seq;
    }
    if (s_quiet) {
        s_credited++;
    } else if (s_toastLen < TOAST_MAX) {
        s_toast[(s_toastHead + s_toastLen) % TOAST_MAX] = i;
        s_toastLen++;
    }
    return 1;
}

int gevrAchUnlock(int i)
{
    int n = unlock(i);

    if (n) {
        saveIni();
    }
    return n;
}

int gevrAchToastNext(void)
{
    int i;

    if (s_toastLen == 0) {
        return -1;
    }
    i = s_toast[s_toastHead];
    s_toastHead = (s_toastHead + 1) % TOAST_MAX;
    s_toastLen--;
    return i;
}

int gevrAchToastPeek(void) { return s_toastLen ? s_toast[s_toastHead] : -1; }
int gevrAchLatest(void) { return s_latest; }
int gevrAchSeq(void) { return s_seq; }
int gevrAchSeqOf(int i) { return i >= 0 && i < ACH_COUNT ? s_seqOf[i] : 0; }

int gevrAchToastCredited(void)
{
    int n = s_credited;

    s_credited = 0;
    return n;
}

void gevrAchSetSaver(void (*fn)(void)) { s_saver = fn; }
void gevrAchSetClock(long long (*fn)(void)) { s_clock = fn; }
void gevrAchSetLog(void (*fn)(const char *format, ...)) { s_log = fn; }

void gevrAchLogf(const char *format, ...)
{
    char line[256];
    va_list ap;

    if (!s_log) {
        return;
    }
    va_start(ap, format);
    vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    s_log("%s", line);
}
int gevrAchScanned(void) { return s_scanned; }

void gevrAchSetScanned(void)
{
    if (!s_scanned) {
        s_scanned = 1;
        saveIni();
    }
}

void gevrAchReset(void)
{
    memset(s_unlocked, 0, sizeof(s_unlocked));
    memset(s_set, 0, sizeof(s_set));
    memset(s_setNeed, 0, sizeof(s_setNeed));
    s_matches = s_kills = s_streak = 0;
    s_toastHead = s_toastLen = 0;
    s_latest = -1;
    s_scanned = 0;
    s_credited = 0;
    s_seq = 0;
    memset(s_seqOf, 0, sizeof(s_seqOf));
}

/* ---- goldeneye-vr.ini ---- */

static int keyIs(const char *line, const char *prefix, const char **rest)
{
    size_t n = strlen(prefix);

    if (strncmp(line, prefix, n) != 0) {
        return 0;
    }
    *rest = line + n;
    return 1;
}

/* "name=value": name copied (up to '='), the value parsed; 0 when malformed */
static int splitLine(const char *s, char *name, size_t size, long long *value)
{
    const char *eq = strchr(s, '=');
    size_t n;
    char *end;

    if (!eq || eq == s) {
        return 0;
    }
    n = (size_t) (eq - s);
    if (n >= size) {
        return 0;
    }
    memcpy(name, s, n);
    name[n] = '\0';
    *value = strtoll(eq + 1, &end, 10);
    return end != eq + 1 && *end == '\0';   /* the whole value a number ("12x" is not) */
}

/* a counter's value as kept: 0 .. its target (a larger one counts no further,
 * and a hand-edited 99999999999 cannot wrap an int) */
static int counterValue(long long v, int need)
{
    return v <= 0 ? 0 : v >= need ? need : (int) v;
}

int gevrAchIniRead(const char *line)
{
    const char *rest;
    char name[48];
    long long v;
    int i;

    if (strncmp(line, "AchScanned=", 11) == 0) {
        s_scanned = atoi(line + 11) != 0;
        return 1;
    }
    if (keyIs(line, "Ach.", &rest)) {
        if (splitLine(rest, name, sizeof(name), &v) && v > 0) {
            for (i = 0; i < ACH_COUNT; i++) {
                if (strcmp(s_defs[i].key, name) == 0) {
                    /* the earlier of two stamps (a device's own and the file's) */
                    if (!s_unlocked[i] || v < s_unlocked[i]) {
                        s_unlocked[i] = v;
                    }
                    break;
                }
            }
            /* an unknown key (a newer version's) is dropped: it comes back with that version's sync */
        }
        return 1;
    }
    if (keyIs(line, "AchP.", &rest)) {
        int set;

        if (!splitLine(rest, name, sizeof(name), &v)) {
            return 1;
        }
        if (strcmp(name, "matches") == 0) {
            v = counterValue(v, GEVR_ACH_MP_MATCHES_NEEDED);
            s_matches = v > s_matches ? (int) v : s_matches;
            return 1;
        }
        if (strcmp(name, "kills") == 0) {
            v = counterValue(v, GEVR_ACH_MP_KILLS_NEEDED);
            s_kills = v > s_kills ? (int) v : s_kills;
            return 1;
        }
        for (set = 0; set < SET_COUNT; set++) {
            size_t n = strlen(s_setKey[set]);

            if (strncmp(name, s_setKey[set], n) == 0 && name[n] == '.') {
                char *end;
                long idx = strtol(name + n + 1, &end, 10);

                if (end != name + n + 1 && *end == '\0' && idx >= 0 && idx < GEVR_ACH_MP_SET_MAX && v) {
                    s_set[set][idx] = 1;
                }
                return 1;
            }
            if (strncmp(name, s_setKey[set], n) == 0 && strcmp(name + n, "Count") == 0) {
                if (v > 0 && v <= GEVR_ACH_MP_SET_MAX) {
                    s_setNeed[set] = (int) v;
                }
                return 1;
            }
        }
        return 1;
    }
    return 0;
}

void gevrAchIniWrite(void (*emit)(void *ctx, const char *line), void *ctx)
{
    char line[96];
    int i, set;

    snprintf(line, sizeof(line), "AchScanned=%d", s_scanned);
    emit(ctx, line);
    for (i = 0; i < ACH_COUNT; i++) {
        if (s_unlocked[i]) {
            snprintf(line, sizeof(line), "Ach.%s=%lld", s_defs[i].key, s_unlocked[i]);
            emit(ctx, line);
        }
    }
    if (s_matches) {
        snprintf(line, sizeof(line), "AchP.matches=%d", s_matches);
        emit(ctx, line);
    }
    if (s_kills) {
        snprintf(line, sizeof(line), "AchP.kills=%d", s_kills);
        emit(ctx, line);
    }
    for (set = 0; set < SET_COUNT; set++) {
        if (s_setNeed[set]) {
            snprintf(line, sizeof(line), "AchP.%sCount=%d", s_setKey[set], s_setNeed[set]);
            emit(ctx, line);
        }
        for (i = 0; i < GEVR_ACH_MP_SET_MAX; i++) {
            if (s_set[set][i]) {
                snprintf(line, sizeof(line), "AchP.%s.%d=1", s_setKey[set], i);
                emit(ctx, line);
            }
        }
    }
}

/* ---- the campaign ---- */

static int storyDone(const GevrAchSave *save, int difficulty)
{
    int m;

    for (m = 0; m < GEVR_ACH_STORY_MISSIONS; m++) {
        if (!save->completed[m][difficulty]) {
            return 0;
        }
    }
    return 1;
}

static int anyDifficulty(const GevrAchSave *save, int mission)
{
    return save->completed[mission][0] || save->completed[mission][1] || save->completed[mission][2];
}

int gevrAchFromSave(const GevrAchSave *save)
{
    int n = 0, m, d;

    s_quiet = 1;
    for (m = 0; m < GEVR_ACH_MISSIONS; m++) {
        if (anyDifficulty(save, m)) {
            n += unlock(gevrAchFind(GEVR_ACH_MISSION, m));
        }
        if (save->cheat[m]) {
            n += unlock(gevrAchFind(GEVR_ACH_CHEAT, m));
        }
    }
    for (d = 0; d < 3; d++) {
        if (storyDone(save, d)) {
            n += unlock(gevrAchFind(GEVR_ACH_STORY, d));
        }
    }
    if (anyDifficulty(save, 19)) {
        n += unlock(gevrAchFind(GEVR_ACH_GOLDENGUN, 19));
    }
    s_quiet = 0;
    if (n) {
        saveIni();
    }
    return n;
}

void gevrAchMissionComplete(const GevrAchSave *save, int mission, int difficulty, int beatTarget)
{
    int n = 0, d;

    if (mission < 0 || mission >= GEVR_ACH_MISSIONS || difficulty < 0 || difficulty > 2) {
        return;
    }
    n += unlock(gevrAchFind(GEVR_ACH_MISSION, mission));
    if (beatTarget) {
        n += unlock(gevrAchFind(GEVR_ACH_CHEAT, mission));
    }
    if (mission == 19) {
        n += unlock(gevrAchFind(GEVR_ACH_GOLDENGUN, 19));
    }
    /* this mission may have been the story's last on this difficulty (or an easier one's) */
    for (d = 0; d <= difficulty; d++) {
        if (storyDone(save, d)) {
            n += unlock(gevrAchFind(GEVR_ACH_STORY, d));
        }
    }
    if (n) {
        saveIni();
    }
}

/* ---- multiplayer ---- */

static int markSet(int set, int idx, int count)
{
    if (count > 0 && count <= GEVR_ACH_MP_SET_MAX) {
        s_setNeed[set] = count;
    }
    if (idx >= 0 && idx < GEVR_ACH_MP_SET_MAX) {
        s_set[set][idx] = 1;
    }
    return s_setNeed[set] > 0 && setHave(set) >= s_setNeed[set];
}

void gevrAchMatchEnd(const GevrAchMatch *m)
{
    if (markSet(SET_MAP, m->map, m->mapCount)) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_EVERY_MAP));
    }
    if (markSet(SET_SCENARIO, m->scenario, m->scenarioCount)) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_EVERY_SCENARIO));
    }
    if (markSet(SET_WEAPONS, m->weaponSet, m->weaponSetCount)) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_EVERY_WEAPON_SET));
    }
    if (s_matches < GEVR_ACH_MP_MATCHES_NEEDED) {
        s_matches++;
    }
    if (s_matches >= GEVR_ACH_MP_MATCHES_NEEDED) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_MATCHES));
    }
    if (s_streak < GEVR_ACH_MP_STREAK_NEEDED) {
        s_streak++;
    }
    if (s_streak >= GEVR_ACH_MP_STREAK_NEEDED) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_STREAK));
    }
    if (m->kills > 0) {
        s_kills = counterValue((long long) s_kills + m->kills, GEVR_ACH_MP_KILLS_NEEDED);
    }
    if (s_kills >= GEVR_ACH_MP_KILLS_NEEDED) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_KILLS));
    }
    if (m->complex && m->remoteMines) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_MINES_COMPLEX));
    }
    if (m->complex && m->slappersOnly && m->licenceToKill) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_SLAPPERS_COMPLEX_LTK));
    }
    if (m->mostHarmless) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_MOST_HARMLESS));
    }
    if (m->oddjob) {
        unlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_ODDJOB));
    }
    saveIni();   /* the counters changed either way */
}

void gevrAchMatchStreakBreak(void) { s_streak = 0; }

void gevrAchMpKill(int victimUnarmed)
{
    if (victimUnarmed) {
        gevrAchUnlock(gevrAchFind(GEVR_ACH_MP, GEVR_ACH_MP_UNARMED_KILL));
    }
}

void gevrAchVrFeat(int feat)
{
    gevrAchUnlock(gevrAchFind(GEVR_ACH_VR, feat));
}
