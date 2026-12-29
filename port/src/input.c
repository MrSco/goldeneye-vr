#ifdef GEVR
#include "net_game.h"
#include "net_coop.h"
#include "../vr/gevr_pause_menu.h"
#include "../vr/gevr_pause_input.h"
#include "gevr_reload_input.h"
#include "gevr_drop.h"         /* #409: the Grip+B/Y drop hold */
#include "gevr_watch_status.h"
#include "gevr_scope.h"
#include "gevr_gexweapon.h"
#include "gevr_bodyslot.h"
#include "gevr_companion.h"   /* the Apple Watch's Action Button (inputCompanionStart) */
#endif
#include "gevr_spectator.h"
#ifdef GEVR_FLAT
#include "gevr_flat_diorama.h"
#endif
#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <SDL.h>
#include <PR/ultratypes.h>
#include <PR/os.h>
#include "platform.h"
#include "input.h"
#include "video.h"
#include "config.h"
#include "utils.h"
#include "system.h"
#include "fs.h"

#include "../vr/vr_openxr.h"
#include "../vr/vr_input.h"
#include "../vr/vr_screen.h"
#include "../vr/vr_haptics.h"
#include <math.h>

#include <gun.h>
#include <player.h>
#include <options.h>
#include <boss.h>
#include <lv.h>
#include "net/net_core.h"
#include "gevr_log.h"

void gevrMenuActivity(void);   /* front.c: the player did something; the attract timeout starts again */

#ifdef ANDROID
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#else
#define LOGI(...) printf(__VA_ARGS__)
#endif

extern void gevrPlayerLayout(u32 *size, u32 *pausestate); // bondview2.c

/* Crouch toggle per player (left stick click / crouch key); bondview2.c applies it. */
static s32 gevrCrouchToggle[MAX_PLAYER_COUNT];

/* The touch RELOAD is held: its B reloads and never activates (lv.c), as
 * Midas's reload-only flag. 0 everywhere else. */
static s32 gevrReloadOnly = 0;
int gevrReloadOnlyHeld(void) { return gevrReloadOnly; }

#ifdef GEVR_FLAT
/* port/flat/window/flat_touch.cpp: the on-screen controls */
enum { TOUCH_FIRE = 1, TOUCH_AIM = 2, TOUCH_USE = 4, TOUCH_RELOAD = 8, TOUCH_CROUCH = 16,
       TOUCH_WEAPON = 32, TOUCH_START = 64, TOUCH_DROP = 256 };
extern unsigned flatTouchPoll(int menu, int pointMenu, float *sx, float *sy);
extern int flatTouchTakeCrouch(void);
extern int flatTouchTakePanel(void);
extern int flatTouchTakeLookDeg(float *yaw, float *pitch);
extern int flatTouchTalkHeld(void);
extern void flatTouchScreen(int screen);
extern MENU get_currentmenu(void);   /* front.c */
#endif

/*
 * Stereo gameplay (bondview2.c gevrStereoFrame): the right stick turns the
 * body instead of reaching the game (Perfect Dark VR's joy_for_vr), and both
 * stick clicks recentre (GEVR PC's GETV_XR_RECENTER_CHORD).
 */
extern s32 g_gevrStereo;          /* bondview2.c: this frame is stereo */
extern s32 gevrMenuPanelIsOpen(s32 slot);
extern s32 gevrMenuPanelCancel(s32 slot);   /* mpmenu.c: leaves a game screen in a match (Select Character...) */
extern s32 gevrMpOptionsStartPressed(s32 slot);   /* mpmenu.c: a deathmatch warmup's START opens the Multiplayer Options folder */
extern s32 gevrMpOptionsIsOpen(s32 slot);
extern s32 gevrInMatchLobby(void);   /* mpmenu.c: the pre-match lobby on the title stage (docs/match-lobby.md) */
extern s32 gevrPauseFaceUp(s32 slot);   /* mpmenu.c: GoldenEye's pause page, before the pause window (flat, one player online) */
extern void gevrMpOptionsQueueStart(s32 slot);   /* mpmenu.c: the folder's START tab, for a START taken here */

#ifdef GEVR_FLAT   /* a PC window, a phone: the pads' START (the headset's Menu: below) */
/*
 * Horde online: a pad's START is not the campaign watch, which has nothing
 * for a Horde run. It opens the seat's own Multiplayer Options folder
 * (mpmenu.c) in the run's setup break, and with a split screen at any time,
 * in the player's own view; one player's START in a run is the pause window,
 * as the headset's Menu is (its Match tab: Retry Horde). With the folder up
 * START is its START tab (START WAVE); over a game screen it leaves it.
 * Co-op keeps its watch. The seat's START never reaches the game. A new
 * seat's first START is the one that dropped it in (its Select Character is
 * up): not a press here.
 */
extern int gevrNetSlotIsLocalHuman(int slot);
static void inputHordeStart(s32 slot, OSContPad *npad)
{
    static int was[MAX_PLAYER_COUNT];
    static int seated[MAX_PLAYER_COUNT];
    const int start = (npad->button & START_BUTTON) != 0;
    struct player *pl;

    for (s32 i = 0; i < MAX_PLAYER_COUNT; ++i) {
        if (!gevrNetSlotIsLocalHuman(i)) seated[i] = 0;
    }
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    pl = g_playerPointers[slot];
    if (!seated[slot]) {
        seated[slot] = 1;
        was[slot] = 1;   /* held from the drop-in: an edge only once it is let go */
    }
    if (!netIsActive() || !netHordeActive() || pl == NULL) {
        was[slot] = start;
        return;
    }
    if (start && !was[slot]) {
        if (gevrMpOptionsIsOpen(slot)) gevrMpOptionsQueueStart(slot);
        else if (gevrMenuPanelCancel(slot)) pl->mpmenuon = 0;
        else if (!pl->mpmenuon && gevrMpOptionsStartPressed(slot)) {}
        else if (slot == netGetLocalSlot()) pl->mpmenuon = !pl->mpmenuon;   /* the pause window */
        else pl->mpmenuon = 0;
    }
    npad->button &= ~START_BUTTON;
    was[slot] = start;
}
#endif
extern s32 gevrScopeZoomStick(void);  /* bondview2.c: aiming the sniper, this stick zooms */
extern s32 gevrTeleportTakesStick(void);   /* gevr_teleport.c: the move stick aims a jump */
extern s32 gevrStereoWatchItem(s32 item);  /* bondview2.c: the watch laser, the detonator, the watch gadgets (#31) */
extern int gevrVrScreenMode;      /* gfx_pc.cpp: this frame is on the virtual screen */
extern int VrPlayMode;            /* vr_settings: 1 = stereo gameplay */
extern void vrSettingsSave(void);
extern void gevrBeanToggle(void);
extern int gevrBeanIsEnabled(void);
extern int gevrVrWatchGesture(void); /* vr_input.cpp */
extern s32 g_gevrWatchGesturePending; /* bondview2.c */
extern s32 gevrStereoWatchGrip(void);    /* bondview2.c: the gun hand holds the watch (#31) */
extern s32 gevrStereoTwoHandGun(void);
extern s32 gevrStereoTwoHandSupportCtrl(void);
extern s32 gevrStereoTwoHandGrip(void);  /* bondview2.c: the off hand holds the gun (#35) */
extern int VrGunFitArmed;                 /* vr_input.cpp: launcher "Gun fit..." */
extern float VrGunOffX, VrGunOffY, VrGunOffZ;   /* vr_settings_defaults.c: the gun's trim in the hand, cm */
extern s32 gevrGunFitAvailable(void);     /* bondview2.c: a gun in hand, in a level, in stereo */
extern s32 gevrGadgetFitItem(void);       /* bondview2.c: the gadget in the gun hand, or -1 */
extern void gevrGadgetFitBegin(void);
extern void gevrGadgetFitNudge(s32 item, f32 left, f32 up, f32 fwd, f32 rx, f32 ry, f32 rz, f32 dscale);
extern void gevrGadgetFitEnd(s32 keep);
int gevrGunFitActive;                     /* bondview2.c draws the readout while it is set */
extern float VrGripTrim[2][6];            /* vr_settings_defaults.c: the two-handed hold's hand (#35) */
extern float VrGexGunOff[3];              /* vr_settings_defaults.c: the two for GoldenEye X's models */
extern float VrGexGripTrim[2][6];
extern s32 gevrGexHeld(s32 hand);         /* gun.c: the hand's gun is a GoldenEye X model */
extern s32 gevrScopeFitIndex(void);       /* bondview2.c: the gun hand's scope in VrScopeFit, or -1 */
int gevrScopeFitting;                     /* Gun fit is moving the gun's scope (X), for bondview2.c */
int gevrReloadFitting;                    /* Gun fit is setting Hand reload's places (X), for bondview2.c */
int gevrOffHandFitting;                   /* Gun fit is moving GE-X's off hand (X), for bondview2.c */
int gevrHeldMagFitting;                   /* Gun fit moves the magazine independently of the hand */
int gevrInstalledMagFitting;                /* visible magazine in the gun, independently of reload targets */
int gevrWellFitting;                      /* Gun fit moves the magazine-well insertion target */
extern int gevrMuzzleFitting;                 /* Gun fit is moving barrel tip (X), for bondview2.c */
extern int gevrGunHandFitting;                /* Gun fit is moving GE-X's own gun hand on the gun (X) */
extern s32 gevrReloadFitAvailable(void);  /* bondview2.c */
extern void gevrReloadFitSetGrab(void);
extern void gevrReloadFitSetBelt(void);
extern s32 gevrGexMagState(s32 hand, f32 off[3]);
extern float VrReloadGrab[2][3], VrReloadBelt[3], VrGexHeldMag[3], VrGexWatch[4], VrGexForeHold[3];   /* vr_settings_defaults.c */
extern float VrBeanGunOff[3], VrBeanGripTrim[2][6], VrBeanReloadGrab[3];   /* and Bean's models' own */
extern float VrGexOffRot[3];   /* vr_settings_defaults.c: GE-X's off hand's turn */
extern float VrMuzzleTrim[2][GEVR_MAX_WEAPONS][3];
extern float VrGexPp7Grab[3], VrGexPp7Support[3];
extern float VrGexPp7SupportRot[3];
extern float *gevrGexSupportFit(s32 item);
extern float VrGexPp7GunOff[3];
extern float *gevrGexGunFit(s32 item);
extern float VrGexKf7MagOff[3], VrGexPp7MagOff[3];
extern float *gevrGexHeldMagFit(s32 item);
extern float VrGexKf7WellOff[3], VrGexPp7WellOff[3];
extern float *gevrGexWellFit(s32 item);
extern float *gevrBeanMagFit(s32 item, s32 which);   /* gun.c: a Bean gun's held magazine (0; 2 in the primary hand) and well (1) */
extern s32 gevrBeanMagFitAvailable(void);            /* bondview2.c */
extern int gevrReloadSupportGun(void);               /* bondview2.c: the hand whose gun reloads by hand */
extern float VrBeanMagFits[64][3][3];
extern void gevrReloadFitSetWell(void);
extern int VrGexGuns;                     /* vr_settings_defaults.c: GoldenEye X's models */
extern int VrManualReloading;
extern s32 gevrGexMineDetonates(void);    /* gun.c: GE-X's remote mines, detonated from the watch */
#include "gevr_bodyslot.h"
extern float VrBodySlotFit[GEVR_BODY_SLOTS][3];   /* vr_settings_defaults.c */
/* src/game/gevr_bodyslots.c: Gun fit's Slots mode */
extern int gevrBodySlotFitting;
extern s32 gevrBodySlotFitAvailable(void);
extern void gevrBodySlotFitPick(int dir);
extern void gevrBodySlotFitSet(int ctrl);
extern void gevrBodySlotFitReset(void);
extern void gevrGexDetonateRequest(void);

/* Gun fit's values as last saved, which B goes back to: every model's set */
static struct {
    float gun[3], gexGun[3], grip[2][6], gexGrip[2][6], scope[2][GEVR_SCOPE_FITS][4];
    float beanGun[3], beanGrip[2][6], beanReloadGrab[3], beanScope[GEVR_SCOPE_FITS][4];
    float beanMuzzle[GEVR_MAX_WEAPONS][3];
    float rack[3][64][3];          /* hand reload's rack places (gevr_rack.h) */
    float reloadGrab[2][3], reloadBelt[3], gexHeld[3], gexWatch[4], gexFore[3], gexOffRot[3];
    float muzzle[2][GEVR_MAX_WEAPONS][3];
    float pp7Grab[3], pp7Support[3], pp7Gun[3];
    float kf7Mag[3], pp7Mag[3];
    float pp7SupportRot[3];
    float kf7Well[3], pp7Well[3];
    float weaponFits[64][10][3];   /* GEVR_GEX_FIT_COMPONENTS, checked below */
    float beanMagFits[64][3][3];   /* Bean guns' magazines (gun.c gevrBeanMagFit) */
    float batFit[9][3];            /* the rifle butt as a bat (gevr_gexweapon.h) */
    float bodySlots[GEVR_BODY_SLOTS][3];
    float gunPer[2][GEVR_MAX_WEAPONS][3], gripPer[2][GEVR_MAX_WEAPONS][6];   /* each gun's own (gevr_scope.h) */
    unsigned char gunPerSet[2][GEVR_MAX_WEAPONS], gripPerSet[2][GEVR_MAX_WEAPONS];
} s_gunFitSaved;
_Static_assert(sizeof(s_gunFitSaved.weaponFits) == sizeof(VrGexWeaponFits), "fit snapshot matches the fits");
_Static_assert(sizeof(s_gunFitSaved.beanMagFits) == sizeof(VrBeanMagFits), "fit snapshot matches Bean's magazine fits");
/* it was [3][3] under a five-row copy: an undo took the off hand's two rows from the body slots after it */
_Static_assert(sizeof(s_gunFitSaved.batFit) == sizeof(VrGexBatFit), "fit snapshot matches the bat's fits");

static void gevrGunFitSaved(bool restore)
{
    if (restore) {
        memcpy(VrGexWeaponFits, s_gunFitSaved.weaponFits, sizeof(VrGexWeaponFits));
        memcpy(VrBeanMagFits, s_gunFitSaved.beanMagFits, sizeof(VrBeanMagFits));
        memcpy(VrGexBatFit, s_gunFitSaved.batFit, sizeof(VrGexBatFit));
        VrGunOffX = s_gunFitSaved.gun[0];
        VrGunOffY = s_gunFitSaved.gun[1];
        VrGunOffZ = s_gunFitSaved.gun[2];
        memcpy(VrGexGunOff, s_gunFitSaved.gexGun, sizeof(VrGexGunOff));
        memcpy(VrGripTrim, s_gunFitSaved.grip, sizeof(VrGripTrim));
        memcpy(VrGexGripTrim, s_gunFitSaved.gexGrip, sizeof(VrGexGripTrim));
        memcpy(VrScopeFit, s_gunFitSaved.scope, sizeof(VrScopeFit));
        memcpy(VrReloadGrab, s_gunFitSaved.reloadGrab, sizeof(VrReloadGrab));
        memcpy(VrReloadBelt, s_gunFitSaved.reloadBelt, sizeof(VrReloadBelt));
        memcpy(VrGexHeldMag, s_gunFitSaved.gexHeld, sizeof(VrGexHeldMag));
        memcpy(VrGexWatch, s_gunFitSaved.gexWatch, sizeof(VrGexWatch));
        memcpy(VrGexOffRot, s_gunFitSaved.gexOffRot, sizeof(VrGexOffRot));
        memcpy(VrGexForeHold, s_gunFitSaved.gexFore, sizeof(VrGexForeHold));
        memcpy(VrMuzzleTrim, s_gunFitSaved.muzzle, sizeof(VrMuzzleTrim));
        memcpy(VrGexPp7Grab, s_gunFitSaved.pp7Grab, sizeof(VrGexPp7Grab));
        memcpy(VrGexPp7Support, s_gunFitSaved.pp7Support, sizeof(VrGexPp7Support));
        memcpy(VrGexPp7GunOff, s_gunFitSaved.pp7Gun, sizeof(VrGexPp7GunOff));
        memcpy(VrGexKf7MagOff, s_gunFitSaved.kf7Mag, sizeof(VrGexKf7MagOff));
        memcpy(VrGexPp7MagOff, s_gunFitSaved.pp7Mag, sizeof(VrGexPp7MagOff));
        memcpy(VrGexPp7SupportRot, s_gunFitSaved.pp7SupportRot, sizeof(VrGexPp7SupportRot));
        memcpy(VrGexKf7WellOff, s_gunFitSaved.kf7Well, sizeof(VrGexKf7WellOff));
        memcpy(VrGexPp7WellOff, s_gunFitSaved.pp7Well, sizeof(VrGexPp7WellOff));
        memcpy(VrBodySlotFit, s_gunFitSaved.bodySlots, sizeof(VrBodySlotFit));
        memcpy(VrBeanGunOff, s_gunFitSaved.beanGun, sizeof(VrBeanGunOff));
        memcpy(VrBeanGripTrim, s_gunFitSaved.beanGrip, sizeof(VrBeanGripTrim));
        memcpy(VrBeanReloadGrab, s_gunFitSaved.beanReloadGrab, sizeof(VrBeanReloadGrab));
        memcpy(VrBeanScopeFit, s_gunFitSaved.beanScope, sizeof(VrBeanScopeFit));
        memcpy(VrBeanMuzzleTrim, s_gunFitSaved.beanMuzzle, sizeof(VrBeanMuzzleTrim));
        memcpy(VrRackFit, s_gunFitSaved.rack, sizeof(VrRackFit));
        memcpy(VrGunOffPer, s_gunFitSaved.gunPer, sizeof(VrGunOffPer));
        memcpy(VrGripTrimPer, s_gunFitSaved.gripPer, sizeof(VrGripTrimPer));
        memcpy(VrGunOffPerSet, s_gunFitSaved.gunPerSet, sizeof(VrGunOffPerSet));
        memcpy(VrGripTrimPerSet, s_gunFitSaved.gripPerSet, sizeof(VrGripTrimPerSet));
    } else {
        memcpy(s_gunFitSaved.weaponFits, VrGexWeaponFits, sizeof(VrGexWeaponFits));
        memcpy(s_gunFitSaved.beanMagFits, VrBeanMagFits, sizeof(VrBeanMagFits));
        memcpy(s_gunFitSaved.batFit, VrGexBatFit, sizeof(VrGexBatFit));
        s_gunFitSaved.gun[0] = VrGunOffX;
        s_gunFitSaved.gun[1] = VrGunOffY;
        s_gunFitSaved.gun[2] = VrGunOffZ;
        memcpy(s_gunFitSaved.gexGun, VrGexGunOff, sizeof(VrGexGunOff));
        memcpy(s_gunFitSaved.grip, VrGripTrim, sizeof(VrGripTrim));
        memcpy(s_gunFitSaved.gexGrip, VrGexGripTrim, sizeof(VrGexGripTrim));
        memcpy(s_gunFitSaved.scope, VrScopeFit, sizeof(VrScopeFit));
        memcpy(s_gunFitSaved.reloadGrab, VrReloadGrab, sizeof(VrReloadGrab));
        memcpy(s_gunFitSaved.reloadBelt, VrReloadBelt, sizeof(VrReloadBelt));
        memcpy(s_gunFitSaved.gexHeld, VrGexHeldMag, sizeof(VrGexHeldMag));
        memcpy(s_gunFitSaved.gexWatch, VrGexWatch, sizeof(VrGexWatch));
        memcpy(s_gunFitSaved.gexOffRot, VrGexOffRot, sizeof(VrGexOffRot));
        memcpy(s_gunFitSaved.gexFore, VrGexForeHold, sizeof(VrGexForeHold));
        memcpy(s_gunFitSaved.muzzle, VrMuzzleTrim, sizeof(VrMuzzleTrim));
        memcpy(s_gunFitSaved.pp7Grab, VrGexPp7Grab, sizeof(VrGexPp7Grab));
        memcpy(s_gunFitSaved.pp7Support, VrGexPp7Support, sizeof(VrGexPp7Support));
        memcpy(s_gunFitSaved.pp7Gun, VrGexPp7GunOff, sizeof(VrGexPp7GunOff));
        memcpy(s_gunFitSaved.kf7Mag, VrGexKf7MagOff, sizeof(VrGexKf7MagOff));
        memcpy(s_gunFitSaved.pp7Mag, VrGexPp7MagOff, sizeof(VrGexPp7MagOff));
        memcpy(s_gunFitSaved.pp7SupportRot, VrGexPp7SupportRot, sizeof(VrGexPp7SupportRot));
        memcpy(s_gunFitSaved.kf7Well, VrGexKf7WellOff, sizeof(VrGexKf7WellOff));
        memcpy(s_gunFitSaved.pp7Well, VrGexPp7WellOff, sizeof(VrGexPp7WellOff));
        memcpy(s_gunFitSaved.bodySlots, VrBodySlotFit, sizeof(VrBodySlotFit));
        memcpy(s_gunFitSaved.beanGun, VrBeanGunOff, sizeof(VrBeanGunOff));
        memcpy(s_gunFitSaved.beanGrip, VrBeanGripTrim, sizeof(VrBeanGripTrim));
        memcpy(s_gunFitSaved.beanReloadGrab, VrBeanReloadGrab, sizeof(VrBeanReloadGrab));
        memcpy(s_gunFitSaved.beanScope, VrBeanScopeFit, sizeof(VrBeanScopeFit));
        memcpy(s_gunFitSaved.beanMuzzle, VrBeanMuzzleTrim, sizeof(VrBeanMuzzleTrim));
        memcpy(s_gunFitSaved.rack, VrRackFit, sizeof(VrRackFit));
        memcpy(s_gunFitSaved.gunPer, VrGunOffPer, sizeof(VrGunOffPer));
        memcpy(s_gunFitSaved.gripPer, VrGripTrimPer, sizeof(VrGripTrimPer));
        memcpy(s_gunFitSaved.gunPerSet, VrGunOffPerSet, sizeof(VrGunOffPerSet));
        memcpy(s_gunFitSaved.gripPerSet, VrGripTrimPerSet, sizeof(VrGripTrimPerSet));
    }
}
extern s32 gevrStereoTwoHandClass(void);  /* bondview2.c: 0 handgun, 1 long gun */
extern s32 gevrStereoClubBat(s32 hand);   /* bondview2.c: the rifle butt held as a bat (GE-X, Bean) */
extern float *gevrBatFit(void);           /* gun.c: its fit, GoldenEye X's or Bean's */
extern s32 gevrStereoTwoHandFollow(f32 out[6]);   /* bondview2.c: Gun fit's grab, the hold's trims */
extern s32 gevrGunFitOffHand(f32 out[3]);         /* bondview2.c: the off hand from the gun hand */
static bool s_gunFitGrab;                         /* the off hand's trigger is Gun fit's, not the game's */
static int s_gunFitMarkCtrl = -1;                 /* the controller whose trigger marks the magazine well */
static float gevrTurnAxis = 0.0f;
static s32 gevrRecenterPending = 0;
extern float gevrInjectTurn;   /* libultra.c: the PC input hook's turn */
float gevrVrTurnAxis(void) { return gevrInjectTurn != 0.0f ? gevrInjectTurn : gevrTurnAxis; }
s32 gevrVrTakeRecenter(void)
{
    s32 pending = gevrRecenterPending;
    gevrRecenterPending = 0;
    return pending;
}
s32 gevrCrouchToggled(void)
{
    extern s32 get_cur_playernum(void);
    s32 p = get_cur_playernum();
    if (p < 0 || p >= MAX_PLAYER_COUNT) return 0;
    return gevrCrouchToggle[p];
}
extern bool vr_leftHasWeapon;
int vr_button_R_grip = false;
int vr_button_L_grip = false;
extern int vr_invert_hands;
extern bool VrTwoHandsGun(s32 weaponnum);   // bondgun.c: weapon is held with both hands
int vr_right_gun_fire;
int vr_left_gun_fire;
extern bool vr_grip_for_unarmed;
extern int VrLeftHandedMode;
extern int VrSwapJoysticks;
extern int bossGetStageNum(void);
extern bool netIsActive(void);
extern void netVoiceToggleMuted(void);

#ifndef HAND_RIGHT
#define HAND_RIGHT 1
#define HAND_LEFT  0
#endif

#ifndef WEAPON_LASER
#define WEAPON_LASER ITEM_LASER
#endif

int gevrVrTriggerDown[2];   /* by gun hand (0 right, 1 left); gunfire.c gunTickGameplay */
static GevrReloadInput s_gevrReloadInput;
int gevrVrReloadPressedMask(void) { return s_gevrReloadInput.pending; }
int gevrVrReloadHeldMask(void) { return s_gevrReloadInput.held; }
int gevrVrTakeReloadMask(void) { return gevrReloadInputTake(&s_gevrReloadInput); }
/* Both grips + the right stick click held: the in-game panel
 * (port/vr/vr_pause_menu.cpp), counted as the native pause so the game gets no
 * input under it. */
int s_gevrPanel;
static int s_gevrPanelPaused;   /* it opened the watch to pause a solo mission */
static u32 s_gevrStartUntil;    /* a START pulse until then (a Menu tap, or the panel's pause) */
int gevrPanelIsOpen(void) { return s_gevrPanel; }
/* The Apple Watch's Action Button (gevr_companion.c, docs/apple-watch.md):
 * the in-game watch, as a Menu tap opens it, and the next press closes it;
 * never in a cutscene, where START would skip it. The controls lock covers
 * both a cutscene and the watch held up (bondview2.c), so a paused game
 * (gevr_companion_game.c) lets the press through. */
static void inputCompanionStart(u32 t)
{
    extern s32 lvlGetControlsLockedFlag(void);
    extern int gevrCompanionGamePaused(void);
    if (gevrCompanionTakeCommand() != GEVR_COMP_CMD_WATCH)
        return;
    const s32 locked = lvlGetControlsLockedFlag();
    const int paused = gevrCompanionGamePaused();
    const int take = bossGetStageNum() != LEVELID_TITLE && (!locked || paused);
    /* the game's log on every platform (the phone's too, for a press that seems lost) */
    sysLogPrintf(LOG_NOTE, "watch: press %s (controls locked %d, paused %d, watch %d)", take ? "-> START" : "refused",
                 (int)locked, paused, g_CurrentPlayer ? (int)g_CurrentPlayer->watch_animation_state : -1);
    if (take)
        s_gevrStartUntil = t + 100;
}
void gevrPanelClose(void) { s_gevrPanel = 0; }
extern int gevrTexpackToggle(void);        /* gfx_pc.cpp: 1 on now, 0 off now, -1 no pack */
extern int gevrTexpackState(void);         /* gfx_pc.cpp: 1 on, 0 off, -1 no pack */
s32 gevrTexpackToggleMsg;                  /* bondview2.c says it in a level: 2 off, 3 on */
s32 gevrMicToggleMsg;                      /* bondview2.c says it in a level: 1 muted, 2 on */
char gevrModeToastText[128];               /* bondview2.c shows temporary HUD toast + chime */
s32 gevrModeToastPending;
void gevrNotifyModeChange(const char *label) {
    if (label && label[0]) {
        snprintf(gevrModeToastText, sizeof(gevrModeToastText), "%s", label);
        gevrModeToastPending = 1;
        {
            char said[sizeof(gevrModeToastText)];
            for (s32 i = 0; i < (s32)sizeof(said); i++) said[i] = gevrModeToastText[i] == '\n' ? '/' : gevrModeToastText[i];
            sysLogPrintf(LOG_NOTE, "view: told \"%s\"", said);
        }
    }
    trigger_haptic_vibration_c(0, 0.35f, 0.035f);
    trigger_haptic_vibration_c(1, 0.35f, 0.035f);
}
static bool s_menuHeld;                    /* the Menu button is down (the microphone chord's other half) */
extern int VrLeftHandedMode;               /* vr_settings.h: the physical controllers swap roles */
extern int netVoiceIsMuted(void);
extern void netVoiceToggleMuted(void);
extern void mpwatchPlayBeep(void);         /* mpmenu.c */
static bool gevrSwallowX;                  /* X answered the prompt: no weapon change until let go */
static bool gevrSwallowA;                  /* A of Menu + A (gun fit): no weapon change until let go */
extern s32 gevrWeaponPanelOpen, gevrWeaponPanelRelease;   /* bondview2.c, issue #10 */
extern f32 gevrWeaponPanelStickX, gevrWeaponPanelStickY;
/* The move stick, -1..1: the N64 stick is zeroed in stereo play (the C
 * buttons walk) and is the look stick on the 2D screen, so the Dam speedboat
 * drives from this in both (gevr_dam_boat.c). */
f32 gevrMoveStickX, gevrMoveStickY;
f32 gevrMrAimStickX, gevrMrAimStickY;
int gevrMrDioramaPitchHold;
extern s32 gevrWeaponPanelStep;            /* bondview2.c: trigger steps through the wheel's category */
extern s32 gevrWeaponPanelLeft;            /* bondview2.c, issue #56: the left hand's panel */
extern int gevrDropWeaponEnabled(void);    /* net_core.c: Drop Weapon host rule active */
extern s32 gevrCanDropWeapon(struct player *pl, s32 hand); /* gevr_weapondrop.c */
extern s32 gevrLeftPanelAvailable(void);
extern void gevrCycleHandWeapon(s32 hand, s32 dir);
#define GEVR_WEAPON_PANEL_HOLD_MS 350
extern void gevrRestartToTitle(void);   /* vr_menus.cpp */
/* src/game/gevr_speedrun.c (#280): restart this solo mission; 1 if it will */
extern s32 gevrSpeedrunRestartRequest(void);
extern void gevrLobbySessionStopped(void); /* vr_menus.cpp: leave the online game */
extern bool netIsActive(void);
extern s32 gevrDualWielding(void);
extern int VrMotionThrowing;
extern int VrPerWeaponRecoil;   /* launcher "Per-gun recoil" */
#include "gevr_recoil.h"
#ifdef GEVR_PC
#include "../pc/pc_testinput.h"
#endif
/* bondview2.c: GEVR PC's grip gestures (src/game/gevr_grip_gesture.h) */
extern void gevrGripGestureInput(int ctrl, int pressed, int held);
/* src/game/gevr_bodyslots.c: a hand in a body slot steps through it */
extern int gevrBodySlotButton(int ctrl);
extern int gevrBodySlotSticks(int swap, float sticks[2][2]);
extern int gevrGripGestureTaken(int ctrl);
extern ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand);

s32 gevrIsThrowable(s32 item)
{
    switch (item)
    {
        case ITEM_THROWKNIFE:
        case ITEM_GRENADE:
        case ITEM_TIMEDMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_REMOTEMINE:
        case ITEM_PLASTIQUE:
        case ITEM_BOMBCASE:
        case ITEM_BUG:
        case ITEM_MICROCAMERA:
        case ITEM_GOLDENEYEKEY:
            return 1;
        default:
            return 0;
    }
}

static inline bool bgunIsFiring(s32 hand) {
    return get_button_state(hand, "trigger");
}

#if !SDL_VERSION_ATLEAST(2, 0, 14)
// this was added in 2.0.14
#define SDL_CONTROLLER_TYPE_VIRTUAL SDL_CONTROLLER_TYPE_UNKNOWN
#endif

#define CONTROLLERDB_FNAME "gamecontrollerdb.txt"

#define MAX_BIND_STR 256

#define TRIG_THRESHOLD (30 * 256)
#define DEFAULT_DEADZONE 4096
#define DEFAULT_DEADZONE_RY 6144

#define WHEEL_UP_MASK SDL_BUTTON(VK_MOUSE_WHEEL_UP - VK_MOUSE_BEGIN + 1)
#define WHEEL_DN_MASK SDL_BUTTON(VK_MOUSE_WHEEL_DN - VK_MOUSE_BEGIN + 1)

#define CURSOR_HIDE_THRESHOLD 1
#define CURSOR_HIDE_TIME 3000000 // us

static SDL_GameController *pads[INPUT_MAX_CONTROLLERS];

#define CONTROLLERCFG_DEFAULT { \
	.rumbleOn = 0, \
	.rumbleScale = 0.3f,   /* #269: 50% was far too strong on an Xbox pad */ \
	.axisMap = { \
		{ SDL_CONTROLLER_AXIS_LEFTX,  SDL_CONTROLLER_AXIS_LEFTY  }, \
		{ SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY }, \
	}, \
	.sens = { 1.f, 1.f, 1.f, 1.f }, \
	.deadzone = { DEFAULT_DEADZONE, DEFAULT_DEADZONE, DEFAULT_DEADZONE, DEFAULT_DEADZONE_RY }, \
	.stickCButtons = 0, \
	.swapSticks = 1, \
	.deviceIndex = -1, \
	.cancelCButtons = 0, \
}

static struct controllercfg {
    s32 rumbleOn;
    f32 rumbleScale;
    u32 axisMap[2][2];
    f32 sens[4];
    s32 deadzone[4];
    s32 stickCButtons;
    s32 swapSticks;
    s32 deviceIndex;
    s32 cancelCButtons;
} padsCfg[INPUT_MAX_CONTROLLERS] = {
        CONTROLLERCFG_DEFAULT,
        CONTROLLERCFG_DEFAULT,
        CONTROLLERCFG_DEFAULT,
        CONTROLLERCFG_DEFAULT
};

static u32 binds[MAXCONTROLLERS][CK_TOTAL_COUNT][INPUT_MAX_BINDS];
static char bindStrs[MAXCONTROLLERS][CK_TOTAL_COUNT][MAX_BIND_STR];
static s32 padLayout = 0;   /* Input.PadLayout: 1 once the saved binds have X as Previous weapon (inputPadPrevWeaponMigrate) */

static s32 fakeControllers = 0;
static s32 firstController = 0;
static s32 connectedMask = 0;

static s32 numJoysticks = 0;

#ifdef ANDROID
static s32 useHIDAPI = 0; // Disable HIDAPI on Android due to receiver registration issues
#else
static s32 useHIDAPI = 1;
#endif
static s32 useRawInput = 1;

#ifdef GEVR_PC_FLAT
static s32 mouseEnabled = 1; // the flat PC game looks with it (bondview2.c, from Project Midas)
#else
static s32 mouseEnabled = 0; // Disabled for VR
#endif
static s32 mouseX, mouseY;
static s32 mouseDX, mouseDY;
static u32 mouseButtons;
static s32 mouseWheel = 0;
/* the wheel's notches this frame (up positive), and the menus' share of them (inputMenuWheel) */
static s32 s_wheelNotches;
static s32 s_menuWheel;
/* the wheel's notches over the menus this frame (up positive, 0 none): the front end's folders
 * and the panels in a match scroll their lists with it (front.c frontPanelWheel); a flat
 * window's mouse only (a headset's stick scrolls them) */
s32 inputMenuWheel(void)
{
    return s_menuWheel > 3 ? 3 : s_menuWheel < -3 ? -3 : s_menuWheel;
}
/* the prompts' device (inputLastDevice): INPUT_DEVICE_*, and the pad that last
 * pressed (inputPadFamily names its buttons) */
static s32 s_promptDevice = INPUT_DEVICE_KBM;
static SDL_JoystickID s_promptPad = -1;
/* buttons pressed since the last poll: a click whose press and release fall
 * between two polls (a quick tap, a browser's synthetic click) is still held for
 * one (inputUpdateMouse) */
/*
 * The same for keys and for a pad's buttons and triggers. What a device holds is asked once
 * a poll, and a tap can begin and end between two polls: at 20 frames a second a quick one
 * does, and in a stutter (a slow drive, a level's guards all at once) any does. So a press is
 * kept from its event (inputEventFilter) for one whole poll, and until the game's tick has
 * taken that poll's sample (inputSamplesTaken: a frame may poll twice for one tick).
 * Everything asks inputPadButton, inputPadTrigger and inputKeyPressed, not SDL's state.
 * One pressed again since a poll that had it pressed is shown let go for one sample first:
 * two quick taps are two presses, not one long one.
 * The panel polls in its own frames, so it keeps its own (inputPanelFrame).
 * Pads were left out until 2026-12-27: a quick press of A, START or the trigger inside a
 * stutter did nothing.
 */
enum { TAP_GAME, TAP_PANEL, TAP_READERS };
#define TAP_TRIGGER(trig) (1u << (30 + (trig)))        /* beside the buttons' bits, as VK_JOY1_LTRIG's */
struct taps {        /* up to 32 buttons, a bit each, as one reader has them */
    u32 latch;       /* pressed since its last poll */
    u32 again;       /* those of them an event told of */
    u32 seen;        /* this poll's: pressed, whatever the device holds */
    u32 gap;         /* this poll's: let go, whatever it holds */
    u32 was;         /* what this poll's sample has pressed */
};
static struct taps s_mouseTaps, s_keyTaps[TAP_READERS][(SDL_NUM_SCANCODES + 31) / 32];
static u32 s_mouseHeld, s_keysHeld[(SDL_NUM_SCANCODES + 31) / 32];      /* by the events */
static struct padtaps {
    SDL_JoystickID id;
    s32 used;
    struct taps by[TAP_READERS];                       /* bits: SDL_CONTROLLER_BUTTON_*, TAP_TRIGGER */
    u32 held;
} s_padTaps[16];
static s32 s_samplesTaken, s_tapPolls, s_panelPolls;

static s32 inputTrigFireAxis(s32 slot, s32 trig);

static struct padtaps *inputPadTaps(SDL_JoystickID id, s32 add)
{
    for (s32 i = 0; i < 16; i++) if (s_padTaps[i].used && s_padTaps[i].id == id) return &s_padTaps[i];
    for (s32 i = 0; add && i < 16; i++) {
        if (s_padTaps[i].used) continue;
        memset(&s_padTaps[i], 0, sizeof(s_padTaps[i]));
        s_padTaps[i].id = id;
        s_padTaps[i].used = 1;
        return &s_padTaps[i];
    }
    return NULL;
}

/* A press for one reader, on Android from the system's thread: again before latch, or a poll
 * between the two takes the press now and lets it go for nothing the next time */
static void tapsPress(struct taps *t, u32 bit, s32 event)
{
    if (event) __atomic_fetch_or(&t->again, bit, __ATOMIC_RELEASE);
    __atomic_fetch_or(&t->latch, bit, __ATOMIC_RELEASE);
}

/* The presses since a reader's last poll become this one's; held: what the device holds now;
 * keep: the last poll's sample was not used yet, so its presses are this one's too */
static void tapsPoll(struct taps *t, u32 held, s32 keep)
{
    const u32 now = __atomic_exchange_n(&t->latch, 0u, __ATOMIC_ACQUIRE);
    u32 later = __atomic_exchange_n(&t->again, 0u, __ATOMIC_ACQUIRE) & t->was;

    if (keep) {
        later &= ~t->gap;
        if (later) __atomic_fetch_or(&t->again, later, __ATOMIC_RELAXED);
        later |= t->gap;
    } else {
        t->gap = later;
        t->seen = 0;
    }
    later &= now;
    if (later) __atomic_fetch_or(&t->latch, later, __ATOMIC_RELAXED);   /* the next sample's */
    t->seen |= now & ~later;
    t->was = (held | t->seen) & ~t->gap;
}

/* 1: tapped, pressed whatever is held; -1: let go between two presses; 0: as it is held */
static s32 tapsSay(const struct taps *t, u32 bit)
{
    return t->gap & bit ? -1 : (t->seen & bit) != 0;
}

/* A pad's press; event: from SDL's (each told once), not the Xbox triggers' watcher's (one SDL may tell of too) */
static void inputPadTap(SDL_JoystickID id, u32 bit, s32 event)
{
    struct padtaps *t = inputPadTaps(id, 1);
    for (s32 r = 0; t && r < TAP_READERS; r++) tapsPress(&t->by[r], bit, event);
    if (t && event) __atomic_fetch_or(&t->held, bit, __ATOMIC_RELAXED);
}

static void inputPadLetGo(SDL_JoystickID id, u32 bit)
{
    struct padtaps *t = inputPadTaps(id, 0);
    if (t) __atomic_fetch_and(&t->held, ~bit, __ATOMIC_RELAXED);
}

/* A trigger's event: a pull is one from the event that takes it past where it fires (inputKeyPressed) */
static void inputTriggerMoved(SDL_JoystickID id, s32 trig, s32 pulled)
{
    const struct padtaps *t = inputPadTaps(id, 1);
    if (!t || !pulled) inputPadLetGo(id, TAP_TRIGGER(trig));
    else if (!(t->held & TAP_TRIGGER(trig))) inputPadTap(id, TAP_TRIGGER(trig), 1);
}

static void inputKeyMoved(u32 scancode, s32 down)
{
    const u32 word = scancode / 32, bit = 1u << (scancode % 32);
    if (scancode >= SDL_NUM_SCANCODES) return;
    for (s32 r = 0; down && r < TAP_READERS; r++) tapsPress(&s_keyTaps[r][word], bit, 1);
    if (down) s_keysHeld[word] |= bit;
    else s_keysHeld[word] &= ~bit;
}

static void inputMouseMoved(u32 bit, s32 down)
{
    if (down) tapsPress(&s_mouseTaps, bit, 1);
    if (down) s_mouseHeld |= bit;
    else s_mouseHeld &= ~bit;
}

static void inputTapsPoll(s32 reader, s32 keep)
{
    for (s32 i = 0; i < 16; i++) tapsPoll(&s_padTaps[i].by[reader], __atomic_load_n(&s_padTaps[i].held, __ATOMIC_RELAXED), keep);
    for (s32 w = 0; w < (SDL_NUM_SCANCODES + 31) / 32; w++) tapsPoll(&s_keyTaps[reader][w], s_keysHeld[w], keep);
    if (reader == TAP_GAME) tapsPoll(&s_mouseTaps, s_mouseHeld, keep);
}

static s32 inputPadTapped(SDL_GameController *pad, s32 reader, u32 bit)
{
    const struct padtaps *t = pad ? inputPadTaps(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)), 0) : NULL;
    return t ? tapsSay(&t->by[reader], bit) : 0;
}

/* a pad's button: held, or tapped since the last poll */
static s32 inputPadButton(SDL_GameController *pad, s32 button)
{
    s32 tap;
    if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) return 0;
    tap = inputPadTapped(pad, TAP_GAME, 1u << button);
    return tap ? tap > 0 : SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button) != 0;
}

/* a pad's trigger, 0 left and 1 right: how far it is pulled, all the way for a pull that is over */
static s32 inputPadTrigger(SDL_GameController *pad, s32 trig)
{
    const s32 tap = inputPadTapped(pad, TAP_GAME, TAP_TRIGGER(trig));
    if (tap) return tap > 0 ? 32767 : 0;
    return SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)(SDL_CONTROLLER_AXIS_TRIGGERLEFT + trig));
}

/* joy.c, as the game's tick takes the samples polled so far */
void inputSamplesTaken(void)
{
    s_samplesTaken = 1;
}

/* Once a poll: what was pressed since the last counts as held for this one, however short
 * the tap (a browser running at 20 frames a second missed them), and for the next while no
 * tick has taken it (three polls at most: a level's load takes none) */
static void inputTapsUpdate(void)
{
    const s32 keep = !s_samplesTaken && ++s_tapPolls < 3;

    if (!keep) s_tapPolls = 0;
    s_samplesTaken = 0;
    inputTapsPoll(TAP_GAME, keep);
    /* a closed panel has no frames: what was pressed then is not the next one's */
    if (++s_panelPolls > 3) inputTapsPoll(TAP_PANEL, 0);
}

/* The panel's, as it opens: what was pressed before is the game's alone */
void inputPanelForget(void)
{
    inputTapsPoll(TAP_PANEL, 0);
    for (s32 i = 0; i < 16; i++) s_padTaps[i].by[TAP_PANEL].latch = 0;
    for (s32 w = 0; w < (SDL_NUM_SCANCODES + 31) / 32; w++) s_keyTaps[TAP_PANEL][w].latch = 0;
}

/* The panel's (flat_launcher.cpp): once a frame it is up, before it asks */
void inputPanelFrame(void)
{
    s_panelPolls = 0;
    inputTapsPoll(TAP_PANEL, 0);
}

s32 inputPanelPadButton(SDL_GameController *pad, s32 button)
{
    s32 tap;
    if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) return 0;
    tap = inputPadTapped(pad, TAP_PANEL, 1u << button);
    return tap ? tap > 0 : SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button) != 0;
}

/* a key: tapped, or held as SDL's state has it */
static s32 inputKeyHeld(s32 reader, s32 scancode, s32 held)
{
    const s32 tap = scancode < 0 || scancode >= SDL_NUM_SCANCODES ? 0 : tapsSay(&s_keyTaps[reader][scancode / 32], 1u << (scancode % 32));
    return tap ? tap > 0 : held != 0;
}

s32 inputPanelKey(s32 scancode, s32 held)
{
    return inputKeyHeld(TAP_PANEL, scancode, held);
}

static s32 mouseLocked = 0;
#ifdef GEVR_FLAT
/* SDL makes a mouse of every touch (the launcher and the panel read those);
 * in the game a finger is the touch controls' (flat_touch.cpp: the stick,
 * the buttons, the menus' pointer), so a touch's mouse neither fires nor
 * takes the pointer. A real mouse still does both. Every flat screen with
 * touch: phones, iPads, the browser on a phone, a PC's touch screen. With
 * TouchControls=0 a touch is the mouse again. */
static s32 mouseFromTouch = 0;
extern int VrTouchControls;   /* vr_settings.cpp */
#define MOUSE_IS_FINGER() (mouseFromTouch && VrTouchControls)
#endif
static s32 mouseLockMode = MLOCK_AUTO;
static u64 mouseCursorTime = 0;
static s32 mouseShowCursor = 1;
#ifdef GEVR_PC_FLAT
/*
 * gepc-ref's click-to-lock (its port/src/input.c captureArmed, D345, D544): a
 * click in the window asks for the mouse and Escape gives it back, but it is
 * held for looking only in play. The front end's folders take the free mouse
 * as their pointer (inputMenuPointer), the in-game panel (F10) as ImGui's.
 */
static s32 mouseCaptureArmed = 0;
static s32 mouseButtonsWait = 0;   /* the click that took the mouse fires nothing: until let go */
#endif

static f32 mouseSensX = 2.5f;
static f32 mouseSensY = 2.5f;

static s32 lastKey = 0;
/* typed text (SDL_TEXTINPUT) for inputTextHandler: a queue, as a phone's keyboard
 * commits a whole word at once (or a paste, a whole address: the Online folder's takes
 * 127 characters); on Android it arrives on the UI thread (one writer, the game the
 * one reader) */
#define INPUT_TEXT_QUEUE 256
static char s_textQueue[INPUT_TEXT_QUEUE];
static volatile u32 s_textHead, s_textTail;
static s32 textInput = 0;

static char *clipboardText = NULL;

static const char *ckNames[CK_TOTAL_COUNT] = {
        "R_CBUTTONS",
        "L_CBUTTONS",
        "D_CBUTTONS",
        "U_CBUTTONS",
        "R_TRIG",
        "L_TRIG",
        "X_BUTTON",
        "Y_BUTTON",
        "R_JPAD",
        "L_JPAD",
        "D_JPAD",
        "U_JPAD",
        "START_BUTTON",
        "Z_TRIG",
        "B_BUTTON",
        "A_BUTTON",
        "STICK_XNEG",
        "STICK_XPOS",
        "STICK_YNEG",
        "STICK_YPOS",
        "ACCEPT_BUTTON",
        "CANCEL_BUTTON",
        "PREV_WEAPON",
        "CK_0080",
        "CK_0100",
        "CK_0200",
        "CK_0400",
        "CK_0800",
        "CK_1000",
        "CK_2000",
        "CK_4000",
        "CK_8000",
        "RESTART_MISSION",
        "CROUCH",
        "SPEC_SELECT",
        "SPEC_VIEW",
        "SPEC_NEXT",
        "SPEC_PREV",
        "SPEC_BACK",
        "SPEC_HUD",
        "SPEC_FLOOR",
        "TALK",
        "DROP_WEAPON",
        "SWITCH_VIEW"
};

static const char *vkPunctNames[] = {
        "MINUS", "EQUALS", "LEFTBRACKET", "RIGHTBRACKET", "BACKSLASH",
        "HASH", "SEMICOLON", "APOSTROPHE", "GRAVE", "COMMA", "PERIOD", "SLASH"
};

static const char *vkMouseNames[] = {
        "MOUSE_LEFT",
        "MOUSE_MIDDLE",
        "MOUSE_RIGHT",
        "MOUSE_X1",
        "MOUSE_X2",
        "MOUSE_WHEEL_UP",
        "MOUSE_WHEEL_DN",
};

static const char *vkJoyNames[] = {
        "JOY1_A",
        "JOY1_B",
        "JOY1_X",
        "JOY1_Y",
        "JOY1_BACK",
        "JOY1_GUIDE",
        "JOY1_START",
        "JOY1_LSTICK",
        "JOY1_RSTICK",
        "JOY1_LSHOULDER",
        "JOY1_RSHOULDER",
        "JOY1_DPAD_UP",
        "JOY1_DPAD_DOWN",
        "JOY1_DPAD_LEFT",
        "JOY1_DPAD_RIGHT",
        "JOY1_BUTTON_15",
        "JOY1_BUTTON_16",
        "JOY1_BUTTON_17",
        "JOY1_BUTTON_18",
        "JOY1_BUTTON_19",
        "JOY1_TOUCHPAD",
        "JOY1_BUTTON_21",
        "JOY1_BUTTON_22",
        "JOY1_BUTTON_23",
        "JOY1_BUTTON_24",
        "JOY1_BUTTON_25",
        "JOY1_BUTTON_26",
        "JOY1_BUTTON_27",
        "JOY1_BUTTON_28",
        "JOY1_BUTTON_29",
        "JOY1_LTRIGGER",
        "JOY1_RTRIGGER",
};

static const char *vkVRNames[] = {
        "VR_LEFT_TRIGGER",
        "VR_LEFT_GRIP",
        "VR_LEFT_X",
        "VR_LEFT_Y",
        "VR_LEFT_MENU",
        "VR_LEFT_THUMBSTICK",
        "VR_RIGHT_TRIGGER",
        "VR_RIGHT_GRIP",
        "VR_RIGHT_A",
        "VR_RIGHT_B",
        "VR_RIGHT_THUMBSTICK",
};


static char vkNames[VK_TOTAL_COUNT][64];

static s8 vkPrevState[VK_TOTAL_COUNT];




void inputSetDefaultKeyBinds(s32 cidx, s32 n64mode)
{
    // TODO: make VK constants for all these
#if defined(GEVR_PC) || defined(GEVR_MOBILE)   /* the flat games: the Android phone has pads too */
    /*
     * The PC game's defaults, for GoldenEye's own buttons (the Perfect Dark
     * port's tables below bind PD's extras). Keyboard: WASD on the C buttons
     * walks and strafes and the arrows look (1.2 Solitaire), left mouse or
     * Space fires, right mouse or Z aims, Q or the wheel changes weapon (A),
     * E or R uses and reloads (B). Pad: as the Quest's screen mode holds the
     * Touch controllers - A is A, X the previous weapon, B/Y are B, the right trigger fires, the
     * left trigger or RB aims (Project Midas's triggers), the d-pad is the C
     * buttons; the sticks are read in inputReadController.
     */
    static const u32 pckbbinds[][3] = {
            { CK_A,             SDL_SCANCODE_Q,      VK_MOUSE_WHEEL_DN   },
            { CK_PREV_WEAPON,   VK_MOUSE_WHEEL_UP,   0                   },
            { CK_B,             SDL_SCANCODE_E,      SDL_SCANCODE_R      },
            { CK_RTRIG,         VK_MOUSE_RIGHT,      SDL_SCANCODE_Z      },
            { CK_LTRIG,         SDL_SCANCODE_F,      SDL_SCANCODE_X      },
            { CK_ZTRIG,         VK_MOUSE_LEFT,       SDL_SCANCODE_SPACE  },
            { CK_START,         SDL_SCANCODE_RETURN, SDL_SCANCODE_TAB    },
            { CK_C_D,           SDL_SCANCODE_S,      0                   },
            { CK_C_U,           SDL_SCANCODE_W,      0                   },
            { CK_C_R,           SDL_SCANCODE_D,      0                   },
            { CK_C_L,           SDL_SCANCODE_A,      0                   },
            { CK_STICK_XNEG,    SDL_SCANCODE_LEFT,   0                   },
            { CK_STICK_XPOS,    SDL_SCANCODE_RIGHT,  0                   },
            { CK_STICK_YNEG,    SDL_SCANCODE_DOWN,   0                   },
            { CK_STICK_YPOS,    SDL_SCANCODE_UP,     0                   },
            { CK_RESTART,       SDL_SCANCODE_BACKSPACE, 0                },
            { CK_CROUCH,        SDL_SCANCODE_C,      SDL_SCANCODE_LCTRL  },
            /* watching (docs/spectator.md): read only then, so play's keys are free to share */
            { CK_SPEC_SELECT,   VK_MOUSE_LEFT,       0                   },
            { CK_SPEC_VIEW,     SDL_SCANCODE_SPACE,  SDL_SCANCODE_V      },
            { CK_SPEC_NEXT,     SDL_SCANCODE_E,      0                   },
            { CK_SPEC_PREV,     SDL_SCANCODE_Q,      0                   },
            { CK_SPEC_BACK,     SDL_SCANCODE_BACKSPACE, VK_MOUSE_X1      },
            { CK_SPEC_HUD,      SDL_SCANCODE_H,      0                   },
            { CK_SPEC_FLOOR,    SDL_SCANCODE_F,      0                   },
            /* voice chat: read playing and watching, so free in both tables (V is the spectator's;
             * port/tests/test_talk_binds.py checks every platform's defaults) */
            { CK_TALK,          SDL_SCANCODE_T,      0                   },
            /* Co-op & Horde drop weapon (#409): G on keyboard */
            { CK_DROP_WEAPON,   SDL_SCANCODE_G,      0                   },
            /* the Diorama and back (inputViewNext); a pad holds the right stick's click */
            { CK_VIEW,          SDL_SCANCODE_V,      0                   },
    };

    static const u32 pcjoybinds[][2] = {
            { CK_A,      SDL_CONTROLLER_BUTTON_A             },
            /* it was A's double; the original's way back is A held and a tap of fire, which nobody finds
             * (owner, 2026-12-26). Saved layouts follow: inputPadPrevWeaponMigrate */
            { CK_PREV_WEAPON, SDL_CONTROLLER_BUTTON_X        },
            { CK_B,      SDL_CONTROLLER_BUTTON_B             },
            { CK_B,      SDL_CONTROLLER_BUTTON_Y             },
            { CK_ZTRIG,  VK_JOY1_RTRIG - VK_JOY1_BEGIN       },
            { CK_RTRIG,  VK_JOY1_LTRIG - VK_JOY1_BEGIN       },
            { CK_RTRIG,  SDL_CONTROLLER_BUTTON_RIGHTSHOULDER },
            { CK_LTRIG,  SDL_CONTROLLER_BUTTON_LEFTSHOULDER  },
            { CK_START,  SDL_CONTROLLER_BUTTON_START         },
            { CK_C_D,    SDL_CONTROLLER_BUTTON_DPAD_DOWN     },
            { CK_C_U,    SDL_CONTROLLER_BUTTON_DPAD_UP       },
            { CK_C_R,    SDL_CONTROLLER_BUTTON_DPAD_RIGHT    },
            { CK_C_L,    SDL_CONTROLLER_BUTTON_DPAD_LEFT     },
            { CK_ACCEPT, SDL_CONTROLLER_BUTTON_A             },
            { CK_CANCEL, SDL_CONTROLLER_BUTTON_B             },
            { CK_SPEC_SELECT, SDL_CONTROLLER_BUTTON_A        },
            { CK_SPEC_VIEW,   SDL_CONTROLLER_BUTTON_Y        },
            { CK_SPEC_NEXT,   SDL_CONTROLLER_BUTTON_RIGHTSHOULDER },
            { CK_SPEC_PREV,   SDL_CONTROLLER_BUTTON_LEFTSHOULDER },
            { CK_SPEC_BACK,   SDL_CONTROLLER_BUTTON_B        },
            { CK_SPEC_HUD,    SDL_CONTROLLER_BUTTON_BACK     },
            { CK_SPEC_FLOOR,  SDL_CONTROLLER_BUTTON_X        },
            /* voice chat: the one button play and watching leave free (Back is the panel's) */
            { CK_TALK,        SDL_CONTROLLER_BUTTON_LEFTSTICK },
            /* Co-op & Horde drop weapon (#409): R3 on gamepad */
            { CK_DROP_WEAPON, SDL_CONTROLLER_BUTTON_RIGHTSTICK },
    };
#else
    static const u32 pckbbinds[][3] = {
            { CK_B,             SDL_SCANCODE_E,      0                   },
            { CK_X,             SDL_SCANCODE_R,      0                   },
            { CK_RTRIG,         VK_MOUSE_RIGHT,      SDL_SCANCODE_Z      },
            { CK_LTRIG,         SDL_SCANCODE_F,      SDL_SCANCODE_X      },
            { CK_ZTRIG,         VK_MOUSE_LEFT,       SDL_SCANCODE_SPACE  },
            { CK_START,         SDL_SCANCODE_RETURN, SDL_SCANCODE_TAB    },
            { CK_DPAD_D,        SDL_SCANCODE_Q,      VK_MOUSE_MIDDLE     },
            { CK_DPAD_U,        0,                   0                   },
            { CK_Y,             VK_MOUSE_WHEEL_DN,   0                   },
            { CK_DPAD_L,        VK_MOUSE_WHEEL_UP,   0                   },
            { CK_C_D,           SDL_SCANCODE_S,      0                   },
            { CK_C_U,           SDL_SCANCODE_W,      0                   },
            { CK_C_R,           SDL_SCANCODE_D,      0                   },
            { CK_C_L,           SDL_SCANCODE_A,      0                   },
            { CK_STICK_XNEG,    SDL_SCANCODE_LEFT,   0                   },
            { CK_STICK_XPOS,    SDL_SCANCODE_RIGHT,  0                   },
            { CK_STICK_YNEG,    SDL_SCANCODE_DOWN,   0                   },
            { CK_STICK_YPOS,    SDL_SCANCODE_UP,     0                   },
            { CK_4000,          SDL_SCANCODE_LSHIFT, 0                   },
            { CK_2000,          SDL_SCANCODE_LCTRL,  0                   },
            { CK_RESTART,       SDL_SCANCODE_BACKSPACE, 0                },
            { CK_TALK,          SDL_SCANCODE_T,      0                   },
            { CK_DROP_WEAPON,   SDL_SCANCODE_G,      0                   },
            { CK_VIEW,          SDL_SCANCODE_V,      0                   }
    };

    static const u32 pcjoybinds[][2] = {
            { CK_A,      SDL_CONTROLLER_BUTTON_A             },
            { CK_X,      SDL_CONTROLLER_BUTTON_X             },
            { CK_Y,      SDL_CONTROLLER_BUTTON_Y             },
            { CK_DPAD_L, SDL_CONTROLLER_BUTTON_B,            },
            { CK_DPAD_D, SDL_CONTROLLER_BUTTON_LEFTSHOULDER  },
            { CK_LTRIG,  SDL_CONTROLLER_BUTTON_RIGHTSHOULDER },
            { CK_RTRIG,  VK_JOY1_LTRIG - VK_JOY1_BEGIN       },
            { CK_ZTRIG,  VK_JOY1_RTRIG - VK_JOY1_BEGIN       },
            { CK_START,  SDL_CONTROLLER_BUTTON_START         },
            { CK_C_D,    SDL_CONTROLLER_BUTTON_DPAD_DOWN     },
            { CK_C_U,    SDL_CONTROLLER_BUTTON_DPAD_UP       },
            { CK_C_R,    SDL_CONTROLLER_BUTTON_DPAD_RIGHT    },
            { CK_C_L,    SDL_CONTROLLER_BUTTON_DPAD_LEFT     },
            { CK_ACCEPT, SDL_CONTROLLER_BUTTON_A             },
            { CK_CANCEL, SDL_CONTROLLER_BUTTON_B             },
            { CK_8000,   SDL_CONTROLLER_BUTTON_LEFTSTICK     },
    };
#endif

    static const u32 n64kbbinds[][3] = {
            { CK_A,          SDL_SCANCODE_Q,      0                  },
            { CK_B,          SDL_SCANCODE_E,      0                  },
            { CK_RTRIG,      VK_MOUSE_RIGHT,      SDL_SCANCODE_LALT  },
            { CK_LTRIG,      SDL_SCANCODE_F,      0                  },
            { CK_ZTRIG,      VK_MOUSE_LEFT,       SDL_SCANCODE_SPACE },
            { CK_START,      SDL_SCANCODE_RETURN, 0                  },
            { CK_C_D,        SDL_SCANCODE_S,      0                  },
            { CK_C_U,        SDL_SCANCODE_W,      0                  },
            { CK_C_R,        SDL_SCANCODE_D,      0                  },
            { CK_C_L,        SDL_SCANCODE_A,      0                  },
            { CK_DPAD_L,     SDL_SCANCODE_LEFT,   0                  },
            { CK_DPAD_R,     SDL_SCANCODE_RIGHT,  0                  },
            { CK_DPAD_D,     SDL_SCANCODE_DOWN,   0                  },
            { CK_DPAD_U,     SDL_SCANCODE_UP,     0                  },
            { CK_STICK_YNEG, SDL_SCANCODE_K,      0                  },
            { CK_STICK_YPOS, SDL_SCANCODE_I,      0                  },
            { CK_STICK_XNEG, SDL_SCANCODE_J,      0                  },
            { CK_STICK_XPOS, SDL_SCANCODE_L,      0                  },
    };

    static const u32 n64joybinds[][2] = {
            { CK_A,      SDL_CONTROLLER_BUTTON_A             },
            { CK_B,      SDL_CONTROLLER_BUTTON_B             },
            { CK_LTRIG,  SDL_CONTROLLER_BUTTON_LEFTSHOULDER  },
            { CK_RTRIG,  SDL_CONTROLLER_BUTTON_RIGHTSHOULDER },
            { CK_ZTRIG,  VK_JOY1_RTRIG - VK_JOY1_BEGIN       },
            { CK_START,  SDL_CONTROLLER_BUTTON_START         },
            { CK_DPAD_D, SDL_CONTROLLER_BUTTON_DPAD_DOWN     },
            { CK_DPAD_U, SDL_CONTROLLER_BUTTON_DPAD_UP       },
            { CK_DPAD_L, SDL_CONTROLLER_BUTTON_DPAD_LEFT     },
            { CK_DPAD_R, SDL_CONTROLLER_BUTTON_DPAD_RIGHT    },
    };

    memset(binds[cidx], 0, sizeof(binds[cidx]));

    const u32 (*kbbinds)[3];
    const u32 (*joybinds)[2];
    u32 numkbbinds;
    u32 numjoybinds;
    if (n64mode) {
        kbbinds = n64kbbinds;
        joybinds = n64joybinds;
        numkbbinds = sizeof(n64kbbinds) / sizeof(n64kbbinds[0]);
        numjoybinds = sizeof(n64joybinds) / sizeof(n64joybinds[0]);
    } else {
        kbbinds = pckbbinds;
        joybinds = pcjoybinds;
        numkbbinds = sizeof(pckbbinds) / sizeof(pckbbinds[0]);
        numjoybinds = sizeof(pcjoybinds) / sizeof(pcjoybinds[0]);
    }

    if (cidx == 0) {
        for (u32 i = 0; i < numkbbinds; ++i) {
            for (s32 j = 1; j < 3; ++j) {
                if (kbbinds[i][j]) {
                    inputKeyBind(cidx, kbbinds[i][0], j - 1, kbbinds[i][j]);
                }
            }
        }
    }

    for (u32 i = 0; i < numjoybinds; ++i) {
        u32 ck = joybinds[i][0];
#ifndef GEVR_FLAT
        if (ck == CK_PREV_WEAPON) ck = CK_A;   /* PC VR: the pad is the Touch pair, X still A's double; grip and A goes back */
#endif
        inputKeyBind(cidx, ck, -1, VK_JOY_BEGIN + cidx * INPUT_MAX_CONTROLLER_BUTTONS + joybinds[i][1]);
    }
}

static inline s32 inputDeviceIndexFromId(const SDL_JoystickID id) {
    for (s32 jidx = 0; jidx < numJoysticks; ++jidx) {
        if (SDL_JoystickGetDeviceInstanceID(jidx) == id) {
            return jidx;
        }
    }
    return -1;
}

static inline SDL_JoystickID inputControllerGetId(SDL_GameController *ctrl)
{
    return SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctrl));
}

static inline void inputInitController(const s32 cidx, const s32 jidx)
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
    // SDL_GameControllerHasRumble() appeared in 2.0.18 even though SDL_GameControllerRumble() is in 2.0.9
    padsCfg[cidx].rumbleOn = SDL_GameControllerHasRumble(pads[cidx]);
#else
    // assume that all joysticks with haptic feedback support will support rumble
    padsCfg[cidx].rumbleOn = SDL_JoystickIsHaptic(SDL_GameControllerGetJoystick(pads[cidx]));
    if (!padsCfg[cidx].rumbleOn) {
        // at least on Windows some controllers will report no haptics, but rumble will still function
        // just assume it's supported if the controller is of known type
        const SDL_GameControllerType ctype = SDL_GameControllerGetType(pads[cidx]);
        padsCfg[cidx].rumbleOn = ctype && (ctype != SDL_CONTROLLER_TYPE_VIRTUAL);
    }
#endif
#ifdef GEVR_IOS
    // Apple's pads vibrate through GameController's haptics, which a pad may
    // only report once it is in use: ask a full pad anyway (a refusal is logged
    // once, inputPadRumble). The Siri Remote has none.
    if (!padsCfg[cidx].rumbleOn && SDL_GameControllerHasAxis(pads[cidx], SDL_CONTROLLER_AXIS_RIGHTX)) {
        padsCfg[cidx].rumbleOn = 1;
    }
#endif

    // make the LEDs on the controller indicate which player it's for
    SDL_GameControllerSetPlayerIndex(pads[cidx], cidx);

    // remember the joystick index
    padsCfg[cidx].deviceIndex = jidx;

    connectedMask |= (1 << cidx);

    sysLogPrintf(LOG_NOTE, "input: assigned controller '%d: (%s)' (id %d) to player %d, rumble %s",
                 jidx, SDL_GameControllerName(pads[cidx]), inputControllerGetId(pads[cidx]), cidx,
                 padsCfg[cidx].rumbleOn ? "yes" : "no");

    SDL_Joystick* joy = SDL_GameControllerGetJoystick(pads[cidx]);
    if (joy) {
        char guidStr[1024] = "";
        SDL_JoystickGUID guid = SDL_JoystickGetGUID(joy);
        SDL_JoystickGetGUIDString(guid, guidStr, sizeof(guidStr));
        sysLogPrintf(LOG_NOTE, "input: GUID for controller %d: %s", jidx, guidStr);
    }
#ifdef GEVR_WEB
    /* the page says "Controller ready: ..." (app.js gevrPadOpened) */
    extern void gevrWebPadOpened(const char *name);
    gevrWebPadOpened(joy ? SDL_JoystickName(joy) : "");
#endif
}

static void inputTriggerRelease(s32 slot);   /* below, with the trigger feedback */

static inline void inputCloseController(const s32 cidx)
{
    sysLogPrintf(LOG_NOTE, "input: removed controller '%d: (%s)' (id %d) from player %d",
                 padsCfg[cidx].deviceIndex, SDL_GameControllerName(pads[cidx]), inputControllerGetId(pads[cidx]), cidx);

    // reset player LEDs
    SDL_GameControllerSetPlayerIndex(pads[cidx], -1);
    inputTriggerRelease(cidx);
#ifdef GEVR_WEB
    extern void gevrWebPadClosed(const char *name);
    gevrWebPadClosed(SDL_JoystickName(SDL_GameControllerGetJoystick(pads[cidx])));
#endif

    SDL_GameControllerClose(pads[cidx]);

    pads[cidx] = NULL;
    padsCfg[cidx].rumbleOn = 0;

    if (cidx) {
        connectedMask &= ~(1 << cidx);
    }
}

static inline s32 inputControllerGetIndex(SDL_GameController *ctrl)
{
    if (ctrl) {
        for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
            if (pads[i] == ctrl) {
                return i;
            }
        }
    }
    return -1;
}

static inline s32 inputControllerGetIndexByDeviceIndex(const s32 jidx)
{
    for (s32 cidx = 0; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
        if (pads[cidx] && padsCfg[cidx].deviceIndex == jidx) {
            return cidx;
        }
    }
    return -1;
}

static inline s32 inputControllerGetIndexById(const SDL_JoystickID jid)
{
    for (s32 cidx = 0; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
        if (pads[cidx]) {
            if (inputControllerGetId(pads[cidx]) == jid) {
                return cidx;
            }
        }
    }
    return -1;
}

static inline void inputCloseAllControllers(void)
{
    for (s32 cidx = 0; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
        if (pads[cidx]) {
            inputCloseController(cidx);
            pads[cidx] = NULL;
        }
    }

    connectedMask = 1; // always report first controller as connected
}

static inline s32 inputTryController(const s32 cidx, const s32 jidx)
{
    if (!pads[cidx]) {
        pads[cidx] = SDL_GameControllerOpen(jidx);
        if (pads[cidx]) {
            inputInitController(cidx, jidx);
            return 1;
        }
    }
    return 0;
}

#ifdef GEVR_FLAT
/*
 * Local split screen: who plays. Before a Multiplayer match, a join page
 * (front.c, the Multiplayer options' first page) lists the devices that
 * pressed to join, in that order: the player numbers. The own controls (the
 * keyboard and mouse, or the touch controls) are one device, a pad another.
 * Player p reads slot s_seatSlot[p]. The own controls are slot 0's always
 * (its binds, the mouse, the touch controls, the panel), so when they join,
 * slot 0 holds no pad and the joined pads take the slots after it. With no
 * join (solo play, the menus before Multiplayer) each slot is its own
 * player's, as GoldenEye counts pads, and the own controls are player 1's.
 */
#define JOIN_NONE (-1)
#define JOIN_OWN  (-2)
static s32 s_seated;                                        /* the joined players; 0: no join */
static s32 s_seatSlot[INPUT_MAX_CONTROLLERS] = { 0, 1, 2, 3 };
static s32 s_ownSeat;                                       /* the player the own controls drive */
static s32 s_ownSeated;                                     /* they joined: slot 0 is theirs alone */
static s32 s_joinDev[INPUT_MAX_CONTROLLERS];                /* the join page's list: JOIN_OWN or a pad's SDL_JoystickID */
static s32 s_joinCount;
static s32 s_lastDevice = JOIN_NONE;                        /* the device that pressed something last */
static u32 s_ownPresses;                                    /* the own controls' presses (online seats: inputOnlineTickDropIn) */
static s32 s_ownTap;                                        /* a finger came down since the join page looked */
static s32 s_soloPadSlot;                                   /* solo: the slot of the pad played last (its rumble) */
#endif

#ifdef GEVR_TVOS
/*
 * Apple TV: the Siri Remote is always connected, and SDL lists it as a pad so
 * that it drives the launcher (port/ios/ios_app.m). It connects first, so it
 * would hold player 1's slot ahead of a game pad. A full pad (two sticks) goes
 * ahead of anything less: the remote is player 1's only when no pad is there.
 */
static s32 inputIsFullPad(SDL_GameController *ctrl)
{
    return ctrl && SDL_GameControllerHasAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTX)
        && SDL_GameControllerHasAxis(ctrl, SDL_CONTROLLER_AXIS_RIGHTX);
}

static void inputTvPadFirst(void)
{
    /*
     * The full pads first, in the order they came, then what is less (the
     * remote): player 1 is a pad's when there is one, and a local split
     * screen's players are the pads, in a row from player 1 as the game
     * counts them (joy.c joyGetControllerCount).
     */
    SDL_GameController *order[INPUT_MAX_CONTROLLERS];
    s32 rumble[INPUT_MAX_CONTROLLERS], device[INPUT_MAX_CONTROLLERS];
    s32 n = 0, changed = 0;
    if (s_seated) {
        return;   /* a split screen's players keep their slots (inputSeatsCommit) */
    }
    for (s32 pass = 0; pass < 2; ++pass) {
        for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
            if (pads[i] && (inputIsFullPad(pads[i]) != 0) == (pass == 0)) {
                order[n] = pads[i];
                rumble[n] = padsCfg[i].rumbleOn;
                device[n] = padsCfg[i].deviceIndex;
                changed |= n != i;
                n++;
            }
        }
    }
    if (!changed) {
        return;
    }
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        pads[i] = i < n ? order[i] : NULL;
        padsCfg[i].rumbleOn = i < n ? rumble[i] : 0;
        padsCfg[i].deviceIndex = i < n ? device[i] : -1;
        if (pads[i]) {
            SDL_GameControllerSetPlayerIndex(pads[i], i);
            connectedMask |= 1 << i;
        } else if (i > 0) {
            connectedMask &= ~(1 << i);
        }
    }
    connectedMask |= 1;
    if (pads[0]) {
        sysLogPrintf(LOG_NOTE, "input: '%s' is player 1's (%d controller%s, full pads first)", SDL_GameControllerName(pads[0]),
                     n, n == 1 ? "" : "s");
    }
}
#endif

/*
 * The headset's own controllers are OpenXR's, not a pad's: Android shows the
 * Quest's Touch controllers to SDL as a game pad too (vendor 0x2833, Oculus
 * VR; "Device 0x..." with no name), and vr_input.cpp's gevrPadAsTouch then
 * added them to themselves a second time (the v0.5.22 release's smoke test on
 * a Quest 3, 2026-11-20). The Steam Frame's are Valve's (0x28DE). A pad
 * paired to the headset keeps its own vendor.
 */
static s32 inputPadIgnored(s32 jidx)
{
#if defined(ANDROID) && !defined(GEVR_FLAT)
    const Uint16 vendor = SDL_JoystickGetDeviceVendor(jidx);
    if (vendor == 0x2833 || vendor == 0x28de) {
        static s32 told;
        if (!told) {
            told = 1;
            sysLogPrintf(LOG_NOTE, "input: the headset's own controllers (vendor %04x) are OpenXR's, not a pad", vendor);
        }
        return 1;
    }
#elif defined(GEVR_PC)
    if (!pcTestInputPadAllowed(jidx)) return 1;   /* a test script's run: its own virtual pads only */
#else
    (void)jidx;
#endif
    return 0;
}

#ifdef GEVR_FLAT
/* ---- The local split screen's join page (front.c) and seats ---- */

#define JOINP_JOIN  1   /* A, START, Enter, Space, a tap */
#define JOINP_GO    2   /* START, Enter: play */
#define JOINP_LEAVE 4   /* B, Escape, Backspace, a right click */
#define JOINP_CLICK 8   /* the left button: the page's tabs, or join */

static u32 s_joinWasOwn;
static u32 s_joinWasPad[INPUT_MAX_CONTROLLERS];
static s32 s_joinPadWasId[INPUT_MAX_CONTROLLERS];

/* A pad that can join: any, but a TV's Siri Remote (the TV's own controls) */
static s32 inputJoinablePad(SDL_GameController *ctrl)
{
#ifdef GEVR_TVOS
    return inputIsFullPad(ctrl);
#else
    return ctrl != NULL;
#endif
}

/* The own controls can join: the keyboard and mouse, or the touch controls; a TV has none */
static s32 inputOwnJoins(void)
{
#ifdef GEVR_TVOS
    return 0;
#else
    return 1;
#endif
}

/* The devices that could join: Multiplayer is there to choose with two */
s32 inputJoinDeviceCount(void)
{
    s32 n = inputOwnJoins();
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        n += inputJoinablePad(pads[i]) != 0;
    }
    return n;
}

static s32 inputJoinSlotOf(s32 dev)
{
    return dev >= 0 ? inputControllerGetIndexById((SDL_JoystickID)dev) : -1;
}

static s32 inputJoinKey(SDL_Scancode sc)
{
    return inputKeyPressed(VK_KEYBOARD_BEGIN + sc) != 0;   /* a test script's keys too */
}

static u32 inputJoinOwnHeld(void)
{
    u32 b = 0;
    if (inputJoinKey(SDL_SCANCODE_RETURN) || inputJoinKey(SDL_SCANCODE_KP_ENTER)) b |= JOINP_JOIN | JOINP_GO;
    if (inputJoinKey(SDL_SCANCODE_SPACE)) b |= JOINP_JOIN;
    if (inputJoinKey(SDL_SCANCODE_ESCAPE) || inputJoinKey(SDL_SCANCODE_BACKSPACE)) b |= JOINP_LEAVE;
    if (!mouseLocked && (mouseButtons & SDL_BUTTON_LMASK)) b |= JOINP_CLICK;
    if (!mouseLocked && (mouseButtons & SDL_BUTTON_RMASK)) b |= JOINP_LEAVE;
    return b;
}

static u32 inputJoinPadHeld(SDL_GameController *pad)
{
    u32 b = 0;
    if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_A)) b |= JOINP_JOIN;
    if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_START)) b |= JOINP_JOIN | JOINP_GO;
    if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_B)) b |= JOINP_LEAVE;
    return b;
}

/* The players the join page needs before START plays: two for Multiplayer, one for couch co-op (front.c) */
static s32 s_joinMinimum = 2;

void inputJoinSetMinimum(s32 players)
{
    s_joinMinimum = players < 1 ? 1 : players;
}

s32 inputJoinMinimum(void)
{
    return s_joinMinimum;
}

static s32 inputJoinFind(s32 dev)
{
    for (s32 i = 0; i < s_joinCount; ++i) {
        if (s_joinDev[i] == dev) return i;
    }
    return -1;
}

static void inputJoinAdd(s32 dev)
{
    if (s_joinCount < INPUT_MAX_CONTROLLERS && inputJoinFind(dev) < 0) {
        s_joinDev[s_joinCount++] = dev;
        sysLogPrintf(LOG_NOTE, "input: join: %s is player %d", inputJoinName(s_joinCount - 1), s_joinCount);
    }
}

static void inputJoinRemove(s32 at)
{
    sysLogPrintf(LOG_NOTE, "input: join: player %d (%s) left", at + 1, inputJoinName(at));
    for (s32 i = at; i + 1 < s_joinCount; ++i) {
        s_joinDev[i] = s_joinDev[i + 1];
    }
    s_joinCount--;
}

/* Player p's device on the join page, as the page shows it */
const char *inputJoinName(s32 player)
{
    static char names[INPUT_MAX_CONTROLLERS][28];
    if (player < 0 || player >= s_joinCount) {
        return NULL;
    }
    if (s_joinDev[player] == JOIN_OWN) {
#if defined(GEVR_MOBILE) || defined(GEVR_IOS)
        return "Touch controls";
#else
        return "Keyboard and mouse";
#endif
    }
    const s32 slot = inputJoinSlotOf(s_joinDev[player]);
    const char *src = slot >= 0 ? SDL_GameControllerName(pads[slot]) : NULL;
    char *out = names[player];
    s32 n = 0;
    if (!src || !*src) {
        src = "Controller";
    }
    /* the folder's font: printable ASCII, and the page's width */
    for (; *src && n < (s32)sizeof(names[0]) - 1; ++src) {
        if (*src >= 32 && *src < 127) out[n++] = *src;
    }
    out[n] = '\0';
    return out;
}

s32 inputJoinCount(void)
{
    return s_joinCount;
}

/*
 * The join page opens with the device that chose Multiplayer as player 1:
 * one still holding its press, else the one that pressed last. What is held
 * now is no press of the page's.
 */
void inputJoinBegin(void)
{
    const u32 own = inputJoinOwnHeld();
    s32 first = JOIN_NONE;
    s_joinCount = 0;
    s_ownTap = 0;
    if (inputOwnJoins() && (own & (JOINP_JOIN | JOINP_CLICK))) {
        first = JOIN_OWN;
    }
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        s_joinWasPad[i] = pads[i] ? inputJoinPadHeld(pads[i]) : 0;
        s_joinPadWasId[i] = pads[i] ? (s32)inputControllerGetId(pads[i]) : JOIN_NONE;
        if (first == JOIN_NONE && inputJoinablePad(pads[i]) && (s_joinWasPad[i] & JOINP_JOIN)) {
            first = s_joinPadWasId[i];
        }
    }
    s_joinWasOwn = own;
    if (first == JOIN_NONE) {
        first = s_lastDevice;
    }
    if (first == JOIN_OWN ? !inputOwnJoins()
            : (first < 0 || inputJoinSlotOf(first) < 0 || !inputJoinablePad(pads[inputJoinSlotOf(first)]))) {
        first = JOIN_NONE;
    }
    sysLogPrintf(LOG_NOTE, "input: join page open (%d device%s could play)", inputJoinDeviceCount(),
                 inputJoinDeviceCount() == 1 ? "" : "s");
    if (first != JOIN_NONE) {
        inputJoinAdd(first);
    }
}

/*
 * The players sit down: the joined pads move to their slots (the own
 * controls' slot 0 left to them alone when they joined), the pads that did
 * not join wait in the slots left over, read by no player. One with no slot
 * left is closed until the seats clear. Each pad's lights show its player.
 */
static void inputSeatsCommit(void)
{
    SDL_GameController *order[INPUT_MAX_CONTROLLERS] = { NULL };
    s32 rumble[INPUT_MAX_CONTROLLERS] = { 0 };
    s32 device[INPUT_MAX_CONTROLLERS] = { -1, -1, -1, -1 };
    s32 placed[INPUT_MAX_CONTROLLERS] = { 0 };
    const s32 ownAt = inputJoinFind(JOIN_OWN);
    s32 slot = ownAt >= 0 ? 1 : 0;
    s32 gone[INPUT_MAX_CONTROLLERS];
    s32 ngone = 0;

    for (s32 p = 0; p < s_joinCount; ++p) {
        const s32 k = inputJoinSlotOf(s_joinDev[p]);
        if (s_joinDev[p] == JOIN_OWN) {
            s_seatSlot[p] = 0;
            continue;
        }
        if (k < 0) {
            gone[ngone++] = p;   /* its pad unplugged: an empty slot, below */
            continue;
        }
        order[slot] = pads[k];
        rumble[slot] = padsCfg[k].rumbleOn;
        device[slot] = padsCfg[k].deviceIndex;
        placed[k] = 1;
        s_seatSlot[p] = slot++;
    }
    /*
     * #393: a seat whose pad was unplugged reads one of the last slots, kept empty, until
     * its pad (or another) takes it back. It read slot 0, the own controls', so the
     * keyboard and mouse drove it too, and its player stood in player 1's way.
     */
    const s32 limit = INPUT_MAX_CONTROLLERS - ngone;
    for (s32 g = 0; g < ngone; ++g) {
        s_seatSlot[gone[g]] = limit + g;
    }
    for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
        if (!pads[k] || placed[k]) {
            continue;
        }
        if (slot < limit) {
            order[slot] = pads[k];
            rumble[slot] = padsCfg[k].rumbleOn;
            device[slot] = padsCfg[k].deviceIndex;
            slot++;
        } else {
            sysLogPrintf(LOG_NOTE, "input: '%s' waits for the next join (no slot left)", SDL_GameControllerName(pads[k]));
            SDL_GameControllerSetPlayerIndex(pads[k], -1);
            inputTriggerRelease(k);
            SDL_GameControllerClose(pads[k]);
        }
    }
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        pads[i] = order[i];
        padsCfg[i].rumbleOn = rumble[i];
        padsCfg[i].deviceIndex = order[i] ? device[i] : -1;
        connectedMask = order[i] ? (connectedMask | (1 << i)) : (connectedMask & ~(1 << i));
    }
    connectedMask |= 1;
    for (s32 p = s_joinCount; p < INPUT_MAX_CONTROLLERS; ++p) {
        s_seatSlot[p] = p;
    }
    s_seated = s_joinCount;
    s_ownSeated = ownAt >= 0;
    s_ownSeat = ownAt >= 0 ? ownAt : 0;
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        if (pads[i]) {
            s32 lights = -1;
            for (s32 p = 0; p < s_seated; ++p) {
                if (s_seatSlot[p] == i) lights = p;
            }
            SDL_GameControllerSetPlayerIndex(pads[i], lights);
        }
    }
    for (s32 p = 0; p < s_seated; ++p) {
        sysLogPrintf(LOG_NOTE, "input: seat: player %d is %s (slot %d)", p + 1, inputJoinName(p), s_seatSlot[p]);
    }
}

/* Back to no join: the pads in a row from slot 0 again (a TV's full pads first) */
void inputSeatsClear(void)
{
    SDL_GameController *order[INPUT_MAX_CONTROLLERS] = { NULL };
    s32 rumble[INPUT_MAX_CONTROLLERS] = { 0 };
    s32 device[INPUT_MAX_CONTROLLERS] = { -1, -1, -1, -1 };
    s32 n = 0;

    s_joinCount = 0;
    if (!s_seated) {
        return;
    }
    s_seated = 0;
    s_ownSeated = 0;
    s_ownSeat = 0;
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        s_seatSlot[i] = i;
        if (pads[i]) {
            order[n] = pads[i];
            rumble[n] = padsCfg[i].rumbleOn;
            device[n] = padsCfg[i].deviceIndex;
            n++;
        }
    }
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        pads[i] = order[i];
        padsCfg[i].rumbleOn = rumble[i];
        padsCfg[i].deviceIndex = order[i] ? device[i] : -1;
        connectedMask = order[i] ? (connectedMask | (1 << i)) : (connectedMask & ~(1 << i));
        if (pads[i]) {
            SDL_GameControllerSetPlayerIndex(pads[i], i);
        }
    }
    connectedMask |= 1;
    /* a pad closed for want of a slot (inputSeatsCommit) opens again */
    numJoysticks = SDL_NumJoysticks();
    for (s32 jidx = 0; jidx < numJoysticks; ++jidx) {
        if (SDL_IsGameController(jidx) && !inputPadIgnored(jidx)
                && inputControllerGetIndexById(SDL_JoystickGetDeviceInstanceID(jidx)) < 0) {
            for (s32 cidx = 0; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
                if (inputTryController(cidx, jidx)) {
                    break;
                }
            }
        }
    }
#ifdef GEVR_TVOS
    inputTvPadFirst();
#endif
    sysLogPrintf(LOG_NOTE, "input: seats cleared: every device is player 1's again, a further pad its own");
}

/* A device's new presses on the join page: -1 back to the mode select */
static s32 inputJoinPress(s32 dev, u32 fresh, s32 *go)
{
    const s32 at = inputJoinFind(dev);
    if (fresh & JOINP_LEAVE) {
        if (at >= 0) {
            inputJoinRemove(at);
            if (s_joinCount == 0) {
                return -1;   /* the last one out */
            }
        } else if (s_joinCount == 0) {
            return -1;
        }
        return 0;
    }
    if (at >= 0) {
        if (fresh & JOINP_GO) {
            *go = 1;
        }
    } else if (fresh & JOINP_JOIN) {
        inputJoinAdd(dev);
    }
    return 0;
}

/*
 * The join page's tick: 0 stays, 1 plays (the players are seated), 2 stays
 * with someone new or gone, -1 goes back. A device joins with A or START (Enter or Space, a click or a tap for
 * the own controls) and leaves with B (Escape or Backspace, a right click);
 * a joined one's START (Enter) plays once two have joined. A click on the
 * folder's tabs is theirs: the start tab plays, the previous one goes back.
 */
s32 inputJoinFrame(s32 onPrevTab, s32 onStartTab)
{
    s32 go = 0;
    s32 before[INPUT_MAX_CONTROLLERS];
    const s32 beforeCount = s_joinCount;
    memcpy(before, s_joinDev, sizeof(before));

    for (s32 p = s_joinCount - 1; p >= 0; --p) {
        if (s_joinDev[p] != JOIN_OWN && inputJoinSlotOf(s_joinDev[p]) < 0) {
            inputJoinRemove(p);   /* unplugged */
        }
    }

    const u32 ownHeld = inputJoinOwnHeld();
    u32 fresh = (ownHeld & ~s_joinWasOwn) | (s_ownTap ? JOINP_JOIN : 0);
    s_joinWasOwn = ownHeld;
    s_ownTap = 0;
    if (inputOwnJoins() && fresh) {
        if (fresh & JOINP_CLICK) {
            if (onPrevTab) {
                s_joinCount = 0;
                return -1;
            }
            if (onStartTab) {
                go = 1;
            } else {
                fresh |= JOINP_JOIN;
            }
        }
        if (inputJoinPress(JOIN_OWN, fresh, &go) < 0) {
            return -1;
        }
    }

    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        const s32 id = pads[i] ? (s32)inputControllerGetId(pads[i]) : JOIN_NONE;
        const u32 held = pads[i] ? inputJoinPadHeld(pads[i]) : 0;
        if (id != s_joinPadWasId[i]) {
            s_joinPadWasId[i] = id;   /* a pad new to the slot: what it holds is no press */
            s_joinWasPad[i] = held;
            continue;
        }
        const u32 padFresh = held & ~s_joinWasPad[i];
        s_joinWasPad[i] = held;
        if (padFresh && inputJoinablePad(pads[i]) && inputJoinPress(id, padFresh, &go) < 0) {
            return -1;
        }
    }

    if (go && s_joinCount >= s_joinMinimum) {
        inputSeatsCommit();
        return 1;
    }
    /* 2: someone joined or left (the page clicks) */
    return s_joinCount != beforeCount || memcmp(before, s_joinDev, sizeof(before)) != 0 ? 2 : 0;
}
#endif

/* The players the join page seated (0: none, every pad its slot's player) */
s32 inputSeated(void)
{
#ifdef GEVR_FLAT
    return s_seated;
#else
    return 0;
#endif
}

/* The slot (device) a player reads: its seat's, else its own number's */
s32 inputPlayerSlot(s32 player)
{
#ifdef GEVR_FLAT
    if (s_seated && player >= 0 && player < INPUT_MAX_CONTROLLERS) {
        return s_seatSlot[player];
    }
#endif
    return player;
}

#ifdef GEVR_FLAT
/*
 * Online split screen (docs/online-split-screen.md): a seat for each device
 * that joins. Alone, this machine's player reads slot 0 (the keyboard and
 * mouse, and the first pad) as ever. A pad that drives no one presses START
 * during the match to join: the match adds a local guest
 * (netRequestAddLocalGuest), and the seats are the offline join's
 * (inputSeatsCommit), player 1's device and each guest's pad in the match's
 * seat order, so the split grows as players join. The first pad joins too
 * when player 1 has been on the keyboard and mouse this stage (otherwise its
 * START is player 1's pause). A guest leaving (Drop Out, Remove) frees its
 * pad; alone again, the seats clear. (Owner, 2026-11-24: guests chosen up
 * front with no controller stood still, and the screen should split as
 * players 3 and 4 join.)
 */
static s32 s_onlineSlotDev[MAX_PLAYER_COUNT];   /* a local seat's device, by match slot: JOIN_OWN, a pad's id, JOIN_NONE */
static s32 s_onlineSlotDevSet;                    /* the table filled (inputOnlineReset, inputCouchCoopAdopt) */
static s32 s_onlinePending = JOIN_NONE;           /* a pad that asked to join, until the match answers */
static u32 s_onlinePendingUntil;
static s32 s_onlineLate = JOIN_NONE;                /* a pad whose drop-in timed out here: the host may yet seat it */
static u32 s_onlineLateUntil;
static s32 s_onlineSeats;                          /* the seats this set up (s_seated is then theirs) */
static s32 s_onlineHoldStart[MAX_PLAYER_COUNT];     /* a seat joined or taken back: the START that did it is not a pause */
static s32 s_onlineP1Dev = JOIN_NONE;              /* player 1's device while alone: JOIN_OWN or slot 0's pad */
static u32 s_onlineOwnBase;                        /* s_ownPresses when the stage began */
static s32 s_onlineStage = -1;
static s32 s_onlineWasActive;
static u8 s_onlinePadHeld[INPUT_MAX_CONTROLLERS];

/* A seat's device slot online: player 1's slot 0 alone; -1 for a seat whose pad is gone */
static s32 inputOnlineDevForSeat(s32 seat)
{
    if (seat < 0 || seat >= INPUT_MAX_CONTROLLERS) return -1;
    if (!s_onlineSeats || !s_seated) return seat == 0 ? 0 : -1;
    if (seat >= s_joinCount) return -1;
    if (s_joinDev[seat] != JOIN_OWN && inputJoinSlotOf(s_joinDev[seat]) < 0) return -1;
    return s_seatSlot[seat];
}

static s32 inputOnlineDevSeated(s32 id)
{
    extern int gevrNetSlotIsLocalHuman(int slot);
    for (s32 i = 0; i < MAX_PLAYER_COUNT; ++i) {
        if (s_onlineSlotDev[i] == id && gevrNetSlotIsLocalHuman(i)) return 1;
    }
    return 0;
}

static void inputOnlineReset(void)
{
    if (s_onlineSeats) {
        inputSeatsClear();
        s_onlineSeats = 0;
    }
    for (s32 i = 0; i < MAX_PLAYER_COUNT; ++i) {
        s_onlineSlotDev[i] = JOIN_NONE;
        s_onlineHoldStart[i] = 0;
    }
    s_onlineSlotDevSet = 1;
    for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) s_onlinePadHeld[k] = 0;
    s_onlinePending = JOIN_NONE;
    s_onlineLate = JOIN_NONE;
    s_onlineP1Dev = JOIN_NONE;
    s_onlineStage = -1;
}

/* The seats from the match's local players (and a pad waiting to join) */
static void inputOnlineSeatsSync(void)
{
    extern int netLocalSlotCount(void);
    extern int netSlotOfLocalSeat(int seat);
    extern int gevrNetSlotIsLocalHuman(int slot);
    const s32 count = netLocalSlotCount();
    s32 devs[INPUT_MAX_CONTROLLERS];
    s32 n = 0;

    for (s32 i = 0; i < MAX_PLAYER_COUNT; ++i) {
        if (!gevrNetSlotIsLocalHuman(i)) s_onlineSlotDev[i] = JOIN_NONE;
    }
    if (s_onlineLate != JOIN_NONE && SDL_TICKS_PASSED(SDL_GetTicks(), s_onlineLateUntil)) s_onlineLate = JOIN_NONE;
    if (s_onlinePending != JOIN_NONE || s_onlineLate != JOIN_NONE) {
        for (s32 seat = 1; seat < count; ++seat) {
            const s32 slot = netSlotOfLocalSeat(seat);
            if (slot >= 0 && slot < MAX_PLAYER_COUNT && s_onlineSlotDev[slot] == JOIN_NONE) {
                extern void gevrMpOptionsDropIn(s32 slot);
                /* the match took it; or, past the wait below, a host's late yes: the
                 * seat is still the pad's that asked */
                if (s_onlinePending != JOIN_NONE) {
                    s_onlineSlotDev[slot] = s_onlinePending;
                    s_onlinePending = JOIN_NONE;
                } else {
                    s_onlineSlotDev[slot] = s_onlineLate;
                    s_onlineLate = JOIN_NONE;
                }
                /* the START that joined, still held, opened the newcomer's watch and they stood still */
                s_onlineHoldStart[slot] = 1;
                /* the newcomer chooses their character in their own view first (mpmenu.c): in a
                 * deathmatch's warmup from the Multiplayer Options folder, which it comes back to */
                if (bossGetStageNum() != LEVELID_TITLE) gevrMpOptionsDropIn(slot);
                break;
            }
        }
    }
    if (s_onlinePending != JOIN_NONE && SDL_TICKS_PASSED(SDL_GetTicks(), s_onlinePendingUntil)) {
        /* refused (full, a team full: its notice says so), or the host is slow: kept a
         * minute in case its yes still comes, so the seat gets its pad */
        s_onlineLateUntil = SDL_GetTicks() + 60000;
        s_onlineLate = s_onlinePending;
        s_onlinePending = JOIN_NONE;
    }
    if (count >= 2 || s_onlinePending != JOIN_NONE) {
        for (s32 seat = 0; seat < count && n < INPUT_MAX_CONTROLLERS; ++seat) {
            const s32 slot = netSlotOfLocalSeat(seat);
            s32 d = slot >= 0 && slot < MAX_PLAYER_COUNT ? s_onlineSlotDev[slot] : JOIN_NONE;
            if (seat == 0 && d == JOIN_NONE) d = JOIN_OWN;
            devs[n++] = d;
        }
        if (s_onlinePending != JOIN_NONE && n < INPUT_MAX_CONTROLLERS) devs[n++] = s_onlinePending;
    }
    if (n == 0) {
        if (s_onlineSeats) {
            const s32 p1 = s_joinCount > 0 ? s_joinDev[0] : JOIN_NONE;
            inputSeatsClear();
            s_onlineSeats = 0;
            /* player 1 keeps the device they sat with until they press another: the pad of the one
             * who left was pressed last, and its START opened player 1's watch instead of joining again */
            if (p1 != JOIN_NONE) {
                s_onlineP1Dev = s_lastDevice = p1;
                if (p1 == JOIN_OWN) s_onlineOwnBase = s_ownPresses - 1;
            }
            sysLogPrintf(LOG_NOTE, "input: online seats cleared (one local player)");
        }
        return;
    }
    s32 same = s_onlineSeats == n && s_seated == n;
    for (s32 i = 0; same && i < n; ++i) same = s_joinDev[i] == devs[i];
    if (same) return;
    s_joinCount = n;
    for (s32 i = 0; i < n; ++i) s_joinDev[i] = devs[i];
    inputSeatsCommit();
    s_onlineSeats = n;
}

static void inputOnlineTickDropIn(void)
{
    extern int netLocalSlotCount(void);
    extern int netGetLocalSlot(void);
    extern int netRequestAddLocalGuest(const char *name, u8 chr_id, u8 input_class, const u8 loadout[4]);
    extern int gevrNativePauseOpen(void);
    if (!netIsActive() || g_gevrStereo) {
        if (s_onlineWasActive) {
            inputOnlineReset();
            s_onlineWasActive = 0;
        }
        return;
    }
    if (!s_onlineSlotDevSet) {
        /*
         * #393: from "no device" until a session fills it (a couch match's join page does,
         * inputCouchCoopAdopt). The table began zeroed, and 0 is a pad's id (the first one
         * SDL opened this run), so that pad was player 1's from the start: its START paused
         * player 1 instead of joining (inputOnlineDevSeated).
         */
        inputOnlineReset();
    }
    s_onlineWasActive = 1;
#ifdef GEVR_PC
    if (pcTestInputActive()) {
        /* a test script's keys and clicks set state, not events: counted here as a
         * real key's event is below (the own controls pressed something) */
        extern u32 pcTestInputOwnPresses(void);
        static u32 seen;
        const u32 n = pcTestInputOwnPresses();
        if (n != seen) {
            seen = n;
            s_lastDevice = JOIN_OWN;
            s_ownPresses++;
        }
    }
#endif
    const s32 stage = bossGetStageNum();
    if (stage != s_onlineStage) {
        s_onlineStage = stage;
        s_onlineOwnBase = s_ownPresses;
    }
    inputOnlineSeatsSync();
    const s32 count = netLocalSlotCount();
    const s32 ownUsed = s_ownPresses != s_onlineOwnBase;
    s32 joined = 0;
    /* the pre-match lobby takes a new pad's START as a match does: its seat gets a folder */
    if (stage == LEVELID_TITLE ? !gevrInMatchLobby()
                               : gevrNativePauseOpen() || gevrPauseFaceUp(netGetLocalSlot())) {
        for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) s_onlinePadHeld[k] = 0;
        /* the menus' clicks and keys are not the keyboard playing: a pad player who
         * clicked the pause window (Restart match) pauses with START again, not a
         * second player joining (2026-12-03) */
        s_onlineOwnBase = s_ownPresses;
    } else {
        for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
            SDL_GameController *pad = pads[k];
            if (!pad || !inputJoinablePad(pad)) {
                s_onlinePadHeld[k] = 0;
                continue;
            }
            const s32 id = (s32)inputControllerGetId(pad);
            const s32 pressed = inputPadButton(pad, SDL_CONTROLLER_BUTTON_START) != 0;
            const s32 fresh = pressed && !s_onlinePadHeld[k];
            s_onlinePadHeld[k] = pressed ? 1 : 0;
            if (!fresh || joined || s_onlinePending != JOIN_NONE || inputOnlineDevSeated(id)) continue;
            {
                /*
                 * #393: a pad plugged in again is a new device to SDL (a new id): its START
                 * takes back the seat a pad left, rather than asking for one more player.
                 */
                extern int gevrNetSlotIsLocalHuman(int slot);
                s32 back = -1;
                for (s32 i = 0; i < MAX_PLAYER_COUNT && back < 0; ++i) {
                    const s32 d = s_onlineSlotDev[i];
                    if (i != netGetLocalSlot() && gevrNetSlotIsLocalHuman(i) && d != JOIN_NONE && d != JOIN_OWN
                        && inputJoinSlotOf(d) < 0) {
                        back = i;
                    }
                }
                if (back >= 0) {
                    s_onlineSlotDev[back] = id;
                    s_onlineHoldStart[back] = 1;
                    joined = 1;
                    sysLogPrintf(LOG_NOTE, "input: '%s' takes back match slot %d's seat (its pad was unplugged)",
                                 SDL_GameControllerName(pad), back);
                    inputOnlineSeatsSync();
                    continue;
                }
            }
            s32 p1 = JOIN_NONE;
            if (count <= 1) {
                const s32 p1own = s_onlineP1Dev == JOIN_OWN && ownUsed;
                if (k == 0 && !p1own) continue;   /* player 1's pad: its START is player 1's */
                p1 = p1own || k == 0 || !pads[0] ? JOIN_OWN : (s32)inputControllerGetId(pads[0]);
            }
            if (count >= INPUT_MAX_CONTROLLERS) continue;
            if (p1 != JOIN_NONE) {
                const s32 me = netGetLocalSlot();
                if (me >= 0 && me < MAX_PLAYER_COUNT) s_onlineSlotDev[me] = p1;
            }
            s_onlinePending = id;
            s_onlinePendingUntil = SDL_GetTicks() + 4000;
            if (s_onlineLate == id) s_onlineLate = JOIN_NONE;   /* asked again: one pad, one seat */
            joined = 1;
            sysLogPrintf(LOG_NOTE, "input: '%s' asks to join as player %d", SDL_GameControllerName(pad), count + 1);
            if (netRequestAddLocalGuest(NULL, 0xFF, 2 /* NET_INPUT_PAD */, NULL) < 0) {
                s_onlinePending = JOIN_NONE;
            }
            inputOnlineSeatsSync();   /* the pad leaves player 1's slot now, before the game reads it */
        }
    }
    /* player 1's device while alone: the keyboard and mouse, or slot 0's pad */
    if (!joined && count <= 1 && s_onlinePending == JOIN_NONE) {
        if (s_lastDevice == JOIN_OWN) {
            s_onlineP1Dev = JOIN_OWN;
        } else if (pads[0] && s_lastDevice == (s32)inputControllerGetId(pads[0])) {
            s_onlineP1Dev = s_lastDevice;
        }
    }
}
#endif

#ifdef GEVR_FLAT
/*
 * A couch match with a seat to spare (net_core.c gevrCouchSeats: two or three
 * players, four loaded): a pad that did not join presses START and plays at
 * once as the next player, the screen splitting again (front.c
 * gevrCouchDropIn). Its START that dropped it in is not a pause.
 */
static s32 s_couchPadHeld[INPUT_MAX_CONTROLLERS];
static s32 s_couchHoldStart[INPUT_MAX_CONTROLLERS];   /* a player's START held from the drop-in */

static void inputCouchTickDropIn(void)
{
    extern int gevrCouchSeats(void);
    extern s32 gevrCouchDropIn(void);
    extern int gevrNativePauseOpen(void);
    const s32 seats = gevrCouchSeats();

    /* Players lowered on the options page after more joined: the match has the
     * fewer, and the rest go back to waiting pads that may drop in */
    if (!netIsActive() && seats >= 2 && s_seated > seats && s_joinCount > seats) {
        s_joinCount = seats;
        inputSeatsCommit();
    }
    if (netIsActive() || g_gevrStereo || seats < 2 || seats >= INPUT_MAX_CONTROLLERS || s_seated != seats
            || bossGetStageNum() == LEVELID_TITLE || gevrNativePauseOpen()) {
        for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) s_couchPadHeld[k] = 1;   /* a press already down is not one */
        return;
    }
    for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
        SDL_GameController *pad = pads[k];
        if (!pad || !inputJoinablePad(pad)) {
            s_couchPadHeld[k] = 0;
            continue;
        }
        const s32 id = (s32)inputControllerGetId(pad);
        const s32 pressed = inputPadButton(pad, SDL_CONTROLLER_BUTTON_START) != 0;
        const s32 fresh = pressed && !s_couchPadHeld[k];
        s_couchPadHeld[k] = pressed;
        if (!fresh || inputJoinFind(id) >= 0) continue;   /* a seated pad's START is its pause */
        const s32 player = gevrCouchDropIn();
        if (player < 0) return;
        sysLogPrintf(LOG_NOTE, "input: '%s' drops in as player %d", SDL_GameControllerName(pad), player + 1);
        s_joinDev[s_joinCount++] = id;
        inputSeatsCommit();
        s_couchHoldStart[player] = 1;
        for (s32 j = 0; j < INPUT_MAX_CONTROLLERS; ++j) s_couchPadHeld[j] = 1;   /* the pads moved slots */
        return;
    }
}
#endif

#ifdef GEVR_FLAT
/*
 * Couch co-op began (front.c, net_core.c netCouchCoopStart): the join page's
 * players become the party's local seats, each with the device it joined
 * with, as an online party's local guests are (inputOnlineSeatsSync).
 */
/*
 * Couch co-op's seats are an online party's, where the own controls (keyboard
 * and mouse, touch) are always the first seat: mouse look and the menus read
 * them there. Before the party starts, the own controls move to the front of
 * the join page's list; the pads keep their order after them.
 */
void inputJoinOwnFirst(void)
{
    const s32 own = inputJoinFind(JOIN_OWN);

    if (own <= 0) return;
    for (s32 i = own; i > 0; --i) s_joinDev[i] = s_joinDev[i - 1];
    s_joinDev[0] = JOIN_OWN;
    inputSeatsCommit();
}

void inputCouchCoopAdopt(void)
{
    extern int netSlotOfLocalSeat(int seat);

    for (s32 i = 0; i < MAX_PLAYER_COUNT; ++i) s_onlineSlotDev[i] = JOIN_NONE;
    s_onlineSlotDevSet = 1;
    for (s32 p = 0; p < s_joinCount; ++p) {
        const s32 slot = netSlotOfLocalSeat(p);
        if (slot >= 0 && slot < MAX_PLAYER_COUNT) s_onlineSlotDev[slot] = s_joinDev[p];
    }
    s_onlineP1Dev = s_joinCount > 0 ? s_joinDev[0] : JOIN_NONE;
    s_onlineSeats = 0;   /* the next sync commits them */
    sysLogPrintf(LOG_NOTE, "input: couch co-op: %d seat(s) from the join page", s_joinCount);
}
#endif

/* The player the keyboard and mouse (or the touch controls) drive offline */
s32 inputOwnPlayer(void)
{
#ifdef GEVR_FLAT
    return s_ownSeat;
#else
    return 0;
#endif
}

#ifdef GEVR_FLAT
/*
 * Solo (offline, no join): every pad is player 1's, whichever slot it took,
 * so one plugged in mid-mission plays at once (as does one a saved device
 * index put in a later slot). The slots player 1's read takes in, a bit each.
 */
static s32 inputSoloSlots(s32 idx)
{
    s32 mask = 1 << idx;
    if (idx == 0 && !s_seated && !netIsActive()) {
        for (s32 k = 1; k < INPUT_MAX_CONTROLLERS; ++k) {
            if (inputJoinablePad(pads[k])) {
                mask |= 1 << k;
            }
        }
    }
    return mask;
}

/* A pad in use this frame: a button, or a stick or trigger well off rest */
static s32 inputPadActive(SDL_GameController *pad)
{
    for (s32 b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) {
        if (inputPadButton(pad, b)) return 1;
    }
    for (s32 a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a) {
        const s32 v = a >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? inputPadTrigger(pad, a - SDL_CONTROLLER_AXIS_TRIGGERLEFT)
                                                          : SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)a);
        if (v > 12000 || v < -12000) return 1;
    }
    return 0;
}
#endif

/* The slot whose pad rumbles for a player: its seat's; solo, the pad played last */
s32 inputPlayerRumbleSlot(s32 player)
{
#ifdef GEVR_FLAT
    if (!s_seated && player == 0 && s_soloPadSlot > 0 && pads[s_soloPadSlot]) {
        return s_soloPadSlot;
    }
#endif
    return inputPlayerSlot(player);
}

static inline void inputInitAllControllers(void)
{
    SDL_GameControllerUpdate();

    numJoysticks = SDL_NumJoysticks();

    connectedMask = 1; // always report first controller as connected

    // first try to assign the controllers that we had last time
    // we're still free to check by device index before any controller device events fire
    for (s32 cidx = 0; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
        const s32 jidx = padsCfg[cidx].deviceIndex;
        if (jidx >= 0 && jidx < numJoysticks) {
            if (SDL_IsGameController(jidx) && !inputPadIgnored(jidx) && inputControllerGetIndexByDeviceIndex(jidx) < 0) {
                // using the full assign function in case user sets same index for several players
                if (inputTryController(cidx, jidx)) {
                    // success
                    continue;
                }
            }
            // nothing was there, forget it
            padsCfg[cidx].deviceIndex = -1;
        }
    }

    // now try autofilling the rest, starting with firstController
    for (s32 jidx = 0; jidx < numJoysticks; ++jidx) {
        if (SDL_IsGameController(jidx) && !inputPadIgnored(jidx) && inputControllerGetIndexByDeviceIndex(jidx) < 0) {
            for (s32 cidx = firstController; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
                if (inputTryController(cidx, jidx)) {
                    break;
                }
            }
        }
    }

#ifdef GEVR_TVOS
    inputTvPadFirst();
#endif

    const s32 overrideMask = (1 << fakeControllers) - 1;
    if (overrideMask) {
        connectedMask = overrideMask;
    }
}

#ifdef GEVR_WEB
/*
 * The page's controller picker changed (app.js, web_host.c gevrWebPadRescan):
 * a pad it no longer allows goes, one it allows now comes in. Which it allows
 * is inputPadIgnored's question to the page (pcTestInputPadAllowed).
 */
void inputPadsRescan(void)
{
    SDL_GameControllerUpdate();
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        if (pads[i]) {
            const s32 jidx = inputDeviceIndexFromId(inputControllerGetId(pads[i]));
            if (jidx < 0 || inputPadIgnored(jidx)) {
                inputCloseController(i);
                padsCfg[i].deviceIndex = -1;
            }
        }
    }
    numJoysticks = SDL_NumJoysticks();
    for (s32 jidx = 0; jidx < numJoysticks; ++jidx) {
        if (!SDL_IsGameController(jidx) || inputPadIgnored(jidx)
                || inputControllerGetIndexById(SDL_JoystickGetDeviceInstanceID(jidx)) >= 0) {
            continue;
        }
        for (s32 cidx = firstController; cidx < INPUT_MAX_CONTROLLERS; ++cidx) {
            if (cidx == 0 && s_ownSeated) {
                continue;   /* the own controls' slot in a split screen (inputSeatsCommit) */
            }
            if (inputTryController(cidx, jidx)) {
                break;
            }
        }
    }
}
#endif

#ifdef GEVR_IOS
/*
 * The iPad app on Vision Pro: visionOS also turns a connected pad into key
 * presses for the app (user reports, 2026-11-14: the walking stick arrived as
 * the arrow keys, which the stick binds read as a look; A as Return, which is
 * Start). The pad plays through GameController, so while one is connected these
 * keys are not a keyboard's. Text still types through SDL_TEXTINPUT, and any
 * other key is untouched.
 */
static s32 inputIosPadKeyIgnored(const u32 scancode)
{
    switch (scancode) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
            for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
                if (pads[i]) {
                    return 1;
                }
            }
            break;
        default:
            break;
    }
    return 0;
}
#endif

#ifdef GEVR_TVOS
int gevrTvRemoteHeld(int *dx, int *dy, int *centre);   // port/ios/ios_app.m
#endif
#ifdef GEVR_IOS
void pcReportForeground(int active);   // port/pc/pc_reports.cpp
void gevrIosDualSenseFeel(int right, int mode, float start, float end, float force0, float force1);   // port/ios/ios_app.m
void gevrIosDualSenseBuzz(int right, float start, float amp, float freq);   // port/ios/ios_app.m
#endif

static int inputEventFilter(void *data, SDL_Event *event)
{
    extern volatile int g_gevrAppBackgrounded;

    switch (event->type) {
        /* the player's hand on the mouse, a key, a finger or a pad: the file
         * select's attract timeout starts again (front.c gevrMenuActivity) */
        case SDL_MOUSEWHEEL:
        case SDL_MOUSEMOTION:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_KEYDOWN:
        case SDL_FINGERDOWN:
        case SDL_FINGERMOTION:
        case SDL_CONTROLLERBUTTONDOWN:
            gevrMenuActivity();
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (event->caxis.value > 16000 || event->caxis.value < -16000) gevrMenuActivity();
            break;
        default:
            break;
    }

    switch (event->type) {
        /*
         * Android pauses the game thread inside SDL's event pump (not the
         * frame wait) while the app is in the background, e.g. a sleeping
         * headset. SDL sends these on that thread just before it blocks and
         * just after it resumes; the frame watchdog leaves a pause alone.
         */
        case SDL_APP_WILLENTERBACKGROUND:
        case SDL_APP_DIDENTERBACKGROUND:
            g_gevrAppBackgrounded = 1;
            {
                /* a settings save the writer thread still has: on disk before
                 * the system may end the app in the background */
                extern void vrSettingsFlush(void);
                vrSettingsFlush();
                gevrLogFlush(1000);
            }
#ifdef GEVR_IOS
            /*
             * The crash-report marker out of the foreground, as the Quest's
             * onPause (pc_reports.cpp). iOS ends an app with no exit (atexit
             * never runs): swiped away in the app switcher, it is killed in the
             * background, and the marker left set offered a crash report at the
             * next start (user, iPhone, 2026-11-14).
             */
            pcReportForeground(0);
#endif
            break;
        case SDL_APP_WILLENTERFOREGROUND:
        case SDL_APP_DIDENTERFOREGROUND:
            g_gevrAppBackgrounded = 0;
#ifdef GEVR_IOS
            pcReportForeground(1);
#endif
            break;

        case SDL_CONTROLLERDEVICEADDED:
            // inputInitAllControllers() may have opened it already (MFi pads connect
            // asynchronously); a second slot for it would outlive its removal. The event
            // names a device index, the open pads are known by instance id (#393: once a
            // pad was plugged in again its new id could equal a later pad's index, and
            // that pad was taken for one already open and never opened)
            if (inputControllerGetIndexById(SDL_JoystickGetDeviceInstanceID(event->cdevice.which)) >= 0
                || inputPadIgnored(event->cdevice.which)) {
                break;
            }
            for (s32 i = firstController; i < INPUT_MAX_CONTROLLERS; ++i) {
#ifdef GEVR_FLAT
                if (i == 0 && s_ownSeated) {
                    continue;   /* the own controls' slot in a split screen (inputSeatsCommit) */
                }
#endif
                if (!pads[i]) {
                    pads[i] = SDL_GameControllerOpen(event->cdevice.which);
                    if (pads[i]) {
                        inputInitController(i, event->cdevice.which);
                    }
                    break;
                }
            }
#ifdef GEVR_TVOS
            inputTvPadFirst();   // a pad connected after the Siri Remote
#endif
            break;

        case SDL_CONTROLLERDEVICEREMOVED: {
            SDL_GameController *ctrl = SDL_GameControllerFromInstanceID(event->cdevice.which);
            struct padtaps *taps = inputPadTaps(event->cdevice.which, 0);
            if (taps) taps->used = 0;   /* its id is no other pad's, plugged in again either */
            // every slot holding it, not just the first
            for (s32 idx = 0; ctrl && idx < INPUT_MAX_CONTROLLERS; ++idx) {
                if (pads[idx] == ctrl) {
                    inputCloseController(idx);
                    padsCfg[idx].deviceIndex = -1;
                }
            }
#ifdef GEVR_TVOS
            inputTvPadFirst();   // player 1's pad gone: the remote, or another pad
#endif
            break;
        }

        case SDL_JOYDEVICEADDED:
        case SDL_JOYDEVICEREMOVED:
            numJoysticks = SDL_NumJoysticks(); // joystick count has changed
            break;

        case SDL_MOUSEWHEEL:
            mouseWheel = event->wheel.y;
            if (!lastKey && mouseWheel) {
                lastKey = (mouseWheel < 0) + VK_MOUSE_WHEEL_UP;
            }
            break;

#ifdef GEVR_FLAT
        case SDL_MOUSEMOTION:
            mouseFromTouch = event->motion.which == SDL_TOUCH_MOUSEID;
            break;

#endif
        case SDL_MOUSEBUTTONUP:
#ifdef GEVR_FLAT
            mouseFromTouch = event->button.which == SDL_TOUCH_MOUSEID;
#endif
            inputMouseMoved(SDL_BUTTON(event->button.button), 0);
            break;

        case SDL_KEYUP:
            inputKeyMoved((u32)event->key.keysym.scancode, 0);
            break;

        case SDL_CONTROLLERBUTTONUP:
            if (event->cbutton.button < SDL_CONTROLLER_BUTTON_MAX) inputPadLetGo(event->cbutton.which, 1u << event->cbutton.button);
            break;

        case SDL_MOUSEBUTTONDOWN:
#ifdef GEVR_FLAT
            mouseFromTouch = event->button.which == SDL_TOUCH_MOUSEID;
            if (MOUSE_IS_FINGER()) break;
#endif
            if (!lastKey) {
                lastKey = VK_MOUSE_BEGIN - 1 + event->button.button;
            }
            s_promptDevice = INPUT_DEVICE_KBM;
            inputMouseMoved(SDL_BUTTON(event->button.button), 1);
#ifdef GEVR_FLAT
            s_lastDevice = JOIN_OWN;
            s_ownPresses++;
#endif
            break;

        case SDL_KEYDOWN:
#ifdef GEVR_IOS
            if (inputIosPadKeyIgnored((u32)event->key.keysym.scancode)) {
                break;
            }
#endif
            if (!lastKey && !event->key.repeat) {
                lastKey = VK_KEYBOARD_BEGIN + event->key.keysym.scancode;
            }
            s_promptDevice = INPUT_DEVICE_KBM;
            if (!event->key.repeat) inputKeyMoved((u32)event->key.keysym.scancode, 1);
#ifdef GEVR_FLAT
            s_lastDevice = JOIN_OWN;   /* the join page's player 1, if it chose Multiplayer */
            if (!event->key.repeat) s_ownPresses++;
#endif
            break;

#ifdef GEVR_FLAT
        case SDL_FINGERDOWN:
            s_lastDevice = JOIN_OWN;
            s_ownPresses++;
            s_ownTap = 1;
            s_promptDevice = INPUT_DEVICE_TOUCH;
            break;
#endif

        case SDL_CONTROLLERBUTTONDOWN:
#ifdef GEVR_FLAT
            s_lastDevice = event->cbutton.which;
#endif
            s_promptDevice = INPUT_DEVICE_PAD;
            s_promptPad = event->cbutton.which;
            if (event->cbutton.button < SDL_CONTROLLER_BUTTON_MAX) inputPadTap(event->cbutton.which, 1u << event->cbutton.button, 1);
            if (!lastKey) {
                lastKey = VK_JOY1_BEGIN + event->cbutton.button;
                SDL_GameController *ctrl = SDL_GameControllerFromInstanceID(event->cdevice.which);
                const s32 idx = inputControllerGetIndex(ctrl);
                if (idx >= 0) {
                    lastKey += idx * INPUT_MAX_CONTROLLER_BUTTONS;
                }
            }
            break;

        case SDL_CONTROLLERAXISMOTION:
            /* a stick or trigger pushed well past its rest: the pad is in hand */
            if (event->caxis.value > 16000 || event->caxis.value < -16000) {
                s_promptDevice = INPUT_DEVICE_PAD;
                s_promptPad = event->caxis.which;
            }
            if (event->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || event->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                static u8 trigDown[INPUT_MAX_CONTROLLERS][2];
                SDL_GameController *ctrl = SDL_GameControllerFromInstanceID(event->cdevice.which);
                const s32 idx = inputControllerGetIndex(ctrl);
                const s32 tidx = event->caxis.axis - SDL_CONTROLLER_AXIS_TRIGGERLEFT;
                inputTriggerMoved(event->caxis.which, tidx, event->caxis.value > inputTrigFireAxis(idx, tidx));
                const u8 nowDown = event->caxis.value > TRIG_THRESHOLD ? 1 : 0;
                const s32 slot = (idx >= 0 && idx < INPUT_MAX_CONTROLLERS) ? idx : 0;
                if (nowDown && !trigDown[slot][tidx] && !lastKey) {
                    lastKey = VK_JOY1_LTRIG + tidx + slot * INPUT_MAX_CONTROLLER_BUTTONS;
                }
                trigDown[slot][tidx] = nowDown;
            }
            break;

        case SDL_TEXTINPUT:
            for (const char *c = event->text.text; *c; c++) {
                if ((u8)*c >= 0x20 && (u8)*c < 0x80 && s_textHead - s_textTail < INPUT_TEXT_QUEUE) {
                    s_textQueue[s_textHead % INPUT_TEXT_QUEUE] = *c;
                    s_textHead++;
                }
            }
            break;

        default:
            break;
    }

    return 0;
}

static inline void inputGetScancodeName(const SDL_Scancode sc, char *out, size_t len)
{
    const char *scname = SDL_GetScancodeName(sc);
    if (scname) {
        strncpy(out, scname, len - 1);
        for (u32 i = 0; i < len && out[i]; ++i) {
            if (out[i] == ' ') {
                out[i] = '_';
            } else {
                out[i] = toupper(out[i]);
            }
        }
    } else {
        snprintf(out, len, "KEY%d", (s32)sc);
    }
}

static inline void inputInitKeyNames(void)
{

    for (SDL_Scancode key = SDL_SCANCODE_A; key <= SDL_SCANCODE_SPACE; ++key) {
        inputGetScancodeName(key, vkNames[key], sizeof(vkNames[key]));
    }

    // special characters
    for (SDL_Scancode key = SDL_SCANCODE_MINUS; key < SDL_SCANCODE_CAPSLOCK; ++key) {
        strcpy(vkNames[key], vkPunctNames[key - SDL_SCANCODE_MINUS]);
    }

    for (SDL_Scancode key = SDL_SCANCODE_CAPSLOCK; key <= SDL_SCANCODE_NUMLOCKCLEAR; ++key) {
        inputGetScancodeName(key, vkNames[key], sizeof(vkNames[key]));
    }

    // keypad names
    strcpy(vkNames[SDL_SCANCODE_KP_DIVIDE], "KP_DIVIDE");
    strcpy(vkNames[SDL_SCANCODE_KP_MULTIPLY], "KP_MULTIPLY");
    strcpy(vkNames[SDL_SCANCODE_KP_MINUS], "KP_MINUS");
    strcpy(vkNames[SDL_SCANCODE_KP_PLUS], "KP_PLUS");
    strcpy(vkNames[SDL_SCANCODE_KP_ENTER], "KP_ENTER");
    strcpy(vkNames[SDL_SCANCODE_KP_PERIOD], "KP_PERIOD");
    strcpy(vkNames[SDL_SCANCODE_KP_EQUALS], "KP_EQUALS");
    for (SDL_Scancode key = SDL_SCANCODE_KP_1; key < SDL_SCANCODE_KP_0; ++key) {
        char tmp[8] = "KP_1";
        tmp[3] = '1' + (key - SDL_SCANCODE_KP_1);
        strcpy(vkNames[key], tmp);
    }

    for (SDL_Scancode key = SDL_SCANCODE_LCTRL; key <= SDL_SCANCODE_RGUI; ++key) {
        inputGetScancodeName(key, vkNames[key], sizeof(vkNames[key]));
    }

    // mouse names
    for (u32 vk = VK_MOUSE_BEGIN; vk < VK_JOY1_BEGIN; ++vk) {
        strcpy(vkNames[vk], vkMouseNames[vk - VK_MOUSE_BEGIN]);
    }



    // joystick names
    for (u32 vk = VK_JOY1_BEGIN; vk < VK_TOTAL_COUNT; ++vk) {
        const u32 jidx = (vk - VK_JOY1_BEGIN) / INPUT_MAX_CONTROLLER_BUTTONS;
        const u32 jbtn = (vk - VK_JOY1_BEGIN) % INPUT_MAX_CONTROLLER_BUTTONS;
        strcpy(vkNames[vk], vkJoyNames[jbtn]);
        vkNames[vk][3] = '1' + jidx;
    }



}

/* one action's binds as the ini writes them */
static void inputBindString(const s32 ctrl, const u32 ck)
{
    char *bindstr = bindStrs[ctrl][ck];
    bindstr[0] = '\0';
    for (s32 b = 0; b < INPUT_MAX_BINDS; ++b) {
        if (binds[ctrl][ck][b]) {
            if (b) {
                strncat(bindstr, ", ", MAX_BIND_STR - 1);
            }
            strncat(bindstr, inputGetKeyName(binds[ctrl][ck][b]), MAX_BIND_STR - 1);
        }
    }
    if (!bindstr[0]) {
        strcpy(bindstr, "NONE");
    }
}

void inputSaveBinds(void)
{
#ifdef GEVR_FLAT
    for (s32 i = 0; i < MAXCONTROLLERS; ++i) {
        for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
            inputBindString(i, ck);
        }
    }
#else
    /* A headset build never reads the ini's binds (inputInit), and its ini may be the flat game's: the
     * PC's one folder, or cloud sync's. It wrote its own defaults over the player's as it closed; their
     * lines stay as they came. */
    (void)inputBindString;
#endif
}

static inline void inputParseBindString(const s32 ctrl, const u32 ck, char *bindstr)
{
    if (!bindstr[0]) {
        // empty string, keep defaults
        return;
    }

    // unbind all first
    memset(binds[ctrl][ck], 0, sizeof(binds[ctrl][ck]));

    if (!strcasecmp(bindstr, "NONE")) {
        // explicitly nothing bound
        return;
    }

    char copy[MAX_BIND_STR];
    strncpy(copy, bindstr, sizeof(copy) - 1);
    copy[sizeof(copy) - 1] = '\0';

    const char *tok = strtok(copy, ", ");
    while (tok) {
        if (tok[0]) {
            const s32 vk = inputGetKeyByName(tok);
            if (vk > 0) {
                inputKeyBind(ctrl, ck, -1, vk);
            }
        }
        tok = strtok(NULL, ", ");
    }
}

/*
 * An action whose defaults came after players saved their binds (Drop weapon's
 * G and R3, #409): an ini without its line keeps the defaults, which are applied
 * first, so a key the player's ini binds to another action would do both. The
 * default gives that key up; keys the player's binds leave free keep it.
 */
static void inputDefaultBindsYield(const s32 ctrl, const u32 newck)
{
    if (bindStrs[ctrl][newck][0]) {
        return;   /* the ini says what this action has */
    }
    u32 kept[INPUT_MAX_BINDS] = { 0 };
    s32 n = 0;
    for (s32 b = 0; b < INPUT_MAX_BINDS; ++b) {
        const u32 vk = binds[ctrl][newck][b];
        s32 taken = 0;
        for (u32 ck = 0; vk && ck < CK_TOTAL_COUNT && !taken; ++ck) {
            if (ck == newck || !bindStrs[ctrl][ck][0]) continue;
            if (newck == CK_VIEW && ck >= CK_SPEC_SELECT && ck <= CK_SPEC_FLOOR) continue;   /* never read together */
            for (s32 o = 0; o < INPUT_MAX_BINDS; ++o) {
                taken = taken || binds[ctrl][ck][o] == vk;
            }
        }
        if (vk && !taken) {
            kept[n++] = vk;
        }
    }
    memcpy(binds[ctrl][newck], kept, sizeof(kept));
}

static inline s32 inputVkIsGamepad(u32 vk);
static u32 inputVkForPad(s32 idx, u32 vk);

/* every pad button of an action, as the ini has them: the Gamepad tab shows two, the ini holds four */
static void inputPadBindsGet(s32 c, u32 out[CK_TOTAL_COUNT][INPUT_MAX_BINDS])
{
    memset(out, 0, CK_TOTAL_COUNT * sizeof(out[0]));
    for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
        for (s32 i = 0, n = 0; i < INPUT_MAX_BINDS; ++i) {
            const u32 vk = binds[c][ck][i];
            if (inputVkIsGamepad(vk)) out[ck][n++] = (vk - VK_JOY_BEGIN) % INPUT_MAX_CONTROLLER_BUTTONS + 1;
        }
    }
}

/*
 * An ini from before the Gamepad tab was every pad's has player 1's layout changed and the
 * others' as they came: they take player 1's (#443), its left stick's settings too. A layout of
 * a player's own, written in the ini by hand, stays.
 */
static void inputPadBindsShare(void)
{
    static const struct controllercfg stockCfg = CONTROLLERCFG_DEFAULT;
    static u32 first[CK_TOTAL_COUNT][INPUT_MAX_BINDS], mine[CK_TOTAL_COUNT][INPUT_MAX_BINDS], stock[CK_TOTAL_COUNT][INPUT_MAX_BINDS];
    inputPadBindsGet(0, first);
    for (s32 c = 1; c < INPUT_MAX_CONTROLLERS; ++c) {
        struct controllercfg *cfg = &padsCfg[c];
        if (cfg->swapSticks == stockCfg.swapSticks
                && memcmp(cfg->sens, stockCfg.sens, 2 * sizeof(cfg->sens[0])) == 0
                && memcmp(cfg->deadzone, stockCfg.deadzone, 2 * sizeof(cfg->deadzone[0])) == 0) {
            cfg->swapSticks = padsCfg[0].swapSticks;
            memcpy(cfg->sens, padsCfg[0].sens, 2 * sizeof(cfg->sens[0]));
            memcpy(cfg->deadzone, padsCfg[0].deadzone, 2 * sizeof(cfg->deadzone[0]));
        }
        u32 keep[CK_TOTAL_COUNT][INPUT_MAX_BINDS];
        inputPadBindsGet(c, mine);
        memcpy(keep, binds[c], sizeof(keep));
        inputSetDefaultKeyBinds(c, 0);
        inputPadBindsGet(c, stock);
        memcpy(binds[c], keep, sizeof(keep));
        if (memcmp(mine, stock, sizeof(mine)) != 0 || memcmp(mine, first, sizeof(mine)) == 0) continue;
        for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
            u32 row[INPUT_MAX_BINDS] = { 0 };
            s32 n = 0;
            for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
                if (binds[c][ck][i] && !inputVkIsGamepad(binds[c][ck][i])) row[n++] = binds[c][ck][i];
            }
            for (s32 i = 0; i < INPUT_MAX_BINDS && first[ck][i] && n < INPUT_MAX_BINDS; ++i) {
                row[n++] = inputVkForPad(c, VK_JOY_BEGIN + first[ck][i] - 1);
            }
            memcpy(binds[c][ck], row, sizeof(row));
        }
        sysLogPrintf(LOG_NOTE, "input: player %d's pad takes player 1's buttons", c + 1);
    }
}

/*
 * Every ini names every bind (they are saved as the game closes), so X stayed A's double for whoever
 * had played before it became Previous weapon. Once per ini (Input.PadLayout): a pad whose Next weapon
 * is still the old default, A and X, and whose Previous weapon has no button, gets the new one. A
 * layout changed by hand stays, and so does X put back on Next weapon afterwards.
 */
#ifdef GEVR_FLAT
static void inputPadPrevWeaponMigrate(const s32 ctrl)
{
    const u32 a = inputVkForPad(ctrl, VK_JOY_BEGIN + SDL_CONTROLLER_BUTTON_A);
    const u32 x = inputVkForPad(ctrl, VK_JOY_BEGIN + SDL_CONTROLLER_BUTTON_X);
    s32 hasA = 0, hasX = -1, others = 0, room = -1;
    for (s32 b = 0; b < INPUT_MAX_BINDS; ++b) {
        const u32 vk = binds[ctrl][CK_A][b];
        if (vk == a) hasA = 1;
        else if (vk == x) hasX = b;
        else if (inputVkIsGamepad(vk)) others = 1;
        if (inputVkIsGamepad(binds[ctrl][CK_PREV_WEAPON][b])) others = 1;
        if (!binds[ctrl][CK_PREV_WEAPON][b] && room < 0) room = b;
    }
    if (!hasA || hasX < 0 || others || room < 0) return;
    for (s32 b = hasX; b < INPUT_MAX_BINDS; ++b) {
        binds[ctrl][CK_A][b] = b + 1 < INPUT_MAX_BINDS ? binds[ctrl][CK_A][b + 1] : 0;
    }
    binds[ctrl][CK_PREV_WEAPON][room] = x;
    inputBindString(ctrl, CK_A);
    inputBindString(ctrl, CK_PREV_WEAPON);
    sysLogPrintf(LOG_NOTE, "input: player %d's pad: X is Previous weapon now", ctrl + 1);
}
#endif

static inline void inputLoadBinds(void)
{
    for (s32 i = 0; i < MAXCONTROLLERS; ++i) {
        for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
            inputParseBindString(i, ck, bindStrs[i][ck]);
        }
#ifdef GEVR_FLAT
        if (padLayout < 1) inputPadPrevWeaponMigrate(i);
#endif
        inputDefaultBindsYield(i, CK_DROP_WEAPON);
        inputDefaultBindsYield(i, CK_VIEW);
    }
#ifdef GEVR_FLAT
    padLayout = 1;
#endif
    inputPadBindsShare();
}

void inputLoadBindsNow(void)
{
    inputLoadBinds();
}

s32 inputInit(void)
{
    // Set SDL hints before initializing the controller subsystem.
    /*   if (useHIDAPI) {
   #if SDL_VERSION_ATLEAST(2, 0, 12)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 0, 14)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 0, 22)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_SWITCH, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_JOY_CONS, "1");
           // the two hints below enable Rumble and Motion Sensor for PS4/5 pads connected via bluetooth
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 23, 2)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_COMBINE_JOY_CONS, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 25, 1)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 26, 0)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_WII, "1");
   #endif
   #if SDL_VERSION_ATLEAST(2, 30, 0)
           SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "1");
   #endif
       }
       if (useRawInput) {
           SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "1");
           SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT_CORRELATE_XINPUT, "1");
       }

       if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER | SDL_INIT_HAPTIC)) {
           SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER | SDL_INIT_HAPTIC);
       }

       // try to load controller db from an external file in the save folder
       if (fsFileSize("$S/" CONTROLLERDB_FNAME)) {
           const char *dbpath = fsFullPath("$S/" CONTROLLERDB_FNAME);
           const s32 dbcount = SDL_GameControllerAddMappingsFromFile(dbpath);
           if (dbcount >= 0) {
               sysLogPrintf(LOG_NOTE, "input: added %d controller mappings from %s", dbcount, dbpath);
           }
       }
   */
#ifdef GEVR_PC
    /* The PC game has pads: the controller setup above, as the Perfect Dark
     * port had it (the headset reads its controllers through OpenXR). */
    if (useHIDAPI) {
#if SDL_VERSION_ATLEAST(2, 0, 22)
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_SWITCH, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_JOY_CONS, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1");
#endif
#if SDL_VERSION_ATLEAST(2, 23, 2)
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_COMBINE_JOY_CONS, "1");
#endif
#if SDL_VERSION_ATLEAST(2, 25, 1)
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3, "1");
#endif
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_WII, "1");
#endif
#if SDL_VERSION_ATLEAST(2, 30, 0)
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "1");
#endif
    }
    if (useRawInput) {
        SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT_CORRELATE_XINPUT, "1");
    }
    /* each on its own: the browser's SDL has no haptics, the pair failed, and SDL
     * took the controllers back down with it: no pad ever opened in the web game
     * (found 2026-12-05). A pad's rumble needs no haptics. */
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        sysLogPrintf(LOG_WARNING, "input: no game controllers: %s", SDL_GetError());
    }
    if (!SDL_WasInit(SDL_INIT_HAPTIC) && SDL_InitSubSystem(SDL_INIT_HAPTIC) != 0) {
        sysLogPrintf(LOG_NOTE, "input: no haptics: %s", SDL_GetError());
    }
    // a controller db beside the game adds pads SDL doesn't know
    if (fsFileSize("$S/" CONTROLLERDB_FNAME) >= 0) {
        const char *dbpath = fsFullPath("$S/" CONTROLLERDB_FNAME);
        const s32 dbcount = SDL_GameControllerAddMappingsFromFile(dbpath);
        if (dbcount >= 0) {
            sysLogPrintf(LOG_NOTE, "input: added %d controller mappings from %s", dbcount, dbpath);
        }
    }
#endif

#if defined(ANDROID) && !defined(GEVR_PC)
    /* The headset (and an Android phone) opens a pad too: in the headset it
     * answers as a Touch pair (inputPadVrState, vr_input.cpp gevrPadAsTouch).
     * SDL's Java side already passes a pad's events on (SDLActivity). */
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER)) {
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
            sysLogPrintf(LOG_WARNING, "input: no game controllers: %s", SDL_GetError());
        }
    }
#endif

    inputInitAllControllers();

    // since the main event loop is elsewhere, we can receive some events we need using a watcher
    SDL_AddEventWatch(inputEventFilter, NULL);

    inputInitKeyNames();

    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        inputSetDefaultKeyBinds(i, 0);
    }

#ifndef GEVR_FLAT
    // Setup VR bindings
    inputSetupVRBindings(0);
#else
    /* No tracked controllers in a flat game. The VR binds take each button's
     * first slot, which on the PC is the keyboard's: Enter stopped being
     * Start, and Q, E and F their buttons (found testing rivas_10's menu
     * report, 2026-11-12; port/pc/package/README.txt lists them). */
#endif

    if (mouseLockMode != MLOCK_AUTO) {
        inputLockMouse(mouseLockMode);
    }

    // update the axis maps
    // NOTE: by default sticks get swapped for 1.2: "right stick" here means left stick on your controller
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        inputControllerSetSticksSwapped(i, padsCfg[i].swapSticks);
    }

#ifdef GEVR_FLAT
    inputLoadBinds();
#endif
#if defined(GEVR_PC_FLAT) && SDL_VERSION_ATLEAST(2, 0, 26)
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, useRawInput ? "0" : "1");
#endif



    return connectedMask;
}

#ifdef GEVR_FLAT
/*
 * The Diorama on a flat screen (gevr_flat_diorama.h): this frame's twin stick for this machine's
 * player, taken out of the game's own pad by inputFlatDioTake: the move stick walks him by the
 * view (gevrMoveStickX/Y), the look stick aims, and Aim held turns and tilts the table with it. Shift
 * does too, and Ctrl zooms, keys of its own while they are bound to nothing else. Aim and Alt aim
 * together are a headset's two grips (inputStickHolds): the look stick zooms, the move stick lifts the
 * ceilings' cut, A steps the roofs and B sets it all back.
 */
static struct { f32 move[2], stick[2], roof; s32 aim, both, roofs, reset; s32 wheel; } s_flatDio;

static s32 inputFlatDioKey(s32 left, s32 right)
{
    const s32 keys[2] = { left, right };
    for (s32 i = 0; i < 2; i++) {
        s32 taken = 0;
        for (u32 ck = 0; ck < CK_TOTAL_COUNT && !taken; ++ck) {
            if (ck >= CK_SPEC_SELECT && ck <= CK_SPEC_FLOOR) continue;
            if (ck == CK_CROUCH && (keys[i] == SDL_SCANCODE_LCTRL || keys[i] == SDL_SCANCODE_RCTRL)) continue;   /* its Ctrl gives way (inputCrouchPressed) */
            for (s32 b = 0; b < INPUT_MAX_BINDS; ++b) taken |= binds[0][ck][b] == (u32)keys[i];
        }
        if (!taken && inputKeyPressed(keys[i])) return 1;
    }
    return 0;
}
/* a pad's stick click, whatever it is bound to */
static bool inputPadClick(s32 slot, SDL_GameControllerButton button)
{
    return inputKeyPressed(VK_JOY_BEGIN + slot * INPUT_MAX_CONTROLLER_BUTTONS + button) != 0;
}
/* ...and for the holds (inputStickHolds): not one the player gave an action a hold would do too */
static bool inputPadClickHold(s32 slot, SDL_GameControllerButton button)
{
    const u32 vk = VK_JOY_BEGIN + slot * INPUT_MAX_CONTROLLER_BUTTONS + button;
    for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
        if (ck == CK_DROP_WEAPON || ck == CK_TALK || (ck >= CK_SPEC_SELECT && ck <= CK_SPEC_FLOOR)) continue;
        for (s32 b = 0; b < INPUT_MAX_BINDS; ++b) {
            if (binds[slot][ck][b] == vk) return false;
        }
    }
    return inputPadClick(slot, button);
}
static s32 inputFlatDioZoomKey(void) { return inputFlatDioKey(SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL); }
#endif

static inline s32 inputBindPressed(const s32 idx, const u32 ck)
{
    for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
        if (binds[idx][ck][i]) {
            if (inputKeyPressed(binds[idx][ck][i])) {
                return 1;
            }
        }
    }
    return 0;
}

/* Crouch's keys: not Ctrl in a flat screen's Diorama, which zooms the table there (C crouches) */
static inline s32 inputCrouchPressed(const s32 idx)
{
#ifdef GEVR_FLAT
    if (g_gevrFlatDiorama) {
        for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
            const u32 vk = binds[idx][CK_CROUCH][i];
            if (vk && vk != SDL_SCANCODE_LCTRL && vk != SDL_SCANCODE_RCTRL && inputKeyPressed(vk)) return 1;
        }
        return 0;
    }
#endif
    return inputBindPressed(idx, CK_CROUCH);
}

/*
 * A headset build's pad is the Touch pair (inputPadVrState: R3 is the right
 * stick's click, held 1 s it switches stereo/flat), so the actions read by
 * name during play (Talk, Drop weapon) skip a pad button there. The flat
 * games keep theirs (R3 drops, L3 talks).
 */
static inline s32 inputBindIsHeadsetPad(const u32 vk)
{
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
    return vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN;
#else
    (void)vk;
    return 0;
#endif
}

static inline s32 inputBindPressedOffHeadsetPad(const s32 idx, const u32 ck)
{
    for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
        const u32 vk = binds[idx][ck][i];
        if (vk && !inputBindIsHeadsetPad(vk) && inputKeyPressed(vk)) {
            return 1;
        }
    }
    return 0;
}

/*
 * Talk (net_voice.c, Options > Voice): the binding held this frame, on any of this
 * machine's devices (one mic for the couch): a key or pad button bound to Talk, the
 * touch screen's TALK, a headset's hand at the mouth (s_talkVr, inputReadController).
 * Not while a text box takes the keys or a binds page waits for one.
 */
static s32 s_talkVr;

static void inputTalkTick(void)
{
    extern void netVoiceSetTalk(int held);
    s32 held = 0;
    if (!textInput && !inputIsBindingCapture()) {
        for (s32 k = 0; k < INPUT_MAX_CONTROLLERS && !held; ++k) {
            for (s32 b = 0; b < INPUT_MAX_BINDS && !held; ++b) {
                const u32 vk = binds[k][CK_TALK][b];
                if (!vk || inputBindIsHeadsetPad(vk)) continue;
                held = inputKeyPressed(vk);
            }
        }
    }
#ifdef GEVR_FLAT
    if (flatTouchTalkHeld()) held = 1;
#endif
    if (s_talkVr) held = 1;
    {
        static s32 was;
        if (held != was) sysLogPrintf(LOG_NOTE, "input: talk %s", held ? "held" : "let go");
        was = held;
    }
    netVoiceSetTalk(held);
}

static inline s32 inputAxisScale(s32 x, const s32 deadzone, const f32 scale)
{
    if (abs(x) < deadzone) {
        return 0;
    } else {
// rescale to fit the non-deadzone range
        if (x < 0) {
            x += deadzone;
        } else {
            x -= deadzone;
        }
        x = x * 32768 / (32768 - deadzone);
// scale with sensitivity
        x *= scale;
        return (x > 32767) ? 32767 : ((x < -32768) ? -32768 : x);
    }
}

/* in play, with nothing over it that takes the keys: the view may be switched (not while watching,
 * where the view keys are the spectator's) */
/* The first player here watches. The pads are read outside the players' turns: the current player
 * then is whoever went last, a split screen's guest or another machine's (#443). */
static bool inputFirstSpectates(void)
{
    return netIsActive() && gevrSlotSpectating(netGetLocalSlot());
}

static bool inputViewMayChange(void)
{
    return bossGetStageNum() != LEVELID_TITLE && !gevrNativePauseOpen() && !inputIsBindingCapture() && !textInput
        && !inputFirstSpectates();
}

/* The in-game panel opened in a game, or over the menus. A solo mission pauses under it by the watch,
 * never in a cutscene, where START would skip it. */
static void inputPanelOpen(bool paused, u32 now)
{
    s_gevrPanel = 1;
    if (!netIsActive() && !paused && bossGetStageNum() != LEVELID_TITLE && !lvlGetControlsLockedFlag()) {
        s_gevrPanelPaused = 1;
        s_gevrStartUntil = now + 100;
    }
    LOGI("input: panel opened%s\n", s_gevrPanelPaused ? " (mission paused)" : "");
}

/*
 * The next view, from play: the right stick's click held a second on a headset's controllers
 * and on a pad, or the Switch view key (V). A headset goes round Stereo VR, the Diorama and the
 * flat screen; a flat game goes into its Diorama and back to its own view (first or third person).
 */
static void inputViewNext(void)
{
    const char *toast;
#ifdef GEVR_FLAT
    extern int VrFlatDiorama, VrThirdPerson;
    extern const char *gevrFlatDioramaBlocked(void);   /* gevr_settings.c: where players fight, or a split screen */
    const char *why = gevrFlatDioramaBlocked();
    if (why) {
        static char no[64];
        snprintf(no, sizeof(no), "Diorama: %s", why);
        gevrNotifyModeChange(no);
        return;
    }
    VrFlatDiorama = !VrFlatDiorama;
    toast = VrFlatDiorama ? "View: Diorama" : VrThirdPerson ? "View: Third person" : "View: First person";
#else
    extern int VrMixedReality;
    extern void vr_mr_recenter(void);
    /* The Diorama solo and in online co-op and Horde (owner, 2026-12-21: co-op had only
     * Stereo and Flat). Not where players fight each other: its X-ray of the
     * walls is an edge there. Nor in a split screen: one table cannot stand for
     * several views. A permanent spectator keeps it anywhere. */
    extern int gevrLocalViewCount(void);
    extern int gevrNetConfigPve(void);
    const bool mpBlocked = !netLocalIsPermanentSpectator()
        && (gevrLocalViewCount() > 1 || (netIsActive() && !gevrNetConfigPve()));
    if (VrPlayMode && VrMixedReality == 0 && !mpBlocked) {
        VrMixedReality = 2;
        vr_mr_recenter();
        toast = "View: Diorama";
    } else {
        /* PvP or a split screen: only between Stereo VR and the flat screen, the Diorama kept for later */
        VrPlayMode = VrPlayMode ? 0 : 1;
        if (!mpBlocked) VrMixedReality = 0;
        toast = VrPlayMode ? "View: Stereo VR" : "View: Flat screen";
    }
#endif
    vrSettingsSave();
    gevrNotifyModeChange(toast);
    LOGI("input: play mode -> %s\n", toast);
    sysLogPrintf(LOG_NOTE, "view -> %s", toast);   /* the flat game's log too */
}

/* held a second acts once, until let go */
typedef struct { u32 at; bool fired; } GevrStickHold;
static bool inputHeldASecond(GevrStickHold *h, bool down, u32 now)
{
    if (!down) {
        h->at = 0;
        h->fired = false;
        return false;
    }
    if (!h->at) h->at = now ? now : 1;
    if (h->fired || now - h->at < 1000) return false;
    h->fired = true;
    return true;
}

/*
 * The stick clicks held a second, one family on a headset's controllers and a flat game's pad
 * (owner, 2026-12-23: "the same grip and stick click combos should work right?"). A pad's grips are its
 * Aim (LT or RB) and Alt aim (LB): RT is the trigger. The right click alone: the next view; with one
 * grip: Bean's models or the N64's; with both: the in-game panel, on every runtime (the Menu hold was
 * taken by Virtual Desktop and SteamVR for their own menus; user, 2026-11-09). The left click with
 * both grips: the mission again (#280, the PC's Backspace; user, 2026-11-22), solo and offline only
 * (gevr_speedrun.c decides); a headset's crouch acts only on a release inside 700 ms, and the long
 * hold's screen recentre (gevr_engine_shim.c) skips both grips.
 */
static void inputStickHolds(bool lclick, bool rclick, bool grip0, bool grip1, bool paused, u32 now)
{
    static GevrStickHold view, bean, panel, restart;
    static bool spoilt;   /* this click had a grip or the left click with it: no view switch */
    if (!rclick) spoilt = false;
    else if (lclick || grip0 || grip1) spoilt = true;
    if (inputHeldASecond(&view, rclick && !spoilt, now)) inputViewNext();
    if (inputHeldASecond(&bean, rclick && grip0 != grip1 && gevrBeanIsAvailable(), now)) {
        gevrBeanToggle();
        vrSettingsSave();
        gevrNotifyModeChange(gevrBeanIsEnabled() ? "Bean models on" : "Bean models off");
        LOGI("input: bean models -> %s\n", gevrBeanIsEnabled() ? "on" : "off");
    }
    if (inputHeldASecond(&panel, rclick && grip0 && grip1, now) && !s_gevrPanel) inputPanelOpen(paused, now);
    if (inputHeldASecond(&restart, lclick && grip0 && grip1, now) && !s_gevrPanel) {
        if (gevrSpeedrunRestartRequest()) memset(gevrCrouchToggle, 0, sizeof(gevrCrouchToggle));
        LOGI("input: grips + left stick hold -> restart mission\n");
    }
}

/*
 * A stick on a page that has GoldenEye's crosshair (front.c frontCrosshairDraw: the folder's pages, the title's and
 * a match's) moves it, as on the folder's own pages, and the page's lines see no stick: the d-pad, the keys and the
 * other stick step them (owner, 2026-12-26: "a crosshair that they can use the analog stick to move around ... but
 * they could still use the d-pad"). x and y: the stick, up positive. Whether the page took it.
 */
static struct { s8 x, y; } s_menuStick[MAX_PLAYER_COUNT];   /* each player's push, as the game reads a stick */
static u32 s_menuStickRead = 1;
static bool inputStickMenuPush(s32 player, f32 x, f32 y, const struct controllercfg *pcfg, s32 axis)
{
    extern s32 frontCrosshairTakesStick(s32 slot);
    s32 sx, sy;
    if (player < 0 || player >= MAX_PLAYER_COUNT || !frontCrosshairTakesStick(player) || gevrNativePauseOpen()) return false;
    sx = inputAxisScale((s32)(x * 32767.0f), pcfg->deadzone[axis], pcfg->sens[axis]) / 256;
    sy = inputAxisScale((s32)(y * 32767.0f), pcfg->deadzone[axis + 1], pcfg->sens[axis + 1]) / 256;
    if (sx * sx + sy * sy > s_menuStick[player].x * s_menuStick[player].x + s_menuStick[player].y * s_menuStick[player].y) {
        s_menuStick[player].x = (s8)sx;   /* two pads for one player: the one pushed further */
        s_menuStick[player].y = (s8)sy;
    }
    return true;
}

/* slot's push on its crosshair (front.c frontCrosshairPush), up positive, and which reading of the pads it is
 * from; 0 none */
u32 inputMenuStick(s32 slot, s32 *x, s32 *y)
{
    *x = slot >= 0 && slot < MAX_PLAYER_COUNT ? s_menuStick[slot].x : 0;
    *y = slot >= 0 && slot < MAX_PLAYER_COUNT ? s_menuStick[slot].y : 0;
    return *x > 5 || *x < -5 || *y > 5 || *y < -5 ? s_menuStickRead : 0;
}

#ifdef GEVR_FLAT
/* The player a read is for: in a split screen's level its own, else the current one */
static struct player *inputReadPlayer(s32 player)
{
    extern s32 getPlayerCount(void);
    if (bossGetStageNum() != LEVELID_TITLE && getPlayerCount() >= 2 && player >= 0 && player < getPlayerCount()) {
        return g_playerPointers[player];
    }
    return g_CurrentPlayer;
}

/*
 * A pad's sticks in the flat game, as the Quest's screen mode reads the Touch
 * sticks (GoldenEye's 1.2 Solitaire): the right stick is the game's stick
 * (look and turn), the left one walks and strafes on the C buttons past a
 * quarter; in menus the stick pushed further navigates, and the d-pad (bound
 * to the C buttons for play) moves the cursor too. What the keyboard's stick
 * keys already set wins. Player 1's pad and, in a local split screen, each
 * further player's.
 *
 * rows: an online watch page of rows (mpmenu.c gevrMenuRowsOpen: PAUSE,
 * LOBBY, FUN), where the stick's up and down step the selected row's value.
 * There the d-pad's up and down (C-Up and C-Down) and the left stick's only
 * move the cursor, the right stick steps the value whichever way it is
 * pushed, and left and right on the d-pad or the left stick still turn the
 * page, as the headset's sticks work there. The d-pad's up and down had also
 * stepped the value: moving onto CHARACTER changed it, and the FAV rows
 * toggled on the way past (user, 2026-11-24).
 */
static void inputFlatPadSticks(s32 player, SDL_GameController *pad, const struct controllercfg *pcfg, bool menu,
                               bool rows, f32 lx, f32 ly, OSContPad *npad)
{
    const bool swapped = pcfg->swapSticks == 0;   /* default swapSticks=1 means L=move, R=look */
    const f32 rx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
    const f32 ry = -SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
    const f32 moveX = swapped ? rx : lx;
    const f32 moveY = swapped ? ry : ly;
    const f32 lookX = swapped ? lx : rx;
    const f32 lookY = swapped ? ly : ry;
    f32 sx = lookX, sy = lookY;
    if (menu && moveX * moveX + moveY * moveY >= lookX * lookX + lookY * lookY) {
        sx = moveX;
        sy = moveY;
        /* (the Siri Remote's ring is no stick: it steps the lines) */
        if (SDL_GameControllerHasAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX)
            && inputStickMenuPush(player, sx, sy, pcfg, SDL_CONTROLLER_AXIS_LEFTX)) sx = sy = 0.0f;
    }
    if (menu) {
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) sx = -1.0f;
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) sx = 1.0f;
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) sy = 1.0f;
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) sy = -1.0f;
    }
    if (menu && rows) {
        const f32 ax = moveX < 0.0f ? -moveX : moveX, ay = moveY < 0.0f ? -moveY : moveY;
        const f32 bx = lookX < 0.0f ? -lookX : lookX, by = lookY < 0.0f ? -lookY : lookY;
        sx = ax > ay ? moveX : 0.0f;
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) sx = -1.0f;
        if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) sx = 1.0f;
        sy = bx > by ? lookX : lookY;
        if (ay > 0.5f && ay > ax) npad->button |= moveY > 0.0f ? U_CBUTTONS : D_CBUTTONS;
    }
    if (npad->stick_x == 0) {
        npad->stick_x = inputAxisScale((s32)(sx * 32767.0f),
                pcfg->deadzone[SDL_CONTROLLER_AXIS_RIGHTX], pcfg->sens[SDL_CONTROLLER_AXIS_RIGHTX]) / 256;
    }
    if (npad->stick_y == 0) {
        npad->stick_y = inputAxisScale((s32)(sy * 32767.0f),
                pcfg->deadzone[SDL_CONTROLLER_AXIS_RIGHTY], pcfg->sens[SDL_CONTROLLER_AXIS_RIGHTY]) / 256;
    }
    if (!menu) {
        const f32 mx = inputAxisScale((s32)(moveX * 32767.0f),
                pcfg->deadzone[SDL_CONTROLLER_AXIS_LEFTX], pcfg->sens[SDL_CONTROLLER_AXIS_LEFTX]) / 32767.0f;
        const f32 my = inputAxisScale((s32)(moveY * 32767.0f),
                pcfg->deadzone[SDL_CONTROLLER_AXIS_LEFTY], pcfg->sens[SDL_CONTROLLER_AXIS_LEFTY]) / 32767.0f;
        if (mx < -0.25f) npad->button |= L_CBUTTONS;
        if (mx >  0.25f) npad->button |= R_CBUTTONS;
        if (my < -0.25f) npad->button |= D_CBUTTONS;
        if (my >  0.25f) npad->button |= U_CBUTTONS;
        if (mx * mx + my * my > s_flatDio.move[0] * s_flatDio.move[0] + s_flatDio.move[1] * s_flatDio.move[1]) {
            s_flatDio.move[0] = mx;   /* the whole stick, for the Diorama */
            s_flatDio.move[1] = my;
        }
    }
}

/* the Diorama's twin stick out of the pad read for this machine's player (above) */
static void inputFlatDioTake(OSContPad *npad, bool menu)
{
    extern f32 gevrMoveStickX, gevrMoveStickY;
    const u16 cbuttons = L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS;
    f32 x = s_flatDio.move[0], y = s_flatDio.move[1];
    s_flatDio.stick[0] = s_flatDio.stick[1] = 0.0f;
    static u16 was;
    u16 pressed;
    s_flatDio.aim = s_flatDio.both = 0;
    s_flatDio.roof = 0.0f;
    gevrMoveStickX = gevrMoveStickY = 0.0f;
    if (!g_gevrFlatDiorama || menu) {
        was = npad->button;
        return;
    }
    pressed = npad->button & ~was;
    was = npad->button;
    if (x * x + y * y < 0.14f * 0.14f) {   /* keys */
        x = (f32)(((npad->button & R_CBUTTONS) != 0) - ((npad->button & L_CBUTTONS) != 0));
        y = (f32)(((npad->button & U_CBUTTONS) != 0) - ((npad->button & D_CBUTTONS) != 0));
    }
    s_flatDio.both = (npad->button & R_TRIG) && (npad->button & L_TRIG);
    if (s_flatDio.both) {
        s_flatDio.roof = y;
        if (pressed & A_BUTTON) s_flatDio.roofs = 1;
        if (pressed & B_BUTTON) s_flatDio.reset = 1;
        npad->button &= ~(A_BUTTON | B_BUTTON);
        x = y = 0.0f;
    }
    gevrMoveStickX = x;
    gevrMoveStickY = y;
    s_flatDio.stick[0] = npad->stick_x / 127.0f;
    s_flatDio.stick[1] = npad->stick_y / 127.0f;
    s_flatDio.aim = (npad->button & (R_TRIG | L_TRIG)) != 0;
    npad->stick_x = npad->stick_y = 0;
    npad->button &= ~(cbuttons | R_TRIG | L_TRIG);
}

void inputFlatDioRead(GevrDioInput *in)
{
    memset(in, 0, sizeof(*in));
    if (inputIsBindingCapture() || inputIsTextInputActive()) return;
    inputMouseGetLookDeg(&in->look[0], &in->look[1]);
    in->stick[0] = s_flatDio.stick[0];
    in->stick[1] = s_flatDio.stick[1];
    in->zoom = s_flatDio.both || inputFlatDioZoomKey();
    in->roof = s_flatDio.roof;
    in->roofs = s_flatDio.roofs;
    in->reset = s_flatDio.reset;
    s_flatDio.roofs = s_flatDio.reset = 0;
    in->turn = s_flatDio.aim || inputFlatDioKey(SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT);
    in->wheel = s_flatDio.wheel;
    s_flatDio.wheel = 0;
    in->pad = inputLastDevice() == INPUT_DEVICE_PAD;
#ifdef GEVR_PC_FLAT
    if (!mouseLocked) in->pointer = inputMenuPointer(&in->at[0], &in->at[1]);
#endif
}
#endif

static u8 s_prevWeaponHeld[INPUT_MAX_SLOT_PADS];
static u8 s_prevWeaponPending[INPUT_MAX_SLOT_PADS];
static u8 s_dropWeaponHeld[INPUT_MAX_SLOT_PADS];
#ifdef GEVR_FLAT
static u32 s_dropClickAt[INPUT_MAX_SLOT_PADS];   /* the right stick's click that may be a Drop weapon tap: when it went down */
#endif
static u8 s_dropWeaponPending[INPUT_MAX_SLOT_PADS];
static u8 s_vrDropPending[INPUT_MAX_SLOT_PADS][2];   /* #409: by player, as s_dropWeaponPending: only its own tick takes it */
static unsigned s_vrDropHeldHide;   /* #409: reload bits (1 gun hand, 2 off hand) a waiting Grip+B/Y press hides */
static unsigned s_vrDropTapReplay;  /* #409: reload bits of a Grip+B/Y let go before 0.45 s: one press, once */
static bool s_vrWheelDropped;       /* #409: the weapon wheel dropped its hand's weapon: its release chooses nothing */

s32 inputConsumePrevWeapon(s32 player)
{
    if (player < 0 || player >= INPUT_MAX_SLOT_PADS) {
        return 0;
    }
    const s32 hit = s_prevWeaponPending[player] != 0;
    s_prevWeaponPending[player] = 0;
    return hit;
}

s32 inputConsumeDropWeapon(s32 player)
{
    if (player < 0 || player >= INPUT_MAX_SLOT_PADS) {
        return 0;
    }
    const s32 hit = s_dropWeaponPending[player] != 0;
    s_dropWeaponPending[player] = 0;
    return hit;
}

/* the cheat hook's "dropgun" (bondview2.c gevrCheatProbe): a press of Drop weapon for this player */
void inputQueueDropWeapon(s32 player)
{
    if (player >= 0 && player < INPUT_MAX_SLOT_PADS) {
        s_dropWeaponPending[player] = 1;
    }
}

/* the headset's Grip+B/Y or wheel Drop for this player's hand: every machine ticks each
 * player (remote copies too), so a press is its own player's, never the next tick's (#409) */
s32 inputConsumeVrDropWeapon(s32 player, s32 hand)
{
    if (player < 0 || player >= INPUT_MAX_SLOT_PADS || hand < 0 || hand > 1) {
        return 0;
    }
    const s32 hit = s_vrDropPending[player][hand] != 0;
    s_vrDropPending[player][hand] = 0;
    return hit;
}

/* a spectator, or (co-op, #94) a downed player waiting for a teammate: looks, no more. In the
 * pre-match lobby there is nothing to watch: its pages are a watcher's too (they could not be left) */
static bool inputSlotWatches(s32 player) { return netIsActive() && !gevrInMatchLobby() && gevrSlotSpectating(player) != 0; }
static bool inputSlotDown(s32 player) { return netIsActive() && netSlotIsLocalHuman(player) && gevrCoopDowned(player) != 0; }

static bool inputSlotLocked(s32 player) { return inputSlotWatches(player) || inputSlotDown(player); }

/*
 * What a locked player's presses had set going outside the pad: the actions queued for their next
 * tick, and, for the first player here, the whole sticks and triggers read past it (the Diorama
 * walked a downed Bond by those, and the wheel changed their weapon).
 */
static void inputSlotLock(s32 player, bool first)
{
    extern f32 gevrMoveStickX, gevrMoveStickY;

    if (player >= 0 && player < INPUT_MAX_SLOT_PADS) {
        s_prevWeaponPending[player] = s_dropWeaponPending[player] = 0;
        s_vrDropPending[player][0] = s_vrDropPending[player][1] = 0;
#ifdef GEVR_FLAT
        /* a stick click begun now is no tap when it is let go after a revival */
        if (s_dropClickAt[player]) s_dropClickAt[player] = (SDL_GetTicks() - 1000) | 1;
#endif
    }
    if (first) {
        gevrTurnAxis = 0;
        gevrMoveStickX = gevrMoveStickY = 0.0f;
        gevrVrTriggerDown[0] = gevrVrTriggerDown[1] = 0;
    }
}

/* START's name on the device in hand, for a match's PRESS START (gevr_pressstart.c) */
const char *gevrPressStartKey(void)
{
    return inputPromptName(CK_START);
}

s32 inputReadController(s32 idx, OSContPad *npad)
{
    const s32 gevrPlayerIdx = idx;   /* the game's player, before a split screen's device slot */
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    extern int netLocalSeatOfSlot(int slot);
    extern int bossGetStageNum(void);
    extern int gevrCoopMenuFollowing(void);
    /* An online-only slot (4..7, src/joy.c gevrReadSlotPads) has no port, binds
     * or settings of its own; online local seats and remote copies are handled below. */
    const bool slotPad = idx >= INPUT_MAX_CONTROLLERS && idx < INPUT_MAX_SLOT_PADS && netIsActive();

    if (idx < 0 || (idx >= INPUT_MAX_CONTROLLERS && !slotPad) || !npad) {
        return -1;
    }

    if (gevrPlayerIdx < MAX_PLAYER_COUNT) s_menuStick[gevrPlayerIdx].x = s_menuStick[gevrPlayerIdx].y = 0;
    s_menuStickRead += 2;   /* odd: never 0, no reading */

    /* the front end's menus read this machine's player as the first; the pre-match
     * lobby's folders (mpmenu.c) read each local seat's pad by its slot, as a match does */
    const int inMenus = bossGetStageNum() == 90 /* LEVELID_TITLE */ && !gevrInMatchLobby();
    const int localSlot = netIsActive() && !inMenus ? netGetLocalSlot() : 0;
    const s32 localSeat = netIsActive() && !inMenus ? netLocalSeatOfSlot(idx) : -1;
    const bool isLocalOnline = netIsActive() && !inMenus && localSeat >= 0;

    if (inMenus && netIsActive() && gevrCoopMenuFollowing()) {
        s_gevrReloadInput.context = s_gevrReloadInput.pending = 0;
        memset(npad, 0, sizeof(*npad));
        return 0;
    }

    if (netIsActive() && !inMenus && !isLocalOnline) {
        memset(npad, 0, sizeof(*npad));
        if (netIsRemotePlayerActive(idx)) {
            const struct netplayermove *m = netGetRemotePlayerMove(idx);
            if (m) {
                /* Remote positions are authoritative. Feeding their movement
                 * back through the local walk simulation moves them twice and
                 * makes the character bounce between ticks. */
                if ((m->ucmd & UCMD_FIRE) && g_playerPointers[idx] &&
                    !g_playerPointers[idx]->bonddead) {
                    npad->button |= Z_TRIG;
                }
            }
            return 0;
        }
        /* An empty seat has no pad, as inputControllerConnected says. Read as a pad at rest it
         * hid the newcomer's from joy.c, which looks on a change or every 120 polls: up to 2 s
         * (longer on a slow machine) nothing they pressed counted. */
        return -1;
    }

#ifdef GEVR_FLAT
    /*
     * Offline the game asks for player idx: in a local split screen that is
     * the slot of the device that joined as it (inputSeatsCommit). Online,
     * localSeat (0..3) maps through inputOnlineDevForSeat to device slot 0..3
     * even if the player's network slot is 4..7.
     */
    const s32 player = idx;
    s32 devSlot = idx;
    if (!netIsActive()) {
        if (!inputControllerConnected(idx)) {
            return -1;
        }
        devSlot = inputPlayerSlot(idx);
        idx = devSlot;
    } else if (isLocalOnline) {
        devSlot = inputOnlineDevForSeat(localSeat);
        if (devSlot < 0 || devSlot >= INPUT_MAX_CONTROLLERS) {
            memset(npad, 0, sizeof(*npad));
            return 0;
        }
    } else {
        devSlot = 0;
    }
#endif

    npad->button = 0;

    if (textInput) {
        s_gevrReloadInput.context = s_gevrReloadInput.pending = 0;
        npad->stick_x = 0;
        npad->stick_y = 0;
        npad->rstick_x = 0;
        npad->rstick_y = 0;
        return 0;
    }

    if (!slotPad || isLocalOnline) {
#ifdef GEVR_FLAT
        const s32 bindIdx = netIsActive() ? devSlot : idx;
        const s32 slots = inputSoloSlots(bindIdx);
#else
        const s32 slots = 1 << (isLocalOnline ? 0 : idx);
#endif
        s32 xdiff = 0, ydiff = 0;
        u8 prevWeapDown = 0;
        u8 dropWeapDown = 0;
        bool restartDown = false;
        bool crouchKeyDown = false, crouchKeyRaw = false;
        bool viewKeyDown = false;
#ifdef GEVR_FLAT
        bool dropStickDown = false;
#endif
        for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
            if (!(slots & (1 << k))) {
                continue;
            }
            for (u32 i = 0; i < CONT_NUM_BUTTONS; ++i) {
                if (inputBindPressed(k, i)) {
                    npad->button |= 1U << i;
                }
            }
            if (inputBindPressed(k, CK_PREV_WEAPON)) {
                prevWeapDown = 1;
            }
            if (inputBindPressedOffHeadsetPad(k, CK_DROP_WEAPON)) {   /* R3 is the Touch stick click there */
#ifdef GEVR_FLAT
                if (inputPadClick(k, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) dropStickDown = true;
                else
#endif
                dropWeapDown = 1;
            }
            if (inputBindPressed(k, CK_RESTART)) {
                restartDown = true;
            }
            if (inputBindPressed(k, CK_VIEW)) {
                viewKeyDown = true;
            }
            if (inputCrouchPressed(k)) {
                crouchKeyDown = true;
            }
            if (inputBindPressed(k, CK_CROUCH)) {
                crouchKeyRaw = true;
            }
            if (!xdiff) xdiff = (inputBindPressed(k, CK_STICK_XPOS) - inputBindPressed(k, CK_STICK_XNEG));
            if (!ydiff) ydiff = (inputBindPressed(k, CK_STICK_YPOS) - inputBindPressed(k, CK_STICK_YNEG));
        }
#ifdef GEVR_FLAT
        if (bossGetStageNum() != LEVELID_TITLE && !gevrNativePauseOpen()) {
            const s32 pslot = player;
            if (pslot >= 0 && pslot < INPUT_MAX_SLOT_PADS) {
                if (prevWeapDown && !s_prevWeaponHeld[pslot]) {
                    s_prevWeaponPending[pslot] = 1;
                }
                s_prevWeaponHeld[pslot] = prevWeapDown;
                if (dropWeapDown && !s_dropWeaponHeld[pslot]) {
                    s_dropWeaponPending[pslot] = 1;
                }
                s_dropWeaponHeld[pslot] = dropWeapDown;
                {
                    /* the right stick's click: a tap drops as it is let go; held, it is the view's
                     * (inputStickHolds) */
                    const u32 t = SDL_GetTicks();
                    if (dropStickDown && !s_dropClickAt[pslot]) s_dropClickAt[pslot] = t ? t : 1;
                    if (!dropStickDown && s_dropClickAt[pslot]) {
                        if (t - s_dropClickAt[pslot] < 500) s_dropWeaponPending[pslot] = 1;
                        s_dropClickAt[pslot] = 0;
                    }
                }
            }
        } else {
            memset(s_prevWeaponHeld, 0, sizeof(s_prevWeaponHeld));
            memset(s_prevWeaponPending, 0, sizeof(s_prevWeaponPending));
            memset(s_dropWeaponHeld, 0, sizeof(s_dropWeaponHeld));
            memset(s_dropWeaponPending, 0, sizeof(s_dropWeaponPending));
            memset(s_dropClickAt, 0, sizeof(s_dropClickAt));
        }
#else
        (void)prevWeapDown;
        if (bossGetStageNum() != LEVELID_TITLE && !gevrNativePauseOpen()) {
            const s32 pslot = gevrPlayerIdx;
            if (pslot >= 0 && pslot < INPUT_MAX_SLOT_PADS) {
                if (dropWeapDown && !s_dropWeaponHeld[pslot]) {
                    s_dropWeaponPending[pslot] = 1;
                }
                s_dropWeaponHeld[pslot] = dropWeapDown;
            }
        } else {
            memset(s_dropWeaponHeld, 0, sizeof(s_dropWeaponHeld));
            memset(s_dropWeaponPending, 0, sizeof(s_dropWeaponPending));
        }
#endif
        /*
         * Restart the mission (#280, a speedrunner's reset): the key's press,
         * Backspace unless rebound, read for player 1. gevr_speedrun.c says
         * whether it may (a solo mission, offline) and reloads the stage. Not
         * under the panel, or while a bind is being captured.
         */
        {
            static bool restartHeld = false, viewHeld = false;
#ifdef GEVR_FLAT
            const bool firstPlayer = isLocalOnline ? (localSeat == 0) : (player == 0);
#else
            const bool firstPlayer = isLocalOnline || idx == 0;   /* a guest's idx is their slot in the match */
#endif
            if (firstPlayer) {
                if (restartDown && !restartHeld && !gevrNativePauseOpen() && !inputIsBindingCapture()
                        && gevrSpeedrunRestartRequest()) {
                    memset(gevrCrouchToggle, 0, sizeof(gevrCrouchToggle));
                }
                restartHeld = restartDown;
                /* Switch view (V): in play only; watching, V is the spectator's (CK_SPEC_VIEW) */
                const struct player *seen = g_playerPointers[gevrPlayerIdx];
                const bool watchUp = seen && (seen->pause_state != 0 || (netIsActive() && seen->mpmenuon));
                if (viewKeyDown && !viewHeld && !watchUp && inputViewMayChange()) inputViewNext();
                viewHeld = viewKeyDown;
            }
        }
        /*
         * Crouch toggles on its own key per player (5.25 report: flat had none).
         * A new level stands everyone up.
         */
        {
            static bool crouchKeyHeld[MAX_PLAYER_COUNT];
            static s32 crouchKeyStage = -1;
            if (bossGetStageNum() != crouchKeyStage) {
                crouchKeyStage = bossGetStageNum();
                memset(gevrCrouchToggle, 0, sizeof(gevrCrouchToggle));
                memset(crouchKeyHeld, 0, sizeof(crouchKeyHeld));
            }
#ifdef GEVR_FLAT
            const s32 cslot = player;
#else
            const s32 cslot = idx;
#endif
            if (cslot >= 0 && cslot < MAX_PLAYER_COUNT) {
                if (crouchKeyDown && !crouchKeyHeld[cslot] && bossGetStageNum() != LEVELID_TITLE
                        && !gevrNativePauseOpen() && !inputIsBindingCapture()
                        && !inputSlotLocked(gevrPlayerIdx)) {
                    gevrCrouchToggle[cslot] = !gevrCrouchToggle[cslot];
                }
                /* Ctrl held as the flat Diorama is left (it zooms there) is no new press */
                crouchKeyHeld[cslot] = crouchKeyRaw;
            }
        }
        npad->stick_x = xdiff < 0 ? -0x80 : (xdiff > 0 ? 0x7F : 0);
        npad->stick_y = ydiff < 0 ? -0x80 : (ydiff > 0 ? 0x7F : 0);
    }

    /* the first port's settings for the headset's own slot when it has no port */
#ifdef GEVR_FLAT
    const struct controllercfg *cfg = &padsCfg[devSlot >= 0 && devSlot < INPUT_MAX_CONTROLLERS ? devSlot : 0];
#else
    const struct controllercfg *cfg = &padsCfg[slotPad ? 0 : idx];
#endif
    bool reloadGameplay = false;

#ifdef GEVR_FLAT
    /*
     * The flat PC game (docs/pc-platforms.md): the pad is the keyboard and
     * mouse binds read above (the Perfect Dark port's: WASD on the C buttons,
     * arrows on the stick, left mouse Z, right mouse R), under GoldenEye's
     * 1.2 Solitaire as the Quest's screen mode plays: the C buttons walk and
     * strafe, the stick looks, and the mouse looks too (bondview2.c). The
     * headset's mapping below is skipped; the shared tail still applies.
     * Gamepad sticks: not yet (GoldenEye's twin-stick styles, as Midas).
     */
    if (isLocalOnline ? (localSeat == 0) : (idx == localSlot)) {
        if (g_CurrentPlayer != NULL && cur_player_get_control_type() != CONTROLLER_CONFIG_SOLITARE) {
            cur_player_set_control_type(CONTROLLER_CONFIG_SOLITARE);
        }
        /* A pad's sticks, as the Quest's screen mode reads the Touch sticks:
         * the right one is the game's stick (look and turn), the left one
         * walks and strafes on the C buttons past a quarter; in menus the
         * stick pushed further navigates. The keyboard's stick keys win. */
        struct player *const me = inputReadPlayer(player);
        const bool paused = me && me->pause_state != 0;
        const bool menu = bossGetStageNum() == LEVELID_TITLE || paused ||
                          (netIsActive() && me && me->mpmenuon);
        extern s32 gevrMenuRowsOpen(s32 slot);
        const bool rows = menu && gevrMenuRowsOpen(player);
        s_flatDio.move[0] = s_flatDio.move[1] = 0.0f;
        SDL_GameController *pad = pads[devSlot];
        if (pad) {
            const struct controllercfg *pcfg = &padsCfg[devSlot];
            f32 lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
            f32 ly = -SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
#ifdef GEVR_TVOS
            /*
             * The Siri Remote, when it is player 1's (#268; its buttons are
             * this block's alone, inputKeyPressed leaves them out). Its edge
             * clicks (a 2nd generation's ring, a 1st's touch surface clicked
             * at an edge: ios_app.m) are the stick (the menus' cursor;
             * walking and strafing in play), not its touch, too touchy. The
             * centre click fires in play and chooses in menus: it
             * was A, GoldenEye's weapon change, and nothing fired. Play/Pause
             * tapped is A, held half a second START (the watch, the remote's
             * only way to pause). Back stays B.
             */
            if (!SDL_GameControllerHasAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX)) {
                static u64 playSince;
                static s32 tapReads;
                int rdx, rdy, centre;
                if (gevrTvRemoteHeld(&rdx, &rdy, &centre)) {
                    lx = (f32)rdx;
                    ly = (f32)rdy;
                } else {
                    centre = inputPadButton(pad, SDL_CONTROLLER_BUTTON_A);
                }
                if (centre) {
                    npad->button |= menu ? A_BUTTON : Z_TRIG;
                }
                const u64 now = sysGetMicroseconds();
                if (inputPadButton(pad, SDL_CONTROLLER_BUTTON_X)) {
                    if (!playSince) playSince = now;
                    if (now - playSince >= 500000) npad->button |= START_BUTTON;
                } else if (playSince) {
                    if (now - playSince < 500000) tapReads = 4;   // a tap: A, long enough for a tick to see it
                    playSince = 0;
                }
                if (tapReads > 0) {
                    tapReads--;
                    npad->button |= A_BUTTON;
                }
            }
#endif
            inputFlatPadSticks(gevrPlayerIdx, pad, pcfg, menu, rows, lx, ly, npad);
            if (!s_seated && !netIsActive() && inputPadActive(pad)) {
                s_soloPadSlot = 0;
            }
        }
        /* solo: the pads in later slots are player 1's too (inputSoloSlots) */
        for (s32 k = 1; k < INPUT_MAX_CONTROLLERS; ++k) {
            if (!(inputSoloSlots(idx) & (1 << k))) {
                continue;
            }
            inputFlatPadSticks(gevrPlayerIdx, pads[k], &padsCfg[k], menu, rows,
                               SDL_GameControllerGetAxis(pads[k], SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f,
                               -SDL_GameControllerGetAxis(pads[k], SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f, npad);
            if (inputPadActive(pads[k])) {
                s_soloPadSlot = k;
            }
        }
        /* The on-screen touch controls (port/flat/window/flat_touch.cpp, from
         * Midas-ios and PD Android): the floating stick as a pad's left stick,
         * except in menus, where it moves GoldenEye's cursor and FIRE selects. */
        {
            f32 tx, ty;
            /* the screens that take a pointer (the front end's folders, the
             * match lobby and the online menus, front.c): a finger points
             * and a tap chooses there, as the mouse and the VR laser do */
            const bool pointMenu = bossGetStageNum() == LEVELID_TITLE || (netIsActive() && me && me->mpmenuon);
            /* a tap chooses on the screen it was made on (the front end's menus change
             * by themselves too: the logo goes on to the file select) */
            flatTouchScreen(bossGetStageNum() == LEVELID_TITLE ? (int)get_currentmenu() : -1);
            unsigned touch = flatTouchPoll(menu, pointMenu, &tx, &ty);
            if (menu && pointMenu && (touch & TOUCH_FIRE) && frontPointerElsewhere())
                touch &= ~TOUCH_FIRE;   /* a tap on another player's page of a split screen: nobody's */
            if (touch & TOUCH_FIRE) npad->button |= menu ? A_BUTTON : Z_TRIG;
            if (touch & TOUCH_AIM) npad->button |= R_TRIG;
            if (touch & (TOUCH_USE | TOUCH_RELOAD)) npad->button |= B_BUTTON;
            if (touch & TOUCH_WEAPON) npad->button |= A_BUTTON;
            if (touch & TOUCH_START) npad->button |= START_BUTTON;
            /* RELOAD is B that never opens a door; USE held as well asks for the door */
            gevrReloadOnly = (touch & TOUCH_RELOAD) && !(touch & TOUCH_USE);
            if (menu) {
                if (npad->stick_x == 0) npad->stick_x = (s8)(tx * 80.0f);
                if (npad->stick_y == 0) npad->stick_y = (s8)(ty * 80.0f);
            } else {
                if (tx < -0.25f) npad->button |= L_CBUTTONS;
                if (tx >  0.25f) npad->button |= R_CBUTTONS;
                if (ty < -0.25f) npad->button |= D_CBUTTONS;
                if (ty >  0.25f) npad->button |= U_CBUTTONS;
                if (tx * tx + ty * ty > s_flatDio.move[0] * s_flatDio.move[0] + s_flatDio.move[1] * s_flatDio.move[1]) {
                    s_flatDio.move[0] = tx;
                    s_flatDio.move[1] = ty;
                }
            }
            /* a pad's stick clicks held a second, as the headset's (inputStickHolds) */
            {
                bool l = false, r = false;
                for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
                    if (k == 0 ? pad == NULL : !(inputSoloSlots(idx) & (1 << k))) continue;
                    l = l || inputPadClickHold(k == 0 ? devSlot : k, SDL_CONTROLLER_BUTTON_LEFTSTICK);
                    r = r || inputPadClickHold(k == 0 ? devSlot : k, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
                }
                const bool may = !menu && inputViewMayChange();
                inputStickHolds(may && l, may && r, (npad->button & R_TRIG) != 0, (npad->button & L_TRIG) != 0,
                                paused, SDL_GetTicks());
            }
            inputFlatDioTake(npad, menu);
            /* CROUCH toggles, as the Quest's left stick click; a new level stands */
            static s32 crouchstage = -1;
            if (bossGetStageNum() != crouchstage) {
                crouchstage = bossGetStageNum();
                memset(gevrCrouchToggle, 0, sizeof(gevrCrouchToggle));
            }
            if ((flatTouchTakeCrouch() & 1) && !menu && player >= 0 && player < MAX_PLAYER_COUNT && !inputSlotLocked(player))
                gevrCrouchToggle[player] = !gevrCrouchToggle[player];
            {
                static u8 s_touchDropHeld = 0;
                const u8 td = (!menu && (touch & TOUCH_DROP)) ? 1 : 0;
                if (td && !s_touchDropHeld && player >= 0 && player < INPUT_MAX_SLOT_PADS)
                    s_dropWeaponPending[player] = 1;
                s_touchDropHeld = td;
            }
        }
#ifdef GEVR_PC_FLAT
        /* gepc-ref: in the front end the free mouse's left button selects (A)
         * and its right goes back (B), where in play they fire and aim */
        if (bossGetStageNum() == LEVELID_TITLE && !mouseLocked) {
            if (mouseButtons & SDL_BUTTON_LMASK) {
                npad->button = (npad->button & ~Z_TRIG) | A_BUTTON;
            }
            if (mouseButtons & SDL_BUTTON_RMASK) {
                npad->button = (npad->button & ~R_TRIG) | B_BUTTON;
            }
        }
#endif
#if defined(GEVR_PC_FLAT) && defined(GEVR_PC)
        /*
         * Escape goes back (B) on every page of the folder: the front end, the
         * match's lobby there, and the folder over a match (it began the practice,
         * or did nothing at all: 2026-12-28). In play it is START, beside Enter
         * and Tab: it opens the pause and closes it, as a PC game's does (owner,
         * 2026-12-08, a PC joiner of a Horde round looked there for a way to watch
         * and found only the mouse given back). What it is, it is until let go: the
         * page it closed is not opened again.
         */
        static s32 escIs = 0;   /* 1 B, 2 START */
        {
            const Uint8 *keys = SDL_GetKeyboardState(NULL);
            bool esc = keys && keys[SDL_SCANCODE_ESCAPE];
            if (pcTestInputActive()) esc = pcTestInputKey(SDL_SCANCODE_ESCAPE) != 0;
            if (!esc) escIs = 0;
            else if (!escIs) {
                escIs = bossGetStageNum() == LEVELID_TITLE || gevrMenuPanelIsOpen(gevrPlayerIdx) ? 1 : 2;
                if (escIs == 2) LOGI("input: Escape is START in play (the pause)\n");
            }
            if (escIs == 1 && !textInput) npad->button |= B_BUTTON;
            if (escIs == 2) npad->button |= START_BUTTON;
        }
#endif
        /*
         * The in-game panel (port/vr/vr_pause_menu.cpp) without grips: a long
         * press of the on-screen START, F10, or a pad's Back (gepc-ref's keys
         * for its in-game options) opens it and closes it again. In a solo
         * mission it opens the watch under it, as the headset's chord does, so
         * the game pauses; closing it closes the watch.
         */
        {
            static int panelWas = 0;
            static u32 panelReleaseBlock = 0;
            static bool f10Was = false, backWas = false;
            const u32 t = SDL_GetTicks();
            const Uint8 *keys = SDL_GetKeyboardState(NULL);
            bool f10 = keys && keys[SDL_SCANCODE_F10];
#ifdef GEVR_PC
            if (pcTestInputActive()) f10 = pcTestInputKey(SDL_SCANCODE_F10) != 0;
#endif
            bool back = false;
            for (s32 k = 0; k < INPUT_MAX_CONTROLLERS; ++k) {
                /* player 1's pad's Back, or (solo) any pad's */
                if ((k == 0 ? pad != NULL : (inputSoloSlots(idx) & (1 << k)) != 0)
                        && inputPadButton(pads[k], SDL_CONTROLLER_BUTTON_BACK)) {
                    back = true;
                }
            }
            const bool toggle = (f10 && !f10Was) | (back && !backWas) | (flatTouchTakePanel() != 0);
            f10Was = f10;
            backWas = back;
            if (panelWas && !s_gevrPanel) {
                panelReleaseBlock = npad->button & (A_BUTTON | B_BUTTON | Z_TRIG | START_BUTTON);   /* START: Escape in play */
                if (s_gevrPanelPaused) {
                    s_gevrPanelPaused = 0;
                    if (paused) s_gevrStartUntil = t + 100;   /* the watch it opened closes */
                }
            }
            panelWas = s_gevrPanel;
            panelReleaseBlock &= npad->button;
            npad->button &= ~panelReleaseBlock;
            if (toggle && s_gevrPanel) {
                s_gevrPanel = 0;
            } else if (toggle) {
                inputPanelOpen(paused, t);
            }
            /* Horde online: this window's first player's START (inputHordeStart) */
            if (!s_gevrPanel) inputHordeStart(netGetLocalSlot(), npad);
            if (gevrNativePauseOpen()) {   /* the panel, or the online pause, has the input */
                npad->button = 0;
                npad->stick_x = npad->stick_y = 0;
            }
            inputCompanionStart(t);
            if (t < s_gevrStartUntil) npad->button |= START_BUTTON;
        }
    } else if ((isLocalOnline && localSeat >= 1 && devSlot >= 0 && devSlot < INPUT_MAX_CONTROLLERS)
               || (!netIsActive() && idx < INPUT_MAX_CONTROLLERS && pads[idx])) {
        /*
         * A local split screen (offline or online, 2 to 4 local players):
         * each further pad is its own player's, its buttons from its binds
         * above and its sticks read as player 1's pad's; in its pause the
         * d-pad moves the cursor too. The keyboard, the mouse, the touch
         * controls and the full panel stay with seat 0.
         */
        const s32 pdev = isLocalOnline ? devSlot : idx;
        SDL_GameController *pad = pads[pdev];
        /* the pre-match lobby's title stage has no players: a guest's pad drives their folder only */
        struct player *const me = bossGetStageNum() == LEVELID_TITLE ? NULL : inputReadPlayer(player);
        if (isLocalOnline && me != NULL) {
            s32 prev = get_cur_playernum();
            set_cur_player(player);
            if (cur_player_get_control_type() != CONTROLLER_CONFIG_SOLITARE) {
                cur_player_set_control_type(CONTROLLER_CONFIG_SOLITARE);
            }
            set_cur_player(prev);
        }
        if (pad) {
            const bool menu = bossGetStageNum() == LEVELID_TITLE || (me && (me->pause_state != 0 || (netIsActive() && me->mpmenuon)));
            extern s32 gevrMenuRowsOpen(s32 slot);
            inputFlatPadSticks(gevrPlayerIdx, pad, &padsCfg[pdev], menu, menu && gevrMenuRowsOpen(player),
                               SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f,
                               -SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f, npad);
        }
        /* a couch drop-in's START that seated it is not a pause (inputCouchTickDropIn) */
        if (!netIsActive() && player >= 0 && player < INPUT_MAX_CONTROLLERS && s_couchHoldStart[player]) {
            if (npad->button & START_BUTTON) npad->button &= ~START_BUTTON;
            else s_couchHoldStart[player] = 0;
        }
        /* an online seat joined, or taken back by a pad plugged in again: the START that did it (#393) */
        if (isLocalOnline && player >= 0 && player < MAX_PLAYER_COUNT && s_onlineHoldStart[player]) {
            if (npad->button & START_BUTTON) npad->button &= ~START_BUTTON;
            else s_onlineHoldStart[player] = 0;
        }
        /* Horde online: a split screen's guest's START is their own folder, as the first player's */
        if (isLocalOnline && me != NULL) inputHordeStart(player, npad);
        {
            /* what is held as the panel closes was the panel's: their gun doesn't take it (as player 1's above) */
            static u16 s_panelHeld[MAX_PLAYER_COUNT];
            u16 *const held = &s_panelHeld[player >= 0 && player < MAX_PLAYER_COUNT ? player : 0];
            if (gevrNativePauseOpen()) {
                *held = npad->button;
                npad->button = 0;
                npad->stick_x = npad->stick_y = 0;
            }
            *held &= npad->button | (gevrNativePauseOpen() ? *held : 0);
            npad->button &= ~*held;
        }
    } else   /* never true below: the headset's mapping is for the local slot */
#endif
    /* Quest screen mode: ordinary GoldenEye 1.2 controls, no tracked-hand
     * weapon logic or Perfect Dark extended buttons. */
    if (idx == localSlot) {
        memset(npad, 0, sizeof(*npad));
        /*
         * This file reads struct player directly but sees <stdbool.h>'s bool,
         * not the game's s32 one; bondtypes.h explains why struct members may
         * not be bool. Check once that both sides agree on the layout.
         */
        {
            static s32 layoutchecked = 0;
            if (!layoutchecked) {
                u32 size, pausestate;
                layoutchecked = 1;
                gevrPlayerLayout(&size, &pausestate);
                if (size != sizeof(struct player) || pausestate != offsetof(struct player, pause_state)) {
                    sysLogPrintf(LOG_ERROR, "input: struct player layout differs from the game's "
                            "(size %u vs %u, pause_state at %u vs %u)", (u32)sizeof(struct player), size,
                            (u32)offsetof(struct player, pause_state), pausestate);
                }
            }
        }
        /*
         * gepc-ref D194/D238: hold the player on 1.2 Solitaire every poll.
         * The mapping below only makes sense under that style, and the watch
         * Controls page (options.c, sub_GAME_7F0A611C) or a save load can
         * change it; after the watch the left stick became look and the right
         * one did nothing. Re-asserting is plain field writes, as the setter is.
         */
        if (g_CurrentPlayer != NULL && cur_player_get_control_type() != CONTROLLER_CONFIG_SOLITARE) {
            static s32 lastlogged = -1;
            if (cur_player_get_control_type() != lastlogged) {
                lastlogged = cur_player_get_control_type();
                LOGI("input: control style %d -> Solitaire\n", lastlogged);
            }
            cur_player_set_control_type(CONTROLLER_CONFIG_SOLITARE);
        }
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
        const bool nativePause=gevrNativePauseOpen()!=0;
#else
        const bool nativePause=false;
#endif
        struct player *const me = (netIsActive() && !inMenus && localSlot >= 0 && localSlot < INPUT_MAX_SLOT_PADS && g_playerPointers[localSlot])
            ? g_playerPointers[localSlot] : g_CurrentPlayer;
        const bool paused = me && me->pause_state != 0;
        const bool menu = nativePause || bossGetStageNum() == LEVELID_TITLE || paused ||
                          (netIsActive() && me && me->mpmenuon);
        XrVector2f left = {0}, right = {0};
        get_2d_input(0, "thumbstick", &left);
        get_2d_input(1, "thumbstick", &right);
        // Gun fit (launcher "Gun fit...", user): in a level with a gun in hand,
        // the sticks move the gun on the hand - VrGunOffX/Y/Z, which
        // bondview2.c gevrStereoGunMatrix reads every frame - instead of the
        // player: the move stick forward/back and sideways, the turn stick up
        // and down, about 3 cm a second. A keeps it (goldeneye-vr.ini), B puts
        // it back; Menu + A starts and ends it in play. The game gets neither
        // stick nor A/B. GoldenEye X's models keep their own fit (user), and X
        // switches a scoped gun's fit to its scope's lens and back (user).
        bool fitting = false;
        {
            static bool fitWas = false, aHeld = true, bHeld = true, xHeld = true, yHeld = true, mtHeld = true;
            static u32 fitLast;
            const u32 now = SDL_GetTicks();
            fitting = VrGunFitArmed && !menu && g_gevrStereo && gevrGunFitAvailable();
            const int gex = fitting && gevrGexHeld(GUNRIGHT) ? 1 : 0;
            /* the model's own set: GoldenEye's, GoldenEye X's or Bean's (gevr_scope.h) */
            const int look = fitting ? gevrFitLook(GUNRIGHT) : 0;
            float *gunOff[3] = { &VrGunOffX, &VrGunOffY, &VrGunOffZ };
            float (*gripTrim)[6] = gex ? VrGexGripTrim : look == 2 ? VrBeanGripTrim : VrGripTrim;
            float *reloadGrab = look == 2 ? VrBeanReloadGrab : VrReloadGrab[gex];
            const char *lookName = gex ? ", GoldenEye X" : look == 2 ? ", Bean" : "";
            if (look == 2) {
                gunOff[0] = &VrBeanGunOff[0];
                gunOff[1] = &VrBeanGunOff[1];
                gunOff[2] = &VrBeanGunOff[2];
            }
            const s32 scope = fitting ? gevrScopeFitIndex() : -1;
            const s32 fitItem = fitting ? (s32)getCurrentPlayerWeaponId(GUNRIGHT) : -1;
            /* the rifle butt as a bat: the item is the fist, the model the rifle's; its
             * fits are its own (gevr_gexweapon.h; user: Gun fit could not move it) */
            const bool bat = gex && gevrStereoClubBat(GUNRIGHT);
            /* ... and Bean's rifle in the PP7's glove: the rifle through the fist alone (gun.c gevrBeanBatPose) */
            const bool beanBat = fitting && !gex && gevrStereoClubBat(GUNRIGHT);
            const s32 batRifle = bat ? gevrGexWeaponForHand(GUNRIGHT)->item : -1;
            if (bat || beanBat) {
                float *fit = gevrBatFit();
                gunOff[0] = &fit[0];
                gunOff[1] = &fit[1];
                gunOff[2] = &fit[2];
            } else if (gex) {
                float *fit = gevrGexGunFit(fitItem);
                gunOff[0] = &fit[0];
                gunOff[1] = &fit[1];
                gunOff[2] = &fit[2];
            } else if (gevrGunOffOwnOf(look, fitItem) != NULL) {
                /* the gun's own place (gevr_scope.h; user: each model holds the hand its own way) */
                float *own = (float *)gevrGunOffOwnOf(look, fitItem);
                gunOff[0] = &own[0];
                gunOff[1] = &own[1];
                gunOff[2] = &own[2];
            }
            if (scope < 0) gevrScopeFitting = 0;
            if (!fitting || !gevrReloadFitAvailable()) gevrReloadFitting = 0;
            if (!gex) gevrOffHandFitting = 0;
            /* The reload places and the magazine's fits are the gun the hands reload,
             * whichever hand holds it and whichever models draw it: a gun in the left
             * hand with the right bare is reloaded by the right (bondview2.c
             * gevrReloadSupportGun; user, 2026-11-22: no magazine fit for it). The
             * reloading hand's controller has that gun slot's index; its trigger sets
             * the places, and the sticks' sideways follow it as the gun on a left hand
             * does. A Bean or GoldenEye model's magazine has the held and well fits
             * too (gun.c gevrBeanMagFit). */
            const int magGun = fitting ? gevrReloadSupportGun() : GUNRIGHT;
            const bool magGex = fitting && gevrGexHeld(magGun);
            const GexWeaponDef *magDef = magGex ? gevrGexWeaponForHand(magGun) : NULL;
            const bool magBat = magGex && gevrStereoClubBat(magGun);
            const bool beanMag = fitting && !magGex && gevrBeanMagFitAvailable();
            const bool magAmmo = beanMag || (magDef != NULL && !magBat && gevrGexHasAmmo(magDef));
            const bool magInstalled = magDef != NULL && !magBat && gevrGexHasMagazine(magDef);
            const s32 magItem = fitting ? (s32)getCurrentPlayerWeaponId(magGun) : -1;
            const float magSide = (VrLeftHandedMode != (magGun == GUNLEFT)) ? -1.0f : 1.0f;
            if (!magAmmo) gevrHeldMagFitting = 0;
            if (!magAmmo) gevrWellFitting = 0;
            if (!magInstalled) gevrInstalledMagFitting = 0;
            if (!fitting || !gevrMuzzleFitAvailable()) gevrMuzzleFitting = 0;
            if (!gex) gevrGunHandFitting = 0;
            if (!fitting || !gevrBodySlotFitAvailable()) gevrBodySlotFitting = 0;
            if (fitting && !fitWas) {
                gevrGunFitSaved(false);
                gevrGadgetFitBegin();
                aHeld = bHeld = xHeld = yHeld = mtHeld = true;   /* a button already down does not answer */
                fitLast = now;
                LOGI("input: gun fit on (%.1f %.1f %.1f%s)\n", *gunOff[0], *gunOff[1], *gunOff[2], lookName);
            }
            if (fitting) {
                const float dz = 0.15f, rate = 3.0f;
                float dt = (now - fitLast) / 1000.0f;
                if (dt > 0.1f) dt = 0.1f;
                fitLast = now;
                float mx = fabsf(left.x) < dz ? 0.0f : left.x;
                float my = fabsf(left.y) < dz ? 0.0f : left.y;
                float ry = fabsf(right.y) < dz ? 0.0f : right.y;
                float rx = fabsf(right.x) < dz ? 0.0f : right.x;
                const s32 gadget = gevrGadgetFitItem();
                /* X: gun, scope, reload places, off hand, held magazine, well, installed magazine, barrel tip,
                 * GE-X's gun hand, the body slots (bondview2.c gevrFitNextLine says which is next) */
                const bool x = get_button_state(0, "x");
                if (x && !xHeld && gadget < 0) {
                    static const char *const names[10] = { "gun", "scope", "reload", "off hand", "held magazine", "magazine well", "installed magazine", "barrel tip", "gun hand", "body slots" };
                    /* the bat has no magazine to fit; the reloaded gun's, either hand (bondview2.c gevrFitNextLine alike) */
                    const bool ammo = magAmmo;
                    const bool can[10] = { true, scope >= 0, gevrReloadFitAvailable() != 0, gex != 0,
                        ammo, ammo,
                        magInstalled, gevrMuzzleFitAvailable() != 0,
                        gex != 0, gevrBodySlotFitAvailable() != 0 };
                    int mode = gevrScopeFitting ? 1 : gevrReloadFitting ? 2 : gevrOffHandFitting ? 3
                        : gevrHeldMagFitting ? 4 : gevrWellFitting ? 5 : gevrInstalledMagFitting ? 6 : gevrMuzzleFitting ? 7
                        : gevrGunHandFitting ? 8 : gevrBodySlotFitting ? 9 : 0;
                    do {
                        mode = (mode + 1) % 10;
                    } while (!can[mode]);
                    gevrScopeFitting = mode == 1;
                    gevrReloadFitting = mode == 2;
                    gevrOffHandFitting = mode == 3;
                    gevrHeldMagFitting = mode == 4;
                    gevrWellFitting = mode == 5;
                    gevrInstalledMagFitting = mode == 6;
                    gevrMuzzleFitting = mode == 7;
                    gevrGunHandFitting = mode == 8;
                    gevrBodySlotFitting = mode == 9;
                    LOGI("input: gun fit on the %s\n", names[mode]);
                }
                xHeld = x;
                /* the reload mode: the reloading hand where the magazine is taken (its
                 * trigger) and where the belt is (Y), shown, not steered; the well mode:
                 * its trigger sets the well at the held magazine's tip */
                const bool mt = get_button_state(magGun, "trigger"), yb = get_button_state(0, "y");
                if (gevrReloadFitting && mt && !mtHeld) gevrReloadFitSetGrab();
                if (gevrReloadFitting && yb && !yHeld) gevrReloadFitSetBelt();
                if (beanBat && gevrStereoTwoHandGrip() && yb && !yHeld) {
                    /* both hands on the rifle bat: how it swings, to compare (gun.c gevrBeanBatPose) */
                    extern int VrBatTwoHand;   /* vr_settings_defaults.c */
                    VrBatTwoHand = !VrBatTwoHand;
                    LOGI("input: the rifle bat swings by %s\n", VrBatTwoHand ? "the hands' line" : "the wrist, the line apart");
                }
                if (gevrWellFitting && mt && !mtHeld) gevrReloadFitSetWell();
                s_gunFitMarkCtrl = (gevrReloadFitting || gevrWellFitting) && mt ? magGun : -1;   /* the game's shot or punch waits */
                mtHeld = mt;
                {
                    /* ... and where the gun is racked (gevr_rack.h): the reloading hand there, its grip */
                    static bool rackGrip = true;
                    extern void gevrRackFitSet(void);   /* bondview2.c */
                    const bool lg = get_button_state(magGun, "grip");
                    if (gevrReloadFitting && lg && !rackGrip) gevrRackFitSet();
                    rackGrip = lg;
                }
                /* the body slots (gevr_bodyslots.c): the move stick's sideways flick
                 * picks a slot, a fresh grip puts it where that hand is, Y back to
                 * its default for your height; shown, not steered */
                {
                    static bool slotFlick, slotGrip[2];
                    for (int c = 0; c < 2; c++) {
                        const bool g = get_button_state(c, "grip");
                        if (gevrBodySlotFitting && g && !slotGrip[c]) gevrBodySlotFitSet(c);
                        slotGrip[c] = g;
                    }
                    if (gevrBodySlotFitting && fabsf(left.x) >= 0.65f && !slotFlick) {
                        gevrBodySlotFitPick(left.x > 0.0f ? 1 : -1);
                        slotFlick = true;
                    } else if (fabsf(left.x) <= 0.3f) {
                        slotFlick = false;
                    }
                    if (gevrBodySlotFitting && yb && !yHeld) gevrBodySlotFitReset();
                }
                yHeld = yb;
                /* Grab to fit (user: turning the holding hand with the sticks was
                 * awkward): holding the off hand's trigger, the holding hand takes the
                 * off hand's own place and turn on the gun (bondview2.c
                 * gevrStereoTwoHandFollow) and keeps it when let go; without a hold the
                 * gun moves with the off hand, from where the trigger was pressed. Not in
                 * the X modes, whose trigger marks places, nor GoldenEye X's own support
                 * hand, which has its own fit. */
                bool grabbed = false;
                {
                    static bool grabWas;
                    static float grabBase[3], grabFrom[3];
                    const bool plainMode = !gevrScopeFitting && !gevrReloadFitting && !gevrOffHandFitting
                        && !gevrHeldMagFitting && !gevrWellFitting && !gevrInstalledMagFitting && !gevrMuzzleFitting
                        && !gevrGunHandFitting && !gevrBodySlotFitting;
                    const bool twoHand = gevrStereoTwoHandGrip() != 0;
                    const bool gexOwnHold = twoHand && gevrGexHeld(gevrStereoTwoHandGun()) && VrGexGuns;
                    const bool grab = plainMode && gadget < 0 && !gexOwnHold
                        && get_button_state(twoHand ? gevrStereoTwoHandSupportCtrl() : 0, "trigger");
                    if (grab && twoHand) {
                        float follow[6];
                        if (gevrStereoTwoHandFollow(follow)) {
                            const s32 holdGun = gevrStereoTwoHandGun();
                            const int holdLook = gevrFitLook(holdGun);
                            float *t = gripTrim[gevrStereoTwoHandClass()];
                            float *own = gevrGripTrimOwnFit(holdLook, (s32)getCurrentPlayerWeaponId(holdGun), t);
                            memcpy(own != NULL ? own : t, follow, sizeof(follow));
                            grabbed = true;
                        }
                    } else if (grab) {
                        float here[3];
                        if (gevrGunFitOffHand(here)) {
                            if (!grabWas) {
                                /* the gun's own place, from the shared one if it has none yet */
                                if (!gex) {
                                    const float shared[3] = { *gunOff[0], *gunOff[1], *gunOff[2] };
                                    float *own = gevrGunOffOwnFit(look, fitItem, shared);
                                    if (own != NULL) {
                                        gunOff[0] = &own[0];
                                        gunOff[1] = &own[1];
                                        gunOff[2] = &own[2];
                                    }
                                }
                                for (int k = 0; k < 3; k++) {
                                    grabBase[k] = here[k];
                                    grabFrom[k] = *gunOff[k];
                                }
                            }
                            for (int k = 0; k < 3; k++) *gunOff[k] = grabFrom[k] + here[k] - grabBase[k];
                            grabbed = true;
                        }
                    }
                    if (grabbed && !grabWas) LOGI("input: gun fit grab (%s)\n", twoHand ? "the holding hand" : "the gun");
                    grabWas = grabbed;
                    s_gunFitGrab = grabbed;
                }
                if (grabbed) {
                    /* the hand places it; the sticks rest */
                } else if (gadget >= 0) {
                    /* A gadget in the gun hand: its own pose (bondview2.c s_gevrItemPoses) -
                     * the move stick forward and sideways, the turn stick up and its
                     * size; holding the right grip, the sticks turn it instead, about
                     * 45 degrees a second (move stick: X forward, Z sideways; turn stick: Y). */
                    const float side = VrLeftHandedMode ? 1.0f : -1.0f;   /* the model's left is the holder's right negated */
                    if (get_button_state(1, "grip")) {
                        gevrGadgetFitNudge(gadget, 0, 0, 0, my * 45.0f * dt, rx * 45.0f * dt, mx * 45.0f * dt * -side, 0);
                    } else {
                        gevrGadgetFitNudge(gadget, mx * rate * dt * side, ry * rate * dt, my * rate * dt, 0, 0, 0, rx * 0.5f * dt);
                    }
                } else if (gevrReloadFitting || gevrBodySlotFitting) {
                    /* the places are shown with the hands (above): the sticks rest */
                } else if (gevrGunHandFitting) {
                    /* GE-X's own gun hand on the gun (user: the grenade launcher's hand
                     * missed its grip): the sticks move it, as the gun on its hand;
                     * holding the gun hand's grip they turn it about its palm */
                    if (get_button_state(1, "grip")) {
                        /* the bat's hand: its own, made from the rifle's (gevr_gexweapon.c) */
                        float *r = gevrGexHandRotFit(fitItem);
                        if (bat) {
                            gevrGexBatHandOwn(batRifle);
                            r = VrGexBatFit[2];
                        }
                        r[0] += my * 45.0f * dt;
                        r[1] += ry * 45.0f * dt;
                        r[2] += mx * 45.0f * dt;
                        for (int k = 0; k < 3; k++) {
                            /* the same turn either side of a whole one (the fist's ran to -882) */
                            if (r[k] > 180.0f) r[k] -= 360.0f;
                            if (r[k] < -180.0f) r[k] += 360.0f;
                        }
                    } else {
                        extern s32 gevrGexHandHeld(s32 hand);   /* gun.c: a knife, grenade or mine */
                        float *h = bat ? gevrGexBatHandOwn(batRifle) : gevrGexHandFit(fitItem);
                        h[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                        h[2] -= my * rate * dt;
                        h[1] += ry * rate * dt;
                        if (gevrGexHandHeld(GUNRIGHT)) {
                            /* a hand-held item: the turn stick's sideways sizes it (user) */
                            float *size = gevrGexItemSizeFit(fitItem);
                            size[0] += rx * 0.5f * dt;
                            if (size[0] < -0.8f) size[0] = -0.8f;
                            if (size[0] > 2.0f) size[0] = 2.0f;
                        }
                    }
                } else if (gevrInstalledMagFitting) {
                    float *fit = gevrGexInstalledMagFit(magItem);
                    fit[0] += mx * rate * dt * magSide;
                    fit[2] -= my * rate * dt;
                    fit[1] += ry * rate * dt;
                } else if (gevrWellFitting) {
                    float *wellFit = beanMag ? gevrBeanMagFit(magItem, 1) : gevrGexWellFit(magItem);
                    wellFit[0] += mx * rate * dt * magSide;
                    wellFit[2] -= my * rate * dt;
                    wellFit[1] += ry * rate * dt;
                } else if (gevrHeldMagFitting) {
                    /* the primary hand reloading a gun in the other has its own (gun.c);
                     * the palm's sideways is the holder's right whichever hand holds it */
                    float *magFit = beanMag ? gevrBeanMagFit(magItem, magGun == GUNLEFT ? 2 : 0) : gevrGexHeldMagFit(magItem);
                    magFit[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    magFit[2] -= my * rate * dt;
                    magFit[1] += ry * rate * dt;
                } else if (gevrOffHandFitting && gevrGexWeaponForHand(GUNRIGHT) != NULL
                           && gevrGexWeaponForHand(GUNRIGHT)->offHandMatrix > 0) {
                    /* the off hand holds the rig's own item (the remote mine's detonator,
                     * user: no fit for it): the sticks move it on the wrist, holding the
                     * right grip they turn it about the palm (gun.c gevrGexOffHoldFit) */
                    if (get_button_state(1, "grip")) {
                        float *r = gevrGexSupportRotFit(fitItem);
                        r[0] += my * 45.0f * dt;
                        r[1] += ry * 45.0f * dt;
                        r[2] += mx * 45.0f * dt;
                        for (int k = 0; k < 3; k++) {
                            /* the same turn either side of a whole one (it ran to -787) */
                            if (r[k] > 180.0f) r[k] -= 360.0f;
                            if (r[k] < -180.0f) r[k] += 360.0f;
                        }
                    } else {
                        float *h = gevrGexSupportFit(fitItem);
                        h[0] += mx * rate * dt;
                        h[2] -= my * rate * dt;
                        h[1] += ry * rate * dt;
                    }
                } else if (gevrOffHandFitting && get_button_state(0, "grip")) {
                    /* holding the left grip, the off hand (and its watch arm) turns about
                     * its palm (user: its angle could not be set): the move stick
                     * forward and sideways, the turn stick sideways, ~45 degrees a second */
                    VrGexOffRot[0] += my * 45.0f * dt;
                    VrGexOffRot[1] += rx * 45.0f * dt;
                    VrGexOffRot[2] += mx * 45.0f * dt;
                    for (int k = 0; k < 3; k++) {
                        if (VrGexOffRot[k] > 180.0f) VrGexOffRot[k] -= 360.0f;
                        if (VrGexOffRot[k] < -180.0f) VrGexOffRot[k] += 360.0f;
                    }
                } else if (gevrOffHandFitting && get_button_state(1, "grip")) {
                    /* holding the right grip, the watch on GE-X's left wrist (user: over
                     * the wrist, sized to the arm): forward and sideways, up and down,
                     * and the turn stick's sideways its size */
                    VrGexWatch[0] += my * rate * dt;
                    VrGexWatch[2] += mx * rate * dt;
                    VrGexWatch[1] += ry * rate * dt;
                    VrGexWatch[3] += rx * 0.5f * dt;
                    if (VrGexWatch[3] < 0.5f) VrGexWatch[3] = 0.5f;
                    if (VrGexWatch[3] > 3.0f) VrGexWatch[3] = 3.0f;
                } else if (gevrOffHandFitting) {
                    /* GE-X's off hand, empty or holding a magazine (user: it sat
                     * ahead of the hand): the sticks move it, as the gun on its hand */
                    VrGexHeldMag[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    VrGexHeldMag[2] -= my * rate * dt;
                    VrGexHeldMag[1] += ry * rate * dt;
                } else if (gevrScopeFitting) {
                    /* the scope's lens, as the gun moves, and the turn stick's
                     * sideways makes it wider or narrower */
                    float *s = gevrScopeFitOf(look, scope);
                    s[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    s[2] -= my * rate * dt;
                    s[1] += ry * rate * dt;
                    s[3] += rx * rate * dt;
                } else if (gevrMuzzleFitting && fitItem > 0 && fitItem < GEVR_MAX_WEAPONS) {
                    /* Muzzle / barrel tip fit:
                     * Left stick: Forward/Back (Z), Side (X)
                     * Right stick: Up/Down (Y)
                     */
                    float *mtrim = gevrMuzzleTrimOf(look, fitItem);
                    mtrim[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    mtrim[2] += my * rate * dt;
                    mtrim[1] += ry * rate * dt;
                } else if (bat && gevrStereoTwoHandGrip()) {
                    /* both hands on the bat: the off hand where it holds (gun.c
                     * gevrGexBatOffFitTo; user: it sat off the rifle) - the sticks move
                     * it, holding the gun hand's grip they turn it about its palm */
                    if (get_button_state(1, "grip")) {
                        float *r = VrGexBatFit[4];
                        r[0] += my * 45.0f * dt;
                        r[1] += ry * 45.0f * dt;
                        r[2] += mx * 45.0f * dt;
                        for (int k = 0; k < 3; k++) {
                            if (r[k] > 180.0f) r[k] -= 360.0f;
                            if (r[k] < -180.0f) r[k] += 360.0f;
                        }
                    } else {
                        float *o = VrGexBatFit[3];
                        o[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                        o[2] -= my * rate * dt;
                        o[1] += ry * rate * dt;
                    }
                } else if (beanBat && gevrStereoTwoHandGrip()) {
                    /* both hands on Bean's or GoldenEye's own rifle bat: where its end sits
                     * in the off hand (bondview2.c gevrBatOffPalm; owner, 2026-11-22: it sat
                     * at the wrist) - the sticks move it, its sideways as the hand is mirrored */
                    float *o = VrGexBatFit[gevrBeanIsEnabled() ? 7 : 8];
                    const s32 batGun = gevrStereoTwoHandGun();
                    o[0] += mx * rate * dt * ((VrLeftHandedMode != (batGun == GUNLEFT)) ? -1.0f : 1.0f);
                    o[2] -= my * rate * dt;
                    o[1] += ry * rate * dt;
                } else if (bat || beanBat) {
                    /* the rifle butt as a bat, in one hand: the rifle through the fist -
                     * the turn stick down slides the fist toward the butt (gun.c
                     * gevrGexBatPose), the move stick across it (user) */
                    *gunOff[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    *gunOff[2] -= my * rate * dt;
                    *gunOff[1] += ry * rate * dt * 3.0f;   /* the rifle is 93 cm long */
                    /* muzzle to butt (gun.c gevrGexBatHandle: 11 cm of it below the fist as drawn) */
                    if (*gunOff[1] > 11.05f) *gunOff[1] = 11.05f;
                    if (*gunOff[1] < -81.77f) *gunOff[1] = -81.77f;
                } else if (gevrStereoTwoHandGrip() && gevrGexHeld(gevrStereoTwoHandGun()) && VrGexGuns) {
                    /* GoldenEye X's own left hand holds it (gun.c): where, cm forward,
                     * up and out along the gun (user: the hold was taken too near the
                     * magazine); the hold is taken there too */
                    const s32 gun = gevrStereoTwoHandGun();
                    const s32 supportItem = getCurrentPlayerWeaponId(gun);
                    if (gevrGexWeaponGet(supportItem) != NULL && get_button_state(1 - gun, "grip")) {
                        gevrGexSupportRotFit(supportItem)[0] += my * 45.0f * dt;
                        gevrGexSupportRotFit(supportItem)[1] += ry * 45.0f * dt;
                        gevrGexSupportRotFit(supportItem)[2] += mx * 45.0f * dt;
                    } else {
                        float *supportFit = gevrGexSupportFit(supportItem);
                        supportFit[0] += my * rate * dt;
                        supportFit[2] += mx * rate * dt;
                        supportFit[1] += ry * rate * dt;
                    }
                } else if (gevrStereoTwoHandGrip()) {
                    /* Holding with both hands (#35, user): the holding hand instead, for
                     * this class of gun - [0] out to the off hand's side (so the move
                     * stick's right is inward), [1] up, [2] forward, [3] its tilt, about
                     * 45 degrees a second on the turn stick's sideways - or, with the
                     * right grip held, [5] its roll (user: to turn it more underhand). */
                    float *t = gripTrim[gevrStereoTwoHandClass()];
                    /* the gun's own hold (gevr_scope.h), made from its class's the first time it moves */
                    const s32 holdGun = gevrStereoTwoHandGun();
                    const int holdLook = gevrFitLook(holdGun);
                    const s32 holdItem = (s32)getCurrentPlayerWeaponId(holdGun);
                    if (gevrGripTrimOwnOf(holdLook, holdItem) != NULL) {
                        t = (float *)gevrGripTrimOwnOf(holdLook, holdItem);
                    } else if (mx != 0.0f || my != 0.0f || ry != 0.0f || rx != 0.0f) {
                        float *own = gevrGripTrimOwnFit(holdLook, holdItem, t);
                        if (own != NULL) t = own;
                    }
                    t[0] -= mx * rate * dt;
                    t[2] += my * rate * dt;
                    t[1] += ry * rate * dt;
                    t[get_button_state(1, "grip") ? 5 : 3] += rx * 45.0f * dt;
                } else {
                    /* the gun's own place, made from the shared one the first time it moves */
                    if (!gex && (mx != 0.0f || my != 0.0f || ry != 0.0f) && gevrGunOffOwnOf(look, fitItem) == NULL) {
                        const float shared[3] = { *gunOff[0], *gunOff[1], *gunOff[2] };
                        float *own = gevrGunOffOwnFit(look, fitItem, shared);
                        if (own != NULL) {
                            gunOff[0] = &own[0];
                            gunOff[1] = &own[1];
                            gunOff[2] = &own[2];
                        }
                    }
                    /* +X is the holder's right (mirrored when left-handed), +Z back toward you */
                    *gunOff[0] += mx * rate * dt * (VrLeftHandedMode ? -1.0f : 1.0f);
                    *gunOff[2] -= my * rate * dt;
                    *gunOff[1] += ry * rate * dt;
                }
                /* A saves and B undoes back to the last save; the fit goes on, for the
                 * next gun or gadget, until Menu + A ends it (below, user) */
                const bool a = get_button_state(1, "a"), b = get_button_state(1, "b");
                if (a && !aHeld) {
                    vrSettingsSave();
                    gevrGadgetFitEnd(true);
                    gevrGadgetFitBegin();
                    gevrGunFitSaved(false);
                    LOGI("input: gun fit kept (%.1f %.1f %.1f%s)\n", *gunOff[0], *gunOff[1], *gunOff[2], lookName);
                    if (scope >= 0) {
                        const float *s = gevrScopeFitOf(look, scope);
                        LOGI("input: scope %d fit %.1f %.1f %.1f, %.1f wider\n", scope, s[0], s[1], s[2], s[3]);
                    }
                    if (fitItem > 0 && fitItem < GEVR_MAX_WEAPONS) {
                        const float *m = gevrMuzzleTrimOf(look, fitItem);
                        LOGI("input: muzzle %d fit %.1f %.1f %.1f%s\n", fitItem, m[0], m[1], m[2], lookName);
                    }
                    LOGI("input: reload fit, magazine %.1f %.1f %.1f, belt %.0f %.0f %.0f, held %.1f %.1f %.1f, watch %.1f %.1f %.1f x%.2f\n",
                         reloadGrab[0], reloadGrab[1], reloadGrab[2],
                         VrReloadBelt[0], VrReloadBelt[1], VrReloadBelt[2], VrGexHeldMag[0], VrGexHeldMag[1], VrGexHeldMag[2],
                         VrGexWatch[0], VrGexWatch[1], VrGexWatch[2], VrGexWatch[3]);
                } else if (b && !bHeld) {
                    gevrGunFitSaved(true);
                    gevrGadgetFitEnd(false);
                    gevrGadgetFitBegin();
                    LOGI("input: gun fit undone\n");
                }
                aHeld = a;
                bHeld = b;
                left.x = left.y = right.x = right.y = 0.0f;
            }
            if (!fitting) s_gunFitGrab = false;
            if (!fitting) s_gunFitMarkCtrl = -1;
            if (fitWas && !fitting) gevrGadgetFitEnd(-1);   /* paused, put away or switched off: the edits stay, unsaved */
            if (!fitting) gevrScopeFitting = gevrOffHandFitting = gevrHeldMagFitting = gevrWellFitting = gevrInstalledMagFitting = gevrMuzzleFitting = gevrGunHandFitting = 0;
            fitWas = fitting;
            /* 1 fitting; 2 on in a level with nothing that fits in hand (bondview2.c says so) */
            gevrGunFitActive = fitting ? 1 : (VrGunFitArmed && !menu && g_gevrStereo) ? 2 : 0;
        }
        // Watch: grips are the N64 L/R triggers, which turn its pages.
        if (paused && get_button_state(0, "grip")) npad->button |= L_TRIG;
        if (paused && get_button_state(1, "grip")) npad->button |= R_TRIG;
        // Screen mode: either trigger fires (the left one was unmapped).
        // Stereo: each hand's trigger is its own gun, as in Perfect Dark VR and
        // GEVR PC - the right trigger is GoldenEye's Z (the right gun) and the
        // left one fires what the left hand holds; with the left hand empty it
        // does nothing, as GEVR PC's left trigger ("fire the gun in your left
        // hand") and PD VR's. It used to press R there, which aimed and lit the
        // gun hand's crosshair (user, 2026-10-10: confusing beside the gun
        // hand's grip, which aims/zooms).
        extern int vr_mr_active(void);
        /* Window & Diorama are third-person spatial views: flip Touch controls on the fly
         * to flat-VR gamepad controls (no 1P body slots, hand reload, motion throw or wrist watch). */
        const bool mrFlatCtrl = vr_mr_active() != 0;
        const bool stereoplay = g_gevrStereo && !menu && !mrFlatCtrl;
        // Dual-wielding (issue #15): GoldenEye's R only aims - both guns take
        // turns on Z - so the left trigger fires the left gun instead, as in
        // Perfect Dark VR: it presses Z too, and gunfire.c gunTickGameplay
        // gives each gun its own trigger (gevrVrTriggerDown).
        gevrVrTriggerDown[0] = get_button_state(1, "trigger");   /* GUNRIGHT */
        gevrVrTriggerDown[1] = get_button_state(0, "trigger");   /* GUNLEFT */
        if (s_gunFitGrab) {
            /* Gun fit's grab holds the off hand's trigger: neither gun fires */
            gevrVrTriggerDown[gevrStereoTwoHandGrip() && gevrStereoTwoHandSupportCtrl() == 1 ? 0 : 1] = 0;
        }
        if (s_gunFitMarkCtrl >= 0) {
            /* ... and setting a reload place takes that hand's trigger (controller 1 is GUNRIGHT's) */
            gevrVrTriggerDown[1 - s_gunFitMarkCtrl] = 0;
        }
        /* GE-X's remote mines (gun.c): the off hand's trigger detonates them, on
         * the screen and in the headset, instead of aiming or firing */
        {
            static bool detonateWas;
            const bool detonate = !menu && gevrGexMineDetonates() && get_button_state(0, "trigger");

            if (detonate && !detonateWas) gevrGexDetonateRequest();
            detonateWas = detonate;
            if (detonate || gevrGexMineDetonates()) gevrVrTriggerDown[1] = 0;
        }
        if (stereoplay && gevrDualWielding()) {
            if (gevrVrTriggerDown[0] || gevrVrTriggerDown[1]) npad->button |= Z_TRIG;
        } else if (stereoplay) {
            if (get_button_state(1, "trigger") && gevrVrTriggerDown[0]) npad->button |= Z_TRIG;
        } else if (get_button_state(1, "trigger") || (get_button_state(0, "trigger") && !gevrGexMineDetonates())) {
            npad->button |= Z_TRIG;
        }
        if (get_button_state(1, "a")) npad->button |= A_BUTTON;
        if (get_button_state(1, "b")) npad->button |= B_BUTTON;
        // Menu button (issue #16): a tap is START, sent on release. A tap also
        // closes the in-game panel, which both grips and a held right-stick
        // click open (below; a Menu hold opened it until 2026-11-09). Menu + B
        // is the microphone and Menu + A Gun fit: a chord takes the press, so
        // no START follows it.
        {
            static u32 downat = 0;
            static bool consumed = false;
            static int panelWas = 0;
            static u32 panelReleaseBlock = 0;
            const u32 t = SDL_GetTicks();
            const bool held = get_button_state(0, "menu");
            s_menuHeld = held;
            if (panelWas && !s_gevrPanel) {
                panelReleaseBlock = npad->button & (A_BUTTON | B_BUTTON | Z_TRIG);
                if (s_gevrPanelPaused) {
                    s_gevrPanelPaused = 0;
                    if (paused) s_gevrStartUntil = t + 100;   /* the watch it opened closes */
                }
            }
            panelWas = s_gevrPanel;
            panelReleaseBlock &= npad->button;
            npad->button &= ~panelReleaseBlock;
            if (s_gevrPanel) {
                /* B, Resume, or a Menu tap closes it; the hold that opened it does not */
                if (held) {
                    if (!downat) {
                        downat = t ? t : 1;
                        consumed = false;
                    }
                } else {
                    if (downat && !consumed) s_gevrPanel = 0;
                    downat = 0;
                }
            } else if (held) {
                if (!downat) {
                    downat = t ? t : 1;
                    consumed = false;
                }
                /* Menu + the other hand's B (the physical right controller's,
                 * whichever hand is the gun hand): the multiplayer microphone.
                 * Two hands, nothing else bound; Menu is consumed (no START on
                 * release, no prompt) and B held back while Menu is down, so
                 * nothing leaks into the game (the old X+Y chord sent a reload
                 * or a weapon change and gave no sign it had worked). */
                {
                    static bool micWas = false;
                    const bool mic = VrLeftHandedMode ? get_button_state(0, "y") : get_button_state(1, "b");
                    if (mic && !micWas && netIsActive()) {
                        netVoiceToggleMuted();
                        gevrMicToggleMsg = netVoiceIsMuted() ? 1 : 2;
                        mpwatchPlayBeep();
                        consumed = true;
                        LOGI("input: menu + B -> microphone %s\n", netVoiceIsMuted() ? "muted" : "on");
                    }
                    micWas = mic;
                }
                if (!VrLeftHandedMode) npad->button &= ~B_BUTTON;
                /* Menu + the gun hand's A: Gun fit on or off in play (user), so
                 * guns and gadgets can be fitted one after another without the
                 * launcher; A saves (above), so ending it keeps what was set. */
                {
                    extern s32 getPlayerCount(void);
                    static bool fitChordWas = true;
                    const bool fitChord = get_button_state(1, "a");
                    /* single player only: not online, not split screen (user) */
                    if (fitChord && !fitChordWas && g_gevrStereo && !menu && !netIsActive() && getPlayerCount() == 1) {
                        VrGunFitArmed = !VrGunFitArmed;
                        gevrSwallowA = true;
                        consumed = true;
                        LOGI("input: menu + A -> gun fit %s\n", VrGunFitArmed ? "on" : "off");
                    }
                    fitChordWas = fitChord;
                }
            } else {
                if (downat && !consumed) s_gevrStartUntil = t + 100;
                downat = 0;
            }
            inputCompanionStart(t);
            if (t < s_gevrStartUntil) npad->button |= START_BUTTON;
        }
        const bool rightGrip = get_button_state(1, "grip");
        const bool leftGrip = get_button_state(0, "grip");
        const bool rightThrowable = !mrFlatCtrl && g_CurrentPlayer && VrMotionThrowing && gevrIsThrowable(getCurrentPlayerWeaponId(GUNRIGHT));
        const bool leftThrowable = !mrFlatCtrl && g_CurrentPlayer && VrMotionThrowing && gevrIsThrowable(getCurrentPlayerWeaponId(GUNLEFT));
        // GEVR PC's grip gestures (bondview2.c gevrGripGestureTry): a fresh
        // press waits one game tick while it decides whether the hand is at
        // the hip, a mine, a pickup or a door; one it takes neither aims nor
        // shows the sight until let go. Not in Gun fit, where the grip turns
        // the gadget.
        bool gripTaken[2] = { false, false };
        {
            static bool gripWas[2];
            const bool grips[2] = { leftGrip, rightGrip };
            for (int c = 0; c < 2; c++) {
                const bool on = stereoplay && !fitting
                    && gevrBodyGripHeld(gripWas[c], grips[c], get_analog_value(c, "grip"));
                gevrGripGestureInput(c, on && !gripWas[c], on);
                gripWas[c] = on;
                gripTaken[c] = on && gevrGripGestureTaken(c);
            }
        }
        if (!menu && ((rightGrip && !rightThrowable && !gripTaken[1]
                      && !(stereoplay && gevrStereoTwoHandGrip() && gevrStereoTwoHandSupportCtrl() == 1))
                     || (!stereoplay && !mrFlatCtrl && leftGrip && !leftThrowable))) {
            npad->button |= R_TRIG;
        }
        // Issue #37: dual-wielding, the left grip shows the left gun's sight,
        // as Perfect Dark VR's (sight.c sightDrawLeftHand, on vr_button_L_grip).
        // Not R as well: here R aims and zooms.
        vr_button_L_grip = stereoplay && gevrDualWielding() && leftGrip && !leftThrowable && !gripTaken[0]
            && !(gevrStereoTwoHandGrip() && gevrStereoTwoHandSupportCtrl() == 0);
        // Scope sight diagnosis (sniper/laser headset reports): every source of
        // the aim request, logged only when one of them changes.
        {
            static int aimWas = -1;
            const int aim = (stereoplay ? 1 : 0) | (menu ? 2 : 0) | (fitting ? 4 : 0)
                | (rightGrip ? 8 : 0) | (leftGrip ? 16 : 0) | (get_button_state(0, "trigger") ? 32 : 0)
                | (gripTaken[0] ? 64 : 0) | (gripTaken[1] ? 128 : 0)
                | (gevrStereoTwoHandGrip() ? 256 : 0) | ((npad->button & R_TRIG) ? 512 : 0)
                | ((npad->button & L_TRIG) ? 1024 : 0);
            if (aim != aimWas && g_gevrStereo) {
                LOGI("aimsrc: play %d menu %d fit %d gunGrip %d offGrip %d offTrig %d taken %d/%d twoHand %d R %d L %d item %d\n",
                     aim & 1, !!(aim & 2), !!(aim & 4), !!(aim & 8), !!(aim & 16), !!(aim & 32),
                     !!(aim & 64), !!(aim & 128), !!(aim & 256), !!(aim & 512), !!(aim & 1024),
                     g_CurrentPlayer ? (int)getCurrentPlayerWeaponId(GUNRIGHT) : -1);
            }
            aimWas = aim;
        }
        // Body slots (gevr_bodyslots.c): with a looked-at slot's wheel up, the
        // hand's own A or X steps through what the slot holds instead of
        // cycling or opening the wheel, swallowed until let go.
        {
            static bool slotA, slotX;
            const bool a = get_button_state(1, "a"), x = get_button_state(0, "x");
            if (stereoplay && !fitting && !gevrWeaponPanelOpen) {
                if (a && !slotA && !gevrSwallowA && gevrBodySlotButton(1)) gevrSwallowA = true;
                if (x && !slotX && !gevrSwallowX && gevrBodySlotButton(0)) gevrSwallowX = true;
            }
            slotA = a;
            slotX = x;
        }
        // The off hand's buttons do what the gun hand's in the same place do, as
        // in the launcher (user): X (lower) is A, the weapons, and Y (upper) is B,
        // use/reload. (Not the X that just switched the texture pack in the
        // prompt, until let go.)
        if (gevrSwallowX && !get_button_state(0, "x")) gevrSwallowX = false;
        if (get_button_state(0, "x") && !gevrSwallowX) npad->button |= A_BUTTON;
        /* the off hand's upper button is B, unless Menu is held on the other
         * hand: left-handed, that is the microphone chord's B */
        if (get_button_state(0, "y") && !(VrLeftHandedMode && s_menuHeld)) npad->button |= B_BUTTON;
        // Logical dominant/off-hand buttons cycle only that hand. Grip reverses;
        // holding opens that hand's selector. get_button_state handles handedness.
        {
            static u32 adown = 0, xdown = 0;
            static bool apanel = false, aspoilt = false, xpanel = false, xspoilt = false;
            static bool aback = false, xback = false;
            const u32 t = SDL_GetTicks();
            if (gevrSwallowA && !get_button_state(1, "a")) gevrSwallowA = false;
            if (stereoplay && !fitting && !inputSlotLocked(localSlot)) {
                const bool a = !gevrSwallowA && get_button_state(1, "a");
                const bool x = !gevrSwallowX && get_button_state(0, "x");
                if (x && !xdown) {
                    xdown = t ? t : 1;
                    xpanel = false;
                    xspoilt = false;
                    xback = get_button_state(0, "grip");
                }
                npad->button &= ~A_BUTTON;
                if (a) {
                    if (!adown) {
                        adown = t ? t : 1;
                        apanel = false;
                        aspoilt = false;
                        aback = get_button_state(1, "grip");
                    }
                    if (get_button_state(1, "grip")) aback = true;
                    if (gevrWeaponPanelOpen && !apanel) aspoilt = true;
                    if (!apanel && !aspoilt && t - adown >= GEVR_WEAPON_PANEL_HOLD_MS) {
                        apanel = true;
                        gevrWeaponPanelLeft = 0;
                        gevrWeaponPanelOpen = 1;
                        s_vrWheelDropped = false;
                        LOGI("input: weapon panel open\n");
                    }
                } else if (adown) {
                    if (apanel) {
                        if (!s_vrWheelDropped) gevrWeaponPanelRelease = 1;   /* a wheel Drop (#409) chose nothing */
                        s_vrWheelDropped = false;
                        gevrWeaponPanelOpen = 0;
                    } else if (!aspoilt) {
                        if (get_button_state(1, "grip")) aback = true;
                        gevrCycleHandWeapon(0, aback ? -1 : 1);
                    }
                    adown = 0;
                }
                if (x) {
                    if (get_button_state(0, "grip")) xback = true;
                    if (gevrWeaponPanelOpen && !xpanel) xspoilt = true;
                    if (gevrLeftPanelAvailable() && !xpanel && !xspoilt && t - xdown >= GEVR_WEAPON_PANEL_HOLD_MS) {
                        xpanel = true;
                        gevrWeaponPanelLeft = 1;
                        gevrWeaponPanelOpen = 1;
                        s_vrWheelDropped = false;
                        LOGI("input: left hand panel open\n");
                    }
                } else if (xdown) {
                    if (xpanel) {
                        if (!s_vrWheelDropped) gevrWeaponPanelRelease = 1;   /* a wheel Drop (#409) chose nothing */
                        s_vrWheelDropped = false;
                        gevrWeaponPanelOpen = 0;
                    } else if (!xspoilt) {
                        if (get_button_state(0, "grip")) xback = true;
                        gevrCycleHandWeapon(1, xback ? -1 : 1);
                    }
                    xdown = 0;
                }
                /* While a wheel is up the triggers step through its category, as
                 * GTA's d-pad does - the button hand's forward, the other's back -
                 * and fire nothing until both are let go after it closes. */
                {
                    static bool trig[2], wheelfire;
                    const bool t0 = get_button_state(0, "trigger"), t1 = get_button_state(1, "trigger");
                    if (gevrWeaponPanelOpen) {
                        const bool fwd = gevrWeaponPanelLeft ? t0 : t1, back = gevrWeaponPanelLeft ? t1 : t0;
                        const bool fwdWas = gevrWeaponPanelLeft ? trig[0] : trig[1], backWas = gevrWeaponPanelLeft ? trig[1] : trig[0];
                        if (fwd && !fwdWas) gevrWeaponPanelStep++;
                        if (back && !backWas) gevrWeaponPanelStep--;
                        wheelfire = true;
                    } else if (!t0 && !t1) {
                        wheelfire = false;
                    }
                    trig[0] = t0;
                    trig[1] = t1;
                    if (wheelfire) {
                        npad->button &= ~(Z_TRIG | (rightGrip ? 0 : R_TRIG));   /* the right grip's R still aims */
                        gevrVrTriggerDown[0] = gevrVrTriggerDown[1] = 0;
                    }
                }
            } else {
                adown = xdown = 0;
                if (stereoplay && inputSlotLocked(localSlot)) {   /* held through a revival: no press until let go */
                    gevrSwallowA = get_button_state(1, "a");
                    gevrSwallowX = get_button_state(0, "x");
                    gevrWeaponPanelRelease = 0;
                }
                gevrWeaponPanelOpen = 0;
                s_vrWheelDropped = false;
            }
        }
        if (fitting) npad->button &= ~(A_BUTTON | B_BUTTON | R_TRIG);   /* gun fit keeps them (the right grip rolls the grip hand) */
        reloadGameplay = !menu && !fitting && !gevrWeaponPanelOpen
            && !lvlGetControlsLockedFlag();
        /* Co-op & Horde Drop Weapon (#409), the headset's two ways:
         *  - the weapon wheel's Drop: the wheel hand's upper button (B on the gun hand's
         *    wheel, Y on the off hand's) while it is up and that hand's weapon may go; the
         *    wheel closes and its button's release chooses nothing
         *  - Grip + B (gun hand) / Grip + Y (off hand) held 0.45 s drops that hand's weapon,
         *    with a buzz. A press that starts with the grip held waits: let go sooner it is
         *    an ordinary B/Y tap after all (use, reload: the grip is the aim) and goes in
         *    then; held on, the weapon drops and the press is swallowed until let go.
         * Menu + B/Y stays the microphone's (no chord starts while Menu is held). */
        {
            static u32 s_dropChordAt[2];
            static bool s_dropChordWait[2], s_dropChordFired[2], s_dropBtnWas[2];
            static u32 s_dropTapUntil[2];
            extern int vr_mr_diorama_active(void);
            extern int vr_mr_hand_holding(int hand);
            const u32 dtNow = SDL_GetTicks();
            const bool btns[2] = { get_button_state(0, "y"), get_button_state(1, "b") };   /* logical: 0 off hand, 1 gun hand */
            const bool grips[2] = { leftGrip, rightGrip };
            struct player *mePl = (localSlot >= 0 && localSlot < MAX_PLAYER_COUNT) ? g_playerPointers[localSlot] : NULL;
            /* in the Diorama too (owner, 2026-12-21: "online must match"): there the off hand's grip and Y
             * reset the table, both grips move it, and a grip on a figure holds him */
            const bool dioramaPlay = g_gevrStereo && !menu && vr_mr_diorama_active();
            const bool dropOk = (stereoplay || dioramaPlay) && !fitting && !inputFirstSpectates() && !s_menuHeld && gevrDropWeaponEnabled();
            bool waiting = false, tapping = false;

            if (gevrWeaponPanelOpen && dropOk) {
                const int wc = gevrWeaponPanelLeft ? 0 : 1;
                const s32 wHand = gevrWeaponPanelLeft ? GUNLEFT : GUNRIGHT;
                if (btns[wc] && !s_dropBtnWas[wc] && gevrCanDropWeapon(mePl, wHand)) {
                    s_vrDropPending[localSlot][wHand] = 1;   /* mePl: localSlot is a player's */
                    gevrWeaponPanelOpen = 0;
                    s_vrWheelDropped = true;
                    s_dropChordWait[wc] = true;   /* swallowed until let go */
                    s_dropChordFired[wc] = true;
                    if (vr_haptics_ready()) trigger_haptic_vibration_freq_c(wc, 0.55f, 0.08f, 160.0f);
                    LOGI("input: weapon wheel drop (ctrl %d, hand %d)\n", wc, (int)wHand);
                }
            }
            s_vrDropHeldHide = 0;
            for (int c = 0; c < 2; c++) {
                const s32 hand = c ? GUNRIGHT : GUNLEFT;
                const unsigned rbit = c ? 1u : 2u;   /* gevrReloadInputUpdate's bits: 1 the gun hand, 2 the off hand */
                if (btns[c] && !s_dropBtnWas[c] && !s_dropChordWait[c] && dropOk && !gevrWeaponPanelOpen
                    && grips[c] && !(dioramaPlay && (c == 0 || grips[0] || vr_mr_hand_holding(1))) && gevrCanDropWeapon(mePl, hand)) {
                    s_dropChordWait[c] = true;
                    s_dropChordFired[c] = false;
                    s_dropChordAt[c] = dtNow ? dtNow : 1;
                }
                if (s_dropChordWait[c]) {
                    if (btns[c]) {
                        if (!s_dropChordFired[c] && dtNow - s_dropChordAt[c] >= GEVR_DROP_VR_CHORD_MS) {
                            s_dropChordFired[c] = true;
                            if (gevrCanDropWeapon(mePl, hand)) {
                                s_vrDropPending[localSlot][hand] = 1;
                                if (vr_haptics_ready()) trigger_haptic_vibration_freq_c(c, 0.55f, 0.08f, 160.0f);
                                LOGI("input: VR drop chord fired (ctrl %d, hand %d)\n", c, (int)hand);
                            }
                        }
                    } else {
                        if (!s_dropChordFired[c]) {
                            /* let go before 0.45 s: the tap it was, now */
                            s_dropTapUntil[c] = dtNow + 80;
                            s_vrDropTapReplay |= rbit;
                        }
                        s_dropChordWait[c] = false;
                        s_dropChordFired[c] = false;
                    }
                }
                if (s_dropChordWait[c]) {
                    s_vrDropHeldHide |= rbit;
                    waiting = true;
                }
                if ((s32)(s_dropTapUntil[c] - dtNow) > 0) tapping = true;
                s_dropBtnWas[c] = btns[c];
            }
            if (waiting || tapping) {
                /* B as the two upper buttons give it (lines above), less a waiting one, plus a replayed tap */
                const bool bSrc = btns[1] && !s_dropChordWait[1] && !(!VrLeftHandedMode && s_menuHeld);
                const bool ySrc = btns[0] && !s_dropChordWait[0] && !(VrLeftHandedMode && s_menuHeld);
                npad->button &= ~B_BUTTON;
                if (!fitting && (bSrc || ySrc || tapping)) npad->button |= B_BUTTON;
            }
        }
        const bool lclick = get_button_state(0, "thumbstick_click");
        const bool rclick = get_button_state(1, "thumbstick_click");
        const u32 now = SDL_GetTicks();
        // Left stick click toggles crouch (bondview2.c reads gevrCrouchToggled). It acts on
        // release so that a click of both sticks (recentre) or a long hold (bring the
        // screen back, gevr_engine_shim.c) does not crouch as well.
        {
            static bool wasclicked = false;
            static bool spoilt = false;
            static u32 pressedat = 0;
            static s32 crouchstage = -1;
            if (bossGetStageNum() != crouchstage) {
                crouchstage = bossGetStageNum();
                memset(gevrCrouchToggle, 0, sizeof(gevrCrouchToggle));
            }
            if (lclick && !wasclicked) {
                pressedat = now;
                spoilt = false;
            }
            if (lclick && (rclick || inputSlotLocked(localSlot))) spoilt = true;
            if (!lclick && wasclicked && !spoilt && !menu && now - pressedat < 700) {
                const s32 cs = (localSlot >= 0 && localSlot < MAX_PLAYER_COUNT) ? localSlot : 0;
                gevrCrouchToggle[cs] = !gevrCrouchToggle[cs];
            }
            wasclicked = lclick;
        }
        // Both stick clicks: recentre. Stereo faces the body the way you look; the
        // screen comes back in front of you.
        {
            static bool both = false;
            if (lclick && rclick && !both) {
                extern int vr_mr_active(void);
                extern void vr_mr_recenter(void);
                gevrRecenterPending = 1;
                if (gevrVrScreenMode || nativePause) vr_screen_recenter();
                if (vr_mr_active()) vr_mr_recenter();
            }
            both = lclick && rclick;
        }
        // Raise the left wrist to your face like reading a watch: open the watch.
        // The pose must hold briefly, presses START once, and re-arms only after
        // the arm comes down again (vr_input.cpp gevrVrWatchGesture).
        {
            static GevrWatchGestureState gesture = {0, 0, 1};
            // Issue #31 (user): not while the gun hand holds the watch for the
            // watch laser or the detonator - aiming them raises the wrist too.
            // It re-arms only once the arm comes down, as after a press.
            const bool reading = gevrVrWatchGesture() != 0;
            /* Talk: a hand held at the mouth (vr_input.cpp gevrVrTalkGesture, net_voice.c), never
             * while the watch is read; the watch's raise waits while it talks */
            {
                extern int gevrVrTalkGesture(int which);
                extern int VrTalkGesture;
                s_talkVr = gevrVrTalkGesture(reading ? 3 : VrTalkGesture) != 0;
            }
            const bool blocked = menu || !g_gevrStereo || mrFlatCtrl || gevrStereoWatchGrip() || gevrStereoTwoHandGrip() || s_talkVr;
            if (!VrWatchGesturePause) g_gevrWatchGesturePending = 0;
            if (gevrWatchGestureTick(&gesture, now, VrWatchGesturePause, reading, blocked)) {
                LOGI("input: watch gesture -> pause\n");
                g_gevrWatchGesturePending = 1; /* bondview2.c: skip the raise on screen */
            }
            if (gesture.pressUntil && (s32)(gesture.pressUntil - now) > 0) npad->button |= START_BUTTON;
        }
        /* The stick clicks held a second (inputStickHolds): the right one alone the view, with one
         * grip Bean's models, with both the in-game panel; the left one with both grips a restart. */
        inputStickHolds(lclick, rclick, get_button_state(0, "grip"), get_button_state(1, "grip"), paused, now);
        // While the virtual screen is up (menus, cutscenes, the watch, screen play), both
        // grips take hold of it: it follows your hands (vr_screen_grab), and the right
        // stick moves it away/nearer at the same physical size and makes it bigger/smaller
        // with left/right. Saved on release.
        bool adjusting = false;
        {
            static bool changed = false;
            static u32 last = 0;
            float dt = last ? (float)(now - last) / 1000.0f : 0.0f;
            if (dt > 0.1f) dt = 0.1f;
            last = now;
            adjusting = (gevrVrScreenMode || nativePause) && get_button_state(0, "grip") && get_button_state(1, "grip");
            vr_screen_grab(adjusting);
            if (adjusting) {
                changed = true;
                const float dy = fabsf(right.y) > 0.2f ? right.y : 0.0f;
                const float dx = fabsf(right.x) > 0.2f ? right.x : 0.0f;
                if (dy != 0.0f || dx != 0.0f) {
                    const float halftan = tanf(VrScreenFov * 0.5f * 3.14159265f / 180.0f);
                    const float width = 2.0f * VrScreenDistance * halftan;
                    float dist = VrScreenDistance + dy * 1.5f * dt;
                    if (dist < VR_SCREEN_DISTANCE_MIN) dist = VR_SCREEN_DISTANCE_MIN;
                    if (dist > VR_SCREEN_DISTANCE_MAX) dist = VR_SCREEN_DISTANCE_MAX;
                    float fov = 2.0f * atanf(width / (2.0f * dist)) * 180.0f / 3.14159265f;
                    fov += dx * 25.0f * dt;
                    if (fov < VR_SCREEN_FOV_MIN) fov = VR_SCREEN_FOV_MIN;
                    if (fov > VR_SCREEN_FOV_MAX) fov = VR_SCREEN_FOV_MAX;
                    vr_screen_resize(dist, fov);
                }
                npad->button &= ~(L_TRIG | R_TRIG);
            } else if (changed) {
                vrSettingsSave();
                changed = false;
            }
            /* Mixed Reality Diorama grab & resize during stereo play:
             * hold both grips (without stick clicks) to reposition/spin/scale in your room,
             * R-stick Y = table size, L-stick Y = dollhouse ceiling cut height. */
            {
                extern void vr_mr_set_multiplayer(int isMp);
                extern void vr_mr_set_read_only(int readOnly);
                extern int vr_mr_diorama_active(void);
                extern void vr_mr_grab(int active, float stickX, float stickY, float dt);
                extern void vr_mr_grab_roof_height(float stickY, float dt);
                extern void vr_mr_diorama_set_spectator_overview(int active);
                extern void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt);
                extern int VrMrSpectatorCleanHud;
                static bool mrChanged = false;
                static bool specViewKeyWas = false;
                static bool specToggleCleanWas = false;
                /* a spectator, or out of the round (docs/spectator.md): the Diorama's controls */
                extern int gevrLocalWatches(void);
                const bool permSpec = netIsActive() && gevrLocalWatches();
                extern int gevrLocalViewCount(void);
                extern int gevrNetConfigPve(void);
                /* the cycle's rule, above: solo or online co-op or Horde, one view; a spectator anywhere */
                const bool mrAllowed = permSpec
                    || (gevrLocalViewCount() <= 1 && (!netIsActive() || gevrNetConfigPve()));
                vr_mr_set_multiplayer(mrAllowed ? 0 : 1);
                vr_mr_set_read_only(netIsActive() ? 1 : 0);
                vr_mr_diorama_set_spectator_overview(permSpec ? 1 : 0);   /* the overview framing; X goes into a player's eyes */
                const bool mrMovable = g_gevrStereo && !menu && !nativePause && !fitting && !lclick && !rclick
                    && vr_mr_diorama_active();
                /* a spectator's hand holding the board beside the table (vr_mr.cpp
                 * vr_mr_spectator_board_hold): the other grip does not take the table too */
                extern int vr_mr_spectator_board_held(void);
                /* nor while a hand holds a plucked figure: a figure in each hand is two plucks */
                extern int vr_mr_hand_holding(int hand);
                const bool mrAdjusting = mrMovable && get_button_state(0, "grip") && get_button_state(1, "grip")
                    && vr_mr_spectator_board_held() < 0 && !vr_mr_hand_holding(0) && !vr_mr_hand_holding(1);
                vr_mr_grab(mrAdjusting ? 1 : 0, right.x, right.y, dt);
                if (mrAdjusting) {
                    vr_mr_grab_roof_height(left.y, dt);
                    static bool roofBtnWas = false;
                    const bool roofBtn = vr_mr_diorama_active() && (get_button_state(0, "a") || get_button_state(1, "a"));
                    if (roofBtn && !roofBtnWas) {
                        extern int vr_mr_cycle_roof_cut(void);
                        const int rc = vr_mr_cycle_roof_cut();
                        gevrNotifyModeChange(rc == 1 ? "Diorama roofs: Dollhouse" : rc == 2 ? "Diorama roofs: View" : "Diorama roofs: Off");
                    }
                    roofBtnWas = roofBtn;
                    static bool resetBtnWas = false;
                    const bool resetBtn = get_button_state(0, "b") || get_button_state(1, "b");
                    if (resetBtn && !resetBtnWas) {
                        extern void vr_mr_reset_scene(void);
                        vr_mr_reset_scene();
                        gevrNotifyModeChange(vr_mr_diorama_active() ? "Diorama reset" : "Scene reset");
                    }
                    resetBtnWas = resetBtn;
                    if (permSpec) gevrSpecVrMoved(1, 1);   /* the table moved by hand: the arena keeps it */
                    adjusting = true;
                    mrChanged = true;
                    npad->button &= ~(L_TRIG | R_TRIG | A_BUTTON | B_BUTTON);
                } else if (mrChanged) {
                    vrSettingsSave();
                    mrChanged = false;
                }
                /*
                 * Watching (docs/spectator.md, gevr_spectator.c): A and B step through
                 * the players, X goes into the one followed's eyes or back over the table,
                 * Y the clean HUD. At the table the right stick turns and sizes it and the
                 * left pans the arena (off a player followed: the arena again); a hand
                 * points at a figure and the trigger follows it, or the grip takes it and
                 * brought to the face goes into that player's eyes.
                 */
                if (permSpec && !menu && !nativePause && !fitting && !adjusting) {
                    static bool specAWas = false, specBWas = false;
                    const bool aDown = get_button_state(1, "a") && !leftGrip && !rightGrip;
                    const bool bDown = get_button_state(1, "b") && !leftGrip && !rightGrip;
                    const bool xDown = get_button_state(0, "x") && !leftGrip && !rightGrip;
                    const bool yDown = get_button_state(0, "y") && !leftGrip && !rightGrip && !s_menuHeld;
                    const bool atTable = vr_mr_diorama_active() && gevrSpecView() == GEVR_SPEC_DIORAMA;
                    (void)vr_mr_diorama_set_spectator_overview;
                    if (atTable) {
                        /* from the deadzone the table moves at (vr_mr_diorama_spectator_input,
                         * 0.16): a light push was undone by the arena's own framing */
                        const bool pan = fabsf(left.x) > 0.16f || fabsf(left.y) > 0.16f;
                        if (pan && !gevrSpecArena()) gevrSpecFocus(-1);
                        gevrSpecVrMoved(pan, fabsf(right.y) > 0.16f);   /* the arena stays where the sticks put it */
                        vr_mr_diorama_spectator_input(left.x, left.y, right.x, right.y, dt);
                    }
                    gevrSpecVrHands(get_button_state(0, "trigger"), get_button_state(1, "trigger"),
                                    get_button_state(0, "grip"), get_button_state(1, "grip"));
                    if (aDown && !specAWas) gevrSpecStep(1);
                    if (bDown && !specBWas) gevrSpecStep(-1);
                    if (xDown && !specViewKeyWas) {
                        if (gevrSpecView() == GEVR_SPEC_DIORAMA) {
                            gevrSpecJumpIn(-1);
                            const char *name = netGetSlotName(netSpectatorFollowing());
                            char note[48];
                            snprintf(note, sizeof(note), "Watching %s", name ? name : "player");
                            gevrNotifyModeChange(note);
                        } else {
                            gevrSpecBack();
                            gevrNotifyModeChange("Diorama");
                        }
                    }
                    if (yDown && !specToggleCleanWas) {
                        gevrSpecToggleCleanHud();
                        vrSettingsSave();
                        gevrNotifyModeChange(VrMrSpectatorCleanHud ? "Clean HUD: On" : "Clean HUD: Off");
                    }
                    {
                        /* a short right stick click at the table: the next floor up
                         * (gevrSpecFloorNext). On release, as the crouch's: held a second
                         * it is the view switch, with the left one the recentre. */
                        static bool rWas = false, rSpoilt = false;
                        static u32 rAt = 0;
                        if (rclick && !rWas) { rAt = now; rSpoilt = false; }
                        if (rclick && (lclick || leftGrip || rightGrip)) rSpoilt = true;
                        if (!rclick && rWas && !rSpoilt && now - rAt < 700 && atTable) gevrSpecFloorNext();
                        rWas = rclick;
                    }
                    specAWas = aDown;
                    specBWas = bDown;
                    specViewKeyWas = xDown;
                    specToggleCleanWas = yDown;
                } else {
                    gevrSpecVrHands(0, 0, 0, 0);
                    specViewKeyWas = false;
                    specToggleCleanWas = false;
                }
            }
        }
        // Body slots: with a looked-at slot's wheel up, the hand's own stick
        // points round it. Browsing captures both sticks until leaving/centring.
        // "left" is the move stick: the off hand's
        // unless Swap sticks.
        if (stereoplay && !fitting && !adjusting) {
            float slotSticks[2][2] = {{left.x, left.y}, {right.x, right.y}};
            if (gevrBodySlotSticks(VrSwapJoysticks, slotSticks))
                npad->button &= ~(L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS);
            left.x = slotSticks[0][0]; left.y = slotSticks[0][1];
            right.x = slotSticks[1][0]; right.y = slotSticks[1][1];
        }
        // In menus either stick navigates (whichever is pushed further).
        // On a page with GoldenEye's crosshair the left one moves that instead.
        XrVector2f look = right;
        if (menu && left.x * left.x + left.y * left.y >= right.x * right.x + right.y * right.y) {
            look = left;
            if (inputStickMenuPush(gevrPlayerIdx, left.x, left.y, cfg, cfg->axisMap[0][0])) look.x = look.y = 0.0f;
        }
        /* The game's own screens (Select Character, Select Stage: mpmenu.c, on the
         * head-locked HUD in stereo) take either stick, both ways, as the menus do:
         * the stage grid's rows go up and down. */
        extern s32 gevrMenuPanelIsOpen(s32 slot);
        if (netIsActive() && me && me->mpmenuon && !gevrMenuPanelIsOpen(localSlot)) {
            /* Keep page navigation on the left stick and volume on the right.
             * A diagonal adjustment must not also change pages. The left
             * stick's up and down move the LOBBY page's cursor (mpmenu.c), so
             * a mostly vertical push flips no page either. */
            look.x = fabsf(left.y) > fabsf(left.x) ? 0.0f : left.x;
            look.y = right.y;
        }
        npad->stick_x = inputAxisScale((s32)(look.x * 32767.0f),
                cfg->deadzone[cfg->axisMap[0][0]], cfg->sens[cfg->axisMap[0][0]]) / 256;
        npad->stick_y = inputAxisScale((s32)(look.y * 32767.0f),
                cfg->deadzone[cfg->axisMap[0][1]], cfg->sens[cfg->axisMap[0][1]]) / 256;
        // Stereo: the head looks and the right stick turns the body (bondview2.c), so
        // the game's own stick turn and look stay idle. Dead zone as PD's joy_for_vr.
        // In MR Diorama, twin-stick controls handle 360-deg aiming directly without
        // locking Bond in place.
        extern int vr_mr_diorama_active(void);
        const bool mrDioramaCtrl = g_gevrStereo && vr_mr_diorama_active() && !menu && !adjusting;
        const bool mrAiming = mrFlatCtrl && !mrDioramaCtrl && !menu && !adjusting && ((npad->button & R_TRIG) != 0);
        if (mrDioramaCtrl) {
            /* Never enter legacy stationary N64 R-aim lock in twin-stick Diorama mode */
            npad->button &= ~R_TRIG;
        }
        gevrTurnAxis = 0.0f;
        gevrMrAimStickX = 0.0f;
        gevrMrAimStickY = 0.0f;
        gevrMrDioramaPitchHold = 0;
        if (adjusting || (g_gevrStereo && !menu && !mrAiming)) {
            npad->stick_x = 0;
            npad->stick_y = 0;
        }
        // The weapon wheels point with the stick on the other hand from their
        // button - A's (issue #10) the off hand's, X's (#56) the gun hand's - and
        // that stick neither moves nor turns while one is up. "left" is the move
        // stick and "right" the turn stick, on whichever hands Swap sticks puts them.
        const bool panelOnMoveStick = gevrWeaponPanelOpen && ((gevrWeaponPanelLeft != 0) == (VrSwapJoysticks != 0));
        const bool panelOnTurnStick = gevrWeaponPanelOpen && !panelOnMoveStick;
        gevrMoveStickX = gevrMoveStickY = 0.0f;
        if (!menu && !adjusting && !panelOnMoveStick) {
            gevrMoveStickX = left.x;
            gevrMoveStickY = left.y;
        }
        gevrWeaponPanelStickX = panelOnMoveStick ? left.x : panelOnTurnStick ? right.x : 0.0f;
        gevrWeaponPanelStickY = panelOnMoveStick ? left.y : panelOnTurnStick ? right.y : 0.0f;
        if (mrDioramaCtrl && !panelOnTurnStick) {
            gevrMrAimStickX = right.x;
            gevrMrAimStickY = right.y;
            extern int vr_mr_hand_holding(int hand);
            gevrMrDioramaPitchHold = (rightGrip && !leftGrip && !fitting && !vr_mr_hand_holding(1)) ? 1 : 0;   /* its grip holds a figure */
        } else if (g_gevrStereo && !menu && !adjusting && !panelOnTurnStick && !mrAiming) {
            const float dz = 0.15f;
            float x = right.x;
            if (fabsf(x) < dz) x = 0.0f;
            else x = (x - (x > 0.0f ? dz : -dz)) / (1.0f - dz);
            gevrTurnAxis = x;
        }
        if (!menu && !panelOnMoveStick) {
            // Solitaire: C directions move; while aiming down/up crouches/stands,
            // or with the sniper zooms - and then side to side does not strafe
            // the scope off its target (issue #58, user).
            const bool zoomStick = gevrScopeZoomStick() != 0;
            // Teleport (Comfort > Movement, gevr_teleport.c): the stick aims the
            // jump and walks nobody; the sniper's zoom keeps its up and down.
            const bool teleport = g_gevrStereo && !mrFlatCtrl && !zoomStick && gevrTeleportTakesStick() != 0;
            if (!teleport && !mrDioramaCtrl) {
                if (!zoomStick && left.x < -0.25f) npad->button |= L_CBUTTONS;
                if (!zoomStick && left.x >  0.25f) npad->button |= R_CBUTTONS;
                if (left.y < -0.25f) npad->button |= D_CBUTTONS;
                if (left.y >  0.25f) npad->button |= U_CBUTTONS;
            }
        }
        /* Mixed Reality pluck (chr.c gevrMrRoomTick): the off hand's grip plucks; while Bond is
         * held or thrown his sticks rest, so he doesn't walk off a ledge in the level. */
        {
            extern int vr_mr_room_bond_active(void);
            extern int g_gevrMrRawGrips[2];
            /* Either hand's grip plucks; the main hand's trigger still aims. Off-hand Grip + Y
             * quick-resets plucked characters & Diorama spin without moving the tabletop. Online
             * too: there a pluck holds a copy and the game keeps the figure (chr.c gevrMrRoomTick). */
            g_gevrMrRawGrips[0] = (!menu && !fitting && !adjusting && leftGrip) ? 1 : 0;
            g_gevrMrRawGrips[1] = (!menu && !fitting && !adjusting && rightGrip) ? 1 : 0;   /* both hands pluck (owner, 2026-12-21) */
            {
                /* playing (a stick pushed or a trigger held): the hands don't point or pluck
                 * then (owner, 2026-12-21: "plucking should be disabled while you're like moving
                 * the joysticks around and like playing the game, like shooting") */
                extern void vr_mr_pluck_note_play(int busy);
                extern int gevrLocalWatches(void);
                const float stick = 0.3f;
                /* a spectator isn't playing: their sticks move the table and their trigger
                 * follows the player pointed at (gevr_spectator.c gevrSpecVrHands) */
                const bool busy = !(netIsActive() && gevrLocalWatches()) && (left.x * left.x + left.y * left.y > stick * stick
                    || right.x * right.x + right.y * right.y > stick * stick
                    || get_button_state(0, "trigger") || get_button_state(1, "trigger"));
                vr_mr_pluck_note_play(busy ? 1 : 0);
            }
            {
                static bool offResetWas = false;
                const bool offReset = mrFlatCtrl && !menu && !fitting && !adjusting
                    && leftGrip && (get_button_state(0, "b") || get_button_state(0, "y"));
                if (offReset && !offResetWas) {
                    extern void vr_mr_reset_scene(void);
                    extern int vr_mr_diorama_active(void);
                    vr_mr_reset_scene();
                    gevrNotifyModeChange(vr_mr_diorama_active() ? "Diorama reset" : "Scene reset");
                }
                offResetWas = offReset;
            }
            if (mrFlatCtrl && !menu && vr_mr_room_bond_active()) {
                npad->button &= ~(L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS);
                gevrTurnAxis = 0.0f;
                gevrMoveStickX = gevrMoveStickY = 0.0f;
                gevrMrAimStickX = gevrMrAimStickY = 0.0f;
            }
        }
    }

#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
    /* Menu owns A/B, triggers and sticks. Deathmatch and Horde use this panel;
     * co-op keeps GoldenEye's in-game watch pause menu (the ImGui panel stays on
     * grips + right-stick hold and the watch's GEVR MENU option). */
    {
        static int startHeld;
        static GevrPauseInputState pauseInput;
        const int coopWatch = netCoopActive() && !netHordeActive() && !inputFirstSpectates();
        const int panelOrMpMenu = gevrMenuPanelIsOpen(localSlot) || (g_playerPointers[localSlot] && g_playerPointers[localSlot]->mpmenuon);
        if(netIsActive() && !inMenus && !gevrInMatchLobby() && idx==localSlot && (!coopWatch || startHeld || panelOrMpMenu)) {
            const int start=(npad->button & START_BUTTON)!=0;
            if(start && !startHeld && g_playerPointers[localSlot]) {
                /* a game screen up (mpmenu.c): Menu leaves it unchanged and closes the menu; in a
                 * deathmatch's warmup it opens the Multiplayer Options folder, as a pad's START does */
                if(gevrMenuPanelCancel(localSlot))g_playerPointers[localSlot]->mpmenuon=0;
                else if(!g_playerPointers[localSlot]->mpmenuon && gevrMpOptionsStartPressed(localSlot)) {}
                else g_playerPointers[localSlot]->mpmenuon=!g_playerPointers[localSlot]->mpmenuon;
                g_gevrWatchGesturePending=0;
            }
            startHeld=start;
            /* Own the whole synthesized pulse, including after closing. A
             * later poll must not send its remaining START to the old menu. */
            npad->button&=~START_BUTTON;
        } else startHeld=0;
        const int open=gevrNativePauseOpen();
        const int fire=get_button_state(0,"trigger") || get_button_state(1,"trigger");
        const int blockFire=gevrPauseBlocksFire(&pauseInput,open,fire);
        if(open) {
            npad->button&=START_BUTTON;
            npad->stick_x=npad->stick_y=npad->rstick_x=npad->rstick_y=0;
            gevrTurnAxis=0;gevrVrTriggerDown[0]=gevrVrTriggerDown[1]=0;
        } else if(blockFire) {npad->button&=~(Z_TRIG|R_TRIG);gevrVrTriggerDown[0]=gevrVrTriggerDown[1]=0;}
    }
#endif
    /* PRESS START after a multiplayer stage's load (gevr_pressstart.c, GE32's): nothing
     * moves or fires until a new press (START, A or the trigger; a headset's trigger),
     * so a stick still held from the menus does not run the player off; that press is
     * the prompt's alone (START opens no pause) */
    {
        extern s32 gevrPressStartWaiting(s32 slot);
        extern s32 gevrPressStartInput(s32 slot, s32 pressed, s32 anyHeld);
        const s32 waiting = gevrPressStartWaiting(gevrPlayerIdx);
        const s32 trigger = gevrVrTriggerDown[0] || gevrVrTriggerDown[1];
        const s32 pressed = (npad->button & (START_BUTTON | A_BUTTON | Z_TRIG)) != 0 || trigger;
        if (gevrPressStartInput(gevrPlayerIdx, pressed, npad->button != 0 || trigger)) {
            npad->button = 0;
            gevrVrTriggerDown[0] = gevrVrTriggerDown[1] = 0;
            if (waiting) {
                npad->stick_x = npad->stick_y = npad->rstick_x = npad->rstick_y = 0;
                gevrTurnAxis = 0;
                gevrMoveStickX = gevrMoveStickY = 0.0f;
            }
        }
    }
    /* a spectator or a downed player (inputSlotLock).
     * This pad's player: by the current one, whoever played last, a downed player 1 shot on
     * and a downed player 2 held player 1 still (#443) */
    if (netIsActive() && !inMenus) {
        const bool watches = inputSlotWatches(gevrPlayerIdx);
        const bool down = inputSlotDown(gevrPlayerIdx);
        struct player *downedPl = g_playerPointers[gevrPlayerIdx];
        if ((watches || down) && downedPl && !downedPl->mpmenuon && downedPl->watch_animation_state == 0) {
            npad->stick_x = npad->stick_y = npad->rstick_x = npad->rstick_y = 0;
            npad->button &= ~(Z_TRIG | A_BUTTON | B_BUTTON | L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS);
            /* a spectator sees what the player watched sees (docs/spectator.md): no aim
             * of its own, so no crosshair on a right click (owner, 2026-12-01); the
             * watching keys are gevr_spectator.c's. START still opens the pause. */
            if (watches) npad->button &= START_BUTTON;
            inputSlotLock(gevrPlayerIdx, gevrPlayerIdx == localSlot);
        }
    }
    if (npad->button != 0 || npad->stick_x != 0 || npad->stick_y != 0 || npad->rstick_x != 0 || npad->rstick_y != 0) {
        netTouchLocalActivity();
    }
    if (idx == localSlot) {
        const unsigned held = (((get_button_state(1, "b") ? 1u : 0u)
                              | (get_button_state(0, "y") ? 2u : 0u)) & ~s_vrDropHeldHide)
                            | s_vrDropTapReplay;
        /* a Grip+B/Y press waiting to be a drop (#409) is no reload yet; let go early, it is one now */
        s_vrDropTapReplay = 0;
        unsigned allowed = reloadGameplay
            && g_playerPointers[localSlot] && !g_playerPointers[localSlot]->bonddead
            && !inputSlotLocked(localSlot) ? 3u : 0u;
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
        if (gevrNativePauseOpen()) allowed = 0;
#endif
        /* Menu + physical B belongs to the microphone, in either handedness. */
        if (s_menuHeld) allowed &= ~(VrLeftHandedMode ? 2u : 1u);
        extern int vr_mr_active(void);
        const bool mrFlatCtrlReload = vr_mr_active() != 0;
        const unsigned context = 1u + (unsigned)bossGetStageNum() * 32u
            + (unsigned)localSlot * 4u + (VrLeftHandedMode ? 2u : 0u) + (VrPlayMode ? 1u : 0u)
            + ((VrManualReloading && !mrFlatCtrlReload && (VrGexGuns || gevrBeanIsEnabled())) ? 0x10000u : 0u);
        gevrReloadInputUpdate(&s_gevrReloadInput, held, allowed, context);
    }
    return 0;
}

static s32 s_mousePeekDX, s_mousePeekDY;

static inline void inputUpdateMouse(void)
{
    s32 mx, my;
    mouseButtons = (SDL_GetMouseState(&mx, &my) & ~s_mouseTaps.gap) | s_mouseTaps.seen;

    if (mouseWheel > 0) {
        mouseButtons |= WHEEL_UP_MASK;
    } else if (mouseWheel < 0) {
        mouseButtons |= WHEEL_DN_MASK;
    }

    s_wheelNotches = mouseWheel;
    mouseWheel = 0;

    s32 mdx = 0;
    s32 mdy = 0;
#ifdef GEVR_FLAT
    SDL_PumpEvents();
#endif
    SDL_GetRelativeMouseState(&mdx, &mdy);
    // what a redraw between game frames already read (inputMousePeekLookDeg)
    mdx += s_mousePeekDX;
    mdy += s_mousePeekDY;
    s_mousePeekDX = s_mousePeekDY = 0;
    if (mouseLocked) {
        mouseDX = mdx;
        mouseDY = mdy;
    } else {
        mouseDX = mx - mouseX;
        mouseDY = my - mouseY;
    }

    mouseX = mx;
    mouseY = my;
#ifdef GEVR_FLAT
    if (MOUSE_IS_FINGER()) {
        mouseButtons &= ~(SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK);
        mouseDX = mouseDY = 0;
    }
#endif
}

#ifdef GEVR_FLAT
/*
 * A finger on a menu that takes a pointer (flat_touch.cpp): where it is on
 * the game's picture, as inputMenuPointer's mouse (u, v 0..1, v down), and a
 * move when it lands, so a tap takes the cursor at once (GE32's touch
 * controls: the crosshair goes where the finger is). 0 when no finger points.
 * The mouse's own setting doesn't matter: a phone has none. Android's phones
 * ask for this and a pad's crosshair alone (inputTouchMenuPointer, from
 * flat_headset.c), the other flat builds through inputMenuPointer.
 */
static s32 inputFingerMenuPointer(f32 *u, f32 *v)
{
    extern void flatPictureRect(f32 *x, f32 *y, f32 *w, f32 *h);
    extern int flatTouchMenuPointer(float *fx, float *fy);
    static s32 had = 0;
    static f32 lastU, lastV;
    f32 fx, fy, px, py, pw, ph;

    if (gevrNativePauseOpen() || !flatTouchMenuPointer(&fx, &fy)) {
        had = 0;
        return 0;
    }
    flatPictureRect(&px, &py, &pw, &ph);
    if (pw > 0.0f && ph > 0.0f) {
        fx = (fx - px) / pw;
        fy = (fy - py) / ph;
    }
    *u = fx < 0.0f ? 0.0f : fx > 1.0f ? 1.0f : fx;
    *v = fy < 0.0f ? 0.0f : fy > 1.0f ? 1.0f : fy;
    if (!had || *u != lastU || *v != lastV) {
        had = 1;
        lastU = *u;
        lastV = *v;
        gevrMenuActivity();   /* a finger pointing: the attract timeout starts again (front.c) */
        return 2;
    }
    return 1;
}

s32 inputTouchMenuPointer(f32 *u, f32 *v)
{
    return inputFingerMenuPointer(u, v);
}
#endif

#ifdef GEVR_PC_FLAT
/*
 * The system's pointer while the mouse is free (held, relative mode hides it):
 * always shown over the in-game panel (gepc-ref D544), hidden over the front
 * end, whose folders draw their own cursor, the crosshair, where the mouse is
 * (D345); in play, shown while it moves and hidden a few seconds after.
 */
static void inputUpdateCursor(s32 frontEnd, s32 panel)
{
    s32 show = mouseShowCursor;

    if (mouseLocked) {
        return;
    }
    if (panel) {
        show = 1;
    } else if (frontEnd) {
        show = 0;
    } else if (mouseLockMode == MLOCK_AUTO) {
        if (abs(mouseDX) > CURSOR_HIDE_THRESHOLD || abs(mouseDY) > CURSOR_HIDE_THRESHOLD) {
            show = 1;
            mouseCursorTime = sysGetMicroseconds() + CURSOR_HIDE_TIME;
        } else if (sysGetMicroseconds() > mouseCursorTime) {
            show = 0;
        }
    }
    if (show != mouseShowCursor) {
        inputMouseShowCursor(show);
    }
}

/*
 * The free mouse over the game's picture (flat_render.cpp flatPictureRect),
 * for the front end's folder cursor: front.c frontUpdateControlStickPosition
 * asks flat_headset.c's gevrVrScreenPointer, the headset's laser, which asks
 * here. gepc-ref D345's 1:1 pointer: the cursor goes where the mouse is when
 * it moves and stays with the keys or a stick while it lies still. u and v
 * run 0..1 across the picture, v down. 0 = no mouse over the window (or held
 * for looking, or the panel has it), 1 = over it, 2 = and it moved.
 */
s32 inputMenuPointer(f32 *u, f32 *v)
{
    extern void flatPictureRect(f32 *x, f32 *y, f32 *w, f32 *h);
    static s32 had = 0;
    static f32 lastU, lastV;
    f32 fx, fy, px, py, pw, ph;

#ifdef GEVR_FLAT
    {
        const s32 touch = inputFingerMenuPointer(u, v);

        if (touch) {
            had = 0;   /* the mouse, when it moves next, is a new arrival */
            return touch;
        }
    }
#endif
    if (!mouseEnabled || mouseLocked || gevrNativePauseOpen()) {
        had = 0;
        return 0;
    }
    if (pcTestInputActive()) {
        if (!pcTestInputMouse(&fx, &fy)) {
            had = 0;
            return 0;
        }
    } else {
        SDL_Window *w = SDL_GetMouseFocus();
        s32 mx = 0, my = 0, ww = 0, wh = 0;
#ifdef GEVR_FLAT
        if (MOUSE_IS_FINGER()) {   /* a finger is the touch controls' */
            had = 0;
            return 0;
        }
#endif
        if (w) {
            SDL_GetMouseState(&mx, &my);
            SDL_GetWindowSize(w, &ww, &wh);
        }
        if (ww <= 0 || wh <= 0) {
            had = 0;
            return 0;
        }
        fx = ((f32)mx + 0.5f) / (f32)ww;
        fy = ((f32)my + 0.5f) / (f32)wh;
    }
    /* on the bars beside or above the picture: its edge */
    flatPictureRect(&px, &py, &pw, &ph);
    if (pw > 0.0f && ph > 0.0f) {
        fx = (fx - px) / pw;
        fy = (fy - py) / ph;
    }
    fx = fx < 0.0f ? 0.0f : fx > 1.0f ? 1.0f : fx;
    fy = fy < 0.0f ? 0.0f : fy > 1.0f ? 1.0f : fy;
    *u = fx;
    *v = fy;
    if (!had) {   /* just came over the window: where it is, not a move (no yank) */
        had = 1;
        lastU = fx;
        lastV = fy;
        return 1;
    }
    if (fx != lastU || fy != lastV) {
        lastU = fx;
        lastV = fy;
        gevrMenuActivity();   /* the mouse moved: the attract timeout starts again (front.c) */
        return 2;
    }
    return 1;
}
#endif



static void inputTriggerTick(void);   /* below, with the trigger feedback */

#if defined(GEVR_PC) && defined(_WIN32) && !defined(GEVR_HEADLESS)
/* An Xbox pad's trigger pulls between two of SDL's own looks at it (port/pc/pc_xinput_taps.c) */
static void inputXInputTaps(void)
{
    extern void pcXInputPulls(SDL_Joystick *const *js, const s32 (*fire)[2], s32 n, u32 *pulls);
    SDL_Joystick *js[INPUT_MAX_CONTROLLERS];
    s32 fire[INPUT_MAX_CONTROLLERS][2];
    u32 pulls[INPUT_MAX_CONTROLLERS];
    s32 slot[INPUT_MAX_CONTROLLERS];
    s32 n = 0;

    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        SDL_Joystick *pad = pads[i] ? SDL_GameControllerGetJoystick(pads[i]) : NULL;
        s32 known = pad == NULL;
        for (s32 k = 0; k < n; k++) known |= js[k] == pad;   /* one pad may hold several slots */
        if (known) continue;
        js[n] = pad;
        slot[n] = i;
        for (s32 t = 0; t < 2; t++) fire[n][t] = inputTrigFireAxis(i, t);
        n++;
    }
    pcXInputPulls(js, fire, n, pulls);
    for (s32 k = 0; k < n; k++) {
        for (s32 t = 0; t < 2; t++) {
            if (!(pulls[k] & (1u << t))) continue;
            inputPadTap(SDL_JoystickInstanceID(js[k]), TAP_TRIGGER(t), 0);
            if (!lastKey && inputIsBindingCapture()) lastKey = VK_JOY1_LTRIG + t + slot[k] * INPUT_MAX_CONTROLLER_BUTTONS;   /* the bind asked for */
        }
    }
}
#endif

void inputUpdate(void)
{
    SDL_GameControllerUpdate();
    inputTriggerTick();
#if defined(GEVR_PC) && defined(_WIN32) && !defined(GEVR_HEADLESS)
    inputXInputTaps();
#endif
    inputTapsUpdate();

    if (mouseEnabled) {
#ifdef GEVR_PC_FLAT
        inputUpdateMouse();
        /*
         * gepc-ref's click-to-lock (D345, D544): a click in the window asks for
         * the mouse and Escape gives it back; it is held for looking only in
         * play, with the window focused. The front end's folders take it free
         * as their pointer (inputMenuPointer), and the in-game panel (F10, or
         * the online pause) as ImGui's, with the system's pointer shown: held
         * there, the mouse moved nothing and the panel had no pointer (rivas_10,
         * Windows flat, 2026-11-12). Coming back to play takes it again.
         */
        const s32 scripted = pcTestInputActive();
        const s32 frontEnd = bossGetStageNum() == LEVELID_TITLE;
        /* the pause window, or one of the game's screens it opened (Select Character,
         * the photos, Handicap, Teams): the mouse is the pointer on either */
        extern s32 gevrMenuPanelIsOpen(s32 slot);
        const s32 panel = gevrNativePauseOpen() || (netIsActive() && (gevrMenuPanelIsOpen(netGetLocalSlot())
                                                                      || gevrPauseFaceUp(netGetLocalSlot())));
        const s32 focused = scripted || SDL_GetKeyboardFocus() != NULL;
        if (scripted) {
            /* A test script drives the mouse (port/pc/pc_testinput.c). The real
             * pointer is never grabbed: whoever is at the desktop keeps it. */
            s32 lock = -1;
            u32 b = 0;
            pcTestInputFrame(&mouseDX, &mouseDY, &b, &lock);
            mouseButtons = b | (mouseButtons & (WHEEL_UP_MASK | WHEEL_DN_MASK));   /* its wheel is an event (pc_testinput.c) */
            if (lock >= 0) mouseCaptureArmed = lock;
            if (pcTestInputKey(SDL_SCANCODE_ESCAPE)) mouseCaptureArmed = 0;
        } else if (focused && !panel) {
            static s32 prevInPlay = 0;
            const s32 inPlay = !frontEnd;
            if (mouseLockMode == MLOCK_ON && inPlay && !prevInPlay) {
                mouseCaptureArmed = 1;
            }
            prevInPlay = inPlay;
            const Uint8 *keys = SDL_GetKeyboardState(NULL);
            if (keys && keys[SDL_SCANCODE_ESCAPE]) {
                if (mouseCaptureArmed) sysLogPrintf(LOG_NOTE, "input: mouse given back (Escape)");
                mouseCaptureArmed = 0;
            } else if ((mouseButtons & SDL_BUTTON_LMASK) && !mouseCaptureArmed && mouseLockMode != MLOCK_OFF) {
                mouseCaptureArmed = 1;
                sysLogPrintf(LOG_NOTE, "input: mouse taken for looking in play (Escape gives it back)");
            }
        }
        extern int gevrSpecWantsPointer(void);   /* gevr_spectator.c: a spectator points at players */
        const s32 hold = mouseLockMode != MLOCK_OFF && mouseCaptureArmed && focused && !frontEnd && !panel
            && !gevrSpecWantsPointer();
        if (hold != mouseLocked) {
            if (scripted) {
                mouseLocked = hold;
            } else {
                inputLockMouse(hold);
            }
            mouseDX = mouseDY = 0;
            s_mousePeekDX = s_mousePeekDY = 0;
            if (hold) {
                mouseButtonsWait = 1;   /* the click that took it, or closed the panel */
            }
            sysLogPrintf(LOG_NOTE, "input: mouse %s", hold ? "held for looking"
                    : frontEnd ? "free: the menus' pointer" : panel ? "free: the panel's pointer" : "free");
        }
        /* the wheel changes weapon (A), which in the folders and the panels is "select": there it
         * scrolls their lists instead (owner, 2026-12-10: "the mouse wheel should let you scroll
         * the list too"; front.c frontPanelWheel) */
        s_menuWheel = 0;
        if (frontEnd || panel) {
            s_menuWheel = (mouseButtons & (WHEEL_UP_MASK | WHEEL_DN_MASK)) ? (s_wheelNotches != 0 ? s_wheelNotches
                          : (mouseButtons & WHEEL_UP_MASK) ? 1 : -1) : 0;
            mouseButtons &= ~(WHEEL_UP_MASK | WHEEL_DN_MASK);
        } else if (g_gevrFlatDiorama && inputFlatDioZoomKey()) {   /* Ctrl and the wheel zoom the table */
            if (mouseButtons & (WHEEL_UP_MASK | WHEEL_DN_MASK)) {
                s_flatDio.wheel += s_wheelNotches != 0 ? s_wheelNotches : (mouseButtons & WHEEL_UP_MASK) ? 1 : -1;
            }
            mouseButtons &= ~(WHEEL_UP_MASK | WHEEL_DN_MASK);
        }
        if (mouseButtonsWait) {
            const u32 clicks = SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK;
            if (mouseButtons & clicks) {
                mouseButtons &= ~clicks;
            } else {
                mouseButtonsWait = 0;
            }
        }
        {
            /* over the pages of a split screen a button is whose page it was pressed on, until it is
             * let go, wherever the mouse goes with it: on another player's it is nobody's */
            extern s32 frontPointerElsewhere(void);
            static u32 was = 0, theirs = 0;
            const u32 now = mouseLocked ? 0 : mouseButtons & (SDL_BUTTON_LMASK | SDL_BUTTON_MMASK | SDL_BUTTON_RMASK);
            const u32 pressed = now & ~was;
            if (pressed && frontPointerElsewhere()) theirs |= pressed;
            was = now;
            theirs &= now;
            mouseButtons &= ~theirs;
        }
        if (!scripted) {
            /* a match's own pages draw the crosshair where the mouse is, as the front end does */
            const s32 cross = !gevrNativePauseOpen() && frontCrosshairIsPointer();
            inputUpdateCursor(frontEnd || cross, panel && !cross);
        }
#endif
#ifdef GEVR_FLAT
        inputOnlineTickDropIn();
        inputCouchTickDropIn();
#endif
        // inputUpdateMouse(); Removed for VR
    }
#if defined(GEVR_PC) && !defined(GEVR_PC_FLAT)
    /* a headset build (PC VR, Vision Pro) has no flat window's mouse to give
     * a test script: its clock, keys, pads and text run here */
    if (pcTestInputActive()) {
        s32 dx = 0, dy = 0, lock = -1;
        u32 b = 0;
        pcTestInputFrame(&dx, &dy, &b, &lock);
    }
#endif
    inputTalkTick();
}

s32 inputControllerConnected(s32 idx)
{
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS) {
        return 0;
    }
    if (netIsActive()) {
        extern int gevrNetSlotIsLocalHuman(int slot);
        /* co-op (#94): the party's menus read this headset's controller as the first */
        if (bossGetStageNum() == 90 /* LEVELID_TITLE */ && !gevrInMatchLobby()) return idx == 0;
        return (gevrNetSlotIsLocalHuman(idx) || netIsRemotePlayerActive(idx)) ? 1 : 0;
    }
#ifdef GEVR_FLAT
    if (s_seated) {
        return idx < s_seated;   /* the join page's players (inputJoinFrame) */
    }
#endif
#ifndef GEVR_FLAT
    /* A headset plays one player offline: a pad paired to it is player 1's,
     * never a split screen's (Input.FakeGamepads still makes them, to test) */
    if (idx > 0 && !fakeControllers) {
        return 0;
    }
#endif
#ifdef GEVR_TVOS
    /* the Siri Remote is never a split screen's player; the pads come first (inputTvPadFirst) */
    if (idx > 0 && pads[idx] && !inputIsFullPad(pads[idx])) {
        return 0;
    }
#endif
    return pads[idx] || (connectedMask & (1 << idx));
}


s32 inputRumbleSupported(s32 idx) {
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS) {
        return 0;
    }

    // Player 1 VR haptics
    if (idx == 0) {
        return 1;
    }

    return padsCfg[idx].rumbleOn;
}

/* A pad's rumble, and the first refusal in the log: Apple TV's pads reported
 * no vibration at all (#260) and the log said nothing either way. */
static void inputPadRumble(s32 idx, f32 amp, f32 seconds)
{
#ifdef GEVR_WEB
    extern void gevrWebPadRumble(const char *name, float amp, unsigned int durationMs);
    /* by the pad's name: the page's list of pads is not the game's slots (app.js) */
    if (pads[idx]) {
        gevrWebPadRumble(SDL_JoystickName(SDL_GameControllerGetJoystick(pads[idx])), (float)amp, (unsigned int)(seconds * 1000.f));
    }
    return;
#endif
    static SDL_GameController *refused[INPUT_MAX_CONTROLLERS];
    static u32 told;   // the first few pulses in the log: sent, or never asked for
    const u16 level = (u16)(amp * 65535.f);
    const int rc = SDL_GameControllerRumble(pads[idx], level, level, (u32)(seconds * 1000.f));
    if (amp > 0.f && told < 3) {
        told++;
        sysLogPrintf(LOG_NOTE, "input: player %d's pad '%s' rumbles %.2f for %u ms (%s)", idx,
                     SDL_GameControllerName(pads[idx]), amp, (unsigned)(seconds * 1000.f), rc == 0 ? "sent" : "refused");
    }
    if (rc != 0 && refused[idx] != pads[idx]) {
        refused[idx] = pads[idx];
        sysLogPrintf(LOG_WARNING, "input: player %d's pad '%s' refused rumble: %s", idx,
                     SDL_GameControllerName(pads[idx]), SDL_GetError());
    }
}

/*
 * Trigger feedback (a player's suggestion, 2026-11-20; the settings' row,
 * VrTriggerFeedback): a shot buzzes the trigger that fired it. The right gun
 * fires on Z, the right trigger, and the left gun on R, the left trigger (the
 * pad binds above). An Xbox One or Series pad has a motor in each trigger
 * (SDL_GameControllerRumbleTriggers: Windows, and Apple's GameController).
 * Its strength is its own row, 0 to 100% (#269: it followed Pad vibration,
 * twice it, so the triggers couldn't stay strong with the rumble turned down).
 *
 * A DualSense's adaptive triggers (SDL's DualSense effects on the PC; Apple's
 * own GCDualSenseAdaptiveTrigger on iPhone, iPad and Apple TV, where SDL sends
 * none) also take a feel from what the hand holds (the owner, 2026-11-23): a
 * gun's trigger has a bump that gives, as a real trigger breaks, and the shot
 * goes only once the finger is past it (inputTrigFireAxis: before, it fired
 * at the old threshold, ahead of the bump); fists push back lightly, a knife
 * stiffens as it cuts, a throw winds up, the detonator clicks and the camera's
 * shutter clicks light, the other gadgets hold like a device's button. The
 * shot's or the strike's buzz is the weapon's own, past the bump, and the
 * trigger goes back to its feel once the buzz is over. Adaptive triggers off
 * (VrAdaptiveTriggers) leaves a DualSense's triggers free: the pad's rumble
 * only. A DualSense trigger keeps a mode until told otherwise, so menus, the
 * pause, a dead player and a closed pad set it free again.
 */
extern int VrTriggerFeedback;
extern int VrAdaptiveTriggers;

enum {
    TRIGMODE_OFF,
    TRIGMODE_WEAPON,     /* resistance from start to end, where it gives: a gun's break */
    TRIGMODE_FEEDBACK,   /* a steady push from start on */
    TRIGMODE_SLOPE,      /* a push from start to end, start strength to end strength */
};

enum {
    TRIGFEEL_NONE,       /* free: menus, an empty off hand, the aim trigger */
    TRIGFEEL_PISTOL,
    TRIGFEEL_MAGNUM,
    TRIGFEEL_AUTO,
    TRIGFEEL_SHOTGUN,
    TRIGFEEL_SNIPER,
    TRIGFEEL_LAUNCHER,
    TRIGFEEL_BEAM,       /* the lasers and the taser */
    TRIGFEEL_FIST,
    TRIGFEEL_KNIFE,
    TRIGFEEL_THROW,      /* grenades, mines, throwing knives, plastique, bugs */
    TRIGFEEL_DETONATOR,
    TRIGFEEL_CAMERA,
    TRIGFEEL_GADGET,     /* the door decoder, the bomb defuser, the data thief, key items */
    TRIGFEEL_COUNT
};

typedef struct {
    u8 mode;
    f32 start, end;      /* 0 at rest to 1 pulled full; a DualSense's zones are tenths */
    f32 force0, force1;  /* 0 to 1, times Trigger feedback */
    /* the shot's or the strike's buzz: amplitude (times Trigger feedback), SDL's
     * frequency in Hz, Apple's 0 to 1, how long */
    f32 buzzAmp;
    u8 buzzHz;
    f32 buzzFreq;
    u16 buzzMs;
} InputTrigFeel;

static const InputTrigFeel s_trigFeels[TRIGFEEL_COUNT] = {
    [TRIGFEEL_NONE]      = { TRIGMODE_OFF,      0.0f, 0.0f, 0.0f,  0.0f,  1.0f, 40, 0.60f,  90 },
    [TRIGFEEL_PISTOL]    = { TRIGMODE_WEAPON,   0.2f, 0.5f, 0.55f, 0.0f,  0.8f, 40, 0.60f,  90 },
    [TRIGFEEL_MAGNUM]    = { TRIGMODE_WEAPON,   0.3f, 0.6f, 0.9f,  0.0f,  1.0f, 30, 0.45f, 140 },
    [TRIGFEEL_AUTO]      = { TRIGMODE_WEAPON,   0.2f, 0.4f, 0.35f, 0.0f,  0.7f, 60, 0.80f, 120 },
    [TRIGFEEL_SHOTGUN]   = { TRIGMODE_WEAPON,   0.3f, 0.6f, 0.9f,  0.0f,  1.0f, 25, 0.35f, 160 },
    [TRIGFEEL_SNIPER]    = { TRIGMODE_WEAPON,   0.3f, 0.5f, 0.75f, 0.0f,  0.9f, 35, 0.50f, 120 },
    [TRIGFEEL_LAUNCHER]  = { TRIGMODE_WEAPON,   0.3f, 0.7f, 1.0f,  0.0f,  1.0f, 20, 0.30f, 220 },
    [TRIGFEEL_BEAM]      = { TRIGMODE_FEEDBACK, 0.2f, 1.0f, 0.3f,  0.3f,  0.5f, 90, 1.00f, 100 },
    [TRIGFEEL_FIST]      = { TRIGMODE_FEEDBACK, 0.0f, 1.0f, 0.2f,  0.2f,  0.9f, 15, 0.20f,  70 },
    [TRIGFEEL_KNIFE]     = { TRIGMODE_SLOPE,    0.0f, 0.9f, 0.1f,  0.6f,  0.7f, 50, 0.70f,  80 },
    [TRIGFEEL_THROW]     = { TRIGMODE_SLOPE,    0.1f, 0.8f, 0.05f, 0.5f,  0.6f, 30, 0.40f,  60 },
    [TRIGFEEL_DETONATOR] = { TRIGMODE_WEAPON,   0.2f, 0.3f, 1.0f,  0.0f,  0.5f, 150, 1.00f, 50 },
    [TRIGFEEL_CAMERA]    = { TRIGMODE_WEAPON,   0.2f, 0.3f, 0.4f,  0.0f,  0.0f, 0, 0.00f,    0 },
    [TRIGFEEL_GADGET]    = { TRIGMODE_FEEDBACK, 0.3f, 1.0f, 0.25f, 0.25f, 0.4f, 100, 0.90f, 60 },
};

static s32 inputTrigFeelFor(s32 item)
{
    switch (GEVR_ITEM_AS(item)) {
        case ITEM_UNARMED: case ITEM_FIST:
            return TRIGFEEL_FIST;
        case ITEM_KNIFE:
            return TRIGFEEL_KNIFE;
        case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK:
        case ITEM_FLAREPISTOL:
            return TRIGFEEL_PISTOL;
        case ITEM_RUGER: case ITEM_GOLDENGUN:
            return TRIGFEEL_MAGNUM;
        case ITEM_SKORPION: case ITEM_AK47: case ITEM_UZI: case ITEM_MP5K: case ITEM_MP5KSIL:
        case ITEM_SPECTRE: case ITEM_M16: case ITEM_FNP90:
            return TRIGFEEL_AUTO;
        case ITEM_SHOTGUN: case ITEM_AUTOSHOT:
            return TRIGFEEL_SHOTGUN;
        case ITEM_SNIPERRIFLE:
            return TRIGFEEL_SNIPER;
        case ITEM_GRENADELAUNCH: case ITEM_ROCKETLAUNCH: case ITEM_TANKSHELLS:
            return TRIGFEEL_LAUNCHER;
        case ITEM_LASER: case ITEM_WATCHLASER: case ITEM_TASER:
            return TRIGFEEL_BEAM;
        case ITEM_TRIGGER:
            return TRIGFEEL_DETONATOR;
        case ITEM_CAMERA:
            return TRIGFEEL_CAMERA;
        case ITEM_THROWKNIFE: case ITEM_GRENADE: case ITEM_TIMEDMINE: case ITEM_PROXIMITYMINE:
        case ITEM_REMOTEMINE: case ITEM_PLASTIQUE: case ITEM_BOMBCASE: case ITEM_BUG: case ITEM_MICROCAMERA:
            return TRIGFEEL_THROW;
        default:
            return item > ITEM_FIST && item < ITEM_IDS_MAX ? TRIGFEEL_GADGET : TRIGFEEL_NONE;
    }
}

/* where a feel's shot goes, 0 to 1: a tenth past a gun's bump (the
 * DualSense gives somewhere in the end's tenth, its zones), else 0
 * (TRIG_THRESHOLD) */
static f32 inputTrigFeelFirePoint(s32 feel)
{
    const InputTrigFeel *f = &s_trigFeels[feel];
    return f->mode == TRIGMODE_WEAPON ? (f->end + 0.1f > 0.95f ? 0.95f : f->end + 0.1f) : 0.f;
}

static u64 trigBuzzUntilUs[INPUT_MAX_CONTROLLERS][2];   /* each pad's DualSense trigger buzz: [0] left, [1] right */
static s32 trigFeelSet[INPUT_MAX_CONTROLLERS][2];        /* the feel each trigger was given, -1 none yet */
static s32 trigFeelPct[INPUT_MAX_CONTROLLERS][2];        /* at which Trigger feedback */
static SDL_GameController *trigFeelPad[INPUT_MAX_CONTROLLERS];
static f32 trigFirePoint[INPUT_MAX_CONTROLLERS][2];      /* 0, or where the shot goes (inputTrigFireAxis) */

static s32 inputPadIsDualSense(SDL_GameController *pad)
{
#if SDL_VERSION_ATLEAST(2, 0, 14)
    return pad && SDL_GameControllerGetType(pad) == SDL_CONTROLLER_TYPE_PS5;
#else
    return 0;
#endif
}

/* The axis a trigger presses its button at: past a gun's bump on a DualSense
 * that has it, else TRIG_THRESHOLD */
static s32 inputTrigFireAxis(s32 slot, s32 trig)
{
    if (slot >= 0 && slot < INPUT_MAX_CONTROLLERS && trig >= 0 && trig < 2 && trigFirePoint[slot][trig] > 0.f) {
        return (s32)(trigFirePoint[slot][trig] * 32767.f);
    }
    return TRIG_THRESHOLD;
}

/* SDL's DualSense output from SDL_GameControllerSendEffect's data on, as
 * SDL's testgamecontroller.c lays it out (DS5EffectsState_t) */
typedef struct {
    Uint8 enableBits1;   /* 0x04: the right trigger's effect, 0x08: the left's */
    Uint8 enableBits2;
    Uint8 rumbleRight, rumbleLeft;
    Uint8 headphoneVolume, speakerVolume, micVolume, audioEnableBits;
    Uint8 micLightMode, audioMuteBits;
    Uint8 rightTriggerEffect[11];
    Uint8 leftTriggerEffect[11];
} InputDualSenseFx;

#if !defined(GEVR_VISIONOS) && !defined(GEVR_IOS) && SDL_VERSION_ATLEAST(2, 0, 16)
/* a position's zone, 0 to 9, and a strength's force, 1 to 8 (the DualSense's own steps) */
static s32 inputDsZone(f32 pos) { const s32 z = (s32)(pos * 10.f + 0.5f); return z < 0 ? 0 : z > 9 ? 9 : z; }
static s32 inputDsForce(f32 v) { const s32 f = (s32)(v * 8.f + 0.5f); return f < 1 ? 1 : f > 8 ? 8 : f; }

/* zone strengths (0 none, 1 to 8) as the DualSense's multiple-position
 * feedback, effect 0x21: ten zones of three bits each, and which are on */
static void inputDsZoneFeedback(Uint8 *effect, const s32 force[10])
{
    u32 active = 0;
    u64 forces = 0;
    for (s32 i = 0; i < 10; i++) {
        if (force[i] > 0) {
            active |= 1u << i;
            forces |= (u64)((force[i] - 1) & 7) << (3 * i);
        }
    }
    effect[0] = 0x21;
    effect[1] = active & 0xff;
    effect[2] = (active >> 8) & 0xff;
    effect[3] = forces & 0xff;
    effect[4] = (forces >> 8) & 0xff;
    effect[5] = (forces >> 16) & 0xff;
    effect[6] = (forces >> 24) & 0xff;
}
#endif

/* A trigger's feel (scale: Trigger feedback), mode TRIGMODE_OFF sets it free */
/* this build can put a feel on a DualSense's triggers: without one, the fire
 * point stays where it always was (a bump to pull past must be felt) */
#if defined(GEVR_VISIONOS) || (!defined(GEVR_IOS) && !SDL_VERSION_ATLEAST(2, 0, 16))
#define INPUT_TRIG_FEEL_SENDS 0
#else
#define INPUT_TRIG_FEEL_SENDS 1
#endif

static void inputDualSenseFeel(SDL_GameController *pad, s32 right, const InputTrigFeel *f, f32 scale)
{
    const f32 f0 = f->force0 * scale, f1 = f->force1 * scale;
#if defined(GEVR_VISIONOS)
    (void)pad; (void)right; (void)f0; (void)f1; (void)f;   /* no ios_app.m there, and SDL's Apple driver sends no effects */
#elif defined(GEVR_IOS)
    (void)pad;
    gevrIosDualSenseFeel(right, f->mode, f->start, f->end, f0, f1);
#elif SDL_VERSION_ATLEAST(2, 0, 16)
    InputDualSenseFx fx;
    Uint8 *effect = right ? fx.rightTriggerEffect : fx.leftTriggerEffect;
    memset(&fx, 0, sizeof(fx));
    fx.enableBits1 = right ? 0x04 : 0x08;
    switch (f->mode) {
        case TRIGMODE_WEAPON: {
            /* effect 0x25: resistance from the start zone (2 to 7) to the end
             * zone (past it, up to 8), where the trigger gives */
            s32 start = inputDsZone(f->start), end = inputDsZone(f->end);
            start = start < 2 ? 2 : start > 7 ? 7 : start;
            end = end <= start ? start + 1 : end > 8 ? 8 : end;
            const u32 zones = (1u << start) | (1u << end);
            effect[0] = 0x25;
            effect[1] = zones & 0xff;
            effect[2] = (zones >> 8) & 0xff;
            effect[3] = (Uint8)(inputDsForce(f0) - 1);
            break;
        }
        case TRIGMODE_FEEDBACK:
        case TRIGMODE_SLOPE: {
            s32 force[10];
            const s32 a = inputDsZone(f->start), b = f->mode == TRIGMODE_SLOPE ? inputDsZone(f->end) : 9;
            for (s32 i = 0; i < 10; i++) {
                if (i < a) {
                    force[i] = 0;
                } else if (f->mode == TRIGMODE_FEEDBACK || i >= b || b <= a) {
                    force[i] = inputDsForce(f->mode == TRIGMODE_FEEDBACK ? f0 : f1);
                } else {
                    force[i] = inputDsForce(f0 + (f1 - f0) * (f32)(i - a) / (f32)(b - a));
                }
            }
            inputDsZoneFeedback(effect, force);
            break;
        }
        default:
            effect[0] = 0x05;   /* off */
            break;
    }
    SDL_GameControllerSendEffect(pad, &fx, sizeof(fx));
#else
    (void)pad; (void)right; (void)f; (void)f0; (void)f1;
#endif
}

/* A trigger's buzz from start (0 to 1) on: amp 0 to 1, SDL's Hz, Apple's frequency 0 to 1 */
static void inputDualSenseBuzz(SDL_GameController *pad, s32 right, f32 start, f32 amp, u8 hz, f32 freq)
{
#if defined(GEVR_VISIONOS)
    (void)pad; (void)right; (void)start; (void)amp; (void)hz; (void)freq;
#elif defined(GEVR_IOS)
    (void)pad; (void)hz;
    gevrIosDualSenseBuzz(right, start, amp, freq);
#elif SDL_VERSION_ATLEAST(2, 0, 16)
    InputDualSenseFx fx;
    Uint8 *effect = right ? fx.rightTriggerEffect : fx.leftTriggerEffect;
    memset(&fx, 0, sizeof(fx));
    fx.enableBits1 = right ? 0x04 : 0x08;
    (void)freq;
    /* the simple vibration: the frequency, the amplitude, from start on */
    effect[0] = 0x06;
    effect[1] = hz;
    effect[2] = (Uint8)(amp * 255.f);
    effect[3] = (Uint8)(start * 255.f);
    SDL_GameControllerSendEffect(pad, &fx, sizeof(fx));
#else
    (void)pad; (void)right; (void)start; (void)amp; (void)hz; (void)freq;
#endif
}

/* The item a slot's trigger holds a feel for: its player's hand, in play only */
static s32 inputTrigFeelWanted(s32 slot, s32 trig)
{
    extern s32 getPlayerCount(void);
    extern int netGetLocalSlot(void);
    struct player *pl = NULL;
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR) || defined(GEVR_FLAT)
    const s32 panel = gevrNativePauseOpen();   /* the in-game panel or the online pause */
#else
    const s32 panel = 0;
#endif
    if (!VrAdaptiveTriggers || VrTriggerFeedback <= 0 || bossGetStageNum() == LEVELID_TITLE
        || panel || lvlGetControlsLockedFlag()) {
        return TRIGFEEL_NONE;
    }
    if (!netIsActive() && getPlayerCount() >= 2) {
        for (s32 p = 0; p < getPlayerCount() && p < INPUT_MAX_CONTROLLERS; p++) {
            if (inputPlayerSlot(p) == slot) {
                pl = g_playerPointers[p];
                break;
            }
        }
    } else if (slot == inputPlayerRumbleSlot(0)) {
        const s32 me = netIsActive() ? netGetLocalSlot() : 0;
        pl = me >= 0 && me < 4 ? g_playerPointers[me] : NULL;
    }
    if (!pl || pl->bonddead || pl->pause_state != 0 || pl->mpmenuon) {
        return TRIGFEEL_NONE;
    }
    /* the left trigger is a gun's only in two hands (one gun: it aims) */
    const s32 item = pl->hands[trig ? GUNRIGHT : GUNLEFT].weaponnum;
    if (!trig && item <= ITEM_FIST) {
        return TRIGFEEL_NONE;
    }
    return inputTrigFeelFor(item);
}

static void inputTriggerShot(s32 slot, s32 hand, s32 item)
{
    static SDL_GameController *told;
    SDL_GameController *pad = pads[slot];
    if (VrTriggerFeedback <= 0 || !pad) {
        return;
    }
    const f32 amp = VrTriggerFeedback >= 100 ? 1.f : VrTriggerFeedback / 100.f;
    const s32 right = hand != 1;
    const s32 dualSense = inputPadIsDualSense(pad);
    const InputTrigFeel *feel = &s_trigFeels[inputTrigFeelFor(item)];
#if SDL_VERSION_ATLEAST(2, 0, 18)
    const s32 motors = !dualSense && SDL_GameControllerHasRumbleTriggers(pad);
#else
    const s32 motors = 0;
#endif
    if (told != pad) {
        told = pad;
        sysLogPrintf(LOG_NOTE, "input: pad '%s' trigger feedback: %s", SDL_GameControllerName(pad),
                     dualSense ? (VrAdaptiveTriggers ? "DualSense adaptive triggers" : "none (adaptive triggers off)")
                     : motors ? "trigger motors" : "none");
    }
    if (feel->buzzAmp <= 0.f || feel->buzzMs == 0) {
        return;
    }
    if (dualSense) {
        if (!VrAdaptiveTriggers) {
            return;
        }
        /* a gun's buzz is past its bump, where the finger is once it fires */
        const f32 start = feel->mode == TRIGMODE_WEAPON ? feel->end : 0.f;
        inputDualSenseBuzz(pad, right, start, feel->buzzAmp * amp, feel->buzzHz, feel->buzzFreq);
        trigBuzzUntilUs[slot][right] = sysGetMicroseconds() + (u64)feel->buzzMs * 1000u;
        trigFeelSet[slot][right] = -1;   /* the feel again once the buzz is over */
    }
#if SDL_VERSION_ATLEAST(2, 0, 18)
    else if (motors) {
        const u16 level = (u16)(feel->buzzAmp * amp * 65535.f);
        SDL_GameControllerRumbleTriggers(pad, right ? 0 : level, right ? level : 0, feel->buzzMs);
    }
#endif
}

/* each frame: a DualSense trigger's buzz ends, and each trigger takes the
 * feel of what its hand holds (only when that changes: a DualSense is sent
 * nothing while its triggers stay as they are) */
static void inputTriggerTick(void)
{
    u64 now = 0;
#if defined(GEVR_IOS)
    /* iOS sends a feel to every DualSense at once (ios_app.m): with two or more,
     * one player's feel would sit on another's pad, so none is raised */
    s32 dualsenses = 0;
    for (s32 p = 0; p < INPUT_MAX_CONTROLLERS; p++) dualsenses += pads[p] && inputPadIsDualSense(pads[p]);
    const s32 feelSends = dualsenses <= 1;
#else
    const s32 feelSends = 1;
#endif
    for (s32 p = 0; p < INPUT_MAX_CONTROLLERS; p++) {
        SDL_GameController *pad = pads[p];
        if (pad != trigFeelPad[p]) {
            trigFeelPad[p] = pad;
            trigFeelSet[p][0] = trigFeelSet[p][1] = -1;
            trigBuzzUntilUs[p][0] = trigBuzzUntilUs[p][1] = 0;
        }
        if (!inputPadIsDualSense(pad) || !INPUT_TRIG_FEEL_SENDS || !feelSends) {
            trigFirePoint[p][0] = trigFirePoint[p][1] = 0.f;
            continue;
        }
        for (s32 i = 0; i < 2; i++) {
            const s32 want = inputTrigFeelWanted(p, i);
            trigFirePoint[p][i] = inputTrigFeelFirePoint(want);
            if (trigBuzzUntilUs[p][i]) {
                if (!now) now = sysGetMicroseconds();
                if (now < trigBuzzUntilUs[p][i]) continue;
                trigBuzzUntilUs[p][i] = 0;
                trigFeelSet[p][i] = -1;
            }
            if (trigFeelSet[p][i] == want && trigFeelPct[p][i] == VrTriggerFeedback) {
                continue;
            }
            trigFeelSet[p][i] = want;
            trigFeelPct[p][i] = VrTriggerFeedback;
            inputDualSenseFeel(pad, i, &s_trigFeels[want], VrTriggerFeedback >= 100 ? 1.f : VrTriggerFeedback / 100.f);
        }
    }
}

/* a closing pad's triggers set free: a DualSense keeps its last mode */
static void inputTriggerRelease(s32 slot)
{
    if (slot < 0 || slot >= INPUT_MAX_CONTROLLERS || !inputPadIsDualSense(pads[slot])) {
        return;
    }
    for (s32 i = 0; i < 2; i++) {
        if (trigFeelSet[slot][i] != TRIGFEEL_NONE || trigBuzzUntilUs[slot][i]) {
            inputDualSenseFeel(pads[slot], i, &s_trigFeels[TRIGFEEL_NONE], 0.f);
        }
        trigFeelSet[slot][i] = TRIGFEEL_NONE;
        trigBuzzUntilUs[slot][i] = 0;
        trigFirePoint[slot][i] = 0.f;
    }
}

/* The pad a shot or a hit belongs to: player 1's, or in a local split
 * screen the current player's own (each player's slot is its pad's) */
static s32 inputRumbleSlot(void)
{
    extern s32 get_cur_playernum(void);
    extern s32 getPlayerCount(void);
    if (netIsActive()) {
#ifdef GEVR_FLAT
        extern int netLocalSlotCount(void);
        extern int netLocalSeatOfSlot(int slot);
        if (netLocalSlotCount() >= 2) {
            const s32 seat = netLocalSeatOfSlot(get_cur_playernum());
            if (seat >= 0 && seat < INPUT_MAX_CONTROLLERS) {
                const s32 dev = inputOnlineDevForSeat(seat);
                if (dev >= 0 && dev < INPUT_MAX_CONTROLLERS) return dev;
            }
        }
#endif
        return inputPlayerRumbleSlot(0);
    }
    if (getPlayerCount() >= 2) {
        const s32 p = get_cur_playernum();
        if (p >= 0 && p < INPUT_MAX_CONTROLLERS) return inputPlayerSlot(p);
    }
    return inputPlayerRumbleSlot(0);
}

/*
 * A game pad in the headset (a player's suggestion, 2026-11-20): player 1's
 * pad for vr_input.cpp's gevrPadAsTouch, which answers it as a Touch pair, as
 * the Vision Pro build does (port/visionos/vos_input.mm). sticks: the left's
 * x and y, the right's x and y, up positive as OpenXR's, past a dead zone;
 * the d-pad pushes the left stick (the launcher and the menus' arrows);
 * triggers: left, right; buttons: INPUT_VRPAD_*. 0 with no pad.
 */
int inputPadVrState(float sticks[4], float triggers[2], unsigned int *buttons)
{
    static const SDL_GameControllerAxis axes[4] = {
        SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
    };
    static const struct { SDL_GameControllerButton b; u32 bit; } map[] = {
        { SDL_CONTROLLER_BUTTON_A, INPUT_VRPAD_A }, { SDL_CONTROLLER_BUTTON_B, INPUT_VRPAD_B },
        { SDL_CONTROLLER_BUTTON_X, INPUT_VRPAD_X }, { SDL_CONTROLLER_BUTTON_Y, INPUT_VRPAD_Y },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, INPUT_VRPAD_LB }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, INPUT_VRPAD_RB },
        { SDL_CONTROLLER_BUTTON_START, INPUT_VRPAD_START }, { SDL_CONTROLLER_BUTTON_BACK, INPUT_VRPAD_BACK },
        { SDL_CONTROLLER_BUTTON_LEFTSTICK, INPUT_VRPAD_LS }, { SDL_CONTROLLER_BUTTON_RIGHTSTICK, INPUT_VRPAD_RS },
    };
    SDL_GameController *pad = pads[0];
    s32 i;
    if (!pad || !SDL_GameControllerGetAttached(pad)) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        const f32 v = SDL_GameControllerGetAxis(pad, axes[i]) / 32767.f;
        sticks[i] = (i & 1) ? -v : v;   // SDL's y is down-positive
    }
    for (i = 0; i < 2; i++) {
        f32 *s = &sticks[i * 2];
        const f32 len = sqrtf(s[0] * s[0] + s[1] * s[1]);
        const f32 dead = 0.15f;
        const f32 k = len <= dead ? 0.f : (len > 1.f ? 1.f : (len - dead) / (1.f - dead)) / len;
        s[0] *= k;
        s[1] *= k;
    }
    {
        const s32 dx = inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
            - inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        const s32 dy = inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)
            - inputPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        if (dx || dy) {
            sticks[0] = (f32)dx;
            sticks[1] = (f32)dy;
        }
    }
    triggers[0] = inputPadTrigger(pad, 0) / 32767.f;
    triggers[1] = inputPadTrigger(pad, 1) / 32767.f;
    for (i = 0; i < 2; i++) {
        /* a gun's bump on a DualSense (inputTrigFireAxis): the headset's
         * trigger presses at half a pull, so the bump's far side is half */
        const f32 fp = trigFirePoint[0][i], v = triggers[i];
        if (fp > 0.f && fp < 1.f) {
            triggers[i] = v < fp ? v * 0.49f / fp : 0.5f + (v - fp) * 0.5f / (1.f - fp);
        }
    }
    *buttons = 0;
    for (i = 0; i < (s32)(sizeof(map) / sizeof(map[0])); i++) {
        if (inputPadButton(pad, map[i].b)) {
            *buttons |= map[i].bit;
        }
    }
    return 1;
}

/* The device slot a watch's Controls page shows: its player's own. Online the player is a slot of the
 * match, and a guest's (1 on) is no device's here (review, 2026-12-23: a PC guest on the keyboard saw
 * the Touch controllers); -1 for another machine's player. */
static s32 inputWatchSlot(s32 player)
{
    if (netIsActive()) {
        extern int netLocalSeatOfSlot(int slot);
        const s32 seat = netLocalSeatOfSlot(player);
#ifdef GEVR_FLAT
        return inputOnlineDevForSeat(seat);
#else
        return seat == 0 ? 0 : -1;
#endif
    }
    return inputPlayerSlot(player);
}

int inputWatchPadState(int player, float sticks[4], float triggers[2], unsigned int *buttons)
{
    static const SDL_GameControllerAxis axes[4] = {
        SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
    };
    const s32 slot = inputWatchSlot(player);
    SDL_GameController *pad = slot >= 0 && slot < INPUT_MAX_CONTROLLERS ? pads[slot] : NULL;
    s32 i;
    if (!pad || !SDL_GameControllerGetAttached(pad)) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        const f32 v = SDL_GameControllerGetAxis(pad, axes[i]) / 32767.f;
        sticks[i] = (i & 1) ? -v : v;   // SDL's y is down-positive
    }
    for (i = 0; i < 2; i++) {
        f32 *s = &sticks[i * 2];
        const f32 len = sqrtf(s[0] * s[0] + s[1] * s[1]);
        const f32 dead = 0.15f;
        const f32 k = len <= dead ? 0.f : (len > 1.f ? 1.f : (len - dead) / (1.f - dead)) / len;
        s[0] *= k;
        s[1] *= k;
    }
    triggers[0] = inputPadTrigger(pad, 0) / 32767.f;
    triggers[1] = inputPadTrigger(pad, 1) / 32767.f;
    *buttons = 0;
    for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX && i < 30; i++) {
        if (inputPadButton(pad, i)) {
            *buttons |= 1u << i;
        }
    }
    return 1;
}

int inputPadButtonCks(int player, int button, unsigned int *cks, int max)
{
    const s32 slot = inputWatchSlot(player);
    s32 n = 0;
    if (slot < 0 || slot >= MAXCONTROLLERS || button < 0 || button >= INPUT_MAX_CONTROLLER_BUTTONS) {
        return 0;
    }
    for (u32 ck = 0; ck < CK_TOTAL_COUNT && n < max; ++ck) {
        for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
            const u32 vk = binds[slot][ck][i];
            if (vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN && (s32)((vk - VK_JOY_BEGIN) % INPUT_MAX_CONTROLLER_BUTTONS) == button) {
                cks[n++] = ck;
                break;
            }
        }
    }
    return n;
}

int inputWatchKeyboard(int player)
{
#ifdef GEVR_FLAT
    /* the keyboard and mouse are slot 0's, whoever sits there */
    return s_promptDevice == INPUT_DEVICE_KBM && inputWatchSlot(player) == 0;
#else
    (void)player;
    return 0;
#endif
}

int inputWatchKeyHeld(unsigned int vk)
{
    return vk != 0 && inputKeyPressed(vk) != 0;
}

int inputCkKeys(int player, unsigned int ck, unsigned int *vks, int max)
{
    const s32 slot = inputWatchSlot(player);
    s32 n = 0;
    if (slot < 0 || slot >= MAXCONTROLLERS || ck >= CK_TOTAL_COUNT) {
        return 0;
    }
    for (s32 i = 0; i < INPUT_MAX_BINDS && n < max; ++i) {
        const u32 vk = binds[slot][ck][i];
        if (vk > VK_KEYBOARD_BEGIN && vk < VK_JOY_BEGIN) {
            vks[n++] = vk;
        }
    }
    return n;
}

/* The settings' Vibration row (gevr_settings.c): one shot's buzz at the new strength */
void inputRumbleTest(s32 idx)
{
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS || !pads[idx] || !padsCfg[idx].rumbleOn
        || padsCfg[idx].rumbleScale <= 0.f) {
        return;
    }
    inputPadRumble(idx, padsCfg[idx].rumbleScale > 1.f ? 1.f : padsCfg[idx].rumbleScale, 0.2f);
}

void inputRumble(s32 idx, f32 strength, f32 time) {
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS) {
        return;
    }

    if (padsCfg[idx].rumbleScale <= 0.f) {
        return;
    }

    // === VR HAPTICS Player 1 ===
    /* vr_init_done belongs to pdmain.c's VR loop, which screen mode does not
     * run, so it stayed false and no rumble ever reached the controllers. */
    if (vr_haptics_ready() && idx == 0) {
        strength *= padsCfg[idx].rumbleScale;

        /*
         * The rumble pak shim asks for 5 s at full strength on every motor
         * start ("hope someone turns it off"), and the branch below sends it to
         * both controllers. The left controller has been dropping off the
         * headset until its battery is pulled; haptics are the only thing sent
         * to it. Keep each pulse short and never repeat an identical command
         * within 200 ms.
         */
        {
            static f32 lastStrength = -1.f;
            static u64 lastUs = 0;
            const u64 nowUs = sysGetMicroseconds();

            if (strength == lastStrength && nowUs - lastUs < 200000) {
                return;
            }
            lastStrength = strength;
            lastUs = nowUs;
            if (time > 0.3f) {
                time = 0.3f;
            }
        }

        s32 handRight = HAND_RIGHT;
        s32 handLeft  = HAND_LEFT;

        s32 cur_weapon = g_CurrentPlayer ? g_CurrentPlayer->equipcuritem : 0;
        // Inversion des mains si arme = LASER
        if (cur_weapon == WEAPON_LASER) {
            handRight = HAND_LEFT;
            handLeft  = HAND_RIGHT;
        }

        // Support hand for a two-handed grip, same mapping vrBuildGunRotation uses: the
        // controller that is not the trigger hand. Only meaningful while it is actually
        // gripping -- an idle off hand is not touching the weapon and should stay quiet.
        const s32 supportHand = gevrStereoTwoHandSupportCtrl();
        const bool supportOnWeapon = gevrStereoTwoHandGrip() != 0;   /* issue #35: the off hand at the gun */

        if (strength > 0.f) {
            if (strength > 1.f) strength = 1.f;

            if (bgunIsFiring(handRight)) {
                vr_right_gun_fire = 5;
            }
            if (bgunIsFiring(handLeft)) {
                vr_left_gun_fire = 5;
            }

            if (bgunIsFiring(handRight) && vr_right_gun_fire > 0) {
                trigger_haptic_vibration_c(1, strength, time);
                // A two-handed weapon lives in a single hand slot, so only the controller
                // holding it ever pulsed. A gripping support hand is on the same weapon
                // taking the same recoil, so mirror the pulse onto it -- driven off the
                // firing hand's own decay, so a burst reads as one weapon and not two.
                if (supportOnWeapon && gevrStereoTwoHandGun() == handRight) {
                    trigger_haptic_vibration_c(supportHand, strength, time);
                }
            }
            if (vr_right_gun_fire > 0) {
                vr_right_gun_fire--;
            }

            if (bgunIsFiring(handLeft) && vr_left_gun_fire > 0) {
                trigger_haptic_vibration_c(0, strength, time);
                if (supportOnWeapon && gevrStereoTwoHandGun() == handLeft) {
                    trigger_haptic_vibration_c(supportHand, strength, time);
                }
            }
            if (vr_left_gun_fire > 0) {
                vr_left_gun_fire--;
            }

            if (!bgunIsFiring(handRight) && !bgunIsFiring(handLeft) && vr_right_gun_fire == 0 && vr_left_gun_fire == 0) {
                trigger_haptic_vibration_c(1, strength, time);
                trigger_haptic_vibration_c(0, strength, time);
            }
        } else {
            stop_haptic_vibration_c(0);
            stop_haptic_vibration_c(1);
        }
        return;
    }

    if (!pads[idx]) {
        return;
    }

    if (padsCfg[idx].rumbleOn) {
        strength *= padsCfg[idx].rumbleScale;
        if (strength > 1.f) {
            strength = 1.f;
        }
        if (strength <= 0.f) {
            strength = 0.f;
            time = 0.f;
        }
        inputPadRumble(idx, strength, time);
    }
}




f32 inputRumbleGetStrength(s32 cidx)
{
    return padsCfg[cidx].rumbleScale;
}

void inputRumbleSetStrength(s32 cidx, f32 val)
{
    padsCfg[cidx].rumbleScale = val;
}

/*
 * The settings' look rows (#269, gevr_settings.c; goldeneye-vr.ini's PadLook*):
 * the right stick of every pad, a split screen's too. Perfect Dark's port
 * kept these per pad in the engine's ini (Input.PlayerN.RStickScale*,
 * RStickDeadzone*) with no way to set them; the rows write all pads alike.
 * Speed scales the stick (2x reaches full turn at half way, 0.5x never past
 * half); a negative Y scale is an inverted look. The deadzone is the X axis's,
 * Y's half again as much, as the defaults are (4096 and 6144 of 32767).
 */
f32 inputPadLookSpeed(void)
{
    return fabsf(padsCfg[0].sens[SDL_CONTROLLER_AXIS_RIGHTX]);
}

s32 inputPadLookInverted(void)
{
    return padsCfg[0].sens[SDL_CONTROLLER_AXIS_RIGHTY] < 0.f;
}

f32 inputPadLookDeadzone(void)
{
    return padsCfg[0].deadzone[SDL_CONTROLLER_AXIS_RIGHTX] / 32767.f;
}

void inputPadLookSet(f32 speed, f32 deadzone, s32 inverted)
{
    if (!(speed > 0.f)) speed = 1.f;
    if (speed > 4.f) speed = 4.f;
    if (!(deadzone >= 0.f)) deadzone = 0.f;
    if (deadzone > 0.5f) deadzone = 0.5f;
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; c++) {
        padsCfg[c].sens[SDL_CONTROLLER_AXIS_RIGHTX] = speed;
        padsCfg[c].sens[SDL_CONTROLLER_AXIS_RIGHTY] = inverted ? -speed : speed;
        padsCfg[c].deadzone[SDL_CONTROLLER_AXIS_RIGHTX] = (s32)(deadzone * 32767.f + 0.5f);
        padsCfg[c].deadzone[SDL_CONTROLLER_AXIS_RIGHTY] = (s32)(deadzone * 1.5f * 32767.f + 0.5f);
    }
}

/* Pad vibration for every pad alike (the settings' row; goldeneye-vr.ini's Vibration) */
void inputRumbleSetStrengthAll(f32 val)
{
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; c++) {
        padsCfg[c].rumbleScale = val;
    }
}

struct WeaponRumbleProfile {
    f32 amplitude; // Base amplitude 0..1 (value / 10.0f)
    f32 duration;  // Seconds
    f32 frequency; // Hz
};

/* Perfect Dark VR's recoil profile for a GoldenEye gun, by the nearest PD gun
 * (gevr_recoil.h), and its share of that kick: the DD44 takes the magnum's at
 * half strength, and a silenced gun kicks a little less than its plain one
 * (user). The watch's items fire from the other arm and do not kick. */
#define GEVR_RECOIL_SILENCED 0.85f

static int gevrRecoilFor(s32 item, f32 *strength)
{
    *strength = 1.0f;
    switch (GEVR_ITEM_AS(item)) {
        case ITEM_TT33:
            *strength = 0.5f;
            return GEVR_RECOIL_MAGNUM;
        case ITEM_WPPKSIL:
            *strength = GEVR_RECOIL_SILENCED;
            return GEVR_RECOIL_PISTOL;
        case ITEM_MP5KSIL:
            *strength = GEVR_RECOIL_SILENCED;
            return GEVR_RECOIL_SMG;
        case ITEM_WPPK: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK:
            return GEVR_RECOIL_PISTOL;
        case ITEM_RUGER: case ITEM_GOLDENGUN:
            return GEVR_RECOIL_MAGNUM;
        case ITEM_SKORPION: case ITEM_UZI: case ITEM_MP5K:
        case ITEM_SPECTRE: case ITEM_FNP90:
            return GEVR_RECOIL_SMG;
        case ITEM_AK47: case ITEM_M16:
            return GEVR_RECOIL_RIFLE;
        case ITEM_SHOTGUN: case ITEM_AUTOSHOT:
            return GEVR_RECOIL_SHOTGUN;
        case ITEM_SNIPERRIFLE:
            return GEVR_RECOIL_SNIPER;
        case ITEM_ROCKETLAUNCH: case ITEM_GRENADELAUNCH:
            return GEVR_RECOIL_LAUNCHER;
        case ITEM_LASER:
            return GEVR_RECOIL_LASER;
        case ITEM_TASER:
            return GEVR_RECOIL_TASER;
        default:
            return GEVR_RECOIL_NONE;
    }
}

static struct WeaponRumbleProfile getWeaponRumbleProfile(s32 item_id) {
    struct WeaponRumbleProfile p;
    vrHapticsGetRumble(item_id, &p.amplitude, &p.duration, &p.frequency);
    return p;
}

void gevrRumbleGunfire(s32 hand, s32 item_id) {
    extern int gevrNetSlotIsLocalHuman(int slot);
    extern int netGetLocalSlot(void);
    extern s32 get_cur_playernum(void);
    /* Another player's copy fires on this machine too: only local human
     * players' own guns reach the controllers. */
    if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum())) {
        return;
    }
    /* per-gun recoil: the shot kicks this hand's grip pose (vr_input.cpp vrRecoilKick) */
    if (g_gevrStereo && VrPerWeaponRecoil && (!netIsActive() || get_cur_playernum() == netGetLocalSlot())) {
        f32 strength;
        const int cls = gevrRecoilFor(item_id, &strength);
        vrRecoilKick(hand, cls, strength);
    }
    struct WeaponRumbleProfile p = getWeaponRumbleProfile(item_id);
    f32 amp = p.amplitude;
    if (amp <= 0.001f || p.duration <= 0.001f) {
        return;
    }

    // VR Haptics
    if (vr_haptics_ready() && (!netIsActive() || get_cur_playernum() == netGetLocalSlot())) {
        // GUNRIGHT = 0 -> OpenXR 1 (right hand)
        // GUNLEFT  = 1 -> OpenXR 0 (left hand)
        s32 targetHand = (hand == 1) ? 0 : 1;
        if (vr_invert_hands) {
            targetHand = 1 - targetHand;
        }
        // Issue #64 (tester): the watch laser and the detonator are the
        // watch's, on the other wrist (bondview2.c gevrStereoWatchItem), so
        // their rumble goes to the arm that wears it, not the gun hand.
        if (hand == 0 && gevrStereoWatchItem(item_id)) {
            targetHand = 1 - targetHand;
        }

        trigger_haptic_vibration_freq_c(targetHand, amp, p.duration, p.frequency);

        // Two-handed grip support: if gripping with off hand, mirror recoil with 60% strength
        if (gevrStereoTwoHandGrip() != 0 && hand == gevrStereoTwoHandGun()) {
            s32 supportHand = 1 - targetHand;
            trigger_haptic_vibration_freq_c(supportHand, amp * 0.6f, p.duration, p.frequency);
        }
    }

    // Gamepad controller rumble: a Rumble Pak's shot, as Dab's Mod gives a
    // pad (bondgun.c bgunRumble: pakRumble 0.2 s, the motor full on, times
    // the pad's Vibration). The table's Touch pulse (half strength, 60 ms,
    // halved again by Vibration) was too faint to feel on a pad (#268).
    const s32 slot = inputRumbleSlot();
    if (pads[slot] && padsCfg[slot].rumbleOn && padsCfg[slot].rumbleScale > 0.f) {
        inputPadRumble(slot, padsCfg[slot].rumbleScale > 1.f ? 1.f : padsCfg[slot].rumbleScale, 0.2f);
    }
    inputTriggerShot(slot, hand, item_id);
}

s32 s_gevrExplosionDamage = 0;

void gevrRumbleDamage(f32 damage_amount, s32 is_explosion) {
    (void)damage_amount;
    f32 base_amp = 0.0f, base_dur = 0.0f, freq = 0.0f;
    s32 action_id = is_explosion ? GEVR_ACTION_DAMAGE_EXPLOSION : GEVR_ACTION_DAMAGE_BULLET;
    vrHapticsGetRumble(action_id, &base_amp, &base_dur, &freq);

    if (base_amp <= 0.001f || base_dur <= 0.001f) {
        return;
    }

    // VR Haptics: pulse both controllers simultaneously for full-body impact
    if (vr_haptics_ready()) {
        trigger_haptic_vibration_freq_c(0, base_amp, base_dur, freq);
        trigger_haptic_vibration_freq_c(1, base_amp, base_dur, freq);
    }

    // Gamepad controller rumble: a hit as Dab's Mod gives a pad
    // (chraction.c: pakRumble 0.25 s, the motor full on, times Vibration)
    const s32 slot = inputRumbleSlot();
    if (pads[slot] && padsCfg[slot].rumbleOn && padsCfg[slot].rumbleScale > 0.f) {
        inputPadRumble(slot, padsCfg[slot].rumbleScale > 1.f ? 1.f : padsCfg[slot].rumbleScale, 0.25f);
    }
}

s32 inputControllerMask(void)
{
    if (netIsActive()) {
        extern int gevrNetSlotIsLocalHuman(int slot);
        s32 mask = 0;
        if (bossGetStageNum() == 90 /* LEVELID_TITLE: the party's menus */ && !gevrInMatchLobby()) return 1;
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
            if (gevrNetSlotIsLocalHuman(i) || netIsRemotePlayerActive(i)) {
                mask |= (1 << i);
            }
        }
        return mask ? mask : 1;
    }
    /* offline: the slots inputControllerConnected counts (a local split screen's players) */
    s32 mask = 0;
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        if (inputControllerConnected(i)) {
            mask |= 1 << i;
        }
    }
    return mask ? mask : 1;
}

s32 inputControllerGetSticksSwapped(s32 cidx)
{
    return padsCfg[cidx].swapSticks;
}

void inputControllerSetSticksSwapped(s32 cidx, s32 swapped)
{
    padsCfg[cidx].swapSticks = swapped;
    if (swapped) {
        padsCfg[cidx].axisMap[0][0] = SDL_CONTROLLER_AXIS_RIGHTX;
        padsCfg[cidx].axisMap[0][1] = SDL_CONTROLLER_AXIS_RIGHTY;
        padsCfg[cidx].axisMap[1][0] = SDL_CONTROLLER_AXIS_LEFTX;
        padsCfg[cidx].axisMap[1][1] = SDL_CONTROLLER_AXIS_LEFTY;
    } else {
        padsCfg[cidx].axisMap[0][0] = SDL_CONTROLLER_AXIS_LEFTX;
        padsCfg[cidx].axisMap[0][1] = SDL_CONTROLLER_AXIS_LEFTY;
        padsCfg[cidx].axisMap[1][0] = SDL_CONTROLLER_AXIS_RIGHTX;
        padsCfg[cidx].axisMap[1][1] = SDL_CONTROLLER_AXIS_RIGHTY;
    }
}

s32 inputControllerGetDualAnalog(s32 cidx)
{
    return !padsCfg[cidx].stickCButtons;
}

void inputControllerSetDualAnalog(s32 cidx, s32 enable)
{
    padsCfg[cidx].stickCButtons = !enable;
}

s32 inputControllerGetCancelCButtons(s32 cidx)
{
    return padsCfg[cidx].cancelCButtons;
}

void inputControllerSetCancelCButtons(s32 cidx, s32 cancel)
{
    padsCfg[cidx].cancelCButtons = cancel;
}

f32 inputControllerGetAxisScale(s32 cidx, s32 stick, s32 axis)
{
    return padsCfg[cidx].sens[stick * 2 + axis];
}

void inputControllerSetAxisScale(s32 cidx, s32 stick, s32 axis, f32 value)
{
    padsCfg[cidx].sens[stick * 2 + axis] = value;
}

f32 inputControllerGetAxisDeadzone(s32 cidx, s32 stick, s32 axis)
{
    return (f32)padsCfg[cidx].deadzone[stick * 2 + axis] / 32767.f;
}

void inputControllerSetAxisDeadzone(s32 cidx, s32 stick, s32 axis, f32 value)
{
    padsCfg[cidx].deadzone[stick * 2 + axis] = value * 32767.f;
}

s32 inputGetConnectedControllers(s32 *out)
{
    s32 count = 0;

    for (s32 jidx = 0; jidx < numJoysticks; ++jidx) {
        if (SDL_IsGameController(jidx)) {
            if (out && count < INPUT_MAX_CONNECTED_CONTROLLERS) {
                out[count] = SDL_JoystickGetDeviceInstanceID(jidx);
            }
            ++count;
        }
    }

    return count;
}

s32 inputGetAssignedControllerId(s32 cidx)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS) {
        return -1;
    }

    if (pads[cidx] == NULL) {
        return -1;
    }

    return inputControllerGetId(pads[cidx]);
}

const char *inputGetConnectedControllerName(s32 id)
{
    static char fullName[256];

    if (id < 0) {
        return "Invalid";
    }

    const s32 jidx = inputDeviceIndexFromId(id);
    if (jidx < 0) {
        return "Invalid";
    }

    const char *name = SDL_GameControllerNameForIndex(jidx);
    if (!name || !name[0]) {
        name = "Unnamed Controller";
    }

    snprintf(fullName, sizeof(fullName), "%d: %s", jidx, name);

    for (char *p = fullName; *p; ++p) {
        if ((u32)*p >= 0x7f) {
            *p = ' ';
        }
    }

    return fullName;
}

s32 inputAssignController(s32 cidx, s32 id)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS) {
        return 0;
    }

    if (id < 0) {
        // close current controller, if any
        if (pads[cidx]) {
            inputCloseController(cidx);
            return 1;
        }
        return 0;
    }

    const s32 jidx = inputDeviceIndexFromId(id);
    if (jidx < 0 || jidx >= SDL_NumJoysticks() || !SDL_IsGameController(jidx) || inputPadIgnored(jidx)) {
        return 0;
    }

    // try to unassign any other instances of this controller
    for (s32 i = 0; i < INPUT_MAX_CONTROLLERS; ++i) {
        if (pads[i] && inputControllerGetId(pads[i]) == id) {
            inputCloseController(i);
            pads[i] = NULL;
            padsCfg[i].deviceIndex = -1;
        }
    }

    SDL_GameController *newpad = SDL_GameControllerOpen(jidx);
    if (!newpad) {
        return 0;
    }

    if (pads[cidx]) {
        inputCloseController(cidx);
    }

    pads[cidx] = newpad;
    inputInitController(cidx, id);

    return 1;
}

/*
 * A player's binds name that player's own pad, whatever the pad's number was when the
 * button was pressed. The Controls page keeps player 1's binds and a pad's button comes
 * with its own number, so in couch co-op the second player's pad, rebound, was bound to
 * player 1: it fired player 1's gun and its own kept the old buttons (#443).
 */
static inline s32 inputVkIsGamepad(u32 vk)
{
    return vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN;
}

static u32 inputVkForPad(s32 idx, u32 vk)
{
    return inputVkIsGamepad(vk)
        ? VK_JOY_BEGIN + idx * INPUT_MAX_CONTROLLER_BUTTONS + (vk - VK_JOY_BEGIN) % INPUT_MAX_CONTROLLER_BUTTONS : vk;
}

void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk)
{
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS || bind >= INPUT_MAX_BINDS || ck >= CK_TOTAL_COUNT) {
        return;
    }
    vk = inputVkForPad(idx, vk);

    if (bind < 0) {
        for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
            if (binds[idx][ck][i] == 0) {
                bind = i;
                break;
            }
        }
        if (bind < 0) {
            bind = INPUT_MAX_BINDS - 1; // just overwrite last
        }
    }

    binds[idx][ck][bind] = vk;
}

const u32 *inputKeyGetBinds(s32 idx, u32 ck)
{
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS || ck >= CK_TOTAL_COUNT) {
        return NULL;
    }
    return binds[idx][ck];
}

s32 inputKeyPressed(u32 vk)
{
    if (vk >= VK_KEYBOARD_BEGIN && vk < VK_MOUSE_BEGIN) {
#ifdef GEVR_PC
        if (pcTestInputActive()) {
            return pcTestInputKey((s32)(vk - VK_KEYBOARD_BEGIN));   // a test script's keys only
        }
#endif
#ifdef GEVR_IOS
        if (inputIosPadKeyIgnored(vk - VK_KEYBOARD_BEGIN)) {
            return 0;
        }
#endif
        const u8 *state = SDL_GetKeyboardState(NULL);
        const u32 sc = vk - VK_KEYBOARD_BEGIN;
        return inputKeyHeld(TAP_GAME, (s32)sc, state[sc]);
    }

    if (vk >= VK_MOUSE_BEGIN && vk < VK_JOY_BEGIN) {
        return (mouseButtons & SDL_BUTTON(vk - VK_MOUSE_BEGIN + 1)) != 0;
    }

#if defined(GEVR_PC) || defined(GEVR_MOBILE)
    // A pad's buttons and triggers (the Perfect Dark port's, removed for VR)
    if (vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN) {
        vk -= VK_JOY_BEGIN;
        const s32 idx = vk / INPUT_MAX_CONTROLLER_BUTTONS;
        if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS || !pads[idx]) {
            return 0;
        }
        vk = vk % INPUT_MAX_CONTROLLER_BUTTONS;
        if (vk == 30 || vk == 31) {
            return inputPadTrigger(pads[idx], (s32)vk - 30) > inputTrigFireAxis(idx, (s32)vk - 30);
        }
#ifdef GEVR_TVOS
        /* the Siri Remote's click and Play/Pause: inputReadController's own
         * (SDL's A is any click, the ring's too, and in play the click fires) */
        if ((vk == SDL_CONTROLLER_BUTTON_A || vk == SDL_CONTROLLER_BUTTON_X)
            && !SDL_GameControllerHasAxis(pads[idx], SDL_CONTROLLER_AXIS_RIGHTX)) {
            return 0;
        }
#endif
        return inputPadButton(pads[idx], vk);
    }
#endif

    // VR
    if (vk >= VK_VR_BEGIN && vk < VK_VR_END) {
        switch (vk) {
            case VK_VR_LEFT_TRIGGER: return get_button_state(0, "trigger");
            case VK_VR_LEFT_GRIP: return get_button_state(0, "grip");
            case VK_VR_LEFT_X: return get_button_state(0, "x");
            case VK_VR_LEFT_Y: return get_button_state(0, "y");
            case VK_VR_LEFT_MENU: return get_button_state(0, "menu");
            case VK_VR_LEFT_THUMBSTICK_CLICK: return get_button_state(0, "thumbstick_click");

            case VK_VR_RIGHT_TRIGGER: return get_button_state(1, "trigger");
            case VK_VR_RIGHT_GRIP: return get_button_state(1, "grip");
            case VK_VR_RIGHT_A: return get_button_state(1, "a");
            case VK_VR_RIGHT_B: return get_button_state(1, "b");
            case VK_VR_RIGHT_THUMBSTICK_CLICK: return get_button_state(1, "thumbstick_click");

            default: return 0;
        }
    }


    return 0;
}

s32 inputKeyJustPressed(u32 vk)
{
    const s8 pressed = inputKeyPressed(vk);
    const s32 result = pressed && !vkPrevState[vk];
    vkPrevState[vk] = pressed;
    return result;
}

static inline u32 inputContToContKey(const u32 cont)
{
    if (cont == 0) {
        return 0;
    }
    // just a log2 to convert CONT_* to their indices
    return 32 - __builtin_clz(cont - 1);
}

s32 inputButtonPressed(s32 idx, u32 contbtn)
{
    if (idx < 0 || idx >= INPUT_MAX_CONTROLLERS) {
        return 0;
    }

    return inputBindPressed(idx, inputContToContKey(contbtn));
}

void inputLockMouse(s32 lock)
{
    mouseLocked = !!lock;
    SDL_SetRelativeMouseMode(mouseLocked);
#ifdef GEVR_WEB
    {
        extern void gevrWebSetPointerLockWant(int want);
        gevrWebSetPointerLockWant(mouseLocked ? 1 : 0);
    }
#endif
}

s32 inputMouseIsLocked(void)
{
    return mouseLocked;
}

s32 inputMouseGetPosition(s32 *x, s32 *y)
{
    if (x) *x = mouseX * videoGetNativeWidth() / videoGetWidth();
    if (y) *y = mouseY * videoGetNativeHeight() / videoGetHeight();
    return (mouseDX != 0 || mouseDY != 0);
}

void inputMouseGetRawDelta(s32 *dx, s32 *dy)
{
    if (dx) *dx = mouseDX;
    if (dy) *dy = mouseDY;
}

#if defined(GEVR_PC) || defined(GEVR_FLAT)
/* The mouse or a finger looks directly this poll (bondview2.c g_portMouseDirect). */
static s32 touchLooked;
s32 inputLookDirect(void)
{
    return mouseLocked || touchLooked;
}

/*
 * This poll's mouse movement in degrees of camera turn, before the zoom's FOV
 * ratio, for mouse look (bondview2.c). A touch screen's look drag
 * (port/flat/window/flat_touch.cpp) adds its own, in the same degrees. Project Midas's
 * portInputMouseLookDeltaDeg, after the 1964 GoldenEye mouse injector: a
 * tenth of a degree a count at the default sensitivity (2.5, the injector's
 * own default), no smoothing or acceleration. Nothing unless captured.
 */
void inputMouseGetLookDeg(f32 *dxdeg, f32 *dydeg)
{
    f32 mx = 0.0f, my = 0.0f;

    if (mouseEnabled && mouseLocked) {
        mx = ((f32)mouseDX / 10.0f) * (mouseSensX / 2.5f);
        my = ((f32)mouseDY / 10.0f) * (mouseSensY / 2.5f);
    }
#ifdef GEVR_FLAT
    {
        f32 tyaw, tpitch;
        touchLooked = flatTouchTakeLookDeg(&tyaw, &tpitch);
        mx += tyaw;
        my += tpitch;
    }
#endif
    if (dxdeg) *dxdeg = mx;
    if (dydeg) *dydeg = my;
}
#endif

/*
 * The mouse's movement since the game last read it, in inputMouseGetLookDeg's degrees, and
 * left for the game to read: a flat game's redraw between game frames turns the camera by
 * it (port/flat/flat_headset.c flatRedrawFrame, #274), and the next tick then turns it for
 * good. SDL hands relative motion out once, so what is read here is kept for that tick.
 */
void inputMousePeekLookDeg(f32 *dxdeg, f32 *dydeg)
{
    *dxdeg = *dydeg = 0.0f;
    if (mouseEnabled && mouseLocked) {
        s32 dx = 0, dy = 0;
        SDL_PumpEvents();
        SDL_GetRelativeMouseState(&dx, &dy);
        s_mousePeekDX += dx;
        s_mousePeekDY += dy;
        *dxdeg = ((f32)s_mousePeekDX / 10.0f) * (mouseSensX / 2.5f);
        *dydeg = ((f32)s_mousePeekDY / 10.0f) * (mouseSensY / 2.5f);
    }
}

void inputMouseGetScaledDelta(f32* dx, f32* dy)
{
    f32 mdx = 0.f, mdy = 0.f;
    if (mouseLocked) {
        mdx = mouseDX * (0.022f / 3.5f) * mouseSensX;
        mdy = mouseDY * (0.022f / 3.5f) * mouseSensY;
    }
    if (dx) *dx = mdx;
    if (dy) *dy = mdy;
}

void inputMouseGetAbsScaledDelta(f32* dx, f32* dy)
{
    f32 mdx = 0.f, mdy = 0.f;
    if (mouseLocked) {
        mdx = mouseDX * (0.022f / 3.5f) * fabsf(mouseSensX);
        mdy = mouseDY * (0.022f / 3.5f) * fabsf(mouseSensY);
    }
    if (dx) *dx = mdx;
    if (dy) *dy = mdy;
}

void inputMouseGetSpeed(f32 *x, f32 *y)
{
    *x = mouseSensX;
    *y = mouseSensY;
}

void inputMouseSetSpeed(f32 x, f32 y)
{
    mouseSensX = x;
    mouseSensY = y;
}

s32 inputMouseIsEnabled(void)
{
//    return mouseEnabled;
    return 0;
}

void inputMouseEnable(s32 enabled)
{
//    mouseEnabled = !!enabled;
//    if (!mouseEnabled && mouseLockMode != MLOCK_ON && mouseLocked) {
//        inputLockMouse(0);
//    }
}

s32 inputAutoLockMouse(s32 wantlock)
{
//    if (mouseEnabled && mouseLockMode == MLOCK_AUTO) {
//        inputLockMouse(wantlock);
//        return 1;
//    }
    return 0;
}

void inputMouseShowCursor(s32 show)
{
    mouseShowCursor = !!show;
    SDL_ShowCursor(mouseShowCursor);
    if (show) {
        mouseCursorTime = sysGetMicroseconds() + CURSOR_HIDE_TIME;
    }
}

s32 inputGetMouseLockMode(void)
{
    return mouseLockMode;
}

void inputSetMouseLockMode(s32 lockmode)
{
    mouseLockMode = lockmode;
    if (lockmode == MLOCK_OFF) {
        inputLockMouse(0);
    }
}

static s32 s_bindingCapture = 0;

s32 inputGetRawInput(void)
{
    return useRawInput != 0;
}

void inputSetRawInput(s32 enable)
{
    useRawInput = !!enable;
#if SDL_VERSION_ATLEAST(2, 0, 26)
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, useRawInput ? "0" : "1");
#endif
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, useRawInput ? "1" : "0");
}

s32 inputIsBindingCapture(void)
{
    return s_bindingCapture;
}

void inputSetBindingCapture(s32 active)
{
    s_bindingCapture = !!active;
    if (s_bindingCapture) {
        lastKey = 0;
    }
}

void inputSaveConfigNow(void)
{
    inputSaveBinds();
    configSave(CONFIG_PATH);
}

static inline s32 inputVkIsKbm(u32 vk)
{
    return vk > 0 && vk < VK_JOY_BEGIN;
}

u32 inputGetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS || ck >= CK_TOTAL_COUNT || slot < 0 || slot >= 2) {
        return 0;
    }
    s32 seen = 0;
    for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
        const u32 vk = binds[cidx][ck][i];
        if (isGamepad ? inputVkIsGamepad(vk) : inputVkIsKbm(vk)) {
            if (seen == slot) return vk;
            seen++;
        }
    }
    return 0;
}

void inputSetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot, u32 vk)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS || ck >= CK_TOTAL_COUNT || slot < 0 || slot >= 2) {
        return;
    }
    if (vk != 0 && (isGamepad ? !inputVkIsGamepad(vk) : !inputVkIsKbm(vk))) {
        return;
    }
    vk = inputVkForPad(cidx, vk);
    u32 mine[2] = { 0, 0 };
    s32 nm = 0;
    u32 other[INPUT_MAX_BINDS] = { 0 };
    s32 no = 0;
    for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
        const u32 cur = binds[cidx][ck][i];
        if (!cur) continue;
        if (isGamepad ? inputVkIsGamepad(cur) : inputVkIsKbm(cur)) {
            if (nm < 2) mine[nm++] = cur;
        } else {
            if (no < INPUT_MAX_BINDS) other[no++] = cur;
        }
    }
    if (vk == 0) {
        if (slot < nm) {
            if (slot == 0) {
                mine[0] = (nm > 1) ? mine[1] : 0;
                mine[1] = 0;
            } else {
                mine[1] = 0;
            }
            if (nm > 0) nm--;
        }
    } else {
        // If vk is already in the other slot of this same action, avoid duplicating it
        const s32 otherSlot = 1 - slot;
        if (otherSlot < nm && mine[otherSlot] == vk) {
            mine[otherSlot] = 0;
        }
        mine[slot] = vk;
        if (mine[0] == 0 && mine[1] != 0) {
            mine[0] = mine[1];
            mine[1] = 0;
        }
        nm = (mine[0] != 0 ? 1 : 0) + (mine[1] != 0 ? 1 : 0);
    }
    memset(binds[cidx][ck], 0, sizeof(binds[cidx][ck]));
    s32 out = 0;
    for (s32 i = 0; i < 2 && out < INPUT_MAX_BINDS; ++i) {
        if (mine[i]) binds[cidx][ck][out++] = mine[i];
    }
    for (s32 i = 0; i < no && out < INPUT_MAX_BINDS; ++i) {
        if (other[i]) binds[cidx][ck][out++] = other[i];
    }
}

void inputResetClassBinds(s32 cidx, s32 isGamepad)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS) {
        return;
    }
    if (isGamepad < 0) {
        inputSetDefaultKeyBinds(cidx, 0);
        return;
    }
    u32 saved[CK_TOTAL_COUNT][2];
    memset(saved, 0, sizeof(saved));
    const s32 keepGamepad = !isGamepad;
    for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
        saved[ck][0] = inputGetClassBind(cidx, ck, keepGamepad, 0);
        saved[ck][1] = inputGetClassBind(cidx, ck, keepGamepad, 1);
    }
    inputSetDefaultKeyBinds(cidx, 0);
    for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
        inputSetClassBind(cidx, ck, keepGamepad, 0, 0);
        inputSetClassBind(cidx, ck, keepGamepad, 0, 0);
        if (saved[ck][0]) inputSetClassBind(cidx, ck, keepGamepad, 0, saved[ck][0]);
        if (saved[ck][1]) inputSetClassBind(cidx, ck, keepGamepad, 1, saved[ck][1]);
    }
}

/*
 * The Controls page's Gamepad tab is every pad's, as its look and vibration rows are
 * (inputPadLookSet): a split screen's guests play by the same layout, each on their own pad.
 */
void inputPadSetBindAll(u32 ck, s32 slot, u32 vk)
{
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; ++c) {
        inputSetClassBind(c, ck, 1, slot, vk);
    }
}

void inputPadResetBindsAll(void)
{
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; ++c) {
        inputResetClassBinds(c, 1);
    }
}

void inputPadSetSticksSwappedAll(s32 swapped)
{
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; ++c) {
        inputControllerSetSticksSwapped(c, swapped);
    }
}

void inputPadSetMoveAll(f32 deadzone, f32 scale)
{
    for (s32 c = 0; c < INPUT_MAX_CONTROLLERS; ++c) {
        for (s32 axis = 0; axis < 2; ++axis) {
            inputControllerSetAxisDeadzone(c, 0, axis, deadzone);
            inputControllerSetAxisScale(c, 0, axis, scale);
        }
    }
}

s32 inputCountKeyBinds(s32 cidx, u32 vk, s32 isGamepad, const u32 *actions, s32 actionCount)
{
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS || vk == 0 || !actions || actionCount <= 0) {
        return 0;
    }
    vk = inputVkForPad(cidx, vk);
    s32 count = 0;
    for (s32 a = 0; a < actionCount; ++a) {
        const u32 ck = actions[a];
        if (inputGetClassBind(cidx, ck, isGamepad, 0) == vk ||
            inputGetClassBind(cidx, ck, isGamepad, 1) == vk) {
            count++;
        }
    }
    return count;
}

const char *inputGetKeyDisplayName(s32 vk)
{
    if (vk <= 0 || vk >= VK_TOTAL_COUNT) {
        return "—";
    }
    switch (vk) {
        case VK_MOUSE_LEFT:     return "L-Click";
        case VK_MOUSE_RIGHT:    return "R-Click";
        case VK_MOUSE_MIDDLE:   return "M-Click";
        case VK_MOUSE_X1:       return "Mouse 4";
        case VK_MOUSE_X2:       return "Mouse 5";
        case VK_MOUSE_WHEEL_UP: return "Wheel Up";
        case VK_MOUSE_WHEEL_DN: return "Wheel Dn";
        case VK_SPACE:          return "Space";
        case VK_RETURN:         return "Enter";
        case VK_ESCAPE:         return "Esc";
        case VK_BACKSPACE:      return "Bksp";
        case VK_DELETE:         return "Del";
        case VK_LSHIFT:         return "L-Shift";
        case VK_RSHIFT:         return "R-Shift";
        case VK_LCTRL:          return "L-Ctrl";
        case VK_RCTRL:          return "R-Ctrl";
        case VK_LALT:           return "L-Alt";
        case SDL_SCANCODE_RALT: return "R-Alt";
        case SDL_SCANCODE_TAB:  return "Tab";
        case SDL_SCANCODE_UP:   return "Up";
        case SDL_SCANCODE_DOWN: return "Down";
        case SDL_SCANCODE_LEFT: return "Left";
        case SDL_SCANCODE_RIGHT:return "Right";
        case SDL_SCANCODE_CAPSLOCK: return "Caps";
        case VK_MINUS:          return "-";
        case SDL_SCANCODE_EQUALS: return "=";
        case VK_LEFTBRACKET:    return "[";
        case VK_RIGHTBRACKET:   return "]";
        case VK_SEMICOLON:      return ";";
        case VK_GRAVE:          return "`";
        case VK_COMMA:          return ",";
        case VK_PERIOD:         return ".";
        default: break;
    }
    if (vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN) {
        const u32 btn = (u32)(vk - VK_JOY_BEGIN) % INPUT_MAX_CONTROLLER_BUTTONS;
        /* the pad in hand's own names (a PlayStation's shapes, a Nintendo's
         * shoulders): the Controls pages and every prompt say what is printed on it */
        const s32 family = inputPadFamily();
        if (family == INPUT_PAD_PLAYSTATION) {
            switch (btn) {
                case SDL_CONTROLLER_BUTTON_A:             return "Cross";
                case SDL_CONTROLLER_BUTTON_B:             return "Circle";
                case SDL_CONTROLLER_BUTTON_X:             return "Square";
                case SDL_CONTROLLER_BUTTON_Y:             return "Triangle";
                case SDL_CONTROLLER_BUTTON_BACK:          return "Create";
                case SDL_CONTROLLER_BUTTON_GUIDE:         return "PS";
                case SDL_CONTROLLER_BUTTON_START:         return "Options";
                case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return "L3";
                case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return "R3";
                case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return "L1";
                case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "R1";
                case 30:                                  return "L2";
                case 31:                                  return "R2";
                default: break;
            }
        } else if (family == INPUT_PAD_NINTENDO) {
            switch (btn) {
                case SDL_CONTROLLER_BUTTON_BACK:          return "-";
                case SDL_CONTROLLER_BUTTON_GUIDE:         return "Home";
                case SDL_CONTROLLER_BUTTON_START:         return "+";
                case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return "L";
                case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "R";
                case 30:                                  return "ZL";
                case 31:                                  return "ZR";
                default: break;
            }
        }
        switch (btn) {
            case SDL_CONTROLLER_BUTTON_A:             return "Pad A";
            case SDL_CONTROLLER_BUTTON_B:             return "Pad B";
            case SDL_CONTROLLER_BUTTON_X:             return "Pad X";
            case SDL_CONTROLLER_BUTTON_Y:             return "Pad Y";
            case SDL_CONTROLLER_BUTTON_BACK:          return "Back";
            case SDL_CONTROLLER_BUTTON_GUIDE:         return "Guide";
            case SDL_CONTROLLER_BUTTON_START:         return "Start";
            case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return "L-Stick";
            case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return "R-Stick";
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return "LB";
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB";
            case SDL_CONTROLLER_BUTTON_DPAD_UP:       return "D-Up";
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return "D-Down";
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return "D-Left";
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return "D-Right";
            case 30:                                  return "LT";
            case 31:                                  return "RT";
            default: break;
        }
    }
    return inputGetKeyName(vk);
}

/* ---- The device in hand, for prompts (docs/spectator.md) ---- */

s32 inputLastDevice(void)
{
    return s_promptDevice;
}

/* the pad that pressed last, else player 1's: whose names the prompts use */
s32 inputPadFamily(void)
{
    SDL_GameController *pad = s_promptPad >= 0 ? SDL_GameControllerFromInstanceID(s_promptPad) : NULL;
    if (!pad) pad = pads[0];
    if (!pad) return INPUT_PAD_XBOX;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    switch (SDL_GameControllerGetType(pad)) {
        case SDL_CONTROLLER_TYPE_PS3:
        case SDL_CONTROLLER_TYPE_PS4:
#if SDL_VERSION_ATLEAST(2, 0, 14)
        case SDL_CONTROLLER_TYPE_PS5:
#endif
            return INPUT_PAD_PLAYSTATION;
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
#if SDL_VERSION_ATLEAST(2, 24, 0)
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
#endif
            return INPUT_PAD_NINTENDO;
        default:
            break;
    }
#endif
    return INPUT_PAD_XBOX;
}

/* the first of player 1's binds for ck on the device last used, as printed on
 * it: "Pad A" is "A" here, the device already being a pad */
const char *inputPromptName(u32 ck)
{
    if (ck >= CK_TOTAL_COUNT) return "";
    const s32 wantPad = s_promptDevice == INPUT_DEVICE_PAD;
    for (s32 i = 0; i < INPUT_MAX_BINDS; ++i) {
        const u32 vk = binds[0][ck][i];
        if (!vk) continue;
        const s32 isPad = vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN;
        if (isPad != wantPad) continue;
        const char *name = inputGetKeyDisplayName((s32)vk);
        if (isPad && !strncmp(name, "Pad ", 4)) name += 4;
        return name;
    }
    return "";
}

/*
 * A hint line's keys, named for the input in use (docs/in-game-launcher.md, step 9;
 * GE32 writes "{A}/Enter: Select   Left/Right: Change" in a pad's and a keyboard's
 * words). fmt's tokens:
 *   {A}      choose (a menu: the mouse's click, a finger's tap; in a match, slot >= 0,
 *            the key bound to A)
 *   {B}      back (PREVIOUS)
 *   {START}  START (the folder's START tab: the keyboard's Enter, a finger's tap on it)
 *   {LR}     L and R held (turn a figure, zoom a picture)
 *   {STICK}  move a picture
 *   {ROW}    a watch page's rows up and down, {VAL} its value stepped (mpmenu.c
 *            gevrMenuPagesTick: a headset's sticks, a pad's d-pad and stick, W/S and
 *            the arrows on a keyboard)
 * slot: a match's player (their screen's device: a split screen's are pads), or -1 for
 * the menus at the title (player 1's last device). A headset is its controllers'
 * words. Eight results can be in use at once.
 */
static const char *inputHintWord(const char *token, s32 slot)
{
    static char lr[48];
#if defined(GEVR_FLAT) && !defined(GEVR_HEADLESS)
    s32 device = g_gevrStereo ? -1 : s_promptDevice;
    /* a split screen's other players play with pads; this one's keyboard is player 1's */
    if (device >= 0 && slot > 0) device = INPUT_DEVICE_PAD;
#else
    const s32 device = -1;   /* a headset: its controllers */
#endif
    const s32 family = inputPadFamily();

    if (device == INPUT_DEVICE_KBM) {
        if (!strcmp(token, "A")) {
            const char *k = inputPromptName(CK_A);
            return slot < 0 ? "Click" : k[0] ? k : "Q";
        }
        if (!strcmp(token, "B")) {
            const char *k = inputPromptName(CK_B);
            return k[0] ? k : "E";
        }
        if (!strcmp(token, "START")) return "Enter";
        if (!strcmp(token, "LR")) {
            const char *l = inputPromptName(CK_LTRIG);
            const char *r = inputPromptName(CK_RTRIG);
            snprintf(lr, sizeof(lr), "%s, %s", l[0] ? l : "F", r[0] ? r : "R-Click");
            return lr;
        }
        if (!strcmp(token, "STICK")) return "Arrows";
        if (!strcmp(token, "ROW")) return "W/S";
        if (!strcmp(token, "VAL")) return "Up/Down";
    } else if (device == INPUT_DEVICE_TOUCH) {
        if (!strcmp(token, "A")) return "Tap";
        if (!strcmp(token, "B")) return slot < 0 ? "PREVIOUS" : "B";
        if (!strcmp(token, "START")) return "START";
        if (!strcmp(token, "LR")) return "L, R";
        if (!strcmp(token, "STICK")) return "Drag";
        if (!strcmp(token, "ROW")) return "D-Pad";
        if (!strcmp(token, "VAL")) return "Stick";
    } else if (device == INPUT_DEVICE_PAD) {
        /* SDL's A is the bottom face button: Cross, and a Nintendo pad's B */
        if (!strcmp(token, "A")) return family == INPUT_PAD_PLAYSTATION ? "Cross" : family == INPUT_PAD_NINTENDO ? "B" : "A";
        if (!strcmp(token, "B")) return family == INPUT_PAD_PLAYSTATION ? "Circle" : family == INPUT_PAD_NINTENDO ? "A" : "B";
        if (!strcmp(token, "START")) return family == INPUT_PAD_PLAYSTATION ? "Options" : family == INPUT_PAD_NINTENDO ? "+" : "Start";
        if (!strcmp(token, "LR")) return family == INPUT_PAD_PLAYSTATION ? "L1, R1" : family == INPUT_PAD_NINTENDO ? "L, R" : "LB, RB";
        if (!strcmp(token, "STICK")) return "Stick";
        if (!strcmp(token, "ROW")) return "D-Pad";
        if (!strcmp(token, "VAL")) return "Stick";
    } else {
        /* the headset's controllers: A and B on the right one, Menu on the left */
        if (!strcmp(token, "A")) return "A";
        if (!strcmp(token, "B")) return "B";
        if (!strcmp(token, "START")) return "Menu";
        if (!strcmp(token, "LR")) return "L, R";
        if (!strcmp(token, "STICK")) return "Stick";
        if (!strcmp(token, "ROW")) return "L-Stick";
        if (!strcmp(token, "VAL")) return "R-Stick";
    }
    return NULL;
}

const char *gevrHintKeys(s32 slot, const char *fmt)
{
    static char out[8][128];
    static u32 next;
    char *o = out[next++ & 7];
    size_t n = 0;

    if (!fmt) fmt = "";
    while (*fmt && n + 1 < sizeof(out[0])) {
        const char *close = *fmt == '{' ? strchr(fmt, '}') : NULL;
        if (close && close - fmt < 16) {
            char token[16];
            snprintf(token, sizeof(token), "%.*s", (int)(close - fmt - 1), fmt + 1);
            const char *word = inputHintWord(token, slot);
            if (word) {
                n += (size_t)snprintf(o + n, sizeof(out[0]) - n, "%s", word);
                if (n >= sizeof(out[0])) n = sizeof(out[0]) - 1;
                fmt = close + 1;
                continue;
            }
        }
        o[n++] = *fmt++;
    }
    o[n] = '\0';
    return o;
}

const char *gevrHint(const char *fmt)
{
    return gevrHintKeys(-1, fmt);
}

#ifdef GEVR_FLAT
/* How the flat Diorama's table is worked, for what is in the hands: said as a mission starts in it, or
 * it comes on (owner, 2026-12-23: "Didn't know how to change the height of the diorama"; "what about
 * diorama controls when using gamepad?") */
const char *inputFlatDioHint(void)
{
    static char out[128];
    const s32 device = inputLastDevice();
    if (device == INPUT_DEVICE_TOUCH) return "Hold AIM and drag:\nturn, raise or lower the view";
    if (device == INPUT_DEVICE_PAD) {
        char aim[16], alt[16];
        snprintf(aim, sizeof(aim), "%s", inputPromptName(CK_RTRIG));
        snprintf(alt, sizeof(alt), "%s", inputPromptName(CK_LTRIG));
        if (!aim[0]) snprintf(aim, sizeof(aim), "Aim");
        if (!alt[0]) snprintf(alt, sizeof(alt), "Alt aim");
        snprintf(out, sizeof(out), "%s + right stick: turn, raise, lower\n%s + %s + right stick: zoom\nHold R3: switch view",
                 aim, alt, aim);   /* a HUD message holds 100 letters */
    } else {
        const char *view = inputPromptName(CK_VIEW);
        snprintf(out, sizeof(out), "Shift + mouse: turn, raise, lower\nCtrl + mouse wheel: zoom%s%s%s",
                 view[0] ? "\n" : "", view, view[0] ? ": switch view" : "");
    }
    return out;
}
#endif

/* a spectator's input this frame (gevr_spectator.c): player 1's devices */
void inputSpecRead(GevrSpecInput *in)
{
    static u32 prevHeld;
    u32 held = 0;
    memset(in, 0, sizeof(*in));
    if (inputIsBindingCapture() || inputIsTextInputActive()) {
        prevHeld = 0;
        return;
    }
    for (u32 a = 0; a <= CK_SPEC_FLOOR - CK_SPEC_SELECT; a++) {
        if (inputBindPressed(0, CK_SPEC_SELECT + a)) held |= 1u << a;
    }
    in->held = held;
    in->pressed = held & ~prevHeld;
    prevHeld = held;
#ifdef GEVR_PC_FLAT
    in->pointer = inputMenuPointer(&in->u, &in->v) != 0;
    in->mouseL = (mouseButtons & SDL_BUTTON_LMASK) != 0;
    in->mouseR = (mouseButtons & SDL_BUTTON_RMASK) != 0;
    in->mouseM = (mouseButtons & SDL_BUTTON_MMASK) != 0;
    in->mouseDX = mouseDX;
    in->mouseDY = mouseDY;
    in->wheel = (mouseButtons & WHEEL_UP_MASK) ? 1 : (mouseButtons & WHEEL_DN_MASK) ? -1 : 0;
#endif
    in->pan[0] = (f32)(inputBindPressed(0, CK_C_R) - inputBindPressed(0, CK_C_L));
    in->pan[1] = (f32)(inputBindPressed(0, CK_C_U) - inputBindPressed(0, CK_C_D));
    in->orbit[0] = (f32)(inputBindPressed(0, CK_STICK_XPOS) - inputBindPressed(0, CK_STICK_XNEG));
    in->orbit[1] = (f32)(inputBindPressed(0, CK_STICK_YPOS) - inputBindPressed(0, CK_STICK_YNEG));
    {
        float st[4], tr[2];
        unsigned int b = 0;
        if (inputPadVrState(st, tr, &b)) {
            for (s32 i = 0; i < 2; i++) {
                if (fabsf(st[i]) > fabsf(in->pan[i])) in->pan[i] = st[i];
                if (fabsf(st[2 + i]) > fabsf(in->orbit[i])) in->orbit[i] = st[2 + i];
            }
            in->zoom = (tr[1] > 0.1f ? tr[1] : 0.f) - (tr[0] > 0.1f ? tr[0] : 0.f);
        }
    }
}

const char *inputGetContKeyName(u32 ck)
{
    if (ck >= CK_TOTAL_COUNT) {
        return "";
    }
    return ckNames[ck];
}

s32 inputGetContKeyByName(const char *name)
{
    for (u32 i = 0; i < CK_TOTAL_COUNT; ++i) {
        if (!strcmp(name, ckNames[i])) {
            return i;
        }
    }
    sysLogPrintf(LOG_WARNING, "unknown bind name: `%s`", name);
    return -1;
}

const char *inputGetKeyName(s32 vk)
{
    if (vk < 0 || vk >= VK_TOTAL_COUNT) {
        vk = 0;
    }
    if (!vkNames[vk][0]) {
        snprintf(vkNames[vk], sizeof(vkNames[vk]), "UNKNOWN%d", vk);
    }
    return vkNames[vk];
}

s32 inputGetKeyByName(const char *name)
{
    s32 start = 0;
    s32 end = 0;

    if (!strncmp(name, "JOY", 3) && isdigit(name[3])) {
        const s32 idx = name[3] - '1';
        if (idx >= 0 && idx < INPUT_MAX_CONTROLLERS) {
            start = VK_JOY1_BEGIN + idx * INPUT_MAX_CONTROLLER_BUTTONS;
            end = start + INPUT_MAX_CONTROLLER_BUTTONS;
        }
    } else if (!strncmp(name, "MOUSE", 5)) {
        start = VK_MOUSE_BEGIN;
        end = VK_JOY1_BEGIN;
    } else if (!strncmp(name, "UNKNOWN", 7) && isdigit(name[7])) {
        const s32 key = atoi(name + 7);
        if (key >= 0 && key < VK_TOTAL_COUNT) {
            return key;
        }
    } else {
        end = VK_MOUSE_BEGIN;
    }

    for (s32 i = start; i < end; ++i) {
        if (!strcmp(vkNames[i], name)) {
            return i;
        }
    }

    sysLogPrintf(LOG_WARNING, "unknown key name: `%s`", name);

    return -1;
}

void inputClearLastKey(void)
{
    lastKey = 0;
}

s32 inputGetLastKey(void)
{
    return lastKey;
}

#ifdef GEVR_VISIONOS
extern void vosKeyboardOpen(const char *text, int multiline);   /* port/visionos/VosApp.swift */
extern void vosKeyboardClose(void);
#endif
#ifdef GEVR_WEB
extern void gevrWebKeyboard(int on, const char *text);   /* port/web/web_host.c */
#endif

static s32 s_keyboardShown;

s32 inputKeyboardShown(void)
{
    return s_keyboardShown;
}

void inputKeyboardShow(s32 on, const char *text, s32 multiline)
{
    s_keyboardShown = on;
#ifdef GEVR_VISIONOS
    if (on) vosKeyboardOpen(text ? text : "", multiline);
    else vosKeyboardClose();
#else
    (void)multiline;
    if (on) SDL_StartTextInput();
    else SDL_StopTextInput();
#endif
#ifdef GEVR_WEB
    gevrWebKeyboard(on, text ? text : "");
#endif
}

/* the whole text a keyboard window sent (inputTextReplace), taken by inputTextHandler; that
 * window's thread is not the game's. As long as the longest box it feeds: the Online
 * folder's server address, 127 characters (gevr_online.c ONLINE_ADDRESS_MAX) */
static SDL_mutex *s_textLock;
static char s_textWhole[256];
static s32 s_textWholePending, s_textSubmit;

void inputTextReplace(const char *utf8, s32 submit)
{
    if (!s_textLock) return;
    SDL_LockMutex(s_textLock);
    if (utf8) {
        snprintf(s_textWhole, sizeof(s_textWhole), "%s", utf8);
        s_textWholePending = 1;
    }
    if (submit) s_textSubmit = 1;
    SDL_UnlockMutex(s_textLock);
}

void inputStartTextInput(const char *text)
{
    if (!s_textLock) s_textLock = SDL_CreateMutex();
    SDL_LockMutex(s_textLock);
    s_textWholePending = s_textSubmit = 0;
    SDL_UnlockMutex(s_textLock);
    s_textTail = s_textHead;
    lastKey = 0;
    textInput = 1;
    inputKeyboardShow(1, text, 0);
}

void inputClearLastTextChar(void)
{
    s_textTail = s_textHead;
}

/* the next character typed, 0 when none is waiting */
char inputGetLastTextChar(void)
{
    char c;

    if (s_textTail == s_textHead) return 0;
    c = s_textQueue[s_textTail % INPUT_TEXT_QUEUE];
    s_textTail++;
    return c;
}

static inline s32 filterChar(const char ch)
{
    return isalnum(ch) || ch == ' ' || ch == '?' || ch == '!' || ch == '.';
}

s32 inputTextHandler(char *out, const u32 outSize, s32 *curCol, s32 oskCharsOnly)
{
    const s32 ctrlHeld = inputGetKeyModState() & KM_CTRL;

    if (s_textLock) {   /* a keyboard window's whole text, then its Return */
        s32 submit;
        SDL_LockMutex(s_textLock);
        if (s_textWholePending) {
            s32 n = 0;
            for (const char *c = s_textWhole; *c && n < (s32)outSize - 1; c++) {
                if (oskCharsOnly ? filterChar(*c) : isprint((u8)*c)) out[n++] = *c;
            }
            out[n] = '\0';
            *curCol = n;
            s_textWholePending = 0;
        }
        submit = s_textSubmit;
        s_textSubmit = 0;
        SDL_UnlockMutex(s_textLock);
        if (submit) return out[0] && *curCol ? 1 : -1;
    }

    if (!ctrlHeld) {
        char chr;
        while ((chr = inputGetLastTextChar()) != 0) {
            const s32 valid = oskCharsOnly ? filterChar(chr) : isprint(chr);
            if (valid && *curCol < outSize - 1) {
                out[(*curCol)++] = chr;
                out[*curCol] = '\0';
            }
        }
    } else {
        inputClearLastTextChar();
    }

    const s32 key = inputGetLastKey();
    inputClearLastKey();
    if (ctrlHeld && (key == VK_A + ('v' - 'a'))) {
        // CTRL+V; paste from clipboard
        const char *clip = inputGetClipboard();
        if (clip) {
            const s32 remain = outSize - *curCol - 1;
            inputClearClipboard();
            *curCol += snprintf(out + *curCol, remain, "%s", clip);
            if (*curCol > outSize) {
                *curCol = outSize;
            }
        }
    } else if (key == VK_BACKSPACE) {
        if (*curCol) {
            out[--*curCol] = '\0';
        } else {
            out[0] = '\0';
        }
    } else if (key == VK_RETURN) {
        if (out[0] && *curCol) {
            return 1;
        }
        return -1;   /* nothing typed: done all the same (a phone keyboard's Done) */
    } else if (key == VK_ESCAPE) {
        return -1;
    }

    return 0;
}

void inputClearClipboard(void)
{
    if (clipboardText) {
        SDL_free(clipboardText);
        clipboardText = NULL;
    }
}

/* the system's clipboard gets text (a lobby's code): the browser's on the web, which
 * SDL's does not reach (web_host.c gevrWebCopyText: navigator.clipboard) */
void inputCopyText(const char *text)
{
    const char *testFile = getenv("GEVR_TEST_CLIPBOARD");   /* a test's: the owner's clipboard left alone */

    if (text == NULL || text[0] == 0) return;
    if (testFile != NULL && testFile[0])
    {
        FILE *f = fopen(testFile, "wb");

        if (f != NULL)
        {
            fputs(text, f);
            fclose(f);
        }
        return;
    }
#ifdef GEVR_WEB
    extern void gevrWebCopyText(const char *text);
    gevrWebCopyText(text);
#else
    SDL_SetClipboardText(text);
#endif
}

const char *inputGetClipboard(void)
{
    if (!clipboardText) {
        char *text = SDL_GetClipboardText();
        if (text) {
            clipboardText = text;
            // remove non-printable and multibyte chars
            for (; *text; ++text) {
                if ((u8)*text < 0x20 || (u8)*text >= 0x7F) {
                    *text = '?';
                }
            }
        }
    }
    return clipboardText;
}

void inputStopTextInput(void)
{
    inputKeyboardShow(0, NULL, 0);
    textInput = 0;
}

s32 inputIsTextInputActive(void)
{
    return textInput;
}

s32 inputTextPadDone(void)
{
    static u32 held;
    u32 now = 0;
    u32 pressed;
    s32 i;

    for (i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (pads[i] && (inputPadButton(pads[i], SDL_CONTROLLER_BUTTON_B) ||
                        inputPadButton(pads[i], SDL_CONTROLLER_BUTTON_BACK))) {
            now |= 1U << i;
        }
    }
    pressed = now & ~held;
    held = now;
    return pressed != 0;
}

/* a menu's press is where the pointer is: the free mouse's left button is down, a finger tapped, or
 * a headset's laser (Enter's and a flat game's pad's A are not) */
s32 inputMenuClickHeld(void)
{
#ifdef GEVR_FLAT
    extern int flatTouchMenuPointer(float *fx, float *fy);
    f32 x, y;

    return (!mouseLocked && (mouseButtons & SDL_BUTTON_LMASK) != 0) || flatTouchMenuPointer(&x, &y);
#else
    return 1;
#endif
}

s32 inputTextClick(void)
{
    static s32 held;
    const s32 now = !mouseLocked && (mouseButtons & SDL_BUTTON_LMASK) != 0;
    const s32 pressed = now && !held;

    held = now;
    return pressed;
}

u32 inputGetKeyModState(void)
{
    return SDL_GetModState();
}



void inputSetupVRBindings(s32 cidx) {  // VR
    if (cidx < 0 || cidx >= INPUT_MAX_CONTROLLERS) return;

    inputKeyBind(cidx, CK_A, 0, VK_VR_RIGHT_A);
    inputKeyBind(cidx, CK_B, 0, VK_VR_RIGHT_B);
    //inputKeyBind(cidx, CK_X, 0, VK_VR_RIGHT_B);
    // inputKeyBind(cidx, CK_ZTRIG, 0, VK_VR_RIGHT_TRIGGER);
    inputKeyBind(cidx, CK_START, 0, VK_VR_LEFT_MENU);
    inputKeyBind(cidx, CK_Y, 0, VK_VR_RIGHT_A);
    inputKeyBind(cidx, CK_LTRIG, 0, VK_VR_RIGHT_THUMBSTICK_CLICK);
    inputKeyBind(cidx, CK_DPAD_D, 0, VK_VR_LEFT_THUMBSTICK_CLICK);
}





PD_CONSTRUCTOR static void inputConfigInit(void)
{
    configRegisterInt("Input.MouseEnabled", &mouseEnabled, 0, 1);
    configRegisterInt("Input.MouseLockMode", &mouseLockMode, MLOCK_OFF, MLOCK_AUTO);
    configRegisterFloat("Input.MouseSpeedX", &mouseSensX, -30.f, 30.f);
    configRegisterFloat("Input.MouseSpeedY", &mouseSensY, -30.f, 30.f);
    configRegisterInt("Input.FakeGamepads", &fakeControllers, 0, 4);
    configRegisterInt("Input.FirstGamepadNum", &firstController, 0, 3);
    configRegisterInt("Input.UseHIDAPI", &useHIDAPI, 0, 1);
    configRegisterInt("Input.UseRawInput", &useRawInput, 0, 1);
    configRegisterInt("Input.PadLayout", &padLayout, 0, 1);

    char secname[] = "Input.Player1.Binds";
    char keyname[256] = { 0 };
    for (s32 c = 0; c < MAXCONTROLLERS; ++c) {
        secname[12] = '1' + c;
        secname[13] = '\0';
        configRegisterFloat(strFmt("%s.RumbleScale", secname), &padsCfg[c].rumbleScale, 0.f, 1.f);
        configRegisterInt(strFmt("%s.LStickDeadzoneX", secname), &padsCfg[c].deadzone[0], 0, 32767);
        configRegisterInt(strFmt("%s.LStickDeadzoneY", secname), &padsCfg[c].deadzone[1], 0, 32767);
        configRegisterInt(strFmt("%s.RStickDeadzoneX", secname), &padsCfg[c].deadzone[2], 0, 32767);
        configRegisterInt(strFmt("%s.RStickDeadzoneY", secname), &padsCfg[c].deadzone[3], 0, 32767);
        configRegisterFloat(strFmt("%s.LStickScaleX", secname), &padsCfg[c].sens[0], -10.f, 10.f);
        configRegisterFloat(strFmt("%s.LStickScaleY", secname), &padsCfg[c].sens[1], -10.f, 10.f);
        configRegisterFloat(strFmt("%s.RStickScaleX", secname), &padsCfg[c].sens[2], -10.f, 10.f);
        configRegisterFloat(strFmt("%s.RStickScaleY", secname), &padsCfg[c].sens[3], -10.f, 10.f);
        configRegisterInt(strFmt("%s.StickCButtons", secname), &padsCfg[c].stickCButtons, 0, 1);
        configRegisterInt(strFmt("%s.CancelCButtons", secname), &padsCfg[c].cancelCButtons, 0, 1);
        configRegisterInt(strFmt("%s.SwapSticks", secname), &padsCfg[c].swapSticks, 0, 1);
        configRegisterInt(strFmt("%s.ControllerIndex", secname), &padsCfg[c].deviceIndex, -1, 0x7FFFFFFF);
        secname[13] = '.';
        for (u32 ck = 0; ck < CK_TOTAL_COUNT; ++ck) {
            snprintf(keyname, sizeof(keyname), "%s.%s", secname, inputGetContKeyName(ck));
            configRegisterString(keyname, bindStrs[c][ck], MAX_BIND_STR);
        }
    }
}

/* vr_input.cpp controller_pose: the multiplayer pause menu is up, hold the hands still */
int gevrMpMenuOpen(void)
{
    /*
     * The local player's menu, by slot: g_CurrentPlayer rotates through the
     * other slots' copies during their passes, and read there the hold
     * flickered on and off every frame (user, 2026-09-30).
     */
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    int slot = netIsActive() ? netGetLocalSlot() : -1;
    return slot >= 0 && slot < INPUT_MAX_SLOT_PADS && g_playerPointers[slot] != NULL && g_playerPointers[slot]->mpmenuon;
}

#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR) || defined(GEVR_FLAT)   /* the headset, a phone, a PC window */
int gevrNativePauseOpen(void) {
    if(s_gevrPanel)return 1;   /* the in-game panel, solo or online (F10 / Back / P1 Full Menu) */
    /* GoldenEye's own pause page first, one player online on a flat screen (mpmenu.c
     * gevrPauseFaceUp): its OPTIONS opens this window */
    if (netIsActive() && gevrPauseFaceUp(netGetLocalSlot())) return 0;
    if (netIsActive()) {
        extern int netLocalSlotCount(void);
        /* Online split-screen: START opens GoldenEye's per-viewport translucent
         * watch menu inside only that player's viewport, not the full-screen panel.
         * Horde has no such page (its players have the campaign watch): the first
         * player's START opens this window over the views (input.c above). */
        if (netLocalSlotCount() > 1 && !netHordeActive()) return 0;
    }
    int slot=netIsActive()?netGetLocalSlot():-1;
    /* the game's own screen is up instead, Select Character or Select Stage (mpmenu.c) */
    extern s32 gevrMenuPanelIsOpen(s32 slot);
    /* the pre-match lobby is pages of the folder (gevr_lobby.inc.h): only its Settings and Friends, above */
    if (gevrInMatchLobby()) return 0;
    return bossGetStageNum()!=90 && slot>=0 && slot<INPUT_MAX_SLOT_PADS && g_playerPointers[slot] && g_playerPointers[slot]->mpmenuon
        && !gevrMenuPanelIsOpen(slot);
}
void gevrNativePauseOpenPanel(void) {
    if (!s_gevrPanel) sysLogPrintf(LOG_NOTE, "panel: open (%s)", bossGetStageNum() == 90 ? "Options" : "in a game");
    s_gevrPanel = 1;
    s_gevrPanelPaused = 0;
    int slot = netIsActive() ? netGetLocalSlot() : -1;
    if (slot >= 0 && slot < INPUT_MAX_SLOT_PADS && g_playerPointers[slot]) g_playerPointers[slot]->mpmenuon = 0;
}
void gevrNativePauseResume(void) {
    s_gevrPanel=0;
    int slot=netIsActive()?netGetLocalSlot():-1;
    if(slot>=0 && slot<INPUT_MAX_SLOT_PADS && g_playerPointers[slot])g_playerPointers[slot]->mpmenuon=0;
}
#endif
