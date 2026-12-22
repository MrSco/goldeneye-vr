/*
 * Achievements, the game's side (docs/achievements.md): what counts, read from
 * the game and posted to the rules (port/src/gevr_achievements.c).
 *
 * What counts (owner, 2026-12-13):
 * - GoldenEye's own campaign: not Goldfinger 64, Tomorrow Never Dies, Mirror
 *   Mode or Mario Characters, and not with GoldenEye X's guns.
 * - No cheats: the campaign's own rule (file.c: a look-only cheat, big heads,
 *   paintball or line mode, keeps progress), the same in multiplayer. GE-X's
 *   guns or a cheat that blocks progress, on at any moment of a mission or
 *   match, spoil the whole of it (s_spoiled): switching either off before the
 *   end gives nothing back. A cheat typed with the buttons in a level counts
 *   as one picked in the menu.
 * - Not in the Diorama (gevr_diorama.c; owner, 2026-12-22): a mission played in
 *   it spoils the same way.
 * - The achievements are one player's: goldeneye-vr.ini is this device's, so
 *   its owner's, the first seat's (offline) or this machine's own slot
 *   (online). Split-screen guests play along without earning them.
 * - Co-op counts for that player: each headset saves the mission itself
 *   (boss.c gevrCoopMissionEndLocal), so each gets the unlocks. A guard's
 *   death is the host's, so a VR feat on a guard counts only on the machine
 *   whose player made the kill (a guest's knife never credits the host).
 * - Multiplayer: a finished deathmatch (not co-op or Horde, not quit) with two
 *   or more humans playing in it, split screen or online; bots and spectators
 *   don't count.
 * - The first run gives what the saves already show (each folder of
 *   GoldenEye's), once per device (AchScanned is a device key): the saves
 *   carry no record of GE-X or cheats, so they are taken as they are.
 */
#include <ultra64.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "cheat.h"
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
extern int VrSpeedrunTimer, VrGhostRace, VrLiveSplit;   /* the speedrun stamp's switches (gevr_speedrun.c) */
extern s32 g_gevrStereo;
extern s32 gevrCheatsBlockProgress(void);   /* front.c */
extern s32 gevrDioramaUsed(void);           /* gevr_diorama.c */
extern s32 getPlayerCount(void);
extern int gevrSlotInWorld(int slot);       /* net_core.c */
extern int gevrSlotInRound(int slot);       /* net_core.c: in the world and, online, not spectating */
extern int gevrNetConfigPve(void);          /* net_core.c: the match is co-op or Horde */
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
/* a hand's blow whose guard dies later (chraction.c ACT_PREARGH plays his hit first) */
#define ACH_BLOW_HOLD_US 3000000ull

s32 g_gevrAchMpQuit;       /* mpmenu.c: a couch match quit from the pause menu ends like a finished one */
s32 g_gevrAchHandBlow;     /* bondview2.c: a VR hand's melee blow is landing */

static s32 s_spoiled;          /* this mission or match: GE-X's guns or a blocking cheat was on */
static s32 s_pendingUnarmed;   /* this match: an unarmed player killed, given if the match finishes */
static s32 s_knifeByArm;       /* this player's last thrown knife left the arm, not the trigger */
static ChrRecord *s_blowChr;   /* the guard this player's hand last struck */
static u64 s_blowAt;

extern u64 sysGetMicroseconds(void);

/* the player the achievements are for, on this machine: the device's owner */
static s32 achOwnSlot(void)
{
    return netIsActive() ? netGetLocalSlot() : 0;
}

/* this machine's players (cheat bits): online its local slots, offline everyone on the couch */
static s32 achLocalMask(void)
{
    s32 i, mask = 0;

    for (i = 0; i < getPlayerCount() && i < 8; i++) {
        if (netIsActive() ? gevrNetSlotIsLocalHuman(i) : gevrSlotInWorld(i)) {
            mask |= 1 << i;
        }
    }
    return mask;
}

/* a cheat that blocks progress is on now: picked in the menu (solo; online
 * applies none of them, lv.c) or typed with the buttons in this level, for
 * any of this machine's players (cheat.c keeps those as per-player bits,
 * cleared when a level loads) */
static s32 achCheatOn(void)
{
    s32 i, mask = achLocalMask();

    if (!netIsActive() && gevrCheatsBlockProgress()) {
        return TRUE;
    }
    for (i = 1; i < CHEAT_INVALID && i < (s32) sizeof(g_CheatPlayerTextRelated); i++) {
        if (i == CHEAT_DK_MODE || i == CHEAT_PAINTBALL || i == CHEAT_LINEMODE) {
            continue;   /* look-only, as file.c's rule */
        }
        if (g_CheatPlayerTextRelated[i] & mask) {
            return TRUE;
        }
    }
    return FALSE;
}

/* GoldenEye's campaign, nothing spoiling this mission or match so far */
static s32 achRulesCount(void)
{
    if (gevrRomCampaign() != GEVR_CAMPAIGN_GE || gevrRomPackLayout()) {
        return FALSE;
    }
    if (VrGexGuns || achCheatOn() || gevrDioramaUsed()) {
        s_spoiled = TRUE;
    }
    return !s_spoiled;
}

/* bondview2.c gevrStereoFrame, every frame in a level: what spoils it is
 * caught the moment it is on, not only at the end */
static void achWatch(void)
{
    (void) achRulesCount();
    if (netIsActive() && netGetPhase() == NET_PHASE_WARMUP) {
        s_pendingUnarmed = FALSE;   /* the warmup's kills are no match's (net_core.c clears its scores too) */
    }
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

/* file.c end_of_mission_briefing: a completion its save took (not 007); this
 * side checks no cheat was on during it (the save's own rule skips that check
 * when the menu's cheats were not appended) */
void gevrAchGameMissionComplete(s32 folder, s32 mission, s32 difficulty, s32 beatTarget)
{
    GevrAchSave save;

    if (!achRulesCount() || difficulty < DIFFICULTY_AGENT || difficulty > DIFFICULTY_00) {
        return;
    }
    achReadSave(folder, &save);
    gevrAchMissionComplete(&save, mission, difficulty, beatTarget);
}

/* file2.c fileValidateSaves, once the saves are read: the first run's credit.
 * GE-X's switch does not put it off: a later switch-off would then credit
 * what was played with GE-X since. */
void gevrAchGameSavesRead(void)
{
    GevrAchSave save;
    s32 folder;

    if (gevrAchScanned() || (gevrRomCampaign() != GEVR_CAMPAIGN_GE || gevrRomPackLayout())) {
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

/* the humans playing this match: online the slots in the round that are not
 * bots (a spectator watching is no player), offline the seats taken */
static s32 achHumans(void)
{
    s32 i, n = 0;

    if (netIsActive()) {
        for (i = 0; i < GEVR_MAX_PLAYERS; i++) {
            n += gevrSlotInRound(i) && !gevrNetSlotIsBot(i);
        }
        return n;
    }
    for (i = 0; i < getPlayerCount(); i++) {
        n += gevrSlotInWorld(i) != 0;
    }
    return n;
}

static s32 achMpCounts(void)
{
    return achRulesCount() && gevrMpRules() && achHumans() >= 2;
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

/* mpmenu.c mpCalculateAwards, the two awards each player is shown picked:
 * once per finished match on each machine, for each player in it. Only this
 * device's own player's match is counted (one match, however many seats).
 * mostHarmless: Mostly Harmless is one of the awards shown. */
void gevrAchGameMatchEnd(s32 slot, s32 kills, s32 mostHarmless)
{
    GevrAchMatch m;
    s32 chr;

    if (g_gevrAchMpQuit) {
        gevrAchMatchStreakBreak();
        s_pendingUnarmed = FALSE;
        return;
    }
    if (slot != achOwnSlot()) {
        return;   /* a guest seat, or another machine's player */
    }
    if (!gevrSlotInRound(slot) || !achMpCounts()) {
        s_pendingUnarmed = FALSE;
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
    if (s_pendingUnarmed) {
        gevrAchMpKill(TRUE);   /* the match finished: its unarmed kill stands */
    }
    s_pendingUnarmed = FALSE;
}

static void gevrAchGameDebriefReset(void);

/* prop.c, a stage loads. A solo mission, co-op or Horde ends a run of matches
 * back to back; the title between two matches (an online lobby) does not.
 * Leaving a match online restarts the game (gevrLeaveMatch), which ends it too.
 * A level (not the title the debrief is shown on) starts a fresh mission or
 * match: nothing spoiling it yet, no kill pending. */
void gevrAchGameStageReset(s32 stage)
{
    if (stage == LEVELID_TITLE) {
        return;
    }
    if (gamemode != GAMEMODE_MULTI || (netIsActive() && gevrNetConfigPve())) {
        gevrAchMatchStreakBreak();
    }
    s_spoiled = FALSE;
    s_pendingUnarmed = FALSE;
    s_knifeByArm = FALSE;
    s_blowChr = NULL;
    gevrAchGameDebriefReset();
}

/* bondview2.c record_damage_kills: a player killed (victim is the current
 * player), on each machine; the killer's machine credits it once the match
 * finishes (gevrAchGameMatchEnd). victimUnarmed: the victim held no gun
 * (fists only), as it was while alive. */
void gevrAchGameMpKill(s32 killer, s32 victim, s32 victimUnarmed)
{
    if (killer == victim || killer != achOwnSlot() || (netIsActive() && gevrNetSlotIsBot(victim))
        || !achMpCounts()) {
        return;
    }
    if (victimUnarmed) {
        s_pendingUnarmed = TRUE;
    }
}

/* ---- VR feats: solo or co-op, in a headset ---- */

static s32 achVrCounts(void)
{
    return g_gevrStereo && achRulesCount();
}

/* the current player is this device's own (the feat's code runs as that player) */
static s32 achOwnPlayer(void)
{
    return get_cur_playernum() == achOwnSlot();
}

void gevrAchGameVrFeat(s32 feat)
{
    const s32 i = gevrAchFind(GEVR_ACH_VR, feat);
    const char *key = i >= 0 ? gevrAchDef(i)->key : "?";

    if (!achOwnPlayer()) {
        return;   /* another player's feat, run on this machine: not this device's */
    }
    if (achVrCounts()) {
        if (gevrAchUnlockedAt(i)) {
            gevrAchLogf("achievements: %s earned again, unlocked already", key);
        }
        gevrAchVrFeat(feat);
        return;
    }
    gevrAchLogf("achievements: %s does not count: %s", key,
                !g_gevrStereo ? "not in VR"
                : (gevrRomCampaign() != GEVR_CAMPAIGN_GE || gevrRomPackLayout()) ? "not GoldenEye's campaign"
                : VrGexGuns ? "GoldenEye X guns are on"
                : achCheatOn() ? "a cheat is on"
                : gevrDioramaUsed() ? "this mission was played in the Diorama"
                : "a cheat or GoldenEye X guns were on earlier in this mission");
}

/* gun.c, a knife thrown by the current player: with the arm (VR's throw), or the trigger */
void gevrAchGameKnifeThrown(s32 byArm)
{
    if (achOwnPlayer()) {
        s_knifeByArm = byArm != 0;
    }
}

/* chraction.c handles_shot_actors: a guard hit; the hand's blow is
 * remembered on him (his death may come after his hit animation) */
void gevrAchGameGuardHit(ChrRecord *chr)
{
    if (g_gevrAchHandBlow && achOwnPlayer()) {
        s_blowChr = chr;
        s_blowAt = sysGetMicroseconds();
    }
}

/* chraction.c: a guard (not a civilian) killed by the current player, by item */
void gevrAchGameGuardKilled(ChrRecord *chr, s32 item)
{
    s32 blow;

    if (!achVrCounts() || !achOwnPlayer()) {
        return;   /* online co-op: the host runs a guest's kill as that guest; it is the guest's */
    }
    if (item == ITEM_THROWKNIFE && s_knifeByArm) {
        gevrAchVrFeat(GEVR_ACH_VR_THROWN_KNIFE);
    }
    blow = g_gevrAchHandBlow || (chr != NULL && chr == s_blowChr && sysGetMicroseconds() - s_blowAt < ACH_BLOW_HOLD_US);
    if (blow) {
        gevrAchVrFeat(GEVR_ACH_VR_MELEE);
    }
    if (chr == s_blowChr) {
        s_blowChr = NULL;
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

static u64 s_toastAt;
static s32 s_stageSeq;       /* the unlock count when this mission or match started (gevrAchSeq) */
static s32 s_debriefChimed;  /* this debrief's chime played (once) */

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
 * a buzz of both controllers, one every 4.5 s. An unlock leaves the queue only
 * once the message took it (the top message holds two at most and refuses
 * more). Out of a level they wait for a later one. The first run's credit is
 * one message ("12 achievements from your saves").
 */
void gevrAchGameToastFrame(s32 inlevel)
{
    static char msg[96];
    static s32 credited;
    u64 now;
    s32 i;

    if (inlevel) {
        achWatch();
    }
    if (!inlevel || g_CurrentPlayer == NULL || g_CurrentPlayer->mpmenuon) {
        return;
    }
    now = sysGetMicroseconds();
    if (s_toastAt != 0 && now - s_toastAt < ACH_TOAST_GAP_US) {
        return;
    }
    if (display_upper_text_window >= 2) {
        return;   /* no room for a message now (hudmsgTopShow would drop it) */
    }
    credited += gevrAchToastCredited();
    if (credited > 0) {
        snprintf(msg, sizeof(msg), "%d achievement%s from your saves", credited, credited == 1 ? "" : "s");
        credited = 0;
    } else if ((i = gevrAchToastPeek()) >= 0) {
        snprintf(msg, sizeof(msg), "Achievement: %s", gevrAchDef(i)->name);
        (void) gevrAchToastNext();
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

static s32 achLineWidth(const char *line)
{
    s32 h = 0, w = 0;

    textMeasure(&h, &w, (char *) line, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    return w;
}

/*
 * front.c, the debrief's statistics page: the unlocks of the mission just
 * finished (every unlock since it started, toasted already or not), on a line
 * of their own in gold under the kills: below the speedrun stamp when it is
 * shown, else in its place. As many names as fit the page's width, then how
 * many more (gevrSpeedrunStampDraw's way). A chime the first time it draws.
 */
Gfx *gevrAchGameDebriefDraw(Gfx *gdl, s32 rowy, s32 rowh, s32 coop)
{
    s32 list[64];
    char line[200], tryline[200], more[24];
    s32 x = 0x37, y, h = 0, w = 0, len, i, n = 0, shown;
    const s32 stamp = VrSpeedrunTimer || VrGhostRace || VrLiveSplit;

    for (i = 0; i < gevrAchCount() && n < (s32) (sizeof(list) / sizeof(list[0])); i++) {
        if (gevrAchSeqOf(i) > s_stageSeq) {
            list[n++] = i;
        }
    }
    if (n == 0) {
        return gdl;
    }
    y = rowy + ((coop ? 5 : 4) + (stamp ? 1 : 0)) * rowh + 2;
    textMeasure(&h, &w, "A\n", ptrFontBankGothicChars, ptrFontBankGothic, 0);
    if (y + h > viGetY()) {
        return gdl;   /* no room under the stamp (co-op's tally row and the stamp both): the toasts showed them */
    }
    if (!s_debriefChimed) {
        s_debriefChimed = TRUE;
        achChime();
    }
    len = snprintf(line, sizeof(line), "%s:", n == 1 ? "Achievement" : "Achievements");
    for (shown = 0; shown < n; shown++) {
        snprintf(more, sizeof(more), ", +%d more", n - shown - 1);
        snprintf(tryline, sizeof(tryline), "%s%s %s%s", line, shown ? "," : "", gevrAchDef(list[shown])->name,
                 shown + 1 < n ? more : "");
        achStampFont(tryline);
        if (shown > 0 && x + achLineWidth(tryline) > viGetX() - 0x30) {
            break;
        }
        len += snprintf(line + len, sizeof(line) - len, "%s %s", shown ? "," : "", gevrAchDef(list[shown])->name);
        if (len >= (s32) sizeof(line) - 1) {
            break;
        }
    }
    if (shown < n) {
        len += snprintf(line + len, sizeof(line) - len, ", +%d more", n - shown);
    }
    if (len < (s32) sizeof(line) - 1) {
        snprintf(line + len, sizeof(line) - len, "\n");
    }
    achStampFont(line);
    return textRender(gdl, &x, &y, line, ptrFontBankGothicChars, ptrFontBankGothic, 0xE0B040FF, viGetX(), viGetY(), 0, 0);
}

static void gevrAchGameDebriefReset(void)
{
    s_stageSeq = gevrAchSeq();
    s_debriefChimed = FALSE;
}

/*
 * bondview2.c, a gun loaded by hand: gevrHandReloadFire once the game's reload
 * took the request, gevrGexMagIn with a fresh magazine from the reserve,
 * gevrGexRoundTick with rounds pushed in. Re-seating a gun's own magazine is
 * not a reload.
 */
void gevrAchGameHandReload(void)
{
    gevrAchGameVrFeat(GEVR_ACH_VR_HAND_RELOAD);
}
