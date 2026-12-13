/*
 * Achievements, the game's side (docs/achievements.md): what counts, read from
 * the game and posted to the rules (port/src/gevr_achievements.c).
 *
 * What counts (owner, 2026-12-13):
 * - GoldenEye's own campaign: not Goldfinger 64, Tomorrow Never Dies, Mirror
 *   Mode or Mario Characters, and not with GoldenEye X's guns.
 * - No cheats: the campaign's own rule (file.c: a look-only cheat, big heads,
 *   paintball or line mode, keeps progress), the same in multiplayer.
 * - Co-op counts for every player: each headset saves the mission itself
 *   (boss.c gevrCoopMissionEndLocal), so each gets the unlocks.
 * - Multiplayer: a finished deathmatch (not co-op or Horde, not quit) with two
 *   or more human players, split screen or online; bots don't count.
 * - The first run gives what the saves already show (each folder of
 *   GoldenEye's), once (AchScanned).
 */
#include <ultra64.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "file2.h"
#include "front.h"
#include "mp_weapon.h"
#include "player.h"
#include "gevr_achievements.h"
#include "gevr_romlayout.h"
#include "net_game.h"
#include "net_core.h"
#include "net_match.h"
#include "net_rules.h"

extern int VrGexGuns;                      /* vr_settings_defaults.c */
extern s32 g_gevrStereo;
extern s32 gevrCheatsBlockProgress(void);   /* front.c */
extern s32 getPlayerCount(void);
extern int gevrSlotInWorld(int slot);       /* net_core.c */
extern int gevrSlotInRound(int slot);       /* net_core.c: in the world and, online, not spectating */
extern LEVELID bossGetStageNum(void);
extern bool fileGetSaveStageCompletedForDifficulty(save_data *folder, LEVEL_SOLO_SEQUENCE levelid, DIFFICULTY difficulty);   /* file2.c */

/* the retail multiplayer maps: the online list's first 13 (net_match.c, the
 * ones with a multiplayer setup of the cartridge's); a couch match has 11 of them */
#define ACH_MP_MAPS 13
/* GoldenEye's scenarios: Normal, You Only Live Twice, The Living Daylights, The
 * Man with the Golden Gun, Licence to Kill, and the teams (2v2, 3v1, 2v1 and
 * the port's team sizes, one kind) */
#define ACH_MP_SCENARIOS 6
/* GoldenEye's 14 weapon sets (mp_weapon.c), not the port's Custom */
#define ACH_MP_WEAPON_SETS 14
#define ACH_WEAPONS_SLAPPERS 0
#define ACH_WEAPONS_REMOTE_MINES 7
#define ACH_CHR_ODDJOB 10        /* mp_chr_setup's Oddjob (front.c) */

s32 g_gevrAchMpQuit;       /* mpmenu.c: a couch match quit from the pause menu ends like a finished one */
s32 g_gevrAchHandBlow;     /* bondview2.c: a VR hand's melee blow is landing */

static s32 achRulesCount(void)
{
    return gevrRomCampaign() == GEVR_CAMPAIGN_GE && !VrGexGuns;
}

static void achReadSave(s32 folder, GevrAchSave *out)
{
    save_data *save = fileGetSaveForFoldernum(folder);
    s32 m, d;

    memset(out, 0, sizeof(*out));
    if (save == NULL) {
        return;
    }
    for (m = 0; m < GEVR_ACH_MISSIONS; m++) {
        for (d = 0; d < 3; d++) {
            out->completed[m][d] = fileGetSaveStageCompletedForDifficulty(save, (LEVEL_SOLO_SEQUENCE) m, (DIFFICULTY) d) ? 1 : 0;
        }
        out->cheat[m] = fileGetIsCheatUnlocked(save, m) ? 1 : 0;
    }
}

/* file.c end_of_mission_briefing: a completion that counts for its save (no
 * cheat that blocks progress, not 007), after the save took it */
void gevrAchGameMissionComplete(s32 folder, s32 mission, s32 difficulty, s32 beatTarget)
{
    GevrAchSave save;

    if (!achRulesCount() || difficulty < DIFFICULTY_AGENT || difficulty > DIFFICULTY_00) {
        return;
    }
    achReadSave(folder, &save);
    gevrAchMissionComplete(&save, mission, difficulty, beatTarget);
}

/* file2.c fileValidateSaves, once the saves are read: the first run's credit */
void gevrAchGameSavesRead(void)
{
    GevrAchSave save;
    s32 folder;

    if (gevrAchScanned() || !achRulesCount()) {
        return;
    }
    for (folder = FOLDER1; folder < MAX_FOLDER_COUNT; folder++) {
        if (fileGetSaveForFoldernum(folder) != NULL) {
            achReadSave(folder, &save);
            gevrAchFromSave(&save);
        }
    }
    gevrAchSetScanned();
}

/* ---- multiplayer ---- */

static s32 achLocalHuman(s32 slot)
{
    return netIsActive() ? gevrNetSlotIsLocalHuman(slot) : gevrSlotInWorld(slot);
}

static s32 achHumans(void)
{
    s32 i, n = 0;

    if (netIsActive()) {
        return netGetHumanPlayerCount();
    }
    for (i = 0; i < getPlayerCount(); i++) {
        n += gevrSlotInWorld(i) != 0;
    }
    return n;
}

static s32 achMpCounts(void)
{
    return achRulesCount() && gevrMpRules() && achHumans() >= 2 && !gevrCheatsBlockProgress();
}

static s32 achMapIndex(void)
{
    s32 stage = bossGetStageNum(), i;

    for (i = 0; i < ACH_MP_MAPS && i < netStageCount(); i++) {
        if ((netStage(i)->level_id & ~NET_STAGE_FULL) == stage) {
            return i;
        }
    }
    return -1;
}

static s32 achNetScenario(void)
{
    return netIsActive() && netGetActiveMatchConfig() ? netGetActiveMatchConfig()->scenario : -1;
}

static s32 achScenarioIndex(void)
{
    s32 net = achNetScenario();
    s32 sc = get_scenario();

    if (net == NET_SCENARIO_GUN_GAME || net == NET_SCENARIO_ODDJOB_HATS || net == NET_SCENARIO_CATCH_ODDJOB) {
        return -1;   /* the port's own: no kind of GoldenEye's */
    }
    return sc >= SCENARIO_2v2 ? 5 : sc;
}

static s32 achWeaponSet(void)
{
    s32 set = getMPWeaponSet();

    if (achNetScenario() == NET_SCENARIO_GUN_GAME || set < 0 || set >= ACH_MP_WEAPON_SETS) {
        return -1;   /* Gun Game reads as Slappers (its pads are empty); Custom is the host's own */
    }
    return set;
}

/* mpmenu.c mpCalculateAwards, the awards worked out: once per finished match
 * on each machine, for each of its players. mostHarmless: the award was earned. */
void gevrAchGameMatchEnd(s32 slot, s32 kills, s32 mostHarmless)
{
    GevrAchMatch m;
    s32 chr;

    if (g_gevrAchMpQuit) {
        gevrAchMatchStreakBreak();
        return;
    }
    if (!achLocalHuman(slot) || !gevrSlotInRound(slot) || !achMpCounts()) {
        return;   /* a spectator watched it: no match of theirs */
    }
    memset(&m, 0, sizeof(m));
    m.map = achMapIndex();
    m.mapCount = ACH_MP_MAPS;
    m.scenario = achScenarioIndex();
    m.scenarioCount = ACH_MP_SCENARIOS;
    m.weaponSet = achWeaponSet();
    m.weaponSetCount = ACH_MP_WEAPON_SETS;
    m.kills = kills;
    m.complex = bossGetStageNum() == LEVELID_COMPLEX;
    m.remoteMines = m.weaponSet == ACH_WEAPONS_REMOTE_MINES;
    m.slappersOnly = m.weaponSet == ACH_WEAPONS_SLAPPERS;
    m.licenceToKill = get_scenario() == SCENARIO_LTK && achNetScenario() < NET_SCENARIO_3V3;
    chr = player_char[slot] < 0 ? slot : player_char[slot];
    m.oddjob = chr == ACH_CHR_ODDJOB;
    m.mostHarmless = mostHarmless;
    gevrAchMatchEnd(&m);
}

static void gevrAchGameDebriefReset(void);

/* prop.c, a stage loads: a solo mission (or co-op, Horde) ends a run of matches
 * back to back; the title between two matches (an online lobby) does not.
 * Leaving a match online restarts the game (gevrLeaveMatch), which ends it too. */
void gevrAchGameStageReset(s32 stage)
{
    if (stage != LEVELID_TITLE && gamemode != GAMEMODE_MULTI) {
        gevrAchMatchStreakBreak();
    }
    /* the next debrief lists that mission's unlocks (gevrAchGameDebriefDraw) */
    gevrAchGameDebriefReset();
}

/* bondview2.c record_damage_kills: a player killed (victim is the current
 * player), on each machine; killer's machine credits it */
void gevrAchGameMpKill(s32 killer, s32 victim, s32 victimUnarmed)
{
    if (killer == victim || killer < 0 || !achLocalHuman(killer) || (netIsActive() && gevrNetSlotIsBot(victim))
        || !achMpCounts()) {
        return;
    }
    gevrAchMpKill(victimUnarmed);
}

/* ---- VR feats: solo or co-op, in a headset ---- */

static s32 achVrCounts(void)
{
    return g_gevrStereo && achRulesCount() && !gevrCheatsBlockProgress();
}

void gevrAchGameVrFeat(s32 feat)
{
    if (achVrCounts()) {
        gevrAchVrFeat(feat);
    }
}

/* chraction.c: a guard killed by this player, by item */
void gevrAchGameGuardKilled(s32 item)
{
    if (!achVrCounts()) {
        return;
    }
    if (item == ITEM_THROWKNIFE) {
        gevrAchVrFeat(GEVR_ACH_VR_THROWN_KNIFE);
    }
    if (g_gevrAchHandBlow) {
        gevrAchVrFeat(GEVR_ACH_VR_MELEE);
    }
}

/* ---- showing them ---- */

#include "bondview.h"
#include "textrelated.h"
#include "system.h"
#include <music.h>
#include <snd.h>

extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);   /* flat: a no-op */

#define ACH_TOAST_GAP_US 4500000ull   /* the top message holds one about 4 s (bondview2.c) */
#define ACH_DEBRIEF_MAX 6

static u64 s_toastAt;
static s32 s_debrief[ACH_DEBRIEF_MAX];
static s32 s_debriefCount;
static s32 s_debriefTaken;   /* this debrief took the queue (once) */

static void achChime(void)
{
    if (g_musicSfxBufferPtr != NULL) {
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CHOOSE_SFX, NULL);
    }
    trigger_haptic_vibration_c(0, 0.5f, 0.12f);
    trigger_haptic_vibration_c(1, 0.5f, 0.12f);
}

/*
 * bondview2.c gevrStereoFrame, every frame (flat too): in a level, the next
 * unlock as the game's top message ("Achievement: Over the Edge"), a chime and
 * a buzz of both controllers, one every 4.5 s. Out of a level they wait: the
 * debrief lists the mission's (gevrAchGameDebriefDraw), a later level shows
 * the rest. The first run's credit is one message ("12 achievements from your
 * saves").
 */
void gevrAchGameToastFrame(s32 inlevel)
{
    static char msg[96];
    u64 now;
    s32 credited, i;

    if (!inlevel || g_CurrentPlayer == NULL || g_CurrentPlayer->mpmenuon) {
        return;
    }
    now = sysGetMicroseconds();
    if (s_toastAt != 0 && now - s_toastAt < ACH_TOAST_GAP_US) {
        return;
    }
    credited = gevrAchToastCredited();
    if (credited > 0) {
        snprintf(msg, sizeof(msg), "%d achievement%s from your saves", credited, credited == 1 ? "" : "s");
    } else if ((i = gevrAchToastNext()) >= 0) {
        snprintf(msg, sizeof(msg), "Achievement: %s", gevrAchDef(i)->name);
    } else {
        return;
    }
    s_toastAt = now;
    hudmsgTopShow(msg);
    achChime();
}

/* Bank Gothic's letters (gevr_speedrun.c gevrStampFont): capitals, digits, a few marks */
static void achStampFont(char *s)
{
    char *out = s;

    for (; *s; s++) {
        char c = (*s >= 'a' && *s <= 'z') ? (char) (*s - 'a' + 'A') : *s;

        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == ',' || c == ':' || c == '-'
            || c == '+' || c == '\n') {
            *out++ = c;
        }
    }
    *out = '\0';
}

/*
 * front.c, the debrief's statistics page: the unlocks of the mission just
 * finished, on a line of their own in gold, below the speedrun stamp's room.
 * They are taken from the toast queue the first time the page draws (a chime
 * then), so a later level doesn't show them again. Nothing when they don't fit
 * the screen: the queue keeps them for the next level.
 */
Gfx *gevrAchGameDebriefDraw(Gfx *gdl, s32 rowy, s32 rowh, s32 coop)
{
    char line[160];
    s32 x = 0x37, y, h = 0, w = 0, len, i;

    y = rowy + (coop ? 6 : 5) * rowh + 2;
    textMeasure(&h, &w, "A\n", ptrFontBankGothicChars, ptrFontBankGothic, 0);
    if (y + h > viGetY()) {
        return gdl;
    }
    if (!s_debriefTaken) {
        s_debriefTaken = TRUE;
        while (s_debriefCount < ACH_DEBRIEF_MAX && (i = gevrAchToastNext()) >= 0) {
            s_debrief[s_debriefCount++] = i;
        }
        if (s_debriefCount > 0) {
            achChime();
        }
    }
    if (s_debriefCount == 0) {
        return gdl;
    }
    len = snprintf(line, sizeof(line), "%s:", s_debriefCount == 1 ? "Achievement" : "Achievements");
    for (i = 0; i < s_debriefCount && len < (s32) sizeof(line) - 40; i++) {
        len += snprintf(line + len, sizeof(line) - len, "%s %s", i ? "," : "", gevrAchDef(s_debrief[i])->name);
    }
    snprintf(line + len, sizeof(line) - len, "\n");
    achStampFont(line);
    return textRender(gdl, &x, &y, line, ptrFontBankGothicChars, ptrFontBankGothic, 0xE0B040FF, viGetX(), viGetY(), 0, 0);
}

static void gevrAchGameDebriefReset(void)
{
    s_debriefCount = 0;
    s_debriefTaken = FALSE;
}

/* bondview2.c gevrHandReloadFire: a gun reloaded by hand */
void gevrAchGameHandReload(void)
{
    gevrAchGameVrFeat(GEVR_ACH_VR_HAND_RELOAD);
}
