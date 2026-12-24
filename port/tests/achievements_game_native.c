/*
 * The achievements' game side (src/game/gevr_achievements_game.c) with the
 * real rules (port/src/gevr_achievements.c) and the game around it stubbed:
 * the cases PR #424's review found, each as the game would call the hooks.
 * port/tests/test_achievements.py.
 */
#include <ultra64.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "cheat.h"
#include "file2.h"
#include "front.h"
#include "player.h"
#include "bondview.h"
#include "textrelated.h"
#include "gevr_achievements.h"
#include "gevr_romlayout.h"
#include "net_core.h"
#include "net_match.h"
#include <music.h>
#include <snd.h>
#include "file.h"

static int s_fail;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); s_fail = 1; } } while (0)

/* ---- the game, as the hooks see it ---- */

int VrGexGuns, VrSpeedrunTimer, VrGhostRace, VrLiveSplit;
s32 g_gevrStereo = 1;
GAMEMODE gamemode = GAMEMODE_MULTI;
s32 player_char[4];
u8 g_CheatPlayerTextRelated[0x4C];
s32 display_upper_text_window;
ALBank *g_musicSfxBufferPtr;
struct font *ptrFontBankGothic;
struct fontchar *ptrFontBankGothicChars;
struct player *g_CurrentPlayer;
static struct player s_player;

static int s_online, s_localSlot, s_players = 2, s_cur, s_phase = NET_PHASE_IN_PROGRESS, s_pve, s_menuCheat;
static int s_inWorld[8] = { 1, 1, 1, 1 }, s_inRound[8] = { 1, 1, 1, 1 }, s_bot[8], s_localHuman[8];
static int s_campaign = GEVR_CAMPAIGN_GE;
static LEVELID s_stage = LEVELID_COMPLEX;
static u64 s_us = 1000000;
static int s_shown;   /* top messages shown */
static save_data s_save;
static int s_saveDone[20][3];

s32 getPlayerCount(void) { return s_players; }
s32 get_cur_playernum(void) { return s_cur; }
bool netIsActive(void) { return s_online != 0; }
int netGetLocalSlot(void) { return s_localSlot; }
int gevrNetSlotIsLocalHuman(int slot) { return slot >= 0 && slot < 8 && s_localHuman[slot]; }
int gevrSlotInWorld(int slot) { return slot >= 0 && slot < 8 && s_inWorld[slot]; }
int gevrSlotInRound(int slot) { return slot >= 0 && slot < 8 && s_inRound[slot]; }
int gevrNetSlotIsBot(int slot) { return slot >= 0 && slot < 8 && s_bot[slot]; }
int gevrNetConfigPve(void) { return s_pve; }
NetPhase netGetPhase(void) { return (NetPhase) s_phase; }
s32 gevrCheatsBlockProgress(void) { return s_menuCheat; }
static int s_diorama;
s32 gevrDioramaUsed(void) { return s_diorama; }
s32 gevrMpRules(void) { return getPlayerCount() >= 2 && !s_pve; }
int gevrRomCampaign(void) { return s_campaign; }
const struct gevrRomLayout *gevrRomPackLayout(void) { return NULL; }
LEVELID bossGetStageNum(void) { return s_stage; }
MPSCENARIOS get_scenario(void) { return SCENARIO_NORMAL; }
s32 getMPWeaponSet(void) { return 3; }
int netStageCount(void) { return 0; }
const NetMatchStage *netStage(int idx) { (void) idx; return NULL; }
const NetMatchConfig *netGetActiveMatchConfig(void) { return NULL; }
save_data *fileGetSaveForFoldernum(u32 folder) { return folder == 0 ? &s_save : NULL; }
bool fileGetSaveStageCompletedForDifficulty(save_data *f, LEVEL_SOLO_SEQUENCE level, DIFFICULTY d) { (void) f; return s_saveDone[level][d]; }
bool fileGetIsCheatUnlocked(save_data *f, s32 m) { (void) f; (void) m; return 0; }
u64 sysGetMicroseconds(void) { return s_us; }
void hudmsgTopShow(char *s) { (void) s; s_shown++; display_upper_text_window++; }
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b, s16 sfx, ALSoundState *state) { (void) b; (void) sfx; (void) state; return NULL; }
s32 trigger_haptic_vibration_c(int hand, float amp, float dur) { (void) hand; (void) amp; (void) dur; return 0; }
void textMeasure(s32 *h, s32 *w, char *t, struct fontchar *f1, struct font *f2, s32 lh) { (void) f1; (void) f2; (void) lh; *h = 10; *w = 8 * (s32) strlen(t); }
Gfx *textRender(Gfx *g, s32 *x, s32 *y, char *t, struct fontchar *f1, struct font *f2, u32 c, s32 vx, s32 vy, u32 a, s32 b)
{ (void) x; (void) y; (void) t; (void) f1; (void) f2; (void) c; (void) vx; (void) vy; (void) a; (void) b; return g; }
s16 viGetX(void) { return 440; }
s16 viGetY(void) { return 330; }

/* the hooks */
void gevrAchGameMatchEnd(s32 slot, s32 kills, s32 mostHarmless);
void gevrAchGameStageReset(s32 stage);
void gevrAchGameMpKill(s32 killer, s32 victim, s32 victimUnarmed);
void gevrAchGameMissionComplete(s32 folder, s32 mission, s32 difficulty, s32 beatTarget);
void gevrAchGameSavesRead(void);
void gevrAchGameToastFrame(s32 inlevel);
void gevrAchGameKnifeThrown(s32 byArm);
void gevrAchGameGuardHit(ChrRecord *chr);
void gevrAchGameGuardKilled(ChrRecord *chr, s32 item);
extern s32 g_gevrAchMpQuit, g_gevrAchHandBlow;

static int idx(const char *key)
{
    for (int i = 0; i < gevrAchCount(); i++) {
        if (strcmp(gevrAchDef(i)->key, key) == 0) return i;
    }
    fprintf(stderr, "no achievement %s\n", key);
    s_fail = 1;
    return -1;
}
static int got(const char *key) { return gevrAchUnlockedAt(idx(key)) != 0; }
static int have(const char *key) { int h, n; gevrAchProgress(idx(key), &h, &n); return h; }

static void fresh(void)
{
    gevrAchReset();
    s_online = 0; s_localSlot = 0; s_players = 2; s_cur = 0; s_pve = 0; s_menuCheat = 0;
    s_phase = NET_PHASE_IN_PROGRESS; VrGexGuns = 0; s_campaign = GEVR_CAMPAIGN_GE;
    memset(g_CheatPlayerTextRelated, 0, sizeof(g_CheatPlayerTextRelated));
    for (int i = 0; i < 8; i++) { s_inWorld[i] = s_inRound[i] = i < 4; s_bot[i] = 0; s_localHuman[i] = 0; }
    gamemode = GAMEMODE_MULTI;
    s_stage = LEVELID_COMPLEX;
    gevrAchGameStageReset(s_stage);
}

/* one finished couch match: mpCalculateAwards calls the hook for each seat */
static void matchEnd(int seats, int kills)
{
    for (int i = 0; i < seats; i++) gevrAchGameMatchEnd(i, kills, 0);
}

static void testSplitScreen(void)
{
    fresh();
    s_players = 4;
    matchEnd(4, 5);
    CHECK(have("mp.matches") == 1);   /* one match, not four */
    CHECK(have("mp.kills") == 5);     /* the device owner's kills, not the guests' too */
    matchEnd(4, 5);
    CHECK(!got("mp.streak"));
}

static void testSpectatorsAndBots(void)
{
    /* online: this machine's player against a bot, a second human only watching */
    fresh();
    s_online = 1; s_localSlot = 0; s_localHuman[0] = 1;
    s_inRound[1] = 1; s_bot[1] = 1;     /* a bot playing */
    s_inRound[2] = 0;                    /* a human spectating */
    s_inRound[3] = 0;
    s_inWorld[2] = 1;
    gevrAchGameMatchEnd(0, 3, 0);
    CHECK(have("mp.matches") == 0);
    /* a second human playing: it counts */
    s_inRound[2] = 1;
    gevrAchGameMatchEnd(0, 3, 0);
    CHECK(have("mp.matches") == 1);
    /* another machine's player: not this device's match */
    gevrAchGameMatchEnd(2, 3, 0);
    CHECK(have("mp.matches") == 1);
}

static void testCheatsAndGex(void)
{
    /* a button cheat typed during the match spoils it, even once off */
    fresh();
    s_cur = 0;
    g_CheatPlayerTextRelated[CHEAT_INVINCIBILITY] = 1;
    gevrAchGameToastFrame(1);
    g_CheatPlayerTextRelated[CHEAT_INVINCIBILITY] = 0;
    matchEnd(2, 1);
    CHECK(have("mp.matches") == 0);
    /* a look-only one keeps it */
    fresh();
    g_CheatPlayerTextRelated[CHEAT_PAINTBALL] = 3;
    gevrAchGameToastFrame(1);
    matchEnd(2, 1);
    CHECK(have("mp.matches") == 1);
    /* online, a stale solo menu cheat is no cheat (lv.c applies none online) */
    fresh();
    s_online = 1; s_localHuman[0] = 1; s_menuCheat = 1;
    gevrAchGameToastFrame(1);
    gevrAchGameMatchEnd(0, 1, 0);
    CHECK(have("mp.matches") == 1);

    /* GE-X's guns on during a mission, off before its end: nothing */
    fresh();
    gamemode = GAMEMODE_SOLO; s_players = 1; s_stage = LEVELID_DAM;
    gevrAchGameStageReset(s_stage);
    VrGexGuns = 1;
    gevrAchGameToastFrame(1);
    VrGexGuns = 0;
    gevrAchGameStageReset(LEVELID_TITLE);   /* the debrief's title: the run is still the one judged */
    gevrAchGameMissionComplete(0, 0, 0, 0);
    CHECK(!got("m.dam"));
    /* played in the Diorama (gevr_diorama.c; owner, 2026-12-22): nothing */
    gevrAchGameStageReset(LEVELID_DAM);
    s_diorama = 1;
    gevrAchGameToastFrame(1);
    gevrAchGameMissionComplete(0, 0, 0, 1);
    CHECK(!got("m.dam"));
    s_diorama = 0;
    /* the next mission starts clean */
    gevrAchGameStageReset(LEVELID_DAM);
    gevrAchGameToastFrame(1);
    gevrAchGameMissionComplete(0, 0, 0, 0);
    CHECK(got("m.dam"));
}

static void testFirstRunWithGex(void)
{
    /* GE-X on at the first run: the saves are still credited once, so a later
     * switch-off cannot credit what GE-X played meanwhile */
    fresh();
    memset(s_saveDone, 0, sizeof(s_saveDone));
    s_saveDone[1][0] = 1;
    VrGexGuns = 1;
    gevrAchGameSavesRead();
    CHECK(gevrAchScanned());
    CHECK(got("m.facility"));
    s_saveDone[2][0] = 1;   /* played with GE-X since */
    VrGexGuns = 0;
    gevrAchGameSavesRead();
    CHECK(!got("m.runway"));
    memset(s_saveDone, 0, sizeof(s_saveDone));
}

static void testLowBlow(void)
{
    /* the kill waits for the match to finish */
    fresh();
    gevrAchGameMpKill(0, 1, 1);
    CHECK(!got("mp.unarmed"));
    matchEnd(2, 1);
    CHECK(got("mp.unarmed"));
    /* quit: nothing */
    fresh();
    gevrAchGameMpKill(0, 1, 1);
    g_gevrAchMpQuit = 1;
    matchEnd(2, 1);
    g_gevrAchMpQuit = 0;
    CHECK(!got("mp.unarmed"));
    /* a warmup's kill: forgotten at the match's start */
    fresh();
    s_online = 1; s_localHuman[0] = 1; s_phase = NET_PHASE_WARMUP;
    gevrAchGameMpKill(0, 1, 1);
    gevrAchGameToastFrame(1);
    s_phase = NET_PHASE_IN_PROGRESS;
    gevrAchGameMatchEnd(0, 1, 0);
    CHECK(!got("mp.unarmed"));
    /* a guest seat's kill is not the owner's */
    fresh();
    gevrAchGameMpKill(1, 0, 1);
    matchEnd(2, 1);
    CHECK(!got("mp.unarmed"));
}

static void testStreak(void)
{
    /* a co-op mission between two matches ends the run */
    fresh();
    matchEnd(2, 0);
    matchEnd(2, 0);
    s_online = 1; s_pve = 1;
    gevrAchGameStageReset(LEVELID_FACILITY);
    s_online = 0; s_pve = 0;
    gevrAchGameStageReset(LEVELID_COMPLEX);
    matchEnd(2, 0); matchEnd(2, 0); matchEnd(2, 0);
    CHECK(!got("mp.streak"));
    matchEnd(2, 0); matchEnd(2, 0);
    CHECK(got("mp.streak"));
}

static void testGuardFeats(void)
{
    ChrRecord a, b;

    /* online co-op on the host: a guest's knife kill is the guest's, never the host's */
    fresh();
    gamemode = GAMEMODE_SOLO;
    s_online = 1; s_localSlot = 0; s_localHuman[0] = 1;
    s_cur = 1;
    gevrAchGameKnifeThrown(1);
    gevrAchGameGuardKilled(&a, ITEM_THROWKNIFE);
    CHECK(!got("vr.knife"));
    /* the trigger's knife: not thrown with the arm */
    s_cur = 0;
    gevrAchGameKnifeThrown(0);
    gevrAchGameGuardKilled(&a, ITEM_THROWKNIFE);
    CHECK(!got("vr.knife"));
    gevrAchGameKnifeThrown(1);
    gevrAchGameGuardKilled(&a, ITEM_THROWKNIFE);
    CHECK(got("vr.knife"));
    /* a hand's blow whose guard dies after his hit animation (ACT_PREARGH) */
    g_gevrAchHandBlow = 1;
    gevrAchGameGuardHit(&b);
    g_gevrAchHandBlow = 0;
    s_us += 800000;
    gevrAchGameGuardKilled(&a, ITEM_FIST);
    CHECK(!got("vr.melee"));   /* another guard */
    gevrAchGameGuardKilled(&b, ITEM_FIST);
    CHECK(got("vr.melee"));
}

static void testToastsAndDebrief(void)
{
    fresh();
    g_CurrentPlayer = &s_player;
    gamemode = GAMEMODE_SOLO; s_stage = LEVELID_DAM;
    gevrAchGameStageReset(s_stage);
    gevrAchUnlock(idx("vr.disarm"));
    /* the top message full: the unlock waits in the queue */
    display_upper_text_window = 2;
    s_shown = 0;
    gevrAchGameToastFrame(1);
    CHECK(s_shown == 0 && gevrAchToastPeek() == idx("vr.disarm"));
    display_upper_text_window = 0;
    gevrAchGameToastFrame(1);
    CHECK(s_shown == 1 && gevrAchToastPeek() == -1);
    /* the debrief lists it though it was toasted; the next mission's does not */
    CHECK(gevrAchSeqOf(idx("vr.disarm")) > 0);
    {
        extern Gfx *gevrAchGameDebriefDraw(Gfx *gdl, s32 rowy, s32 rowh, s32 coop);
        Gfx dl[4];
        CHECK(gevrAchGameDebriefDraw(dl, 0xF4, 13, 0) == dl);
    }
    g_CurrentPlayer = NULL;
}

/* the log (gevrAchSetLog): every line, kept to search */
static char s_log[4096];
static void logLine(const char *format, ...)
{
    char line[300];
    va_list ap;
    va_start(ap, format);
    vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    strncat(s_log, line, sizeof(s_log) - strlen(s_log) - 2);
    strcat(s_log, "\n");
}
static int logged(const char *text) { return strstr(s_log, text) != NULL; }

static void soloMission(void)
{
    fresh();
    gamemode = GAMEMODE_SOLO; s_players = 1; s_stage = LEVELID_DAM;
    gevrAchGameStageReset(s_stage);
    s_log[0] = 0;
}

static void testUnlockLog(void)
{
    /* a headset's report (2026-12-15): a reload that was unlocked already showed
     * nothing; the log says what each feat did */
    gevrAchSetLog(logLine);
    soloMission();
    gevrAchGameHandReload();
    CHECK(got("vr.reload"));
    CHECK(logged("achievements: unlocked vr.reload \"Old School\""));
    s_log[0] = 0;
    gevrAchGameHandReload();
    CHECK(logged("achievements: vr.reload earned again, unlocked already"));
    CHECK(!logged("unlocked vr.reload \""));

    /* each reason a VR feat does not count, and no unlock */
    soloMission();
    VrGexGuns = 1;
    gevrAchGameHandReload();
    CHECK(!got("vr.reload") && logged("vr.reload does not count: GoldenEye X guns are on"));
    soloMission();
    VrGexGuns = 1; gevrAchGameToastFrame(1); VrGexGuns = 0;
    gevrAchGameHandReload();
    CHECK(!got("vr.reload") && logged("vr.reload does not count: a cheat or GoldenEye X guns were on earlier in this mission"));
    soloMission();
    s_campaign = GEVR_CAMPAIGN_GE + 1;
    gevrAchGameHandReload();
    CHECK(!got("vr.reload") && logged("vr.reload does not count: not GoldenEye's campaign"));
    soloMission();
    g_gevrStereo = 0;
    gevrAchGameHandReload();
    g_gevrStereo = 1;
    CHECK(!got("vr.reload") && logged("vr.reload does not count: not in VR"));
    /* another player's reload, run on this machine: not this device's, no line */
    soloMission();
    s_players = 2; s_cur = 1;
    gevrAchGameHandReload();
    CHECK(!got("vr.reload") && s_log[0] == 0);
    /* the first run's credit from the saves says so */
    fresh();
    memset(s_saveDone, 0, sizeof(s_saveDone));
    s_saveDone[1][0] = 1;
    s_log[0] = 0;
    gevrAchGameSavesRead();
    CHECK(logged("achievements: unlocked m.facility \"") && logged("(credited from the saves)"));
    memset(s_saveDone, 0, sizeof(s_saveDone));
    gevrAchSetLog(NULL);
}

int main(void)
{
    testSplitScreen();
    testSpectatorsAndBots();
    testCheatsAndGex();
    testFirstRunWithGex();
    testLowBlow();
    testStreak();
    testGuardFeats();
    testToastsAndDebrief();
    testUnlockLog();
    if (s_fail) return 1;
    printf("achievements game side: split screen, spectators, cheats, GE-X, Low Blow, streak, guard feats, toasts, unlock log OK\n");
    return 0;
}
