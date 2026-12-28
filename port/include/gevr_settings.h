/*
 * The settings table (docs/launcher-unify.md): every VR setting defined once,
 * read by the in-game screen (port/vr/vr_pause_menu.cpp, gevr_panel_ui.h) and,
 * from phase 2, by the launcher. Plain C, so the game's C files, the port's
 * and the C++ launcher share it. port/src/gevr_settings.c holds the rows.
 *
 * A row has positions 0..n-1: a toggle's 0 off and 1 on, a choice's values in
 * order, a range's steps from its low end. Text, setting and stepping go
 * through the position, so a stepper, a checkbox, a dropdown and a slider all
 * read and write the same thing. Setting a row applies it and saves
 * goldeneye-vr.ini at once.
 */
#ifndef GEVR_SETTINGS_H
#define GEVR_SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GEVR_SET_TOGGLE,   /* a checkbox: 0 off, 1 on */
    GEVR_SET_CHOICE,   /* a few named values: a dropdown */
    GEVR_SET_RANGE     /* ordered steps: a slider */
};

/* The sections, in the in-game screen's tab order */
enum {
    GEVR_SEC_COMFORT,
    GEVR_SEC_CONTROLS,
    GEVR_SEC_GESTURES,
    GEVR_SEC_WEAPONS,
    GEVR_SEC_DISPLAY,
    GEVR_SEC_GRAPHICS,     /* Refresh, Resolution, Anti-aliasing, filtering: as the launcher's Comfort & display > Graphics */
    GEVR_SEC_RULES,
    GEVR_SEC_MODS,
    GEVR_SEC_AUDIO,        /* the volumes: the Play tab's in the launcher */
    GEVR_SEC_COUNT
};

/* Context visibility flags shared by launcher tabs, sub-tabs and settings rows */
#define GEVR_CTX_PC_FLAT      (1u << 0)  /* PC flat window */
#define GEVR_CTX_PC_VR        (1u << 1)  /* PC VR headset (OpenXR) */
#define GEVR_CTX_QUEST        (1u << 2)  /* Quest / standalone Android VR */
#define GEVR_CTX_MOBILE       (1u << 3)  /* Android phone / tablet flat */
#define GEVR_CTX_APPLE        (1u << 4)  /* iOS / visionOS flat (touch + gyro) */
#define GEVR_CTX_APPLE_TV     (1u << 5)  /* tvOS flat (remote / pad, no touch/gyro) */
#define GEVR_CTX_PAUSE        (1u << 6)  /* In-game pause / solo panel */

#define GEVR_CTX_VR           (GEVR_CTX_PC_VR | GEVR_CTX_QUEST)
#define GEVR_CTX_TOUCH        (GEVR_CTX_MOBILE | GEVR_CTX_APPLE)
#define GEVR_CTX_FLAT         (GEVR_CTX_PC_FLAT | GEVR_CTX_MOBILE | GEVR_CTX_APPLE | GEVR_CTX_APPLE_TV)
#define GEVR_CTX_ALL_LAUNCHER (GEVR_CTX_VR | GEVR_CTX_FLAT)
#define GEVR_CTX_ALL          (GEVR_CTX_ALL_LAUNCHER | GEVR_CTX_PAUSE)

/* Active build context (or test override when non-zero) */
unsigned gevrSettingsContext(void);
void gevrSettingsSetContextOverride(unsigned ctx);

/* The launcher's places for them: its tabs and sub-tabs (docs/launcher-unify.md) */
enum {
    GEVR_LSEC_PLAY,
    GEVR_LSEC_HANDS,           /* Controls > Hands (VR) */
    GEVR_LSEC_GESTURES,        /* Controls > Gestures (VR) */
    GEVR_LSEC_THROWING,        /* Controls > Throwing (VR) */
    GEVR_LSEC_LOOK,            /* Controls > Look (VR + flat) */
    GEVR_LSEC_COMFORT_DISPLAY, /* Comfort & display (VR + flat) */
    GEVR_LSEC_COMFORT = GEVR_LSEC_COMFORT_DISPLAY,
    GEVR_LSEC_RULES,           /* Game > Game rules */
    GEVR_LSEC_ALLY,            /* Game > AI ally */
    GEVR_LSEC_CHEATS,          /* none: was Game > Cheats (the game's Cheat Options page now); kept for the numbers */
    GEVR_LSEC_MODS,
    GEVR_LSEC_MP_FUN,          /* Online > Host > Fun: the host's, live online */
    GEVR_LSEC_MP_AUDIO,        /* Online > Audio */
    GEVR_LSEC_GRAPHICS,        /* Comfort & display > Graphics (VR + flat) */
    GEVR_LSEC_MR,              /* Comfort & display > Mixed reality (VR) */
    GEVR_LSEC_COUNT
};

/* Where a row shows */
#define GEVR_SET_INGAME   1u   /* the in-game screen */
#define GEVR_SET_LAUNCHER 2u   /* the launcher (phase 2) */
#define GEVR_SET_BOTH     (GEVR_SET_INGAME | GEVR_SET_LAUNCHER)

typedef struct GevrSettingInfo {
    const char *label;
    const char *tooltip;   /* may be NULL */
    int kind;              /* GEVR_SET_* */
    int section;           /* GEVR_SEC_*: the in-game screen's tab */
    int launcherSection;   /* GEVR_LSEC_*: the launcher's tab or sub-tab */
    unsigned where;        /* GEVR_SET_INGAME, GEVR_SET_LAUNCHER */
} GevrSettingInfo;

int gevrSettingCount(void);
int gevrSettingInfo(int id, GevrSettingInfo *out);
/* Shown now: rows that only matter while another is on (third person's
 * camera, dismemberment's thresholds) hide while it is off. */
int gevrSettingShown(int id);
int gevrSettingPositions(int id);
int gevrSettingIndex(int id);
/* The default position (Reset), or -1 when the row has none. */
int gevrSettingDefault(int id);
/* Clamped; applies (the display rate, the screen, the host's rule online) and saves. */
void gevrSettingSet(int id, int index);
/* Every row that has a default back to it (Reset all settings), saved once;
 * the rows changed. */
int gevrSettingResetAll(void);
/* vrSettingsLoad, before reading the file: each row's built-in value, the
 * default Reset all settings gives a row that has no Reset of its own. */
void gevrSettingsReadBuiltIn(void);
/* dir -1 or +1 one position (clamped), 2 the next (wrapping): the stepper's. */
void gevrSettingStep(int id, int dir);
/* index < 0: the current value as it should read (online: the host's). */
void gevrSettingText(int id, int index, char *buf, int size);
/* Why it can't be changed now ("Needs GoldenEye X", "Host's choice"), or NULL. */
const char *gevrSettingBlocked(int id);
/* What the value set now can cost ("...can make the game stutter"), or NULL:
 * the UI tints the value and says it (Resolution above 1x, anisotropy above 2x). */
const char *gevrSettingWarning(int id);

int gevrSettingSectionCount(void);
const char *gevrSettingSectionName(int section);
/* The section's rows shown now in `where`, in order: their ids into ids[max].
 * GEVR_SET_LAUNCHER takes a GEVR_LSEC_* section, GEVR_SET_INGAME a GEVR_SEC_*. */
int gevrSettingSectionRows(int section, unsigned where, int *ids, int max);

/* Each headset's graphics defaults, what Refresh, Resolution and Anisotropic filtering
 * mean at Auto (gevr_settings.c), by the class of headset (vr_openxr.cpp vr_headset_class) */
enum { GEVR_HMD_OTHER, GEVR_HMD_QUEST2, GEVR_HMD_QUEST3, GEVR_HMD_PC };
int gevrAutoRefreshHz(void);       /* the rate Auto asks for, 0 none (the runtime's) */
int gevrWantedRefreshHz(void);     /* the rate chosen (0 Auto), held to 120 Hz on a standalone headset with Bean */
const char *gevrRefreshWarning(void);   /* what the chosen rate costs with Bean on, NULL when nothing */
float gevrAutoRenderScale(void);   /* Resolution's Auto at the next start, 0 the game config's */
int gevrAutoAniso(void);           /* Anisotropic filtering's Auto: 2, 4 or 16 */

#ifdef __cplusplus
}
#endif

#endif
