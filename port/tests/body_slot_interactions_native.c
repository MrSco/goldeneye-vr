#include <assert.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gevr_bodyslot.h"
#include "gevr_bodyslots.h"
typedef int s32;
typedef float f32;
#define TRUE 1
#define FALSE 0
#define sysLogPrintf(...) ((void)0)
#define GUNLEFT 1
#define GUNRIGHT 0
#define ITEM_UNARMED 0
#define ITEM_FIST 1
#define ITEM_GRENADE 20
#define ITEM_KNIFE 21
#define GUN_ANIM_STATE_IDLE 0
#define GUN_ANIM_STATE_TRIGGER_PRESS 1
#define GUN_ANIM_STATE_GRENADE_RECOVER 2
#define GUN_ANIM_STATE_GRENADE_THROW 3
#define GEVR_ACTION_SLOT_HOVER 1004
#define GEVR_ACTION_SLOT_TAKE 1005
#define GEVR_ACTION_SLOT_DENY 1006
#define GEVR_ACTION_SLOT_STEP 1007
#define BS_SETTLE_SPEED 0.35f
#define BT_DWELL 0
#define GEVR_GRIP_PEND_POLLS 30
typedef struct coord3d { union { struct { float x, y, z; }; float f[3]; }; } coord3d;
#define GEVR_UNITS_PER_METRE 100.0f
#define GEVR_GESTURE_FINGERS_CM 6.0f
static float D_800364CC = 1.0f;
static int g_ClockTimer = 1;
static int s_gevrHordeBHeld, hordeHolds; /* gevrGripGestureTick feeds every tick to the Horde purchase hold */
void gevrHordeHoldInput(int channel, int pressed, int held, const float *hand, unsigned ticks)
{ (void)channel; (void)pressed; (void)held; (void)hand; (void)ticks; hordeHolds++; }
static int gevrGripAxesRaw(int ctrl, float at[3], float right[3], float up[3], float back[3])
{ (void)ctrl; (void)at; (void)right; (void)up; (void)back; return 0; }
static int gevrHordeGripWorld(const float p[3], coord3d *world) { (void)p; (void)world; return 0; }
struct hand { int weapon_ammo_in_magazine, weapon_action_state, item; };
struct Player { int bonddead, watch_animation_state, mpmenuon; struct hand hands[2]; } player;
static struct Player *g_CurrentPlayer = &player;
typedef struct { int slot, pick, gripHeld, quiet, n, choices[24], steps, throwReady, looking; float ms, lookMs, settledMs; GevrBodyStick stick; } GevrBodyHand;
static GevrBodyHand s_bodyHand[2];
static GevrBodyMru s_bodyMru[GEVR_BODY_SLOTS];
static int s_bodyLive = 1, VrGestureGripUse, VrGestureMineGrab, VrForcePull;
void gevrPullGripLetGo(int ctrl) { (void)ctrl; }   /* gevr_forcepull.c */
void gevrPullGripInput(int ctrl, int held) { (void)ctrl; (void)held; }   /* gevr_forcepull.c: the catch's grip */
int gevrPullClaimsPress(int ctrl) { (void)ctrl; return 0; }   /* gevr_forcepull.c: no pull in flight */
void gevrPullTick(void) {}
static int gevrGunFitActive, s_bodyWheelCtrl=-1, s_bodySticksCaptured;
int VrMotionThrowing = 1, g_gevrStereo = 1;
static int g_PlayerIsInTank, s_gevrGripGesture[2], s_gevrGripPendAge[2];
static int s_gevrModGripHeld[2], s_gevrModGripDown[2], s_gevrModGripUp[2];   /* bondview2.c's, beside them */
static float s_bodyTune[] = {350};
float vr_ctrl_velocity_play[2][3], vr_head_velocity_play[3], vr_ctrl_quat_play[2][4];
float VrMotionThrowPitch, VrMotionThrowGazeAssist, VrMotionThrowStrength;
int g_gevrMotionThrowActive[2];
struct coord3d g_gevrMotionThrowVel[2];
static int s_gevrThrowWindup[2], s_gevrGripArmed[2], s_gevrThrowSpent[2], s_gevrTrackingLostFrames[2];
static float s_gevrGripPeak[2];
#include "gevr_throw.h"
static GevrThrowHistory s_gevrThrowHist[2];
static unsigned long long s_gevrThrowT0[2];
static unsigned long long sysGetMicroseconds(void) { return 0; }
static int changes, throws, steps, pressDecisions, lastChoice;
static float squeeze[2];
static int online, localSlot, currentSlot;
static int netIsActive(void) { return online; }
static int netGetLocalSlot(void) { return localSlot; }
static int get_cur_playernum(void) { return currentSlot; }
static int gevrShotCtrl(int hand) { return hand == GUNRIGHT ? 1 : 0; }
static int getCurrentPlayerWeaponId(int hand) { return player.hands[hand].item; }
static int gevrBodyHandSelected(int hand) { return getCurrentPlayerWeaponId(hand); }
int gevrIsThrowable(int item) { return item == ITEM_GRENADE || item == ITEM_KNIFE; }
static int gevrReloadBeltAtHand(int ctrl) { (void)ctrl; return 0; }
static int beltWanted[2];   /* bondview2.c gevrReloadBeltWanted: the free hand, its gun's magazine out */
static int gevrReloadBeltWanted(int ctrl) { return beltWanted[ctrl]; }
static int getPlayerCount(void) { return 1; }
static int get_scenario(void) { return 0; }
static int bondinvIsAliveWithFlag(void) { return 0; }
static void gevrBodyPickName(int hand, int pick, char *out, int size) { (void)hand; (void)pick; snprintf(out, size, "item"); }
static void gevrBodyBuzz(int ctrl, int event) { (void)ctrl; (void)event; }
static void gunRequestHandWeaponChange(int hand, int pick, int dir) { (void)hand; (void)dir; changes++; lastChoice = pick; }
static int gevrBodyItemKept(int item) { (void)item; return 0; }
static int gevrBodySlotForItem(int item, int hand) { (void)item; (void)hand; return 0; }
int gevrBodySlotsOn(void) { return s_bodyLive; }
static void gevrGestureTuneRead(void) {}
void gevrBodySlotsTick(void) {} /* Test positions and settled times are supplied explicitly. */
float get_analog_value(int ctrl, const char *name) { (void)name; return squeeze[ctrl]; }
int gevrDualWielding(void) { return 1; }
int vr_haptics_ready(void) { return 0; }
int vr_mr_wants_third_person(void) { return 0; }   /* Mixed Reality's diorama: not in these tests */
int trigger_haptic_vibration_c(int ctrl, float a, float d) { (void)ctrl; (void)a; (void)d; return 0; }
void generate_player_thrown_grenade(int hand) { (void)hand; }
void generate_player_thrown_knife(int hand) { (void)hand; }
void generate_player_thrown_object(int hand) { (void)hand; }
int gevrBodySlotGrip(int ctrl);
static int gevrGripGestureTry(int ctrl) { pressDecisions++; return gevrBodySlotGrip(ctrl); }
/* a mod's grip and release (gevr_modapi.c), as the tick tells them */
static char modEvents[512];
static void modEvent(const char *fmt, int a, int b, int c)
{
    const size_t n = strlen(modEvents);
    snprintf(modEvents + n, sizeof(modEvents) - n, fmt, a, b, c);
}
void gevrModApiGrip(int ctrl, int anchor, int taken) { modEvent("grip %d %d %d;", ctrl, anchor, taken); }
void gevrModApiRelease(int ctrl, int anchor) { modEvent("release %d %d;", ctrl, anchor, 0); }
int gevrBodySlotHover(int ctrl) { return s_bodyLive ? s_bodyHand[ctrl].slot : -1; }
static int stereoplay = 1, fitting, grips[2], gripWas[2], gripTaken[2], VrSwapJoysticks;
typedef struct { float x, y; } XrVector2f;
static XrVector2f left, right;
static float dt = 16;
#define L_CBUTTONS 1
#define R_CBUTTONS 2
#define U_CBUTTONS 4
#define D_CBUTTONS 8
static struct TestPad { int button; } pad;
static struct TestPad *npad = &pad;
/* PRODUCTION */
static void frame(int ctrl, float value) {
    squeeze[ctrl] = value;
    grips[ctrl] = value >= 0.5f;
    poll();
}
static void reset(int item) {
    memset(&player, 0, sizeof(player));
    memset(s_bodyHand, 0, sizeof(s_bodyHand));
    memset(s_gevrGripGesture, 0, sizeof(s_gevrGripGesture));
    memset(s_gevrModGripHeld, 0, sizeof(s_gevrModGripHeld));
    memset(s_gevrModGripDown, 0, sizeof(s_gevrModGripDown));
    memset(s_gevrModGripUp, 0, sizeof(s_gevrModGripUp));
    memset(gripWas, 0, sizeof(gripWas)); memset(grips, 0, sizeof(grips)); memset(squeeze, 0, sizeof(squeeze));
    memset(s_gevrThrowWindup, 0, sizeof(s_gevrThrowWindup)); memset(s_gevrGripArmed, 0, sizeof(s_gevrGripArmed));
    memset(s_gevrThrowSpent, 0, sizeof(s_gevrThrowSpent));
    s_bodyHand[0].slot = s_bodyHand[1].slot = -1;
    s_bodyWheelCtrl=-1; s_bodySticksCaptured=gevrGunFitActive=0;
    for(int c=0;c<2;c++) { s_bodyHand[c].n=3; s_bodyHand[c].pick=7;
        for(int i=0;i<3;i++) s_bodyHand[c].choices[i]=7+i; }
    changes = throws = pressDecisions = 0;
    VrMotionThrowing = s_bodyLive = 1;
    for (int hand = 0; hand < 2; hand++) { player.hands[hand].item = item; player.hands[hand].weapon_ammo_in_magazine = 5; }
}
int main(void) {
    for (int ctrl = 0; ctrl < 2; ctrl++) {
        int hand = ctrl ? GUNRIGHT : GUNLEFT;
        for (int item = ITEM_GRENADE; item <= ITEM_KNIFE; item++) {
            reset(item);
            /* Press away from a slot: wait for arbitration before winding up. */
            frame(ctrl, 0.9f); gevrMotionThrowTick(hand);
            assert(!s_gevrThrowWindup[hand]);
            gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(s_gevrThrowWindup[hand] && changes == 0);
            /* Passing/pausing at the shoulder during the same squeeze cannot grab. */
            s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 7; s_bodyHand[ctrl].settledMs = 1000;
            frame(ctrl, 0.4f); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(throws == 1 && changes == 0 && pressDecisions == 1);
            frame(ctrl, 0.9f); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(throws == 1 && changes == 0 && !s_gevrThrowWindup[hand]);
            frame(ctrl, 0); gevrMotionThrowTick(hand);
            /* Now release fully, settle and squeeze: just one weapon change. */
            frame(ctrl, 0.9f); gevrMotionThrowTick(hand); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(changes == 1 && lastChoice == 7 && throws == 1);
            frame(ctrl, 0.4f); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            frame(ctrl, 0.9f); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(changes == 1 && throws == 1 && gevrBodySlotHoldsGrip(ctrl));
            frame(ctrl, 0); assert(!gevrBodySlotHoldsGrip(ctrl));
            /* An insufficient pause at the shoulder still chooses throwing. */
            reset(item); s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 7; s_bodyHand[ctrl].settledMs = 349;
            frame(ctrl, 0.9f); gevrGripGestureTick(); gevrMotionThrowTick(hand);
            assert(changes == 0 && s_gevrThrowWindup[hand]);
        }
        /* Guns/gadgets need no pause, nor do throwables with motion throwing off. */
        for (int item = 7; item <= 8; item++) {
            reset(item); s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 9;
            frame(ctrl, 0.9f); gevrGripGestureTick(); assert(changes == 1);
        }
        reset(ITEM_GRENADE); VrMotionThrowing = 0;
        s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 9;
        frame(ctrl, 0.9f); gevrGripGestureTick(); assert(changes == 1);
    }
    /* Hand reload (user, 2026-11-21: "you can end up grabbing a pistol instead of the
     * magazine"): with its gun's magazine out the free hand's grip at a hip or the belt
     * is the magazine's, never a holster's; the shoulders and the chest are as ever. */
    for (int ctrl = 0; ctrl < 2; ctrl++) {
        static const int hips[] = { GEVR_BS_HIP_GUN, GEVR_BS_HIP_OFF, GEVR_BS_BELT };
        for (unsigned n = 0; n < sizeof(hips) / sizeof(hips[0]); n++) {
            reset(7); VrMotionThrowing = 0;
            s_bodyHand[ctrl].slot = hips[n]; s_bodyHand[ctrl].pick = 9; s_bodyHand[ctrl].ms = 1000;
            beltWanted[ctrl] = 1;
            assert(!gevrBodySlotGrip(ctrl) && changes == 0);
            beltWanted[ctrl] = 0; beltWanted[1 - ctrl] = 1;   /* the other hand's reload is no bar */
            assert(gevrBodySlotGrip(ctrl) && changes == 1);
            beltWanted[1 - ctrl] = 0;
        }
        reset(7); VrMotionThrowing = 0;
        s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 9; s_bodyHand[ctrl].ms = 1000;
        beltWanted[ctrl] = 1;
        assert(gevrBodySlotGrip(ctrl) && changes == 1);
        beltWanted[ctrl] = 0;
    }
    /* A mod's grip and release (gevr_modapi.c): told on the game tick, not
     * the pad's poll, once the press is decided; with the slot the hand is
     * in and whether one of the game's grips took it; never on another
     * player's pass, which leaves them for the local one's. */
    for (int ctrl = 0; ctrl < 2; ctrl++) {
        char want[128];

        reset(7); VrMotionThrowing = 0; modEvents[0] = 0;
        s_bodyHand[ctrl].slot = GEVR_BS_BACK_GUN; s_bodyHand[ctrl].pick = 9;
        frame(ctrl, 0.9f); assert(!modEvents[0]);
        gevrGripGestureTick();
        snprintf(want, sizeof(want), "grip %d %d 1;", ctrl, GEVR_BS_BACK_GUN);
        assert(!strcmp(modEvents, want) && changes == 1);
        int taken;
        assert(gevrModGameGrip(1 - ctrl, &taken) && taken);
        assert(!gevrModGameGrip(ctrl, &taken) && !taken);
        modEvents[0] = 0; frame(ctrl, 0.9f); gevrGripGestureTick(); assert(!modEvents[0]);
        frame(ctrl, 0); gevrGripGestureTick();
        assert(!gevrModGameGrip(1 - ctrl, &taken) && !taken);
        snprintf(want, sizeof(want), "release %d %d;", ctrl, GEVR_BS_BACK_GUN);
        assert(!strcmp(modEvents, want));
        /* a tap between two ticks, away from the slots: a grip nothing took, then its release */
        reset(7); VrMotionThrowing = 0; modEvents[0] = 0;
        frame(ctrl, 0.9f); frame(ctrl, 0); gevrGripGestureTick();
        snprintf(want, sizeof(want), "grip %d -1 0;release %d -1;", ctrl, ctrl);
        assert(!strcmp(modEvents, want));
        /* let go and squeezed again between two ticks: the release, then the new grip */
        reset(7); VrMotionThrowing = 0;
        frame(ctrl, 0.9f); gevrGripGestureTick(); modEvents[0] = 0;
        frame(ctrl, 0); frame(ctrl, 0.9f); gevrGripGestureTick();
        snprintf(want, sizeof(want), "release %d -1;grip %d -1 0;", ctrl, ctrl);
        assert(!strcmp(modEvents, want));
        /* online, another player's pass: nothing, kept for the local player's */
        reset(7); VrMotionThrowing = 0; modEvents[0] = 0;
        online = 1; localSlot = 0; currentSlot = 1;
        frame(ctrl, 0.9f); gevrGripGestureTick(); assert(!modEvents[0]);
        currentSlot = 0; gevrGripGestureTick();
        snprintf(want, sizeof(want), "grip %d -1 0;", ctrl);
        assert(!strcmp(modEvents, want));
        online = 0;
    }
    /* The actual poll: a hand hanging in a slot that isn't looked at leaves
     * the sticks, A/X and the wheel alone; the looked-at slot's wheel captures
     * all four axes, even before pointing, and its own stick points round it. */
    for (VrSwapJoysticks = 0; VrSwapJoysticks < 2; VrSwapJoysticks++) {
        for (int ctrl = 0; ctrl < 2; ctrl++) {
            GevrBodySlotWheel info;
            reset(7); steps = 0; s_bodyHand[ctrl].slot = GEVR_BS_HIP_GUN; s_bodyHand[ctrl].ms = 1000;
            left = right = (XrVector2f){0, 0}; sticks();
            XrVector2f *own = ((ctrl == 0) == (VrSwapJoysticks == 0)) ? &left : &right;
            XrVector2f *other = own == &left ? &right : &left;
            *own = (XrVector2f){0,0.9f}; *other = (XrVector2f){0.6f,0}; pad.button=15; sticks();
            assert(own->y==0.9f && other->x==0.6f && pad.button==15 && s_bodyHand[ctrl].steps==0);
            assert(!gevrBodySlotButton(ctrl) && !gevrBodySlotWheelInfo(&info) && s_bodyHand[ctrl].pick==7);
            s_bodyHand[ctrl].lookMs = 149; sticks(); assert(own->y==0.9f && !gevrBodySlotWheelInfo(&info));
            /* Looked at: pushed since before the wheel, so captured but not pointing. */
            s_bodyHand[ctrl].lookMs = 150;
            *own = (XrVector2f){0,0.9f}; *other = (XrVector2f){0.6f,0}; pad.button=15; sticks();
            assert(own->y==0 && other->x==0 && pad.button==0 && s_bodyHand[ctrl].steps==0);
            *own = (XrVector2f){0,0}; sticks();
            /* Three choices clockwise from up: 7 up, 8 lower right, 9 lower left. */
            *own = (XrVector2f){0.8f, -0.5f}; *other = (XrVector2f){0.1f, 0.9f}; sticks();
            assert(s_bodyHand[ctrl].steps==1 && s_bodyHand[ctrl].pick==8 && own->x==0 && own->y==0 && other->y==0);
            *own = (XrVector2f){-0.8f, -0.5f}; sticks(); assert(s_bodyHand[ctrl].steps==2 && s_bodyHand[ctrl].pick==9);
            *own = (XrVector2f){-0.1f, -0.2f}; sticks(); assert(s_bodyHand[ctrl].pick==9);   /* let go: it stays */
            *own = (XrVector2f){0.05f, 0.9f}; sticks(); assert(s_bodyHand[ctrl].steps==3 && s_bodyHand[ctrl].pick==7);
            s_bodyHand[ctrl].slot = -1; *own = (XrVector2f){0, 0.8f}; sticks(); assert(own->y == 0);
            *own=(XrVector2f){0,0}; *other=(XrVector2f){0,0.9f}; sticks(); assert(other->y==0);
            *own=(XrVector2f){0,0}; *other=(XrVector2f){0.2f,0}; sticks(); assert(other->x==0);
            *own = (XrVector2f){0, 0}; sticks();
            *own = (XrVector2f){0, 0.8f}; sticks(); assert(own->y == 0.8f);
            s_bodyHand[ctrl].slot=GEVR_BS_BELT; s_bodyHand[ctrl].pick=8; s_bodyHand[ctrl].lookMs=149;
            assert(!gevrBodySlotWheelInfo(&info));
            s_bodyHand[ctrl].lookMs=150; assert(gevrBodySlotWheelInfo(&info));
            assert(info.ctrl==ctrl && info.category==GEVR_BODY_CAT_GADGETS && info.count==3 && info.index==1 && info.items[1]==8);
            gevrBodySlotButton(ctrl); assert(s_bodyHand[ctrl].pick==9);
            assert(gevrBodySlotWheelInfo(&info) && info.index==2 && info.items[2]==9);
            online=1; currentSlot=1; localSlot=0; assert(!gevrBodySlotWheelInfo(&info)); online=currentSlot=0;
            gevrGunFitActive=1; assert(!gevrBodySlotWheelInfo(&info)); gevrGunFitActive=0;
            s_bodyHand[ctrl].slot=-1; assert(!gevrBodySlotWheelInfo(&info));
            /* A disabled slot system leaves ordinary movement available. */
            s_bodyLive=0; left=(XrVector2f){0.7f,0.7f}; right=(XrVector2f){0.8f,0}; sticks();
            assert(left.x==0.7f && left.y==0.7f && right.x==0.8f);
        }
    }
    puts("PASS: body-slot grip ownership, throwable-only pause, partial release, looked-at wheel, pointing and stick capture; "
         "a mod's grip and release on the tick");
    return 0;
}
