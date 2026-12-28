/*
 * The settings table (port/include/gevr_settings.h, docs/launcher-unify.md).
 *
 * Each VR setting is one row here. The in-game screen draws these rows
 * (port/vr/gevr_panel_ui.h via gevr_settings_ui.h), and the launcher will too
 * (phase 2). They were src/game/options.c's watch rows (moved to the hold-Menu
 * panel on 2026-11-04), with the same values, steps and special cases, plus
 * the launcher-only rows the panel lacked: anti-aliasing, third person's
 * camera, ragdolls and dismemberment.
 *
 * The values are goldeneye-vr.ini's (port/vr/vr_settings_defaults.c), saved
 * on each change as before.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "gevr_settings.h"
#include "gevr_romlayout.h"   /* gevrRomRetailArt: hand reload's own-model magazines */
#include "net/net_core.h"
#include "net/net_game.h"
#include "net/net_rules.h"

extern float VrUseSnapTurn;          /* 0 smooth, else the snap angle */
extern int VrMovementSpeed;
extern int VrSmoothTurnSpeed;
extern float VrComfortVignette;
extern int VrTeleport;
extern int VrWatchFaceStatus;
extern int VrAimSteady;
extern int VrTouchModel;
extern int VrAimNoLean, VrAimSight;
extern int VrMotionThrowing;
extern float VrMotionThrowStrength, VrMotionThrowPitch, VrMotionThrowGazeAssist;
extern int VrGestureGripUse, VrGestureMineGrab;
extern int VrForcePull;
extern int VrBodySlots, VrBodySlotSize;
extern int VrWatchGesturePause;
extern int VrManualReloading;
extern int VrPerWeaponRecoil;
extern int VrNoKnockback, VrNoHitstun, VrDamageFlash;
extern int VrHeadBob;   /* vr_settings.cpp: the walk's head bob in a flat game (#269) */
extern int VrThirdPerson, VrThirdPersonDist, VrThirdPersonHeight, VrThirdPersonSide;
extern int VrFlatDiorama;                               /* vr_mr.cpp */
extern float VrFlatDioramaZoom, VrFlatDioramaTilt;
extern int VrLeftHandedMode, VrSwapJoysticks, VrGunFitArmed, VrShowStats, VrGunSizeCheat, VrSpeedrunTimer, VrGhostRace;
extern int VrMinesStickToGuards, VrBodiesStay, VrFastReinforcements, VrMpDropWeapon;
extern int VrRagdolls, VrDismemberment, VrDismemberChance;
extern float VrDismemberDamage;
extern int VrGexGuns;
extern int VrBeanFillTextures, VrBloodPatch, VrOddjobHat;
extern int VrEyeMsaa;
extern float VrRenderScale;          /* Resolution: 0 = the game config's, else the next start's scale */
extern int VrTextureAniso;           /* anisotropic filtering of HD pack and Bean pictures */
extern int VrVolumetricExplosions;   /* 1 = 3D volumetric smoke/explosions, 0 = classic sprites (#249) */
extern int VrDynamicLights;          /* #386: 0 off, 1 explosions, 2 all (gevr_dlight.h) */
extern int VrFog;                    /* 1 the levels' own fog, 0 none */
extern int VrRemoteArms;             /* #423: remote VR players' arms: 0 Character IK, 1 Floating */
extern float vr_render_scale(void);  /* the eye images' scale this session */
extern int VrPlayMode, VrBodySlotShow, VrCampaign;
extern int VrAlly, VrAllyWeapon, VrAllyAggression, VrAllyHealth, VrAllyDamage, VrAllyInvincible;
/* Multiplayer's Fun and Audio: the host's preferences offline, the match's online */
extern int VrMpFunFlags, VrMpGunSize, VrMpVoiceMode;
extern float VrMasterVolume, VrMusicVolume, VrSfxVolume, VrVoiceVolume;
extern int VrMenuSounds;
extern int netVoiceIsMuted(void);
extern void netVoiceSetMuted(int muted);
extern int netVoiceMuteOthers(void);
extern void netVoiceSetMuteOthers(int muted);
extern const char *netVoiceModeName(int mode);
extern unsigned short get_mTrack2Vol(void);
extern void set_mTrack2Vol(unsigned short volume);
extern void musicTrack1ApplySeqpVol(unsigned short volume);
extern void musicTrack3ApplySeqpVol(unsigned short volume);
extern void gevrSndApplySfxVolume(unsigned short volume);
extern int gevrHatAvailable(void);
extern int gevrBeanIsAvailable(void), gevrBeanIsEnabled(void);
extern void gevrBeanSetEnabled(int on);
extern int gevrTexpackFillAvailable(void);
extern float VrScreenDistance, VrScreenFov;
extern int VrScreenPassthrough;
extern float VrScreenCurve;
extern int VrMixedReality, VrMrDioramaRoofCut, VrMrSpectatorCleanHud, VrMrDioramaAimLine;
extern int VrHouseDepth, VrHouseStairs, VrHouseWarned;   /* Your House (docs/house-mixed-reality.md) */
void gevrHouseRequestRescan(int on);                     /* gevr_house.h */
int  gevrHouseRescanPending(void);
int  gevrHouseRescanSupported(void);
extern float VrMrDioramaScale, VrMrDioramaRadius, VrMrDioramaRoofHeight;
extern int vr_mr_supported(void);
extern const char *vr_mr_blocked_reason(void);
extern void gevrNotifyModeChange(const char *label);
extern int VrScreenShape;   /* vr_settings.cpp: every flat mode's 2D screen, 4:3 or 16:9 */
extern int VrScreenFit;     /* vr_settings.cpp: a flat window's Fit window */
extern int VrTouchHaptics, VrGyroAim;   /* vr_settings.cpp: a phone's touch controls */
extern int VrTriggerFeedback;            /* vr_settings.cpp: a pad's triggers */
extern int VrAdaptiveTriggers;           /* vr_settings.cpp: a DualSense's trigger feel */
extern float VrGyroSpeed;
static const char *const s_gyroNames[] = { "Off", "While aiming", "Always" };
static const char *const s_volExpNames[] = { "Classic", "Volumetric" };
static const char *const s_dynLightNames[] = { "Off", "Explosions", "On" };
static const char *const s_remoteArmsNames[] = { "Character IK", "Floating" };
extern void vr_screen_resize(float dist, float fov);
extern int VrRefreshRate;
extern int VrSpaceWarp;
extern int vr_spacewarp_supported(void), vr_spacewarp_setting_on(void);
extern int vr_get_supported_refresh_rates(int *rates, int capacity);
extern void vr_apply_refresh_rate(void);
extern int vr_screen_curve_supported(void);
extern int vr_passthrough_supported(void);
extern int vr_eye_msaa_supported(void);
extern float vr_render_scale_max(void);   /* vr_openxr.cpp: the most Resolution this headset offers */
extern int vr_headset_class(void);        /* vr_openxr.cpp: GEVR_HMD_*, by the runtime's name */
extern float g_gevrDisplayHz;             /* vr_settings_defaults.c: the display's rate as it runs, 0 unknown */
extern void vrSettingsSave(void);

/* port/vr/vr_settings.h's ranges (that header is C++-side) */
#define SMOOTHTURN_MIN 45
#define SMOOTHTURN_MAX 240
#define SMOOTHTURN_STEP 15
#define SCREEN_FOV_MIN 25.0f
#define SCREEN_FOV_MAX 180.0f   /* a flat screen stops at 110 (vr_screen.h VR_SCREEN_FOV_FLAT_MAX) */
#define SCREEN_DIST_MIN 1.0f
#define SCREEN_DIST_MAX 8.0f
#define THIRDPERSON_DIST_MIN 60
#define THIRDPERSON_DIST_MAX 300
#define THIRDPERSON_HEIGHT_MIN -40
#define THIRDPERSON_HEIGHT_MAX 80
#define THIRDPERSON_SIDE_MIN -80
#define THIRDPERSON_SIDE_MAX 80

typedef struct Row {
    const char *label;
    const char *tooltip;
    int kind;
    int section;
    unsigned where;
    int lsection;                   /* the launcher's place + 1; 0: the section's (s_launcherOf) */
    /* the value: an int or a float */
    int *ivar;
    float *fvar;
    /* a choice: its values (ints, or floats when fvar) and their names */
    const int *ivalues;
    const float *fvalues;
    const char *const *names;
    int count;
    /* a range: lo + index * step, shown with fmt (value * scale), zero as zero */
    float lo, hi, step, scale;
    const char *fmt;
    const char *zero;
    float def;                      /* the default value, NAN for none */
    /* a toggle's two names, when not Off/On */
    const char *off, *on;
    const char *(*blocked)(void);   /* why it can't change now */
    const char *(*warning)(void);   /* what the value set now can cost (performance), or NULL */
    int (*forced)(void);            /* a toggle shown on (and on in play) while this says 1 */
    int (*shown)(void);             /* hidden while this says 0 */
    void (*fset)(float v);          /* sets it instead of the variable */
    void (*after)(void);            /* applies it after setting */
    /* a row the generic kinds don't cover: all four, or none */
    int (*cpositions)(void);
    int (*cget)(void);
    void (*cset)(int index);
    void (*ctext)(int index, char *buf, int size);
    int cdefault;                   /* its default position, -1 none */
    int headset;                    /* a headset's own: hidden in the flat PC game (docs/pc-platforms.md) */
    int flat;                       /* a flat game's own (touch, gyro): hidden on the headset */
    int pad;                        /* a flat game's pad: hidden on the headset, shown on every flat game */
    int flatgame;                   /* a flat game's own (its window): hidden on the headset, shown on every flat game */
    int pcflat;                     /* PC flat window only (e.g. Fullscreen) */
} Row;

/* ---- the special cases (as options.c had them) ---- */

static const char *blockedCurved(void) { return vr_screen_curve_supported() ? NULL : "Not on this headset"; }
static const char *blockedPassthrough(void) { return vr_passthrough_supported() ? NULL : "Not on this headset"; }
/* Unified Play mode: 0 Flat screen, 1 Stereo VR, 2 Diorama (the mixed reality Window was
 * scrapped 2026-12-01). The Diorama solo, in online co-op and Horde (owner, 2026-12-21) and for a
 * permanent spectator; never where players fight each other (its X-ray of the walls is an
 * edge there), nor a split screen (one table cannot stand for several views). input.c's
 * view cycle keeps the same rule. */
static const char *const s_playModeNames[] = { "Flat screen", "Stereo VR", "Diorama" };
extern int gevrLocalViewCount(void);
static int mrAllowedNow(void) {
    if (netLocalIsPermanentSpectator()) return 1;
    return gevrLocalViewCount() <= 1 && (!netIsActive() || gevrNetConfigPve());
}
static int playModePositions(void) { return mrAllowedNow() ? 3 : 2; }
/* the Diorama on a flat screen (docs/mixed-reality.md): solo, online co-op and Horde, as a headset's */
static int flatDioramaOn(void) { return VrFlatDiorama != 0 && (gevrSettingsContext() & GEVR_CTX_FLAT) != 0; }
static const char *blockedFlatDiorama(void) {
    return gevrLocalViewCount() > 1 ? "Not in split screen" : netIsActive() && !gevrNetConfigPve() ? "Solo, co-op and Horde" : NULL;
}
const char *gevrFlatDioramaBlocked(void) { return blockedFlatDiorama(); }   /* input.c inputViewNext */
static int shownFlatDiorama(void) { return flatDioramaOn(); }
static int playModeGet(void) {
    if (!VrPlayMode) return 0;
    if (!mrAllowedNow()) return 1;
    if (VrMixedReality == 2) return 2;
    return 1;
}
static void playModeSet(int i) {
    const int prev = playModeGet();
    if (!mrAllowedNow() && i > 1) i = 1;
    if (i <= 0) {
        VrPlayMode = 0;
        VrMixedReality = 0;
    } else if (i == 2) {
        VrPlayMode = 1;
        VrMixedReality = 2;
    } else {
        VrPlayMode = 1;
        VrMixedReality = 0;
    }
    if (playModeGet() != prev) {
        static const char *const toast[3] = { "View: Flat screen", "View: Stereo VR", "View: Diorama" };
        int cur = playModeGet();
        if (cur >= 0 && cur < 3) gevrNotifyModeChange(toast[cur]);
    }
}
static void playModeText(int i, char *b, int n) {
    if (i < 0 || i >= 3) i = 1;
    snprintf(b, n, "%s", s_playModeNames[i]);
}
/* GoldenEye X's guns, Bean's, or GoldenEye's own (gevr_n64mag.h): not a ROM hack's own guns */
static const char *blockedReload(void) { return VrGexGuns || gevrBeanIsEnabled() || gevrRomRetailArt() ? NULL : "Not with this ROM's guns"; }
/* GoldenEye X's guns are never on in a hack campaign (owner, 2026-11-21: "Golden Eye X guns shouldn't work
 * for Goldfinger or Tomorrow Never Dies or Mario characters"): the ROM's load turns them off for the run
 * (gevr_romload.c) and gevr_gex.c will not open its ROM; this row could still be switched back on. */
static const char *blockedGex(void) { return gevrRomIsVariant() ? "Not with this ROM" : NULL; }
static const char *blockedHat(void) { return gevrHatAvailable() ? NULL : "Get it in Mods"; }
static const char *blockedBeanFill(void) { return gevrTexpackFillAvailable() ? NULL : "Needs an HD pack"; }
/* hand reload takes B, so grip use stays on with it, with any model set hand reload works with
 * (bondview2.c gevrHandReloadGripUse): shown on, not the stored value (headset, test.21; owner,
 * 2026-11-23: "we need to require grip use if you're using hand reload") */
static int forcedGripUse(void) { return VrManualReloading && blockedReload() == NULL; }
static const char *blockedGripUse(void) { return forcedGripUse() ? "On for hand reload" : NULL; }
static const char *blockedMsaa(void) { return vr_eye_msaa_supported() ? NULL : "Not on this headset"; }
static const char *blockedDismember(void) { return VrRagdolls ? NULL : "Needs ragdolls"; }
static const char *blockedBean(void) { return gevrBeanIsAvailable() ? NULL : "Needs Bean's files"; }
static int rateExpected(void);
static const char *blockedSpaceWarp(void) {
    return !vr_spacewarp_supported() ? "Not on this headset" : rateExpected() > 125 ? "Up to 120 Hz" : NULL;
}
static const char *blockedSlots(void) { return VrBodySlots ? NULL : "Needs body slots"; }
static const char *blockedThrow(void) { return VrMotionThrowing ? NULL : "Needs motion throw"; }
static const char *blockedTurnSpeed(void) { return VrUseSnapTurn > 0.0f ? "Smooth turning only" : NULL; }
static const char *blockedThirdPerson(void) {
    return VrPlayMode ? "Flat screen only" : flatDioramaOn() ? "The Diorama is on" : NULL;
}
/* the speedrun timer (src/game/gevr_speedrun.c): a mission's clock, solo or co-op */
static const char *blockedSpeedrun(void) { return netIsActive() && !gevrNetConfigCoop() ? "Solo and co-op only" : NULL; }
/* the ghost race (src/game/gevr_ghost.c): solo missions */
static const char *blockedGhost(void) { return netIsActive() ? "Solo only" : NULL; }
/* The AI ally (#194, src/game/gevr_ally.c): GoldenEye solo, co-op and Horde, the host's */
static const char *blockedAlly(void)
{
    if (VrCampaign != 0) return "GoldenEye only";
    if (netIsActive() && !gevrNetConfigPve()) return "Co-op and Horde only";
    if (netIsActive() && !netIsHost()) return "Host's choice";
    return NULL;
}
static const char *blockedAllyPart(void)
{
    const char *why = blockedAlly();
    return why ? why : VrAlly ? NULL : "Needs the ally on";
}
static const char *blockedAllyHealth(void)
{
    const char *why = blockedAllyPart();
    return why ? why : VrAllyInvincible ? "Invincible" : NULL;
}

static int shownThirdPerson(void) { return VrThirdPerson != 0 && !VrPlayMode && !flatDioramaOn(); }
static int shownMrDiorama(void) { return mrAllowedNow() && VrPlayMode != 0 && VrMixedReality == 2; }
/* Your House: the safety warning shown again (the next time YOUR HOUSE is turned on), and a
 * re-scan (Quest's Space Setup, over the game; the rooms are read again after it) */
static const char *const s_houseWarnNames[] = { "Accepted", "Show again" };
static int houseWarnPositions(void) { return 2; }
static int houseWarnGet(void) { return !VrHouseWarned; }
static void houseWarnSet(int i) { VrHouseWarned = !i; }
static void houseWarnText(int i, char *b, int n) { snprintf(b, n, "%s", s_houseWarnNames[i ? 1 : 0]); }
static const char *const s_houseScanNames[] = { "Keep it", "Scan now" };
static int houseScanPositions(void) { return 2; }
/* Scan now reads back until the headset takes it (the next frame) */
static int houseScanGet(void) { return gevrHouseRescanPending(); }
static void houseScanSet(int i) { gevrHouseRequestRescan(i); }
static void houseScanText(int i, char *b, int n) { snprintf(b, n, "%s", s_houseScanNames[i ? 1 : 0]); }
static const char *blockedHouseScan(void) { return gevrHouseRescanSupported() ? NULL : "Not on this headset"; }
static int shownMrDioramaDollhouse(void) { return shownMrDiorama() && VrMrDioramaRoofCut == 1; }
static int shownMrSpectator(void) { return netIsActive() ? netLocalIsPermanentSpectator() : shownMrDiorama(); }
static const int s_mrRoofCutVals[] = { 0, 1, 2 };
static const char *const s_mrRoofCutNames[] = { "Off", "Dollhouse", "View" };
static int shownDismember(void) { return VrRagdolls && VrDismemberment; }

static void setScreenFov(float v) { vr_screen_resize(VrScreenDistance, v); }
static void setScreenDist(float v) { vr_screen_resize(v, VrScreenFov); }

/* Turning: smooth, or a snap angle (a float) */
static const float s_snaps[] = { 0.0f, 30.0f, 45.0f, 90.0f };
static int turnPositions(void) { return 4; }
static int turnGet(void)
{
    int i;
    for (i = 0; i < 3 && s_snaps[i] < VrUseSnapTurn; i++) {}
    return i;
}
static void turnSet(int i) { VrUseSnapTurn = s_snaps[i]; }
static void turnText(int i, char *b, int n)
{
    if (i == 0) snprintf(b, n, "Smooth");
    else snprintf(b, n, "Snap %d", (int)s_snaps[i]);
}

/* Movement speed: 50% to 200% in 25s; online, the host's rule */
static int moveCurrentPercent(void)
{
    return netMovementSpeedPercent(netIsActive() ? netActiveMovementSpeed() : VrMovementSpeed);
}
static int movePositions(void) { return 7; }
static int moveGet(void)
{
    int i = (moveCurrentPercent() - 50) / 25;
    return i < 0 ? 0 : i > 6 ? 6 : i;
}
static void moveSet(int i)
{
    int mode = netMovementSpeedMode(50 + i * 25);
    if (netIsActive()) gevrNetConfigSet(CFG_MOVEMENT_SPEED, mode);   /* the host's only: the setter refuses others */
    else VrMovementSpeed = mode;
}
static void moveText(int i, char *b, int n)
{
    int pct = 50 + i * 25;
    if (netIsActive()) snprintf(b, n, "Host: %d%%", pct);
    else if (pct == 100) snprintf(b, n, "100%% (default)");
    else snprintf(b, n, "%d%%", pct);
}
static const char *blockedMove(void) { return netIsActive() && !netIsHost() ? "Host's choice" : NULL; }

/* Pad vibration (input.c's rumble scale, the ini's Vibration): 0 to 100% */
extern float inputRumbleGetStrength(int cidx);
extern void inputRumbleSetStrength(int cidx, float val);
static int padVibPositions(void) { return 11; }
static int padVibGet(void)
{
    int i = (int)floorf(inputRumbleGetStrength(0) * 10.0f + 0.5f);
    return i < 0 ? 0 : i > 10 ? 10 : i;
}
extern void inputRumbleTest(int cidx);
extern void inputRumbleSetStrengthAll(float val);
/* each change buzzes the pad at the new strength, as the VR Haptics page does;
 * every pad alike (a split screen's) */
static void padVibSet(int i) { inputRumbleSetStrengthAll((float)i / 10.0f); inputRumbleTest(0); }
static void padVibText(int i, char *b, int n)
{
    if (i == 0) snprintf(b, n, "Off");
    else if (i == 3) snprintf(b, n, "30%% (default)");   /* #269: 50% was too strong */
    else snprintf(b, n, "%d%%", i * 10);
}

/* PC flat fullscreen toggle (Video.DefaultFullscreen in goldeneye.ini, synced with Alt+Enter) */
#ifdef GEVR_PC_FLAT
extern s32 videoGetFullscreen(void);
extern void videoSetFullscreen(s32 fs);
extern s32 configSave(const char *fname);
#endif
static int s_fsFallback = 0;
static int fullscreenPositions(void) { return 2; }
static int fullscreenGet(void)
{
#ifdef GEVR_PC_FLAT
    return videoGetFullscreen() != 0;
#else
    return s_fsFallback != 0;
#endif
}
static void fullscreenSet(int i)
{
#ifdef GEVR_PC_FLAT
    videoSetFullscreen(i != 0);
    configSave("$S/goldeneye.ini");
#else
    s_fsFallback = i != 0;
#endif
}
static void fullscreenText(int i, char *b, int n) { snprintf(b, n, "%s", i ? "On" : "Off"); }

/* A flat game's frame rate (#269, #274, flat_window.cpp):
 * 0 Auto (display refresh rate, stepping down if unstable), standard FPS caps, or -1 Uncapped. */
extern int VrFrameRate;
#ifdef GEVR_FLAT
extern int flatScreenHz(void);
#else
static int flatScreenHz(void) { return 60; }
#endif
static void frameRateInsert(int *vals, int *n, int cap, int v)
{
    int i, j;
    if (v < 25 || *n >= cap) return;
    for (i = 1; i < *n; i++) {
        if (vals[i] == v) return;
        if (vals[i] > v) break;
    }
    for (j = *n; j > i; j--) vals[j] = vals[j - 1];
    vals[i] = v;
    (*n)++;
}
static int frameRateChoices(int *vals, int cap)
{
    static const int kStd[] = { 30, 60, 90, 120, 144, 165, 180, 240 };
    const int hz = flatScreenHz();
    int n = 0, i;
    vals[n++] = 0;   /* Auto (default) */
#if defined(GEVR_MOBILE) || defined(GEVR_IOS)
    for (i = 0; i < (int)(sizeof(kStd) / sizeof(kStd[0])); i++) {
        if (kStd[i] <= hz) frameRateInsert(vals, &n, cap, kStd[i]);
    }
    if (hz >= 48 && hz < 55) frameRateInsert(vals, &n, cap, hz / 2);
    frameRateInsert(vals, &n, cap, hz);
    if (VrFrameRate >= 25 && VrFrameRate <= hz) frameRateInsert(vals, &n, cap, VrFrameRate);
#else
    for (i = 0; i < (int)(sizeof(kStd) / sizeof(kStd[0])); i++) {
        frameRateInsert(vals, &n, cap - 1, kStd[i]);
    }
    if (hz >= 48 && hz < 55) frameRateInsert(vals, &n, cap - 1, hz / 2);
    frameRateInsert(vals, &n, cap - 1, hz);
    if (VrFrameRate >= 25 && VrFrameRate <= 1000) frameRateInsert(vals, &n, cap - 1, VrFrameRate);
    if (n < cap) vals[n++] = -1;   /* Uncapped */
#endif
    return n;
}
static int frameRatePositions(void)
{
    int vals[16];
    return frameRateChoices(vals, 16);
}
static int frameRateGet(void)
{
    int vals[16], n = frameRateChoices(vals, 16), i;
    for (i = 0; i < n; i++) {
        if (vals[i] == VrFrameRate) return i;
    }
    return 0;
}
static void frameRateSet(int i)
{
    int vals[16], n = frameRateChoices(vals, 16);
    VrFrameRate = (i >= 0 && i < n) ? vals[i] : 0;
}
static void frameRateText(int i, char *b, int n)
{
    int vals[16], count = frameRateChoices(vals, 16);
    const int v = (i >= 0 && i < count) ? vals[i] : 0;
    if (v == 0) snprintf(b, n, "Auto (default)");
    else if (v == -1) snprintf(b, n, "Uncapped");
    else snprintf(b, n, "%d fps", v);
}

/* A pad's look (#269, input.c inputPadLookSet): every pad's right stick */
extern float inputPadLookSpeed(void), inputPadLookDeadzone(void);
extern int inputPadLookInverted(void);
extern void inputPadLookSet(float speed, float deadzone, int inverted);
/* speed: 0.5x to 2x in tenths, 1x at 5 */
static int lookSpeedPositions(void) { return 16; }
static int lookSpeedGet(void)
{
    int i = (int)floorf((inputPadLookSpeed() - 0.5f) * 10.0f + 0.5f);
    return i < 0 ? 0 : i > 15 ? 15 : i;
}
static void lookSpeedSet(int i) { inputPadLookSet(0.5f + i * 0.1f, inputPadLookDeadzone(), inputPadLookInverted()); }
static void lookSpeedText(int i, char *b, int n) { snprintf(b, n, i == 5 ? "%.1fx (default)" : "%.1fx", 0.5f + i * 0.1f); }
/* deadzone: 0 to 30% in 2.5% steps, 12.5% at 5 (the stick's X; Y half again) */
static int lookDeadPositions(void) { return 13; }
static int lookDeadGet(void)
{
    int i = (int)floorf(inputPadLookDeadzone() * 40.0f + 0.5f);
    return i < 0 ? 0 : i > 12 ? 12 : i;
}
static void lookDeadSet(int i) { inputPadLookSet(inputPadLookSpeed(), i / 40.0f, inputPadLookInverted()); }
static void lookDeadText(int i, char *b, int n)
{
    if (i == 0) snprintf(b, n, "None");
    else snprintf(b, n, i == 5 ? "%.1f%% (default)" : "%.1f%%", i * 2.5f);
}
static int lookInvertPositions(void) { return 2; }
static int lookInvertGet(void) { return inputPadLookInverted() != 0; }
static void lookInvertSet(int i) { inputPadLookSet(inputPadLookSpeed(), inputPadLookDeadzone(), i != 0); }
static void lookInvertText(int i, char *b, int n) { snprintf(b, n, "%s", i ? "On" : "Off"); }

/* Fast reinforcements: a solo preference; in co-op the host's rule */
static int fastGet(void)
{
    if (netIsActive()) return gevrNetConfigCoop() && gevrCoopFastReinforcements() ? 1 : 0;
    return VrFastReinforcements != 0;
}
static void fastSet(int i)
{
    /* The net setter accepts only the co-op host. A joiner's saved
     * solo preference cannot change this mission's reinforcement rule. */
    if (netIsActive()) gevrNetConfigSet(CFG_FAST_REINFORCEMENTS, i);
    else VrFastReinforcements = i;
}
static int fastPositions(void) { return 2; }
static void fastText(int i, char *b, int n)
{
    if (netIsActive()) snprintf(b, n, "%s", !gevrNetConfigCoop() ? "N/A" : i ? "Host: on" : "Host: off");
    else snprintf(b, n, "%s", i ? "On" : "Off");
}
static const char *blockedFast(void)
{
    if (!netIsActive()) return NULL;
    if (!gevrNetConfigCoop()) return "Co-op only";
    return netIsHost() ? NULL : "Host's choice";
}

/* Drop weapon: host rule for Co-op and Horde (default on, #409) */
static int dropWeaponGet(void)
{
    if (netIsActive()) return gevrNetConfigPve() && gevrNetConfigGet(CFG_DROP_WEAPON) ? 1 : 0;
    return VrMpDropWeapon != 0;
}
static void dropWeaponSet(int i)
{
    if (netIsActive()) gevrNetConfigSet(CFG_DROP_WEAPON, i);
    else VrMpDropWeapon = i != 0;
}
static int dropWeaponPositions(void) { return 2; }
static void dropWeaponText(int i, char *b, int n)
{
    if (netIsActive()) snprintf(b, n, "%s", i ? "Host: on" : "Host: off");
    else snprintf(b, n, "%s", i ? "On" : "Off");
}
static const char *blockedDropWeapon(void)
{
    return !netIsActive() || netIsHost() ? NULL : "Host's choice";
}
/* online, only where the rule plays: Co-op and Horde (a deathmatch's Game rules page keeps its fit) */
static int shownDropWeapon(void) { return !netIsActive() || gevrNetConfigPve(); }

/*
 * Each headset's graphics defaults: what Refresh, Resolution and Anisotropic filtering
 * take at Auto (0, the default). Measured on the owner's Quest 3 (2026-11-23, Dam,
 * plugged in, tools/perf/quest_profile.py): at 90 Hz Bean at 1.25x with 16x held, the
 * GPU 69% busy and 6 frames dropped in 2.5 minutes, where 120 Hz left no room above 1x
 * (the HD pack at 1.25x dropped 89, Bean 151) and 16x anisotropy cost 1-5 points of the
 * GPU. Quest 2 and Pro (XR2 Gen 1) have about 40% of Quest 3's GPU and were not measured:
 * scaled from Quest 3's, Bean at 90 Hz would take all of theirs and at 72 Hz 70-90%, so
 * 72 Hz (Quest 2's own), 1x and 4x. Other headsets keep the runtime's rate, the game
 * config's scale and 2x; a desktop GPU takes 16x. Owner, 2026-11-23: "i'd like the
 * defaults for quest 2 to be similar".
 */
static int deviceClass(void)
{
#if defined(GEVR_PCVR) || defined(GEVR_PC_FLAT)
    return GEVR_HMD_PC;
#else
    return vr_headset_class();
#endif
}
int gevrAutoRefreshHz(void)
{
    switch (deviceClass()) {
        case GEVR_HMD_QUEST3: return 90;
        case GEVR_HMD_QUEST2: return 72;
        default: return 0;
    }
}
static int refreshRates(int *rates);
/* The rate asked of the headset: the one chosen, and no more than 120 Hz on a standalone headset
 * while Bean is on. On Quest 3 at 144 Hz (2026-12-28, Dam, 2x, 1x) Bean missed 340 of 8,000
 * frames, down to 105 fps, where the N64 art missed 95 and the HD pack 67; Bean at 120 Hz
 * missed 4. SpaceWarp cannot carry it there (vr_openxr.cpp vr_spacewarp_setting_on). Read
 * once a second, so turning Bean on or off in game takes the rate with it. */
#define REFRESH_BEAN_MAX 120
int gevrWantedRefreshHz(void)
{
    int rates[16], n;
    if (VrRefreshRate <= REFRESH_BEAN_MAX || deviceClass() == GEVR_HMD_PC || !gevrBeanIsEnabled()) return VrRefreshRate;
    for (n = refreshRates(rates); n > 0 && rates[n - 1] > REFRESH_BEAN_MAX; n--) {}
    return n > 0 ? rates[n - 1] : REFRESH_BEAN_MAX;
}
/* the rate the game runs at: the one chosen, else Auto's, else the display's */
static int rateExpected(void)
{
    const int hz = VrRefreshRate > 0 ? gevrWantedRefreshHz() : gevrAutoRefreshHz();
    return hz > 0 ? hz : (int)(g_gevrDisplayHz + 0.5f);
}
float gevrAutoRenderScale(void)
{
    int hz;
    if (deviceClass() != GEVR_HMD_QUEST3) return 0.0f;
    hz = rateExpected();
    return (hz > 0 && hz <= 90) || vr_spacewarp_setting_on() ? 1.25f : 1.0f;
}
int gevrAutoAniso(void)
{
    switch (deviceClass()) {
        case GEVR_HMD_PC:
        case GEVR_HMD_QUEST3: return 16;
        case GEVR_HMD_QUEST2: return 4;
        default: return 2;
    }
}

/* The display rate: Auto, then the rates this headset offers. A standalone headset's stop at
 * 144 Hz: a Quest 3 lists 180, 200 and 207 too, 5 ms a frame, which the game cannot draw. */
#define REFRESH_STANDALONE_MAX 144
static int refreshRates(int *rates)
{
    int n = vr_get_supported_refresh_rates(rates, 16);
    n = n < 0 ? 0 : n > 16 ? 16 : n;
    if (deviceClass() != GEVR_HMD_PC)
        while (n > 0 && rates[n - 1] > REFRESH_STANDALONE_MAX) n--;
    return n;
}
static int refreshPositions(void)
{
    int rates[16];
    return refreshRates(rates) + 1;
}
static int refreshGet(void)
{
    int rates[16], n = refreshRates(rates), i;
    for (i = 0; i < n && rates[i] != VrRefreshRate; i++) {}
    return VrRefreshRate <= 0 || i >= n ? 0 : i + 1;
}
static void refreshSet(int i)
{
    int rates[16], n = refreshRates(rates);
    VrRefreshRate = i <= 0 || i > n ? 0 : rates[i - 1];
    vr_apply_refresh_rate();
}
static void refreshText(int i, char *b, int n)
{
    int rates[16], count = refreshRates(rates);
    if (i <= 0 || i > count) {
        const int hz = gevrAutoRefreshHz();
        if (hz > 0) snprintf(b, n, "Auto (%d Hz)", hz);
        else snprintf(b, n, "Auto");
    }
    else if (rates[i - 1] == VrRefreshRate && gevrWantedRefreshHz() != VrRefreshRate)
        snprintf(b, n, "%d Hz (now %d)", VrRefreshRate, gevrWantedRefreshHz());
    else snprintf(b, n, "%d Hz", rates[i - 1]);
}
/* Bean's frames take longer than 120 Hz's 8.3 ms when turning in open levels (Dam on Quest 3:
 * 197 missed frames in three minutes of turning at 120 Hz, 17 at 90), and 144 Hz's 6.9 ms in
 * many. Never on PC VR, whose GPU is a desktop's. */
const char *gevrRefreshWarning(void)
{
    if (deviceClass() == GEVR_HMD_PC || !gevrBeanIsEnabled()) return NULL;
    if (gevrWantedRefreshHz() != VrRefreshRate)
        return "Above 120 Hz is for the N64 art and the HD pack: Bean drops frames there, so the headset "
               "runs at 120 Hz while Bean is on";
    if (rateExpected() > 90 && !vr_spacewarp_setting_on())
        return "Bean can stutter at 120 Hz while turning in open levels: 90 Hz, or SpaceWarp, holds nearly "
               "every frame";
    return NULL;
}

/* SpaceWarp: on or off as chosen; -1 (default) on with Bean at 120 Hz */
static int swPositions(void) { return 2; }
static int swGet(void) { return vr_spacewarp_setting_on() != 0; }
static void swSet(int i) { VrSpaceWarp = i ? 1 : 0; }
static void swText(int i, char *b, int n)
{
    snprintf(b, n, "%s%s", i ? "On" : "Off", VrSpaceWarp < 0 ? " (auto)" : "");
}

/* HD textures: the texture pack, or Bean's pictures, off and on for this session to
 * compare (gfx_pc.cpp gevrTexpackToggle); the launcher's Mods page picks the pack. It was a
 * button in the in-game footer (owner, 2026-11-23: under Mods/Fun "is probably where that
 * should live"). Shown while a pack or Bean is in use. */
extern int gevrTexpackState(void);    /* gfx_pc.cpp: 1 on, 0 off, -1 no pack in use */
extern int gevrTexpackToggle(void);   /* gfx_pc.cpp: 1 on now, 0 off now, -1 no pack */
extern int gevrTexpackToggleMsg;      /* input.c: bondview2.c says it in play, 2 off, 3 on */
static int texpackShown(void) { return gevrTexpackState() >= 0; }
static int texpackPositions(void) { return 2; }
static int texpackGet(void) { return gevrTexpackState() == 1; }
static void texpackSet(int i)
{
    const int now = gevrTexpackState();
    if (now < 0 || (i != 0) == (now == 1)) return;
    gevrTexpackToggleMsg = gevrTexpackToggle() + 2;
}
static void texpackText(int i, char *b, int n) { snprintf(b, n, "%s", i ? "On" : "Off"); }

/* Project Bean */
static int beanPositions(void) { return 2; }
static int beanGet(void) { return gevrBeanIsEnabled() != 0; }
static void beanSet(int i) {
    if (!gevrBeanIsAvailable()) return;
    const int prev = gevrBeanIsEnabled() != 0;
    gevrBeanSetEnabled(i);
    if ((gevrBeanIsEnabled() != 0) != prev) {
        gevrNotifyModeChange(gevrBeanIsEnabled() ? "Bean models on" : "Bean models off");
    }
}
static void beanText(int i, char *b, int n) { snprintf(b, n, "%s", i ? "On" : "Off"); }

static const int s_bodies[] = { 0, 12, 24 };
static const char *const s_bodyNames[] = { "Fade", "12", "24" };
static const int s_three[] = { 0, 1, 2 };
static const char *const s_watchNames[] = { "Off", "On", "Only" };
static const char *const s_steadyNames[] = { "Off", "Low", "High" };
static const char *const s_gunSizeNames[] = { "Normal", "Tiny", "Big" };
static const char *const s_slotSizeNames[] = { "Small", "Normal", "Large" };
static const int s_touch[] = { 0, 1, 2, 3, 4 };
static const int s_talkGesture[] = { 0, 1, 2, 3 };
static const char *const s_talkGestureNames[] = { "Off hand", "Gun hand", "Either hand", "None" };
extern int VrTalkGesture;
static const char *const s_touchNames[] = { "Auto", "Quest", "Quest 2", "Plus", "Pro" };
#ifdef GEVR_PCVR
/* PC VR: a desktop GPU takes 4x for little, and 8x, the most the eye images take
 * (vr_openxr.cpp vr_eye_samples, and no more than the GPU's own most) */
static const int s_msaa[] = { 1, 2, 4, 8 };
static const char *const s_msaaNames[] = { "Off", "2x", "4x", "8x" };
#else
/* Quest: 4x at most (vr_eye_samples). Dropped once (24a8d14a): it looked like 2x
 * once Bean's pictures were mipmapped and cutouts took alpha-to-coverage, cost
 * Bean's eye pass 1.2 ms, and on battery took Dam to 47-52 fps. Back on the
 * owner's word (2026-11-22), as "(slower)" with the warning. */
static const int s_msaa[] = { 1, 2, 4 };
static const char *const s_msaaNames[] = { "Off", "2x", "4x" };
#endif
#define MSAA_COUNT ((int)(sizeof(s_msaa) / sizeof(s_msaa[0])))
/* "(slower)" above this. On Quest 3, 4x held at 90 Hz and 1x (Bean: 63% busy, 7 frames
 * dropped in 2.5 minutes), was near the limit at 90 Hz and 1.25x (Bean 79%, 16 dropped:
 * where reruns dropped 2-3 times as many) and dropped frames at 120 Hz (Bean 46, the HD
 * pack 69). So on Quest 3 it warns above 1x or at more than 90 Hz with SpaceWarp off;
 * other headsets above 2x; PC VR never. */
static float scaleChosen(void);
static int msaaWarnAbove(void)
{
#ifdef GEVR_PCVR
    return 8;
#else
    if (deviceClass() == GEVR_HMD_QUEST3)
        return (rateExpected() > 90 && !vr_spacewarp_setting_on()) || scaleChosen() > 1.01f ? 2 : 4;
    return 2;
#endif
}
static void msaaText(int i, char *b, int n)
{
    i = i < 0 ? 0 : i >= MSAA_COUNT ? MSAA_COUNT - 1 : i;
    snprintf(b, n, "%s%s", s_msaaNames[i], s_msaa[i] > msaaWarnAbove() ? " (slower)" : "");
}
static const char *warnMsaa(void)
{
    if (VrEyeMsaa <= msaaWarnAbove()) return NULL;
    if (deviceClass() == GEVR_HMD_QUEST3 && rateExpected() > 90 && !vr_spacewarp_setting_on())
        return rateExpected() > 125 ? "Anti-aliasing above 2x at more than 120 Hz drops frames. Choose 90 Hz in Refresh"
               : "Anti-aliasing above 2x at more than 90 Hz drops frames, most with Bean. Choose 90 Hz in "
               "Refresh or turn SpaceWarp on";
    if (deviceClass() == GEVR_HMD_QUEST3)
        return "Anti-aliasing above 2x with Resolution above 1x is near what the GPU holds, most with "
               "Bean. Lower one of them if frames drop";
    return "Anti-aliasing above 2x costs GPU time every frame, most with Bean, and on battery can drop the "
           "frame rate";
}

/* Resolution: the eye images over the headset's recommended size (vr_openxr.cpp
 * vr_configure_resolution), made as VR starts, so a change shows "(next start)".
 * Above 1x is supersampling. Before a choice it reads the scale in use (the
 * game config's Video.VRRenderScale). Each headset offers what its GPU holds
 * (vr_render_scale_max): PC VR all of them, Quest 3 and 3S up to 1.5x, other
 * standalone headsets up to 1.25x (owner, 2026-11-23: "hide options for devices
 * that can't run them"). */
static const float s_scales[] = { 0.8f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };
static const char *const s_scaleNames[] = { "0.8x", "1x", "1.25x", "1.5x", "1.75x", "2x" };
#define SCALE_ALL ((int)(sizeof(s_scales) / sizeof(s_scales[0])))
/* the scales this headset offers: 0.8x and 1x always */
static int scaleCount(void)
{
    const float most = vr_render_scale_max();
    int n = 2;
    while (n < SCALE_ALL && s_scales[n] <= most + 0.001f) n++;
    return n;
}
/* Auto (position 0, the default): this headset's (gevrAutoRenderScale), else the game
 * config's in use */
static float scaleAuto(void)
{
    const float a = gevrAutoRenderScale();
    return a > 0.0f ? a : vr_render_scale();
}
static int scalePositions(void) { return 1 + scaleCount(); }
static float scaleChosen(void)
{
    const float v = VrRenderScale > 0.0f ? VrRenderScale : scaleAuto();
    return fminf(v, s_scales[scaleCount() - 1]);
}
/* the nearest offered scale to v, an index into s_scales */
static int scaleNearest(float v)
{
    const int n = scaleCount();
    int i, best = 1;
    for (i = 0; i < n; i++) {
        if (fabsf(s_scales[i] - v) < fabsf(s_scales[best] - v)) best = i;
    }
    return best;
}
static int scaleGet(void)
{
    return VrRenderScale > 0.0f ? 1 + scaleNearest(scaleChosen()) : 0;
}
static void scaleSet(int i)
{
    const int n = scaleCount();
    VrRenderScale = i <= 0 ? 0.0f : s_scales[i > n ? n - 1 : i - 1];
}
static void scaleText(int i, char *b, int n)
{
    int pending;
    if (i <= 0) {
        snprintf(b, n, "Auto (%s)", s_scaleNames[scaleNearest(fminf(scaleAuto(), s_scales[scaleCount() - 1]))]);
        return;
    }
    i = i > scaleCount() ? scaleCount() - 1 : i - 1;
    pending = 1 + i == scaleGet() && fabsf(s_scales[i] - vr_render_scale()) >= 0.01f;
    /* above 1x its cost is the warning's (the value and label in the warning colour, the
     * tooltip's reason): "(slower)" beside "(next start)" ran the launcher's page to one column */
    snprintf(b, n, "%s%s", s_scaleNames[i], pending ? " (next start)" : "");
}
/* Above 1x it warns. On a standalone headset at more than 90 Hz with SpaceWarp off it
 * says what holds it: on the owner's Quest 3 with Bean (2026-11-23, Dam, SpaceWarp off)
 * 1.25x at 120 Hz dropped 151 frames in 2.5 minutes with the GPU 83% busy, where 1.5x
 * at 90 Hz dropped 22. SpaceWarp draws half the frames. Refresh's Auto is this
 * headset's rate (gevrAutoRefreshHz), else the display's (vr_openxr.cpp, once a second). */
static const char *warnScale(void)
{
    /* Auto is this headset's measured default (gevrAutoRenderScale): no warning */
    if (VrRenderScale <= 0.0f || scaleChosen() <= 1.01f) return NULL;
#ifndef GEVR_PCVR
    {
        if (rateExpected() > 90 && !vr_spacewarp_setting_on())
            return rateExpected() > 125 ? "Resolution above 1x at more than 120 Hz drops frames. Choose 90 Hz in Refresh"
                   : "Resolution above 1x at more than 90 Hz drops frames, most with Bean. Choose 90 Hz in "
                   "Refresh or turn SpaceWarp on";
    }
#endif
    return "Resolution above 1x draws more pixels every frame (1.5x is 2.25 times as many) and can make "
           "the game stutter, most with Bean. Lower it if frames drop";
}

/* Anisotropic filtering of the HD pack's and Bean's mipmapped pictures
 * (gfx_opengl.cpp upload_texture_hd), live. A desktop GPU takes 16x for
 * little; on a headset's or phone's above 2x cost the pack GPU time in
 * outdoor levels (issue #52). */
static const int s_aniso[] = { 1, 2, 4, 8, 16 };
static const char *const s_anisoNames[] = { "Off", "2x", "4x", "8x", "16x" };
#define ANISO_COUNT ((int)(sizeof(s_aniso) / sizeof(s_aniso[0])))
/* Auto (position 0, the default) is this headset's (gevrAutoAniso); "(slower)" above it.
 * 16x on Quest 3 and a desktop: never. */
static int anisoPositions(void) { return 1 + ANISO_COUNT; }
static int anisoGet(void)
{
    int i;
    if (VrTextureAniso <= 0) return 0;
    for (i = 0; i < ANISO_COUNT - 1 && s_aniso[i] < VrTextureAniso; i++) {}
    return 1 + i;
}
static void anisoSet(int i)
{
    VrTextureAniso = i <= 0 ? 0 : s_aniso[i > ANISO_COUNT ? ANISO_COUNT - 1 : i - 1];
}
static const char *warnAniso(void)
{
    const int a = VrTextureAniso > 0 ? VrTextureAniso : gevrAutoAniso();
    return a > gevrAutoAniso()
        ? "Anisotropic filtering above this headset's Auto costs GPU time with an HD pack or Bean, most "
          "in outdoor levels, and can make the game stutter"
        : NULL;
}
static void anisoText(int i, char *b, int n)
{
    int k;
    if (i <= 0) {
        for (k = 0; k < ANISO_COUNT - 1 && s_aniso[k] < gevrAutoAniso(); k++) {}
        snprintf(b, n, "Auto (%s)", s_anisoNames[k]);
        return;
    }
    i = i > ANISO_COUNT ? ANISO_COUNT - 1 : i - 1;
    snprintf(b, n, "%s%s", s_anisoNames[i], s_aniso[i] > gevrAutoAniso() ? " (slower)" : "");
}
/* Texture filtering of the cartridge's own pictures (video.c, the game config's
 * Video.TextureFilter, saved there): FILTER_NONE, FILTER_LINEAR, FILTER_THREE_POINT
 * (gfx_rendering_api.h), switched live as the next frame starts. HD pack and Bean
 * pictures keep their mipmapped filtering (gfx_opengl.cpp select_texture). The
 * console's three-point filter reads each picture three times a pixel, so on a
 * headset or phone it says so. */
extern unsigned int videoGetTextureFilter(void);          /* video.c: u32 */
extern void videoRequestTextureFilter(unsigned int filter);
extern int configSave(const char *fname);
static const char *const s_texFilterNames[] = { "Pixelated", "Smooth", "N64 accurate" };
#if defined(GEVR_PCVR) || defined(GEVR_PC_FLAT)
#define TEXFILTER_WARNS 0   /* a desktop GPU */
#else
#define TEXFILTER_WARNS 1
#endif
static int texFilterPositions(void) { return 3; }
static int texFilterGet(void)
{
    const unsigned int f = videoGetTextureFilter();
    return f > 2 ? 1 : (int)f;
}
static void texFilterSet(int i)
{
    videoRequestTextureFilter((unsigned int)(i < 0 ? 1 : i > 2 ? 2 : i));
    configSave("$S/goldeneye.ini");
}
static void texFilterText(int i, char *b, int n)
{
    i = i < 0 ? 0 : i > 2 ? 2 : i;
    snprintf(b, n, "%s%s", s_texFilterNames[i], i == 1 ? " (default)" : TEXFILTER_WARNS && i == 2 ? " (slower)" : "");
}
static const char *warnTexFilter(void)
{
    return TEXFILTER_WARNS && texFilterGet() == 2
        ? "The console's filtering reads each texture three times a pixel, which costs GPU time and can "
          "make the game stutter"
        : NULL;
}
/* A flat game's anti-aliasing (video.c, the game config's Video.MSAA, saved there):
 * the game's framebuffer multisampled, taken up as the next frame starts
 * (gfx_pc.cpp gfx_start_frame) and held to the GPU's most (gfx_opengl.cpp). A
 * desktop GPU takes 8x for little; a phone's or an Apple device's 4x at most,
 * and above 2x it costs there. The headset's eye images have their own row. */
extern int videoGetMSAA(void);                 /* video.c: s32 */
extern void videoSetMSAA(const int msaa);
#if defined(GEVR_PC_FLAT)
static const int s_flatMsaa[] = { 1, 2, 4, 8 };
static const char *const s_flatMsaaNames[] = { "Off", "2x", "4x", "8x" };
#define FLAT_MSAA_WARN_ABOVE 8   /* never */
#else
static const int s_flatMsaa[] = { 1, 2, 4 };
static const char *const s_flatMsaaNames[] = { "Off", "2x", "4x" };
#define FLAT_MSAA_WARN_ABOVE 2
#endif
#define FLAT_MSAA_COUNT ((int)(sizeof(s_flatMsaa) / sizeof(s_flatMsaa[0])))
static int flatMsaaPositions(void) { return FLAT_MSAA_COUNT; }
static int flatMsaaGet(void)
{
    const int m = videoGetMSAA();
    int i, at = 0;

    for (i = 0; i < FLAT_MSAA_COUNT; i++)
    {
        if (s_flatMsaa[i] <= m) at = i;
    }
    return at;
}
static void flatMsaaSet(int i)
{
    i = i < 0 ? 0 : i >= FLAT_MSAA_COUNT ? FLAT_MSAA_COUNT - 1 : i;
    videoSetMSAA(s_flatMsaa[i]);
    configSave("$S/goldeneye.ini");
}
static void flatMsaaText(int i, char *b, int n)
{
    i = i < 0 ? 0 : i >= FLAT_MSAA_COUNT ? FLAT_MSAA_COUNT - 1 : i;
    snprintf(b, n, "%s%s", s_flatMsaaNames[i], s_flatMsaa[i] > FLAT_MSAA_WARN_ABOVE ? " (slower)" : "");
}
static const char *warnFlatMsaa(void)
{
    return s_flatMsaa[flatMsaaGet()] > FLAT_MSAA_WARN_ABOVE
        ? "Anti-aliasing above 2x costs GPU time every frame on this device and can make the game stutter"
        : NULL;
}
static const int s_two[] = { 0, 1 };
static const char *const s_moveNames[] = { "Smooth", "Teleport" };
static const char *const s_shapeNames[] = { "4:3", "16:9", "Fit window" };
/*
 * Screen shape. A flat game's window also offers Fit window (vr_settings.cpp
 * VrScreenFit): ScreenShape stays 16:9 under it, so a build without it reads
 * 16:9. A headset has no window, so only 4:3 and 16:9.
 */
static int shapePositions(void)
{
#ifdef GEVR_FLAT
    return 3;
#else
    return 2;
#endif
}
static int shapeGet(void) { return VrScreenFit && shapePositions() > 2 ? 2 : VrScreenShape == 1; }
static void shapeSet(int i)
{
    VrScreenFit = i == 2 && shapePositions() > 2;
    VrScreenShape = i >= 1;
}
static void shapeText(int i, char *b, int n) { snprintf(b, n, "%s", s_shapeNames[i < 0 ? 0 : i > 2 ? 2 : i]); }
static const int s_ten[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
static const char *const s_allyGunNames[] = { "PP7", "Silenced PP7", "DD44", "KF7 Soviet", "D5K Deutsche",
                                              "ZMG", "AR33", "RC-P90", "Shotgun", "Automatic shotgun" };
static const char *const s_allyMoodNames[] = { "Cautious", "Normal", "Aggressive" };

#define L(x) ((x) + 1)   /* a row's launcher place, when not its section's */

/* iCloud (port/ios/ios_icloud.mm, docs/icloud-sync.md): the Apple builds signed for it.
 * Chosen on Play > Sync (port/vr/gevr_sync_ui.h), one sync per device, off until
 * chosen (owner, 2026-11-26); not rows of this table, so Reset all settings
 * leaves the device's sync alone. */
int VrICloudSync = 0;    /* settings, saves and ROMs */
int VrICloudPacks = 0;   /* and the texture packs (HD, AI, Bean, mods): the player's choice */

/* Fun (the host's; online the match's, live, and the host's only) */
static const char *blockedHostRule(void) { return netIsActive() && !netIsHost() ? "Host's choice" : NULL; }
static int funFlags(void) { return (netIsActive() ? gevrNetConfigGet(CFG_FUN_FLAGS) : VrMpFunFlags) & NET_FUN_MASK; }
static void funSetFlags(int flags)
{
    /* the host's setter saves it (Practice's into its Cheats, net_core.c gevrNetConfigSet) */
    if (netIsActive() && netIsHost()) gevrNetConfigSet(CFG_FUN_FLAGS, flags);
    else VrMpFunFlags = flags;
}
#define FUN_BIT(name, bit) \
    static int name##Get(void) { return (funFlags() & (bit)) != 0; } \
    static void name##Set(int i) { const int f = funFlags(); funSetFlags(i ? (f | (bit)) : (f & ~(bit))); }
FUN_BIT(funDk, NET_FUN_DK)
FUN_BIT(funPaint, NET_FUN_PAINTBALL)
FUN_BIT(funLine, NET_FUN_LINE)
FUN_BIT(funRadar, NET_FUN_NO_RADAR)
FUN_BIT(funTeleport, NET_FUN_NO_TELEPORT)
static int twoPositions(void) { return 2; }
static int threePositions(void) { return 3; }
static void onOffText(int i, char *b, int n) { snprintf(b, n, "%s", i ? "On" : "Off"); }
/* a hit ignored for a while after the last: none (every hit counts, as in Perfect
 * Dark), a quarter second, or GoldenEye's red-flash half second to a second */
static int immunityGet(void) { return netHitImmunity(funFlags()); }
static void immunitySet(int i) { funSetFlags(netWithHitImmunity(funFlags(), i)); }
static void immunityText(int i, char *b, int n)
{
    static const char *const names[] = { "None", "Short", "GoldenEye" };
    snprintf(b, n, "%s", names[i < 0 ? 0 : i > 2 ? 2 : i]);
}
static int mpGunGet(void) { return netIsActive() ? gevrNetConfigGet(CFG_GUN_SIZE) : VrMpGunSize; }
static void mpGunSet(int i)
{
    VrMpGunSize = i;
    if (netIsHost()) gevrNetConfigSet(CFG_GUN_SIZE, i);
}
static void mpGunText(int i, char *b, int n) { snprintf(b, n, "%s", s_gunSizeNames[i < 0 ? 0 : i > 2 ? 2 : i]); }

/* Audio: the microphone, the volumes (5% steps), and the voice mode (the host's) */
static int micGet(void) { return netVoiceIsMuted() != 0; }
static void micSet(int i) { netVoiceSetMuted(i); }
static int muteOthersGet(void) { return netVoiceMuteOthers() != 0; }
static void muteOthersSet(int i) { netVoiceSetMuteOthers(i); }
/* Talk (GE32's push to talk): open mic, push to talk, toggle (net_voice.c voiceTalkGate) */
extern int VrVoiceTalk;
static int talkGet(void) { return VrVoiceTalk < 0 || VrVoiceTalk > 2 ? 0 : VrVoiceTalk; }
static void talkSet(int i) { VrVoiceTalk = i < 0 || i > 2 ? 0 : i; }
static void talkText(int i, char *b, int n)
{
    static const char *const names[] = { "Open mic", "Push to talk", "Toggle" };
    snprintf(b, n, "%s", names[i < 0 ? 0 : i > 2 ? 2 : i]);
}
static int volumePositions(void) { return 21; }
static int musicGet(void)
{
    const int pct = ((int)get_mTrack2Vol() * 100 + 16383) / 32767;
    const int i = (pct + 2) / 5;
    return i < 0 ? 0 : i > 20 ? 20 : i;
}
static void musicSet(int i)
{
    const unsigned short v = (unsigned short)((i * 5 * 32767 + 50) / 100);
    set_mTrack2Vol(v);
    musicTrack1ApplySeqpVol(v);
    musicTrack3ApplySeqpVol(v);
    VrMusicVolume = (float)(i * 5) / 100.0f;
}
static void percentText(int i, char *b, int n) { snprintf(b, n, "%d%%", i * 5); }
static void setSfxVolume(float v)
{
    VrSfxVolume = v;
    gevrSndApplySfxVolume((unsigned short)(((int)(v * 100.0f + 0.5f) * 32767 + 50) / 100));
}
static int voiceModeGet(void) { return (netIsActive() ? gevrNetConfigGet(CFG_VOICE_MODE) : VrMpVoiceMode) != 0; }
static void voiceModeSet(int i)
{
    VrMpVoiceMode = i;
    if (netIsHost()) gevrNetConfigSet(CFG_VOICE_MODE, i);
}
static void voiceModeText(int i, char *b, int n) { snprintf(b, n, "%s", netVoiceModeName(i)); }

/* Menu sounds: beside the volumes, on both their pages */
#define MENU_SOUNDS_TIP "The clicks, page turns and beeps of the menus and the watch, as you move and choose."

#define TOGGLE(sec, lab, var, tip) \
    { .label = lab, .tooltip = tip, .kind = GEVR_SET_TOGGLE, .section = sec, .where = GEVR_SET_BOTH, .ivar = &var, .def = NAN }
#define CHOICE(sec, lab, var, vals, nm, tip) \
    { .label = lab, .tooltip = tip, .kind = GEVR_SET_CHOICE, .section = sec, .where = GEVR_SET_BOTH, .ivar = &var, \
      .ivalues = vals, .names = nm, .count = (int)(sizeof(vals) / sizeof(vals[0])), .def = NAN }
#define CUSTOM(sec, lab, kd, pos, get, set, text, dflt, tip) \
    { .label = lab, .tooltip = tip, .kind = kd, .section = sec, .where = GEVR_SET_BOTH, .def = NAN, \
      .cpositions = pos, .cget = get, .cset = set, .ctext = text, .cdefault = dflt }
/* a headset's own (tracked controllers): hidden in a flat game */
#define TOGGLE_VR(sec, lab, var, tip) \
    { .label = lab, .tooltip = tip, .kind = GEVR_SET_TOGGLE, .section = sec, .where = GEVR_SET_BOTH, .ivar = &var, .def = NAN, .headset = 1 }
#define CHOICE_VR(sec, lab, var, vals, nm, tip) \
    { .label = lab, .tooltip = tip, .kind = GEVR_SET_CHOICE, .section = sec, .where = GEVR_SET_BOTH, .ivar = &var, \
      .ivalues = vals, .names = nm, .count = sizeof(vals) / sizeof(vals[0]), .def = NAN, .headset = 1 }
#define CUSTOM_VR(sec, lab, kd, pos, get, set, text, dflt, tip) \
    { .label = lab, .tooltip = tip, .kind = kd, .section = sec, .where = GEVR_SET_BOTH, .def = NAN, \
      .cpositions = pos, .cget = get, .cset = set, .ctext = text, .cdefault = dflt, .headset = 1 }

static const Row s_rows[] = {
    /* Comfort & display */
    CHOICE_VR(GEVR_SEC_COMFORT, "Movement", VrTeleport, s_two, s_moveNames,
           "Smooth: the stick walks. Teleport: push it forward to aim, let go to jump there; flick it back or sideways to hop."),
    CUSTOM(GEVR_SEC_COMFORT, "Movement speed", GEVR_SET_RANGE, movePositions, moveGet, moveSet, moveText, 2,
           "How fast Bond walks and runs. Online it is the host's rule."),
    { .label = "Turning", .headset = 1, .tooltip = "Smooth turning, or snapping by a set angle.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_COMFORT, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = turnPositions, .cget = turnGet, .cset = turnSet, .ctext = turnText, .cdefault = 0 },
    { .label = "Turn speed", .headset = 1, .tooltip = "Smooth turning's speed, degrees a second.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_COMFORT, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrSmoothTurnSpeed,
      .lo = SMOOTHTURN_MIN, .hi = SMOOTHTURN_MAX, .step = SMOOTHTURN_STEP, .scale = 1, .fmt = "%.0f", .def = 120,
      .blocked = blockedTurnSpeed },
    { .label = "Vignette", .headset = 1, .tooltip = "Darkens the edges of your view while you move or turn.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_COMFORT, .where = GEVR_SET_BOTH, .fvar = &VrComfortVignette,
      .lo = 0, .hi = 1, .step = 0.1f, .scale = 1, .fmt = "%.1f", .zero = "Off", .def = 0 },
    /* #404: these three act only in the headset (bondview2.c g_gevrStereo), so a flat game doesn't show them */
    TOGGLE_VR(GEVR_SEC_COMFORT, "No knockback", VrNoKnockback, "Hits don't push you around."),
    TOGGLE_VR(GEVR_SEC_COMFORT, "No hitstun", VrNoHitstun, "Your gun still fires while a hit shows, in solo missions."),
    TOGGLE_VR(GEVR_SEC_COMFORT, "Hit flash", VrDamageFlash, "The screen flashes white when you're hit."),
    TOGGLE(GEVR_SEC_COMFORT, "Head bob", VrHeadBob, "The view bobs as Bond walks, on a flat screen. The headset never bobs."),

    /* Controls */
    { .label = "Pad vibration", .pad = 1, .tooltip = "How strongly a game pad rumbles: shots, hits and explosions.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = padVibPositions, .cget = padVibGet, .cset = padVibSet, .ctext = padVibText, .cdefault = 3 },
    { .label = "Trigger feedback", .pad = 1,
      .tooltip = "How strongly the triggers answer: an Xbox pad's trigger motors buzz on a shot, a DualSense's adaptive triggers push back and buzz.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrTriggerFeedback,
      .lo = 0, .hi = 100, .step = 10, .scale = 1, .fmt = "%.0f%%", .zero = "Off", .def = 100 },
    { .label = "Adaptive triggers", .pad = 1,
      .tooltip = "A DualSense's triggers take a feel from what you hold: a gun's bump to pull past before it fires, fists, a knife, throws and gadgets. Off: free triggers, the pad's rumble only.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrAdaptiveTriggers, .def = NAN },
    { .label = "Look speed", .pad = 1, .tooltip = "How fast a pad's right stick turns and looks: faster reaches full speed with less push.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = lookSpeedPositions, .cget = lookSpeedGet, .cset = lookSpeedSet, .ctext = lookSpeedText, .cdefault = 5 },
    { .label = "Look deadzone", .pad = 1, .tooltip = "How far the right stick moves before it turns: more if the view drifts, less for finer aim.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = lookDeadPositions, .cget = lookDeadGet, .cset = lookDeadSet, .ctext = lookDeadText, .cdefault = 5 },
    { .label = "Invert look", .pad = 1, .tooltip = "Push the right stick up to look down, as a flight stick.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = lookInvertPositions, .cget = lookInvertGet, .cset = lookInvertSet, .ctext = lookInvertText, .cdefault = 0 },
    { .label = "Touch vibration", .flat = 1, .tooltip = "A short buzz when you press an on-screen button.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrTouchHaptics, .def = NAN },
    { .label = "Gyro aim", .flat = 1, .tooltip = "Turn and tilt the phone or tablet to look and aim: while AIM is held, or always.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrGyroAim,
      .ivalues = s_three, .names = s_gyroNames, .count = 3, .def = NAN },
    { .label = "Gyro speed", .flat = 1, .tooltip = "How far the view turns for a turn of the phone or tablet.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .fvar = &VrGyroSpeed,
      .lo = 0.5f, .hi = 4, .step = 0.25f, .scale = 1, .fmt = "%.2fx", .def = 1.5f },
    TOGGLE_VR(GEVR_SEC_CONTROLS, "Left-handed", VrLeftHandedMode, "Swaps the gun hand and the off hand."),
    TOGGLE_VR(GEVR_SEC_CONTROLS, "Swap sticks", VrSwapJoysticks, "Moves walking and turning to the other sticks."),
    { .label = "Aim: no lean", .headset = 1, .tooltip = "Leaning your head doesn't move your aim.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrAimNoLean, .def = NAN },
    { .label = "Aim: crosshair", .headset = 1, .tooltip = "Shows the sight where your gun points.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrAimSight, .def = NAN },
    { .label = "Aim steady", .headset = 1, .tooltip = "Smooths small shakes of your gun hand.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_CONTROLS, .lsection = L(GEVR_LSEC_LOOK), .where = GEVR_SET_BOTH, .ivar = &VrAimSteady,
      .ivalues = s_three, .names = s_steadyNames, .count = 3, .def = NAN },
    TOGGLE_VR(GEVR_SEC_CONTROLS, "Gun fit", VrGunFitArmed, "Adjust where guns sit in your hands."),
    CHOICE_VR(GEVR_SEC_CONTROLS, "Controllers", VrTouchModel, s_touch, s_touchNames, "Which Touch controllers the watch's Controls page shows."),

    /* Gestures */
    TOGGLE(GEVR_SEC_GESTURES, "Watch gesture", VrWatchGesturePause, "Raise your watch to open it."),
    CHOICE(GEVR_SEC_GESTURES, "Talk gesture", VrTalkGesture, s_talkGesture, s_talkGestureNames,
           "Voice chat's Talk (Push to talk or Toggle) in a headset: hold that hand at your mouth, as a radio. "
           "The buttons all have their jobs in play; the keyboard's T works too."),
    TOGGLE(GEVR_SEC_GESTURES, "Body slots WIP", VrBodySlots, "Holsters on your body: reach and grip to draw or put away."),
    { .label = "Slot size", .headset = 1, .tooltip = "How far from a slot your hand still reaches it.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_GESTURES, .where = GEVR_SET_BOTH, .ivar = &VrBodySlotSize, .ivalues = s_three,
      .names = s_slotSizeNames, .count = 3, .def = NAN, .blocked = blockedSlots },
    { .label = "Show slots", .headset = 1, .tooltip = "Draw what the hips, chest and belt hold when you look down.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_GESTURES, .where = GEVR_SET_BOTH, .ivar = &VrBodySlotShow, .def = NAN, .blocked = blockedSlots },
    { .label = "Hand reload", .headset = 1, .tooltip = "Reload by hand: drop the magazine, push one in from your belt, rack the slide.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_GESTURES, .where = GEVR_SET_BOTH, .ivar = &VrManualReloading, .def = NAN, .blocked = blockedReload },
    { .label = "Grip use", .headset = 1, .tooltip = "Grip doors, buttons and switches to use them.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_GESTURES, .where = GEVR_SET_BOTH, .ivar = &VrGestureGripUse, .def = NAN, .blocked = blockedGripUse,
      .forced = forcedGripUse },
    TOGGLE(GEVR_SEC_GESTURES, "Mine re-grab", VrGestureMineGrab, "Grip your own stuck mine to take it back."),
    /* one setting (owner, 2026-11-23): the line and glow, and pulling a guard's gun, are always
     * part of it, and walking over a gun always picks it up */
    TOGGLE(GEVR_SEC_GESTURES, "Force pull WIP", VrForcePull, "Point an empty hand at a gun or item, squeeze to lock, flick to pull, and grip to catch it. It can take a guard's gun out of their hand."),

    /* Weapons */
    { .label = "Gun recoil", .headset = 1, .tooltip = "Each gun's own kick, or one for all.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_WEAPONS, .where = GEVR_SET_BOTH, .ivar = &VrPerWeaponRecoil, .def = NAN, .off = "Generic", .on = "Per gun" },
    TOGGLE_VR(GEVR_SEC_WEAPONS, "Motion throw", VrMotionThrowing, "Throw grenades and knives with your arm."),
    { .label = "Throw power", .headset = 1, .tooltip = "How far a throw goes for your swing.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_WEAPONS, .where = GEVR_SET_BOTH, .fvar = &VrMotionThrowStrength,
      .lo = 0.5f, .hi = 2.0f, .step = 0.1f, .scale = 1, .fmt = "%.1fx", .def = 1.0f, .blocked = blockedThrow },
    { .label = "Throw pitch", .headset = 1, .tooltip = "Tilts every throw up or down, degrees.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_WEAPONS, .where = GEVR_SET_BOTH, .fvar = &VrMotionThrowPitch,
      .lo = -20, .hi = 20, .step = 2, .scale = 1, .fmt = "%+.0f", .def = 0, .blocked = blockedThrow },
    { .label = "Throw aim help", .headset = 1, .tooltip = "Bends a throw toward where you look. Not in versus.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_WEAPONS, .where = GEVR_SET_BOTH, .fvar = &VrMotionThrowGazeAssist,
      .lo = 0, .hi = 1, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .def = 0.35f, .blocked = blockedThrow },

    /* Display */
    { .label = "Play mode", .headset = 1,
      .tooltip = "Stereo VR: you are Bond. Flat screen: 2D screen. Diorama (solo & spectators): "
                 "hold both grips to move/spin/scale, R-stick = table size, L-stick = ceiling height, L-grip+Y = reset.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH,
      .cpositions = playModePositions, .cget = playModeGet, .cset = playModeSet, .ctext = playModeText,
      .cdefault = -1, .def = NAN },   /* the built-in: Stereo VR in a headset, the flat screen in a flat game */
    /* Diorama tuning rows: in-game right under Play mode (Display), and in the launcher's
     * Comfort & display > Mixed reality sub-tab so neither Play > General nor Graphics ever scrolls. */
    { .label = "Diorama scale", .headset = 1,
      .tooltip = "Diorama miniature scale (higher is smaller on your table; up to 1:180 for large multiplayer arenas).",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .fvar = &VrMrDioramaScale, .lo = 10.0f, .hi = 180.0f, .step = 5.0f, .scale = 1.0f, .fmt = "1:%.0f", .def = 30.0f,
      .shown = shownMrDiorama },
    { .label = "Diorama table", .headset = 1,
      .tooltip = "Diorama cutaway radius on your table, metres.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .fvar = &VrMrDioramaRadius, .lo = 0.25f, .hi = 2.50f, .step = 0.10f, .scale = 1.0f, .fmt = "%.2f m", .def = 1.15f,
      .shown = shownMrDiorama },
    { .label = "Diorama roofs", .headset = 1,
      .tooltip = "Dollhouse slices ceilings and tunnel roofs across the whole diorama so enemies inside are visible. "
                 "View only clears walls/roofs between your eyes and Bond. Off keeps all roofs intact.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .ivar = &VrMrDioramaRoofCut, .ivalues = s_mrRoofCutVals, .names = s_mrRoofCutNames,
      .count = 3, .def = 1, .shown = shownMrDiorama },
    { .label = "  Roof height", .headset = 1,
      .tooltip = "Dollhouse ceiling cutoff height above Bond (metres). Raise to keep taller mountains, towers, or upper floors. Also adjustable live with Both Grips + Left Stick Up/Down.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .fvar = &VrMrDioramaRoofHeight, .lo = 1.8f, .hi = 12.0f, .step = 0.2f, .scale = 1.0f, .fmt = "%.1f m", .def = 2.5f,
      .shown = shownMrDioramaDollhouse },
    { .label = "Aim line", .headset = 1,
      .tooltip = "Diorama: a faint line from Bond along his aim to where his shot lands.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .ivar = &VrMrDioramaAimLine, .def = 1, .shown = shownMrDiorama },
    { .label = "Clean HUD", .headset = 1,
      .tooltip = "Hides spectator labels, HUD notices, stats, crosshair and nameplates for clean recording. Toggle live with Y.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_BOTH,
      .ivar = &VrMrSpectatorCleanHud, .def = 0, .shown = shownMrSpectator },
    /* Your House (docs/house-mixed-reality.md): Horde's guards in the scanned home */
    { .label = "House: depth", .headset = 1,
      .tooltip = "Your House: the headset's view of the room hides guards behind people, pets and things "
                 "moved since the scan. Costs a little GPU.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_LAUNCHER,
      .ivar = &VrHouseDepth, .def = 1 },
    { .label = "House: stairs warning", .headset = 1,
      .tooltip = "Your House: an amber glow along the edge where the real floor drops away ahead of your feet "
                 "(stairs going down, a landing). Needs a room scan with a mesh (Quest 3).",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_LAUNCHER,
      .ivar = &VrHouseStairs, .def = 1 },
    { .label = "House: safety warning", .headset = 1,
      .tooltip = "Your House: Show again shows the safety warning the next time YOUR HOUSE is turned on.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .cpositions = houseWarnPositions, .cget = houseWarnGet, .cset = houseWarnSet, .ctext = houseWarnText, .cdefault = 1 },
    { .label = "House: room scan", .headset = 1,
      .tooltip = "Your House: Scan now opens the headset's Space Setup to scan your rooms again (add a room, "
                 "moved furniture); the game reads them again when it closes.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_MR), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .cpositions = houseScanPositions, .cget = houseScanGet, .cset = houseScanSet, .ctext = houseScanText, .cdefault = -1,
      .blocked = blockedHouseScan },
    /* Refresh and SpaceWarp: the launcher's with the other graphics rows (Comfort & display >
     * Graphics), General having run out of room */
    { .label = "Refresh", .tooltip = "The headset's display rate. Auto is the rate that suits this headset. Above "
                                     "120 Hz is for the N64 art and the HD pack: with Bean on, a standalone "
                                     "headset runs at 120 Hz.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = refreshPositions, .cget = refreshGet, .cset = refreshSet, .ctext = refreshText, .headset = 1,
      .warning = gevrRefreshWarning,
      .cdefault = -1 },   /* the built-in: Auto on a Quest, 90 Hz on PC VR (vr_settings_defaults.c) */
    { .label = "SpaceWarp", .headset = 1, .tooltip = "Draws half the frames and has the headset make the rest. "
                                       "On by default with Bean at 120 Hz. Not above 120 Hz.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH, .def = NAN, .blocked = blockedSpaceWarp,
      .cpositions = swPositions, .cget = swGet, .cset = swSet, .ctext = swText, .cdefault = -1 },
    { .label = "Anti-aliasing", .headset = 1, .tooltip = "Smooths jagged edges. Changes right away; costs GPU time, which is short on battery.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .ivar = &VrEyeMsaa,
      .ivalues = s_msaa, .names = s_msaaNames, .count = sizeof(s_msaa) / sizeof(s_msaa[0]), .def = NAN, .blocked = blockedMsaa,
      .ctext = msaaText, .warning = warnMsaa },
    { .label = "Resolution", .headset = 1, .tooltip = "Draws each eye at this multiple of the size the headset recommends. "
                                        "Above 1x (supersampling) is sharper and costs GPU time: 1.5x draws 2.25 times the pixels. "
                                        "Below 1x is faster and softer. Takes effect the next time the game starts.",
      /* the launcher's Comfort & display > Graphics and the in-game Graphics tab, saying
       * "(next start)" until the game starts again */
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS),
      .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = scalePositions, .cget = scaleGet, .cset = scaleSet, .ctext = scaleText, .cdefault = 0,
      .warning = warnScale },
    { .label = "Anisotropic filtering", .tooltip = "Keeps HD pack and Bean textures sharp on floors and walls seen at an angle. "
                                                   "Higher costs GPU time. The original N64 textures aren't affected. Changes right away.",
      /* in game beside the HD pack and Bean rows (Mods), where a change shows at once, and in
       * the launcher's Comfort & display > Graphics (owner, 2026-11-22: "it should be in launcher too") */
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS),
      .where = GEVR_SET_BOTH,
      .def = NAN, .cpositions = anisoPositions, .cget = anisoGet, .cset = anisoSet, .ctext = anisoText,
      .cdefault = 0, .warning = warnAniso },
    { .label = "Texture filtering", .tooltip = "How the original N64 textures are smoothed. Pixelated: sharp, blocky pixels, which "
                                               "shimmer in the distance. Smooth: softer. N64 accurate: the console's own "
                                               "three-point filtering. HD pack and Bean textures aren't affected. Changes right away.",
      /* beside Anisotropic filtering, the HD pack's and Bean's, in game where a change shows at
       * once, and in the launcher's Comfort & display > Graphics as it is */
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS),
      .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = texFilterPositions, .cget = texFilterGet, .cset = texFilterSet, .ctext = texFilterText,
      .cdefault = 1, .warning = warnTexFilter },
    { .label = "Watch face", .headset = 1, .tooltip = "Health, armour and radar on your watch. Only: and nowhere else.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_HANDS), .where = GEVR_SET_BOTH, .ivar = &VrWatchFaceStatus,
      .ivalues = s_three, .names = s_watchNames, .count = 3, .def = NAN },
    { .label = "Screen size", .headset = 1, .tooltip = "The flat screen's size, degrees across.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_DISPLAY, .where = GEVR_SET_BOTH, .fvar = &VrScreenFov,
      .lo = SCREEN_FOV_MIN, .hi = SCREEN_FOV_MAX, .step = 5, .scale = 1, .fmt = "%.0f", .def = NAN, .fset = setScreenFov },
    { .label = "Screen dist", .headset = 1, .tooltip = "How far away the flat screen is.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_DISPLAY, .where = GEVR_SET_BOTH, .fvar = &VrScreenDistance,
      .lo = SCREEN_DIST_MIN, .hi = SCREEN_DIST_MAX, .step = 0.25f, .scale = 1, .fmt = "%.2f m", .def = NAN, .fset = setScreenDist },
    { .label = "Curve", .headset = 1,
      .tooltip = "Curves the flat screen and its cutscenes: 0 flat, 100% wrapped around you (Screen size up to 180).",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .where = GEVR_SET_BOTH, .fvar = &VrScreenCurve,
      .lo = 0.0f, .hi = 1.0f, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .zero = "Flat", .def = NAN, .blocked = blockedCurved },
    { .label = "Passthrough", .headset = 1,
      .tooltip = "Your room behind Flat screen and Diorama (off = black void).", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_DISPLAY, .where = GEVR_SET_BOTH, .ivar = &VrScreenPassthrough, .def = NAN, .blocked = blockedPassthrough },
    { .label = "VR player arms",
      .tooltip = "How other VR players' arms are drawn online: Character IK bends their body's arms to their hands; "
                 "Floating hides their body's arms and draws first-person hands at their tracked wrists.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_DISPLAY, .where = GEVR_SET_BOTH, .ivar = &VrRemoteArms,
      .ivalues = s_two, .names = s_remoteArmsNames, .count = 2, .def = NAN },
    { .label = "Fullscreen", .pcflat = 1,
      .tooltip = "Fill the monitor (Alt+Enter also toggles fullscreen at any time).",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .def = NAN, .cpositions = fullscreenPositions, .cget = fullscreenGet, .cset = fullscreenSet, .ctext = fullscreenText,
      .cdefault = 0 },
    { .label = "Screen shape", .tooltip = "The flat game's shape: 4:3 as the N64 drew it, or 16:9 with a wider view and the HUD at the edges. "
                                          "Fit window (not in a headset): a window wider than 16:9, an ultrawide monitor or a phone held sideways, "
                                          "is filled edge to edge, up to 21:9.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .def = NAN, .cpositions = shapePositions, .cget = shapeGet, .cset = shapeSet, .ctext = shapeText,
      .cdefault = -1 },   /* the built-in: 16:9 on a flat screen, 4:3 in a headset (vr_settings.cpp) */
    { .label = "Anti-aliasing", .flatgame = 1,
      .tooltip = "Smooths jagged edges. Changes right away; higher costs GPU time.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .def = NAN, .cpositions = flatMsaaPositions, .cget = flatMsaaGet, .cset = flatMsaaSet, .ctext = flatMsaaText,
      .cdefault = 0, .warning = warnFlatMsaa },
    { .label = "Explosions", .tooltip = "Volumetric renders 3D smoke and explosions anchored in the world. Classic keeps the original camera-facing sprites. Changes right away.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .ivar = &VrVolumetricExplosions, .ivalues = s_two, .names = s_volExpNames, .count = 2, .def = NAN },
    { .label = "Dynamic lights", .tooltip = "Gunfire, explosions, sparks and lasers light the walls and people around them. "
                 "Explosions lights only blasts. Changes right away; costs some GPU time.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .ivar = &VrDynamicLights, .ivalues = s_three, .names = s_dynLightNames, .count = 3, .def = NAN },
    { .label = "Fog", .tooltip = "Original keeps each level's fog; on a flat screen it is drawn as the N64 drew it. "
                 "Off clears it in every mode. Changes right away.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH,
      .ivar = &VrFog, .off = "Off", .on = "Original", .def = NAN },
    { .label = "Frame rate", .flatgame = 1,
      .tooltip = "Auto matches your display's refresh rate and steps down to a steady lower rate if this device can't hold it. "
                 "Or choose a fixed cap or Uncapped.",
      /* with the other graphics rows (Comfort & display > Graphics): General had no room left */
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_GRAPHICS, .lsection = L(GEVR_LSEC_GRAPHICS), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = frameRatePositions, .cget = frameRateGet, .cset = frameRateSet, .ctext = frameRateText, .cdefault = 0 },
    { .label = "Third person", .tooltip = "The camera follows behind Bond in the flat screen, solo. "
                                          "Aiming, the watch and the tank go back to first person.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrThirdPerson,
      .def = NAN, .blocked = blockedThirdPerson },
    { .label = "  Distance", .tooltip = "Third person: how far behind Bond, cm.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrThirdPersonDist,
      .lo = THIRDPERSON_DIST_MIN, .hi = THIRDPERSON_DIST_MAX, .step = 10, .scale = 1, .fmt = "%.0f", .def = 150, .shown = shownThirdPerson },
    { .label = "  Height", .tooltip = "Third person: how far above his eyes, cm.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrThirdPersonHeight,
      .lo = THIRDPERSON_HEIGHT_MIN, .hi = THIRDPERSON_HEIGHT_MAX, .step = 5, .scale = 1, .fmt = "%.0f", .def = 20, .shown = shownThirdPerson },
    { .label = "  Shoulder", .tooltip = "Third person: how far to his right, cm.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrThirdPersonSide,
      .lo = THIRDPERSON_SIDE_MIN, .hi = THIRDPERSON_SIDE_MAX, .step = 5, .scale = 1, .fmt = "%.0f", .def = 35, .shown = shownThirdPerson },
    { .label = "Diorama", .flatgame = 1,
      .tooltip = "Play with the level as a table seen from above: move with the walk keys, point the crosshair with the mouse. "
                 "Hold Aim or Shift to turn and tilt it, Ctrl to zoom. Pad: the right stick aims; with LT held it turns and tilts, "
                 "with LB and LT it zooms. V, or R3 held for a second, switches to it and back in play. "
                 "No achievements, cheat unlocks or best times.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH,
      .ivar = &VrFlatDiorama, .def = NAN, .blocked = blockedFlatDiorama },
    { .label = "  Zoom", .flatgame = 1, .tooltip = "Diorama: how small the level is, 1 to this. In play: Ctrl and the mouse, or LB, LT and the right stick.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH,
      .fvar = &VrFlatDioramaZoom, .lo = 10.0f, .hi = 180.0f, .step = 2.0f, .scale = 1, .fmt = "1:%.0f", .def = 12.0f, .shown = shownFlatDiorama },
    { .label = "  Tilt", .flatgame = 1, .tooltip = "Diorama: how far down you look at it, degrees. In play: Shift and the mouse, or LT and the right stick.",
      .kind = GEVR_SET_RANGE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH,
      .fvar = &VrFlatDioramaTilt, .lo = 25.0f, .hi = 85.0f, .step = 5.0f, .scale = 1, .fmt = "%.0f", .def = 58.0f, .shown = shownFlatDiorama },
    { .label = "  Aim line", .flatgame = 1, .tooltip = "Diorama: a red line from Bond's gun to where his shot lands.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH,
      .ivar = &VrMrDioramaAimLine, .def = 1, .shown = shownFlatDiorama },
    { .label = "Show stats", .tooltip = "Frame rate and timing in the corner, and in the log.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_DISPLAY, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrShowStats, .def = NAN },
    { .label = "Speedrun timer", .tooltip = "The mission time in the lower left, to the hundredth: the debrief's clock, stopped in cutscenes and on the watch.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrSpeedrunTimer, .def = NAN,
      .blocked = blockedSpeedrun },
    { .label = "Ghost race", .tooltip = "Race your best run of the mission as a see-through Bond, with the time you are ahead or behind beside the timer.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrGhostRace, .def = NAN,
      .blocked = blockedGhost },
    /* The volumes for every game, solo too (user: under Multiplayer they read
     * as multiplayer only): the same two settings as Multiplayer > Audio's
     * rows below, which the match's pause panel shows; in game, the panel's
     * Audio tab (user: the solo in-game menu had no audio settings) */
    { .label = "Master volume", .tooltip = "Everything this device plays: music, effects and voices.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_AUDIO, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .fvar = &VrMasterVolume,
      .lo = 0, .hi = 1, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .zero = "Off", .def = 1.0f },
    { .label = "Music", .tooltip = "The music's volume, solo and online (the watch's Music slider is the same).", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_AUDIO, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .def = NAN,
      .cpositions = volumePositions, .cget = musicGet, .cset = musicSet, .ctext = percentText, .cdefault = 20 },
    { .label = "Sound effects", .tooltip = "Guns, steps and everything else but music and voices, solo and online.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_AUDIO, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .fvar = &VrSfxVolume,
      .lo = 0, .hi = 1, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .def = 1.0f, .fset = setSfxVolume },
    { .label = "Menu sounds", .tooltip = MENU_SOUNDS_TIP, .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_AUDIO, .lsection = L(GEVR_LSEC_PLAY), .where = GEVR_SET_BOTH, .ivar = &VrMenuSounds, .def = NAN },

    /* Game rules */
    TOGGLE(GEVR_SEC_RULES, "Mines stick", VrMinesStickToGuards, "Thrown mines stick to guards (solo)."),
    CHOICE(GEVR_SEC_RULES, "Bodies stay", VrBodiesStay, s_bodies, s_bodyNames, "How many bodies stay before the oldest fades."),
    CUSTOM(GEVR_SEC_RULES, "Fast reinforcements", GEVR_SET_TOGGLE, fastPositions, fastGet, fastSet, fastText, 0,
           "Reinforcements arrive sooner. In co-op it is the host's rule."),
    { .label = "Drop weapon", .tooltip = "Drop your held weapon with its loaded ammo for teammates in Co-op and Horde. Host's rule online.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_RULES, .where = GEVR_SET_BOTH, .def = NAN,
      .blocked = blockedDropWeapon, .cpositions = dropWeaponPositions, .cget = dropWeaponGet,
      .cset = dropWeaponSet, .ctext = dropWeaponText, .cdefault = 1, .shown = shownDropWeapon },
    TOGGLE(GEVR_SEC_RULES, "Ragdolls", VrRagdolls, "Bodies fall with physics. Each headset simulates its own."),
    { .label = "Dismemberment", .tooltip = "Strong hits can take limbs off a ragdoll.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .where = GEVR_SET_BOTH, .ivar = &VrDismemberment, .def = NAN, .blocked = blockedDismember },
    { .label = "  Damage needed", .tooltip = "How hard a hit must be to take a limb.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_RULES, .where = GEVR_SET_BOTH, .fvar = &VrDismemberDamage,
      .lo = 0.5f, .hi = 10.0f, .step = 0.5f, .scale = 1, .fmt = "%.1f", .def = 1.0f, .shown = shownDismember },
    { .label = "  Chance", .tooltip = "How often such a hit takes a limb.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_RULES, .where = GEVR_SET_BOTH, .ivar = &VrDismemberChance,
      .lo = 0, .hi = 100, .step = 5, .scale = 1, .fmt = "%.0f%%", .def = 40, .shown = shownDismember },
    { .label = "AI ally", .tooltip = "Natalya as a companion: GoldenEye solo, campaign co-op and Horde, one for the party. "
                                     "The host chooses; it applies from the next mission. Not in missions with their own Natalya.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER,
      .ivar = &VrAlly, .def = NAN, .blocked = blockedAlly },
    { .label = "Weapon", .tooltip = "The ally's gun.", .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER, .ivar = &VrAllyWeapon, .ivalues = s_ten,
      .names = s_allyGunNames, .count = 10, .def = NAN, .blocked = blockedAllyPart },
    { .label = "Aggression", .tooltip = "Cautious: engages alerted enemies nearby. Normal and aggressive: a wider range. "
                                        "Always stays close to Bond.", .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER, .ivar = &VrAllyAggression, .ivalues = s_three,
      .names = s_allyMoodNames, .count = 3, .def = NAN, .blocked = blockedAllyPart },
    { .label = "Damage", .tooltip = "How hard the ally's shots hit.", .kind = GEVR_SET_RANGE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER, .ivar = &VrAllyDamage,
      .lo = 25, .hi = 400, .step = 25, .scale = 1, .fmt = "%.0f%%", .def = 100, .blocked = blockedAllyPart },
    { .label = "Invincible", .tooltip = "Nothing hurts the ally.", .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER, .ivar = &VrAllyInvincible, .def = NAN,
      .blocked = blockedAllyPart },
    { .label = "Health", .tooltip = "How much the ally can take.", .kind = GEVR_SET_RANGE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_ALLY), .where = GEVR_SET_LAUNCHER, .ivar = &VrAllyHealth,
      .lo = 25, .hi = 1000, .step = 25, .scale = 1, .fmt = "%.0f%%", .def = 100, .blocked = blockedAllyHealth },

    /* Mods and fun */
    { .label = "Project Bean", .tooltip = "The XBLA remaster's models and textures, from your own files.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .def = NAN, .blocked = blockedBean,
      .cpositions = beanPositions, .cget = beanGet, .cset = beanSet, .ctext = beanText, .cdefault = -1 },
    { .label = "Bean HD fill", .tooltip = "Fills Bean's missing pictures from the HD pack.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .ivar = &VrBeanFillTextures, .def = NAN, .blocked = blockedBeanFill },
    { .label = "HD textures", .tooltip = "Turns the texture pack, or Bean's pictures, off and on for this session, to compare. "
                                         "The launcher's Mods page picks the pack.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .def = NAN, .shown = texpackShown,
      .cpositions = texpackPositions, .cget = texpackGet, .cset = texpackSet, .ctext = texpackText, .cdefault = 1 },
    /* the launcher's Mods tab draws these with their packs (vr_menus.cpp gevrModsPage) */
    { .label = "GoldenEye X", .tooltip = "GoldenEye X's guns, hands and reloads.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .ivar = &VrGexGuns, .def = NAN, .blocked = blockedGex },
    /* also a row of GoldenEye's Cheat Options page (front.c), the one cheat page; here for a
     * mission under way. The launcher's Cheats tab is gone. */
    { .label = "Gun size", .headset = 1, .tooltip = "Tiny or big guns, as the cheat.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .ivar = &VrGunSizeCheat,
      .ivalues = s_three, .names = s_gunSizeNames, .count = 3, .def = NAN },
    { .label = "Blood patch", .tooltip = "Shot guards spray the red blood sparks Rare left in the game (by Wreck), and leave blood on the walls and pools on the floor.",
      .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .ivar = &VrBloodPatch, .def = NAN },
    { .label = "Oddjob's hat", .tooltip = "Oddjob's hat in place of the throwing knife.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_MODS, .where = GEVR_SET_INGAME, .ivar = &VrOddjobHat, .def = NAN, .blocked = blockedHat },

    /* Multiplayer > Host > Fun: the host's, live online (applied when the round loads) */
#define FUN(lab, get, set, tip) \
    { .label = lab, .tooltip = tip, .kind = GEVR_SET_TOGGLE, .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_FUN), \
      .where = GEVR_SET_LAUNCHER, .def = NAN, .blocked = blockedHostRule, \
      .cpositions = twoPositions, .cget = get, .cset = set, .ctext = onOffText, .cdefault = 0 }
    FUN("DK mode", funDkGet, funDkSet, "Big heads, long arms."),
    FUN("Paintball", funPaintGet, funPaintSet, "Shots leave paint."),
    FUN("Line mode", funLineGet, funLineSet, "Bullets leave lines in the air."),
    FUN("No radar", funRadarGet, funRadarSet, "No radar on anyone's watch or screen."),
    FUN("No teleport", funTeleportGet, funTeleportSet, "Disables VR teleport movement for the match (stick walking is used instead)."),
#undef FUN
    { .label = "Hit immunity", .tooltip = "A hit is ignored for a while after the last: none, a quarter second, "
                                          "or GoldenEye's half second to a second.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_FUN), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .blocked = blockedHostRule, .cpositions = threePositions, .cget = immunityGet, .cset = immunitySet,
      .ctext = immunityText, .cdefault = 1 },
    { .label = "Gun size", .headset = 1, .tooltip = "Tiny or big guns for everyone in the match.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_FUN), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .blocked = blockedHostRule, .cpositions = threePositions, .cget = mpGunGet, .cset = mpGunSet,
      .ctext = mpGunText, .cdefault = 0 },

    /* Multiplayer > Audio */
    { .label = "Mute mic", .tooltip = "Mute your microphone; you still hear the others.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .cpositions = twoPositions, .cget = micGet, .cset = micSet, .ctext = onOffText, .cdefault = -1 },
    { .label = "Mute everyone", .tooltip = "Silence every other player's voice on this machine; they still hear you. "
                                           "The match's pause panel has it beside the players too.", .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .cpositions = twoPositions, .cget = muteOthersGet, .cset = muteOthersSet, .ctext = onOffText, .cdefault = 0 },
    { .label = "Talk", .tooltip = "Open mic: your mic sends whenever it hears you. Push to talk: only while you hold Talk: "
                                  "T, a pad's left stick click (rebind both in Controls), the touch screen's TALK, or in a "
                                  "headset your off hand at your mouth (Gestures). Toggle: press Talk to start, again to stop.",
      .kind = GEVR_SET_CHOICE, .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER,
      .def = NAN, .cpositions = threePositions, .cget = talkGet, .cset = talkSet, .ctext = talkText, .cdefault = 0 },
    /* Music and Sound effects here are also what the match's pause panel
     * shows (gevr_pause_widgets.h lists this section): players turn them down
     * mid-match. The Play tab has the same two settings for every game. */
    { .label = "Music", .tooltip = "The music's volume, solo and online (the watch's Music slider is the same).", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .cpositions = volumePositions, .cget = musicGet, .cset = musicSet, .ctext = percentText, .cdefault = 20 },
    { .label = "Sound effects", .tooltip = "Guns, steps and everything else but music and voices, solo and online.", .kind = GEVR_SET_RANGE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .fvar = &VrSfxVolume,
      .lo = 0, .hi = 1, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .def = 1.0f, .fset = setSfxVolume },
    { .label = "Menu sounds", .tooltip = MENU_SOUNDS_TIP, .kind = GEVR_SET_TOGGLE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .ivar = &VrMenuSounds, .def = NAN },
    { .label = "Voices", .tooltip = "The other players' voices.", .kind = GEVR_SET_RANGE, .section = GEVR_SEC_RULES,
      .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .fvar = &VrVoiceVolume,
      .lo = 0, .hi = 1, .step = 0.05f, .scale = 100, .fmt = "%.0f%%", .def = 1.0f },
    { .label = "Voice mode", .tooltip = "Proximity: opponents are full volume within 8 m and silent past 25 m. Couch: everyone at full volume. "
                                        "Teammates are always at full volume.", .kind = GEVR_SET_CHOICE,
      .section = GEVR_SEC_RULES, .lsection = L(GEVR_LSEC_MP_AUDIO), .where = GEVR_SET_LAUNCHER, .def = NAN,
      .blocked = blockedHostRule, .cpositions = twoPositions, .cget = voiceModeGet, .cset = voiceModeSet,
      .ctext = voiceModeText, .cdefault = -1 },
};

#define ROWS ((int)(sizeof(s_rows) / sizeof(s_rows[0])))

static const char *const s_sections[GEVR_SEC_COUNT] = {
    "Comfort", "Controls", "Gestures", "Weapons", "Display", "Graphics", "Rules", "Mods/Fun", "Audio",
};

static const Row *row(int id) { return id >= 0 && id < ROWS ? &s_rows[id] : NULL; }

/* The launcher's place for a section's rows, where a row names none */
static const int s_launcherOf[GEVR_SEC_COUNT] = {
    GEVR_LSEC_COMFORT_DISPLAY, GEVR_LSEC_HANDS, GEVR_LSEC_GESTURES, GEVR_LSEC_THROWING,
    GEVR_LSEC_COMFORT_DISPLAY, GEVR_LSEC_GRAPHICS, GEVR_LSEC_RULES, GEVR_LSEC_MODS, GEVR_LSEC_PLAY,
};
static int launcherSection(const Row *r) { return r->lsection ? r->lsection - 1 : s_launcherOf[r->section]; }

static unsigned s_ctxOverride = 0;

unsigned gevrSettingsContext(void)
{
    if (s_ctxOverride) return s_ctxOverride;
#if defined(GEVR_TVOS)
    return GEVR_CTX_APPLE_TV;
#elif defined(GEVR_IOS)
    return GEVR_CTX_APPLE;
#elif defined(GEVR_MOBILE)
    return GEVR_CTX_MOBILE;
#elif defined(GEVR_PC_FLAT) || defined(GEVR_FLAT)
    return GEVR_CTX_PC_FLAT;
#elif defined(GEVR_PCVR)
    return GEVR_CTX_PC_VR;
#else
    return GEVR_CTX_QUEST;
#endif
}

void gevrSettingsSetContextOverride(unsigned ctx)
{
    s_ctxOverride = ctx;
}

static unsigned rowContexts(const Row *r)
{
    if (!r) return 0;
    if (r->pcflat) return GEVR_CTX_PC_FLAT;
    if (r->headset || r->section == GEVR_SEC_GESTURES) return GEVR_CTX_VR;
    if (r->flat) return GEVR_CTX_TOUCH;
    if (r->pad || r->flatgame) return GEVR_CTX_FLAT;
    return GEVR_CTX_ALL_LAUNCHER;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* a range's steps */
static int rangeSteps(const Row *r)
{
    int n = (int)floorf((r->hi - r->lo) / r->step + 0.5f);
    return n < 0 ? 0 : n;
}

static float rangeValue(const Row *r, int i) { return r->lo + (float)i * r->step; }

int gevrSettingCount(void) { return ROWS; }

int gevrSettingInfo(int id, GevrSettingInfo *out)
{
    const Row *r = row(id);
    if (!r || !out) return 0;
    out->label = r->label;
    out->tooltip = r->tooltip;
    out->kind = r->kind;
    out->section = r->section;
    out->launcherSection = launcherSection(r);
    out->where = r->where;
    return 1;
}

int gevrSettingShown(int id)
{
    const Row *r = row(id);
    if (!r) return 0;
    if ((rowContexts(r) & gevrSettingsContext()) == 0) return 0;
    return !r->shown || r->shown();
}

int gevrSettingPositions(int id)
{
    const Row *r = row(id);
    if (!r) return 0;
    if (r->cpositions) return r->cpositions();
    switch (r->kind) {
        case GEVR_SET_TOGGLE: return 2;
        case GEVR_SET_CHOICE: return r->count;
        default:              return rangeSteps(r) + 1;
    }
}

int gevrSettingIndex(int id)
{
    const Row *r = row(id);
    int i;
    if (!r) return 0;
    if (r->cget) return r->cget();
    switch (r->kind) {
        case GEVR_SET_TOGGLE:
            if (r->forced && r->forced()) return 1;
            return r->ivar && *r->ivar ? 1 : 0;
        case GEVR_SET_CHOICE:
            /* the value it holds, else the first at or above it (options.c's walk), else the last */
            for (i = 0; i < r->count; i++) {
                if (r->ivalues[i] >= *r->ivar) return i;
            }
            return r->count - 1;
        default: {
            float v = r->fvar ? *r->fvar : (float)*r->ivar;
            return clampi((int)floorf((v - r->lo) / r->step + 0.5f), 0, rangeSteps(r));
        }
    }
}

int gevrSettingDefault(int id)
{
    const Row *r = row(id);
    if (!r) return -1;
    if (r->cpositions) return r->cdefault;
    if (r->kind == GEVR_SET_RANGE && !isnan(r->def)) {
        return clampi((int)floorf((r->def - r->lo) / r->step + 0.5f), 0, rangeSteps(r));
    }
    return -1;
}

/* The value set and applied, not saved */
static void settingApply(int id, int index)
{
    const Row *r = row(id);
    index = clampi(index, 0, gevrSettingPositions(id) - 1);
    if (r->cset) {
        r->cset(index);
    } else if (r->kind == GEVR_SET_TOGGLE) {
        *r->ivar = index;
    } else if (r->kind == GEVR_SET_CHOICE) {
        *r->ivar = r->ivalues[index];
    } else {
        float v = rangeValue(r, index);
        if (r->fset) r->fset(v);
        else if (r->fvar) *r->fvar = v;
        else *r->ivar = (int)floorf(v + 0.5f);
    }
    if (r->after) r->after();
}

void gevrSettingSet(int id, int index)
{
    if (!row(id) || gevrSettingBlocked(id)) return;
    settingApply(id, index);
    vrSettingsSave();
}

/*
 * The built-in positions, read before goldeneye-vr.ini is (vr_settings.cpp
 * vrSettingsLoad): the default of a toggle or choice the table names none for.
 */
static int s_builtIn[ROWS];
static int s_builtInRead;

void gevrSettingsReadBuiltIn(void)
{
    int id;
    if (s_builtInRead) return;
    for (id = 0; id < ROWS; id++) s_builtIn[id] = gevrSettingIndex(id);
    s_builtInRead = 1;
}

/* #269 #10: every row back to its default (Reset's, else the built-in value),
 * then one save. Rows that can't change now (online, the host's) keep theirs. */
int gevrSettingResetAll(void)
{
    int id, changed = 0;
    for (id = 0; id < ROWS; id++) {
        const int named = gevrSettingDefault(id);
        const int def = named >= 0 ? named : s_builtInRead ? s_builtIn[id] : -1;
        if (def < 0 || gevrSettingBlocked(id) || gevrSettingIndex(id) == def) continue;
        settingApply(id, def);
        changed++;
    }
    if (changed) vrSettingsSave();
    return changed;
}

void gevrSettingStep(int id, int dir)
{
    int n = gevrSettingPositions(id), i = gevrSettingIndex(id);
    if (n <= 0) return;
    if (dir == 2) i = i >= n - 1 ? 0 : i + 1;   /* A: the next value, wrapping */
    else i = clampi(i + dir, 0, n - 1);
    gevrSettingSet(id, i);
}

void gevrSettingText(int id, int index, char *buf, int size)
{
    const Row *r = row(id);
    if (!buf || size <= 0) return;
    buf[0] = '\0';
    if (!r) return;
    if (index < 0) index = gevrSettingIndex(id);
    if (r->ctext) {
        r->ctext(index, buf, size);
        return;
    }
    switch (r->kind) {
        case GEVR_SET_TOGGLE:
            snprintf(buf, size, "%s", index ? (r->on ? r->on : "On") : (r->off ? r->off : "Off"));
            break;
        case GEVR_SET_CHOICE:
            snprintf(buf, size, "%s", r->names[clampi(index, 0, r->count - 1)]);
            break;
        default: {
            float v = rangeValue(r, index);
            if (r->zero && fabsf(v) < r->step * 0.5f) snprintf(buf, size, "%s", r->zero);
            else snprintf(buf, size, r->fmt, v * r->scale);
            if (!isnan(r->def) && fabsf(v - r->def) < r->step * 0.5f && (int)strlen(buf) + 11 < size) {
                strcat(buf, " (default)");
            }
            break;
        }
    }
}

const char *gevrSettingBlocked(int id)
{
    const Row *r = row(id);
    if (!r) return "";
    if (r->blocked) return r->blocked();
    if (r->cpositions == movePositions) return blockedMove();
    if (r->cpositions == fastPositions) return blockedFast();
    return NULL;
}

const char *gevrSettingWarning(int id)
{
    const Row *r = row(id);
    return r && r->warning ? r->warning() : NULL;
}

int gevrSettingSectionCount(void) { return GEVR_SEC_COUNT; }

const char *gevrSettingSectionName(int section)
{
    return section >= 0 && section < GEVR_SEC_COUNT ? s_sections[section] : "";
}

int gevrSettingSectionRows(int section, unsigned where, int *ids, int max)
{
    int n = 0, id;
    for (id = 0; id < ROWS; id++) {
        const int place = where == GEVR_SET_LAUNCHER ? launcherSection(&s_rows[id]) : s_rows[id].section;
        if (place != section || !(s_rows[id].where & where) || !gevrSettingShown(id)) continue;
        if (ids && n < max) ids[n] = id;
        n++;
    }
    return n;
}
