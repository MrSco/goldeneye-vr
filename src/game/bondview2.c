#ifdef GEVR
#include "net_game.h"
#include "net_coop.h"
#include "net_horde.h"
static int s_gevrHordeBHeld;
#include "gevr_hud_geometry.h"
#include "gevr_reload_input.h"
#include "gevr_hand_reload.h"
#include "gevr_bodyslots.h"
#include "gevr_gexweapon.h"
#include "gevr_gexgrip.h"
#include "gevr_watch_status.h"
#include "../../port/vr/gevr_pause_menu.h"
#include "gevr_scope.h"
#include "gevr_surface_probe.h"
#include "gevr_surface_math.h"
#include "gevr_locomotion.h"
#include "gevr_frame_timing.h"
#include "gevr_collision_slide.h"
#include "gevr_camera_collision.h"
#include "gevr_romlayout.h"
#include "gevr_dam_boat.h"
#include "gevr_throw.h"
#endif
#include <ultra64.h>
#ifdef GEVR
#include "gevr_ragdoll.h"
#include "system.h"
static u32 g_gevrTeleportEpoch; /* bumped by gevrNotifyTeleport (chrai.c) */
void gevrNotifyTeleport(void) { g_gevrTeleportEpoch++; gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TELEPORT); }
extern s32 gevrCrouchToggled(void); // port/src/input.c
#endif
#include <math.h>
#include <bondtypes.h>
#include <boss.h>
#include <fr.h>
#include <joy.h>
#include <music.h>
#include <snd.h>
#include <str.h>
#include <options.h>
#ifdef GEVR
#include "hudaspect.h"   /* Screen shape 16:9: HUD anchors (gepc-ref D335) */
#include "gevr_textflow.h"   /* the top message's hanging-indent wrap (#392) */
#endif
#include "bg.h"
#include "bgfog.h"
#include "bgroomtrans.h"
#include "blood_animation.h"
#include "bondhead.h"
#include "bondinv.h"
#include "bondview.h"
#include "chr.h"
#include "chr_b.h"
#include "chraction.h"
#include "chrai.h"
#include "debugmenu_handler.h"
#include "explosion.h"
#include "file.h"
#include "frametiming.h"
#include "front.h"
#include "glass.h"
#include "gun.h"
#include "initanitable.h"
#include "language.h"
#include "loadobjectmodel.h"
#include "lv.h"
#include "math_atan2f.h"
#include "matrixmath.h"
#include "model.h"
#include "mp_music.h"
#include "mpmenu.h"
#include "objecthandler.h"
#include "objective_status.h"
#include "os_extension.h"
#include "player.h"
#include "propobj.h"
#include "quaternion.h"
#include "random.h"
#include "stan.h"
#include "stanintersection.h"
#include "textrelated.h"

#ifdef GEVR
extern bool netIsActive(void);
extern int netGetLocalSlot(void);
extern void netSendRespawnEvent(u8 pad_index, f32 theta);
#endif

#ifdef VERSION_EU

    #define BONDVIEW_AUTOAIM_TIME 0x19 /* 25 */

    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_A 0x1a
    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_B 0x19
    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_C 0x64

    #define BONDVIEW_UPPER_TEXT_TIMER_A 0x33
    #define BONDVIEW_UPPER_TEXT_TIMER_B 0x32
    #define BONDVIEW_UPPER_TEXT_TIMER_C 0xc8

    #define EU_CAMERA_8003642C_ASPECT 1.19047617912f

#else

    #define BONDVIEW_AUTOAIM_TIME 0x1e /* 30 */

    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_A 0x1f
    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_B 0x1e
    #define BONDVIEW_INTRO_CAMERA_BONDMESSCNT_C 0x78

    #define BONDVIEW_UPPER_TEXT_TIMER_A 0x3d
    #define BONDVIEW_UPPER_TEXT_TIMER_B 0x3c
    #define BONDVIEW_UPPER_TEXT_TIMER_C 0xf0

#endif

/*cannonically these are both*/
#define BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH 0x97
#define BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH 0x65
/*these*/
#define MAXTALKMESSLEN 150
#define MAXMESSAGELEN 100



#if defined(VERSION_US)
    #define BONDVIEW_2ND_FONTTABLE(_param) copy_2ndfonttable
    #define BONDVIEW_1ST_FONTTABLE(_param) copy_1stfonttable
#elif defined(VERSION_JP) || defined(VERSION_EU)
    #define BONDVIEW_2ND_FONTTABLE(_param) dword_CODE_bss_jp80079CEC[_param]
    #define BONDVIEW_1ST_FONTTABLE(_param) dword_CODE_bss_jp80079Cd8[_param]
#endif


#if defined(VERSION_US) || defined(VERSION_JP)
    #define BONDVIEW_VIEW_TOP_OFFSET_1 0x0C
    #define BONDVIEW_VIEW_TOP_OFFSET_2 0x28
    #define BONDVIEW_VIEW_TOP_OFFSET_3 0x10
#elif defined(VERSION_EU)
    #define BONDVIEW_VIEW_TOP_OFFSET_1 0x16
    #define BONDVIEW_VIEW_TOP_OFFSET_2 0x32
    #define BONDVIEW_VIEW_TOP_OFFSET_3 0x14
#endif


#if defined(VERSION_EU)
    #define TANKUPDATEROTATION_SCALE 0.904799997807f
    #define TANKTURRETVERTICALANGLERELATED_SCALE 0.928399980068f
    #define TANK_UNKD0_SCALE 0.79960000515f
    #define CHR_OBJ_ACCEL_SPEED_FACTOR 0.6f
    #define CHR_OBJ_MAXSPEED 6.0f
    #define MAX_SPEED_FACTOR 0.8f
    #define TANK_DAMAGE_PENTALTY_TICKS 75

    #define TANK_VERT_ANGLE_FACTOR 0.0716000199318f
    #define TANK_VERT_ANGLE_RAD_FACTOR 0.0952f

    #define MAX_AIMLOCK_SPEED_DEFAULT 0.8344f

    #define THREE_SECOND_TICKS 150
    #define PLAYER_TICKEXPLODE_FACTOR 12

    #define CLIPPING_CLOCK_FACTOR 0.765100002289f
    #define CLIPPING_FIELD88_FACTOR 0.234899997711f
    #define CLIPPING_FIELD8C_VALUE 12
    #define CLIPPING_FIELD90_VALUE -5.625f
#else
    #define TANKUPDATEROTATION_SCALE 0.92f
    #define TANKTURRETVERTICALANGLERELATED_SCALE 0.94f
    #define TANK_UNKD0_SCALE 0.83f
    #define CHR_OBJ_ACCEL_SPEED_FACTOR 0.5f
    #define CHR_OBJ_MAXSPEED 5.0f
    #define MAX_SPEED_FACTOR 0.8f
    #define TANK_DAMAGE_PENTALTY_TICKS 90

    #define TANK_VERT_ANGLE_FACTOR 0.0600000023842f
    #define TANK_VERT_ANGLE_RAD_FACTOR 0.0799999833107f
    #define MAX_AIMLOCK_SPEED_DEFAULT 0.86f

    #define THREE_SECOND_TICKS 180
    #define PLAYER_TICKEXPLODE_FACTOR 15

    #define CLIPPING_CLOCK_FACTOR 0.8f
    #define CLIPPING_FIELD88_FACTOR 0.19999999f
    #define CLIPPING_FIELD8C_VALUE 15
    #define CLIPPING_FIELD90_VALUE -4.5f
#endif

#define FULL_CROUCH_OFFSET -100.0f

#define SPEED_REGULAR_MAX  1.0f
#define SPEED_RUN_MAX      1.25f
#define SPEED_TICK_ADJUST  0.01f
#define TANK_MAX_SPEED     15.0f
#ifdef GEVR
/*
 * Goldfinger drives a tank record whose model is not PtankZ as a car (its
 * code at 0x8005C550, entered from 7F082ADC): no shells, no start or crush
 * sound, engine sound 63, top speed 20.0 and acceleration offset 0.75 for the
 * tank's 15.0 and 0.5 (deceleration keeps 0.5). Making room for that, it also
 * dropped the digital step-back reverse (7F082F60), for tanks too.
 */
static s32 s_gevrDrivingCar;
#define GEVR_VEHICLE_MAX_SPEED (s_gevrDrivingCar ? 20.0f : TANK_MAX_SPEED)
#define GEVR_VEHICLE_ACCEL     (s_gevrDrivingCar ? 0.75f : 0.5f)
#define GEVR_VEHICLE_SFX(tank, car) (s_gevrDrivingCar ? (car) : (tank))
#endif


#define FLOAT_TEN_A 10.0f
#define FLOAT_TEN_B 10.00f

#include "bondview_internal.h"

#define a8s "%8s"
#define aX4_0f "x %4.0f"
#define aY4_0f "y %4.0f"
#define aZ4_0f "z %4.0f"
#define aS3d "%s %3d"


#ifdef GEVR
/*
 * True stereo gameplay.
 *
 * Ported from Perfect Dark VR (github.com/Alex-LeTux/perfect_dark_VR, branch
 * port): its renderer, vendored in port/fast3d and port/vr, draws the game once
 * through GL_OVR_multiview2 and shears clip space per eye in the vertex shader,
 * so the game only has to build one centre-eye camera from the headset. PD does
 * that in bondwalk.c: vr_player_rot() rotates the look/up vectors by the head
 * quaternion and then by the stick-turn yaw (joy_for_vr), writes vv_theta from
 * the result, and pdmain.c hands XrFov/XrAspect to the projection. The same
 * steps are done here at GoldenEye's equivalents: bondviewApplyVertaTheta (PD's
 * bmoveUpdateVerta), the camera vectors handed to bondviewUpdateCameraMatrices,
 * and viSetupCurrentPlayerView (fr.c).
 *
 * When to use it follows GEVR PC (docs/20-gating.md, geVrWorldCamera): only in
 * ordinary first-person play. Intro, swirl, death and ending cameras, the
 * watch, the title and multiplayer render as before onto the virtual screen,
 * and switching either way recentres (GEVR's PLAY_AUTORECENTER; PD recentres
 * on playerEndCutscene).
 *
 * Not yet: head translation (PD walks the body after the head with collision;
 * GEVR ships HEAD_TRANSLATE=0), controller aim, the HUD on a quad layer.
 */
/*
 * World units per metre: Bond's eye is 175 units up and a guard 185 tall, so a
 * unit is about a centimetre (GEVR PC docs/16, GETV_XR_UNITS_PER_M=100). The
 * eye separation is applied in VIEW space, though, and bondviewUpdateCameraMatrices
 * builds view space as (pos - origin) * D_800364CC, the level's visibility scale
 * (0.2 on the Dam, 1.0 on Cradle; bg.c levelinfotable). Taking the world number
 * alone gave a Dam eye separation five times too wide: the "toy model" GEVR's
 * wearer measured and walked down to 12-25 (docs/159).
 */
#define GEVR_UNITS_PER_METRE 100.0f
extern f32 D_800364CC;
/* smooth turning per 60 Hz tick: PD VR_JOY_TURN_SPEED is 120 deg/s, now the
 * player's SmoothTurnSpeed (GEVR PC vr443's turn speed) */
#define GEVR_TURN_DEG_PER_TICK ((f32) VrSmoothTurnSpeed / 60.0f)

extern int gevrVrScreenMode;             /* gfx_pc.cpp: the frame goes to the virtual screen */
extern int VrPlayMode;                   /* vr_settings: 1 = stereo gameplay */
extern float VrUseSnapTurn;              /* vr_settings: snap angle, 0 = smooth */
extern int VrMovementSpeed;
extern int VrSmoothTurnSpeed;            /* vr_settings: smooth turning, degrees per second */
extern int gevrVrReady(void);            /* vr_openxr.cpp */
extern void gevrVrHeadQuat(float out[4]);
extern void gevrVrSetWorldScale(float unitsPerMetre);
extern void vr_align_with_game_angle(float target_game_angle);
extern void vr_screen_recenter(void);
extern void vr_screen_recenter_unless_in_view(float maxDeg); /* vr_openxr.cpp: the watch opens (#385) */
extern float gevrVrTurnAxis(void);       /* input.c: right stick X, dead-zoned */
extern s32 gevrVrTakeRecenter(void);     /* input.c: both stick clicks */
extern int vr_mr_diorama_active(void);   /* vr_mr.cpp: the mixed reality Diorama is on */
extern void gevrVrSnapshotCameraPose(void); /* vr_openxr.cpp */
/* gevr_thirdperson.c: third person in the flat-screen mode (#230) */
extern void gevrTpCamera(coord3d *campos, const coord3d *look, const coord3d *up);
extern void gevrTpCameraModeChanging(s32 mode);
extern s32 gevrTpDrawsOwnBody(s32 playernum);
extern s32 gevrTpPlayerHasBody(void);
extern s32 gevrTpHidesGun(void);
extern s32 g_gevrTpBodyBuild;
extern void gevrVrHeadPosCm(float out[3]);   /* vr_openxr.cpp */
extern int gevrVrGripPose(int hand, float pos[3], float quat[4]); /* vr_input.cpp */
/* the same, as it was when this frame's camera pose was taken */
extern int gevrVrGripPoseCamera(int hand, float pos[3], float quat[4]);
extern unsigned gevrVrGripSnapshotId(void);
extern int gevrVrGripTracked(int hand);
extern int gevrVrGripUsable(int hand);
extern float VrGunOffX, VrGunOffY, VrGunOffZ;   /* goldeneye-vr.ini grip trim, cm */
extern float VrGexGunOff[3];        /* the same for GoldenEye X's models (GexGunOff) */
extern s32 gevrGexHeld(s32 hand);   /* gun.c: the hand's gun is a GoldenEye X model */
extern int VrNoKnockback, VrNoHitstun, VrDamageFlash;   /* launcher Comfort: being hit in stereo (#95) */

s32 g_gevrStereo;                       /* this frame is drawn in stereo (fr.c, input.c) */
s32 g_gevrFlatScreen = 1;               /* the game is played on a flat screen: no headset, or its screen mode
                                         * (not a pause, a cutscene or a death, which leave stereo for a moment) */
static s32 s_gevrStereoWas;
static f32 s_gevrBaseYaw;                /* degrees: stick turns plus game-side turns */
static f32 s_gevrLastTheta;              /* vv_theta as last written here */
static s32 s_gevrSnapArmed = TRUE;
static s32 s_gevrSnapVignetteHold;       /* game frames the comfort ring stays shut after a snap turn */
#define GEVR_SNAP_VIGNETTE_HOLD 6        /* a tenth of a second at 60 Hz */
static struct coord3d s_gevrCamLook;
static struct coord3d s_gevrCamUp;
static f32 s_gevrMrDioramaPitch = 0.0f;
/* The Diorama's twin stick this tick (owner, 2026-12-01: aiming against the run slowed it):
 * Bond runs where the left stick points at his full forward speed, whatever way the right
 * stick turns him; GoldenEye's own walk is slower backwards (no sprint) and half speed to
 * the side. The body still plays its backpedal and strafe animations. */
static s32 s_gevrDioTwinMove = FALSE;
static f32 s_gevrMrSightTimer   = 0.0f;

int gevrMrDioramaShowSight(void)
{
    return (s_gevrMrSightTimer > 0.0f) ? 1 : 0;
}

/* Bond's gun in the Diorama, world units, from his body's last draw (chr.c) */
static coord3d s_gevrDioMuzzle;
static s32 s_gevrDioMuzzleFrames = 0;   /* frames since it was drawn; stale past 2 */

void gevrMrDioramaSetMuzzle(const coord3d *world)
{
    s_gevrDioMuzzle = *world;
    s_gevrDioMuzzleFrames = 0;
}

/* Perfect Dark's vr_rotate_vector_by_quaternion (bondwalk.c): q * v * q^-1. */
static void gevrRotateByQuat(struct coord3d *v, const f32 q[4])
{
    f32 qx = q[0], qy = q[1], qz = q[2], qw = q[3];
    f32 vx = v->x, vy = v->y, vz = v->z;
    f32 t0 = qw * vx + qy * vz - qz * vy;
    f32 t1 = qw * vy + qz * vx - qx * vz;
    f32 t2 = qw * vz + qx * vy - qy * vx;
    f32 t3 = -qx * vx - qy * vy - qz * vz;

    v->x = t0 * qw - t3 * qx - t1 * qz + t2 * qy;
    v->y = t1 * qw - t3 * qy - t2 * qx + t0 * qz;
    v->z = t2 * qw - t3 * qz - t0 * qy + t1 * qx;
}

static f32 gevrWrapDegrees(f32 a)
{
    while (a < 0.0f) a += 360.0f;
    while (a >= 360.0f) a -= 360.0f;
    return a;
}

/*
 * PD vr_player_rot: look {0,0,1} and up {0,-1,0} through the head, then the
 * body yaw, stored with y negated. The body yaw is kept in vv_theta's own
 * degrees; as a rotation it is the negative angle about +Y (PD's joy
 * quaternion: vr_joyAccum -= turn, vv_theta = -atan2(look.x, look.z)).
 */
static void gevrStereoLook(struct coord3d *look, struct coord3d *up)
{
    f32 head[4];
    f32 body[4];
    f32 half = -s_gevrBaseYaw * (M_PI_F / 180.0f) * 0.5f;

    gevrVrHeadQuat(head);
    body[0] = 0.0f; body[1] = sinf(half); body[2] = 0.0f; body[3] = cosf(half);

    look->x = 0.0f; look->y = 0.0f; look->z = 1.0f;
    up->x = 0.0f; up->y = -1.0f; up->z = 0.0f;
    gevrRotateByQuat(look, head);
    gevrRotateByQuat(up, head);
    gevrRotateByQuat(look, body);
    gevrRotateByQuat(up, body);
    look->y = -look->y;
    up->y = -up->y;
}

/* gevr_avatar.c: the body's heading as others see it. The stick turns the
 * body; the headset's own turn on top of it only turns the head. */
float gevrStereoBaseYaw(void)
{
    return s_gevrBaseYaw;
}

/* Shared with voice: exactly the camera's head + stick/body basis. */
void gevrVoiceListenerBasis(float forward[3], float up[3])
{
    coord3d f, u;
    gevrStereoLook(&f, &u);
    forward[0]=f.x; forward[1]=f.y; forward[2]=f.z;
    up[0]=u.x; up[1]=u.y; up[2]=u.z;
}

/*
 * Head translation, the "walk" half of Perfect Dark VR's vr_player_pos: each
 * tick the body is moved by the physical head's horizontal motion through
 * the game's own collision (bondviewCalcUpdatePlayerCollision, the walk
 * path), so walking round the room walks Bond and walls stop you; PD's rule
 * that a jump over VR_MAX_HEAD_STEP (25 cm) in one tick is a tracking glitch,
 * not a step, is kept. Height is relative: rising or ducking from the height
 * at recentre moves the eye (clamped), which is what crouching physically
 * should do. PD's other half, leaning the view ahead of a blocked body with a
 * line-of-sight probe, is not ported: here the view never leaves the body.
 * World units are centimetres (GEVR PC docs/16), the head is in cm.
 */
#define GEVR_HEAD_MAX_STEP_CM 25.0f
#define GEVR_HEAD_DUCK_MAX_CM 100.0f
#define GEVR_HEAD_RISE_MAX_CM 30.0f

static s32 s_gevrHeadValid;
static f32 s_gevrLastHead[3];
static f32 s_gevrHeadBaseY;
static f32 s_gevrMenuHead[3];
static s32 s_gevrMenuHeadValid;
static struct coord3d s_gevrMenuOffset;
/* Physical displacement is kept out of the delayed locomotion snapshots.
 * Accumulate in world space because smooth turning changes the walk basis. */
static f32 s_gevrPhysicalWalk[3];
static f32 s_gevrPhysicalStep[3];

/* bondview2.c walk path, just before the body's move this tick. */
/*
 * The current player stood at (pos->x, pos->z) on stan, its eye over that
 * floor, every position the walk carries on from moved together, as a
 * respawn moves it (mp_respawn_handler_internal): the collision and the eye
 * (change_player_pos_to_target), the stand height, the previous position,
 * the rooms. The facing is kept.
 */
void bondviewUpdatePlayerRoom(struct player *player);

static void gevrPlaceCurrentPlayer(const coord3d *pos, StandTile *stan)
{
    PropRecord *prop = g_CurrentPlayer->prop;
    f32 floor = bondviewYPositionRelated(stan, pos->x, pos->z);
    f32 angle = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    coord3d at;

    at.x = pos->x;
    at.y = g_CurrentPlayer->eyeheight + floor;
    at.z = pos->z;
    g_CurrentPlayer->field_70 = floor;
    g_CurrentPlayer->stanHeight = floor;
#if defined(VERSION_EU)
    g_CurrentPlayer->field_6C = (f32) (floor / 0.2004f);
#else
    g_CurrentPlayer->field_6C = (f32) (floor / 0.17000002f);
#endif
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &at, stan);
    g_CurrentPlayer->field_488.theta_transform.x = -sinf(angle);
    g_CurrentPlayer->field_488.theta_transform.y = 0.0f;
    g_CurrentPlayer->field_488.theta_transform.z = cosf(angle);
    prop->pos = g_CurrentPlayer->bondprevpos = at;
    prop->stan = stan;
    if (prop->chr != NULL)
    {
        prop->chr->ground = floor;   /* chrDetectRooms boxes the body from it */
    }
#if defined(VERSION_EU)
    g_CurrentPlayer->field_3B8.x = (f32) (g_CurrentPlayer->field_488.pos.x / 0.118799984f);
    g_CurrentPlayer->field_3B8.y = (f32) (g_CurrentPlayer->field_488.pos.y / 0.118799984f);
    g_CurrentPlayer->field_3B8.z = (f32) (g_CurrentPlayer->field_488.pos.z / 0.118799984f);
#else
    g_CurrentPlayer->field_3B8.x = (f32) (g_CurrentPlayer->field_488.pos.x / 0.100000024f);
    g_CurrentPlayer->field_3B8.y = (f32) (g_CurrentPlayer->field_488.pos.y / 0.100000024f);
    g_CurrentPlayer->field_3B8.z = (f32) (g_CurrentPlayer->field_488.pos.z / 0.100000024f);
#endif
    bondviewUpdatePlayerRoom(g_CurrentPlayer);
    gevrNotifyTeleport();
}

/*
 * Co-op (#94): a player joining a mission under way starts beside a
 * teammate, not at the mission's start (net_coop.c, the host's word): a
 * clear spot on the floor the teammate really stands on (found afresh, not
 * the copy's tile), or by a pad in the teammate's room
 * (bondview_r.c gevrSpawnSafeSpot), never in a player or an object.
 * User report 2026-10-18 (v0.5.6): a joiner on Facility, the host in the
 * last room, started outside the level, walked through a wall into that
 * room and stuck in it; resetting did not free them.
 */
s32 gevrCoopPlaceBeside(s32 target)
{
    struct player *them = (target >= 0 && target < 4) ? g_playerPointers[target] : NULL;
    PropRecord *prop = g_CurrentPlayer != NULL ? g_CurrentPlayer->prop : NULL;
    ChrRecord *chr = prop != NULL ? prop->chr : NULL;
    coord3d pos;
    StandTile *stan;
    f32 facing;
    coord3d reserved[MAX_PLAYER_COUNT];
    s32 count = 0, i;
    extern s32 gevrSpawnSafeSpot(coord3d *, StandTile **, f32, const coord3d *, s32);

    if (chr == NULL || them == NULL || them == g_CurrentPlayer || them->prop == NULL)
    {
        return FALSE;
    }
    pos = them->prop->pos;
    /* gevrSpawnSafeSpot finds the floor under them itself; this tile is a hint */
    stan = them->prop->stan;
    facing = them->vv_theta * (M_TAU_F / 360.0f) + M_PI_F;   /* behind them first, then round */
    if (facing >= M_TAU_F)
    {
        facing -= M_TAU_F;
    }
    sub_GAME_7F03D058(prop, FALSE);
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        struct player *other = g_playerPointers[i];
        if (other && other != g_CurrentPlayer && other->prop && !other->bonddead)
            reserved[count++] = other->prop->pos;
    }
    if (!gevrSpawnSafeSpot(&pos, &stan, facing, reserved, count))
    {
        sub_GAME_7F03D058(prop, TRUE);
        return FALSE;
    }
    gevrPlaceCurrentPlayer(&pos, stan);
    sysLogPrintf(LOG_NOTE, "coop: placed beside slot %d at (%.0f %.0f %.0f), room %d", target,
                 prop->pos.x, prop->pos.y, prop->pos.z, stan->room);
    sub_GAME_7F03D058(prop, TRUE);
    return TRUE;
}

/*
 * Teleport locomotion (gevr_teleport.c, docs/teleport.md): how far the
 * current player's body gets walking dist units along the unit direction
 * (dirx, dirz) from where it stands, with where and on which tile that is.
 * Nothing is moved. Each 20 units is the walk's own step
 * (bondviewTryMoveToStan: the line to it and the body's volume there against
 * walls, doors, glass, objects, guards and players, and the low ceilings a
 * crouch is needed for), without the walk's slide along what it meets, so a
 * jump lands only where a straight walk would have brought the player. The
 * steps are shorter than the body is wide: nothing it would not fit through
 * is stepped over.
 */
#define GEVR_TELEPORT_STEP 20.0f

static s32 s_gevrMoveProbe;   /* bondviewTryMoveToStan asked by the probe: its refusals are not logged */

f32 gevrTeleportWalk(f32 dirx, f32 dirz, f32 dist, coord3d *end, StandTile **endstan)
{
    struct player *pl = g_CurrentPlayer;
    const coord3d from = pl->field_488.collision_position;
    StandTile *const fromtile = pl->field_488.current_tile_ptr;
    const s32 autocrouch = pl->autocrouchpos;
    PropRecord *const tank = g_WorldTankProp;
    f32 reached = 0.0f;
    f32 floor0;
    f32 d;

    *end = from;
    *endstan = fromtile;
    if (fromtile == NULL || !(dist > 0.0f))
    {
        return 0.0f;
    }
    floor0 = bondviewYPositionRelated(fromtile, from.x, from.z);
    s_gevrMoveProbe = TRUE;
    for (d = GEVR_TELEPORT_STEP; ; d += GEVR_TELEPORT_STEP)
    {
        coord3d next;
        StandTile *stan = NULL;

        if (d > dist)
        {
            d = dist;
        }
        next.x = from.x + dirx * d;
        next.y = pl->field_488.collision_position.y;
        next.z = from.z + dirz * d;
        stanResetHits();
        if (!bondviewTryMoveToStan(&next, &stan) || stan == NULL)
        {
            break;
        }
        /* stand there for the next step, at that floor's height (the ceiling test reads it) */
        pl->field_488.collision_position.x = next.x;
        pl->field_488.collision_position.z = next.z;
        pl->field_488.collision_position.y = from.y + bondviewYPositionRelated(stan, next.x, next.z) - floor0;
        pl->field_488.current_tile_ptr = stan;
        reached = d;
        if (d >= dist)
        {
            break;
        }
    }
    s_gevrMoveProbe = FALSE;
    end->x = pl->field_488.collision_position.x;
    end->z = pl->field_488.collision_position.z;
    *endstan = pl->field_488.current_tile_ptr;
    end->y = bondviewYPositionRelated(*endstan, end->x, end->z);
    pl->field_488.collision_position = from;
    pl->field_488.current_tile_ptr = fromtile;
    pl->autocrouchpos = autocrouch;
    g_WorldTankProp = tank;   /* a tank met on the way is not one stood beside */
    stanResetHits();
    return reached;
}

/* The jump: the body there as a respawn puts it, the view with it at once (no glide). */
void gevrTeleportPlace(const coord3d *pos, StandTile *stan)
{
    gevrPlaceCurrentPlayer(pos, stan);
}

/*
 * Online soft collision between players (user, 2026-10-08: an enemy
 * standing in front could pin a player in a corner; as other shooters do
 * it). Players pass through one another's cylinders (stan.c
 * gevrNetInsidePlayerProp); overlapping one, a player this headset owns
 * (its own, or the host's bots) walks 30% slower and is pushed out, harder
 * the deeper the overlap, through the walk's own collision, so walls and
 * guards still stop it. Each headset pushes only its own players: the other
 * side pushes back on its owner's headset, so a pair separates evenly.
 */
#define GEVR_SOFT_SLOW 0.7f      /* the walk while overlapping */
#define GEVR_SOFT_PUSH 0.12f     /* of the overlap's depth, a tick */
#define GEVR_SOFT_MAX 6.0f       /* units a tick, at most */

static void gevrSoftPlayerCollision(struct coord3d *move_offset)
{
    extern bool netSlotOccupied(int slot);
    extern int gevrNetOwnsSlot(int slot);
    extern void chrpropGetCollisionBounds(PropRecord *prop, f32 *collision_radius, f32 *height, f32 *arg3);
    s32 me = get_cur_playernum();
    PropRecord *self = g_CurrentPlayer != NULL ? g_CurrentPlayer->prop : NULL;
    f32 px = 0.0f;
    f32 pz = 0.0f;
    f32 len;
    f32 cap;
    s32 overlap = FALSE;
    s32 slot;

    if (!netIsActive() || self == NULL || g_CurrentPlayer->bonddead || !gevrNetOwnsSlot(me) || netPlayerIsSpectator(me))
    {
        return;
    }
    for (slot = 0; slot < getPlayerCount(); slot++)
    {
        struct player *other = g_playerPointers[slot];
        f32 radius;
        f32 height;
        f32 unused;
        f32 dx;
        f32 dz;
        f32 reach;
        f32 dist;

        if (slot == me || !netSlotOccupied(slot) || netPlayerIsSpectator(slot) || other == NULL
            || other->prop == NULL || other->bonddead)
        {
            continue;
        }
        chrpropGetCollisionBounds(other->prop, &radius, &height, &unused);
        if (fabsf(self->pos.y - other->prop->pos.y) >= height)
        {
            continue;   /* a floor above or below */
        }
        dx = g_CurrentPlayer->field_488.collision_position.x - other->prop->pos.x;
        dz = g_CurrentPlayer->field_488.collision_position.z - other->prop->pos.z;
        reach = radius + g_CurrentPlayer->field_488.collision_radius;
        if (dx * dx + dz * dz >= reach * reach)
        {
            continue;
        }
        overlap = TRUE;
        dist = sqrtf(dx * dx + dz * dz);
        if (dist < 1.0f)
        {
            /* on top of each other: the lower slot one way, the higher the other */
            dx = me < slot ? 1.0f : -1.0f;
            dz = 0.0f;
            dist = 1.0f;
        }
        px += dx / dist * (reach - dist) * GEVR_SOFT_PUSH;
        pz += dz / dist * (reach - dist) * GEVR_SOFT_PUSH;
    }
    if (!overlap)
    {
        return;
    }
    move_offset->x *= GEVR_SOFT_SLOW;
    move_offset->z *= GEVR_SOFT_SLOW;
    px *= g_GlobalTimerDelta;
    pz *= g_GlobalTimerDelta;
    len = sqrtf(px * px + pz * pz);
    cap = GEVR_SOFT_MAX * g_GlobalTimerDelta;
    if (len > cap)
    {
        px *= cap / len;
        pz *= cap / len;
    }
    move_offset->x += px;
    move_offset->z += pz;
}

void gevrStereoHeadWalk(struct coord3d *move_offset)
{
    s_gevrPhysicalStep[0] = s_gevrPhysicalStep[1] = s_gevrPhysicalStep[2] = 0;
    if (gevrSpectating() || gevrCoopLocalDowned()) return;
    f32 head[3];
    f32 body[4];
    f32 half;
    struct coord3d d;

    if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        return;

    if (!g_gevrStereo)
    {
        s_gevrHeadValid = FALSE;
        return;
    }
    {
        extern int vr_mr_suppress_head_walk(void);
        if (vr_mr_suppress_head_walk())
        {
            s_gevrHeadValid = FALSE;
            return;
        }
    }

    gevrVrHeadPosCm(head);

    if (!s_gevrHeadValid)
    {
        s_gevrLastHead[0] = head[0];
        s_gevrLastHead[1] = head[1];
        s_gevrLastHead[2] = head[2];
        s_gevrHeadBaseY = head[1];
        s_gevrHeadValid = TRUE;
        return;
    }

    d.x = head[0] - s_gevrLastHead[0];
    d.y = 0.0f;
    d.z = head[2] - s_gevrLastHead[2];
    s_gevrLastHead[0] = head[0];
    s_gevrLastHead[1] = head[1];
    s_gevrLastHead[2] = head[2];

    /* the watch is up: the game is paused, leaning to read it moves nobody */
    if (g_CurrentPlayer->watch_animation_state != 0 ||
        (netIsActive() && g_CurrentPlayer->mpmenuon))
    {
        return;
    }

    if (fabsf(d.x) > GEVR_HEAD_MAX_STEP_CM || fabsf(d.z) > GEVR_HEAD_MAX_STEP_CM)
    {
        return;
    }

    /* Into the world the same way the look vector goes: through the body yaw. */
    half = -s_gevrBaseYaw * (M_PI_F / 180.0f) * 0.5f;
    body[0] = 0.0f; body[1] = sinf(half); body[2] = 0.0f; body[3] = cosf(half);
    gevrRotateByQuat(&d, body);

    s_gevrPhysicalStep[0] = d.x;
    s_gevrPhysicalStep[2] = d.z;
    s_gevrPhysicalWalk[0] += d.x;
    s_gevrPhysicalWalk[2] += d.z;

    move_offset->x += d.x;
    move_offset->z += d.z;
}

/* The eye's rise (+) or duck (-) since recentre, world units. */
static f32 gevrStereoHeadHeight(void)
{
    extern int vr_mr_suppress_head_walk(void);
    f32 head[3];
    f32 dy;

    if (!g_gevrStereo || !s_gevrHeadValid || vr_mr_suppress_head_walk() ||
        (netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        return 0.0f;
    }

    gevrVrHeadPosCm(head);
    dy = head[1] - s_gevrHeadBaseY;

    if (dy < -GEVR_HEAD_DUCK_MAX_CM) dy = -GEVR_HEAD_DUCK_MAX_CM;
    if (dy > GEVR_HEAD_RISE_MAX_CM) dy = GEVR_HEAD_RISE_MAX_CM;
    return dy;
}

/* Face the way the body faces: the current view becomes straight ahead. */
static void gevrStereoRecenter(void)
{
    gevrVrLocomotionResetReason(GEVR_LOCO_RESET_RECENTER);
    s_gevrPhysicalWalk[0] = s_gevrPhysicalWalk[1] = s_gevrPhysicalWalk[2] = 0;
    s_gevrHeadValid = FALSE;   /* next tick takes this height as standing */
    s_gevrMenuHeadValid = FALSE;
    vr_align_with_game_angle(0.0f);
    s_gevrBaseYaw = g_CurrentPlayer->vv_theta;
    s_gevrLastTheta = g_CurrentPlayer->vv_theta;
    {
        extern void gevrBodySlotsRecentre(void);   /* gevr_bodyslots.c: the torso faces ahead too */

        gevrBodySlotsRecentre();
    }
}

/* Once per rendered frame, from lvlRender: pick stereo or the screen, turn. */
/*
 * The watch in stereo. Opened with the controller's pause button it plays
 * as in the flat game, on the screen: stereo stops with the pause tilt
 * (pause_state). Opened with the wrist gesture (port/src/input.c sets
 * g_gevrWatchGesturePending as it presses START) the arm-raise, tilt and
 * zoom-in have already been done by the player's own arm, so they run in
 * stereo, unseen and GEVR_WATCH_OPEN_SPEED times faster, with the real watch
 * arm on the controller; the screen comes up with the pages. Closing always
 * plays the game's animation. The watch shows on the virtual screen at its
 * place in the room, as menus and cutscenes do (pinned to the view and
 * gliding into place, it was nauseating: user, 2026-10-04).
 */
#define GEVR_WATCH_OPEN_SPEED 4.0f
s32 g_gevrWatchGesturePending;
static s32 s_gevrWatchByGesture;
static s32 s_gevrGestureWait;
extern f32 watch_transition_time;

static s32 gevrWatchOpeningByGesture(s32 inlevel)
{
    static f32 boosted = -1.0f;   /* the speed this wrote, while a gesture opens the watch */
    static f32 own;               /* the game's own speed under it */
    s32 opening = FALSE;

    /* the game's own speed: it starts each level at 0.91 and gains 10% with each
     * pause, up to 1.7 (trigger_solo_watch_menu; #377: resetting it each frame kept
     * every pause as slow as the first). Only this boost is undone, and only if the
     * game has not set a speed of its own since. */
    if (boosted >= 0.0f && watch_transition_time == boosted)
    {
        watch_transition_time = own;
    }
    boosted = -1.0f;
    if (g_gevrWatchGesturePending)
    {
        g_gevrWatchGesturePending = 0;
        s_gevrGestureWait = 60;     /* the START press takes a frame or two to land */
    }

    if (inlevel && g_CurrentPlayer != NULL)
    {
        s32 st = g_CurrentPlayer->watch_animation_state;

        if (s_gevrGestureWait > 0)
        {
            if (st != 0)
            {
                s_gevrWatchByGesture = TRUE;
                s_gevrGestureWait = 0;
            }
            else
            {
                s_gevrGestureWait--;
            }
        }
        else if (st == 0)
        {
            s_gevrWatchByGesture = FALSE;
        }
        opening = s_gevrWatchByGesture && st >= 1 && st <= 4;
    }
    else
    {
        s_gevrWatchByGesture = FALSE;
        s_gevrGestureWait = 0;
    }

    if (opening)
    {
        own = watch_transition_time;
        boosted = watch_transition_time = own * GEVR_WATCH_OPEN_SPEED;
    }
    return opening;
}

/*
 * PORT test hook: files/gevr_cheat.txt holding cheat names (or CHEAT_IDS
 * numbers) turns them on in the running level, through the same call the
 * button codes use: allguns invincible maxammo infammo (others by number).
 * Deleted once read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <strings.h>
void cheatButtonHandleCheatsTurnedOn(CHEAT_ID cheat_id);
static s32 gevrHandSelected(s32 hand);   /* below: the gun or item a hand is on or switching to */
s32 check_cur_player_ammo_amount_in_inventory(AMMOTYPE ammotype);   /* gunfire.c */
s32 get_ammo_type_for_weapon(ITEM_IDS weapon);                       /* gunfire.c */
static void gevrCheatProbe(s32 inlevel)
{
    static const struct { const char *name; s32 id; } names[] = {
        { "allguns", CHEAT_ALLGUNS }, { "invincible", CHEAT_INVINCIBILITY },
        { "maxammo", CHEAT_MAXAMMO }, { "infammo", CHEAT_INFINITE_AMMO },
    };
    static u32 tick;
#ifdef GEVR_PC
    const char *path = "gevr_cheat.txt";   /* the PC game runs in its own folder */
#else
    const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_cheat.txt";
#endif
    char word[32];
    FILE *fp;
    s32 i, id;

    if (!inlevel || g_CurrentPlayer == NULL || (++tick % 30) != 0)
    {
        return;
    }
    fp = fopen(path, "r");
    if (fp == NULL)
    {
        return;
    }
    while (fscanf(fp, "%31s", word) == 1)
    {
        /* "stall": freeze the game thread 7 s - tests the watchdog stack dump */
        if (strcasecmp(word, "stall") == 0)
        {
            sysLogPrintf(LOG_NOTE, "cheathook: stalling the game thread for 7 s");
            sysSleep(70000000);
            continue;
        }
        /* "relaunch": the menu-hold restart into the launcher (issue #16) */
        if (strcasecmp(word, "relaunch") == 0)
        {
            extern void gevrRestartToLauncher(void);

            fclose(fp);
            unlink(path);
            gevrRestartToLauncher();
            return;
        }
        /* "ghostsave": keep the run so far as this mission's ghost (gevr_ghost.c) */
        if (strcasecmp(word, "ghostsave") == 0)
        {
            extern void gevrGhostSaveNow(void);

            gevrGhostSaveNow();
            continue;
        }
        /* "where": log where Bond stands and faces, as a gevr_warp.txt "at" line
         * that puts a test script back on the spot (gevrWarpProbe) */
        if (strcasecmp(word, "where") == 0)
        {
            const coord3d *p = &g_CurrentPlayer->prop->pos;

            sysLogPrintf(LOG_NOTE, "cheathook: where: at %.0f %.0f %.0f %.1f (room %d)", p->x, p->y, p->z,
                         g_CurrentPlayer->vv_theta,
                         g_CurrentPlayer->prop->stan != NULL ? (s32) g_CurrentPlayer->prop->stan->room : -1);
            continue;
        }
        /* "give<N>": put item N (ITEM_IDS) in the inventory, e.g. give40 = camera */
        if (strncasecmp(word, "give", 4) == 0)
        {
            id = atoi(word + 4);
            sysLogPrintf(LOG_NOTE, "cheathook: give item %d -> %d", id, bondinvAddInvItem((ITEM_IDS) id));
            continue;
        }
        /* "toptext<N>": this level's text slot N as the top message, as a level's
         * AI shows its dialogue (chrai.c AI_TextPrintTop), to see it laid out
         * beside a co-op radar (#392: Statue's toptext14 is Valentin's "Now I
         * must leave") */
        if (strncasecmp(word, "toptext", 7) == 0)
        {
            const u16 sid = (u16) getStringID(langGetLangBankIndexFromStagenum((LEVELID) bossGetStageNum()), atoi(word + 7));
            hudmsgTopShow(langGet(sid));
            sysLogPrintf(LOG_NOTE, "cheathook: top text 0x%04x", sid);
            continue;
        }
        /* "timer": a running two-minute countdown on screen, as a level's AI
         * shows one (chrai.c), to test its drawing anywhere (issue #42) */
        if (strcasecmp(word, "timer") == 0)
        {
            countdownTimerSetValue(2.0f * 60.0f * 60.0f);
            countdownTimerSetVisible(1, TRUE);
            countdownTimerSetRunning(TRUE);
            sysLogPrintf(LOG_NOTE, "cheathook: countdown timer on");
            continue;
        }
        /* "boat": Bond aboard the Dam speedboat at once, wherever he stands
         * (gevr_dam_boat.c), to test the ride from the PC */
        if (strcasecmp(word, "boat") == 0)
        {
            sysLogPrintf(LOG_NOTE, "cheathook: boat %s", gevrDamBoatBoardNow() ? "boarded" : "not available");
            continue;
        }
        /* "hqguards": guards' guns between the detailed models (gevr_heldgun.c,
         * the default) and the game's own, to compare */
        if (strcasecmp(word, "hqguards") == 0)
        {
            extern s32 g_gevrHeldGunGuards;

            g_gevrHeldGunGuards = !g_gevrHeldGunGuards;
            sysLogPrintf(LOG_NOTE, "cheathook: guards' detailed guns %s", g_gevrHeldGunGuards ? "on" : "off");
            continue;
        }
        /* "vol0" / "vol1": live-switch volumetric explosions (#249) for A/B profiling */
        if (strcasecmp(word, "vol0") == 0 || strcasecmp(word, "vol1") == 0)
        {
            extern int VrVolumetricExplosions;
            VrVolumetricExplosions = (word[3] == '1') ? 1 : 0;
            sysLogPrintf(LOG_NOTE, "cheathook: volumetric explosions %s", VrVolumetricExplosions ? "on" : "off");
            continue;
        }
        /* "dl0" / "dl1" / "dl2": dynamic lights (#386) off / explosions / all, for A/B profiling */
        if (strcasecmp(word, "dl0") == 0 || strcasecmp(word, "dl1") == 0 || strcasecmp(word, "dl2") == 0)
        {
            extern void gevrDlightSetMode(int mode);
            gevrDlightSetMode(word[2] - '0');
            sysLogPrintf(LOG_NOTE, "cheathook: dynamic lights %c", word[2]);
            continue;
        }
        /* "boom<N>": spawn N grenade explosions (type 0xD, default 1, max 6) directly
         * ahead of Bond for repeatable A/B smoke & fireball performance benchmarks */
        if (strncasecmp(word, "boom", 4) == 0)
        {
            s32 n = word[4] ? atoi(word + 4) : 1;
            s32 k;
            Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
            coord3d base = g_CurrentPlayer->prop->pos;
            StandTile *tile = g_CurrentPlayer->prop->stan;
            u8 rooms[2];
            if (n < 1) n = 1;
            if (n > 6) n = 6;
            rooms[0] = (tile != NULL) ? (u8)getTileRoom(tile) : g_CurrentPlayer->prop->rooms[0];
            rooms[1] = 0xFF;
            for (k = 0; k < n; k++)
            {
                coord3d pos = base;
                f32 side = ((f32)k - 0.5f * (f32)(n - 1)) * 120.0f;
                f32 fwd = 340.0f + (f32)(k & 1) * 80.0f;
                if (v2w != NULL)
                {
                    pos.x += -v2w->m[2][0] * fwd + v2w->m[0][0] * side;
                    pos.y -= 40.0f;
                    pos.z += -v2w->m[2][2] * fwd + v2w->m[0][2] * side;
                }
                else
                {
                    pos.z -= fwd;
                }
                explosionCreate(NULL, &pos, tile, 0xD, 1, get_cur_playernum(), rooms, 0);
            }
            sysLogPrintf(LOG_NOTE, "cheathook: boom %d grenade blasts", n);
            continue;
        }
        /* "blast<R>": every object within R units of Bond (600 if none) takes the
         * damage that destroys it, as a shot's would (objApplyDamage): destroyed
         * props, scorched and crumpled, without aiming from the PC */
        if (strncasecmp(word, "blast", 5) == 0)
        {
            extern s32 gevrBlastObjects(f32 radius);
            const f32 r = word[5] ? (f32) atoi(word + 5) : 600.0f;

            sysLogPrintf(LOG_NOTE, "cheathook: blast %.0f: %d objects", (double) r, gevrBlastObjects(r));
            continue;
        }
        /* "down": co-op, this player goes down as at zero health (net_coop.c), to
         * test the downed view and the revive from a script (#374) */
        if (strcasecmp(word, "down") == 0)
        {
            extern int gevrCoopGoDown(void);

            sysLogPrintf(LOG_NOTE, "cheathook: down: %d", gevrCoopGoDown());
            continue;
        }
        /* "spawn<N>": N guards (6 if none) standing in rows in front of Bond, a
         * guard of the level's body and head, so kill<R> leaves the pile where
         * he looks */
        if (strncasecmp(word, "spawn", 5) == 0)
        {
            extern s32 gevrSpawnGuards(s32 count);
            extern s32 chrGetNumFree(void);
            const s32 count = word[5] ? atoi(word + 5) : 6;
            const s32 made = gevrSpawnGuards(count);

            sysLogPrintf(LOG_NOTE, "cheathook: spawn %d: %d guards (%d slots free)", count, made, chrGetNumFree());
            continue;
        }
        /* "arm": every guard within 600 units of Bond with nothing in his hand
         * takes a KF7 Soviet, so a test's spawned guards drop a gun (co-op #374) */
        if (strcasecmp(word, "arm") == 0)
        {
            s32 i, n = 0;

            for (i = 0; i < g_NumChrSlots; i++)
            {
                ChrRecord *chr = &g_ChrSlots[i];
                f32 dx, dz;

                if (chr->model == NULL || chr->prop == NULL || chr->prop->type != PROP_TYPE_CHR ||
                    chr->weapons_held[0] != NULL || chr->weapons_held[1] != NULL)
                {
                    continue;
                }
                dx = chr->prop->pos.x - g_CurrentPlayer->prop->pos.x;
                dz = chr->prop->pos.z - g_CurrentPlayer->prop->pos.z;
                if (dx * dx + dz * dz < 600.0f * 600.0f && chrGiveWeapon(chr, PROP_CHRKALASH, ITEM_AK47, 0) != NULL)
                {
                    n++;
                }
            }
            sysLogPrintf(LOG_NOTE, "cheathook: arm: %d guards", n);
            continue;
        }
        /* "knock": the gun lying nearest Bond (within 800 units) is shot by him, as
         * objHit's bounce knocks it, straight ahead of his view: co-op #377's shot
         * guns, without aiming a test script at the floor */
        if (strcasecmp(word, "knock") == 0)
        {
            PropRecord *prop, *best = NULL;
            f32 bestd = 800.0f * 800.0f;
            coord3d ahead = {0.0f, 0.0f, -1.0f};

            for (prop = g_ActivePropsHead; prop != NULL; prop = prop->next)
            {
                f32 dx, dz;

                if (prop->type != PROP_TYPE_WEAPON || prop->parent != NULL || prop->obj == NULL)
                {
                    continue;
                }
                dx = prop->pos.x - g_CurrentPlayer->prop->pos.x;
                dz = prop->pos.z - g_CurrentPlayer->prop->pos.z;
                if (dx * dx + dz * dz < bestd)
                {
                    bestd = dx * dx + dz * dz;
                    best = prop;
                }
            }
            if (best != NULL)
            {
                sysLogPrintf(LOG_NOTE, "cheathook: knock: player %d shoots item %d at %.0f %.0f %.0f",
                             get_cur_playernum(), best->weapon->weaponnum,
                             (double) best->pos.x, (double) best->pos.y, (double) best->pos.z);
                objBounce(best->obj, &ahead);
            }
            else
            {
                sysLogPrintf(LOG_NOTE, "cheathook: knock: no gun lying near");
            }
            continue;
        }
        /* "surrender<R>": every standing guard within R units of Bond (600 if none)
         * surrenders as AI_Surrender has him, dropping his guns alive (co-op #377);
         * "dropheld<R>": AI_ChrDropAllHeldItems for each of them instead */
        if (strncasecmp(word, "surrender", 9) == 0 || strncasecmp(word, "dropheld", 8) == 0)
        {
            extern s32 gevrDropGuardsGuns(f32 radius, s32 surrender);
            const s32 surrender = strncasecmp(word, "surrender", 9) == 0;
            const char *digits = word + (surrender ? 9 : 8);
            const f32 r = *digits ? (f32) atoi(digits) : 600.0f;

            sysLogPrintf(LOG_NOTE, "cheathook: %s %.0f: %d guards", surrender ? "surrender" : "dropheld", (double) r,
                         gevrDropGuardsGuns(r, surrender));
            continue;
        }
        /* "carried": each guard's carried things (not in a hand), with their setup
         * index, and "lists": the level's AI list commands that drop, give or end
         * (co-op #379: what a guard drops, and how) */
        if (strcasecmp(word, "carried") == 0 || strcasecmp(word, "lists") == 0)
        {
            extern void gevrLogGuardsCarried(void);
            extern void gevrLogListDrops(void);

            if (word[0] == 'c' || word[0] == 'C') gevrLogGuardsCarried(); else gevrLogListDrops();
            continue;
        }
        /* "guns": every gun or pickup lying in the world within 3000 units of Bond, so a
         * test compares the two screens (co-op #377/#379); "knockidx<N>": setup object N
         * is shot by Bond as objHit's bounce knocks it, as "knock" for a guard's gun;
         * "list<ID>": every command of AI list ID; "objdone": the mission's objectives
         * count as complete for its lists (a test's way to its ending scene) */
        if (strcasecmp(word, "guns") == 0)
        {
            extern void gevrLogLyingPickups(void);

            gevrLogLyingPickups();
            continue;
        }
        if (strncasecmp(word, "knockidx", 8) == 0)
        {
            extern ObjectRecord *setupGetPtrToCommandByIndex(s32 index);
            ObjectRecord *obj = setupGetPtrToCommandByIndex(atoi(word + 8));
            coord3d ahead = {0.0f, 0.0f, -1.0f};

            if (obj != NULL && obj->prop != NULL && obj->prop->parent == NULL)
            {
                sysLogPrintf(LOG_NOTE, "cheathook: knock: player %d shoots setup object %d (type %d) at %.0f %.0f %.0f",
                             get_cur_playernum(), atoi(word + 8), obj->type, (double) obj->prop->pos.x,
                             (double) obj->prop->pos.y, (double) obj->prop->pos.z);
                objBounce(obj, &ahead);
            }
            else
            {
                sysLogPrintf(LOG_NOTE, "cheathook: knock: no setup object %d lying", atoi(word + 8));
            }
            continue;
        }
        if (strncasecmp(word, "list", 4) == 0 && word[4] != '\0' && strcasecmp(word, "lists") != 0)
        {
            extern void gevrLogList(s32 id);

            gevrLogList((s32) strtol(word + 4, NULL, 0));
            continue;
        }
        if (strcasecmp(word, "objdone") == 0)
        {
            extern s32 g_gevrObjectivesDone;

            g_gevrObjectivesDone = TRUE;
            sysLogPrintf(LOG_NOTE, "cheathook: objectives count as complete");
            continue;
        }
        /* "tag<N>": where tagged object N is, and its state */
        if (strncasecmp(word, "tag", 3) == 0 && word[3] >= '0' && word[3] <= '9')
        {
            extern void gevrLogTagged(s32 tag);

            gevrLogTagged(atoi(word + 3));
            continue;
        }
        /* "kill<R>": every guard within R units of Bond (600 if none) dies as a
         * blast would kill him (chrlvExplosionDamage), to pile up bodies -
         * ragdolls, with BodiesStay - for a test script */
        if (strncasecmp(word, "kill", 4) == 0)
        {
            extern s32 gevrKillGuards(f32 radius);
            const f32 r = word[4] ? (f32) atoi(word + 4) : 600.0f;

            sysLogPrintf(LOG_NOTE, "cheathook: kill %.0f: %d guards", (double) r, gevrKillGuards(r));
            continue;
        }
        /* "chrtrace<N>": chr N's patrol in the log twice a second (chraction.c
         * gevrChrTracePatrol); "chrtrace" alone turns it off */
        if (strncasecmp(word, "chrtrace", 8) == 0)
        {
            extern s32 g_gevrChrTrace;
            g_gevrChrTrace = word[8] ? atoi(word + 8) : -1;
            sysLogPrintf(LOG_NOTE, "cheathook: chrtrace %d", g_gevrChrTrace);
            continue;
        }
        /* "cut<N>": CE skeleton part N (2 head, 3/4 upper arms, 5/6 forearms,
         * 9/10 thighs, 11/12 shins) off every body within 600 units of Bond,
         * as a shot's cut, for a test script */
        if (strncasecmp(word, "cut", 3) == 0 && word[3] >= '0' && word[3] <= '9')
        {
            extern int gevrRagdollCutNear(const float at[3], float radius, int skelpart);
            sysLogPrintf(LOG_NOTE, "cheathook: cut %d: %d bodies", atoi(word + 3),
                         gevrRagdollCutNear(g_CurrentPlayer->prop->pos.f, 600.0f, atoi(word + 3)));
            continue;
        }
        /* "wound<R>": every guard within R units of Bond (600 if none) takes a
         * bullet's bruise on the chest (chrCreateBloodStain), as a shot's
         * would, without aiming from the PC; "woundhead<R>" on the head */
        if (strncasecmp(word, "wound", 5) == 0)
        {
            extern s32 gevrWoundGuards(f32 radius, s32 part);
            const s32 head = strncasecmp(word, "woundhead", 9) == 0;
            const char *digits = word + (head ? 9 : 5);
            const f32 r = *digits ? (f32) atoi(digits) : 600.0f;

            sysLogPrintf(LOG_NOTE, "cheathook: wound%s %.0f: %d guards", head ? "head" : "", (double) r,
                         gevrWoundGuards(r, head ? 8 : 15));   /* HIT_HEAD, HIT_CHEST (bondaicommands.h) */
            continue;
        }
        /* "ammo<T>_<N>": N rounds of ammo type T (AMMOTYPE) in the pool, e.g.
         * ammo3_20 = 20 rifle rounds; the gun in hand loads from it as usual */
        if (strncasecmp(word, "ammo", 4) == 0 && strchr(word, '_') != NULL)
        {
            id = atoi(word + 4);
            if (id <= 0 || id >= AMMOTYPE_MAX)   /* ammoheldarr has 30 slots */
            {
                sysLogPrintf(LOG_ERROR, "cheathook: no ammo type %d", id);
                continue;
            }
            give_cur_player_ammo(id, atoi(strchr(word, '_') + 1));
            sysLogPrintf(LOG_NOTE, "cheathook: ammo type %d -> %d", id, check_cur_player_ammo_amount_in_inventory(id));
            continue;
        }
        /* "cycle" / "cycleback": the gun hand's cycle tap (input.c), without a controller */
        if (strcasecmp(word, "cycle") == 0 || strcasecmp(word, "cycleback") == 0)
        {
            s32 before = gevrHandSelected(GUNRIGHT);

            gevrCycleHandWeapon(GUNRIGHT, word[5] ? -1 : 1);
            sysLogPrintf(LOG_NOTE, "cheathook: %s %d -> %d (magazine %d, pool %d)", word, before,
                         gevrHandSelected(GUNRIGHT), get_ammo_in_hands_magazine(GUNRIGHT),
                         check_cur_player_ammo_amount_in_inventory(get_ammo_type_for_weapon(getCurrentPlayerWeaponId(GUNRIGHT))));
            continue;
        }
        /* "holdl<N>": the same in the off hand, e.g. holdl4 to dual-wield PP7s */
        if (strncasecmp(word, "holdl", 5) == 0)
        {
            id = atoi(word + 5);
            bondinvAddInvItem((ITEM_IDS) id);
            currentPlayerEquipWeaponWrapper(GUNLEFT, id);
            sysLogPrintf(LOG_NOTE, "cheathook: off hand holds item %d", id);
            continue;
        }
        /* "hold<N>": give item N and draw it in the gun hand, e.g. hold17 = sniper rifle */
        if (strncasecmp(word, "hold", 4) == 0)
        {
            id = atoi(word + 4);
            bondinvAddInvItem((ITEM_IDS) id);
            currentPlayerEquipWeaponWrapper(GUNRIGHT, id);
            sysLogPrintf(LOG_NOTE, "cheathook: hold item %d", id);
            continue;
        }
        id = (word[0] >= '0' && word[0] <= '9') ? atoi(word) : 0;
        for (i = 0; i < (s32) ARRAYCOUNT(names); i++)
        {
            if (strcasecmp(word, names[i].name) == 0)
            {
                id = names[i].id;
            }
        }
        if (id > CHEAT_UNUSED && id < CHEAT_INVALID)
        {
            sysLogPrintf(LOG_NOTE, "cheathook: %s (%d) on", word, id);
            cheatButtonHandleCheatsTurnedOn((CHEAT_ID) id);
        }
        else
        {
            sysLogPrintf(LOG_WARNING, "cheathook: unknown cheat '%s'", word);
        }
    }
    fclose(fp);
    unlink(path);
}

/*
 * PORT test hook: files/gevr_warp.txt holding a pad number moves Bond onto
 * that pad (bound pads as 10000+), facing its look direction, the way the AI's
 * teleport-to-pad command moves him (chrai.c AI_TRYTeleportingChrToPad).
 * "sevdish" picks a spot looking at Surface's radar dish (gevrWarpNearDish).
 * "at <x> <y> <z> <degrees>" stands him on that spot facing that way, as the
 * gevr_cheat.txt "where" word logs it. Deleted once read.
 */
extern s32 sizepropdef(PropDefHeaderRecord *pdef);   /* loadobjectmodel.c */

static PadRecord *gevrWarpPad(s32 padnum)
{
    return isNotBoundPad(padnum) ? &g_CurrentSetup.pads[padnum]
                                 : (PadRecord *) &g_CurrentSetup.boundpads[getBoundPadNum(padnum)];
}

/*
 * "sevdish" (issue #39): log where Severnaya's satellite dishes stand, then pick
 * a standing spot looking at the first from past where props used to vanish
 * (about 1.8 times the fog's reach, inside the extended one): the pads of
 * pickups and guards, which stand on open floor - an object's own pad drops
 * Bond inside it. Returns the pad, or -1; *dish is where to face.
 * "near <model> <reach>" does the same for the first object drawn with that
 * model (bondconstants.h PROP_*: 336 the gate switch, 104 a window, 299 a drone gun), from
 * about reach units away, to look at it from a test script.
 */
static s32 gevrWarpIsObject(s32 type)
{
    return type == PROPDEF_PROP || type == PROPDEF_MONITOR || type == PROPDEF_MULTI_MONITOR ||
           type == PROPDEF_GLASS || type == PROPDEF_TINTED_GLASS || type == PROPDEF_DOOR ||
           type == PROPDEF_CCTV;   /* "near 24" and "blast": Surface 2's cameras */
}

/* "blast<R>" (gevrCheatProbe): every setup object within radius of Bond takes the
 * damage that destroys it, as a shot's would; returns how many */
s32 gevrBlastObjects(f32 radius)
{
    extern void objApplyDamage(ObjectRecord *obj, f32 damage, coord3d *pos, ITEM_IDS itemnum, s32 playernum);
    PropDefHeaderRecord *def = g_CurrentSetup.propDefs;
    s32 n = 0;

    for (; def != NULL && def->type != PROPDEF_END; def = sizepropdef(def) + def)
    {
        ObjectRecord *obj = (ObjectRecord *) def;

        /* and drone guns (#374: a client's kill of one must reach the host) */
        if (((gevrWarpIsObject(def->type) && def->type != PROPDEF_DOOR) || def->type == PROPDEF_AUTOGUN) && obj->prop != NULL)
        {
            const f32 dx = obj->prop->pos.x - g_CurrentPlayer->prop->pos.x;
            const f32 dz = obj->prop->pos.z - g_CurrentPlayer->prop->pos.z;

            if (dx * dx + dz * dz < radius * radius)
            {
                sysLogPrintf(LOG_NOTE, "cheathook: blast object %d at %.0f %.0f", obj->obj, (double) obj->prop->pos.x,
                             (double) obj->prop->pos.z);
                objApplyDamage(obj, 1000.0f, &obj->prop->pos, ITEM_UNARMED, get_cur_playernum());   /* this player's, online too */
                n++;
            }
        }
    }
    return n;
}

/* "wound<R>" (gevrCheatProbe): a bruise on the chest (or head) of every guard
 * within radius of Bond, on the part box's front and back; returns how many.
 * The part's box: the Blood patch's melee stains too (gevr_blood.c). */
ModelNode *gevrWoundChest(ModelNode *node, s32 part)
{
    for (; node != NULL; node = node->Next)
    {
        ModelNode *found;

        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_BBOX && node->Data != NULL &&
            node->Data->BoundingBox.ModelNumber == part)
        {
            return node;
        }
        if ((found = gevrWoundChest(node->Child, part)) != NULL)
        {
            return found;
        }
    }
    return NULL;
}

/* "kill<R>" (gevrCheatProbe): every live guard within radius of Bond dies */
s32 gevrKillGuards(f32 radius)
{
    extern s32 chrlvExplosionDamage(ChrRecord *self, coord3d *arg1, f32 damage, s32 arg3);
    s32 i, n = 0;

    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *chr = &g_ChrSlots[i];

        if (chr->model == NULL || chr->prop == NULL || chr->prop->type != PROP_TYPE_CHR ||
            chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD)
        {
            continue;
        }
        {
            const f32 dx = chr->prop->pos.x - g_CurrentPlayer->prop->pos.x;
            const f32 dz = chr->prop->pos.z - g_CurrentPlayer->prop->pos.z;

            if (dx * dx + dz * dz >= radius * radius)
            {
                continue;
            }
        }
        chrlvExplosionDamage(chr, &g_CurrentPlayer->prop->pos, 100.0f, 0);
        n++;
    }
    return n;
}

/* gevr_cheat.txt surrender<R> / dropheld<R> (co-op #377): standing guards near Bond drop their guns alive */
s32 gevrDropGuardsGuns(f32 radius, s32 surrender)
{
    extern void chrlvActorThrowWeaponSurrender(ChrRecord *self);
    s32 i, hand, n = 0;

    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *chr = &g_ChrSlots[i];
        f32 dx, dz;

        if (chr->model == NULL || chr->prop == NULL || chr->prop->type != PROP_TYPE_CHR ||
            chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD ||
            (chr->weapons_held[GUNRIGHT] == NULL && chr->weapons_held[GUNLEFT] == NULL))
        {
            continue;
        }
        dx = chr->prop->pos.x - g_CurrentPlayer->prop->pos.x;
        dz = chr->prop->pos.z - g_CurrentPlayer->prop->pos.z;
        if (dx * dx + dz * dz >= radius * radius)
        {
            continue;
        }
        if (surrender)
        {
            chrlvActorThrowWeaponSurrender(chr);   /* chrTrySurrender's action, without its odds */
        }
        else
        {
            for (hand = GUNRIGHT; hand <= GUNLEFT; hand++)   /* as chrai.c AI_ChrDropAllHeldItems */
            {
                if (chr->weapons_held[hand])
                {
                    propobjSetDropped(chr->weapons_held[hand], 1);
                    chr->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
                }
            }
        }
        n++;
    }
    return n;
}

/* gevr_cheat.txt carried: what each guard carries out of its hands (co-op #379) */
void gevrLogGuardsCarried(void)
{
    extern int netSetupObjectIndex(ObjectRecord *obj);   /* net_core.c */
    s32 i, n = 0;

    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *chr = &g_ChrSlots[i];
        PropRecord *child;

        if (chr->model == NULL || chr->prop == NULL || chr->prop->type != PROP_TYPE_CHR)
        {
            continue;
        }
        for (child = chr->prop->child; child != NULL; child = child->prev)
        {
            if (child == chr->weapons_held[GUNRIGHT] || child == chr->weapons_held[GUNLEFT] ||
                child == chr->handle_positiondata_hat || child->obj == NULL)
            {
                continue;
            }
            sysLogPrintf(LOG_NOTE, "cheathook: carried: guard %d (chrnum %d) at %.0f %.0f %.0f: setup object %d, type %d, item %d",
                         i, chr->chrnum, (double) chr->prop->pos.x, (double) chr->prop->pos.y, (double) chr->prop->pos.z,
                         netSetupObjectIndex(child->obj), child->obj->type,
                         child->obj->type == PROPDEF_COLLECTABLE ? ((WeaponObjRecord *) child->obj)->weaponnum : -1);
            n++;
        }
    }
    sysLogPrintf(LOG_NOTE, "cheathook: carried: %d things", n);
}

/* gevr_cheat.txt lists: the level's list commands that drop, give, or end a mission on a press (co-op #379) */
void gevrLogListDrops(void)
{
    extern s32 chraiitemsize(u8 *list, s32 offset);
    s32 i, offset, n = 0;

    for (i = 0; g_CurrentSetup.ailists != NULL && g_CurrentSetup.ailists[i].ailist != NULL; i++)
    {
        u8 *list = (u8 *) g_CurrentSetup.ailists[i].ailist;

        for (offset = 0; offset < 0x10000 && list[offset] != AI_EndList; offset += chraiitemsize(list, offset))
        {
            const u8 cmd = list[offset];

            if (cmd == AI_TRYDroppingItem)
            {
                sysLogPrintf(LOG_NOTE, "cheathook: lists: list 0x%04x +%d: TRYDroppingItem model %d item %d",
                             g_CurrentSetup.ailists[i].ID, offset, (list[offset + 1] << 8) | list[offset + 2], list[offset + 3]);
            }
            else if (cmd == AI_ChrEquipObject || cmd == AI_DropObject || cmd == AI_ChrDropAllConcealedItems ||
                     cmd == AI_ChrDropAllHeldItems || cmd == AI_TriggerFadeAndExitLevelOnButtonPress ||
                     cmd == AI_Surrender || cmd == AI_DoorOpen)
            {
                sysLogPrintf(LOG_NOTE, "cheathook: lists: list 0x%04x +%d: command %d (%02x %02x %02x)",
                             g_CurrentSetup.ailists[i].ID, offset, cmd, list[offset + 1], list[offset + 2], list[offset + 3]);
            }
            else
            {
                continue;
            }
            n++;
        }
    }
    sysLogPrintf(LOG_NOTE, "cheathook: lists: %d commands", n);
}

/* gevr_cheat.txt guns: what lies in the world near Bond, a weapon or a pickup */
void gevrLogLyingPickups(void)
{
    extern int netSetupObjectIndex(ObjectRecord *obj);   /* net_core.c */
    PropRecord *prop;
    s32 n = 0;

    for (prop = g_ActivePropsHead; prop != NULL; prop = prop->next)
    {
        ObjectRecord *obj = prop->obj;
        f32 dx, dz;

        if ((prop->type != PROP_TYPE_WEAPON && prop->type != PROP_TYPE_OBJ) || prop->parent != NULL || obj == NULL ||
            !objIsCollectable((PropDefHeaderRecord *) obj) || !(prop->flags & PROPFLAG_ENABLED))
        {
            continue;
        }
        dx = prop->pos.x - g_CurrentPlayer->prop->pos.x;
        dz = prop->pos.z - g_CurrentPlayer->prop->pos.z;
        if (dx * dx + dz * dz > 3000.0f * 3000.0f)
        {
            continue;
        }
        sysLogPrintf(LOG_NOTE, "cheathook: guns: type %d item %d setup %d at %.1f %.1f %.1f%s", obj->type,
                     obj->type == PROPDEF_COLLECTABLE ? ((WeaponObjRecord *) obj)->weaponnum : -1, netSetupObjectIndex(obj),
                     (double) prop->pos.x, (double) prop->pos.y, (double) prop->pos.z,
                     (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) ? " flying" : "");
        n++;
    }
    sysLogPrintf(LOG_NOTE, "cheathook: guns: %d", n);
}

/* gevr_cheat.txt list<ID>: AI list ID's commands, with their first bytes */
void gevrLogList(s32 id)
{
    extern s32 chraiitemsize(u8 *list, s32 offset);
    s32 i, offset, size;

    for (i = 0; g_CurrentSetup.ailists != NULL && g_CurrentSetup.ailists[i].ailist != NULL; i++)
    {
        u8 *list = (u8 *) g_CurrentSetup.ailists[i].ailist;

        if (g_CurrentSetup.ailists[i].ID != id)
        {
            continue;
        }
        for (offset = 0; offset < 0x10000; offset += size)
        {
            size = chraiitemsize(list, offset);
            sysLogPrintf(LOG_NOTE, "cheathook: list 0x%04x +%d: %d [%02x %02x %02x %02x %02x %02x]", id, offset, list[offset],
                         list[offset + 1], size > 2 ? list[offset + 2] : 0, size > 3 ? list[offset + 3] : 0,
                         size > 4 ? list[offset + 4] : 0, size > 5 ? list[offset + 5] : 0, size > 6 ? list[offset + 6] : 0);
            if (list[offset] == AI_EndList)
            {
                break;
            }
        }
        return;
    }
    sysLogPrintf(LOG_NOTE, "cheathook: list 0x%04x: none", id);
}

/* gevr_cheat.txt tag<N>: where tagged object N is (a door: its lock and state) */
void gevrLogTagged(s32 tag)
{
    extern s32 posIsInFrontOfDoor(PropRecord *prop, DoorRecord *door);
    ObjectRecord *obj = objFindByTagId(tag);

    if (obj == NULL || obj->prop == NULL)
    {
        sysLogPrintf(LOG_NOTE, "cheathook: tag %d: none", tag);
        return;
    }
    sysLogPrintf(LOG_NOTE, "cheathook: tag %d: type %d at %.0f %.0f %.0f (room %d)%s keyflags 0x%x open %.2f state %d flags 0x%x",
                 tag, obj->type, (double) obj->prop->pos.x, (double) obj->prop->pos.y, (double) obj->prop->pos.z,
                 obj->prop->stan != NULL ? (s32) obj->prop->stan->room : -1, obj->type == PROPDEF_DOOR ? ":" : "",
                 obj->type == PROPDEF_DOOR ? ((DoorRecord *) obj)->keyflags : 0,
                 obj->type == PROPDEF_DOOR ? (double) ((DoorRecord *) obj)->openPosition : 0.0,
                 obj->type == PROPDEF_DOOR ? ((DoorRecord *) obj)->openstate : 0, obj->flags);
    if (obj->type == PROPDEF_DOOR)
    {
        sysLogPrintf(LOG_NOTE, "cheathook: tag %d: this player is %s it", tag,
                     posIsInFrontOfDoor(g_CurrentPlayer->prop, (DoorRecord *) obj) ? "in front of" : "behind");
    }
}

s32 gevrSpawnGuards(s32 count)
{
    extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle,
                                       AIRecord *ailist, s32 spawnflags);
    const ChrRecord *like = NULL;
    PropRecord *bond = g_CurrentPlayer->prop;
    const f32 facing = g_CurrentPlayer->vv_theta * (M_PI_F / 180.0f);
    s32 i, n = 0;

    for (i = 0; i < g_NumChrSlots && like == NULL; i++)
    {
        if (g_ChrSlots[i].model != NULL && g_ChrSlots[i].prop != NULL && g_ChrSlots[i].prop->type == PROP_TYPE_CHR)
        {
            like = &g_ChrSlots[i];
        }
    }
    if (like == NULL || bond->stan == NULL)
    {
        return 0;
    }
    for (i = 0; i < count; i++)
    {
        /* three abreast, 1.5 m on and a row every 60 units, facing Bond */
        const f32 ahead = 150.0f + (f32) (i / 3) * 60.0f, side = (f32) (i % 3 - 1) * 60.0f;
        coord3d pos = bond->pos;
        StandTile *stan = bond->stan;

        pos.x += sinf(facing) * ahead + cosf(facing) * side;
        pos.z += cosf(facing) * ahead - sinf(facing) * side;
        if (walkTilesBetweenPoints_NoCallback(&stan, bond->pos.x, bond->pos.z, pos.x, pos.z) && stan != NULL &&
            chrSpawnAtCoord(like->bodynum, like->headnum, &pos, stan, facing + M_PI_F, NULL, 0x10) != NULL)   /* 0x10: in view, as the ally's (gevr_ally.c) */
        {
            n++;
        }
    }
    return n;
}

s32 gevrWoundGuards(f32 radius, s32 part)
{
    s32 i, n = 0;

    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *chr = &g_ChrSlots[i];
        ModelNode *chest;
        coord3d local = {0, 0, 0};

        if (chr->model == NULL || chr->prop == NULL || chr->model->obj == NULL)
        {
            continue;
        }
        {
            const f32 dx = chr->prop->pos.x - g_CurrentPlayer->prop->pos.x;
            const f32 dz = chr->prop->pos.z - g_CurrentPlayer->prop->pos.z;

            if (dx * dx + dz * dz >= radius * radius)
            {
                continue;
            }
        }
        chest = gevrWoundChest(chr->model->obj->RootNode, part);
        if (chest != NULL)
        {
            /* on the chest box's front and back faces, where shots land */
            const struct bbox *box = &chest->Data->BoundingBox.Bounds;

            local.x = (box->xmin + box->xmax) * 0.5f;
            local.y = (box->ymin + box->ymax) * 0.5f;
            local.z = box->zmax;
            chrCreateBloodStain(chr->model, part, chest, &local);
            local.z = box->zmin;
            chrCreateBloodStain(chr->model, part, chest, &local);
            sysLogPrintf(LOG_NOTE, "cheathook: wound guard %d at %.0f %.0f", i, (double) chr->prop->pos.x, (double) chr->prop->pos.z);
            n++;
        }
    }
    return n;
}

static s32 gevrWarpNearDish(coord3d *dish, s32 model, f32 reach)
{
    extern f32 g_ScaledFarFogIntensity;
    PropDefHeaderRecord *def = g_CurrentSetup.propDefs;
    f32 target = reach > 0.0f ? reach : g_ScaledFarFogIntensity * 1.8f;
    f32 bestdiff = 0.0f;
    s32 best = -1;
    s32 found = FALSE;

    if (def == NULL)
    {
        return -1;
    }
    if (model == -2)
    {
        /* "guard": the nearest guard alive, to look at from reach away */
        s32 i;
        f32 bestd = 1e30f;

        for (i = 0; i < g_NumChrSlots; i++)
        {
            ChrRecord *chr = &g_ChrSlots[i];
            f32 dx, dz;

            if (chr->model == NULL || chr->prop == NULL || chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD)
            {
                continue;
            }
            dx = chr->prop->pos.x - g_CurrentPlayer->prop->pos.x;
            dz = chr->prop->pos.z - g_CurrentPlayer->prop->pos.z;
            if (dx * dx + dz * dz < bestd)
            {
                bestd = dx * dx + dz * dz;
                *dish = chr->prop->pos;
                found = TRUE;
            }
        }
        if (found)
        {
            /* any of the level's pads, reach away at the guard's height */
            s32 p;

            sysLogPrintf(LOG_NOTE, "warphook: guard at %.0f %.0f %.0f", dish->x, dish->y, dish->z);
            for (p = 0; p < 4000 && g_CurrentSetup.pads != NULL && g_CurrentSetup.pads[p].plink != NULL; p++)
            {
                PadRecord *pad = &g_CurrentSetup.pads[p];
                f32 dx = pad->pos.x - dish->x, dz = pad->pos.z - dish->z, diff;

                if (pad->stan == NULL || fabsf(pad->pos.y - dish->y) > 100.0f)
                {
                    continue;
                }
                diff = fabsf(sqrtf(dx * dx + dz * dz) - target);
                if (best < 0 || diff < bestdiff)
                {
                    best = p;
                    bestdiff = diff;
                }
            }
            return best;
        }
        def = g_CurrentSetup.propDefs + 0;
    }
    for (; model != -2 && def->type != PROPDEF_END; def = sizepropdef(def) + def)
    {
        ObjectRecord *obj = (ObjectRecord *) def;

        if ((model < 0 ? def->type == PROPDEF_PROP && (obj->obj == PROP_SEVDISH || obj->obj == PROP_SATDISH)
                       : (gevrWarpIsObject(def->type) || def->type == PROPDEF_AUTOGUN) && obj->obj == model) && obj->pad >= 0)
        {
            PadRecord *pad = gevrWarpPad(obj->pad);

            sysLogPrintf(LOG_NOTE, "warphook: %s on pad %d at %.0f %.0f %.0f", model < 0 ? "satellite dish" : "target",
                         obj->pad, pad->pos.x, pad->pos.y, pad->pos.z);
            if (!found)
            {
                *dish = pad->pos;
                found = TRUE;
            }
        }
    }
    if (!found)
    {
        /* list the level's prop types, to find what the dish is here */
        char line[480];
        s32 n = 0;
        s32 seen[64];
        s32 nseen = 0;
        s32 k;

        line[0] = 0;
        for (def = g_CurrentSetup.propDefs; def->type != PROPDEF_END; def = sizepropdef(def) + def)
        {
            ObjectRecord *o = (ObjectRecord *) def;

            if (def->type != PROPDEF_PROP) continue;
            for (k = 0; k < nseen && seen[k] != o->obj; k++) {}
            if (k < nseen || nseen >= 64) continue;
            seen[nseen++] = o->obj;
            n += snprintf(line + n, sizeof(line) - n, "%d/p%d ", o->obj, o->pad);
            if (n > (s32) sizeof(line) - 16) break;
        }
        sysLogPrintf(LOG_WARNING, "warphook: no satellite dish in this level; prop types (obj/pad): %s", line);
        return -1;
    }
    for (def = g_CurrentSetup.propDefs; def->type != PROPDEF_END; def = sizepropdef(def) + def)
    {
        s32 padnum;
        PadRecord *pad;
        f32 dx, dz, d, diff;

        switch (def->type)
        {
            case PROPDEF_GUARD:
                padnum = ((GuardRecord *) def)->PadID;
                break;
            case PROPDEF_KEY:
            case PROPDEF_COLLECTABLE:
            case PROPDEF_AMMO:
            case PROPDEF_ARMOUR:
                padnum = ((ObjectRecord *) def)->pad;
                break;
            default:
                continue;
        }
        if (padnum < 0)
        {
            continue;
        }
        pad = gevrWarpPad(padnum);
        if (pad->stan == NULL)
        {
            continue;
        }
        dx = pad->pos.x - dish->x;
        dz = pad->pos.z - dish->z;
        d = sqrtf(dx * dx + dz * dz);
        diff = fabsf(d - target);
        if (best < 0 || diff < bestdiff)
        {
            best = padnum;
            bestdiff = diff;
        }
    }
    if (best >= 0)
    {
        PadRecord *pad = gevrWarpPad(best);
        f32 dx = pad->pos.x - dish->x, dz = pad->pos.z - dish->z;

        sysLogPrintf(LOG_NOTE, "warphook: fog reach %.0f; pad %d is %.0f from the dish", g_ScaledFarFogIntensity,
                     best, sqrtf(dx * dx + dz * dz));
    }
    return best;
}

static void gevrWarpProbe(s32 inlevel)
{
    static u32 tick;
#ifdef GEVR_PC
    const char *path = "gevr_warp.txt";   /* the PC and Apple games' own folder, as gevr_cheat.txt */
#else
    const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_warp.txt";
#endif
    s32 padnum = -1;
    FILE *fp;
    PadRecord *pad;
    coord3d pos;
    StandTile *stan;
    f32 facing;
    PropRecord *pr;
    char word[32];
    coord3d dish;
    s32 facedish = FALSE;
    s32 model = -1;
    f32 reach = 0.0f;
    f32 at = 0.0f;   /* "at x y z degrees": the facing a "where" line logged */

    if (!inlevel || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL || (++tick % 30) != 0)
    {
        return;
    }
    fp = fopen(path, "r");
    if (fp == NULL)
    {
        return;
    }
    word[0] = 0;
    if (fscanf(fp, "%31s", word) != 1)
    {
        word[0] = 0;
    }
    if (strcmp(word, "guard") == 0 && fscanf(fp, "%f", &reach) != 1)
    {
        reach = 350.0f;
    }
    if (strcmp(word, "near") == 0 && fscanf(fp, "%d %f", &model, &reach) != 2)
    {
        model = -1;
    }
    if (strcmp(word, "at") == 0 && fscanf(fp, "%f %f %f %f", &dish.x, &dish.y, &dish.z, &at) != 4)
    {
        word[0] = 0;
    }
    fclose(fp);
    unlink(path);
    if (strcmp(word, "sevdish") == 0)
    {
        padnum = gevrWarpNearDish(&dish, -1, 0.0f);
        facedish = TRUE;
    }
    else if (strcmp(word, "guard") == 0)
    {
        padnum = gevrWarpNearDish(&dish, -2, reach);
        facedish = TRUE;
    }
    else if (strcmp(word, "near") == 0 && model >= 0)
    {
        padnum = gevrWarpNearDish(&dish, model, reach);
        facedish = TRUE;
    }
    else if (strcmp(word, "at") == 0)
    {
        /* the floor tile under the spot: walked to from the nearest pad's on its level */
        s32 p;
        f32 bestd = 1e30f;

        for (p = 0; p < 4000 && g_CurrentSetup.pads != NULL && g_CurrentSetup.pads[p].plink != NULL; p++)
        {
            PadRecord *cand = &g_CurrentSetup.pads[p];
            f32 dx = cand->pos.x - dish.x, dz = cand->pos.z - dish.z;

            if (cand->stan != NULL && fabsf(cand->pos.y - dish.y) < 300.0f && dx * dx + dz * dz < bestd)
            {
                bestd = dx * dx + dz * dz;
                padnum = p;
            }
        }
    }
    else if (sscanf(word, "%d", &padnum) != 1)
    {
        padnum = -1;
    }
    if (padnum < 0)
    {
        return;
    }

    pad = gevrWarpPad(padnum);
    pos = pad->pos;
    stan = pad->stan;
    facing = atan2f(pad->look.x, pad->look.z);
    if (strcmp(word, "at") == 0 && stan != NULL)
    {
        walkTilesBetweenPoints_NoCallback(&stan, pos.x, pos.z, dish.x, dish.z);
        pos = dish;
        facing = at * (M_PI_F / 180.0f);
    }
    if (facedish)
    {
        facing = atan2f(dish.x - pos.x, dish.z - pos.z);
    }
    pr = g_CurrentPlayer->prop;

    if (stan == NULL)
    {
        /* standing off the floor tiles crashed the stereo aim trace (Dam pad 111) */
        sysLogPrintf(LOG_WARNING, "warphook: pad %d has no floor tile", padnum);
        return;
    }
    sub_GAME_7F03D058(pr, FALSE);
    if (chrAdjustPosForSpawn(&pos, &stan, facing, TRUE) && stan != NULL)
    {
        pr->pos = pos;
        pr->stan = stan;
        g_CurrentPlayer->field_488.collision_position = pos;
        g_CurrentPlayer->field_488.current_tile_ptr = stan;
        g_CurrentPlayer->vv_theta = gevrWrapDegrees(facing * (180.0f / M_PI_F));
        bondviewUpdatePlayerRoom(g_CurrentPlayer);
        gevrNotifyTeleport();
        sysLogPrintf(LOG_NOTE, "warphook: pad %d -> %.0f %.0f %.0f", padnum, pos.x, pos.y, pos.z);
    }
    else
    {
        sysLogPrintf(LOG_WARNING, "warphook: pad %d has no room to stand", padnum);
    }
    sub_GAME_7F03D058(pr, TRUE);
}

/*
 * input.c: X in the menu-hold prompt switched the texture pack; say which way
 * with the game's own bottom message. Outside a level the note is dropped.
 */
extern s32 gevrTexpackToggleMsg;
extern s32 gevrMicToggleMsg;   /* input.c: the Menu + B chord, 1 muted, 2 on */
extern char gevrModeToastText[48];
extern s32 gevrModeToastPending;
extern void gevrHudmsgBottomLive(char *mess);
extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
static void gevrTexpackMessage(s32 inlevel)
{
    static char msg[64];
    s32 m = gevrTexpackToggleMsg;
    s32 mic = gevrMicToggleMsg;
    s32 toast = gevrModeToastPending;

    if (m == 0 && mic == 0 && toast == 0)
    {
        return;
    }
    gevrTexpackToggleMsg = 0;
    gevrMicToggleMsg = 0;
    gevrModeToastPending = 0;
    if (!inlevel || g_CurrentPlayer == NULL)
    {
        return;
    }
    if (toast != 0 && gevrModeToastText[0] != '\0')
    {
        strncpy(msg, gevrModeToastText, sizeof(msg) - 1);
        msg[sizeof(msg) - 1] = '\0';
        gevrModeToastText[0] = '\0';
    }
    else if (mic != 0)
    {
        strcpy(msg, mic == 1 ? "Microphone muted" : "Microphone on");
    }
    else
    {
        strcpy(msg, m == 3 ? "HD textures on" : m == 2 ? "HD textures off" : "No HD texture pack");
        trigger_haptic_vibration_c(0, 0.30f, 0.03f);
        trigger_haptic_vibration_c(1, 0.30f, 0.03f);
    }
    gevrHudmsgBottomLive(msg);
    if (g_musicSfxBufferPtr != NULL)
    {
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
    }
}

void gevrStereoFrame(s32 inlevel)
{
    s32 opening;

    gevrTexpackMessage(inlevel);
    gevrCheatProbe(inlevel);
    gevrWarpProbe(inlevel);
    opening = gevrWatchOpeningByGesture(inlevel);
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    extern int gevrLocalViewCount(void);
    struct player *pl = (netIsActive() && netGetLocalSlot() >= 0 && g_playerPointers[netGetLocalSlot()]) ? g_playerPointers[netGetLocalSlot()] : g_CurrentPlayer;
    s32 want = inlevel
        && VrPlayMode != 0
        && gevrVrReady()
        && pl != NULL
        && (gevrLocalViewCount() == 1)
        /* Multiplayer plays in CAMERAMODE_NONE: bondviewAdvanceCameraMode
         * leaves it there after the CAMERAMODE_MP swirl, and MoveBond runs in
         * it. Demanding FP kept an online match on the screen, and holding
         * the right stick click could not switch it (user, #62). */
        && (g_CameraMode == CAMERAMODE_FP || (netIsActive() && g_CameraMode == CAMERAMODE_NONE))
        && pl->cameramode != 1
        && (pl->pause_state == 0 || opening)
        && !pl->bonddead;

    if (want && !s_gevrStereoWas)
    {
        gevrStereoRecenter();
        sysLogPrintf(LOG_NOTE, "stereo: on (theta %.1f)", pl->vv_theta);
    }
    else if (!want && s_gevrStereoWas)
    {
        /* Back to the screen: hang it where the player is looking now. The
         * watch too, once (#385: it opened where the screen was last placed,
         * beside or behind a player who had turned round since), but not when
         * the screen is already about in view, so it does not jump for nothing.
         * It stays put after that: no head-following (user, 2026-10-04). */
        if (pl == NULL || pl->watch_animation_state == 0)
        {
            vr_screen_recenter();
        }
        else
        {
            vr_screen_recenter_unless_in_view(30.0f);
        }
        sysLogPrintf(LOG_NOTE, "stereo: off");
    }

    if (want)
    {
        f32 x = pl->watch_animation_state != 0 || pl->mpmenuon ? 0.0f : gevrVrTurnAxis();

        {
            extern int vr_mr_diorama_active(void);
            if (!vr_mr_diorama_active())
            {
                gevrVrSetWorldScale(GEVR_UNITS_PER_METRE * D_800364CC);
            }
        }

        if (gevrVrTakeRecenter())
        {
            gevrStereoRecenter();
        }

        /* PD joy_for_vr; in the tank the left stick turns the tank and the view rides on it (#28) */
        if (g_PlayerIsInTank == 1)
        {
            s_gevrSnapArmed = TRUE;
        }
        else if (vr_mr_diorama_active())
        {
            /* Fixed-stage Twin-Stick Shooter controls for Tabletop Diorama:
             * - Default (Right Grip released):
             *     Left stick runs/strafes Bond in 360 deg relative to your viewpoint.
             *     Right stick aims Bond directly in 360 deg with 3D sight + vertical auto-aim.
             * - Holding Right Grip + Right Stick:
             *     Left/Right orbits/rotates the entire Diorama stage around Bond!
             *     Up/Down tilts manual vertical aim pitch up/down.
             * - Holding Both Grips: move, twist-rotate, and resize the Diorama board. */
            extern int vr_mr_diorama_viewer_yaw(float *yawDegOut);
            extern void vr_mr_diorama_orbit(float deltaRad);
            extern int vr_mr_room_bond_active(void);
            extern f32 gevrMoveStickX, gevrMoveStickY;
            extern f32 gevrMrAimStickX, gevrMrAimStickY;
            extern int gevrMrDioramaPitchHold;
            f32 viewYawDeg = s_gevrBaseYaw;
            f32 dt = g_GlobalTimerDelta / 60.0f;
            if (dt < 0.004f) dt = 0.004f;
            if (dt > 0.05f)  dt = 0.05f;
            if (s_gevrMrSightTimer > 0.0f)
            {
                s_gevrMrSightTimer -= dt;
                if (s_gevrMrSightTimer < 0.0f) s_gevrMrSightTimer = 0.0f;
            }
            {
                /* The aim line (vr_mr_set_aim_line) is part of the crosshair (owner,
                 * 2026-12-01): it shows only while the sight does (the right stick aiming,
                 * or firing: gevrMrDioramaShowSight, gunfire.c), from Bond's gun to the
                 * sight's point, where the shot lands. The sight's cache is view space:
                 * its world copy is the one that goes into the room. */
                extern void vr_mr_set_aim_line(int on, const float from[3], const float to[3]);
                extern int vr_mr_world_to_play(const float worldPos[3], float outPlay[3]);
                extern s32 gevrStereoAimCachedWorld(s32 hand, coord3d *out);
                extern int VrAimSight;
                coord3d aimAt;
                float from[3], to[3];
                const s32 armed = pl->hands[GUNRIGHT].weaponnum > ITEM_FIST;
                const f32 mdx = s_gevrDioMuzzle.x - pl->field_488.pos.x;
                const f32 mdy = s_gevrDioMuzzle.y - pl->field_488.pos.y;
                const f32 mdz = s_gevrDioMuzzle.z - pl->field_488.pos.z;
                /* (a gun more than 1.5 m from his eye is no reading of it: the eye then) */
                const coord3d *start = (s_gevrDioMuzzleFrames <= 2 && mdx * mdx + mdy * mdy + mdz * mdz < 150.0f * 150.0f)
                    ? &s_gevrDioMuzzle : &pl->field_488.pos;
                const int line = armed && VrAimSight && gevrMrDioramaShowSight() && !vr_mr_room_bond_active()
                    && pl->watch_animation_state == 0 && !pl->mpmenuon && !pl->bonddead
                    && gevrStereoAimCachedWorld(GUNRIGHT, &aimAt)
                    && vr_mr_world_to_play(start->f, from) && vr_mr_world_to_play(aimAt.f, to);
                if (s_gevrDioMuzzleFrames < 1000) s_gevrDioMuzzleFrames++;
                vr_mr_set_aim_line(line, from, to);
            }
            if (!vr_mr_room_bond_active() && pl->watch_animation_state == 0 && !pl->mpmenuon)
            {
                f32 rx = gevrMrAimStickX, ry = gevrMrAimStickY;
                f32 lx = gevrMoveStickX,  ly = gevrMoveStickY;
                f32 rMag = sqrtf(rx * rx + ry * ry);
                f32 lMag = sqrtf(lx * lx + ly * ly);
                vr_mr_diorama_viewer_yaw(&viewYawDeg);

                if (gevrMrDioramaPitchHold)
                {
                    /* Right Grip held: Right Stick Left/Right cleanly orbits the Diorama
                     * stage around Bond (never leaves stray pitch drift); clean vertical
                     * push (|ry| > 0.40, |rx| < 0.25) tilts manual aim pitch up/down. */
                    if (fabsf(rx) > 0.16f)
                    {
                        vr_mr_diorama_orbit(rx * 2.2f * dt);
                        s_gevrMrDioramaPitch *= 0.78f;
                        if (fabsf(s_gevrMrDioramaPitch) < 0.005f) s_gevrMrDioramaPitch = 0.0f;
                    }
                    else if (fabsf(ry) > 0.40f)
                    {
                        s_gevrMrDioramaPitch += ry * 1.45f * dt;
                        if (s_gevrMrDioramaPitch >  1.05f) s_gevrMrDioramaPitch =  1.05f;
                        if (s_gevrMrDioramaPitch < -1.05f) s_gevrMrDioramaPitch = -1.05f;
                        s_gevrMrSightTimer = 0.45f;
                    }
                    if (lMag > 0.20f)
                    {
                        vr_mr_diorama_viewer_yaw(&viewYawDeg);
                        f32 moveYaw = gevrWrapDegrees(viewYawDeg + atan2f(lx, ly) * (180.0f / M_PI_F));
                        f32 diff = moveYaw - s_gevrBaseYaw;
                        while (diff >  180.0f) diff -= 360.0f;
                        while (diff < -180.0f) diff += 360.0f;
                        f32 alpha = 0.22f * g_GlobalTimerDelta;
                        if (alpha > 1.0f) alpha = 1.0f;
                        s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw + diff * alpha);
                    }
                }
                else
                {
                    s_gevrMrDioramaPitch *= 0.78f;
                    if (fabsf(s_gevrMrDioramaPitch) < 0.005f) s_gevrMrDioramaPitch = 0.0f;
                    if (rMag > 0.20f)
                    {
                        f32 targetYaw = gevrWrapDegrees(viewYawDeg + atan2f(rx, ry) * (180.0f / M_PI_F));
                        f32 diff = targetYaw - s_gevrBaseYaw;
                        while (diff >  180.0f) diff -= 360.0f;
                        while (diff < -180.0f) diff += 360.0f;
                        f32 alpha = 0.42f * g_GlobalTimerDelta;
                        if (alpha > 1.0f) alpha = 1.0f;
                        s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw + diff * alpha);
                        s_gevrMrSightTimer = 0.45f;
                    }
                    else if (lMag > 0.20f)
                    {
                        f32 moveYaw = gevrWrapDegrees(viewYawDeg + atan2f(lx, ly) * (180.0f / M_PI_F));
                        f32 diff = moveYaw - s_gevrBaseYaw;
                        while (diff >  180.0f) diff -= 360.0f;
                        while (diff < -180.0f) diff += 360.0f;
                        f32 alpha = 0.22f * g_GlobalTimerDelta;
                        if (alpha > 1.0f) alpha = 1.0f;
                        s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw + diff * alpha);
                    }
                }
                if (pl->hands[GUNRIGHT].field_87D || pl->hands[GUNLEFT].field_87D)
                {
                    s_gevrMrSightTimer = 0.45f;
                }
            }
            s_gevrSnapArmed = TRUE;
        }
        else if (VrUseSnapTurn != 0.0f)
        {
            if (fabsf(x) < 0.1f)
            {
                s_gevrSnapArmed = TRUE;
            }
            if (s_gevrSnapArmed && fabsf(x) > 0.5f)
            {
                s_gevrBaseYaw += (x > 0.0f ? 1.0f : -1.0f) * VrUseSnapTurn;
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SNAP); /* a comfort snap must remain instantaneous */
                s_gevrSnapArmed = FALSE;
                /* the comfort ring closes on the frame that shows the new heading (gevrStereoVignette) */
                s_gevrSnapVignetteHold = GEVR_SNAP_VIGNETTE_HOLD;
            }
        }
        else
        {
            s_gevrBaseYaw += x * GEVR_TURN_DEG_PER_TICK * g_GlobalTimerDelta;
            s_gevrSnapArmed = TRUE;
        }
        s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw);

        /* Pausing stops body movement, but never the six-degree head pose.
         * Keep this view offset separate from the collision/replicated body. */
        f32 head[3];
        gevrVrHeadPosCm(head);
        s_gevrMenuOffset.x = s_gevrMenuOffset.y = s_gevrMenuOffset.z = 0;
        if (netIsActive() && pl->mpmenuon && s_gevrMenuHeadValid) {
            s_gevrMenuOffset.x = head[0] - s_gevrMenuHead[0];
            s_gevrMenuOffset.y = head[1] - s_gevrMenuHead[1];
            s_gevrMenuOffset.z = head[2] - s_gevrMenuHead[2];
            f32 half = -s_gevrBaseYaw * (M_PI_F / 180.0f) * 0.5f;
            f32 body[4] = {0, sinf(half), 0, cosf(half)};
            gevrRotateByQuat(&s_gevrMenuOffset, body);
        } else {
            for (s32 j=0;j<3;j++) s_gevrMenuHead[j] = head[j];
            s_gevrMenuHeadValid = TRUE;
        }

        /* The camera takes the newest head pose, located after this frame's tick,
         * and the compositor is told which pose that was (vr_openxr.cpp). */
        gevrVrSnapshotCameraPose();
        gevrStereoLook(&s_gevrCamLook, &s_gevrCamUp);
        {
            static struct player *lastPlayer;
            static s32 lastStage = -1, lastPaused = -1, lastTank = -1;
            static u32 lastTeleport;
            const s32 stage = bossGetStageNum();
            const s32 paused = g_ClockTimer == 0 || pl->watch_animation_state != 0 || pl->mpmenuon;
            f32 tracking[3] = {s_gevrPhysicalWalk[0], 0, s_gevrPhysicalWalk[2]};
            f32 height = gevrStereoHeadHeight();
            /* Physical ducking is already carried by the body's Y; rising is
             * added to the camera later. Neither should acquire extra delay. */
            if (height < 0) tracking[1] = height;
            if (lastPlayer != pl || lastStage != stage)
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_CONTEXT);
            else if (lastPaused != paused)
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_PAUSE);
            else if (lastTank != g_PlayerIsInTank)
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TANK);
            else if (lastTeleport != g_gevrTeleportEpoch)
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TELEPORT);
            /* Aboard the Dam speedboat, Bond is set on its deck each tick and the
             * hull drawn where it is: the view smoothed between ticks ran ahead
             * of the hull, which shook as it went (user, 2026-10-15) */
            else if (gevrDamBoatAboard())
                gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TANK);
            lastPlayer = pl; lastStage = stage; lastPaused = paused;
            lastTank = g_PlayerIsInTank; lastTeleport = g_gevrTeleportEpoch;
            {
                extern int vr_mr_active(void);
extern int vr_mr_room_bond_active(void);
                extern int vr_mr_wants_third_person(void);
                if (gevrSpectating() || gevrCoopLocalDowned() || vr_mr_wants_third_person()) gevrVrLocomotionResetReason(GEVR_LOCO_RESET_CONTEXT);
                else gevrVrLocomotionSnapshot(pl->field_488.pos.f, tracking, s_gevrBaseYaw,
                                             (u32)currentFrameCounter);
            }
        }
    }
    else gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SCREEN);

    s_gevrStereoWas = want;
    g_gevrStereo = want;
    g_gevrFlatScreen = !(VrPlayMode != 0 && gevrVrReady() && gevrLocalViewCount() == 1);
    gevrVrScreenMode = !want;
}

/*
 * Controller aim (Perfect Dark VR vr_gun_pos_rot / bgunSwivel): in stereo the
 * right gun is placed by the right controller and aims where it points.
 *
 * Axes of the OpenXR grip pose, as measured on the headset (HANDOFF 50):
 * -Z runs up through the thumb side of the fist, the barrel of a held pistol
 * is the grip's -Y and +X is the holder's right, for either hand. (Reasoned
 * from the spec text instead, +Y came out as the barrel; the gun then aimed
 * backwards.) GoldenEye's viewmodel is built facing +Z, its barrel and muzzle
 * node along +Z and its +X on the gun's left: the flat game turns it round
 * with its align matrix (matrix_4x4_align toward the aim point). So the
 * model's X/Y/Z are the holder's left/up/forward: -right, up, -back.
 *
 * Camera space is view space, world x the level's view scale, so metres
 * become GEVR_UNITS_PER_METRE * D_800364CC units, as for the eye separation.
 *
 * Size, measured: at GoldenEye's own scale (row scale 0.1) the PP7's muzzle
 * node sits 35.5 camera units ahead of the model origin, 1.77 m on the Dam.
 * The origin is off-screen near the wrist (flat gunofs 10.9,-20.6,-33.4), so
 * origin-to-muzzle is forearm plus pistol, about 30 cm: 0.17 of GoldenEye's
 * scale. (GEVR PC's 0.5 was relative to its own renderer.) The model origin
 * then lies about 12 cm behind the fist, so the fist, not the origin, goes
 * on the controller; GunOffX/Y/Z in goldeneye-vr.ini trim from there.
 *
 * That 0.17 is in view units, and a view unit is 1 / D_800364CC cm: 5 cm on
 * the Dam and Surface (level visibility 0.2), 1 cm everywhere else (1.0).
 * Held at 0.17 view units the guns, hands, gadgets and casings came out a
 * fifth of their size on every other level (issues #1, #5). The size is
 * kept in centimetres instead: 0.17 x 5 = 0.85 cm per model-row unit.
 */
#define GEVR_VIEWMODEL_CM 0.85f
#define GEVR_GRIP_TO_ORIGIN_CM 12.0f

static s32 s_gevrTwoHandGun = GUNRIGHT;   /* the slot holding the supported gun */
static f32 s_gevrTwoHandAmt;   /* issue #35: the two-handed hold, eased 0..1 (gevrStereoTwoHandUpdate) */
static void gevrTwoHandAim(const f32 pos[3], f32 right[3], f32 up[3], f32 back[3]);
static s32 gevrCoopTankTaken(struct PropRecord *prop);   /* a teammate drives this tank (co-op) */
f32 gevrScopeMagnification(void);

static s32 gevrGripAxesRaw(s32 ctrl, f32 pos[3], f32 right[3], f32 up[3], f32 back[3])
{
    f32 q[4];
    f32 x, y, z, w;
    s32 i;

    if (!gevrVrGripPoseCamera(ctrl, pos, q))
    {
        return FALSE;
    }

    x = q[0]; y = q[1]; z = q[2]; w = q[3];

    /*
     * The holder's right, up and back in view space: grip +X, -Z and +Y
     * (columns of the rotation matrix). Measured on the headset: the barrel
     * is the grip's -Y and +X is the holder's right for either hand.
     */
    right[0] = 1.0f - 2.0f * (y * y + z * z);
    right[1] = 2.0f * (x * y + w * z);
    right[2] = 2.0f * (x * z - w * y);
    up[0] = -(2.0f * (x * z + w * y));
    up[1] = -(2.0f * (y * z - w * x));
    up[2] = -(1.0f - 2.0f * (x * x + y * y));
    back[0] = 2.0f * (x * y - w * z);
    back[1] = 1.0f - 2.0f * (x * x + z * z);
    back[2] = 2.0f * (y * z + w * x);

    for (i = 0; i < 3; i++)
    {
        pos[i] *= GEVR_UNITS_PER_METRE * D_800364CC;
    }

    return TRUE;
}

/* Every user of the gun hand's axes comes through here - the gun, its shots,
 * sight, muzzle and scope - so the two-handed aim (issue #35) turns them all,
 * as Perfect Dark VR's vrBuildGunRotation is the one writer of the gun's
 * rotation. */
static s32 gevrGripAxes(s32 ctrl, f32 pos[3], f32 right[3], f32 up[3], f32 back[3])
{
    if (!gevrGripAxesRaw(ctrl, pos, right, up, back))
    {
        return FALSE;
    }
    if (ctrl == 1 - s_gevrTwoHandGun && s_gevrTwoHandAmt > 0.001f)
    {
        gevrTwoHandAim(pos, right, up, back);
    }
    return TRUE;
}

/*
 * Stereo gadgets in the hand (gunfire.c s_gevrHiddenShown): the flat game
 * never drew these G models, so they have no in-hand pose. Per item: an
 * offset from the gun matrix's origin (the wrist, GEVR_GRIP_TO_ORIGIN_CM
 * behind the fist) along the model's own left/up/forward in cm, a turn in
 * the model frame (degrees about its X, Y, Z), a size factor, and whether
 * the fist is drawn round it (a model that is only the object) or not (one
 * that brings its own hand). Model sizes (bounding radius x 0.1 x 0.17,
 * about 20 view units to the metre): mines 4.3 cm, camera 4.5, door decoder
 * 5, bug/modem 9, bomb case 10, grenade 36, plastique 22. None was ever seen
 * in the flat game (the hide flag hides the whole model), so their authored
 * sizes mean nothing: the scales below were set by eye in the headset. The
 * grenade and plastique bring no hand, despite being fist-sized.
 * files/gevr_itempose.txt overrides a line at a time while testing:
 * "item left up fwd rx ry rz scale fist" (item as the ITEM_IDS number).
 * GoldenEye X's hand is another model and holds them otherwise (user: keep
 * the two fits apart): with VrGexGuns its own set, this table bar
 * s_gevrItemPosesGex below, fitted and saved in files/gevr_itempose_gex.txt.
 */
#include <stdio.h>
#include <string.h>

typedef struct
{
    s32 item;
    f32 ofs[3];     /* cm: left, up, forward */
    f32 rot[3];     /* degrees about the model's X, Y, Z */
    f32 scale;
    s32 fist;       /* the hand round it: 0 none, 1 the fist, 2 the taser's hand (#41) */
} GevrItemPose;

static GevrItemPose s_gevrItemPoses[] = {
    { ITEM_TIMEDMINE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, -90.0f }, 1.0f, TRUE },  /* flat against the palm, top out (#19) */
    { ITEM_PROXIMITYMINE, { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, -90.0f }, 1.0f, TRUE },
    { ITEM_REMOTEMINE,    { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, -90.0f }, 1.0f, TRUE },
    { ITEM_BUG,           { 0.0f, 1.0f, 15.0f }, { 0.0f, 0.0f, 0.0f }, 0.67f, TRUE },  /* covert modem: 1.5x too big (user) */
    { ITEM_MICROCAMERA,   { 0.0f, 1.0f, 15.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f, TRUE },
    { ITEM_CAMERA,        { 0.0f, 1.0f, 15.0f }, { 0.0f, 0.0f, 90.0f }, 2.0f, TRUE },   /* tiny at 1 (issue #8) */
    { ITEM_BOMBCASE,      { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 2.0f, TRUE },   /* half size at 1 (user) */
    { ITEM_GOLDENEYEKEY,  { 0.0f, 1.0f, 15.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f, TRUE },
    /* 5x too big, no hand of its own (#8). Held in the taser's hand (#41, hand
     * 2, gunfire.c gevrTaserHandLoad) where the taser's body was: its centre
     * in GtaserZ, x 1 y 79.5 z 57.5 model units at 0.085 cm each. (In the
     * open fist it sat at 2.5, 1, 15, off the palm: #22.) */
    { ITEM_GRENADE,       { 1.51f, 4.45f, 4.71f }, { 0.0f, 0.0f, 0.0f }, 0.193f, 2 },   /* gadget fit (user) */
    { ITEM_PLASTIQUE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.4f, TRUE },
    /* mission devices (no stats of their own, has_no_model). Unturned, the key
     * analyzer and datathief face the eye across the arm, the fist through
     * them (user): turned to lie along the palm. The safecracker case is the
     * bomb case's model. */
    { ITEM_KEYANALYSERCASE, { -0.01f, -13.57f, 13.51f }, { -0.9f, 79.1f, -0.8f }, 2.174f, TRUE },   /* gadget fit (user) */
    { ITEM_SAFECRACKERCASE, { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 2.0f, TRUE },
    { ITEM_DATATHIEF,     { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.7f, TRUE },   /* huge at 2; along the palm, set in the headset (user) */
    { ITEM_BOMBDEFUSER,   { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 2.0f, TRUE },
    { ITEM_DOORDECODER,   { 0.0f, 1.0f, 15.0f }, { 0.0f, 0.0f, 0.0f }, 2.0f, TRUE },
    /* every other item the flat game holds without drawing (has_no_model, but a
     * G model of its own), first guesses for Gun fit: the cases as the key
     * analyzer, flat things as the datathief, sizes from each model's radius.
     * Not the watch's own gadgets: they are worn, not held. */
    { ITEM_BRIEFCASE,     { 4.0f, 1.0f, 16.0f }, { 0.0f, 90.0f, 0.0f }, 2.0f, TRUE },
    { ITEM_WEAPONCASE,    { 4.0f, 1.0f, 16.0f }, { 0.0f, 90.0f, 0.0f }, 2.0f, TRUE },
    { ITEM_KEYCARD,       { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_CREDITCARD,    { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_CIRCUITBOARD,  { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_EXPLOSIVEFLOPPY, { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 1.3f, TRUE },
    { ITEM_MICROFILM,     { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.5f, TRUE },
    { ITEM_CLIPBOARD,     { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.7f, TRUE },
    { ITEM_STAFFLIST,     { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_DOSSIERRED,    { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.7f, TRUE },
    { ITEM_PLANS,         { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 1.5f, TRUE },
    { ITEM_SPYFILE,       { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.9f, TRUE },
    { ITEM_BLUEPRINTS,    { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 1.0f, TRUE },
    { ITEM_MAP,           { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 1.0f, TRUE },
    { ITEM_MONEY,         { 0.0f, 1.0f, 17.0f }, { 90.0f, 90.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_AUDIOTAPE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.8f, TRUE },
    { ITEM_VIDEOTAPE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.7f, TRUE },
    { ITEM_DATTAPE,       { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f, TRUE },
    { ITEM_SPOOLTAPE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_MICROCODE,     { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_BLACKBOX,      { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.85f, TRUE },
    { ITEM_BUGDETECTOR,   { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_POLARIZEDGLASSES, { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 1.3f, TRUE },
    { ITEM_DARKGLASSES,   { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_GASKEYRING,    { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.45f, TRUE },
    { ITEM_KEYYALE,       { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.12f, TRUE },
    { ITEM_KEYBOLT,       { -0.02f, 0.20f, 14.83f }, { -35.1f, -5.2f, -79.6f }, 0.084f, TRUE },   /* gadget fit (user) */
    { ITEM_GOLDBAR,       { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_HEROIN,        { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_LECTRE,        { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_BUNGEE,        { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_LOCKEXPLODER,  { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
    { ITEM_DOOREXPLODER,  { 0.0f, 1.0f, 16.0f }, { 0.0f, 0.0f, 0.0f }, 0.6f, TRUE },
};
/* GoldenEye X's hand's own fits, where they differ from the fist's */
static const GevrItemPose s_gevrItemPosesGex[] = {
    { ITEM_BUG,           { 1.06f, 0.31f, 8.91f }, { 4.2f, -8.2f, -86.2f }, 0.608f, TRUE },  /* covert modem: gadget fit (user) */
};

#define GEVR_ITEMPOSE_COUNT ARRAYCOUNT(s_gevrItemPoses)
/* [0] GoldenEye's fist, [1] GoldenEye X's hand (VrGexGuns) */
static GevrItemPose s_gevrItemPoseSets[2][GEVR_ITEMPOSE_COUNT];
static GevrItemPose s_gevrItemPoseDefaults[2][GEVR_ITEMPOSE_COUNT];
static GevrItemPose s_gevrItemPoseFitSaved[2][GEVR_ITEMPOSE_COUNT];
static s32 s_gevrGadgetFitting;   /* Gun fit is moving a gadget: the file must not undo it */

static const char *const s_gevrItemPoseFiles[2] = {
    "/sdcard/Android/data/com.gevr.port/files/gevr_itempose.txt",
    "/sdcard/Android/data/com.gevr.port/files/gevr_itempose_gex.txt",
};

/* the hands now drawn: GoldenEye X's or GoldenEye's own */
static s32 gevrItemPoseSet(void)
{
    extern int VrGexGuns;   /* vr_settings_defaults.c */

    return VrGexGuns ? 1 : 0;
}

static u64 s_gevrItemPoseNextUs;   /* the gun fit file's next look (gevrItemPose) */
static GevrItemPose *gevrItemPoseFind(s32 item)
{
    static u32 tick;
    static s32 copied;
    static s32 lastSet = -1;
    const s32 set = gevrItemPoseSet();
    GevrItemPose *poses = s_gevrItemPoseSets[set];
    u32 i, k;

    if (!copied)
    {
        memcpy(s_gevrItemPoseSets[0], s_gevrItemPoses, sizeof(s_gevrItemPoses));
        memcpy(s_gevrItemPoseSets[1], s_gevrItemPoses, sizeof(s_gevrItemPoses));
        for (i = 0; i < GEVR_ITEMPOSE_COUNT; i++)
        {
            for (k = 0; k < ARRAYCOUNT(s_gevrItemPosesGex); k++)
            {
                if (s_gevrItemPoseSets[1][i].item == s_gevrItemPosesGex[k].item)
                {
                    s_gevrItemPoseSets[1][i] = s_gevrItemPosesGex[k];
                }
            }
        }
        memcpy(s_gevrItemPoseDefaults, s_gevrItemPoseSets, sizeof(s_gevrItemPoseSets));
        copied = TRUE;
    }

    /* Gun fit's saved poses (and hand edits), re-read every couple of seconds
     * (by the clock: it is asked several times a tick) and when the hands change */
    if ((sysGetMicroseconds() >= s_gevrItemPoseNextUs || set != lastSet) && !s_gevrGadgetFitting)
    {
        s_gevrItemPoseNextUs = sysGetMicroseconds() + 2000000;
        FILE *f = fopen(s_gevrItemPoseFiles[set], "r");

        lastSet = set;

        if (f != NULL)
        {
            GevrItemPose p;

            while (fscanf(f, "%d %f %f %f %f %f %f %f %d", &p.item, &p.ofs[0], &p.ofs[1], &p.ofs[2],
                          &p.rot[0], &p.rot[1], &p.rot[2], &p.scale, &p.fist) == 9)
            {
                for (i = 0; i < GEVR_ITEMPOSE_COUNT; i++)
                {
                    if (poses[i].item == p.item && memcmp(&poses[i], &p, sizeof(p)) != 0)
                    {
                        poses[i] = p;
                        sysLogPrintf(LOG_NOTE, "stereo: item %d pose%s %.1f %.1f %.1f cm, %.0f %.0f %.0f deg, x%.2f, fist %d",
                                     p.item, set ? " (GoldenEye X)" : "", p.ofs[0], p.ofs[1], p.ofs[2], p.rot[0], p.rot[1], p.rot[2], p.scale, p.fist);
                    }
                }
            }
            fclose(f);
        }
    }

    for (i = 0; i < GEVR_ITEMPOSE_COUNT; i++)
    {
        if (poses[i].item == item)
        {
            return &poses[i];
        }
    }
    return NULL;
}

s32 gevrStereoItemShown(s32 item)
{
    extern s32 gevrGexDrawsItem(s32 item);   /* gun.c: GE-X's rig holds it in its own hand */

    return g_gevrStereo && gevrItemPoseFind(item) != NULL && !gevrGexDrawsItem(item);
}

/* gunfire.c, the screen: GoldenEye drew none of these gadgets; with GoldenEye X's
 * models GE-X's hand holds them as the headset's does (user), the gun hand only */
s32 gevrScreenGadget(s32 hand, s32 item)
{
    extern s32 gevrGexDrawsItem(s32 item);   /* gun.c */
    extern int VrGexGuns;   /* vr_settings_defaults.c */

    return !g_gevrStereo && VrGexGuns && hand == GUNRIGHT && gevrItemPoseFind(item) != NULL
        && gevrItemPoseFind(item)->fist != 0 && !gevrGexDrawsItem(item);
}

s32 gevrStereoItemNeedsFist(s32 item)
{
    GevrItemPose *p = gevrItemPoseFind(item);

    return p != NULL && p->fist;
}

/* which hand holds it: 0 none (the model has its own), 1 the fist, 2 the taser's hand (#41) */
s32 gevrStereoItemHand(s32 item)
{
    GevrItemPose *p = gevrItemPoseFind(item);

    return p != NULL ? p->fist : 0;
}

/*
 * Gadget fit: the launcher's Gun fit with a listed gadget in the gun hand
 * (port/src/input.c). The sticks nudge its pose; A writes every pose that
 * differs from the table above to files/gevr_itempose.txt (read back at
 * start), B puts them all back as they were when the fit began.
 */
extern s32 gevrHandGadgetShown(s32 hand);   /* gunfire.c: the hand draws a listed gadget */

s32 gevrGadgetFitItem(void)
{
    s32 item;

    if (!g_gevrStereo || g_CurrentPlayer == NULL)
    {
        return -1;
    }
    item = getCurrentPlayerWeaponId(GUNRIGHT);
    return gevrHandGadgetShown(GUNRIGHT) && gevrItemPoseFind(item) != NULL ? item : -1;
}

void gevrGadgetFitBegin(void)
{
    gevrItemPoseFind(ITEM_UNARMED);   /* the defaults are copied on first use */
    memcpy(s_gevrItemPoseFitSaved, s_gevrItemPoseSets, sizeof(s_gevrItemPoseSets));
    s_gevrGadgetFitting = TRUE;
}

/* cm along the model's left, up, forward; degrees about its X, Y, Z; size times (1 + dscale) */
void gevrGadgetFitNudge(s32 item, f32 left, f32 up, f32 fwd, f32 rx, f32 ry, f32 rz, f32 dscale)
{
    GevrItemPose *p = gevrItemPoseFind(item);
    s32 i;

    if (p == NULL)
    {
        return;
    }
    p->ofs[0] += left;
    p->ofs[1] += up;
    p->ofs[2] += fwd;
    p->rot[0] += rx;
    p->rot[1] += ry;
    p->rot[2] += rz;
    for (i = 0; i < 3; i++)
    {
        if (p->rot[i] > 180.0f) p->rot[i] -= 360.0f;
        if (p->rot[i] < -180.0f) p->rot[i] += 360.0f;
    }
    p->scale *= 1.0f + dscale;
    if (p->scale < 0.02f) p->scale = 0.02f;
    if (p->scale > 8.0f) p->scale = 8.0f;
}

/* keep: 1 saves, 0 puts them back, -1 only stops (the fit is paused or left; its edits stay) */
void gevrGadgetFitEnd(s32 keep)
{
    u32 i;

    s_gevrGadgetFitting = FALSE;
    if (keep < 0)
    {
        return;
    }
    if (!keep)
    {
        memcpy(s_gevrItemPoseSets, s_gevrItemPoseFitSaved, sizeof(s_gevrItemPoseSets));
        return;
    }
    {
        /* the set being fitted, to its own file */
        const s32 set = gevrItemPoseSet();
        FILE *f = fopen(s_gevrItemPoseFiles[set], "w");

        if (f == NULL)
        {
            sysLogPrintf(LOG_WARNING, "stereo: gadget fit not saved, %s won't open", s_gevrItemPoseFiles[set]);
            return;
        }
        for (i = 0; i < GEVR_ITEMPOSE_COUNT; i++)
        {
            const GevrItemPose *p = &s_gevrItemPoseSets[set][i];

            if (memcmp(p, &s_gevrItemPoseDefaults[set][i], sizeof(*p)) != 0)
            {
                fprintf(f, "%d %.2f %.2f %.2f %.1f %.1f %.1f %.3f %d\n", p->item, p->ofs[0], p->ofs[1], p->ofs[2],
                        p->rot[0], p->rot[1], p->rot[2], p->scale, p->fist);
                sysLogPrintf(LOG_NOTE, "stereo: gadget fit kept item %d: %.2f %.2f %.2f cm, %.1f %.1f %.1f deg, x%.3f",
                             p->item, p->ofs[0], p->ofs[1], p->ofs[2], p->rot[0], p->rot[1], p->rot[2], p->scale);
            }
        }
        fclose(f);
    }
}

/* the readout's numbers for the gadget being fit */
s32 gevrGadgetFitPose(s32 item, f32 ofs[3], f32 rot[3], f32 *scale)
{
    GevrItemPose *p = gevrItemPoseFind(item);

    if (p == NULL)
    {
        return FALSE;
    }
    memcpy(ofs, p->ofs, sizeof(p->ofs));
    memcpy(rot, p->rot, sizeof(p->rot));
    *scale = p->scale;
    return TRUE;
}

/* m: the stereo gun matrix (rows the model's left/up/forward times the
 * viewmodel scale, translation the model origin) */
static f32 gevrGunSizeFactor(void);   /* the tiny/big guns cheat, below */

void gevrStereoItemPose(s32 item, Mtxf *m)
{
    GevrItemPose *p = gevrItemPoseFind(item);
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    Mtxf rot, out;
    coord3d r;
    s32 i, j;

    if (p == NULL)
    {
        return;
    }

    for (i = 0; i < 3; i++)
    {
        f32 len = sqrtf(m->m[i][0] * m->m[i][0] + m->m[i][1] * m->m[i][1] + m->m[i][2] * m->m[i][2]);

        if (len > 1e-6f)
        {
            for (j = 0; j < 3; j++)
            {
                m->m[3][j] += p->ofs[i] * cm * gevrGunSizeFactor() * m->m[i][j] / len;
            }
        }
    }

    /* turn in the model's own frame: rows become rot x rows */
    r.x = p->rot[0] * (M_PI_F / 180.0f);
    r.y = p->rot[1] * (M_PI_F / 180.0f);
    r.z = p->rot[2] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&r, &rot);
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            out.m[i][j] = (rot.m[i][0] * m->m[0][j] + rot.m[i][1] * m->m[1][j] + rot.m[i][2] * m->m[2][j]) * p->scale;
        }
    }
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            m->m[i][j] = out.m[i][j];
        }
    }
}

/*
 * gunfire.c gunUpdateAndFire: a gun's camera-space matrix, the right hand's
 * from the right controller and a dual-wielded left one from the left.
 * GoldenEye mirrors the left viewmodel afterwards by negating row 0 (a flip
 * in the model's own frame), so the placement here holds for both hands.
 */
static s32 s_gevrMuzzleValid[2];
static s32 s_gevrMuzzleItem[2];   /* the item whose muzzle it is (gevrHandChopTick) */
static f32 s_gevrMuzzle[2][3];          /* camera space, from the flash node */

extern int VrLeftHandedMode;     /* vr_input.cpp (goldeneye-vr.ini LeftHandedMode) */

/* stereo hand models are drawn mirrored (left-handed mode): cull the other face */
s32 gevrStereoMirrored(void)
{
    return g_gevrStereo && VrLeftHandedMode;
}

/* left-handed mode, stereo or screen: the first-person guns are mirrored */
s32 gevrHandsMirrored(void)
{
    return VrLeftHandedMode;
}

/*
 * Launcher cheat "Tiny guns" / "Big guns" (VrGunSizeCheat 1 / 2): everything
 * held - the viewmodel, fists, gadgets, the watch arm - scales by this about
 * the controller's grip, so the hand stays in the hand. Scaling the models
 * alone shrank them toward their origin 12 cm behind the fist while a
 * gadget kept its full-size reach, and floated off in front.
 */
static f32 gevrGunSizeFactor(void)
{
    extern int VrGunSizeCheat;

    return netGunSizeFactor(netIsActive() ? netActiveGunSize() : VrGunSizeCheat);
}

/* gun.c's unarmed log: the size every hand is drawn at, and where it comes from */
f32 gevrGunSizeNow(s32 *setting, s32 *online)
{
    extern int VrGunSizeCheat;

    *online = netIsActive();
    *setting = *online ? netActiveGunSize() : VrGunSizeCheat;
    return gevrGunSizeFactor();
}

/*
 * Gun fit's look for the hand's gun: GoldenEye's models (0), GoldenEye X's
 * (1) or Bean's (2). Each sits differently in the hand and keeps its own
 * fits (user; Bean's 2026-10-12, its two-handed hold sat low).
 */
int gevrFitLook(int hand)
{
    extern int gevrBeanIsEnabled(void);

    return gevrGexHeld(hand) ? 1 : gevrBeanIsEnabled() ? 2 : 0;
}

/*
 * The gun's fit in the hand (Gun fit), cm right, up and back: GoldenEye's,
 * or for a GoldenEye X or Bean model its own, since those sit differently in
 * the hand (user): fitting one leaves the others.
 */
/* Hand reload's rack (gevr_rack.h; gevrHandReloadTick, below): per gun hand, the
 * empty chamber, a seated magazine's rounds waiting for it, and the off hand
 * on the slide. Here for the gun's placement, which gives with the pull. */
#include "gevr_rack.h"
static GevrRack s_gevrRack[2];

static void gevrGunOff(s32 hand, f32 off[3])
{
    extern float VrBeanGunOff[3];
    /* the gun's own, once Gun fit has moved it (gevr_scope.h) */
    const f32 *own = gevrGunOffOwnOf(gevrFitLook(hand), getCurrentPlayerWeaponId(hand));

    if (gevrGexHeld(hand))
    {
        const f32 *fit = gevrGexGunFit(gevrGexWeaponForHand(hand)->item);
        off[0] = fit[0];
        off[1] = fit[1];
        off[2] = fit[2];
    }
    else if (own != NULL)
    {
        off[0] = own[0];
        off[1] = own[1];
        off[2] = own[2];
    }
    else if (gevrFitLook(hand) == 2)
    {
        off[0] = VrBeanGunOff[0];
        off[1] = VrBeanGunOff[1];
        off[2] = VrBeanGunOff[2];
    }
    else
    {
        off[0] = VrGunOffX;
        off[1] = VrGunOffY;
        off[2] = VrGunOffZ;
    }
}

/* gevrStereoGunMatrixFit: a fit to use in place of the hand's own */
static const f32 *s_gevrGunOffOverride;

s32 gevrStereoGunMatrix(s32 handnum, Mtxf *out)
{
    f32 pos[3], right[3], up[3], back[3];
    f32 size = gevrGunSizeFactor();
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 k = GEVR_VIEWMODEL_CM * cm * size;   /* 0.17 view units on the Dam at normal size */
    s32 ctrl = handnum == GUNRIGHT ? 1 : 0;
    s32 i;
    f32 off[3];

    if (!g_gevrStereo || (handnum != GUNRIGHT && handnum != GUNLEFT))
    {
        return FALSE;
    }

    {
        static s32 had[2] = { -1, -1 };
        s32 have = gevrGripAxes(ctrl, pos, right, up, back);

        if (have != had[handnum])
        {
            sysLogPrintf(LOG_NOTE, "stereo: %s gun %s", handnum == GUNRIGHT ? "right" : "left",
                         have ? "on its controller" : "flat (no controller pose)");
            had[handnum] = have;
        }
        if (!have)
        {
            return FALSE;
        }
    }

    /*
     * Left-handed mode (issue #6): the gun hand is the left controller
     * (vr_input.cpp gevrPhysHand) and the model is mirrored across the
     * holder's left/right, as GoldenEye mirrors a dual-wielded left gun
     * (row 0 negated): its right hand becomes a left hand. The draw swaps
     * face culling to match (VR_CULL_MIRROR, gevrStereoMirrored), and the
     * sideways trim mirrors with it.
     */
    gevrGunOff(handnum, off);
    if (s_gevrGunOffOverride != NULL)
    {
        off[0] = s_gevrGunOffOverride[0];
        off[1] = s_gevrGunOffOverride[1];
        off[2] = s_gevrGunOffOverride[2];
    }
    else if (handnum == GUNRIGHT || handnum == GUNLEFT)
    {
        off[2] += gevrRackNudge(&s_gevrRack[handnum]);   /* racked: it gives with the pull, and jumps as the bolt goes home */
    }
    for (i = 0; i < 3; i++)
    {
        out->m[0][i] = (VrLeftHandedMode ? right[i] : -right[i]) * k;   /* model +X: the gun's left */
        out->m[1][i] = up[i] * k;
        out->m[2][i] = -back[i] * k;    /* model +Z: along the barrel */
        /* fist on the controller, then the ini trim, in the gun's own right/up/back */
        out->m[3][i] = pos[i] + ((VrLeftHandedMode ? -off[0] : off[0]) * right[i] + off[1] * up[i]
                                 + (GEVR_GRIP_TO_ORIGIN_CM + off[2]) * back[i]) * cm * size;
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return TRUE;
}

/* gun.c: the gun matrix as if the hand held something fitted with `off` (cm right, up, back) */
s32 gevrStereoGunMatrixFit(s32 handnum, const f32 off[3], Mtxf *out)
{
    s32 ok;

    s_gevrGunOffOverride = off;
    ok = gevrStereoGunMatrix(handnum, out);
    s_gevrGunOffOverride = NULL;
    return ok;
}

/*
 * gun.c, a GoldenEye X gun reloaded by hand: the off hand's matrix built
 * as the gun hand's is - its controller, the gun's fit, the viewmodel
 * scale and the flat game's 0.1 (gunfire.c) - as if it held the gun, so a
 * magazine in it can be turned as the gun's own is turned in the gun.
 */
s32 gevrStereoOffHandMatrix(Mtxf *out)
{
    f32 pos[3], right[3], up[3], back[3], off[3];
    f32 size = gevrGunSizeFactor();
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 k = GEVR_VIEWMODEL_CM * cm * size * 0.1f;
    s32 i;

    if (!g_gevrStereo || !gevrGripAxesRaw(0, pos, right, up, back))
    {
        return FALSE;
    }
    gevrGunOff(GUNRIGHT, off);
    for (i = 0; i < 3; i++)
    {
        out->m[0][i] = (VrLeftHandedMode ? right[i] : -right[i]) * k;
        out->m[1][i] = up[i] * k;
        out->m[2][i] = -back[i] * k;
        out->m[3][i] = pos[i] + ((VrLeftHandedMode ? -off[0] : off[0]) * right[i] + off[1] * up[i]
                                 + (GEVR_GRIP_TO_ORIGIN_CM + off[2]) * back[i]) * cm * size;
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return TRUE;
}

/* The gun rig's magazine hand follows whichever controller is free. */
s32 gevrStereoReloadHandMatrix(Mtxf *out)
{
    const s32 gunHand = gevrReloadSupportGun();
    const s32 mirrored = VrLeftHandedMode != (gunHand == GUNLEFT);
    f32 pos[3], right[3], up[3], back[3], off[3];
    f32 size = gevrGunSizeFactor();
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 k = GEVR_VIEWMODEL_CM * cm * size * 0.1f;
    s32 i;

    if (!g_gevrStereo || !gevrGripAxesRaw(gunHand, pos, right, up, back))
    {
        return FALSE;
    }
    gevrGunOff(gunHand, off);
    for (i = 0; i < 3; i++)
    {
        out->m[0][i] = (mirrored ? right[i] : -right[i]) * k;
        out->m[1][i] = up[i] * k;
        out->m[2][i] = -back[i] * k;
        out->m[3][i] = pos[i] + ((mirrored ? -off[0] : off[0]) * right[i] + off[1] * up[i]
                                 + (GEVR_GRIP_TO_ORIGIN_CM + off[2]) * back[i]) * cm * size;
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return TRUE;
}

/*
 * Stereo: the left arm is Bond's own - the suited forearm and hand with the
 * watch from the pause animation (Csuit_lf_handZ, ITEM_SUIT_LF_HAND, what
 * the game shows when you raise the watch), on the left controller while the
 * left hand holds nothing. The watch keeps the mission time.
 *
 * Posed with the game's own watch animation (ANIM_DATA_bond_watch, frame
 * GEVR_WATCHARM_FRAME: arm raised), computed at the origin, then moved
 * rigidly so the wrist (root joint SKEL_LF_WRIST_ER) sits on the controller:
 * C = inverse(root) * wanted, every matrix times C. The wrist frame is the one
 * the pause gives it when it turns the watch to the camera
 * (matrix_4x4_set_basis_and_position_target): local +Y is the watch face,
 * +X toward the fingers, Z = X x Y. On the controller the fingers point
 * along the barrel and the watch face is the back of the left hand, which
 * faces the holder's left. The size is calibrated once from the model:
 * wrist-to-elbow is made a real forearm (GEVR_FOREARM_M).
 */
#include <stdlib.h>                         /* malloc: a pointer, not an implicit int */
char *get_ptr_item_text_call_line(ITEM_IDS item);           /* gun.c */
ModelFileHeader *get_ptr_weapon_model_header_line(ITEM_IDS weapon);
void matrix_4x4_7F058C64(void);                             /* matrixmath */
void matrix_4x4_7F058C88(void);
#define GEVR_WATCHARM_MODELSIZE 0x18000     /* gun.c: Csuit_lf_handZ expands to 0x16F9C */
#define GEVR_WATCHARM_BUFSIZE   0x30000
#define GEVR_WATCHARM_FRAME     20.0f
#define GEVR_FOREARM_M          0.26f
#define GEVR_WRIST_BEHIND_CM    6.0f
#define GEVR_WATCHARM_ELBOW     8           /* SKEL_LF_ELBOW_ER's matrix */


static u8 *s_gevrWatchBuf;
static struct texpool s_gevrWatchPool;
static ModelFileHeader s_gevrWatchHeader;
static Model s_gevrWatchModel;
static u32 s_gevrWatchRw[192];
static s32 s_gevrWatchStage = -1;
static s32 s_gevrWatchReady;
static f32 s_gevrWatchScale;               /* 0 until calibrated */
static f32 s_gevrWatchFaceCm[3];           /* the face's centre from the wrist, in the wrist frame (#31) */
static s32 s_gevrWatchFaceKnown;
static f32 s_gevrWatchStatusRadius, s_gevrWatchStatusPlane;

/* Measure the dial from the loaded model, never from a second arm or guessed
 * world offset. The clock pivot is in the root wrist's model coordinates. */
static void gevrWatchStatusFit(void)
{
    ModelNode *face = s_gevrWatchHeader.Switches[3]->Data->Switch.Controls;
    const f32 *pivot = (const f32 *)s_gevrWatchHeader.Switches[0]->Data;
    s_gevrWatchStatusRadius = 0;
    if (!face || (face->Opcode & 0xff) != 4 || !face->Data) return;
    ModelRoData_DisplayListRecord *dl = &face->Data->DisplayList;
    if (!dl->Vertices || !dl->numVertices) return;
    f32 minx = 32767, maxx = -32768, minz = 32767, maxz = -32768, top = -32768;
    for (s32 i = 0; i < dl->numVertices; i++) {
        coord16 p = dl->Vertices[i].coord;
        if (p.x < minx) minx = p.x;
        if (p.x > maxx) maxx = p.x;
        if (p.z < minz) minz = p.z;
        if (p.z > maxz) maxz = p.z;
        if (p.y > top) top = p.y;
    }
    f32 radius = fminf(fminf(pivot[0] - minx, maxx - pivot[0]),
                       fminf(pivot[2] - minz, maxz - pivot[2]));
    if (radius > 0) {
        s_gevrWatchStatusRadius = radius * 0.94f;
        /* Above the dial, below even the second hand: keep the clock visible. */
        s_gevrWatchStatusPlane = top + 0.25f;
    }
}

static Gfx *gevrRenderWatchStatus(Gfx *gdl, const Mtxf *wrist);

static s32 gevrLeftWatchLoad(void)
{
    ModelFileHeader *tmpl;
    s8 *name;

    if (s_gevrWatchReady && s_gevrWatchStage == bossGetStageNum())
    {
        return TRUE;
    }
    s_gevrWatchReady = FALSE;
    s_gevrWatchStage = bossGetStageNum();

    tmpl = get_ptr_weapon_model_header_line(ITEM_SUIT_LF_HAND);
    name = get_ptr_item_text_call_line(ITEM_SUIT_LF_HAND);
    if (tmpl == NULL || name == NULL)
    {
        return FALSE;
    }
    if (s_gevrWatchBuf == NULL)
    {
        s_gevrWatchBuf = malloc(GEVR_WATCHARM_BUFSIZE);
        if (s_gevrWatchBuf == NULL)
        {
            return FALSE;
        }
    }
    s_gevrWatchHeader = *tmpl;
    texInitPool(&s_gevrWatchPool, s_gevrWatchBuf + GEVR_WATCHARM_MODELSIZE, GEVR_WATCHARM_BUFSIZE - GEVR_WATCHARM_MODELSIZE);
    load_object_fill_header(&s_gevrWatchHeader, (u8 *)name, s_gevrWatchBuf, GEVR_WATCHARM_MODELSIZE, &s_gevrWatchPool);
    modelCalculateRwDataLen(&s_gevrWatchHeader);
    if (s_gevrWatchHeader.RootNode == NULL || s_gevrWatchHeader.numRecords > 0x32 || s_gevrWatchHeader.numMatrices < 4
        || s_gevrWatchHeader.numSwitches < 4 || !s_gevrWatchHeader.Switches)
    {
        sysLogPrintf(LOG_ERROR, "stereo: watch arm did not load (%d records, %d matrices)",
                     s_gevrWatchHeader.numRecords, s_gevrWatchHeader.numMatrices);
        return FALSE;
    }

    animInit(&s_gevrWatchModel, &s_gevrWatchHeader, s_gevrWatchRw);
    modelSetScale(&s_gevrWatchModel, g_gevrRetailChrRecords[41].scale * 0.10000001f);   /* as the pause's (sub_GAME_7F07E7CC) */
    modelSetAnimation(&s_gevrWatchModel, (ModelAnimation *)&ptr_animation_table->data[(uintptr_t)&ANIM_DATA_bond_watch], 0, 0.0f, 0.0f, 0.0f);
    s_gevrWatchScale = 0.0f;
    gevrWatchStatusFit();
    sysLogPrintf(LOG_NOTE, "stereo: watch arm loaded (%s, %d matrices, %d anim frames)",
                 name, s_gevrWatchHeader.numMatrices, s_gevrWatchModel.anim ? s_gevrWatchModel.anim->unk04 : -1);
    s_gevrWatchReady = TRUE;
    return TRUE;
}

/* row-vector affine helpers: out = a then b */
static void gevrMtxMul(const Mtxf *a, const Mtxf *b, Mtxf *out)
{
    Mtxf r;
    s32 i, j;
    for (i = 0; i < 4; i++)
    {
        for (j = 0; j < 4; j++)
        {
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
        }
    }
    *out = r;
}

static s32 gevrMtxInvAffine(const Mtxf *m, Mtxf *out)
{
    f32 a = m->m[0][0], b = m->m[0][1], c = m->m[0][2];
    f32 d = m->m[1][0], e = m->m[1][1], f = m->m[1][2];
    f32 g = m->m[2][0], h = m->m[2][1], k = m->m[2][2];
    f32 det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
    f32 id;
    s32 j;
    if (fabsf(det) < 1e-12f)
    {
        return FALSE;
    }
    id = 1.0f / det;
    out->m[0][0] = (e * k - f * h) * id; out->m[0][1] = (c * h - b * k) * id; out->m[0][2] = (b * f - c * e) * id;
    out->m[1][0] = (f * g - d * k) * id; out->m[1][1] = (a * k - c * g) * id; out->m[1][2] = (c * d - a * f) * id;
    out->m[2][0] = (d * h - e * g) * id; out->m[2][1] = (b * g - a * h) * id; out->m[2][2] = (a * e - b * d) * id;
    for (j = 0; j < 3; j++)
    {
        out->m[3][j] = -(m->m[3][0] * out->m[0][j] + m->m[3][1] * out->m[1][j] + m->m[3][2] * out->m[2][j]);
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return TRUE;
}

/* the watch arm at the origin in its pose (GEVR_WATCHARM_FRAME), the forearm
 * calibrated once to a real one (s_gevrWatchScale); its matrices, dynAllocated */
static Mtxf *gevrWatchArmPosed(ModelRenderData *templ)
{
    ModelRenderData renderdata;
    Mtxf base;
    Mtxf *matrices;
    f32 frame;
    s32 n = s_gevrWatchHeader.numMatrices;

    frame = GEVR_WATCHARM_FRAME;
    if (s_gevrWatchModel.anim != NULL && frame > (f32)(s_gevrWatchModel.anim->unk04 - 1))
    {
        frame = (f32)(s_gevrWatchModel.anim->unk04 - 1);
    }
    modelSetAnimFrame2(&s_gevrWatchModel, frame, 0.0f);

    /* pose at the origin */
    matrix_4x4_set_identity(&base);
    matrices = (Mtxf *)dynAllocate(n * (s32)sizeof(Mtxf));
    renderdata = *templ;
    renderdata.basemtx = &base;
    renderdata.mtxlist = matrices;
    bondviewSelectCuff(&s_gevrWatchModel, &s_gevrWatchHeader, 4);
    subcalcmatrices(&renderdata, &s_gevrWatchModel);

    /* size, once: wrist to elbow becomes a real forearm */
    if (s_gevrWatchScale == 0.0f)
    {
        f32 dx = 0, dy = 0, dz = 0, len;
        if (n > GEVR_WATCHARM_ELBOW)
        {
            dx = matrices[GEVR_WATCHARM_ELBOW].m[3][0] - matrices[0].m[3][0];
            dy = matrices[GEVR_WATCHARM_ELBOW].m[3][1] - matrices[0].m[3][1];
            dz = matrices[GEVR_WATCHARM_ELBOW].m[3][2] - matrices[0].m[3][2];
        }
        len = sqrtf(dx * dx + dy * dy + dz * dz);
        s_gevrWatchScale = (len > 1e-4f) ? (GEVR_FOREARM_M * 100.0f / len) : 1.0f;   /* per cm, times cm below */
        sysLogPrintf(LOG_NOTE, "stereo: watch arm wrist-to-elbow %.3f (model scale %.4f) -> %.4f per cm",
                     len, s_gevrWatchModel.scale, s_gevrWatchScale);
    }
    return matrices;
}

/* the watch's hands: mission time, as the pause does (mirrored, they run the other way) */
static void gevrWatchArmHands(Mtxf *matrices, s32 mirrored)
{
    s32 time = watch_time_0;
    s32 total_seconds = time / 60;
    s32 seconds = total_seconds % 60;
    s32 minutes = (total_seconds / 60) % 60;
    f32 framesfrac = ((f32)(time % 60)) / 60.0f;
    f32 secondsAngle = ((-(((f32)seconds) + framesfrac)) * M_TAU_F) / 60.0f;
    f32 minutesAngle = (((-((f32)minutes)) * M_TAU_F) / 60.0f) + (secondsAngle / 60.0f);
    f32 hoursAngle = (((-((f32)((total_seconds / 3600) % 12))) * M_TAU_F) / 12.0f) + (minutesAngle / 12.0f) + (secondsAngle / 720.0f);
    Mtxf hand;

    if (mirrored)
    {
        secondsAngle = -secondsAngle;
        minutesAngle = -minutesAngle;
        hoursAngle = -hoursAngle;
    }
    while (secondsAngle < 0.0f) secondsAngle += M_TAU_F;
    while (minutesAngle < 0.0f) minutesAngle += M_TAU_F;
    while (hoursAngle < 0.0f) hoursAngle += M_TAU_F;
    matrix_4x4_set_position_and_rotation_around_y((f32 *)s_gevrWatchHeader.Switches[0]->Data, hoursAngle, &hand);
    gevrMtxMul(&hand, &matrices[0], &matrices[1]);
    matrix_4x4_set_position_and_rotation_around_y((f32 *)s_gevrWatchHeader.Switches[1]->Data, minutesAngle, &hand);
    gevrMtxMul(&hand, &matrices[0], &matrices[2]);
    matrix_4x4_set_position_and_rotation_around_y((f32 *)s_gevrWatchHeader.Switches[2]->Data, secondsAngle, &hand);
    gevrMtxMul(&hand, &matrices[0], &matrices[3]);
}

/*
 * GoldenEye X's arms in the headset (user: one arm look and size for every
 * hand, the gun hands keep their animated fingers, and the watch must not
 * shrink - its health, armor and radar would be too small to read): GE-X's
 * arms as GE-X made them (user: not cut up or widened), and the watch at
 * its own size or larger on the left one's wrist (gun.c; VrGexWatch, Gun
 * fit's off hand mode holding the right grip). GoldenEye's band is shallow
 * and wide, made for its flatter arm: on GE-X's rounder sleeve it goes
 * over the wrist, where the sleeve ends, a fifth larger.
 */
extern float VrGexWatch[4];   /* vr_settings_defaults.c */

static ModelNode *s_gevrWatchHandDl;   /* the watch arm's hand: its first unswitched list */
static f32 s_gevrWatchPalmCm[3];       /* its centre from the wrist, in the wrist frame (cm) */
static s32 s_gevrWatchPalmKnown;

/* the hand: the first display list right under the wrist, not under a switch */
static ModelNode *gevrWatchHandDl(void)
{
    ModelNode *node = s_gevrWatchHeader.RootNode;

    while (node != NULL && s_gevrWatchHandDl == NULL)
    {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_DL && node->Parent != NULL
            && (node->Parent->Opcode & 0xff) == MODELNODE_OPCODE_GROUP)
        {
            s_gevrWatchHandDl = node;
        }
        if (node->Child != NULL)
        {
            node = node->Child;
        }
        else
        {
            while (node != NULL && node->Next == NULL)
            {
                node = node->Parent;
            }
            node = node != NULL ? node->Next : NULL;
        }
    }
    return s_gevrWatchHandDl;
}

/* the posed watch arm's hand: the centre of its list's vertices, by its group's matrix */
static s32 gevrWatchArmPalm(const Mtxf *matrices, f32 palm[3])
{
    ModelNode *dl = gevrWatchHandDl();
    ModelNode *up;
    ModelRoData_DisplayListRecord *rec;
    f32 c[3] = { 0.0f, 0.0f, 0.0f };
    s32 mi = -1, i, j;

    if (dl == NULL || dl->Data == NULL)
    {
        return FALSE;
    }
    rec = &dl->Data->DisplayList;
    if (rec->Vertices == NULL || rec->numVertices == 0)
    {
        return FALSE;
    }
    for (up = dl->Parent; up != NULL && mi < 0; up = up->Parent)
    {
        if ((up->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && up->Data != NULL)
        {
            mi = up->Data->Group.MatrixID0;
        }
    }
    if (mi < 0 || mi >= s_gevrWatchHeader.numMatrices)
    {
        return FALSE;
    }
    for (i = 0; i < rec->numVertices; i++)
    {
        c[0] += rec->Vertices[i].coord.x;
        c[1] += rec->Vertices[i].coord.y;
        c[2] += rec->Vertices[i].coord.z;
    }
    for (j = 0; j < 3; j++)
    {
        c[j] /= rec->numVertices;
    }
    for (j = 0; j < 3; j++)
    {
        palm[j] = c[0] * matrices[mi].m[0][j] + c[1] * matrices[mi].m[1][j] + c[2] * matrices[mi].m[2][j]
                + matrices[mi].m[3][j];
    }
    return TRUE;
}

/*
 * GoldenEye's watch alone (its body, face, hands and the status on its
 * face), at its own size, on another model's left arm: the watch arm's
 * wrist on `pos`, x along the forearm toward the hand and y its back (unit
 * axes, the caller's viewmodel space), without its hand or sleeve.
 */
/*
 * The watch face on GE-X's off hand (gun.c gevrGexDrawOffHand), in the same
 * controller frame as the original arm's (gevrWatchFaceFrame): the watch
 * items' beam leaves it and the gun hand presses it. Measured each draw;
 * the shot takes it from the controller's pose of its own tick.
 */
static f32 s_gevrGexWatchFaceCm[3];
static u32 s_gevrGexWatchFaceFrame;   /* g_GlobalTimer when measured, 0 never */
static f32 s_gevrGexWatchFaceOut[3];  /* out of the face, the off grip's +X, +Y, +Z */

/* the face drawn on the off hand: where it is from the off grip, and where it looks */
static void gevrGexWatchFaceNote(const f32 centre[3], const f32 normal[3])
{
    f32 cpos[3], cright[3], cup[3], cback[3], fx[3], fy[3], fz[3], d[3];
    f32 unit = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    f32 len;
    s32 i;

    if (unit <= 1e-6f || !gevrGripAxes(0, cpos, cright, cup, cback))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        fx[i] = -cback[i];
        fy[i] = VrLeftHandedMode ? cright[i] : -cright[i];
        d[i] = centre[i] - cpos[i];
    }
    /* z from the unflipped y, as gevrWatchFaceFrame takes it */
    fz[0] = fx[1] * -cright[2] - fx[2] * -cright[1];
    fz[1] = fx[2] * -cright[0] - fx[0] * -cright[2];
    fz[2] = fx[0] * -cright[1] - fx[1] * -cright[0];
    s_gevrGexWatchFaceCm[0] = (d[0] * fx[0] + d[1] * fx[1] + d[2] * fx[2]) / unit;
    s_gevrGexWatchFaceCm[1] = (d[0] * fy[0] + d[1] * fy[1] + d[2] * fy[2]) / unit;
    s_gevrGexWatchFaceCm[2] = (d[0] * fz[0] + d[1] * fz[1] + d[2] * fz[2]) / unit;
    /* the grip's own axes (gevrGripAxesRaw): +X right, +Y back, +Z down the up */
    s_gevrGexWatchFaceOut[0] = normal[0] * cright[0] + normal[1] * cright[1] + normal[2] * cright[2];
    s_gevrGexWatchFaceOut[1] = normal[0] * cback[0] + normal[1] * cback[1] + normal[2] * cback[2];
    s_gevrGexWatchFaceOut[2] = -(normal[0] * cup[0] + normal[1] * cup[1] + normal[2] * cup[2]);
    len = sqrtf(s_gevrGexWatchFaceOut[0] * s_gevrGexWatchFaceOut[0] + s_gevrGexWatchFaceOut[1] * s_gevrGexWatchFaceOut[1]
                + s_gevrGexWatchFaceOut[2] * s_gevrGexWatchFaceOut[2]);
    for (i = 0; i < 3; i++)
    {
        s_gevrGexWatchFaceOut[i] = len > 1e-6f ? s_gevrGexWatchFaceOut[i] / len : 0.0f;
    }
    s_gevrGexWatchFaceFrame = g_GlobalTimer ? g_GlobalTimer : 1;
}

/*
 * port/vr/vr_input.cpp gevrVrWatchGesture: the look at the watch is a look at
 * its face wherever GE-X's off hand has it (user: the detonator's watch in the
 * palm pauses as the wrist's does). Out of the face in the off grip's own
 * axes; FALSE with no such face drawn lately (the wrist's back, as before).
 */
s32 gevrWatchFaceGripNormal(f32 out[3])
{
    s32 i;

    if (!g_gevrStereo || s_gevrGexWatchFaceFrame == 0 || g_GlobalTimer - s_gevrGexWatchFaceFrame >= 10
        || (s_gevrGexWatchFaceOut[0] == 0.0f && s_gevrGexWatchFaceOut[1] == 0.0f && s_gevrGexWatchFaceOut[2] == 0.0f))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = s_gevrGexWatchFaceOut[i];
    }
    return TRUE;
}

static Gfx *gevrRenderWatchStatusAt(Gfx *gdl, const Mtxf *transform);

/*
 * gun.c gevrGexDrawOffHand: GoldenEye's readout (health, armor, radar) on a
 * watch face that is no GoldenEye watch (the remote mine's detonator in GE-X's
 * palm): centred on it, twelve o'clock up, out of the face along normal, the
 * readout's own frame (gevrWatchStatusMatrix) never mirrored.
 */
Gfx *gevrRenderWatchFace(Gfx *gdl, const f32 centre[3], const f32 up[3], const f32 normal[3], f32 radius)
{
    Mtxf transform;
    f32 s = radius / GEVR_WATCH_STATUS_UNITS;
    f32 x[3];
    s32 i;

    if (!g_gevrStereo || radius <= 0.0f)
    {
        return gdl;
    }
    gevrGexWatchFaceNote(centre, normal);
    x[0] = up[1] * normal[2] - up[2] * normal[1];
    x[1] = up[2] * normal[0] - up[0] * normal[2];
    x[2] = up[0] * normal[1] - up[1] * normal[0];
    for (i = 0; i < 3; i++)
    {
        transform.m[0][i] = x[i] * s;
        transform.m[1][i] = up[i] * s;
        transform.m[2][i] = normal[i] * s;
        transform.m[3][i] = centre[i];
    }
    transform.m[0][3] = transform.m[1][3] = transform.m[2][3] = 0.0f;
    transform.m[3][3] = 1.0f;
    return gevrRenderWatchStatusAt(gdl, &transform);
}

Gfx *gevrRenderGexWatch(Gfx *gdl, ModelRenderData *templ, const f32 pos[3], const f32 x[3], const f32 y[3])
{
    ModelRenderData renderdata;
    Mtxf want, inv, corr;
    Mtxf *matrices;
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 z[3], rs, s;
    Gfx *saved[2];
    s32 n, i;

    if (!g_gevrStereo || !gevrLeftWatchLoad() || gevrWatchHandDl() == NULL)
    {
        return gdl;
    }

    n = s_gevrWatchHeader.numMatrices;
    matrices = gevrWatchArmPosed(templ);

    /* the wrist frame, a left arm's */
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    rs = sqrtf(matrices[0].m[0][0] * matrices[0].m[0][0] + matrices[0].m[0][1] * matrices[0].m[0][1]
               + matrices[0].m[0][2] * matrices[0].m[0][2]);
    s = rs * s_gevrWatchScale * cm * gevrGunSizeFactor() * (VrGexWatch[3] > 0.1f ? VrGexWatch[3] : 1.0f);
    for (i = 0; i < 3; i++)
    {
        want.m[0][i] = x[i] * s;
        want.m[1][i] = y[i] * s;
        want.m[2][i] = z[i] * s;
        want.m[3][i] = pos[i];
    }
    want.m[0][3] = want.m[1][3] = want.m[2][3] = 0.0f;
    want.m[3][3] = 1.0f;
    if (!gevrMtxInvAffine(&matrices[0], &inv))
    {
        return gdl;
    }
    gevrMtxMul(&inv, &want, &corr);
    for (i = 0; i < n; i++)
    {
        gevrMtxMul(&matrices[i], &corr, &matrices[i]);
    }
    gevrWatchArmHands(matrices, FALSE);
    {
        extern s32 g_gevrGexOffWatch;   /* gun.c */

        if (g_gevrGexOffWatch)
        {
            /* the face is the wrist frame's y (the back of the wrist) */
            gevrGexWatchFaceNote(matrices[1].m[3], y);
        }
    }

    /* the face on; the sleeves (the cuffs, 4 on) and the hand off */
    for (i = 3; i < s_gevrWatchHeader.numSwitches && i < 10; i++)
    {
        ModelRwData_SwitchRecord *sw = s_gevrWatchHeader.Switches[i] != NULL
            ? (ModelRwData_SwitchRecord *)modelGetNodeRwData(&s_gevrWatchModel, (ModelNode *)s_gevrWatchHeader.Switches[i])
            : NULL;

        if (sw != NULL)
        {
            sw->visible = i == 3;
        }
    }
    saved[0] = s_gevrWatchHandDl->Data->DisplayList.Primary;
    saved[1] = s_gevrWatchHandDl->Data->DisplayList.Secondary;
    s_gevrWatchHandDl->Data->DisplayList.Primary = NULL;
    s_gevrWatchHandDl->Data->DisplayList.Secondary = NULL;

    renderdata = *templ;
    renderdata.flags = 3;
    renderdata.zbufferenabled = 1;
    renderdata.gdl = gdl;
    renderdata.PropType = PROP_TYPE_WEAPON;
    renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                              | ((u32)g_CurrentPlayer->tileColor.r << 24)
                              | ((u32)g_CurrentPlayer->tileColor.g << 16)
                              | ((u32)g_CurrentPlayer->tileColor.b << 8);
    renderdata.cullmode = CULLMODE_NONE;
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH);
    subdraw(&renderdata, &s_gevrWatchModel);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    s_gevrWatchHandDl->Data->DisplayList.Primary = saved[0];
    s_gevrWatchHandDl->Data->DisplayList.Secondary = saved[1];
    gdl = gevrRenderWatchStatus(gdl, &matrices[0]);
    bondviewTransformManyPosToViewMatrix(s_gevrWatchModel.render_pos, n);
    return gdl;
}

static s32 gevrStereoTwoHandTarget(f32 target[3]);
static s32 gevrStereoTwoHandTurn(f32 w[3][3]);
static s32 gevrStereoTwoHandGunMove(Mtxf *move);
static void gevrBatOffHandPin(Mtxf *matrices, s32 n, const f32 x[3], const f32 y[3], const f32 z[3]);

/*
 * gunfire.c gunRenderFirstPersonGunModels: returns whether the watch arm was
 * drawn (the mirrored fist is the fallback). With `hold`, the arm holds the
 * gun with both hands (gevrRenderBeanGripArm).
 */
static Gfx *gevrWatchArmDraw(Gfx *gdl, ModelRenderData *templ, s32 *drawn, s32 hold)
{
    ModelRenderData renderdata;
    Mtxf want, inv, corr;
    Mtxf *matrices;
    f32 pos[3], right[3], up[3], back[3], x[3], y[3], z[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    /* a right arm: left-handed mode's off hand, or the hand holding a gun in the other hand */
    const s32 mirror = hold ? (s_gevrTwoHandGun == GUNLEFT) != (VrLeftHandedMode != 0) : VrLeftHandedMode != 0;
    s32 n, i;

    *drawn = FALSE;
    {
        extern s32 gevrGexMagState(s32 hand, f32 off[3]);   /* below */
        const s32 gexmag = gevrGexMagState(GUNRIGHT, NULL);

        if (gexmag == 1 || gexmag == 2)   /* GEVR_GEXMAG_GRIPPED, _INHAND */
        {
            return gdl;   /* GoldenEye X's left hand has the magazine (gun.c; user: an extra arm) */
        }
    }
    {
        extern s32 gevrGexLeftHandShown(void);   /* gun.c */

        if (gevrGexLeftHandShown())
        {
            return gdl;   /* GoldenEye X's left hand is on the gun (gun.c) */
        }
    }
    /* the game puts this arm (ITEM_SUIT_LF_HAND) in the left hand for the
     * watch: it stays on the controller while the pages are open */
    if (!g_gevrStereo
        || (!hold && get_item_in_hand_or_watch_menu(GUNLEFT) != ITEM_UNARMED
            && get_item_in_hand_or_watch_menu(GUNLEFT) != ITEM_SUIT_LF_HAND)
        || g_CurrentPlayer->bonddead)
    {
        return gdl;
    }
    /* holding, the gun hand's frame (aimed), mirrored below as the off controller's would be */
    if (!gevrGripAxes(hold ? 1 - s_gevrTwoHandGun : 0, pos, right, up, back) || !gevrLeftWatchLoad())
    {
        return gdl;
    }

    n = s_gevrWatchHeader.numMatrices;
    matrices = gevrWatchArmPosed(templ);
    renderdata = *templ;

    /* the wanted wrist frame on the controller (view space) */
    for (i = 0; i < 3; i++)
    {
        x[i] = -back[i];            /* toward the fingers: along the barrel */
        y[i] = -right[i];           /* the watch face: the back of the left hand */
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    if (mirror)
    {
        /* the right wrist: the same frame reflected across left/right, so
         * the left arm model comes out as a right arm, face to the holder's right */
        for (i = 0; i < 3; i++)
        {
            y[i] = right[i];
        }
    }
    {
        /* the model's scale in the wanted frame: root's row length times the calibration */
        f32 rs = sqrtf(matrices[0].m[0][0] * matrices[0].m[0][0] + matrices[0].m[0][1] * matrices[0].m[0][1] + matrices[0].m[0][2] * matrices[0].m[0][2]);
        f32 s = rs * s_gevrWatchScale * cm * gevrGunSizeFactor();
        for (i = 0; i < 3; i++)
        {
            want.m[0][i] = x[i] * s;
            want.m[1][i] = y[i] * s;
            want.m[2][i] = z[i] * s;
            want.m[3][i] = pos[i] + (GEVR_WRIST_BEHIND_CM + VrGunOffZ) * back[i] * cm * gevrGunSizeFactor();
        }
        want.m[0][3] = want.m[1][3] = want.m[2][3] = 0.0f;
        want.m[3][3] = 1.0f;
    }
    if (!gevrMtxInvAffine(&matrices[0], &inv))
    {
        return gdl;
    }
    gevrMtxMul(&inv, &want, &corr);
    for (i = 0; i < n; i++)
    {
        gevrMtxMul(&matrices[i], &corr, &matrices[i]);
    }
    if (!s_gevrWatchPalmKnown)
    {
        /* the hand's centre from the wrist, for Gun fit's grab (gevrStereoTwoHandFollow) */
        f32 palm[3], d[3];
        const f32 unit = cm * gevrGunSizeFactor();
        s32 j;

        if (gevrWatchHandDl() != NULL && gevrWatchArmPalm(matrices, palm) && unit > 1e-6f)
        {
            for (j = 0; j < 3; j++)
            {
                d[j] = palm[j] - want.m[3][j];
            }
            s_gevrWatchPalmCm[0] = (d[0] * x[0] + d[1] * x[1] + d[2] * x[2]) / unit;
            s_gevrWatchPalmCm[1] = (d[0] * y[0] + d[1] * y[1] + d[2] * y[2]) / unit;
            s_gevrWatchPalmCm[2] = (d[0] * z[0] + d[1] * z[1] + d[2] * z[2]) / unit;
            s_gevrWatchPalmKnown = TRUE;
            sysLogPrintf(LOG_NOTE, "stereo: the watch arm's hand %.1f %.1f %.1f cm from the wrist (fingers, face, side)",
                         s_gevrWatchPalmCm[0], s_gevrWatchPalmCm[1], s_gevrWatchPalmCm[2]);
        }
    }
    if (hold)
    {
        /* the grip fit's turn about the hand, then the hand onto the hold point */
        f32 palm[3], target[3], w[3][3], row[3];
        s32 j, a;

        if (gevrWatchHandDl() == NULL || !gevrWatchArmPalm(matrices, palm) || !gevrStereoTwoHandTarget(target)
            || !gevrStereoTwoHandTurn(w))
        {
            return gdl;
        }
        for (i = 0; i < n; i++)
        {
            for (a = 0; a < 3; a++)
            {
                for (j = 0; j < 3; j++)
                {
                    row[j] = matrices[i].m[a][0] * w[0][j] + matrices[i].m[a][1] * w[1][j] + matrices[i].m[a][2] * w[2][j];
                }
                for (j = 0; j < 3; j++)
                {
                    matrices[i].m[a][j] = row[j];
                }
            }
            for (j = 0; j < 3; j++)
            {
                row[j] = matrices[i].m[3][j] - palm[j];
            }
            for (j = 0; j < 3; j++)
            {
                matrices[i].m[3][j] = row[0] * w[0][j] + row[1] * w[1][j] + row[2] * w[2][j] + target[j];
            }
        }
        {
            /* ... and with the gun through its recoil (gevrStereoTwoHandGunMove) */
            Mtxf move;

            if (gevrStereoTwoHandGunMove(&move))
            {
                for (i = 0; i < n; i++)
                {
                    gevrMtxMul(&matrices[i], &move, &matrices[i]);
                }
            }
        }
    }

    /* the watch hands: mission time, as the pause does (mirrored, they would run backwards) */
    gevrWatchArmHands(matrices, mirror);
    if (!hold)
    {
        /*
         * Issue #31: the watch laser leaves the watch face (gevrStereoWatchPoint),
         * whose centre is the hands' pivot. Kept in the wrist frame, so the
         * shot takes it from this frame's controller pose.
         */
        f32 unit = cm * gevrGunSizeFactor();
        f32 d[3];

        for (i = 0; i < 3; i++)
        {
            d[i] = matrices[1].m[3][i] - want.m[3][i];
        }
        if (unit > 1e-6f)
        {
            s_gevrWatchFaceCm[0] = (d[0] * x[0] + d[1] * x[1] + d[2] * x[2]) / unit;
            s_gevrWatchFaceCm[1] = (d[0] * y[0] + d[1] * y[1] + d[2] * y[2]) / unit;
            s_gevrWatchFaceCm[2] = (d[0] * z[0] + d[1] * z[1] + d[2] * z[2]) / unit;
            if (!s_gevrWatchFaceKnown)
            {
                sysLogPrintf(LOG_NOTE, "stereo: watch face %.1f %.1f %.1f cm from the wrist (fingers, face, side)",
                             s_gevrWatchFaceCm[0], s_gevrWatchFaceCm[1], s_gevrWatchFaceCm[2]);
            }
            s_gevrWatchFaceKnown = TRUE;
        }
        /* on the glove-held bat, stuck to it (measured above on the controller) */
        gevrBatOffHandPin(matrices, n, x, y, z);
    }
    {
        ModelRwData_SwitchRecord *face = (ModelRwData_SwitchRecord *)modelGetNodeRwData(&s_gevrWatchModel, (ModelNode *)s_gevrWatchHeader.Switches[3]);
        if (face) face->visible = TRUE;
    }

    renderdata.flags = 3;
    renderdata.zbufferenabled = 1;
    renderdata.gdl = gdl;
    renderdata.PropType = PROP_TYPE_WEAPON;
    renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                              | ((u32)g_CurrentPlayer->tileColor.r << 24)
                              | ((u32)g_CurrentPlayer->tileColor.g << 16)
                              | ((u32)g_CurrentPlayer->tileColor.b << 8);
    renderdata.cullmode = CULLMODE_NONE;
    matrix_4x4_7F058C64();
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH);
    subdraw(&renderdata, &s_gevrWatchModel);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    gdl = gevrRenderWatchStatus(gdl, &matrices[0]);
    bondviewTransformManyPosToViewMatrix(s_gevrWatchModel.render_pos, n);
    matrix_4x4_7F058C88();
    *drawn = TRUE;
    return gdl;
}

Gfx *gevrRenderLeftWatchArm(Gfx *gdl, ModelRenderData *templ, s32 *drawn)
{
    return gevrWatchArmDraw(gdl, templ, drawn, FALSE);
}

/*
 * Mixed Reality (Window / Diorama): render Bond's authentic left watch arm
 * (s_gevrWatchModel — mission sleeve/cuff, ticking Omega watch, live status
 * readout, and Project Bean HD upgrade when enabled) at the user's 1:1
 * physical off-hand pose ONLY when vr_mr_offhand_state() says the hand is
 * inside the game world. Uses envcolour alpha = 0x00 and clears G_FOG so
 * foggy stages (e.g. Dam) never wash a white haze over the arm.
 */
Gfx *gevrMrRenderWatchArm(Gfx *gdl, s32 *drawnOut)
{
    extern int vr_mr_offhand_state(float *scaleOut, int *grippingOut);
    float mrScale = 1.0f;
    int gripping = 0;
    f32 pos[3], right[3], up[3], back[3], x[3], y[3], z[3];
    f32 cm, rs, s;
    Mtxf want, inv, corr;
    Mtxf *matrices;
    ModelRenderData templ = {0};
    ModelRenderData renderdata;
    const s32 mirror = VrLeftHandedMode != 0;
    s32 n, i;
    u8 er, eg, eb;

    if (drawnOut) *drawnOut = FALSE;
    if (!g_gevrStereo || g_CurrentPlayer == NULL || !vr_mr_offhand_state(&mrScale, &gripping))
    {
        return gdl;
    }
    if (!gevrGripAxesRaw(0, pos, right, up, back) || !gevrLeftWatchLoad())
    {
        return gdl;
    }

    /* Scale raw camera-space controller position from 1:1 world units into MR view units */
    for (i = 0; i < 3; i++)
    {
        pos[i] *= mrScale;
    }
    cm = (GEVR_UNITS_PER_METRE * D_800364CC / 100.0f) * mrScale;

    n = s_gevrWatchHeader.numMatrices;
    matrices = gevrWatchArmPosed(&templ);

    for (i = 0; i < 3; i++)
    {
        x[i] = -back[i];
        y[i] = -right[i];
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    if (mirror)
    {
        for (i = 0; i < 3; i++)
        {
            y[i] = right[i];
        }
    }

    rs = sqrtf(matrices[0].m[0][0] * matrices[0].m[0][0]
             + matrices[0].m[0][1] * matrices[0].m[0][1]
             + matrices[0].m[0][2] * matrices[0].m[0][2]);
    s = rs * s_gevrWatchScale * cm;
    for (i = 0; i < 3; i++)
    {
        want.m[0][i] = x[i] * s;
        want.m[1][i] = y[i] * s;
        want.m[2][i] = z[i] * s;
        want.m[3][i] = pos[i] + (GEVR_WRIST_BEHIND_CM + VrGunOffZ) * back[i] * cm;
    }
    want.m[0][3] = want.m[1][3] = want.m[2][3] = 0.0f;
    want.m[3][3] = 1.0f;

    if (!gevrMtxInvAffine(&matrices[0], &inv))
    {
        return gdl;
    }
    gevrMtxMul(&inv, &want, &corr);
    for (i = 0; i < n; i++)
    {
        gevrMtxMul(&matrices[i], &corr, &matrices[i]);
    }
    /* Pin Bond's actual 3D hand PALM center (not the watch/wrist!) directly onto `pos`
     * (= vr_mr.cpp's holdTip / gpos), so plucked Bond is held in your hand rather than
     * on your wrist regardless of VrGunOffZ / BeanGunOff! */
    {
        f32 palm[3];
        if (gevrWatchHandDl() != NULL && gevrWatchArmPalm(matrices, palm))
        {
            const f32 dx = pos[0] - palm[0];
            const f32 dy = pos[1] - palm[1];
            const f32 dz = pos[2] - palm[2];
            for (i = 0; i < n; i++)
            {
                matrices[i].m[3][0] += dx;
                matrices[i].m[3][1] += dy;
                matrices[i].m[3][2] += dz;
            }
        }
    }

    gevrWatchArmHands(matrices, mirror);
    {
        ModelRwData_SwitchRecord *face = (ModelRwData_SwitchRecord *)modelGetNodeRwData(&s_gevrWatchModel, (ModelNode *)s_gevrWatchHeader.Switches[3]);
        if (face) face->visible = TRUE;
    }

    er = g_CurrentPlayer->tileColor.r < 190 ? 190 : g_CurrentPlayer->tileColor.r;
    eg = g_CurrentPlayer->tileColor.g < 190 ? 190 : g_CurrentPlayer->tileColor.g;
    eb = g_CurrentPlayer->tileColor.b < 190 ? 190 : g_CurrentPlayer->tileColor.b;

    renderdata = (ModelRenderData){0};
    renderdata.flags = 3;
    renderdata.zbufferenabled = TRUE;
    renderdata.gdl = gdl;
    renderdata.PropType = PROP_TYPE_WEAPON;
    /* Force envcolour alpha = 0x00 so Dam/snow stage fog never washes white haze over the arm */
    renderdata.envcolour.word = ((u32)er << 24) | ((u32)eg << 16) | ((u32)eb << 8) | 0x00u;
    renderdata.cullmode = CULLMODE_NONE;

    matrix_4x4_7F058C64();
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH | G_FOG);
    subdraw(&renderdata, &s_gevrWatchModel);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    gdl = gevrRenderWatchStatus(gdl, &matrices[0]);
    bondviewTransformManyPosToViewMatrix(s_gevrWatchModel.render_pos, n);
    matrix_4x4_7F058C88();
    if (drawnOut) *drawnOut = TRUE;
    return gdl;
}

/*
 * The weapon panel's "Holstered" entry for the left hand (gevrDrawWeaponPanelModel):
 * the arm the left hand swings, the watch arm above, posed in the panel's
 * model space instead of on the controller. The watch's item renderer
 * cannot draw this skeletal model (it crashed in modelGetNodeRwData), so it
 * takes the same path as in play: the pause animation's frame, the root
 * re-posed to a wanted frame, subdraw with the depth test and the room's
 * tint. `base` is the panel's model-to-view matrix; the forearm is laid along
 * the panel's +Z (the guns' long axis) with the back of the hand up.
 */
/* forearm: panel units wrist to elbow; wristZ: the wrist this far behind the panel's centre
 * (gevrWeaponPanelTune: files/gevr_wpanel.txt's 5th and 6th fields while fitting it) */
static Gfx *gevrDrawWeaponPanelArm(Gfx *gdl, const Mtxf *base, f32 voff, f32 hoff, f32 forearm, f32 wristZ, f32 rollDeg)
{
    ModelRenderData renderdata = {0};
    Mtxf ident, want, view, inv, corr;
    Mtxf *matrices;
    f32 frame, len, rs, s;
    s32 n, i;

    if (!gevrLeftWatchLoad())
    {
        return gdl;
    }
    n = s_gevrWatchHeader.numMatrices;
    frame = GEVR_WATCHARM_FRAME;
    if (s_gevrWatchModel.anim != NULL && frame > (f32)(s_gevrWatchModel.anim->unk04 - 1))
    {
        frame = (f32)(s_gevrWatchModel.anim->unk04 - 1);
    }
    modelSetAnimFrame2(&s_gevrWatchModel, frame, 0.0f);

    matrix_4x4_set_identity(&ident);
    matrices = (Mtxf *)dynAllocate(n * (s32)sizeof(Mtxf));
    renderdata.basemtx = &ident;
    renderdata.mtxlist = matrices;
    bondviewSelectCuff(&s_gevrWatchModel, &s_gevrWatchHeader, 4);
    subcalcmatrices(&renderdata, &s_gevrWatchModel);

    /* the posed forearm's length, and the root's own scale */
    len = 0.0f;
    if (n > GEVR_WATCHARM_ELBOW)
    {
        f32 dx = matrices[GEVR_WATCHARM_ELBOW].m[3][0] - matrices[0].m[3][0];
        f32 dy = matrices[GEVR_WATCHARM_ELBOW].m[3][1] - matrices[0].m[3][1];
        f32 dz = matrices[GEVR_WATCHARM_ELBOW].m[3][2] - matrices[0].m[3][2];
        len = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    if (len < 1e-4f)
    {
        return gdl;
    }
    rs = sqrtf(matrices[0].m[0][0] * matrices[0].m[0][0] + matrices[0].m[0][1] * matrices[0].m[0][1] + matrices[0].m[0][2] * matrices[0].m[0][2]);
    s = rs * forearm / len;

    /*
     * The wrist frame in the panel's model space: x the fingers (+Z, the guns'
     * long axis); y the back of the hand, the watch face, rolled about the
     * forearm by rollDeg from straight up (0) toward the side (90: the face
     * meets the orbiting camera instead of the panel's ceiling: user);
     * z = x cross y.
     */
    {
        f32 c = cosf(rollDeg * (M_PI_F / 180.0f));
        f32 sn = sinf(rollDeg * (M_PI_F / 180.0f));
        f32 yv[3] = { sn, c, 0.0f };          /* up rolled toward +X */
        f32 zv[3] = { -c, sn, 0.0f };         /* (0,0,1) cross yv */

        matrix_4x4_set_identity(&want);
        want.m[0][0] = 0.0f;     want.m[0][1] = 0.0f;     want.m[0][2] = s;
        want.m[1][0] = yv[0] * s; want.m[1][1] = yv[1] * s; want.m[1][2] = yv[2] * s;
        want.m[2][0] = zv[0] * s; want.m[2][1] = zv[1] * s; want.m[2][2] = zv[2] * s;
        want.m[3][0] = 0.0f;     want.m[3][1] = voff;     want.m[3][2] = hoff + wristZ;
    }
    gevrMtxMul(&want, base, &view);
    if (!gevrMtxInvAffine(&matrices[0], &inv))
    {
        return gdl;
    }
    gevrMtxMul(&inv, &view, &corr);
    for (i = 0; i < n; i++)
    {
        gevrMtxMul(&matrices[i], &corr, &matrices[i]);
    }
    {
        ModelRwData_SwitchRecord *face = (ModelRwData_SwitchRecord *)modelGetNodeRwData(&s_gevrWatchModel, (ModelNode *)s_gevrWatchHeader.Switches[3]);
        if (face) face->visible = TRUE;
    }

    renderdata.flags = 3;
    renderdata.zbufferenabled = 1;
    renderdata.gdl = gdl;
    renderdata.PropType = PROP_TYPE_WEAPON;
    renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                              | ((u32)g_CurrentPlayer->tileColor.r << 24)
                              | ((u32)g_CurrentPlayer->tileColor.g << 16)
                              | ((u32)g_CurrentPlayer->tileColor.b << 8);
    renderdata.cullmode = CULLMODE_NONE;
    matrix_4x4_7F058C64();
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH);
    subdraw(&renderdata, &s_gevrWatchModel);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    bondviewTransformManyPosToViewMatrix(s_gevrWatchModel.render_pos, n);
    matrix_4x4_7F058C88();
    return gdl;
}

/* gfx_opengl.cpp gevr_measure_R_capture: aiming moves the ammo counter */
s32 gevrAimModeOn(void)
{
    return g_CurrentPlayer != NULL && g_CurrentPlayer->insightaimmode;
}

/*
 * Issue #81: with the aim trigger held the game turns the C buttons (the move
 * stick, port/src/input.c) into lean and duck and stops them moving. The
 * launcher's "Aim: no lean" (VrAimNoLean) keeps them moving in stereo: the
 * headset aims, and the stick click crouches.
 */
extern int VrAimNoLean;
static s32 gevrAimLocksMove(void)
{
    return g_CurrentPlayer->insightaimmode && !(g_gevrStereo && VrAimNoLean);
}

/* Aiming the sniper, the move stick's up/down zooms, so it never steps Bond too. */
s32 gevrScopeZoomStick(void);
static s32 gevrAimLocksStep(void)
{
    return gevrAimLocksMove() || gevrScopeZoomStick();
}

/* gunfire.c: where this frame's muzzle flash node landed, camera space. */
void gevrStereoNoteMuzzle(s32 handnum, f32 x, f32 y, f32 z)
{
    if (handnum == GUNRIGHT || handnum == GUNLEFT)
    {
        s_gevrMuzzle[handnum][0] = x;
        s_gevrMuzzle[handnum][1] = y;
        s_gevrMuzzle[handnum][2] = z;
        s_gevrMuzzleValid[handnum] = TRUE;
        s_gevrMuzzleItem[handnum] = getCurrentPlayerWeaponId(handnum);
    }
}

/*
 * Issue #31: the watch laser's and the detonator's viewmodels are Bond's left
 * arm with the watch, raised, and his right hand at it. In stereo that arm is
 * the tracked one on the left controller (gevrRenderLeftWatchArm), the item's
 * own model is not drawn (gunfire.c), and the right hand is the fist. The
 * laser leaves the watch and aims along the left hand; the right trigger
 * still fires it (user). The other watch gadgets (magnet, Geiger counter,
 * identifier, communicator) are the same arm and press the watch the same
 * way (user: like the detonator, for immersion).
 */
s32 gevrStereoWatchItem(s32 item)
{
    if (!g_gevrStereo)
    {
        return FALSE;
    }
    switch (GEVR_ITEM_AS(item))
    {
        case ITEM_WATCHLASER:
        case ITEM_TRIGGER:
        case ITEM_WATCHIDENTIFIER:
        case ITEM_WATCHCOMMUNICATOR:
        case ITEM_WATCHGEIGERCOUNTER:
        case ITEM_WATCHMAGNETREPEL:
        case ITEM_WATCHMAGNETATTRACT:
            return TRUE;
        default:
            return FALSE;
    }
}

/* the controller a hand's shots leave from: the watch items aim with the left */
static s32 gevrShotCtrl(s32 handnum)
{
    if (handnum == GUNRIGHT && gevrStereoWatchItem(getCurrentPlayerWeaponId(GUNRIGHT)))
    {
        return 0;
    }
    return handnum == GUNRIGHT ? 1 : 0;
}

/*
 * The watch laser leaves the watch at its twelve o'clock edge (user): the
 * face's centre (the watch arm's wrist and wrist frame, gevrRenderLeftWatchArm,
 * then the face's measured offset in it), GEVR_WATCH_EDGE_CM along the wrist
 * frame's -z. That axis is square to the forearm and in the face's plane: the
 * little-finger side, the controller's down, for either hand (z, the thumb
 * side, is taken before the left-handed flip). Palm down with the forearm
 * across the chest, as Bond's arm is in the viewmodel, the thumb faces you
 * (six o'clock: it shot the player, user) and twelve points ahead. The wrist
 * alone is inside the arm (the beam came out of the fingers), and out of the
 * face it pointed at the eyes (user).
 */
#define GEVR_WATCH_EDGE_CM 2.0f

/* the laser's direction: the grip's down; written as the "back" the shot code
 * negates (gevrStereoShot, gevrStereoAimTarget) */
static void gevrWatchAimAxis(const f32 up[3], f32 back[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
    {
        back[i] = up[i];
    }
}

/*
 * The watch face on the tracked arm, view space: its centre, and the wrist
 * frame (x toward the fingers, y out of the face, z the thumb side). The same
 * frame as the watch arm's: z is taken before the left-handed flip of y.
 */
static s32 gevrWatchFaceFrame(f32 o[3], f32 x[3], f32 y[3], f32 z[3])
{
    f32 pos[3], right[3], up[3], back[3];
    f32 unit = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    s32 i;

    if (!g_gevrStereo || !gevrGripAxes(0, pos, right, up, back))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        x[i] = -back[i];
        y[i] = -right[i];
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    if (VrLeftHandedMode)
    {
        for (i = 0; i < 3; i++)
        {
            y[i] = right[i];
        }
    }
    /* GE-X's arm, drawn within the last few frames (gevrRenderGexWatch): its own watch */
    if (s_gevrGexWatchFaceFrame != 0 && g_GlobalTimer - s_gevrGexWatchFaceFrame < 10)
    {
        for (i = 0; i < 3; i++)
        {
            o[i] = pos[i] + (s_gevrGexWatchFaceCm[0] * x[i] + s_gevrGexWatchFaceCm[1] * y[i]
                             + s_gevrGexWatchFaceCm[2] * z[i]) * unit;
        }
        return TRUE;
    }
    for (i = 0; i < 3; i++)
    {
        o[i] = pos[i] + (GEVR_WRIST_BEHIND_CM + VrGunOffZ) * back[i] * unit;
        if (s_gevrWatchFaceKnown)
        {
            o[i] += (s_gevrWatchFaceCm[0] * x[i] + s_gevrWatchFaceCm[1] * y[i] + s_gevrWatchFaceCm[2] * z[i]) * unit;
        }
    }
    return TRUE;
}

s32 gevrStereoWatchPoint(f32 out[3])
{
    f32 o[3], x[3], y[3], z[3];
    f32 unit = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    s32 i;

    if (!gevrWatchFaceFrame(o, x, y, z))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = o[i] - GEVR_WATCH_EDGE_CM * z[i] * unit;
    }
    return TRUE;
}

/* gevr_forcepull.c, the watch glow while a pull flies (GEVR PC vr457): the
 * face's centre and the way out of it, view space, and a cm at the watch's size */
s32 gevrStereoWatchFace(f32 o[3], f32 n[3], f32 *cm)
{
    f32 x[3], z[3];

    if (!gevrWatchFaceFrame(o, x, n, z))
    {
        return FALSE;
    }
    *cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    return TRUE;
}

/*
 * Issue #31 (user): the watch laser and the detonator fire only with the gun
 * hand at the watch, as Bond's right hand presses it in their viewmodels.
 * gunfire.c gunTickGameplay drops the trigger otherwise. "At" is the watch
 * face within GEVR_WATCH_PRESS_CM of the hand, taken as the line from the
 * controller's grip to GEVR_WATCH_REACH_CM along the fingers. Real
 * centimetres: the tiny/big guns cheat does not change the reach. Once at
 * the watch, the hand may drift to GEVR_WATCH_KEEP_CM: at one edge a held
 * beam cut in and out (log: 9.6 fires, 10.3 held, back and forth). Kept each
 * tick while a watch item is out, so the gripping hand (gunfire.c
 * gevrRenderWatchGripHand, #60) shows exactly when a pull would fire (user: a
 * visual sign that firing is possible). #60 headset review: widen entry to
 * 16 cm and release to 22 cm so bringing the hands together is less exacting.
 */
#define GEVR_WATCH_PRESS_CM 16.0f
#define GEVR_WATCH_KEEP_CM 22.0f
#define GEVR_WATCH_REACH_CM 10.0f

static s32 s_gevrWatchGrip;

/* gunfire.c gunTickGameplay, each tick: held is whether a watch item is out */
s32 gevrStereoWatchGripUpdate(s32 held, f32 *cmOut)
{
    f32 watch[3], pos[3], right[3], up[3], back[3], seg[3], d[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 len2, t, dist;
    s32 i;

    /* A copy's watch item fires as its owner's trigger says (net_player_sync.c):
     * no hand to test here, and the grip state stays the local player's. */
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
    {
        if (cmOut != NULL)
        {
            *cmOut = 0.0f;
        }
        return TRUE;
    }

    if (!held || cm < 1e-6f || !gevrStereoWatchPoint(watch) || !gevrGripAxes(1, pos, right, up, back))
    {
        s_gevrWatchGrip = FALSE;
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        seg[i] = -back[i] * GEVR_WATCH_REACH_CM * cm;
        d[i] = watch[i] - pos[i];
    }
    len2 = seg[0] * seg[0] + seg[1] * seg[1] + seg[2] * seg[2];
    t = len2 > 1e-12f ? (d[0] * seg[0] + d[1] * seg[1] + d[2] * seg[2]) / len2 : 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    for (i = 0; i < 3; i++)
    {
        d[i] -= seg[i] * t;
    }
    dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / cm;
    if (cmOut != NULL)
    {
        *cmOut = dist;
    }
    s_gevrWatchGrip = dist < (s_gevrWatchGrip ? GEVR_WATCH_KEEP_CM : GEVR_WATCH_PRESS_CM);
    return s_gevrWatchGrip;
}

s32 gevrStereoWatchGrip(void)
{
    return g_gevrStereo && s_gevrWatchGrip;
}

/*
 * Issue #35: hold the gun with both hands. As the watch laser's grip (#31):
 * the off hand's grip takes hold only with that hand at the gun - within
 * GEVR_TWOHAND_PRESS_CM of the barrel, kept to GEVR_TWOHAND_KEEP_CM - and
 * while it holds, the off hand is drawn round the barrel (gunfire.c
 * gevrRenderLeftArm, placed by gevrStereoTwoHandMatrix) in place of the
 * watch arm, and the watch gesture is off (port/src/input.c).
 *
 * The aim is Perfect Dark VR's (bondgun.c vrBuildGunRotation): the barrel
 * turns toward the line between the two hands, eased in and out
 * (GEVR_TWOHAND_EASE a tick), and fades back to the wrist as the hands close
 * (GEVR_TWOHAND_SEP_MIN..MAX), where that line stops meaning anything. The
 * line's influence also scales with its length relative to a rifle barrel.
 * So a pistol takes the two-handed hold but keeps the
 * wrist's aim, as PD's Slayer does. Only the direction turns: the gun stays
 * on the trigger hand, and the shortest-arc turn keeps the wrist's roll.
 */
#define GEVR_TWOHAND_PRESS_CM 12.0f
#define GEVR_TWOHAND_KEEP_CM 22.0f
#define GEVR_TWOHAND_SEP_MIN 5.0f
#define GEVR_TWOHAND_SEP_MAX 12.0f
#define GEVR_TWOHAND_EASE 0.15f
#define GEVR_TWOHAND_BARREL_CM 40.0f
#define GEVR_TWOHAND_SPREAD 0.4f   /* the game's bullet spread held with both hands (gevrStereoShot) */

static s32 s_gevrTwoHand;
static s32 s_gevrTwoHandResetDir;
static s32 gevrGexPistolSupportAllowed(void);
static s32 gevrGexPistolPoint(s32 support, f32 out[3]);

/* Touch files/gevr_aimlog.txt to sample the grip/aim path in the app log. */
static s32 gevrAimLogEnabled(void)
{
    static u64 next;   /* looked for every 1.5 s by the clock: it is asked many times a tick */
    static s32 enabled;
    if (sysGetMicroseconds() >= next)
    {
        next = sysGetMicroseconds() + 1500000;
#ifdef ANDROID
        FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_aimlog.txt", "r");
#else
        FILE *f = fopen("gevr_aimlog.txt", "r");
#endif
        enabled = f != NULL;
        if (f != NULL) fclose(f);
    }
    return enabled;
}

/* guns, and the launchers; not knives, gadgets, throwables or the watch items */
s32 gevrStereoTwoHandItem(s32 item)
{
    switch (GEVR_ITEM_AS(item))
    {
        case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_SKORPION: case ITEM_AK47:
        case ITEM_UZI: case ITEM_MP5K: case ITEM_MP5KSIL: case ITEM_SPECTRE: case ITEM_M16:
        case ITEM_FNP90: case ITEM_SHOTGUN: case ITEM_AUTOSHOT: case ITEM_SNIPERRIFLE: case ITEM_RUGER:
        case ITEM_GOLDENGUN: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK: case ITEM_LASER:
        case ITEM_GRENADELAUNCH: case ITEM_ROCKETLAUNCH: case ITEM_TASER: case ITEM_FLAREPISTOL:
            return TRUE;
        default:
            return FALSE;
    }
}

/*
 * GoldenEye's rifle-butt melee: carrying the sniper rifle, the fist slot
 * swings its butt (gunfire.c gevrUnarmedModelItem, the same test as the gun's
 * own pose; Goldfinger's ROM names its own item). A rifle, not a bare hand
 * (user): it is held two-handed, supports no other gun and pulls nothing.
 */
s32 gevrStereoHandClub(s32 hand)
{
    extern int gevrRomButtMelee(void);

    return g_CurrentPlayer != NULL && (hand == GUNRIGHT || hand == GUNLEFT)
        && getCurrentPlayerWeaponId(hand) == ITEM_FIST && g_CurrentPlayer->cur_item_weapon_getname == gevrRomButtMelee();
}

/*
 * The rifle butt held as a bat (user, test.21): with GoldenEye X's arms the
 * rifle turns about the hand, barrel through the fist and butt up (gun.c
 * gevrGexBatPose); the other hand takes it below the fist and stays its own
 * hand (gevrTwoHandBarrel, gevrTwoHandAim). Held so, the off hand keeps the
 * rifle's end and the gun hand slides along it (user, test.30). Bean's rifle
 * is the bat too (owner, 2026-11-21), held in the PP7's glove: one rigid mesh
 * turned as a whole (gun.c gevrBeanBatPose). So is GoldenEye's own, in its own
 * PP7's hand (owner, 2026-11-22: "we need this to work for original sniper
 * melee bat too"). A ROM hack's own rifle keeps the cartridge's butt-first pose.
 */
s32 gevrGexBatEnd(s32 hand, f32 out[3]);   /* gun.c: the bat's butt as drawn */

/* Bean's rifle or GoldenEye's own is the bat, in a PP7's hand: GoldenEye X's guns are off */
s32 gevrStereoClubBatGlove(s32 hand)
{
    extern int VrGexGuns;   /* vr_settings_defaults.c */
    extern int gevrBeanIsEnabled(void);

    return g_gevrStereo && !VrGexGuns && (gevrBeanIsEnabled() || gevrRomRetailArt()) && gevrStereoHandClub(hand);
}

s32 gevrStereoClubBat(s32 hand)
{
    extern int VrGexGuns;   /* vr_settings_defaults.c */

    return g_gevrStereo && gevrStereoHandClub(hand)
        && (VrGexGuns ? gevrGexHeld(hand) : gevrStereoClubBatGlove(hand));
}

/*
 * The off hand on the glove-held bat is the watch arm, whose hand lies well
 * ahead of its controller's grip, so the rifle's end held at the grip sat at
 * the wrist (owner, 2026-11-22, headset: "the off hand grip at bottom seems to
 * be gripping the barrel at my wrist instead of off-hand. we should be doing it
 * like gex sniper"). Its place is the palm as the arm is drawn
 * (gevrWatchArmDraw: the wrist frame on the controller, the hand's centre
 * measured from the model). FALSE with GoldenEye X's hands, whose palm is on
 * the grip, and until the arm has been drawn once.
 */
static s32 gevrBatOffPalm(s32 gun, f32 out[3])
{
    extern float VrGexBatFit[9][3];   /* vr_settings_defaults.c */
    extern int gevrBeanIsEnabled(void);
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    /* Gun fit's place for the rifle's end in that hand (input.c; BeanBatOff, BatOff):
     * the measured centre is the palm's heel, against the watch strap (owner,
     * 2026-11-22). Sideways mirrored as the hand is, so a fit holds either hand. */
    const f32 *fit = VrGexBatFit[gevrBeanIsEnabled() ? 7 : 8];
    const f32 side = (VrLeftHandedMode != (gun == GUNLEFT)) ? -1.0f : 1.0f;
    f32 pos[3], r[3], u[3], b[3], x[3], y[3], z[3];
    s32 i;

    if (!gevrStereoClubBatGlove(gun) || !s_gevrWatchPalmKnown || !gevrGripAxes(gun, pos, r, u, b))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        x[i] = -b[i];
        y[i] = -r[i];
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    for (i = 0; i < 3; i++)
    {
        if (VrLeftHandedMode) y[i] = r[i];   /* drawn mirrored: a right arm */
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = pos[i] + (GEVR_WRIST_BEHIND_CM + VrGunOffZ) * b[i] * cm
               + (s_gevrWatchPalmCm[0] * x[i] + s_gevrWatchPalmCm[1] * y[i] + s_gevrWatchPalmCm[2] * z[i]) * cm
               + (side * fit[0] * r[i] + fit[1] * u[i] + fit[2] * b[i]) * cm;
    }
    return TRUE;
}

/* gun.c gevrGexBatPose: both hands on the bat (hand's) - the off hand's
 * controller (camera space; the watch arm's palm, gevrBatOffPalm) and how far
 * the hold has eased in, also while it eases out after letting go */
s32 gevrStereoBatOffHand(s32 hand, f32 opos[3], f32 *amt)
{
    f32 ignore[3];

    if (s_gevrTwoHandAmt <= 0.001f || s_gevrTwoHandGun != hand || !gevrStereoClubBat(hand)
        || !gevrGripAxesRaw(hand, opos, ignore, ignore, ignore))
    {
        return FALSE;
    }
    gevrBatOffPalm(hand, opos);
    *amt = s_gevrTwoHandAmt;
    return TRUE;
}

/* gun.c gevrBeanBatPose: both hands on the glove-held bat, the gun hand's controller from
 * the off hand's (camera space: the line the bat follows) and how far apart, real cm
 * (stacked on a bat, 10-13) */
s32 gevrStereoBatBetween(s32 hand, f32 between[3], f32 *apartCm)
{
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 pos[3], gpos[3], ignore[3];
    s32 i;

    if (!(s_gevrTwoHandAmt > 0.001f) || s_gevrTwoHandGun != hand || !gevrStereoClubBatGlove(hand)
        || !gevrStereoClubBat(hand) || cm < 1e-6f || !gevrGripAxesRaw(hand, pos, ignore, ignore, ignore)
        || !gevrGripAxesRaw(1 - hand, gpos, ignore, ignore, ignore))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        between[i] = gpos[i] - pos[i];
    }
    *apartCm = sqrtf(between[0] * between[0] + between[1] * between[1] + between[2] * between[2]) / cm;
    return TRUE;
}

/* gunfire.c: the off hand is stuck to the glove-held bat (gevrBatOffHandPin), so it
 * moves with the bat's controller between game frames */
s32 gevrStereoBatOffPinned(void)
{
    return s_gevrTwoHandAmt > 0.001f && gevrStereoClubBatGlove(s_gevrTwoHandGun) && gevrStereoClubBat(s_gevrTwoHandGun);
}

/*
 * The off hand on the glove-held bat, stuck to it as the gun fist is (owner,
 * 2026-11-22, headset: "the offhand snaps to the right spot, but it then
 * pivots on that instead of staying pinned like the primary hand does").
 * As it takes hold, its wrist's axes are kept in the bat's (gun.c
 * gevrGexBatFrame); while it holds, the whole arm (x, y, z its wrist's axes on
 * the controller) is turned about its grip point (gevrBatOffPalm) to keep them
 * there, and that point is put on the bat's line. The bat follows the line
 * between the two controllers (gun.c gevrBeanBatPose), so the hand goes with
 * the bat its own hand helps to steer. Eased with the hold. GoldenEye X's off
 * hand has its own (gun.c gevrGexBatOffPin).
 */
static f32 s_gevrBatOffGrip[3][3];   /* the wrist's axes in the bat's right, butt-ward and up, at the hold */
static s32 s_gevrBatOffGripAt;       /* g_GlobalTimer when last pinned, 0 never: a lapse is a new hold */

static void gevrBatOffHandPin(Mtxf *matrices, s32 n, const f32 x[3], const f32 y[3], const f32 z[3])
{
    extern s32 gevrGexBatFrame(s32 hand, f32 at[3], f32 ex[3], f32 ey[3], f32 ez[3]);   /* gun.c */
    const s32 gun = s_gevrTwoHandGun;
    const f32 amt = s_gevrTwoHandAmt > 1.0f ? 1.0f : s_gevrTwoHandAmt;
    f32 at[3], bat[3][3], ax[3][3], to[3][3], grip[3], onto[3], v[3], g[3], along, len, hand;
    s32 i, j, k, r;

    if (!(amt > 0.001f) || !gevrStereoBatOffPinned() || !gevrGexBatFrame(gun, at, bat[0], bat[1], bat[2])
        || !gevrBatOffPalm(gun, grip))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        ax[0][i] = x[i];
        ax[1][i] = y[i];
        ax[2][i] = z[i];
    }
    if (s_gevrBatOffGripAt == 0 || (u32) (g_GlobalTimer - s_gevrBatOffGripAt) > 4u)
    {
        for (k = 0; k < 3; k++)
        {
            for (j = 0; j < 3; j++)
            {
                s_gevrBatOffGrip[k][j] = ax[k][0] * bat[j][0] + ax[k][1] * bat[j][1] + ax[k][2] * bat[j][2];
            }
        }
    }
    s_gevrBatOffGripAt = g_GlobalTimer ? g_GlobalTimer : 1;
    /* the kept axes in the bat as it is now, eased from the controller's, made square again */
    for (k = 0; k < 3; k++)
    {
        for (i = 0; i < 3; i++)
        {
            const f32 kept = s_gevrBatOffGrip[k][0] * bat[0][i] + s_gevrBatOffGrip[k][1] * bat[1][i]
                           + s_gevrBatOffGrip[k][2] * bat[2][i];

            to[k][i] = ax[k][i] + (kept - ax[k][i]) * amt;
        }
    }
    hand = ax[2][0] * (ax[0][1] * ax[1][2] - ax[0][2] * ax[1][1]) + ax[2][1] * (ax[0][2] * ax[1][0] - ax[0][0] * ax[1][2])
         + ax[2][2] * (ax[0][0] * ax[1][1] - ax[0][1] * ax[1][0]) < 0.0f ? -1.0f : 1.0f;   /* mirrored: a right arm */
    len = sqrtf(to[0][0] * to[0][0] + to[0][1] * to[0][1] + to[0][2] * to[0][2]);
    if (!(len > 1e-6f))
    {
        return;
    }
    for (i = 0; i < 3; i++) to[0][i] /= len;
    along = to[1][0] * to[0][0] + to[1][1] * to[0][1] + to[1][2] * to[0][2];
    for (i = 0; i < 3; i++) to[1][i] -= along * to[0][i];
    len = sqrtf(to[1][0] * to[1][0] + to[1][1] * to[1][1] + to[1][2] * to[1][2]);
    if (!(len > 1e-6f))
    {
        return;
    }
    for (i = 0; i < 3; i++) to[1][i] /= len;
    to[2][0] = hand * (to[0][1] * to[1][2] - to[0][2] * to[1][1]);
    to[2][1] = hand * (to[0][2] * to[1][0] - to[0][0] * to[1][2]);
    to[2][2] = hand * (to[0][0] * to[1][1] - to[0][1] * to[1][0]);
    /* the grip point onto the bat's line, eased */
    along = (grip[0] - at[0]) * bat[1][0] + (grip[1] - at[1]) * bat[1][1] + (grip[2] - at[2]) * bat[1][2];
    for (i = 0; i < 3; i++)
    {
        onto[i] = grip[i] + (at[i] + bat[1][i] * along - grip[i]) * amt;
    }
    for (j = 0; j < n; j++)
    {
        for (r = 0; r < 4; r++)
        {
            for (i = 0; i < 3; i++)
            {
                v[i] = r == 3 ? matrices[j].m[3][i] - grip[i] : matrices[j].m[r][i];
            }
            for (k = 0; k < 3; k++)
            {
                g[k] = v[0] * ax[k][0] + v[1] * ax[k][1] + v[2] * ax[k][2];
            }
            for (i = 0; i < 3; i++)
            {
                const f32 w = g[0] * to[0][i] + g[1] * to[1][i] + g[2] * to[2][i];

                matrices[j].m[r][i] = r == 3 ? onto[i] + w : w;
            }
        }
    }
}

/* the hand holds nothing, or bare fists (not the rifle butt) */
static s32 gevrTwoHandBare(s32 hand)
{
    s32 item = getCurrentPlayerWeaponId(hand);

    return (item == ITEM_UNARMED || item == ITEM_FIST) && !gevrStereoHandClub(hand);
}

/* Only a bare opposite hand can support a gun. Controller roles are logical,
 * so vr_input.cpp's handedness mapping also covers an off-hand gun. */
static s32 gevrTwoHandGunCandidate(void)
{
    s32 right = getCurrentPlayerWeaponId(GUNRIGHT);
    s32 left = getCurrentPlayerWeaponId(GUNLEFT);

    if ((gevrStereoTwoHandItem(right) || gevrStereoHandClub(GUNRIGHT)) && gevrTwoHandBare(GUNLEFT)) return GUNRIGHT;
    if ((gevrStereoTwoHandItem(left) || gevrStereoHandClub(GUNLEFT)) && gevrTwoHandBare(GUNRIGHT)) return GUNLEFT;
    return -1;
}

s32 gevrStereoTwoHandGun(void)
{
    return s_gevrTwoHandGun;
}

/* Logical controller holding the barrel, opposite the trigger controller. */
s32 gevrStereoTwoHandSupportCtrl(void)
{
    return s_gevrTwoHandGun;
}

/*
 * Where the off hand holds (user, in the headset: it could slide right onto
 * the barrel): a handgun's at its grip, wrapping the gun hand; a long gun's
 * on the fore-end, GEVR_TWOHAND_FORE of the way from the grip to the muzzle -
 * one point, as the handgun's (user: sliding along it, the hand clipped
 * through the magazine). Taking hold still accepts the hand anywhere
 * GEVR_TWOHAND_FORE_MIN..MAX along it. The grip fit's forward trim moves the
 * point.
 */
#define GEVR_TWOHAND_FORE 0.35f
/* the bat: the other hand takes the barrel anywhere below the fist, a fist's
 * width from it down to the rifle's end below the one-hand hold (gun.c
 * gevrGexBatReachCm); the rifle then slides through the gun hand to put its
 * end in the off hand (gevrGexBatPose; user, test.30: the off hand planted,
 * the primary hand slides). */
void gevrGexBatReachCm(f32 *nearest, f32 *farthest);   /* gun.c: real cm below the fist */
s32 gevrGexBatLine(s32 hand, f32 at[3], f32 dir[3], f32 *below, f32 *above);   /* gun.c: its axis as drawn */
#define GEVR_TWOHAND_FORE_MIN 0.2f
#define GEVR_TWOHAND_FORE_MAX 0.55f

static s32 gevrTwoHandIsHandgun(s32 item)
{
    switch (GEVR_ITEM_AS(item))
    {
        case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_RUGER: case ITEM_GOLDENGUN:
        case ITEM_SILVERWPPK: case ITEM_GOLDWPPK: case ITEM_FLAREPISTOL: case ITEM_TASER: case ITEM_LASER:
            return TRUE;
        default:
            return FALSE;
    }
}

/* The palm of a hand in a gun viewmodel: the taser's centre in GtaserZ,
 * where #41 holds the grenade, in model units (0.085 cm each at normal size) */
static const f32 s_gevrTwoHandPalm[3] = { 1.0f, 79.5f, 57.5f };

/*
 * The point where the off hand holds nearest the off hand, and how far the
 * hand is from it (real cm). The barrel runs along the gun as drawn, to the
 * muzzle or GEVR_TWOHAND_BARREL_CM, from the trigger fist - the controller -
 * or, with drawn set, from the gun hand's palm as the model draws it: that is
 * about 7 cm behind the controller and up, and holding by the controller left
 * a gap between the hand and the pistol's grip (user). Taking hold measures
 * from the controller (the player's hands); drawing uses the model.
 */
extern s32 gevrGexForePoint(f32 out[3]);   /* gun.c: where GE-X's left hand holds the gun */
s32 gevrGexHeldPalm(f32 out[3]);            /* below */
extern int VrGexGuns;                       /* vr_settings_defaults.c: GoldenEye X's models */

static s32 gevrTwoHandBarrel(f32 opos[3], f32 snap[3], f32 *distcm, s32 drawn)
{
    f32 gpos[3], right[3], up[3], back[3], ignore[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 len = GEVR_TWOHAND_BARREL_CM * cm * gevrGunSizeFactor();
    f32 t, tmin, tmax, d[3];
    s32 i;
    const s32 gun = s_gevrTwoHandGun;
    const s32 gunctrl = 1 - gun, supportctrl = gun;

    if (cm < 1e-6f || !gevrGripAxes(gunctrl, gpos, right, up, back) || !gevrGripAxesRaw(supportctrl, opos, ignore, ignore, ignore))
    {
        return FALSE;
    }
    if (gevrStereoClubBat(gun))
    {
        /* the bat: anywhere on the barrel below the fist (gevrGexBatReachCm) -
         * along the rifle as drawn, through the fist and its Gun fit, not the
         * controller's line beside it (user: the off hand did not attach) */
        f32 below, above, nearest, farthest, at[3], dir[3];

        if (gevrGexBatLine(gun, at, dir, &below, &above))
        {
            for (i = 0; i < 3; i++)
            {
                gpos[i] = at[i];
                up[i] = dir[i];
            }
        }
        gevrGexBatReachCm(&nearest, &farthest);
        gevrBatOffPalm(gun, opos);   /* the watch arm takes it with its hand, not its wrist */
        for (i = 0; i < 3; i++)
        {
            d[i] = opos[i] - gpos[i];
        }
        t = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
        tmin = -farthest * cm;
        tmax = -nearest * cm;
        if (t < tmin) t = tmin;
        if (t > tmax) t = tmax;
        for (i = 0; i < 3; i++)
        {
            snap[i] = gpos[i] + up[i] * t;
            d[i] = opos[i] - snap[i];
        }
        *distcm = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / cm;
        return TRUE;
    }
    if (!drawn && gevrGexPistolPoint(TRUE, snap))
    {
        for (i = 0; i < 3; i++) d[i] = opos[i] - snap[i];
        *distcm = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]) / cm;
        return TRUE;
    }
    if (!drawn && gevrGexForePoint(snap))
    {
        /* GoldenEye X: where its own left hand holds (gun.c; Gun fit's grip mode
         * moves it), from the off hand as drawn (user: it was taken too near
         * the magazine) */
        f32 palm[3];
        const f32 *from = VrGexGuns && gevrGexHeldPalm(palm) ? palm : opos;

        for (i = 0; i < 3; i++)
        {
            d[i] = from[i] - snap[i];
        }
        *distcm = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / cm;
        return TRUE;
    }
    if (drawn)
    {
        Mtxf gm;

        if (!gevrStereoGunMatrix(gun, &gm))
        {
            return FALSE;
        }
        for (i = 0; i < 3; i++)
        {
            gpos[i] = gm.m[3][i] + 0.1f * (s_gevrTwoHandPalm[0] * gm.m[0][i] + s_gevrTwoHandPalm[1] * gm.m[1][i]
                                           + s_gevrTwoHandPalm[2] * gm.m[2][i]);
        }
    }
    if (s_gevrMuzzleValid[gun])
    {
        f32 m[3];

        for (i = 0; i < 3; i++)
        {
            m[i] = s_gevrMuzzle[gun][i] - gpos[i];
        }
        len = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = opos[i] - gpos[i];
    }
    t = -(d[0] * back[0] + d[1] * back[1] + d[2] * back[2]);
    tmin = tmax = 0.0f;
    if (!gevrTwoHandIsHandgun(getCurrentPlayerWeaponId(gun)))
    {
        /* drawn: the one point; taking hold: anywhere on the fore-end */
        tmin = len * (drawn ? GEVR_TWOHAND_FORE : GEVR_TWOHAND_FORE_MIN);
        tmax = len * (drawn ? GEVR_TWOHAND_FORE : GEVR_TWOHAND_FORE_MAX);
    }
    if (t < tmin) t = tmin;
    if (t > tmax) t = tmax;
    for (i = 0; i < 3; i++)
    {
        snap[i] = gpos[i] - back[i] * t;
        d[i] = opos[i] - snap[i];
    }
    *distcm = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / cm;
    return TRUE;
}

/* the off hand takes hold - of the gun with both hands, or a magazine: a short buzz in it (user) */
static void gevrOffHandGripBuzz(void)
{
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);   /* vr_input.cpp */

    if (vr_haptics_ready())
    {
        trigger_haptic_vibration_c(gevrReloadSupportGun(), 0.35f, 0.04f);
    }
}

/* gunfire.c gunTickGameplay, each tick */
s32 gevrStereoTwoHandUpdate(void)
{
    extern _Bool get_button_state(int hand_index, const char *button_name);
    s32 gun = gevrTwoHandGunCandidate();
    s32 item = gun >= 0 ? getCurrentPlayerWeaponId(gun) : ITEM_UNARMED;
    s32 was = s_gevrTwoHand;
    f32 opos[3], snap[3], dist = 0.0f;
    const char *why = "";
    s32 claimed = FALSE;

    static s32 s_farFrames = 0;
    static s32 s_gripWas[2];
    s32 press;

    /* Remote players have no tracked hands on this headset. */
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        return FALSE;

    if (gun >= 0 && gun != s_gevrTwoHandGun)
    {
        s_gevrTwoHand = FALSE;
        s_gevrTwoHandAmt = 0.0f;
        s_gevrTwoHandResetDir = TRUE;
        s_farFrames = 0;
        s_gevrTwoHandGun = gun;
    }
    const s32 supportctrl = s_gevrTwoHandGun;
    press = get_button_state(supportctrl, "grip") && !s_gripWas[supportctrl];
    s_gripWas[0] = get_button_state(0, "grip");
    s_gripWas[1] = get_button_state(1, "grip");
    s32 pistolSupport = gevrGexPistolSupportAllowed();

    if (!g_gevrStereo || gun < 0 || !(gevrStereoTwoHandItem(item) || gevrStereoHandClub(s_gevrTwoHandGun))
        || g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state != 0
        || g_CurrentPlayer->hands[s_gevrTwoHandGun].field_87F == 0)
    {
        s_gevrTwoHand = FALSE;
        s_farFrames = 0;
        why = ", not a two-handed gun now";
    }
    else if (!get_button_state(supportctrl, "grip"))
    {
        s_gevrTwoHand = FALSE;
        s_farFrames = 0;
        why = ", let go";
    }
    else if (s_gevrRack[s_gevrTwoHandGun].pending > 0)
    {
        /* Hand reload (gevr_rack.h): the gun waits for its slide, bolt or pump, and
         * that is what the off hand's grip is for. The hold would turn the gun with
         * the hand that has to slide along it (user, 2026-11-21: "it should
         * prioritize racking the slide instead of two-hand gripping it"); it takes
         * the gun again by itself once racked, the grip still held. */
        s_gevrTwoHand = FALSE;
        s_farFrames = 0;
        why = ", racking";
    }
    else
    {
        if (!gevrVrGripTracked(0) || !gevrVrGripTracked(1))
        {
            /* Keep the last supported aim while the grip remains pressed.
             * Near the headset, the support controller can be occluded for
             * much longer than ten frames; dropping the hold snaps the scope. */
            s_farFrames = 0;
        }
        else if (gevrTwoHandBarrel(opos, snap, &dist, FALSE))
        {
            extern s32 gevrReloadClaimsOffHand(void);

            /* Hand reload: the off hand at the magazine is reloading, not holding (user) */
            claimed = !s_gevrTwoHand && gevrReloadClaimsOffHand();
            if (pistolSupport
                && dist < (s_gevrTwoHand ? GEVR_TWOHAND_KEEP_CM : GEVR_TWOHAND_PRESS_CM)
                && (s_gevrTwoHand || !claimed))
            {
                s_gevrTwoHand = TRUE;
                s_farFrames = 0;
            }
            else if (!s_gevrTwoHand || ++s_farFrames >= 8)
            {
                s_gevrTwoHand = FALSE;
                s_farFrames = 0;
                why = ", too far";
            }
        }
        else
        {
            s_farFrames = 0;
        }
    }
    if (s_gevrTwoHand != was)
    {
        if (s_gevrTwoHand)
        {
            extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
            extern int vr_haptics_ready(void);
            if (vr_haptics_ready()) trigger_haptic_vibration_c(supportctrl, 0.35f, 0.04f);
        }
        sysLogPrintf(LOG_NOTE, "stereo: two-handed hold %s (item %d, off hand %.1f cm from the barrel%s)",
                     s_gevrTwoHand ? "on" : "off", item, dist, s_gevrTwoHand ? "" : why);
    }
    else if (press && !s_gevrTwoHand && (gevrStereoTwoHandItem(item) || gevrStereoHandClub(s_gevrTwoHandGun)))
    {
        sysLogPrintf(LOG_NOTE, "stereo: two-handed hold not taken (item %d, off hand %.1f cm from the barrel%s)",
                     item, dist, claimed ? ", reloading" : "");
    }
    if (gevrAimLogEnabled() && (gevrVrGripSnapshotId() % 6) == 0)
    {
        sysLogPrintf(LOG_NOTE, "aim79 hold frame %u item %d grip %d tracked %d/%d hold %d far %d dist %.1f amt %.2f",
                     gevrVrGripSnapshotId(), item, get_button_state(supportctrl, "grip"),
                     gevrVrGripTracked(0), gevrVrGripTracked(1), s_gevrTwoHand,
                     s_farFrames, dist, s_gevrTwoHandAmt);
    }
    s_gevrTwoHandAmt += ((s_gevrTwoHand ? 1.0f : 0.0f) - s_gevrTwoHandAmt) * GEVR_TWOHAND_EASE;
    if (!s_gevrTwoHand && s_gevrTwoHandAmt < 0.001f)
    {
        s_gevrTwoHandAmt = 0.0f;
        s_gevrTwoHandResetDir = TRUE;
    }
    return s_gevrTwoHand;
}

s32 gevrStereoTwoHandGrip(void)
{
    return g_gevrStereo && s_gevrTwoHand;
}

/* chraction.c handles_shot_actors: the rifle butt held with both hands hits harder (user) */
s32 gevrStereoClubTwoHanded(void)
{
    return gevrStereoTwoHandGrip() && gevrStereoHandClub(s_gevrTwoHandGun);
}

/*
 * Issue #55: chop with the free hand while the other holds a gun.
 *
 * The hand's speed is Perfect Dark VR's (bondgun.c bgunTickGameplay,
 * WEAPON_UNARMED): the controller's velocity less the head's, so walking does
 * not punch, turned into the controller's own frame by its worldToLocal, and
 * from there into view space by the grip's axes (gevrGripAxesRaw).
 *
 * The hit is taken on contact, as GEVR PC's hand melee (gevr-up
 * GETV_VR_HANDMELEE and SWINGHIT: a touch radius and a swing speed):
 * whenever the hand, moving into a guard at GEVR_CHOP_HIT or more, comes
 * within GEVR_CHOP_TOUCH_CM of him, GoldenEye's own fist lands (chrprop.c
 * gevrChopHit: its guards, checks and ITEM_FIST damage), the blow going from
 * the eye to the hand as the fist's goes along the view. Set off by Perfect
 * Dark's swing test instead, the wind-up started the chop and the blow coming
 * down after it was lost, and the blows themselves - down on the hand's edge,
 * 1.4-1.9 m/s - mostly missed the test's 1.6 across the hand (user, logged).
 * Moving at any speed in any direction, the hand lifted off a guard after a
 * chop chopped him again (user); moving into him is toward his box or down.
 *
 * A swing gives the fist's whiff if it lands nothing in GEVR_CHOP_TICKS: 1.2
 * m/s out ahead, or 1.6 across or down (Perfect Dark's fist's 1.5 and 2.5 took
 * a wild swing, user), never up or back. Perfect Dark's thrust is the grip's
 * +Y, which here runs back to the wrist (the barrel is -Y, measured above), so
 * pulling the hand back or lifting it for a chop whiffed.
 *
 * The pace is GoldenEye's (user: its fist has a limit). A punch there runs its
 * keyframes to the end before a held trigger starts the next (gunfire.c,
 * gun.c gunSample1PTransform): fistMeleeKeyframes 42 ticks, the knife's slashes
 * and the sniper club's quicker swing 52. So a hand lands a blow once a cycle,
 * in place of GEVR PC's 30-tick cooldown. The game has one fist; the other hand
 * waits half a cycle after a blow, so the two in turn land one each 21 ticks
 * at most, not one each 15 (user: left and right back to back were
 * overpowered). A blow held back does nothing, and makes no whiff.
 * files/gevr_melee.txt "same other" (ticks) overrides both, for tuning,
 * re-read every couple of seconds.
 *
 * Either hand, whatever it holds (user), as Perfect Dark VR punches, stabs
 * and pistol-whips by swinging; the trigger still does what it did. The damage
 * is GoldenEye's melee: the fist's, as it gives the sniper club, or the
 * knife's for the knife (chraiCheckUseHeldItem). A blow lands along what is
 * held, from the hand to the gun's muzzle as drawn, or to the club's butt;
 * a bare hand, the knife or a gadget at the hand. A hand holding anything but
 * the fist or the knife needs GEVR_CHOP_HIT_ARMED, Perfect Dark's pistol-whip
 * speed, so turning a gun on a guard beside you does not strike him. Every
 * blow that misses whiffs, GoldenEye's fist's sound (its own is the fist's
 * alone; the knife and a gun were silent, user); an armed swing must pass
 * Perfect Dark's pistol-whip test, 2 m/s any way but up or back, so aiming
 * stays quiet.
 *
 * Run from lvlRender beside the game's own fist (lv.c), not the move tick.
 */
#define GEVR_CHOP_HIT 1.0f        /* m/s, the hand's speed at contact */
#define GEVR_CHOP_HIT_ARMED 2.0f  /* m/s, with a gun or a gadget in the hand */
#define GEVR_CHOP_SWING_ARMED 2.0f   /* m/s, its whiff: Perfect Dark's pistol-whip test */
#define GEVR_CHOP_THRUST 1.2f     /* m/s, a swing that whiffs: out ahead */
#define GEVR_CHOP_SLASH 1.6f      /* across or down */
#define GEVR_CHOP_TOUCH_CM 10.0f
#define GEVR_CHOP_TICKS 20
#define GEVR_CHOP_CYCLE_FIST 42   /* ticks between a hand's blows */
#define GEVR_CHOP_CYCLE_KNIFE 52

static void gevrWorldToLocal(const f32 q[4], const f32 v[3], f32 out[3])
{
    f32 qw = q[0], qx = -q[1], qy = -q[2], qz = -q[3];
    f32 tx = 2.0f * (qy * v[2] - qz * v[1]);
    f32 ty = 2.0f * (qz * v[0] - qx * v[2]);
    f32 tz = 2.0f * (qx * v[1] - qy * v[0]);

    out[0] = v[0] + qw * tx + qy * tz - qz * ty;
    out[1] = v[1] + qw * ty + qz * tx - qx * tz;
    out[2] = v[2] + qw * tz + qx * ty - qy * tx;
}

/*
 * GsniperrifleZ's butt, model units: its lowest vertex along the barrel axis,
 * measured from the ROM (x -53..47, y -133..107, z -320..772: 93 cm). The
 * model has no bounding box node, and its drawn matrices are fixed point by
 * the tick, so the club's end is taken from this through the float gun matrix
 * (hands[].gunmtx_camspace, model units x 0.1 as GEVR_TWOHAND_PALM).
 */
static const f32 s_gevrClubButt[3] = { -13.0f, 26.75f, -320.0f };

/* lv.c lvlRender, each frame: ctrl 0 the off hand, 1 the gun hand */
static s32 s_gevrChopSwing[2];   /* ticks left of "a swing began" (gevrHandChopSwinging) */

s32 gevrReloadHoldsHand(s32 ctrl);   /* below: the hand is reloading, it does not swing */

static s32 s_gevrThrowWindup[2];   /* below: the grip winds up a motion throw */

void gevrHandChopTick(s32 ctrl)
{
    if (gevrSpectating() || gevrCoopLocalDowned()) return;
    extern float vr_ctrl_quat_play[2][4];     /* vr_input.cpp: the gesture frame, play space */
    extern float vr_ctrl_velocity_play[2][3];
    extern float vr_head_velocity_play[3];    /* vr_openxr.cpp */
    extern s32 gevrChopHit(const f32 from[3], const f32 to[3], f32 touch, const f32 dir[3], s32 item_id,
                           const f32 vel[3], f32 need, s32 land, f32 *into);   /* chrprop.c */
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);        /* vr_input.cpp */
    extern int gevrBodySlotQuiet(int ctrl);   /* gevr_bodyslots.c */
    static s32 s_whiff[2];   /* ticks until a swing that has landed nothing whiffs, 0 none */
    static s32 s_cool[2];    /* ticks until the hand's next blow can land */
    static s32 s_fast[2];    /* Perfect Dark's vr_hand_triggered: the hand has not slowed yet */
    static s32 s_told[2];    /* tuning: what this touch has logged, gevrChopHit's 1 or 2 */
    static s32 s_pace[2] = { -1, -1 };   /* files/gevr_melee.txt: same hand, other hand */
    static u32 s_read;
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    s32 item = getCurrentPlayerWeaponId(hand);
    s32 bare = item == ITEM_UNARMED || item == ITEM_FIST;
    s32 club = item == ITEM_FIST && g_CurrentPlayer->cur_item_weapon_getname == ITEM_SNIPERRIFLE;
    /* a throwing knife in the hand stabs as the knife does (user: not a punch) */
    s32 knife = item == ITEM_KNIFE || item == ITEM_THROWKNIFE;
    s32 damage = knife ? ITEM_KNIFE : ITEM_FIST;
    f32 need = (bare || knife) ? GEVR_CHOP_HIT : GEVR_CHOP_HIT_ARMED;
    f32 rel[3], loc[3], vel[3], at[3], right[3], up[3], back[3], thrust, slash, speed;
    s32 fast;
    s32 i;

    if (s_gevrChopSwing[ctrl] > 0)
    {
        s_gevrChopSwing[ctrl] -= g_ClockTimer;
    }
    if (ctrl == 0 && (s_read++ % 120) == 0)
    {
        FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_melee.txt", "r");
        s32 same = -1, other = -1;

        if (f != NULL)
        {
            if (fscanf(f, "%d %d", &same, &other) != 2)
            {
                same = other = -1;
            }
            fclose(f);
        }
        if (same != s_pace[0] || other != s_pace[1])
        {
            s_pace[0] = same;
            s_pace[1] = other;
            sysLogPrintf(LOG_NOTE, "stereo: melee pace %d ticks same hand, %d other hand (-1 GoldenEye's)", same, other);
        }
    }

    if (s_cool[ctrl] > 0)
    {
        s_cool[ctrl] -= g_ClockTimer;
    }
    /* the off hand on the gun, or either hand at the watch laser, is holding on */
    if (!g_gevrStereo || g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state != 0
        || (netIsActive() && g_CurrentPlayer->mpmenuon)
        || g_PlayerIsInTank == 1 || gevrStereoWatchGrip() || (ctrl == gevrStereoTwoHandSupportCtrl() && gevrStereoTwoHandGrip())
        || gevrReloadHoldsHand(ctrl) || gevrBodySlotQuiet(ctrl)   /* a reach for a body slot isn't a blow */
        || s_gevrThrowWindup[hand]   /* winding up a throw (grip held): a throw, not a blow (user) */
        || !gevrGripAxesRaw(ctrl, at, right, up, back))
    {
        s_whiff[ctrl] = 0;
        s_fast[ctrl] = TRUE;   /* a hand let go mid-swing is not a swing */
        s_told[ctrl] = 0;
        return;
    }

    for (i = 0; i < 3; i++)
    {
        rel[i] = vr_ctrl_velocity_play[ctrl][i] - vr_head_velocity_play[i];
    }
    gevrWorldToLocal(vr_ctrl_quat_play[ctrl], rel, loc);
    /* the grip's +X, +Y and +Z are right, back and down */
    for (i = 0; i < 3; i++)
    {
        vel[i] = loc[0] * right[i] + loc[1] * back[i] - loc[2] * up[i];
    }
    speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    thrust = -vel[2];
    slash = sqrtf(vel[0] * vel[0] + (vel[1] < 0.0f ? vel[1] * vel[1] : 0.0f));
    if (bare || knife)
    {
        fast = thrust > GEVR_CHOP_THRUST || slash > GEVR_CHOP_SLASH;
    }
    else
    {
        fast = thrust > GEVR_CHOP_SWING_ARMED || slash > GEVR_CHOP_SWING_ARMED;
    }

    /* not while the last blow's follow-through is still going, nor while the hand recovers */
    if (fast && !s_fast[ctrl] && s_whiff[ctrl] <= 0 && s_cool[ctrl] <= 0)
    {
        s_whiff[ctrl] = GEVR_CHOP_TICKS;
        s_gevrChopSwing[ctrl] = 3;   /* online the copies swing on it too (net_player_sync.c) */
        if (knife)
        {
            /* the knife's own slash, as its trigger attack plays it (gunfire.c), no animation */
            extern struct sfx3 knife_throw_sounds;   /* gun.c */

            sndPlaySfx(g_musicSfxBufferPtr, knife_throw_sounds.half[randomGetNext() % 3U], NULL);
        }
    }
    s_fast[ctrl] = fast;

    if (speed < need)
    {
        s_told[ctrl] = 0;
    }
    else
    {
        f32 end[3], dir[3], len, into;
        f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
        s32 cycle = s_pace[0] >= 0 ? s_pace[0] : (knife || club) ? GEVR_CHOP_CYCLE_KNIFE : GEVR_CHOP_CYCLE_FIST;
        s32 other = s_pace[1] >= 0 ? s_pace[1] : cycle / 2;
        s32 got;

        end[0] = at[0];
        end[1] = at[1];
        end[2] = at[2];
        if (club && gevrStereoClubBat(GUNRIGHT) && gevrGexBatEnd(GUNRIGHT, end))
        {
            /* the bat's butt as drawn (gun.c gevrGexBatPose) */
        }
        else if (club)
        {
            Mtxf *g = &g_CurrentPlayer->hands[GUNRIGHT].gunmtx_camspace;

            for (i = 0; i < 3; i++)
            {
                end[i] = g->m[3][i] + 0.1f * (s_gevrClubButt[0] * g->m[0][i] + s_gevrClubButt[1] * g->m[1][i]
                                              + s_gevrClubButt[2] * g->m[2][i]);
            }
        }
        else if (!bare && !knife && s_gevrMuzzleValid[hand] && s_gevrMuzzleItem[hand] == item)
        {
            end[0] = s_gevrMuzzle[hand][0];
            end[1] = s_gevrMuzzle[hand][1];
            end[2] = s_gevrMuzzle[hand][2];
        }
        len = sqrtf(end[0] * end[0] + end[1] * end[1] + end[2] * end[2]);
        for (i = 0; i < 3; i++)
        {
            dir[i] = len > 1e-6f ? end[i] / len : (i == 2 ? -1.0f : 0.0f);
        }
        {
            extern s32 g_gevrChopBleeds;   /* chrprop.c: the Blood patch's melee blood */
            g_gevrChopBleeds = knife || club || !bare;   /* a blade or a gun butt, not a fist */
            got = gevrChopHit(at, end, GEVR_CHOP_TOUCH_CM * cm, dir, damage, vel, need, s_cool[ctrl] <= 0, &into);
            g_gevrChopBleeds = 0;
        }
        if (got == 2 && s_cool[ctrl] <= 0)
        {
            f32 d[3];

            for (i = 0; i < 3; i++)
            {
                d[i] = end[i] - at[i];
            }
            sysLogPrintf(LOG_NOTE, "stereo: %s blow (item %d%s) landed at %.2f m/s, %.2f into him, reach %.0f cm; next in %d, other hand %d",
                         ctrl ? "gun hand" : "off hand", item, club ? ", club" : "", speed, into,
                         cm > 1e-6f ? sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / cm : 0.0f, cycle, other);
            if (vr_haptics_ready())
            {
                trigger_haptic_vibration_c(ctrl, 0.8f, 0.08f);
            }
            s_cool[ctrl] = cycle;
            if (s_cool[!ctrl] < other)
            {
                s_cool[!ctrl] = other;
            }
            s_told[ctrl] = 2;   /* its follow-through is not a blow held back */
        }
        else if (got == 0)
        {
            s_told[ctrl] = 0;
        }
        else if (got != s_told[ctrl])
        {
            if (got == 2)
            {
                sysLogPrintf(LOG_NOTE, "stereo: %s blow held back, %d ticks to go", ctrl ? "gun hand" : "off hand", s_cool[ctrl]);
            }
            else
            {
                sysLogPrintf(LOG_NOTE, "stereo: %s hand on a guard, moving off him (%.2f m/s, %.2f into him)",
                             ctrl ? "gun hand" : "off hand", speed, into);
            }
            s_told[ctrl] = got;
        }
        if (got == 2)
        {
            s_whiff[ctrl] = 0;   /* it touched him */
        }
    }

    if (s_whiff[ctrl] > 0)
    {
        s_whiff[ctrl] -= g_ClockTimer;
        if (s_whiff[ctrl] <= 0)
        {
            sysLogPrintf(LOG_NOTE, "stereo: %s swing missed", ctrl ? "gun hand" : "off hand");
            if (!knife)
            {
                sndPlaySfx(g_musicSfxBufferPtr, PUNCHING_AIR_SFX, NULL);   /* a knife's slash already sounded */
            }
        }
    }
}

/*
 * chrprop.c chraiCheckUseHeldItem: the taser's trigger in the headset. It
 * reaches as far as the arm holds it (user: GoldenEye's taser shot as far as
 * a gun): a guard within GEVR_TASER_TOUCH_CM of the line from the hand to the
 * taser's tip is struck with its damage, standing still or not. With none
 * touched the caller falls back to GoldenEye's own melee reach.
 */
#define GEVR_TASER_TOUCH_CM 12.0f
#define GEVR_TASER_TIP_CM   15.0f   /* the tip, when the drawn one is not known */

s32 gevrTaserTouch(s32 hand)
{
    extern s32 gevrChopHit(const f32 from[3], const f32 to[3], f32 touch, const f32 dir[3], s32 item_id,
                           const f32 vel[3], f32 need, s32 land, f32 *into);   /* chrprop.c */
    const f32 still[3] = { 0.0f, 0.0f, 0.0f };
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 at[3], right[3], up[3], back[3], end[3], dir[3], len, into;
    s32 ctrl = hand == GUNRIGHT ? 1 : 0;
    s32 i;

    if (!g_gevrStereo || (hand != GUNRIGHT && hand != GUNLEFT) || cm < 1e-6f
        || !gevrGripAxesRaw(ctrl, at, right, up, back))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        end[i] = s_gevrMuzzleValid[hand] && GEVR_ITEM_AS(s_gevrMuzzleItem[hand]) == ITEM_TASER
            ? s_gevrMuzzle[hand][i] : at[i] - back[i] * GEVR_TASER_TIP_CM * cm;
    }
    len = sqrtf(end[0] * end[0] + end[1] * end[1] + end[2] * end[2]);
    for (i = 0; i < 3; i++)
    {
        dir[i] = len > 1e-6f ? end[i] / len : (i == 2 ? -1.0f : 0.0f);
    }
    if (gevrChopHit(at, end, GEVR_TASER_TOUCH_CM * cm, dir, ITEM_TASER, still, 0.0f, TRUE, &into) == 2)
    {
        sysLogPrintf(LOG_NOTE, "stereo: taser touched a guard");
        return TRUE;
    }
    return FALSE;
}

/* net_player_sync.c: this hand began a swing within the last few ticks */
s32 gevrHandChopSwinging(s32 ctrl)
{
    return ctrl >= 0 && ctrl < 2 && s_gevrChopSwing[ctrl] > 0;
}

#define GEVR_MOTION_THROW_MIN_SPEED 0.8f

/* the hand's world velocity while winding up, for the release (port/src/gevr_throw.c, #384) */
static GevrThrowHistory s_gevrThrowHist[2];
static u64 s_gevrThrowT0[2];   /* the wind-up's start: samples are timed from it (a float of the uptime loses the milliseconds) */
static s32 s_gevrThrowWindup[2] = { 0, 0 };
/* a motion throw has just been made: GoldenEye's recovery and the next item's
 * raise stay off the tracked hand until it is idle again */
static s32 s_gevrMotionRecover[2] = { 0, 0 };
static f32 s_gevrGripPeak[2] = { 0.0f, 0.0f };
static s32 s_gevrGripArmed[2] = { 0, 0 };
static s32 s_gevrThrowSpent[2];   /* a partial let-go cannot start another throw */
static s32 s_gevrTrackingLostFrames[2] = { 0, 0 };

/*
 * gunfire.c: the grip's motion throw owns this hand - winding up (the grip
 * held; a grenade cooks on the trigger meanwhile) or recovering from a throw.
 * GoldenEye's keyframe swing then stays off the tracked hand (user: it threw
 * the arm a second time); a trigger throw or stab keeps its animation.
 */
s32 gevrMotionThrowOwnsHand(s32 hand)
{
    if (hand < 0 || hand > 1 || g_CurrentPlayer == NULL)
    {
        return FALSE;
    }
    if (s_gevrMotionRecover[hand] && g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_IDLE)
    {
        s_gevrMotionRecover[hand] = FALSE;
    }
    return s_gevrThrowWindup[hand] || s_gevrMotionRecover[hand];
}

void gevrMotionThrowTick(s32 hand)
{
    extern float vr_ctrl_velocity_play[2][3];
    extern float vr_head_velocity_play[3];
    extern float vr_ctrl_quat_play[2][4];
    extern int VrMotionThrowing;   /* vr_settings_defaults.c; int on both sides */
    extern float VrMotionThrowPitch;
    extern float VrMotionThrowGazeAssist;
    extern float VrMotionThrowStrength;
    extern s32 g_gevrStereo;
    extern float get_analog_value(int hand_index, const char *input_name);
    extern s32 gevrDualWielding(void);
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);
    extern s32 gevrIsThrowable(s32 item);
    extern s32 g_gevrMotionThrowActive[2];
    extern struct coord3d g_gevrMotionThrowVel[2];
    extern void generate_player_thrown_grenade(s32 hand);
    extern void generate_player_thrown_knife(s32 hand);
    extern void generate_player_thrown_object(s32 hand);

    /* The wind-up state below is the local player's; another player's copy
     * (dead or alive) must not touch it. */
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
    {
        return;
    }

    extern int vr_mr_wants_third_person(void);
extern int vr_mr_room_bond_active(void);
    if (!g_gevrStereo || !VrMotionThrowing || vr_mr_wants_third_person() || g_CurrentPlayer == NULL || g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state != 0 || g_PlayerIsInTank == 1)
    {
        s_gevrThrowWindup[hand] = 0;
        s_gevrGripArmed[hand] = 0;
        s_gevrGripPeak[hand] = 0.0f;
        s_gevrTrackingLostFrames[hand] = 0;
        return;
    }

    s32 ctrl = gevrShotCtrl(hand);
    s32 item = getCurrentPlayerWeaponId(hand);
    f32 grip_val = get_analog_value(ctrl, "grip");
    if (grip_val < 0.25f) s_gevrThrowSpent[hand] = FALSE;
    extern int gevrBodySlotHoldsGrip(int ctrl);   /* gevr_bodyslots.c: a body slot took this grip */
    extern s32 gevrGripGestureTaken(s32 ctrl);

    /* Wait for the fresh press's decision. Once taken, the gesture owns
     * the whole squeeze, including a partial release below the button threshold. */
    if (!gevrIsThrowable(item) || gevrBodySlotHoldsGrip(ctrl) || gevrGripGestureTaken(ctrl))
    {
        s_gevrThrowWindup[hand] = 0;
        s_gevrGripArmed[hand] = 0;
        s_gevrGripPeak[hand] = 0.0f;
        s_gevrTrackingLostFrames[hand] = 0;
        return;
    }

    struct hand *handptr = &g_CurrentPlayer->hands[hand];
    if (handptr->weapon_ammo_in_magazine <= 0 ||
        handptr->weapon_action_state == GUN_ANIM_STATE_GRENADE_RECOVER ||
        handptr->weapon_action_state == GUN_ANIM_STATE_GRENADE_THROW)
    {
        s_gevrThrowWindup[hand] = 0;
        s_gevrGripArmed[hand] = 0;
    }

    /* Arm windup when grip is squeezed >= 0.55f (and user had released past 0.25f previously) */
    if (grip_val >= 0.55f && !s_gevrGripArmed[hand] && !s_gevrThrowSpent[hand])
    {
        if (handptr->weapon_ammo_in_magazine > 0 &&
            (handptr->weapon_action_state == GUN_ANIM_STATE_IDLE ||
             (item == ITEM_GRENADE && handptr->weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)))
        {
            s_gevrGripArmed[hand] = 1;
            s_gevrThrowWindup[hand] = 1;
            s_gevrGripPeak[hand] = grip_val;
            s_gevrTrackingLostFrames[hand] = 0;
            gevrThrowReset(&s_gevrThrowHist[hand]);
            s_gevrThrowT0[hand] = sysGetMicroseconds();
            if (vr_haptics_ready())
            {
                trigger_haptic_vibration_c(ctrl, 0.25f, 0.04f);
            }
        }
    }

    /* Track peak grip compression and trigger release at 90% peak squeeze */
    s32 release = 0;
    if (s_gevrGripArmed[hand])
    {
        if (grip_val > s_gevrGripPeak[hand])
        {
            s_gevrGripPeak[hand] = grip_val;
        }

        /* Release immediately when grip drops to 90% of peak squeeze, or below 0.35f */
        if (grip_val < s_gevrGripPeak[hand] * 0.90f || grip_val < 0.35f)
        {
            release = 1;
            s_gevrGripArmed[hand] = 0;
            s_gevrThrowSpent[hand] = TRUE;
        }
    }
    else
    {
        /* Reset peak only when fully released below 0.25f, ready for next throw */
        if (grip_val < 0.25f)
        {
            s_gevrGripPeak[hand] = 0.0f;
        }
    }

    f32 at[3], right[3], up[3], back[3];
    s32 has_axes = gevrGripAxesRaw(ctrl, at, right, up, back);
    if (!has_axes)
    {
        s_gevrTrackingLostFrames[hand]++;
        if (s_gevrTrackingLostFrames[hand] > 15)
        {
            /* Tracking lost for too long (>250ms), cancel windup */
            s_gevrThrowWindup[hand] = 0;
            s_gevrGripArmed[hand] = 0;
            return;
        }
    }
    else
    {
        s_gevrTrackingLostFrames[hand] = 0;
    }

    struct coord3d world_vel;
    world_vel.x = 0.0f;
    world_vel.y = 0.0f;
    world_vel.z = 0.0f;

    /*
     * The hand's velocity in the room, as the runtime gives it, turned into the
     * game's view by the head the camera was taken from and from there into the
     * world: Perfect Dark VR's throw (bondgun.c vr_record_throw_sample: the
     * play-space velocity by the body's turn alone), not through the
     * controller's own turn, which mixed a steadied game-frame turn with the
     * raw newest one (vr_openxr.cpp gevrVrPlayDirToCamera). Less the head's
     * level velocity: the head's walk in the room walks Bond (gevrStereoHeadWalk
     * above), and gun.c adds Bond's own movement to every throw, so a step or
     * a lean into the throw would count twice. Its height moves no body.
     */
    if (has_axes)
    {
        extern int gevrVrPlayDirToCamera(const float in[3], float out[3]);   /* vr_openxr.cpp */
        f32 rel[3], vel[3];

        rel[0] = vr_ctrl_velocity_play[ctrl][0] - vr_head_velocity_play[0];
        rel[1] = vr_ctrl_velocity_play[ctrl][1];
        rel[2] = vr_ctrl_velocity_play[ctrl][2] - vr_head_velocity_play[2];
        if (gevrVrPlayDirToCamera(rel, vel))
        {
            world_vel.x = vel[0];
            world_vel.y = vel[1];
            world_vel.z = vel[2];
            mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (f32 *)&world_vel);
        }

        /* While grip is held: keep the sample for the release */
        if (s_gevrThrowWindup[hand] && s_gevrGripArmed[hand])
        {
            /* the runtime's velocity was not valid (vr_input.cpp zeroes it): no sample */
            if (world_vel.x != 0.0f || world_vel.y != 0.0f || world_vel.z != 0.0f)
            {
                gevrThrowPush(&s_gevrThrowHist[hand], (f32 *)&world_vel,
                              (f32)((sysGetMicroseconds() - s_gevrThrowT0[hand]) * 1e-6));
            }
        }
    }

    /* Grip released this frame (via 90% peak threshold) */
    if (release && s_gevrThrowWindup[hand])
    {
        s_gevrThrowWindup[hand] = 0;

        if (handptr->weapon_ammo_in_magazine <= 0)
        {
            return;
        }

        /*
         * The release velocity: the fastest sample of the wind-up's last
         * quarter second, steadied by its neighbours (port/src/gevr_throw.c:
         * Perfect Dark VR's peak, Half-Life: Alyx's and SteamVR's average
         * round it), not the release frame, when the hand is already slowing
         * and curving down (#384: "it doesn't go where I'm pointing"; the
         * old direction was 60% the release frame's). The throw aim help is
         * applied where the throw is made, from where it leaves (gun.c,
         * gevrMotionThrowAssist).
         */
        f32 dir[3], peak_age;
        f32 peak_speed = gevrThrowRelease(&s_gevrThrowHist[hand],
                                          (f32)((sysGetMicroseconds() - s_gevrThrowT0[hand]) * 1e-6),
                                          GEVR_THROW_WINDOW_S, GEVR_THROW_RADIUS_S, dir, &peak_age);

        if (peak_speed >= GEVR_MOTION_THROW_MIN_SPEED)
        {
            f32 dir_speed = 1.0f;

            if (dir_speed > 0.001f)
            {
                f32 dir_x = dir[0];
                f32 dir_y = dir[1];
                f32 dir_z = dir[2];

                /* Throw pitch (degrees): turned about the level axis across the
                 * throw. Not through the game's atan2f (0..2pi), which read a
                 * throw going down as nearly a full turn up. */
                if (VrMotionThrowPitch != 0.0f)
                {
                    f32 horiz = sqrtf(dir_x * dir_x + dir_z * dir_z);
                    if (horiz > 0.0001f)
                    {
                        f32 elev = (f32)atan2((double)dir_y, (double)horiz);
                        elev += VrMotionThrowPitch * (M_PI_F / 180.0f);
                        if (elev > 1.4f) elev = 1.4f;
                        if (elev < -1.4f) elev = -1.4f;
                        dir_y = sinf(elev);
                        f32 h_scale = cosf(elev) / horiz;
                        dir_x *= h_scale;
                        dir_z *= h_scale;
                    }
                }

                f32 speed_scale = (item == ITEM_THROWKNIFE) ? 5.0f : 3.8f;
                speed_scale *= VrMotionThrowStrength;
                f32 throw_mag = peak_speed * speed_scale;

                f32 min_mag = (item == ITEM_THROWKNIFE) ? 5.0f : 3.0f;
                f32 max_mag = (item == ITEM_THROWKNIFE) ? 50.0f : 40.0f;
                if (throw_mag < min_mag) throw_mag = min_mag;
                if (throw_mag > max_mag) throw_mag = max_mag;

                struct coord3d final_vel;
                final_vel.x = dir_x * throw_mag;
                final_vel.y = dir_y * throw_mag;
                final_vel.z = dir_z * throw_mag;

                /* the log for #384: how late the hand opened, and how far the
                 * throw left from where the hand pointed and the head looked */
                {
                    f32 barrel[3];
                    f32 look = dir_x * s_gevrCamLook.x + dir_y * s_gevrCamLook.y + dir_z * s_gevrCamLook.z;
                    f32 point = 0.0f;
                    if (has_axes)
                    {
                        barrel[0] = -back[0];
                        barrel[1] = -back[1];
                        barrel[2] = -back[2];
                        mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (struct coord3d *)barrel);
                        f32 bl = sqrtf(barrel[0] * barrel[0] + barrel[1] * barrel[1] + barrel[2] * barrel[2]);
                        point = bl > 1e-6f ? (dir_x * barrel[0] + dir_y * barrel[1] + dir_z * barrel[2]) / bl : 0.0f;
                    }
                    if (look > 1.0f) look = 1.0f;
                    if (look < -1.0f) look = -1.0f;
                    if (point > 1.0f) point = 1.0f;
                    if (point < -1.0f) point = -1.0f;
                    sysLogPrintf(LOG_NOTE, "stereo: throw release: peak %.0f ms before the grip opened, %d samples, "
                                 "%.0f deg off the view, %.0f deg off the barrel%s, pitch %+.0f deg",
                                 peak_age * 1000.0f, s_gevrThrowHist[hand].count,
                                 acos((double)look) * 57.2957795, acos((double)point) * 57.2957795,
                                 has_axes ? "" : " (untracked)",
                                 atan2((double)dir_y, (double)sqrtf(dir_x * dir_x + dir_z * dir_z)) * 57.2957795);
                }

                g_gevrMotionThrowActive[hand] = 1;
                s_gevrMotionRecover[hand] = TRUE;
                g_gevrMotionThrowVel[hand] = final_vel;

                if (item == ITEM_GRENADE)
                {
                    if (handptr->weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)
                    {
                        g_CurrentPlayer->last_z_trigger_timer = (s32)handptr->field_890;
                    }
                    else
                    {
                        g_CurrentPlayer->last_z_trigger_timer = 0;
                    }
                    generate_player_thrown_grenade(hand);
                    handptr->weapon_ammo_in_magazine -= 1;
                    handptr->weapon_action_state = GUN_ANIM_STATE_GRENADE_RECOVER;
                    handptr->field_87E = 0;
                    handptr->field_890 = 0.0f;
                    handptr->field_88C = 0;
                }
                else if (item == ITEM_THROWKNIFE)
                {
                    g_CurrentPlayer->last_z_trigger_timer = 0;
                    generate_player_thrown_knife(hand);
                    handptr->weapon_ammo_in_magazine -= 1;
                    handptr->weapon_action_state = GUN_ANIM_STATE_THROWKNIFE_RECOVER;
                    handptr->field_87E = 0;
                    handptr->field_890 = 0.0f;
                    handptr->field_88C = 0;
                }
                else
                {
                    g_CurrentPlayer->last_z_trigger_timer = 0;
                    generate_player_thrown_object(hand);
                    handptr->weapon_ammo_in_magazine -= 1;
                    handptr->weapon_action_state = GUN_ANIM_STATE_MINE_RECOVER;
                    handptr->field_87E = 0;
                    handptr->field_890 = 0.0f;
                    handptr->field_88C = 0;
                }

                extern void gevrRumbleGunfire(s32 hand, s32 item_id);
                gevrRumbleGunfire(hand, item);

                sysLogPrintf(LOG_NOTE, "stereo: motion throw hand %d item %d speed %.2f m/s (mag %.1f)",
                             hand, item, peak_speed, throw_mag);
            }
        }
        else
        {
            if (item == ITEM_GRENADE && handptr->weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)
            {
                /* The grenade was cooked and gently dropped at player's feet */
                struct coord3d drop_vel;
                drop_vel.x = 0.0f;
                drop_vel.y = -1.0f;
                drop_vel.z = 0.0f;
                g_gevrMotionThrowActive[hand] = 1;
                s_gevrMotionRecover[hand] = TRUE;
                g_gevrMotionThrowVel[hand] = drop_vel;
                g_CurrentPlayer->last_z_trigger_timer = (s32)handptr->field_890;

                generate_player_thrown_grenade(hand);
                handptr->weapon_ammo_in_magazine -= 1;
                handptr->weapon_action_state = GUN_ANIM_STATE_GRENADE_RECOVER;
                handptr->field_87E = 0;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;

                extern void gevrRumbleGunfire(s32 hand, s32 item_id);
                gevrRumbleGunfire(hand, item);
                sysLogPrintf(LOG_NOTE, "stereo: dropped cooked grenade at feet (timer %d)",
                             g_CurrentPlayer->last_z_trigger_timer);
            }
            else
            {
                if (vr_haptics_ready())
                {
                    trigger_haptic_vibration_c(ctrl, 0.15f, 0.03f);
                }
                sysLogPrintf(LOG_NOTE, "stereo: motion throw hand %d cancelled (speed %.2f < %.2f)",
                             hand, peak_speed, GEVR_MOTION_THROW_MIN_SPEED);
            }
        }
    }
}

void gevrMotionThrowUpdate(void)
{
    gevrMotionThrowTick(GUNRIGHT);
    gevrMotionThrowTick(GUNLEFT);
}

s32 gevrIsMotionThrowGripping(s32 hand)
{
    if (hand < 0 || hand > 1) return 0;
    /* the local player's grip; another player's copy is never winding up here */
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot()) return 0;
    return s_gevrThrowWindup[hand];
}

/*
 * gunfire.c gunDrawSight (#384): a hand holding something the trigger throws
 * shows the sight where that throw lands (chrprop.c gevrStereoAimPoint), with
 * no grip held to aim, as the original showed it for an aimed throw. Not while
 * the grip winds up a motion throw: that throw goes with the arm, and a sight
 * on the swinging hand would only wander (owner: no crosshair for gestures).
 */
s32 gevrThrowSightWanted(s32 hand)
{
    extern f32 gevrTriggerThrowSpeed(s32 item);   /* chrprop.c */

    if (!g_gevrStereo || hand < 0 || hand > 1 || g_CurrentPlayer == NULL)
    {
        return FALSE;
    }
    return gevrTriggerThrowSpeed(getCurrentPlayerWeaponId(hand)) > 0.0f && !gevrIsMotionThrowGripping(hand);
}

/*
 * gun.c generate_player_thrown_*: the throw aim help (#384) on a motion
 * throw's velocity vel (units a tick), leaving from src (world), with Bond's
 * own movement carry (units a tick) that gun.c adds after: the Unity XR
 * Interaction Toolkit's gaze assistance (port/src/gevr_throw.c
 * gevrThrowAssist) toward the point the head looks at, traced while the throw
 * wound up (chrprop.c gevrStereoGazeCached). Solo and co-op only: a versus
 * match is a contest of throws ("Throw aim help" is each player's own).
 */
void gevrMotionThrowAssist(s32 hand, struct coord3d *vel, const struct coord3d *src, const struct coord3d *carry)
{
    extern float VrMotionThrowGazeAssist;
    extern s32 gevrStereoGazeCached(struct coord3d *out);   /* chrprop.c */
    extern s32 gevrSoloRules(void);                         /* player.c */
    struct coord3d target;
    f32 v[3], before[3];
    s32 i;

    /* not a cooked grenade let go at the feet (0, -1, 0): a drop, not a throw */
    if (!g_gevrStereo || !(VrMotionThrowGazeAssist > 0.0f) || !gevrSoloRules()
        || vel->x * vel->x + vel->y * vel->y + vel->z * vel->z < 2.0f * 2.0f || !gevrStereoGazeCached(&target))
    {
        return;
    }
    v[0] = vel->x + carry->x;
    v[1] = vel->y + carry->y;
    v[2] = vel->z + carry->z;
    for (i = 0; i < 3; i++)
    {
        before[i] = v[i];
    }
    if (gevrThrowAssist(v, src->f, target.f, 0.27777779f /* propobj.c PROP_PROJECTILE_GRAVITY_MODIFIER */,
                        VrMotionThrowGazeAssist))
    {
        f32 c = (before[0] * v[0] + before[1] * v[1] + before[2] * v[2])
              / (sqrtf(before[0] * before[0] + before[1] * before[1] + before[2] * before[2])
                 * sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
        if (c > 1.0f) c = 1.0f;
        vel->x = v[0] - carry->x;
        vel->y = v[1] - carry->y;
        vel->z = v[2] - carry->z;
        sysLogPrintf(LOG_NOTE, "stereo: throw aim help %.0f%%: turned %.1f deg toward the point looked at",
                     VrMotionThrowGazeAssist * 100.0f, acos((double)c) * 57.2957795);
    }
    (void)hand;
}

void gevrGrenadeCookHapticTick(s32 hand, s32 cook_tick)
{
    if (!g_gevrStereo || !vr_haptics_ready()
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        return;
    }
    s32 ctrl = gevrShotCtrl(hand);
    s32 pulse = 0;
    if (cook_tick < 120)
    {
        pulse = (cook_tick % 30 == 0);
    }
    else if (cook_tick < 180)
    {
        pulse = (cook_tick % 20 == 0);
    }
    else
    {
        pulse = (cook_tick % 10 == 0);
    }
    if (pulse)
    {
        /* the launcher's Haptics page sets the first pulse (#64); each one
         * after it is a little harder as the fuse runs down, as before */
        extern void vrHapticsGetRumble(int id, float *out_amplitude, float *out_duration, float *out_frequency);
        extern s32 trigger_haptic_vibration_freq_c(int hand_index, float amplitude, float duration, float frequency);
        f32 amp = 0.0f, dur = 0.0f, freq = 0.0f;

        vrHapticsGetRumble(1003 /* GEVR_ACTION_GRENADE_COOK, vr_haptics.h */, &amp, &dur, &freq);
        if (amp <= 0.001f || dur <= 0.001f)
        {
            return;
        }
        amp += cook_tick / 500.0f;
        if (amp > 1.0f)
        {
            amp = 1.0f;
        }
        trigger_haptic_vibration_freq_c(ctrl, amp, dur, freq);
    }
}

/*
 * The holding hand's model matrix. gunfire.c gevrRenderLeftArm hands over the
 * off hand's (gevrStereoGunMatrix(GUNLEFT), mirrored into a left hand and at
 * the model's scale), so the hand turns as the player's does. (Taken from the
 * gun's frame instead, the hand held its fingers up beside the gun: worse,
 * user.) This turns it by the trim, then moves it so its palm - the taser's centre in
 * GtaserZ, GEVR_TWOHAND_PALM, where #41 holds the grenade - lies on the hold
 * point, plus the trim's offset.
 *
 * The trim, per class (0 handguns, 1 long guns): cm along the off hand's
 * side, up and forward; degrees about the model's X, Y and Z (Z is along the
 * barrel). It is a setting (VrGripTrim, goldeneye-vr.ini GripPistol and
 * GripRifle), set in game with the launcher's Gun fit while holding with both
 * hands (port/src/input.c; user); GoldenEye X's and Bean's models keep their
 * own (GexGrip*, BeanGrip*). files/gevr_twohand.txt "class dx dy dz rx
 * ry rz" (a line each) overrides it too, re-read every couple of seconds.
 */
extern float VrGripTrim[2][6];      /* vr_settings_defaults.c */
extern float VrGexGripTrim[2][6];
extern float VrBeanGripTrim[2][6];
#define s_gevrTwoHandTrim (gevrFitLook(s_gevrTwoHandGun) == 1   ? VrGexGripTrim  \
                           : gevrFitLook(s_gevrTwoHandGun) == 2 ? VrBeanGripTrim \
                                                                : VrGripTrim)

/* the trim's class for the gun in hand: 0 handgun, 1 long gun */
s32 gevrStereoTwoHandClass(void)
{
    return gevrTwoHandIsHandgun(getCurrentPlayerWeaponId(s_gevrTwoHandGun)) ? 0 : 1;
}

/* the hold's trim for the gun in hand: its own once Gun fit has moved it
 * (gevr_scope.h; user: the guns' models hold the hand differently), else its
 * class's */
static f32 *gevrTwoHandTrimNow(void)
{
    const s32 item = getCurrentPlayerWeaponId(s_gevrTwoHandGun);
    const f32 *own = gevrGripTrimOwnOf(gevrFitLook(s_gevrTwoHandGun), item);

    return own != NULL ? (f32 *)own : s_gevrTwoHandTrim[gevrTwoHandIsHandgun(item) ? 0 : 1];
}

/* the hold point plus the grip fit's offset along the off hand's side, up and forward */
static s32 gevrStereoTwoHandTarget(f32 target[3])
{
    f32 opos[3], snap[3], dist, gpos[3], right[3], up[3], back[3], side;
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    f32 *tr;
    s32 i;
    static u32 tick;

    if ((tick++ % 120) == 0)
    {
        FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_twohand.txt", "r");

        if (f != NULL)
        {
            s32 cls;
            f32 t[6];

            while (fscanf(f, "%d %f %f %f %f %f %f", &cls, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5]) == 7)
            {
                if (cls == 0 || cls == 1)
                {
                    for (i = 0; i < 6; i++)
                    {
                        s_gevrTwoHandTrim[cls][i] = t[i];
                    }
                    sysLogPrintf(LOG_NOTE, "stereo: two-handed trim %s %.1f %.1f %.1f cm, %.0f %.0f %.0f deg",
                                 cls ? "long" : "handgun", t[0], t[1], t[2], t[3], t[4], t[5]);
                }
            }
            fclose(f);
        }
    }

    if (!gevrStereoTwoHandGrip() || !gevrTwoHandBarrel(opos, snap, &dist, TRUE) || !gevrGripAxes(1 - s_gevrTwoHandGun, gpos, right, up, back))
    {
        return FALSE;
    }
    tr = gevrTwoHandTrimNow();
    for (i = 0; i < 3; i++)
    {
        side = (VrLeftHandedMode != (s_gevrTwoHandGun == GUNLEFT)) ? right[i] : -right[i];
        target[i] = snap[i] + (tr[0] * side + tr[1] * up[i] - tr[2] * back[i]) * cm;
    }
    return TRUE;
}

/*
 * The grip fit's turn as the taser hand takes it - about its model's X, Y
 * and Z, its model being the gun hand's frame mirrored into the other hand
 * (gunfire.c gevrRenderLeftArm) - as a turn of view
 * space, w: a point p turns to p * w. gevrRenderBeanGripArm turns Bean's arm
 * by it, so the fit means the same for both hands.
 */
static s32 gevrStereoTwoHandTurn(f32 w[3][3])
{
    f32 pos[3], right[3], up[3], back[3], e[3][3];
    f32 *tr;
    Mtxf rot;
    coord3d r;
    s32 i, j, a, b;

    if (!gevrGripAxes(1 - s_gevrTwoHandGun, pos, right, up, back))
    {
        return FALSE;
    }
    tr = gevrTwoHandTrimNow();
    for (i = 0; i < 3; i++)
    {
        /* gevrStereoGunMatrix's row 0, negated for a left-hand support (gevrRenderLeftArm) */
        e[0][i] = (s_gevrTwoHandGun == GUNRIGHT) != (VrLeftHandedMode != 0) ? right[i] : -right[i];
        e[1][i] = up[i];
        e[2][i] = -back[i];
    }
    r.x = tr[3] * (M_PI_F / 180.0f);
    r.y = tr[4] * (M_PI_F / 180.0f);
    r.z = tr[5] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&r, &rot);
    /* gevrStereoTwoHandMatrix turns the model's rows by rot: in view space, e^T rot e */
    for (a = 0; a < 3; a++)
    {
        for (b = 0; b < 3; b++)
        {
            w[a][b] = 0.0f;
            for (i = 0; i < 3; i++)
            {
                for (j = 0; j < 3; j++)
                {
                    w[a][b] += e[i][a] * rot.m[i][j] * e[j][b];
                }
            }
        }
    }
    return TRUE;
}

s32 gevrStereoTwoHandMatrix(Mtxf *m)
{
    f32 bx[3], by[3], bz[3], palm[3], target[3];
    f32 *tr;
    Mtxf rot;
    coord3d r;
    s32 i, j;

    if (!gevrStereoTwoHandTarget(target))
    {
        return FALSE;
    }
    tr = gevrTwoHandTrimNow();

    /* the trim's turn, in the model's own frame */
    r.x = tr[3] * (M_PI_F / 180.0f);
    r.y = tr[4] * (M_PI_F / 180.0f);
    r.z = tr[5] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&r, &rot);
    for (j = 0; j < 3; j++)
    {
        bx[j] = rot.m[0][0] * m->m[0][j] + rot.m[0][1] * m->m[1][j] + rot.m[0][2] * m->m[2][j];
        by[j] = rot.m[1][0] * m->m[0][j] + rot.m[1][1] * m->m[1][j] + rot.m[1][2] * m->m[2][j];
        bz[j] = rot.m[2][0] * m->m[0][j] + rot.m[2][1] * m->m[1][j] + rot.m[2][2] * m->m[2][j];
    }
    for (j = 0; j < 3; j++)
    {
        m->m[0][j] = bx[j];
        m->m[1][j] = by[j];
        m->m[2][j] = bz[j];
    }

    /* the palm onto the hold point */
    for (i = 0; i < 3; i++)
    {
        palm[i] = s_gevrTwoHandPalm[0] * m->m[0][i] + s_gevrTwoHandPalm[1] * m->m[1][i]
                + s_gevrTwoHandPalm[2] * m->m[2][i] + m->m[3][i];
        m->m[3][i] += target[i] - palm[i];
    }
    {
        Mtxf move;

        if (gevrStereoTwoHandGunMove(&move))
        {
            gevrMtxMul(m, &move, m);
        }
    }
    return TRUE;
}

/*
 * The hand that holds the gun goes with it through its recoil (user,
 * 2026-11-18: "when you two hand grab a gun and shoot the recoil doesn't
 * transfer to off-hand that is gripping so it stays still while gun moves").
 * The hand is put on the gun as the controller has it (gevrStereoGunMatrix),
 * but the gun is drawn with GoldenEye's keyframe - its recoil, its reload's
 * dip - laid over that in its own frame (gunfire.c, the same conditions
 * here; gevrScopeGunFollow takes the lens through it the same way). move is
 * that keyframe as a move of view space: out of the gun's frame, through the
 * keyframe, and back. A point p of the hand goes to p * move.
 */
static s32 gevrStereoTwoHandGunMove(Mtxf *move)
{
    const s32 hand = s_gevrTwoHandGun;
    struct hand *h;
    Mtxf gun, inv, anim;
    s32 item;

    if (g_CurrentPlayer == NULL)
    {
        return FALSE;
    }
    h = &g_CurrentPlayer->hands[hand];
    item = getCurrentPlayerWeaponId(hand);
    if (h->field_92C == 0 || gevrStereoItemShown(item) || gevrMotionThrowOwnsHand(hand)
        || GEVR_ITEM_AS(item) == ITEM_TASER || gevrStereoClubBat(hand) || !gevrStereoGunMatrix(hand, &gun))
    {
        return FALSE;
    }
    gun.m[0][3] = gun.m[1][3] = gun.m[2][3] = 0.0f;
    gun.m[3][3] = 1.0f;
    if (!gevrMtxInvAffine(&gun, &inv))
    {
        return FALSE;
    }
    anim = h->field_8EC;
    anim.m[3][0] = -anim.m[3][0];
    anim.m[3][2] = -anim.m[3][2];
    anim.m[0][3] = anim.m[1][3] = anim.m[2][3] = 0.0f;
    anim.m[3][3] = 1.0f;
    gevrMtxMul(&inv, &anim, move);
    gevrMtxMul(move, &gun, move);
    return TRUE;
}

/* whether Bean's arm holds the gun (gevrRenderBeanGripArm), not the taser hand */
static s32 gevrBeanGripArmUsed(void)
{
    extern int gevrBeanDrawsModel(const void *header);   /* port/src/gevr_bean.c */

    return g_gevrStereo && gevrStereoTwoHandGrip() && gevrFitLook(s_gevrTwoHandGun) == 2 && gevrLeftWatchLoad()
        && gevrBeanDrawsModel(&s_gevrWatchHeader);
}

/* degrees in (-180, 180]: the game's atan2f answers 0..2 pi (gevr-game-math) */
static f32 gevrFitTurnDegrees(f32 radians)
{
    f32 d = radians * (180.0f / M_PI_F);

    while (d > 180.0f)
    {
        d -= 360.0f;
    }
    while (d <= -180.0f)
    {
        d += 360.0f;
    }
    return d;
}

/*
 * Gun fit's grab (user: turning the holding hand with the sticks was
 * awkward): the hold's trims that put the holding hand where, and turned
 * as, the off hand itself is - the hand the off controller shows holding
 * nothing (the taser hand on the fist's frame, gevrStereoGunMatrix and
 * gunfire.c gevrRenderLeftArm; Bean's arm as gevrRenderLeftWatchArm draws
 * it). Gun fit sets them every frame while the off hand's trigger is held,
 * so the hand follows the off hand and, let go, keeps that place on the gun.
 * The turn is the one that takes the gun hand's frame to the off hand's
 * (both mirrored the same way), as gevrStereoTwoHandMatrix and
 * gevrStereoTwoHandTurn apply it.
 */
s32 gevrStereoTwoHandFollow(f32 out[6])
{
    f32 snap[3], ignore[3], dist, gpos[3], gr[3], gu[3], gb[3], spos[3], sr[3], su[3], sb[3];
    f32 eg[3][3], es[3][3], palm[3], d[3], side[3];
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    const f32 sign = (s_gevrTwoHandGun == GUNRIGHT) != (VrLeftHandedMode != 0) ? 1.0f : -1.0f;
    const s32 support = 1 - s_gevrTwoHandGun;
    Mtxf rot;
    coord3d angles;
    s32 i, j;

    if (!gevrStereoTwoHandGrip() || cm <= 1e-6f || !gevrTwoHandBarrel(ignore, snap, &dist, TRUE)
        || !gevrGripAxes(1 - s_gevrTwoHandGun, gpos, gr, gu, gb) || !gevrGripAxes(s_gevrTwoHandGun, spos, sr, su, sb))
    {
        return FALSE;
    }

    /* the turn: the taser hand's frame on the gun hand to the same on the off hand */
    for (i = 0; i < 3; i++)
    {
        eg[0][i] = sign * gr[i];
        eg[1][i] = gu[i];
        eg[2][i] = -gb[i];
        es[0][i] = sign * sr[i];
        es[1][i] = su[i];
        es[2][i] = -sb[i];
    }
    matrix_4x4_set_identity(&rot);
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            rot.m[i][j] = es[i][0] * eg[j][0] + es[i][1] * eg[j][1] + es[i][2] * eg[j][2];
        }
    }
    matrix_4x4_get_rotation_around_xyz(&rot, &angles);
    out[3] = gevrFitTurnDegrees(angles.f[0]);
    out[4] = gevrFitTurnDegrees(angles.f[1]);
    out[5] = gevrFitTurnDegrees(angles.f[2]);

    /* the place: the free hand's centre */
    if (gevrBeanGripArmUsed())
    {
        const s32 mirror = (s_gevrTwoHandGun == GUNLEFT) != (VrLeftHandedMode != 0);
        f32 x[3], y[3], z[3];

        if (!s_gevrWatchPalmKnown)
        {
            return FALSE;
        }
        for (i = 0; i < 3; i++)
        {
            x[i] = -sb[i];
            y[i] = -sr[i];
        }
        z[0] = x[1] * y[2] - x[2] * y[1];
        z[1] = x[2] * y[0] - x[0] * y[2];
        z[2] = x[0] * y[1] - x[1] * y[0];
        for (i = 0; i < 3; i++)
        {
            if (mirror)
            {
                y[i] = sr[i];
            }
        }
        for (i = 0; i < 3; i++)
        {
            palm[i] = spos[i] + (GEVR_WRIST_BEHIND_CM + VrGunOffZ) * sb[i] * cm
                    + (s_gevrWatchPalmCm[0] * x[i] + s_gevrWatchPalmCm[1] * y[i] + s_gevrWatchPalmCm[2] * z[i]) * cm;
        }
    }
    else
    {
        Mtxf m;

        if (!gevrStereoGunMatrix(support, &m))
        {
            return FALSE;
        }
        if (support == GUNLEFT)
        {
            matrix_column_1_scalar_multiply(-1.0f, m.m[0]);
        }
        matrix_scalar_multiply(IDO_POINT_ONE, m.m[0]);
        for (i = 0; i < 3; i++)
        {
            palm[i] = s_gevrTwoHandPalm[0] * m.m[0][i] + s_gevrTwoHandPalm[1] * m.m[1][i]
                    + s_gevrTwoHandPalm[2] * m.m[2][i] + m.m[3][i];
        }
    }

    /* as gevrStereoTwoHandTarget takes them: cm along the off hand's side, up and forward */
    for (i = 0; i < 3; i++)
    {
        d[i] = palm[i] - snap[i];
        side[i] = (VrLeftHandedMode != (s_gevrTwoHandGun == GUNLEFT)) ? gr[i] : -gr[i];
    }
    out[0] = (d[0] * side[0] + d[1] * side[1] + d[2] * side[2]) / cm;
    out[1] = (d[0] * gu[0] + d[1] * gu[1] + d[2] * gu[2]) / cm;
    out[2] = -(d[0] * gb[0] + d[1] * gb[1] + d[2] * gb[2]) / cm;
    return TRUE;
}

/*
 * Gun fit's grab without a hold: the off hand from the gun hand, in GunOff's
 * axes and units (gevrStereoGunMatrix: cm right, mirrored when left-handed,
 * up and back), so moving the off hand moves the gun along with it.
 */
s32 gevrGunFitOffHand(f32 out[3])
{
    f32 gpos[3], gr[3], gu[3], gb[3], opos[3], orr[3], ou[3], ob[3], d[3];
    const f32 unit = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f * gevrGunSizeFactor();
    s32 i;

    if (!g_gevrStereo || unit <= 1e-6f || !gevrGripAxes(1, gpos, gr, gu, gb) || !gevrGripAxes(0, opos, orr, ou, ob))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = opos[i] - gpos[i];
    }
    out[0] = (d[0] * gr[0] + d[1] * gr[1] + d[2] * gr[2]) / unit * (VrLeftHandedMode ? -1.0f : 1.0f);
    out[1] = (d[0] * gu[0] + d[1] * gu[1] + d[2] * gu[2]) / unit;
    out[2] = (d[0] * gb[0] + d[1] * gb[1] + d[2] * gb[2]) / unit;
    return TRUE;
}

/*
 * #35 with Bean on: the hand holding the gun with the gun hand is the
 * release's own, the arm the off hand shows the rest of the time (user: not
 * GoldenEye's taser hand, gunfire.c gevrRenderLeftArm, which looked wrong
 * beside it and was what Bean's grip fit had been set against). It is
 * pinned to the gun as the taser hand is (user: on the off controller's turn
 * it pivoted, as the taser hand once did): posed as the off controller
 * poses it but on the gun hand's frame, mirrored, turned by Bean's grip fit
 * as the taser hand is (gevrStereoTwoHandTurn), and its hand moved onto the
 * hold point plus the fit's offset (gevrStereoTwoHandTarget). Holding a gun
 * in the other hand, it is mirrored into that hand, as left-handed mode
 * mirrors the off hand. DAB has no hold of this kind. Sets *drawn when drawn;
 * the taser hand is the fallback. (The grenade stays in the taser hand: the
 * release has no hand holding one, user.)
 */
Gfx *gevrRenderBeanGripArm(Gfx *gdl, ModelRenderData *templ, s32 *drawn)
{
    *drawn = FALSE;
    if (!gevrBeanGripArmUsed())
    {
        return gdl;
    }
    return gevrWatchArmDraw(gdl, templ, drawn, TRUE);
}

/*
 * The bat with both hands (gevrStereoClubBat): it runs through both fists.
 * Spread for the sledgehammer, its line is the one from this fist to the
 * other, the right way up (the butt above the thumbs). Fists together, as on
 * a baseball bat, it is locked in the grip and the wrists swing it (user,
 * test.31: "There should be wrist movement, but the grip should still be
 * pinned"): the line kept in the gun wrist's own axes where the hands came
 * together, turning with the wrist. Between, the line draws it each tick, so
 * the lock takes the bat where the line left it, and spread again the line
 * takes it from there - no jump either way. Eased in with the hold, as the
 * rifles' aim is.
 */
#define GEVR_TWOHAND_BAT_LINE_MIN_CM 14.0f   /* fists stacked on a bat: the controllers ~10-13 cm apart */
#define GEVR_TWOHAND_BAT_LINE_FULL_CM 20.0f
static void gevrTwoHandBatAim(const f32 pos[3], f32 right[3], f32 up[3], f32 back[3], s32 fresh)
{
    static f32 s_gevrBatWrist[3];          /* the bat's line in the gun wrist's right, up and back */
    static f32 s_gevrBatWristBase[3];      /* the same as the snapshot began: every reader this tick agrees */
    static unsigned s_gevrBatWristSnap;
    static s32 s_gevrBatWristOn;
    f32 opos[3], oright[3], oup[3], oback[3], d[3], v[3], t[3], k[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 sep, w, tl, s, c;
    f32 *axes[3];
    s32 i, a;

    if (s_gevrTwoHandAmt <= 0.001f || cm < 1e-6f || !gevrGripAxesRaw(s_gevrTwoHandGun, opos, oright, oup, oback))
    {
        return;
    }
    if (!s_gevrBatWristOn || fresh)   /* a new hold starts on the wrist's own line */
    {
        s_gevrBatWrist[0] = s_gevrBatWrist[2] = 0.0f;
        s_gevrBatWrist[1] = 1.0f;
        s_gevrBatWristOn = TRUE;
        s_gevrBatWristSnap = gevrVrGripSnapshotId() - 1u;
    }
    if (s_gevrBatWristSnap != gevrVrGripSnapshotId())
    {
        s_gevrBatWristSnap = gevrVrGripSnapshotId();
        for (i = 0; i < 3; i++) s_gevrBatWristBase[i] = s_gevrBatWrist[i];
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = opos[i] - pos[i];
        /* the locked line, out of the wrist's axes */
        t[i] = right[i] * s_gevrBatWristBase[0] + up[i] * s_gevrBatWristBase[1] + back[i] * s_gevrBatWristBase[2];
    }
    sep = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    w = (sep / cm - GEVR_TWOHAND_BAT_LINE_MIN_CM) / (GEVR_TWOHAND_BAT_LINE_FULL_CM - GEVR_TWOHAND_BAT_LINE_MIN_CM);
    if (w < 0.0f) w = 0.0f;
    if (w > 1.0f) w = 1.0f;
    if (sep > 1e-6f && w > 0.0f)
    {
        const f32 sign = d[0] * up[0] + d[1] * up[1] + d[2] * up[2] < 0.0f ? -1.0f : 1.0f;

        for (i = 0; i < 3; i++)
        {
            t[i] = t[i] * (1.0f - w) + sign * d[i] / sep * w;
        }
    }
    tl = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (tl < 1e-4f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        t[i] /= tl;
    }
    /* kept for the next tick, in the wrist's axes */
    s_gevrBatWrist[0] = t[0] * right[0] + t[1] * right[1] + t[2] * right[2];
    s_gevrBatWrist[1] = t[0] * up[0] + t[1] * up[1] + t[2] * up[2];
    s_gevrBatWrist[2] = t[0] * back[0] + t[1] * back[1] + t[2] * back[2];
    if (gevrAimLogEnabled() && (gevrVrGripSnapshotId() % 30) == 0)
    {
        sysLogPrintf(LOG_NOTE, "bat: hands %.1f cm apart, line %.2f, held %.2f, wrist %.2f %.2f %.2f",
                     sep / cm, w, s_gevrTwoHandAmt, s_gevrBatWrist[0], s_gevrBatWrist[1], s_gevrBatWrist[2]);
    }
    for (i = 0; i < 3; i++)
    {
        v[i] = up[i];
        t[i] = v[i] + (t[i] - v[i]) * s_gevrTwoHandAmt;
    }
    tl = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (tl < 1e-4f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        t[i] /= tl;
    }
    /* the shortest arc from the fist's up to that line, for all three axes (Rodrigues), as below */
    k[0] = v[1] * t[2] - v[2] * t[1];
    k[1] = v[2] * t[0] - v[0] * t[2];
    k[2] = v[0] * t[1] - v[1] * t[0];
    s = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]);
    c = v[0] * t[0] + v[1] * t[1] + v[2] * t[2];
    if (s < 1e-6f || c < 0.25f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        k[i] /= s;
    }
    axes[0] = right;
    axes[1] = up;
    axes[2] = back;
    for (a = 0; a < 3; a++)
    {
        f32 *x = axes[a];
        f32 kd = k[0] * x[0] + k[1] * x[1] + k[2] * x[2];
        f32 kx[3];

        kx[0] = k[1] * x[2] - k[2] * x[1];
        kx[1] = k[2] * x[0] - k[0] * x[2];
        kx[2] = k[0] * x[1] - k[1] * x[0];
        for (i = 0; i < 3; i++)
        {
            x[i] = x[i] * c + kx[i] * s + k[i] * kd * (1.0f - c);
        }
    }
}

static void gevrTwoHandAim(const f32 pos[3], f32 right[3], f32 up[3], f32 back[3])
{
    f32 opos[3], ignore[3], d[3], v[3], t[3], k[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 sep, sepw, blend, tl, s, c, alpha = 0.0f, deg = 0.0f;
    f32 *axes[3];
    s32 i, a;

    /* a handgun keeps the wrist's aim, as PD VR's Slayer: the hands are 8-12 cm
     * apart, in the fade band, and the gun jittered (user) */
    static f32 s_twoHandDir[3];
    static f32 s_twoHandSepCm;
    static s32 s_twoHandDirValid = 0;
    static s32 s_twoHandBatFresh = TRUE;
    static unsigned s_twoHandSnapshotId;
    static unsigned s_twoHandLoggedId;

    if (s_gevrTwoHandResetDir)
    {
        s_twoHandDirValid = 0;
        s_twoHandBatFresh = TRUE;
        s_gevrTwoHandResetDir = FALSE;
    }
    if (gevrStereoClubBat(s_gevrTwoHandGun))
    {
        /* Bean's or GoldenEye's own rifle in a PP7's hand turns through both grip
         * points itself, about the fist (gun.c gevrBeanBatPose): the hand stays
         * where the controller has it */
        if (!gevrStereoClubBatGlove(s_gevrTwoHandGun))
        {
            gevrTwoHandBatAim(pos, right, up, back, s_twoHandBatFresh);
        }
        s_twoHandBatFresh = FALSE;
        return;
    }
    if (!s_gevrTwoHand && !s_twoHandDirValid)
    {
        return;
    }

    if (cm < 1e-6f || gevrTwoHandIsHandgun(getCurrentPlayerWeaponId(s_gevrTwoHandGun))
        || !gevrGripAxesRaw(s_gevrTwoHandGun, opos, ignore, ignore, ignore))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = opos[i] - pos[i];
    }
    sep = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (sep < 1e-6f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        d[i] /= sep;
    }

    /* Advance once per controller snapshot. Gun, shots and scope all ask for
     * these axes, so advancing here on every call made the filter frame-rate
     * dependent and gave them different aim directions within one frame. */
    if (!s_twoHandDirValid)
    {
        s_twoHandDir[0] = d[0];
        s_twoHandDir[1] = d[1];
        s_twoHandDir[2] = d[2];
        s_twoHandSepCm = sep / cm;
        s_twoHandSnapshotId = gevrVrGripSnapshotId();
        s_twoHandDirValid = 1;
    }
    else if (s_gevrTwoHand && s_twoHandSnapshotId != gevrVrGripSnapshotId()
             && gevrVrGripUsable(0) && gevrVrGripUsable(1))
    {
        f32 dot = s_twoHandDir[0] * d[0] + s_twoHandDir[1] * d[1] + s_twoHandDir[2] * d[2];
        f32 tdeg, mag, maxAlpha;
        s_twoHandSnapshotId = gevrVrGripSnapshotId();
        if (dot > 1.0f) dot = 1.0f;
        if (dot < -1.0f) dot = -1.0f;
        deg = acosf(dot) * (180.0f / M_PI_F);
        mag = gevrScopeMagnification();

        if (mag > 1.05f)
        {
            alpha = 0.12f / (1.0f + 0.08f * (mag - 1.0f));
            maxAlpha = 0.08f + 0.50f / mag;
            tdeg = (deg - 0.2f) / (3.0f - 0.2f);
            if (tdeg < 0.0f) tdeg = 0.0f;
            if (tdeg > 1.0f) tdeg = 1.0f;
            alpha = alpha + (maxAlpha - alpha) * tdeg;
        }
        else
        {
            tdeg = deg / 3.0f;
            if (tdeg > 1.0f) tdeg = 1.0f;
            alpha = 0.15f + (1.0f - 0.15f) * tdeg;
        }

        for (i = 0; i < 3; i++)
        {
            s_twoHandDir[i] += (d[i] - s_twoHandDir[i]) * alpha;
        }
        s_twoHandSepCm += (sep / cm - s_twoHandSepCm) * alpha;
        tl = sqrtf(s_twoHandDir[0] * s_twoHandDir[0] + s_twoHandDir[1] * s_twoHandDir[1] + s_twoHandDir[2] * s_twoHandDir[2]);
        if (tl > 1e-6f)
        {
            s_twoHandDir[0] /= tl;
            s_twoHandDir[1] /= tl;
            s_twoHandDir[2] /= tl;
        }
    }

    sepw = (s_twoHandSepCm - GEVR_TWOHAND_SEP_MIN) / (GEVR_TWOHAND_SEP_MAX - GEVR_TWOHAND_SEP_MIN);
    if (sepw < 0.0f) sepw = 0.0f;
    if (sepw > 1.0f) sepw = 1.0f;
    /* A hand line only 12-20 cm long amplifies centimetre-scale motion by
     * several times. Give it the leverage of a 40 cm rifle barrel. */
    blend = s_gevrTwoHandAmt * sepw * fminf(s_twoHandSepCm / GEVR_TWOHAND_BARREL_CM, 1.0f);
    if (blend <= 0.001f)
    {
        return;
    }
    if (gevrAimLogEnabled() && (gevrVrGripSnapshotId() % 6) == 0
        && s_twoHandLoggedId != gevrVrGripSnapshotId())
    {
        s_twoHandLoggedId = gevrVrGripSnapshotId();
        f32 rawDot = d[0] * -back[0] + d[1] * -back[1] + d[2] * -back[2];
        f32 smoothDot = s_twoHandDir[0] * -back[0] + s_twoHandDir[1] * -back[1] + s_twoHandDir[2] * -back[2];
        if (rawDot > 1.0f) rawDot = 1.0f;
        if (rawDot < -1.0f) rawDot = -1.0f;
        if (smoothDot > 1.0f) smoothDot = 1.0f;
        if (smoothDot < -1.0f) smoothDot = -1.0f;
        sysLogPrintf(LOG_NOTE, "aim79 axis frame %u sep %.1f/%.1f cm rawerr %.1f filtErr %.1f blend %.3f step %.2f alpha %.3f mag %.1f gun %.3f,%.3f,%.3f off %.3f,%.3f,%.3f wrist %.3f,%.3f,%.3f",
                     gevrVrGripSnapshotId(), sep / cm, s_twoHandSepCm,
                     acosf(rawDot) * (180.0f / M_PI_F), acosf(smoothDot) * (180.0f / M_PI_F),
                     blend, deg, alpha, gevrScopeMagnification(),
                     pos[0] / cm, pos[1] / cm, pos[2] / cm,
                     opos[0] / cm, opos[1] / cm, opos[2] / cm,
                     -back[0], -back[1], -back[2]);
    }

    /* the barrel toward the hand line, by blend */
    for (i = 0; i < 3; i++)
    {
        v[i] = -back[i];
        t[i] = v[i] + (s_twoHandDir[i] - v[i]) * blend;
    }
    tl = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    if (tl < 1e-4f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        t[i] /= tl;
    }

    /* the shortest arc from v to t (no twist about itself), applied to all three axes (Rodrigues) */
    k[0] = v[1] * t[2] - v[2] * t[1];
    k[1] = v[2] * t[0] - v[0] * t[2];
    k[2] = v[0] * t[1] - v[1] * t[0];
    s = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]);
    if (s < 1e-6f)
    {
        return;
    }
    c = v[0] * t[0] + v[1] * t[1] + v[2] * t[2];
    if (c < 0.25f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        k[i] /= s;
    }
    axes[0] = right;
    axes[1] = up;
    axes[2] = back;
    for (a = 0; a < 3; a++)
    {
        f32 *x = axes[a];
        f32 kd = k[0] * x[0] + k[1] * x[1] + k[2] * x[2];
        f32 kx[3];

        kx[0] = k[1] * x[2] - k[2] * x[1];
        kx[1] = k[2] * x[0] - k[0] * x[2];
        kx[2] = k[0] * x[1] - k[1] * x[0];
        for (i = 0; i < 3; i++)
        {
            x[i] = x[i] * c + kx[i] * s + k[i] * kd * (1.0f - c);
        }
    }
}

/* #60: preserve the original primary watch hand's placement and legacy trim.
 * Its left-hand geometry is hidden; the regular watch arm remains visible. */
static const f32 s_gevrLaserFace[3] = { -2.89f, 80.96f, 81.51f };
static const f32 s_gevrLaserNormal[3] = { 0.0062f, 0.8650f, -0.5017f };
static const f32 s_gevrLaserForearm[3] = { -0.4488f, 0.4508f, 0.7716f };
static f32 s_gevrWatchHandTrim[7] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };

s32 gevrStereoWatchHandMatrix(Mtxf *out)
{
    f32 o[3], x[3], y[3], z[3], lz[3], bx[3], by[3], bz[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 s;
    const f32 *lx = s_gevrLaserForearm, *ly = s_gevrLaserNormal;
    Mtxf rot;
    coord3d r;
    s32 i, j;
    static u32 tick;

    if ((tick++ % 120) == 0)
    {
        FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_watchhand.txt", "r");

        if (f != NULL)
        {
            f32 t[7];

            if (fscanf(f, "%f %f %f %f %f %f %f", &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6]) == 7)
            {
                for (i = 0; i < 7; i++)
                {
                    s_gevrWatchHandTrim[i] = t[i];
                }
                sysLogPrintf(LOG_NOTE, "stereo: watch hand trim %.1f %.1f %.1f cm, %.0f %.0f %.0f deg, x%.2f",
                             t[0], t[1], t[2], t[3], t[4], t[5], t[6]);
            }
            fclose(f);
        }
    }

    if (!gevrWatchFaceFrame(o, x, y, z))
    {
        return FALSE;
    }
    s = GEVR_VIEWMODEL_CM * 0.1f * cm * gevrGunSizeFactor() * s_gevrWatchHandTrim[6];

    /* the trim's turn, in the wrist frame: the frame's axes turned by it */
    r.x = s_gevrWatchHandTrim[3] * (M_PI_F / 180.0f);
    r.y = s_gevrWatchHandTrim[4] * (M_PI_F / 180.0f);
    r.z = s_gevrWatchHandTrim[5] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&r, &rot);
    for (j = 0; j < 3; j++)
    {
        bx[j] = rot.m[0][0] * x[j] + rot.m[0][1] * y[j] + rot.m[0][2] * z[j];
        by[j] = rot.m[1][0] * x[j] + rot.m[1][1] * y[j] + rot.m[1][2] * z[j];
        bz[j] = rot.m[2][0] * x[j] + rot.m[2][1] * y[j] + rot.m[2][2] * z[j];
        o[j] += (s_gevrWatchHandTrim[0] * x[j] + s_gevrWatchHandTrim[1] * y[j] + s_gevrWatchHandTrim[2] * z[j])
                * cm * gevrGunSizeFactor();
    }

    /* model x along its forearm, y out of its face, z = x cross y: onto the wrist's */
    lz[0] = lx[1] * ly[2] - lx[2] * ly[1];
    lz[1] = lx[2] * ly[0] - lx[0] * ly[2];
    lz[2] = lx[0] * ly[1] - lx[1] * ly[0];
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            out->m[i][j] = s * (lx[i] * bx[j] + ly[i] * by[j] + lz[i] * bz[j]);
        }
    }
    for (j = 0; j < 3; j++)
    {
        out->m[3][j] = o[j] - (s_gevrLaserFace[0] * out->m[0][j] + s_gevrLaserFace[1] * out->m[1][j]
                               + s_gevrLaserFace[2] * out->m[2][j]);
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return TRUE;
}

/*
 * gunfire.c bullet_path_from_screen_center: in stereo a shot leaves the
 * muzzle along the barrel (Perfect Dark VR bgunCalculatePlayerShotSpread)
 * instead of the eye through the crosshair. The game's spread is kept as an
 * angle around the barrel: spreadpos is the crosshair plus the random spread
 * in screen pixels, and only that difference is used (converted with the
 * camera's own pixels-per-tangent, bondview.c transformAndNormalizeByLength2Dto3D),
 * so the shot does not depend on the stored crosshair being this frame's.
 */
/*
 * World space to the current view's space, the inverse of the view-to-world
 * matrix and of chrprop.c gevrViewToWorldPos (whose division by the level's
 * visibility scale in stereo this undoes). ispoint 0 turns a direction.
 */
static void gevrWorldToViewSpace(Mtxf *v2w, struct coord3d *p, s32 ispoint)
{
    f32 x = p->x, y = p->y, z = p->z;

    if (ispoint)
    {
        x -= v2w->m[3][0];
        y -= v2w->m[3][1];
        z -= v2w->m[3][2];
    }
    p->x = x * v2w->m[0][0] + y * v2w->m[0][1] + z * v2w->m[0][2];
    p->y = x * v2w->m[1][0] + y * v2w->m[1][1] + z * v2w->m[1][2];
    p->z = x * v2w->m[2][0] + y * v2w->m[2][1] + z * v2w->m[2][2];
    if (ispoint && g_gevrStereo && D_800364CC > 1e-6f)
    {
        p->x *= D_800364CC;
        p->y *= D_800364CC;
        p->z *= D_800364CC;
    }
}

/* Set by lv.c gevrRemotePlayerPass and gun.c gevrNetSpawnProjectile while a
 * copy's shot or spawn runs with camera matrices built for it. */
static s32 s_gevrCopyTrace = FALSE;

void gevrSetCopyTrace(s32 on)
{
    s_gevrCopyTrace = on;
}

/* The local player's own barrel for a pass of its own (lv.c
 * gevrLocalBarrelPlan), world space; NULL clears it. */
static s32 s_gevrPassAimValid[2];
static struct coord3d s_gevrPassAimOrigin[2];
static struct coord3d s_gevrPassAimDir[2];

void gevrSetPassAim(s32 hand, const struct coord3d *origin, const struct coord3d *dir)
{
    if (hand < 0 || hand > 1)
    {
        return;
    }
    s_gevrPassAimValid[hand] = origin != NULL && dir != NULL;
    if (s_gevrPassAimValid[hand])
    {
        s_gevrPassAimOrigin[hand] = *origin;
        s_gevrPassAimDir[hand] = *dir;
    }
}

/*
 * A remote player's copy firing on this headset, in its own view pass (lv.c
 * gevrRemotePlayerPass, whose camera sits on the owner's barrel): the shot
 * leaves the owner's real muzzle along the owner's barrel, sent in world
 * space (net_player_sync.c), or the copy's eye along its view when the owner
 * does not aim with a controller. Elsewhere (a copy's own tick) the game's
 * crosshair path serves whatever asks.
 */
static s32 gevrRemoteCopyShot(s32 handnum, struct coord3d *origin, struct coord3d *dir)
{
    extern int netGetRemoteAim(int slot_id, int hand, struct coord3d *origin, struct coord3d *dir);
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    struct coord3d wo, wd;

    if (!s_gevrCopyTrace || v2w == NULL || g_CurrentPlayer->prop == NULL)
    {
        return FALSE;
    }
    if (handnum >= 0 && handnum <= 1 && s_gevrPassAimValid[handnum])
    {
        /* the local player's own off-view hand */
        wo = s_gevrPassAimOrigin[handnum];
        wd = s_gevrPassAimDir[handnum];
    }
    else if (!netGetRemoteAim(get_cur_playernum(), handnum, &wo, &wd))
    {
        wo = g_CurrentPlayer->prop->pos;
        wd = g_CurrentPlayer->field_488.applied_view;
    }
    gevrWorldToViewSpace(v2w, &wo, TRUE);
    gevrWorldToViewSpace(v2w, &wd, FALSE);
    /* The hit tests place a prop impact by the ray's depth (chr.c
     * chrHandleBulletHit divides by dir.z: a shot from the camera never runs
     * along its plane). Keep a copy's shot off that plane. */
    if (wd.z > -0.02f && wd.z < 0.02f)
    {
        f32 len;

        wd.z = wd.z < 0.0f ? -0.02f : 0.02f;
        len = sqrtf(wd.x * wd.x + wd.y * wd.y + wd.z * wd.z);
        if (len > 0.0001f)
        {
            wd.x /= len;
            wd.y /= len;
            wd.z /= len;
        }
    }
    *origin = wo;
    *dir = wd;
    return TRUE;
}

s32 gevrStereoShot(s32 handnum, coord2d *spreadpos, struct coord3d *origin, struct coord3d *dir);

/*
 * The local player's right gun barrel in world space, for the other headsets
 * to fire this player's copy along it (net_player_sync.c).
 */
s32 gevrStereoShotWorld(s32 handnum, struct coord3d *origin, struct coord3d *dir)
{
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();

    if (v2w == NULL || !gevrStereoShot(handnum, NULL, origin, dir))
    {
        return FALSE;
    }
    if (g_gevrStereo && D_800364CC > 1e-6f)
    {
        origin->x /= D_800364CC;
        origin->y /= D_800364CC;
        origin->z /= D_800364CC;
    }
    mtx4TransformVecInPlace(v2w, origin);
    mtx4RotateVecInPlace(v2w, dir);
    return TRUE;
}

/*
 * The shot itself starts at the eye's depth along the barrel's line, not at
 * the muzzle: on the N64 every shot left the camera, so a gun poked through
 * a door hit the door from this side. From the muzzle (beyond the door) the
 * shot missed the door and hit the far wall (user, 2026-10-01: "2d mode
 * doesn't allow that"). Same line, so the aim is unchanged; the scope, the
 * sight and the muzzle flash keep the muzzle (gevrStereoShot). View space:
 * the eye is the origin, so the point is the ray's foot of the eye's plane.
 */
static void gevrShotFromEye(struct coord3d *origin, const struct coord3d *dir)
{
    f32 t = origin->x * dir->x + origin->y * dir->y + origin->z * dir->z;

    if (t > 0.0f)
    {
        origin->x -= dir->x * t;
        origin->y -= dir->y * t;
        origin->z -= dir->z * t;
    }
}

/*
 * Tabletop Diorama shooting: shots fire from Bond's own eye along Bond's
 * horizontal facing (with 3D GoldenEye auto-aim onto visible guards in his
 * forward cone), completely decoupled from 6DoF controller tracking and the
 * floating overhead tabletop camera.
 */
static s32 gevrMrDioramaShot(s32 handnum, coord2d *spreadpos, struct coord3d *origin, struct coord3d *dir)
{
    extern PropRecord *g_OnScreenPropList[];
    extern PropRecord **g_LastOnScreenProp;
    extern int gevrMrDioramaPitchHold;
    Mtxf *w2v = camGetWorldToScreenMtxf();
    struct coord3d vorig, vdir, worig;
    f32 rad, len, aimFwdX, aimFwdZ, aimPitch;
    f32 bestScore = -1.0f;
    struct coord3d bestWorldDir;
    s32 haveTarget = FALSE;
    PropRecord **pp;

    (void)handnum;
    if (w2v == NULL || g_CurrentPlayer == NULL)
    {
        return FALSE;
    }

    worig = g_CurrentPlayer->field_488.pos;
    vorig = worig;
    mtx4TransformVecInPlace(w2v, &vorig);

    rad = g_CurrentPlayer->vv_theta * (M_PI_F / 180.0f);
    aimFwdX = -sinf(rad);
    aimFwdZ =  cosf(rad);
    aimPitch = s_gevrMrDioramaPitch;

    vdir.x = aimFwdX * cosf(aimPitch);
    vdir.y = sinf(aimPitch);
    vdir.z = aimFwdZ * cosf(aimPitch);

    /* Twin-stick 3D vertical auto-aim: automatically elevates/depresses shots onto
     * guards, opponents, security cameras, alarms, and auto-guns along Bond's aimed
     * horizontal corridor (even high up in guard towers or down below cliffs).
     * Holding Right Grip to orbit the stage keeps full auto-aim active; only an
     * explicit vertical pitch tilt uses the pitched 3D cone (still generous ~17 deg). */
    if (g_LastOnScreenProp != NULL)
    {
        const s32 manualPitch = (fabsf(aimPitch) > 0.08f);
        for (pp = g_LastOnScreenProp; (--pp) >= g_OnScreenPropList;)
        {
            PropRecord *prop = *pp;
            struct coord3d tw;
            f32 hx, dy, hz, hdist, dist3, hDot, score;

            if (prop == NULL || !(prop->flags & PROPFLAG_ONSCREEN)) continue;

            if (prop->type == PROP_TYPE_CHR ||
                (prop->type == PROP_TYPE_VIEWER && getPlayerPointerIndex(prop) != get_cur_playernum()))
            {
                ChrRecord *chr = prop->chr;
                if (chr == NULL || chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD ||
                    (chr->chrflags & CHRFLAG_NO_AUTOAIM) || chr->model == NULL)
                {
                    continue;
                }
                tw.x = prop->pos.x;
                tw.y = chr->ground + 112.0f;
                tw.z = prop->pos.z;
            }
            else if (prop->type == PROP_TYPE_OBJ && prop->obj != NULL &&
                     (prop->obj->type == PROPDEF_CCTV || prop->obj->type == PROPDEF_AUTOGUN || prop->obj->type == PROPDEF_ALARM) &&
                     !(prop->obj->flags & PROPFLAG_INVINCIBLE) &&
                     prop->obj->damage < prop->obj->maxdamage)
            {
                tw = prop->pos;
            }
            else
            {
                continue;
            }

            hx = tw.x - worig.x;
            dy = tw.y - worig.y;
            hz = tw.z - worig.z;
            hdist = sqrtf(hx * hx + hz * hz);
            dist3 = sqrtf(hdist * hdist + dy * dy);
            if (dist3 < 30.0f || dist3 > 5500.0f || hdist < 15.0f) continue;

            if (manualPitch)
            {
                f32 dot3 = (hx * vdir.x + dy * vdir.y + hz * vdir.z) / dist3;
                if (dot3 < 0.955f) continue;
                score = dot3 - (dist3 / 50000.0f);
            }
            else
            {
                hDot = (hx * aimFwdX + hz * aimFwdZ) / hdist;
                if (hDot < 0.935f) continue;
                if (fabsf(dy) > hdist * 1.85f) continue; /* within ~62 deg elevation */
                score = hDot - (dist3 / 50000.0f);
            }

            if (score > bestScore)
            {
                bestScore = score;
                bestWorldDir.x = hx / dist3;
                bestWorldDir.y = dy / dist3;
                bestWorldDir.z = hz / dist3;
                haveTarget = TRUE;
            }
        }
    }

    if (haveTarget)
    {
        vdir = bestWorldDir;
    }

    mtx4RotateVecInPlace(w2v, &vdir);
    len = sqrtf(vdir.x * vdir.x + vdir.y * vdir.y + vdir.z * vdir.z);
    if (len < 1e-6f)
    {
        return FALSE;
    }
    vdir.x /= len;
    vdir.y /= len;
    vdir.z /= len;

    /* Apply natural weapon hipfire spread when firing */
    if (spreadpos != NULL)
    {
        f32 sx = (spreadpos->x - g_CurrentPlayer->crosshair_angle.f[0]) * 0.0012f;
        f32 sy = (spreadpos->y - g_CurrentPlayer->crosshair_angle.f[1]) * 0.0012f;
        struct coord3d up = { 0.0f, 1.0f, 0.0f }, right, orthUp;
        f32 rlen;
        mtx4RotateVecInPlace(w2v, &up);
        right.x = vdir.y * up.z - vdir.z * up.y;
        right.y = vdir.z * up.x - vdir.x * up.z;
        right.z = vdir.x * up.y - vdir.y * up.x;
        rlen = sqrtf(right.x * right.x + right.y * right.y + right.z * right.z);
        if (rlen > 1e-4f)
        {
            right.x /= rlen; right.y /= rlen; right.z /= rlen;
            orthUp.x = right.y * vdir.z - right.z * vdir.y;
            orthUp.y = right.z * vdir.x - right.x * vdir.z;
            orthUp.z = right.x * vdir.y - right.y * vdir.x;
            vdir.x += right.x * sx + orthUp.x * sy;
            vdir.y += right.y * sx + orthUp.y * sy;
            vdir.z += right.z * sx + orthUp.z * sy;
            len = sqrtf(vdir.x * vdir.x + vdir.y * vdir.y + vdir.z * vdir.z);
            if (len > 1e-6f)
            {
                vdir.x /= len; vdir.y /= len; vdir.z /= len;
            }
        }
    }

    if (g_gevrStereo && D_800364CC > 1e-6f)
    {
        vorig.x *= D_800364CC;
        vorig.y *= D_800364CC;
        vorig.z *= D_800364CC;
    }

    *origin = vorig;
    *dir = vdir;
    return TRUE;
}

s32 gevrStereoShotFromEye(s32 handnum, coord2d *spreadpos, struct coord3d *origin, struct coord3d *dir)
{
    extern int vr_mr_diorama_active(void);
    if (g_gevrStereo && vr_mr_diorama_active())
    {
        return gevrMrDioramaShot(handnum, spreadpos, origin, dir);
    }
    if (!gevrStereoShot(handnum, spreadpos, origin, dir))
    {
        return FALSE;
    }
    /* a copy's shot (gevrRemoteCopyShot) already comes from its owner's rule */
    if (!(netIsActive() && get_cur_playernum() != netGetLocalSlot())
        && !(s_gevrCopyTrace && handnum >= 0 && handnum <= 1 && s_gevrPassAimValid[handnum]))
    {
        gevrShotFromEye(origin, dir);
    }
    return TRUE;
}

s32 gevrStereoShotWorldFromEye(s32 handnum, struct coord3d *origin, struct coord3d *dir)
{
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();

    if (v2w == NULL || !gevrStereoShotFromEye(handnum, NULL, origin, dir))
    {
        return FALSE;
    }
    if (g_gevrStereo && D_800364CC > 1e-6f)
    {
        origin->x /= D_800364CC;
        origin->y /= D_800364CC;
        origin->z /= D_800364CC;
    }
    mtx4TransformVecInPlace(v2w, origin);
    mtx4RotateVecInPlace(v2w, dir);
    return TRUE;
}

s32 gevrStereoShot(s32 handnum, coord2d *spreadpos, struct coord3d *origin, struct coord3d *dir)
{
    f32 pos[3], right[3], up[3], back[3];
    struct coord3d far;
    f32 len;
    s32 ctrl;

    if ((netIsActive() && get_cur_playernum() != netGetLocalSlot())
        || (s_gevrCopyTrace && handnum >= 0 && handnum <= 1 && s_gevrPassAimValid[handnum]))
    {
        return gevrRemoteCopyShot(handnum, origin, dir);
    }

    {
        extern int vr_mr_diorama_active(void);
        extern int vr_mr_wants_third_person(void);
        if (g_gevrStereo && vr_mr_diorama_active())
        {
            return gevrMrDioramaShot(handnum, spreadpos, origin, dir);
        }
    }

    ctrl = gevrShotCtrl(handnum);

    if (!g_gevrStereo || (handnum != GUNRIGHT && handnum != GUNLEFT) || !gevrGripAxes(ctrl, pos, right, up, back))
    {
        return FALSE;
    }

    if (handnum == GUNRIGHT && ctrl == 0)
    {
        /* issue #31: from the watch, out of its twelve o'clock edge */
        gevrWatchAimAxis(up, back);
        gevrStereoWatchPoint(pos);
        origin->x = pos[0];
        origin->y = pos[1];
        origin->z = pos[2];
    }
    else if (s_gevrMuzzleValid[handnum])
    {
        origin->x = s_gevrMuzzle[handnum][0];
        origin->y = s_gevrMuzzle[handnum][1];
        origin->z = s_gevrMuzzle[handnum][2];
    }
    else
    {
        origin->x = pos[0];
        origin->y = pos[1];
        origin->z = pos[2];
    }

    /* The barrel target, 1000 units out along the barrel from the muzzle (a
     * target on the grip's line converged on the barrel only far away, and
     * shots angled low at normal range), and the spread point at its distance. */
    far.x = origin->x - back[0] * 1000.0f;
    far.y = origin->y - back[1] * 1000.0f;
    far.z = origin->z - back[2] * 1000.0f;
    if (far.z < -1.0f && spreadpos != NULL)
    {
        /* the two-handed hold (#35) steadies the aim and the kick, so it
         * tightens the game's spread too (user); not a shotgun's, whose
         * spread is its pellets' pattern */
        s32 item = getCurrentPlayerWeaponId(handnum);
        f32 hold = handnum == s_gevrTwoHandGun && gevrStereoTwoHandGrip() && item != ITEM_SHOTGUN && item != ITEM_AUTOSHOT
            ? GEVR_TWOHAND_SPREAD : 1.0f;
        f32 dpx = (spreadpos->x - g_CurrentPlayer->crosshair_angle.f[0]) * hold;
        f32 dpy = (spreadpos->y - g_CurrentPlayer->crosshair_angle.f[1]) * hold;
        f32 depth = -far.z;

        far.x += dpx * g_CurrentPlayer->c_scalex * depth;
        far.y -= dpy * g_CurrentPlayer->c_scaley * depth;
    }

    dir->x = far.x - origin->x;
    dir->y = far.y - origin->y;
    dir->z = far.z - origin->z;
    len = sqrtf(dir->x * dir->x + dir->y * dir->y + dir->z * dir->z);
    if (len < 0.0001f)
    {
        return FALSE;
    }
    dir->x /= len;
    dir->y /= len;
    dir->z /= len;
    return TRUE;
}

/* gunfire.c caclulate_gun_crosshair_position_rotation: a point far down the barrel, view space. */
s32 gevrStereoAimTarget(struct coord3d *target)
{
    extern int vr_mr_wants_third_person(void);
    f32 pos[3], right[3], up[3], back[3];
    s32 ctrl = gevrShotCtrl(GUNRIGHT);

    if (!g_gevrStereo || vr_mr_wants_third_person() || !gevrGripAxes(ctrl, pos, right, up, back))
    {
        return FALSE;
    }

    /* from the muzzle when known, as the shot is (gevrStereoShot) */
    if (ctrl == 0)
    {
        gevrWatchAimAxis(up, back);   /* issue #31: the watch, out of its twelve o'clock edge */
        gevrStereoWatchPoint(pos);
    }
    else if (s_gevrMuzzleValid[GUNRIGHT])
    {
        pos[0] = s_gevrMuzzle[GUNRIGHT][0];
        pos[1] = s_gevrMuzzle[GUNRIGHT][1];
        pos[2] = s_gevrMuzzle[GUNRIGHT][2];
    }
    target->x = pos[0] - back[0] * 1000.0f;
    target->y = pos[1] - back[1] * 1000.0f;
    target->z = pos[2] - back[2] * 1000.0f;

    /* Pointing behind the camera: no screen position; let the game keep its own. */
    return target->z < -1.0f;
}

/*
 * Issue #40: the sniper rifle's scope. The headset view never zooms (a zoomed
 * headset view put the sight out of reach); the scope shows the zoom instead,
 * as a lens on the gun. lvlRender tags the world's draws (VR_SCOPE_REC_*),
 * gfx_opengl.cpp draws them a second time from the scope's camera, and
 * vr_openxr.cpp shows that image as a round layer at the lens, to both eyes
 * (to the aiming eye only, the eyes disagreed with both open: user).
 *
 * The scope's camera sits on the shot's own line (gevrStereoShot: from the
 * muzzle along the barrel), so the reticle's centre is where the bullet goes
 * at any range, and it turns with the gun, as the lens does, so the world
 * through the lens stays upright.
 *
 * The lens shows the scope's view all the time the sniper is in hand, always
 * zoomed, as a real scope is (user): the game's own sniper zoom -
 * sniper_zoom, 15 degrees by default, changed with up/down on the left stick
 * while aiming as C-up/down on the N64; in stereo no wider than it starts
 * (the N64's 60 showed the world at its own size, user) and on to 2.65
 * degrees, 25x, past the N64's 7 (user: more at max; gun.c) - at the
 * N64's magnification. There that view filled the screen the 60-degree
 * normal view filled: 4.4x at 15 degrees, 9.4x at 7. Shown as those same
 * degrees across the lens, which fills only 20-40 degrees of the headset's
 * view, it magnified 2-4x (issue #58: "about 2x"; the zoom was never the
 * magnification). So the view across the lens is the lens's own angle over
 * the N64's magnification, tan(view / 2) = tan(lens / 2) x tan(zoom / 2) /
 * tan(30), from the lens as last shown (vr_openxr.cpp gevrScopeLensTan):
 * nearer the eye, it shows more, at the same magnification, as a real
 * scope's eye relief.
 * Aiming (grip, the flat game's R) brings up the red sight in it, as on the
 * N64. (A first try that showed the lens only near the eye flickered on and
 * off at the test's edge.)
 *
 * The lens sits on the model's eyepiece, the rear face of the scope tube in
 * GsniperrifleZ (display list node 0x27c, measured from the ROM: centred at
 * x 13.5, y 126.5 on its end ring at z -128, 23.5 in radius, in model units;
 * model +X is the gun's left). Those are the raw vertex coordinates: the root
 * position node's own offset (0, -53.2, -31.9) is not drawn, its matrix being
 * the gun's (the muzzle node at (0, 53.2, 804.1) logged 4.2 cm up and 56.2
 * ahead of the grip, as that predicts). The gun draws at GEVR_VIEWMODEL_CM x
 * 0.1 (its model scale) cm a unit with its origin GEVR_GRIP_TO_ORIGIN_CM
 * behind the fist (gevrStereoGunMatrix), so the lens is placed the same way
 * and follows the grip trims, the gun size cheats and the left-handed mirror.
 * It shows at twice the eyepiece's size (user: easier to use than a true
 * one); the zoom stays the game's.
 *
 * The sight in the scope is the game's own red one (gunfire.c gunDrawSight,
 * drawn for the scope only), at the aim point - the scope's centre - and a
 * quarter of the lens across at any zoom.
 * files/gevr_scope.txt "right up back diameter K" (metres added to the lens;
 * K) adjusts it while testing.
 */
/*
 * One scope per hand (port/include/gevr_scope.h): the world is kept for
 * every hand holding a scoped gun, so a sniper in the left hand, or one in
 * each, gets its lens. A hand without one costs nothing (gevrScopeBeginHand
 * leaves at the table scan).
 */
GevrScopeState gevrScope[2];
s32 gevrScopeOn;                /* this frame's world is kept for the scopes: bit (1 << hand) */
static f32 s_gevrScopeTrim[4];  /* gevr_scope.txt: added to the lens */
static f32 s_gevrScopeK = 1.0f;    /* the N64's own zoomed view (gevr_scope.txt can change it) */
#define GEVR_SCOPE_FLAT_FOVY 60.0f /* the N64's normal view (player.c), the zoom's 1x */

#define GEVR_SCOPE_NEAR_M       0.05f
#define GEVR_SCOPE_LENS_SCALE   2.0f
/*
 * Each scope's eyepiece, model units, raw vertex coordinates as the sniper's
 * above (measured from the ROM), and its zoom.
 *
 * The Moonraker laser's sight is a scope too (user), at a lower zoom than the
 * sniper's (user: "don't make it zoom as much"), fixed: the N64 never zoomed
 * it (laser_stats Zoom 0). 3x, 21.8 degrees - the rifles' 2.2x was a bit
 * little (user). Its eyepiece is the rear face of the sight's housing in
 * GlaserZ (display list node 0x2ac: x -18..18, y 84..116, z -80..-37, on the
 * tube 0x294 at y 91..109).
 *
 * The rifles that zoom when aiming on the N64 - the KF7 (ak47_stats Zoom 30,
 * 2.2x) and the AR33 (m16_stats Zoom 20, 3.3x) - zoomed the whole screen; a
 * headset's view must not (as Perfect Dark VR does; GEVR PC's plan instead is
 * a scope render). They have no scope, so their magnifier sits on the sight
 * line at the back of the sights. It showed only with the eye brought within
 * 15 cm of it; it now shows whenever the gun is out, as the sniper rifle's
 * does, with every model set (user, 2026-11-18: "we should probably just show
 * it all the time"). That close, the lens was always inside the range where
 * it is turned to the eyes and pushed out from them (vr_openxr.cpp), so it was
 * never seen fixed to the gun: "the same moving problem". KF7 (Gak47Z): the
 * receiver's top, y 79, back to z -44; front sight post y 80 at z 600..627.
 * AR33 (Gm16Z): the carry handle's rear sight housing, x -10..11, y 100..154,
 * z -5..70; front sight y 154 at z 634..677.
 */
#define GEVR_LASER_SCOPE_ZOOM   21.8f   /* 3x: 2 atan(tan 30 / 3) */

struct GevrScope
{
    s32 item;
    f32 x, y, z, r;   /* the eyepiece: centre and radius */
    s32 nearOnly;     /* no scope on the model: a magnifier at the back of its sights */
};

static const struct GevrScope s_gevrScopes[] = {
    { ITEM_SNIPERRIFLE, 13.5f, 126.5f, -128.0f, 23.5f, FALSE },   /* node 0x27c's end ring */
    { ITEM_LASER,        0.0f, 100.0f,  -80.0f, 16.0f, FALSE },
    { ITEM_AK47,         0.0f,  80.0f,  -44.0f, 16.0f, TRUE },
    { ITEM_M16,          0.5f, 140.0f,   -5.0f, 16.0f, TRUE },
};

/* Gun fit's scope trims (VrScopeFit) follow the table's order */
typedef char gevrScopeFitsMatchTheTable[(sizeof(s_gevrScopes) / sizeof(s_gevrScopes[0]) == GEVR_SCOPE_FITS) ? 1 : -1];

extern int gevrScopeFitting;   /* port/src/input.c: Gun fit is moving the gun hand's scope */
extern int gevrReloadFitting;  /* port/src/input.c: Gun fit is setting Hand reload's places */
extern int gevrBodySlotFitting;   /* gevr_bodyslots.c: ... or the body slots' */
extern void gevrBodySlotFitText(char *out, s32 size);
extern int gevrOffHandFitting; /* port/src/input.c: Gun fit is moving GE-X's off hand */
extern int gevrHeldMagFitting; /* port/src/input.c: magazine mesh only */
extern int gevrInstalledMagFitting; /* port/src/input.c: visible magazine in the gun */
extern int gevrWellFitting; /* port/src/input.c: insertion target only */
extern int gevrGunHandFitting; /* vr_settings_defaults.c / input.c: GE-X's own gun hand on the gun */
s32 gevrReloadFitAvailable(void);
void gevrReloadFitDistances(f32 *grab, f32 *belt);

/* the held gun's scope, if it has one */
static const struct GevrScope *gevrScopeFor(s32 item)
{
    s32 i;

    for (i = 0; i < (s32) (sizeof(s_gevrScopes) / sizeof(s_gevrScopes[0])); i++)
    {
        if (s_gevrScopes[i].item == item)
        {
            return &s_gevrScopes[i];
        }
    }
    return NULL;
}

/* the scope's zoom, degrees: the sniper's own, the laser's, a rifle's aim zoom */
/* Gun fit (port/src/input.c): the gun hand's scope, its place in VrScopeFit, or -1 */
s32 gevrScopeFitIndex(void)
{
    const struct GevrScope *sc;

    if (g_CurrentPlayer == NULL)
    {
        return -1;
    }
    sc = gevrScopeFor(getCurrentPlayerWeaponId(GUNRIGHT));
    return sc != NULL ? (s32) (sc - s_gevrScopes) : -1;
}

static f32 gevrScopeZoom(s32 item)
{
    f32 zoom;

    if (item == ITEM_LASER)
    {
        return GEVR_LASER_SCOPE_ZOOM;
    }
    if (item != ITEM_SNIPERRIFLE)
    {
        return get_ptr_item_statistics(item)->Zoom;
    }
    zoom = g_CurrentPlayer->sniper_zoom;
    if (zoom > sniperrifle_stats.Zoom)
    {
        zoom = sniperrifle_stats.Zoom;   /* zoomed out on the screen: the scope's widest (gun.c) */
    }
    return zoom;
}

/* The N64's normal view was 60 deg (30 deg half-angle). Magnification = tan(30) / tan(zoom / 2) */
f32 gevrScopeMagnificationHand(s32 hand)
{
    s32 item;
    f32 zoom;

    if (!g_gevrStereo || g_CurrentPlayer == NULL)
    {
        return 1.0f;
    }
    item = getCurrentPlayerWeaponId(hand);
    if (gevrScopeFor(item) == NULL)
    {
        return 1.0f;
    }
    zoom = gevrScopeZoom(item);
    if (zoom < 0.5f) zoom = 0.5f;
    if (zoom > 60.0f) zoom = 60.0f;
    return tanf(30.0f * (M_PI_F / 180.0f)) / tanf(zoom * 0.5f * (M_PI_F / 180.0f));
}

/* the gun hand's: the two-handed aim (gevrTwoHandAim) steadies the right gun */
f32 gevrScopeMagnification(void)
{
    return gevrScopeMagnificationHand(s_gevrTwoHandGun);
}

/* vr_input.cpp speaks in controllers: 1 the gun hand, 0 the off hand */
f32 gevrScopeMagnificationCtrl(s32 ctrl)
{
    return gevrScopeMagnificationHand(ctrl == 1 ? GUNRIGHT : GUNLEFT);
}

static s32 s_gevrScopeEyeNear[2];

/*
 * vr_input.cpp gevrVrSnapshotControllers: aiming (the grip) a gun with a
 * scope, the gun hand's turn is steadied hard, as Perfect Dark VR does while
 * gripping a zoom weapon (vr_input.cpp WepCanZoom, CTRL_SMOOTH_ALPHA_ROT_GRIP)
 * - the scope magnifies the hand's tremor (issue #58, user).
 * Issue #79: Also steadies when two-handed holding or when the scope is raised to the eye.
 */
s32 gevrGripSteadyOnCtrl(s32 ctrl)
{
    s32 hand = ctrl == 1 ? GUNRIGHT : GUNLEFT;

    if (!g_gevrStereo || g_CurrentPlayer == NULL)
    {
        return FALSE;
    }
    if (gevrStereoTwoHandGrip())
    {
        return TRUE;
    }
    if (gevrScopeFor(getCurrentPlayerWeaponId(hand)) != NULL)
    {
        return g_CurrentPlayer->insightaimmode || s_gevrScopeEyeNear[hand];
    }
    return FALSE;
}

s32 gevrGripSteadyOn(void)
{
    return gevrGripSteadyOnCtrl(1);
}

/*
 * port/src/input.c: aiming the sniper, the moving stick's up/down zooms (the
 * N64's C-up/down); its side to side then strafes the scope off its target,
 * so it does not (issue #58, user).
 */
s32 gevrScopeZoomStick(void)
{
    return g_gevrStereo && g_CurrentPlayer != NULL && g_CurrentPlayer->insightaimmode
        && (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_SNIPERRIFLE
            || getCurrentPlayerWeaponId(GUNLEFT) == ITEM_SNIPERRIFLE);
}

/* Scope sight diagnosis: GoldenEye's aim state, logged when it changes. */
static void gevrAimStateLog(s32 buttons, s32 aimButtons)
{
    static s32 was = -1;
    s32 now;

    if (!g_gevrStereo || g_CurrentPlayer == NULL)
    {
        return;
    }
    now = (g_CurrentPlayer->insightaimmode ? 1 : 0) | ((buttons & aimButtons) ? 2 : 0)
        | ((s32) cur_player_get_aim_control() << 2) | (s32) (g_CurrentPlayer->gunsightmode << 4);
    if (now != was)
    {
        sysLogPrintf(LOG_NOTE, "aimstate: aiming %d buttons R %d L %d toggle %d sightmode 0x%x item %d twoHand %d",
                     now & 1, (buttons & R_TRIG) != 0, (buttons & L_TRIG) != 0, (s32) cur_player_get_aim_control(),
                     g_CurrentPlayer->gunsightmode, getCurrentPlayerWeaponId(GUNRIGHT), s_gevrTwoHand);
        was = now;
    }
}

static void gevrScopeTune(void)
{
    static u32 tick;
    FILE *f;
    f32 v[5];

    if ((tick++ % 120) != 0)
    {
        return;
    }
    f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_scope.txt", "r");
    if (f == NULL)
    {
        return;
    }
    if (fscanf(f, "%f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5
        && (v[0] != s_gevrScopeTrim[0] || v[1] != s_gevrScopeTrim[1] || v[2] != s_gevrScopeTrim[2]
            || v[3] != s_gevrScopeTrim[3] || v[4] != s_gevrScopeK))
    {
        s_gevrScopeTrim[0] = v[0];
        s_gevrScopeTrim[1] = v[1];
        s_gevrScopeTrim[2] = v[2];
        s_gevrScopeTrim[3] = v[3];
        s_gevrScopeK = v[4];
        sysLogPrintf(LOG_NOTE, "stereo: scope trim right %.3f up %.3f back %.3f m, diameter %+.3f m, K %.2f",
                     v[0], v[1], v[2], v[3], v[4]);
    }
    fclose(f);
}

/* the lens on the eyepiece, from the hand's grip (vr_openxr.cpp places it),
 * moved and sized by Gun fit's scope trim (user). A GoldenEye X gun in the
 * left hand is drawn mirrored about its origin (gunfire.c gevrGexLeftMirrored),
 * so its eyepiece and the right hand's fit mirror with it: one fit serves
 * both hands (user: the left sniper's lens sat ~14 cm left of the scope). */
static void gevrScopeLensPlace(s32 hand, const struct GevrScope *sc, f32 lens[4])
{
    f32 size = gevrGunSizeFactor();
    f32 unit = GEVR_VIEWMODEL_CM * 0.1f / 100.0f * size;   /* metres a model unit */
    f32 originSide = VrLeftHandedMode ? -1.0f : 1.0f;       /* the gun origin, in the holder's right */
    f32 mirror = (hand == GUNLEFT && gevrGexHeld(GUNLEFT)) ? -1.0f : 1.0f;
    f32 left = mirror * originSide;                         /* model +X, in the holder's right */
    f32 ex = sc->x;
    f32 ey = sc->y;
    f32 ez = sc->z;
    f32 er = sc->r;
    const f32 *fit = gevrScopeFitOf(gevrFitLook(hand), sc - s_gevrScopes);
    f32 off[3];

    const GexWeaponDef *gexDef = gevrGexHeld(hand) ? gevrGexWeaponForHand(hand) : NULL;
    if (gexDef && gexDef->hasScope) { ex=gexDef->scopeRoot[0]; ey=gexDef->scopeRoot[1]; ez=gexDef->scopeRoot[2]; }
    gevrGunOff(hand, off);
    lens[0] = (originSide * off[0] + left * fit[0]) * size / 100.0f
            - left * ex * unit + s_gevrScopeTrim[0];
    lens[1] = (off[1] + fit[1]) * size / 100.0f + ey * unit + s_gevrScopeTrim[1];
    lens[2] = (GEVR_GRIP_TO_ORIGIN_CM + off[2] + fit[2]) * size / 100.0f
            - ez * unit + s_gevrScopeTrim[2];
    lens[3] = 2.0f * er * unit * GEVR_SCOPE_LENS_SCALE + fit[3] * size / 100.0f + s_gevrScopeTrim[3];
    if (lens[3] < 0.005f)
    {
        lens[3] = 0.005f;
    }
}

/*
 * The lens goes with the gun through its reload (user, 2026-11-18: "the gun
 * dips down and the scope view just stays where it is"; then, with only its
 * place following: "it doesn't seem to stay parallel to the scope eyepiece ...
 * it pivots"). GoldenEye's reload, throw and swing are a keyframe turn and move
 * in the gun's own frame, laid over the controller's pose (gunfire.c, under
 * gevrStereoGunMatrix: the same conditions here). The lens is placed from the
 * gun's frame the scope keeps (gunOrigin, gunAxes: vr_openxr.cpp), so that
 * frame takes the same keyframe - into the gun's frame, through it, and back -
 * and the lens turns and moves as the eyepiece does.
 */
static void gevrScopeGunFollow(s32 hand, s32 item, f32 vu, GevrScopeState *st)
{
    struct hand *h = &g_CurrentPlayer->hands[hand];
    Mtxf gun, anim;
    f32 at[3], in[3], moved[3], out[3], k2 = 0.0f, k, len;
    s32 a, i, j;

    if (h->field_92C == 0 || gevrStereoItemShown(item) || gevrMotionThrowOwnsHand(hand)
        || GEVR_ITEM_AS(item) == ITEM_TASER || gevrStereoClubBat(hand) || !gevrStereoGunMatrix(hand, &gun))
    {
        return;
    }
    anim = h->field_8EC;
    anim.m[3][0] = -anim.m[3][0];
    anim.m[3][2] = -anim.m[3][2];
    for (i = 0; i < 3; i++)
    {
        at[i] = st->gunOrigin[i] * vu;
        k2 += gun.m[0][i] * gun.m[0][i];
    }
    if (k2 < 1e-12f)
    {
        return;
    }
    k = sqrtf(k2);
    /* the grip's place: a point */
    for (i = 0; i < 3; i++)
    {
        in[i] = ((at[0] - gun.m[3][0]) * gun.m[i][0] + (at[1] - gun.m[3][1]) * gun.m[i][1]
               + (at[2] - gun.m[3][2]) * gun.m[i][2]) / k2;
    }
    for (j = 0; j < 3; j++)
    {
        moved[j] = in[0] * anim.m[0][j] + in[1] * anim.m[1][j] + in[2] * anim.m[2][j] + anim.m[3][j];
    }
    for (j = 0; j < 3; j++)
    {
        st->gunOrigin[j] = (moved[0] * gun.m[0][j] + moved[1] * gun.m[1][j] + moved[2] * gun.m[2][j] + gun.m[3][j]) / vu;
    }
    /* its right, up and back: directions, turned alone */
    for (a = 0; a < 3; a++)
    {
        for (i = 0; i < 3; i++)
        {
            in[i] = (st->gunAxes[a][0] * gun.m[i][0] + st->gunAxes[a][1] * gun.m[i][1] + st->gunAxes[a][2] * gun.m[i][2]) / k;
        }
        for (j = 0; j < 3; j++)
        {
            moved[j] = in[0] * anim.m[0][j] + in[1] * anim.m[1][j] + in[2] * anim.m[2][j];
        }
        for (j = 0; j < 3; j++)
        {
            out[j] = (moved[0] * gun.m[0][j] + moved[1] * gun.m[1][j] + moved[2] * gun.m[2][j]) / k;
        }
        len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        for (j = 0; len > 1e-6f && j < 3; j++)
        {
            st->gunAxes[a][j] = out[j] / len;
        }
    }
}

/*
 * One hand's scope this frame. The left gun (GUNLEFT, controller 0) is the
 * GoldenEye model unmirrored (gevrStereoGunMatrix: none of the scoped guns is
 * MIRROR_DUAL), so the eyepiece's place on it carries over; a GoldenEye X gun
 * there is mirrored, and gevrScopeLensPlace mirrors its lens. The pose comes
 * from the other controller.
 */
static s32 gevrScopeBeginHand(s32 hand)
{
    extern f32 g_viProjectionMatrixF[4][4];
    extern void viGetZRange(f32 *zrange);
    static s32 was[2] = { -1, -1 };
    GevrScopeState *st = &gevrScope[hand];
    s32 ctrl = hand == GUNRIGHT ? 1 : 0;
    f32 pos[3], right[3], up[3], back[3];
    f32 r[3], u[3], f[3];
    f32 vu = GEVR_UNITS_PER_METRE * D_800364CC;
    f32 len, zoom, fov, g, n, fa, A, B, ro, uo, fo;
    f32 zr[2];
    struct coord3d o, d;
    s32 on = FALSE;
    s32 item = g_CurrentPlayer != NULL ? getCurrentPlayerWeaponId(hand) : ITEM_UNARMED;
    const struct GevrScope *sc = gevrScopeFor(item);
    f32 eye = 0.0f;
    s32 i;

    st->gunValid = FALSE;
    /* not while the weapon wheel is up (user, 2026-11-18, headset: the scope's view
     * showed on top of it): the lens is a layer of its own, over the game's picture */
    extern s32 gevrWeaponPanelOpen;
    extern int vr_mr_wants_third_person(void);
    if (g_gevrStereo && g_CurrentPlayer != NULL && !gevrVrScreenMode && !vr_mr_wants_third_person() && g_PlayerIsInTank != 1
        && sc != NULL && !gevrWeaponPanelOpen
        && vu > 1e-6f && gevrGripAxes(ctrl, pos, right, up, back) && gevrStereoShot(hand, NULL, &o, &d))
    {
        gevrScopeTune();
        gevrScopeLensPlace(hand, sc, st->lens);
        on = TRUE;
        {
            /* the lens from the head (camera space's origin), metres */
            f32 l[3];

            for (i = 0; i < 3; i++)
            {
                l[i] = pos[i] / vu + right[i] * st->lens[0] + up[i] * st->lens[1] + back[i] * st->lens[2];
            }
            eye = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
            s_gevrScopeEyeNear[hand] = (eye < 0.35f);
        }
    }
    if (on != was[hand])
    {
        sysLogPrintf(LOG_NOTE, "stereo: scope %s (hand %d item %d)", on ? "on" : "off", hand, item);
        if (on)
        {
            /* the model's scale, checked: its muzzle node (0, 53.2, 804.1)
             * comes out 4.5 cm up and 56.3 cm ahead of the grip at 0.085 cm a unit */
            f32 m[3] = { (o.x - pos[0]) / vu * 100.0f, (o.y - pos[1]) / vu * 100.0f, (o.z - pos[2]) / vu * 100.0f };

            sysLogPrintf(LOG_NOTE, "stereo: scope lens right %.3f up %.3f back %.3f m, %.3f wide; muzzle right %.1f up %.1f back %.1f cm",
                         st->lens[0], st->lens[1], st->lens[2], st->lens[3],
                         m[0] * right[0] + m[1] * right[1] + m[2] * right[2],
                         m[0] * up[0] + m[1] * up[1] + m[2] * up[2],
                         m[0] * back[0] + m[1] * back[1] + m[2] * back[2]);
        }
        was[hand] = on;
    }
    if (!on)
    {
        s_gevrScopeEyeNear[hand] = FALSE;
        return FALSE;
    }

    for (i = 0; i < 3; i++)
    {
        st->gunOrigin[i] = pos[i] / vu;
        st->gunAxes[0][i] = right[i];
        st->gunAxes[1][i] = up[i];
        st->gunAxes[2][i] = back[i];
    }
    st->gunValid = TRUE;
    gevrScopeGunFollow(hand, item, vu, st);

    /* the camera: on the shot's line, looking along it, the gun's up as its up */
    f[0] = d.x; f[1] = d.y; f[2] = d.z;
    r[0] = f[1] * up[2] - f[2] * up[1];
    r[1] = f[2] * up[0] - f[0] * up[2];
    r[2] = f[0] * up[1] - f[1] * up[0];
    len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (len < 1e-4f)
    {
        return FALSE;
    }
    r[0] /= len; r[1] /= len; r[2] /= len;
    u[0] = r[1] * f[2] - r[2] * f[1];
    u[1] = r[2] * f[0] - r[0] * f[2];
    u[2] = r[0] * f[1] - r[1] * f[0];

    zoom = gevrScopeZoom(item);
    fov = zoom * s_gevrScopeK;   /* always zoomed, as a real scope */
    if (fov > 60.0f) fov = 60.0f;
    if (st->lensTan > 1e-3f)
    {
        /* the N64's magnification: its zoomed view over its normal one */
        f32 t = st->lensTan * tanf(fov * 0.5f * (M_PI_F / 180.0f))
                / tanf(GEVR_SCOPE_FLAT_FOVY * 0.5f * (M_PI_F / 180.0f));

        fov = 2.0f * atanf(t) * (180.0f / M_PI_F);
    }
    if (fov < 0.5f) fov = 0.5f;
    {
        static f32 loggedZoom[2];
        static u32 n[2];

        if ((n[hand]++ % 240) == 0 || fabsf(zoom - loggedZoom[hand]) > 1.0f)
        {
            loggedZoom[hand] = zoom;
            sysLogPrintf(LOG_NOTE, "stereo: scope (hand %d) zoom %.1f deg (%.1fx): %.2f deg across a %.1f deg lens",
                         hand, loggedZoom[hand], tanf(GEVR_SCOPE_FLAT_FOVY * 0.5f * (M_PI_F / 180.0f))
                                     / tanf(loggedZoom[hand] * 0.5f * (M_PI_F / 180.0f)),
                         fov, 2.0f * atanf(st->lensTan) * (180.0f / M_PI_F));
        }
    }
    st->fovDeg = fov;
    st->origin[0] = o.x;
    st->origin[1] = o.y;
    st->origin[2] = o.z;
    g = 1.0f / tanf(fov * 0.5f * (M_PI_F / 180.0f));
    n = GEVR_SCOPE_NEAR_M * vu;
    viGetZRange(zr);
    fa = zr[1] / 0.3f;          /* as far as the eyes see (gfx_opengl.cpp's z x 0.3) */
    if (fa < n * 10.0f) fa = n * 10.0f;
    A = (fa + n) / (n - fa);
    B = 2.0f * fa * n / (n - fa);
    ro = r[0] * o.x + r[1] * o.y + r[2] * o.z;
    uo = u[0] * o.x + u[1] * o.y + u[2] * o.z;
    fo = f[0] * o.x + f[1] * o.y + f[2] * o.z;

    /* rows: g x right, g x up, the depth row, and w = the distance along f */
    for (i = 0; i < 3; i++)
    {
        st->vp[i * 4 + 0] = g * r[i];
        st->vp[i * 4 + 1] = g * u[i];
        st->vp[i * 4 + 2] = -A * f[i];
        st->vp[i * 4 + 3] = f[i];
    }
    st->vp[12] = -g * ro;
    st->vp[13] = -g * uo;
    st->vp[14] = A * fo + B;
    st->vp[15] = -fo;

    /* the camera space each draw's clip position came from (fr.c, no scale) */
    st->headP[0] = g_viProjectionMatrixF[0][0];
    st->headP[1] = g_viProjectionMatrixF[1][1];
    return TRUE;
}

/* lvlRender, once the player's view is set up: whether this frame draws a scope */
s32 gevrScopeBegin(void)
{
    s32 hand;

    gevrScopeOn = 0;
    for (hand = GUNRIGHT; hand <= GUNLEFT; hand++)
    {
        if (gevrScopeBeginHand(hand))
        {
            gevrScopeOn |= 1 << hand;
        }
    }
    return gevrScopeOn != 0;
}

/*
 * Comfort vignette amount for this frame (gfx_pc.cpp draws it): the ini's
 * ComfortVignette (0 = off) scaled by how hard the stick is moving or smooth-
 * turning the view, eased so it does not pop. Physical head motion does not
 * count - it is the visual motion without the body's that sickens.
 */
extern float VrComfortVignette;         /* vr_settings */

float gevrStereoVignette(void)
{
    extern int vr_mr_suppress_head_walk(void);
    static f32 level;
    static s32 snapPulse;   /* the ring is shut for a snap turn alone: release it quickly */
    f32 target = 0.0f;
    f32 move;
    f32 turn;

    if (g_gevrStereo && VrComfortVignette > 0.0f && g_CurrentPlayer != NULL && !vr_mr_suppress_head_walk())
    {
        move = sqrtf(g_CurrentPlayer->speedforwards * g_CurrentPlayer->speedforwards
                     + g_CurrentPlayer->speedsideways * g_CurrentPlayer->speedsideways);
        turn = VrUseSnapTurn == 0.0f ? fabsf(gevrVrTurnAxis()) : 0.0f;
        target = move > turn ? move : turn;
        if (target > 1.0f)
        {
            target = 1.0f;
        }
        target *= VrComfortVignette;
        if (target > 0.0f)
        {
            snapPulse = FALSE;
        }

        /*
         * A snap turn (gevrStereoFrame) is a one-frame jump of the view: the
         * ring shuts fully on that frame, holds a tenth of a second, then
         * clears in a quarter of one. Snapping again keeps it shut.
         */
        if (s_gevrSnapVignetteHold > 0)
        {
            s_gevrSnapVignetteHold--;
            if (target < VrComfortVignette)
            {
                target = VrComfortVignette;
                snapPulse = TRUE;
            }
            if (level < target)
            {
                level = target;
            }
        }
    }
    else
    {
        s_gevrSnapVignetteHold = 0;
        snapPulse = FALSE;
    }

    /* quick to close, slower to open (a snap's pulse opens quickly too) */
    level += (target - level) * (target > level ? 0.25f : (snapPulse ? 0.25f : 0.08f));
    if (level < 0.002f)
    {
        level = 0.0f;
    }
    return level;
}

/* Top of bondviewApplyVertaTheta: the head drives vv_theta and vv_verta. */
static void gevrStereoApplyHead(void)
{
    struct coord3d look;
    struct coord3d up;
    f32 horiz;

    if (!g_gevrStereo)
    {
        return;
    }

    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
    {
        return;
    }

    /* Anything else that turned the player since (a teleport, a scripted facing) turns the body. */
    s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw + (g_CurrentPlayer->vv_theta - s_gevrLastTheta));

    /*
     * In the tank (issue #28) the tank code sets vv_theta itself every tick
     * from the hull and turret angles, discarding what the head wrote, and
     * the line above fed that back and cancelled (or at a wrap mirrored) the
     * head's turn: looking right swung the view left. There the head only
     * looks: the body rides on the tank's own angle (the left stick drives
     * the hull, the right stick turns the turret: gevrStereoTankTurretTurn),
     * and vv_theta / vv_verta stay the tank's.
     */
    if (g_PlayerIsInTank == 1)
    {
        gevrStereoLook(&look, &up);
        s_gevrLastTheta = g_CurrentPlayer->vv_theta;
        s_gevrCamLook = look;
        s_gevrCamUp = up;
        return;
    }

    /* Tabletop Diorama: looking down/around the tabletop must not spin Bond or
     * pitch his aim into the floor. Stick turn (s_gevrBaseYaw) steers Bond. */
    {
        extern int vr_mr_diorama_active(void);
        if (vr_mr_diorama_active())
        {
            gevrStereoLook(&look, &up);
            g_CurrentPlayer->vv_theta = gevrWrapDegrees(s_gevrBaseYaw);
            g_CurrentPlayer->vv_verta = 0.0f;
            s_gevrLastTheta = g_CurrentPlayer->vv_theta;
            s_gevrCamLook = look;
            s_gevrCamUp = up;
            return;
        }
    }

    gevrStereoLook(&look, &up);
    horiz = sqrtf(look.x * look.x + look.z * look.z);

    g_CurrentPlayer->vv_theta = gevrWrapDegrees(-atan2f(look.x, look.z) * (180.0f / M_PI_F));
    g_CurrentPlayer->vv_verta = atan2f(look.y, horiz) * (180.0f / M_PI_F);
    s_gevrLastTheta = g_CurrentPlayer->vv_theta;

    s_gevrCamLook = look;
    s_gevrCamUp = up;
}

/*
 * The tank's turret turn this tick in stereo. Issue #38 (user): the turret
 * turns toward where the right controller points, at the flat game's
 * full-tilt stick rate (1 degree a tick), measured against the hull - the
 * view rides the hull in stereo (the vv_theta set below), so the aim doesn't
 * chase itself. The pitch follows the controller too (field_2A08). Without a
 * tracked controller the right stick turns it, as it did for #28.
 */
void gevrSpectatorAim(float yaw)
{
    struct coord3d look, up;
    gevrStereoLook(&look, &up);
    s_gevrBaseYaw = gevrWrapDegrees(s_gevrBaseYaw + yaw + atan2f(look.x, look.z) * (180.0f / M_PI_F));
    s_gevrLastTheta = g_CurrentPlayer->vv_theta;
    gevrStereoApplyHead();
}

static f32 gevrStereoTankTurretTurn(void)
{
    struct coord3d o, d;

    if (gevrStereoShot(GUNRIGHT, NULL, &o, &d))
    {
        mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &d);
        if (d.x * d.x + d.z * d.z > 0.000001f)
        {
            /* bondviewSet3dCoord7F07CEB0: x = -sin(yaw), z = cos(yaw) */
            f32 err = atan2f(-d.x, d.z) - g_TankOrientationAngle - g_TankTurretAngle;
            f32 step = DegToRad1Fact(1) * g_GlobalTimerDelta;

            while (err >= M_PI_F) err -= M_TAU_F;
            while (err < -M_PI_F) err += M_TAU_F;
            if (err > step) err = step;
            if (err < -step) err = -step;
            return err;
        }
    }
    return gevrVrTurnAxis() * DegToRad1Fact(1) * g_GlobalTimerDelta;
}
#endif


vec3d g_ForceBondMoveOffset;

//CODE.bss:8007999C
s32 g_SurroundBondWithExplosionsTicks;
//CODE.bss:800799A0
s32 g_PlayerTickExplodeCreatePosition;
//CODE.bss:800799A4
s32 dword_CODE_bss_800799A4; // unused

//CODE.bss:800799A8
struct coord3d g_TankModelPositionOffset;

//CODE.bss:800799B4
s32 g_TankEngineSfxVolume;

/**
 * Address 0x800799B8.
 * State 0: begin.
 * State 1: Finished sitting down/turning, queue audio.
 * State 2: complete
*/
s32 g_EnterTankAudioState;

/**
 * Address 0x800799BC.
*/
f32 g_TankEnteringSitHeight;

/**
 * Address 0x800799C0.
*/
f32 g_TankEnteringSitHeightRemain;

/**
 * Address 0x800799C4.
*/
f32 g_TankEnterBondHorizAngleDeg;

/**
 * Address 0x800799C8.
*/
f32 g_TankEnterBondVertAngleDeg;

//CODE.bss:800799CC
f32 flt_CODE_bss_800799CC; // unused/padding

//CODE.bss:800799D0
struct coord3d g_EnterTankCoord;

//CODE.bss:800799DC
f32 flt_CODE_bss_800799DC; // unused/padding

//CODE.bss:800799E0
ITEM_IDS starting_weapon[2];

//CODE.bss:800799E8
struct coord3d flt_CODE_bss_800799E8;

//CODE.bss:800799F4
struct PropRecord* dword_CODE_bss_800799F4;

//CODE.bss:800799F8
PadRecord * g_CameraLookAtBondPad;
//CODE.bss:800799FC
CutsceneRecord *gBondViewCutscene;
//CODE.bss:80079A00
f32 flt_CODE_bss_80079A00;
//CODE.bss:80079A04
f32 flt_CODE_bss_80079A04;
//CODE.bss:80079A08
f32 flt_CODE_bss_80079A08;
//CODE.bss:80079A0C
f32 flt_CODE_bss_80079A0C;
//CODE.bss:80079A10
f32 flt_CODE_bss_80079A10;
//CODE.bss:80079A14
s32 dword_CODE_bss_80079A14;
//CODE.bss:80079A18
enum CAMERAMODE dword_CODE_bss_80079A18;
//CODE.bss:80079A1C
s32 dword_CODE_bss_80079A1C;
//CODE.bss:80079A20
s32 mission_timer;

#if defined(VERSION_JP) || defined(VERSION_EU)
//CODE.bss:80079A24
f32 watch_time_0;
#else
//CODE.bss:80079A24
s32 watch_time_0;
#endif

/**
 * Address 80079A28
 * EU .bss 80068508
*/
#ifdef GEVR
/* a row per player (the solo ring uses the first five): online eight slots
 * post here, and rows 5-7 ran into stringbuffer_top, the one top message
 * (user: the host's bots' pickups showed on the host's screen) */
char stringbuffer_lowerleft[BONDVIEW_HUD_MSG_BOTTOM_ROWS][BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH];
#else
char stringbuffer_lowerleft[0x5][BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH];
#endif
char dword_CODE_bss_80079c21[0x04];

#if defined(BUGFIX_R1)
//CODE.bss:80079Cd8
s32 dword_CODE_bss_jp80079Cd8[BONDVIEW_HUD_MSG_BOTTOM_ROWS];
s32 dword_CODE_bss_jp80079CEC[BONDVIEW_HUD_MSG_BOTTOM_ROWS];
#endif

/**
 * Address 80079C28
 * EU .bss 80068738
*/
PadRecord *g_Startpad[0x10];

//CODE.bss:80079C68
s32 startpadcount;
//CODE.bss:80079C6C
s32 dword_CODE_bss_80079C6C;

#if defined(LEFTOVERDEBUG) || defined(VERSION_US)
//CODE.bss:80079C70
/***/
char stringbuffer_top[0x2][BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH];
u16 dword_CODE_bss_80079d9E;
#endif

//CODE.bss:80079DA0
/**
 * EU .bss 80078780
*/
StandTilePoint *dword_CODE_bss_80079DA0;
//CODE.bss:80079DA4
StandTilePoint *dword_CODE_bss_80079DA4;

//CODE.bss:80079DA8
s32 dword_CODE_bss_80079DA8[BSS_80079DA8_LENGTH];

#ifndef VERSION_EU
//CODE.bss:80079DC8
char dword_CODE_bss_80079DC8[0x3C];
#else
char dword_CODE_bss_80079DC8[0x2][BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH];
char dword_CODE_bss_80079EF6[0x3C];
#endif

//CODE.bss:80079E04
f32 g_MpSwirlRotateSpeed;
//CODE.bss:80079E08
f32 g_MpSwirlAngleDegrees;
//CODE.bss:80079E0C
f32 g_MpSwirlForwardSpeed;
//CODE.bss:80079E10
f32 g_MpSwirlDistance;

#define ALIGN64_V3(val) (((val) | 0x3f) ^ 0x3f)

/*
 * The body and head solo play gives Bond on this mission: solo_char_load's
 * choice (the cuff, the folder's Bond, a ROM hack's outfit), moved here
 * unchanged so the speedrun ghost (gevr_ghost.c) wears the same.
 */
void gevrSoloBondBodyHead(s32 *bodyout, s32 *headout)
{
    s32 body = BODY_Formal_Wear;
    s32 head = HEAD_Male_Brosnan_Default;
    s32 helddst;

    if (getPlayerCount() == 1)
    {
        helddst = fileGetBondForCurrentFolder();
        switch (g_CurrentPlayer->bondtype)
        {
            case CUFF_BLUE:
                break;

            case CUFF_BOILER:
                body = BODY_Special_Operations_Uniform;
                break;

            case CUFF_JUNGLE:
                body = BODY_Jungle_Fatigues;
                break;

            case CUFF_SNOW:
                body = BODY_Parka;
                break;

            case CUFF_BROSNAN:
                body = BODY_Brosnan_Tuxedo;
                break;

            case CUFF_CONNERY:
                body = BODY_Brosnan_Tuxedo;
                break;

            case CUFF_DALTON:
                body = BODY_Brosnan_Tuxedo;
                break;

            case CUFF_MOORE:
                body = BODY_Brosnan_Tuxedo;
                break;

            case CUFF_FOLDER:
                switch (helddst)
                {
                    case BOND_BROSNAN:
                        body = BODY_Brosnan_Tuxedo;
                        break;

                    case BOND_CONNERY:
                        body = BODY_Brosnan_Tuxedo;
                        break;

                    case BOND_DALTON:
                        body = BODY_Brosnan_Tuxedo;
                        break;

                    case BOND_MOORE:
                        body = BODY_Brosnan_Tuxedo;
                        break;
                }

                break;
        }

        switch (helddst)
        {
            case BOND_BROSNAN:
                switch (g_CurrentPlayer->bondtype)
                {
                    case CUFF_BLUE:
                        break;

                    case CUFF_BOILER:
                        head = HEAD_Male_Brosnan_Boiler;
                        break;

                    case CUFF_JUNGLE:
                        head = HEAD_Male_Brosnan_Jungle;
                        break;

                    case CUFF_BROSNAN:
                        head = HEAD_Male_Brosnan_Tuxedo;
                        break;

                    case CUFF_CONNERY:
                        head = HEAD_Male_Brosnan_Tuxedo;
                        break;

                    case CUFF_DALTON:
                        head = HEAD_Male_Brosnan_Tuxedo;
                        break;

                    case CUFF_MOORE:
                        head = HEAD_Male_Brosnan_Tuxedo;
                        break;

                    case CUFF_FOLDER:
                        head = HEAD_Male_Brosnan_Tuxedo;
                        break;
                }

                break;

            case BOND_CONNERY:
                head = HEAD_Male_Brosnan_Tuxedo;
                break;

            case BOND_DALTON:
                head = HEAD_Male_Brosnan_Tuxedo;
                break;

            case BOND_MOORE:
                head = HEAD_Male_Brosnan_Tuxedo;
                break;
        }
    }
    else
    {
        head = get_player_mp_char_head(get_cur_playernum());
        body = get_player_mp_char_body(get_cur_playernum());
    }

#ifdef GEVR
    if (getPlayerCount() == 1)
    {
        int gevrBody = 0;
        int gevrHead = 0;

        if (gevrRomBondOutfit((int)g_CurrentPlayer->bondtype, &gevrBody, &gevrHead))
        {
            body = gevrBody;
            head = gevrHead;
        }
    }
#endif

    *bodyout = body;
    *headout = head;
}

void solo_char_load(void)
{
    f32                         yaw;
    ChrRecord                  *self;
    struct texpool              pool;
    ModelFileHeader            *bodyheader;
    ModelFileHeader            *headheader;
    ModelFileHeader            *pitemheader;
    u8                         *weaponbuf0;
    u8                         *weaponbuf1;
    s32                         cursor;
    s32                         size0;
    s32                         size1;
    s32                         helddst;
    /*
     * helddst is an index in the folder branch above and a buffer address
     * here - the original's register reuse. As an s32 the address lost its
     * top half, and something_with_generating_object stored a
     * WeaponObjRecord through it. Keep the address in its own pointer.
     */
    u8                         *helditemdst;
    WeaponObjRecord             weapon;
    struct player             **pp;
    s32                         prop;
    ITEM_IDS                    item;
    s32                         body;
    s32                         head;
    struct ItemModelFileRecord *unusedpitem;
    Model                      *model;

    yaw = bondviewGetPlayerYawRadians();
    if (g_CurrentPlayer->prop->chr == NULL)
    {
        weaponbuf0 = getPlayerWeaponBufferForHand(GUNRIGHT);
        weaponbuf1 = getPlayerWeaponBufferForHand(GUNLEFT);
        cursor     = 0;
        size0      = getSizeBufferWeaponInHand(GUNRIGHT);
        size1      = getSizeBufferWeaponInHand(GUNLEFT);
        weapon     = dummy_08_pp7_obj[0];
        item       = get_item_in_hand_or_watch_menu(GUNRIGHT);
        body       = BODY_Formal_Wear;
        head       = HEAD_Male_Brosnan_Default;
        model      = NULL;
        bodyheader = NULL;

        bondviewDeregisterPlayerRoom(g_CurrentPlayer);

        gevrSoloBondBodyHead(&body, &head);

        if (g_CameraMode == CAMERAMODE_SWIRL)
        {
            item = starting_weapon[GUNRIGHT];
        }

        if (getPlayerCount() == 1 && !g_gevrTpBodyBuild)
        {
            remove_item_in_hand(GUNLEFT);
            remove_item_in_hand(GUNRIGHT);
            texInitPool(&pool, weaponbuf1, size1);
            bodyheader  = get_ptr_itemheader_in_hand(GUNRIGHT);
            *bodyheader = *c_item_entries[body].header;
            load_object_fill_header(bodyheader, (u8 *)c_item_entries[body].filename, weaponbuf0, size0, &pool);
            cursor = get_pc_buffer_remaining_value((u8 *)c_item_entries[body].filename);

            do
            {
                cursor      = ALIGN64_V3(cursor + 0x3f);
                headheader  = (ModelFileHeader *)(weaponbuf0 + cursor);
                cursor      = ALIGN64_V3(cursor + sizeof(ModelFileHeader) + 0x3f);
                *headheader = *c_item_entries[head].header;

                if(1);

                load_object_fill_header(headheader, (u8 *)c_item_entries[head].filename, weaponbuf0 + cursor, size0 - cursor, &pool);
                cursor = ALIGN64_V3(get_pc_buffer_remaining_value((u8 *)c_item_entries[head].filename) + cursor + 0x3f);
                model  = (Model *)(weaponbuf0 + cursor);
                /*
                 * D243 in the reference port. 0xfb is 0xbc + 0x3f - the same
                 * "sizeof(X) + 0x3f then ALIGN64_V3" idiom used for
                 * ModelFileHeader a few lines up, precomputed for the N64's
                 * 32-bit sizeof(Model) of 0xbc. Pointer widening takes
                 * sizeof(Model) to 0x100 here, so the literal under-reserves
                 * and the animdata buffer placed next lands inside this
                 * Model's own tail. Complete the idiom instead.
                 */
                cursor = ALIGN64_V3(cursor + sizeof(Model) + 0x3f);
                modelCalculateRwDataLen(bodyheader);
                modelCalculateRwDataLen(headheader);

                {
                    u32 *animdata;
                    s32  nrec;
                    animdata = (u32 *)(weaponbuf0 + cursor);
                    nrec     = (bodyheader->numRecords + headheader->numRecords) + 0xa;
                    cursor   = ALIGN64_V3(cursor + (nrec << 2) + 0x3f);
                    animInit(model, bodyheader, animdata);
                    model->rwdatalen = nrec;
                }

            } while (FALSE);
        }
        else
        {
            bodyheader = c_item_entries[body].header;

            if (bodyheader->RootNode == NULL)
            {
                fileLoad(bodyheader, c_item_entries[body].filename);
            }
#ifndef VERSION_US
            if (c_item_entries[body].hasHead)
            {
                head       = -1;
                headheader = NULL;
            }
            else
#endif
            {
                headheader = c_item_entries[head].header;

                if (headheader->RootNode == NULL)
                {
                    fileLoad(headheader, c_item_entries[head].filename);
                }
            }
        }

        g_CurrentPlayer->bodyModel = makeonebody(body, head, bodyheader, headheader, 0, model);
        modelSetScale(g_CurrentPlayer->bodyModel, g_CurrentPlayer->bodyModel->scale * 0.97f);
        init_GUARDdata_with_set_values(g_CurrentPlayer->prop, g_CurrentPlayer->bodyModel, &g_CurrentPlayer->prop->pos, yaw, g_CurrentPlayer->prop->stan, NULL);
        pp = &g_CurrentPlayer;
        (*pp)->prop->type = PROP_TYPE_VIEWER;
        self              = (*pp)->prop->chr;
        self->chrflags |= CHRFLAG_INIT;
        setsuboffset((*pp)->bodyModel, &(*pp)->prop->pos);
        setsubroty(g_CurrentPlayer->bodyModel, yaw);
#ifndef VERSION_US
        self->headnum = head;
        self->bodynum = body;
#endif
        prop = getPropForHeldItem(item);

        if (prop >= 0)
        {
            if (getPlayerCount() == 1 && !g_gevrTpBodyBuild)
            {
                helditemdst  = weaponbuf0 + cursor;
                /*
                 * Same shape, and not fixed in the reference: 0xc7 is 0x88 +
                 * 0x3f, the N64's sizeof(WeaponObjRecord). helditemdst above
                 * points here and something_with_generating_object stores a
                 * whole WeaponObjRecord through it, which is 0xa0 on this
                 * target - so the item header loaded at the next cursor
                 * overlapped the record's tail.
                 */
                cursor       = ALIGN64_V3(cursor + sizeof(WeaponObjRecord) + 0x3f);
                pitemheader  = get_ptr_itemheader_in_hand(GUNLEFT);
                *pitemheader = *PitemZ_entries[prop].header;
                load_object_fill_header(pitemheader, (u8 *)PitemZ_entries[prop].filename, weaponbuf0 + cursor, size0 - cursor, &pool);
                get_pc_buffer_remaining_value((u8 *)PitemZ_entries[prop].filename);
                modelCalculateRwDataLen(pitemheader);
            }
            else
            {
                helditemdst = NULL;
                pitemheader = NULL;
            }

            something_with_generating_object(self, prop, item, 0, (WeaponObjRecord *)helditemdst, (ItemModelFileRecord *)pitemheader);
        }

        chrlvMergeKneelToStand(self, 0.0f);
    }
    else
    {
        self = g_CurrentPlayer->prop->chr;

        if (self->model->anim != NULL)
        {
            return;
        }

        self->chrflags |= CHRFLAG_INIT;
        chrlvMergeKneelToStand(self, 0.0f);
        setsuboffset(g_CurrentPlayer->bodyModel, &g_CurrentPlayer->prop->pos);
        setsubroty(g_CurrentPlayer->bodyModel, yaw);
    }
}


/**
 * Address 0x7F07A4A0.
 */
void bondviewRemovePlayerBody(void)
{
    if ((g_CurrentPlayer->prop->chr) && (getPlayerCount() == 1))
    {
        chrpropCleanupForRemoval(g_CurrentPlayer->prop);
        g_CurrentPlayer->prop->chr = NULL;
        g_CurrentPlayer->bodyModel = 0;
        g_bondviewForceDisarm = 1;
        bondviewUpdatePlayerRoom(g_CurrentPlayer);
    }
}

#ifdef GEVR
#include "memp.h"   /* mempGetBankSizeLeft */

/*
 * Online, each player's body is their lobby character (net_core.c
 * s_lobby_state). It is built at the stage load from the round's character;
 * a choice made in the match (the Select Character panel a player who drops
 * in gets, the pause menu's Character row: netLobbySetCharacterSlot) reaches
 * every machine in the lobby state, and each rebuilds that player's body the
 * way third person does (gevr_thirdperson.c), on the player's own tick (boss.c).
 * The choice must hold half a second, so a player stepping through the list
 * does not rebuild a body at each step, and the player must be alive: one who
 * chose while dead takes the new body as they respawn. A body or head not yet
 * loaded this stage loads into the stage heap; with less than half a
 * megabyte left the body waits for the next load instead, as it always did.
 */
void gevrNetBodyFollowsCharacter(void)
{
    static s32 s_want[MAX_PLAYER_COUNT];
    static s32 s_held[MAX_PLAYER_COUNT];
    static s32 s_skipped[MAX_PLAYER_COUNT];
    extern s32 player_char[];
    extern struct MP_selectable_chars mp_chr_setup[];
    extern const s32 gevrMpCharRows;
    struct player *pl = g_CurrentPlayer;
    s32 p = get_cur_playernum();
    s32 chr;
    s32 body;
    s32 head;
    ChrRecord *self;

    if (!netIsActive() || p < 0 || p >= MAX_PLAYER_COUNT || pl == NULL || pl->prop == NULL) return;
    chr = gevrNetSlotChr(p);
    if (chr < 0 || chr >= gevrMpCharRows || chr >= netCharacterCount() || chr == player_char[p])
    {
        s_held[p] = 0;
        s_skipped[p] = 0;
        return;
    }
    if (chr != s_want[p])
    {
        s_want[p] = chr;
        s_held[p] = 0;
        return;
    }
    if (s_held[p] < 30)
    {
        s_held[p] += speedgraphframes;
        return;
    }
    if (pl->bonddead || pl->prop->chr == NULL || pl->bodyModel == NULL || s_skipped[p] == chr + 1) return;

    body = mp_chr_setup[chr].body;
    head = mp_chr_setup[chr].head;
    if ((c_item_entries[body].header->RootNode == NULL
            || (!c_item_entries[body].hasHead && head >= 0 && c_item_entries[head].header->RootNode == NULL))
        && mempGetBankSizeLeft(MEMPOOL_STAGE) < 0x80000)
    {
        s_skipped[p] = chr + 1;   /* chr 0 is a character: 0 means none */
        sysLogPrintf(LOG_WARNING, "mp body: slot %d keeps its body until the next load (stage heap low)", p);
        return;
    }

    chrpropCleanupForRemoval(pl->prop);
    pl->prop->chr = NULL;
    pl->bodyModel = NULL;
    player_char[p] = chr;
    g_playerPlayerData[p].player_perspective_height = get_player_mp_char_height(p);
    solo_char_load();
    self = pl->prop->chr;
    if (self == NULL || pl->bodyModel == NULL)
    {
        sysLogPrintf(LOG_ERROR, "mp body: slot %d has no body for character %d", p, chr);
        return;
    }
    setsuboffset(pl->bodyModel, &pl->prop->pos);
    setsubroty(pl->bodyModel, bondviewGetPlayerYawRadians());
    self->chrflags |= CHRFLAG_INIT;
    self->actiontype = ACT_BONDMULTI;
    self->act_bondmulti.unk2c = NULL;
    sub_GAME_7F09B398(GUNLEFT);   /* solo_char_load hangs the right hand's item */
    bondviewUpdatePlayerRoom(pl);
    sysLogPrintf(LOG_NOTE, "mp body: slot %d is now character %d", p, chr);
}

static s32 gevrCoopIntroActive(void)
{
    return gevrCoopActive() && (g_CameraMode == CAMERAMODE_INTRO
        || g_CameraMode == CAMERAMODE_FADESWIRL || g_CameraMode == CAMERAMODE_SWIRL);
}

/* Co-op keeps its multiplayer body after the solo swirl. Its root animation
 * is only for the camera: reconnect it to the checked gameplay position,
 * including a late join's placement, before movement or prop ticks resume. */
static void gevrCoopFinishIntro(void)
{
    struct player *player = g_CurrentPlayer;
    PropRecord *prop = player->prop;
    ChrRecord *chr = prop->chr;

    if (!gevrCoopActive()) return;
    prop->pos = player->field_488.collision_position;
    prop->stan = player->field_488.current_tile_ptr;
    player->field_488.pos = prop->pos;
    player->field_488.pos3 = prop->pos;
    player->field_488.current_tile_ptr_for_portals = prop->stan;
    player->bondprevpos = prop->pos;
    player->previous_collision_info = player->field_488;
    currentPlayerSetCameraMode(0);
    if (chr && player->bodyModel)
    {
        setsuboffset(player->bodyModel, &prop->pos);
        setsubroty(player->bodyModel, bondviewGetPlayerYawRadians());
        chr->chrflags |= CHRFLAG_INIT;
        chr->actiontype = ACT_BONDMULTI;
        chr->act_bondmulti.unk2c = NULL;
    }
    bondviewUpdatePlayerCollisionBounds();
    bondviewUpdatePlayerRoom(player);
    gevrNotifyTeleport();
    sysLogPrintf(LOG_NOTE, "coop-intro: slot %d gameplay %.1f,%.1f,%.1f tile %p",
        get_cur_playernum(), prop->pos.x, prop->pos.y, prop->pos.z, (void *)prop->stan);
}
#endif


u32 bondviewGetCameraMode(void) {
    return g_CameraMode;
}


s32 pickDeathCameraAngles(PropRecord *prop1, coord3d *pos, PropRecord *prop2, coord3d *collision_pos, StandTile *tile, f32 camera_dist)
{
    s32 found;
    s32 outertries;
    f32 camclearance;
    f32 spD0;
    f32 angle;
    StandTile *spC8;
    coord3d spBC;
    coord3d spB0;
    f32 angleRange;
    f32 frac;
    f32 floorY;
    s32 lineok;
    s32 angletries;

    dword_CODE_bss_800799F4 = prop1;

    found = 0;
    outertries = 0;
    angleRange = M_TAU_F;

    while ((outertries <= 0x80) && (!found))
    {
        camclearance = g_CurrentPlayer->field_488.collision_radius;
        spD0 = 1500.0f + camclearance;

        angle = ((f32) randomGetNext()) * 2.3283064e-10f;
        angle = angle * angleRange;

        angletries = 0;

        while ((angletries < 0x10) && (!found))
        {
            angleRange = M_TAU_F;

            angle += 0.39269909f;

            if (angleRange <= angle)
            {
                angle -= angleRange;
            }

            spBC.x = sinf(angle);
            spBC.y = 0.0f;
            spBC.z = cosf(angle);

            spB0.x = (((f32 *) (&spBC))[0] * spD0) + pos->x;
            spB0.y = pos->y;
            spB0.z = (((f32 *) (&spBC))[2] * spD0) + pos->z;

            stanResetHits();

            spC8 = tile;

            sub_GAME_7F03D058(prop2, 0);

            lineok = stanTestLineUnobstructed(&spC8, collision_pos->x, collision_pos->z, spB0.x, spB0.z, 0x13, 0.0f, 1.0f, 0.0f, 1.0f);

            sub_GAME_7F03D058(prop2, 1);

            if (!lineok)
            {
                chrlvStanPointPointIntersection(collision_pos, &spBC, &spB0);

                {
                    f32 dx = spB0.x - collision_pos->x;
                    f32 dz = spB0.z - collision_pos->z;

                    spD0 = sqrtf((dx * dx) + (dz * dz));
                }
            }

            spD0 -= camclearance;

            if (camera_dist <= spD0)
            {
                frac = 1.0f;

                while ((0.0f < frac) && (!found))
                {
                    f32 sp90;
                    f32 candidateDist;

                    sp90 = spD0 - camera_dist;

                    candidateDist = ((f32) randomGetNext()) * 2.3283064e-10f;
                    candidateDist *= sp90;
                    candidateDist *= frac;
                    candidateDist += camera_dist;

                    flt_CODE_bss_800799E8.x = (spBC.x * candidateDist) + pos->x;
                    flt_CODE_bss_800799E8.y = pos->y;
                    flt_CODE_bss_800799E8.z = (spBC.z * candidateDist) + pos->z;

                    spC8 = tile;

                    sub_GAME_7F03D058(prop2, 0);

                    lineok = stanTestLineUnobstructed(&spC8, collision_pos->x, collision_pos->z, flt_CODE_bss_800799E8.x, flt_CODE_bss_800799E8.z, 0x13, 0.0f, 1.0f, 0.0f, 1.0f);

                    sub_GAME_7F03D058(prop2, 1);

                    if (lineok)
                    {
                        lineok = stanTestVolume(&spC8, flt_CODE_bss_800799E8.x, flt_CODE_bss_800799E8.z, camclearance, 0x1f, 0.0f, 1.0f);

                        if (lineok < 0)
                        {
                            floorY = stanGetPositionYValue(spC8, flt_CODE_bss_800799E8.x, flt_CODE_bss_800799E8.z);

                            flt_CODE_bss_800799E8.y = (floorY + camclearance) + ((((f32) randomGetNext()) * 2.3283064e-10f) * (185.0f - camclearance));

                            candidateDist = flt_CODE_bss_800799E8.y - pos->y;

                            if (((-1000.0f) < candidateDist) && (candidateDist < 1000.0f))
                            {
                                found = 1;
                            }
                        }
                    }

                    frac -= 0.25f;

                    if (pos);
                }
            }

            angletries++;
        }

        angleRange = M_TAU_F;

        outertries++;
    }

    return found;
}


// Address 0x7F07A9B8 NTSC.
void bondviewSetCameraMode(s32 arg0)
{
    s32 padding;
    s32 padding2;

    sysLogPrintf(LOG_NOTE, "intro-mode: %d -> %d timer=%.1f cam=%p replay=%d record=%d", g_CameraMode, arg0, (double)camera_transition_timer, (void *)ptr_random06cam_entry, get_is_ramrom_flag(), get_recording_ramrom_flag());
    gevrTpCameraModeChanging(arg0);   /* the game's own body handling, ours out of the way */
    g_CameraMode = arg0;
    g_CameraAfterCinema = 0;

    if (g_CameraMode == CAMERAMODE_INTRO)
    {
        if ((ptr_random06cam_entry != NULL) && (get_recording_ramrom_flag() == 0) && (get_is_ramrom_flag() == 0))
        {
            camera_transition_timer = 0.0f;
            currentPlayerSetFadeColour(0, 0, 0, 1.0f);
            currentPlayerSetFadeFrac(60.0f, 0.0f);
            fogLoadLevelEnvironment(bossGetStageNum(), 1);
            g_CurrentPlayer->cameratile = NULL;
        }
        else
        {
            bondviewSetCameraMode(CAMERAMODE_SWIRL);
        }
    }
    else if (g_CameraMode == CAMERAMODE_FADESWIRL)
    {
        currentPlayerSetFadeColour(0, 0, 0, 0.0f);
        currentPlayerSetFadeFrac(60.0f, 1.0f);
    }
    else if (g_CameraMode == CAMERAMODE_MP)
    {
        g_MpSwirlRotateSpeed = 0.0f;
        g_MpSwirlAngleDegrees = -90.0f;
        g_MpSwirlForwardSpeed = 0.0f;
        g_MpSwirlDistance = 80.0f;
        fogLoadLevelEnvironment(bossGetStageNum(), 0);
    }
    else if (g_CameraMode == CAMERAMODE_SWIRL)
    {
        struct ModelAnimation *sp38;
        f32 sp78;
        f32 ftemp_3;
        f32 ftemp_1;
        struct ChrRecord *temp_v1;

        camera_fade_active = 0;
        currentPlayerSetFadeColour(0, 0, 0, 1.0f);
        currentPlayerSetFadeFrac(60.0f, 0.0f);
        fogLoadLevelEnvironment(bossGetStageNum(), 0);

        if ((g_IntroSwirl != 0) && (get_recording_ramrom_flag() == 0) && (get_is_ramrom_flag() == 0))
        {
            camera_transition_timer = 0.0f;
            intro_camera_index = CAMERAMODE_INTRO;
            currentPlayerStartChrFade(0.0f, 1.0f);
            solo_char_load();

            // HACK: ptr_animation_table->data regalloc is backwards
            sp38 = (struct ModelAnimation *)((s32)stage_intro_anim_table[g_IntroAnimationIndex].anonymous_0 + (uintptr_t)&ptr_animation_table->data);
            sp78 = stage_intro_anim_table[g_IntroAnimationIndex].anonymous_2;
            ftemp_1 = stage_intro_anim_table[g_IntroAnimationIndex].anonymous_1;
            ftemp_3 = stage_intro_anim_table[g_IntroAnimationIndex].anonymous_3;

            modelSetAnimation(
                g_CurrentPlayer->bodyModel,
                sp38,
                0,
                ftemp_1,
                ftemp_3,
                0.0f);

            if (sp78 > 0.0f)
            {
                modelSetAnimEndFrame(g_CurrentPlayer->bodyModel, sp78);
            }

            temp_v1 = g_CurrentPlayer->prop->chr;
            temp_v1->actiontype = ACT_BONDINTRO;
            temp_v1->sleep = 0;
            g_CurrentPlayer->cameratile = NULL;
        }
        else
        {
#ifdef GEVR
            gevrCoopFinishIntro();
#endif
            bondviewSetCameraMode(CAMERAMODE_FP);
        }
    }
    else if (g_CameraMode == CAMERAMODE_FP)
    {
        if (bossGetStageNum() == LEVELID_CUBA)
        {
            currentPlayerSetFadeColour(0, 0, 0, 1.0f);
            currentPlayerSetFadeFrac(0.0f, 1.0f);
        }
        else if (camera_fade_active != 0)
        {
            currentPlayerSetFadeColour(0, 0, 0, 1.0f);
            currentPlayerSetFadeFrac(60.0f, 0.0f);
        }

#ifdef GEVR
        /* co-op (#94): the solo mission's fog stays */
        if (gevrMpRules())
#else
        if (getPlayerCount() >= 2)
#endif
        {
            fogLoadLevelEnvironment(bossGetStageNum(), 0);
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
        {
            currentPlayerEquipWeaponWrapper(GUNLEFT, starting_weapon[GUNLEFT]);
            currentPlayerEquipWeaponWrapper(GUNRIGHT, starting_weapon[GUNRIGHT]);
#ifdef GEVR
            gevrEquipOnlineLoadout();
#endif
        }

        stop_time_flag = 0;
    }
    else if (g_CameraMode == CAMERAMODE_DEATH_CAM_SP)
    {
        f32 var_f0;
        PropRecord *sp64;
        struct coord3d sp58;
        StandTile *var_v1;
        struct coord3d sp48;
        PropRecord *var_a2;
        struct ChrRecord *temp_v1_2;

        camera_transition_timer = 0.0f;
        intro_camera_index = CAMERAMODE_INTRO;
        currentPlayerSetFadeColour(0, 0, 0, 1.0f);
        currentPlayerSetFadeFrac(60.0f, 0.0f);

        if (g_ExplodeTankOnDeathFlag && (g_PlayerTankProp != NULL))
        {
            // removed
        }
        else
        {
            // This branch restarts Bond's death animation for his death replay
            g_PlayerIsInTank = 0;

            // struct copy
            g_CurrentPlayer->field_488 = g_CurrentPlayer->previous_collision_info;

            g_CurrentPlayer->vv_theta = g_CurrentPlayer->thetadie;
            g_CurrentPlayer->vv_verta = g_CurrentPlayer->vertadie;
            g_CurrentPlayer->prop->pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
            g_CurrentPlayer->prop->pos.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
            g_CurrentPlayer->prop->pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
            g_CurrentPlayer->prop->stan = g_CurrentPlayer->field_488.current_tile_ptr;

            bondviewApplyVertaTheta();
            bondviewMoveAnimationTick(0, 0, 0);
            bondviewUpdatePlayerCollisionPositionFields();
            currentPlayerStartChrFade(0.0f, 1.0f);
            solo_char_load();

            modelSetAnimation(
                g_CurrentPlayer->bodyModel,
                objecthandlerGetModelAnim((Model *) &g_CurrentPlayer->model),
                objecthandlerGetModelGunhand(&g_CurrentPlayer->model),
                0.0f,
                0.5f,
                0.0f);

            temp_v1_2 = g_CurrentPlayer->prop->chr;
            temp_v1_2->actiontype = ACT_BONDDIE;
            temp_v1_2->sleep = 0;
            temp_v1_2->chrflags |= CHRFLAG_INIT;

            setsuboffset(g_CurrentPlayer->bodyModel, &g_CurrentPlayer->prop->pos);
            var_f0 = bondviewGetPlayerYawRadians();
            setsubroty(g_CurrentPlayer->bodyModel, var_f0);
        }

        if (g_ExplodeTankOnDeathFlag && (g_PlayerTankProp != NULL))
        {
            sp64 = g_PlayerTankProp;
            var_f0 = 500.0f; // distance to place the camera
            sp58.f[0] = g_PlayerTankProp->pos.f[0];
            sp58.f[1] = g_PlayerTankProp->pos.f[1];
            sp58.f[2] = g_PlayerTankProp->pos.f[2];
            var_a2 = g_PlayerTankProp;
            sp48.f[0] = g_PlayerTankProp->pos.f[0];
            sp48.f[1] = g_PlayerTankProp->pos.f[1];
            sp48.f[2] = g_PlayerTankProp->pos.f[2];
            var_v1 = g_PlayerTankProp->stan;
        }
        else
        {
            var_f0 = 200.0f; // distance to place the camera
            sp64 = g_CurrentPlayer->prop;
            sp58.f[0] = g_CurrentPlayer->field_3C4;
            sp58.f[1] = g_CurrentPlayer->field_3C8;
            sp58.f[2] = g_CurrentPlayer->field_3CC;
            var_a2 = g_CurrentPlayer->prop;
            sp48.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
            sp48.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
            sp48.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
            var_v1 = g_CurrentPlayer->field_488.current_tile_ptr;
        }

        if (pickDeathCameraAngles(sp64, &sp58, var_a2, &sp48, var_v1, var_f0) != 0)
        {
            if (camera_mode == 0)
            {
#ifdef DEBUG
                osSyncPrintf("mute\n");
#endif

                musicTrack1Play(M_INTROSWOOSH);
                sndSetScalerApplyVolumeAllSfxSlot(0.5f);
            }

            if ((g_ExplodeTankOnDeathFlag != 0) && (g_PlayerTankProp != NULL))
            {
                explosionCreate(g_PlayerTankProp, &g_PlayerTankProp->pos, g_PlayerTankProp->stan, 0xD, 0, get_cur_playernum(), g_PlayerTankProp->rooms, 0);
            }
        }
        else
        {
            // pickDeathCameraAngles has returned 0. This happens when no possible angles were found
            // to place the camera at the requested distance or when the three death replays are finished.
            bossRunTitleStage();
        }
    }
    else if (g_CameraMode == CAMERAMODE_DEATH_CAM_MP)
    {
        currentPlayerSetFadeColour(0, 0, 0, 0.0f);
        currentPlayerSetFadeFrac(60.0f, 1.0f);
    }
    else if (g_CameraMode == CAMERAMODE_POSEND)
    {
        solo_char_load();
        g_CurrentPlayer->cameratile = NULL;
    }
    else if (g_CameraMode == CAMERAMODE_FP_NOINPUT)
    {
        bondviewRemovePlayerBody();
        g_CameraMode = CAMERAMODE_FP;
    }
    else if (g_CameraMode == CAMERAMODE_FADE_TO_TITLE)
    {
        s32 var_s0;

        for (var_s0 = 0; var_s0 < getPlayerCount(); var_s0++)
        {
            set_cur_player(var_s0);
            currentPlayerSetFadeColour(0, 0, 0, 0.0f);
            currentPlayerSetFadeFrac(60.0f, 1.0f);
        }

        set_cur_player(0);
    }
}


void bondviewAdvanceCameraMode(void)
{
    enum CAMERAMODE mode = g_CameraMode;

    g_CameraMode = CAMERAMODE_NONE;
    g_CameraAfterCinema = CAMERAMODE_NONE;

    if (mode == CAMERAMODE_INTRO)
    {
        bondviewSetCameraMode(CAMERAMODE_FADESWIRL);
    }
    else if (mode == CAMERAMODE_FADESWIRL)
    {
        bondviewResetIntroCameraMessageDialogs();
        bondviewSetCameraMode(CAMERAMODE_SWIRL);
    }
    else if (mode != CAMERAMODE_MP)
    {
        if (mode == CAMERAMODE_SWIRL)
        {
            bondviewRemovePlayerBody();
#ifdef GEVR
            gevrCoopFinishIntro();
#endif
            currentPlayerStartChrFade(0.0f, 1.0f); // What's the point of this call?
            bondviewSetCameraMode(CAMERAMODE_FP);
        }
        else if (mode != CAMERAMODE_FP)
        {
            if (mode == CAMERAMODE_DEATH_CAM_SP)
            {
                bondviewSetCameraMode(CAMERAMODE_DEATH_CAM_MP);
            }
            else if (mode == CAMERAMODE_DEATH_CAM_MP)
            {
                camera_mode++;

                if (camera_mode < CAMERAMODE_SWIRL)
                {
                    bondviewSetCameraMode(CAMERAMODE_DEATH_CAM_SP);
                }
            }
        }
    }
}


/**
 * Smoothly interpolate the camera between the points on the intro swirl path.
 */
void bondviewCalcIntroSwirlCamera(s32 index, f32 time, coord3d *pos, coord3d *lookat)
{
    struct SetupIntroSwirl *base;
    struct SetupIntroSwirl *loopbase;
#ifdef GEVR
    /*
     * D189's second instance in the reference notes: the fill loop below
     * starts at i = -1 and writes &pointbuf[i * 3], so it reaches
     * pointbuf[-3], while coord3dCubicSplineInterp reads through
     * pointbuf[9..11]. The declared [10] covers neither end.
     *
     * Keep every existing index by pointing into the middle of a buffer
     * that actually spans [-3 .. 11]. The reference leaves this alone
     * because it builds without a stack protector.
     */
    f32 pointbuf_storage[15];
    f32 *const pointbuf = &pointbuf_storage[3];
#else
    f32 pointbuf[10];
#endif
    struct SetupIntroSwirl *swirl;
    f32 frac;
    f32 *dst;

    base = g_IntroSwirl;
    swirl = base;
    swirl += index;
    frac = 0.0f;

    if (swirl->duration.fval > 0.0f)
    {
        frac = time / swirl->duration.fval;
    }

    {
        struct SetupIntroSwirl *entry;
        union {
            struct SetupIntroSwirl *swirl;
            struct player *player;
        } target;
        s32 i;

        loopbase = base + (u32) index;

        for (i = -1; i < 3; i++)
        {
            entry = loopbase;
            loopbase = base + (u32) index;
            target.swirl = entry + i;
            dst = &pointbuf[i * 3];

            if (i < 0)
            {
                if (target.swirl < base)
                {
                    entry = base;
                }
                else
                {
                    entry = target.swirl;
                }
            }
            else
            {
                while (entry < target.swirl)
                {
                    if (entry[1].bitflags & 1)
                    {
                        break;
                    }

                    entry++;
                }
            }

            if (entry->bitflags & 2)
            {
                target.player = g_CurrentPlayer;
                dst[3] = (entry->offsetfromBond[2].fval * target.player->field_488.theta_transform.f[0])
                    + (entry->offsetfromBond[0].fval * target.player->field_488.theta_transform.f[2]);
                dst[4] = entry->offsetfromBond[1].fval;
                dst[5] = (entry->offsetfromBond[2].fval * target.player->field_488.theta_transform.f[2])
                    - (entry->offsetfromBond[0].fval * target.player->field_488.theta_transform.f[0]);
            }
            else
            {
                dst[3] = entry->offsetfromBond[0].fval;
                dst[4] = entry->offsetfromBond[1].fval;
                dst[5] = entry->offsetfromBond[2].fval;
            }
        }
    }

    {
        f32 scale;

        base = swirl;
        scale = base->scale.fval;
        base = (void *)(index << 5);

        coord3dCubicSplineInterp((coord3d *) &pointbuf[0], (coord3d *) &pointbuf[3], (coord3d *) &pointbuf[6], (coord3d *) &pointbuf[9], frac, scale, pos);

        pos->x += g_CurrentPlayer->field_3C4;
        pos->y += g_CurrentPlayer->field_3C8;
        pos->z += g_CurrentPlayer->field_3CC;

        lookat->x = g_CurrentPlayer->field_3C4;
        lookat->y = g_CurrentPlayer->field_3C8;
        lookat->z = g_CurrentPlayer->field_3CC;

#ifdef GEVR
        /*
         * (u32) on both halves truncates the swirl table's address. Also
         * unfixed in the reference, whose RDRAM pool sits low enough that a
         * 32-bit round trip survives; these are real heap pointers here.
         * base is a byte offset of index << 5, and SetupIntroSwirl is all
         * scalars - 32 bytes on both targets - so only the base changes.
         */
        swirl = (void *)((u8 *) g_IntroSwirl + (uintptr_t) base);
#else
        swirl = (void *)(((u32) g_IntroSwirl) + (u32) base);
#endif

        if (!(swirl->bitflags & 4))
        {
            if (!(swirl[1].bitflags & 4))
            {
                scale = 1.0f;
            }
            else
            {
                scale = 1.0f - frac;
            }
        }
        else if (swirl[1].bitflags & 4)
        {
            scale = 0.0f;
        }
        else
        {
            scale = frac;
        }

        lookat->x += (g_CurrentPlayer->field_488.applied_view.x * 40.0f) * scale;
        lookat->y += (g_CurrentPlayer->field_488.applied_view.y * 40.0f) * scale;
        lookat->z += (g_CurrentPlayer->field_488.applied_view.z * 40.0f) * scale;
    }
}


/*
 * The mission's last scene, a press: the screen fades to black, and the stage ends
 * once it is (AI_TriggerFadeAndExitLevelOnButtonPress set stop_time_flag). The current
 * player's fade. Online co-op (#379), the host runs it for a teammate's press too
 * (net_coop.c NET_COOP_EVENT_SKIP).
 */
void bondviewOutroFadeOut(void)
{
    stop_time_flag = 2;

    if (currentPlayerIsFadeComplete())
    {
        if (g_CurrentPlayer->colourscreenfrac == 0.0f)
        {
            currentPlayerSetFadeColour(0, 0, 0, 0.0f);
            currentPlayerSetFadeFrac(60.0f, 1.0f);
        }
    }
    else
    {
        if (g_CurrentPlayer->colourfadefracnew == 0.0f)
        {
            currentPlayerSetFadeFrac(g_CurrentPlayer->colourfadetime60, 1.0f);
        }
    }
}


/**
 * US address 7F07B56C.
 * JP address 7F07BB8C.
 * EU address 7F07B604.
*/
#ifdef GEVR
/*
 * Co-op (#94): the host's scripted cutscenes on every headset (net_coop.c).
 * The host runs the level's scripts, so its camera, fades and "Bond has no
 * control" are the cutscene's; another headset watches it through the host's
 * camera, its own player standing and the other players' copies out of the
 * shot. AI_CameraLookAtBondFromPad keeps a pointer to its pad; chrai.c keeps
 * the pad's number here for the others.
 */
s32 g_gevrCameraLookAtBondPadNum = -1;
static s32 s_gevrCinemaOn[MAX_PLAYER_COUNT];      /* per local seat: following the host's cutscene */

/* the seat whose view is being made now follows the host's cutscene */
static s32 gevrCinemaFollowing(void)
{
    s32 cur = get_cur_playernum();
    return cur >= 0 && cur < MAX_PLAYER_COUNT && s_gevrCinemaOn[cur];
}

/* The host: the cutscene its player sees, NET_COOP_CINEMA_* (0 none) */
int gevrCoopCinemaCollect(float *pos, float *pos2, int *pad, unsigned char *rgb, float *frac)
{
    s32 slot = netGetLocalSlot();
    struct player *pl = (slot >= 0 && slot < 4) ? g_playerPointers[slot] : NULL;
    s32 flags = 0;
    s32 i;

    if (pl == NULL || !gevrCoopActive())
    {
        return 0;
    }
    /* #379 (a teammate's black, unskippable outro): what the host shows, once a second */
    if ((stop_time_flag != 0 || g_CameraMode == CAMERAMODE_POSEND || !is_timer_active) && g_GlobalTimer % 60 == 0)
    {
        sysLogPrintf(LOG_NOTE, "coop: host view: camera mode %d, fade %.2f (rgb %d %d %d), timer %s, stop_time_flag %d, pad %d",
                     (s32)g_CameraMode, pl->colourscreenfrac, (s32)pl->colourscreenred, (s32)pl->colourscreengreen,
                     (s32)pl->colourscreenblue, is_timer_active ? "on" : "off", stop_time_flag,
                     g_CameraLookAtBondPad != NULL ? g_gevrCameraLookAtBondPadNum
                     : gBondViewCutscene != NULL ? (s32)gBondViewCutscene->pad : (s32)dword_CODE_bss_80079A14);
    }
    if (g_CameraMode == CAMERAMODE_POSEND)
    {
        flags = NET_COOP_CINEMA_NOCONTROL | NET_COOP_CINEMA_CAMERA;
    }
    else if (!is_timer_active && (g_CameraMode == CAMERAMODE_FP || g_CameraMode == CAMERAMODE_NONE))
    {
        flags = NET_COOP_CINEMA_NOCONTROL;
    }
    if (!flags)
    {
        return 0;
    }
    for (i = 0; i < 3; i++)
    {
        pos[i] = pl->pos.f[i];
        pos2[i] = pl->pos2.f[i];
    }
    *pad = -1;
    if (flags & NET_COOP_CINEMA_CAMERA)
    {
        if (g_CameraLookAtBondPad != NULL)
        {
            *pad = g_gevrCameraLookAtBondPadNum;
        }
        else if (gBondViewCutscene != NULL)
        {
            *pad = gBondViewCutscene->pad;
        }
        else
        {
            *pad = dword_CODE_bss_80079A14;
        }
    }
    rgb[0] = (u8)pl->colourscreenred;
    rgb[1] = (u8)pl->colourscreengreen;
    rgb[2] = (u8)pl->colourscreenblue;
    *frac = pl->colourscreenfrac;
    return flags;
}

/* A new stage: no cutscene of the last one carries over */
void gevrCoopCinemaReset(void)
{
    s32 i;
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        s_gevrCinemaOn[i] = FALSE;
    }
}

/* A teammate's machine, each local player's tick: follow the host's cutscene */
void gevrCoopCinemaTick(void)
{
    extern int gevrNetSlotIsLocalHuman(int slot);
    f32 pos[3] = { 0, 0, 0 };
    f32 pos2[3];
    f32 frac = 0.0f;
    s32 pad = -1;
    u8 rgb[3];
    s32 flags;
    s32 cur = get_cur_playernum();

    if (!gevrCoopPuppets() || cur < 0 || cur >= MAX_PLAYER_COUNT || !gevrNetSlotIsLocalHuman(cur))
    {
        return;
    }
    flags = netCoopCinemaState(pos, pos2, &pad, rgb, &frac);
    if ((flags || s_gevrCinemaOn[cur]) && (!flags != !s_gevrCinemaOn[cur] || g_GlobalTimer % 60 == 0))
    {
        /* #379 (a black, unskippable outro): what this seat shows while it follows the host */
        StandTile *gevrTile = g_CurrentPlayer->cameratile;
        sysLogPrintf(LOG_NOTE, "coop: seat %d cutscene %s: flags %d, camera mode %d, fade %.2f (host's %.2f), "
                     "eye %.0f %.0f %.0f, pad %d, camera tile room %d",
                     cur, flags ? (s_gevrCinemaOn[cur] ? "on" : "starts") : "ends", flags, (s32)g_CameraMode,
                     g_CurrentPlayer->colourscreenfrac, frac, pos[0], pos[1], pos[2], pad,
                     gevrTile != NULL ? (s32)gevrTile->room : -1);
    }
    if (flags)
    {
        if (!s_gevrCinemaOn[cur])
        {
            /* as AI_BondDisableControl: no control, no sight or ammo */
            s_gevrCinemaOn[cur] = TRUE;
            is_timer_active = FALSE;
            gunSetSightVisible(GUNSIGHTREASON_NOCONTROL, FALSE);
            gunSetGunAmmoVisible(GUNAMMOREASON_NOCONTROL, FALSE);
        }
        if ((flags & NET_COOP_CINEMA_CAMERA) && (g_CameraMode == CAMERAMODE_FP || g_CameraMode == CAMERAMODE_NONE))
        {
            /* not bondviewSetCameraMode: this headset's Bond takes no part */
            g_CameraMode = CAMERAMODE_POSEND;
            g_CurrentPlayer->cameratile = NULL;
        }
        else if (!(flags & NET_COOP_CINEMA_CAMERA) && g_CameraMode == CAMERAMODE_POSEND)
        {
            bondviewSetCameraMode(CAMERAMODE_FP_NOINPUT);
        }
        /*
         * The host's fade, eased over a few ticks between its packets; only
         * when it differs, so a fade of this headset's own (its intro's) can
         * finish, and only once this player is in the mission's own camera.
         */
        if ((g_CameraMode == CAMERAMODE_FP || g_CameraMode == CAMERAMODE_NONE || g_CameraMode == CAMERAMODE_POSEND)
            && (frac != g_CurrentPlayer->colourscreenfrac || rgb[0] != g_CurrentPlayer->colourscreenred
                || rgb[1] != g_CurrentPlayer->colourscreengreen || rgb[2] != g_CurrentPlayer->colourscreenblue))
        {
            currentPlayerAdjustFade(4.0f, rgb[0], rgb[1], rgb[2], frac);
        }
    }
    else if (s_gevrCinemaOn[cur])
    {
        /* as AI_BondEnableControl and AI_CameraReturnToBond */
        s_gevrCinemaOn[cur] = FALSE;
        is_timer_active = TRUE;
        gunSetSightVisible(GUNSIGHTREASON_NOCONTROL, TRUE);
        gunSetGunAmmoVisible(GUNAMMOREASON_NOCONTROL, TRUE);
        if (g_CameraMode == CAMERAMODE_POSEND)
        {
            bondviewSetCameraMode(CAMERAMODE_FP_NOINPUT);
        }
        if (g_CurrentPlayer->colourscreenfrac > 0.0f)
        {
            currentPlayerAdjustFade(15.0f, 0, 0, 0, 0.0f);
        }
    }
}

/* The cutscene camera on a teammate's headset: the host's eye and target, placed by the host's pad */
int gevrCoopCinemaCamera(float *pos, float *pos2, void **stan, float *arg6)
{
    f32 eye[3];
    f32 target[3];
    f32 frac;
    s32 pad;
    u8 rgb[3];
    s32 i;

    if (!gevrCinemaFollowing() || !(netCoopCinemaState(eye, target, &pad, rgb, &frac) & NET_COOP_CINEMA_CAMERA))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        pos[i] = eye[i];
        pos2[i] = target[i];
    }
    if (pad >= 0)
    {
        void *p;
        struct PadRecord *setupPad;

        if (isNotBoundPad(pad))
        {
            p = &g_CurrentSetup.pads[pad];
        }
        else
        {
            p = &g_CurrentSetup.boundpads[getBoundPadNum(pad)];
        }
        setupPad = p;
        *stan = setupPad->stan;
        arg6[0] = setupPad->pos.f[0];
        arg6[1] = setupPad->pos.f[1];
        arg6[2] = setupPad->pos.f[2];
    }
    else
    {
        *stan = g_CurrentPlayer->field_488.current_tile_ptr;
        arg6[0] = g_CurrentPlayer->field_488.collision_position.f[0];
        arg6[1] = g_CurrentPlayer->field_488.collision_position.f[1];
        arg6[2] = g_CurrentPlayer->field_488.collision_position.f[2];
    }
    return TRUE;
}

/* Another player's copy, out of a cutscene's shot: on the host every teammate; elsewhere all but the host's Bond */
int gevrCoopCinemaHides(int player)
{
    extern int netGetHostSlot(void);

    if (!gevrCoopActive() || g_CameraMode != CAMERAMODE_POSEND)
    {
        return FALSE;
    }
    if (gevrCoopIsHost())
    {
        return TRUE;
    }
    return gevrCinemaFollowing() && player != netGetHostSlot();
}
#endif

void bondviewFrozenCameraTick(u16 buttons, u16 oldbuttons, struct coord3d *pos, struct coord3d *pos2, struct coord3d *offset, StandTile **stan, struct coord3d *arg6)
{
    s32 i;
    f32 sp38;
    s32 i2;
    f32 sp30 = 0.0f;
    s32 padding2;
    f32 zero = 0.0f;
    void *p;
    struct PadRecord *setupPad;
#ifdef GEVR
    /*
     * Co-op (#94): the intro's clock is one for the mission (g_CameraMode,
     * camera_transition_timer), and every slot ticks on every headset: only
     * this headset's own player runs it, reads its skips and shows its
     * captions. The other copies still take the camera's place each frame.
     */
    s32 introdriver = !gevrCoopActive() || get_cur_playernum() == netGetLocalSlot();
#else
    s32 introdriver = TRUE;
#endif

    if ((g_CameraMode == CAMERAMODE_INTRO) || (g_CameraMode == CAMERAMODE_FADESWIRL))
    {
        if (!introdriver)
        {
            /* another player's copy: the camera's place only (below) */
        }
        else if (g_CameraMode == CAMERAMODE_INTRO)
        {
            /* The new player starts with no previous buttons. Sample the first
             * intro frame so a held menu-selection trigger is not a new skip. */
            if (camera_transition_timer == 0.0f)
            {
                oldbuttons = buttons;
            }
            if ((camera_transition_timer < 120.0f) && ((camera_transition_timer + g_GlobalTimerDelta) >= 120.0f))
            {
#if defined(VERSION_US) && !defined(BUGFIX_R1)
                setFontTables(ptrFontZurichBoldChars, ptrFontZurichBold);
                hudmsgBottomShow(ptr_random06cam_entry->lang1c.lang_ptr);
#else
                hudmsgBottomShow(ptr_random06cam_entry->lang1c.lang_ptr, ptrFontZurichBoldChars, ptrFontZurichBold);
                sysLogPrintf(LOG_NOTE, "caption: first=%s queued=%d timer=%d hidden=%d", ptr_random06cam_entry->lang1c.lang_ptr, display_statusbar, g_CurrentPlayer->bondmesscnt, g_CurrentPlayer->hudmessoff);
#endif
            }

            if (ptr_random06cam_entry->lang20.lang_ptr != NULL)
            {
                if ((camera_transition_timer < 300.0f) && ((camera_transition_timer + g_GlobalTimerDelta) >= 300.0f))
                {
#if defined(VERSION_US) && !defined(BUGFIX_R1)
                    hudmsgBottomShow(ptr_random06cam_entry->lang20.lang_ptr);
#else
                    hudmsgBottomShow(ptr_random06cam_entry->lang20.lang_ptr, ptrFontZurichBoldChars, ptrFontZurichBold);
                    sysLogPrintf(LOG_NOTE, "caption: second=%s queued=%d timer=%d hidden=%d", ptr_random06cam_entry->lang20.lang_ptr, display_statusbar, g_CurrentPlayer->bondmesscnt, g_CurrentPlayer->hudmessoff);
#endif
                }

                if (camera_transition_timer > 480.0f)
                {
                    g_CameraAfterCinema = CAMERAMODE_INTRO;
                }
            }
            else if (camera_transition_timer > 300.0f)
            {
                g_CameraAfterCinema = CAMERAMODE_INTRO;
            }

            camera_transition_timer += g_GlobalTimerDelta;

            if ((lvlGetControlsLockedFlag() == 0)
                && (buttons & ~oldbuttons & (CONT_A | B_BUTTON | Z_TRIG | START_BUTTON | CONT_R | CONT_L)))
            {
                sysLogPrintf(LOG_NOTE, "intro-skip: timer=%.1f buttons=%04x previous=%04x", (double)camera_transition_timer, buttons, oldbuttons);
                g_CameraAfterCinema = CAMERAMODE_INTRO;
            }
        }
        else if (g_CurrentPlayer->colourfadetimemax60 < 0.0f)
        {
            g_CameraAfterCinema = CAMERAMODE_INTRO;
        }

        pos->f[0] = ptr_random06cam_entry->unk04.fval;
        pos->f[1] = ptr_random06cam_entry->unk08.fval;
        pos->f[2] = ptr_random06cam_entry->unk0C.fval;

        pos2->f[0] = pos->f[0] + (cosf(ptr_random06cam_entry->unk14.fval) * sinf(ptr_random06cam_entry->unk10.fval));
        pos2->f[1] = pos->f[1] + sinf(ptr_random06cam_entry->unk14.fval);
        pos2->f[2] = pos->f[2] - (cosf(ptr_random06cam_entry->unk14.fval) * cosf(ptr_random06cam_entry->unk10.fval));

        p = &g_CurrentSetup.pads[ptr_random06cam_entry->unk18];
        setupPad = p;
        *stan = setupPad->stan;

        arg6->f[0] = setupPad->pos.f[0];
        arg6->f[1] = setupPad->pos.f[1];
        arg6->f[2] = setupPad->pos.f[2];
    }
    else if (g_CameraMode == CAMERAMODE_MP)
    {
        /**
        * CAMERAMODE_MP: Perfect Dark method playerTickMpSwirl
        */
        if (get_player_position_in_shuffled(get_cur_playernum()) == 0)
        {
            for (i2=0; i2<g_ClockTimer; i2++)
            {
                if (g_MpSwirlAngleDegrees < 179.5f)
                {
                    if (g_MpSwirlAngleDegrees < -20.0f)
                    {
                        g_MpSwirlRotateSpeed += 0.1f;
                    }

                    if (g_MpSwirlAngleDegrees > 110.0f)
                    {
                        g_MpSwirlRotateSpeed -= 0.1f;
                    }

                    g_MpSwirlAngleDegrees += g_MpSwirlRotateSpeed;
                }
#if defined(VERSION_EU)
                if (g_MpSwirlAngleDegrees >= 179.5f)
#else
                else
#endif
                {
                    g_MpSwirlAngleDegrees = 180.0f;
                }

                if (g_MpSwirlAngleDegrees > 80.0f)
                {
                    if (g_MpSwirlDistance > 60.0f)
                    {
                        g_MpSwirlForwardSpeed -= 0.1f;
                    }
                    else
                    {
                        g_MpSwirlForwardSpeed += 0.015f;
                    }

                    g_MpSwirlDistance += g_MpSwirlForwardSpeed;

                    if (g_MpSwirlDistance < 1.0f)
                    {
                        g_MpSwirlDistance = 1.0f;
                    }
                }
            }
        }

        sp38 = ((g_MpSwirlAngleDegrees - g_CurrentPlayer->vv_theta) * M_PI_F) / 180.0f;

        pos->f[0] = g_CurrentPlayer->field_488.pos.f[0] + (sinf(sp38) * g_MpSwirlDistance);
        pos->f[1] = g_CurrentPlayer->field_488.pos.f[1] + (g_MpSwirlDistance * 0.08f);
        pos->f[2] = g_CurrentPlayer->field_488.pos.f[2] + (cosf(sp38) * g_MpSwirlDistance);

        pos2->f[0] = g_CurrentPlayer->field_488.pos.f[0];
        pos2->f[1] = g_CurrentPlayer->field_488.pos.f[1];
        pos2->f[2] = g_CurrentPlayer->field_488.pos.f[2];

        *stan = g_CurrentPlayer->prop->stan;

        arg6->f[0] = g_CurrentPlayer->field_488.pos.f[0];
        arg6->f[1] = g_CurrentPlayer->field_488.pos.f[1] + (g_MpSwirlDistance * 0.08f);
        arg6->f[2] = g_CurrentPlayer->field_488.pos.f[2];

#if defined(VERSION_EU)
        if (((get_player_position_in_shuffled(get_cur_playernum()) + 1) == getPlayerCount()) && (g_MpSwirlDistance < 5.0f))
        {
            g_CameraAfterCinema = CAMERAMODE_INTRO;
        }
#else
        if (g_MpSwirlDistance < 5.0f)
        {
            g_CameraAfterCinema = CAMERAMODE_INTRO;
        }
#endif
    }
    else if (g_CameraMode == CAMERAMODE_SWIRL)
    {
        if (introdriver)
        {
        camera_transition_timer += g_GlobalTimerDelta;
        }

        while (introdriver && g_IntroSwirl[intro_camera_index].unk18.fval <= camera_transition_timer)
        {
            if (!(g_IntroSwirl[intro_camera_index + 3].unk04 & 1))
            {
                camera_transition_timer -= g_IntroSwirl[intro_camera_index].unk18.fval;
                intro_camera_index++;
            }
            else
            {
                camera_transition_timer = g_IntroSwirl[intro_camera_index].unk18.fval;
                g_CameraAfterCinema = CAMERAMODE_INTRO;
                break;
            }
        }

        sp30 += (g_IntroSwirl[intro_camera_index].unk18.fval - camera_transition_timer);

        for (i = intro_camera_index + 1; !(g_IntroSwirl[i+2].unk04 & 1); i++)
        {
            sp30 += g_IntroSwirl[i].unk18.fval;
        }

        // Fade player body from opaque to transparent just before the player takes control.
        if (introdriver && (sp30 < 30.0f) && ((sp30 + g_GlobalTimerDelta) >= 30.0f))
        {
            currentPlayerStartChrFade(30.0f, 0.0f);
        }

        if (introdriver && camera_fade_active != 0)
        {
            if (currentPlayerIsFadeComplete() != 0)
            {
                g_CameraAfterCinema = CAMERAMODE_INTRO;
            }
        }

        if (introdriver && (sp30 > 60.0f) && (camera_fade_active == 0))
        {
            if ((lvlGetControlsLockedFlag() == 0)
                && (buttons & ~oldbuttons & (A_BUTTON | B_BUTTON | Z_TRIG | START_BUTTON | L_TRIG | R_TRIG)))
            {
                camera_fade_active = 1;
                currentPlayerSetFadeColour(0, 0, 0, g_CurrentPlayer->colourscreenfrac);

                if (currentPlayerIsFadeComplete() != 0)
                {
                    currentPlayerSetFadeFrac(60.0f, 1.0f);
                }
                else
                {
                    currentPlayerSetFadeFrac(g_CurrentPlayer->colourfadetime60, 1.0f);
                }
            }
        }

        bondviewCalcIntroSwirlCamera(intro_camera_index, camera_transition_timer, pos, pos2);

        if (g_IntroSwirl[intro_camera_index].unk1C >= 0)
        {
            p = &g_CurrentSetup.pads[g_IntroSwirl[intro_camera_index].unk1C];
            setupPad = p;
            *stan = setupPad->stan;

            arg6->f[0] = setupPad->pos.f[0];
            arg6->f[1] = setupPad->pos.f[1];
            arg6->f[2] = setupPad->pos.f[2];
        }
        else
        {
            *stan = g_CurrentPlayer->field_488.current_tile_ptr;
            arg6->f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
            arg6->f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
            arg6->f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
        }
    }
    else if ((g_CameraMode == CAMERAMODE_DEATH_CAM_SP) || (g_CameraMode == CAMERAMODE_DEATH_CAM_MP))
    {
        if (g_CameraMode == CAMERAMODE_DEATH_CAM_SP)
        {
            camera_transition_timer += g_GlobalTimerDelta;

            if (g_CurrentPlayer->bodyModel != NULL)
            {
                if (modelGetAnimFrame((Model *) g_CurrentPlayer->bodyModel)
                    >= modelGetAnimEndFrame((Model *) g_CurrentPlayer->bodyModel))
                {
                    g_CameraAfterCinema = CAMERAMODE_INTRO;
                }
            }
            else if (camera_transition_timer >= 180.0f)
            {
                g_CameraAfterCinema = CAMERAMODE_INTRO;
            }

            if ((buttons & ~oldbuttons & (CONT_A | B_BUTTON | Z_TRIG | START_BUTTON))
                && (g_CurrentPlayer->bonddead)
                && (g_CurrentPlayer->redbloodfinished)
                && (g_CurrentPlayer->deathanimfinished))
            {
                g_CameraAfterCinema = CAMERAMODE_INTRO;
                camera_mode = CAMERAMODE_FADESWIRL;
            }
        }
        else if (g_CameraMode == CAMERAMODE_DEATH_CAM_MP)
        {
            camera_transition_timer += g_GlobalTimerDelta;

            if (g_CurrentPlayer->colourfadetimemax60 < 0.0f)
            {
                g_CameraAfterCinema = CAMERAMODE_INTRO;
            }

            if ((buttons & ~oldbuttons & (CONT_A | B_BUTTON | Z_TRIG | START_BUTTON))
                && (g_CurrentPlayer->bonddead)
                && (g_CurrentPlayer->redbloodfinished)
                && (g_CurrentPlayer->deathanimfinished))
            {
                camera_mode = CAMERAMODE_FADESWIRL;
            }
        }

        pos->f[0] = flt_CODE_bss_800799E8.f[0];
        pos->f[1] = flt_CODE_bss_800799E8.f[1];
        pos->f[2] = flt_CODE_bss_800799E8.f[2];

        if (dword_CODE_bss_800799F4 == g_CurrentPlayer->prop)
        {
            pos2->f[0] = g_CurrentPlayer->field_3C4;
            pos2->f[1] = g_CurrentPlayer->field_3C8;
            pos2->f[2] = g_CurrentPlayer->field_3CC;
        }
        else
        {
            pos2->f[0] = dword_CODE_bss_800799F4->pos.f[0];
            pos2->f[1] = dword_CODE_bss_800799F4->pos.f[1];
            pos2->f[2] = dword_CODE_bss_800799F4->pos.f[2];
        }

        *stan = g_CurrentPlayer->field_488.current_tile_ptr;

        arg6->f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
        arg6->f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
        arg6->f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
    }
    else if (g_CameraMode == CAMERAMODE_POSEND)
    {
#ifdef GEVR
        /* co-op (#94): a teammate's headset sees the host's cutscene through the host's camera */
        if (gevrCoopCinemaCamera(pos->f, pos2->f, (void **)stan, arg6->f))
        {
            return;
        }
#endif
        if (g_CameraLookAtBondPad != NULL)
        {
            pos->f[0] = g_CameraLookAtBondPad->pos.f[0];
            pos->f[1] = g_CameraLookAtBondPad->pos.f[1];
            pos->f[2] = g_CameraLookAtBondPad->pos.f[2];

            pos2->f[0] = g_CurrentPlayer->field_3C4;
            pos2->f[1] = g_CurrentPlayer->field_3C8;
            pos2->f[2] = g_CurrentPlayer->field_3CC;

            *stan = g_CameraLookAtBondPad->stan;

            arg6->f[0] = g_CameraLookAtBondPad->pos.f[0];
            arg6->f[1] = g_CameraLookAtBondPad->pos.f[1];
            arg6->f[2] = g_CameraLookAtBondPad->pos.f[2];

            return;
        }

        if (gBondViewCutscene != NULL)
        {
            if (isNotBoundPad(gBondViewCutscene->pad))
            {
                p = &g_CurrentSetup.pads[gBondViewCutscene->pad];
            }
            else
            {
                p = &g_CurrentSetup.boundpads[getBoundPadNum(gBondViewCutscene->pad)];
            }

            pos->f[0] = gBondViewCutscene->pos.f[0];
            pos->f[1] = gBondViewCutscene->pos.f[1];
            pos->f[2] = gBondViewCutscene->pos.f[2];

            setupPad = p;
            *stan = setupPad->stan;

            arg6->f[0] = setupPad->pos.f[0];
            arg6->f[1] = setupPad->pos.f[1];
            arg6->f[2] = setupPad->pos.f[2];

            if (dword_CODE_bss_80079A18 == CAMERAMODE_INTRO)
            {
                pos2->f[0] = g_CurrentPlayer->field_3C4;
                pos2->f[1] = g_CurrentPlayer->field_3C8;
                pos2->f[2] = g_CurrentPlayer->field_3CC;
            }
            else
            {
                pos2->f[0] = pos->f[0] + (cosf(gBondViewCutscene->verta) * sinf(gBondViewCutscene->theta));
                pos2->f[1] = pos->f[1] + sinf(gBondViewCutscene->verta);
                pos2->f[2] = pos->f[2] - (cosf(gBondViewCutscene->verta) * cosf(gBondViewCutscene->theta));
            }

            return;
        }

        if (isNotBoundPad(dword_CODE_bss_80079A14))
        {
            setupPad = &g_CurrentSetup.pads[dword_CODE_bss_80079A14];
        }
        else
        {
            setupPad = (struct PadRecord*)&g_CurrentSetup.boundpads[getBoundPadNum(dword_CODE_bss_80079A14)];
        }

        *stan = setupPad->stan;

        arg6->f[0] = setupPad->pos.f[0];
        arg6->f[1] = setupPad->pos.f[1];
        arg6->f[2] = setupPad->pos.f[2];

        pos2->f[0] = setupPad->pos.f[0] + cosf(flt_CODE_bss_80079A00) * 0.0f;
        pos2->f[1] = setupPad->pos.f[1] + flt_CODE_bss_80079A10;
        pos2->f[2] = setupPad->pos.f[2] + sinf(flt_CODE_bss_80079A00) * 0.0f;

        pos->f[0] = setupPad->pos.f[0] + (sinf(flt_CODE_bss_80079A00) * flt_CODE_bss_80079A08) + cosf(flt_CODE_bss_80079A00) * 0.0f;
        pos->f[1] = setupPad->pos.f[1] + flt_CODE_bss_80079A10 + flt_CODE_bss_80079A0C;
        pos->f[2] = setupPad->pos.f[2] + (cosf(flt_CODE_bss_80079A00) * flt_CODE_bss_80079A08) + sinf(flt_CODE_bss_80079A00) * 0.0f;

        flt_CODE_bss_80079A00 += flt_CODE_bss_80079A04 * g_GlobalTimerDelta;

        while (flt_CODE_bss_80079A00 >= M_TAU_F)
        {
            flt_CODE_bss_80079A00 -= M_TAU_F;
        }

        while (flt_CODE_bss_80079A00 < 0.0f)
        {
            flt_CODE_bss_80079A00 += M_TAU_F;
        }
    }
}


//begin bondmove.c per pd

void sub_GAME_7F07C540(s32 arg0)
{
    g_CurrentPlayer->field_42c = arg0;
}


void currentPlayerSetLookAheadSetting(bool enabled)
{
    g_CurrentPlayer->automovecentreenabled = enabled;
}


/**
 * Unreferenced
 */
bool currentPlayerGetLookAheadSetting(void)
{
    return g_CurrentPlayer->automovecentreenabled;
}


void currentPlayerSetYAutoAimEnabled(bool enabled)
{
  g_CurrentPlayer->autoyaimenabled = enabled;
}


/**
 * Address 0x7F07C580.
 */
bool currentPlayerGetYAutoAimEnabled(void)
{
#ifdef GEVR
    /* a bot aims with Perfect Dark's aim error alone (gevr_bot.c), as a simulant does */
    if (gevrNetSlotIsBot(get_cur_playernum()))
    {
        return FALSE;
    }
#endif
#ifdef GEVR
    /* co-op plays solo's rules (#379): the player's own Auto-aim option, not the
     * deathmatch aim table (on by default) that every online game took */
    if (gevrSoloRules())
#else
    if (getPlayerCount() == 1)
#endif
    {
        return g_CurrentPlayer->autoyaimenabled;
    }

    return (bool) g_playerPerm->autoaim;
}


bool currentPlayerGetYAutoAimEnabledRedirect(void)
{
    return currentPlayerGetYAutoAimEnabled();
}


bool currentPlayerGetIsAiming(void)
{
  return g_CurrentPlayer->insightaimmode;
}


/**
 * Updates autoyaimtime60 by g_ClockTimer.
 * Will update player->autoaimy if new autoyaimtime60 < 0 or autoaim_target != g_CurrentPlayer->autoaim_target_y.
 *
 * Address 0x7F07C5F0.
 */
void bondviewUpdateYAutoAimTime(struct PropRecord *autoaim_target, f32 auto_aim_y)
{
    if (g_CurrentPlayer->autoyaimtime60 >= 0)
    {
        g_CurrentPlayer->autoyaimtime60 = g_CurrentPlayer->autoyaimtime60 - g_ClockTimer;
    }

    if (autoaim_target != g_CurrentPlayer->autoaim_target_y)
    {
        if (g_CurrentPlayer->autoyaimtime60 < 0)
        {
            g_CurrentPlayer->autoyaimtime60 = BONDVIEW_AUTOAIM_TIME;
            g_CurrentPlayer->autoaim_target_y = autoaim_target;
        }
        else
        {
            return;
        }
    }

    g_CurrentPlayer->autoaimy = auto_aim_y;
}


void currentPlayerSetXAutoAimEnabled(bool enabled)
{
  g_CurrentPlayer->autoxaimenabled = enabled;

  return;
}


/**
 * Address 0x7F07C668.
 */
bool currentPlayerGetXAutoAimEnabled(void)
{
#ifdef GEVR
    if (gevrNetSlotIsBot(get_cur_playernum()))
    {
        return FALSE;
    }
#endif
#ifdef GEVR
    /* co-op plays solo's rules (#379): the player's own Auto-aim option, not the
     * deathmatch aim table (on by default) that every online game took */
    if (gevrSoloRules())
#else
    if (getPlayerCount() == 1)
#endif
    {
        return g_CurrentPlayer->autoxaimenabled;
    }

    return (bool) g_playerPerm->autoaim;
}


bool currentPlayerGetXAutoAimEnabledRedirect(void)
{
    return currentPlayerGetXAutoAimEnabled();
}


/**
 * Updates autoxaimtime60 by g_ClockTimer.
 * Will update player->autoaimx if new autoxaimtime60 < 0 or autoaim_target_x != g_CurrentPlayer->autoaim_target_x.
 *
 * Address 0x7F07C6C8.
 */
void bondviewUpdateXAutoAimTime(struct PropRecord *autoaim_target, f32 auto_aim_x)
{
    if (g_CurrentPlayer->autoxaimtime60 >= 0)
    {
        g_CurrentPlayer->autoxaimtime60 = g_CurrentPlayer->autoxaimtime60 - g_ClockTimer;
    }

    if (autoaim_target != g_CurrentPlayer->autoaim_target_x)
    {
        if (g_CurrentPlayer->autoxaimtime60 < 0)
        {
            g_CurrentPlayer->autoxaimtime60 = BONDVIEW_AUTOAIM_TIME;
            g_CurrentPlayer->autoaim_target_x = autoaim_target;
        }
        else
        {
            return;
        }
    }

    g_CurrentPlayer->autoaimx = auto_aim_x;

}


void change_player_pos_to_target(struct collision434 *col, coord3d *pos, StandTile *stan)
{
    f32 store_x;
    f32 store_x2;
    f32 store_z;
    f32 store_y;
    col->collision_position.x = pos->x;
    store_x = col->collision_position.x;
    col->collision_position.y = pos->y;
    store_y = col->collision_position.y;
    col->collision_position.z = pos->z;
    store_z = col->collision_position.z;
    store_x2 = pos->x;
    col->current_tile_ptr = stan;
    col->current_tile_ptr_for_portals = stan;
    col->applied_view.y = 0.0f;
    col->applied_view.z = 0.0f;
    col->applied_view2.x = 0.0f;
    col->applied_view2.z = store_x2 * 0.0f;
    col->theta_transform.x = 0.0f;
    col->theta_transform.y = 0.0f;
    col->pos.x = store_x;
    col->pos3.x = store_x;
    col->applied_view.x = 1.0f;
    col->applied_view2.y = 1.0f;
    col->theta_transform.z = 1.0f;
    col->pos.y = store_y;
    col->pos3.y = store_y;
    col->pos.z = store_z;
    col->pos3.z = store_z;
    col->collision_radius = 30;
}


/**
 * US address 7F07C7B4.
*/
void bondviewTankModelRotationRelated(void) {
    struct ObjectRecord *obj;
    struct coord3d *sp68;
    struct coord3d *sp64;
    Mtxf sp24;
    ModelNode **temp_v0;

    if (g_PlayerTankProp != NULL)
    {
        obj = g_PlayerTankProp->obj;

        /// TODO: Fix Model struct Data type.
        temp_v0 = obj->model->obj->Switches;
        sp68 = (struct coord3d *)temp_v0[2]->Data;
        sp64 = (struct coord3d *)temp_v0[1]->Data;
        matrix_4x4_set_rotation_around_y(M_TAU_F - g_TankTurretOrientationAngleRad, &sp24);
        g_TankModelPositionOffset.f[0] = sp68->f[0];
        g_TankModelPositionOffset.f[1] = sp68->f[1];
        g_TankModelPositionOffset.f[2] = sp68->f[2];
        mtx4RotateVecInPlace(&sp24, g_TankModelPositionOffset.f);
        g_TankModelPositionOffset.f[0] += sp64->f[0];
        g_TankModelPositionOffset.f[1] += sp64->f[1];
        g_TankModelPositionOffset.f[2] += sp64->f[2];
    }
}


/**
 * Address 0x7F07C888.
*/
void bondviewGetTankCollisionBounds(struct rect4f *tank_collision_bounds, struct coord3d *collision_position, f32 tank_orientation_angle)
{
    ObjectRecord *sp4C;
    f32 sp48;
    f32 sp44;
    f32 sp40;
    f32 sp3C;
    f32 sp38;
    f32 sp34;
    struct ModelRoData_BoundingBoxRecord *bbox;

    #ifdef DEBUG
    assert(bondonprop2); // canonically g_PlayerTankProp is bondonprop2 - presumably because it was also motorbike code
#endif

    sp4C = g_PlayerTankProp->obj;

    bbox = chrobjGetBboxFromObjectRecord(sp4C);

    sp44 = bbox->Bounds.xmin - g_TankModelPositionOffset.f[0];
    sp40 = bbox->Bounds.xmax - g_TankModelPositionOffset.f[0];

    sp3C = bbox->Bounds.zmin - g_TankModelPositionOffset.f[2];
    sp38 = bbox->Bounds.zmax - g_TankModelPositionOffset.f[2];

    sp34 = sp4C->model->scale * cosf(tank_orientation_angle);
    sp48 = sp4C->model->scale * sinf(tank_orientation_angle);

    tank_collision_bounds->points[0].f[0] = collision_position->f[0] + (-sp3C * sp48) + (sp44 * sp34);
    tank_collision_bounds->points[0].f[1] = collision_position->f[2] + (sp3C * sp34) + (sp44 * sp48);

    tank_collision_bounds->points[1].f[0] = collision_position->f[0] + (-sp3C * sp48) + (sp40 * sp34);
    tank_collision_bounds->points[1].f[1] = collision_position->f[2] + (sp3C * sp34) + (sp40 * sp48);

    tank_collision_bounds->points[2].f[0] = collision_position->f[0] + (-sp38 * sp48) + (sp40 * sp34);
    tank_collision_bounds->points[2].f[1] = collision_position->f[2] + (sp38 * sp34) + (sp40 * sp48);

    tank_collision_bounds->points[3].f[0] = collision_position->f[0] + (-sp38 * sp48) + (sp44 * sp34);
    tank_collision_bounds->points[3].f[1] = collision_position->f[2] + (sp38 * sp34) + (sp44 * sp48);
}


/**
 * Address 0x7F07CA2C.
*/
s32 bondviewTestLineUnobstructed(StandTile **pTile, f32 p_x, f32 p_z, f32 dest_x, f32 dest_z, s32 cdtypes, struct coord3d *coord_p, struct coord3d *coord_dest)
{
    s32 temp_v0;

    temp_v0 = stanTestLineUnobstructed(pTile, p_x, p_z, dest_x, dest_z, cdtypes, 0.0f, 1.0f, 0.0f, 1.0f);
    if ((temp_v0 == 0) && (coord_p != NULL))
    {
        coord_p->f[0] = p_x;
        coord_p->f[1] = 0.0f;
        coord_p->f[2] = p_z;
        coord_dest->f[0] = dest_x;
        coord_dest->f[1] = 0.0f;
        coord_dest->f[2] = dest_z;
    }

    return temp_v0;
}


/**
 * Address 0x7F07CAC8.
*/
s32 bondviewTankCollisionStatus(struct coord3d *collision_position, StandTile *arg1, f32 tank_orientation_angle, struct coord3d *arg3, struct coord3d *arg4)
{
    StandTile *spBC;
    s32 stack_padding;
    struct rect4f tank_collision_bounds;
    s32 sp94;
    f32 temp_f0;

    Model *sp8C;

    ModelNode **switches;
    struct coord3d *temp_a1;
    struct coord3d *temp_a2;
    struct coord3d sp74;
    Mtxf sp34;
    struct coord3d *temp_v1;

    spBC = arg1;
    sp94 = 0;

    bondviewGetTankCollisionBounds(&tank_collision_bounds, collision_position, tank_orientation_angle);

    if (g_PlayerTankProp != NULL)
    {
        sub_GAME_7F03D058(g_PlayerTankProp, 0);
    }

    if ((bondviewTestLineUnobstructed(&spBC, collision_position->f[0], collision_position->f[2], tank_collision_bounds.points[0].f[0], tank_collision_bounds.points[0].f[1], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) != 0)
        && (bondviewTestLineUnobstructed(&spBC, tank_collision_bounds.points[0].f[0], tank_collision_bounds.points[0].f[1], tank_collision_bounds.points[1].f[0], tank_collision_bounds.points[1].f[1], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) != 0)
        && (bondviewTestLineUnobstructed(&spBC, tank_collision_bounds.points[1].f[0], tank_collision_bounds.points[1].f[1], tank_collision_bounds.points[2].f[0], tank_collision_bounds.points[2].f[1], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) != 0)
        && (bondviewTestLineUnobstructed(&spBC, tank_collision_bounds.points[2].f[0], tank_collision_bounds.points[2].f[1], tank_collision_bounds.points[3].f[0], tank_collision_bounds.points[3].f[1], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) != 0)
        && (bondviewTestLineUnobstructed(&spBC, tank_collision_bounds.points[3].f[0], tank_collision_bounds.points[3].f[1], tank_collision_bounds.points[0].f[0], tank_collision_bounds.points[0].f[1], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) != 0))
    {
        sp94 = 1;

        if (g_PlayerTankProp != NULL)
        {
            ObjectRecord *obj = g_PlayerTankProp->obj;
            sp8C = obj->model;
            switches = sp8C->obj->Switches;

            temp_v1 = switches[3]->Data;
            temp_a1 = switches[4]->Data;
            temp_a2 = switches[2]->Data;

            sp74.f[0] = temp_a1->f[0] + temp_v1->f[0] - temp_a2->f[0];
            sp74.f[1] = 0.0f;
            sp74.f[2] = temp_a1->f[2] + temp_v1->f[2] - temp_a2->f[2];

            temp_f0 = tank_orientation_angle + g_TankTurretOrientationAngleRad;

            if (temp_f0 >= M_TAU_F)
            {
                temp_f0 -= M_TAU_F;
            }

            if (temp_f0 < 0.0f)
            {
                temp_f0 += M_TAU_F;
            }

            matrix_4x4_set_rotation_around_y(M_TAU_F - temp_f0, &sp34);
            mtx4RotateVecInPlace(&sp34, (f32*)&sp74);

            sp74.f[0] *= sp8C->scale;
            sp74.f[2] *= sp8C->scale;

            sp74.f[0] += collision_position->f[0];
            sp74.f[2] += collision_position->f[2];

            spBC = arg1;

            if (bondviewTestLineUnobstructed(&spBC, collision_position->f[0], collision_position->f[2], sp74.f[0], sp74.f[2], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_OBJSIMMUNETOEXPLOSIONS, arg3, arg4) == 0)
            {
                sp94 = 0;
            }

        }
    }

    if (g_PlayerTankProp != NULL)
    {
        sub_GAME_7F03D058(g_PlayerTankProp, 1);
    }

    return sp94;
}




/**
 * Address 0x7F07CDA8.
*/
s32 bondviewCallTankCollisionStatus(struct coord3d *collision_position, StandTile *arg1, f32 tank_orientation_angle)
{
    return bondviewTankCollisionStatus(collision_position, arg1, tank_orientation_angle, NULL, NULL);
}





/**
 * Address 0x7F07CDD4.
*/
s32 sub_GAME_7F07CDD4(struct coord3d *arg0, f32 arg1, StandTile **arg2)
{
    StandTile *sp3C;
    s32 unused_padding[2];

    sp3C = g_CurrentPlayer->field_488.current_tile_ptr;

    if ((
        stanTestLineUnobstructed(
            &sp3C,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2],
            arg0->f[0],
            arg0->f[2],
            0,
            0.0f,
            1.0f,
            0.0f,
            1.0f) != 0)
        && (bondviewCallTankCollisionStatus(arg0, sp3C, arg1) != 0))
    {
        *arg2 = sp3C;
        return 1;
    }

    return 0;
}





bool isBondInTank(void)
{
    return g_PlayerIsInTank;
}






struct PropRecord *get_ptr_for_players_tank(void)
{
    if (g_PlayerIsInTank == 1)
    {
        return g_PlayerTankProp;
    }

    return 0;
}





/**
 * Sets paraameter position based on global variables g_TankOrientationAngle, g_TankTurretOrientationAngleRad, g_TankTurretVerticalAngle.
 *
 * Address 0x7F07CEB0.
 */
void bondviewSet3dCoord7F07CEB0(coord3d *arg0)
{
    f32 f;

    f = g_TankOrientationAngle + g_TankTurretOrientationAngleRad;

    if (f >= M_TAU_F)
    {
        f = f - M_TAU_F;
    }

    if (f < 0.0f)
    {
        f = f + M_TAU_F;
    }

    arg0->f[0] = -sinf(f) * cosf(g_TankTurretVerticalAngle);
    arg0->f[1] = sinf(g_TankTurretVerticalAngle);
    arg0->f[2] = cosf(f) * cosf(g_TankTurretVerticalAngle);
}






/**
 * Unreferenced.
 *
 * Returns global variable g_TankTurretVerticalAngle, which is in radians.
 *
 * Address 0x7F07CF80.
 */
f32 bondviewGet8003646CRad(void)
{
    return g_TankTurretVerticalAngle;
}



/**
 * Address 0x7F07CF8C.
*/
s32 bondviewTryMoveToStan(struct coord3d *arg0, StandTile **stan)
{
#ifdef GEVR
    s32 gevrMoveTestsOk;
    s32 gevrMoveLineOk;
    s32 gevrMoveVolumeResult;
#endif
    s32 sp94;
    StandTile *sp90;
    s32 cdtypes;
    f32 height;
    f32 always_30;
    f32 collision_radius;
    s32 sp7C;
    struct TankRecord *tank;
    s32 stack_padding[11];
    struct StandTileLocusCallbackRecord sp3C;

    sp94 = 0;

    if ((g_PlayerIsInTank == 1) && (g_EnterTankAudioState != TANK_RUN_STATE_NOT_RUNNING))
    {
        sp94 = sub_GAME_7F07CDD4(arg0, g_TankOrientationAngle, stan);
    }
    else
    {
        sp90 = g_CurrentPlayer->field_488.current_tile_ptr;

#ifdef GEVR
        {
            static s32 gevrMoveReports = 0;
            if (gevrMoveReports < 6)
            {
                gevrMoveReports++;
                sysLogPrintf(LOG_NOTE, "move: player=%p &tile=%p tile=%p portals=%p",
                    (void *) g_CurrentPlayer,
                    (void *) &g_CurrentPlayer->field_488.current_tile_ptr,
                    (void *) sp90,
                    (void *) g_CurrentPlayer->field_488.current_tile_ptr_for_portals);
            }
        }
#endif

        if (obj_collision_flag)
        {
            cdtypes = CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PLAYERS | CDTYPE_CHRS | CDTYPE_PATHBLOCKER;
        }
        else
        {
            cdtypes = 0;
        }

        bondviewGetCollisionRadius(g_CurrentPlayer->prop, &collision_radius, &height, &always_30);

        if (g_WorldTankProp != NULL)
        {
            sub_GAME_7F03D058(g_WorldTankProp, 0);
        }

        sub_GAME_7F03D058(g_CurrentPlayer->prop, 0);
        sp7C = stanTileDistanceRelated(&sp90, arg0->f[0], arg0->f[2], collision_radius, &sp3C);

        if (stanGetLocusField0(&sp3C) != 0)
        {
            g_CurrentPlayer->autocrouchpos = CROUCH_SQUAT;
        }

#ifdef GEVR
        {
            /* the player's own move: an object it already stands in lets it out (stan.c gevrInsideObjProp) */
            extern s32 g_gevrPlayerMoveTest;
            s32 lineok;
            s32 volumeok;

            g_gevrPlayerMoveTest = TRUE;
            lineok = stanTestLineUnobstructed(&sp90, g_CurrentPlayer->field_488.collision_position.f[0],
                                              g_CurrentPlayer->field_488.collision_position.f[2], arg0->f[0], arg0->f[2],
                                              cdtypes, height, always_30, 0.0f, 1.0f) != 0;
            gevrMoveLineOk = lineok;
            gevrMoveVolumeResult = lineok ? stanTestVolume(&sp90, arg0->f[0], arg0->f[2], collision_radius, cdtypes, height, always_30) : -2;
            volumeok = lineok && gevrMoveVolumeResult < 0;
            g_gevrPlayerMoveTest = FALSE;
            gevrMoveTestsOk = volumeok;
        }
        if (gevrMoveTestsOk)
#else
        if ((stanTestLineUnobstructed(
                &sp90,
                g_CurrentPlayer->field_488.collision_position.f[0],
                g_CurrentPlayer->field_488.collision_position.f[2],
                arg0->f[0],
                arg0->f[2],
                cdtypes,
                height,
                always_30,
                0.0f,
                1.0f) != 0)
            && stanTestVolume(&sp90, arg0->f[0], arg0->f[2], collision_radius, cdtypes, height, always_30) < 0)
#endif
        {
            if (g_CurrentPlayer->ducking_height_offset == FULL_CROUCH_OFFSET || sp7C < 0)
            {
                if (stanGetLocusCount(&sp3C) == 0 && stanTestLocusEdgeAboveY(&sp90, arg0->f[0], arg0->f[2], collision_radius, g_CurrentPlayer->field_488.collision_position.f[1] + 175.0f) >= 0)
                {
                    goto block_20;
                }
                else
                {
                    *stan = sp90;
                    sp94 = 1;
                }
            }
            else
            {
                goto block_20;
            }
        }
        else
        {
block_20:
#ifdef GEVR
            /* #164: placement checks passed, but the reporter still sticks
             * after reloading. Record the actual movement failure, including
             * scenery, guards and floor/ceiling checks omitted by older logs.
             * Volume -2 means the failed line test short-circuited it. */
            if (!s_gevrMoveProbe && gevrCoopActive() && get_cur_playernum() == netGetLocalSlot()
                && (fabsf(arg0->x - g_CurrentPlayer->field_488.collision_position.x) > 0.01f
                    || fabsf(arg0->z - g_CurrentPlayer->field_488.collision_position.z) > 0.01f))
            {
                static u64 next_log_us;
                u64 now = sysGetMicroseconds();
                if (now >= next_log_us)
                {
                    PropRecord *blocker = stanSavedColl_posData;
                    ObjectRecord *object = blocker && (blocker->type == PROP_TYPE_OBJ || blocker->type == PROP_TYPE_DOOR) ? blocker->obj : NULL;
                    next_log_us = now + 1000000;
                    sysLogPrintf(LOG_NOTE, "coop-move: stage %d slot %d camera %d from %.1f,%.1f,%.1f to %.1f,%.1f tile %p room %d radius %.1f height %.1f..%.1f line %d volume %d locus %d edge %d blocker type %d id %d pad %d",
                        bossGetStageNum(), get_cur_playernum(), g_CameraMode,
                        g_CurrentPlayer->field_488.collision_position.x, g_CurrentPlayer->field_488.collision_position.y, g_CurrentPlayer->field_488.collision_position.z,
                        arg0->x, arg0->z, (void *)sp90, sp90 ? sp90->room : -1,
                        collision_radius, always_30, height, gevrMoveLineOk, gevrMoveVolumeResult,
                        stanGetLocusCount(&sp3C), sp7C, blocker ? blocker->type : -1,
                        object ? object->obj : blocker && blocker->type == PROP_TYPE_CHR && blocker->chr ? blocker->chr->chrnum : -1,
                        object ? object->pad : -1);
                }
            }
            /* a move refused for a door: which, and how open (Facility double door that opens but blocks, user 2026-09-30) */
            if (!s_gevrMoveProbe && stanSavedColl_posData != NULL && stanSavedColl_posData->type == PROP_TYPE_DOOR && stanSavedColl_posData->door != NULL)
            {
                extern void gevrBotNoteBlockingDoor(s32 slot, PropRecord *doorprop);   /* gevr_bot.c */

                gevrBotNoteBlockingDoor(get_cur_playernum(), stanSavedColl_posData);
                static u64 s_next_door_log_us;
                u64 now = sysGetMicroseconds();

                if (now >= s_next_door_log_us)
                {
                    DoorRecord *d = stanSavedColl_posData->door;
                    DoorRecord *l = d->linkedDoor;

                    s_next_door_log_us = now + 1000000;
                    sysLogPrintf(LOG_NOTE, "move: blocked by door %p type %d flags %x state %d open %.2f max %.2f perim %.2f edges %d pad %d%s",
                                 (void *)d, d->doorType, d->doorFlags, d->openstate, d->openPosition, d->maxFrac, d->perimFrac,
                                 d->ptr_allocated_collisiondata_block ? d->ptr_allocated_collisiondata_block->edges : -1,
                                 ((ObjectRecord *)d)->pad, l && l != d ? " (linked)" : "");
                    if (l && l != d)
                    {
                        sysLogPrintf(LOG_NOTE, "move:   linked door %p state %d open %.2f max %.2f perim %.2f edges %d",
                                     (void *)l, l->openstate, l->openPosition, l->maxFrac, l->perimFrac,
                                     l->ptr_allocated_collisiondata_block ? l->ptr_allocated_collisiondata_block->edges : -1);
                    }
                    sysLogPrintf(LOG_NOTE, "move:   door at %.0f,%.0f,%.0f me %.0f,%.0f bbox x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f",
                                 d->runtime_pos.x, d->runtime_pos.y, d->runtime_pos.z,
                                 g_CurrentPlayer->field_488.collision_position.x, g_CurrentPlayer->field_488.collision_position.z,
                                 d->bbox.Bounds.xmin, d->bbox.Bounds.xmax, d->bbox.Bounds.ymin, d->bbox.Bounds.ymax,
                                 d->bbox.Bounds.zmin, d->bbox.Bounds.zmax);
                    if (d->ptr_allocated_collisiondata_block)
                    {
                        struct collision_data *c = d->ptr_allocated_collisiondata_block;
                        s32 k;
                        char line[200];
                        s32 n = snprintf(line, sizeof(line), "move:   polygon top %.0f bottom %.0f:", c->top, c->bottom);
                        for (k = 0; k < c->edges && k < 8 && n < (s32)sizeof(line) - 24; k++)
                        {
                            n += snprintf(line + n, sizeof(line) - n, " (%.0f,%.0f)", c->polygon[k].f[0], c->polygon[k].f[1]);
                        }
                        sysLogPrintf(LOG_NOTE, "%s", line);
                    }
                }
            }
            /* playtest 2026-09-30 ("players stuck in each other"): a move refused for another player's prop */
            if (!s_gevrMoveProbe && netIsActive() && stanSavedColl_posData != NULL && stanSavedColl_posData->type == PROP_TYPE_VIEWER)
            {
                static u64 s_next_block_log_us;
                u64 now = sysGetMicroseconds();

                if (now >= s_next_block_log_us)
                {
                    f32 bx = stanSavedColl_posData->pos.x - g_CurrentPlayer->field_488.collision_position.x;
                    f32 bz = stanSavedColl_posData->pos.z - g_CurrentPlayer->field_488.collision_position.z;

                    s_next_block_log_us = now + 500000;
                    sysLogPrintf(LOG_NOTE, "net: move: player %d blocked by player %d (%.0f apart, bounds %.0f,%.0f %.0f,%.0f)",
                                 get_cur_playernum(), getPlayerPointerIndex(stanSavedColl_posData), sqrtf(bx * bx + bz * bz),
                                 g_playerPointers[getPlayerPointerIndex(stanSavedColl_posData)]->collision_bounds.f[0],
                                 g_playerPointers[getPlayerPointerIndex(stanSavedColl_posData)]->collision_bounds.f[1],
                                 g_playerPointers[getPlayerPointerIndex(stanSavedColl_posData)]->collision_bounds.f[4],
                                 g_playerPointers[getPlayerPointerIndex(stanSavedColl_posData)]->collision_bounds.f[5]);
                }
            }
#endif
            /* I'm sorry, this is the only way I could make it match. */
            if (g_PlayerTankProp == NULL
                && (stanSavedColl_posData != NULL)
                && (stanSavedColl_posData->type == PROP_TYPE_OBJ))
            {
                tank = (struct TankRecord *)stanSavedColl_posData->obj;
                if (tank->type == PROPDEF_TANK)
                {
                    g_WorldTankProp = stanSavedColl_posData;
                }
            }
        }

        sub_GAME_7F03D058(g_CurrentPlayer->prop, 1);

        if (g_WorldTankProp != NULL)
        {
            sub_GAME_7F03D058(g_WorldTankProp, 1);
        }
    }

    return sp94;
}



/**
 * Calculates collision with current player.
 *
 * @param next_pos: 3d coordinate to attempt to move to.
 * @param collision_pt0: Out parameter. Will set {x,0,z} position of first point (from line edge) if Bond is in collision, otherwise {0}.
 * @param collision_pt1: Out parameter. Will set {x,0,z} position of second point (from line edge) if Bond is in collision, otherwise ... Bond's look angle?
 *
 * @return 1 if able to update stan and collision position, zero otherwise.
 *
 * Address 0x7F07D234.
 */
s32 bondviewTrySimpleMovePlayerCollision(coord3d *next_pos, coord3d *collision_pt0, coord3d *collision_pt1)
{
    struct StandTile *stan;

    // resets stan global collision variables
    stanResetHits();

    if (bondviewTryMoveToStan(next_pos, &stan) != 0)
    {
        g_CurrentPlayer->field_488.current_tile_ptr = stan;
        g_CurrentPlayer->field_488.collision_position.f[0] = next_pos->f[0];
        g_CurrentPlayer->field_488.collision_position.f[2] = next_pos->f[2];

        return 1;
    }

    getCollisionEdge_maybe(collision_pt0, collision_pt1);

    return 0;
}


/**
 * This is a fallback method used when bondviewTrySimpleMovePlayerCollision fails.
 * Instead of moving to the full coordinate specified by `next_pos`, it will
 * scale the position using `calculateRayToSegmentIntersectionNormalized` and try to move to that position.
 *
 * @param next_pos: 3d coordinate to attempt to move to.
 * @param collision1_pt0: Prior collision point 0.
 * @param collision1_pt1: Prior collision point 1.
 * @param collision2_pt0: Out parameter. Will set {x,0,z} position of first point (from line edge) if Bond is in collision, otherwise {0}.
 * @param collision2_pt1: Out parameter. Will set {x,0,z} position of second point (from line edge) if Bond is in collision, otherwise ... Bond's look angle?
 *
 * @return 1 if able to update stan and collision position, zero if still unable to move by failing on the same collision edge, -1 otherwise (still unable to move).
 *
 * US address 7F07D2B4.
 * Perfect Dark, see bondwalk.c bwalk0f0c47d0, bondbike.c bbike0f0d36d4.
*/
s32 bondviewTryFractionMovePlayerCollision(
    struct coord3d *next_pos,
    struct coord3d *collision1_pt0,
    struct coord3d *collision1_pt1,
    struct coord3d *collision2_pt0,
    struct coord3d *collision2_pt1)
{
    StandTile *stan;
    f32 height;
    f32 always_30;
    struct coord3d try_next_pos;
    struct coord3d delta_pos;
    struct coord3d sp50;
    struct coord2d sp48;
    struct coord2d sp40;
    struct coord2d sp38;
    f32 temp_f0;
    f32 collision_radius;

    bondviewGetCollisionRadius(g_CurrentPlayer->prop, &collision_radius, &height, &always_30);

    delta_pos.f[0] = next_pos->f[0] - g_CurrentPlayer->field_488.collision_position.f[0];
    delta_pos.f[2] = next_pos->f[2] - g_CurrentPlayer->field_488.collision_position.f[2];

    sp50.f[0] = collision_radius;
    sp50.f[1] = g_CurrentPlayer->field_488.collision_position.f[0];
    sp50.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];

    sp48.f[0] = collision1_pt0->f[0];
    sp48.f[1] = collision1_pt0->f[2];

    sp40.f[0] = collision1_pt1->f[0];
    sp40.f[1] = collision1_pt1->f[2];

    sp38.f[0] = delta_pos.f[0];
    sp38.f[1] = delta_pos.f[2];

    temp_f0 = calculateRayToSegmentIntersectionNormalized(&sp50, &sp48, &sp40, &sp38);

    try_next_pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + (delta_pos.f[0] * temp_f0 * 0.25f);
    try_next_pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + (delta_pos.f[2] * temp_f0 * 0.25f);

    if (bondviewTryMoveToStan(&try_next_pos, &stan) != 0)
    {
        g_CurrentPlayer->field_488.current_tile_ptr = stan;
        g_CurrentPlayer->field_488.collision_position.f[0] = try_next_pos.f[0];
        g_CurrentPlayer->field_488.collision_position.f[2] = try_next_pos.f[2];

        return 1;
    }

    getCollisionEdge_maybe(collision2_pt0, collision2_pt1);

    if (collision2_pt0->f[0] != collision1_pt0->f[0]
        || collision2_pt0->f[1] != collision1_pt0->f[1]
        || collision2_pt0->f[2] != collision1_pt0->f[2]
        || collision2_pt1->f[0] != collision1_pt1->f[0]
        || collision2_pt1->f[1] != collision1_pt1->f[1]
        || collision2_pt1->f[2] != collision1_pt1->f[2])
    {
        return 0;
    }

    return -1;
}




/**
 * This is a fallback method used when bondviewTrySimpleMovePlayerCollision fails.
 * Instead of moving to the full coordinate specified by `next_pos`, it will
 * attempt to move along the collision edge.
 *
 * @param prior_next_pos: Prior 3d coordinate that Bond failed to move to.
 * @param collision1_pt0: Prior collision point 0.
 * @param collision1_pt1: Prior collision point 1.
 *
 * @return -1 if either x or z coordinates are the same for the collision points, 1 if able to update stan and collision position, zero otherwise.
 *
 * US address 7F07D4C0.
 */
s32 bondviewTryEdgeMovePlayerCollision(struct coord3d *prior_next_pos, struct coord3d *collision_pt0, struct coord3d *collision_pt1)
{
    struct coord3d delta_pos;
    f32 tempf;
    struct coord3d norm_collision_edge;
    struct coord3d try_next_pos;
    StandTile *stan;

    delta_pos.f[0] = prior_next_pos->f[0] - g_CurrentPlayer->field_488.collision_position.f[0];
    delta_pos.f[2] = prior_next_pos->f[2] - g_CurrentPlayer->field_488.collision_position.f[2];

    if (collision_pt0->f[0] != collision_pt1->f[0] || collision_pt0->f[2] != collision_pt1->f[2])
    {
        norm_collision_edge.f[0] = collision_pt1->f[0] - collision_pt0->f[0];
        norm_collision_edge.f[2] = collision_pt1->f[2] - collision_pt0->f[2];

        tempf = (norm_collision_edge.f[0] * norm_collision_edge.f[0]) + (norm_collision_edge.f[2] * norm_collision_edge.f[2]);
        tempf =  1.0f / sqrtf(tempf);
        norm_collision_edge.f[0] *= tempf;
        norm_collision_edge.f[2] *= tempf;

        /**
         * Normalizing gives you the direction vector of the wall, so the dot product in the assignment to
         * tempf gives you the distance moved along the direction of the wall.
         * Then try_next_pos is simply the point of the collision with the wall, plus the
         * length moved along the wall times the direction vector of the wall.
         **/
        tempf = (delta_pos.f[0] * norm_collision_edge.f[0]) + (delta_pos.f[2] * norm_collision_edge.f[2]);
        try_next_pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + (tempf * norm_collision_edge.f[0]);
        try_next_pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + (tempf * norm_collision_edge.f[2]);

        if (bondviewTryMoveToStan(&try_next_pos, &stan))
        {
            g_CurrentPlayer->field_488.current_tile_ptr = stan;
            g_CurrentPlayer->field_488.collision_position.f[0] = try_next_pos.f[0];
            g_CurrentPlayer->field_488.collision_position.f[2] = try_next_pos.f[2];

            return 1;
        }

#ifdef GEVR
        /* Retry only a rejected local VR slide, on the current side of this
         * edge. The full retail collision test still decides whether it can
         * move: corners and other blockers must reject this target too. */
        if (g_gevrStereo && (!netIsActive() || get_cur_playernum() == netGetLocalSlot()) &&
            gevrCollisionSlideRetry(g_CurrentPlayer->field_488.collision_position.f,
                prior_next_pos->f, collision_pt0->f, collision_pt1->f, try_next_pos.f)) {
            const s32 accepted = bondviewTryMoveToStan(&try_next_pos, &stan);
            gevrFrameTimingMoveResult(GEVR_MOVE_PRECISION, accepted, collision_pt0->f, collision_pt1->f);
            if (accepted) {
                g_CurrentPlayer->field_488.current_tile_ptr = stan;
                g_CurrentPlayer->field_488.collision_position.f[0] = try_next_pos.f[0];
                g_CurrentPlayer->field_488.collision_position.f[2] = try_next_pos.f[2];
                return 1;
            }
        }
#endif

        return 0;
    }

    return -1;
}



/**
 * This is a fallback method used when bondviewTrySimpleMovePlayerCollision fails.
 * If Bond previously failed to move because of a collision, this will check
 * if Bond is near the end point of the collision edge. If within the collision
 * radius of Bond to the edge endpoint, then allow movement.
 *
 * @param prior_next_pos: Prior 3d coordinate that Bond failed to move to.
 * @param collision1_pt0: Prior collision point 0.
 * @param collision1_pt1: Prior collision point 1.
 *
 * @return 1 if able to update stan and collision position, zero otherwise.
 *
 * US address 7F07D61C.
 *
 * Perfect Dark bwalk0f0c4a5c.
*/
s32 bondviewTryEndHopPlayerCollision(struct coord3d *prior_next_pos, struct coord3d *collision_pt0, struct coord3d *collision_pt1)
{
    struct coord3d delta_pos;
    struct coord3d sp50;
    struct coord3d try_next_pos;
    f32 height;
    f32 always_30;
    f32 tempf;
    StandTile *stan;
    f32 collision_radius;

    bondviewGetCollisionRadius(g_CurrentPlayer->prop, &collision_radius, &height, &always_30);

    delta_pos.f[0] = prior_next_pos->f[0] - g_CurrentPlayer->field_488.collision_position.f[0];
    delta_pos.f[2] = prior_next_pos->f[2] - g_CurrentPlayer->field_488.collision_position.f[2];

    sp50.f[0] = collision_pt0->f[0] - prior_next_pos->f[0];
    sp50.f[2] = collision_pt0->f[2] - prior_next_pos->f[2];

    if (((sp50.f[0] * sp50.f[0]) + (sp50.f[2] * sp50.f[2])) <= (collision_radius * collision_radius))
    {
        if (collision_pt0->f[0] != g_CurrentPlayer->field_488.collision_position.f[0] || collision_pt0->f[2] != g_CurrentPlayer->field_488.collision_position.f[2])
        {
            sp50.f[0] = -(collision_pt0->f[2] - g_CurrentPlayer->field_488.collision_position.f[2]);
            sp50.f[2] = collision_pt0->f[0] - g_CurrentPlayer->field_488.collision_position.f[0];

            tempf = (sp50.f[0] * sp50.f[0]) + (sp50.f[2] * sp50.f[2]);
            tempf =  1.0f / sqrtf(tempf);
            sp50.f[0] *= tempf;
            sp50.f[2] *= tempf;

            tempf = (delta_pos.f[0] * sp50.f[0]) + (delta_pos.f[2] * sp50.f[2]);
            sp50.f[0] *= tempf;
            sp50.f[2] *= tempf;
            try_next_pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + (sp50.f[0]);
            try_next_pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + (sp50.f[2]);

            if (bondviewTryMoveToStan(&try_next_pos, &stan))
            {
                g_CurrentPlayer->field_488.current_tile_ptr = stan;
                g_CurrentPlayer->field_488.collision_position.f[0] = try_next_pos.f[0];
                g_CurrentPlayer->field_488.collision_position.f[2] = try_next_pos.f[2];

                return 1;
            }
        }
    }
    else
    {
        sp50.f[0] = collision_pt1->f[0] - prior_next_pos->f[0];
        sp50.f[2] = collision_pt1->f[2] - prior_next_pos->f[2];

        if (((sp50.f[0] * sp50.f[0]) + (sp50.f[2] * sp50.f[2])) <= (collision_radius * collision_radius))
        {
            if (collision_pt1->f[0] != g_CurrentPlayer->field_488.collision_position.f[0] || collision_pt1->f[2] != g_CurrentPlayer->field_488.collision_position.f[2])
            {
                sp50.f[0] = -(collision_pt1->f[2] - g_CurrentPlayer->field_488.collision_position.f[2]);
                sp50.f[2] = collision_pt1->f[0] - g_CurrentPlayer->field_488.collision_position.f[0];

                tempf = (sp50.f[0] * sp50.f[0]) + (sp50.f[2] * sp50.f[2]);
                tempf =  1.0f / sqrtf(tempf);
                sp50.f[0] *= tempf;
                sp50.f[2] *= tempf;

                tempf = (delta_pos.f[0] * sp50.f[0]) + (delta_pos.f[2] * sp50.f[2]);
                sp50.f[0] *= tempf;
                sp50.f[2] *= tempf;
                try_next_pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + (sp50.f[0]);
                try_next_pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + (sp50.f[2]);

                if (bondviewTryMoveToStan(&try_next_pos, &stan))
                {
                    g_CurrentPlayer->field_488.current_tile_ptr = stan;
                    g_CurrentPlayer->field_488.collision_position.f[0] = try_next_pos.f[0];
                    g_CurrentPlayer->field_488.collision_position.f[2] = try_next_pos.f[2];

                    return 1;
                }
            }
        }
    }

    return 0;
}


/**
 * Unreferenced.
 *
 * Bitwise convert 32bit int to float.
 *
 * Address 0x7F07D954.
 */
f32 bondviewBitconvertIntToFloat(s32 arg0)
{
    return *(f32*)&arg0;
}




struct dummy_struct {
    s32 unk00;
    s32 unk04;
};

#ifdef GEVR
/* Keep every retail collision call and its short-circuit order intact. The
 * diagnostic records which fallback actually ran for the local stereo player. */
static s32 gevrBondMoveResult(GevrMoveAttempt kind, s32 result,
    const struct coord3d *edge0, const struct coord3d *edge1)
{
    if (g_gevrStereo && (!netIsActive() || get_cur_playernum() == netGetLocalSlot()))
        gevrFrameTimingMoveResult(kind, result, edge0->f, edge1->f);
    return result;
}
#define GEVR_MOVE_RESULT(kind, result, edge0, edge1) gevrBondMoveResult(kind, result, edge0, edge1)
#else
#define GEVR_MOVE_RESULT(kind, result, edge0, edge1) (result)
#endif

/**
 * Sets Bond bondprevpos, attempts to move by `offset`.
 *
 * @param offset: Attempt to move Bond by {x,0,z} amount.
 * @param allow_scoot: If movement causes collision, when set will allow Bond to scoot along the collision edge and to bump around corner edges. Otherwise, any collision will stop movement.
 *
 * US address 7F07D960.
 * JP address 7F07DA34 (maybe).
 */
#ifdef GEVR
static void gevrCoopReleaseTank(void);   /* co-op tank guards, defined before MoveBond */
#endif
void bondviewCalcUpdatePlayerCollision(struct coord3d *offset, s32 allow_scoot)
{
    struct coord3d next_pos; // spb4
    struct coord3d collision1_pt0; // spa8
    struct coord3d collision1_pt1; // sp9c
    struct rect4f *polygon; // sp98
    s32 edges; // sp94
    struct TankRecord *tank_objrecord; // no stack
    struct ObjectRecord *obj;
    f32 *farr5;
    f32 *farr6;
    f32 temp_f2; // sp80
    struct coord3d collision2_pt0;  // sp74
    struct coord3d collision2_pt1; // sp68
    StandTile *stan; // no stack
    struct coord3d collision3_pt0; // sp58
    struct coord3d collision3_pt1; // sp4c
    s32 tile_count; // sp48
    s32 i; // sp44
    s32 temp_a3; // no stack
    s32 phi_a0_3; // sp3c
    s32 temp_v0_7; // no stack

#ifdef GEVR
    if (g_gevrStereo && (!netIsActive() || get_cur_playernum() == netGetLocalSlot()))
        gevrFrameTimingMoveBegin(allow_scoot);
#endif


    g_CurrentPlayer->bondprevpos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
    g_CurrentPlayer->bondprevpos.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
    g_CurrentPlayer->bondprevpos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];

    next_pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + offset->f[0];
    next_pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + offset->f[2];

    g_BondCanEnterTank = 0;

    g_CurrentPlayer->autocrouchpos = CROUCH_STAND;

    if (g_WorldTankProp != NULL)
    {
        chraiGetCollisionBoundsWithoutY(g_WorldTankProp, &polygon, &edges);

        if ((g_PlayerIsInTank == 1)
            || (chrpropTestPointInPolygon(&g_CurrentPlayer->field_488.collision_position, polygon, edges) != 0)
            || ((chrobjTestPointPolygonCollision(&g_CurrentPlayer->field_488.collision_position, g_CurrentPlayer->field_488.collision_radius, polygon, edges) != 0)))
        {

            obj = g_WorldTankProp->obj;
            tank_objrecord = (struct TankRecord *)g_WorldTankProp->obj;

            /// TODO: replace with ModelNode structs
            farr5 = (f32*)obj->model->obj->Switches[5]->Data;
            farr6 = (f32*)obj->model->obj->Switches[6]->Data;
            g_PlayerTankProp = g_WorldTankProp;

            temp_f2 = (farr5[4] - farr5[3]) * obj->model->scale;

            if (g_PlayerIsInTank == 1
                || (chrpropTestPointInPolygon(&g_CurrentPlayer->field_488.collision_position, &tank_objrecord->rect, (s32)tank_objrecord->collision) != 0))
            {
                temp_f2 += (farr6[4] - farr6[3]) * obj->model->scale;
                g_BondCanEnterTank = 1;
            }

            if ((g_PlayerIsInTank == 0) && (g_PlayerTankYOffset < temp_f2))
            {
                g_PlayerTankYOffset += (20.0f * g_GlobalTimerDelta);
                if ((temp_f2 < g_PlayerTankYOffset))
                {
                    //empty;
                }
                else
                {
                    return;
                }

                g_PlayerTankYOffset = temp_f2;
            }
            else
            {
                g_PlayerTankYOffset = temp_f2;
            }

            if (g_PlayerIsInTank == 1)
            {
                if (g_EnterTankAudioState == TANK_RUN_STATE_NOT_RUNNING)
                {
                    g_PlayerTankYOffset += -37.0f * (1.0f - g_TankEnteringSitHeightRemain);
                }
                else
                {
                    g_PlayerTankYOffset += -37.0f;
                }
            }
        }
        else
        {
            if (g_PlayerTankProp != NULL)
            {
#ifdef GEVR
                gevrCoopReleaseTank();
#else
                g_WorldTankProp = NULL;
                g_PlayerTankProp = NULL;
                g_PlayerTankYOffset = 0.0f;
#endif
            }
        }
    }

    // This `if` block looks like Perfect Dark bbike0f0d3c60
    if (GEVR_MOVE_RESULT(GEVR_MOVE_SIMPLE, bondviewTrySimpleMovePlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1), &collision1_pt0, &collision1_pt1) == 0)
    {
        // return values are:
        //   1 if able to update stan and collision position
        //   zero if still unable to move by failing on the same collision edge
        //   -1 otherwise (still unable to move).
        temp_v0_7 = GEVR_MOVE_RESULT(GEVR_MOVE_FRACTION, bondviewTryFractionMovePlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1, &collision2_pt0, &collision2_pt1), &collision1_pt0, &collision1_pt1);

        if ((temp_v0_7 > 0) || (temp_v0_7 < 0))
        {
            if ((allow_scoot != 0)
                && (GEVR_MOVE_RESULT(GEVR_MOVE_EDGE, bondviewTryEdgeMovePlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1), &collision1_pt0, &collision1_pt1) <= 0)
                && (GEVR_MOVE_RESULT(GEVR_MOVE_END, bondviewTryEndHopPlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1), &collision1_pt0, &collision1_pt1) == 0))
            {
                // empty
            }
        }
        else if (temp_v0_7 == 0)
        {
            GEVR_MOVE_RESULT(GEVR_MOVE_FRACTION, bondviewTryFractionMovePlayerCollision(&next_pos, &collision2_pt0, &collision2_pt1, &collision3_pt0, &collision3_pt1), &collision2_pt0, &collision2_pt1);

            if ((allow_scoot != 0)
                && (GEVR_MOVE_RESULT(GEVR_MOVE_EDGE, bondviewTryEdgeMovePlayerCollision(&next_pos, &collision2_pt0, &collision2_pt1), &collision2_pt0, &collision2_pt1) <= 0)
                && (GEVR_MOVE_RESULT(GEVR_MOVE_EDGE, bondviewTryEdgeMovePlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1), &collision1_pt0, &collision1_pt1) <= 0)
                && (GEVR_MOVE_RESULT(GEVR_MOVE_END, bondviewTryEndHopPlayerCollision(&next_pos, &collision2_pt0, &collision2_pt1), &collision2_pt0, &collision2_pt1) == 0))
            {
                GEVR_MOVE_RESULT(GEVR_MOVE_END, bondviewTryEndHopPlayerCollision(&next_pos, &collision1_pt0, &collision1_pt1), &collision1_pt0, &collision1_pt1);
            }
        }
    }

    /**
     * This block seems to be some error checking code, this will only occur when Bond
     * goes out of bounds.
    */
    if (stanTestPointWithinTileBoundsMaybe(
            g_CurrentPlayer->field_488.current_tile_ptr,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2]) == 0)
    {
#ifdef GEVR
        /*
         * #95: retail tried up to five random linked tiles here, testing each
         * by its three extreme points at any height (and took % 0 on a tile
         * with no links). The floor under Bond's centre instead, room by room,
         * as Perfect Dark finds it (stan.c stanFindGroundAtCyl), from the eye
         * down; kept only when a tile holds the centre, as the walk code
         * starts from the tile Bond is on.
         */
        {
            StandTile *cur = g_CurrentPlayer->field_488.current_tile_ptr;
            u8 rooms[PROPRECORD_STAN_ROOM_LEN + 2];
            s32 nrooms = 0;
            s32 incentre;
            f32 groundy;
            StandTile *found;

            rooms[nrooms++] = cur->room;

            for (i = 0; i < PROPRECORD_STAN_ROOM_LEN && g_CurrentPlayer->prop->rooms[i] != 0xff; i++)
            {
                rooms[nrooms++] = g_CurrentPlayer->prop->rooms[i];
            }

            rooms[nrooms] = 0xff;
            found = stanFindGroundAtCyl(&g_CurrentPlayer->field_488.collision_position, 0.0f, rooms, cur, &groundy, &incentre);

            if (found != NULL && incentre)
            {
                g_CurrentPlayer->field_488.current_tile_ptr = found;
            }
        }
#else
        if(1);

        stan = g_CurrentPlayer->field_488.current_tile_ptr;

        for (tile_count=0; tile_count<5; tile_count++)
        {
            /// TODO: fix the horrible casts below.

            for (i=0, phi_a0_3 = 0; i<((stan->tail.half >> 0xC) & 0xF); i++)
            {
                // maybe: if (( stan->points[i+1].link >> 4) != 0)
                if (( ((struct StandTilePoint*)stan) [i+1].link >> 4) != 0)
                {
                    if(1);
                    phi_a0_3++;
                }
            }

            temp_a3 = randomGetNext() % (u32)phi_a0_3;

            for (i=0, phi_a0_3 = 0; i<(((s16) stan->tail.half >> 0xC) & 0xF); i++)
            {
                // maybe: if (( stan->points[i+1].link >> 4) != 0)
                if (( ((struct StandTilePoint*)stan) [i+1].link >> 4) != 0)
                {
                    if (phi_a0_3 == temp_a3)
                    {
                        // note: no `>> 4`
                        // maybe: stan = &(standTileStart)[stan->points[i+1].link];
                        stan = (struct StandTile*)&((struct dummy_struct*)standTileStart)[( ((struct StandTilePoint*)stan)[i+1].link)];
                        break;
                    }

                    phi_a0_3++;
                }
            }

            if(1);

            if (stanTestPointWithinTileBoundsMaybe(
                stan,
                g_CurrentPlayer->field_488.collision_position.f[0],
                g_CurrentPlayer->field_488.collision_position.f[2]))
            {
                g_CurrentPlayer->field_488.current_tile_ptr = stan;
                break;
            }
        }
#endif
    }

    bondviewUpdatePlayerRoom(g_CurrentPlayer);

    if (g_CurrentPlayer->field_488.current_tile_ptr != NULL)
    {
        objectivestatusCheckRoomEntered(g_CurrentPlayer->field_488.current_tile_ptr->room);
    }
}


/**
 * Address: 7F07DE64
 */
void bondviewDeregisterPlayerRoom(struct player *player) 
{
    chrpropDeregisterRoom(player->prop, player->registeredroom);
    player->registeredroom = -1;
}


/**
 * Address 0x7F07DE9C.
 */
void bondviewUpdatePlayerRoom(struct player *player)
{
    bondviewDeregisterPlayerRoom(player);

    if (player->prop->chr)
    {
        chrDetectRooms(player->prop->chr);
        return;
    }

    if (player->field_488.current_tile_ptr)
    {
        player->registeredroom = (s16) player->field_488.current_tile_ptr->room;

        chrpropRegisterRoom(player->prop, player->registeredroom);
    }
}


/**
 * Address: 7F07DEFC
 */
void bondviewInitPauseTransition(void)
{
    g_CurrentPlayer->pause_starting_angle = g_CurrentPlayer->vv_verta;
    g_CurrentPlayer->pause_transition_time = 0.0f;
    g_CurrentPlayer->pause_state = 0;
}


/**
 * Set the pause tilt's start and end pitch. Also calculates how long the transition should take.
 * The greater the angular distance between the player's camera pitch and the pause pitch of -40 degrees,
 * the longer it takes to pause.
 *
 * @param topause: When set, pause_target_verta will be -40.0f, otherwise g_CurrentPlayer->vv_verta.
 * @return: How long the tilt should take.
 *
 * Address 0x7F07DF28.
 */
f32 bondviewSetupPauseTransition(bool topause)
{
    f32 anglediff;
    f32 duration;

    if (topause)
    {
        g_CurrentPlayer->pause_saved_verta = g_CurrentPlayer->vv_verta;
        g_CurrentPlayer->pause_target_verta = -40.0f;
    }
    else
    {
        g_CurrentPlayer->pause_saved_verta = g_CurrentPlayer->pause_starting_angle;
        g_CurrentPlayer->pause_target_verta = g_CurrentPlayer->vv_verta;
    }

    anglediff = g_CurrentPlayer->pause_saved_verta - g_CurrentPlayer->pause_target_verta;

    if (anglediff < 0.0f)
    {
        anglediff = -anglediff;
    }

    /**
     * If the delta between pause_saved_verta and pause_target_verta is large,
     * the time penalty per degree above 60 is cut in half.
     */
    if (anglediff >= 60.0f)
    {
        duration = (((anglediff - 60.0f) * 60.0f * 0.5f) / 60.0f) + 60.0f;
    }
    else if (anglediff <= 0.0f)
    {
        duration = 0.0f;
    }
    else
    {
        // this is a different `60` than the other values above!
        duration = (anglediff * 60.f) / 60.f;
    }

    return duration;
}


void bondviewStartPauseTransition(f32 duration) {
    g_CurrentPlayer->pause_transition_time = 0.0f;
    g_CurrentPlayer->pause_transition_duration = duration;
    g_CurrentPlayer->pause_state = 1;
}


void bondviewStartUnpauseTransition(f32 duration) {
    g_CurrentPlayer->pause_transition_time = 0.0f;
    g_CurrentPlayer->pause_transition_duration = duration;
    g_CurrentPlayer->pause_state = 2;
}


bool bondViewIsPauseTransitioning(void) {
    return (g_CurrentPlayer->pause_state != 0 && g_CurrentPlayer->pause_state != 3);
}


/**
 * Transition camera pitch from playing to watch menu (-40.0f degrees).
 * Then when the game is unpaused, transition the camera pitch back to its pitch before pausing began.
 */
void bondviewUpdatePauseTransition(void) {
    f32 prevverta;
    f32 frac;
    f32 weight;

    prevverta = g_CurrentPlayer->vv_verta;

    // Entering pause.
    if (g_CurrentPlayer->pause_state == 1) {
        g_CurrentPlayer->pause_transition_time += g_GlobalTimerDelta * watch_transition_time;

        if (g_CurrentPlayer->pause_transition_time < g_CurrentPlayer->pause_transition_duration) {
            // Cosine ease-in-out
            frac = g_CurrentPlayer->pause_transition_time / g_CurrentPlayer->pause_transition_duration;
            weight = (1.0f - cosf((frac * M_TAU_F) * 0.5f)) * 0.5f;

            g_CurrentPlayer->vv_verta = g_CurrentPlayer->pause_saved_verta
                + ((g_CurrentPlayer->pause_target_verta - g_CurrentPlayer->pause_saved_verta) * weight);
        } else {
            g_CurrentPlayer->vv_verta = g_CurrentPlayer->pause_target_verta;
            // Set pause state to paused.
            g_CurrentPlayer->pause_state = 3;
        }
    // Leaving pause.
    } else if (g_CurrentPlayer->pause_state == 2) {
        g_CurrentPlayer->pause_transition_time += g_GlobalTimerDelta * watch_transition_time;

        if (g_CurrentPlayer->pause_transition_time < g_CurrentPlayer->pause_transition_duration) {
            // Cosine ease-in-out
            frac = g_CurrentPlayer->pause_transition_time / g_CurrentPlayer->pause_transition_duration;
            weight = (1.0f - cosf((frac * M_TAU_F) * 0.5f)) * 0.5f;

            g_CurrentPlayer->vv_verta = g_CurrentPlayer->pause_target_verta
                + ((g_CurrentPlayer->pause_saved_verta - g_CurrentPlayer->pause_target_verta) * weight);
        } else {
            g_CurrentPlayer->vv_verta = g_CurrentPlayer->pause_saved_verta;
            // Set pause state to unpaused.
            g_CurrentPlayer->pause_state = 0;
        }
    }

    // Wrap vv_verta into [-180, 180)
    if (g_CurrentPlayer->vv_verta < -180.0f) {
        g_CurrentPlayer->vv_verta += 360.0f;
    } else if (g_CurrentPlayer->vv_verta >= 180.0f) {
        g_CurrentPlayer->vv_verta -= 360.0f;
    }

    /**
     * Calculate shortest angular velocity from previous frame,
     * scale it by g_GlobalTimerDelta,
     * clamp it to [-0.7, 0.7] so the pitch change is never too fast.
     */
    if (g_ClockTimer > 0) {
        g_CurrentPlayer->speedverta = g_CurrentPlayer->vv_verta - prevverta;

        if (g_CurrentPlayer->speedverta < 0.0f) {
            g_CurrentPlayer->speedverta += 360.0f;
        }

        if (g_CurrentPlayer->speedverta > 180.0f) {
            g_CurrentPlayer->speedverta -= 360.0f;
        }

        g_CurrentPlayer->speedverta /= g_GlobalTimerDelta + g_GlobalTimerDelta;

        if (g_CurrentPlayer->speedverta < -0.7f) {
            g_CurrentPlayer->speedverta = -0.7f;
        } else if (g_CurrentPlayer->speedverta > 0.7f) {
            g_CurrentPlayer->speedverta = 0.7f;
        }
    }
}


f32 bondViewGetPauseTransitionFrac(void) {

    // Entering pause
    if (g_CurrentPlayer->pause_state == 1) {
        return g_CurrentPlayer->pause_transition_time / g_CurrentPlayer->pause_transition_duration;
    }
    // Leaving pause
    if (g_CurrentPlayer->pause_state == 2) {
        return 1.0f - (g_CurrentPlayer->pause_transition_time / g_CurrentPlayer->pause_transition_duration);
    }
    // Fully paused
    if (g_CurrentPlayer->pause_state == 3) {
        return 1.0f;
    }
    // Unpaused
    return 0.0f;
}

void trigger_watch_zoom(f32 final,f32 time)
{
  g_CurrentPlayer->zoomintime = 0.00000000;
  g_CurrentPlayer->zoomintimemax = time;
  g_CurrentPlayer->zoominfovyold = g_CurrentPlayer->zoominfovy;
  g_CurrentPlayer->zoominfovynew = final;
}


f32 bondviewGetWatchZoomFovy(void) {

    if (g_CurrentPlayer->zoomintime < g_CurrentPlayer->zoomintimemax)
    {
        return g_CurrentPlayer->zoominfovynew;
    }

    return g_CurrentPlayer->zoominfovy;
}

/**
 * Triggers watch zoom if new value.
 *
 * @param zoominfovy: watch zoom fovy.
 *
 * Address 0x7F07E46C.
 */
void bondviewTriggerWatchZoom(f32 zoominfovy)
{
    if (bondviewGetWatchZoomFovy() != zoominfovy)
    {
        if (zoominfovy < g_CurrentPlayer->zoominfovy)
        {
            trigger_watch_zoom(zoominfovy, ((g_CurrentPlayer->zoominfovy - zoominfovy) * 15.0f) / 30.0f);

            return;
        }

        trigger_watch_zoom(zoominfovy, ((zoominfovy - g_CurrentPlayer->zoominfovy) * 15.0f) / 30.0f);
    }
}


/**
 * Trigger watch zoom with default angle.
 *
 * Address 0x7F07E504.
 */
void bondviewTriggerWatchZoomDefault(void)
{
    bondviewTriggerWatchZoom(60.0f);
}


/**
 * Address 0x7F07E52C.
 */
void bondviewZoomToWatchOnOpen(void)
{
    f32 f;

#if defined(VERSION_EU)
    f = ((6.09999990463f - g_CurrentPlayer->zoominfovy) * 45.0f) / -53.9000015259f;
#else
    f = ((5.9f - g_CurrentPlayer->zoominfovy) * 45.0f) / -54.1f;
#endif

    if (f < 0.0f)
    {
        f = -f;
    }

#if defined(VERSION_EU)
    trigger_watch_zoom(6.09999990463f, f);
#else
    trigger_watch_zoom(5.9f, f);
#endif

}



/**
 * Address 0x7F07E594.
 */
void bondviewZoomFromWatchOnExit(void)
{
    f32 f;

#if defined(VERSION_EU)
    f = ((60.0f - g_CurrentPlayer->zoominfovy) * 45.0f) / -53.9000015259f;
#else
    f = ((60.0f - g_CurrentPlayer->zoominfovy) * 45.0f) / -54.1f;
#endif

    if (f < 0.0f)
    {
        f = -f;
    }

    trigger_watch_zoom(60.0f, f);
}



s32 check_watch_page_transistion_running(void)
{
    return (g_CurrentPlayer->zoomintime < g_CurrentPlayer->zoomintimemax);
}


/**
 * Address 0x7F07E62C.
 */
void bondviewUpdateWatchZoomIn(void)
{
    if (g_CurrentPlayer->zoomintime < g_CurrentPlayer->zoomintimemax)
    {
        if ((g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5) || (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xc))
        {
#if defined(BUGFIX_R1)
            g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintime + (f32) jpD_800484D0;
#else
            g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintime + (f32) speedgraphframes;
#endif
        }
        else
        {
#if defined(BUGFIX_R1)
            g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintime + (jpD_800484D0 * watch_transition_time);
#else
            g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintime + (speedgraphframes * watch_transition_time);
#endif
        }

        if (g_CurrentPlayer->zoomintimemax < g_CurrentPlayer->zoomintime)
        {
            g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintimemax;
        }

        g_CurrentPlayer->zoominfovy =
            g_CurrentPlayer->zoominfovyold +
            (
                (g_CurrentPlayer->zoomintime *
                    (g_CurrentPlayer->zoominfovynew - g_CurrentPlayer->zoominfovyold)
                )
                / g_CurrentPlayer->zoomintimemax
            );
    }
    else
    {
        g_CurrentPlayer->zoomintime = g_CurrentPlayer->zoomintimemax;
        g_CurrentPlayer->zoominfovy = g_CurrentPlayer->zoominfovynew;
    }

    set_cur_player_fovy(g_CurrentPlayer->zoominfovy);
    viSetFovY(g_CurrentPlayer->zoominfovy);
}




/**
 * Address 0x7F07E740.
 */
f32 bondviewWatchAnimationRelated(void)
{
    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x4)
    {
        return ((45.0f - g_CurrentPlayer->zoomintimemax) + g_CurrentPlayer->zoomintime) / 45.0f;
    }

    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x6)
    {
        return (g_CurrentPlayer->zoomintimemax - g_CurrentPlayer->zoomintime) / 45.0f;
    }

    if ((g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5) || (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xc))
    {
        return 1.0f;
    }

    return 0.0f;
}





void sub_GAME_7F07E7CC(void) {
    ModelFileHeader *itemheader;

    itemheader = get_ptr_itemheader_in_hand(1);
    modelCalculateRwDataLen(itemheader);
#ifndef VERSION_EU
    if (0x32 < itemheader->numRecords) {
        return_null();
    }
#endif
    animInit(&g_CurrentPlayer->something_with_watch_object_instance, itemheader, g_CurrentPlayer->watchRwPool);
#ifdef GEVR
    /* the watch arm's own record in GoldenEye's table, as the cartridge reads it in a hack campaign too (cobjdata.c) */
    modelSetScale(&g_CurrentPlayer->something_with_watch_object_instance, g_gevrRetailChrRecords[41].scale * 0.10000001f);
#else
    modelSetScale(&g_CurrentPlayer->something_with_watch_object_instance, c_item_entries[41].scale * 0.10000001f);
#endif
    modelSetAnimation(&g_CurrentPlayer->something_with_watch_object_instance, (ModelAnimation *)&ptr_animation_table->data[(uintptr_t)&ANIM_DATA_bond_watch], 0, 0.0f, 0.5f * watch_transition_time, 0.0f);
    g_CurrentPlayer->step_in_view_watch_animation = 0;
}





/**
 * Address 0x7F07E8B0.
 */
void bondviewSetPauseWatchRelated(f32 arg0)
{
    if (g_CurrentPlayer->step_in_view_watch_animation == 0)
    {
        g_CurrentPlayer->pause_watch_related_scaled = 20.0f / arg0;
    }
    else
    {
        g_CurrentPlayer->pause_watch_related_scaled = (20.0f - g_CurrentPlayer->something_with_watch_object_instance.animframe1) / arg0;
    }

    g_CurrentPlayer->step_in_view_watch_animation = 1;
    g_CurrentPlayer->pause_watch_related = arg0;
}




/**
 * Address 0x7F07E910.
 */
void bondviewSetPauseWatchRelatedAlt(f32 arg0)
{
    if (g_CurrentPlayer->step_in_view_watch_animation == 3)
    {
        g_CurrentPlayer->pause_watch_related_scaled = 20.0f / arg0;
    }
    else
    {
        g_CurrentPlayer->pause_watch_related_scaled = g_CurrentPlayer->something_with_watch_object_instance.animframe1 / arg0;
    }

    g_CurrentPlayer->step_in_view_watch_animation = 2;
    g_CurrentPlayer->pause_watch_related = arg0;
}





/**
 * Address 0x7F07E964.
 */
void bondviewStepWatchAnimation(void)
{
    if ((g_CurrentPlayer->step_in_view_watch_animation != 0) && (g_CurrentPlayer->step_in_view_watch_animation != 3))
    {
        if (g_CurrentPlayer->step_in_view_watch_animation == 1)
        {
            g_CurrentPlayer->pause_animation_counter += g_GlobalTimerDelta * watch_transition_time * g_CurrentPlayer->pause_watch_related_scaled;

            if (g_CurrentPlayer->pause_animation_counter > 20.0f)
            {
                g_CurrentPlayer->pause_animation_counter = 20.0f;
                g_CurrentPlayer->step_in_view_watch_animation = 3;
            }
        }
        else if (g_CurrentPlayer->step_in_view_watch_animation == 2)
        {
            g_CurrentPlayer->pause_animation_counter -= g_GlobalTimerDelta * watch_transition_time * g_CurrentPlayer->pause_watch_related_scaled;

            if (g_CurrentPlayer->pause_animation_counter < 0.0f)
            {
                g_CurrentPlayer->pause_animation_counter = 0.0f;
                g_CurrentPlayer->step_in_view_watch_animation = 0;
            }
        }

        modelSetAnimFrame2((void*)&g_CurrentPlayer->something_with_watch_object_instance, g_CurrentPlayer->pause_animation_counter, 0.0f);
    }
}






/**
 * Address 0x7F07EA78.
 */
f32 bondviewGetPauseAnimationPercent(void)
{
    if ((g_CurrentPlayer->step_in_view_watch_animation == 1) || (g_CurrentPlayer->step_in_view_watch_animation == 2))
    {
        return g_CurrentPlayer->pause_animation_counter / 20.0f;
    }

    if (g_CurrentPlayer->step_in_view_watch_animation == 3)
    {
        return 1.0f;
    }

    return 0.0f;
}




void set_BONDdata_outside_watch_menu_flag(s32 arg0) {
    g_CurrentPlayer->outside_watch_menu = arg0;
}

s32 get_BONDdata_outside_watch_menu_flag(void) {
    return g_CurrentPlayer->outside_watch_menu;
}





void bondviewPlayerStopAudioForPause(void)
{
    struct hand *hand;
	s32 i;
    ObjectRecord *obj;
    PropRecord *prop;

    deactivate_alarm_sound_effect();
    check_deactivate_gas_sound();

    for (i = 0; i < 2; i++)
    {
        hand = &g_CurrentPlayer->hands[i];

        if (hand->audioHandle && sndGetPlayingState(hand->audioHandle) != AL_STOPPED) {
			sndDeactivate(hand->audioHandle);
		}
    }

    for (i = 0; i < 2; i++)
    {
        if (g_TankSfxState[i] && sndGetPlayingState(g_TankSfxState[i]) != AL_STOPPED) {
			sndDeactivate(g_TankSfxState[i]);
		}
    }

    for (prop = chrpropGetActiveTail(); prop; prop = prop->prev)
    {
        if (prop->type != PROP_TYPE_DOOR && prop->type == PROP_TYPE_OBJ)
        {
            obj = prop->obj;

            if (obj->type == PROPDEF_VEHICHLE)
            {
                VehichleRecord *vehicle = (VehichleRecord *)prop->obj;
                if (vehicle->Sound && sndGetPlayingState(vehicle->Sound) != AL_STOPPED) {
                    sndDeactivate(vehicle->Sound);
                }
            }
            else if (obj->type == PROPDEF_AIRCRAFT)
            {
                AircraftRecord *aircraft = (AircraftRecord *)prop->obj;
                if (aircraft->Sound && sndGetPlayingState(aircraft->Sound) != AL_STOPPED) {
                    sndDeactivate(aircraft->Sound);
                }
            }

            if(1);
        }
    }
}





/**
 * US address 7F07EC54.
 * JP address 7F07F260.
 * EU address 7F07ECF4.
*/
void bondviewWatchAnimationTick(void)
{
#if defined(VERSION_EU)
    #define WATCH_VAR_LOWER 14
    #define WATCH_VAR_UPPER 29
#else
    #define WATCH_VAR_LOWER 17
    #define WATCH_VAR_UPPER 35
#endif

    s32 sp3c;
    s32 sp38;
    s32 sp34;
    f32 sp30;
    f32 sp2c;
    f32 sp28;
    f32 sp24;
    f32 sp20;

    if (g_CurrentPlayer->watch_animation_state)
    {
        sp34 = getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TRIGGER || GEVR_ITEM_AS(getCurrentPlayerWeaponId(GUNRIGHT)) == ITEM_WATCHLASER;
        sp3c = sp34;

#if defined (VERSION_US)
        sp38 = WATCH_VAR_LOWER;

        if (sp34)
        {
            sp38 = WATCH_VAR_UPPER;
        }
#else
        sp38 = (sp34) ? WATCH_VAR_UPPER : WATCH_VAR_LOWER;
#endif

        g_CurrentPlayer->timer_1C4 += g_ClockTimer;
        g_CurrentPlayer->watch_pause_time += 1;
        g_CurrentPlayer->pausing_flag = FALSE;

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x1)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                draw_item_in_hand(GUNLEFT, ITEM_SUIT_LF_HAND);
            }
            else if (g_CurrentPlayer->watch_pause_time == 2)
            {
                if (sp34)
                {
                    draw_item_in_hand(GUNRIGHT, ITEM_UNARMED);
                }
            }
            else
            {
                if (
                    (get_item_in_hand_or_watch_menu(1) == ITEM_SUIT_LF_HAND)
                    && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                    && (
                        (sp34 == 0)
                        || (
                            (get_item_in_hand_or_watch_menu(0) == ITEM_UNARMED)
                            && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED)))
                    && (g_CurrentPlayer->timer_1C4 >= sp38))
                {
                    g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x2;
                    g_CurrentPlayer->watch_pause_time = 1;
                    g_CurrentPlayer->timer_1C4 = 0;
                }
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x2)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                gunSetSightVisible(GUNAMMOREASON_DAMAGE, FALSE);
                gunSetGunAmmoVisible(GUNSIGHTREASON_NOCONTROL, FALSE);
                hudmsgsSetOff(PLAYERFLAG_LOCKCONTROLS);
                bondviewSetUpperTextDisplayFlag(PLAYERFLAG_LOCKCONTROLS);
                countdownTimerSetVisible(4, 0);

                if ((g_CurrentPlayer->pause_state == 0) || (g_CurrentPlayer->pause_state == 2) || (g_CurrentPlayer->pause_state == 3))
                {
                    sp20 = bondviewSetupPauseTransition(TRUE);

                    if (sp20 < 30.0f)
                    {
                        sp20 = 30.0f;
                    }

                    bondviewStartPauseTransition(sp20);
                }
            }

            if ((g_CurrentPlayer->pause_transition_duration - g_CurrentPlayer->pause_transition_time) < 30.0f)
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x3;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;

                sub_GAME_7F07E7CC();
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x3)
        {
            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                sp30 = 40.0f;

                if ((g_CurrentPlayer->step_in_view_watch_animation != 0) && (g_CurrentPlayer->step_in_view_watch_animation != 3))
                {
                    sp30 = ((20.0f - g_CurrentPlayer->something_with_watch_object_instance.animframe1) * 40.0f) / 20.0f;
                }

                if ((g_CurrentPlayer->pause_state == 0) || (g_CurrentPlayer->pause_state == 2) || (g_CurrentPlayer->pause_state == 3))
                {
                    sp2c = bondviewSetupPauseTransition(TRUE);
                    sp20 = sp30 - 10.0f;

                    if (sp2c < sp20)
                    {
                        sp2c = sp20;
                    }

                    bondviewStartPauseTransition(sp2c);

                    sp20 = sp2c + 10.0f;

                    if (sp30 < sp20)
                    {
                        sp30 = sp20;
                    }
                }

                bondviewSetPauseWatchRelated(sp30);
            }

            if (
                ((g_CurrentPlayer->step_in_view_watch_animation != 0) && (g_CurrentPlayer->step_in_view_watch_animation != 3))
                ||
                bondViewIsPauseTransitioning()
                )
            {
                g_CurrentPlayer->pausing_flag = TRUE;
            }
            else
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x4;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x4)
        {
            if ((g_CurrentPlayer->watch_pause_time == 1) && (g_CurrentPlayer->field_21C != 0))
            {
                sndPlaySfx(g_musicSfxBufferPtr, WATCH_ON_SFX, NULL);
                g_CurrentPlayer->field_21C = 0;
            }

            bondviewZoomToWatchOnOpen();

            if (check_watch_page_transistion_running() != 0)
            {
                g_CurrentPlayer->pausing_flag = TRUE;
            }
            else
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x5;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;
                g_CurrentPlayer->field_21C = 1;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5)
        {
            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                sub_GAME_7F0C1310();
            }

            g_CurrentPlayer->pausing_flag = TRUE;
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xc)
        {
            g_CurrentPlayer->pausing_flag = TRUE;

            if (g_CurrentPlayer->watch_pause_time >= 3)
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x6;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;
                sndPlaySfx(g_musicSfxBufferPtr, WATCH_OFF_SFX, NULL);
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x6)
        {
            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                bondviewZoomFromWatchOnExit();
                if (sp34)
                {
                    draw_item_in_hand(GUNRIGHT, ITEM_UNARMED);
                }
                else
                {
                    sub_GAME_7F05DAE4(0);
                }
            }
            if (check_watch_page_transistion_running())
            {
                g_CurrentPlayer->pausing_flag = TRUE;
            }
            else
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x7;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;
                g_CurrentPlayer->field_21C = 1;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x7)
        {
            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                sp28 = 40.0f;
                sp24 = bondviewSetupPauseTransition(FALSE);

                if ((g_CurrentPlayer->step_in_view_watch_animation != 0) && (g_CurrentPlayer->step_in_view_watch_animation != 3))
                {
                    sp28 = (g_CurrentPlayer->something_with_watch_object_instance.animframe1 * 40.0f) / 20.0f;
                }

                sp20 = sp28 + 20.0f;

                if (sp24 < sp20)
                {
                    sp24 = sp20;
                }

                bondviewStartUnpauseTransition(sp24);
                bondviewSetPauseWatchRelatedAlt(sp28);
            }

            if ((g_CurrentPlayer->step_in_view_watch_animation != 0) && (g_CurrentPlayer->step_in_view_watch_animation != 3))
            {
                g_CurrentPlayer->pausing_flag = TRUE;
            }
            else
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x8;
                g_CurrentPlayer->watch_pause_time = 1;
                g_CurrentPlayer->timer_1C4 = 0;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x8)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (g_CurrentPlayer->watch_pause_time == 1)
            {

                if ((get_item_in_hand_or_watch_menu(GUNLEFT) != getCurrentPlayerWeaponId(GUNLEFT)) && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED))
                {
                    draw_item_in_hand(GUNLEFT, getCurrentPlayerWeaponId(GUNLEFT));
                }

                if (sp3c)
                {
                    if ((get_item_in_hand_or_watch_menu(GUNRIGHT) != getCurrentPlayerWeaponId(GUNRIGHT)) && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED))
                    {
                        draw_item_in_hand(GUNRIGHT, getCurrentPlayerWeaponId(GUNRIGHT));
                    }
                }
            }
            else if (!bondViewIsPauseTransitioning())
            {
                if (
                    (get_item_in_hand_or_watch_menu(GUNLEFT) == getCurrentPlayerWeaponId(GUNLEFT))
                    && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                    && (
                        (sp3c == 0)
                        || (((get_item_in_hand_or_watch_menu(GUNRIGHT) == getCurrentPlayerWeaponId(GUNRIGHT))) && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED))))
                {
                    sub_GAME_7F05DAE4(1);

                    if (sp3c)
                    {
                        sub_GAME_7F05DAE4(0);
                    }

                    gunSetSightVisible(GUNAMMOREASON_DAMAGE, TRUE);
                    gunSetGunAmmoVisible(GUNSIGHTREASON_NOCONTROL, TRUE);
                    hudmsgsSetOn(1);
                    bondviewClearUpperTextDisplayFlag(1);
                    countdownTimerSetVisible(4, 1);

                    g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x0;
                    g_CurrentPlayer->watch_pause_time = 0;
                    g_CurrentPlayer->timer_1C4 = 0;
                }
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x9)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (
                (getCurrentPlayerWeaponId(GUNLEFT) != get_item_in_hand_or_watch_menu(GUNLEFT))
                && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                && (
                    (sp3c == 0)
                    || (((getCurrentPlayerWeaponId(GUNRIGHT) != get_item_in_hand_or_watch_menu(GUNRIGHT))) && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED))))
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x8;
                g_CurrentPlayer->watch_pause_time = 0;
                g_CurrentPlayer->timer_1C4 = 0;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xa)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (g_CurrentPlayer->watch_pause_time == 1)
            {
                bondviewStartUnpauseTransition(bondviewSetupPauseTransition(FALSE));
            }

            if (
                (getCurrentPlayerWeaponId(GUNLEFT) != get_item_in_hand_or_watch_menu(GUNLEFT))
                && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                && (
                    (sp3c == 0)
                    || (((getCurrentPlayerWeaponId(GUNRIGHT) != get_item_in_hand_or_watch_menu(GUNRIGHT))) && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED))))
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x8;
                g_CurrentPlayer->watch_pause_time = 0;
                g_CurrentPlayer->timer_1C4 = 0;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xb)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (
                (getCurrentPlayerWeaponId(GUNLEFT) == get_item_in_hand_or_watch_menu(GUNLEFT))
                && (Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                && (
                    (sp3c == 0)
                    || (
                        ( (getCurrentPlayerWeaponId(GUNRIGHT) == get_item_in_hand_or_watch_menu(GUNRIGHT)))
                        && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED))))
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x1;
                g_CurrentPlayer->watch_pause_time = 0;
                g_CurrentPlayer->timer_1C4 = 0;
            }
        }

        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xd)
        {
            g_CurrentPlayer->pausing_flag = FALSE;

            if (Gun_hand_without_item(GUNLEFT)
                && Gun_hand_without_item(GUNRIGHT))
            {
                if ((g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_LOWER)
                    && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP)
                    && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD)
                    && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_RAISE))
                {
                    g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x1;
                    g_CurrentPlayer->watch_pause_time = 0;
                    g_CurrentPlayer->timer_1C4 = 0;
                }
            }
        }

        bondviewUpdatePauseTransition();
        bondviewStepWatchAnimation();
        bondviewUpdateWatchZoomIn();
    }

#ifdef GEVR
    /*
     * Co-op (#94): the watch stops nobody's clock: the lock (lv.c) would stop
     * the guards the host runs for everyone. This player stands still instead
     * (MoveBond), and the watch's own input reads this headset's controller
     * (options.c).
     */
    if (gevrCoopActive())
    {
        if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5)
        {
            sub_GAME_7F0A6A80();
        }
        lvlSetControlsLockedFlag(FALSE);
    }
    else
#endif
    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5)
    {
        lvlSetControlsLockedFlag(TRUE);
        sub_GAME_7F0A6A80();
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xc)
    {
        lvlSetControlsLockedFlag(TRUE);
    }
    else
    {
        lvlSetControlsLockedFlag(FALSE);
    }

#undef WATCH_VAR_LOWER
#undef WATCH_VAR_UPPER
}


void set_open_close_solo_watch_menu_to1(void) 
{
    g_CurrentPlayer->open_close_solo_watch_menu = TRUE;
}


/**
 * US address 7F07F874.
 * EU address 7F07F918.
*/
void trigger_solo_watch_menu(s32 arg0)
{
    struct WatchVertex *ptr_a;
    Gfx *ptr_b;
    struct WatchVertex *next;
    struct WatchVertex *ptr_copy;
    s32 i;

    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
    {
        if (arg0 == 0)
        {
            watch_transition_time *= 1.1f;
            if (watch_transition_time > 1.7f)
            {
                watch_transition_time = 1.7f;
            }

            if ((Gun_hand_without_item(GUNLEFT) != ITEM_UNARMED)
                && (Gun_hand_without_item(GUNRIGHT) != ITEM_UNARMED)
                && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_LOWER)
                && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP)
                && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD)
                && (g_CurrentPlayer->hands[GUNLEFT].weapon_action_state != GUN_ANIM_STATE_SWITCH_RAISE))
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x1;
            }
            else
            {
                g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0xd;
            }

            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;

            bondviewInitPauseTransition();
            bondviewTriggerWatchZoomDefault();

            hudMakeDamageSegments(&g_CurrentPlayer->armor_display_values, 23*2, 1, currentPlayerGetArmor());
            buildGaugeBarDL(&g_CurrentPlayer->watch_body_armor_bar_gdl, OS_K0_TO_PHYSICAL(&g_CurrentPlayer->armor_display_values), 0x2E);

            hudMakeDamageSegments(&g_CurrentPlayer->health_display_values, 23*2, -1, currentPlayerGetHealth());
            buildGaugeBarDL(&g_CurrentPlayer->watch_health_bar_gdl, OS_K0_TO_PHYSICAL(&g_CurrentPlayer->health_display_values), 0x2E);

            sub_GAME_7F0A69A8();

            /**
             * This section is for rendering the selected screen rectangles.
            */
            ptr_b = g_CurrentPlayer->buffer_for_watch_greenbackdrop_DL; // Gfx
            ptr_a = &g_CurrentPlayer->buffer_for_watch_greenbackdrop_vertices->vtx[0]; // struct WatchRectangle

            for (i=0;
                i<(WATCH_NUMBER_SCREENS * WATCH_SCREEN_SELECT_RECTANGLE_HSTEP);
                i+=WATCH_SCREEN_SELECT_RECTANGLE_HSTEP)
            {
                // Note: colors are set here but overwritten in watch.c set_page_rectangle_colors
                ptr_copy = ptr_a;
                ptr_a = setup_watch_rectangles(ptr_a, i, 0, 0x64, 0x14, -0x12B, 0x136);
                ptr_b = sub_GAME_7F0A3B40(ptr_b, OS_K0_TO_PHYSICAL(ptr_copy));
            }

            gSPEndDisplayList(ptr_b);
            /**
             * End watch screen select rectangles.
            */

            /**
             * This section is related to rendering static on the watch menu.
             * Static is defined by a horizontal bar in the middle of the screen.
            */
            ptr_a = &g_CurrentPlayer->buffer_for_watch_static_vertices->vtx[0]; // struct WatchRectangle
            ptr_b = g_CurrentPlayer->buffer_for_watch_static_DL; // Gfx

            ptr_copy = &g_CurrentPlayer->buffer_for_watch_static_vertices->vtx[0];
            next = setup_watch_rectangles(ptr_a, 0, 0, 0x398, 0x14, -0x1CC, 0);
            ptr_b = sub_GAME_7F0A3B40(ptr_b, OS_K0_TO_PHYSICAL(ptr_copy));

            gSPEndDisplayList(ptr_b);
            /**
             * End watch static section.
            */
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x1)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x9;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x2)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0xa;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x3)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x7;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x4)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x6;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5)
    {
        deleteCurrentSelectedFolder();
        sub_GAME_7F0C1340();
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0xc;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
        g_CurrentPlayer->open_close_solo_watch_menu = FALSE;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xc)
    {
        // removed
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x6)
    {
        if (arg0 == 0)
        {
            g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x4;
            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;
            sub_GAME_7F0A69A8();
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x7)
    {
        if (arg0 == 0)
        {
            g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x3;
            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;
            sub_GAME_7F0A69A8();
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x8)
    {
        if (arg0 == 0)
        {
            g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0xb;
            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;
            sub_GAME_7F0A69A8();
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x9)
    {
        if (arg0 == 0)
        {
            g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x1;
            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xa)
    {
        if (arg0 == 0)
        {
            g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x1;
            g_CurrentPlayer->watch_pause_time = 0;
            g_CurrentPlayer->timer_1C4 = 0;
        }
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xb)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x8;
        g_CurrentPlayer->watch_pause_time = 0;
        g_CurrentPlayer->timer_1C4 = 0;
    }
    else if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0xd)
    {
        g_CurrentPlayer->watch_animation_state = WATCH_ANIMATION_0x0;
    }
}

/**
 * US address 7F07FCC4.
 * Perfect Dark bwalkUpdateSpeedSideways.
*/
void bondviewUpdateSpeedSideways(s32 arg0) {
    if (arg0 == -1) {
        g_CurrentPlayer->speedstrafe = (g_CurrentPlayer->speedstrafe - g_GlobalTimerDelta);
        if (g_CurrentPlayer->speedstrafe < -1.0f) {
            g_CurrentPlayer->speedstrafe = -1.0f;
        }
    }
    else {
        if (arg0 == 1) {
            g_CurrentPlayer->speedstrafe = (g_CurrentPlayer->speedstrafe + g_GlobalTimerDelta);
            if (1.0f < g_CurrentPlayer->speedstrafe) {
                g_CurrentPlayer->speedstrafe = 1.0f;
            }
        } else {
            if (0.0f < g_CurrentPlayer->speedstrafe) {
                g_CurrentPlayer->speedstrafe = (g_CurrentPlayer->speedstrafe - g_GlobalTimerDelta);
                if (g_CurrentPlayer->speedstrafe < 0.0f) {
                    g_CurrentPlayer->speedstrafe = 0.0f;
                }
            } else {
                g_CurrentPlayer->speedstrafe = (g_CurrentPlayer->speedstrafe + g_GlobalTimerDelta);
                if (0.0f < g_CurrentPlayer->speedstrafe) {
                    g_CurrentPlayer->speedstrafe = 0.0f;
                }
            }
        }
    }
    g_CurrentPlayer->speedsideways = g_CurrentPlayer->speedstrafe;
}

/**
 * US address 7F07FE1C.
 * Perfect Dark bwalkUpdateSpeedForwards.
*/
void bondviewUpdateSpeedForwards(s32 arg0) {
    if (arg0 == 1) {
        g_CurrentPlayer->speedgo = (g_CurrentPlayer->speedgo + g_GlobalTimerDelta);
        if (1.0f < g_CurrentPlayer->speedgo) {
            g_CurrentPlayer->speedgo = 1.0f;
        }
    } else {
        if (arg0 == -1) {
            g_CurrentPlayer->speedgo = (g_CurrentPlayer->speedgo - g_GlobalTimerDelta);
            if (g_CurrentPlayer->speedgo < -1.0f) {
                g_CurrentPlayer->speedgo = -1.0f;
            }
        } else {
            if (0.0f < g_CurrentPlayer->speedgo) {
                g_CurrentPlayer->speedgo = (g_CurrentPlayer->speedgo - g_GlobalTimerDelta);
                if (g_CurrentPlayer->speedgo < 0.0f) {
                    g_CurrentPlayer->speedgo = 0.0f;
                }
            } else {
                g_CurrentPlayer->speedgo = (g_CurrentPlayer->speedgo + g_GlobalTimerDelta);
                if (0.0f < g_CurrentPlayer->speedgo) {
                    g_CurrentPlayer->speedgo = 0.0f;
                }
            }
        }
    }
    g_CurrentPlayer->speedforwards = g_CurrentPlayer->speedgo;
}

/**
 * US address 7F07FF74.
 * Duplicate of sub_GAME_7F080228.
*/
f32 sub_GAME_7F07FF74(f32 value) {
    if (value > 0) {
        return (viGetFovY() * value * -0.7f) / FOV_Y_F;
    }

    if (value < 0) {
        return (viGetFovY() * -value * 0.7f) / FOV_Y_F;
    }

    return 0;
}


/**
 * Address 0x7F080010.
 */
void bondviewCurrentPlayerUpdateSpeedVerta(f32 value)
{
    f32 mult = viGetFovY() / FOV_Y_F;
    f32 limit = sub_GAME_7F07FF74(value);

    if (value > 0.0f)
    {
        if (g_CurrentPlayer->speedverta > 0.0f)
        {
            g_CurrentPlayer->speedverta -= (0.05f * g_GlobalTimerDelta * mult);
        }
        else
        {
            g_CurrentPlayer->speedverta -= (0.0125f * g_GlobalTimerDelta * mult);
        }

        if (g_CurrentPlayer->speedverta < limit)
        {
            g_CurrentPlayer->speedverta = limit;
        }
    }
    else if (value < 0.0f)
    {
        if (g_CurrentPlayer->speedverta < 0.0f)
        {
            g_CurrentPlayer->speedverta += (0.05f * g_GlobalTimerDelta * mult);
        }
        else
        {
            g_CurrentPlayer->speedverta += (0.0125f * g_GlobalTimerDelta * mult);
        }

        if (g_CurrentPlayer->speedverta > limit)
        {
            g_CurrentPlayer->speedverta = limit;
        }
    }
    else
    {
        if (g_CurrentPlayer->speedverta > limit)
        {
            g_CurrentPlayer->speedverta -= (0.05f * g_GlobalTimerDelta * mult);

            if (g_CurrentPlayer->speedverta < limit)
            {
                g_CurrentPlayer->speedverta = limit;
            }
        }
        else
        {
            g_CurrentPlayer->speedverta += (0.05f * g_GlobalTimerDelta * mult);

            if (g_CurrentPlayer->speedverta > limit)
            {
                g_CurrentPlayer->speedverta = limit;
            }
        }
    }
}



/**
 * US address 7F080228.
 * Duplicate of sub_GAME_7F07FF74.
*/
f32 sub_GAME_7F080228(f32 arg0) {
    if (0.0f < arg0) {
        return (viGetFovY() * arg0 * -0.7f) / FOV_Y_F;
    } else if (arg0 < 0.0f) {
        return (viGetFovY() * -arg0 * 0.7f) / FOV_Y_F;
    } else {
        return 0.0f;
    }
}

/**
 * Address 0x7F0802C4.
 */
void bondviewCurrentPlayerUpdateSpeedTheta(f32 value)
{
    f32 mult = viGetFovY() / FOV_Y_F;
    f32 limit = sub_GAME_7F080228(value);

    if (value > 0.0f)
    {
        if (g_CurrentPlayer->speedtheta > 0.0f)
        {
            g_CurrentPlayer->speedtheta -= (0.05f * g_GlobalTimerDelta * mult);
        }
        else
        {
            g_CurrentPlayer->speedtheta -= (0.0125f * g_GlobalTimerDelta * mult);
        }

        if (g_CurrentPlayer->speedtheta < limit)
        {
            g_CurrentPlayer->speedtheta = limit;
        }
    }
    else if (value < 0.0f)
    {
        if (g_CurrentPlayer->speedtheta < 0)
        {
            g_CurrentPlayer->speedtheta += (0.05f * g_GlobalTimerDelta * mult);
        }
        else
        {
            g_CurrentPlayer->speedtheta += (0.0125f * g_GlobalTimerDelta * mult);
        }

        if (limit < g_CurrentPlayer->speedtheta)
        {
            g_CurrentPlayer->speedtheta = limit;
        }
    }
    else
    {
        if (limit < g_CurrentPlayer->speedtheta)
        {
            g_CurrentPlayer->speedtheta -= (0.05f * g_GlobalTimerDelta * mult);

            if (g_CurrentPlayer->speedtheta < limit)
            {
                g_CurrentPlayer->speedtheta = limit;
            }
        }
        else
        {
            g_CurrentPlayer->speedtheta += (0.05f * g_GlobalTimerDelta * mult);

            if (limit < g_CurrentPlayer->speedtheta)
            {
                g_CurrentPlayer->speedtheta = limit;
            }
        }
    }
}


Gfx *currentPlayerDrawFade(Gfx *gdl)
{
    f32 frac = g_CurrentPlayer->colourscreenfrac;
    s32 r = g_CurrentPlayer->colourscreenred;
    s32 g = g_CurrentPlayer->colourscreengreen;
    s32 b = g_CurrentPlayer->colourscreenblue;
    if ((cameraFrameCounter1 != 0) || (cameraFrameCounter2 != 0)) {
        frac = 1.0f;
        b = 0;
        g = 0;
        r = 0;
    }
    if (frac > 0) {
        gDPPipeSync(gdl++);
        gDPSetCycleType(gdl++, G_CYC_1CYCLE);
        gDPSetColorDither(gdl++, G_CD_DISABLE);
        gDPSetTexturePersp(gdl++, G_TP_NONE);
        gDPSetAlphaCompare(gdl++, G_AC_NONE);
        gDPSetTextureLOD(gdl++, G_TL_TILE);
        gDPSetTextureFilter(gdl++, G_TF_BILERP);
        gDPSetTextureConvert(gdl++, G_TC_FILT);
        gDPSetTextureLUT(gdl++, G_TT_NONE);
        gDPSetRenderMode(gdl++, G_RM_CLD_SURF, G_RM_CLD_SURF2);
        gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
        gDPSetPrimColor(gdl++, 0, 0, r, g, b, (s32)(frac * 255.0f));
        gDPFillRectangle(gdl++, viGetViewLeft(), viGetViewTop(), (viGetViewLeft() + viGetViewWidth()), (viGetViewTop() + viGetViewHeight()));
        gDPPipeSync(gdl++);
        gDPSetColorDither(gdl++, G_CD_BAYER);
        gDPSetTexturePersp(gdl++, G_TP_PERSP);
        gDPSetTextureLOD(gdl++, G_TL_LOD);
    }

    return gdl;
}

void currentPlayerSetFadeColour(s32 r, s32 g, s32 b, f32 frac) {
    g_CurrentPlayer->colourscreenred = r;
    g_CurrentPlayer->colourscreengreen = g;
    g_CurrentPlayer->colourscreenblue = b;
    g_CurrentPlayer->colourscreenfrac = frac;
}

void currentPlayerAdjustFade(f32 maxfadetime, s32 r, s32 g, s32 b, f32 frac)
{
    g_CurrentPlayer->colourfadetime60    = 0;
    g_CurrentPlayer->colourfadetimemax60 = maxfadetime;
    g_CurrentPlayer->colourfaderedold    = g_CurrentPlayer->colourscreenred;
    g_CurrentPlayer->colourfaderednew    = r;
    g_CurrentPlayer->colourfadegreenold  = g_CurrentPlayer->colourscreengreen;
    g_CurrentPlayer->colourfadegreennew  = g;
    g_CurrentPlayer->colourfadeblueold   = g_CurrentPlayer->colourscreenblue;
    g_CurrentPlayer->colourfadebluenew   = b;
    g_CurrentPlayer->colourfadefracold   = g_CurrentPlayer->colourscreenfrac;
    g_CurrentPlayer->colourfadefracnew   = frac;
}

void currentPlayerSetFadeFrac(f32 maxfadetime, f32 frac)
{
    currentPlayerAdjustFade(maxfadetime, g_CurrentPlayer->colourscreenred, g_CurrentPlayer->colourscreengreen, g_CurrentPlayer->colourscreenblue, frac);
}

bool currentPlayerIsFadeComplete(void)
{
	return g_CurrentPlayer->colourfadetimemax60 < 0;
}

void currentPlayerUpdateColourScreenProperties(void)
{
    if (g_CurrentPlayer->colourfadetimemax60 >= 0)
    {
        g_CurrentPlayer->colourfadetime60 += g_GlobalTimerDelta;

        if (g_CurrentPlayer->colourfadetime60 < g_CurrentPlayer->colourfadetimemax60)
        {
            f32 mult                           = g_CurrentPlayer->colourfadetime60 / g_CurrentPlayer->colourfadetimemax60;
            g_CurrentPlayer->colourscreenfrac  = g_CurrentPlayer->colourfadefracold + (g_CurrentPlayer->colourfadefracnew - g_CurrentPlayer->colourfadefracold) * mult;
            g_CurrentPlayer->colourscreenred   = g_CurrentPlayer->colourfaderedold + (s32)((g_CurrentPlayer->colourfaderednew - g_CurrentPlayer->colourfaderedold) * mult);
            g_CurrentPlayer->colourscreengreen = g_CurrentPlayer->colourfadegreenold + (s32)((g_CurrentPlayer->colourfadegreennew - g_CurrentPlayer->colourfadegreenold) * mult);
            g_CurrentPlayer->colourscreenblue  = g_CurrentPlayer->colourfadeblueold + (s32)((g_CurrentPlayer->colourfadebluenew - g_CurrentPlayer->colourfadeblueold) * mult);
            return;
        }

        g_CurrentPlayer->colourscreenfrac    = g_CurrentPlayer->colourfadefracnew;
        g_CurrentPlayer->colourscreenred     = g_CurrentPlayer->colourfaderednew;
        g_CurrentPlayer->colourscreengreen   = g_CurrentPlayer->colourfadegreennew;
        g_CurrentPlayer->colourscreenblue    = g_CurrentPlayer->colourfadebluenew;
        g_CurrentPlayer->colourfadetimemax60 = -1;
    }
}

void currentPlayerStartChrFade(f32 duration60, f32 targetfrac)
{
    ChrRecord *chr = g_CurrentPlayer->prop->chr;

    if (chr)
    {
        g_CurrentPlayer->bondfadetime60    = 0;
        g_CurrentPlayer->bondfadetimemax60 = duration60;
        g_CurrentPlayer->bondfadefracold   = chr->fadealpha / 255.0f;
        g_CurrentPlayer->bondfadefracnew   = targetfrac;
    }
}

void currentPlayerTickChrFade(void)
{
    if (g_CurrentPlayer->bondfadetimemax60 >= 0)
    {
        ChrRecord *chr = g_CurrentPlayer->prop->chr;
        f32        frac;

        g_CurrentPlayer->bondfadetime60 += g_GlobalTimerDelta;

        if (g_CurrentPlayer->bondfadetime60 < g_CurrentPlayer->bondfadetimemax60)
        {
            frac = g_CurrentPlayer->bondfadefracold + (g_CurrentPlayer->bondfadefracnew - g_CurrentPlayer->bondfadefracold) * g_CurrentPlayer->bondfadetime60 / g_CurrentPlayer->bondfadetimemax60;
        }
        else
        {
            frac = g_CurrentPlayer->bondfadefracnew;
            g_CurrentPlayer->bondfadetimemax60 = -1;
        }

        if (chr)
        {
            chr->fadealpha = (s8)(frac * 255);
        }
    }
}

/**
 * Will apply a move animation update. The pass through call to bheadUpdate is
 * what allows Bond to move. This will also trigger the death animation once
 * Bond dies. This chooses a random death animation from g_bondviewBondDeathAnimations.
 * Address 0x7F080B34.
*/
void bondviewMoveAnimationTick(f32 speed, f32 speedforwards, f32 speedsideways)
{
    f32 percent_speed;
    Mtxf sp8C;
    Mtxf sp4C;

    percent_speed = 0.0f;

    if (g_CurrentPlayer->bonddead == 0)
    {
        bheadAdjustAnimation(speed);

        if (speed != 0.0f)
        {
            percent_speed = speedforwards / speed;
        }
        else if (speedforwards == 0.0f)
        {
            //
        }
    }
    else
    {
        if (g_CurrentPlayer->startnewbonddie)
        {
            // HACK: ptr_animation_table dereference addition is backwards.
            // this should be:
            // ptr_animation_table->data[g_bondviewBondDeathAnimations[((u32) randomGetNext() % (u32) g_bondviewBondDeathAnimationsCount)]]
            bheadStartDeathAnimation((struct ModelAnimation *) ((s32)g_bondviewBondDeathAnimations[((u32) randomGetNext() % (u32) g_bondviewBondDeathAnimationsCount)] + (uintptr_t)&ptr_animation_table->data[0]), randomGetNext() & 1, 0.0f, 1.0f);
            g_CurrentPlayer->startnewbonddie = FALSE;
        }

        bheadSetSpeed(0.5f);
        speedsideways = 0.0f;
    }

    bheadUpdate(percent_speed, speedsideways);

    matrix_4x4_set_rotation_around_x((360.0f - g_CurrentPlayer->vv_verta360) * DegToRad1Fact(1), &sp8C);
    matrix_4x4_set_basis_and_position_target(&sp4C, 0.0f, 0.0f, 0.0f, -g_CurrentPlayer->headlook.f[0], -g_CurrentPlayer->headlook.f[1], -g_CurrentPlayer->headlook.f[2], g_CurrentPlayer->headup.f[0], g_CurrentPlayer->headup.f[1], g_CurrentPlayer->headup.f[2]);
    matrix_4x4_multiply_in_place(&sp4C, &sp8C);
    matrix_4x4_set_rotation_around_y((360.0f - g_CurrentPlayer->vv_theta) * DegToRad1Fact(1), &sp4C);
    matrix_4x4_multiply_in_place(&sp4C, &sp8C);

    g_CurrentPlayer->field_488.applied_view.f[0] = sp8C.m[2][0];
    g_CurrentPlayer->field_488.applied_view.f[1] = sp8C.m[2][1];
    g_CurrentPlayer->field_488.applied_view.f[2] = sp8C.m[2][2];

    g_CurrentPlayer->field_488.applied_view2.f[0] = sp8C.m[1][0];
    g_CurrentPlayer->field_488.applied_view2.f[1] = sp8C.m[1][1];
    g_CurrentPlayer->field_488.applied_view2.f[2] = sp8C.m[1][2];

}


/**
 * Address 0x7F080D60.
 */
f32 bondviewYPositionRelated(StandTile *arg0, f32 arg1, f32 arg2)
{
    f32 ret;

    if (g_PlayerTankProp != NULL)
    {
        ObjectRecord * obj = ((PropRecord *)g_PlayerTankProp)->obj;
        PropRecord *p = obj->prop;

        ret = stanGetPositionYValue(p->stan, p->pos.x, p->pos.z);

        ret += g_PlayerTankYOffset;
    }
    else
    {
        if (g_CurrentPlayer->field_2A6C)
        {
            ret = stanGetPositionYValue(g_CurrentPlayer->field_2A70, arg1, arg2);
        }
        else
        {
            ret = stanGetPositionYValue(arg0, arg1, arg2);
        }
    }

    return ret;
}



/**
 * US Address 0x7F080DF8.
 * EU Address 0x7F080E9C.
 */
void bondviewUpdatePlayerY(s32 use_stanHeight, f32 stanHeight_offset)
{
    s32 i; // sp6c
    f32 unused;
    f32 sp64;
    StandTile *stan; //sp60
    f32 collision_radius; //sp5c
    f32 height; //sp58
    f32 always_30; //sp54
    f32 temp_f0; // no stack
    f32 new_field_70; // sp4c
    f32 new_field_7c; //sp48
    f32 ftemp2;
    f32 sp40;

    if (1);

    if (g_PlayerIsInTank == 1)
    {
        g_CurrentPlayer->stanHeight = bondviewYPositionRelated(
            g_CurrentPlayer->field_488.current_tile_ptr,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2]);

        g_CurrentPlayer->field_6C = g_CurrentPlayer->field_70 / (1.0f - TANK_UNKD0_SCALE);

        for (i=0; i<g_ClockTimer; i++)
        {
            g_CurrentPlayer->field_6C = (g_CurrentPlayer->field_6C * TANK_UNKD0_SCALE) + g_CurrentPlayer->stanHeight;
        }

        g_CurrentPlayer->field_70 = g_CurrentPlayer->field_6C * (1.0f - TANK_UNKD0_SCALE);
    }
    else
    {
        if (use_stanHeight != 0)
        {
            g_CurrentPlayer->stanHeight = g_CurrentPlayer->stanHeight + stanHeight_offset;

            temp_f0 = bondviewYPositionRelated(
                g_CurrentPlayer->field_488.current_tile_ptr,
                g_CurrentPlayer->field_488.collision_position.f[0],
                g_CurrentPlayer->field_488.collision_position.f[2]);

            if (g_CurrentPlayer->stanHeight < temp_f0)
            {
                g_CurrentPlayer->stanHeight = temp_f0;
            }
        }
        else
        {
            stan = g_CurrentPlayer->field_488.current_tile_ptr;

            bondviewGetCollisionRadius(g_CurrentPlayer->prop, &collision_radius, &height, &always_30);

            sp64 = bondviewYPositionRelated(
                g_CurrentPlayer->field_488.current_tile_ptr,
                g_CurrentPlayer->field_488.collision_position.f[0],
                g_CurrentPlayer->field_488.collision_position.f[2]);

            // Another error checking block, it seems this condition is almost never triggered in the game.
            if (stanTestLocusEdgeAboveY(
                &stan,
                g_CurrentPlayer->field_488.collision_position.f[0],
                g_CurrentPlayer->field_488.collision_position.f[2],
                collision_radius,
                bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer) + sp64) >= 0)
            {
                if (sp64 < g_CurrentPlayer->stanHeight)
                {
                    sp64 = g_CurrentPlayer->stanHeight;
                }
            }

            g_CurrentPlayer->stanHeight = sp64;
        }

        if ((g_CurrentPlayer->field_2A6C != 0) && (g_CurrentPlayer->field_70 < g_CurrentPlayer->stanHeight))
        {
            g_CurrentPlayer->field_2A6C = 0;
            g_CurrentPlayer->field_488.current_tile_ptr = g_CurrentPlayer->field_2A70;
            g_CurrentPlayer->field_2A70 = NULL;
        }

        if ((g_CurrentPlayer->field_7C >= 0.0f) || (g_CurrentPlayer->field_70 < g_CurrentPlayer->stanHeight))
        {
            g_CurrentPlayer->field_6C = g_CurrentPlayer->field_70 / (1.0f - TANK_UNKD0_SCALE);

            for (i=0; i<g_ClockTimer; i++)
            {
                g_CurrentPlayer->field_6C = (g_CurrentPlayer->field_6C * TANK_UNKD0_SCALE) + g_CurrentPlayer->stanHeight;
            }

            if (g_CurrentPlayer->field_70 < g_CurrentPlayer->stanHeight)
            {
                g_CurrentPlayer->field_70 = g_CurrentPlayer->field_6C * (1.0f - TANK_UNKD0_SCALE);
            }
        }

        if (g_CurrentPlayer->stanHeight < g_CurrentPlayer->field_70)
        {
            new_field_7c = g_CurrentPlayer->field_7C;
            new_field_70 = g_CurrentPlayer->field_70;

            if ((get_debug_fast_bond_flag() != 0) && (g_ForceBondMoveOffset.f[0] == 0.0f) && (g_ForceBondMoveOffset.f[2] == 0.0f))
            {
                sp40 = 1.388889f;
            }
            else
            {
                sp40 = 0.27777779f;
            }

            ftemp2 = new_field_7c - (g_GlobalTimerDelta * sp40);
            new_field_70 += (g_GlobalTimerDelta * (new_field_7c + ftemp2) * 0.5f);
            new_field_7c = ftemp2;

            if (new_field_70 < g_CurrentPlayer->stanHeight)
            {
                new_field_70 = g_CurrentPlayer->stanHeight;
                new_field_7c = -sqrtf((g_CurrentPlayer->field_7C * g_CurrentPlayer->field_7C) + (((2.0f * (g_CurrentPlayer->field_70 - g_CurrentPlayer->stanHeight) * 0.27777779f) / 60.0f) * 60.0f));


                if (g_CurrentPlayer->field_2A6C != 0)
                {
                    g_CurrentPlayer->field_2A6C = 0;
                    g_CurrentPlayer->field_488.current_tile_ptr = g_CurrentPlayer->field_2A70;
                    g_CurrentPlayer->field_2A70 = NULL;
                }
            }

            g_CurrentPlayer->field_70 = new_field_70;
            g_CurrentPlayer->field_7C = new_field_7c;
        }

        if ((g_CurrentPlayer->field_7C < 0.0f) && (g_CurrentPlayer->field_70 <= g_CurrentPlayer->stanHeight))
        {
            if (g_CurrentPlayer->field_7C < -13.333333f)
            {
                g_CurrentPlayer->field_8C = CLIPPING_FIELD8C_VALUE;
                g_CurrentPlayer->vertical_bounce_adjust = -90.0f;
            }
            else if (g_CurrentPlayer->field_7C < -5.0f)
            {
                g_CurrentPlayer->field_8C = CLIPPING_FIELD8C_VALUE;
                g_CurrentPlayer->vertical_bounce_adjust = ((-5.0f - g_CurrentPlayer->field_7C) * -90.0f) / 8.333333f;
            }

            g_CurrentPlayer->field_7C = 0.0f;
        }

        if (g_CurrentPlayer->field_2A6C != 0)
        {
            if (g_CurrentPlayer->field_70 + bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer)
                < stanGetPositionYValue(
                    g_CurrentPlayer->field_488.current_tile_ptr,
                    g_CurrentPlayer->field_488.collision_position.f[0],
                    g_CurrentPlayer->field_488.collision_position.f[2]))
            {
                g_CurrentPlayer->field_2A6C = 0;
                g_CurrentPlayer->field_488.current_tile_ptr = g_CurrentPlayer->field_2A70;
                g_CurrentPlayer->field_2A70 = NULL;
            }
        }
    }

    for (i=0; i<g_ClockTimer; i++)
    {
        if (g_CurrentPlayer->field_8C > 0)
        {
            g_CurrentPlayer->field_84 = (g_CurrentPlayer->field_84 * CLIPPING_CLOCK_FACTOR) + g_CurrentPlayer->vertical_bounce_adjust;
            g_CurrentPlayer->field_8C += -1;
        }
        else
        {
            if (g_CurrentPlayer->vertical_bounce_adjust < 0.0f)
            {
                g_CurrentPlayer->vertical_bounce_adjust -= CLIPPING_FIELD90_VALUE;

                if (0.0f <= g_CurrentPlayer->vertical_bounce_adjust)
                {
                    g_CurrentPlayer->vertical_bounce_adjust = 0.0f;
                }
            }

            g_CurrentPlayer->field_84 = (g_CurrentPlayer->field_84 * CLIPPING_CLOCK_FACTOR) + g_CurrentPlayer->vertical_bounce_adjust;
        }
    }

    g_CurrentPlayer->field_88 = g_CurrentPlayer->field_84 * CLIPPING_FIELD88_FACTOR;
}





/**
 * Address 0x7F081478 (NTSC).
 * Address 0x7F08151C (PAL).
*/
void bondviewUpdatePlayerCollisionPositionFields(void)
{
    f32 phi_f0;
    s32 i;
    StandTile *sp2C;
    s32 sp28;

    g_CurrentPlayer->eyeheight = (g_CurrentPlayer->headpos.f[1] * g_playerPerm->player_perspective_height) + 7.0f;

    phi_f0 = g_CurrentPlayer->eyeheight +
        ((g_CurrentPlayer->field_88 + g_CurrentPlayer->ducking_height_offset) * g_playerPerm->player_perspective_height);
#ifdef GEVR
    {
        /*
         * Issue #48: a physical duck lowers Bond himself, as Perfect Dark VR
         * sets its crouch from the head (bondmove.c): guards aim at and test
         * cover against this position (chraction.c chrlvAttackRelated7F0292A8).
         * Ducking behind boxes only lowered the camera, and guards still
         * shot a standing Bond over the cover. The camera takes only the rise
         * now (bondviewUpdateCameraMatrices' caller), the duck being in here.
         */
        f32 duck = gevrStereoHeadHeight();

        if (duck < 0.0f)
        {
            phi_f0 += duck;
        }
    }
#endif

    if (phi_f0 < 30.0f)
    {
        phi_f0 = 30.0f;
    }

    g_CurrentPlayer->field_488.collision_position.f[1] = g_CurrentPlayer->field_70 + phi_f0;

    if (((g_CameraMode != CAMERAMODE_DEATH_CAM_SP) && (g_CameraMode != CAMERAMODE_DEATH_CAM_MP) && (g_CameraMode != CAMERAMODE_POSEND))
        || (g_CurrentPlayer->bodyModel == 0))
    {
        g_CurrentPlayer->field_488.pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
        g_CurrentPlayer->field_488.pos.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
        g_CurrentPlayer->field_488.pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
    }

    if (g_CurrentPlayer->bonddead != FALSE)
    {
        if (g_CurrentPlayer->field_29C0 > 0.0f)
        {
            g_CurrentPlayer->field_29C0 -= 0.25f;

            if (g_CurrentPlayer->field_29C0 < 0.0f)
            {
                g_CurrentPlayer->field_29C0 = 0.0f;
            }
        }
    }

    if (g_CurrentPlayer->vv_verta < 0.0f)
    {
        g_CurrentPlayer->field_488.pos.f[1] += -(1.0f - g_CurrentPlayer->vv_cosverta) * g_CurrentPlayer->field_29C0;
    }

    sp2C = g_CurrentPlayer->field_488.current_tile_ptr;
    sp28 = stanlinelog_flag;
    stanlinelog_flag = 0;

    walkTilesBetweenPoints_NoCallback(
        &sp2C,
        g_CurrentPlayer->field_488.collision_position.f[0],
        g_CurrentPlayer->field_488.collision_position.f[2],
        g_CurrentPlayer->field_488.pos.f[0],
        g_CurrentPlayer->field_488.pos.f[2]);

    stanlinelog_flag = sp28;

    g_CurrentPlayer->field_488.current_tile_ptr_for_portals = sp2C;

    g_CurrentPlayer->field_488.pos3.f[0] = g_CurrentPlayer->field_488.pos.f[0];
    g_CurrentPlayer->field_488.pos3.f[2] = g_CurrentPlayer->field_488.pos.f[2];

    g_CurrentPlayer->field_488.pos3.f[1] = bondviewYPositionRelated(
        g_CurrentPlayer->field_488.current_tile_ptr_for_portals,
        g_CurrentPlayer->field_488.pos.f[0],
        g_CurrentPlayer->field_488.pos.f[2]);

    g_CurrentPlayer->prop->stan = g_CurrentPlayer->field_488.current_tile_ptr;

    g_CurrentPlayer->prop->pos.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
    g_CurrentPlayer->prop->pos.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
    g_CurrentPlayer->prop->pos.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];

#if defined(VERSION_EU)
#define S7F081478_FACTOR_1 0.881200015545f
#else
#define S7F081478_FACTOR_1 0.9f
#endif
    for (i=0; i<g_ClockTimer; i++)
    {
        g_CurrentPlayer->field_3B8.f[0] = (S7F081478_FACTOR_1 * g_CurrentPlayer->field_3B8.f[0]) + g_CurrentPlayer->field_488.pos.f[0];
        g_CurrentPlayer->field_3B8.f[1] = (S7F081478_FACTOR_1 * g_CurrentPlayer->field_3B8.f[1]) + g_CurrentPlayer->field_488.pos.f[1];
        g_CurrentPlayer->field_3B8.f[2] = (S7F081478_FACTOR_1 * g_CurrentPlayer->field_3B8.f[2]) + g_CurrentPlayer->field_488.pos.f[2];
    }

#if defined(VERSION_EU)
#define S7F081478_FACTOR_2 0.118799984455f
#else
#define S7F081478_FACTOR_2 0.100000024f
#endif
    g_CurrentPlayer->field_3C4 = g_CurrentPlayer->field_3B8.f[0] * S7F081478_FACTOR_2;
    g_CurrentPlayer->field_3C8 = g_CurrentPlayer->field_3B8.f[1] * S7F081478_FACTOR_2;
    g_CurrentPlayer->field_3CC = g_CurrentPlayer->field_3B8.f[2] * S7F081478_FACTOR_2;
}





/**
 * Fixes vv_verta within -90 and +90.
 * Updates vv_costheta, vv_sintheta, vv_verta360, vv_cosverta, vv_sinverta, field_488.theta_transform.
 * Address 0x7F081790.
 *
 * Perfect Dark function bmoveUpdateVerta.
*/
void bondviewApplyVertaTheta(void)
{
#ifdef GEVR
    gevrStereoApplyHead();
#endif
    while (g_CurrentPlayer->vv_verta < -180.0f)
    {
        g_CurrentPlayer->vv_verta += 360.0f;
    }

    while (g_CurrentPlayer->vv_verta >= 180.0f)
    {
        g_CurrentPlayer->vv_verta -= 360.0f;
    }

    if (g_CurrentPlayer->vv_verta > 90.0f)
    {
        g_CurrentPlayer->vv_verta = 90.0f;
    }
    else if (g_CurrentPlayer->vv_verta < -90.0f)
    {
        g_CurrentPlayer->vv_verta = -90.0f;
    }

    g_CurrentPlayer->vv_costheta = cosf(g_CurrentPlayer->vv_theta * DegToRad1Fact(1));
    g_CurrentPlayer->vv_sintheta = sinf(g_CurrentPlayer->vv_theta * DegToRad1Fact(1));

    g_CurrentPlayer->vv_verta360 = g_CurrentPlayer->vv_verta;
    if (g_CurrentPlayer->vv_verta360 < 0.0f)
    {
        g_CurrentPlayer->vv_verta360 += 360.0f;
    }

    g_CurrentPlayer->vv_cosverta = cosf(g_CurrentPlayer->vv_verta360 * DegToRad1Fact(1));
    g_CurrentPlayer->vv_sinverta = sinf(g_CurrentPlayer->vv_verta360 * DegToRad1Fact(1));

    g_CurrentPlayer->field_488.theta_transform.f[0] = -g_CurrentPlayer->vv_sintheta;
    g_CurrentPlayer->field_488.theta_transform.f[1] = 0;
    g_CurrentPlayer->field_488.theta_transform.f[2] = g_CurrentPlayer->vv_costheta;
}


/**
 * US address 7F081974.
 * EU address 7F081A18.
 * Perfect Dark method bmoveProcessInput.
*/
#if defined(GEVR_PC) || defined(GEVR_FLAT)
/*
 * Mouse look for the flat PC game (docs/pc-platforms.md), ported from
 * Project Midas's src/game/bondview2.c (murkantor/Project-Midas, MIT port
 * code), which models the 1964 emulator's GoldenEye mouse injector: the
 * mouse turns the camera ANGLE directly each tick (no stick integration or
 * damping), pitch and yaw scaled by the zoom (fov / 60), and in aim mode it
 * moves the crosshair instead. Player 1 only; keyboard and mouse belong to
 * player 1. Not ported yet: Midas's aim lock, wide-window aim reach, the pad
 * look stick, the crosshair snap (gunfire.c) and the aim-mode edge turn.
 */
s32 inputLookDirect(void);                       /* port/src/input.c: the mouse is captured, or a finger looked */
void inputMouseGetLookDeg(f32 *dxdeg, f32 *dydeg);
s32 inputOwnPlayer(void);   /* port/src/input.c: the keyboard and mouse's player offline (a split screen's join) */

f32 g_portMouseYawDeg;      /* this tick's mouse turn in degrees, gated and inverted */
f32 g_portMousePitchDeg;
s32 g_portMouseDirect;      /* the mouse drove this tick */
static f32 g_bondviewMouseSwivelX;   /* aim-mode crosshair offset from the mouse */
static f32 g_bondviewMouseSwivelY;
static s32 g_bondviewAimSeeded;      /* the offset was seeded from the gun's sway on aim entry */
static s32 g_bondviewSwayFromMouse;  /* the mouse's player's last look input was the mouse */
static s32 g_bondviewAimMouseMoved;  /* the mouse has moved the crosshair this aim session */

/* crosshair travel per degree of mouse movement in aim mode (Midas) */
#define AIM_CROSSHAIR_PER_DEG 0.0173f

/* The one place that decides whether this tick's mouse delta may move Bond's
 * view: when the stick would be obeyed (Midas portMouseLookPermitted). */
static s32 portMouseLookPermitted(void)
{
    if (lvlGetControlsLockedFlag() != 0) return 0;
    if (g_CurrentPlayer->cameramode != 0) return 0;           /* swirl, death cam, cutscene */
    if (get_is_ramrom_flag() != 0) return 0;                  /* demo playback replays a pad */
    if (checkGamePaused() != 0) return 0;                     /* MP pause */
    if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0) return 0; /* solo pause: the watch */
    if (g_CurrentPlayer->bonddead != FALSE) return 0;
    if (!disablePlayerActionsWhenPausedOrInMpMenu()) return 0;
    if (getPlayerCount() != 1 && (g_stopPlayFlag != 0 || g_gameOverFlag != 0)) return 0;
    return 1;
}

/* The injector scales both axes by fov / 60, so only a real zoom slows the mouse. */
static f32 portMouseFovRatio(void)
{
    return viGetFovY() / 60.0f;
}

#ifdef GEVR_FLAT
/*
 * A flat game on a monitor faster than the game's 60 Hz (#274): the refreshes between game
 * frames draw the last frame again with the camera turned on by the look since
 * (port/flat/flat_headset.c flatRedrawFrame). What that needs from the tick, for this
 * machine's player: whether the camera is the first person one the mouse turns, its pitch
 * (the turn is about the world's upright, not the camera's), a mouse degree's worth of turn
 * (the zoom's ratio, the pitch setting's sign), and what the camera turned by this tick
 * apart from the mouse (a stick held over, the tank), to carry on at until the next tick.
 */
struct GevrFlatLook
{
    s32 ok;
    f32 pitchDeg;
    f32 yawPerDeg, pitchPerDeg;
    f32 yawRate, pitchRate;   /* degrees a sixtieth */
    u64 stampUs;
};
struct GevrFlatLook g_gevrFlatLook;
extern s32 VrThirdPerson;
extern u64 sysGetMicroseconds(void);

static void gevrFlatLookRecord(void)
{
    static f32 lastTheta, lastVerta;
    static s32 have;
    struct GevrFlatLook *l = &g_gevrFlatLook;
    const f32 ratio = portMouseFovRatio();
    const s32 aim = g_CurrentPlayer->insightaimmode != 0;
    const f32 slots = g_GlobalTimerDelta > 0.5f ? g_GlobalTimerDelta : 1.0f;
    f32 dyaw, dpitch;

    if (get_cur_playernum() != (netIsActive() ? netGetLocalSlot() : inputOwnPlayer()))
    {
        return;
    }
    /* one view on this screen, the first person camera; while aiming the mouse moves the
     * crosshair, not the camera directly, so mouse-look projection stays off while redraws
     * continue. One view, not one player: online, every machine has the whole party's
     * players and draws only its own (#377: co-op and deathmatch stayed at 60 fps) */
    l->ok = gevrLocalViewCount() == 1 && portMouseLookPermitted() && !VrThirdPerson;
    dyaw = g_CurrentPlayer->vv_theta - lastTheta;
    while (dyaw > 180.0f) dyaw -= 360.0f;
    while (dyaw < -180.0f) dyaw += 360.0f;
    dpitch = g_CurrentPlayer->vv_verta - lastVerta;
    if (g_portMouseDirect && !aim)
    {
        /* With direct mouse look, only carry non-mouse stick/tank velocity into
         * redraws; subtracting mouse from clamped/auto-leveled vv_verta or
         * floating-point wrap residuals would extrapolate in the wrong direction. */
        if (g_PlayerIsInTank != 1 && fabsf(g_CurrentPlayer->speedtheta) < 1e-4f)
        {
            dyaw = 0.0f;
        }
        else
        {
            dyaw -= g_portMouseYawDeg * ratio;
        }
        if (fabsf(g_CurrentPlayer->speedverta) < 1e-4f
            || g_CurrentPlayer->vv_verta >= 89.9f || g_CurrentPlayer->vv_verta <= -89.9f)
        {
            dpitch = 0.0f;
        }
        else
        {
            dpitch -= g_portMousePitchDeg * ratio;
        }
    }
    dyaw /= slots;
    dpitch /= slots;
    /* not a cut's jump (a new level, a teleport) */
    if (!have || !l->ok || dyaw > 12.0f || dyaw < -12.0f || dpitch > 12.0f || dpitch < -12.0f)
    {
        dyaw = dpitch = 0.0f;
    }
    l->yawRate = dyaw;
    l->pitchRate = dpitch;
    l->pitchDeg = g_CurrentPlayer->vv_verta;
    l->yawPerDeg = aim ? 0.0f : ratio;
    l->pitchPerDeg = aim ? 0.0f : (get_cur_player_look_vertical_inverted() == 0 ? ratio : -ratio);   /* as moveData.invertPitch */
    l->stampUs = sysGetMicroseconds();
    lastTheta = g_CurrentPlayer->vv_theta;
    lastVerta = g_CurrentPlayer->vv_verta;
    have = 1;
}
#endif

static s32 portTankTurretWeaponHeld(void)
{
    return g_PlayerIsInTank == 1 && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS;
}

/* The crosshair swivel is in viewport units: scale the mouse's Y by width /
 * height so a hand movement is the same distance on screen either way. */
static f32 portAimIsoY(void)
{
    f32 w = getPlayer_c_screenwidth();
    f32 h = getPlayer_c_screenheight();

    return (w > 0.0f && h > 0.0f) ? w / h : 1.0f;
}
#endif

void bondviewProcessInput(s8 stick_x, s8 stick_y, u16 buttons, u16 oldbuttons)
{
    struct MoveData moveData; // sp120

    s8 player_joyGetStickX; // sp11F
    s8 player_joyGetStickY; // sp11E
    u16 player_joyGetButtons; // sp11C
    u16 copy_prev_buttons_pressed; // sp11A
    s32 adjustedStickX;
    s32 tmpc2sticky;
    s32 sp10C;
    s32 sp108;
    s32 sp104;
    s32 sp100;
    u16 shootButtons; // spFE
    u16 aimButtons; // spFC
    u16 invButtons; // spFA
    // missing spF8
    TankRecord *spF4;
    s32 i_0; // spF0
    TankRecord *spEC;
    f32 ftemp_nostack_spE8; // unused
    f32 noiseRadius; // spE4
    f32 ftemp_nostack_spE0;
    f32 targetSpeed;
    f32 ftemp_nostack_spD8;
    f32 unadjustedTargetSpeed;
    f32 ftemp_nostack_spD0;
    f32 ftemp_nostack_spCC;
    f32 ftemp_nostack_spC8;
    f32 targetPitch;
    StandTile *spC0;
    f32 spBC;
    f32 ftemp_nostack_spB8;
    struct coord3d spAC;
    struct coord3d spA0;
    s32 stack_padding_sp9C; // unused
    f32 ftemp_nostack_sp98;
    f32 ftemp_nostack_sp94;
    f32 ftemp_nostack_sp90; // unused
    f32 ftemp_nostack_sp8C;
    f32 ftemp_nostack_sp88;
    f32 ftemp_nostack_sp84;
    f32 ftemp_nostack_sp80;
    s32 i_1;
    f32 ftemp_nostack_sp78;
    s32 canCycleWeapons; // sp74
    f32 sp70;


    moveData.canSwivelGun = 0;
    moveData.canManualAim = 0;
    moveData.triggerOn = 0;
    moveData.btap = 0;
    moveData.canLookAhead = 0;
    moveData.canTurnTank = 0;
    moveData.canNaturalTurn = 0;
    moveData.canNaturalPitch = 0;
    moveData.digitalStepForward = 0;
    moveData.digitalStepBack = 0;
    moveData.digitalStepLeft = 0;
    moveData.digitalStepRight = 0;
    moveData.tankTurnLeftSpeed = 0;
    moveData.tankTurnRightSpeed = 0;
    moveData.speedVertaDown = 0;
    moveData.speedVertaUp = 0;
    moveData.aimTurnLeftSpeed = 0;
    moveData.aimTurnRightSpeed = 0;
    moveData.weaponBackOffset = 0;
    moveData.weaponForwardOffset = 0;
    moveData.aiming = 0;
    moveData.zooming = 0;
    moveData.zoomOutFovPersec = 0;
    moveData.zoomInFovPersec = 0;
    moveData.crouchDown = 0;
    moveData.crouchUp = 0;
    moveData.rLeanLeft = 0;
    moveData.rLeanRight = 0;
    moveData.detonating = 0;
    moveData.canAutoAim = 0;
    moveData.invertPitch = get_cur_player_look_vertical_inverted() == 0;
    moveData.disableLookAhead = 0;

    if (stick_x < -5) {
		moveData.controlStickXSafe = stick_x + 5;
	} else if (stick_x > 5) {
		moveData.controlStickXSafe = stick_x - 5;
	} else {
		moveData.controlStickXSafe = 0;
	}

	if (stick_y < -5) {
		moveData.controlStickYSafe = stick_y + 5;
	} else if (stick_y > 5) {
		moveData.controlStickYSafe = stick_y - 5;
	} else {
		moveData.controlStickYSafe = 0;
	}

    moveData.controlStickXRaw = (s32)stick_x;
    moveData.controlStickYRaw = (s32)stick_y;
#if defined(GEVR_PC) || defined(GEVR_FLAT)
    /* Mouse look (Midas): sample this tick's mouse turn for this machine's
     * player, drained every tick but kept only when the stick could move Bond,
     * so motion never banks up and snaps the camera when control returns.
     * Online that is the local slot, not player 1: a phone that joined a
     * Quest's game could walk but never look (user, 2026-11-09). Offline,
     * the keyboard and mouse's player (a local split screen's join). */
    g_portMouseYawDeg = 0.0f;
    g_portMousePitchDeg = 0.0f;
    g_portMouseDirect = 0;
    if (get_cur_playernum() == (netIsActive() ? netGetLocalSlot() : inputOwnPlayer()))
    {
        inputMouseGetLookDeg(&g_portMouseYawDeg, &g_portMousePitchDeg);
        if (!portMouseLookPermitted())
        {
            g_portMouseYawDeg = 0.0f;
            g_portMousePitchDeg = 0.0f;
        }
        g_portMouseDirect = inputLookDirect() != 0;
        /* the mouse's pitch sign downstream follows the default REVERSE
         * setting, so UPRIGHT negates it (mouse forward looks up) */
        if (!moveData.invertPitch)
        {
            g_portMousePitchDeg = -g_portMousePitchDeg;
        }
    }
#endif

    moveData.analogTurn = moveData.controlStickXSafe;
    moveData.analogPitch = moveData.controlStickYSafe;
    moveData.analogStrafe = moveData.controlStickXSafe;
    moveData.analogWalk = moveData.controlStickYSafe;

    if (g_CurrentPlayer->bonddead == FALSE
        && g_bondviewForceDisarm <= 0
        && (
            (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x5
                && ((buttons & ~oldbuttons) & START_BUTTON)
            )
            ||
            (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x5
                && g_CurrentPlayer->open_close_solo_watch_menu)
        )
#ifdef GEVR
        /* co-op (#94): the solo watch, not the deathmatch menu */
        && gevrSoloRules())
#else
        && (getPlayerCount() == 1))
#endif
    {
        trigger_solo_watch_menu(0);
    }

    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0
        && g_CurrentPlayer->bonddead == FALSE
        && (
            getPlayerCount() == 1
            || (
                g_stopPlayFlag == 0
                && g_gameOverFlag == 0)))
    {
        if (cur_player_get_control_type() == CONTROLLER_CONFIG_DOMINO /* 2.3 */
            || cur_player_get_control_type() == CONTROLLER_CONFIG_GOODHEAD /* 2.4 */
            || cur_player_get_control_type() == CONTROLLER_CONFIG_GALORE /* 2.2 */
            || cur_player_get_control_type() == CONTROLLER_CONFIG_PLENTY /* 2.1 */
            )
        {
            player_joyGetStickX = joyGetStickX(get_cur_playernum() + getPlayerCount());
            player_joyGetStickY = joyGetStickY(get_cur_playernum() + getPlayerCount());
            player_joyGetButtons = joyGetButtons(get_cur_playernum() + getPlayerCount() , (u32)ANY_BUTTON);

            copy_prev_buttons_pressed = g_CurrentPlayer->prev_buttons_pressed;

            if (player_joyGetStickX < -5)
            {
                adjustedStickX = player_joyGetStickX + 5;
            }
            else if (player_joyGetStickX > 5)
            {
                adjustedStickX = player_joyGetStickX - 5;
            }
            else
            {
                adjustedStickX = 0;
            }

            if (player_joyGetStickY < -5)
            {
                tmpc2sticky = player_joyGetStickY + 5;
            }
            else if (player_joyGetStickY >= 6)
            {
                tmpc2sticky = player_joyGetStickY - 5;
            }
            else
            {
                tmpc2sticky = 0;
            }

            /* 2.1 and 2.3 */
            if (cur_player_get_control_type() == CONTROLLER_CONFIG_PLENTY || (cur_player_get_control_type() == CONTROLLER_CONFIG_DOMINO))
            {
                moveData.analogStrafe = adjustedStickX;
                moveData.analogPitch = tmpc2sticky;
            }
            else
            {
                if (g_PlayerIsInTank == 1 && !g_CurrentPlayer->insightaimmode)
                {
                    moveData.analogTurn = adjustedStickX;
                }
                else
                {
                    moveData.analogStrafe = adjustedStickX;
                }

                moveData.analogWalk = tmpc2sticky;
            }

            /* 2.1 and 2.2 */
            if (cur_player_get_control_type() == CONTROLLER_CONFIG_PLENTY || cur_player_get_control_type() == CONTROLLER_CONFIG_GALORE)
            {
                sp104 = (player_joyGetButtons & Z_TRIG) != 0;
                sp100 = ((player_joyGetButtons & ~copy_prev_buttons_pressed) & Z_TRIG) != 0;
                sp10C = (buttons & Z_TRIG) != 0;
                sp108 = ((buttons & ~oldbuttons) & Z_TRIG) != 0;
            }
            else
            {
                sp104 = (buttons & Z_TRIG) != 0;
                sp100 = ((buttons & ~oldbuttons) & Z_TRIG) != 0;
                sp10C = (player_joyGetButtons & Z_TRIG) != 0;
                sp108 = ((player_joyGetButtons & ~copy_prev_buttons_pressed) & Z_TRIG) != 0;
            }

            if (lvlGetControlsLockedFlag() == 0 && disablePlayerActionsWhenPausedOrInMpMenu())
            {
                if (cur_player_get_aim_control() == 0)
                {
                    g_CurrentPlayer->insightaimmode = sp104;
                }
                else if (sp100)
                {
                    g_CurrentPlayer->insightaimmode = !g_CurrentPlayer->insightaimmode;
                }
                gevrAimStateLog(sp104 ? Z_TRIG : 0, Z_TRIG);

                moveData.canSwivelGun = !g_CurrentPlayer->insightaimmode;
                moveData.canAutoAim = !g_CurrentPlayer->insightaimmode;

                moveData.canManualAim = g_CurrentPlayer->insightaimmode;

                moveData.btap = (
                    (((buttons & ~oldbuttons) & B_BUTTON) != 0)
                    ||
                    ((((player_joyGetButtons & ~copy_prev_buttons_pressed) & B_BUTTON)) != 0)
                    );

                moveData.canLookAhead = !g_CurrentPlayer->insightaimmode;
                moveData.canTurnTank = 1;
                moveData.canNaturalTurn = !g_CurrentPlayer->insightaimmode;
                moveData.canNaturalPitch = !g_CurrentPlayer->insightaimmode;

                if (g_CurrentPlayer->insightaimmode && (stick_y > 60))
                {
                    moveData.speedVertaDown = (f32) (stick_y - 60) / FLOAT_TEN_B;
                    if (moveData.speedVertaDown > 1.0f)
                    {
                        moveData.speedVertaDown = 1.0f;
                    }
                }
                else
                {
                    //moveData.speedVertaDown = 0;
                }

                if (g_CurrentPlayer->insightaimmode && (stick_y < -60))
                {
                    moveData.speedVertaUp = (f32) (-60 - stick_y) / FLOAT_TEN_B;
                    if (moveData.speedVertaUp > 1.0f)
                    {
                        moveData.speedVertaUp = 1.0f;
                    }
                }
                else
                {
                    //moveData.speedVertaUp = 0;
                }


                if (g_CurrentPlayer->insightaimmode && (stick_x < -60))
                {
                    moveData.aimTurnLeftSpeed = (f32) (-60 - stick_x) / FLOAT_TEN_B;
                    if (moveData.aimTurnLeftSpeed > 1.0f)
                    {
                        moveData.aimTurnLeftSpeed = 1.0f;
                    }
                }
                else
                {
                    //moveData.aimTurnLeftSpeed = 0;
                }

                if (g_CurrentPlayer->insightaimmode && (stick_x > 60) )
                {
                    moveData.aimTurnRightSpeed = (f32) (stick_x - 60) / FLOAT_TEN_B;
                    if (moveData.aimTurnRightSpeed > 1.0f)
                    {
                        moveData.aimTurnRightSpeed = 1.0f;
                    }
                }
                else
                {
                    //moveData.aimTurnRightSpeed = 0;
                }

                moveData.weaponBackOffset = (
                        ((buttons & A_BUTTON) != 0)
                        ||
                        ((player_joyGetButtons & A_BUTTON) != 0)
                    )
                    && (sp108);

               moveData.weaponForwardOffset = (
                    (
                       (((buttons & ~oldbuttons) & A_BUTTON) != 0)
                       ||
                       (((player_joyGetButtons & ~copy_prev_buttons_pressed) & A_BUTTON) != 0)
                    ))
                    && (!sp10C);

                moveData.aiming = g_CurrentPlayer->insightaimmode;
                moveData.zooming = g_CurrentPlayer->insightaimmode;

                if ((bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH))
                    && g_CurrentPlayer->insightaimmode)
                {
                    if (tmpc2sticky < 0)
                    {
                        moveData.zoomOutFovPersec = (f32) -tmpc2sticky / 70.0f;
                        if (moveData.zoomOutFovPersec > 1.0f)
                        {
                            moveData.zoomOutFovPersec = 1.0f;
                        }

                        moveData.zoomOutFovPersec *= 2.0f;
                    }

                    if (tmpc2sticky > 0)
                    {
                        moveData.zoomInFovPersec = (f32) tmpc2sticky / 70.0f;
                        if (moveData.zoomInFovPersec > 1.0f)
                        {
                            moveData.zoomInFovPersec = 1.0f;
                        }

                        moveData.zoomInFovPersec *= 2.0f;
                    }
                }

                moveData.crouchDown = (bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH) == 0)
                    && (g_CurrentPlayer->insightaimmode)
                    && (player_joyGetStickY < -30);

                moveData.crouchUp = (bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH) == 0)
                    && (g_CurrentPlayer->insightaimmode)
                    && (player_joyGetStickY > 30);

                if ((
                           (((buttons & A_BUTTON) != 0) && (((buttons & ~oldbuttons) & B_BUTTON) != 0))
                        || (((buttons & B_BUTTON) != 0) && (((buttons & ~oldbuttons) & A_BUTTON) != 0))
                        || ((player_joyGetButtons & A_BUTTON) && ((player_joyGetButtons & ~copy_prev_buttons_pressed) & B_BUTTON))
                        || ((player_joyGetButtons & B_BUTTON) && ((player_joyGetButtons & ~copy_prev_buttons_pressed) & A_BUTTON)))
                    && (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE))
                {
                    moveData.detonating = 1;
                    moveData.weaponBackOffset = 0;
                    moveData.weaponForwardOffset = 0;
                    moveData.btap = 0;
                }

                if (g_PlayerIsInTank == 1 && g_CurrentPlayer->insightaimmode)
                {
                    if (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
                    {
                        moveData.controlStickXRaw = 0;

                        if (moveData.analogStrafe == 0)
                        {
                            moveData.analogStrafe = moveData.analogTurn;
                        }
                    }
                    else if (moveData.analogStrafe == 0)
                    {
                        if (moveData.aimTurnLeftSpeed > 0)
                        {
                            moveData.tankTurnLeftSpeed = moveData.aimTurnLeftSpeed;
                        }

                        if (moveData.aimTurnRightSpeed > 0)
                        {
                            moveData.tankTurnRightSpeed = moveData.aimTurnRightSpeed;
                        }
                    }

                    moveData.aimTurnLeftSpeed = 0;
                    moveData.aimTurnRightSpeed = 0;
                }
            }

            moveData.triggerOn = (sp10C)
                && (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
                && ((buttons & A_BUTTON) == 0)
                && ((player_joyGetButtons & A_BUTTON) == 0);

            moveData.disableLookAhead = 1;
            g_CurrentPlayer->prev_buttons_pressed = player_joyGetButtons;
        }
        else
        {
            /* 1.3 and 1.4 */
            if (cur_player_get_control_type() == CONTROLLER_CONFIG_KISSY
                || cur_player_get_control_type() == CONTROLLER_CONFIG_GOODNIGHT)
            {
                shootButtons = A_BUTTON;
                aimButtons = Z_TRIG;
                invButtons = L_TRIG | R_TRIG;
            }
            else
            {
                shootButtons = Z_TRIG;
                aimButtons = L_TRIG | R_TRIG;
                invButtons = A_BUTTON;
            }

            if (lvlGetControlsLockedFlag() == 0)
            {
                if (disablePlayerActionsWhenPausedOrInMpMenu())
                {
                    if (cur_player_get_aim_control() == 0)
                    {
                        g_CurrentPlayer->insightaimmode = (buttons & aimButtons) != 0;
                    }
                    else if ((buttons & ~oldbuttons) & aimButtons)
                    {
                        g_CurrentPlayer->insightaimmode = !g_CurrentPlayer->insightaimmode;
                    }
                    gevrAimStateLog(buttons, aimButtons);

                    moveData.canSwivelGun = !g_CurrentPlayer->insightaimmode;
                    moveData.canAutoAim = !g_CurrentPlayer->insightaimmode;
                    moveData.btap = ((buttons & ~oldbuttons) & B_BUTTON) != 0;
                    moveData.canManualAim = g_CurrentPlayer->insightaimmode;

                    /* 1.2 and 1.4 */
                    if (cur_player_get_control_type() == CONTROLLER_CONFIG_SOLITARE
                        || cur_player_get_control_type() == CONTROLLER_CONFIG_GOODNIGHT)
                    {
                        if ((buttons & (L_JPAD | L_CBUTTONS)) != 0)
                        {
                            if (!gevrAimLocksMove())
                            {
                                if (g_PlayerIsInTank == 1)
                                {
                                    moveData.aimTurnLeftSpeed = 1.0f;
                                }
                                else
                                {
                                    moveData.digitalStepLeft = 1;
                                }
                            }
                            else
                            {
                                moveData.tankTurnLeftSpeed = 1.0f;
                            }
                        }

                        if ((buttons & (R_JPAD | R_CBUTTONS)) != 0)
                        {
                            if (!gevrAimLocksMove())
                            {
                                if (g_PlayerIsInTank == 1)
                                {
                                    moveData.aimTurnRightSpeed = 1.0f;
                                }
                                else
                                {
                                    moveData.digitalStepRight = 1;
                                }
                            }
                            else
                            {
                                moveData.tankTurnRightSpeed = 1.0f;
                            }
                        }

                        moveData.digitalStepForward = (!gevrAimLocksStep())
                            && ((buttons & (U_JPAD | U_CBUTTONS)) );

                        moveData.digitalStepBack = (!gevrAimLocksStep())
                            && ((buttons & (D_JPAD | D_CBUTTONS)));

                        moveData.canNaturalPitch = !g_CurrentPlayer->insightaimmode;

                        if (g_PlayerIsInTank == 1)
                        {
                            moveData.canTurnTank = !g_CurrentPlayer->insightaimmode;
                        }
                        else
                        {
                            moveData.canNaturalTurn = !g_CurrentPlayer->insightaimmode;
                        }
                    }
                    else
                    {
                        if ((buttons & (s32)(L_JPAD | L_CBUTTONS)) != 0)
                        {
                            moveData.tankTurnLeftSpeed = 1.0f;
                        }
                        /* optional else statement, matches with or without. */
                        else
                        {
                            moveData.tankTurnLeftSpeed = 0;
                        }

                        if ((buttons & (s32)(R_JPAD | R_CBUTTONS)) != 0)
                        {
                            moveData.tankTurnRightSpeed = 1.0f;
                        }
                        /* optional else statement, matches with or without. */
                        else
                        {
                            moveData.tankTurnRightSpeed = 0;
                        }

                        moveData.digitalStepLeft = (!g_CurrentPlayer->insightaimmode)
                            && ((buttons & (s32)(L_JPAD | L_CBUTTONS)) );

                        moveData.digitalStepRight = (!g_CurrentPlayer->insightaimmode)
                            && ((buttons & (s32)(R_JPAD | R_CBUTTONS)));

                        moveData.canLookAhead = !g_CurrentPlayer->insightaimmode;

                        if ((!g_CurrentPlayer->insightaimmode) && (buttons & (U_JPAD | U_CBUTTONS)) )
                        {
                            moveData.speedVertaDown = 1.0f;
                        }

                        if ((!g_CurrentPlayer->insightaimmode) && (buttons & (D_JPAD | D_CBUTTONS)))
                        {
                            moveData.speedVertaUp = 1.0f;
                        }

                        moveData.canNaturalTurn = !g_CurrentPlayer->insightaimmode;
                    }

                    if ((g_CurrentPlayer->insightaimmode) && (stick_y > 60))
                    {
                        moveData.speedVertaDown = (f32) (stick_y - 60) / FLOAT_TEN_B;
                        if (moveData.speedVertaDown > 1.0f)
                        {
                            moveData.speedVertaDown = 1.0f;
                        }
                    }
                    else if ((g_CurrentPlayer->insightaimmode) && (stick_y < -60))
                    {
                        moveData.speedVertaUp = (f32) (-60 - stick_y) / FLOAT_TEN_B;
                        if (moveData.speedVertaUp > 1.0f)
                        {
                            moveData.speedVertaUp = 1.0f;
                        }
                    }

                    if ((g_CurrentPlayer->insightaimmode) && (stick_x < -60))
                    {
                        moveData.aimTurnLeftSpeed = (f32) (-60 - stick_x) / FLOAT_TEN_B;
                        if (moveData.aimTurnLeftSpeed > 1.0f)
                        {
                            moveData.aimTurnLeftSpeed = 1.0f;
                        }
                    }

                    if ((g_CurrentPlayer->insightaimmode) && (stick_x > 60))
                    {
                        moveData.aimTurnRightSpeed = (f32) (stick_x - 60) / FLOAT_TEN_B;
                        if (moveData.aimTurnRightSpeed > 1.0f)
                        {
                            moveData.aimTurnRightSpeed = 1.0f;
                        }
                    }

                    moveData.weaponBackOffset =
                        ((buttons & invButtons) != 0)
                        &&
                        (((buttons & ~oldbuttons) & shootButtons) != 0)
                        ;

                    moveData.weaponForwardOffset =
                        (((buttons & ~oldbuttons) & invButtons) != 0)
                        &&
                        ((buttons & shootButtons) == 0)
                        ;

                    moveData.aiming = g_CurrentPlayer->insightaimmode;
                    moveData.zooming = g_CurrentPlayer->insightaimmode;

                    if ((bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH))
                        && g_CurrentPlayer->insightaimmode
                        )
                    {
                        /* down = 0x404 */
                        if ((buttons & (D_JPAD | D_CBUTTONS)) != 0)
                        {
                            moveData.zoomOutFovPersec = 1.0f;
                        }

                        if ((buttons & (U_JPAD | U_CBUTTONS)) != 0)
                        {
                            moveData.zoomInFovPersec = 1.0f;
                        }
                    }

                    moveData.crouchDown = (bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH) == 0)
                        && (gevrAimLocksMove())
                        && ((buttons & (D_JPAD | D_CBUTTONS)));

                    moveData.crouchUp = (bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH) == 0)
                        && (gevrAimLocksMove())
                        && ((~buttons & (U_JPAD | U_CBUTTONS)));

                    moveData.rLeanLeft = (gevrAimLocksMove())
                        && ((buttons & (L_JPAD | L_CBUTTONS)));

                    moveData.rLeanRight = (gevrAimLocksMove())
                        && ((buttons & (R_JPAD | R_CBUTTONS)));

                    if (
                        ((((buttons & invButtons) != 0) && (((buttons & ~oldbuttons) & B_BUTTON) != 0))
                            || ((buttons & B_BUTTON) && (((buttons & ~oldbuttons) & invButtons) != 0)))
                        && (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE))
                    {
                        moveData.detonating = 1;
                        moveData.weaponBackOffset = 0;
                        moveData.weaponForwardOffset = 0;
                        moveData.btap = 0;
                    }

                    if ((g_PlayerIsInTank == 1) && (g_CurrentPlayer->insightaimmode))
                    {
                        if (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
                        {
                            moveData.controlStickXRaw = 0;
                            moveData.canTurnTank = 1;
                        }
                        else if ((moveData.tankTurnLeftSpeed == 0) && (moveData.tankTurnRightSpeed == 0))
                        {
                            if (moveData.aimTurnLeftSpeed > 0)
                            {
                                moveData.tankTurnLeftSpeed = moveData.aimTurnLeftSpeed;
                            }

                            if (moveData.aimTurnRightSpeed > 0)
                            {
                                moveData.tankTurnRightSpeed = moveData.aimTurnRightSpeed;
                            }
                        }

                        moveData.aimTurnLeftSpeed = 0;
                        moveData.aimTurnRightSpeed = 0;
                    }
                }
            }

            moveData.triggerOn = ((buttons & shootButtons)  != 0)
                && (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
                && ((buttons & invButtons) == 0);

            /* 1.2 and 1.4 */
            if (cur_player_get_control_type() == CONTROLLER_CONFIG_SOLITARE || cur_player_get_control_type() == CONTROLLER_CONFIG_GOODNIGHT)
            {
                moveData.disableLookAhead = 1;
            }
        }
    }

#ifdef GEVR
    if (!netIsActive() || get_cur_playernum()==netGetLocalSlot())
        s_gevrHordeBHeld=!lvlGetControlsLockedFlag() && disablePlayerActionsWhenPausedOrInMpMenu()
            && (gevrVrReloadHeldMask() || (buttons & B_BUTTON));
    /* OR of B/Y loses a second press while the other is held. Feed each new
     * VR press through the same activation/tank path, only for the local slot. */
    if (!netIsActive() || get_cur_playernum() == netGetLocalSlot()) {
        if (!lvlGetControlsLockedFlag() && disablePlayerActionsWhenPausedOrInMpMenu()) {
            if (gevrVrReloadHeldMask() || gevrVrReloadPressedMask())
                moveData.btap = gevrVrReloadPressedMask() != 0;
        } else {
            gevrVrTakeReloadMask();
        }
    }
#endif
    g_CurrentPlayer->field_D0 = 0;

    if (moveData.btap)
    {
#ifdef GEVR
        /* Dam speedboat: B boards at the jetty and steps off at the island;
         * Horde: B starts a purchase hold; a quick tap still reloads. */
        extern int gevrHordeOnUse(void);
        if (gevrDamBoatOnB() || gevrHordeOnUse())
        {
        }
        else
#endif
        /* If Bond is in the tank and pressed B, then exit. */
        if (g_PlayerIsInTank == 1)
        {
            spF4 = (struct TankRecord *)g_PlayerTankProp->obj;
            spF4->unkD8 = get_ammo_count_for_weapon(ITEM_TANKSHELLS);

            add_ammo_to_weapon(ITEM_TANKSHELLS, 0);
            bondinvRemoveItemByID(ITEM_TANKSHELLS);

            if (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
            {
                spF4->unkD8 += get_ammo_in_hands_magazine(GUNRIGHT);
                autoadvance_on_deplete_all_ammo();
            }

            spF4->is_firing_tank = 0;
            g_PlayerIsInTank = 0;
            g_CurrentPlayer->speedsideways = 0;
            g_CurrentPlayer->speedforwards = 0;
            g_CurrentPlayer->speedtheta = 0;

            for (i_0=0; i_0<3; i_0++)
            {
                g_CurrentPlayer->bondshotspeed.f[i_0] = 0;
            }

            g_CurrentPlayer->crouchpos = CROUCH_STAND;
        }
        /* If Bond is standing on the tank and pressed B, enter the tank. */
        else if (g_PlayerTankProp != NULL
            && g_PlayerTankProp->type == PROP_TYPE_OBJ
            && g_PlayerTankProp->obj->type == PROPDEF_TANK
            && g_BondCanEnterTank
#ifdef GEVR
            && !gevrCoopTankTaken(g_PlayerTankProp)
#endif
            )
        {
            spEC = (struct TankRecord *)g_PlayerTankProp->obj;

#ifdef GEVR
            s_gevrDrivingCar = gevrRomCars() && spEC->obj != PROP_TANK;
            if (!s_gevrDrivingCar)
            {
                bondinvAddInvItem(ITEM_TANKSHELLS);
                add_ammo_to_weapon(ITEM_TANKSHELLS, spEC->unkD8);
            }
#else
            bondinvAddInvItem(ITEM_TANKSHELLS);
            add_ammo_to_weapon(ITEM_TANKSHELLS, spEC->unkD8);
#endif
            spEC->unkD8 = 0;
            g_TankTurretVerticalAngle = spEC->turret_vertical_angle;
            g_TankTurretVerticalAngleRelated = g_TankTurretVerticalAngle / TANK_VERT_ANGLE_FACTOR;
            g_TankTurretAngle = spEC->turret_orientation_angle;
            g_TankTurretOrientationAngleRad = spEC->turret_orientation_angle;
            g_TankTurretOrientationAngleDeg = g_TankTurretOrientationAngleRad / TANK_VERT_ANGLE_RAD_FACTOR;
            tank_turret_turn_speed = 0;
            g_TankOrientationAngle = spEC->tank_orientation_angle;
            g_TankTurnSpeed = 0;
            g_PlayerIsInTank = 1;
            g_EnterTankAudioState = TANK_RUN_STATE_NOT_RUNNING;
            g_CurrentPlayer->speedsideways = 0;
            g_CurrentPlayer->speedforwards = 0;
            g_CurrentPlayer->speedtheta = 0;
            g_CurrentPlayer->crouchpos = CROUCH_HALF;
            g_TankEnteringSitHeight = 0;
            g_TankEnteringSitHeightRemain = 1.0f;
            g_TankEnterBondHorizAngleDeg = g_CurrentPlayer->vv_theta;
            g_TankEnterBondVertAngleDeg = g_CurrentPlayer->vv_verta;
            g_EnterTankCoord.f[0] = g_CurrentPlayer->field_488.collision_position.f[0];
            g_EnterTankCoord.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
            g_EnterTankCoord.f[2] = g_CurrentPlayer->field_488.collision_position.f[2];
            g_TankDamagePenaltyTicks = 0;

            bondviewTankModelRotationRelated();
        }
        else
        {
            g_CurrentPlayer->field_D0 = 1;
        }
    }

    if (moveData.invertPitch == 0)
    {
        f32 ftemp_nostack_spE8;

        moveData.controlStickYRaw = (s32) -stick_y;
        moveData.analogPitch = -moveData.analogPitch;
        ftemp_nostack_spE8 = moveData.speedVertaDown;
        moveData.speedVertaDown = moveData.speedVertaUp;
        moveData.speedVertaUp = ftemp_nostack_spE8;
    }

#ifdef GEVR
    /* the launcher's "Keep firing when hit" (#95): in VR the dropped trigger
     * reads as a lost input */
    if (bondviewGetIfCurrentPlayerDamageShowTime() && getPlayerCount() == 1 && !(g_gevrStereo && VrNoHitstun))
#else
    if (bondviewGetIfCurrentPlayerDamageShowTime() && getPlayerCount() == 1)
#endif
    {
        moveData.triggerOn = 0;
    }

    gunTickGameplay(moveData.triggerOn);

    if (bondviewGetVisibleToGuardsFlag()
        && (get_hands_firing_status(GUNRIGHT)
            || get_hands_firing_status(GUNLEFT)))
    {
        noiseRadius = 0;

        if (get_hands_firing_status(GUNRIGHT) && getCurrentPlayerNoise(GUNRIGHT) > noiseRadius)
        {
            noiseRadius = getCurrentPlayerNoise(GUNRIGHT);
        }

        if (get_hands_firing_status(GUNLEFT) && noiseRadius < getCurrentPlayerNoise(GUNLEFT))
        {
            noiseRadius = getCurrentPlayerNoise(GUNLEFT);
        }

        chrCheckGuardsHeardSound(noiseRadius);
    }

    gunSetSightVisible(GUNSIGHTREASON_NOTAIMING, moveData.aiming);

    if (moveData.zoomOutFovPersec > 0)
    {
        camera_sniper_zoom_out(moveData.zoomOutFovPersec);
    }

    if (moveData.zoomInFovPersec > 0)
    {
        camera_sniper_zoom_in(moveData.zoomInFovPersec);
    }

    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
    {
        ftemp_nostack_spE0 = 60.0f;

        if (moveData.zooming)
        {
            ftemp_nostack_spE0 = get_item_in_hand_zoom();

            if (ftemp_nostack_spE0 <= 0)
            {
                ftemp_nostack_spE0 = 60.0f;
            }
        }

        bondviewTriggerWatchZoom(ftemp_nostack_spE0);
        bondviewUpdateWatchZoomIn();
    }

    if (g_PlayerIsInTank == 1)
    {
        g_TankTurretTurn = 0;

        if (g_EnterTankAudioState == TANK_RUN_STATE_RUNNING)
        {
            if (moveData.tankTurnRightSpeed > 0)
            {
                g_TankTurretTurn += g_GlobalTimerDelta * moveData.tankTurnRightSpeed * DegToRad1Fact(1);
            }
            else if (moveData.tankTurnLeftSpeed > 0)
            {
                g_TankTurretTurn -= g_GlobalTimerDelta * moveData.tankTurnLeftSpeed * DegToRad1Fact(1);
            }
            else if (moveData.canTurnTank)
            {
                targetSpeed = (f32) moveData.analogStrafe / 70.0f;

                if (targetSpeed > 1.0f)
                {
                    targetSpeed = 1.0f;
                }

                if (targetSpeed < -1.0f)
                {
                    targetSpeed = -1.0f;
                }

                g_TankTurretTurn += DegToRad1Fact(1) * targetSpeed * g_GlobalTimerDelta;
            }
#ifdef GEVR
            if (g_gevrStereo)
            {
                g_TankTurretTurn = gevrStereoTankTurretTurn();
            }
#endif
#if defined(GEVR_PC) || defined(GEVR_FLAT)
            /* Mouse yaw turns the turret, not the hull (Midas): the on-foot
             * camera's degrees in radians, slowed by 2.5. With the tank's own
             * gun in hand this holds in aim mode too. */
            if ((!g_CurrentPlayer->insightaimmode || portTankTurretWeaponHeld())
                && g_portMouseDirect && g_portMouseYawDeg != 0.0f)
            {
                g_TankTurretTurn += DegToRad1Fact(g_portMouseYawDeg * portMouseFovRatio()) / 2.5f;
            }
#endif

            if (!g_CurrentPlayer->insightaimmode)
            {
                ftemp_nostack_spD8 = 0;
                targetSpeed = 1.0f;
                ftemp_nostack_spE8 = 1.0f;

                if (moveData.canLookAhead)
                {
                    ftemp_nostack_spD8 = (f32) moveData.analogWalk / 70.0f;
                }
                else if (moveData.digitalStepForward)
                {
                    ftemp_nostack_spD8 = 1.0f;
                }
#ifdef GEVR
                else if (moveData.digitalStepBack && !gevrRomCars())
#else
                else if (moveData.digitalStepBack)
#endif
                {
                    ftemp_nostack_spD8 = -1.0f;
                }

                if (ftemp_nostack_spD8 > 1.0f)
                {
                    ftemp_nostack_spD8 = 1.0f;
                }
                else if (ftemp_nostack_spD8 < -1.0f)
                {
                    ftemp_nostack_spD8 = -1.0f;
                }

#ifdef GEVR
                unadjustedTargetSpeed = ftemp_nostack_spD8 * GEVR_VEHICLE_MAX_SPEED;
#else
                unadjustedTargetSpeed = ftemp_nostack_spD8 * TANK_MAX_SPEED;
#endif
                targetSpeed = unadjustedTargetSpeed;

                if (g_TankDamagePenaltyTicks > 0)
                {
                    targetSpeed = unadjustedTargetSpeed * 0.5f;
                    ftemp_nostack_spE8 = 4.0f;
                    g_TankDamagePenaltyTicks -= g_ClockTimer;
                }

                if (targetSpeed != g_CurrentPlayer->speedforwards)
                {
                    if (g_CurrentPlayer->speedforwards < targetSpeed)
                    {
#ifdef GEVR
                        unadjustedTargetSpeed = ((((((targetSpeed - g_CurrentPlayer->speedforwards) / 4.0f) / GEVR_VEHICLE_MAX_SPEED) + GEVR_VEHICLE_ACCEL) * ftemp_nostack_spE8 * FLOAT_TEN_A) / 60.0f);
#else
                        unadjustedTargetSpeed = ((((((targetSpeed - g_CurrentPlayer->speedforwards) / 4.0f) / TANK_MAX_SPEED) + 0.5f) * ftemp_nostack_spE8 * FLOAT_TEN_A) / 60.0f);
#endif

                        g_CurrentPlayer->speedforwards += (unadjustedTargetSpeed) * g_GlobalTimerDelta;

                        if (targetSpeed < g_CurrentPlayer->speedforwards)
                        {
                            g_CurrentPlayer->speedforwards = targetSpeed;
                        }
                    }
                    else if (targetSpeed < g_CurrentPlayer->speedforwards)
                    {
#ifdef GEVR
                        unadjustedTargetSpeed = ((((((g_CurrentPlayer->speedforwards - targetSpeed) / 4.0f) / GEVR_VEHICLE_MAX_SPEED) + 0.5f) * ftemp_nostack_spE8 * -FLOAT_TEN_A) / 60.0f);
#else
                        unadjustedTargetSpeed = ((((((g_CurrentPlayer->speedforwards - targetSpeed) / 4.0f) / TANK_MAX_SPEED) + 0.5f) * ftemp_nostack_spE8 * -FLOAT_TEN_A) / 60.0f);
#endif

                        g_CurrentPlayer->speedforwards += (unadjustedTargetSpeed) * g_GlobalTimerDelta;

                        if (g_CurrentPlayer->speedforwards < targetSpeed)
                        {
                            g_CurrentPlayer->speedforwards = targetSpeed;
                        }
                    }
                }
            }
        }
    }
    else
    {
        if (moveData.digitalStepLeft)
        {
            bondviewUpdateSpeedSideways(-1);
        }
        else if (moveData.digitalStepRight)
        {
            bondviewUpdateSpeedSideways(1);
        }
        else
        {
            bondviewUpdateSpeedSideways(0);
        }

        if (moveData.canTurnTank) // ?? not sure why this tank property is used here. Is the name wrong?
        {
            g_CurrentPlayer->speedsideways = (f32) moveData.analogStrafe / 70.0f;
        }

        if (moveData.digitalStepForward)
        {
            bondviewUpdateSpeedForwards(1);
            g_CurrentPlayer->speedmaxtime60 += g_ClockTimer;
        }
        else if (moveData.digitalStepBack)
        {
            bondviewUpdateSpeedForwards(-1);
        }
        else
        {
            bondviewUpdateSpeedForwards(0);
        }

        if (moveData.canLookAhead)
        {
            g_CurrentPlayer->speedforwards = (f32) moveData.analogWalk / 70.0f;

            if (moveData.analogWalk > 60)
            {
                g_CurrentPlayer->speedmaxtime60 += g_ClockTimer;
            }
            else
            {
                g_CurrentPlayer->speedmaxtime60 = 0;
            }
        }

#ifdef GEVR
        /* Tabletop Diorama twin-stick movement: project Left Stick (in viewer/tabletop
         * frame) onto Bond's facing (vv_theta) so Bond runs, strafes, and backpedals
         * smoothly in 360 degrees relative to your viewpoint while aiming anywhere. */
        {
            extern int vr_mr_diorama_active(void);
            extern int vr_mr_diorama_viewer_yaw(float *yawDegOut);
            extern int vr_mr_room_bond_active(void);
            extern f32 gevrMoveStickX, gevrMoveStickY;
            s_gevrDioTwinMove = FALSE;
            if (g_gevrStereo && vr_mr_diorama_active() && !vr_mr_room_bond_active() &&
                g_CurrentPlayer->mpmenuon == FALSE && g_CurrentPlayer->watch_animation_state == 0)
            {
                f32 lx = gevrMoveStickX, ly = gevrMoveStickY;
                f32 mag = sqrtf(lx * lx + ly * ly);
                f32 viewYawDeg = g_CurrentPlayer->vv_theta;
                if (mag > 0.14f && vr_mr_diorama_viewer_yaw(&viewYawDeg))
                {
                    f32 norm = (mag > 1.0f) ? (1.0f / mag) : 1.0f;
                    f32 vRad = viewYawDeg * (M_PI_F / 180.0f);
                    f32 bRad = g_CurrentPlayer->vv_theta * (M_PI_F / 180.0f);
                    f32 vFwdX   = -sinf(vRad), vFwdZ   =  cosf(vRad);
                    f32 vRightX = -cosf(vRad), vRightZ = -sinf(vRad);
                    f32 wx = (vRightX * lx + vFwdX * ly) * norm;
                    f32 wz = (vRightZ * lx + vFwdZ * ly) * norm;
                    f32 bFwdX   = -sinf(bRad), bFwdZ   =  cosf(bRad);
                    f32 bRightX = -cosf(bRad), bRightZ = -sinf(bRad);
                    g_CurrentPlayer->speedforwards = wx * bFwdX   + wz * bFwdZ;
                    g_CurrentPlayer->speedsideways = wx * bRightX + wz * bRightZ;
                    s_gevrDioTwinMove = TRUE;
                    /* the sprint builds running any way, as running forward does */
                    if (mag * norm > 0.85f) g_CurrentPlayer->speedmaxtime60 += g_ClockTimer;
                    else g_CurrentPlayer->speedmaxtime60 = 0;
                }
                else
                {
                    g_CurrentPlayer->speedforwards = 0.0f;
                    g_CurrentPlayer->speedsideways = 0.0f;
                }
            }
        }
#endif

        if (g_CurrentPlayer->speedforwards > 1.0f)
        {
            g_CurrentPlayer->speedforwards = 1;
        }

        if (g_CurrentPlayer->speedforwards < -1.0f)
        {
            g_CurrentPlayer->speedforwards = -1.0f;
        }

        if (g_CurrentPlayer->speedsideways > 1)
        {
            g_CurrentPlayer->speedsideways = 1;
        }

        if (g_CurrentPlayer->speedsideways < -1)
        {
            g_CurrentPlayer->speedsideways = -1;
        }

        g_CurrentPlayer->speedforwards *= 1.08f;
        g_CurrentPlayer->speedforwards *= g_CurrentPlayer->speedboost;

#ifdef GEVR
        if (!s_gevrDioTwinMove && (moveData.canLookAhead == 0) && (moveData.digitalStepForward == 0))
#else
        if ((moveData.canLookAhead == 0) && (moveData.digitalStepForward == 0))
#endif
        {
            g_CurrentPlayer->speedmaxtime60 = 0;
        }

        if (moveData.rLeanLeft)
        {
            currentPlayerSetSwayTarget(-1);
        }
        else if (moveData.rLeanRight)
        {
            currentPlayerSetSwayTarget(1);
        }
        else
        {
            currentPlayerSetSwayTarget(0);
        }

#ifdef GEVR
        /*
         * Quest: 1.2 Solitaire only crouches while aiming (R + C-down, and it
         * stands again as soon as C-down is let go). The Perfect Dark VR port's
         * stick-click crouch is a toggle; port/src/input.c flips it on the left
         * stick click. Crouch-disabling weapons are respected as the game does.
         */
        {
            static s32 wascrouchtoggled = FALSE;
            s32 crouchtoggled = gevrCrouchToggled();

            /* the local player's: online this headset's slot, offline the own controls' (a local split screen's others have no toggle) */
            if (get_cur_playernum() == (netIsActive() ? netGetLocalSlot() : inputOwnPlayer()))
            {

            if (crouchtoggled
                && !bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_DISABLE_CROUCH))
            {
                moveData.crouchDown = TRUE;
                moveData.crouchUp = FALSE;
            }
            else if (wascrouchtoggled)
            {
                moveData.crouchDown = FALSE;
                moveData.crouchUp = TRUE;
            }

                wascrouchtoggled = crouchtoggled;
            }
        }
#endif

        if (moveData.crouchDown)
        {
            currentPlayerAdjustCrouchPos(-2);
        }
        else if (moveData.crouchUp)
        {
            currentPlayerAdjustCrouchPos(2);
        }
    }

    if (g_CurrentPlayer->speedmaxtime60 >= THREE_SECOND_TICKS)
    {
        if (g_CurrentPlayer->speedboost < SPEED_RUN_MAX)
        {
            g_CurrentPlayer->speedboost += (SPEED_TICK_ADJUST * g_GlobalTimerDelta);
        }

        if (g_CurrentPlayer->speedboost > SPEED_RUN_MAX)
        {
            g_CurrentPlayer->speedboost = SPEED_RUN_MAX;
        }
    }
    else
    {
        if (g_CurrentPlayer->speedboost > SPEED_REGULAR_MAX)
        {
            g_CurrentPlayer->speedboost -= (SPEED_TICK_ADJUST * g_GlobalTimerDelta);
        }

        if (g_CurrentPlayer->speedboost < SPEED_REGULAR_MAX)
        {
            g_CurrentPlayer->speedboost = SPEED_REGULAR_MAX;
        }
    }

    if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
    {
        // By default the camera is pitched slightly below the horizon
        targetPitch = -4.0f;

        // lookaheadcentreenabled is always true, so this block always executes.
        if (g_CurrentPlayer->lookaheadcentreenabled)
        {
            spC0 = g_CurrentPlayer->field_488.current_tile_ptr;
            spBC = 300.0f;

            // prop, f32 *collision_radius, f32 *height, f32 *always_30
            bondviewGetCollisionRadius(g_CurrentPlayer->prop, &spA0.f[0], &spA0.f[2], &spA0.f[1]);

            spAC.f[0] = g_CurrentPlayer->field_488.collision_position.f[0] + (g_CurrentPlayer->field_488.theta_transform.f[0] * 300.0f);
            spAC.f[1] = g_CurrentPlayer->field_488.collision_position.f[1];
            spAC.f[2] = g_CurrentPlayer->field_488.collision_position.f[2] + (g_CurrentPlayer->field_488.theta_transform.f[2] * 300.0f);

            stanResetHits();

            if (stanTestLineUnobstructed(&spC0, g_CurrentPlayer->field_488.collision_position.f[0], g_CurrentPlayer->field_488.collision_position.f[2], spAC.f[0], spAC.f[2], CDTYPE_CLOSEDDOORS, spA0.f[2], spA0.f[1], 0, 1.0f))
            {
                spAC.f[1] = bondviewYPositionRelated(spC0, spAC.f[0], spAC.f[2]);
            }
            else
            {
                chrlvStanPointPointIntersection(&g_CurrentPlayer->field_488.collision_position, &g_CurrentPlayer->field_488.theta_transform, (struct coord3d *) &spAC);
                ftemp_nostack_spD0 = spAC.f[0] - g_CurrentPlayer->field_488.collision_position.f[0];
                ftemp_nostack_spCC = spAC.f[2] - g_CurrentPlayer->field_488.collision_position.f[2];
                spBC = sqrtf((ftemp_nostack_spD0 * ftemp_nostack_spD0) + (ftemp_nostack_spCC * ftemp_nostack_spCC));
                spAC.f[1] = bondviewYPositionRelated(spC0, spAC.f[0], spAC.f[2]);
            }

            if (spBC > 0)
            {
                ftemp_nostack_spC8 = spAC.f[1] - g_CurrentPlayer->stanHeight;

                if ((ftemp_nostack_spC8 > -300.0f) && (ftemp_nostack_spC8 < 500.0f))
                {
                    targetPitch = ((atan2f(ftemp_nostack_spC8, spBC) * 360.0f) / M_TAU_F) + -4.0f;

                    if (targetPitch >= 180.0f)
                    {
                        targetPitch -= 360.0f;
                    }

                    if (targetPitch > 0)
                    {
                        targetPitch *= 0.8666667f;
                    }
                }
            }
        }

        if ((g_CurrentPlayer->movecentrerelease) && (moveData.analogWalk < 40) && (moveData.analogWalk > -40))
        {
            g_CurrentPlayer->movecentrerelease = FALSE;
        }


        if (g_PlayerIsInTank == 0)
        {
            /**
             * If the player is giving manual pitch inputs, stop the automatic look ahead pitch adjust.
             */
            if ((moveData.speedVertaDown > 0) || (moveData.speedVertaUp > 0))
            {
                g_CurrentPlayer->docentreupdown = FALSE;
                g_CurrentPlayer->prevupdown = TRUE;
                g_CurrentPlayer->automovecentre = FALSE;
            }
            else
            {
                if (moveData.disableLookAhead)
                {
                    g_CurrentPlayer->automovecentre = FALSE;
                }
                else if (g_CurrentPlayer->automovecentreenabled)
                {
                    if ((moveData.canLookAhead) && ((moveData.analogWalk > 60) || (moveData.analogWalk < -60)))
                    {
                        g_CurrentPlayer->automovecentre = TRUE;
                    }

                    /**
                     * If the player's camera pitch is 5 degrees above the target pitch or 10 degrees below the target pitch,
                     * and move centre is allowed, look ahead (docentreupdown) can be activated.
                     */
                    if ((g_CurrentPlayer->automovecentre)
                        && (( ((targetPitch + 5.0f) < g_CurrentPlayer->vv_verta)) || (g_CurrentPlayer->vv_verta < (targetPitch + -FLOAT_TEN_A)))
                        && (g_CurrentPlayer->movecentrerelease == FALSE))
                    {
                        g_CurrentPlayer->docentreupdown = TRUE;
                    }
                }
                /**
                 * fastmovecentreenabled is never set to true, so this block can never execute. Cut option?
                 */
                else if ((g_CurrentPlayer->fastmovecentreenabled)
                    && (moveData.canLookAhead)
                    && ((moveData.analogWalk > 60) || (moveData.analogWalk < -60))
                    && (( ((targetPitch + 5.0f) < g_CurrentPlayer->vv_verta)) || (g_CurrentPlayer->vv_verta < (targetPitch + -FLOAT_TEN_A)))
                    && (g_CurrentPlayer->movecentrerelease == FALSE))
                {
                    g_CurrentPlayer->docentreupdown = TRUE;
                }

                g_CurrentPlayer->prevupdown = FALSE;
            }
        }

        /**
         * If look ahead (docentreupdown) is active, adjust the player's camera pitch to the target pitch.
         */
        if (g_CurrentPlayer->docentreupdown)
        {
            if (g_PlayerIsInTank == 0)
            {
                ftemp_nostack_spB8 = (g_CurrentPlayer->speedverta * g_CurrentPlayer->speedverta * 0.5f) / 0.05f;

                if ((targetPitch + ftemp_nostack_spB8) < g_CurrentPlayer->vv_verta)
                {
                    bondviewCurrentPlayerUpdateSpeedVerta(1.0f);
                }
                else if (g_CurrentPlayer->vv_verta < (targetPitch - ftemp_nostack_spB8))
                {
                    bondviewCurrentPlayerUpdateSpeedVerta(-1.0f);
                }
                else
                {
                    bondviewCurrentPlayerUpdateSpeedVerta(0);
                }

                ftemp_nostack_spB8 = g_CurrentPlayer->vv_verta + (2.0f * (g_CurrentPlayer->speedverta * g_GlobalTimerDelta));

                if ((targetPitch < g_CurrentPlayer->vv_verta) && (targetPitch < ftemp_nostack_spB8))
                {
                    g_CurrentPlayer->vv_verta = ftemp_nostack_spB8;
                }
                else if ((g_CurrentPlayer->vv_verta < targetPitch) && (ftemp_nostack_spB8 < targetPitch))
                {
                    g_CurrentPlayer->vv_verta = ftemp_nostack_spB8;
                }
                else
                {
                    g_CurrentPlayer->vv_verta = targetPitch;
                    g_CurrentPlayer->speedverta = 0;

                    if (g_CurrentPlayer->prevupdown == FALSE)
                    {
                        g_CurrentPlayer->docentreupdown = FALSE;
                    }
                }
            }
        }
        else
        {
            if (moveData.canNaturalPitch)
            {
                ftemp_nostack_sp98 = viGetFovY() / 60.0f;
                ftemp_nostack_sp94 = (f32) moveData.analogPitch / 70.0f;

                if (ftemp_nostack_sp94 > 1)
                {
                    ftemp_nostack_sp94 = 1;
                }
                else if (ftemp_nostack_sp94 < -1)
                {
                    ftemp_nostack_sp94 = -1;
                }

                if (ftemp_nostack_sp94 >= 0)
                {
                    ftemp_nostack_sp94 *= ftemp_nostack_sp94;
                }
                else
                {
                    ftemp_nostack_sp94 *= -ftemp_nostack_sp94;
                }

                g_CurrentPlayer->speedverta = -ftemp_nostack_sp94 * ftemp_nostack_sp98;
            }
            else if (moveData.speedVertaDown > 0)
            {
                bondviewCurrentPlayerUpdateSpeedVerta(moveData.speedVertaDown);

                // Bug? This is true for every value except exactly 60.
                if ((moveData.canLookAhead) && ((moveData.analogWalk > 60) || (moveData.analogWalk < 60)))
                {
                    g_CurrentPlayer->movecentrerelease = TRUE;
                }
            }
            else if (moveData.speedVertaUp > 0)
            {
                bondviewCurrentPlayerUpdateSpeedVerta(-moveData.speedVertaUp);

                if ((moveData.canLookAhead) && ((moveData.analogWalk > 60) || (moveData.analogWalk < 60)))
                {
                    g_CurrentPlayer->movecentrerelease = TRUE;
                }
            }
            else
            {
                bondviewCurrentPlayerUpdateSpeedVerta(0);
            }

            g_CurrentPlayer->vv_verta += g_CurrentPlayer->speedverta * g_GlobalTimerDelta * 3.5f;
#if defined(GEVR_PC) || defined(GEVR_FLAT)
            /* Mouse pitch (Midas): the delta is the angle, added after the
             * engine's own integration; its limits below still apply. Not
             * while aiming: then the mouse moves the crosshair. */
            if (g_portMouseDirect && g_portMousePitchDeg != 0.0f && !g_CurrentPlayer->insightaimmode)
            {
                g_CurrentPlayer->vv_verta += g_portMousePitchDeg * portMouseFovRatio();
            }
#endif

            if ((g_PlayerIsInTank == 1) && (g_EnterTankAudioState == TANK_RUN_STATE_RUNNING) && (g_CurrentPlayer->vv_verta < -20.0f))
            {
                g_CurrentPlayer->vv_verta = -20.0f;
            }
        }
    }

    if (moveData.canNaturalTurn)
    {
        ftemp_nostack_sp8C = viGetFovY();
        ftemp_nostack_sp84 = (f32) moveData.analogTurn / 70.0f;

        if (ftemp_nostack_sp84 > 1)
        {
            ftemp_nostack_sp84 = 1;
        }
        else if (ftemp_nostack_sp84 < -1)
        {
            ftemp_nostack_sp84 = -1;
        }

        if (ftemp_nostack_sp84 >= 0)
        {
            ftemp_nostack_sp84 *= ftemp_nostack_sp84;
        }
        else
        {
            ftemp_nostack_sp84 *= -ftemp_nostack_sp84;
        }

        ftemp_nostack_sp88 = (ftemp_nostack_sp8C / FOV_Y_F);
        g_CurrentPlayer->speedtheta = ftemp_nostack_sp84 * ftemp_nostack_sp88;
    }
    else if (moveData.aimTurnLeftSpeed > 0)
    {
        bondviewCurrentPlayerUpdateSpeedTheta(moveData.aimTurnLeftSpeed);
    }
    else if (moveData.aimTurnRightSpeed > 0)
    {
        bondviewCurrentPlayerUpdateSpeedTheta(-moveData.aimTurnRightSpeed);
    }
    else
    {
        bondviewCurrentPlayerUpdateSpeedTheta(0);
    }

    if (g_PlayerIsInTank == 1)
    {
        if (g_EnterTankAudioState == TANK_RUN_STATE_RUNNING)
        {
            ftemp_nostack_sp80 = 0;

            if (moveData.canNaturalTurn)
            {
                ftemp_nostack_sp80 = g_CurrentPlayer->speedtheta * 0.3f;
            }
            else if (moveData.aimTurnLeftSpeed > 0)
            {
                ftemp_nostack_sp80 = sub_GAME_7F080228(1) * 0.3f;
            }
            else if (moveData.aimTurnRightSpeed > 0)
            {
                ftemp_nostack_sp80 = sub_GAME_7F080228(-1) * 0.3f;
            }

            for (i_1=0; i_1<g_ClockTimer; i_1++)
            {
                g_TankTurnSpeed = (TANKUPDATEROTATION_SCALE * g_TankTurnSpeed) + ftemp_nostack_sp80;
            }

            g_CurrentPlayer->speedtheta = g_TankTurnSpeed * TANK_VERT_ANGLE_RAD_FACTOR;
        }
        else
        {
            g_CurrentPlayer->speedtheta = 0;
        }
    }

    if (moveData.detonating)
    {
        g_CurrentPlayer->hands[GUNRIGHT].weapon_action_state = GUN_ANIM_STATE_IDLE;
        g_CurrentPlayer->hands[GUNRIGHT].weapon_current_animation = 0;
        trigger_remote_mine_detonation();
    }

    canCycleWeapons = 1;

    if ((getPlayerCount() >= 2) && (get_scenario() == 2) && (bondinvIsAliveWithFlag()))
    {
        canCycleWeapons = 0;
    }

    if (canCycleWeapons)
    {
#ifdef GEVR_FLAT
        {
            extern s32 inputConsumePrevWeapon(s32 player);
            if (!moveData.detonating && inputConsumePrevWeapon(get_cur_playernum()))
            {
                moveData.weaponBackOffset = 1;
            }
        }
#endif
        if (moveData.weaponBackOffset)
        {
            backstep_through_inventory();
        }

        if (moveData.weaponForwardOffset)
        {
            advance_through_inventory();
        }
    }

    if (moveData.canSwivelGun)
    {
        g_CurrentPlayer->controldef = CONTROLLER_CONFIG_HONEY;
    }
    else if (moveData.canManualAim)
    {
        g_CurrentPlayer->controldef = CONTROLLER_CONFIG_KISSY;
    }

#if defined(GEVR_PC) || defined(GEVR_FLAT)
    /* Aim-mode crosshair from the mouse (Midas): the stick places the
     * crosshair absolutely, a mouse is relative, so its turn accumulates into
     * an offset clamped to the stick's reach and cleared when aiming ends. */
    if (get_cur_playernum() != (netIsActive() ? netGetLocalSlot() : inputOwnPlayer()))
    {
        /* the offset is the mouse's player's (online this machine's slot, as the sample above;
         * it was player 1's, so a client's mouse or finger did nothing while aiming, #374);
         * other players' ticks leave it alone */
    }
    else if (g_CurrentPlayer->controldef != CONTROLLER_CONFIG_KISSY || !moveData.canManualAim)
    {
        g_bondviewMouseSwivelX = 0.0f;
        g_bondviewMouseSwivelY = 0.0f;
        g_bondviewAimSeeded = 0;
        g_bondviewAimMouseMoved = 0;
        /* who swayed the gun last: the mouse, or the stick and keys */
        if (g_portMouseYawDeg != 0.0f || g_portMousePitchDeg != 0.0f)
        {
            g_bondviewSwayFromMouse = 1;
        }
        else if (g_CurrentPlayer->speedtheta != 0.0f || g_CurrentPlayer->speedverta != 0.0f)
        {
            g_bondviewSwayFromMouse = 0;
        }
    }
    else
    {
        if (!g_bondviewAimSeeded)
        {
            /* Aim entry: start the crosshair where the gun points, when the
             * mouse did the looking (pos * (1 - d), gunfire.c's sway filter) */
            g_bondviewAimSeeded = 1;
            if (g_portMouseDirect && g_bondviewSwayFromMouse)
            {
                f32 d = g_CurrentPlayer->guncrossdamp;
                s32 autoGun = bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_HAS_AUTO_AIM);

                if (d > 0.0f && d < 1.0f)
                {
                    if (!portTankTurretWeaponHeld()
                        && !(autoGun && g_CurrentPlayer->autoaim_target_x && currentPlayerGetXAutoAimEnabledRedirect()))
                    {
                        g_bondviewMouseSwivelX = g_CurrentPlayer->crosshair_x_pos * (1.0f - d);
                    }
                    if (!(autoGun && g_CurrentPlayer->autoaim_target_y && currentPlayerGetYAutoAimEnabledRedirect()))
                    {
                        g_bondviewMouseSwivelY = g_CurrentPlayer->crosshair_y_pos * (1.0f - d);
                    }
                }
            }
        }
        if (g_portMouseYawDeg != 0.0f || g_portMousePitchDeg != 0.0f)
        {
            g_bondviewAimMouseMoved = 1;
            /* the tank's own gun: mouse X stays on the turret */
            if (!portTankTurretWeaponHeld())
            {
                g_bondviewMouseSwivelX += g_portMouseYawDeg * AIM_CROSSHAIR_PER_DEG;
            }
            g_bondviewMouseSwivelY -= g_portMousePitchDeg * AIM_CROSSHAIR_PER_DEG * portAimIsoY();
        }
        else if (!g_bondviewAimMouseMoved
                 && (moveData.controlStickXRaw != 0 || moveData.controlStickYRaw != 0))
        {
            /* the stick took over without the mouse: drop the seed so a pad glides as vanilla */
            g_bondviewMouseSwivelX = 0.0f;
            g_bondviewMouseSwivelY = 0.0f;
        }
        if (g_bondviewMouseSwivelX >  0.65f) g_bondviewMouseSwivelX =  0.65f;
        if (g_bondviewMouseSwivelX < -0.65f) g_bondviewMouseSwivelX = -0.65f;
        if (g_bondviewMouseSwivelY >  0.65f) g_bondviewMouseSwivelY =  0.65f;
        if (g_bondviewMouseSwivelY < -0.65f) g_bondviewMouseSwivelY = -0.65f;
    }
#endif

    if (g_CurrentPlayer->controldef == CONTROLLER_CONFIG_HONEY)
    {
        gunSetAimType(0);

        if (moveData.canAutoAim
            && currentPlayerGetXAutoAimEnabledRedirect()
            && g_CurrentPlayer->autoaim_target_x
            && bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_HAS_AUTO_AIM))
        {
            sp70 = g_CurrentPlayer->autoaimx;
        }
        else
        {
            sp70 = g_CurrentPlayer->speedtheta * 0.3f;
        }

        if (moveData.canAutoAim
            && currentPlayerGetYAutoAimEnabledRedirect()
            && g_CurrentPlayer->autoaim_target_y
            && bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_HAS_AUTO_AIM))
        {
            ftemp_nostack_sp78 = g_CurrentPlayer->autoaimy;
        }
        else
        {
            ftemp_nostack_sp78 = -g_CurrentPlayer->speedverta * 0.1f;
        }

#if defined(GEVR_PC) || defined(GEVR_FLAT)
        /* Mouse gun sway (Midas): the mouse doesn't touch speedtheta /
         * speedverta, which the sway comes from, so this tick's applied angle
         * goes back in as the equivalent rate. Not on an axis auto-aim steers. */
        if (g_portMouseDirect && g_GlobalTimerDelta > 0.0f)
        {
            f32 ratio = portMouseFovRatio();

            if (g_portMouseYawDeg != 0.0f && !(moveData.canAutoAim
                && currentPlayerGetXAutoAimEnabledRedirect()
                && g_CurrentPlayer->autoaim_target_x
                && bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_HAS_AUTO_AIM)))
            {
                sp70 += ((g_portMouseYawDeg * ratio) / (g_GlobalTimerDelta * 3.5f)) * 0.3f;
            }
            if (g_portMousePitchDeg != 0.0f && !(moveData.canAutoAim
                && currentPlayerGetYAutoAimEnabledRedirect()
                && g_CurrentPlayer->autoaim_target_y
                && bondwalkItemCheckBitflags(getCurrentPlayerWeaponId(GUNRIGHT), WEAPONSTATBITFLAG_HAS_AUTO_AIM)))
            {
                ftemp_nostack_sp78 -= ((g_portMousePitchDeg * ratio) / (g_GlobalTimerDelta * 3.5f)) * 0.1f;
            }
        }
#endif

        sub_GAME_7F067F58(sp70, ftemp_nostack_sp78, MAX_AIMLOCK_SPEED_DEFAULT);
    }
    else if (g_CurrentPlayer->controldef == CONTROLLER_CONFIG_KISSY)
    {
        gunSetAimType(0);
#if defined(GEVR_PC) || defined(GEVR_FLAT)
        { /* the stick's position plus the mouse's offset (its player's), same clamp */
            const s32 mouseplayer = netIsActive() ? netGetLocalSlot() : inputOwnPlayer();
            f32 swx = (((f32) moveData.controlStickXRaw * 0.65f) / 80.0f)
                + (get_cur_playernum() == mouseplayer ? g_bondviewMouseSwivelX : 0.0f);
            f32 swy = (((f32) moveData.controlStickYRaw * 0.65f) / 80.0f)
                + (get_cur_playernum() == mouseplayer ? g_bondviewMouseSwivelY : 0.0f);
            if (swx >  0.65f) swx =  0.65f;
            if (swx < -0.65f) swx = -0.65f;
            if (swy >  0.65f) swy =  0.65f;
            if (swy < -0.65f) swy = -0.65f;
            sub_GAME_7F067FBC(swx, swy);
        }
#else
        sub_GAME_7F067FBC(((f32) moveData.controlStickXRaw * 0.65f) / 80.0f, ((f32) moveData.controlStickYRaw * 0.65f) / 80.0f);
#endif
    }
}


/**
 * Perfect Dark playerTickDamageAndHealth
 *
 * NTSC address 7F083FC8.
 * NTSC-J address 7F0845D8.
 * EU address 7F08406C.
*/
void bondviewPlayerTickDamageAndHealth(void)
{
#ifdef GEVR
    /*
     * The top message and the match clock have one switch for the screen
     * (g_UpperTextDisplayFlag, clock_drawn_flag), not one a player. A host's
     * bots hit each other all match, and each hit blinked the local
     * player's countdown and clock (user, 2026-10-07); then the local
     * player's own hits, taken from bots fighting through warmup, blinked
     * "MATCH STARTS IN" (user, 2026-10-08). Online no damage flash hides
     * them: the countdown and the clock matter more than a hit's flash.
     * Solo keeps GoldenEye's.
     */
    const bool screenHud = !netIsActive();
#endif
    // update damage showtime
    if (g_CurrentPlayer->damageshowtime >= 0)
    {
        // 0: This is the first frame of damage
        if (g_CurrentPlayer->damageshowtime == 0)
        {
            gunSetGunAmmoVisible(GUNAMMOREASON_DAMAGE, FALSE);
            gunSetSightVisible(GUNSIGHTREASON_DAMAGE, FALSE);
            hudmsgsSetOff(4);
#ifdef GEVR
            if (screenHud)
#endif
            {
                bondviewSetUpperTextDisplayFlag(PLAYERFLAG_NOTIMER);
                countdownTimerSetVisible(8, 0);
            }

            g_CurrentPlayer->damagetype = (s32)(currentPlayerGetHealth() * 8.0f);

            if (g_CurrentPlayer->damagetype >= 8)
            {
                g_CurrentPlayer->damagetype = 7;
            }

// Ensure we don't read out of bounds of the g_DamageTypes array.
#if defined(VERSION_EU) || defined(VERSION_JP)
            if (g_CurrentPlayer->damagetype < 0)
            {
                g_CurrentPlayer->damagetype = 0;
            }
#endif
        }

#ifdef VERSION_US
        if (
            (g_DamageTypes[g_CurrentPlayer->damagetype].field_0x8 >= g_CurrentPlayer->damageshowtime)
            || (g_DamageTypes[g_CurrentPlayer->damagetype].flashEndFrame >= g_CurrentPlayer->damageshowtime))
        {
            if (!g_CurrentPlayer->bonddead)
            {
#else
        if (!g_CurrentPlayer->bonddead
            && (
                (g_DamageTypes[g_CurrentPlayer->damagetype].field_0x8 >= g_CurrentPlayer->damageshowtime)
                || (g_DamageTypes[g_CurrentPlayer->damagetype].flashEndFrame >= g_CurrentPlayer->damageshowtime)))
        {
#endif
            if (g_CurrentPlayer->damageshowtime >= g_DamageTypes[g_CurrentPlayer->damagetype].flashStartFrame
                && g_CurrentPlayer->damageshowtime <= g_DamageTypes[g_CurrentPlayer->damagetype].flashEndFrame)
            {
                f32 frac;
#ifdef VERSION_US
                s32 flashdoneframes;
                s32 totalframes;
                s32 flashfullframe;
#else
                f32 flashdoneframes;
                f32 totalframes;
                f32 flashfullframe;
#endif

                flashdoneframes = g_CurrentPlayer->damageshowtime - g_DamageTypes[g_CurrentPlayer->damagetype].flashStartFrame;
                flashfullframe = g_DamageTypes[g_CurrentPlayer->damagetype].flashFullFrame;
                totalframes = g_DamageTypes[g_CurrentPlayer->damagetype].flashEndFrame - g_DamageTypes[g_CurrentPlayer->damagetype].flashStartFrame;

                if (flashdoneframes < flashfullframe)
                {
                    frac = (g_DamageTypes[g_CurrentPlayer->damagetype].maxAlpha * (f32)flashdoneframes) / (f32)flashfullframe;
                }
                else
                {
                    frac = (g_DamageTypes[g_CurrentPlayer->damagetype].maxAlpha * (f32)(totalframes - flashdoneframes)) / (f32)(totalframes - flashfullframe);
                }

#ifdef GEVR
                /* the launcher's "Red flash when hit" (#95); the show time
                 * still runs, as it also spaces out the hits taken */
                if (!(g_gevrStereo && !VrDamageFlash))
#endif
                currentPlayerSetFadeColour(
                    g_DamageTypes[g_CurrentPlayer->damagetype].red,
                    g_DamageTypes[g_CurrentPlayer->damagetype].green,
                    g_DamageTypes[g_CurrentPlayer->damagetype].blue,
                    frac);
            }
#ifdef VERSION_US
            }
#endif

            if (g_CurrentPlayer->watch_animation_state == WATCH_ANIMATION_0x0)
            {
#if defined(VERSION_US)
                g_CurrentPlayer->damageshowtime += g_ClockTimer;
#else
                g_CurrentPlayer->damageshowtime += g_GlobalTimerDelta;
#endif
            }
            else
            {
#if defined(VERSION_US)
                g_CurrentPlayer->damageshowtime += speedgraphframes;
#else
                g_CurrentPlayer->damageshowtime += jpD_800484D0;
#endif
            }
        }
        else /* (damage showtime is over) */
        {
            g_CurrentPlayer->damageshowtime = -1;
            currentPlayerSetFadeColour(0xFF, 0xFF, 0xFF, 0);

            if (!g_CurrentPlayer->bonddead)
            {
                gunSetGunAmmoVisible(GUNAMMOREASON_DAMAGE, TRUE);
                gunSetSightVisible(GUNSIGHTREASON_DAMAGE, TRUE);
                hudmsgsSetOn(4);
#ifdef GEVR
                if (screenHud)
#endif
                {
                    bondviewClearUpperTextDisplayFlag(PLAYERFLAG_NOTIMER);
                    countdownTimerSetVisible(8, 1);
                }
            }
        }
    }

    // update health showtime
    if (g_CurrentPlayer->healthshowtime >= 0)
    {
        // 0: This is the first frame of damage
        if (g_CurrentPlayer->healthshowtime == 0)
        {
            g_CurrentPlayer->healthdamagetype = (s32)(currentPlayerGetHealth() * 8.0f);

            if (g_CurrentPlayer->healthdamagetype >= 8)
            {
                g_CurrentPlayer->healthdamagetype = 7;
            }

#if defined(VERSION_EU) || defined(VERSION_JP)
            if (g_CurrentPlayer->healthdamagetype < 0)
            {
                g_CurrentPlayer->healthdamagetype = 0;
            }
#endif
        }

        if (!g_CurrentPlayer->bonddead)
        {
            if ((g_CurrentPlayer->healthshowtime >= g_HealthDisplayDurations[g_CurrentPlayer->healthdamagetype].validStartFrame)
                && (g_HealthDisplayDurations[g_CurrentPlayer->healthdamagetype].updateToRealHealthFrame >= g_CurrentPlayer->healthshowtime))
            {
                g_CurrentPlayer->apparenthealth = g_CurrentPlayer->oldhealth;
                g_CurrentPlayer->apparentarmour = g_CurrentPlayer->oldarmour;
#if defined(VERSION_US)
                g_CurrentPlayer->healthshowtime += g_ClockTimer;
#else
                g_CurrentPlayer->healthshowtime += g_GlobalTimerDelta;
#endif
            }
            else if ((g_CurrentPlayer->healthshowtime >= g_HealthDisplayDurations[g_CurrentPlayer->healthdamagetype].validStartFrame)
                && (g_HealthDisplayDurations[g_CurrentPlayer->healthdamagetype].hideHealthFrame >= g_CurrentPlayer->healthshowtime))
            {
                g_CurrentPlayer->apparenthealth = g_CurrentPlayer->bondhealth;
                g_CurrentPlayer->apparentarmour = g_CurrentPlayer->bondarmour;
#if defined(VERSION_US)
                g_CurrentPlayer->healthshowtime += g_ClockTimer;
#else
                g_CurrentPlayer->healthshowtime += g_GlobalTimerDelta;
#endif
            }
            else
            {
                g_CurrentPlayer->healthshowtime = -1;
            }
        }
        else
        {
            g_CurrentPlayer->healthshowtime = -1;
        }
    }
}

/**
 * If global flag g_SurroundBondWithExplosionsFlag is set then explosions
 * will be randomly created around Bond.
 * Perfect Dark method playerTickExplode.
 * NTSC address 7F084360.
 * EU address 7F0844A4.
*/
void bondviewPlayerTickExplode(void)
{
    s32 explosionPlayer = 0;
#ifdef GEVR
    /* The host runs the script and sends each real blast. A client must
     * not create another sequence, even after receiving the trigger. */
    if (gevrCoopPuppets()) return;
    if (gevrCoopHostGuards()) explosionPlayer = -1;
#endif
    g_PlayerTickExplodeCreatePosition++;

    if (g_SurroundBondWithExplosionsFlag
        && (g_PlayerInvincible == FALSE)
        && g_SurroundBondWithExplosionsTicks < g_GlobalTimer)
    {
        struct coord3d pos;

        pos.f[0] = g_CurrentPlayer->prop->pos.f[0];
        pos.f[1] = g_CurrentPlayer->prop->pos.f[1];
        pos.f[2] = g_CurrentPlayer->prop->pos.f[2];

        switch (g_PlayerTickExplodeCreatePosition % 4)
        {
            case 0: pos.x += 250.0f + 150.0f * RANDOMGETNEXT_F32(); break;
    		case 1: pos.x -= 250.0f + 150.0f * RANDOMGETNEXT_F32(); break;
    		case 2: pos.z += 250.0f + 150.0f * RANDOMGETNEXT_F32(); break;
    		case 3: pos.z -= 250.0f + 150.0f * RANDOMGETNEXT_F32(); break;
        }

        pos.y += 200.0f * RANDOMGETNEXT_F32() - 100.0f;

        explosionCreate(0, &pos, g_CurrentPlayer->prop->stan, EXPLOSION_DEF_PLAYER, 0, explosionPlayer, g_CurrentPlayer->prop->rooms, 0);

        g_SurroundBondWithExplosionsTicks = (randomGetNext() % (u32)PLAYER_TICKEXPLODE_FACTOR) + g_GlobalTimer + PLAYER_TICKEXPLODE_FACTOR;
    }
}


/**
 * NTSC Address 0x7F084648.
 * NTSC-J address 0x7F084CF8.
 *
 * Met by Saint Jon The Archangel in the writhing pits of hell, the beast was
 * pinned, prone on the floor. He had taken many forms throughout the ages.
 * From the creator of man to the far reaches of the universe, his perpetual
 * reincarnations reigned throughout space and time... until now. His form was
 * weak, the opposition strong. The time for atonement had finally come.
 *
 * Battered, torn, exposed, the beast slacked his gaping maw.
 *
 * "I'm sorry, Jon" he whispered.
 *
 * The archangel raised his flaming blade.
 *
 * "You are forgiven, Garfield"
 *
 * And the beast exhaled his last.
 *
 * 10 months of off and on work to match.
 * Thanks Trevor.
 * - Bethany Burns
 */
#ifdef GEVR
/*
 * Tank ride state is one set of globals. Co-op ticks every player through
 * MoveBond, and a teammate who is not on the deck used to clear those globals
 * (and drop the rider through the hull) on Runway and Streets. A remote tick
 * borrows a cleared copy and puts the rider's state back.
 */
typedef struct GevrTankGuard {
    s32 active;
    s32 inTank;
    struct PropRecord *world;
    struct PropRecord *player;
    f32 yoff;
    s32 canEnter;
} GevrTankGuard;

static void gevrCoopPushTank(GevrTankGuard *guard)
{
    guard->active = netIsActive() && get_cur_playernum() != netGetLocalSlot();
    guard->inTank = g_PlayerIsInTank;
    guard->world = g_WorldTankProp;
    guard->player = g_PlayerTankProp;
    guard->yoff = g_PlayerTankYOffset;
    guard->canEnter = g_BondCanEnterTank;
    if (!guard->active)
    {
        return;
    }
    g_PlayerIsInTank = 0;
    g_WorldTankProp = NULL;
    g_PlayerTankProp = NULL;
    g_PlayerTankYOffset = 0.0f;
    g_BondCanEnterTank = 0;
}

static void gevrCoopPopTank(const GevrTankGuard *guard)
{
    if (!guard->active)
    {
        return;
    }
    g_PlayerIsInTank = guard->inTank;
    g_WorldTankProp = guard->world;
    g_PlayerTankProp = guard->player;
    g_PlayerTankYOffset = guard->yoff;
    g_BondCanEnterTank = guard->canEnter;
}

/* Leaving the deck: the hull is solid again even if the pointer is dropped. */
static void gevrCoopReleaseTank(void)
{
    struct PropRecord *tank = g_WorldTankProp;

    g_WorldTankProp = NULL;
    g_PlayerTankProp = NULL;
    g_PlayerTankYOffset = 0.0f;
    g_BondCanEnterTank = 0;
    if (tank != NULL)
    {
        sub_GAME_7F03D058(tank, 1);
    }
}

/*
 * Only the driver's headset moved the tank; every other headset kept it
 * parked where it started. The driver's headset sends its TankRecord's pose
 * (net_coop.c netCoopSendTank) and every other headset poses the same tank
 * as the driver's MoveBond does: hull matrix, position, tile, rooms,
 * collision and the turret angles the model is drawn with.
 */
#define GEVR_COOP_TANK_HELD_US 1000000ull   /* a teammate's pose this recent: they still drive it */

static struct PropRecord *s_gevrTankSent;   /* this headset's player drove it last tick */
static struct PropRecord *s_gevrTankRemote; /* the tank a teammate drives here */
static u64 s_gevrTankRemoteUs;              /* their last pose that said driven */

void gevrCoopTankReset(void)
{
    s_gevrTankSent = NULL;
    s_gevrTankRemote = NULL;
    s_gevrTankRemoteUs = 0;
}

static s32 gevrCoopIsTank(struct PropRecord *prop)
{
    return prop != NULL && prop->type == PROP_TYPE_OBJ && prop->obj != NULL && prop->obj->type == PROPDEF_TANK
        && prop->obj->model != NULL;
}

/* MoveBond, this headset's player: its tank's pose while it drives, and once after it gets out */
static void gevrCoopSendTank(void)
{
    struct PropRecord *prop = NULL;
    struct TankRecord *tank;
    s32 driven;

    if (!gevrCoopActive() || get_cur_playernum() != netGetLocalSlot())
    {
        return;
    }
    if (g_PlayerIsInTank == 1 && gevrCoopIsTank(g_PlayerTankProp))
    {
        prop = g_PlayerTankProp;
    }
    driven = prop != NULL;
    if (!driven)
    {
        prop = s_gevrTankSent;
    }
    s_gevrTankSent = driven ? prop : NULL;
    if (!gevrCoopIsTank(prop))
    {
        return;
    }
    tank = (struct TankRecord *)prop->obj;
    netCoopSendTank(driven, prop->pos.f, tank->tank_orientation_angle, tank->turret_orientation_angle,
                    tank->turret_vertical_angle, driven && tank->is_firing_tank);
}

/* A teammate drives it: this headset's player cannot get in */
static s32 gevrCoopTankTaken(struct PropRecord *prop)
{
    return prop != NULL && prop == s_gevrTankRemote && s_gevrTankRemoteUs != 0
        && sysGetMicroseconds() - s_gevrTankRemoteUs < GEVR_COOP_TANK_HELD_US;
}

/* The level's tank nearest pos (Runway and Streets have one) */
static struct PropRecord *gevrCoopFindTank(const f32 pos[3])
{
    struct PropRecord *prop;
    struct PropRecord *best = NULL;
    f32 bestDist = 0.0f;

    if (gevrCoopIsTank(s_gevrTankRemote))
    {
        return s_gevrTankRemote;
    }
    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        f32 dx;
        f32 dz;

        if (!gevrCoopIsTank(prop))
        {
            continue;
        }
        dx = prop->pos.f[0] - pos[0];
        dz = prop->pos.f[2] - pos[2];
        if (best == NULL || dx * dx + dz * dz < bestDist)
        {
            best = prop;
            bestDist = dx * dx + dz * dz;
        }
    }
    return best;
}

/* net_coop.c: a teammate's tank pose, posed here as their MoveBond posed it */
void gevrCoopApplyTank(s32 slot, s32 driven, const f32 pos[3], f32 yaw, f32 turretyaw, f32 turretpitch, s32 firing)
{
    struct PropRecord *prop = gevrCoopFindTank(pos);
    struct ObjectRecord *obj;
    struct TankRecord *tank;
    ModelRoData_BoundingBoxRecord *bbox;
    struct StandTile *stan;
    struct player *rider;
    Mtxf mtx;

    if (prop == NULL)
    {
        return;
    }
    /* this headset's player is in it: theirs is the pose */
    if (g_PlayerIsInTank == 1 && g_PlayerTankProp == prop)
    {
        return;
    }
    obj = prop->obj;
    tank = (struct TankRecord *)obj;
    s_gevrTankRemote = prop;
    s_gevrTankRemoteUs = driven ? sysGetMicroseconds() : 0;

    tank->is_firing_tank = driven && firing;
    tank->turret_vertical_angle = turretpitch;
    tank->turret_orientation_angle = turretyaw;
    tank->tank_orientation_angle = yaw;

    matrix_4x4_set_rotation_around_y(M_TAU_F - yaw, &mtx);
    matrix_scalar_multiply(obj->model->scale, (f32 *)&mtx);
    matrix_4x4_copy(&mtx, &obj->mtx);

    /* its tile: walked from where it was, or from the rider's copy */
    stan = prop->stan;
    if (stan == NULL || !walkTilesBetweenPoints_NoCallback(&stan, prop->pos.f[0], prop->pos.f[2], pos[0], pos[2]))
    {
        rider = slot >= 0 && slot < MAX_PLAYER_COUNT ? g_playerPointers[slot] : NULL;
        if (rider != NULL && rider->field_488.current_tile_ptr != NULL)
        {
            struct StandTile *from = rider->field_488.current_tile_ptr;

            if (walkTilesBetweenPoints_NoCallback(&from, rider->field_488.collision_position.f[0],
                                                  rider->field_488.collision_position.f[2], pos[0], pos[2]) || stan == NULL)
            {
                stan = from;
            }
        }
    }
    if (stan != NULL)
    {
        prop->stan = stan;
        tank->stan_y = stanGetPositionYValue(stan, pos[0], pos[2]);
    }
    /* the driver's smoothed ground, so this headset's player drives on from here */
    bbox = (ModelRoData_BoundingBoxRecord *)((struct ModelNode *)obj->model->obj->Switches)->Child->Data;
    tank->unkD0 = (pos[1] + chrpropBBOXGetYmin(bbox) * obj->model->scale - 4.0f) / (1.0f - TANK_UNKD0_SCALE);

    obj->runtime_pos.f[0] = prop->pos.f[0] = pos[0];
    obj->runtime_pos.f[1] = prop->pos.f[1] = pos[1];
    obj->runtime_pos.f[2] = prop->pos.f[2] = pos[2];
    setupUpdateObjectRoomPosition(obj);
    chrobjCollisionRelated(obj);
}
#endif

#ifdef GEVR
/* Scale animation-driven stick travel before collision; physical walking,
 * knockback, vertical motion and the tank use separate movement paths. */
static void gevrScalePlayerWalk(f32 *x, f32 *z) {
    f32 factor = netMovementSpeedFactor(netIsActive() ? netActiveMovementSpeed() : VrMovementSpeed);
    *x *= factor;
    *z *= factor;
}
/* The movement speed rule's factor, for teleport's stamina (gevr_teleport.c). */
f32 gevrTeleportSpeedFactor(void) {
    return netMovementSpeedFactor(netIsActive() ? netActiveMovementSpeed() : VrMovementSpeed);
}
#endif

void MoveBond(s8 stick_x, s8 stick_y, u16 buttons, u16 oldbuttons)
{
    struct coord3d move_offset;
    f32 ftemp;
    f32 stack_padding_9;
    f32 sp3A0;
    s32 i;
    f32 maxspeed;
    s32 use_stanHeight;
    f32 sp390;

    move_offset = g_DefaultMoveBondOffset;

    use_stanHeight = 0;
    maxspeed = 0.0f;
    sp390 = 0.0f;

    #if defined(VERSION_US) || defined(VERSION_JP)
    if (stick_x >= 100 || stick_x <= -100) return_null(); // __LINE__ __FILE__ (#6414 bondview.c) "joystick x has value %d!\n"
    if (stick_y >= 100 || stick_y <= -100) return_null(); // __LINE__ __FILE__ (#6415 bondview.c) "joystick y has value %d!\n"
    #endif
#ifdef GEVR
    GevrTankGuard gevrTank;
    gevrCoopPushTank(&gevrTank);
#endif

    if (g_bondviewForceDisarm > 0)
    {
        g_bondviewForceDisarm++;
        if (g_bondviewForceDisarm >= 4)
        {
            g_bondviewForceDisarm = 0;
            g_CurrentPlayer->lock_hand_model[GUNLEFT] = 0;
            g_CurrentPlayer->lock_hand_model[GUNRIGHT] = 0;
            currentPlayerUnEquipWeaponWrapper(GUNLEFT, getCurrentPlayerWeaponId(GUNLEFT));
            currentPlayerUnEquipWeaponWrapper(GUNRIGHT, getCurrentPlayerWeaponId(GUNRIGHT));
        }
    }

    currentPlayerSetCameraMode(0);
    bondviewPlayerTickDamageAndHealth();
    bondviewPlayerTickExplode();
    bondviewProcessInput(stick_x, stick_y, buttons, oldbuttons);

#ifdef GEVR
    extern int gevrNetSlotIsLocalHuman(int slot);   /* net_core.c: a guest's menu stands them too */
    if (netIsActive() && gevrNetSlotIsLocalHuman(get_cur_playernum()) &&
        (g_CurrentPlayer->mpmenuon ||
         /* co-op (#94): the watch is up and the mission goes on: this player stands */
         (gevrCoopActive() && g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0)))
    {
        g_CurrentPlayer->speedforwards = 0.0f;
        g_CurrentPlayer->speedsideways = 0.0f;
    }
    if (gevrDamBoatAboard())
    {
        /* the move stick drives: the N64 stick is zeroed in stereo and is the
         * look stick on the 2D screen (input.c) */
        extern f32 gevrMoveStickX, gevrMoveStickY;

        gevrDamBoatDrive(gevrMoveStickX * 80.0f, gevrMoveStickY * 80.0f);
        /* the boat carries him; he still turns (the 2D screen's right stick) */
        g_CurrentPlayer->speedforwards = 0.0f;
        g_CurrentPlayer->speedsideways = 0.0f;
    }
    if (!netIsActive() || get_cur_playernum() == netGetLocalSlot())
    {
        extern void gevrTeleportTick(void);   /* gevr_teleport.c: the move stick's arc, and the jump */

        gevrTeleportTick();
    }
#endif

    if (lvlGetControlsLockedFlag())
    {
        bondviewPlayerStopAudioForPause();
    }

    if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0)
    {
        bondviewWatchAnimationTick();
    }

    /*
        Apply bondshotspeed vector to speedforwards scalar and speedsideways scalar.
        Crouching applies a 50% base speed reduction before applying boost.
        Bond can't be boosted while in the tank.
    */
    if (g_PlayerIsInTank == 0)
    {
        // This `if` block is Perfect Dark bwalkApplyCrouchSpeed.
        if (currentPlayerGetCrouchPos() == CROUCH_SQUAT)
        {
            g_CurrentPlayer->speedforwards *= 0.5f;
            g_CurrentPlayer->speedsideways *= 0.5f;
        }

        if ((g_CurrentPlayer->bondshotspeed.f[0] != 0.0f) || (g_CurrentPlayer->bondshotspeed.f[2] != 0.0f))
        {
            // boost forwards
            f32 shotboost_forward; // sp38C
            // boost sideways
            f32 shotboost_sideways; // sp388
            f32 shotboost_norm; // sp384

            // Assigning these two variables is done in Perfect Dark bmove0f0cba88.
            shotboost_forward =
                (-g_CurrentPlayer->bondshotspeed.f[0] * g_CurrentPlayer->vv_sintheta)
                + (g_CurrentPlayer->bondshotspeed.f[2] * g_CurrentPlayer->vv_costheta);
            shotboost_sideways =
                (-g_CurrentPlayer->bondshotspeed.f[0] * g_CurrentPlayer->vv_costheta)
                - (g_CurrentPlayer->bondshotspeed.f[2] * g_CurrentPlayer->vv_sintheta);

            shotboost_norm = sqrtf(
                (g_CurrentPlayer->bondshotspeed.f[0] * g_CurrentPlayer->bondshotspeed.f[0]) +
                (g_CurrentPlayer->bondshotspeed.f[2] * g_CurrentPlayer->bondshotspeed.f[2]));

            g_CurrentPlayer->speedforwards += shotboost_forward;
            g_CurrentPlayer->speedsideways += shotboost_sideways;

            // 3: x,y,z components of bondshotspeed
            for (i=0; i<3; i++)
            {
                if (g_CurrentPlayer->bondshotspeed.f[i] != 0.0f)
                {
                    if (g_CurrentPlayer->bondshotspeed.f[i] > 0.0f)
                    {
                        g_CurrentPlayer->bondshotspeed.f[i] -=
                            ((0.06666667f * g_GlobalTimerDelta * g_CurrentPlayer->bondshotspeed.f[i]) / shotboost_norm);

                        if (g_CurrentPlayer->bondshotspeed.f[i] < 0.0f)
                        {
                            g_CurrentPlayer->bondshotspeed.f[i] = 0.0f;
                        }
                    }
                    else if (g_CurrentPlayer->bondshotspeed.f[i] < 0.0f)
                    {
                        g_CurrentPlayer->bondshotspeed.f[i] -=
                            ((0.06666667f * g_GlobalTimerDelta * g_CurrentPlayer->bondshotspeed.f[i]) / shotboost_norm);

                        if (g_CurrentPlayer->bondshotspeed.f[i] > 0.0f)
                        {
                            g_CurrentPlayer->bondshotspeed.f[i] = 0.0f;
                        }
                    }
                }
            }
        }
    }

    /**
     * This section updates the tank turret horizontal position (turning left and right),
     * as well as turning the tank left and right.
    */
    if (g_PlayerIsInTank == 1)
    {
        f32 ftemp2;
        struct coord3d check_collision_p1;
        struct coord3d check_collision_p2;
        f32 stack_padding_1;
        s32 i_1;
        f32 curTankAngleRad;
        f32 tankChangeInAngle;
        f32 sp354;
        struct coord3d tank_collision_pt1;
        struct coord3d tank_collision_pt2;
        f32 tank_collision_dx;
        f32 tank_collision_dz;

        tankChangeInAngle = DegToRad1Fact(g_CurrentPlayer->speedtheta * g_GlobalTimerDelta) * 3.5f;
        curTankAngleRad = g_TankOrientationAngle + tankChangeInAngle;

        if (curTankAngleRad >= M_TAU_F)
        {
            curTankAngleRad -= M_TAU_F;
        }

        if (curTankAngleRad < 0.0f)
        {
            curTankAngleRad += M_TAU_F;
        }

        if (bondviewTankCollisionStatus(
            &g_CurrentPlayer->field_488.collision_position,
            g_CurrentPlayer->field_488.current_tile_ptr,
            curTankAngleRad,
            &check_collision_p1,
            &check_collision_p2))
        {
            g_TankOrientationAngle = curTankAngleRad;
        }
        else
        {
            f32 sp1E4; //x
            s32 stack_padding_1; //x
            f32 sp1FC; //x
            f32 sp324;
            f32 sp320;
            f32 sp31C;
            f32 sp20C; //x
            f32 tank_collision_norm; //x
            f32 sp210; //x
            f32 sp30C;
            f32 sp308;
            f32 sp304;

            sp31C = -1; //sp31C: scope within this block, used throughout
            sp304 = -1; //sp304: scope within this block, used throughout

            getCollisionEdge_maybe(&tank_collision_pt1, &tank_collision_pt2);

            tank_collision_dx = (tank_collision_pt2.f[0] - tank_collision_pt1.f[0]);
            tank_collision_dz = (tank_collision_pt2.f[2] - tank_collision_pt1.f[2]);

            tank_collision_norm = 1.0f / sqrtf((tank_collision_dx * tank_collision_dx) + (tank_collision_dz * tank_collision_dz));

            // sp320: scoped within this block, used throughout
            // sp324: scoped within this block, used throughout
            tank_collision_dx *= tank_collision_norm;
            tank_collision_dz *= tank_collision_norm;
            sp324 = tank_collision_dz;
            sp320 = -tank_collision_dx;

            // sp210: short lived variable
            sp210 =
                ((g_CurrentPlayer->field_488.collision_position.f[0] - check_collision_p2.f[0]) * sp324) +
                ((g_CurrentPlayer->field_488.collision_position.f[2] - check_collision_p2.f[2]) * sp320);

            if (sp210 < 0.0f)
            {
                sp210 = -sp210;
                sp324 = -sp324;
                sp320 = -sp320;
            }

            // sp20C: very short lived variable
            sp20C =
                ((g_CurrentPlayer->field_488.collision_position.f[0] - tank_collision_pt1.f[0]) * sp324) +
                ((g_CurrentPlayer->field_488.collision_position.f[2] - tank_collision_pt1.f[2]) * sp320);

            if (sp20C < sp210)
            {
                sp31C = sp210 - sp20C;
            }

            tank_collision_dx = check_collision_p2.f[0] - check_collision_p1.f[0];
            tank_collision_dz = check_collision_p2.f[2] - check_collision_p1.f[2];

            tank_collision_norm = 1.0f / sqrtf((tank_collision_dx * tank_collision_dx) + (tank_collision_dz * tank_collision_dz));

            // sp308: scoped within this block, used throughout
            // sp30C: scoped within this block, used throughout
            tank_collision_dx *= tank_collision_norm;
            tank_collision_dz *= tank_collision_norm;
            sp30C = tank_collision_dz;
            sp308 = -tank_collision_dx;

            // sp1F8 -> sp210: short lived variable
            sp210 =
                ((g_CurrentPlayer->field_488.collision_position.f[0] - check_collision_p2.f[0]) * sp30C) +
                ((g_CurrentPlayer->field_488.collision_position.f[2] - check_collision_p2.f[2]) * sp308);

            if (sp210 < 0.0f)
            {
                sp210 = -sp210;
                sp30C = -sp30C;
                sp308 = -sp308;
            }

            // sp1FC: very short lived variable
            // sp1E4: very short lived variable
            sp1FC =
                ((g_CurrentPlayer->field_488.collision_position.f[0] - tank_collision_pt1.f[0]) * sp30C) +
                ((g_CurrentPlayer->field_488.collision_position.f[2] - tank_collision_pt1.f[2]) * sp308);
            sp1E4 =
                ((g_CurrentPlayer->field_488.collision_position.f[0] - tank_collision_pt2.f[0]) * sp30C) +
                ((g_CurrentPlayer->field_488.collision_position.f[2] - tank_collision_pt2.f[2]) * sp308);

            if (sp1E4 < sp1FC)
            {
                sp1FC = sp1E4;
            }

            if (sp1FC < sp210)
            {
                sp304 = sp210 - sp1FC;
            }

            if ((sp304 >= 0.0f) && ((sp304 < sp31C) || (sp31C < 0.0f)))
            {
                sp324 = sp30C;
                sp320 = sp308;
                sp31C = sp304;
            }

            if (sp31C >= 0.0f)
            {
                move_offset.f[0] = sp31C * sp324 * 1.01f;
                move_offset.f[2] = sp31C * sp320 * 1.01f;

                bondviewCalcUpdatePlayerCollision(&move_offset, 1);

                move_offset.f[0] = 0.0f;
                move_offset.f[2] = 0.0f;

                if (bondviewTankCollisionStatus(
                    &g_CurrentPlayer->field_488.collision_position,
                    g_CurrentPlayer->field_488.current_tile_ptr,
                    curTankAngleRad,
                    &check_collision_p1,
                    &check_collision_p2))
                {
                    g_TankOrientationAngle = curTankAngleRad;
                }
                else
                {
                    tankChangeInAngle = 0.0f;
                }
            }
            else
            {
                tankChangeInAngle = 0.0f;
            }
        }

        sp354 = g_TankTurretOrientationAngleRad;
        g_TankTurretAngle += g_TankTurretTurn;
        if (g_TankTurretAngle >= M_TAU_F)
        {
            g_TankTurretAngle -= M_TAU_F;
        }

        if (g_TankTurretAngle < 0.0f)
        {
            g_TankTurretAngle += M_TAU_F;
        }

        ftemp = (DegToRad1Fact(g_CurrentPlayer->speedtheta * 3.5f) * 4.0f) + g_TankTurretAngle;

        if (ftemp < 0.0f)
        {
            ftemp += M_TAU_F;
        }

        if (ftemp >= M_TAU_F)
        {
            ftemp -= M_TAU_F;
        }

        if ((ftemp - g_TankTurretOrientationAngleRad) >= M_PI_F)
        {
            ftemp -= M_TAU_F;
        }
        else if ((ftemp - g_TankTurretOrientationAngleRad) < -M_PI_F)
        {
            ftemp += M_TAU_F;
        }

        for (i_1=0; i_1<g_ClockTimer; i_1++)
        {
            g_TankTurretOrientationAngleDeg = ((TANKUPDATEROTATION_SCALE) * g_TankTurretOrientationAngleDeg) + ftemp;
        }

        g_TankTurretOrientationAngleRad = g_TankTurretOrientationAngleDeg * (1.0f - TANKUPDATEROTATION_SCALE);

        if (g_TankTurretOrientationAngleRad >= M_TAU_F)
        {
            g_TankTurretOrientationAngleRad -= M_TAU_F;
            g_TankTurretOrientationAngleDeg = g_TankTurretOrientationAngleRad / (1.0f - TANKUPDATEROTATION_SCALE);
        }

        if (g_TankTurretOrientationAngleRad < 0.0f)
        {
            g_TankTurretOrientationAngleRad += M_TAU_F;
            g_TankTurretOrientationAngleDeg = g_TankTurretOrientationAngleRad / (1.0f - TANKUPDATEROTATION_SCALE);
        }

        if (bondviewCallTankCollisionStatus(
            &g_CurrentPlayer->field_488.collision_position,
            g_CurrentPlayer->field_488.current_tile_ptr,
            g_TankOrientationAngle) == 0)
        {
            g_TankTurretOrientationAngleRad = sp354;
            g_TankTurretOrientationAngleDeg = g_TankTurretOrientationAngleRad / (1.0f - TANKUPDATEROTATION_SCALE);
            g_TankTurretAngle = sp354;
        }

        if (g_PlayerTankProp != NULL)
        {
            // sp 0x300
            struct TankRecord *temp_tank;
            struct coord3d tank_move_offset;
            Mtxf sp2B4;
            f32 stack_padding_4;

            temp_tank = (struct TankRecord *)g_PlayerTankProp->obj;

            tank_move_offset.f[1] = 0.0f;
            tank_move_offset.f[0] = g_TankModelPositionOffset.f[0];
            tank_move_offset.f[2] = g_TankModelPositionOffset.f[2];

            matrix_4x4_set_rotation_around_y(tankChangeInAngle, &sp2B4);
            mtx4RotateVecInPlace(&sp2B4, &tank_move_offset);
            bondviewTankModelRotationRelated();

            if (0) { }

            tank_move_offset.f[1] = 0.0f;
            tank_move_offset.f[0] = g_TankModelPositionOffset.f[0] - tank_move_offset.f[0];
            tank_move_offset.f[2] = g_TankModelPositionOffset.f[2] - tank_move_offset.f[2];

            matrix_4x4_set_rotation_around_y(M_TAU_F - g_TankOrientationAngle, &sp2B4);
            matrix_scalar_multiply(temp_tank->model->scale, &sp2B4);
            mtx4RotateVecInPlace(&sp2B4, &tank_move_offset);
            bondviewCalcUpdatePlayerCollision(&tank_move_offset, 1);
        }

        if (g_ClockTimer > 0) {
            for (i=0; i<g_ClockTimer; i++)
            {
                tank_turret_turn_speed = (TANKUPDATEROTATION_SCALE * tank_turret_turn_speed) + (g_TankTurretTurn / g_GlobalTimerDelta);
            }
        }

        ftemp = tank_turret_turn_speed * (1.0f - TANKUPDATEROTATION_SCALE);

        g_CurrentPlayer->vv_theta = (
            g_TankOrientationAngle +
            g_TankTurretOrientationAngleRad +
            ((DegToRad1Fact(g_CurrentPlayer->speedtheta * 3.5f)) * (4.0f)) +
            (ftemp * 4.0f)
            ) * 360.0f / M_TAU_F;
#ifdef GEVR
        /*
         * Issue #38: in stereo the view rides the hull and the turret swivels
         * under it after the controller (gevrStereoTankTurretTurn), like a
         * gunner's seat. Riding the turret, the view turned as the turret did
         * and a controller aim would chase itself round.
         */
        if (g_gevrStereo)
        {
            g_CurrentPlayer->vv_theta = (g_TankOrientationAngle +
                                         ((DegToRad1Fact(g_CurrentPlayer->speedtheta * 3.5f)) * (4.0f))) *
                                        360.0f / M_TAU_F;
        }
#endif

        while (g_CurrentPlayer->vv_theta < 0.0f)
        {
            g_CurrentPlayer->vv_theta += 360.0f;
        }
        while (g_CurrentPlayer->vv_theta >= 360.0f)
        {
            g_CurrentPlayer->vv_theta -= 360.0f;
        }
    }
    else
    {
        stack_padding_9 = g_CurrentPlayer->vv_theta + (g_CurrentPlayer->speedtheta * g_GlobalTimerDelta * 3.5f);
#if defined(GEVR_PC) || defined(GEVR_FLAT)
        /* Mouse yaw (Midas): straight onto the camera angle; not while aiming */
        if (g_portMouseDirect && g_portMouseYawDeg != 0.0f && !g_CurrentPlayer->insightaimmode)
        {
            stack_padding_9 += g_portMouseYawDeg * portMouseFovRatio();
        }
#endif

        while (stack_padding_9 < 0.0f)
        {
            stack_padding_9 += 360.0f;
        }
        while (stack_padding_9 >= 360.0f)
        {
            stack_padding_9 -= 360.0f;
        }

        g_CurrentPlayer->vv_theta = stack_padding_9;
    }

    bondviewApplyVertaTheta();
#ifdef GEVR_FLAT
    gevrFlatLookRecord();
#endif

    // Handle crouching, and animation between standing and crouching.
    // Add basic block to declare local variables at the correct stack position.
    {
        f32 sp2AC;
        f32 stack_padding_15;

        sp2AC = 0.0f;
        if (currentPlayerGetCrouchPos() == CROUCH_SQUAT)
        {
            sp2AC = FULL_CROUCH_OFFSET;
        }
        else if (currentPlayerGetCrouchPos() == CROUCH_HALF)
        {
            sp2AC = -60.0f;
        }
        else
        {
            // removed?
            currentPlayerGetCrouchPos();
        }

        if (sp2AC != g_CurrentPlayer->ducking_height_offset)
        {
            chrobjApplySpeed(
                &g_CurrentPlayer->ducking_height_offset,
                sp2AC,
                &g_CurrentPlayer->field_A4,
                CHR_OBJ_ACCEL_SPEED_FACTOR,
                CHR_OBJ_ACCEL_SPEED_FACTOR,
                CHR_OBJ_MAXSPEED);
        }

        if (sp2AC == g_CurrentPlayer->ducking_height_offset)
        {
            g_CurrentPlayer->field_A4 = 0.0f;
        }
    }

    /**
     * Update forwards/backwards movement.
    */
    if (g_PlayerIsInTank == 1)
    {
        /**
         * This section handles the forward/backwards movement of the tank.
        */

        Mtxf sp268;
        struct coord3d sp25C;
        f32 sp258;
        f32 sp254;
        s32 stack_padding_14;
        s32 i_3;
        f32 ftemp_5;
        f32 tank_engine_utilization_percent;
        struct TankRecord *tank_obj;

        /**
         * Check to see if Bond is just now entering the tank.
         * If so, initialize the tank prop.
         * This also handles spinning Bond around (if required) to face the same direction as the turret.
        */
        if (g_EnterTankAudioState == TANK_RUN_STATE_NOT_RUNNING)
        {
            if (g_PlayerTankProp != NULL)
            {
                tank_obj = g_PlayerTankProp->obj;
                matrix_4x4_set_rotation_around_y(M_TAU_F - g_TankOrientationAngle, &sp268);
                matrix_scalar_multiply(tank_obj->model->scale, &sp268);

                sp25C.f[0] = g_TankModelPositionOffset.f[0];
                sp25C.f[1] = g_TankModelPositionOffset.f[1];
                sp25C.f[2] = g_TankModelPositionOffset.f[2];
                mtx4RotateVecInPlace(&sp268, (f32*)&sp25C);

                sp25C.f[0] += tank_obj->runtime_pos.f[0];
                sp25C.f[1] += tank_obj->runtime_pos.f[1];
                sp25C.f[2] += tank_obj->runtime_pos.f[2];

                sp258 = ((g_TankOrientationAngle + g_TankTurretOrientationAngleRad) * 360.0f) / M_TAU_F;
                sp254 = g_CurrentPlayer->vv_verta;
                if (sp254 < -20.0f)
                {
                    sp254 = -20.0f;
                }

                g_TankEnteringSitHeight += g_GlobalTimerDelta / 45.0f;
                if (g_TankEnteringSitHeight >= 1.0f)
                {
                    g_TankEnteringSitHeight = 1.0f;
                }

                g_TankEnteringSitHeightRemain = (cosf(g_TankEnteringSitHeight * M_TAU_F * 0.5f) + 1.0f) * 0.5f;

                g_CurrentPlayer->vv_verta =
                    (g_TankEnteringSitHeightRemain * g_TankEnterBondVertAngleDeg)
                    + ((1.0f - g_TankEnteringSitHeightRemain) * sp254);

                ftemp_5 = sp258 - g_TankEnterBondHorizAngleDeg;
                if (ftemp_5 > 180.0f)
                {
                    sp258 -= 360.0f;
                }
                if (ftemp_5 < -180.0f)
                {
                    sp258 += 360.0f;
                }

                g_CurrentPlayer->vv_theta =
                    (g_TankEnteringSitHeightRemain * g_TankEnterBondHorizAngleDeg)
                    + ((1.0f - g_TankEnteringSitHeightRemain) * sp258);

                if (g_CurrentPlayer->vv_theta >= 360.0f)
                {
                    g_CurrentPlayer->vv_theta -= 360.0f;
                }

                if (g_CurrentPlayer->vv_theta < 0.0f)
                {
                    g_CurrentPlayer->vv_theta += 360.0f;
                }

                move_offset.f[0] = (
                        (g_TankEnteringSitHeightRemain * g_EnterTankCoord.f[0]) +
                        ((1.0f - g_TankEnteringSitHeightRemain) * sp25C.f[0])
                    ) -
                    g_CurrentPlayer->field_488.collision_position.f[0];

                move_offset.f[1] = 0.0f;

                move_offset.f[2] = (
                    (g_TankEnteringSitHeightRemain * g_EnterTankCoord.f[2]) +
                    ((1.0f - g_TankEnteringSitHeightRemain) * sp25C.f[2])
                    ) -
                    g_CurrentPlayer->field_488.collision_position.f[2];
            }

            if (!(g_TankEnteringSitHeight >= 1.0f))
            {
            }
            else
            {
                g_EnterTankAudioState = TANK_RUN_STATE_STARTING;
            }
        }
        /**
         * Else, Bond has already entered the tank.
        */
        else
        {
            /**
             * There's an initial "starting" step.
            */
            if (g_EnterTankAudioState == TANK_RUN_STATE_STARTING)
            {
                g_EnterTankAudioState = TANK_RUN_STATE_RUNNING;
                if ((g_TankSfxState[0] == NULL) && (lvlGetControlsLockedFlag() == 0))
                {
#ifdef GEVR
                    sndPlaySfx(g_musicSfxBufferPtr, GEVR_VEHICLE_SFX(TRUCK_START_SFX, NOTHING_SFX), &g_TankSfxState[0]);
#else
                    sndPlaySfx(g_musicSfxBufferPtr, TRUCK_START_SFX, &g_TankSfxState[0]);
#endif
                }

                sndCreatePostEvent(g_TankSfxState[0], 8, 0x61A8);
                g_TankEngineSfxVolume = 0x61A8;
            }
            /**
             * Else Bond has fully entered the tank, and the engine is running.
             * Update turret vertical angle.
             * Update engine sound effect volume based on current tank speed.
            */
            else
            {
                f32 tank_scaled_speedforwards;
                f32 tank_scaled_speedtheta;
                f32 tank_vertical_angle;

                tank_scaled_speedforwards = g_CurrentPlayer->speedforwards / TANK_MAX_SPEED;
                tank_scaled_speedtheta = g_CurrentPlayer->speedtheta / 0.3f;

                if (tank_scaled_speedforwards < 0.0f)
                {
                    tank_scaled_speedforwards = -tank_scaled_speedforwards;
                }
                if (tank_scaled_speedtheta < 0.0f)
                {
                    tank_scaled_speedtheta = -tank_scaled_speedtheta;
                }

                tank_engine_utilization_percent = tank_scaled_speedforwards;
                if (tank_scaled_speedforwards < tank_scaled_speedtheta)
                {
                    tank_engine_utilization_percent = tank_scaled_speedtheta;
                }

                if (tank_engine_utilization_percent > 0.0f)
                {
                    if (tank_engine_utilization_percent > 1.0f)
                    {
                        tank_engine_utilization_percent = 1.0f;
                    }

                    if (g_TankSfxState[1] == NULL)
                    {
                        if (lvlGetControlsLockedFlag() == 0)
                        {
#ifdef GEVR
                            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GEVR_VEHICLE_SFX(TANK_SFX, TRAIN_STOP_SFX), &g_TankSfxState[1]);
#else
                            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, TANK_SFX, &g_TankSfxState[1]);
#endif
                        }
                    }

                    if (g_TankSfxState[1] != NULL)
                    {
                        s32 phi_a2;

                        phi_a2 = 0x7FFF;
                        if (tank_engine_utilization_percent < 0.15f)
                        {
                            phi_a2 = (s32) ((tank_engine_utilization_percent * 20000.0f) / 0.15f);
                        }
                        else if (tank_engine_utilization_percent < 0.9f)
                        {
                            phi_a2 = (s32) ((((tank_engine_utilization_percent - 0.15f) * 12767.0f) / 0.75f) + 20000.0f);
                        }

                        sndCreatePostEvent(g_TankSfxState[1], 8, phi_a2);
                    }
                }
                else
                {
                    if (g_TankSfxState[1] != NULL)
                    {
                        if (sndGetPlayingState(g_TankSfxState[1]) != 0)
                        {
                            sndDeactivate(g_TankSfxState[1]);
                        }
                    }
                }

                if (g_TankSfxState[0] == NULL)
                {
                    if (lvlGetControlsLockedFlag() == 0)
                    {
                        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, TRUCK_RUN_SFX, &g_TankSfxState[0]);
                    }
                }

                if (g_TankSfxState[0] != NULL)
                {
                    g_TankEngineSfxVolume = 0x7FFF;
                    if (tank_engine_utilization_percent < 0.9f)
                    {
                        g_TankEngineSfxVolume = (s32) (((tank_engine_utilization_percent * 7767.0f) / 0.9f) + 25000.0f);
                    }

                    sndCreatePostEvent(g_TankSfxState[0], 8, g_TankEngineSfxVolume);
                }

                if (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
                {
                    tank_vertical_angle = g_CurrentPlayer->field_2A08;
                    tank_vertical_angle += 0.17453294f; /* should be DegToRad1Fact(10), but that yields 0.17453293f */
                }
                else
                {
                    tank_vertical_angle = g_TankTurretVerticalAngle;
                }

                if (tank_vertical_angle > DegToRad1Fact(25))
                {
                    tank_vertical_angle = DegToRad1Fact(25);
                }

                /* -0.087266468f should be DegToRad1Fact(-5), but that yields -0.0872664600611 */
                if (tank_vertical_angle < -0.087266468f)
                {
                    tank_vertical_angle = -0.087266468f;
                }

                for (i_3=0; i_3<g_ClockTimer; i_3++)
                {
                    g_TankTurretVerticalAngleRelated = (TANKTURRETVERTICALANGLERELATED_SCALE * g_TankTurretVerticalAngleRelated) + tank_vertical_angle;
                }

                g_TankTurretVerticalAngle = g_TankTurretVerticalAngleRelated * (1.0f - TANKTURRETVERTICALANGLERELATED_SCALE);
            }

        }

        g_CurrentPlayer->bondbreathing -= (0.750f * g_GlobalTimerDelta) / 2700.0f;

        if (g_CurrentPlayer->bondbreathing < 0.0f)
        {
            g_CurrentPlayer->bondbreathing = 0.0f;
        }

        bondviewMoveAnimationTick(0.0f, 0.0f, 0.0f);

        move_offset.f[0] += g_CurrentPlayer->speedforwards * sinf(M_TAU_F - g_TankOrientationAngle) * g_GlobalTimerDelta;
        move_offset.f[2] += g_CurrentPlayer->speedforwards * cosf(M_TAU_F - g_TankOrientationAngle) * g_GlobalTimerDelta;

        bondviewCalcUpdatePlayerCollision(&move_offset, 1);

        if ((g_EnterTankAudioState == TANK_RUN_STATE_RUNNING) && (g_ClockTimer > 0))
        {
            f32 calc_x;
            f32 calc_z;
            f32 calc_speedforwards;

#if defined(VERSION_EU)
            // Divide by zero check.
            if (g_GlobalTimerDelta == 0)
            {
                #if DEBUG
                    // unknown what went here.
                    return_null();
                #endif
            }
#endif

            calc_x = (g_CurrentPlayer->field_488.collision_position.f[0] - g_CurrentPlayer->bondprevpos.f[0]) / g_GlobalTimerDelta;
            calc_z = (g_CurrentPlayer->field_488.collision_position.f[2] - g_CurrentPlayer->bondprevpos.f[2]) / g_GlobalTimerDelta;
            calc_speedforwards = sqrtf((calc_x * calc_x) + (calc_z * calc_z));

            if (g_CurrentPlayer->speedforwards < 0.0f)
            {
                calc_speedforwards = -calc_speedforwards;
            }

            g_CurrentPlayer->speedforwards = calc_speedforwards;
        }
    }
    else // not in tank: g_PlayerIsInTank != 1
    {
        f32 sp220;
        f32 sp21C;
        f32 dist;
        f32 ftemp_col_x;
        f32 ftemp_col_z;
        f32 stack_padding_12;
        f32 start_collision_pos_x;
        f32 start_collision_pos_z;
        struct StandTile *sp200;
        f32 stack_padding_2;
        s32 stack_padding_11;
        f32 speedforwards;
        f32 ftemp_11;
        f32 speedsideways;
        f32 speedtheta;
        f32 stack_padding_25;
        f32 stack_padding_5;
        s32 stack_padding_6;
        f32 sp164;
        f32 sp2B0;
        f32 stack_padding_3;
        f32 stack_padding_111;
        f32 ftemp_26;
        f32 nd; // canonical name
        f32 ftemp_7;
        f32 sp240;
#ifdef GEVR
        /* D177 (gepc-ref): move_bond_temp_struct is an 8-byte "placeholder
         * while matching"; every use passes &curLocus to the stan locus
         * functions, which fill a StandTileLocusCallbackRecord - 24 bytes here
         * (an s32 * plus three s32). Their writes ran past the 8-byte local on
         * Bond's movement path. Declare the real type. */
        struct StandTileLocusCallbackRecord curLocus;
#else
        struct move_bond_temp_struct curLocus;
#endif
        struct move_bond_collision bondCollision;
        f32 shorten; // canonical name
        f32 headpos_x;
        f32 headpos_z;
        struct StandTile *sp174;
        struct StandTile *sp170;
        f32 sp16C;
        f32 sp168;

        if ((g_TankSfxState[0] != NULL) && (sndGetPlayingState(g_TankSfxState[0]) != 0))
        {
            #if defined(VERSION_US)
            g_TankEngineSfxVolume -= (g_ClockTimer * 1000);
            #endif

            #if defined(VERSION_JP) || defined(VERSION_EU)
            g_TankEngineSfxVolume -= (s32)(1000.0f * g_GlobalTimerDelta);
            #endif

            if (g_TankEngineSfxVolume > 0)
            {
                sndCreatePostEvent(g_TankSfxState[0], 8, g_TankEngineSfxVolume);
            }
            else
            {
                sndDeactivate(g_TankSfxState[0]);
            }
        }

        if ((g_TankSfxState[1] != NULL) && (sndGetPlayingState(g_TankSfxState[1]) != 0))
        {
            sndDeactivate(g_TankSfxState[1]);
        }


        ftemp_7 = (g_BondMoveAnimationSetup[1].speedMultiplier * 0.5f  * g_GlobalTimerDelta);
        sp3A0  = g_CurrentPlayer->speedsideways * ftemp_7;

        /*
            The following is similar to a block of Perfect Dark bwalk0f0c69b8.
        */

        ftemp_26 = -g_CurrentPlayer->swaytarget * g_CurrentPlayer->field_488.theta_transform.f[2];
        ftemp_11 = g_CurrentPlayer->swaytarget * g_CurrentPlayer->field_488.theta_transform.f[0];

        sp220 = (ftemp_26) - g_CurrentPlayer->swayoffset0;
        sp21C = (ftemp_11) - g_CurrentPlayer->swayoffset2;

        dist = (sp220 * sp220) + (sp21C * sp21C);

        if (dist >= 100.0f)
        {
            sp220 *= 0.6f * 1.0f;
            sp21C *= 0.6f * 1.0f;
        }

        speedsideways = g_CurrentPlayer->speedsideways * MAX_SPEED_FACTOR;
        speedforwards = g_CurrentPlayer->speedforwards;
        speedtheta = g_CurrentPlayer->speedtheta * MAX_SPEED_FACTOR;

        if (speedsideways < 0.0f)
        {
            speedsideways = -speedsideways;
        }
        if (speedforwards < 0.0f)
        {
            speedforwards = -speedforwards;
        }
        if (speedtheta < 0.0f)
        {
            speedtheta = -speedtheta;
        }

        maxspeed = speedforwards;

#if defined(VERSION_EU)
        if (maxspeed < speedsideways && 1)
#else
        if (maxspeed < speedsideways)
#endif
        {
            maxspeed = speedsideways;
        }
        if (maxspeed < speedtheta)
        {
            maxspeed = speedtheta;
        }

        if (dist >= 0.1f && maxspeed < MAX_SPEED_FACTOR)
        {
            maxspeed = MAX_SPEED_FACTOR;
        }

        if (maxspeed >= 0.750f)
        {
            g_CurrentPlayer->bondbreathing += (maxspeed - 0.750f) * g_GlobalTimerDelta / 900.0f ;
        }
        else
        {
            g_CurrentPlayer->bondbreathing -= (0.750f - maxspeed) * g_GlobalTimerDelta / 2700.0f;
        }

        if (g_CurrentPlayer->bondbreathing < 0.0f)
        {
            g_CurrentPlayer->bondbreathing = 0.0f;
        }
        else if (g_CurrentPlayer->bondbreathing > 1.0f)
        {
            g_CurrentPlayer->bondbreathing = 1.0f;
        }

        // perfect dark call: bmove0f0cc654
#ifdef GEVR
        if (s_gevrDioTwinMove)
        {
            /* the Diorama's twin stick: the walk as a forward run at the stick's whole speed,
             * turned below to where the stick points (s_gevrDioTwinMove) */
            const f32 f = g_CurrentPlayer->speedforwards, s = g_CurrentPlayer->speedsideways;
            const f32 m = sqrtf(f * f + s * s);
            bondviewMoveAnimationTick(m, m, 0.0f);
        }
        else
#endif
        bondviewMoveAnimationTick(maxspeed, g_CurrentPlayer->speedforwards, sp3A0);

        headpos_x = g_CurrentPlayer->headpos.f[0];
        headpos_z = g_CurrentPlayer->headpos.f[2];
#ifdef GEVR
        gevrScalePlayerWalk(&headpos_x, &headpos_z);
        if (s_gevrDioTwinMove)
        {
            /* the forward run, turned from Bond's facing to the stick's direction */
            const f32 f = g_CurrentPlayer->speedforwards, s = g_CurrentPlayer->speedsideways;
            const f32 m = sqrtf(f * f + s * s);
            if (m > 1e-4f)
            {
                const f32 run = headpos_z;
                headpos_x = run * (s / m);
                headpos_z = run * (f / m);
            }
        }
#endif

        move_offset.f[0] +=
            (
                (headpos_z * g_CurrentPlayer->field_488.theta_transform.f[0]) -
                (headpos_x * g_CurrentPlayer->field_488.theta_transform.f[2])
            ) * g_GlobalTimerDelta;

        move_offset.f[2] +=
            (
                (headpos_z * g_CurrentPlayer->field_488.theta_transform.f[2]) +
                (headpos_x * g_CurrentPlayer->field_488.theta_transform.f[0])
            ) * g_GlobalTimerDelta;


        move_offset.f[0] += sp220;
        move_offset.f[2] += sp21C;

        start_collision_pos_x = g_CurrentPlayer->field_488.collision_position.f[0];
        start_collision_pos_z = g_CurrentPlayer->field_488.collision_position.f[2];
        sp200 = g_CurrentPlayer->field_488.current_tile_ptr;

        if (get_debug_fast_bond_flag())
        {
            move_offset.f[0] +=
                (
                    (g_CurrentPlayer->field_488.theta_transform.f[0] * g_CurrentPlayer->speedforwards) -
                    (g_CurrentPlayer->field_488.theta_transform.f[2] * g_CurrentPlayer->speedsideways)
                ) * g_GlobalTimerDelta * 10.0f;

            move_offset.f[2] +=
                (
                    (g_CurrentPlayer->field_488.theta_transform.f[2] * g_CurrentPlayer->speedforwards) +
                    (g_CurrentPlayer->field_488.theta_transform.f[0] * g_CurrentPlayer->speedsideways)
                ) * g_GlobalTimerDelta * 10.0f;
        }

#ifdef GEVR
        gevrSoftPlayerCollision(&move_offset);   /* online: pushed out of other players, not blocked */
        gevrStereoHeadWalk(&move_offset);
        const f32 gevrPhysicalRequest[3] = {move_offset.x, move_offset.y, move_offset.z};
#endif
        bondviewCalcUpdatePlayerCollision(&move_offset, (g_CurrentPlayer->swaytarget == 0.0f));

        stanTileDistanceRelated(
            &sp200,
            start_collision_pos_x,
            start_collision_pos_z,
            g_CurrentPlayer->field_488.collision_radius * 1.16f,
            &curLocus);

        /* almost never true */
        if (stanGetLocusCount(&curLocus) != 0)
        {
            use_stanHeight = 1;
        }

        stanTileDistanceRelated(
            &g_CurrentPlayer->field_488.current_tile_ptr,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2],
            g_CurrentPlayer->field_488.collision_radius * 1.01f,
            &curLocus);

        /* almost never true */
        if (stanGetLocusCount(&curLocus) != 0)
        {
            use_stanHeight = 1;
        }

        stanTileDistanceRelated(
            &g_CurrentPlayer->field_488.current_tile_ptr,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2],
            g_CurrentPlayer->field_488.collision_radius,
            &curLocus);

        /* almost always true */
        if (stanGetLocusCount(&curLocus) == 0)
        {
            stanTileDistanceRelated(
                &sp200,
                start_collision_pos_x,
                start_collision_pos_z,
                g_CurrentPlayer->field_488.collision_radius * 0.990099f,
                &curLocus);
        }

        /* almost never true */
        if (stanGetLocusCount(&curLocus))
        {
            use_stanHeight = 1;
            stanGetMoveBondCollisionTiles(&sp174, &sp170, &bondCollision);

            if (g_CurrentPlayer->stanHeight <= bondCollision.sp19C.f[1])
            {
                f32 sp2A8;
                f32 sp24C;
                f32 sp250;
                f32 sp310;
                f32 sp314;

                sp168 = bondCollision.bondCollision.f[0] - bondCollision.sp190.f[0];
                sp16C = bondCollision.sp190.f[2] - bondCollision.bondCollision.f[2];

                nd = sqrtf((sp16C * sp16C) + (sp168 * sp168));

                sp168 = sp168 / nd;
                sp16C = sp16C / nd;

                sp164 =
                    ((start_collision_pos_x - bondCollision.bondCollision.f[0]) * sp16C) +
                    ((start_collision_pos_z - bondCollision.bondCollision.f[2]) * sp168);

                sp2B0 =
                    (((start_collision_pos_x + move_offset.f[0]) - bondCollision.bondCollision.f[0]) * sp16C) +
                    (((start_collision_pos_z + move_offset.f[2]) - bondCollision.bondCollision.f[2]) * sp168);

                if ((sp164 * sp2B0) <= 0.0f)
                {
                    shorten = 0.0f;
                }
                else
                {
                    if (sp2B0 < 0.0f)
                    {
                        sp164 = -sp164;
                        sp2B0 = -sp2B0;
                    }

                    if (sp164 <= sp2B0)
                    {
                        shorten = 0.0f;
                    }
                    else if (g_CurrentPlayer->field_488.collision_radius < sp2B0)
                    {
                        shorten = 0.0f;
                    }
                    else if (sp164 < g_CurrentPlayer->field_488.collision_radius)
                    {
                        shorten = 0.0f;
                    }
                    else
                    {
                        shorten = (sp164 - g_CurrentPlayer->field_488.collision_radius) / (sp164 - sp2B0);
                    }
                }

                sp2A8 = sqrtf((move_offset.f[0] * move_offset.f[0]) + (move_offset.f[2] * move_offset.f[2]));
                if (sp2A8 > 0.0f)
                {
                    f32 sp318;

                    sp318 = (1.0f - shorten) * sp2A8;
                    sp390 = sp318 * 0.25f;

                    if (bondCollision.sp19C.f[1] <= (g_CurrentPlayer->stanHeight + sp390))
                    {
                        sp390 = (bondCollision.sp19C.f[1] - g_CurrentPlayer->stanHeight);
                        sp318 -= (sp390 / 0.25f);
                        shorten += (sp318 / sp2A8);
                    }
                }

                sp314 = bondCollision.sp19C.f[0] - bondCollision.bondCollision.f[0];
                sp310 = bondCollision.sp19C.f[2] - bondCollision.bondCollision.f[2];
                sp250 = bondCollision.sp1A8.f[0] - bondCollision.bondCollision.f[0];
                sp24C = bondCollision.sp1A8.f[2] - bondCollision.bondCollision.f[2];

                if (((sp250 * sp250) + (sp24C * sp24C)) < ((sp314 * sp314) + (sp310 * sp310)))
                {
                    sp314 = sp250;
                    sp310 = sp24C;
                }

                move_offset.f[0] = (move_offset.f[0] * shorten) + (sp314 * (sp390 / (bondCollision.sp19C.f[1] - bondCollision.bondCollision.f[1])));
                move_offset.f[2] = (move_offset.f[2] * shorten) + (sp310 * (sp390 / (bondCollision.sp19C.f[1] - bondCollision.bondCollision.f[1])));

                g_CurrentPlayer->field_488.collision_position.f[0] = start_collision_pos_x;
                g_CurrentPlayer->field_488.collision_position.f[2] = start_collision_pos_z;
                g_CurrentPlayer->field_488.current_tile_ptr = sp200;

                bondviewCalcUpdatePlayerCollision(&move_offset, (g_CurrentPlayer->swaytarget == 0.0f));
            }
        }

        ftemp_col_x = g_CurrentPlayer->field_488.collision_position.f[0] - start_collision_pos_x;
        ftemp_col_z = g_CurrentPlayer->field_488.collision_position.f[2] - start_collision_pos_z;
#ifdef GEVR
        /* Keep physical collision compensation immediate, without discarding
         * joystick interpolation every time the head meets a blocked surface. */
        {
            const f32 actual[3] = {ftemp_col_x, 0, ftemp_col_z};
            if (!netIsActive() || get_cur_playernum() == netGetLocalSlot()) {
                gevrFrameTimingCollision(s_gevrPhysicalStep, gevrPhysicalRequest, actual, 0);
                gevrVrLocomotionCollision(s_gevrPhysicalStep, gevrPhysicalRequest, actual);
            }
        }
#endif
        sp240 = (move_offset.f[0] * move_offset.f[0]) + (move_offset.f[2] * move_offset.f[2]);
        if (sp240 != 0.0f)
        {
            sp240 = ((ftemp_col_x * ftemp_col_x) + (ftemp_col_z * ftemp_col_z)) / sp240;
        }
        sp240 = sqrtf(sp240);
        g_CurrentPlayer->swayoffset0 += sp240 * sp220;
        g_CurrentPlayer->swayoffset2 += sp240 * sp21C;
    }

    // add basic block
    {
        f32 breathing;
        f32 sp14C_temp;
        f32 weapon_speed_verta;

        sp14C_temp = g_CurrentPlayer->speedtheta;
        weapon_speed_verta =
            (g_CurrentPlayer->speedverta / 0.7f) +
            (g_CurrentPlayer->field_A4 / CHR_OBJ_MAXSPEED);

        /*
        Following matches the end of Perfect Dark bwalk0f0c69b8
        */
        breathing = bheadGetBreathingValue();

        if (weapon_speed_verta > 1.0f)
        {
            weapon_speed_verta = 1.0f;
        }
        else if (weapon_speed_verta < -1.0f)
        {
            weapon_speed_verta = -1.0f;
        }

        if (g_CurrentPlayer->headanim == 1)
        {
            breathing *= 1.2f;
        }

        // Perfect Dark call bgun0f09d8dc
        gunSetBondWeaponSway(breathing, maxspeed, weapon_speed_verta, sp14C_temp);

        // Perfect Dark call bgunSetAdjustPos
        gunSetOffsetRelated(DegToRad1Fact(g_CurrentPlayer->vv_verta360));
    }

    // end perfect dark `void bwalk0f0c69b8(void)`

    /**
     * The following section updates the TankRecord fields, and handles prop collision detection
     * with the tank. If colliding with character, play the "arrrhghhg" sound effect, or if
     * colliding with prop then set tank movement penalty and create an explosion.
    */
    if ((g_PlayerTankProp != NULL) && (g_PlayerIsInTank == 1) && (g_EnterTankAudioState == TANK_RUN_STATE_RUNNING))
    {
        struct PropRecord *prop;
        struct TankRecord *sp140_tank_as_TankRecord;
        struct ObjectRecord *sp138_tank_as_ObjectRecord;
        f32 ftemp_12;
        struct ModelNode_BoundingBoxRecord *sp130;
        Mtxf spF0;
        struct coord3d spE4;
        s32 stack_padding_13;
        s32 i_4;
        s32 stemp;
        void *stack_padding_8;
        struct rect4f spB4_tank_collision_bounds;
        // roomids
        s32 sp94[8];
        s32 stanlineret;
        s16 *lookup_index;

        sp140_tank_as_TankRecord = ((struct TankRecord *)g_PlayerTankProp->obj);
        sp138_tank_as_ObjectRecord = (struct  ObjectRecord*)g_PlayerTankProp->obj;
        sp130 = (struct ModelNode_BoundingBoxRecord *)((struct ModelNode *)sp138_tank_as_ObjectRecord->model->obj->Switches)->Child->Data;

        sp140_tank_as_TankRecord->is_firing_tank = (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
            && get_hands_firing_status(GUNRIGHT);

        sp140_tank_as_TankRecord->turret_vertical_angle = g_TankTurretVerticalAngle;
        sp140_tank_as_TankRecord->turret_orientation_angle = g_TankTurretOrientationAngleRad;
        sp140_tank_as_TankRecord->tank_orientation_angle = g_TankOrientationAngle;

        matrix_4x4_set_rotation_around_y(M_TAU_F - g_TankOrientationAngle, &spF0);
        matrix_scalar_multiply(sp138_tank_as_ObjectRecord->model->scale, &spF0);

        spE4.f[0] = -g_TankModelPositionOffset.f[0];
        spE4.f[1] = -g_TankModelPositionOffset.f[1];
        spE4.f[2] = -g_TankModelPositionOffset.f[2];

        mtx4RotateVecInPlace(&spF0, &spE4);

        spE4.f[0] += g_CurrentPlayer->field_488.collision_position.f[0];
        spE4.f[2] += g_CurrentPlayer->field_488.collision_position.f[2];

        sp138_tank_as_ObjectRecord->prop->stan = g_CurrentPlayer->field_488.current_tile_ptr;

        stanlineret = walkTilesBetweenPoints_NoCallback(
            &sp138_tank_as_ObjectRecord->prop->stan,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2],
            spE4.f[0],
            spE4.f[2]);
        #ifdef DEBUG
        assert(stanlineret); // #7362
        #endif

        sp140_tank_as_TankRecord->stan_y = stanGetPositionYValue(sp138_tank_as_ObjectRecord->prop->stan, spE4.f[0], spE4.f[2]);

        for (i_4=0; i_4<g_ClockTimer; i_4++)
        {
            sp140_tank_as_TankRecord->unkD0 = (sp140_tank_as_TankRecord->unkD0 * TANK_UNKD0_SCALE) + sp140_tank_as_TankRecord->stan_y;
        }

        ftemp_12 = (sp140_tank_as_TankRecord->unkD0 * (1.0f - TANK_UNKD0_SCALE));
        spE4.f[1] = ftemp_12
            - (chrpropBBOXGetYmin(sp130) * sp138_tank_as_ObjectRecord->model->scale)
            + 4.0f;

        matrix_4x4_copy(&spF0,  &sp138_tank_as_ObjectRecord->mtx);

        sp138_tank_as_ObjectRecord->runtime_pos.f[0] = sp138_tank_as_ObjectRecord->prop->pos.f[0] = spE4.f[0];
        sp138_tank_as_ObjectRecord->runtime_pos.f[1] = sp138_tank_as_ObjectRecord->prop->pos.f[1] = spE4.f[1];
        sp138_tank_as_ObjectRecord->runtime_pos.f[2] = sp138_tank_as_ObjectRecord->prop->pos.f[2] = spE4.f[2];

        setupUpdateObjectRoomPosition(sp138_tank_as_ObjectRecord);
        chrobjCollisionRelated(sp138_tank_as_ObjectRecord);
        bondviewGetTankCollisionBounds(&spB4_tank_collision_bounds, &g_CurrentPlayer->field_488.collision_position, g_TankOrientationAngle);
        chraiGetPropRoomIds(sp138_tank_as_ObjectRecord->prop, &sp94);

        // update num_obj_position_data_entries
        roomGetProps(&sp94);

        for (lookup_index=ptr_list_object_lookup_indices; *lookup_index>=0; lookup_index++)
        {
            prop = &g_Props[*lookup_index];
            if (prop != sp138_tank_as_ObjectRecord->prop)
            {
                if (prop->type == PROP_TYPE_CHR)
                {
                    s32 sp88_collision_bound_height;
                    s32 sp84_collision_bound_z;
                    f32 sp80_collision_radius;
                    s32 sp7C;
                    struct coord3d sp70;
                    struct ChrRecord *sp6C;
                    f32 stack_padding_28;

                    sp7C = 1;
                    sp6C = prop->chr;
                    chrpropGetCollisionBounds(prop, &sp80_collision_radius, &sp88_collision_bound_height, &sp84_collision_bound_z);

                    if (chrpropTestPointInPolygon(&prop->pos, &spB4_tank_collision_bounds, 4))
                    {
                        sp7C = 0;

                        if (sp6C->actiontype == ACT_DIE)
                        {
#if defined(VERSION_US)
                            if (!(sp6C->chrflags & CHRFLAG_TANK_CRUSH_SFX_PLAYED))
#endif
#if defined(VERSION_JP) || defined(VERSION_EU)
                            if (!(sp6C->chrflags & CHRFLAG_TANK_CRUSH_SFX_PLAYED) && lvlGetControlsLockedFlag() == 0)
#endif
                            {
                                sp6C->chrflags |= CHRFLAG_TANK_CRUSH_SFX_PLAYED;
                                if ((D_80048380 % 3) < 2)
                                {
                                    chrobjSndCreatePostEventDefault(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, CRUSHED_YELL_SFX, NULL), &prop->pos);
                                }
                                if ((D_80048380 % 3) > 0)
                                {
#ifdef GEVR
                                    chrobjSndCreatePostEventDefault(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GEVR_VEHICLE_SFX(TANK_CRUSH_MAN_SFX, NOTHING_SFX), NULL), &prop->pos);
#else
                                    chrobjSndCreatePostEventDefault(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, TANK_CRUSH_MAN_SFX, NULL), &prop->pos);
#endif
                                }
                            }
                        }
                    }

                    if (sp7C && (chrobjTestPointPolygonCollision(&prop->pos, sp80_collision_radius, &spB4_tank_collision_bounds, 4)))
                    {
                        sp7C = 0;
                    }

                    if (sp7C == 0)
                    {
                        sp70.f[0] = sp138_tank_as_ObjectRecord->runtime_pos.f[0];
                        sp70.f[1] = prop->pos.f[1];
                        sp70.f[2] = sp138_tank_as_ObjectRecord->runtime_pos.f[2];

                        chrlvExplosionDamage(prop->chr, &sp70, 3.0f, 1);
                    }
                }
                else if (prop->type == PROP_TYPE_OBJ)
                {
                    struct rect4f *polygon;
                    s32 edges;

                    chraiGetCollisionBoundsWithoutY(prop, &polygon, &edges);
                    if ((edges > 0) && chrobjTestPolygonsTouchingOrOverlap2D(polygon, edges, &spB4_tank_collision_bounds, 4))
                    {
                        // Explode destroyable props when the tank touches them
                        maybe_detonate_object_and_its_children(prop, 10000.0f, &prop->obj->runtime_pos, 0x20, get_cur_playernum());
                        g_TankDamagePenaltyTicks = TANK_DAMAGE_PENTALTY_TICKS;
                    }
                }
            }
        }
    }

    bondviewUpdatePlayerY(use_stanHeight, sp390);
#ifdef GEVR
    gevrDamBoatApplySeat();
#endif
    bondviewUpdatePlayerCollisionPositionFields();
    bondviewUpdatePlayerCollisionBounds();

    if (get_debug_man_pos_flag() != 0)
    {
        f32 sp5C_out_unused;

        copy_tile_RGB_as_24bit(
            g_CurrentPlayer->field_488.current_tile_ptr,
            g_CurrentPlayer->field_488.collision_position.f[0],
            g_CurrentPlayer->field_488.collision_position.f[2],
            &sp5C_out_unused);
    }
#ifdef GEVR
    gevrCoopPopTank(&gevrTank);
    gevrCoopSendTank();
#endif
}


/**
 * US address 7F086990.
 * EU address 7F086AB0.
*/
void bondviewFrozenMoveBond(s8 stick_x, s8 stick_y, u16 buttons, u16 oldbuttons)
{
#ifdef GEVR
    GevrTankGuard gevrTank;
#endif
    struct coord3d property_pos;
    struct coord3d property_pos2;
    struct coord3d property_offset;
    struct coord3d offset;
    struct StandTile *room_pointer_tile;
    struct coord3d stan_walk_start;

    property_pos = g_DefaultFrozenPlayerPos;
    property_pos2 = g_DefaultFrozenPlayerPos2;
    property_offset = g_DefaultFrozenPlayerOffset;
    offset = g_DefaultFrozenMoveOffset;
#ifdef GEVR
    gevrCoopPushTank(&gevrTank);
#endif

    bondviewPlayerTickDamageAndHealth();
    bondviewPlayerTickExplode();
    bondviewProcessInput(0, 0, 0, 0);
    bondviewApplyVertaTheta();
    bondviewMoveAnimationTick(0, 0, 0);

    if ((g_ForceBondMoveOffset.f[0] != 0.0f) || (g_ForceBondMoveOffset.f[2] != 0.0f))
    {
        offset.f[0] += g_ForceBondMoveOffset.f[0] * g_GlobalTimerDelta;
        offset.f[2] += g_ForceBondMoveOffset.f[2] * g_GlobalTimerDelta;
    }

    offset.f[0] += ((g_CurrentPlayer->headpos.f[2] * g_CurrentPlayer->field_488.theta_transform.f[0]) - (g_CurrentPlayer->headpos.f[0] * g_CurrentPlayer->field_488.theta_transform.f[2])) * g_GlobalTimerDelta;
    offset.f[2] += ((g_CurrentPlayer->headpos.f[2] * g_CurrentPlayer->field_488.theta_transform.f[2]) + (g_CurrentPlayer->headpos.f[0] * g_CurrentPlayer->field_488.theta_transform.f[0])) * g_GlobalTimerDelta;

    bondviewCalcUpdatePlayerCollision(&offset, 1);
    bondviewUpdatePlayerY(0, 0.0f);
    bondviewUpdatePlayerCollisionPositionFields();

    if ((g_CameraMode == CAMERAMODE_FP_NOINPUT) || (g_CameraMode == CAMERAMODE_FP) || (g_CameraMode == CAMERAMODE_FADE_TO_TITLE))
    {
        currentPlayerSetCameraMode(0);
#ifdef GEVR
        gevrCoopPopTank(&gevrTank);
#endif
        return;
    }

    bondviewFrozenCameraTick(buttons, oldbuttons, &property_pos, &property_pos2, &property_offset, &room_pointer_tile, &stan_walk_start);
    currentPlayerSetCameraMode(1);
    bondviewSetCurrentPlayerPosition(&property_pos, &property_pos2, &property_offset, room_pointer_tile, &stan_walk_start);
#ifdef GEVR
    gevrCoopPopTank(&gevrTank);
#endif
}


s16 getWidth320or440(void)
{
    if (cameraBufferToggle != 0)
    {
        return SCREEN_WIDTH_440;
    }

    return SCREEN_WIDTH_320;
}


s16 getHeight330or240(void)
{
    if (cameraBufferToggle != 0)
    {
        return SCREEN_HEIGHT_330;
    }

    return SCREEN_HEIGHT;
}

s16 bondviewGetCurrentPlayerViewportWidth(void)
{
#ifdef GEVR
    extern bool netIsActive(void);
    extern int gevrLocalViewCount(void);
    extern int gevrLocalViewIndex(int slot);
    extern int gevrViewsBySeat(void);
    if (gevrViewsBySeat())   /* online, or a couch match with seats to spare (net_core.c) */
    {
        s32 vcount = gevrLocalViewCount();
        s32 vidx = gevrLocalViewIndex(get_cur_playernum());
        if (vcount >= 3 && vidx >= 0)
        {
            return VIEWPORT_WIDTH_4P;
        }
        return VIEWPORT_WIDTH_FULLSCREEN;
    }
#endif

    if (getPlayerCount() >= 3)
    {
        return VIEWPORT_WIDTH_4P;
    }

    if (cameraBufferToggle != 0)
    {
        return SCREEN_WIDTH_440;
    }

    if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
    {
        return VIEWPORT_WIDTH_WIDESCREEN;
    }

    if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
    {
        return VIEWPORT_WIDTH_CINEMA;
    }

    return VIEWPORT_WIDTH_FULLSCREEN;
}

s16 get_curplayer_viewport_ulx(void)
{
#ifdef GEVR
    extern bool netIsActive(void);
    extern int gevrLocalViewCount(void);
    extern int gevrLocalViewIndex(int slot);
    extern int gevrViewsBySeat(void);
    if (gevrViewsBySeat())   /* online, or a couch match with seats to spare (net_core.c) */
    {
        s32 vcount = gevrLocalViewCount();
        s32 vidx = gevrLocalViewIndex(get_cur_playernum());
        if (vcount >= 3 && (vidx == 1 || vidx == 3))
        {
            return 0xa1;
        }
        return 0;
    }
#endif

    if (2 < getPlayerCount())
    {
        if ((get_cur_playernum() == 1) || (get_cur_playernum() == 3))
        {
                return 0xa1;
        }
    }

    return 0;
}




/**
 * Address 0x7F086D24.
 */
s16 bondviewGetCurrentPlayerViewportHeight(void)
{
#ifdef GEVR
    extern bool netIsActive(void);
    extern int gevrLocalViewCount(void);
    extern int gevrLocalViewIndex(int slot);
    extern int gevrViewsBySeat(void);
    if (gevrViewsBySeat())   /* online, or a couch match with seats to spare (net_core.c) */
    {
        s32 vcount = gevrLocalViewCount();
        s32 vidx = gevrLocalViewIndex(get_cur_playernum());
        if (vcount >= 2 && vidx >= 0)
        {
            return VIEWPORT_HEIGHT_4P;
        }
        return VIEWPORT_HEIGHT_DEFAULT;
    }
#endif

    f32 t;

    if (getPlayerCount() >= 2)
    {
        return VIEWPORT_HEIGHT_4P;
    }

    if (cameraBufferToggle != 0)
    {
        if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
        {
            return VIEWPORT_HEIGHT_WIDESCREEN;
        }
        else if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
        {
            return VIEWPORT_HEIGHT_CINEMA;
        }
        else
        {
            return VIEWPORT_HEIGHT_FULLSCREEN;
        }
    }

    if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
    {
        t = bondviewGetPauseAnimationPercent();
        return (s16) ((s32) (WIDESCREEN_SCALE_FACTOR * t) + VIEWPORT_OFFSET_HEIGHT_WIDESCREEN);
    }
    else if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
    {
        t = bondviewGetPauseAnimationPercent();
        return (s16) ((s32) (CINEMA_SCALE_FACTOR * t) + VIEWPORT_OFFSET_HEIGHT_CINEMA);
    }
    else
    {
        return VIEWPORT_HEIGHT_DEFAULT;
    }
}



/**
 * Address 0x7F086E38.
 */
s16 bondviewGetCurrentPlayerViewportUly(void)
{
#ifdef GEVR
    extern bool netIsActive(void);
    extern int gevrLocalViewCount(void);
    extern int gevrLocalViewIndex(int slot);
    extern int gevrViewsBySeat(void);
    if (gevrViewsBySeat())   /* online, or a couch match with seats to spare (net_core.c) */
    {
        s32 vcount = gevrLocalViewCount();
        s32 vidx = gevrLocalViewIndex(get_cur_playernum());
        if (vidx < 0 || vcount <= 1)
        {
            return VIEWPORT_ULY_DEFAULT;
        }
        if (vcount == 2)
        {
            if (vidx == 0)
            {
#ifdef VERSION_EU
                return 0;
#else
                return VIEWPORT_ULY_2P_PLAYER_1;
#endif
            }
            return VIEWPORT_ULY_2P_PLAYER_2;
        }
        if (vidx < 2)
        {
#ifdef VERSION_EU
            return 0;
#else
            return VIEWPORT_ULY_4P_PLAYER_12;
#endif
        }
        return VIEWPORT_ULY_4P_PLAYER_34;
    }
#endif

    f32 t;

    if (getPlayerCount() == 2)
    {
        if (get_cur_playernum() == 0)
        {
#ifdef VERSION_EU
            return 0;
#else
            return VIEWPORT_ULY_2P_PLAYER_1;
#endif
        }

        return VIEWPORT_ULY_2P_PLAYER_2;
    }

    if (getPlayerCount() >= 3)
    {
        if (get_cur_playernum() < 2)
        {
#ifdef VERSION_EU
            return 0;
#else
            return VIEWPORT_ULY_4P_PLAYER_12;
#endif
        }

        return VIEWPORT_ULY_4P_PLAYER_34;
    }

    if (cameraBufferToggle != 0)
    {
        if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
        {
            return VIEWPORT_ULY_CAM_WIDESCREEN;
        }
        else if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
        {
            return VIEWPORT_ULY_CAM_CINEMA;
        }
        else
        {
            return VIEWPORT_ULY_CAM_FULLSCREEN;
        }
    }

    if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
    {
        t = bondviewGetPauseAnimationPercent();
        return (s16) ((s32) (WIDESCREEN_ULY_SCALE_FACTOR * t) + VIEWPORT_ULY_WIDESCREEN_OFFSET);
    }
    else if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
    {
        t = bondviewGetPauseAnimationPercent();
        return (s16) ((s32) (CINEMA_ULY_SCALE_FACTOR * t) + VIEWPORT_ULY_CINEMA_OFFSET);
    }
    else
    {
#ifdef VERSION_EU
            return 0;
#else
            return VIEWPORT_ULY_DEFAULT;
#endif
    }
}

/**
 * Sets/updates viewport for player.
 * Refreshes autoaim setting.
 * Arguments are passed into MoveBond or bondviewFrozenMoveBond.
 * Checks if necessary to call bossReturnTitleStage.
 * Set player->buttons_pressed to arg2.
 *
 * Address 0x7F086F9C (VERSION_US).
 * Address 0x7F0870BC (VERSION_EU).
 * Address 0x7F087668 (VERSION_JP).
 */
void bondviewMovePlayerUpdateViewport(s8 stick_x, s8 stick_y, u16 buttons)
{
#ifdef VERSION_EU
    f32 faspect;
#endif

    set_cur_player_fovy(FOV_Y_F);

    // This call doesn't do anything, the call viSetFovY(g_CurrentPlayer->fovy); in lvlRender
    // will actually change the field of view.
    // The call above should set g_CurrentPlayer->fovy, but it doesn't seem to affect
    // the fov....
    viSetFovY(FOV_Y_F);

    if (cameraFrameCounter1 != 0)
    {
        if ((cameraFrameCounter1 >= 4) && (resolution != 0) && (viGetFrameBuf2() == (u8*)(cfb_16[1])))
        {
            cameraBufferToggle = 1;
            cameraFrameCounter1 = 0;
        }
        else
        {
            cameraFrameCounter1 += 1;
        }
    }
    else
    {
        if (cameraFrameCounter2 != 0)
        {
            if ((cameraFrameCounter2 >= 4) && (viGetFrameBuf2() == (u8*)(cfb_16[0])))
            {
                cameraBufferToggle = 0;
                cameraFrameCounter2 = 0;
            }
            else
            {
                cameraFrameCounter2 += 1;
            }
        }
    }

    if ((cameraBufferToggle != 0) && (viGetFrameBuf2() == (u8*)(cfb_16[1])))
    {
        viSetFrameBuf2((u8 *) resolution);
    }

#ifdef VERSION_EU
    if (get_screen_ratio() == SCREEN_RATIO_16_9)
    {
        faspect = ((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight()) * 0.75f * WIDESCREEN_ASPECT;
    }
    else
    {
        faspect = (f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight();
    }

    if (cameraBufferToggle == 0)
    {
        faspect *= EU_CAMERA_8003642C_ASPECT;
    }

    set_cur_player_aspect(faspect);
    viSetAspect(faspect);

#else

#ifdef GEVR
    /* Screen shape (gepc-ref D334): the N64's own 16:9 mode below with
     * WIDESCREEN_ASPECT replaced by the 2D screen's aspect (portNativeAspect,
     * 0 in stereo). The canvas is stretched across the screen as a 16:9 TV
     * stretched it, so the world comes out undistorted: the game's vertical
     * view, wider horizontally. At 4:3 it is the 4:3 line below exactly. The
     * watch's "Ratio 16:9" gives way: the screen is the ratio. */
    if (portNativeAspect() > 0.0f)
    {
        set_cur_player_aspect(((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight()) * 0.75f * portNativeAspect());
        viSetAspect(((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight()) * 0.75f * portNativeAspect());
    }
    else
#endif
    if (get_screen_ratio() == SCREEN_RATIO_16_9)
    {
        set_cur_player_aspect(((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight()) * 0.75f * WIDESCREEN_ASPECT);
        viSetAspect(((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight()) * 0.75f * WIDESCREEN_ASPECT);
    }
    else
    {
        set_cur_player_aspect((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight());
        viSetAspect((f32) bondviewGetCurrentPlayerViewportWidth() / (f32) bondviewGetCurrentPlayerViewportHeight());
    }
#endif

    set_cur_player_screen_size( bondviewGetCurrentPlayerViewportWidth(), bondviewGetCurrentPlayerViewportHeight());
    set_cur_player_viewport_size( get_curplayer_viewport_ulx(), bondviewGetCurrentPlayerViewportUly());
    viSetXY(getWidth320or440(), getHeight330or240());
    viSetBuf(getWidth320or440(), getHeight330or240());
    viSetViewSize(bondviewGetCurrentPlayerViewportWidth(), bondviewGetCurrentPlayerViewportHeight());
    viSetViewPosition(get_curplayer_viewport_ulx(), bondviewGetCurrentPlayerViewportUly());
    currentPlayerUpdateColourScreenProperties();
    currentPlayerTickChrFade();
    currentPlayerSetYAutoAimEnabled(cur_player_get_autoaim());
    currentPlayerSetXAutoAimEnabled(cur_player_get_autoaim());
    currentPlayerSetLookAheadSetting(cur_player_get_lookahead());
    gunSetGunAmmoVisible(GUNAMMOREASON_OPTION, cur_player_get_ammo_onscreen_setting());

    gunSetSightVisible(
        GUNSIGHTREASON_1,
#ifdef GEVR
        /* co-op: the player's own Sight on screen option, as the aim's (#379) */
        (gevrSoloRules() && cur_player_get_sight_onscreen_control())
            || (gevrMpRules() && g_playerPerm->sight)
#else
        (getPlayerCount() == 1 && cur_player_get_sight_onscreen_control())
            || (getPlayerCount() >= 2 && g_playerPerm->sight)
#endif
    );

#if defined(VERSION_EU)
    if (1);
#endif

#ifdef GEVR
    gevrCoopCinemaTick();   /* co-op (#94): a teammate follows the host's scripted cutscene */
#endif
    if ((g_CameraMode == CAMERAMODE_NONE) || ((g_CameraMode == CAMERAMODE_FP) && (is_timer_active != 0)) || (g_CameraMode == CAMERAMODE_FADE_TO_TITLE))
    {
#ifdef GEVR
        /* co-op (#94): the mission's time is this headset's player's, as solo's is player one's */
        if (get_cur_playernum() == (gevrCoopActive() ? netGetLocalSlot() : 0))
#else
        if (get_cur_playernum() == 0)
#endif
        {
            mission_timer += g_ClockTimer;
        }

        MoveBond(stick_x, stick_y, buttons, (u16) g_CurrentPlayer->buttons_pressed);
    }
    else
    {
        bondviewFrozenMoveBond(stick_x, stick_y, buttons, (u16) g_CurrentPlayer->buttons_pressed);
    }
#ifdef GEVR
    /* the ghost race (gevr_ghost.c): this tick of the run recorded, the ghost posed */
    if (getPlayerCount() == 1)
    {
        extern void gevrGhostRecord(void);
        extern void gevrGhostTick(void);

        gevrGhostRecord();
        gevrGhostTick();
    }
#endif

#if defined(BUGFIX_R1)
    watch_time_0 += jpD_800484D0;
#else
    // VERSION_US
#ifdef GEVR
    /* Wreck's Mirror Mode reverses the watch clock (ROM 0xBBF14). */
    if (gevrRomCampaign() == GEVR_CAMPAIGN_MIRROR)
        watch_time_0 -= speedgraphframes;
    else
#endif
        watch_time_0 += speedgraphframes;
#endif

    if (stop_time_flag != 0)
    {
        if ((lvlGetControlsLockedFlag() == 0) && ((buttons & ~(g_CurrentPlayer->buttons_pressed) & (CONT_A | B_BUTTON | Z_TRIG | START_BUTTON | CONT_R | CONT_L))))
        {
            bondviewOutroFadeOut();
        }

        if ((stop_time_flag == 2) && currentPlayerIsFadeComplete() && (g_CurrentPlayer->colourscreenfrac == 1.0f))
        {
            bossReturnTitleStage();
        }
    }
#ifdef GEVR
    else
    {
        /* co-op (#379): only the host's scripts set stop_time_flag, so a teammate's press
         * at the end of the mission's last scene asks the host (net_coop.c) */
        s32 gevrCur = get_cur_playernum();

        gevrCoopOutroSkipPress(gevrCur >= 0 && gevrCur < MAX_PLAYER_COUNT && s_gevrCinemaOn[gevrCur],
                               lvlGetControlsLockedFlag() == 0 ? (buttons & ~(g_CurrentPlayer->buttons_pressed)) : 0);
    }
#endif

    if (g_CameraAfterCinema
#ifdef GEVR
        /* co-op (#94): the next camera mode's fades and guns are this headset's player's */
        && (!gevrCoopActive() || get_cur_playernum() == netGetLocalSlot())
#endif
        )
    {
        bondviewAdvanceCameraMode();
    }

    if (g_CurrentPlayer->bonddead)
    {
        if (g_CurrentPlayer->redbloodfinished == FALSE)
        {
            currentPlayerEquipWeaponWrapper(GUNLEFT, 0);
            currentPlayerEquipWeaponWrapper(GUNRIGHT, 0);

            if (0)
            {
                // removed?
            };
        }

        if (g_CurrentPlayer->redbloodfinished && g_CurrentPlayer->deathanimfinished && (camera_mode >= CAMERAMODE_SWIRL))
        {
            bossRunTitleStage();
        }
    }

    if ((g_CameraMode == CAMERAMODE_FADE_TO_TITLE) && currentPlayerIsFadeComplete())
    {
        bossRunTitleStage();
    }

    g_CurrentPlayer->buttons_pressed = buttons;
}


/**
 * Address 0x7F0875E4.
 */
void bondviewUpdateCurrentRoomPosition(s32 arg0)
{
    getRoomPositionScaledByIndex(arg0, &g_CurrentPlayer->current_model_pos);
    g_CurrentPlayer->current_room_pos.f[0] = g_CurrentPlayer->current_model_pos.f[0] * get_room_data_float1();
    g_CurrentPlayer->current_room_pos.f[1] = g_CurrentPlayer->current_model_pos.f[1] * get_room_data_float1();
    g_CurrentPlayer->current_room_pos.f[2] = g_CurrentPlayer->current_model_pos.f[2] * get_room_data_float1();
    setPlayerRoomField(arg0);
}


void store_BONDdata_curpos_to_previous(void) {
    g_CurrentPlayer->previous_model_pos.f[0] = g_CurrentPlayer->current_model_pos.f[0];
    g_CurrentPlayer->previous_model_pos.f[1] = g_CurrentPlayer->current_model_pos.f[1];
    g_CurrentPlayer->previous_model_pos.f[2] = g_CurrentPlayer->current_model_pos.f[2];
    mtx4RotateVecInPlace(camGetWorldToScreenMtxf(), &g_CurrentPlayer->previous_model_pos);
}


/**
 * Address: 7F0876C4
 */
void bondviewUpdateCameraMatrices(coord3d* cam_pos, coord3d* cam_look_dir, coord3d* cam_up)
{
    Mtx sp108;
    LookAt *lookat;
    Mtxf spC4;
    coord3d clpos;
    coord3d scaledpos;
    f32 scale;
    Mtx *temp_s0;
    Mtxf *projmtx;
    Mtxf sp60;
    s32 j;
    s32 i;
    Mtx *cam5c;
    Mtx *cam60;
    Mtxf *cam64;
    Mtxf *cam68;

    i = bondviewGetCurrentPlayersRoom();
    bondviewUpdateCurrentRoomPosition(i);

    cam5c = dynAllocateMatrix();
    cam60 = dynAllocateMatrix();
    cam64 = (Mtxf *) dynAllocateMatrix();
    cam68 = (Mtxf *) dynAllocateMatrix();
    g_CurrentPlayer->field_5C = (s32) (uintptr_t) cam5c;
    g_CurrentPlayer->field_60 = (s32) (uintptr_t) cam60;
    g_CurrentPlayer->field_64 = (s32) (uintptr_t) cam64;
    g_CurrentPlayer->field_68 = (s32) (uintptr_t) cam68;

    lookat = dynAllocateLights(2);

    scale = D_800364CC;

    scaledpos.x = (cam_pos->x - g_CurrentPlayer->current_model_pos.x) * scale;
    scaledpos.y = (cam_pos->y - g_CurrentPlayer->current_model_pos.y) * scale;
    scaledpos.z = (cam_pos->z - g_CurrentPlayer->current_model_pos.z) * scale;

    clpos.f[0] = scaledpos.f[0] + cam_look_dir->f[0];
    clpos.f[1] = scaledpos.f[1] + cam_look_dir->f[1];
    clpos.f[2] = scaledpos.f[2] + cam_look_dir->f[2];

    matrix_4x4_set_lookat(&spC4,
        scaledpos.x, scaledpos.y, scaledpos.z,
        cam_look_dir->x, cam_look_dir->y, cam_look_dir->z,
        cam_up->x, cam_up->y, cam_up->z);

#ifdef GEVR
    if (g_gevrStereo)
    {
        /*
         * Stereo: GoldenEye's glass and chrome reflections are a sphere map
         * keyed to the camera's axes, so every turn of the head swept them
         * across the surface - glass that reflects wherever you look. A real
         * reflection changes as the eye moves, not as it turns. Key it to the
         * body's level facing instead. LookAt must reach fast3d in VIEW
         * space: its inverse modelview then carries it to each model's space.
         * Passing the world axes straight through still made the camera's
         * rotation sweep the reflection (issue #30 headset capture).
         */
        f32 rad = s_gevrBaseYaw * (M_PI_F / 180.0f);

        guLookAtReflect(&sp108, lookat,
            scaledpos.x, scaledpos.y, scaledpos.z,
            scaledpos.x - sinf(rad), scaledpos.y, scaledpos.z + cosf(rad),
            0.0f, 1.0f, 0.0f);
        gevrReflectionAxisToView(lookat->l[0].l.dir, spC4.m);
        gevrReflectionAxisToView(lookat->l[1].l.dir, spC4.m);
    }
    else
#endif
    guLookAtReflect(&sp108, lookat,
        scaledpos.x, scaledpos.y, scaledpos.z,
        clpos.x, clpos.y, clpos.z,
        cam_up->x, cam_up->y, cam_up->z);

    matrix_4x4_set_lookat(cam64,
        cam_pos->x, cam_pos->y, cam_pos->z,
        cam_look_dir->x, cam_look_dir->y, cam_look_dir->z,
        cam_up->x, cam_up->y, cam_up->z);

    matrix_4x4_set_basis_and_position(cam68,
        cam_pos->x, cam_pos->y, cam_pos->z,
        cam_look_dir->x, cam_look_dir->y, cam_look_dir->z,
        cam_up->x, cam_up->y, cam_up->z);

    temp_s0 = dynAllocateMatrix();

    projmtx = currentPlayerGetProjectionMatrixF();
    matrix_4x4_multiply(projmtx, &spC4, &sp60);

	for (i = 0; i < 4; i++)
    {
		for (j = 0; j < 4; j++)
        {
			if (sp60.m[i][j] > 32000.0f)
            {
				sp60.m[i][j] = 32000.0f;
			}
            else if (sp60.m[i][j] < -32000.0f)
            {
				sp60.m[i][j] = -32000.0f;
			}
		}
	}

    guMtxF2L((f32 (*)[4]) &sp60, temp_s0);
    set_BONDdata_field_10E0(temp_s0);

    scale = bgGetLevelVisibilityScale();

    matrix_scalar_multiply(scale, spC4.m[0]);
    guMtxF2L((f32 (*)[4]) &spC4, cam5c);
    sub_GAME_7F059334((s32 *) cam5c, (s32 *) cam60);

    currentPlayerSetMatrix10C8(cam5c);
    currentPlayerSetMatrix10C4(cam60);
    currentPlayerSetMatrix10CC(cam64);
    currentPlayerSetViewToWorldMtxf(cam68);

#ifdef GEVR
    if (gevrSurfaceProbeEnabled())
    {
        static u64 nextLog;
        u64 now = sysGetMicroseconds();
        if (now >= nextLog)
        {
            nextLog = now + 100000;
            sysLogPrintf(LOG_NOTE, "surface30: camera us=%llu stereo=%d room=%d pos=%.3f,%.3f,%.3f dir=%.6g,%.6g,%.6g up=%.6g,%.6g,%.6g baseYaw=%.3f lookX=%d,%d,%d lookY=%d,%d,%d",
                (unsigned long long) now, g_gevrStereo, bondviewGetCurrentPlayersRoom(),
                cam_pos->x, cam_pos->y, cam_pos->z, cam_look_dir->x, cam_look_dir->y, cam_look_dir->z,
                cam_up->x, cam_up->y, cam_up->z, s_gevrBaseYaw,
                lookat->l[0].l.dir[0], lookat->l[0].l.dir[1], lookat->l[0].l.dir[2],
                lookat->l[1].l.dir[0], lookat->l[1].l.dir[1], lookat->l[1].l.dir[2]);
        }
    }
#endif
    sub_GAME_7F078464(lookat);
    bondviewUpdateFrustumPlanes();
    store_BONDdata_curpos_to_previous();
}


/**
 * Address: 7F087A08
 */
#ifdef GEVR
/*
 * Where this frame is seen from. In stereo the camera is the body's position
 * plus the head's real rise (below), while bondviewGetCurrentPlayersPosition
 * stays the body's: the hit smoke and explosions pulled toward that, and the
 * hit spark backed off along the hand's shot line, came out off the hole as
 * seen from the head (user, 2026-10-02). explosion.c and chrprop.c use this.
 */
static coord3d s_gevrEyeWorld;
coord3d *gevrEyePosition(void)
{
    if (g_gevrStereo && g_CurrentPlayer != NULL && g_CurrentPlayer->cameramode != 1)
    {
        return &s_gevrEyeWorld;
    }
    return bondviewGetCurrentPlayersPosition();
}
#endif

#ifdef GEVR
static f32 s_gevrCameraFloor;
static s32 s_gevrCameraRoom;
static f32 s_gevrCameraCeilingDrop;

f32 gevrCameraCeilingDrop(void) { return s_gevrCameraCeilingDrop; }

void gevrClampCameraCeiling(float position[3])
{
    gevrBgClampCameraCeiling(position, s_gevrCameraFloor, s_gevrCameraRoom, FALSE);
}

static void gevrGameCameraCeiling(coord3d *position)
{
    s32 local = !netIsActive() || get_cur_playernum() == netGetLocalSlot();
    s32 room;
    f32 floor, rawY = position->y;
    if (local && !s_gevrCopyTrace) {
        s_gevrCameraRoom = 0;
        s_gevrCameraCeilingDrop = 0.0f;
    }
    if (g_CurrentPlayer->cameramode == 1 || g_CurrentPlayer->bonddead || g_PlayerIsInTank ||
        /* multiplayer plays in CAMERAMODE_NONE (gevrStereoFrame; user: online
         * Caverns still showed the sky over the tunnel doors) */
        (g_CameraMode != CAMERAMODE_FP && g_CameraMode != CAMERAMODE_FP_NOINPUT &&
         !(g_CameraMode == CAMERAMODE_NONE && (netIsActive() || getPlayerCount() > 1))) ||
        !g_CurrentPlayer->field_488.current_tile_ptr_for_portals)
        return;

    room = g_CurrentPlayer->field_488.current_tile_ptr_for_portals->room;
    floor = g_CurrentPlayer->field_488.pos3.y;
    /* Stepping off a ledge, the tile under Bond is already the one below
     * while his feet (field_70, which falls with gravity) are still up: from
     * that floor the probe started under the ledge and took its underside for
     * a ceiling, and the view dropped (user, 2026-10-14: the top of the Dam
     * guard tower's steps). Probe from where the feet are. */
    if (g_CurrentPlayer->field_70 > floor)
        floor = g_CurrentPlayer->field_70;
    gevrBgClampCameraCeiling(position->f, floor, room, TRUE);
    if (g_gevrStereo && local && !s_gevrCopyTrace)
    {
        s_gevrCameraFloor = floor;
        s_gevrCameraRoom = room;
        s_gevrCameraCeilingDrop = rawY - position->y;
    }
}
#endif

Gfx *bondviewRenderDebugBondView(Gfx *gdl)
{
    coord3d cam_pos;
    coord3d cam_look;
    coord3d cam_up;
    struct collision434 *collision;
    coord3d shake;
    coord3d vec;
    coord3d zeropos;
    f32 vec_y;
    f32 horizontal_len;
    struct player *player;
    f32 angle;
    f32 vertical_rot;
    f32 ft4;

#if defined(VERSION_EU)
    if (bossGetStageNum() == LEVELID_CUBA)
    {
        if (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)
        {
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
        }
        else if (cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN)
        {
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
        }
        else
        {
            gdl = clear_framebuffer_black(gdl);
            gdl = clear_framebuffer_black(gdl);
        }
    }
#endif

    if (g_CurrentPlayer->cameramode == 1) {
        cam_pos.x = g_CurrentPlayer->pos.x;
        cam_pos.y = g_CurrentPlayer->pos.y;
        cam_pos.z = g_CurrentPlayer->pos.z;

        cam_look.x = g_CurrentPlayer->pos2.x - g_CurrentPlayer->pos.x;
        cam_look.y = g_CurrentPlayer->pos2.y - g_CurrentPlayer->pos.y;
        cam_look.z = g_CurrentPlayer->pos2.z - g_CurrentPlayer->pos.z;

        cam_up.x = g_CurrentPlayer->offset.x;
        cam_up.y = g_CurrentPlayer->offset.y;
        cam_up.z = g_CurrentPlayer->offset.z;
    } else {
        collision = &g_CurrentPlayer->field_488;

        shake = ZeroCoordShake;

        if (!g_CurrentPlayer->bonddead) {
            explosionScreenShake(
                &collision->pos,
                &collision->applied_view,
                &shake
            );
        } else {
            viShake(0.0f);
        }

        cam_pos.x = collision->pos.x;
        cam_pos.y = collision->pos.y;
        cam_pos.z = collision->pos.z;

        cam_look.x = collision->applied_view.x;
        cam_look.y = collision->applied_view.y;
        cam_look.z = collision->applied_view.z;

        cam_up.x = collision->applied_view2.x;
        cam_up.y = collision->applied_view2.y;
        cam_up.z = collision->applied_view2.z;

#ifdef GEVR
        /* Stereo: the full head orientation, roll included, as PD's camera takes it. */
        if (g_gevrStereo)
        {
            cam_look = s_gevrCamLook;
            cam_up = s_gevrCamUp;
            {
                /* the rise only: a duck is already in the body (issue #48) */
                f32 rise = gevrStereoHeadHeight();

                if (netIsActive() && g_CurrentPlayer->mpmenuon) {
                    f32 openedRise = s_gevrMenuHead[1] - s_gevrHeadBaseY;
                    cam_pos.x += s_gevrMenuOffset.x;
                    cam_pos.z += s_gevrMenuOffset.z;
                    cam_pos.y += (openedRise > 0 ? openedRise : 0) + s_gevrMenuOffset.y;
                } else if (rise > 0.0f) {
                    cam_pos.y += rise;
                }
            }
        }
#endif
    }

#ifdef GEVR
    /* Apply after crouch/rise/menu offsets, in both flat and stereo play. */
    gevrGameCameraCeiling(&cam_pos);
    s_gevrEyeWorld = cam_pos;   /* gevrEyePosition: where the frame is seen from */
    /* Third person (flat screen or the MR Diorama, gevr_thirdperson.c): the
     * camera moves back while Bond's eye stays where walk/aim measure from. */
    if (g_CurrentPlayer->cameramode != 1)
        gevrTpCamera(&cam_pos, &cam_look, &cam_up);
    {
        extern int vr_mr_diorama_active(void);
        extern int bgGetStageBoundsXZ(float *minX, float *maxX, float *minZ, float *maxZ);
        extern void vr_mr_diorama_set_stage_bounds(float minX, float maxX, float minZ, float maxZ);
        extern void vr_mr_diorama_set_focus(const float bondPos[3], float floorY, int isIndoor, float worldYawDeg);
        extern int vr_mr_diorama_camera(float camPos[3], float camLook[3], float camUp[3], float *worldScaleOut);
        extern int vr_mr_clip_matrix(const float camPos[3], const float camLook[3], const float camUp[3],
                                     float visScale, float outMat[16]);
        extern int vr_mr_diorama_occlusion(const float camPos[3], const float bondPos[3],
                                           float outCam[4], float outBond[4]);
        extern void gfx_opengl_set_mr_clip(int active, const float mat[16]);
        extern void gfx_opengl_set_mr_occlusion(int active, const float cam[4], const float bond[4]);
        extern void gfx_opengl_set_mr_roof_height(float metres);
        extern float vr_mr_diorama_view_scale(void);
        extern float VrMrDioramaRoofHeight;
        if (g_gevrStereo && g_CurrentPlayer->cameramode != 1 && vr_mr_diorama_active())
        {
            f32 floorY = g_CurrentPlayer->field_488.pos.y - 165.0f;
            if (g_CurrentPlayer->field_488.current_tile_ptr != NULL)
            {
                const f32 tileY = stanGetPositionYValue(g_CurrentPlayer->field_488.current_tile_ptr,
                                                        g_CurrentPlayer->field_488.pos.x,
                                                        g_CurrentPlayer->field_488.pos.z);
                if (isfinite(tileY))
                {
                    floorY = tileY;
                }
            }
            const struct CurrentEnvironmentRecord *env = fogGetCurrentEnvironmentp();
            const int isIndoor = (env != NULL && env->Clouds == 0) ? 1 : 0;
            f32 dioramaUnitsPerM = GEVR_UNITS_PER_METRE;
            f32 clipMat[16];
            f32 occCam[4], occBond[4];
            f32 sMinX = 0.0f, sMaxX = 0.0f, sMinZ = 0.0f, sMaxZ = 0.0f;
            extern void vr_mr_diorama_set_spectator_overview(int active);
            extern int VrMrSpectatorOverview;
            if (bgGetStageBoundsXZ(&sMinX, &sMaxX, &sMinZ, &sMaxZ))
            {
                vr_mr_diorama_set_stage_bounds(sMinX, sMaxX, sMinZ, sMaxZ);
            }
            vr_mr_diorama_set_spectator_overview(gevrLocalIsPermanentSpectator() && VrMrSpectatorOverview);
            vr_mr_diorama_set_focus(g_CurrentPlayer->field_488.pos.f, floorY, isIndoor, s_gevrBaseYaw);
            if (vr_mr_diorama_camera(cam_pos.f, cam_look.f, cam_up.f, &dioramaUnitsPerM))
            {
                gevrVrSetWorldScale(dioramaUnitsPerM * D_800364CC);
                if (vr_mr_clip_matrix(cam_pos.f, cam_look.f, cam_up.f, D_800364CC, clipMat))
                {
                    int occMode;
                    gfx_opengl_set_mr_clip(1, clipMat);
                    occMode = vr_mr_diorama_occlusion(cam_pos.f, g_CurrentPlayer->field_488.pos.f, occCam, occBond);
                    if (occMode > 0)
                    {
                        gfx_opengl_set_mr_roof_height(occMode == 2 ? VrMrDioramaRoofHeight : vr_mr_diorama_view_scale());
                        gfx_opengl_set_mr_occlusion(occMode, occCam, occBond);
                    }
                    else
                    {
                        gfx_opengl_set_mr_occlusion(0, NULL, NULL);
                    }
                }
                else
                {
                    gfx_opengl_set_mr_clip(0, NULL);
                    gfx_opengl_set_mr_occlusion(0, NULL, NULL);
                }
            }
            else
            {
                gfx_opengl_set_mr_clip(0, NULL);
                gfx_opengl_set_mr_occlusion(0, NULL, NULL);
            }
        }
        else
        {
            gfx_opengl_set_mr_clip(0, NULL);
            gfx_opengl_set_mr_occlusion(0, NULL, NULL);
        }
    }
    if (g_gevrStereo && !s_gevrCopyTrace &&
        (!netIsActive() || get_cur_playernum() == netGetLocalSlot()))
        gevrVrCameraWorld(cam_pos.f, cam_look.f, cam_up.f);
#if defined(GEVR_FLAT) && !defined(GEVR_HEADLESS)
    if (!g_gevrStereo && !s_gevrCopyTrace &&
        gevrLocalViewCount() == 1 &&   /* one view on this screen (gevrFlatLookRecord) */
        (!netIsActive() || get_cur_playernum() == netGetLocalSlot()))
    {
        extern u32 gevrRetraceClockFrames;
        extern void flatCameraWorld(const float position[3], const float look[3], const float up[3],
                                    float worldScale, int ok, int stage, int tank, u32 teleportEpoch,
                                    u32 sequence);
        flatCameraWorld(cam_pos.f, cam_look.f, cam_up.f, D_800364CC,
                        g_gevrFlatLook.ok && !gevrDamBoatAboard() && !gevrSpectating() && !gevrCoopLocalDowned(),
                        bossGetStageNum(), g_PlayerIsInTank, g_gevrTeleportEpoch, gevrRetraceClockFrames);
    }
#endif
#endif
    bondviewUpdateCameraMatrices(&cam_pos, &cam_look, &cam_up);
    sub_GAME_7F068190(&zeropos, &vec);


    vec_y = vec.y;
    horizontal_len = sqrtf((vec.z * vec.z) + (vec.x * vec.x));
    vertical_rot = bondviewGetPlayerPitchRadians();
    ft4 = atan2f(vec_y, horizontal_len) + vertical_rot;

    if (ft4 >= M_PI_F) {
        ft4 -= M_TAU_F;
    }
    g_CurrentPlayer->field_2A08 = ft4;
#ifdef GEVR
    /*
     * Issue #38: in the tank, the turret's pitch follows this (+10 degrees,
     * tank_vertical_angle). In stereo the crosshair is the controller's barrel
     * seen from the head, so tilting the head moved the gun. The barrel's pitch
     * is taken from the controller in play space, where up is up: turned into
     * the world through the camera instead, it fed back through the tank's own
     * view pitch and climbed to the stop (user: "keeps aiming up, like
     * something's fighting it"). The right stick still turns the turret (#28).
     */
    if (g_gevrStereo && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS && get_ptr_for_players_tank() != NULL)
    {
        extern int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]);   /* vr_input.cpp */
        f32 p[3], q[4];

        if (gevrVrGripPosePlay(1, p, q))
        {
            /* the barrel is the grip's -Y (gevrGripAxes): its height is -(1 - 2(x^2 + z^2)) */
            f32 barrely = -(1.0f - 2.0f * (q[0] * q[0] + q[2] * q[2]));

            if (barrely > 1.0f) barrely = 1.0f;
            if (barrely < -1.0f) barrely = -1.0f;
            g_CurrentPlayer->field_2A08 = asinf(barrely);
        }
    }
#endif

    angle = atan2f(-vec.x, -vec.z);
    if (angle >= M_PI_F) {
        angle -= M_TAU_F;
    }
    g_CurrentPlayer->field_2A0C = angle;

    return gdl;
}


#ifdef GEVR
static s32 gevrMultiplayerCuff(s32 body)
{
    switch (body)
    {
        case BODY_Brosnan_Tuxedo:
#ifdef ALL_BONDS
        case BODY_Connery_Tuxedo: case BODY_Dalton_Tuxedo: case BODY_Moore_Tuxedo:
#endif
            return CUFF_BROSNAN;
        case BODY_Jungle_Commando: case BODY_Janus_Special_Forces:
        case BODY_Russian_Soldier: case BODY_Russian_Infantry:
        case BODY_Jungle_Fatigues: case BODY_Ourumov:
            return CUFF_JUNGLE;
        case BODY_Parka: case BODY_Arctic_Commando: case BODY_Baron_Samedi:
            return CUFF_SNOW;
        case BODY_Special_Operations_Uniform: case BODY_Trevelyan_006:
        case BODY_Scientist_1_Male: case BODY_Scientist_2_Female:
        case BODY_Moonraker_Elite_1_Male: case BODY_Moonraker_Elite_2_Female:
            return CUFF_BOILER;
        default: return CUFF_BLUE;
    }
}
#endif

void bondviewSelectCuff(Model *model, ModelFileHeader *header, s32 switchindex)
{
    s32 pad;
    s32 local;
    ModelNode **switches;
    ModelNode **base;
    ModelNode *node;
    s32 offset;
    s32 *rwdata;
    s32 index;
    s32 visible;
    s32 pad2;

    if (header == NULL || header->Switches == NULL || switchindex < 0 || switchindex >= header->numSwitches) return;
#ifdef GEVR
    /* GE-X appends payload switches to the original GE table. A shotgun's
     * 28 slots become 30, crossing the caller's cuff threshold (29), but
     * slot 29 is its held shell and slot 30 is already texture data. */
    extern s32 gevrGexHeld(s32 hand);
    for (s32 hand=0; hand<2; hand++)
        if (header == &g_CurrentPlayer->copy_of_body_obj_header[hand] && gevrGexHeld(hand)) return;
#endif
    s32 cuff = g_CurrentPlayer->bondtype;
#ifdef GEVR
    if (g_gevrStereo && netIsActive()) cuff = gevrMultiplayerCuff(get_player_mp_char_body(get_cur_playernum()));
#endif
    local = fileGetBondForCurrentFolder();
    switches = header->Switches;
    offset = switchindex * sizeof(*switches); /* D191: host pointer stride. */

    if (1);

    // Offset uses the host ModelNode pointer width.
    base = (ModelNode **) (((u8 *) switches) + offset);

    if (base[0] != NULL && (base[0]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        rwdata = (s32 *) modelGetNodeRwData(model, base[0]);
        *rwdata = cuff == CUFF_BOILER;
        switches = header->Switches;
        base = (ModelNode **) (((u8 *) switches) + offset);
    }

    index = switchindex + 1;

    if (index < header->numSwitches && base[1] != NULL && (base[1]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        node = switches[index];
        rwdata = (s32 *) modelGetNodeRwData(model, node);
        visible = cuff == CUFF_BROSNAN;
        if (visible == 0)
        {
            visible = cuff == CUFF_DALTON;
            if (visible == 0)
            {
                visible = cuff == CUFF_MOORE;
                if (visible == 0)
                {
                    visible = cuff == CUFF_FOLDER;
                    if (visible != 0)
                    {
                        visible = local != 1;
                    }
                }
            }
        }
        *rwdata = visible;
        switches = header->Switches;
        base = (ModelNode **) (((u8 *) switches) + offset);
    }

    index = switchindex + 2;

    if (index < header->numSwitches && base[2] != NULL && (base[2]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        rwdata = (s32 *) modelGetNodeRwData(model, switches[index]);
        visible = cuff == CUFF_CONNERY;

        if (visible == 0)
        {
            visible = cuff == CUFF_FOLDER;
            if (visible != 0)
            {
                visible = local == 1;
            }
        }

        *rwdata = visible;
        switches = header->Switches;
        base = (ModelNode **) (((u8 *) switches) + offset);
    }

    index = switchindex + 3;

    if (index < header->numSwitches && base[3] != NULL && (base[3]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        rwdata = (s32 *) modelGetNodeRwData(model, switches[index]);
        *rwdata = cuff == CUFF_BLUE;
        switches = header->Switches;
        base = (ModelNode **) (((u8 *) switches) + offset);
    }

    index = (switchindex + 4) ^ (((switchindex + 4) ^ 0) * 0);

    if (index < header->numSwitches && base[4] != NULL && (base[4]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        rwdata = (s32 *) modelGetNodeRwData(model, switches[index]);
        *rwdata = cuff == CUFF_JUNGLE;
        switches = header->Switches;
        base = (ModelNode **) (((u8 *) switches) + offset);
    }

    index = switchindex + 5;

    if (index < header->numSwitches && base[5] != NULL && (base[5]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
    {
        rwdata = (s32 *) modelGetNodeRwData(model, switches[index]);
        *rwdata = cuff == CUFF_SNOW;
    }
}


/**
 * Address: 7F087E74
 */
Gfx *bondviewRenderWatch(Gfx *gdl)
{
    ModelRenderData renderdata;
    Mtxf watchmtx;
    coord3d watchpos;
    f32 t;
    Mtxf *matrices;
    ModelFileHeader *objheader;
    f32 *nodepos;
    union ModelRwData *rwdata;
    Mtx *perspmtx;
    u16 perspNorm;

    if (g_CurrentPlayer->watch_animation_state == 0)
    {
        goto end;
    }

    if (g_CurrentPlayer->pausing_flag == FALSE)
    {
        goto end;
    }
#ifdef GEVR
    /*
     * Stereo shows the watch only while a gesture-opened watch gets to its
     * pages (gevrWatchOpeningByGesture): the player's own arm and the watch
     * arm on the controller stand in for this raise and zoom.
     */
    if (g_gevrStereo)
    {
        goto end;
    }
#endif

    renderdata = D_8003683C;
    watchpos = ZeroCoordWatchPos;
    objheader = get_ptr_itemheader_in_hand(GUNLEFT);
    nodepos = (f32 *) objheader->Switches[3];
    rwdata = modelGetNodeRwData((Model *) (&g_CurrentPlayer->something_with_watch_object_instance), (ModelNode *) nodepos);
    perspmtx = dynAllocateMatrix();
#ifdef GEVR
    {
        /* split screen (#391): the watch keeps its single screen's shape in a half or
         * quarter view (options.c gevrWatchViewShape: 1 on a single screen) */
        extern f32 gevrWatchViewShape(void);
#if defined(VERSION_EU)
        guPerspective(perspmtx, &perspNorm, g_CurrentPlayer->zoominfovy, 1.4005603f * gevrWatchViewShape(), 10.0f, 300.0f, 1.0f);
#else
        guPerspective(perspmtx, &perspNorm, g_CurrentPlayer->zoominfovy, 1.4545455f * gevrWatchViewShape(), 10.0f, 300.0f, 1.0f);
#endif
    }
#else
#if defined(VERSION_EU)
    guPerspective(perspmtx, &perspNorm, g_CurrentPlayer->zoominfovy, 1.4005603f, 10.0f, 300.0f, 1.0f);
#else
    guPerspective(perspmtx, &perspNorm, g_CurrentPlayer->zoominfovy, 1.4545455f, 10.0f, 300.0f, 1.0f);
#endif
#endif
 
    gSPMatrix(gdl++, OS_PHYSICAL_TO_K0(perspmtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPPerspNormalize(gdl++, perspNorm);

    // Keep this nested block for matching.
    {
        Mtxf targetmtx;
        coord3d currot;
        coord3d targetrot;
        quatf quat1;
        quatf quat2;
        quatf quat3;
        coord3d targetpos;
        s32 total_seconds;
        s32 seconds;
        s32 total_minutes;
        s32 minutes;
        f32 framesfrac;
        f32 secondsAngle;
        f32 minutesAngle;
        f32 hoursAngle;
        s32 time;
        f32 *nodepos2;
        Mtxf handmtx;
        Mtx *finalmtx;
#ifdef GEVR
        extern s32 gevrGexWatchArmSwap(Model *arm, s32 begin);   /* gun.c */
        s32 gexArm = FALSE;
#endif
 
        rwdata->Switch.visible = g_CurrentPlayer->outside_watch_menu;
    
        watchpos.x = (g_CurrentPlayer->field_488.theta_transform.x * (g_CurrentPlayer->headbodyoffset.z + (-12.0f))) + (g_CurrentPlayer->field_488.collision_position.x + (g_CurrentPlayer->headbodyoffset.x * (-g_CurrentPlayer->field_488.theta_transform.z)));
        watchpos.y = g_CurrentPlayer->headbodyoffset.y + g_CurrentPlayer->field_488.collision_position.y;
        watchpos.z = (g_CurrentPlayer->field_488.theta_transform.z * (g_CurrentPlayer->headbodyoffset.z + (-12.0f))) + (g_CurrentPlayer->field_488.collision_position.z + (g_CurrentPlayer->headbodyoffset.x * g_CurrentPlayer->field_488.theta_transform.x));
    
        matrix_4x4_set_position_and_rotation_around_y(watchpos.f, (360.0f - g_CurrentPlayer->vv_theta) * 0.017453292f, &watchmtx);
        matrix_4x4_multiply_homogeneous_in_place(camGetWorldToScreenMtxf(), &watchmtx);
        matrices = dynAllocate(objheader->numMatrices << 6);
        bondviewSelectCuff((Model *) (&g_CurrentPlayer->something_with_watch_object_instance), objheader, 4);
        renderdata.basemtx = &watchmtx;
        renderdata.mtxlist = matrices;
        subcalcmatrices(&renderdata, (Model *) (&g_CurrentPlayer->something_with_watch_object_instance));
        nodepos = (f32 *) objheader->Switches[0]->Data;
        time = watch_time_0;
        t = g_CurrentPlayer->something_with_watch_object_instance.animframe1 / 20.0f;
    
        if (t > 1.0f)
        {
            t = 1.0f;
        }
    
        targetpos.x = matrices->m[3][0] + (((g_CurrentPlayer->field_1D4 - (nodepos[0] * g_CurrentPlayer->something_with_watch_object_instance.scale)) - matrices->m[3][0]) * t);
        targetpos.y = matrices->m[3][1] + (((g_CurrentPlayer->field_1D8 + (nodepos[2] * g_CurrentPlayer->something_with_watch_object_instance.scale)) - matrices->m[3][1]) * t);
        targetpos.z = matrices->m[3][2] + (((g_CurrentPlayer->pause_watch_position - (nodepos[1] * g_CurrentPlayer->something_with_watch_object_instance.scale)) - matrices->m[3][2]) * t);
    
        matrix_4x4_set_basis_and_position_target(&targetmtx, 0.0f, 0.0f, 0.0f, g_CurrentPlayer->field_1E0, g_CurrentPlayer->field_1E4, g_CurrentPlayer->field_1E8, g_CurrentPlayer->field_1EC, g_CurrentPlayer->field_1F0, g_CurrentPlayer->field_1F4);
        matrix_4x4_get_rotation_around_xyz(matrices, &currot);
        matrix_4x4_get_rotation_around_xyz(&targetmtx, &targetrot);
        quaternion_set_rotation_around_xyzf(currot.f, quat1);
        quaternion_set_rotation_around_xyzf(targetrot.f, quat2);
        quaternion_ensure_shortest_path(quat1, quat2);
        quaternion_slerp(quat1, quat2, t, quat3);
        quaternion_to_matrix(quat3, matrices->m);
        matrix_4x4_set_position(&targetpos, matrices);
        matrix_scalar_multiply(g_CurrentPlayer->something_with_watch_object_instance.scale, (f32 *) matrices);
        total_seconds = time / 60;
        seconds = total_seconds % 60;
        total_minutes = total_seconds / 60;
        minutes = total_minutes % 60;
        framesfrac = ((f32) (time % 60)) / 60.0f;
        secondsAngle = ((-(((f32) seconds) + framesfrac)) * M_TAU_F) / 60.0f;
        minutesAngle = ((((-((f32) minutes)) * M_TAU_F) / 60.0f) * 1.0f) + (secondsAngle / 60.0f);
        hoursAngle = ((((-((f32) ((total_seconds / 3600) % 12))) * M_TAU_F) / 12.0f) + (minutesAngle / 12.0f)) + (secondsAngle / 720.0f);
#ifdef GEVR
        if (VrLeftHandedMode)
        {
            /* the watch is drawn mirrored below: keep its hands clockwise */
            secondsAngle = -secondsAngle;
            minutesAngle = -minutesAngle;
            hoursAngle = -hoursAngle;
        }
#endif

        while (secondsAngle < 0.0f)
        {
            secondsAngle += M_TAU_F;
        }
    
        while (minutesAngle < 0.0f)
        {
            minutesAngle += M_TAU_F;
        }
    
        while (hoursAngle < 0.0f)
        {
            hoursAngle += M_TAU_F;
        }
    
        matrix_4x4_set_position_and_rotation_around_y((f32 *) objheader->Switches[0]->Data, hoursAngle, &matrices[1]);
        matrix_4x4_multiply_in_place(matrices, &matrices[1]);
        matrix_4x4_set_position_and_rotation_around_y((f32 *) objheader->Switches[1]->Data, minutesAngle, &matrices[2]);
        matrix_4x4_multiply_in_place(matrices, &matrices[2]);
        matrix_4x4_set_position_and_rotation_around_y((f32 *) objheader->Switches[2]->Data, secondsAngle, &matrices[3]);
        matrix_4x4_multiply_in_place(matrices, &matrices[3]);
        
        renderdata.flags = 3;
        renderdata.zbufferenabled = 0;
        renderdata.gdl = gdl;
        renderdata.PropType = PROP_TYPE_WEAPON;
    
        if ((g_CurrentPlayer->watch_animation_state == 5) || (g_CurrentPlayer->watch_animation_state == 12))
        {
            renderdata.envcolour.word = 0xcd;
        }
        else
        {
            renderdata.envcolour.word = g_CurrentPlayer->tileColor.a | (((g_CurrentPlayer->tileColor.r << 24) | (g_CurrentPlayer->tileColor.g << 16)) | (g_CurrentPlayer->tileColor.b << 8));
        }
    
#ifdef GEVR
        /*
         * Left-handed mode (issue #6): the pause raises the right arm. The
         * whole model is mirrored across the vertical line through the watch
         * face (the node the pages sit on), so the face stays put and the arm
         * swaps sides; the pages are still placed from the unmirrored root, so
         * their text reads the right way round.
         */
        Mtxf gevrRoot;
        matrix_4x4_copy(matrices, &gevrRoot);
        if (VrLeftHandedMode)
        {
            f32 *fp = (f32 *) objheader->Switches[2]->Data;
            f32 cx = fp[0] * matrices[0].m[0][0] + fp[1] * matrices[0].m[1][0] + fp[2] * matrices[0].m[2][0] + matrices[0].m[3][0];
            s32 mi, r;

            for (mi = 0; mi < objheader->numMatrices; mi++)
            {
                for (r = 0; r < 3; r++)
                {
                    matrices[mi].m[r][0] = -matrices[mi].m[r][0];
                }
                matrices[mi].m[3][0] = 2.0f * cx - matrices[mi].m[3][0];
            }
            gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
        }
        {
            /*
             * GoldenEye X's arms (user: keep GE-X's arm through the watch): the
             * pause's watch arm keeps its watch, which the pages are drawn on,
             * without its hand or sleeve, and GE-X's left arm is drawn first,
             * under the watch where it sits on it in the headset (gun.c). The
             * pause draws without depth, so the arm goes on a cleared depth
             * buffer of its own and the watch over it. Not left-handed (the
             * arm is mirrored into a right one there).
             */
            extern Gfx *gevrGexArmOnWatch(Gfx *gdl, ModelRenderData *templ, const Mtxf *w);

            gexArm = !VrLeftHandedMode
                  && gevrGexWatchArmSwap((Model *) (&g_CurrentPlayer->something_with_watch_object_instance), TRUE);
            if (gexArm)
            {
                ModelRenderData armdata = renderdata;

                gDPParam(renderdata.gdl++, 0x7E /* G_CLEAR_DEPTH_EXT */, 0);
                armdata.gdl = renderdata.gdl;
                armdata.zbufferenabled = 1;
                matrix_4x4_7F058C64();
                renderdata.gdl = gevrGexArmOnWatch(armdata.gdl, &armdata, matrices);
                matrix_4x4_7F058C88();
            }
            else
            {
                /*
                 * Issue #238: GoldenEye's own arm, with its hand patches
                 * (gevr_handpatch.h), on a cleared depth buffer of its own.
                 * The N64 drew it without depth, culling and draw order
                 * enough for an open shell; the patches close the shell and
                 * are drawn after each node's list, so without depth the
                 * insides of the fingers and the sleeve painted over the
                 * outside in the flat game's raise.
                 */
                gDPParam(renderdata.gdl++, 0x7E /* G_CLEAR_DEPTH_EXT */, 0);
                renderdata.zbufferenabled = 1;
            }
        }
#endif
        subdraw(&renderdata, (Model *) (&g_CurrentPlayer->something_with_watch_object_instance));
        gdl = renderdata.gdl;
#ifdef GEVR
        if (gexArm)
        {
            gevrGexWatchArmSwap((Model *) (&g_CurrentPlayer->something_with_watch_object_instance), FALSE);
        }
#endif
#ifdef GEVR
        if (VrLeftHandedMode)
        {
            gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
        }
#endif
        nodepos2 = (f32 *) objheader->Switches[2]->Data;
        finalmtx = dynAllocateMatrix();
        matrix_4x4_set_identity_and_position((coord3d *) nodepos2, &handmtx);
#ifdef GEVR
        matrix_4x4_multiply_in_place(&gevrRoot, &handmtx);
#else
        matrix_4x4_multiply_in_place(matrices, &handmtx);
#endif
        matrix_4x4_7F058C64();
        matrix_4x4_f32_to_s32(&handmtx, finalmtx);
        matrix_4x4_7F058C88();
        gdl = draw_watch_current_page(gdl, finalmtx, (g_CurrentPlayer->watch_animation_state == 5) || (g_CurrentPlayer->watch_animation_state == 12));
        matrix_4x4_7F058C64();
        bondviewTransformManyPosToViewMatrix(g_CurrentPlayer->something_with_watch_object_instance.render_pos, objheader->numMatrices);
        matrix_4x4_7F058C88();
    }

    end:
    return gdl;
}


/**
 * Address: 7F088618
 *
 * Renders the in-game health and armor gauges.
 * The watch menu gauges are handled by trigger_solo_watch_menu().
 */
#ifdef GEVR
/* The original red/blue gauge geometry, reduced to a rim around the radar.
 * Own frame allocations prevent another gauge draw from overwriting it. */
Gfx *gevrRenderRadarGauges(Gfx *gdl, s32 x, s32 y, s32 radius)
{
    struct damage_display_val *v = dynAllocate(92 * sizeof(*v));
    /* Each vertex pair can emit a load and two triangle commands, plus END. */
    Gfx *health = dynAllocate(67 * sizeof(Gfx));
    Gfx *armor = dynAllocate(67 * sizeof(Gfx));
    Mtx *projection = dynAllocateMatrix(), *identity = dynAllocateMatrix();
    extern u8 g_ViBackIndex;
    Vp *viewport = dynAllocate(sizeof(Vp));
    *viewport = g_CurrentPlayer->viewports[g_ViBackIndex];
    viewport->vp.vscale[0] = viewport->vp.vtrans[0] = viGetX() * 2;
    viewport->vp.vscale[1] = viewport->vp.vtrans[1] = viGetY() * 2;
    Mtxf mtx;
    hudMakeDamageSegments(v, 46, -1, g_CurrentPlayer->bondhealth);
    hudMakeDamageSegments(v+46, 46, 1, g_CurrentPlayer->bondarmour);
    const f32 healthRotation = 17.5f, armorRotation = -17.5f;
    for (s32 i=0;i<92;i++) {
        f32 px, py;
        gevrRadarGaugePoint(v[i].pos.x, v[i].pos.z, radius,
            i < 46 ? healthRotation : armorRotation, &px, &py);
        v[i].pos.x = (s16)lroundf(x + px);
        v[i].pos.y = (s16)lroundf(y + py);
        v[i].pos.z = 0;
    }
    buildGaugeBarDL(health, osVirtualToPhysical(v), 46);
    buildGaugeBarDL(armor, osVirtualToPhysical(v+46), 46);
    guOrtho(projection, 0, viGetX(), viGetY(), 0, -100, 100, 1);
    matrix_4x4_set_identity(&mtx);
    /*
     * The level's world scale off (matrixmath.c, as the watch's pages do): the
     * conversion multiplies by it, and on a level whose scale is not 1 (the
     * solo Dam; co-op shows the radar there, #94) the "identity" shrank the
     * arcs towards the corner in stereo and off the screen in 2D.
     */
    matrix_4x4_7F058C64();
    matrix_4x4_f32_to_s32(mtx.m, (s32 (*)[4])identity);
    matrix_4x4_7F058C88();
    gDPPipeSync(gdl++);
    gSPViewport(gdl++, osVirtualToPhysical(viewport));
    gSPMatrix(gdl++, osVirtualToPhysical(projection), G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH);
    gSPMatrix(gdl++, osVirtualToPhysical(identity), G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH|G_LIGHTING|G_ZBUFFER);
    gSPDisplayList(gdl++, osVirtualToPhysical(health));
    gSPDisplayList(gdl++, osVirtualToPhysical(armor));
    gDPPipeSync(gdl++);
    /*
     * Depth back on, as the HUD's other screen-space draws leave it (gunfire.c
     * crosshair). The frame turns it on once, before the first view
     * (lv.c dlZBufferGeometry), so with it left off here every later view of
     * an online split screen drew its level without depth: rooms drawn later
     * painted over nearer ones, and at a Bunker II spawn the corridor's ceiling
     * and upper walls vanished under them.
     */
    gSPSetGeometryMode(gdl++, G_ZBUFFER);
    gSPMatrix(gdl++, osVirtualToPhysical(currentPlayerGetProjectionMatrix()), G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH);
    gSPViewport(gdl++, osVirtualToPhysical(&g_CurrentPlayer->viewports[g_ViBackIndex]));
    return gdl;
}

/* Shaded geometry on the real dial, in the eye scene. Transparent blips leave
 * the mission clock visible; no compositor layer or head-locked capture. */
static Gfx *gevrRenderWatchStatus(Gfx *gdl, const Mtxf *wrist)
{
    Mtxf transform;
    const f32 *pivot;

    if (s_gevrWatchStatusRadius <= 0) return gdl;
    pivot = (const f32 *)s_gevrWatchHeader.Switches[0]->Data;
    gevrWatchStatusMatrix(wrist->m, pivot, s_gevrWatchStatusPlane,
                         s_gevrWatchStatusRadius, VrLeftHandedMode, transform.m);
    return gevrRenderWatchStatusAt(gdl, &transform);
}

/* the readout on a dial: transform's rows its right, twelve o'clock and out of
 * the face at GEVR_WATCH_STATUS_UNITS a radius, its last the dial's centre */
static Gfx *gevrRenderWatchStatusAt(Gfx *gdl, const Mtxf *transform)
{
    if (!g_gevrStereo || gevrWatchStatusChoice(VrWatchFaceStatus) == GEVR_WATCH_FACE_OFF
        || gevrSpectating() || gevrCoopLocalDowned()) return gdl;
    struct player *player = g_CurrentPlayer;
    if (netIsActive()) {
        s32 slot = netGetLocalSlot();
        if (slot < 0 || slot >= MAX_PLAYER_COUNT) return gdl;
        player = g_playerPointers[slot];
    }
    if (!player || player->bonddead) return gdl;
    struct damage_display_val *v = dynAllocate(92 * sizeof(*v));
    Gfx *health = dynAllocate(67 * sizeof(Gfx));
    Gfx *armor = dynAllocate(67 * sizeof(Gfx));
    Mtx *matrix = dynAllocateMatrix();
    guMtxF2L((float (*)[4])transform->m, matrix); /* wrist already carries stage/view-model scale */
    hudMakeDamageSegments(v, 46, -1, player->bondhealth);
    hudMakeDamageSegments(v + 46, 46, 1, player->bondarmour);
    const f32 radarRadius = GEVR_WATCH_STATUS_UNITS * 0.64f;
    const s16 dotRadius = (s16)lroundf(GEVR_WATCH_STATUS_UNITS * 0.032f);
    for (s32 i = 0; i < 92; i++) {
        f32 x, y;
        gevrRadarGaugePoint(v[i].pos.x, v[i].pos.z, radarRadius,
                           i < 46 ? 17.5f : -17.5f, &x, &y);
        v[i].pos.x = (s16)lroundf(x);
        v[i].pos.y = (s16)lroundf(-y); /* gauge helper uses screen-down Y */
        v[i].pos.z = 0;
    }
    buildGaugeBarDL(health, osVirtualToPhysical(v), 46);
    buildGaugeBarDL(armor, osVirtualToPhysical(v + 46), 46);
    gDPPipeSync(gdl++);
    gSPMatrix(gdl++, osVirtualToPhysical(matrix), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH | G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    /*
     * A decal on the dial, not a surface of its own: the readout lies a quarter of a model
     * unit over GoldenEye's dial (gevrWatchStatusFit), and on its watch arm a unit is a tenth
     * of a millimetre (the dial at 153, the second hand at 154.2: Csuit_lf_handZ), so as a
     * surface it tied with the dial for depth and flickered (owner, 2026-11-22: "the health
     * gauge on the watch with the original textures has a flicker to it. Looks like some
     * Z-fighting. The bean mode doesn't have this problem": its dial lies lower). The decal
     * mode wins a tie with what it lies on.
     */
    gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_DECAL, G_RM_AA_ZB_XLU_DECAL2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gSPDisplayList(gdl++, osVirtualToPhysical(health));
    gSPDisplayList(gdl++, osVirtualToPhysical(armor));
    GevrPauseRadarView radar;
    gevrPauseLocalRadar(&radar); /* same live range, colors, heading and exclusions */
    if (radar.visible) {
        for (s32 i = 0; i < radar.count; i++) {
            GevrPauseRadarBlip *blip = &radar.blips[i];
            struct damage_display_val *dot = dynAllocate(4 * sizeof(*dot));
            for (s32 j = 0; j < 4; j++) {
                dot[j].pos.x = (s16)lroundf(blip->x * radarRadius) + (j == 1 || j == 2 ? dotRadius : -dotRadius);
                dot[j].pos.y = (s16)lroundf(-blip->y * radarRadius) + (j >= 2 ? dotRadius : -dotRadius);
                dot[j].pos.z = 0;
                dot[j].normal.x = dot[j].normal.y = dot[j].normal.z = 0;
                dot[j].colour.r = blip->r;
                dot[j].colour.g = blip->g;
                dot[j].colour.b = blip->b;
                dot[j].colour.a = blip->a;
            }
            gSPVertex(gdl++, osVirtualToPhysical(dot), 4, 0);
            gSP1Triangle(gdl++, 0, 1, 2, 0);
            gSP1Triangle(gdl++, 0, 2, 3, 0);
        }
    }
    gDPPipeSync(gdl++);
    return gdl;
}
#endif

Gfx *bondviewRenderGaugeBars(Gfx *gdl)
{
    Mtx *lookatmtx;
    Mtx *orthomtx;
    Mtxf lookatmtxf;

    //Set up armor bars.
    hudMakeDamageSegments(&g_CurrentPlayer->armor_display_values[0].items[0], 0x2e, 1, g_CurrentPlayer->apparentarmour);
    buildGaugeBarDL((Gfx *)&g_CurrentPlayer->watch_body_armor_bar_gdl, OS_PHYSICAL_TO_K0(&g_CurrentPlayer->armor_display_values[0].items[0]), 0x2e);

    // Set up health bars.
    hudMakeDamageSegments(&g_CurrentPlayer->health_display_values[0].items[0], 0x2e, -1, g_CurrentPlayer->apparenthealth);
    buildGaugeBarDL((Gfx *)&g_CurrentPlayer->watch_health_bar_gdl, OS_PHYSICAL_TO_K0(&g_CurrentPlayer->health_display_values[0].items[0]), 0x2e);

    // Create an orthographic render state for the gauge.
    lookatmtx = dynAllocateMatrix();
    orthomtx = dynAllocateMatrix();

    guOrtho(orthomtx, -800.0f * D_800364CC, 800.0f * D_800364CC, -600.0f * D_800364CC, 600.0f * D_800364CC, -100.0f, 1000.0f, 1.0f);

    gSPMatrix(gdl++, osVirtualToPhysical(orthomtx), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);

    matrix_4x4_set_lookat_target(
        &lookatmtxf,
        0.0f, 500.0f, 0.0f,
        0.0f, 0.0f,   0.0f,
        0.0f, 0.0f,  -1.0f
    );

    matrix_4x4_f32_to_s32(&lookatmtxf, (Mtxf *)lookatmtx);

    gSPMatrix(gdl++, osVirtualToPhysical(lookatmtx), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);

    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetPrimColor(gdl++, 0, 0, 0xe6, 0xe6, 0xe6, 0x00);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);

    gSPDisplayList(gdl++, OS_PHYSICAL_TO_K0(&g_CurrentPlayer->watch_body_armor_bar_gdl));
    gSPDisplayList(gdl++, OS_PHYSICAL_TO_K0(&g_CurrentPlayer->watch_health_bar_gdl));

    gSPMatrix(gdl++, osVirtualToPhysical(currentPlayerGetProjectionMatrix()), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);

    return gdl;
}


static void mp_respawn_handler_internal(s32 forced_pad, f32 forced_theta)
{
    coord3d start_pos = ZeroCoordSpawnPos;
    f32 start_look_angle;
    StandTile *start_stan;
    s32 pad;
    f32 stan_height;
    s32 var_v0;
    s32 var_v1;
    u32 var_v0_2;
    struct SetupIntroEmpty* intro_record;

    intro_record = g_CurrentSetup.intro;

    init_player_BONDdata();
    bondviewPlayerBeginLife();

    g_CurrentPlayer->bonddead = 0;
    g_CurrentPlayer->deathanimfinished = 0;
    g_CurrentPlayer->redbloodfinished = 0;
    g_CurrentPlayer->startnewbonddie = 1;
    g_CurrentPlayer->healthdamagetype = 7;
    g_CurrentPlayer->damagetype = 7;
    g_CurrentPlayer->gunammooff = 0;
    g_CurrentPlayer->gunsightmode = 2;
#ifdef GEVR
    if (netIsActive() && get_cur_playernum() == netGetLocalSlot() &&
        get_mission_state() == MISSION_STATE_6)
    {
        set_missionstate(MISSION_STATE_1);
    }
#endif

    hudmsgsSetOn(-1);
    bondviewClearUpperTextDisplayFlag(-1);


    if (forced_pad >= 0)
    {
        var_v1 = forced_pad;
    }
    else if ((getPlayerCount() >= 2) && (startpadcount > 0))
    {
        var_v1 = bondviewGetRandomSpawnPadIndex();
    }
    else
    {
        var_v1 = 0;
    }

    #ifdef DEBUG
    assert(g_Startpad[var_v1]->stan);
    #endif

    start_pos.x = g_Startpad[var_v1]->pos.x;
    start_pos.z = g_Startpad[var_v1]->pos.z;
    start_stan = g_Startpad[var_v1]->stan;

#ifdef GEVR
    /*
     * Never in another player or an object, never off the floor (user,
     * 2026-10-18, every mode): a clear spot at the pad, or near it, or by
     * another pad in its room (bondview_r.c gevrSpawnSafeSpot). The owner's
     * headset decides; a copy follows its owner's position.
     */
    if (getPlayerCount() >= 2 && start_stan != NULL)
    {
        extern s32 gevrSpawnSafeSpot(coord3d *, StandTile **, f32, const coord3d *, s32);
        coord3d reserved[MAX_PLAYER_COUNT];
        coord3d spot = g_Startpad[var_v1]->pos;
        StandTile *tile = start_stan;
        s32 count = 0;
        s32 i;

        for (i = 0; i < MAX_PLAYER_COUNT; i++)
        {
            struct player *other = g_playerPointers[i];

            if (other != NULL && other != g_CurrentPlayer && other->prop != NULL && !other->bonddead)
            {
                reserved[count++] = other->prop->pos;
            }
        }
        sub_GAME_7F03D058(g_CurrentPlayer->prop, FALSE);
        if (gevrSpawnSafeSpot(&spot, &tile, atan2f(g_Startpad[var_v1]->look.x, g_Startpad[var_v1]->look.z),
                              reserved, count))
        {
            start_pos.x = spot.x;
            start_pos.z = spot.z;
            start_stan = tile;
        }
        sub_GAME_7F03D058(g_CurrentPlayer->prop, TRUE);
    }
#endif

    stan_height = bondviewYPositionRelated(start_stan, start_pos.x, start_pos.z);

    start_pos.y = g_CurrentPlayer->eyeheight + stan_height;
    g_CurrentPlayer->field_70 = stan_height;

    start_look_angle = forced_pad >= 0
        ? forced_theta * (6.2831855f / 360.0f)
        : randomGetNext() * 2.3283064e-10f * 6.2831855f;

    g_CurrentPlayer->vv_theta = (f32) ((start_look_angle * 360.0f) / 6.2831855f);
    g_CurrentPlayer->stanHeight = stan_height;
#if defined(VERSION_EU)
    g_CurrentPlayer->field_6C = (f32) (stan_height / 0.2004f);
#else
    g_CurrentPlayer->field_6C = (f32) (stan_height / 0.17000002f);
#endif

    change_player_pos_to_target(&g_CurrentPlayer->field_488, &start_pos, start_stan);

#ifdef GEVR
    if (!netIsActive() || get_cur_playernum() == netGetLocalSlot())
        gevrNotifyTeleport(); /* authoritative spawn, including a network respawn */
#endif

    g_CurrentPlayer->field_488.theta_transform.x = -sinf(start_look_angle);
    g_CurrentPlayer->field_488.theta_transform.y = 0.0f;
    g_CurrentPlayer->field_488.theta_transform.z = cosf(start_look_angle);
    g_CurrentPlayer->prop->pos.x = g_CurrentPlayer->bondprevpos.x = start_pos.f[0];
    g_CurrentPlayer->prop->pos.y = g_CurrentPlayer->bondprevpos.y = start_pos.f[1];
    g_CurrentPlayer->prop->pos.z = g_CurrentPlayer->bondprevpos.z = start_pos.f[2];
    g_CurrentPlayer->prop->stan = start_stan;
#if defined(VERSION_EU)
    g_CurrentPlayer->field_3B8.x = (f32) (g_CurrentPlayer->field_488.pos.x / 0.118799984f);
    g_CurrentPlayer->field_3B8.y = (f32) (g_CurrentPlayer->field_488.pos.y / 0.118799984f);
    g_CurrentPlayer->field_3B8.z = (f32) (g_CurrentPlayer->field_488.pos.z / 0.118799984f);
#else
    g_CurrentPlayer->field_3B8.x = (f32) (g_CurrentPlayer->field_488.pos.x / 0.100000024f);
    g_CurrentPlayer->field_3B8.y = (f32) (g_CurrentPlayer->field_488.pos.y / 0.100000024f);
    g_CurrentPlayer->field_3B8.z = (f32) (g_CurrentPlayer->field_488.pos.z / 0.100000024f);
#endif

    bondinvReinitInv();
    var_v0 = 0;

    while (var_v0 != 30)
    {
        g_CurrentPlayer->ammoheldarr[var_v0++] = 0;
    }

    if (intro_record != NULL) 
    {
        while (intro_record->type != 9) // INTROTYPE_END
        { 
            switch (intro_record->type) 
            {
                case 0: // INTROTYPE_SPAWN
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroSpawn));
                    break;
                case 1: // INTROTYPE_ITEM
                    if (check_ramrom_flags() == ((struct SetupIntroAmmo*)intro_record)->is_demo_playback) {
                        if ( ((struct SetupIntroItem*)intro_record)->item_left >= 0) {
                            bondinvAddDoublesInvItem(((struct SetupIntroItem*)intro_record)->item_right, ((struct SetupIntroItem*)intro_record)->item_left);
                        } else {
                            bondinvAddInvItem(((struct SetupIntroItem*)intro_record)->item_right);
                        }
                    }
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroItem));
                    break;
                case 2: // INTROTYPE_AMMO
                    if (check_ramrom_flags() == ((struct SetupIntroAmmo*)intro_record)->is_demo_playback) {
                        give_cur_player_ammo(((struct SetupIntroAmmo*)intro_record)->ammo_type, ((struct SetupIntroAmmo*)intro_record)->ammo_amount);
                    }
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroAmmo));
                    break;
                case 3: // INTROTYPE_SWIRL
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroSwirl));
                    break;
                case 4: // INTROTYPE_ANIM
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroAnim));
                    break;
                case 5: // INTROTYPE_CUFF
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroCuff));
                    break;
                case 6: // INTROTYPE_CAMERA
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroCamera));
                    break;
                default: // INTROTYPE_WATCH, INTROTYPE_CREDITS
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroEmpty));
                    break;
            }
    #ifdef DEBUG
            ossyncprintf("unknown bondstart type %d!\n", var_v0_2);
    #endif
        }
    }

#ifdef GEVR
    gevrGiveOnlineLoadout();
#endif
    g_CurrentPlayer->field_78 = 0.0f;
    g_CurrentPlayer->field_7C = -0.0001f;
    g_CurrentPlayer->field_80 = 0.0f;
    currentPlayerStartChrFade(120.0f, 1.0f);
#ifdef GEVR
    if (forced_pad < 0)
    {
        if (netIsActive() && gevrNetOwnsSlot(get_cur_playernum()))
        {
            netSendRespawnEvent((u8)var_v1, g_CurrentPlayer->vv_theta);
        }
    }
#endif
}

void mp_respawn_handler(void)
{
    mp_respawn_handler_internal(-1, 0.0f);
}

void mp_respawn_handler_net(s32 pad_index, f32 theta)
{
    if (pad_index < 0 || pad_index >= startpadcount)
    {
        return;
    }
    mp_respawn_handler_internal(pad_index, theta);
}


/**
 * Address: 7F088CD8
 */
Gfx *bondviewRenderCredits(Gfx *gdl)
{
    s32 frame;
    s32 start;
    s32 x;
    s32 y;
    s32 xpos1;
    s32 xpos2;
    s32 textheight;
    s32 textwidth;
    s32 i;
    s32 end;
    s32 x2;
    s32 entrysize;
    s32 align1;
    s32 align2;
    s16 viewheight;
    char *text;

    if (bossGetStageNum() == LEVELID_CUBA && credits_state == 1 && credits_pointer != NULL)
    {
        xpos1 = 0xdc;
        xpos2 = 0xdc;
        align1 = CREDITS_ALIGN_RIGHT;
        align2 = CREDITS_ALIGN_RIGHT;
        camera_80036438++;
        frame = camera_80036438;
        gdl = microcode_constructor(gdl);
        start = (frame - viGetViewHeight()) / 16;
        end = (frame / 16) + 1;

        if (start < 0)
        {
            start = 0;
        }

        for (i = 0; i < start; i++)
        {
            if (credits_pointer[i].TextId1 == 0 && credits_pointer[i].TextId2 == 0)
            {
                end = i;
                start = i;
                credits_state = 2;
                break;
            }

            if (credits_pointer[i].TextId1 != 0x5011)
            {
                if (credits_pointer[i].Position1 >= 0)
                {
                    xpos1 = credits_pointer[i].Position1;
                }

                if ((s16) credits_pointer[i].Alignment1 >= CREDITS_ALIGN_RIGHT)
                {
                    align1 = (s16) credits_pointer[i].Alignment1;
                }
            }

            if (credits_pointer[i].TextId2 != 0x5011)
            {
                if (credits_pointer[i].Position2 >= 0)
                {
                    xpos2 = credits_pointer[i].Position2;
                }

                if ((s16) credits_pointer[i].Alignment2
                    >= CREDITS_ALIGN_RIGHT)
                {
                    align2 = (s16) credits_pointer[i].Alignment2;
                }
            }
        }

        for (i = start; i < end && (credits_pointer[i].TextId1 || credits_pointer[i].TextId2); i++)
        {
            if ((u32) credits_pointer[i].TextId1 != 0x5011)
            {
                text = langGet(credits_pointer[i].TextId1);
#ifdef GEVR
                if (text == NULL)
                {
                    text = "";   /* a missing string can't stop the credits (issue #51) */
                }
#endif

                if (credits_pointer[i].Position1 >= 0)
                {
                    xpos1 = credits_pointer[i].Position1;
                }

                if ((s16) credits_pointer[i].Alignment1 >= CREDITS_ALIGN_RIGHT)
                {
                    align1 = (s16) credits_pointer[i].Alignment1;
                }

                viewheight = viGetViewHeight();
                y = ((viGetViewTop() + (i * 16)) - frame) + viewheight;
                textheight = 0;
                textwidth = 0;

                textMeasure(&textheight, &textwidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

                entrysize = y + textheight;

                if (align1 == CREDITS_ALIGN_LEFT)
                {
                    x = xpos1 - textwidth;
                    x2 = xpos1;
                }
                else if (align1 == CREDITS_ALIGN_CENTER)
                {
                    x = xpos1 - (textwidth >> 1);
                    x2 = x + textwidth;
                }
                else
                {
                    x = xpos1;
                    x2 = xpos1 + textwidth;
                }

                gdl = microcode_constructor_related_to_menus(gdl, x, y - 1, x2 + 1, entrysize + 1, 0);

                gdl = textRender(gdl, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
            }

            if (credits_pointer[i].TextId2 != 0x5011)
            {
                text = langGet(credits_pointer[i].TextId2);
#ifdef GEVR
                if (text == NULL)
                {
                    text = "";
                }
#endif

                if (credits_pointer[i].Position2 >= 0)
                {
                    xpos2 = credits_pointer[i].Position2;
                }

                if ((s16) credits_pointer[i].Alignment2 >= CREDITS_ALIGN_RIGHT)
                {
                    align2 = (s16) credits_pointer[i].Alignment2;
                }

                viewheight = viGetViewHeight();
                y = ((viGetViewTop() + (i * 16)) - frame) + viewheight;
                textheight = 0;
                textwidth = 0;

                textMeasure(&textheight, &textwidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

                entrysize = y + textheight;

                if (align2 == CREDITS_ALIGN_LEFT)
                {
                    x = xpos2 - textwidth;
                    x2 = xpos2;
                }
                else if (align2 == CREDITS_ALIGN_CENTER)
                {
                    x = xpos2 - (textwidth >> 1);
                    x2 = x + textwidth;
                }
                else
                {
                    x = xpos2;
                    x2 = xpos2 + textwidth;
                }

                gdl = microcode_constructor_related_to_menus(gdl, x, y - 1, x2 + 1, entrysize + 1, 0);

                gdl = textRender(gdl, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
            }
        }

        gdl = combiner_bayer_lod_perspective(gdl);
    }

    return gdl;
}



#ifdef GEVR
/*
 * Launcher "Show stats" (goldeneye-vr.ini ShowStats): a troubleshooting
 * readout in the top-left of the view - frame rates, the slowest frame, the
 * display rate, render sizes, build (vr_openxr.cpp gevrVrStatsText), plus the
 * mode and level. In stereo on the head-locked HUD panel, like the messages.
 */
extern int VrShowStats;
extern const char *gevrVrStatsText(void);

/*
 * The readout as one picture. textRender loads each glyph's own texture, so
 * every character was a draw call: some 270 a frame for this readout, a third
 * of the 800 it showed at the Dam's valley (user, 2026-10-14). The text changes
 * about once a second; it is then laid out as textRender lays it (kerning, the
 * '[' line height, 5 for a space) into a picture, white with the glyph's
 * intensity for alpha, and drawn with one rectangle. Under Bean a glyph is
 * Bean's repaint (gevr_bean_font.c) averaged down to the cartridge glyph's
 * cell, as the GPU shrank it there.
 * fast3d takes the picture in place of a 16x16 stand-in (gevrStatsPicture);
 * two of each, so a picture a frame in flight still draws is not rewritten.
 */
#define GEVR_STATS_SIZE 512   /* power of two: 16/512 texels a pixel is exact */
#ifndef G_INVALTEXCACHE_EXT
#define G_INVALTEXCACHE_EXT 0x7C   /* fast3d: forget a texture's cached upload (gfx_pc.h) */
#endif
static u8 gevrStatsStandin[2][16 * 16] __attribute__((aligned(8)));
static u8 *gevrStatsPictures[2];
static s32 gevrStatsCurrent = -1, gevrStatsW, gevrStatsH;
static char gevrStatsShown[1024];

extern void gevrBeanFontRepaint(struct fontchar *native, int gothic, int character);
extern int gevrBeanRepaint(const void *addr, const u8 **rgba, int *w, int *h);

int gevrStatsPicture(const void *addr, const u8 **rgba, int *w, int *h)
{
    s32 i;

    for (i = 0; i < 2; i++)
    {
        if (addr == gevrStatsStandin[i] && gevrStatsPictures[i])
        {
            *rgba = gevrStatsPictures[i];
            *w = *h = GEVR_STATS_SIZE;
            return 1;
        }
    }
    return 0;
}

static s32 gevrStatsLayout(const char *text)
{
    struct fontchar *chars = ptrFontBankGothicChars;
    struct font *font = ptrFontBankGothic;
    const s32 lineheight = chars['['].height + chars['['].baseline;
    const s32 next = gevrStatsCurrent < 0 ? 0 : gevrStatsCurrent ^ 1;
    s32 x = 4, y = 0, w = 0, h = 0, prev = 'H';
    u8 *picture;

    if (!gevrStatsPictures[next])
    {
        gevrStatsPictures[next] = malloc(GEVR_STATS_SIZE * GEVR_STATS_SIZE * 4);
        if (!gevrStatsPictures[next])
        {
            return 0;
        }
    }
    picture = gevrStatsPictures[next];
    memset(picture, 0, GEVR_STATS_SIZE * GEVR_STATS_SIZE * 4);
    for (; *text; text++)
    {
        u8 ch = (u8)*text;
        struct fontchar *glyph, *before;
        s32 stride, r, c;
        const u8 *paint = NULL;
        int paintW = 0, paintH = 0;

        if (ch == ' ')
        {
            x += 5;
            prev = 'H';
            continue;
        }
        if (ch == '\n')
        {
            y += lineheight;
            x = 4;
            prev = 'H';
            continue;
        }
        if (ch < '!' || ch > '~')
        {
            ch = '?';
        }
        glyph = &chars[ch - 0x21];
        before = &chars[prev - 0x21];
        stride = (glyph->width + 7) & ~7;
        x -= font->kerning[before->kerningindex * 13 + glyph->kerningindex] - 1;
        gevrBeanFontRepaint(glyph, 1, ch);
        if (!gevrBeanRepaint(glyph->pixeldata, &paint, &paintW, &paintH) || paintW <= 0 || paintH <= 0)
        {
            paint = NULL;
        }
        for (r = 0; r < glyph->height; r++)
        {
            const s32 py = y + glyph->baseline + r;

            if (py < 0 || py >= GEVR_STATS_SIZE)
            {
                continue;
            }
            for (c = 0; c < glyph->width; c++)
            {
                const s32 px = x + c;
                u8 *texel;

                if (px < 0 || px >= GEVR_STATS_SIZE)
                {
                    continue;
                }
                texel = picture + (py * GEVR_STATS_SIZE + px) * 4;
                texel[0] = texel[1] = texel[2] = 0xff;
                if (paint)
                {
                    /* the repaint spans the padded cell: the texels under this one */
                    const s32 x0 = c * paintW / stride, x1 = MAX((c + 1) * paintW / stride, x0 + 1);
                    const s32 y0 = r * paintH / glyph->height, y1 = MAX((r + 1) * paintH / glyph->height, y0 + 1);
                    s32 sum = 0, most = 0, sx, sy;

                    for (sy = y0; sy < y1 && sy < paintH; sy++)
                        for (sx = x0; sx < x1 && sx < paintW; sx++)
                        {
                            const s32 a = paint[(sy * paintW + sx) * 4 + 3];
                            sum += a;
                            most = MAX(most, a);
                        }
                    /* the mean alone thins a stroke narrower than the cell (I, 1) to nothing */
                    texel[3] = (sum / ((x1 - x0) * (y1 - y0)) + most) / 2;
                }
                else
                {
                    texel[3] = glyph->pixeldata[r * stride + c];
                }
            }
        }
        x += glyph->width;
        prev = ch;
        if (x > w) w = x;
        if (y + glyph->baseline + glyph->height > h) h = y + glyph->baseline + glyph->height;
    }
    gevrStatsCurrent = next;
    gevrStatsW = w + 4 < GEVR_STATS_SIZE ? w + 4 : GEVR_STATS_SIZE;
    gevrStatsH = h + 1 < GEVR_STATS_SIZE ? h + 1 : GEVR_STATS_SIZE;
    return 1;
}

static Gfx *gevrDrawStatsText(Gfx *gdl, s32 x, s32 y, const char *text)
{
    const s32 changed = strcmp(text, gevrStatsShown) != 0 || gevrStatsCurrent < 0;

    if (changed)
    {
        if (!gevrStatsLayout(text))
        {
            return textRender(gdl, &x, &y, (char *)text, ptrFontBankGothicChars, ptrFontBankGothic, -1, viGetX(), viGetY(), 0, 0);
        }
        snprintf(gevrStatsShown, sizeof(gevrStatsShown), "%s", text);
        /* the stand-in's cached texture is the picture from two changes ago */
        gdl->words.w0 = (uintptr_t)G_INVALTEXCACHE_EXT << 24;
        gdl->words.w1 = (uintptr_t)gevrStatsStandin[gevrStatsCurrent];
        gdl++;
    }
    gDPPipeSync(gdl++);
    gDPSetPrimColor(gdl++, 0, 0, 0xff, 0xff, 0xff, 0xff);
    gDPSetTextureLUT(gdl++, G_TT_NONE);
    gDPLoadTextureBlock(gdl++, gevrStatsStandin[gevrStatsCurrent], G_IM_FMT_I, G_IM_SIZ_8b, 16, 16, 0,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPTextureRectangle(gdl++, (x - 4) * 4, y * 4, (x - 4 + gevrStatsW) * 4, (y + gevrStatsH) * 4,
                        G_TX_RENDERTILE, 0, 0, (16 << 10) / GEVR_STATS_SIZE, (16 << 10) / GEVR_STATS_SIZE);
    return gdl;
}

static Gfx *gevrDrawStats(Gfx *gdl)
{
    char buf[1024];
    s32 x, y, w = 0, h = 0;

    extern int VrMrSpectatorCleanHud;
    if (!VrShowStats || (gevrSpectating() && VrMrSpectatorCleanHud)
        || (getPlayerCount() != 1 && (!netIsActive() || get_cur_playernum() != netGetLocalSlot())))
    {
        return gdl;
    }
    {
        const char *stats = gevrVrStatsText();
        /* an empty first line put the text below its box (the box measures from the first glyph) */
        snprintf(buf, sizeof(buf), "%s%s%s  LEVEL %d", stats, stats[0] ? "\n" : "",
                 g_gevrStereo ? "STEREO" : "SCREEN", (s32) bossGetStageNum());
    }
    if (netIsActive()) {
        char equalization[128];netHostEqualizationText(equalization,sizeof(equalization));
        if (equalization[0]) snprintf(buf+strlen(buf),sizeof(buf)-strlen(buf),"\n%s",equalization);
    }

    gdl = microcode_constructor(gdl);
    textMeasure(&h, &w, buf, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    {
        /* the box as tall as the picture's lines (gevrStatsLayout's line
         * height): textMeasure's came up short, the last line under the box */
        const s32 lineheight = ptrFontBankGothicChars['['].height + ptrFontBankGothicChars['['].baseline;
        s32 lines = 1;
        for (const char *c = buf; *c; c++) lines += *c == '\n';
        if (lines * lineheight > h) h = lines * lineheight;
    }
    if (g_gevrStereo)
    {
        x = viGetViewLeft() + (viGetViewWidth() * 22) / 100;
        y = viGetViewTop() + (viGetViewHeight() * 12) / 100;
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
    else
    {
        x = viGetViewLeft() + 12;
        y = viGetViewTop() + 10;
    }
    gdl = microcode_constructor_related_to_menus(gdl, x - 3, y - 2, x + w + 3, y + h + 2, 0x000000A0);
    gdl = gevrDrawStatsText(gdl, x, y, buf);
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    return gdl;
}

/*
 * Launcher "Gun fit..." (user: the model's trigger was behind the real trigger
 * finger): in a level, with a gun in hand, in stereo, port/src/input.c moves
 * the gun on the hand with the sticks (VrGunOffX/Y/Z, read every frame by
 * gevrStereoGunMatrix). This says when, and draws the readout on the HUD panel.
 */
extern int gevrGunFitActive;   /* port/src/input.c */

s32 gevrGunFitAvailable(void)
{
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    struct player *pl = (netIsActive() && netGetLocalSlot() >= 0 && g_playerPointers[netGetLocalSlot()]) ? g_playerPointers[netGetLocalSlot()] : g_CurrentPlayer;
    return g_gevrStereo && pl != NULL && (getPlayerCount() == 1 || netIsActive()) && !pl->bonddead
        && pl->watch_animation_state == 0
        && (pl->hands[GUNRIGHT].field_87F != 0 || (pl == g_CurrentPlayer && gevrGadgetFitItem() >= 0));
}

s32 gevrMuzzleFitAvailable(void)
{
    s32 item;
    ModelFileHeader *hdr;

    if (g_CurrentPlayer == NULL) return FALSE;
    item = getCurrentPlayerWeaponId(GUNRIGHT);
    if (item <= ITEM_FIST || item >= GEVR_MAX_WEAPONS) return FALSE;
    hdr = get_ptr_itemheader_in_hand(GUNRIGHT);
    return (gevrGexHeld(GUNRIGHT) && gevrGexWeaponForHand(GUNRIGHT) != NULL)
        || (hdr != NULL && hdr->Switches != NULL && hdr->numSwitches > 3 && hdr->Switches[3] != NULL);
}

static Gfx *gevrDrawSpectatorLabel(Gfx *gdl)
{
    extern int VrMrSpectatorOverview;
    extern int VrMrSpectatorCleanHud;
    extern int vr_mr_diorama_active(void);
    char label[128];
    s32 x, y, w, h;
    if (!gevrSpectating() || VrMrSpectatorCleanHud) return gdl;
    const char *name = netGetSlotName(netSpectatorTarget());
    if (gevrLocalIsPermanentSpectator())
    {
        if (vr_mr_diorama_active())
        {
            if (VrMrSpectatorOverview)
                snprintf(label, sizeof(label), "DIORAMA OVERVIEW\nX:FOLLOW  Y:CLEAN HUD  STICKS:PAN/ORBIT/ZOOM");
            else if (name)
                snprintf(label, sizeof(label), "DIORAMA FOLLOW: %s\nA/B:PLAYER  X:OVERVIEW  Y:CLEAN HUD", name);
            else
                snprintf(label, sizeof(label), "DIORAMA SPECTATOR - WAITING FOR PLAYERS\nX:OVERVIEW  Y:CLEAN HUD");
        }
        else
        {
            snprintf(label, sizeof(label), name ? "SPECTATING %s\nA:NEXT  B:PREV  Y:CLEAN HUD"
                                                : "SPECTATING - WAITING FOR A PLAYER\nY:CLEAN HUD", name ? name : "");
        }
    }
    else
    {
        snprintf(label, sizeof(label), name ? "SPECTATING %s\nYOU PLAY NEXT ROUND   A:NEXT B:PREV"
                                            : "SPECTATING - WAITING FOR A PLAYER\nYOU PLAY NEXT ROUND", name ? name : "");
    }
    gdl = microcode_constructor(gdl);
    textMeasure(&h, &w, label, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    x = viGetViewLeft() + (viGetViewWidth() - w) / 2;
    if (g_gevrStereo)
    {
        /* The flat place, 20 lines from the top, is along the top edge of the
         * lenses and off the HUD panel: a late joiner never saw it (headset,
         * 2026-10-29). On the head-locked panel, above the middle and clear
         * of the top message (55%, hudmsgTopRender), as the stats are. */
        y = viGetViewTop() + (viGetViewHeight() * 30) / 100;
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
        gdl = microcode_constructor_related_to_menus(gdl, x - 4, y - 2, x + w + 4, y + h + 2, 0x000000A0);
    }
    else
    {
        y = viGetViewTop() + 20;
    }
    gdl = textRender(gdl, &x, &y, label, ptrFontBankGothicChars, ptrFontBankGothic, 0xa0ffa0ff, viGetX(), viGetY(), 0, 0);
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    return gdl;
}

/* an item's name from the watch, its first line, for the fit readouts */
static void gevrItemLabel(s32 item, char *label, s32 size)
{
    const char *name = (const char *) get_ptr_short_watch_text_for_item(item);
    s32 n = 0;

    while (name != NULL && name[n] != 0 && name[n] != '\n' && n < size - 1)
    {
        label[n] = name[n];
        n++;
    }
    label[n] = 0;
}

/* input.c: Gun fit's held magazine and magazine well are a Bean gun's, reloaded
 * by hand, not GoldenEye X's: the hand reload's gun (gevrReloadSupportGun), so the
 * left one with the right hand bare (user, 2026-11-22: a gun in the off hand had
 * no magazine fit while the other hand reloaded it) */
s32 gevrBeanMagFitAvailable(void)
{
    extern s32 gevrBeanMagHeld(s32 hand);   /* gun.c */
    const s32 gun = gevrReloadSupportGun();

    return g_gevrStereo && g_CurrentPlayer != NULL && gevrManualReloadOn(gun) && gevrBeanMagHeld(gun);
}

/* X's next fit, in the same order as input.c. */
static const char *gevrFitNextLine(s32 from)
{
    extern s32 gevrBodySlotFitAvailable(void);   /* gevr_bodyslots.c */
    static const char *const lines[10] = { "X: FIT THE GUN\n", "X: FIT THE SCOPE\n", "X: FIT THE RELOAD\n",
        "X: FIT THE OFF HAND\n", "X: FIT THE HELD AMMO\n", "X: FIT THE AMMO INSERTION\n", "X: FIT THE INSTALLED MAGAZINE\n", "X: FIT THE BARREL TIP\n",
        "X: FIT THE GUN HAND\n", "X: FIT THE BODY SLOTS\n" };
    /* the magazine's fits are the reloaded gun's, either hand (input.c) */
    const s32 magGun = gevrReloadSupportGun();
    const s32 magGex = gevrGexHeld(magGun);
    const s32 bat = magGex && gevrStereoClubBat(magGun);   /* the rifle butt: no magazine to fit */
    /* GE-X's ammo, or a Bean or GoldenEye gun's magazine (gun.c gevrBeanMagFit): held and well */
    const s32 ammo = (magGex && !bat && gevrGexHasAmmo(gevrGexWeaponForHand(magGun))) || gevrBeanMagFitAvailable();
    const s32 can[10] = { TRUE, gevrScopeFitIndex() >= 0, gevrReloadFitAvailable(), gevrGexHeld(GUNRIGHT),
        ammo, ammo,
        magGex && !bat && gevrGexHasMagazine(gevrGexWeaponForHand(magGun)), gevrMuzzleFitAvailable(),
        gevrGexHeld(GUNRIGHT), gevrBodySlotFitAvailable() };
    s32 k = from;

    do
    {
        k = (k + 1) % 10;
    } while (!can[k]);
    if (k == 8)
    {
        extern s32 gevrGexHandHeld(s32 hand);   /* gun.c: a knife, grenade or mine */

        if (gevrGexHandHeld(GUNRIGHT) && k != from) return "X: FIT THE ITEM\n";
    }
    return k == from ? "" : lines[k];
}

static Gfx *gevrDrawGunFit(Gfx *gdl)
{
    char buf[480];
    s32 x, y, w = 0, h = 0;
    extern bool netIsActive(void);
    const char *gex = gevrGexHeld(GUNRIGHT) ? " (GOLDENEYE X)" : gevrFitLook(GUNRIGHT) == 2 ? " (BEAN)" : "";
    /* the reload's and magazine's fits: the gun the hands reload, either hand (input.c) */
    const s32 magGun = gevrReloadSupportGun();
    const s32 magItem = getCurrentPlayerWeaponId(magGun);
    const char *magLook = gevrGexHeld(magGun) ? " (GOLDENEYE X)" : gevrFitLook(magGun) == 2 ? " (BEAN)" : "";
    /* the reloading hand, as the player sees it (controller roles are logical: vr_input.cpp) */
    const char *magSide = (magGun == GUNRIGHT) != (VrLeftHandedMode != 0) ? "LEFT" : "RIGHT";

    if (!gevrGunFitActive || !g_gevrStereo || (!netIsActive() && getPlayerCount() != 1))
    {
        return gdl;
    }
    if (gevrGunFitActive == 2)
    {
        snprintf(buf, sizeof(buf), "GUN FIT\nHOLD A GUN OR GADGET TO FIT IT\nMENU + A: DONE");
    }
    else if (gevrGadgetFitItem() >= 0)
    {
        s32 item = gevrGadgetFitItem();
        char label[32];
        f32 ofs[3], rot[3], scale;

        gevrItemLabel(item, label, sizeof(label));
        gevrGadgetFitPose(item, ofs, rot, &scale);
        snprintf(buf, sizeof(buf),
                 "GADGET FIT: %s (%d)\nFORWARD %.1f  LEFT %.1f  UP %.1f CM\nTURN X %.0f  Y %.0f  Z %.0f   SIZE %.2f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN, SIZE\nHOLD RIGHT GRIP: STICKS TURN IT\nA: SAVE   B: UNDO   MENU + A: DONE",
                 label, item, ofs[2], ofs[0], ofs[1], rot[0], rot[1], rot[2], scale);
    }
    else if (gevrBodySlotFitting)
    {
        /* the body slots' places (gevr_bodyslots.c; X switches to it, input.c) */
        char text[320];

        gevrBodySlotFitText(text, sizeof(text));
        snprintf(buf, sizeof(buf), "%s%sA: SAVE   B: UNDO   MENU + A: DONE", text, gevrFitNextLine(9));
    }
    else if (gevrReloadFitting)
    {
        /* Hand reload's places (X switches to it, input.c) */
        extern const char *gevrRackFitDistance(f32 *dist);
        f32 grab, belt, rack;
        char gs[16], bs[16], rs[16], rackLines[96] = "";
        const char *rackName = gevrRackFitDistance(&rack);

        gevrReloadFitDistances(&grab, &belt);
        snprintf(gs, sizeof(gs), grab < 0.0f ? "?" : "%.0f CM", grab);
        snprintf(bs, sizeof(bs), belt < 0.0f ? "?" : "%.0f CM", belt);
        if (rackName != NULL)
        {
            /* where this gun is racked (the ring on it): the off hand there, the left grip */
            snprintf(rs, sizeof(rs), rack < 0.0f ? "?" : "%.0f CM", rack);
            snprintf(rackLines, sizeof(rackLines), "OFF HAND ON %s\n  %s GRIP: SET IT  (%s AWAY)\n", rackName, magSide, rs);
        }
        snprintf(buf, sizeof(buf),
                 "RELOAD FIT%s\nOFF HAND ON THE MAGAZINE\n  %s TRIGGER: SET IT  (%s AWAY)\nOFF HAND AT YOUR BELT\n  Y: SET IT  (%s AWAY)\n%s%sA: SAVE   B: UNDO   MENU + A: DONE",
                 magLook, magSide, gs, bs, rackLines, gevrFitNextLine(2));
    }
    else if (gevrInstalledMagFitting)
    {
        const float *fit = gevrGexInstalledMagFit(magItem);
        snprintf(buf, sizeof(buf),
                 "INSTALLED MAGAZINE FIT%s\nMAGAZINE IN THE GUN\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nSTICKS MOVE THE VISIBLE MAGAZINE\nRELOAD GRAB AND WELL STAY PUT\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 magLook, -fit[2], fit[0], fit[1], gevrFitNextLine(6));
    }
    else if (gevrWellFitting)
    {
        extern s32 gevrGexMagPoints(f32 centre[3], f32 well[3], f32 held[3]);
        extern s32 gevrBeanMagPoints(f32 centre[3], f32 well[3], f32 held[3]);
        extern float *gevrBeanMagFit(s32 item, s32 which);
        const s32 bean = gevrBeanMagFitAvailable();
        const float *fit = bean ? gevrBeanMagFit(magItem, 1) : gevrGexWellFit(magItem);
        const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
        f32 centre[3], well[3], held[3], distance2 = 0;
        char distance[16] = "?";
        s32 i;
        if (((bean ? gevrBeanMagPoints(centre, well, held) : gevrGexMagPoints(centre, well, held)) & 3) == 3 && cm > 1e-6f)
        {
            for (i = 0; i < 3; i++) distance2 += (held[i] - well[i]) * (held[i] - well[i]);
            snprintf(distance, sizeof(distance), "%.1f CM", sqrtf(distance2) / cm);
        }
        snprintf(buf, sizeof(buf),
                 "AMMO INSERTION FIT%s\nINSERTION TARGET ON THE GUN\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nTIP TO WELL: %s\nSTICKS MOVE THE TARGET\n%s TRIGGER: SET TARGET AT AMMO TIP\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 magLook, -fit[2], fit[0], fit[1], distance, magSide, gevrFitNextLine(5));
    }
    else if (gevrHeldMagFitting)
    {
        extern float *gevrBeanMagFit(s32 item, s32 which);
        const float *fit = gevrBeanMagFitAvailable() ? gevrBeanMagFit(magItem, magGun == GUNLEFT ? 2 : 0)
                                                     : gevrGexHeldMagFit(magItem);
        snprintf(buf, sizeof(buf),
                 "HELD AMMO FIT%s\nPREVIEW ON THE OFF HAND\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 magLook, -fit[2], fit[0], fit[1], gevrFitNextLine(4));
    }
    else if (gevrOffHandFitting && gevrGexHeld(GUNRIGHT) && gevrGexWeaponForHand(GUNRIGHT)->offHandMatrix > 0)
    {
        /* the off hand holding the rig's own item, the remote mine's detonator (input.c) */
        const s32 held = getCurrentPlayerWeaponId(GUNRIGHT);
        const float *h = gevrGexSupportFit(held);
        const float *r = gevrGexSupportRotFit(held);

        snprintf(buf, sizeof(buf),
                 "DETONATOR WATCH FIT%s\nTHE WATCH IN THE HAND\nFORWARD %.1f  SIDE %.1f  UP %.1f CM\nTURN %.0f %.0f %.0f DEG\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nHOLD RIGHT GRIP: STICKS TURN IT\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -h[2], h[0], h[1], r[0], r[1], r[2], gevrFitNextLine(3));
    }
    else if (gevrOffHandFitting)
    {
        /* GE-X's off hand, empty or holding a magazine: its palm from the grip pose;
         * holding the right grip, the watch on its wrist (input.c) */
        extern float VrGexHeldMag[3], VrGexOffRot[3];   /* vr_settings_defaults.c */

        snprintf(buf, sizeof(buf),
                 "OFF HAND FIT%s\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nTURN %.0f %.0f %.0f DEG\nWATCH: FORWARD %.1f  SIDE %.1f  UP %.1f  SIZE %.2f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN (SIDEWAYS: WATCH SIZE)\nHOLD LEFT GRIP: STICKS TURN THE HAND\nHOLD RIGHT GRIP: STICKS MOVE THE WATCH\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -VrGexHeldMag[2], VrGexHeldMag[0], VrGexHeldMag[1], VrGexOffRot[0], VrGexOffRot[1], VrGexOffRot[2],
                 VrGexWatch[0], VrGexWatch[2], VrGexWatch[1], VrGexWatch[3], gevrFitNextLine(3));
    }
    else if (gevrScopeFitting && gevrScopeFitIndex() >= 0)
    {
        /* the gun's scope (X switches to it, input.c) */
        const f32 *s = gevrScopeFitOf(gevrFitLook(GUNRIGHT), gevrScopeFitIndex());
        char label[32];

        gevrItemLabel(getCurrentPlayerWeaponId(GUNRIGHT), label, sizeof(label));
        snprintf(buf, sizeof(buf),
                 "SCOPE FIT: %s%s\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nWIDER %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN, SIZE\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 label, gex, -s[2], s[0], s[1], s[3], gevrFitNextLine(1));
    }
    else if (gevrGunHandFitting && gevrGexHeld(GUNRIGHT))
    {
        /* GE-X's own gun hand on the gun (input.c; gun.c gevrGexHandFitTo) */
        extern s32 gevrGexHandHeld(s32 hand);   /* gun.c: a knife, grenade or mine */
        const s32 bat = gevrStereoClubBat(GUNRIGHT);   /* the rifle butt's hand, its own (gun.c) */
        const s32 rifle = gevrGexWeaponForHand(GUNRIGHT) != NULL ? gevrGexWeaponForHand(GUNRIGHT)->item : ITEM_SNIPERRIFLE;
        const float *h = bat ? gevrGexBatHandFit(rifle) : gevrGexHandFit(getCurrentPlayerWeaponId(GUNRIGHT));
        const float *r = bat ? gevrGexBatHandRotFit(rifle) : gevrGexHandRotFit(getCurrentPlayerWeaponId(GUNRIGHT));

        if (bat)
        {
            snprintf(buf, sizeof(buf),
                     "BAT HAND FIT%s\nTHE FIST ON THE RIFLE\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nPITCH %.0f  YAW %.0f  ROLL %.0f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nHOLD GUN HAND GRIP: STICKS TURN IT\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                     gex, -h[2], h[0], h[1], r[0], r[1], r[2], gevrFitNextLine(8));
        }
        else if (gevrGexHandHeld(GUNRIGHT))
        {
            /* the item itself in the hand: place, turn and size (gun.c) */
            snprintf(buf, sizeof(buf),
                     "ITEM FIT%s\nTHE ITEM IN THE HAND\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nPITCH %.0f  YAW %.0f  ROLL %.0f   SIZE %.2f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN, SIZE\nHOLD GUN HAND GRIP: STICKS TURN IT\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                     gex, -h[2], h[0], h[1], r[0], r[1], r[2], 1.0f + gevrGexItemSizeFit(getCurrentPlayerWeaponId(GUNRIGHT))[0],
                     gevrFitNextLine(8));
        }
        else
        snprintf(buf, sizeof(buf),
                 "GUN HAND FIT%s\nTHE HAND ON THE GUN'S GRIP\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nPITCH %.0f  YAW %.0f  ROLL %.0f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nHOLD GUN HAND GRIP: STICKS TURN IT\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -h[2], h[0], h[1], r[0], r[1], r[2], gevrFitNextLine(8));
    }
    else if (gevrMuzzleFitting)
    {
        /* barrel tip / muzzle fit (X switches to it, input.c) */
        s32 item = getCurrentPlayerWeaponId(GUNRIGHT);
        char label[32];
        const f32 *t = (item >= 0 && item < GEVR_MAX_WEAPONS) ? gevrMuzzleTrimOf(gevrFitLook(GUNRIGHT), item) : NULL;

        gevrItemLabel(item, label, sizeof(label));
        snprintf(buf, sizeof(buf),
                 "BARREL TIP FIT: %s%s\nFORWARD: %.1f CM  SIDE: %.1f CM  UP: %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 label, gex, t ? t[2] : 0.0f, t ? t[0] : 0.0f, t ? t[1] : 0.0f, gevrFitNextLine(7));
    }
    else if (gevrStereoTwoHandGrip() && gevrGexHeld(gevrStereoTwoHandGun()) && VrGexGuns
             && !gevrStereoClubBat(gevrStereoTwoHandGun()))
    {
        /* GoldenEye X's own left hand holding: where it holds (input.c) */
        const s32 gun = gevrStereoTwoHandGun();
        const float *supportFit = gevrGexSupportFit(getCurrentPlayerWeaponId(gun));
        const GexWeaponDef *def = gevrGexWeaponForHand(gun);
        const float *rotationFit = gevrGexSupportRotFit(getCurrentPlayerWeaponId(gun));
        if (def != NULL)
        {
            snprintf(buf, sizeof(buf),
                     "SUPPORT FIT (GOLDENEYE X)\nFORWARD %.1f  UP %.1f  SIDE %.1f CM\nPITCH %.0f  YAW %.0f  ROLL %.0f\nSTICKS MOVE THE HAND\nHOLD GUN HAND GRIP TO ROTATE\nMOVE STICK: PITCH, ROLL\nTURN STICK: YAW\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                     supportFit[0], supportFit[1], supportFit[2], rotationFit[0],
                     rotationFit[1], rotationFit[2], gevrFitNextLine(0));
        }
        else
        snprintf(buf, sizeof(buf),
                 "GRIP FIT (GOLDENEYE X)\nWHERE THE LEFT HAND HOLDS\nFORWARD %.1f  UP %.1f  SIDE %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nA: SAVE   B: UNDO   MENU + A: DONE",
                 supportFit[0], supportFit[1], supportFit[2]);
    }
    else if (gevrStereoTwoHandGrip() && !gevrStereoClubBat(gevrStereoTwoHandGun()))
    {
        /* holding with both hands: the sticks move the holding hand (input.c) */
        const float *t = gevrTwoHandTrimNow();

        snprintf(buf, sizeof(buf),
                 "GRIP FIT (THIS %s)%s\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nTILT %.0f  ROLL %.0f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN, TILT\nHOLD RIGHT GRIP: TURN STICK ROLLS\nHOLD OFF TRIGGER: PLACE IT BY HAND\nA: SAVE   B: UNDO   MENU + A: DONE",
                 gevrStereoTwoHandClass() ? "GUN" : "PISTOL", gex, t[2], -t[0], t[1], t[3], t[5]);
    }
    else if (gevrStereoClubBat(GUNRIGHT) && gevrStereoTwoHandGrip() && !gevrStereoClubBatGlove(GUNRIGHT))
    {
        /* both hands on the bat: the off hand where it holds (input.c; gun.c gevrGexBatOffFitTo) */
        const float *o = VrGexBatFit[3], *r = VrGexBatFit[4];

        snprintf(buf, sizeof(buf),
                 "BAT OFF HAND FIT%s\nTHE OFF HAND ON THE BARREL\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nPITCH %.0f  YAW %.0f  ROLL %.0f\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nHOLD RIGHT GRIP: STICKS TURN IT\nLET GO: FIT THE RIFLE\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -o[2], o[0], o[1], r[0], r[1], r[2], gevrFitNextLine(0));
    }
    else if (gevrStereoClubBat(gevrStereoTwoHandGun()) && gevrStereoTwoHandGrip() && gevrStereoClubBatGlove(gevrStereoTwoHandGun()))
    {
        /* both hands on Bean's or GoldenEye's own rifle bat: its end in the off hand (input.c; gevrBatOffPalm) */
        extern int gevrBeanIsEnabled(void);
        extern int VrBatTwoHand;   /* vr_settings_defaults.c: how it swings (gun.c gevrBeanBatPose) */
        const float *o = VrGexBatFit[gevrBeanIsEnabled() ? 7 : 8];

        snprintf(buf, sizeof(buf),
                 "BAT OFF HAND FIT%s\nWHERE THE OFF HAND GRIPS THE RIFLE\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nY: SWING %s\nLET GO: FIT THE RIFLE\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -o[2], o[0], o[1], VrBatTwoHand ? "BY THE HANDS' LINE" : "BY THE WRIST, THE LINE APART",
                 gevrFitNextLine(0));
    }
    else if (gevrStereoClubBat(GUNRIGHT))
    {
        /* the rifle butt as a bat: the rifle through the fist (input.c; gun.c gevrGexBatPose) */
        extern float *gevrBatFit(void);   /* gun.c: GoldenEye X's, or Bean's rifle in the PP7's glove */
        const float *b = gevrBatFit();

        snprintf(buf, sizeof(buf),
                 "BAT FIT%s\nTHE RIFLE THROUGH THE FIST\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nTURN STICK DOWN: HOLD NEARER THE BUTT\nTURN STICK UP: NEARER THE MUZZLE\nMOVE STICK: FORWARD, SIDEWAYS\n%s%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -b[2], b[0], b[1],
                 gevrStereoClubBatGlove(GUNRIGHT) ? "BOTH HANDS ON IT: FIT THE OFF HAND\n"
                                                  : "HOLD OFF TRIGGER: MOVE IT BY HAND\nBOTH HANDS ON IT: FIT THE OFF HAND\n",
                 gevrFitNextLine(0));
    }
    else
    {
        f32 off[3];

        gevrGunOff(GUNRIGHT, off);
        snprintf(buf, sizeof(buf),
                 "GUN FIT (THIS GUN)%s\nFORWARD %.1f  RIGHT %.1f  UP %.1f CM\nMOVE STICK: FORWARD, SIDEWAYS\nTURN STICK: UP, DOWN\nHOLD OFF TRIGGER: MOVE IT BY HAND\nHOLD WITH BOTH HANDS: FIT THE GRIP\n%sA: SAVE   B: UNDO   MENU + A: DONE",
                 gex, -off[2], off[0], off[1], gevrFitNextLine(0));
    }

    gdl = microcode_constructor(gdl);
    textMeasure(&h, &w, buf, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    x = viGetViewLeft() + (viGetViewWidth() - w) / 2;
    y = viGetViewTop() + (viGetViewHeight() * 62) / 100;
    gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    gdl = microcode_constructor_related_to_menus(gdl, x - 3, y - 2, x + w + 3, y + h + 2, 0x000000A0);
    gdl = textRender(gdl, &x, &y, buf, ptrFontBankGothicChars, ptrFontBankGothic, -1, viGetX(), viGetY(), 0, 0);
    gdl = combiner_bayer_lod_perspective(gdl);
    gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    return gdl;
}

static void gevrSetVtx(Vtx *v, s16 x, s16 y, u8 r, u8 g, u8 b, u8 a)
{
    v->v.ob[0] = x;
    v->v.ob[1] = y;
    v->v.ob[2] = 0;
    v->v.flag = 0;
    v->v.tc[0] = 0;
    v->v.tc[1] = 0;
    v->v.cn[0] = r;
    v->v.cn[1] = g;
    v->v.cn[2] = b;
    v->v.cn[3] = a;
}

static Gfx *gevrDrawMuzzleMarker(Gfx *gdl)
{
    extern Vtx *dynAllocateVertices(s32 count);
    extern Mtx *dynAllocateMatrix(void);
    Mtxf mf;
    Mtx *mv;
    Vtx *v;

    if (!gevrMuzzleFitting || gevrGunFitActive != 1 || !gevrMuzzleFitAvailable()
        || !s_gevrMuzzleValid[GUNRIGHT] || !g_gevrStereo
        || s_gevrMuzzleItem[GUNRIGHT] != getCurrentPlayerWeaponId(GUNRIGHT))
    {
        return gdl;
    }

    matrix_4x4_set_identity(&mf);
    /* Marker vertices are millimetres; camera units vary by level. */
    mf.m[0][0] = 0.1f * D_800364CC;
    mf.m[1][1] = 0.1f * D_800364CC;
    mf.m[2][2] = 0.1f * D_800364CC;
    mf.m[3][0] = s_gevrMuzzle[GUNRIGHT][0];
    mf.m[3][1] = s_gevrMuzzle[GUNRIGHT][1];
    mf.m[3][2] = s_gevrMuzzle[GUNRIGHT][2];

    mv = dynAllocateMatrix();
    guMtxF2L(mf.m, mv);

    v = dynAllocateVertices(12);

    /* Horizontal cyan bar (24mm x 4mm) */
    gevrSetVtx(&v[0], -12, -2, 0, 255, 255, 220);
    gevrSetVtx(&v[1],  12, -2, 0, 255, 255, 220);
    gevrSetVtx(&v[2],  12,  2, 0, 255, 255, 220);
    gevrSetVtx(&v[3], -12,  2, 0, 255, 255, 220);

    /* Vertical cyan bar (4mm x 24mm) */
    gevrSetVtx(&v[4], -2, -12, 0, 255, 255, 220);
    gevrSetVtx(&v[5],  2, -12, 0, 255, 255, 220);
    gevrSetVtx(&v[6],  2,  12, 0, 255, 255, 220);
    gevrSetVtx(&v[7], -2,  12, 0, 255, 255, 220);

    /* Center green diamond / box (6mm x 6mm) */
    gevrSetVtx(&v[8],  -3, -3, 50, 255, 50, 255);
    gevrSetVtx(&v[9],   3, -3, 50, 255, 50, 255);
    gevrSetVtx(&v[10],  3,  3, 50, 255, 50, 255);
    gevrSetVtx(&v[11], -3,  3, 50, 255, 50, 255);

    gSPMatrix(gdl++, osVirtualToPhysical((void *)currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_ZBUFFER | G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gSPVertex(gdl++, osVirtualToPhysical(v), 12, 0);
    gSP1Triangle(gdl++, 0, 1, 2, 0);
    gSP1Triangle(gdl++, 0, 2, 3, 0);
    gSP1Triangle(gdl++, 4, 5, 6, 0);
    gSP1Triangle(gdl++, 4, 6, 7, 0);
    gSP1Triangle(gdl++, 8, 9, 10, 0);
    gSP1Triangle(gdl++, 8, 10, 11, 0);
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_ZBUFFER);

    return gdl;
}
#endif

#ifdef GEVR
/*
 * Issue #16's prompt (hold Menu: back to the launcher?) is now the in-game
 * panel (port/vr/vr_pause_menu.cpp). What stays here is a friend's invite,
 * shown low in the view for a few seconds (gevrDrawReturnPrompt).
 */

/*
 * Issue #10: the weapon panel. Holding the weapon button (A) shows the watch's
 * inventory (its names and order) above the weapon hand as a wheel of
 * categories around the spinning item, on its own layer
 * (VR_WEAPON_PANEL_CAPTURE, vr_openxr.cpp). The other hand's stick points at a
 * category, the triggers step through its guns (gevrWheelStep, gevrWheelCycle); letting go equips the
 * highlighted item with the game's animated weapon switch (as A's cycle does,
 * gun.c gunRequestHandWeaponChange). A tap still cycles (port/src/input.c).
 */
s32 gevrWeaponPanelOpen;       /* input.c: the button is held */
s32 gevrWeaponPanelRelease;    /* input.c: let go while open: equip */
f32 gevrWeaponPanelStickX;     /* input.c: the other hand's stick, right positive */
f32 gevrWeaponPanelStickY;     /* ... up positive */
s32 gevrWeaponPanelStep;       /* input.c: trigger presses while open, the button hand's +1, the other's -1 */
s32 gevrWeaponPanelLeft;       /* input.c: the left hand's panel, opened with X (#56) */
s32 gevrWeaponPanelBody;       /* vr_openxr.cpp: a body-slot category is in front of the eyes */
float gevrWeaponPanelRect[4];  /* the panel's box in the game's screen, 0..1 (vr_openxr.cpp crops to it) */
float gevrWeaponPanelAspect = 1.0f;   /* its width over height in screen units (the capture's pixels aren't square) */

static s32 s_gevrWpShown;
static s32 s_gevrWpMoved;
static s32 s_gevrWpIndex;
static s32 s_gevrWpShownItem;
#define GEVR_WP_W 236        /* the wheel's box, screen units */
#define GEVR_WP_H 236        /* within the 240-line screen: the layer's crop can't leave the image */
#define GEVR_WP_MODEL_W 58   /* the spinning item in the ring's hole */
#define GEVR_WP_MODEL_H 48
/* tuning (files/gevr_wpanel.txt "open dy fov", re-read every second): force the panel
 * open from the PC, move the model down by dy screen units, widen the model's view */
static s32 s_gevrWpTuneOpen;
s32 gevrWeaponPanelInFront;   /* vr_openxr.cpp: tuning puts the panel before the eyes (the hands may be asleep) */
static f32 s_gevrWpTuneDy = 0.0f;    /* the old list's strip wanted 22: the wheel's hole sat the gun that far low */
static f32 s_gevrWpTuneFov = 60.0f;  /* the watch's 45 filled the strip */
static s32 s_gevrWpTuneIndex = -1;
static f32 s_gevrWpTuneArmLen = 110.0f;  /* the left panel's watch arm: forearm, panel units (200 huge, 55 tiny: user) */
static f32 s_gevrWpTuneArmZ = -25.0f;    /* ... its wrist behind the panel's centre */
static f32 s_gevrWpTuneArmRoll = 90.0f;  /* ... and the watch face rolled from up toward the camera */
static void gevrWeaponPanelTune(void)
{
    static u32 tick;
    if ((tick++ % 60) == 0)
    {
        FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_wpanel.txt", "r");
        s32 open = 0;
        s32 index = -1;
        f32 dy = s_gevrWpTuneDy, fov = s_gevrWpTuneFov;
        f32 armLen = s_gevrWpTuneArmLen, armZ = s_gevrWpTuneArmZ, armRoll = s_gevrWpTuneArmRoll;
        if (f)
        {
            if (fscanf(f, "%d %f %f %d %f %f %f", &open, &dy, &fov, &index, &armLen, &armZ, &armRoll) < 1) open = 0;
            fclose(f);
            if (open != s_gevrWpTuneOpen || dy != s_gevrWpTuneDy || fov != s_gevrWpTuneFov
                || armLen != s_gevrWpTuneArmLen || armZ != s_gevrWpTuneArmZ || armRoll != s_gevrWpTuneArmRoll)
            {
                sysLogPrintf(LOG_NOTE, "wpanel: open %d dy %.1f fov %.1f arm %.1f at %.1f roll %.0f", open, dy, fov, armLen, armZ, armRoll);
            }
        }
        s_gevrWpTuneOpen = open;
        gevrWeaponPanelInFront = open;
        /* only while tuning: the file left on the headset still says the strip's 22 */
        s_gevrWpTuneDy = open ? dy : 0.0f;
        s_gevrWpTuneFov = fov > 5.0f ? fov : 60.0f;
        s_gevrWpTuneIndex = index;
        s_gevrWpTuneArmLen = armLen > 1.0f ? armLen : 110.0f;
        s_gevrWpTuneArmZ = armZ;
        s_gevrWpTuneArmRoll = armRoll;
    }
}
static f32 s_gevrWpSpin;

/* Independent per-hand inventory; no generated pair permutations. */
extern u16 *bondinvGetNameByIndex(s32 index);
extern s32 bondinvGetTextbyInvIndex(s32 index);

#define GEVR_WP_MAX 96
typedef struct
{
    s32  inv;     /* the watch's index, or -1 for a pair whose gun isn't listed */
    s32  right;
    s32  left;
    char name[48];
} GevrWpEntry;
static GevrWpEntry s_gevrWpList[GEVR_WP_MAX];

/* one line of the list: the name without its line break, a suffix, the break back */
static void gevrWpSetName(GevrWpEntry *e, const char *name, const char *suffix, const char *other)
{
    size_t n = 0;

    e->name[0] = 0;
    if (name != NULL)
    {
        while (name[n] != 0 && name[n] != '\n' && n < sizeof(e->name) - 12)
        {
            n++;
        }
        memcpy(e->name, name, n);
        e->name[n] = 0;
    }
    if (other != NULL)
    {
        size_t m = 0;

        strcat(e->name, " / ");
        n = strlen(e->name);
        while (other[m] != 0 && other[m] != '\n' && n + m < sizeof(e->name) - 2)
        {
            m++;
        }
        memcpy(e->name + n, other, m);
        e->name[n + m] = 0;
    }
    else if (suffix != NULL)
    {
        strcat(e->name, suffix);
    }
    strcat(e->name, "\n");
}

static s32 gevrWpListed(s32 n, s32 right, s32 left)
{
    s32 i;

    for (i = 0; i < n; i++)
    {
        if (s_gevrWpList[i].right == right && s_gevrWpList[i].left == left)
        {
            return TRUE;
        }
    }
    return FALSE;
}

extern ITEM_IDS get_next_weapon_in_cycle_for_hand(GUNHAND hand, s32 direction);
extern void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection);
extern s32 get_ammo_in_hands_weapon(GUNHAND hand);

static s32 gevrLeftGunOk(s32 item)
{
    /* Handheld mission equipment uses the same independent hand path as guns.
     * The watch and detonator stay on the wrist; only posed inventory items
     * beyond the normal weapons can be taken into the off hand. */
    return item > ITEM_UNARMED && item < ITEM_IDS_MAX
        && (item < ITEM_BOMBCASE || gevrItemPoseFind(item) != NULL)
        && item != ITEM_TRIGGER && item != ITEM_TANKSHELLS;
}

/* the player carries this gun: on its own, in a pair, or through all guns */
static s32 gevrLeftHasGun(s32 item)
{
    InvItem *first = g_CurrentPlayer->ptr_inventory_first_in_cycle;
    InvItem *it = first;

    if (bondinvItemAvailable(item))
    {
        return TRUE;
    }
    while (it)
    {
        if (it->type == INV_ITEM_DUAL
            && (it->type_inv_item.type_dual.weapon_right == item || it->type_inv_item.type_dual.weapon_left == item))
        {
            return TRUE;
        }
        it = it->next;
        if (it == first)
        {
            break;
        }
    }
    return FALSE;
}

s32 gevrLeftPanelAvailable(void)
{
    return g_gevrStereo && g_CurrentPlayer != NULL
        && ((!netIsActive() && getPlayerCount() == 1)
            || (netIsActive() && get_cur_playernum() == netGetLocalSlot() && netActiveDualWield() != NET_DUAL_OFF))
        && g_CurrentPlayer->ptr_hand_weapon_buffer[GUNLEFT] && !gevrSpectating()
        && !g_CurrentPlayer->bonddead;
}

/* Include a queued request before the first lowering-animation tick. */
static s32 gevrHandSelected(s32 hand)
{
    return g_CurrentPlayer->hands[hand].weapon_animation_trigger
        ? g_CurrentPlayer->hands[hand].weapon_next_weapon
        : get_next_weapon_in_cycle_for_hand(hand, 0);
}

s32 gevrWeaponUsesCopies(s32 item)
{
    return (GEVR_ITEM_AS(item) >= ITEM_WPPK && GEVR_ITEM_AS(item) <= ITEM_ROCKETLAUNCH && GEVR_ITEM_AS(item) != ITEM_WATCHLASER)
        || item == ITEM_KNIFE || GEVR_ITEM_AS(item) == ITEM_TASER;
}

/* Mission equipment is a single inventory object, including while a hand
 * is lowering it or has queued it. Plastique uses shared throwable ammo. */
s32 gevrMissionItemClaimed(s32 hand, s32 item)
{
    return item >= ITEM_BOMBCASE && item < ITEM_IDS_MAX && item != ITEM_PLASTIQUE
        && gevrItemPoseFind(item) != NULL
        && (gevrHandSelected(1 - hand) == item || getCurrentPlayerWeaponId(1 - hand) == item);
}

static s32 gevrHandItemAllowed(s32 hand, s32 item)
{
    s32 other = gevrHandSelected(1 - hand);
    if (hand == GUNRIGHT && item == ITEM_UNARMED) return FALSE;
    /* the left hand's empty state is ITEM_UNARMED ("Holstered"); the inventory's "Unarmed"
     * (ITEM_FIST) is the same thing to it (gevrChopHit: both bare; the cycle picks
     * ITEM_UNARMED for the left), so the panel listed the arm twice (user, 2026-10-02) */
    if (hand == GUNLEFT && item == ITEM_FIST) return FALSE;
    if (item == ITEM_TRIGGER && VrGexGuns) return FALSE;   /* GE-X's remote mines detonate themselves (gun.c) */
    /* Either selector can invoke the canonical watch/firing-hand setup. */
    if (GEVR_ITEM_AS(item) == ITEM_WATCHLASER) return TRUE;
    {
        /* Selecting an offhand item exits the watch laser's two-arm setup.
         * Other watch devices retain their original restrictions. */
        extern s32 gevrGexWatchItem(s32 item);

        if (hand == GUNLEFT && item != ITEM_UNARMED && GEVR_ITEM_AS(other) != ITEM_WATCHLASER && gevrGexWatchItem(other)) return FALSE;
    }
    if (hand == GUNLEFT && item != ITEM_UNARMED && !gevrLeftGunOk(item)) return FALSE;
    if (gevrMissionItemClaimed(hand, item)) return FALSE;
    /* Shared throwable ammo already limits consumption. Firearms need two copies. */
    if (item == other && gevrWeaponUsesCopies(item)
        && !bondinvItemAvailableForHand(item, item)) return FALSE;
    if (!netIsActive() || netActiveDualWield() != NET_DUAL_DOUBLES || item == ITEM_UNARMED) return TRUE;
    if (hand == GUNRIGHT && other == ITEM_UNARMED) return TRUE;
    return item == other && bondinvItemAvailableForHand(item, item);
}

s32 gevrWeaponOwned(s32 item) { return gevrLeftHasGun(item); }

/* a grip gesture is picking something up into a hand: it chooses the hand (gevrGripEquip) */
static s32 s_gevrGripGrabbing;

void gevrWeaponPickedUp(s32 item, s32 alreadyOwned)
{
    s32 held, i;
    if (!g_gevrStereo || !g_CurrentPlayer || g_CurrentPlayer->bonddead || alreadyOwned || s_gevrGripGrabbing
        || gevrSpectating() || (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        || GEVR_ITEM_AS(item) < ITEM_WPPK || GEVR_ITEM_AS(item) > ITEM_ROCKETLAUNCH || GEVR_ITEM_AS(item) == ITEM_WATCHLASER
        || !gevrWeaponOwned(item) || !bondwalkItemHasAmmo(item)
        || !gevrHandItemAllowed(GUNRIGHT, item)) return;
    held = gevrHandSelected(GUNRIGHT);
    if (held != ITEM_FIST && held != ITEM_UNARMED) return;
    /* Only the first usable firearm: choosing fists later isn't undone by pickups. */
    for (i = ITEM_WPPK; i <= ITEM_ROCKETLAUNCH; i++)
        if (i != item && GEVR_ITEM_AS(i) != ITEM_WATCHLASER && gevrWeaponOwned(i) && bondwalkItemHasAmmo(i)) return;
    gunRequestHandWeaponChange(GUNRIGHT, item, 1);
}

static s32 gevrWpAddItem(s32 n, s32 hand, s32 item, s32 inv, const char *name)
{
    GevrWpEntry *e;
    s32 right = hand == GUNRIGHT ? item : gevrHandSelected(GUNRIGHT);
    s32 left = hand == GUNLEFT ? item : ITEM_UNARMED;
    if (n >= GEVR_WP_MAX || !gevrHandItemAllowed(hand, item) || gevrWpListed(n, right, left)) return n;
    e = &s_gevrWpList[n];
    e->inv = inv;
    e->right = right;
    e->left = left;
    gevrWpSetName(e, name, NULL, NULL);
    return n + 1;
}

static s32 gevrWeaponBuildList(s32 hand)
{
    s32 i, n = 0;
    s32 count = bondinvCountTotalItemsInInv();
    if (hand == GUNLEFT)
        n = gevrWpAddItem(n, hand, ITEM_UNARMED, -1, "Holstered\n");
    /* Keep watch ordering and names, including mission text overrides. */
    for (i = 0; i < count; i++)
    {
        s32 item = bondinvGetTextbyInvIndex(i);
        n = gevrWpAddItem(n, hand, item, i, (const char *) bondinvGetNameByIndex(i));
    }
    /* Weapons carried only in a native pair still get one distinct entry. */
    for (i = ITEM_FIST; i < ITEM_BOMBCASE; i++)
    {
        if (gevrLeftHasGun(i))
            n = gevrWpAddItem(n, hand, i, -1, (const char *) get_ptr_short_watch_text_for_item(i));
    }
    return n;
}

static s32 gevrWeaponPanelBuild(void) { return gevrWeaponBuildList(GUNRIGHT); }
static s32 gevrWeaponPanelBuildLeft(void) { return gevrWeaponBuildList(GUNLEFT); }

/* A selector release and a tap use exactly the same hand-only request. */
static void gevrWeaponPanelEquip(s32 hand, const GevrWpEntry *e, s32 dir)
{
    gunRequestHandWeaponChange(hand, hand == GUNLEFT ? e->left : e->right, dir);
}

/*
 * A gun with nothing to fire: no rounds in reserve (or in a stored magazine)
 * and none in this hand's own magazine. The cycle tap steps over it (user,
 * 2026-11-05: a tester's N64 habit of tapping to the gun with ammo kept
 * landing on empty guns, which the out-of-ammo switch then left again).
 * Fists, the holster, gadgets and the watch have no ammo type and stay.
 *
 * The reserve is counted here, not only asked of bondwalkItemHasAmmo: that also
 * wants the ROM's WEAPONSTATBITFLAG_HAS_AMMO, which marks what the out-of-ammo
 * switch may pick and leaves out the remote mines, so a full belt of them read
 * as empty and the tap never reached them (tester, test.17 Jungle: mines out of
 * the cycle from the start, Unarmed stuck once the guns ran dry). bondwalkItemHasAmmo
 * still adds the stored magazines and GE-X's mines still out to detonate.
 *
 * This hand's magazine counts for any gun sharing its ammo, not only for its
 * own gun: the switch puts those rounds back in the pool
 * (currentPlayerUnEquipWeaponWrapper) and the next gun loads from it, as on
 * the N64. A KF7 holding all the rifle rounds left the reserve at 0, so the
 * tap stepped over the sniper rifle (#234, Dam: the guards' KF7s and the
 * sniper share rifle ammo). With hand reloading the magazine stays with its
 * own gun (gevrReloadStow), so there it still counts for that gun alone.
 */
static s32 gevrCycleItemEmpty(s32 hand, s32 item)
{
    s32 type, held;
    if (item == ITEM_UNARMED || item == ITEM_FIST || item >= ITEM_BOMBCASE) return FALSE;
    type = get_ammo_type_for_weapon(item);
    if (type == 0 || get_ammo_count_for_weapon(item) > 0 || bondwalkItemHasAmmo(item)) return FALSE;
    if (get_ammo_in_hands_magazine(hand) <= 0) return TRUE;
    held = getCurrentPlayerWeaponId(hand);
    return !(item == held || (get_ammo_type_for_weapon(held) == type && !gevrManualReloadOn(hand)));
}

static void gevrCycleHandWeaponInternal(s32 hand, s32 dir, s32 requireAmmo)
{
    s32 count, current, idx = -1, i;
    if (!g_gevrStereo || !g_CurrentPlayer || (hand != GUNRIGHT && hand != GUNLEFT)
        || gevrSpectating() || g_CurrentPlayer->bonddead
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        || (hand == GUNLEFT && !gevrLeftPanelAvailable())) return;
    if (getPlayerCount() >= 2 && get_scenario() == 2 && bondinvIsAliveWithFlag()) return;
    dir = dir < 0 ? -1 : 1;
    count = gevrWeaponBuildList(hand);
    current = gevrHandSelected(hand);
    for (i = 0; i < count; i++)
    {
        if ((hand == GUNLEFT ? s_gevrWpList[i].left : s_gevrWpList[i].right) == current) idx = i;
    }
    if (idx < 0) idx = dir > 0 ? count - 1 : 0;
    for (i = 1; i <= count; i++)
    {
        s32 next = (idx + dir * i + count) % count;
        s32 item = hand == GUNLEFT ? s_gevrWpList[next].left : s_gevrWpList[next].right;
        if (requireAmmo && (item == ITEM_UNARMED || item == ITEM_FIST || item >= ITEM_BOMBCASE
            || !bondwalkItemHasAmmo(item))) continue;
        if (!requireAmmo && gevrCycleItemEmpty(hand, item)) continue;
        gevrWeaponPanelEquip(hand, &s_gevrWpList[next], dir);
        return;
    }
    if (requireAmmo) gunRequestHandWeaponChange(hand, hand == GUNLEFT ? ITEM_UNARMED : ITEM_FIST, dir);
}

/*
 * The out-of-ammo switch's pick (gevrAutoAdvanceHand) and when it was made.
 * A tap counts from the queued gun, so a habitual tap while the empty gun is
 * still going down stepped past the gun the game had just chosen (user,
 * 2026-11-05: Jungle, PP7 and rifle dry, the launcher's pick skipped to
 * Unarmed). The first cycle tap within AutoSwitchKeepMs keeps the pick
 * instead; 0 turns it off. One tap at most, and only while that pick is
 * still the hand's selection.
 */
static s32 s_gevrAutoPick[2] = { -1, -1 };
static u64 s_gevrAutoPickUs[2];

static s32 gevrKeepAutoPick(s32 hand)
{
    extern int VrAutoSwitchKeepMs;   /* goldeneye-vr.ini AutoSwitchKeepMs */
    s32 pick;
    u64 age;
    if (hand != GUNRIGHT && hand != GUNLEFT) return FALSE;
    pick = s_gevrAutoPick[hand];
    s_gevrAutoPick[hand] = -1;
    if (pick < 0 || VrAutoSwitchKeepMs <= 0 || !g_CurrentPlayer || gevrHandSelected(hand) != pick) return FALSE;
    age = sysGetMicroseconds() - s_gevrAutoPickUs[hand];
    sysLogPrintf(LOG_NOTE, "stereo: %s hand cycle tap %d ms after the out-of-ammo pick %d (%s): %s",
                 hand == GUNLEFT ? "left" : "right", (s32) (age / 1000), pick,
                 getCurrentPlayerWeaponId(hand) == pick ? "raised" : "switching",
                 age < (u64) VrAutoSwitchKeepMs * 1000 ? "kept" : "cycles");
    return age < (u64) VrAutoSwitchKeepMs * 1000;
}

void gevrCycleHandWeapon(s32 hand, s32 dir)
{
    if (gevrKeepAutoPick(hand)) return;
    gevrCycleHandWeaponInternal(hand, dir, FALSE);
}

void gevrAutoAdvanceHand(s32 hand)
{
    s32 item;
    if (!g_gevrStereo || !g_CurrentPlayer || (hand != GUNRIGHT && hand != GUNLEFT)
        || gevrSpectating() || g_CurrentPlayer->bonddead
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        || (hand == GUNLEFT && !gevrLeftPanelAvailable())) return;
    item = getCurrentPlayerWeaponId(hand);
    /* Leaving the tank removes its shells even if its last magazine was loaded. */
    if (hand == GUNRIGHT && item == ITEM_TANKSHELLS && !bondinvItemAvailable(item))
    {
        gevrCycleHandWeaponInternal(hand, 1, TRUE);
        return;
    }
    /* Ignore a hand already switching and check its own magazine and reserve. */
    if (gevrHandSelected(hand) != item
        || get_ammo_type_for_weapon(item) == 0
        || get_ammo_in_hands_magazine(hand) > 0 || get_ammo_in_hands_weapon(hand) > 0) return;
    if (gevrReloadCarriesRounds(hand)) return;   /* those rounds are being inserted, not exhausted */
    {
        extern s32 gevrGexMinesHold(GUNHAND hand);   /* gun.c */
        extern int VrGexGuns;

        if (gevrGexMinesHold(hand))
            return;   /* GE-X's remote mines: the watch detonates them, the hand stays */
        if (hand == GUNRIGHT && item == ITEM_REMOTEMINE && bondinvItemAvailable(ITEM_TRIGGER) && !VrGexGuns)
            gunRequestHandWeaponChange(hand, ITEM_TRIGGER, 1);
        else
            gevrCycleHandWeaponInternal(hand, 1, TRUE);
    }
    {
        s32 pick = gevrHandSelected(hand);
        /* a gun to keep (gevrKeepAutoPick); falling back to bare hands keeps nothing */
        s_gevrAutoPick[hand] = pick != item && pick != ITEM_FIST && pick != ITEM_UNARMED ? pick : -1;
        s_gevrAutoPickUs[hand] = sysGetMicroseconds();
    }
}

/*
 * GEVR PC's grip gestures (its docs/CONTROLS.md, vr450..vr453), each with its
 * own launcher toggle: a fresh grip press with the hand
 *  - at its own hip holsters what that hand holds, and again draws it (vr451),
 *  - at the player's own stuck remote mine, or a proximity mine still arming,
 *    takes it back (vr450.2),
 *  - at a gun on the floor puts that gun in that hand ("Grip to hand", vr451,
 *    off by default: walking over guns already picks them up, user): it is
 *    picked up if the game would, else the one the player carries is used,
 *  - at a door, switch or console uses it as B would (vr450, #90).
 * Anything else aims as before. port/src/input.c reports the press
 * (gevrGripGestureInput) and holds the aim back while it is pending; lv.c
 * ticks this after propsTick, where the props' matrices are this frame's
 * (as gevrHandChopTick). A taken press shows no sight until let go. The
 * other grips keep their jobs first: the off hand's two-handed hold, the gun
 * hand at the watch, and the throwables' wind-up.
 *
 * Zones are in real centimetres. files/gevr_gesture.txt overrides them while
 * tuning: "hipdrop hipside hipahead use pickup mine" (defaults below).
 */
#include "gevr_grip_gesture.h"
#include "gevr_pull.h"

extern int VrGestureGripUse, VrGestureMineGrab;
extern int VrForcePull;   /* force pull (gevr_forcepull.c) */
extern int VrBodySlots;   /* body slots replace the hip holster (gevr_bodyslots.c) */
extern int VrMotionThrowing;
extern s32 gevrIsThrowable(s32 item);   /* port/src/input.c */

enum { GEVR_GT_HIPDROP, GEVR_GT_HIPSIDE, GEVR_GT_HIPAHEAD, GEVR_GT_USE, GEVR_GT_PICKUP, GEVR_GT_MINE, GEVR_GT_COUNT };
static f32 s_gevrGestureTune[GEVR_GT_COUNT] = {
    40.0f,   /* the hand at least this far below the eye */
    12.0f,   /* and this far out to its own side */
    20.0f,   /* and no further ahead of the eye than this */
    15.0f,   /* use: the hand this close to the door or switch */
    25.0f,   /* pickup: to the thing on the floor */
    20.0f,   /* mine: to the mine */
};
#define GEVR_GESTURE_FINGERS_CM 6.0f   /* the touch point: ahead of the grip, at the fingers */
#define GEVR_GRIP_B_REACH_CM 50.0f     /* grip use: the hand this near to what B would use */

static s32 s_gevrGripGesture[2];   /* per controller: 0 idle, 1 a press to decide, 2 taken until let go, 3 aims */
static s32 s_gevrGripPendAge[2];
#define GEVR_GRIP_PEND_POLLS 30   /* pad reads, about half a second */

void gevrGripGestureInput(s32 ctrl, s32 pressed, s32 held)
{
    extern void gevrPullGripInput(s32 ctrl, s32 held);   /* gevr_forcepull.c: the grip catches a pull */

    if (ctrl < 0 || ctrl > 1)
    {
        return;
    }
    gevrPullGripInput(ctrl, held);
    if (!held)
    {
        extern void gevrBodySlotGripLetGo(int ctrl);   /* gevr_bodyslots.c */
        extern void gevrPullGripLetGo(s32 ctrl);       /* gevr_forcepull.c: a lock ends, a held thing is thrown */

        s_gevrGripGesture[ctrl] = 0;
        gevrPullGripLetGo(ctrl);
        gevrHordeHoldInput(ctrl+1,0,0,NULL,0);
        gevrBodySlotGripLetGo(ctrl);
        return;
    }
    if (pressed)
    {
        /* grabbing within reach is always on (the Grip hand and hip Holster toggles went in test.22) */
        s_gevrGripGesture[ctrl] = 1;
        s_gevrGripPendAge[ctrl] = 0;
        sysLogPrintf(LOG_NOTE, "stereo: grip (%s) pressed", ctrl ? "gun hand" : "off hand");
    }
    /* The pad is read every retrace, the game ticks once a game frame: in a
     * busy room three or four retraces (user: three polls let the gate switch's
     * and the floor AK's presses aim before any tick saw them). The next tick
     * always decides first; the limit only covers a tick that never comes. */
    else if (s_gevrGripGesture[ctrl] == 1 && ++s_gevrGripPendAge[ctrl] > GEVR_GRIP_PEND_POLLS)
    {
        s_gevrGripGesture[ctrl] = 3;   /* no tick decided it (paused, a menu): it aims */
        sysLogPrintf(LOG_NOTE, "stereo: grip (%s): no game tick took the press, it aims", ctrl ? "gun hand" : "off hand");
    }
}

s32 gevrGripGestureTaken(s32 ctrl)
{
    return ctrl >= 0 && ctrl < 2 && (s_gevrGripGesture[ctrl] == 1 || s_gevrGripGesture[ctrl] == 2);
}

static void gevrGestureTuneRead(void)
{
    static u32 s_read;
    FILE *f;
    f32 v[GEVR_GT_COUNT];
    s32 i;

    if ((s_read++ % 120) != 0)
    {
        return;
    }
    f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_gesture.txt", "r");
    if (f == NULL)
    {
        return;
    }
    if (fscanf(f, "%f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == GEVR_GT_COUNT)
    {
        for (i = 0; i < GEVR_GT_COUNT; i++)
        {
            if (s_gevrGestureTune[i] != v[i])
            {
                s_gevrGestureTune[i] = v[i];
                sysLogPrintf(LOG_NOTE, "stereo: gesture zones hip %.0f/%.0f/%.0f, use %.0f, pickup %.0f, mine %.0f cm",
                             v[0], v[1], v[2], v[3], v[4], v[5]);
                break;
            }
        }
        for (i = 0; i < GEVR_GT_COUNT; i++)
        {
            s_gevrGestureTune[i] = v[i];
        }
    }
    fclose(f);
}

/*
 * Where a hand is on the body, in centimetres: how far below the eye, how far
 * out to its own side (the gun hand's right, the off hand's left, mirrored
 * left-handed; negative across the middle) and how far ahead, in the room's
 * level frame turned to the head's heading (the view's own axes pitch with
 * the head). at is the grip in view space, the eye at its origin.
 */
static s32 gevrHandOnBody(s32 ctrl, const f32 at[3], f32 *dropOut, f32 *sideOut, f32 *aheadOut)
{
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    struct coord3d hand, fwd, right;
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 len, side;

    if (cm < 1e-6f || v2w == NULL)
    {
        return FALSE;
    }
    hand.x = at[0]; hand.y = at[1]; hand.z = at[2];
    fwd.x = 0.0f; fwd.y = 0.0f; fwd.z = -1.0f;
    right.x = 1.0f; right.y = 0.0f; right.z = 0.0f;
    mtx4RotateVecInPlace(v2w, &hand);
    mtx4RotateVecInPlace(v2w, &fwd);
    mtx4RotateVecInPlace(v2w, &right);
    len = sqrtf(fwd.x * fwd.x + fwd.z * fwd.z);
    if (len < 1e-3f)
    {
        return FALSE;   /* looking straight up or down: no heading */
    }
    fwd.x /= len;
    fwd.z /= len;
    /* the view's right, levelled */
    len = sqrtf(right.x * right.x + right.z * right.z);
    if (len < 1e-3f)
    {
        return FALSE;
    }
    right.x /= len;
    right.z /= len;
    side = (hand.x * right.x + hand.z * right.z) / cm;
    /* the gun hand's side is the right, the off hand's the left (mirrored left-handed) */
    if ((ctrl == 0) != (VrLeftHandedMode != 0))
    {
        side = -side;
    }
    *dropOut = -hand.y / cm;
    *sideOut = side;
    *aheadOut = (hand.x * fwd.x + hand.z * fwd.z) / cm;
    return TRUE;
}

/* a gun just picked up goes into the hand that took it, where the rules allow */
static void gevrGripEquip(s32 hand, s32 item)
{
    if (!((GEVR_ITEM_AS(item) >= ITEM_WPPK && GEVR_ITEM_AS(item) <= ITEM_ROCKETLAUNCH && GEVR_ITEM_AS(item) != ITEM_WATCHLASER) || item == ITEM_KNIFE)
        || !gevrLeftHasGun(item))
    {
        return;
    }
    if (hand == GUNLEFT && (!gevrLeftPanelAvailable() || !gevrHandItemAllowed(GUNLEFT, item)))
    {
        hand = GUNRIGHT;
    }
    if (gevrHandItemAllowed(hand, item))
    {
        gunRequestHandWeaponChange(hand, item, 1);
    }
}

/* Grip axes use scaled camera coordinates; shop pads use world coordinates. */
static s32 gevrHordeGripWorld(const f32 p[3], coord3d *world)
{
    Mtxf *v2w=currentPlayerGetViewToWorldMtxf();
    if (!v2w || D_800364CC<=1e-6f) return FALSE;
    for (s32 i=0;i<3;i++) world->f[i]=p[i]/D_800364CC;
    mtx4TransformVecInPlace(v2w,world);
    return TRUE;
}

s32 gevrPullHandFree(s32 ctrl);
extern s32 gevrPullGrab(s32 ctrl, PropRecord *prop);   /* gevr_forcepull.c */

static s32 gevrGripGestureTry(s32 ctrl)
{
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);
    static const char *names[] = { "(none)", "mine back", "to hand", "use", "force pull" };
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 at[3], right[3], up[3], back[3], p[3];
    PropRecord *prop;
    s32 done = -1;
    s32 item;
    s32 i;
    extern s32 gevrGexClaimsOffHand(void);

    {
        extern s32 gevrPullClaimsPress(s32 ctrl);   /* gevr_forcepull.c: the catch of a pull */

        if (gevrPullClaimsPress(ctrl))
        {
            sysLogPrintf(LOG_NOTE, "stereo: grip try (%s): the force pull's catch", ctrl ? "gun hand" : "off hand");
            return TRUE;
        }
    }
    if (ctrl == gevrReloadSupportGun() && gevrGexClaimsOffHand())
    {
        return FALSE;   /* a GoldenEye X magazine: held, or taken at the belt (gevrHandReloadTick) */
    }
    if (gevrReloadBeltHover(ctrl)) return gevrReloadGrabBelt(ctrl);
    if (!g_gevrStereo || g_CurrentPlayer == NULL || g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state != 0 || g_CurrentPlayer->mpmenuon
        || g_PlayerIsInTank == 1 || gevrSpectating() || gevrCoopLocalDowned()
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()) || cm < 1e-6f)
    {
        sysLogPrintf(LOG_NOTE, "stereo: grip try (%s): not in play", ctrl ? "gun hand" : "off hand");
        return FALSE;
    }
    /* the grips' own jobs first */
    if ((ctrl == gevrStereoTwoHandSupportCtrl() && gevrStereoTwoHandGrip()) || (ctrl == 1 && gevrStereoWatchGrip()))
    {
        sysLogPrintf(LOG_NOTE, "stereo: grip try (%s): two-handed hold or watch", ctrl ? "gun hand" : "off hand");
        return FALSE;
    }
    {
        /* a body slot (gevr_bodyslots.c) before the throw and the hip holster:
         * it holds back a throwable's wind-up itself */
        extern int gevrBodySlotGrip(int ctrl);

        if (gevrBodySlotGrip(ctrl))
        {
            return TRUE;
        }
    }
    item = getCurrentPlayerWeaponId(hand);
    if (VrMotionThrowing && gevrIsThrowable(item))
    {
        sysLogPrintf(LOG_NOTE, "stereo: grip try (%s): throwable %d", ctrl ? "gun hand" : "off hand", item);
        return FALSE;   /* the grip winds up a throw */
    }
    if (!gevrGripAxesRaw(ctrl, at, right, up, back))
    {
        sysLogPrintf(LOG_NOTE, "stereo: grip try (%s): hand not tracked", ctrl ? "gun hand" : "off hand");
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        p[i] = at[i] - back[i] * GEVR_GESTURE_FINGERS_CM * cm;
    }
    {
        coord3d world;
        if (gevrDamBoatTryHand(p) || (gevrHordeGripWorld(p,&world) && gevrHordeOnGrip(ctrl,world.f)))
        {
            return TRUE;
        }
    }
    {
        /* tuning, one line a press: where the hand is and what is nearest it */
        extern PropRecord *gevrHandNearestAny(const f32 p[3], f32 *distOut);
        extern s32 g_gevrHandNearestScanned, g_gevrHandNearestBoxed;
        f32 drop = 0.0f, side = 0.0f, ahead = 0.0f, any = 0.0f;
        PropRecord *nearest = gevrHandNearestAny(p, &any);
        ObjectRecord *o = nearest == NULL ? NULL : nearest->type == PROP_TYPE_DOOR ? (ObjectRecord *) nearest->door : nearest->obj;

        gevrHandOnBody(ctrl, at, &drop, &side, &ahead);
        sysLogPrintf(LOG_NOTE, "stereo: grip try (%s) item %d: hand %.0f below, %.0f out, %.0f ahead; %d props, %d boxed; nearest type %d obj %d %.0f cm, flags 0x%x 0x%x rt 0x%x",
                     ctrl ? "gun hand" : "off hand", item, drop, side, ahead, g_gevrHandNearestScanned, g_gevrHandNearestBoxed,
                     nearest ? nearest->type : -1, o ? o->type : -1, nearest ? any / cm : -1.0f,
                     o ? o->flags : 0, o ? o->flags2 : 0, o ? o->runtime_bitflags : 0);
    }

    if (VrGestureMineGrab && (!netIsActive() || (gevrCoopActive() && gevrCoopIsHost()))
             && (prop = gevrHandFindProp(p, s_gevrGestureTune[GEVR_GT_MINE] * cm, GEVR_HAND_MINE)) != NULL)
    {
        s_gevrGripGrabbing = TRUE;
        if (gevrHandPickup(prop, TRUE))
        {
            done = 1;
        }
        s_gevrGripGrabbing = FALSE;
    }
    if (done < 0
        && (prop = gevrHandFindProp(p, s_gevrGestureTune[GEVR_GT_PICKUP] * cm, GEVR_HAND_PICKUP)) != NULL)
    {
        s32 got = prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL ? prop->weapon->weaponnum : -1;

        s_gevrGripGrabbing = TRUE;
        if (gevrHandPickup(prop, FALSE))
        {
            done = 2;
            gevrGripEquip(hand, got);
        }
        else if (got >= 0 && gevrLeftHasGun(got))
        {
            /* the game leaves it (full ammo, the pair already carried), as walking
             * over it does; the hand still takes the gun the player carries */
            sysLogPrintf(LOG_NOTE, "stereo: grip pickup: item %d left on the floor (nothing to gain), carried one to hand", got);
            gevrGripEquip(hand, got);
            done = 2;
        }
        else if (gevrPullHandFree(ctrl) && gevrPullGrab(ctrl, prop))
        {
            /* a live grenade, or something the game won't take: held (gevr_forcepull.c) */
            done = 2;
        }
        else
        {
            sysLogPrintf(LOG_NOTE, "stereo: grip pickup: %s %d refused by the game's pickup rules",
                         got >= 0 ? "item" : "object type", got >= 0 ? got : (s32) prop->obj->type);
        }
        s_gevrGripGrabbing = FALSE;
    }
    if (done < 0 && (VrGestureGripUse || gevrHandReloadGripUse())
        && (prop = gevrHandFindProp(p, s_gevrGestureTune[GEVR_GT_USE] * cm, GEVR_HAND_USE)) != NULL
        && gevrHandInteract(prop))
    {
        done = 3;
    }
    if (done < 0 && (VrGestureGripUse || gevrHandReloadGripUse()))
    {
        /*
         * What B would use here (in reach and in front, propFindForInteract),
         * with the hand reaching toward it: GEVR PC's grip uses a door in
         * range with the same squeeze. The Dam's gates didn't answer a
         * touch (user); within GEVR_GRIP_B_REACH_CM of the hand they do.
         */
        extern PropRecord *propFindForInteract(void);
        extern f32 gevrHandPropDistance(PropRecord *prop, const f32 p[3]);
        PropRecord *target = propFindForInteract();
        f32 tdist = gevrHandPropDistance(target, p) / cm;

        if (target != NULL)
        {
            sysLogPrintf(LOG_NOTE, "stereo: grip (%s): B would use prop type %d, %.0f cm from the hand",
                         ctrl ? "gun hand" : "off hand", target->type, tdist);
        }
        if (target != NULL && (target->type == PROP_TYPE_DOOR || target->type == PROP_TYPE_OBJ)
            && tdist <= GEVR_GRIP_B_REACH_CM && gevrHandInteract(target))
        {
            done = 3;
        }
    }

    if (done < 0 && VrForcePull)
    {
        /* last: an empty hand pointed at something out of reach (gevr_forcepull.c) */
        extern s32 gevrPullTry(s32 ctrl);

        if (gevrPullTry(ctrl))
        {
            done = 4;
        }
    }
    if (done < 0)
    {
        /* tuning: a grip that took nothing, with something near the hand */
        extern f32 g_gevrHandFindDist;
        f32 near = 0.0f;
        s32 what = -1;

        if (gevrHandFindProp(p, 60.0f * cm, GEVR_HAND_PICKUP) != NULL)
        {
            near = g_gevrHandFindDist / cm;
            what = GEVR_HAND_PICKUP;
        }
        else if (gevrHandFindProp(p, 60.0f * cm, GEVR_HAND_USE) != NULL)
        {
            near = g_gevrHandFindDist / cm;
            what = GEVR_HAND_USE;
        }
        if (what >= 0)
        {
            sysLogPrintf(LOG_NOTE, "stereo: grip (%s) took nothing: nearest %s %.0f cm away (reach %.0f)",
                         ctrl ? "gun hand" : "off hand", what == GEVR_HAND_PICKUP ? "pickup" : "door/switch", near,
                         s_gevrGestureTune[what == GEVR_HAND_PICKUP ? GEVR_GT_PICKUP : GEVR_GT_USE]);
        }
        else
        {
            extern PropRecord *gevrHandNearestAny(const f32 p[3], f32 *distOut);
            f32 any;
            PropRecord *nearest = gevrHandNearestAny(p, &any);

            /* nothing the grip could take: what is there, and why it was skipped */
            if (nearest != NULL && any < 60.0f * cm)
            {
                ObjectRecord *o = nearest->type == PROP_TYPE_DOOR ? (ObjectRecord *) nearest->door : nearest->obj;

                sysLogPrintf(LOG_NOTE, "stereo: grip (%s) took nothing: nearest prop type %d obj %d %.0f cm, flags 0x%x 0x%x rt 0x%x",
                             ctrl ? "gun hand" : "off hand", nearest->type, o->type, any / cm,
                             o->flags, o->flags2, o->runtime_bitflags);
            }
        }
        return FALSE;
    }
    sysLogPrintf(LOG_NOTE, "stereo: grip gesture %s (%s)", names[done], ctrl ? "gun hand" : "off hand");
    if (vr_haptics_ready())
    {
        trigger_haptic_vibration_c(ctrl, 0.6f, 0.06f);
    }
    return TRUE;
}

void gevrGripGestureTick(void)
{
    s32 ctrl;

    gevrGestureTuneRead();
    gevrHordeHoldInput(0,0,s_gevrHordeBHeld,NULL,g_ClockTimer>0?(unsigned)g_ClockTimer:0);
    {
        extern void gevrBodySlotsTick(void);   /* gevr_bodyslots.c: which slot each hand is in */

        gevrBodySlotsTick();
    }
    if (!netIsActive() || get_cur_playernum() == netGetLocalSlot())
    {
        extern void gevrPullTick(void);   /* gevr_forcepull.c: targets and flights */

        gevrPullTick();
    }
    for (ctrl = 0; ctrl < 2; ctrl++)
    {
        if (s_gevrGripGesture[ctrl] == 1)
        {
            s_gevrGripGesture[ctrl] = gevrGripGestureTry(ctrl) ? 2 : 3;
        }
        else if (s_gevrGripGesture[ctrl] == 2)
        {
            f32 at[3],right[3],up[3],back[3],p[3];
            f32 cm=GEVR_UNITS_PER_METRE*D_800364CC/100.0f;
            if (gevrGripAxesRaw(ctrl,at,right,up,back)) {
                for (s32 i=0;i<3;i++) p[i]=at[i]-back[i]*GEVR_GESTURE_FINGERS_CM*cm;
                coord3d world;
                if (gevrHordeGripWorld(p,&world))
                    gevrHordeHoldInput(ctrl+1,0,1,world.f,g_ClockTimer>0?(unsigned)g_ClockTimer:0);
                else gevrHordeHoldInput(ctrl+1,0,0,NULL,0);
            } else gevrHordeHoldInput(ctrl+1,0,0,NULL,0);
        }
    }
}

/*
 * Force pull's view of the hands (gevr_forcepull.c), with the grip gestures'
 * own rules: in play as gevrGripGestureTry has it, a hand free when it holds
 * nothing and no grip job claims it, its touch point and pointing ray.
 */
s32 gevrPullInPlay(void)
{
    extern int vr_mr_active(void);
extern int vr_mr_room_bond_active(void);
    extern int vr_mr_wants_third_person(void);
    return g_gevrStereo && !vr_mr_wants_third_person() && g_CurrentPlayer != NULL && !g_CurrentPlayer->bonddead
        && g_CurrentPlayer->watch_animation_state == 0 && !g_CurrentPlayer->mpmenuon
        && g_PlayerIsInTank != 1 && !gevrSpectating() && !gevrCoopLocalDowned()
        && !(netIsActive() && get_cur_playernum() != netGetLocalSlot());
}

/* an empty hand for the pull and a held item: nothing in it, bare fists, or a watch item
 * (the watch laser and the rest fire from the watch: the gun hand is free, user). The
 * rifle butt (gevrStereoHandClub) is a held rifle: it pulls nothing (user). */
static s32 gevrPullItemEmpty(s32 item)
{
    extern int gevrRomButtMelee(void);

    if (item == ITEM_FIST)
    {
        return g_CurrentPlayer == NULL || g_CurrentPlayer->cur_item_weapon_getname != gevrRomButtMelee();
    }
    return item == ITEM_UNARMED || gevrStereoWatchItem(item);
}

s32 gevrPullHandFree(s32 ctrl)
{
    extern s32 gevrGexClaimsOffHand(void);
    extern int gevrBodySlotHoldsGrip(int ctrl);
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;

    if (ctrl < 0 || ctrl > 1 || !gevrPullItemEmpty(gevrHandSelected(hand)) || !gevrPullItemEmpty(getCurrentPlayerWeaponId(hand)))
    {
        return FALSE;
    }
    if ((ctrl == gevrStereoTwoHandSupportCtrl() && gevrStereoTwoHandGrip()) || (ctrl == 1 && gevrStereoWatchGrip())
        || (ctrl == gevrReloadSupportGun() && gevrGexClaimsOffHand()) || gevrReloadBeltHover(ctrl) || gevrBodySlotHoldsGrip(ctrl))
    {
        return FALSE;
    }
    return TRUE;
}

s32 gevrPullHandRay(s32 ctrl, f32 p[3], f32 f[3])
{
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 at[3], right[3], up[3], back[3];
    s32 i;

    if (cm < 1e-6f || !gevrGripAxesRaw(ctrl, at, right, up, back))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        p[i] = at[i] - back[i] * GEVR_GESTURE_FINGERS_CM * cm;
        f[i] = -back[i];   /* where a held gun's barrel would point */
    }
    return TRUE;
}

/* collected as Grip to hand collects (the walk-over auto-equip held back: the pull picks the hand) */
s32 gevrPullCollect(PropRecord *prop)
{
    s32 got;

    s_gevrGripGrabbing = TRUE;
    got = gevrHandPickup(prop, FALSE);
    s_gevrGripGrabbing = FALSE;
    return got;
}

/*
 * A caught gun to a hand (docs/force-pull.md "Which hand"): the pulling hand
 * if the rules let it hold it, else the gun hand if empty, else none (it
 * stays in the inventory). Switched at once: no lowering or raising
 * (gunfire.c g_gevrSwitchInstant). Returns the hand, or -1.
 */
s32 gevrPullEquip(s32 ctrl, s32 item)
{
    extern s32 g_gevrSwitchInstant[2];
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    s32 pulling, chosen;

    if (!((GEVR_ITEM_AS(item) >= ITEM_WPPK && GEVR_ITEM_AS(item) <= ITEM_ROCKETLAUNCH && GEVR_ITEM_AS(item) != ITEM_WATCHLASER) || item == ITEM_KNIFE)
        || !gevrLeftHasGun(item))
    {
        return -1;
    }
    pulling = gevrHandItemAllowed(hand, item) && (hand != GUNLEFT || gevrLeftPanelAvailable());
    chosen = gevrPullChooseHand(hand == GUNRIGHT ? 0 : 1, pulling,
                                gevrPullItemEmpty(gevrHandSelected(GUNRIGHT)), gevrHandItemAllowed(GUNRIGHT, item));
    if (chosen < 0)
    {
        return -1;
    }
    hand = chosen == 0 ? GUNRIGHT : GUNLEFT;
    g_gevrSwitchInstant[hand] = 1;
    gunRequestHandWeaponChange(hand, item, 1);
    return hand;
}

/*
 * Hand reload (launcher "Hand reload", VrManualReloading), GEVR PC vr453's
 * reload gesture: guns no longer reload themselves when the magazine runs
 * dry (gunfire.c) and B/Y no longer reload (lv.c). Instead
 *  - a magazine-fed gun (the SMGs and rifles, the sniper rifle) reloads when
 *    the off hand grips at its magazine and pulls it down: Perfect Dark VR's
 *    Falcon 2 reload (bondgun.c vrReloadZone, vrEjectMag) as one pull, its
 *    zone a point under the gun in the gun hand's frame;
 *  - any other gun (pistols, revolvers, the shotguns, the launchers), or
 *    either gun while dual-wielding, reloads when its hand sweeps across the
 *    chest to the other side (GEVR PC's "chest cross").
 *  - every gun, including GE-X, can reload one-handed by entering the
 *    fitted belt zone after leaving its boundary by more than 5 cm.
 * Standard guns start the game's own reload, as B did; GE-X magazine-fed
 * guns load at the belt immediately, retaining their rounds (below).
 * Throwables, knives and gadgets keep the game's own reload.
 * files/gevr_reload.txt overrides the zones while tuning:
 * "magradius pull crossside crossahead seat beltradius", centimetres.
 * Where the magazine and the belt are is the player's, set with Gun fit's
 * reload mode (VrReloadGrab, VrReloadBelt).
 */
enum { GEVR_RT_MAGRADIUS, GEVR_RT_PULL, GEVR_RT_CROSSSIDE, GEVR_RT_CROSSAHEAD,
       GEVR_RT_SEAT, GEVR_RT_BELTRADIUS, GEVR_RT_COUNT };
static f32 s_gevrReloadTune[GEVR_RT_COUNT] = {
    10.0f,   /* the off hand within this of the magazine (VrReloadGrab) to take hold */
    8.0f,    /* and pulled this far down the gun to reload */
    10.0f,   /* the chest cross: this far over the middle to the other side */
    35.0f,   /* no further ahead of the eye than this (aiming across is further out) */
    6.0f,    /* GoldenEye X: a magazine within this of the magazine well seats */
    18.0f,   /* a hand within this of the belt (VrReloadBelt) is at it */
};
#define GEVR_RELOAD_BELT_EXIT_CM 5.0f   /* extra distance to rearm, beyond the fitted radius */
extern float VrReloadGrab[2][3], VrReloadBelt[3], VrGexHeldMag[3];   /* vr_settings_defaults.c: Gun fit's reload mode */
extern float VrBeanReloadGrab[3];   /* and Bean's models' grab */

extern int VrManualReloading;
/* Hand reload needs magazines to take out (user): GoldenEye X's, whose reloads
 * are its magazines and hands; with GE-X off Bean's, cut from its guns
 * (gevr_beanmag.h; user, 2026-11-18); and GoldenEye's own, from the cartridge's
 * lists (gevr_n64mag.h; owner, 2026-11-21: "also original mode guns"). A ROM
 * hack's own guns under GoldenEye's names have none: there the setting is kept
 * and the game reloads itself, as it did. */
extern int gevrBeanIsEnabled(void);
extern s32 gevrBeanMagHeld(s32 hand);   /* gun.c: the hand's Bean gun has a magazine to take out */
extern s32 gevrBeanMagPoints(f32 centre[3], f32 well[3], f32 held[3]);
extern int vr_mr_active(void);
extern int vr_mr_wants_third_person(void);
extern int vr_mr_room_bond_active(void);
#define gevrReloadModelsOn() (VrGexGuns || gevrBeanIsEnabled() || gevrRomRetailArt())
#define gevrHandReloadEnabled() (VrManualReloading && !vr_mr_wants_third_person() && gevrReloadModelsOn())

static s32 gevrReloadGun(s32 item)
{
    return GEVR_ITEM_AS(item) >= ITEM_WPPK && GEVR_ITEM_AS(item) <= ITEM_ROCKETLAUNCH && GEVR_ITEM_AS(item) != ITEM_WATCHLASER && GEVR_ITEM_AS(item) != ITEM_LASER;
}

/* By its item: reloaded by hand, so never by itself. Every gun is, with either
 * model set (user, 2026-11-18: "the reload that happens automatically when you
 * run out of ammo should be off when gesture reloading is on, just like Gex ...
 * it should force gestures"). A gun whose model has no magazine to take (Bean's
 * sniper rifle and Golden Gun, or one whose mesh could not be cut) reloads by
 * the belt's touch or the chest cross, the game's own reload from a gesture. */
static s32 gevrReloadItemByHand(s32 item)
{
    return gevrReloadGun(item) && gevrReloadModelsOn();
}

/* The free controller follows the weapon slot, independently of handedness. */
s32 gevrReloadSupportGun(void)
{
    if (g_CurrentPlayer != NULL)
    {
        const s32 right = getCurrentPlayerWeaponId(GUNRIGHT);
        const s32 left = getCurrentPlayerWeaponId(GUNLEFT);
        if ((right == ITEM_UNARMED || right == ITEM_FIST) && left != ITEM_UNARMED && left != ITEM_FIST)
            return GUNLEFT;
        if (gevrReloadGun(left) && !gevrReloadGun(right)) return GUNLEFT;
    }
    return GUNRIGHT;
}

/* the weapon wheel's rifles (gevrWeaponCategory) and the sniper rifle */
static s32 gevrReloadMagazineFed(s32 item)
{
    switch (item)
    {
        case ITEM_SKORPION: case ITEM_AK47: case ITEM_UZI: case ITEM_MP5K:
        case ITEM_MP5KSIL: case ITEM_SPECTRE: case ITEM_M16: case ITEM_FNP90:
        case ITEM_SNIPERRIFLE:
            return TRUE;
        default:
            return FALSE;
    }
}

/* hand reload is on for the local player, whatever is in the hands */
static s32 gevrHandReloadBase(void)
{
    return g_gevrStereo && gevrHandReloadEnabled() && g_CurrentPlayer != NULL
        && (!netIsActive() || get_cur_playernum() == netGetLocalSlot());
}

/* gevr_ghost.c: a ghost run notes how the player reloaded, by hand or with the button */
s32 gevrHandReloadOn(void)
{
    return gevrHandReloadEnabled();
}

/* gunfire.c and lv.c: the local player reloads by hand. With Bean's models
 * that is while a gun is out. */
s32 gevrHandReloadActive(void)
{
    return gevrHandReloadBase()
        && (VrGexGuns || gevrReloadItemByHand(getCurrentPlayerWeaponId(GUNRIGHT))
            || gevrReloadItemByHand(getCurrentPlayerWeaponId(GUNLEFT)));
}

/* Grip use (doors, switches, the Dam boat): on while hand reload is on, with any
 * model set and whatever is in hand, as the settings show it (gevr_settings.c
 * forcedGripUse; owner, 2026-11-23: "we need to require grip use if you're
 * using hand reload"). It was only while a gun that reloads by hand was out. */
s32 gevrHandReloadGripUse(void)
{
    return gevrHandReloadBase();
}

s32 gevrManualReloadOn(s32 hand)
{
    return gevrHandReloadBase() && gevrReloadItemByHand(getCurrentPlayerWeaponId(hand));
}

/* lv.c: B or Y is the hand reload's (a magazine drops out, gevrGexDropMagazine),
 * not the game's reload. With GoldenEye X that is every item, as it was; with
 * Bean's models only the guns that reload by hand. */
s32 gevrReloadButtonDrops(s32 hand)
{
    return gevrHandReloadActive() && (VrGexGuns || gevrManualReloadOn(hand));
}

static void gevrReloadTuneRead(void)
{
    static u32 s_read;
    FILE *f;
    f32 v[GEVR_RT_COUNT];
    s32 i;

    if ((s_read++ % 120) != 0)
    {
        return;
    }
    f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_reload.txt", "r");
    if (f == NULL)
    {
        return;
    }
    if (fscanf(f, "%f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == GEVR_RT_COUNT
        && memcmp(v, s_gevrReloadTune, sizeof(v)) != 0)
    {
        memcpy(s_gevrReloadTune, v, sizeof(v));
        sysLogPrintf(LOG_NOTE, "stereo: reload zones magazine r %.0f pull %.0f, cross %.0f ahead %.0f, seat %.0f, belt r %.0f cm",
                     v[0], v[1], v[2], v[3], v[4], v[5]);
    }
    fclose(f);
}

static void gevrHandReloadFire(s32 hand, const char *how)
{
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);

    if (get_ammo_in_hands_weapon(hand) <= 0)
    {
        return;   /* nothing to load: no click, no animation */
    }
    attempt_reload_item_in_hand(hand);
    sysLogPrintf(LOG_NOTE, "stereo: hand reload, %s (%s gun)", how, hand == GUNRIGHT ? "right" : "left");
    if (vr_haptics_ready())
    {
        trigger_haptic_vibration_c(0, 0.5f, 0.05f);
        trigger_haptic_vibration_c(1, 0.5f, 0.05f);
    }
}

static s32 s_gevrMagGrab;     /* 0 free, 1 holding the magazine, 2 reloaded until let go */

/*
 * GoldenEye X guns reloaded by hand (user): no timed reload at all, so
 * the reload takes as long as the hands do. Per gun hand its magazine is
 *  - in the gun;
 *  - gripped: the off hand has hold of it, still in (a single gun);
 *  - in the hand: out, in the off hand - pulled out, or a fresh one taken
 *    at the belt (Perfect Dark VR's belt grab, bondgun.c VrGrabMagBelt).
 *    Brought to the magazine well it seats and the gun is loaded at once;
 *    let go, it drops;
 *  - out: the gun is empty and dry-fires.
 * A magazine keeps its rounds (user: an empty one put back left the gun
 * loaded): pulled out and put back, the gun has the rounds it had; let go,
 * its rounds go back to the reserve, so none are lost; one from the belt
 * is filled from the reserve. The grip that seats a magazine is spent:
 * the two-handed hold waits for it to be let go (user: the off hand took
 * the rifle right after the reload).
 * B (the right gun) or Y (the left) drops a magazine out too, where the
 * game would have reloaded (lv.c; user: either way, as you like), and
 * dual-wielding, an empty gun brought to the belt takes a fresh one.
 * gun.c draws it: no animation, the magazine where it is, GE-X's left hand
 * on the player's own while it holds one.
 */
enum { GEVR_GEXMAG_IN, GEVR_GEXMAG_GRIPPED, GEVR_GEXMAG_INHAND, GEVR_GEXMAG_OUT };
static s32 s_gevrGexMag[2];          /* per gun hand */
static s32 s_gevrGexSeatArmed;       /* the magazine in the hand has been away from the well */
static s32 s_gevrGexHeldRounds = -1; /* the rounds in the held magazine; -1 a fresh one */
static s32 s_gevrGexHeldGun = GUNRIGHT;

/* gun.c: a speedloader shows one round per round it carries */
s32 gevrGexHeldRoundCount(void)
{
    return s_gevrGexHeldRounds;
}
static s32 s_gevrGexHeldAmmoType;
static s32 s_gevrGexMagItem[2] = {-1,-1};
static s32 s_gevrGexGripSpent;       /* the off hand's grip seated a magazine: held until let go */
static s32 s_gevrReloadSeatTicks;
static f32 s_gevrReloadSeatAt[3];
static s32 s_gevrGexSeatedTicks[2];  /* the label's "in" after a magazine seats (gevrReloadLabel) */

extern void sub_GAME_7F0649D8(enum GUNHAND hand);   /* gunfire.c: the reload's ammo move */
extern void currentPlayerCreateRocket(GUNHAND hand); /* gun.c: the launcher's loaded rocket */

/* a Bean gun with a magazine to take out, reloaded by hand (gun.c gevrBeanMagDraw) */
static s32 gevrBeanByHand(s32 hand)
{
    return gevrManualReloadOn(hand) && gevrBeanMagHeld(hand);
}

/* a GoldenEye X magazine-fed gun, or such a Bean gun, reloaded by hand */
static s32 gevrGexByHand(s32 hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    if (def == NULL) return gevrBeanByHand(hand);
    return gevrManualReloadOn(hand) && gevrGexHasAmmo(def)
        && def->item == getCurrentPlayerWeaponId(hand);
}

/* what the gun in the hand loads: a round at a time (GE-X's shotguns, launchers,
 * revolver), a magazine, and a magazine that comes out upwards (the RC-P90) */
extern s32 gevrBeanMagKind(s32 hand);   /* gun.c: 1 a loose round, 2 gone once fired, 4 never pulled */

static s32 gevrReloadSingleRound(s32 hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    return def != NULL ? def->singleRound : (gevrBeanMagKind(hand) & 1) != 0;
}

static s32 gevrReloadHasMagazine(s32 hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    return def != NULL ? gevrGexHasMagazine(def) : gevrBeanMagHeld(hand) && !(gevrBeanMagKind(hand) & 1);
}

/* the rounds one grip at the belt takes for a round-at-a-time gun: GoldenEye X's
 * one or a speedloader's (gevrGexPickupRounds), a Bean gun's one shell */
static s32 gevrReloadPickup(s32 hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    const s32 item = getCurrentPlayerWeaponId(hand);
    WeaponStats *st = get_ptr_item_statistics(item);
    const s32 loaded = g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine + s_gevrRack[hand].pending;
    const s32 spare = g_CurrentPlayer->ammoheldarr[st->AmmoType];

    if (def != NULL) return gevrGexPickupRounds(def, loaded, st->MagSize, spare);
    return gevrReloadSingleRound(hand) && loaded < st->MagSize && spare > 0 ? 1 : 0;
}

static s32 gevrReloadPullsUp(s32 hand)
{
    extern s32 gevrBeanMagPullsUp(s32 hand);   /* gun.c */
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    return def != NULL ? def->pullUp : gevrBeanMagPullsUp(hand);
}

/* Whether the off hand can pull the gun's magazine out. A rifle's or a
 * submachine gun's hangs out of the gun, large enough to take hold of; a
 * pistol's is inside its grip, only its foot showing (user, 2026-11-18: "the
 * pistols don't have exposed or large enough mags"). A pistol's leaves by B / Y
 * alone, GoldenEye X's and Bean's alike; a fresh one still goes in by hand. */
static s32 gevrReloadMagPulls(s32 hand)
{
    extern s32 gevrWeaponCategory(s32 item);   /* below: 0 the pistols' wedge */
    /* nor a Bean cylinder, drum or rocket (gevr_beanmag.h noPull) */
    return gevrWeaponCategory(getCurrentPlayerWeaponId(hand)) != 0 && !(gevrBeanMagKind(hand) & 4);
}

/*
 * The rack (gevr_rack.h; user, 2026-11-21: "slide the rack on pistols, SMGs,
 * and the AK as a third step. So, drop the clip, put a clip in, and then rack
 * the slide"): the guns that take it, reloaded by hand through a magazine, and
 * the shotguns, loaded a shell at a time. The Cougar, the Golden Gun and the
 * launchers have nothing to rack.
 */
static s32 gevrRackItem(s32 item)
{
    switch (item)
    {
        case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK: case ITEM_TT33:
        case ITEM_SKORPION: case ITEM_UZI: case ITEM_MP5K: case ITEM_MP5KSIL: case ITEM_SPECTRE:
        case ITEM_AK47: case ITEM_M16: case ITEM_FNP90:
        case ITEM_SNIPERRIFLE:   /* its bolt (Bean's has a magazine made for it: gevr_beanmag.c) */
        case ITEM_AUTOSHOT:      /* its pump on the fore-end, once dry, as a magazine gun's bolt */
        case ITEM_SHOTGUN:       /* its pump, after every shot (gevrRackEveryShot) */
            return TRUE;
        default:
            return FALSE;
    }
}

static s32 gevrRackGun(s32 hand)
{
    return gevrRackItem(getCurrentPlayerWeaponId(hand)) && gevrGexByHand(hand)
        && (gevrReloadHasMagazine(hand) || gevrReloadSingleRound(hand));
}

/*
 * The pump shotgun is pumped for every shot (user, 2026-11-21: "we need to make
 * the regular shotgun require a pump after each shot"; the automatic shotgun
 * cycles itself and is racked once dry, as the rest).
 */
static s32 gevrRackEveryShot(s32 hand)
{
    return getCurrentPlayerWeaponId(hand) == ITEM_SHOTGUN;
}

/* what is racked: a pistol's slide (the weapon wheel's first wedge), a bolt handle, or the shotgun's pump */
enum { GEVR_RACK_KIND_SLIDE, GEVR_RACK_KIND_BOLT, GEVR_RACK_KIND_PUMP };

static s32 gevrRackKind(s32 hand)
{
    extern s32 gevrWeaponCategory(s32 item);
    const s32 item = getCurrentPlayerWeaponId(hand);

    /* (user, 2026-11-21: "the auto shotgun says pull bolt, but that should be a pump on the forward grip") */
    return item == ITEM_SHOTGUN || item == ITEM_AUTOSHOT ? GEVR_RACK_KIND_PUMP
         : gevrWeaponCategory(item) == 0 ? GEVR_RACK_KIND_SLIDE : GEVR_RACK_KIND_BOLT;
}

static const char *gevrRackName(s32 hand)
{
    static const char *const names[] = { "slide", "bolt", "pump" };
    return names[gevrRackKind(hand)];
}

static f32 gevrRackThrow(s32 hand)
{
    static const f32 throwCm[] = { GEVR_RACK_SLIDE_CM, GEVR_RACK_BOLT_CM, GEVR_RACK_PUMP_CM };
    return throwCm[gevrRackKind(hand)];
}

/*
 * Where the off hand takes it, cm right, up and back of the gun hand's grip:
 * Gun fit's (reload mode, the left grip: gevrRackFitSet; goldeneye-vr.ini
 * Rack*, GexRack*, BeanRack*), or until it is set a guess: the slide's rear
 * over the fist, a bolt handle on the receiver ahead of it, the pump under
 * the barrel. The four PP7s share one.
 */
static f32 *gevrRackFit(s32 hand)
{
    extern float VrRackFit[3][64][3];
    s32 item = getCurrentPlayerWeaponId(hand);
    s32 look = gevrFitLook(hand);

    if (item == ITEM_WPPKSIL || item == ITEM_SILVERWPPK || item == ITEM_GOLDWPPK) item = ITEM_WPPK;
    if (item < 0 || item >= 64) item = 0;
    return VrRackFit[look < 0 || look > 2 ? 0 : look][item];
}

static void gevrRackPlace(s32 hand, f32 place[3])
{
    static const f32 guess[3][3] = { { 0.0f, 7.0f, 1.0f }, { 0.0f, 6.0f, -6.0f }, { 0.0f, 2.0f, -28.0f } };
    /* the KF7's charging handle is on its right, a hand's length ahead of the grip: where the
     * owner put it in the headset (2026-11-21, Gun fit: BeanRackKF7=6.97 3.56 -17.18) */
    static const f32 kf7[3] = { 7.0f, 3.6f, -17.2f };
    /* ... and the AR33's, on its right too, nearer the grip (2026-11-21: BeanRackAR33=5.71 3.58 -9.78) */
    static const f32 ar33[3] = { 5.7f, 3.6f, -9.8f };
    const f32 *fit = gevrRackFit(hand);
    const s32 item = getCurrentPlayerWeaponId(hand);

    memcpy(place, fit[0] != 0.0f || fit[1] != 0.0f || fit[2] != 0.0f ? fit
                  : item == ITEM_AK47 ? kf7 : item == ITEM_M16 ? ar33 : guess[gevrRackKind(hand)], 3 * sizeof(f32));
}

/*
 * Where the off hand is, to take a magazine. GoldenEye X's left hand is posed
 * with its palm on the controller's grip, so that is the place. With Bean's
 * models the off hand is GoldenEye's watch arm, whose hand lies well ahead of
 * the grip (user, 2026-11-18: "I had to position my hand on the wrist basically
 * to grab the magazine from my hip ... it thinks like my hand is the end of the
 * wrist"): the place is then the palm the magazine is held in, Gun fit's held
 * ammo (gevrBeanHeldPalm, below), for the belt and for the gun's magazine alike.
 */
s32 gevrBeanHeldPalm(f32 out[3]);
static void gevrReloadOffHandAt(s32 gunHand, const f32 grip[3], f32 out[3])
{
    if (!(gevrBeanByHand(gunHand) && gunHand == gevrReloadSupportGun() && gevrBeanHeldPalm(out)))
    {
        memcpy(out, grip, 3 * sizeof(f32));
    }
}

/*
 * The off hand from where the gun is racked (dist) and its place along the
 * gun's back (along), cm, off the raw grips as the magazine's places are, and
 * that place itself (at, camera space, may be NULL).
 */
static s32 gevrRackMeasure(s32 gunHand, f32 *dist, f32 *along, f32 at[3])
{
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    const f32 sideways = (VrLeftHandedMode != (gunHand == GUNLEFT)) ? -1.0f : 1.0f;
    f32 gun[3], gr[3], gu[3], gb[3], off[3], r[3], u[3], b[3], place[3], d2 = 0.0f, a = 0.0f;
    s32 i;

    *dist = 1e9f;
    *along = 0.0f;
    if (cm < 1e-6f || !gevrGripAxesRaw(1 - gunHand, gun, gr, gu, gb) || !gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return FALSE;
    }
    gevrReloadOffHandAt(gunHand, off, off);
    gevrRackPlace(gunHand, place);
    for (i = 0; i < 3; i++)
    {
        const f32 p = gun[i] + (sideways * place[0] * gr[i] + place[1] * gu[i] + place[2] * gb[i]) * cm;

        if (at != NULL) at[i] = p;
        d2 += (off[i] - p) * (off[i] - p);
        a += (off[i] - gun[i]) * gb[i];
    }
    *dist = sqrtf(d2) / cm;
    *along = a / cm;
    return TRUE;
}

/* the off hand on the fore-end a long gun is held by with both hands: the pump is anywhere along it */
static s32 gevrRackAtForeEnd(void)
{
    f32 opos[3], snap[3], dist;

    return gevrTwoHandBarrel(opos, snap, &dist, FALSE) && dist < GEVR_TWOHAND_KEEP_CM;
}

/*
 * The rack itself, each tick a gun waits for it: the off hand takes the slide,
 * the bolt handle or the pump, pulls back and lets go (or runs it forward
 * again). TRUE while the hand is on it, or just was.
 */
static void gevrGexBuzz(f32 amp);   /* below */
static s32 gevrRackRun(s32 gunHand, s32 grip, s32 fresh)
{
    GevrRack *rack = &s_gevrRack[gunHand];
    /*
     * The pump is the fore-end the off hand holds a shotgun by. While a gun
     * waits to be racked the two-handed hold lets go of it
     * (gevrStereoTwoHandUpdate; user, 2026-11-21: the hold "moves the gun
     * around instead of letting your hand slide on it"), so the hand slides on
     * the gun: a grip held anywhere on the fore-end has the pump, from where it
     * is, with no fresh squeeze, and the hold takes the gun again when the pump
     * is done. Any other gun's slide or handle is taken by a fresh grip at it.
     */
    const s32 pump = gevrRackKind(gunHand) == GEVR_RACK_KIND_PUMP;
    f32 rackDist, rackAlong;

    gevrRackMeasure(gunHand, &rackDist, &rackAlong, NULL);
    if (pump && (rackDist <= GEVR_RACK_REACH_CM || gevrRackAtForeEnd()))
    {
        rackDist = 0.0f;
        fresh = TRUE;
    }
    switch (gevrRackStep(rack, grip, grip && fresh && !s_gevrGexGripSpent, rackDist, rackAlong, gevrRackThrow(gunHand)))
    {
        case GEVR_RACK_GRABBED:
            gevrOffHandGripBuzz();
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, the %s taken hold of, %.1f cm from its place", gevrRackName(gunHand), rackDist);
            return TRUE;
        case GEVR_RACK_COCKED:
            gevrGexBuzz(0.7f);
            return TRUE;
        case GEVR_RACK_DONE:
            gevrRackChamber(rack, &g_CurrentPlayer->hands[gunHand].weapon_ammo_in_magazine);
            s_gevrGexSeatedTicks[gunHand] = 60;
            s_gevrGexGripSpent = grip && !pump;   /* still gripped: not the two-handed hold's until let go (the pump's is) */
            sndPlaySfx(g_musicSfxBufferPtr, GUN_RIFLECOCK_SFX, NULL);
            gevrGexBuzz(0.9f);
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, %s gun racked (%d rounds)", gunHand == GUNRIGHT ? "right" : "left",
                         g_CurrentPlayer->hands[gunHand].weapon_ammo_in_magazine);
            return TRUE;
        case GEVR_RACK_SHORT:
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, the %s let go short of its throw", gevrRackName(gunHand));
            return TRUE;
        default:
            return rack->held;
    }
}

/* gun.c: the ring where a waiting gun is racked (green with the hand on it),
 * and while Gun fit's reload mode sets it. Camera space. */
s32 gevrRackPointShown(s32 hand, f32 at[3], s32 *held)
{
    extern int gevrReloadFitting;
    f32 dist, along;

    *held = FALSE;
    if (hand < 0 || hand > 1 || !gevrHandReloadActive() || g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state
        || g_CurrentPlayer->mpmenuon || hand != gevrReloadSupportGun() || !gevrRackGun(hand)
        || gevrReloadGun(getCurrentPlayerWeaponId(1 - hand))
        || !(s_gevrRack[hand].pending > 0 || gevrReloadFitting))
    {
        return FALSE;
    }
    *held = s_gevrRack[hand].held;
    return gevrRackMeasure(hand, &dist, &along, at);
}

/* gun.c, and the reload spots' pulse: the off hand on the rack's spot, within
 * reach of a slide or bolt handle, or anywhere on a shotgun's fore-end, where
 * a grip takes the pump (gevrRackRun). The ring turned only once the hand had
 * it: the shells' turned on the way in, the pump's not (user, 2026-11-28). */
s32 gevrRackPointHover(s32 gunHand)
{
    f32 dist, along;

    return gevrRackMeasure(gunHand, &dist, &along, NULL)
        && (dist <= GEVR_RACK_REACH_CM || (gevrRackKind(gunHand) == GEVR_RACK_KIND_PUMP && gevrRackAtForeEnd()));
}

/* Gun fit's reload mode, the left grip: the off hand is where this gun is racked. */
void gevrRackFitSet(void)
{
    const s32 gunHand = gevrReloadSupportGun();
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    const f32 sideways = (VrLeftHandedMode != (gunHand == GUNLEFT)) ? -1.0f : 1.0f;
    f32 gun[3], gr[3], gu[3], gb[3], off[3], r[3], u[3], b[3], d[3];
    f32 *fit;
    s32 i;

    if (cm < 1e-6f || g_CurrentPlayer == NULL || !gevrRackGun(gunHand)
        || !gevrGripAxesRaw(1 - gunHand, gun, gr, gu, gb) || !gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return;
    }
    gevrReloadOffHandAt(gunHand, off, off);
    for (i = 0; i < 3; i++)
    {
        d[i] = (off[i] - gun[i]) / cm;
    }
    fit = gevrRackFit(gunHand);
    fit[0] = sideways * (d[0] * gr[0] + d[1] * gr[1] + d[2] * gr[2]);
    fit[1] = d[0] * gu[0] + d[1] * gu[1] + d[2] * gu[2];
    fit[2] = d[0] * gb[0] + d[1] * gb[1] + d[2] * gb[2];
    gevrGexBuzz(0.5f);
    sysLogPrintf(LOG_NOTE, "stereo: reload fit, the %s at %.1f right %.1f up %.1f back of the grip", gevrRackName(gunHand),
                 fit[0], fit[1], fit[2]);
}

/* the readout: what this gun racks by and the off hand from its place, cm; NULL when it has none */
const char *gevrRackFitDistance(f32 *dist)
{
    static const char *const names[] = { "THE SLIDE", "THE BOLT HANDLE", "THE PUMP" };
    const s32 gunHand = gevrReloadSupportGun();
    f32 along;

    *dist = -1.0f;
    if (g_CurrentPlayer == NULL || !gevrRackGun(gunHand))
    {
        return NULL;
    }
    if (!gevrRackMeasure(gunHand, dist, &along, NULL))
    {
        *dist = -1.0f;
    }
    return names[gevrRackKind(gunHand)];
}


/* gun.c: the gun's magazine, its well and the magazine in the hand, as drawn */
static s32 gevrReloadPoints(f32 centre[3], f32 well[3], f32 held[3])
{
    extern s32 gevrGexMagPoints(f32 centre[3], f32 well[3], f32 held[3]);
    return gevrGexWeaponForHand(gevrReloadSupportGun()) != NULL ? gevrGexMagPoints(centre, well, held)
                                                               : gevrBeanMagPoints(centre, well, held);
}

static void gevrGexBuzz(f32 amp)
{
    extern s32 trigger_haptic_vibration_c(int hand_index, float amplitude, float duration);
    extern int vr_haptics_ready(void);

    if (vr_haptics_ready())
    {
        trigger_haptic_vibration_c(0, amp, 0.05f);
        trigger_haptic_vibration_c(1, amp, 0.05f);
    }
}

/* gun.c: a magazine that leaves the gun (or the hand) falls */
extern void gevrGexMagazineFalls(s32 hand, s32 fromHand);

/* the magazine out of the gun: into the off hand with its rounds, or dropped, its rounds back to the reserve */
static void gevrGexMagOut(s32 hand, s32 state, const char *how)
{
    struct hand *h = &g_CurrentPlayer->hands[hand];
    WeaponStats *st = get_ptr_item_statistics(getCurrentPlayerWeaponId(hand));

    gevrRackGiveBack(&s_gevrRack[hand], &h->weapon_ammo_in_magazine);   /* not racked yet: its rounds go with it */
    if (state == GEVR_GEXMAG_INHAND)
    {
        s_gevrGexHeldGun = hand;
        s_gevrGexHeldRounds = h->weapon_ammo_in_magazine;
        s_gevrGexHeldAmmoType = st->AmmoType;
    }
    else
    {
        g_CurrentPlayer->ammoheldarr[st->AmmoType] += h->weapon_ammo_in_magazine;
    }
    h->weapon_ammo_in_magazine = 0;
    s_gevrGexMag[hand] = state;
    s_gevrGexSeatArmed = FALSE;
    if (state == GEVR_GEXMAG_OUT)
    {
        gevrGexMagazineFalls(hand, FALSE);   /* out of the gun: it drops (user) */
    }
    gevrGexBuzz(0.5f);
    sysLogPrintf(LOG_NOTE, "stereo: hand reload, %s gun's magazine %s", hand == GUNRIGHT ? "right" : "left", how);
}

/* the magazine in the off hand let go: its rounds back to the reserve */
static void gevrGexHeldDropped(void)
{
    if (s_gevrGexHeldRounds > 0 && g_CurrentPlayer != NULL)
    {
        g_CurrentPlayer->ammoheldarr[s_gevrGexHeldAmmoType] += s_gevrGexHeldRounds;
    }
    s_gevrGexHeldRounds = -1;
}

/* Loaded rounds belong to the holstered gun, not the shared reserve. Keep
 * each hand's copy separately, including an empty or missing magazine. */
typedef struct { s32 valid, rounds, missing, ammoType, dry, unracked; } GevrStoredMagazine;
static GevrStoredMagazine s_gevrStoredMag[2][ITEM_ROCKETLAUNCH + 1];

s32 gevrReloadStoredRounds(s32 hand, s32 item)
{
    if (!gevrHandReloadBase() || hand < 0 || hand > 1 || !gevrReloadItemByHand(item)) return 0;
    return s_gevrStoredMag[hand][item].valid ? s_gevrStoredMag[hand][item].rounds : 0;
}

s32 gevrReloadCarriesRounds(s32 hand)
{
    if (!gevrHandReloadBase() || hand < 0 || hand > 1) return FALSE;
    if (s_gevrRack[hand].pending > 0) return TRUE;   /* seated, waiting for the rack */
    return hand == s_gevrGexHeldGun && s_gevrGexMag[hand] == GEVR_GEXMAG_INHAND && s_gevrGexHeldRounds > 0;
}

s32 gevrReloadReservedRounds(s32 ammoType)
{
    s32 total = 0, hand, item;
    if (!gevrHandReloadBase()) return 0;
    for (hand = 0; hand < 2; hand++)
        for (item = ITEM_WPPK; item <= ITEM_ROCKETLAUNCH; item++)
        {
            GevrStoredMagazine *saved = &s_gevrStoredMag[hand][item];
            if (saved->valid && saved->ammoType == ammoType) total += saved->rounds;
        }
    if (s_gevrGexMag[s_gevrGexHeldGun] == GEVR_GEXMAG_INHAND && s_gevrGexHeldRounds > 0
        && s_gevrGexHeldAmmoType == ammoType) total += s_gevrGexHeldRounds;
    for (hand = 0; hand < 2; hand++)
        if (s_gevrRack[hand].pending > 0
            && get_ptr_item_statistics(getCurrentPlayerWeaponId(hand))->AmmoType == ammoType)
            total += s_gevrRack[hand].pending;   /* seated, waiting for the rack */
    return total;
}

void gevrReloadInventoryReset(void)
{
    memset(s_gevrStoredMag, 0, sizeof(s_gevrStoredMag));
    s_gevrGexMag[0] = s_gevrGexMag[1] = GEVR_GEXMAG_IN;
    s_gevrGexMagItem[0] = s_gevrGexMagItem[1] = -1;
    s_gevrGexHeldRounds = -1;
    s_gevrGexSeatArmed = s_gevrGexGripSpent = s_gevrMagGrab = FALSE;
    s_gevrReloadSeatTicks = 0;
    s_gevrGexSeatedTicks[0] = s_gevrGexSeatedTicks[1] = 0;
    memset(s_gevrRack, 0, sizeof(s_gevrRack));
}

static void gevrReloadInventoryRelease(void)
{
    s32 hand, item;
    if (g_CurrentPlayer == NULL) return;
    for (hand = 0; hand < 2; hand++)
    {
        /* hand reload off: a magazine waiting for its rack is simply loaded */
        gevrRackChamber(&s_gevrRack[hand], &g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
        memset(&s_gevrRack[hand], 0, sizeof(s_gevrRack[hand]));
    }
    for (hand = 0; hand < 2; hand++)
        for (item = ITEM_WPPK; item <= ITEM_ROCKETLAUNCH; item++)
        {
            GevrStoredMagazine *saved = &s_gevrStoredMag[hand][item];
            if (saved->valid) g_CurrentPlayer->ammoheldarr[saved->ammoType] += saved->rounds;
            saved->valid = FALSE;
        }
}

s32 gevrReloadStow(s32 hand, s32 item)
{
    GevrStoredMagazine *saved;
    if (!gevrHandReloadBase() || hand < 0 || hand > 1 || !gevrReloadItemByHand(item)) return FALSE;
    saved = &s_gevrStoredMag[hand][item];
    if (saved->valid) return TRUE;   /* SWITCH_LOWER already stored it */
    if (hand == s_gevrGexHeldGun && s_gevrGexMag[hand] == GEVR_GEXMAG_INHAND)
    {
        gevrGexHeldDropped();
        s_gevrGexMag[hand] = GEVR_GEXMAG_OUT;
    }
    saved->unracked = s_gevrRack[hand].pending > 0;
    saved->dry = s_gevrRack[hand].dry;
    gevrRackGiveBack(&s_gevrRack[hand], &g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
    memset(&s_gevrRack[hand], 0, sizeof(s_gevrRack[hand]));
    saved->valid = TRUE;
    saved->rounds = g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;
    saved->missing = s_gevrGexMagItem[hand] == item && s_gevrGexMag[hand] == GEVR_GEXMAG_OUT;
    saved->ammoType = get_ptr_item_statistics(item)->AmmoType;
    g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine = 0;
    return TRUE;
}

s32 gevrReloadDraw(s32 hand)
{
    s32 item;
    GevrStoredMagazine *saved;
    if (!gevrHandReloadBase() || hand < 0 || hand > 1) return FALSE;
    item = getCurrentPlayerWeaponId(hand);
    if (!gevrReloadItemByHand(item)) return FALSE;
    saved = &s_gevrStoredMag[hand][item];
    s_gevrGexMag[hand] = saved->valid && saved->missing ? GEVR_GEXMAG_OUT : GEVR_GEXMAG_IN;
    s_gevrGexMagItem[hand] = item;
    memset(&s_gevrRack[hand], 0, sizeof(s_gevrRack[hand]));
    if (!saved->valid) return FALSE;   /* first draw uses the normal initial load */
    g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine = saved->rounds;
    s_gevrRack[hand].dry = saved->dry || saved->unracked;
    if (saved->unracked) gevrRackHold(&s_gevrRack[hand], &g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
    saved->valid = FALSE;
    saved->rounds = 0;
    if (item == ITEM_ROCKETLAUNCH && g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine > 0)
        currentPlayerCreateRocket(hand);
    return TRUE;
}

/* a magazine into the gun: its own rounds (rounds >= 0), or a fresh one
 * loaded at once from the reserve, by the game's own top-up */
static void gevrGexMagIn(s32 hand, const char *how, s32 rounds)
{
    /* one already in and waiting for its rack (a touch at the belt): chambered, no rack */
    gevrRackChamber(&s_gevrRack[hand], &g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
    if (rounds >= 0)
    {
        g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine = rounds;
    }
    else
    {
        sub_GAME_7F0649D8(hand);
    }
    /* (a Bean launcher's fresh rocket: that ammo move makes GoldenEye's rocket prop too) */
    s_gevrGexMag[hand] = GEVR_GEXMAG_IN;
    s_gevrGexSeatedTicks[hand] = 60;
    if (hand == gevrReloadSupportGun())
    {
        f32 centre[3], held[3];
        if (gevrReloadPoints(centre, s_gevrReloadSeatAt, held) & 1) s_gevrReloadSeatTicks = 15;
    }
    gevrGexMagazineReady(hand);
    gevrGexBuzz(0.6f);
    sysLogPrintf(LOG_NOTE, "stereo: hand reload, %s gun's magazine %s (%d rounds)", hand == GUNRIGHT ? "right" : "left", how,
                 g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
}

/*
 * The belt: within GEVR_RT_BELTRADIUS of where the player set it (Gun
 * fit's reload mode), round the waist or the hip. The hip's holster
 * gesture gives way while a gun waits for a magazine
 * (gevrGexClaimsOffHand). Squared distance, cm.
 */
static s32 gevrReloadBeltLocal(s32 ctrl, const f32 at[3], f32 out[3])
{
    extern int gevrBodyReloadLocal(int ctrl, const float at[3], float out[3]);
    return gevrBodyReloadLocal(ctrl, at, out) || gevrHandOnBody(ctrl, at, &out[0], &out[1], &out[2]);
}

static f32 gevrBeltDist2(s32 ctrl, const f32 at[3])
{
    f32 b[3];

    if (!gevrReloadBeltLocal(ctrl, at, b))
    {
        return 1e9f;
    }
    return (b[0] - VrReloadBelt[0]) * (b[0] - VrReloadBelt[0]) + (b[1] - VrReloadBelt[1]) * (b[1] - VrReloadBelt[1])
         + (b[2] - VrReloadBelt[2]) * (b[2] - VrReloadBelt[2]);
}

static s32 gevrGexAtBelt(s32 ctrl, const f32 at[3])
{
    return gevrBeltDist2(ctrl, at) <= s_gevrReloadTune[GEVR_RT_BELTRADIUS] * s_gevrReloadTune[GEVR_RT_BELTRADIUS];
}

/*
 * A shotgun's shells are taken from the gun itself: the shells it carries
 * (across the top of the shotgun's receiver, in the automatic shotgun's saddle
 * on its side; Bean's, gevr_beanmag.c: the round is a copy of the first one;
 * GoldenEye X's, GexWeaponDef.saddle; the saddle stays full), not at the belt. A shotgun is topped up at any time, so
 * its shell at the belt stood where the hip's holstered pistol is whenever it
 * was not full, and hiding the pistol for it would hide it nearly always
 * (user, 2026-11-21: "you could reload at any time, not just when you're
 * completely out of ammo, so you don't want to hide the pistols all the time.
 * Maybe the best thing to do is to move the ... shotgun shells up on top of
 * the shotgun, where there already are some shotgun shells"; and for GoldenEye
 * X's, whose models carry theirs in the same places: "make sure all the ...
 * shotgun shell reload replacements ... are the same on GoldenEye X"). at: that
 * shell, camera space, as the gun was last drawn; FALSE for any other gun, and
 * until the gun has been drawn.
 */
#define GEVR_RELOAD_SADDLE_CM 8.0f    /* a fresh grip this near the saddle's shell takes one */
#define GEVR_RELOAD_SADDLE_SHOW_CM 20.0f

static s32 gevrReloadSaddle(s32 gunHand, f32 at[3])
{
    const s32 item = getCurrentPlayerWeaponId(gunHand);
    f32 well[3], held[3];

    if ((item != ITEM_SHOTGUN && item != ITEM_AUTOSHOT) || gunHand != gevrReloadSupportGun() || !gevrReloadSingleRound(gunHand))
    {
        return FALSE;
    }
    if (gevrGexWeaponForHand(gunHand) != NULL)
    {
        extern s32 gevrGexSaddlePoint(f32 at[3]);   /* gun.c */

        return gevrGexByHand(gunHand) && gevrGexSaddlePoint(at);
    }
    return gevrBeanByHand(gunHand) && (gevrBeanMagPoints(at, well, held) & 1);
}

/* the off hand (its palm) from the saddle's shell, cm; negative when the gun has none */
static f32 gevrReloadSaddleDist(s32 gunHand, const f32 off[3])
{
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 saddle[3], d2 = 0.0f;
    s32 i;

    if (cm < 1e-6f || !gevrReloadSaddle(gunHand, saddle)) return -1.0f;
    for (i = 0; i < 3; i++) d2 += (off[i] - saddle[i]) * (off[i] - saddle[i]);
    return sqrtf(d2) / cm;
}

/* where the free hand takes a loose round: a shotgun's saddle, or the belt */
static s32 gevrReloadRoundAtHand(s32 gunHand, const f32 off[3])
{
    const f32 saddle = gevrReloadSaddleDist(gunHand, off);

    return saddle >= 0.0f ? saddle <= GEVR_RELOAD_SADDLE_CM : gevrGexAtBelt(gunHand, off);
}

/* gun.c: the ring on the saddle's shell, while there is one to take: with the
 * hand coming for it, or the gun empty. hover: a grip takes it now. */
s32 gevrReloadSaddleShown(s32 hand, f32 at[3], s32 *hover)
{
    f32 off[3], r[3], u[3], b[3], dist;

    *hover = FALSE;
    if (hand < 0 || hand > 1 || !gevrHandReloadActive() || g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state
        || g_CurrentPlayer->mpmenuon || hand != gevrReloadSupportGun() || gevrReloadGun(getCurrentPlayerWeaponId(1 - hand))
        || s_gevrGexMag[hand] == GEVR_GEXMAG_INHAND || !gevrReloadSaddle(hand, at) || gevrReloadPickup(hand) <= 0)
    {
        return FALSE;
    }
    dist = GEVR_RELOAD_SADDLE_SHOW_CM + 1.0f;
    if (gevrGripAxesRaw(hand, off, r, u, b))
    {
        gevrReloadOffHandAt(hand, off, off);
        dist = gevrReloadSaddleDist(hand, off);
    }
    *hover = dist >= 0.0f && dist <= GEVR_RELOAD_SADDLE_CM;
    return dist <= GEVR_RELOAD_SADDLE_SHOW_CM
        || g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine + s_gevrRack[hand].pending <= 0;
}

/* Both fitted hips offer the current gun's magazine. With two guns each
 * gun hand loads its own; with a free off hand it can take the gun's mag. */
s32 gevrReloadBeltAmmo(s32 ctrl)
{
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    if (!gevrHandReloadActive() || ctrl < 0 || ctrl > 1) return -1;
    if (g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state || g_CurrentPlayer->mpmenuon
        || g_PlayerIsInTank == 1 || gevrSpectating() || gevrCoopLocalDowned()) return -1;
    if (!gevrReloadGun(getCurrentPlayerWeaponId(hand))) hand = gevrReloadSupportGun();
    if (!gevrGexByHand(hand) || !gevrReloadHasMagazine(hand)
        || (s_gevrGexMag[hand] != GEVR_GEXMAG_OUT && s_gevrGexMag[hand] != GEVR_GEXMAG_INHAND)
        || get_ammo_in_hands_weapon(hand) <= 0) return -1;
    return hand;
}

s32 gevrReloadBeltHover(s32 ctrl)
{
    f32 at[3], r[3], u[3], b[3];
    s32 hand = gevrReloadBeltAmmo(ctrl);
    if (hand < 0 || s_gevrGexMag[hand] != GEVR_GEXMAG_OUT || !gevrGripAxesRaw(ctrl, at, r, u, b)) return FALSE;
    if (ctrl == hand) gevrReloadOffHandAt(hand, at, at);   /* the free hand (its index is the gun's slot) */
    return gevrGexAtBelt(ctrl, at);
}

/* A single-round gun's ammo offered at this controller's belt, as
 * gevrGexRoundTick takes it (one gun, the off hand's side, not already
 * holding one, room in the gun and rounds in the reserve): the gun hand,
 * how many rounds a grip takes and whether the hand is there; -1 none. */
s32 gevrReloadBeltRound(s32 ctrl, s32 *rounds, s32 *hover)
{
    const s32 gunHand = gevrReloadSupportGun();
    const GexWeaponDef *def;
    WeaponStats *st;
    f32 at[3], r[3], u[3], b[3];

    *rounds = 0;
    *hover = FALSE;
    if (!gevrHandReloadActive() || ctrl != gunHand || g_CurrentPlayer->bonddead || g_CurrentPlayer->watch_animation_state
        || g_CurrentPlayer->mpmenuon || g_PlayerIsInTank == 1 || gevrSpectating() || gevrCoopLocalDowned()
        || !gevrGexByHand(gunHand) || gevrReloadGun(getCurrentPlayerWeaponId(1 - gunHand))) return -1;
    (void)def;
    (void)st;
    if (!gevrReloadSingleRound(gunHand) || s_gevrGexMag[gunHand] == GEVR_GEXMAG_INHAND) return -1;
    if (gevrReloadSaddle(gunHand, at)) return -1;   /* a shotgun's are on the gun: the belt and its holster are left alone */
    *rounds = gevrReloadPickup(gunHand);
    if (*rounds <= 0) return -1;
    if (gevrGripAxesRaw(ctrl, at, r, u, b))
    {
        gevrReloadOffHandAt(gunHand, at, at);
        *hover = gevrGexAtBelt(ctrl, at);
    }
    return gunHand;
}

/* gevr_bodyslots.c: the belt offers this controller ammo, a magazine or a
 * single round, so the hip's holstered gun steps aside for it (it would
 * stand in the same place). */
s32 gevrReloadBeltOffers(s32 ctrl)
{
    s32 rounds, hover;
    return gevrReloadBeltAmmo(ctrl) >= 0 || gevrReloadBeltRound(ctrl, &rounds, &hover) >= 0;
}

/* ... and the hand is there: a grip is the belt's, not a holster's. */
s32 gevrReloadBeltAtHand(s32 ctrl)
{
    s32 rounds, hover = FALSE;
    if (gevrReloadBeltHover(ctrl)) return TRUE;
    return gevrReloadBeltRound(ctrl, &rounds, &hover) >= 0 && hover;
}

/*
 * gevr_bodyslots.c: at the hips and the belt this controller's hand is after a
 * magazine, not a holster: it is at the belt's own place, or it is the free
 * hand and its gun's magazine is out, wherever in a holster's zone it is
 * (user, 2026-11-21, headset: "when we have the magazine out of the gun, we
 * shouldn't show the pistol where the magazine is in our hip ... the grip
 * there still can light up and show the wheel and everything, and you can end
 * up grabbing a pistol instead of the magazine"). The gun hand's own hip still
 * takes the gun back unless it is at the belt's place, and a gun loaded a round
 * at a time (a shotgun is rarely full) leaves the holsters be.
 */
s32 gevrReloadBeltWanted(s32 ctrl)
{
    s32 offered;

    if (gevrReloadBeltAtHand(ctrl)) return TRUE;
    offered = gevrReloadBeltAmmo(ctrl);
    return offered >= 0 && offered != (ctrl ? GUNRIGHT : GUNLEFT);
}

/* A gun hand squeezing at its own ammo replaces its missing magazine at
 * once. A free off hand instead takes the magazine to the well in Tick. */
s32 gevrReloadGrabBelt(s32 ctrl)
{
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    if (!gevrReloadBeltHover(ctrl) || gevrReloadBeltAmmo(ctrl) != hand) return FALSE;
    gevrGexMagIn(hand, "gripped at the belt", -1);
    return TRUE;
}

/* The shared torso supplies the displayed belt and its pickup zone. The
 * legacy frame covers calls before the first torso tick. */
s32 gevrReloadBeltPoint(s32 ctrl, f32 out[3])
{
    extern int gevrBodyReloadPose(int ctrl, const float fit[3], float out[4][3]);
    f32 pose[4][3];
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    struct coord3d fwd = { .x = 0, .y = 0, .z = -1 }, right = { .x = 1, .y = 0, .z = 0 };
    f32 fwlen, rtlen, det, side, world[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    s32 i;
    if (gevrBodyReloadPose(ctrl, VrReloadBelt, pose))
    {
        memcpy(out, pose[3], sizeof(pose[3]));
        return TRUE;
    }
    if (v2w == NULL || ctrl < 0 || ctrl > 1 || cm < 1e-6f) return FALSE;
    mtx4RotateVecInPlace(v2w, &fwd);
    mtx4RotateVecInPlace(v2w, &right);
    fwlen = sqrtf(fwd.x*fwd.x + fwd.z*fwd.z);
    rtlen = sqrtf(right.x*right.x + right.z*right.z);
    if (fwlen < 1e-3f || rtlen < 1e-3f) return FALSE;
    fwd.x /= fwlen; fwd.z /= fwlen;
    right.x /= rtlen; right.z /= rtlen;
    det = right.x*fwd.z - right.z*fwd.x;
    if (fabsf(det) < 1e-3f) return FALSE;
    side = ((ctrl == 0) != (VrLeftHandedMode != 0)) ? -VrReloadBelt[1] : VrReloadBelt[1];
    world[0] = (side*fwd.z - VrReloadBelt[2]*right.z) * cm / det;
    world[1] = -VrReloadBelt[0]*cm;
    world[2] = (VrReloadBelt[2]*right.x - side*fwd.x) * cm / det;
    for (i = 0; i < 3; i++)
        out[i] = world[0]*v2w->m[i][0] + world[1]*v2w->m[i][1] + world[2]*v2w->m[i][2];
    return TRUE;
}

static f32 gevrGexReloadDistance(s32 index);

s32 gevrReloadSeatHover(f32 out[3])
{
    const s32 gunHand = gevrReloadSupportGun();
    f32 centre[3], well[3], held[3], dist2 = 0;
    const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 radius;
    s32 i;
    if (!gevrHandReloadActive() || !gevrGexByHand(gunHand)) return FALSE;
    if (s_gevrReloadSeatTicks > 0)
    {
        return (gevrReloadPoints(centre, out, held) & 1) != 0;
    }
    if (s_gevrGexMag[gunHand] != GEVR_GEXMAG_INHAND || (gevrReloadPoints(centre, well, held) & 3) != 3) return FALSE;
    radius = gevrGexReloadDistance(GEVR_RT_SEAT) * cm * 1.5f;
    for (i = 0; i < 3; i++) dist2 += (held[i]-well[i])*(held[i]-well[i]);
    memcpy(out, well, sizeof(well));
    return dist2 <= radius*radius;
}

static s32 gevrReloadNeedsAmmo(s32 hand)
{
    WeaponStats *st;

    if (!gevrManualReloadOn(hand))
    {
        return FALSE;
    }
    if (s_gevrRack[hand].pending > 0)
    {
        return TRUE;   /* seated, not racked: the belt's touch chambers it (dual wielding's way, no rack) */
    }
    if (get_ammo_in_hands_weapon(hand) <= 0)
    {
        return FALSE;
    }
    /* A magazine being handled explicitly belongs to that reload. */
    if (gevrGexByHand(hand) && (s_gevrGexMag[hand] == GEVR_GEXMAG_GRIPPED
                              || s_gevrGexMag[hand] == GEVR_GEXMAG_INHAND))
    {
        return FALSE;
    }
    st = get_ptr_item_statistics(getCurrentPlayerWeaponId(hand));
    return g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine < st->MagSize;
}

/* A downward reach whose next quarter-second intersects the fitted belt.
 * Work in the level body frame so head pitch, handedness and world scale
 * do not change the test. Sideways swings and forward thrusts remain melee. */
static s32 s_gevrBeltMeleeTaken[2];   /* keep the reload reach's downward follow-through quiet */

static s32 gevrReloadBeltReach(s32 ctrl)
{
    extern float vr_ctrl_quat_play[2][4], vr_ctrl_velocity_play[2][3], vr_head_velocity_play[3];
    f32 at[3], r[3], u[3], b[3], rel[3], loc[3], next[3], nowBody[3], nextBody[3];
    f32 delta[3], toBelt[3], len2 = 0.0f, along = 0.0f, dist2 = 0.0f;
    f32 radius = s_gevrReloadTune[GEVR_RT_BELTRADIUS] + GEVR_RELOAD_BELT_EXIT_CM;
    f32 step = GEVR_UNITS_PER_METRE * D_800364CC * 0.25f;
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
    s32 i;

    if (!gevrManualReloadOn(hand) || !gevrGripAxesRaw(ctrl, at, r, u, b))
    {
        s_gevrBeltMeleeTaken[ctrl] = FALSE;
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        rel[i] = vr_ctrl_velocity_play[ctrl][i] - vr_head_velocity_play[i];
    }
    gevrWorldToLocal(vr_ctrl_quat_play[ctrl], rel, loc);
    for (i = 0; i < 3; i++)
    {
        next[i] = at[i] + (loc[0] * r[i] + loc[1] * b[i] - loc[2] * u[i]) * step;
    }
    if (!gevrReloadBeltLocal(ctrl, at, nowBody) || !gevrReloadBeltLocal(ctrl, next, nextBody))
    {
        s_gevrBeltMeleeTaken[ctrl] = FALSE;
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        delta[i] = nextBody[i] - nowBody[i];
        toBelt[i] = VrReloadBelt[i] - nowBody[i];
        len2 += delta[i] * delta[i];
        along += delta[i] * toBelt[i];
    }
    /* Below 0.2 m/s, or changing direction, the reach has ended. */
    if (delta[0] < 5.0f || delta[0] <= fabsf(delta[1]) || delta[0] <= fabsf(delta[2])
        || len2 < 1e-6f)
    {
        s_gevrBeltMeleeTaken[ctrl] = FALSE;
        return FALSE;
    }
    if (s_gevrBeltMeleeTaken[ctrl])
    {
        return TRUE;
    }
    if (!gevrReloadNeedsAmmo(hand) || along <= 0.0f)
    {
        return FALSE;
    }
    along /= len2;
    if (along > 1.0f)
    {
        along = 1.0f;
    }
    for (i = 0; i < 3; i++)
    {
        f32 miss = toBelt[i] - along * delta[i];
        dist2 += miss * miss;
    }
    s_gevrBeltMeleeTaken[ctrl] = dist2 <= radius * radius;
    return s_gevrBeltMeleeTaken[ctrl];
}

/* gun.c: the gun's magazine (centre, and its top at the well) and the one in the hand (its top) */
extern s32 gevrGexMagPoints(f32 centre[3], f32 well[3], f32 held[3]);

/* the magazine, where the player set it: VrReloadGrab from the gun hand's grip */
static void gevrReloadMagPoint(const f32 gun[3], const f32 gr[3], const f32 gu[3], const f32 gb[3], f32 cm, s32 gex,
                               f32 mag[3])
{
    const f32 *g = gex ? gevrGexGrabFit(getCurrentPlayerWeaponId(gevrReloadSupportGun()))
                 : gevrFitLook(gevrReloadSupportGun()) == 2 ? VrBeanReloadGrab : VrReloadGrab[0];
    const f32 sideways = (VrLeftHandedMode != (gevrReloadSupportGun() == GUNLEFT)) ? -1.0f : 1.0f;
    s32 i;

    if (gex && gevrGexPistolPoint(FALSE, mag)) return;

    for (i = 0; i < 3; i++)
    {
        mag[i] = gun[i] + (sideways * g[0] * gr[i] + g[1] * gu[i] + g[2] * gb[i]) * cm;
    }
}

/* PP7 interaction points come from its rest mesh and the RAW gun controller.
 * Neither the rendered/supported hand nor last frame's falling magazine can
 * move a grab zone. Fit offsets are independent of KF7 calibration. */
static s32 gevrGexPistolPoint(s32 support, f32 out[3])
{
    const s32 gunHand = gevrReloadSupportGun();
    const GexWeaponDef *def = gevrGexWeaponForHand(gunHand);
    f32 gun[3], r[3], u[3], b[3], off[3];
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 size = gevrGunSizeFactor(), side = (VrLeftHandedMode != (gunHand == GUNLEFT)) ? 1.0f : -1.0f;
    const f32 originSide = VrLeftHandedMode ? -1.0f : 1.0f;
    const f32 *root, *fit;
    s32 i;
    if (def == NULL || def->item == ITEM_AK47 || cm < 1e-6f || !gevrGripAxesRaw(1-gunHand, gun, r, u, b)) return FALSE;
    root = support ? def->supportRoot : def->grabRoot;
    fit = support ? gevrGexSupportFit(def->item) : gevrGexGrabFit(def->item);
    gevrGunOff(gunHand, off);
    for (i=0; i<3; i++)
    {
        /* Rendering mirrors the left slot's basis, retaining its gun origin. */
        out[i] = gun[i] + ((originSide*off[0]*r[i] + off[1]*u[i]
            + (GEVR_GRIP_TO_ORIGIN_CM+off[2])*b[i])
            + 0.1f*GEVR_VIEWMODEL_CM*(side*root[0]*r[i] + root[1]*u[i] - root[2]*b[i]))*cm*size;
        out[i] += support ? (-fit[0]*b[i] + fit[1]*u[i] + side*fit[2]*r[i])*cm*size
                         : (-side*fit[0]*r[i] + fit[1]*u[i] + fit[2]*b[i])*cm;
    }
    return TRUE;
}

static s32 s_gevrPistolGripOwner, s_gevrPistolGripWas, s_gevrPistolGripItem = -1;

static s32 gevrGexPistolSupportAllowed(void)
{
    const s32 gunHand = gevrReloadSupportGun();
    extern _Bool get_button_state(int hand_index, const char *button_name);
    const GexWeaponDef *def = gevrGexWeaponForHand(gunHand);
    s32 grip = get_button_state(gunHand, "grip");
    s32 context = def != NULL ? def->item * 4 + gunHand * 2 + (gevrHandReloadEnabled() != 0) : -1;
    f32 mag[3], support[3], off[3], r[3], up[3], b[3], gun[3];
    f32 md2=0, sd2=0, below=0, cm=GEVR_UNITS_PER_METRE*D_800364CC/100.0f;
    s32 i;
    if (!grip) s_gevrPistolGripOwner = s_gevrPistolGripWas = 0;
    else if (context != s_gevrPistolGripItem)
    {
        s_gevrPistolGripOwner = GEVR_GEXGRIP_SPENT;
        s_gevrPistolGripWas = TRUE;
    }
    else if (!s_gevrPistolGripWas && def != NULL && def->compact && !def->singleRound)
    {
        s_gevrPistolGripWas = TRUE;
        s_gevrPistolGripOwner = GEVR_GEXGRIP_SPENT;
        if (cm > 1e-6f && gevrGexPistolPoint(FALSE, mag) && gevrGexPistolPoint(TRUE, support)
            && gevrGripAxesRaw(gunHand, off, r, up, b) && gevrGripAxesRaw(1-gunHand, gun, r, up, b))
        {
            for (i=0; i<3; i++)
            {
                md2 += (off[i]-mag[i])*(off[i]-mag[i]);
                sd2 += (off[i]-support[i])*(off[i]-support[i]);
                below += (support[i]-off[i])*up[i]/cm;
            }
            /* PP7 overlaps its support cup; other compact magazines use distinct points. */
            s_gevrPistolGripOwner = gevrGexPistolGripPick(sqrtf(md2)/cm, sqrtf(sd2)/cm, (def->item == ITEM_WPPK || def->item == ITEM_WPPKSIL || def->item == ITEM_SILVERWPPK || def->item == ITEM_GOLDWPPK) ? below : 2.0f);
            if ((!gevrGexByHand(gunHand) || !gevrReloadMagPulls(gunHand)) && s_gevrPistolGripOwner == GEVR_GEXGRIP_MAG)
                s_gevrPistolGripOwner = sd2 < 144*cm*cm ? GEVR_GEXGRIP_SUPPORT : GEVR_GEXGRIP_NONE;
        }
    }
    s_gevrPistolGripItem = context;
    return def == NULL || !def->compact || def->singleRound || s_gevrPistolGripOwner == GEVR_GEXGRIP_SUPPORT;
}

static f32 gevrGexReloadDistance(s32 index)
{
    const s32 gunHand = gevrReloadSupportGun();
    const GexWeaponDef *def = gevrGexWeaponForHand(gunHand);
    if (def != NULL && def->compact)
        return index == GEVR_RT_MAGRADIUS ? 4.0f : index == GEVR_RT_PULL ? 5.0f : 3.0f;
    /* a Bean pistol's (the weapon wheel's first wedge) well is a small mouth under
     * the grip: a magazine seats within 4 cm of it */
    extern s32 gevrWeaponCategory(s32 item);
    if (def == NULL && gevrBeanMagHeld(gunHand) && gevrWeaponCategory(getCurrentPlayerWeaponId(gunHand)) == 0)
        return index == GEVR_RT_SEAT ? 4.0f : s_gevrReloadTune[index];
    return s_gevrReloadTune[index];
}

/* A model reload can replace the same item at a stage boundary. Item equality
 * alone cannot protect against stale magazines, held payloads or grip owners. */
void gevrGexReloadReset(s32 hand)
{
    extern _Bool get_button_state(int hand_index, const char *button_name);
    if (hand < 0 || hand > 1 || (netIsActive() && get_cur_playernum() != netGetLocalSlot())) return;
    if (hand == gevrReloadSupportGun() || hand == s_gevrGexHeldGun)
    {
        s_gevrReloadSeatTicks = 0;
        if (s_gevrGexMag[hand] == GEVR_GEXMAG_INHAND) gevrGexHeldDropped();
        s_gevrGexSeatArmed = FALSE;
        s_gevrGexGripSpent = get_button_state(hand, "grip");
        s_gevrPistolGripOwner = s_gevrGexGripSpent ? GEVR_GEXGRIP_SPENT : GEVR_GEXGRIP_NONE;
        s_gevrPistolGripWas = s_gevrGexGripSpent;
        s_gevrPistolGripItem = -1;
    }
    s_gevrGexMag[hand] = GEVR_GEXMAG_IN;
    s_gevrGexMagItem[hand] = -1;
    s_gevrGexSeatedTicks[hand] = 0;
    if (g_CurrentPlayer != NULL)
    {
        gevrRackChamber(&s_gevrRack[hand], &g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine);
    }
    memset(&s_gevrRack[hand], 0, sizeof(s_gevrRack[hand]));
}

/*
 * The magazine or the two-handed hold: the off hand goes to whichever is
 * nearer (user: the KF7 would not be held with both hands - its magazine,
 * where the player set it, is within reach of the fore-end's back).
 */
static s32 gevrMagNearerThanFore(f32 magcm)
{
    f32 opos[3], snap[3], fore;

    if (!gevrStereoTwoHandItem(getCurrentPlayerWeaponId(gevrReloadSupportGun())) || !gevrTwoHandBarrel(opos, snap, &fore, FALSE))
    {
        return TRUE;
    }
    return magcm < fore;
}

/* the off hand's grip belongs to the GoldenEye X magazine: holding it, or taking one at the belt */
s32 gevrGexClaimsOffHand(void)
{
    const s32 gunHand = gevrReloadSupportGun();
    f32 off[3], r[3], u[3], b[3];

    if (!g_gevrStereo || g_CurrentPlayer == NULL || !gevrGexByHand(gunHand) || gevrReloadGun(getCurrentPlayerWeaponId((1-gunHand))))
    {
        return FALSE;
    }
    if (s_gevrGexMag[gunHand] == GEVR_GEXMAG_GRIPPED || s_gevrGexMag[gunHand] == GEVR_GEXMAG_INHAND
        || s_gevrGexGripSpent || s_gevrRack[gunHand].held)
    {
        return TRUE;
    }
    if (!gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return FALSE;
    }
    if (s_gevrRack[gunHand].pending > 0)
    {
        /* a magazine in, waiting for the rack: a grip at the slide or the handle is that,
         * ahead of the two-handed hold and the pistol's support */
        f32 rackDist, rackAlong;
        /* (not the pump: that grip is the two-handed hold's too, and the pump runs under it) */
        if (gevrRackKind(gunHand) != GEVR_RACK_KIND_PUMP
            && gevrRackMeasure(gunHand, &rackDist, &rackAlong, NULL) && rackDist <= GEVR_RACK_REACH_CM) return TRUE;
        if (!gevrReloadSingleRound(gunHand)) return FALSE;   /* a magazine gun's has nothing else to take */
    }
    gevrReloadOffHandAt(gunHand, off, off);
    const GexWeaponDef *ammoDef = gevrGexWeaponForHand(gunHand);
    if (gevrReloadSingleRound(gunHand))
        return g_CurrentPlayer->hands[gunHand].weapon_ammo_in_magazine + s_gevrRack[gunHand].pending
                < get_ptr_item_statistics(getCurrentPlayerWeaponId(gunHand))->MagSize
            && gevrReloadRoundAtHand(gunHand, off);
    if (s_gevrGexMag[gunHand] == GEVR_GEXMAG_IN && !gevrReloadMagPulls(gunHand))
    {
        return FALSE;   /* a pistol's magazine stays in until B / Y drops it */
    }
    if (s_gevrGexMag[gunHand] == GEVR_GEXMAG_IN && ammoDef == NULL)
    {
        /* a Bean gun: at its magazine's foot as drawn, nearer it than the two-handed hold */
        const f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
        const f32 rr = gevrGexReloadDistance(GEVR_RT_MAGRADIUS) * cm;
        f32 centre[3], well[3], held[3], d2 = 0.0f;
        s32 i;

        if (cm < 1e-6f || !(gevrBeanMagPoints(centre, well, held) & 1))
        {
            return FALSE;
        }
        for (i = 0; i < 3; i++)
        {
            d2 += (off[i] - centre[i]) * (off[i] - centre[i]);
        }
        return d2 <= rr * rr && gevrMagNearerThanFore(sqrtf(d2) / cm);
    }
    if (s_gevrGexMag[gunHand] == GEVR_GEXMAG_IN)
    {
        const GexWeaponDef *def = gevrGexWeaponForHand(gunHand);
        if (def != NULL && def->compact)
        {
            gevrGexPistolSupportAllowed();
            return s_gevrPistolGripOwner == GEVR_GEXGRIP_MAG;
        }
        /* at the magazine, before the two-handed hold can take the press */
        f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
        f32 gun[3], gr[3], gu[3], gb[3], mag[3], d2 = 0.0f;
        const f32 rr = s_gevrReloadTune[GEVR_RT_MAGRADIUS] * cm;
        s32 i;

        if (!gevrGripAxesRaw(1-gunHand, gun, gr, gu, gb))
        {
            return FALSE;
        }
        gevrReloadMagPoint(gun, gr, gu, gb, cm, TRUE, mag);
        for (i = 0; i < 3; i++)
        {
            d2 += (off[i] - mag[i]) * (off[i] - mag[i]);
        }
        return d2 <= rr * rr && gevrMagNearerThanFore(sqrtf(d2) / cm);
    }
    return s_gevrGexMag[gunHand] == GEVR_GEXMAG_OUT && gevrGexAtBelt(gunHand, off);
}

/* gun.c: where a GoldenEye X gun's magazine is (GEVR_GEXMAG_*), and the off hand's grip, camera space */
s32 gevrGexMagState(s32 hand, f32 off[3])
{
    f32 r[3], u[3], b[3];
    s32 st;

    if (hand < 0 || hand > 1 || !g_gevrStereo || g_CurrentPlayer == NULL || !gevrGexByHand(hand)
        || gevrGexWeaponForHand(hand) == NULL)   /* GE-X's hand holds it: a Bean gun's is the player's own */
    {
        return GEVR_GEXMAG_IN;
    }
    st = s_gevrGexMag[hand];
    if ((st == GEVR_GEXMAG_GRIPPED || st == GEVR_GEXMAG_INHAND) && off != NULL && !gevrGripAxesRaw(hand, off, r, u, b))
    {
        st = st == GEVR_GEXMAG_GRIPPED ? GEVR_GEXMAG_IN : GEVR_GEXMAG_OUT;
    }
    return st;
}

/* gun.c: where a Bean gun's magazine is (GEVR_GEXMAG_*), and the off hand's grip, camera space */
s32 gevrBeanMagState(s32 hand, f32 off[3])
{
    f32 r[3], u[3], b[3];
    s32 st;

    if (hand < 0 || hand > 1 || !g_gevrStereo || g_CurrentPlayer == NULL || !gevrBeanByHand(hand))
    {
        return GEVR_GEXMAG_IN;
    }
    st = s_gevrGexMag[hand];
    if ((st == GEVR_GEXMAG_GRIPPED || st == GEVR_GEXMAG_INHAND) && off != NULL && !gevrGripAxesRaw(hand, off, r, u, b))
    {
        st = st == GEVR_GEXMAG_GRIPPED ? GEVR_GEXMAG_IN : GEVR_GEXMAG_OUT;
    }
    return st;
}

/* gun.c: where a Bean gun's magazine in the off hand has its palm (Gun fit's
 * held magazine: cm right, up, back of the off hand's grip), camera space */
s32 gevrBeanHeldPalm(f32 out[3])
{
    extern float *gevrBeanMagFit(s32 item, s32 which);
    const s32 gunHand = gevrReloadSupportGun();
    /* the primary hand reloading a gun in the other holds it its own way (gun.c) */
    const f32 *fit = gevrBeanMagFit(getCurrentPlayerWeaponId(gunHand), gunHand == GUNLEFT ? 2 : 0);
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 off[3], r[3], u[3], b[3];
    s32 i;

    if (!gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = off[i] + (fit[0] * r[i] + fit[1] * u[i] + fit[2] * b[i]) * cm;
    }
    return TRUE;
}

/* gun.c: the label over a GoldenEye X gun with a magazine, in play (gevrReloadLabelFor) */
s32 gevrReloadLabel(s32 hand)
{
    if (hand < 0 || hand > 1 || !gevrHandReloadActive() || g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state || g_CurrentPlayer->mpmenuon
        || !gevrGexByHand(hand))
    {
        return GEVR_RELOAD_LABEL_NONE;
    }
    if (s_gevrRack[hand].pending > 0)
    {
        return GEVR_RELOAD_LABEL_RACK + gevrRackKind(hand);   /* _RACK, _BOLT, _PUMP: gevrRackKind's order */
    }
    if (!gevrReloadHasMagazine(hand))
    {
        return GEVR_RELOAD_LABEL_NONE;
    }
    return gevrReloadLabelFor(gevrGexWeaponForHand(hand) != NULL ? gevrGexMagState(hand, NULL) : gevrBeanMagState(hand, NULL),
                              g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine,
                              get_ammo_in_hands_weapon(hand), s_gevrGexSeatedTicks[hand]);
}

/*
 * Hand reload (user: melee swings sounded while reloading): a hand that is
 * reloading does not swing - the off hand with the magazine, or on its way
 * to the belt for one; either hand with its grip held while a gun is out
 * to reload; a gun whose magazine is out, on its way to the belt. Bare
 * hands still punch, fists clenched or not.
 */
s32 gevrReloadHoldsHand(s32 ctrl)
{
    extern _Bool get_button_state(int hand_index, const char *button_name);
    s32 hand = ctrl ? GUNRIGHT : GUNLEFT;

    if (!gevrHandReloadEnabled() || !g_gevrStereo || g_CurrentPlayer == NULL || ctrl < 0 || ctrl > 1)
    {
        if (ctrl >= 0 && ctrl < 2)
        {
            s_gevrBeltMeleeTaken[ctrl] = FALSE;
        }
        return FALSE;
    }
    if (ctrl == gevrReloadSupportGun() && (s_gevrMagGrab != 0 || s_gevrGexMag[gevrReloadSupportGun()] != GEVR_GEXMAG_IN || s_gevrGexGripSpent
                                           || s_gevrRack[gevrReloadSupportGun()].held))
    {
        return TRUE;
    }
    if (gevrReloadBeltReach(ctrl))
    {
        return TRUE;
    }
    if (get_button_state(ctrl, "grip") && gevrManualReloadOn(hand))
    {
        return TRUE;
    }
    return s_gevrGexMag[hand] == GEVR_GEXMAG_OUT;
}

/*
 * Gun fit's reload mode (port/src/input.c; user: the guessed places were
 * off): with Hand reload on and a magazine-fed gun alone in the gun hand,
 * the player shows where the magazine is taken (the off hand at it, the
 * left trigger) and where the belt is (the off hand at it, Y); the
 * readout gives how far the hand is from each.
 */
s32 gevrReloadFitAvailable(void)
{
    s32 gunHand, item;

    if (!gevrHandReloadEnabled() || !g_gevrStereo || g_CurrentPlayer == NULL)
    {
        return FALSE;
    }
    /* the gun the hands reload, either hand (user, 2026-11-22: a gun in the left
     * hand, the right bare, had no reload fit); its controller is the other's */
    gunHand = gevrReloadSupportGun();
    item = getCurrentPlayerWeaponId(gunHand);
    return gevrReloadGun(item) && (gevrGexByHand(gunHand) || (VrGexGuns && gevrReloadMagazineFed(item)))
        && !gevrReloadGun(getCurrentPlayerWeaponId(1 - gunHand));
}

void gevrReloadFitSetGrab(void)
{
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    const s32 gunHand = gevrReloadSupportGun();
    const f32 sideways = (VrLeftHandedMode != (gunHand == GUNLEFT)) ? -1.0f : 1.0f;   /* gevrReloadMagPoint's */
    f32 gun[3], gr[3], gu[3], gb[3], off[3], r[3], u[3], b[3], d[3];
    f32 *g = gevrGexHeld(gunHand) ? gevrGexGrabFit(getCurrentPlayerWeaponId(gunHand))
           : gevrFitLook(gunHand) == 2 ? VrBeanReloadGrab : VrReloadGrab[0];
    s32 i;

    if (cm < 1e-6f || !gevrGripAxesRaw(1 - gunHand, gun, gr, gu, gb) || !gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = (off[i] - gun[i]) / cm;
    }
    if (gevrGexHeld(gunHand))
    {
        f32 mag[3];
        if (gevrGexPistolPoint(FALSE, mag))
        {
            for (i=0; i<3; i++) d[i] = (off[i]-mag[i])/cm;
            g[0] += sideways * (d[0]*gr[0] + d[1]*gr[1] + d[2]*gr[2]);
            g[1] += d[0]*gu[0] + d[1]*gu[1] + d[2]*gu[2];
            g[2] += d[0]*gb[0] + d[1]*gb[1] + d[2]*gb[2];
            return;
        }
    }
    g[0] = sideways * (d[0] * gr[0] + d[1] * gr[1] + d[2] * gr[2]);
    g[1] = d[0] * gu[0] + d[1] * gu[1] + d[2] * gu[2];
    g[2] = d[0] * gb[0] + d[1] * gb[1] + d[2] * gb[2];
    sysLogPrintf(LOG_NOTE, "stereo: reload fit, the magazine at %.1f right %.1f up %.1f back of the grip (%s)",
                 g[0], g[1], g[2], gevrGexHeld(gunHand) ? "GoldenEye X" : gevrFitLook(gunHand) == 2 ? "Bean" : "GoldenEye");
}

void gevrReloadFitSetBelt(void)
{
    const s32 ctrl = gevrReloadSupportGun();   /* the reloading hand's controller */
    f32 off[3], r[3], u[3], b[3];

    if (gevrGripAxesRaw(ctrl, off, r, u, b)
        && gevrReloadBeltLocal(ctrl, off, VrReloadBelt))
    {
        sysLogPrintf(LOG_NOTE, "stereo: reload fit, the belt %.0f below %.0f out %.0f ahead",
                     VrReloadBelt[0], VrReloadBelt[1], VrReloadBelt[2]);
    }
}

/* the readout: the off hand from the magazine's place and the belt, cm, or -1 */
void gevrReloadFitDistances(f32 *grab, f32 *belt)
{
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 gun[3], gr[3], gu[3], gb[3], off[3], r[3], u[3], b[3], mag[3], d2 = 0.0f;
    s32 i;

    const s32 gunHand = gevrReloadSupportGun();

    *grab = *belt = -1.0f;
    if (cm < 1e-6f || !gevrGripAxesRaw(1 - gunHand, gun, gr, gu, gb) || !gevrGripAxesRaw(gunHand, off, r, u, b))
    {
        return;
    }
    gevrReloadMagPoint(gun, gr, gu, gb, cm, gevrGexHeld(gunHand), mag);
    if (gevrBeanByHand(gunHand))
    {
        f32 well[3], held[3];
        if (!(gevrBeanMagPoints(mag, well, held) & 1)) return;
    }
    for (i = 0; i < 3; i++)
    {
        d2 += (off[i] - mag[i]) * (off[i] - mag[i]);
    }
    *grab = sqrtf(d2) / cm;
    *belt = sqrtf(gevrBeltDist2(gunHand, off));
}

/* gun.c: where a GoldenEye X magazine in the off hand has its palm (VrGexHeldMag), camera space */
s32 gevrGexHeldPalm(f32 out[3])
{
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 off[3], r[3], u[3], b[3];
    s32 i;

    if (!gevrGripAxesRaw(gevrReloadSupportGun(), off, r, u, b))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = off[i] + (VrGexHeldMag[0] * r[i] + VrGexHeldMag[1] * u[i] + VrGexHeldMag[2] * b[i]) * cm;
    }
    return TRUE;
}

/* lv.c: B or Y where the game would have reloaded: a GoldenEye X gun drops its magazine out */
void gevrGexDropMagazine(s32 hand)
{
    /* not a rocket: one and done, there is nothing to top off by dropping it (user) */
    if (hand < 0 || hand > 1 || g_CurrentPlayer == NULL || !gevrGexByHand(hand)
        || gevrReloadSingleRound(hand) || (gevrBeanMagKind(hand) & 2)
        || (s_gevrGexMag[hand] != GEVR_GEXMAG_IN && s_gevrGexMag[hand] != GEVR_GEXMAG_GRIPPED))
    {
        return;
    }
    gevrGexMagOut(hand, GEVR_GEXMAG_OUT, "dropped out (button)");
}

/*
 * gevrStereoTwoHandUpdate: with Hand reload on, the off hand gripping at a
 * magazine-fed gun's magazine is taking the magazine, not holding the gun
 * (user: the KF7's pull took the two-handed hold instead). It leaves that
 * press to the reload, from the press until the grip is let go.
 */
s32 gevrReloadClaimsOffHand(void)
{
    const s32 gunHand = gevrReloadSupportGun();
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 gun[3], gr[3], gu[3], gb[3], off[3], orr[3], ou[3], ob[3], mag[3];
    f32 dist2 = 0.0f;
    s32 right;
    s32 i;

    if (s_gevrMagGrab != 0 || gevrGexClaimsOffHand())
    {
        return TRUE;
    }
    if (gevrGexByHand(gunHand)) return FALSE;
    if (!gevrHandReloadEnabled() || !VrGexGuns || !g_gevrStereo || g_CurrentPlayer == NULL
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()) || cm < 1e-6f
        || !gevrGripAxesRaw(1-gunHand, gun, gr, gu, gb) || !gevrGripAxesRaw(gunHand, off, orr, ou, ob))
    {
        return FALSE;
    }
    right = getCurrentPlayerWeaponId(gunHand);
    if (!gevrReloadGun(right) || !gevrReloadMagazineFed(right) || gevrReloadGun(getCurrentPlayerWeaponId((1-gunHand))))
    {
        return FALSE;
    }
    gevrReloadMagPoint(gun, gr, gu, gb, cm, gevrGexHeld(gunHand), mag);
    for (i = 0; i < 3; i++)
    {
        dist2 += (off[i] - mag[i]) * (off[i] - mag[i]);
    }
    return dist2 <= s_gevrReloadTune[GEVR_RT_MAGRADIUS] * cm * s_gevrReloadTune[GEVR_RT_MAGRADIUS] * cm
        && gevrMagNearerThanFore(sqrtf(dist2) / cm);
}

/* Real rounds are reserved at pickup: one, or a speedloader's as many as fit
 * and the reserve has (gevrGexPickupRounds). Insertion adds them all; abandoning
 * them uses the same captured-ammo refund path as a partial magazine. */
static void gevrGexRoundTick(s32 gunHand, f32 cm, const f32 grip0[3], s32 grip, s32 fresh)
{
    const s32 roundItem = getCurrentPlayerWeaponId(gunHand);   /* GoldenEye X's gun, or a Bean one (a shotgun's shell) */
    WeaponStats *stats = get_ptr_item_statistics(roundItem);
    struct hand *hand = &g_CurrentPlayer->hands[gunHand];
    s32 *state = &s_gevrGexMag[gunHand];
    f32 centre[3], well[3], held[3], off[3], distance2=0;
    const f32 radius = gevrGexReloadDistance(GEVR_RT_SEAT)*cm;
    const s32 points = gevrReloadPoints(centre,well,held);
    gevrReloadOffHandAt(gunHand, grip0, off);   /* with Bean's arm, the palm (above) */
    /* These guns have no removable magazine. Idle must stay IN so existing
     * fire/melee gates do not treat the gun as permanently disassembled. */
    if (*state != GEVR_GEXMAG_INHAND) *state = GEVR_GEXMAG_IN;
    /* the pump (gevr_rack.h): shells in on an empty chamber wait for it. A fresh grip
     * at the shells is for a shell first: the saddle is within the fore-end's reach. */
    const s32 take = grip && fresh && !s_gevrGexGripSpent && *state != GEVR_GEXMAG_INHAND
        && gevrReloadRoundAtHand(gunHand, off) && gevrReloadPickup(gunHand) > 0;
    if (*state == GEVR_GEXMAG_IN && s_gevrRack[gunHand].pending > 0 && (s_gevrRack[gunHand].held || !take)
        && gevrRackRun(gunHand, grip, fresh)) {
        s_gevrMagGrab = 0;
        return;
    }
    if (*state == GEVR_GEXMAG_INHAND) {
        for (s32 i=0;i<3;i++) distance2 += (held[i]-well[i])*(held[i]-well[i]);
        static s32 s_told;
        if ((s_told++ % 30) == 0)
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, %d round(s) held, tip %.1f cm from the entrance (seat %.1f cm, points %d)",
                         s_gevrGexHeldRounds, sqrtf(distance2) / cm, radius / cm, points);
        if (!grip) {
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, %d round(s) let go %.1f cm from the entrance", s_gevrGexHeldRounds, sqrtf(distance2) / cm);
            s_told = 0;
            gevrGexMagazineFalls(gunHand,TRUE); gevrGexHeldDropped();
            *state=GEVR_GEXMAG_IN;
        } else if ((points&3)==3 && distance2 <= radius*radius) {
            sysLogPrintf(LOG_NOTE, "stereo: hand reload, %d round(s) inserted (%d loaded before)", s_gevrGexHeldRounds, hand->weapon_ammo_in_magazine);
            s_told = 0;
            if (s_gevrGexHeldRounds > 0
                && hand->weapon_ammo_in_magazine + s_gevrRack[gunHand].pending + s_gevrGexHeldRounds <= stats->MagSize) {
                if (!(gevrRackGun(gunHand) && gevrRackAdd(&s_gevrRack[gunHand], s_gevrGexHeldRounds)))
                    hand->weapon_ammo_in_magazine += s_gevrGexHeldRounds;
                /* GE draws a loaded rocket as its own prop at the tube (gun.c
                 * gunUpdateAttachedRocket), made by its reload's ammo move; this
                 * insertion bypasses that move, so make it here too. */
                if (roundItem == ITEM_ROCKETLAUNCH) currentPlayerCreateRocket(gunHand);
                s_gevrGexHeldRounds=-1; gevrGexMagazineReady(gunHand); gevrGexBuzz(0.6f);
            } else gevrGexHeldDropped();
            *state=GEVR_GEXMAG_IN; s_gevrGexGripSpent=TRUE;
        }
    } else if (take) {
        const s32 rounds = gevrReloadPickup(gunHand);
        g_CurrentPlayer->ammoheldarr[stats->AmmoType] -= rounds;
        s_gevrGexHeldAmmoType=stats->AmmoType; s_gevrGexHeldRounds=rounds;
        *state=GEVR_GEXMAG_INHAND; s_gevrGexHeldGun=gunHand; gevrGexBuzz(0.4f);
        sysLogPrintf(LOG_NOTE, "stereo: hand reload, %d round(s) taken at the %s (item %d, %d loaded, %d left)",
                     rounds, gevrReloadSaddleDist(gunHand, off) >= 0.0f ? "gun's own shells" : "belt", roundItem,
                     hand->weapon_ammo_in_magazine, g_CurrentPlayer->ammoheldarr[stats->AmmoType]);
    } else if (grip && fresh) {
        /* why a fresh grip took nothing: away from the belt, already full, or no reserve */
        sysLogPrintf(LOG_NOTE, "stereo: hand reload, grip took no round: %.1f cm from the belt, %.1f from the gun's shells, spent %d, %d/%d loaded, %d in reserve",
                     sqrtf(gevrBeltDist2(gunHand, off)), gevrReloadSaddleDist(gunHand, off), s_gevrGexGripSpent,
                     hand->weapon_ammo_in_magazine, stats->MagSize, g_CurrentPlayer->ammoheldarr[stats->AmmoType]);
    }
    s_gevrMagGrab=0;
}

/*
 * A light pulse as a hand comes onto a reload spot (user, 2026-11-28: "we need
 * some haptic feedback when we hover on the reload points, the pump to
 * shotgun, or magazines by our hip to let you know that you're on the spot"):
 * the rack's (a slide, a bolt handle, the pump), a shotgun's shell on its
 * saddle, the magazine or round at either hip, and the gun's well with a
 * magazine in the hand. The tests the rings are coloured by, once on arriving,
 * each spot and controller. The off hand's controller has the gun's index
 * (gevrOffHandGripBuzz).
 */
static void gevrReloadHoverBuzz(void)
{
    extern void vrHapticsGetRumble(int id, float *amp, float *dur, float *freq);
    extern s32 trigger_haptic_vibration_freq_c(int hand_index, float amplitude, float duration, float frequency);
    extern int vr_haptics_ready(void);
    static s32 s_was[2][4];
    const s32 gunHand = gevrReloadSupportGun();
    s32 on[2][4] = {{FALSE}};
    s32 ctrl, k, held, rounds, hover;
    f32 at[3];

    if (gunHand == GUNRIGHT || gunHand == GUNLEFT)
    {
        on[gunHand][0] = gevrRackPointShown(gunHand, at, &held) && (held || gevrRackPointHover(gunHand));
        on[gunHand][1] = gevrReloadSaddleShown(gunHand, at, &hover) && hover;
        on[gunHand][3] = gevrReloadSeatHover(at);
    }
    for (ctrl = 0; ctrl < 2; ctrl++)
    {
        on[ctrl][2] = gevrReloadBeltHover(ctrl) || (gevrReloadBeltRound(ctrl, &rounds, &hover) >= 0 && hover);
    }
    for (ctrl = 0; ctrl < 2; ctrl++)
    {
        for (k = 0; k < 4; k++)
        {
            if (on[ctrl][k] && !s_was[ctrl][k] && vr_haptics_ready())
            {
                f32 amp, dur, freq;

                vrHapticsGetRumble(1008 /* GEVR_ACTION_RELOAD_HOVER, vr_haptics.h */, &amp, &dur, &freq);
                if (amp > 0.0f && dur > 0.0f) trigger_haptic_vibration_freq_c(ctrl, amp, dur, freq);
            }
            s_was[ctrl][k] = on[ctrl][k];
        }
    }
}

void gevrHandReloadTick(void)
{
    extern _Bool get_button_state(int hand_index, const char *button_name);
    static f32 s_magGrabUp;      /* where along the gun's up it was taken, view units */
    static s32 s_gripWas[2];
    static s32 s_crossArmed[2];  /* per controller: on its own side since its last cross */
    static s32 s_beltArmed[2];   /* per controller: away from its hip/belt since its last reload */
    f32 cm = GEVR_UNITS_PER_METRE * D_800364CC / 100.0f;
    f32 gun[3], gr[3], gu[3], gb[3], off[3], orr[3], ou[3], ob[3];
    s32 right, left, grip, ctrl, i;

    /* Remote contexts must not clear the local player's held magazine or
     * refund its rounds into a remote player's reserve. */
    if (netIsActive() && get_cur_playernum() != netGetLocalSlot()) return;
    gevrReloadTuneRead();
    if (s_gevrReloadSeatTicks > 0) s_gevrReloadSeatTicks -= g_ClockTimer;
    for (i = 0; i < 2; i++)
    {
        if (s_gevrGexSeatedTicks[i] > 0) s_gevrGexSeatedTicks[i] -= g_ClockTimer;
        gevrRackTick(&s_gevrRack[i], g_ClockTimer);
    }
    if (!gevrHandReloadEnabled() || !g_gevrStereo) gevrReloadInventoryRelease();
    if (g_CurrentPlayer != NULL && g_CurrentPlayer->bonddead) gevrReloadInventoryReset();
    if (!gevrHandReloadEnabled() || !g_gevrStereo || g_CurrentPlayer == NULL || g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state != 0 || g_CurrentPlayer->mpmenuon
        || g_PlayerIsInTank == 1 || gevrSpectating() || gevrCoopLocalDowned()
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()) || cm < 1e-6f
        || !gevrGripAxesRaw(1, gun, gr, gu, gb) || !gevrGripAxesRaw(0, off, orr, ou, ob))
    {
        s_gevrMagGrab = 0;
        s_gevrGexGripSpent = FALSE;
        s_crossArmed[0] = s_crossArmed[1] = FALSE;
        s_beltArmed[0] = s_beltArmed[1] = FALSE;
        s_gevrBeltMeleeTaken[0] = s_gevrBeltMeleeTaken[1] = FALSE;
        if (s_gevrGexMag[s_gevrGexHeldGun] == GEVR_GEXMAG_INHAND && g_CurrentPlayer != NULL)
        {
            gevrGexHeldDropped();
        }
        for (i = 0; i < 2; i++)
        {
            /* out of play with a magazine in the hand: it drops */
            s_gevrGexMag[i] = s_gevrGexMag[i] == GEVR_GEXMAG_GRIPPED ? GEVR_GEXMAG_IN
                            : s_gevrGexMag[i] == GEVR_GEXMAG_INHAND ? GEVR_GEXMAG_OUT : s_gevrGexMag[i];
            /* ... and a slide in the hand is let go where it is (its rounds wait on) */
            s_gevrRack[i].held = s_gevrRack[i].cocked = 0;
            s_gevrRack[i].pull = 0.0f;
        }
        return;
    }
    gevrReloadHoverBuzz();
    right = getCurrentPlayerWeaponId(GUNRIGHT);
    left = getCurrentPlayerWeaponId(GUNLEFT);
    for (i = 0; i < 2; i++)
    {
        /* Equipping the formerly free hand ends its physical magazine hold. */
        if ((i != gevrReloadSupportGun() || gevrReloadGun(getCurrentPlayerWeaponId(1-i)))
            && (s_gevrGexMag[i] == GEVR_GEXMAG_GRIPPED || s_gevrGexMag[i] == GEVR_GEXMAG_INHAND))
        {
            if (s_gevrGexMag[i] == GEVR_GEXMAG_INHAND)
            {
                gevrGexMagazineFalls(i, TRUE);
                gevrGexHeldDropped();
                s_gevrGexMag[i] = GEVR_GEXMAG_OUT;
            }
            else s_gevrGexMag[i] = GEVR_GEXMAG_IN;
        }
        if (!gevrGexByHand(i) || s_gevrGexMagItem[i] != getCurrentPlayerWeaponId(i))
        {
            if (i == s_gevrGexHeldGun && s_gevrGexMag[i] == GEVR_GEXMAG_INHAND)
            {
                gevrGexHeldDropped();
            }
            const s32 item = getCurrentPlayerWeaponId(i);
            /* another gun in the hand with no stow between (gevrReloadStow keeps a
             * waiting magazine with its gun): the rounds back to the old gun's reserve */
            if (s_gevrRack[i].pending > 0 && s_gevrGexMagItem[i] >= 0)
            {
                g_CurrentPlayer->ammoheldarr[get_ptr_item_statistics(s_gevrGexMagItem[i])->AmmoType] += s_gevrRack[i].pending;
            }
            memset(&s_gevrRack[i], 0, sizeof(s_gevrRack[i]));
            s_gevrGexMag[i] = gevrReloadGun(item) && s_gevrStoredMag[i][item].valid
                && s_gevrStoredMag[i][item].missing ? GEVR_GEXMAG_OUT : GEVR_GEXMAG_IN;
            s_gevrGexMagItem[i] = getCurrentPlayerWeaponId(i);
        }
        /* the chamber: empty once the gun has run dry with its magazine in */
        if (gevrRackGun(i))
        {
            gevrRackNote(&s_gevrRack[i], s_gevrGexMag[i] == GEVR_GEXMAG_IN || s_gevrGexMag[i] == GEVR_GEXMAG_GRIPPED,
                         g_CurrentPlayer->hands[i].weapon_ammo_in_magazine);
            /* the pump shotgun: a shot fired, the shells left wait for the pump */
            if (gevrRackEveryShot(i)
                && gevrRackShot(&s_gevrRack[i], s_gevrGexMag[i] == GEVR_GEXMAG_IN, &g_CurrentPlayer->hands[i].weapon_ammo_in_magazine))
            {
                sysLogPrintf(LOG_NOTE, "stereo: hand reload, a shot: %d shell(s) wait for the pump", s_gevrRack[i].pending);
            }
        }
    }

    /* Bean's models with no gun that reloads by hand out: nothing here is the
     * player's to do, and the game reloads as it does with hand reload off. */
    if (!VrGexGuns && !gevrReloadItemByHand(right) && !gevrReloadItemByHand(left))
    {
        s_gevrMagGrab = 0;
        s_gevrGexGripSpent = FALSE;
        s_crossArmed[0] = s_crossArmed[1] = FALSE;
        s_beltArmed[0] = s_beltArmed[1] = FALSE;
        s_gevrBeltMeleeTaken[0] = s_gevrBeltMeleeTaken[1] = FALSE;
        s_gripWas[0] = get_button_state(0, "grip");
        s_gripWas[1] = get_button_state(1, "grip");
        return;
    }

    /* The gun and the free controller may be in either logical slot. */
    {
        const s32 gunHand = gevrReloadSupportGun();
        const f32 *reloadGun = gunHand == GUNRIGHT ? gun : off;
        const f32 *reloadOff = gunHand == GUNRIGHT ? off : gun;
        const f32 *reloadRight = gunHand == GUNRIGHT ? gr : orr;
        const f32 *reloadUp = gunHand == GUNRIGHT ? gu : ou;
        const f32 *reloadBack = gunHand == GUNRIGHT ? gb : ob;
        const s32 reloadItem = getCurrentPlayerWeaponId(gunHand);
        const s32 otherItem = getCurrentPlayerWeaponId(1-gunHand);
        /* A single magazine-fed gun, with the opposite hand free to take it. */
        grip = get_button_state(gunHand, "grip");
        if (!grip)
        {
            s_gevrGexGripSpent = FALSE;
        }
        if (gevrGexByHand(gunHand) && gevrReloadSingleRound(gunHand) && !gevrReloadGun(otherItem))
            gevrGexRoundTick(gunHand,cm,reloadOff,grip,!s_gripWas[gunHand]);
        else if (gevrGexByHand(gunHand) && !gevrReloadGun(otherItem))
        {
            /* the magazine where the player set it (Gun fit's reload mode); the seat as drawn (gun.c) */
            f32 mag[3], centre[3], well[3], held[3], dist2 = 0.0f, seatd2 = 0.0f, upnow = 0.0f, pulled;
            const f32 seat2 = gevrGexReloadDistance(GEVR_RT_SEAT) * cm * gevrGexReloadDistance(GEVR_RT_SEAT) * cm;
            const s32 have = gevrReloadPoints(centre, well, held);
            s32 *st = &s_gevrGexMag[gunHand];
            f32 handAt[3];   /* the off hand's place: its grip, or with Bean's arm its palm */

            gevrReloadOffHandAt(gunHand, reloadOff, handAt);
            /* a Bean launcher's rocket is its magazine, and fired it is gone: the
             * empty launcher's is out, with nothing to drop */
            if (*st == GEVR_GEXMAG_IN && (gevrBeanMagKind(gunHand) & 2)
                && g_CurrentPlayer->hands[gunHand].weapon_ammo_in_magazine <= 0)
            {
                *st = GEVR_GEXMAG_OUT;
            }

            if (gevrGexWeaponForHand(gunHand) != NULL)
            {
                gevrReloadMagPoint(reloadGun, reloadRight, reloadUp, reloadBack, cm, TRUE, mag);
            }
            else
            {
                /* a Bean gun's magazine is taken at its foot, as drawn */
                memcpy(mag, (have & 1) ? centre : reloadGun, sizeof(mag));
            }
            for (i = 0; i < 3; i++)
            {
                dist2 += (handAt[i] - mag[i]) * (handAt[i] - mag[i]);
                upnow += (reloadOff[i] - reloadGun[i]) * reloadUp[i];
                seatd2 += (have & 2) ? (held[i] - well[i]) * (held[i] - well[i]) : 1e9f;
            }
            if (grip && !s_gripWas[gunHand])
            {
                sysLogPrintf(LOG_NOTE, "stereo: hand reload, grip %.1f cm from the magazine, %.1f from the belt, state %d",
                             sqrtf(dist2) / cm, sqrtf(gevrBeltDist2(gunHand, handAt)), *st);
            }
            pulled = gevrGexPullAmount(gevrReloadPullsUp(gunHand), s_magGrabUp, upnow, gevrGexReloadDistance(GEVR_RT_PULL) * cm);
            if (*st == GEVR_GEXMAG_IN && s_gevrRack[gunHand].pending > 0)
            {
                /* the third step: the off hand takes the slide or the bolt handle, pulls back and lets go */
                gevrRackRun(gunHand, grip, !s_gripWas[gunHand]);
            }
            else switch (*st)
            {
                case GEVR_GEXMAG_IN:
                    if (grip && !s_gripWas[gunHand] && !s_gevrGexGripSpent && !gevrStereoTwoHandGrip()
                        && gevrGexClaimsOffHand())
                    {
                        *st = GEVR_GEXMAG_GRIPPED;
                        s_magGrabUp = upnow;
                        gevrOffHandGripBuzz();
                        sysLogPrintf(LOG_NOTE, "stereo: hand reload, the magazine taken hold of");
                    }
                    break;
                case GEVR_GEXMAG_GRIPPED:
                    if (!grip)
                    {
                        *st = GEVR_GEXMAG_IN;
                    }
                    else if (pulled >= 1.0f)
                    {
                        gevrGexMagOut(gunHand, GEVR_GEXMAG_INHAND, "pulled out");
                    }
                    break;
                case GEVR_GEXMAG_INHAND:
                    if (seatd2 > 4.0f * seat2 && seatd2 < 1e8f)
                    {
                        s_gevrGexSeatArmed = TRUE;
                    }
                    if (!grip)
                    {
                        *st = GEVR_GEXMAG_OUT;
                        gevrGexMagazineFalls(gunHand, TRUE);
                        sysLogPrintf(LOG_NOTE, "stereo: hand reload, the magazine dropped (%d rounds back)",
                                     s_gevrGexHeldRounds > 0 ? s_gevrGexHeldRounds : 0);
                        gevrGexHeldDropped();
                    }
                    else if (s_gevrGexSeatArmed && seatd2 <= seat2)
                    {
                        gevrGexMagIn(gunHand, "pushed in", s_gevrGexHeldRounds);
                        s_gevrGexHeldRounds = -1;
                        s_gevrGexGripSpent = TRUE;
                        /* on an empty chamber it is not ready yet: its rounds wait for the rack */
                        if (gevrRackGun(gunHand)
                            && gevrRackHold(&s_gevrRack[gunHand], &g_CurrentPlayer->hands[gunHand].weapon_ammo_in_magazine))
                        {
                            s_gevrGexSeatedTicks[gunHand] = 0;
                            sysLogPrintf(LOG_NOTE, "stereo: hand reload, %d rounds wait for the rack", s_gevrRack[gunHand].pending);
                        }
                    }
                    break;
                case GEVR_GEXMAG_OUT:
                    if (grip && !s_gripWas[gunHand] && gevrGexAtBelt(gunHand, handAt) && get_ammo_in_hands_weapon(gunHand) > 0)
                    {
                        *st = GEVR_GEXMAG_INHAND; s_gevrGexHeldGun = gunHand;
                        s_gevrGexSeatArmed = TRUE;
                        s_gevrGexHeldRounds = -1;   /* a fresh one */
                        gevrGexBuzz(0.4f);
                        sysLogPrintf(LOG_NOTE, "stereo: hand reload, a magazine taken at the belt");
                    }
                    break;
            }
            s_gevrMagGrab = 0;
        }
        else if (VrGexGuns && gevrReloadGun(reloadItem) && gevrReloadMagazineFed(reloadItem) && !gevrReloadGun(otherItem))
        {
            f32 mag[3], d[3], dist2 = 0.0f, upnow = 0.0f;

            gevrReloadMagPoint(reloadGun, reloadRight, reloadUp, reloadBack, cm, FALSE, mag);
            for (i = 0; i < 3; i++)
            {
                d[i] = reloadOff[i] - mag[i];
                dist2 += d[i] * d[i];
                upnow += (reloadOff[i] - reloadGun[i]) * reloadUp[i];
            }
            if (grip && !s_gripWas[gunHand] && !gevrStereoTwoHandGrip()
                && dist2 <= s_gevrReloadTune[GEVR_RT_MAGRADIUS] * cm * s_gevrReloadTune[GEVR_RT_MAGRADIUS] * cm
                && gevrMagNearerThanFore(sqrtf(dist2) / cm))
            {
                s_gevrMagGrab = 1;
                gevrOffHandGripBuzz();
                s_magGrabUp = upnow;
            }
            else if (grip && s_gevrMagGrab == 1 && s_magGrabUp - upnow >= s_gevrReloadTune[GEVR_RT_PULL] * cm)
            {
                s_gevrMagGrab = 2;
                gevrHandReloadFire(gunHand, "magazine pulled");
            }
        }
        else
        {
            s_gevrMagGrab = 0;
        }
        if (!grip)
        {
            s_gevrMagGrab = 0;
        }
        s_gripWas[0] = get_button_state(0, "grip");
        s_gripWas[1] = get_button_state(1, "grip");

    }

    /* The fitted belt reloads every gun. Chest cross keeps its original
     * non-magazine-fed/dual-wielded guns; explicit magazine pulls still work. */
    for (ctrl = 0; ctrl < 2; ctrl++)
    {
        s32 hand = ctrl ? GUNRIGHT : GUNLEFT;
        s32 item = ctrl ? right : left;
        s32 other = ctrl ? left : right;
        const f32 *at = ctrl ? gun : off;
        f32 drop, side, ahead, loc[3];
        f32 beltDist2;
        s32 beltFire, beltWait;
        extern int gevrBodySlotBeltWait(int ctrl, int entered, int inside, int gripped);   /* gevr_bodyslots.c */
        extern int gevrBodySlotBusy(int ctrl);
        const f32 beltRadius = s_gevrReloadTune[GEVR_RT_BELTRADIUS];
        const f32 beltExit = beltRadius + GEVR_RELOAD_BELT_EXIT_CM;

        /* the belt and the chest cross reload a gun that reloads by hand: with
         * Bean's models every other gun is the game's own to reload */
        if (!gevrReloadItemByHand(item) || s_gevrGripGesture[ctrl] == 2
            || !gevrReloadBeltLocal(ctrl, at, loc))
        {
            s_crossArmed[ctrl] = FALSE;
            s_beltArmed[ctrl] = FALSE;
            gevrBodySlotBeltWait(ctrl, FALSE, FALSE, FALSE);   /* a waiting touch is dropped */
            continue;
        }
        drop = loc[0]; side = loc[1]; ahead = loc[2];
        /* a gun reloaded through its magazine has no chest cross, nor a GE-X-set
         * magazine-fed gun, whose pull it is; a Bean gun with nothing to take (the
         * sniper rifle: it would not reload at the chest, user 2026-11-18) keeps it */
        if (gevrGexByHand(hand) || (VrGexGuns && gevrReloadMagazineFed(item) && !gevrReloadGun(other)))
        {
            s_crossArmed[ctrl] = FALSE;
        }
        else if (side >= 0.0f)
        {
            s_crossArmed[ctrl] = TRUE;
        }
        else if (s_crossArmed[ctrl] && -side >= s_gevrReloadTune[GEVR_RT_CROSSSIDE]
                 && ahead <= s_gevrReloadTune[GEVR_RT_CROSSAHEAD] && drop >= 10.0f && drop <= 65.0f
                 && !gevrBodySlotBusy(ctrl))   /* a reach for the chest or the belt isn't a cross */
        {
            s_crossArmed[ctrl] = FALSE;
            gevrHandReloadFire(hand, "chest cross");
        }

        /* Reload uses the fitted belt sphere, not the broad grip-holster
         * zone. Leave by a margin before rearming so tracking jitter at
         * the sphere's edge cannot produce another reload or buzz. */
        beltDist2 = gevrBeltDist2(ctrl, at);
        beltFire = FALSE;
        if (beltDist2 > beltExit * beltExit)
        {
            s_beltArmed[ctrl] = TRUE;
        }
        else if (s_beltArmed[ctrl] && beltDist2 <= beltRadius * beltRadius)
        {
            s_beltArmed[ctrl] = FALSE;
            beltFire = TRUE;
        }
        /* body slots: the hip holster sits at the belt, so the touch waits a
         * moment and a squeeze meanwhile (holstering) drops it */
        beltWait = gevrBodySlotBeltWait(ctrl, beltFire, beltDist2 <= beltRadius * beltRadius,
                                        s_gevrGripGesture[ctrl] != 0 && !gevrReloadBeltHover(ctrl));
        if (beltWait >= 0)
        {
            beltFire = beltWait;
        }
        if (beltFire)
        {
            if (gevrReloadNeedsAmmo(hand))
            {
                if (gevrGexByHand(hand))
                {
                    gevrGexMagIn(hand, "loaded at the belt", -1);
                }
                else
                {
                    gevrHandReloadFire(hand, "belt reload");
                }
            }
        }
    }
}

/*
 * The panel is a wheel of categories (issue #10), as GTA V's: the other hand's
 * stick picks a category's wedge, and the triggers step through the guns in
 * it (input.c gevrWeaponPanelStep). Wedges sit at fixed compass points, so a
 * flick finds the same one every time; Perfect Dark's quick menu (pdvr
 * activemenutick.c) is as coarse, eight slots off the stick's direction.
 */
enum { GEVR_WC_PISTOLS, GEVR_WC_RIFLES, GEVR_WC_HEAVY, GEVR_WC_GADGETS, GEVR_WC_THROWN, GEVR_WC_COUNT };
#define GEVR_WC_SPAN (360.0f / GEVR_WC_COUNT)   /* each wedge's degrees, clockwise from up */
#define GEVR_WC_DEAD 0.5f       /* stick radius under which the highlight stays put (PD's returntimer) */
#define GEVR_WC_HYST 6.0f       /* degrees past a wedge's edge before it lets go */

s32 gevrWeaponCategory(s32 item)
{
    switch (item)
    {
        case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_RUGER:
        case ITEM_GOLDENGUN: case ITEM_SILVERWPPK: case ITEM_GOLDWPPK:
            return GEVR_WC_PISTOLS;
        case ITEM_SKORPION: case ITEM_AK47: case ITEM_UZI: case ITEM_MP5K:
        case ITEM_MP5KSIL: case ITEM_SPECTRE: case ITEM_M16: case ITEM_FNP90:
            return GEVR_WC_RIFLES;
        case ITEM_SHOTGUN: case ITEM_AUTOSHOT: case ITEM_SNIPERRIFLE: case ITEM_LASER:
        case ITEM_GRENADELAUNCH: case ITEM_ROCKETLAUNCH: case ITEM_TANKSHELLS:
            return GEVR_WC_HEAVY;
        case ITEM_UNARMED: case ITEM_FIST: case ITEM_KNIFE: case ITEM_THROWKNIFE:
        case ITEM_GRENADE: case ITEM_TIMEDMINE: case ITEM_PROXIMITYMINE:
        case ITEM_REMOTEMINE: case ITEM_PLASTIQUE:
            return GEVR_WC_THROWN;
        default:
            return GEVR_WC_GADGETS;
    }
}

typedef struct
{
    s32 n[GEVR_WC_COUNT];
    s32 idx[GEVR_WC_COUNT][GEVR_WP_MAX];   /* list indices, in list order */
    s32 last[2][GEVR_WC_COUNT];            /* per hand: the category's last highlight, item + 1 */
    s32 cat;                               /* the wedge under the stick, -1 in the dead zone */
} GevrWheel;
static GevrWheel s_gevrWc;

static s32 gevrWpItem(s32 hand, s32 i)
{
    return hand == GUNLEFT ? s_gevrWpList[i].left : s_gevrWpList[i].right;
}

static void gevrWheelGroup(s32 hand, s32 count)
{
    s32 i;
    for (i = 0; i < GEVR_WC_COUNT; i++) s_gevrWc.n[i] = 0;
    for (i = 0; i < count; i++)
    {
        s32 c = gevrWeaponCategory(gevrWpItem(hand, i));
        s_gevrWc.idx[c][s_gevrWc.n[c]++] = i;
    }
}

/* deg - the wedge's centre, in -180..180 */
static f32 gevrWheelRel(f32 deg, s32 cat)
{
    f32 r = deg - cat * GEVR_WC_SPAN;
    while (r >= 180.0f) r -= 360.0f;
    while (r < -180.0f) r += 360.0f;
    return r;
}

static s32 gevrWheelRemember(s32 hand, s32 index)
{
    s32 item = gevrWpItem(hand, index);
    s_gevrWc.last[hand][gevrWeaponCategory(item)] = item + 1;
    return index;
}

/* the category's last highlight if it is still listed, else its first item */
static s32 gevrWheelPick(s32 hand, s32 cat)
{
    s32 i;
    for (i = 0; i < s_gevrWc.n[cat]; i++)
    {
        if (gevrWpItem(hand, s_gevrWc.idx[cat][i]) + 1 == s_gevrWc.last[hand][cat]) return s_gevrWc.idx[cat][i];
    }
    return gevrWheelRemember(hand, s_gevrWc.idx[cat][0]);
}

/* on opening: the stick is idle and the equipped item is its category's highlight */
static void gevrWheelOpen(s32 hand, s32 count, s32 index)
{
    gevrWheelGroup(hand, count);
    s_gevrWc.cat = -1;
    if (index >= 0 && index < count) gevrWheelRemember(hand, index);
}

/* The other stick (right and up positive): the new highlight. Empty wedges are dead. */
static s32 gevrWheelStep(s32 hand, s32 index, f32 x, f32 y)
{
    f32 deg;
    s32 cat;

    if (x * x + y * y < GEVR_WC_DEAD * GEVR_WC_DEAD)
    {
        s_gevrWc.cat = -1;
        return index;
    }
    deg = atan2f(x, y) * (360.0f / M_TAU_F);
    if (deg < 0.0f) deg += 360.0f;
    cat = s_gevrWc.cat;
    if (cat >= 0 && fabsf(gevrWheelRel(deg, cat)) <= GEVR_WC_SPAN * 0.5f + GEVR_WC_HYST) return index;
    cat = (s32) (deg / GEVR_WC_SPAN + 0.5f) % GEVR_WC_COUNT;
    s_gevrWc.cat = cat;
    if (s_gevrWc.n[cat] == 0 || gevrWeaponCategory(gevrWpItem(hand, index)) == cat) return index;
    return gevrWheelPick(hand, cat);
}

/* A trigger while the wheel is up: the next (dir 1) or previous gun in the highlighted category. */
static s32 gevrWheelCycle(s32 hand, s32 index, s32 dir)
{
    s32 cat = gevrWeaponCategory(gevrWpItem(hand, index));
    s32 n = s_gevrWc.n[cat];
    s32 i;

    for (i = 0; i < n; i++)
    {
        if (s_gevrWc.idx[cat][i] == index)
        {
            return gevrWheelRemember(hand, s_gevrWc.idx[cat][((i + dir) % n + n) % n]);
        }
    }
    return index;
}

extern u16 *bondinvGetNameByIndex(s32 index);
extern s32 bondinvGetTextbyInvIndex(s32 index);
extern void bondinvSetCurEquippedItem(int current_item);
extern int bondinvGetCurEquippedItem(void);
extern void bondinvDetermineEquippedItem(void);
extern Gfx *sub_GAME_7F0A6EE8(Gfx *DL);   /* options.c: the watch item preview's RDP setup */
extern f32 get_xrotation_solo_watch_menu_for_item(ITEM_IDS item);
extern f32 get_yrotation_solo_watch_menu_for_item(ITEM_IDS item);
extern f32 get_horizontal_offset_on_solo_watch_menu_for_item(ITEM_IDS item);
extern f32 get_vertical_offset_on_solo_watch_menu_for_item(ITEM_IDS item);
extern f32 get_depth_offset_solo_watch_menu_inventory_page_for_item(ITEM_IDS item);
extern void sub_GAME_7F05DAE4(GUNHAND hand);
extern ModelFileHeader *g_gevrItemModelOverride;   /* gunfire.c set_enviro_fog_for_items_in_solo_watch_menu */
extern GunModelFileRecord gitem_structs[];

/*
 * The panel's own copy of the highlighted item's model, loaded as the stereo
 * arms load theirs (gunfire.c gevrLeftFistLoad): from gitem_structs, into a
 * buffer of its own, only when the highlight changes. The watch's draw would
 * load the item into the right hand's model slot instead, and the gun in the
 * hand changed as the list scrolled (user: keep the equipped weapon in hand
 * until release).
 */
#define GEVR_WP_MODELSIZE 0x40000
#define GEVR_WP_BUFSIZE   0x70000
static u8 *s_gevrWpModelBuf;
static struct texpool s_gevrWpModelPool;
static ModelFileHeader s_gevrWpModelHeader;
static s32 s_gevrWpModelItem = -1;
static s32 s_gevrWpModelStage = -1;
static s32 s_gevrWpModelOk;

static ModelFileHeader *gevrWeaponPanelModel(s32 item)
{
    ModelFileHeader *tmpl;
    char *name;

    static s32 s_gex = -1;

    if (item == s_gevrWpModelItem && s_gevrWpModelStage == bossGetStageNum() && s_gex == VrGexGuns)
    {
        return s_gevrWpModelOk ? &s_gevrWpModelHeader : NULL;
    }
    s_gex = VrGexGuns;
    s_gevrWpModelItem = item;
    s_gevrWpModelStage = bossGetStageNum();
    s_gevrWpModelOk = FALSE;

    if (item <= ITEM_UNARMED || item >= ITEM_IDS_MAX)
    {
        return NULL;
    }
    tmpl = gitem_structs[item].item_header;
    name = (char *) gitem_structs[item].item_file_name;
    if (tmpl == NULL || name == NULL)
    {
        return NULL;
    }
    if (s_gevrWpModelBuf == NULL)
    {
        s_gevrWpModelBuf = malloc(GEVR_WP_BUFSIZE);
        if (s_gevrWpModelBuf == NULL)
        {
            return NULL;
        }
    }

    s_gevrWpModelHeader = *tmpl;
    {
        /* GoldenEye X's models: its model, as the hand's is built (gun.c) */
        extern s32 gevrGexPanelPrepare(s32 item, ModelFileHeader *hdr);
        extern void gevrGexPanelDone(s32 loaded);
        const s32 gex = gevrGexPanelPrepare(item, &s_gevrWpModelHeader);

        texInitPool(&s_gevrWpModelPool, s_gevrWpModelBuf + GEVR_WP_MODELSIZE, GEVR_WP_BUFSIZE - GEVR_WP_MODELSIZE);
        load_object_fill_header(&s_gevrWpModelHeader, (u8 *) name, s_gevrWpModelBuf, GEVR_WP_MODELSIZE, &s_gevrWpModelPool);
        if (gex)
        {
            gevrGexPanelDone(s_gevrWpModelHeader.RootNode != NULL);
        }
    }
    modelCalculateRwDataLen(&s_gevrWpModelHeader);
    if (s_gevrWpModelHeader.RootNode == NULL)
    {
        sysLogPrintf(LOG_ERROR, "wpanel: model for item %d (%s) did not load", item, name);
        return NULL;
    }
    s_gevrWpModelOk = TRUE;
    sysLogPrintf(LOG_NOTE, "wpanel: item %d model %s, watch pose h %.1f v %.1f depth %.1f rot %.1f %.1f", item, name,
                 get_horizontal_offset_on_solo_watch_menu_for_item(item), get_vertical_offset_on_solo_watch_menu_for_item(item),
                 get_depth_offset_solo_watch_menu_inventory_page_for_item(item),
                 get_xrotation_solo_watch_menu_for_item(item), get_yrotation_solo_watch_menu_for_item(item));
    return &s_gevrWpModelHeader;
}

/*
 * The highlighted item's model, as the watch's inventory page draws it, in a
 * box of the panel. In VR fast3d stretches every 3D viewport over the whole eye
 * buffer (gfx_pc.cpp gfx_calc_and_set_viewport), so the box is put into the
 * projection instead: a scale and offset in clip space. The aspect is the box's
 * as it lands in the eye buffer (the game's 320x240 is stretched onto it).
 */
extern int vr_get_internal_render_width(void);
extern int vr_get_internal_render_height(void);

static Gfx *gevrDrawWeaponPanelModel(Gfx *gdl, s32 item, s32 x0, s32 y0, s32 w, s32 h)
{
    Mtx *proj = dynAllocateMatrix();
    u16 perspNorm;
    f32 pf[4][4];
    Mtxf rot;
    Mtxf cam;
    f32 hoff = get_horizontal_offset_on_solo_watch_menu_for_item(item);
    f32 voff = get_vertical_offset_on_solo_watch_menu_for_item(item);
    f32 depth = get_depth_offset_solo_watch_menu_inventory_page_for_item(item);
    f32 xrot = get_xrotation_solo_watch_menu_for_item(item);
    f32 yrot = get_yrotation_solo_watch_menu_for_item(item);
    f32 sw = (f32) viGetX();
    f32 sh = (f32) viGetY();
    f32 fbw = (f32) vr_get_internal_render_width();
    f32 fbh = (f32) vr_get_internal_render_height();
    f32 aspect = ((f32) w / (f32) h) * ((fbw > 0.0f && fbh > 0.0f) ? (fbw * sh) / (fbh * sw) : 1.0f);
    f32 sx = (f32) w / sw;
    f32 sy = (f32) h / sh;
    f32 cx = ((f32) x0 + (f32) w * 0.5f) / sw * 2.0f - 1.0f;
    f32 cy = 1.0f - ((f32) y0 + (f32) h * 0.5f + s_gevrWpTuneDy) / sh * 2.0f;
    s32 i;
    if (item == ITEM_FIST)
    {
        depth *= 0.35f;   /* never placed in the watch: the table's default 1000 showed a speck */
    }

    /* the watch spins it 2.5 degrees a frame (options.c D_80040B1C) */
    s_gevrWpSpin += (2.5f * speedgraphframes * M_TAU_F) / 360.0f;
    while (s_gevrWpSpin > M_PI_F) s_gevrWpSpin -= M_TAU_F;

    guPerspectiveF(pf, &perspNorm, s_gevrWpTuneFov, aspect, 10.0f, 10000.0f, 1.0f);
    for (i = 0; i < 4; i++)
    {
        pf[i][0] = pf[i][0] * sx + pf[i][3] * cx;
        pf[i][1] = pf[i][1] * sy + pf[i][3] * cy;
    }
    guMtxF2L(pf, proj);
    gSPPerspNormalize(gdl++, perspNorm);
    gSPMatrix(gdl++, osVirtualToPhysical(proj), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);

    matrix_4x4_set_rotation_around_y((yrot * M_TAU_F) / 360.0f, &rot);
    matrix_4x4_set_rotation_around_z(M_TAU_F - ((xrot * M_TAU_F) / 360.0f), &cam);
    matrix_4x4_multiply_in_place(&cam, &rot);
    matrix_4x4_set_lookat_target(&cam, cosf(s_gevrWpSpin) * depth, voff, sinf(s_gevrWpSpin) * depth + hoff,
                                 0.0f, voff, hoff, 0.0f, 1.0f, 0.0f);
    matrix_4x4_multiply_in_place(&cam, &rot);

    if (item == ITEM_FIST && gevrWeaponPanelLeft)
    {
        /* the left hand's own arm, the watch arm it swings (gevrDrawWeaponPanelArm) */
        gDPNoOpTag(gdl++, 0x565B0000);   /* VR_CULL_OFF_BEGIN */
        gdl = sub_GAME_7F0A6EE8(gdl);
        gSPSetGeometryMode(gdl++, G_ZBUFFER);
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
        gdl = gevrDrawWeaponPanelArm(gdl, &rot, voff, hoff, s_gevrWpTuneArmLen, s_gevrWpTuneArmZ, s_gevrWpTuneArmRoll);
        gSPClearGeometryMode(gdl++, G_ZBUFFER);
        gDPSetRenderMode(gdl++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
        gDPNoOpTag(gdl++, 0x565B0001);   /* VR_CULL_OFF_END */
        return gdl;
    }

    /* the in-hand HUD's colours (options.c draw_current_hand_item_and_ammo), not the watch's green */
    g_gevrItemModelOverride = gevrWeaponPanelModel(item);
    if (g_gevrItemModelOverride != NULL)
    {
        /*
         * Culling off, as the hands in lvlRender (issue #9): the watch's setup
         * (options.c sub_GAME_7F0A6EE8) culls back faces, and the N64's hand is
         * an open shell, so the spinning fist read as hollow in the panel while
         * the same model swung solid in the hand. The panel's layer has its own
         * depth buffer, so fast3d's back-face rule (#24) holds here too.
         */
        gDPNoOpTag(gdl++, 0x565B0000);   /* VR_CULL_OFF_BEGIN */
        gdl = sub_GAME_7F0A6EE8(gdl);
        /*
         * ... and with the depth test, which the watch's setup leaves off
         * (G_RM_OPA_SURF, no G_ZBUFFER): with the back faces drawn, the
         * inside of the shell painted over its outside in draw order and the
         * fist still read as hollow (user, 2026-10-02). The panel's layer has
         * a cleared depth buffer (gfx_opengl.cpp hud_P capture). Cleared again
         * after: the bit leaks into later draws (memory note, the sparks).
         */
        gSPSetGeometryMode(gdl++, G_ZBUFFER);
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
        gdl = set_enviro_fog_for_items_in_solo_watch_menu(gdl, item, &rot, 0xFF, 0x64DC6428);
        gSPClearGeometryMode(gdl++, G_ZBUFFER);
        gDPSetRenderMode(gdl++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
        gDPNoOpTag(gdl++, 0x565B0001);   /* VR_CULL_OFF_END */
    }
    g_gevrItemModelOverride = NULL;
    return gdl;
}

#define GEVR_WC_TEXTS 0.70f /* the wheel's glyphs, against the font's own size: its names fit their wedges */
extern f32 text_scale;
extern s32 text_scale_ox;
extern s32 text_scale_oy;

/* one centred line of the wheel at GEVR_WC_TEXTS, shortened to maxw; with outw, only measured */
static Gfx *gevrWpText(Gfx *gdl, const char *text, s32 cx, s32 y, u32 colour, s32 lh, s32 maxw, s32 *outw)
{
    char line[56];
    s32 n = 0, w = 0, h = 0, x;

    maxw = (s32) (maxw / GEVR_WC_TEXTS);

    while (text[n] != 0 && text[n] != '\n' && n < (s32) sizeof(line) - 2)
    {
        line[n] = text[n];
        n++;
    }
    line[n] = '\n';
    line[n + 1] = 0;
    textMeasure(&h, &w, line, ptrFontBankGothicChars, ptrFontBankGothic, lh);
    while (w > maxw && n > 3)
    {
        n--;
        line[n] = '\n';
        line[n + 1] = 0;
        textMeasure(&h, &w, line, ptrFontBankGothicChars, ptrFontBankGothic, lh);
    }
    if (outw != NULL)
    {
        *outw = (s32) (w * GEVR_WC_TEXTS);
        return gdl;
    }
    text_scale = GEVR_WC_TEXTS;
    {
        /* a dark shadow a unit down and right, so the line reads on any wedge */
        s32 sx = cx + 1 - w / 2, sy = y + 1;
        text_scale_ox = cx + 1;
        text_scale_oy = y + 1;
        gdl = textRender(gdl, &sx, &sy, line, ptrFontBankGothicChars, ptrFontBankGothic, 0x000000E0, viGetX(), viGetY(), 0, lh);
    }
    x = cx - w / 2;
    text_scale_ox = cx;
    text_scale_oy = y;
    gdl = textRender(gdl, &x, &y, line, ptrFontBankGothicChars, ptrFontBankGothic, colour, viGetX(), viGetY(), 0, lh);
    text_scale = 1.0f;
    return gdl;
}

/* the wheel's short forms of the longest names, matched without case */
static const char *s_gevrWcShort[][2] = {
    { "Automatic Shotgun", "Auto Shotgun" },
    { "AR33 Assault Rifle", "AR33" },
    { "Grenade Launcher", "G. Launcher" },
    { "Rocket Launcher", "R. Launcher" },
    { "Moonraker Laser", "Moonraker" },
    { "Proximity Mine", "Prox. Mine" },
    { "Throwing Knife", "Throw Knife" },
    { "Hunting Knife", "Knife" },
    { "DD44 Dostovei", "DD44" },
    { "Cougar Magnum", "Magnum" },
    { "D5K Deutsche", "D5K" },
    { "KF7 Soviet", "KF7" },
    { "(Silenced)", "Sil." },
    { "Hand Grenade", "Grenade" },
};

static void gevrWcShorten(const char *in, char *out, s32 size)
{
    s32 o = 0;

    while (*in != 0 && *in != '\n' && o < size - 1)
    {
        s32 k, len = 0;

        for (k = 0; k < (s32) ARRAYCOUNT(s_gevrWcShort); k++)
        {
            const char *f = s_gevrWcShort[k][0];
            for (len = 0; f[len] != 0; len++)
            {
                u8 a = (u8) in[len], b = (u8) f[len];
                if (a >= 'a' && a <= 'z') a -= 32;
                if (b >= 'a' && b <= 'z') b -= 32;
                if (a != b) break;
            }
            if (f[len] == 0) break;
        }
        if (k < (s32) ARRAYCOUNT(s_gevrWcShort))
        {
            const char *t = s_gevrWcShort[k][1];
            while (*t != 0 && o < size - 1) out[o++] = *t++;
            in += len;
        }
        else
        {
            out[o++] = *in++;
        }
    }
    out[o] = 0;
}

static const char *s_gevrWcLabel[GEVR_WC_COUNT] = { "PISTOLS", "RIFLES", "HEAVY", "GADGETS", "THROWN" };
/* each category's tint, so weapons and gadgets read apart at a glance (ApeFe, #10) */
static const u8 s_gevrWcTint[GEVR_WC_COUNT][3] = {
    { 0x3C, 0x78, 0xD8 },   /* pistols: blue */
    { 0x3C, 0xB4, 0x50 },   /* rifles: green */
    { 0xE0, 0x80, 0x28 },   /* heavy: orange */
    { 0x9C, 0x5C, 0xD8 },   /* gadgets: purple */
    { 0xD8, 0x40, 0x40 },   /* thrown: red */
};
#define GEVR_WC_R0 30       /* the ring's hole, for the spinning item */
#define GEVR_WC_R1 110      /* its outer edge: R1 + POP + 4 is half of GEVR_WP_H */
#define GEVR_WC_POP 4       /* the highlighted wedge stands out by this much */
#define GEVR_WC_TEXTR 70    /* the radius a wedge's lines are centred on (each cut to its row: gevrWheelRow) */
#define GEVR_WC_ROWS 3      /* the guns listed in a wedge: the one it gives, with the one before and after */
#define GEVR_WC_SEGS 8      /* quads along each wedge's arc */
#define GEVR_WC_GAP 1.5f    /* degrees left dark between wedges */

static void gevrWheelVtx(struct damage_display_val *v, f32 cx, f32 cy, f32 r, f32 deg, u32 rgba)
{
    f32 a = deg * (M_TAU_F / 360.0f);
    v->pos.x = (s16) lroundf(cx + sinf(a) * r);
    v->pos.y = (s16) lroundf(cy - cosf(a) * r);
    v->pos.z = 0;
    v->normal.x = v->normal.y = v->normal.z = 0;
    v->colour.r = rgba >> 24;
    v->colour.g = rgba >> 16;
    v->colour.b = rgba >> 8;
    v->colour.a = rgba;
}

static u32 gevrWheelShade(s32 cat, s32 empty, s32 lit, s32 outer)
{
    u32 r, g, b, a;
    /* near opaque: the world and the gun behind it made the names hard to read (user) */
    if (empty)
    {
        return outer ? 0x4A4E56EC : 0x3A3E44EC;
    }
    r = s_gevrWcTint[cat][0];
    g = s_gevrWcTint[cat][1];
    b = s_gevrWcTint[cat][2];
    if (!lit)
    {
        r = r * 3 / 5; g = g * 3 / 5; b = b * 3 / 5;
        a = 0xF4;
    }
    else
    {
        a = 0xFF;
    }
    if (!outer)
    {
        r = r * 4 / 5; g = g * 4 / 5; b = b * 4 / 5;
    }
    return (r << 24) | (g << 16) | (b << 8) | a;
}

/*
 * The widest run of wedge cat along the screen row dy below the ring's
 * centre, inset by a margin: its width, and its middle's x in *mid.
 * A line of text is centred there and cut to it, so it stays in its wedge.
 */
static s32 gevrWheelSegmentRow(s32 cat, s32 count, s32 dy, s32 pop, s32 *mid)
{
    const f32 margin = 3.0f;
    f32 r0 = GEVR_WC_R0 + margin, r1 = GEVR_WC_R1 + pop - margin;
    f32 span = 360.0f / count;
    f32 half = span * 0.5f - GEVR_WC_GAP - 2.0f;
    s32 x, run = 0, best = 0, end = 0;

    for (x = -(s32) r1; x <= (s32) r1; x++)
    {
        f32 rr = sqrtf((f32) (x * x + dy * dy));
        f32 deg = atan2f((f32) x, (f32) -dy) * (360.0f / M_TAU_F);

        if (deg < 0.0f) deg += 360.0f;
        f32 rel = deg - cat * span;
        while (rel >= 180.0f) rel -= 360.0f;
        while (rel < -180.0f) rel += 360.0f;
        if (rr >= r0 && rr <= r1 && fabsf(rel) <= half)
        {
            if (++run > best)
            {
                best = run;
                end = x;
            }
        }
        else
        {
            run = 0;
        }
    }
    *mid = end - (best - 1) / 2;
    return best;
}

static s32 gevrWheelRow(s32 cat, s32 dy, s32 pop, s32 *mid)
{
    return gevrWheelSegmentRow(cat, GEVR_WC_COUNT, dy, pop, mid);
}

/*
 * The five wedges as shaded triangles, in the screen (gevrRenderRadarGauges' setup).
 * Their vertices and list are static, one set per frame buffer. Each quad is
 * three commands: a vertex load and two G_TRI1s (this file's gSP2Triangles is
 * gbi.h's pair of gSP1Triangles, which bumps a `rp++` argument twice).
 */
#define GEVR_WC_HOLE_SEGS 20   /* the disc behind the spinning item */
#define GEVR_WC_QUADS (GEVR_BODY_WHEEL_MAX * GEVR_WC_SEGS + GEVR_WC_HOLE_SEGS)
static struct damage_display_val s_gevrWcVtx[2][GEVR_WC_QUADS * 4];
static Gfx s_gevrWcDl[2][GEVR_WC_QUADS * 3 + 1];

static Gfx *gevrWheelDrawSegments(Gfx *gdl, s32 cx, s32 cy, s32 active, s32 count,
                                 const s32 *categories, const s32 *emptyFlags)
{
    extern u8 g_GfxActiveBufferIndex;
    struct damage_display_val *v = s_gevrWcVtx[g_GfxActiveBufferIndex & 1];
    Gfx *ring = s_gevrWcDl[g_GfxActiveBufferIndex & 1];
    Gfx *rp = ring;
    Mtx *projection = dynAllocateMatrix(), *identity = dynAllocateMatrix();
    extern u8 g_ViBackIndex;
    Vp *viewport = dynAllocate(sizeof(Vp));
    Mtxf mtx;
    s32 c, s, q = 0;

    for (s = 0; s < GEVR_WC_HOLE_SEGS; s++, q++)
    {
        struct damage_display_val *qv = &v[q * 4];
        f32 step = 360.0f / GEVR_WC_HOLE_SEGS;
        /* light, so the guns' dark metal stands out against it */
        gevrWheelVtx(&qv[0], cx, cy, 0.0f, step * s, 0xB4BCC6F4);
        gevrWheelVtx(&qv[1], cx, cy, GEVR_WC_R0, step * s, 0x8A929EF4);
        gevrWheelVtx(&qv[2], cx, cy, 0.0f, step * (s + 1), 0xB4BCC6F4);
        gevrWheelVtx(&qv[3], cx, cy, GEVR_WC_R0, step * (s + 1), 0x8A929EF4);
        gSPVertex(rp++, osVirtualToPhysical(qv), 4, 0);
        gSP1Triangle(rp++, 0, 1, 2, 0);
        gSP1Triangle(rp++, 1, 2, 3, 0);
    }
    for (c = 0; c < count; c++)
    {
        s32 empty = emptyFlags[c];
        s32 lit = c == active;
        f32 r1 = (f32) (lit ? GEVR_WC_R1 + GEVR_WC_POP : GEVR_WC_R1);
        f32 span = 360.0f / count;
        f32 a0 = c * span - span * 0.5f + GEVR_WC_GAP;
        f32 step = (span - 2.0f * GEVR_WC_GAP) / GEVR_WC_SEGS;
        u32 in = gevrWheelShade(categories[c], empty, lit, FALSE);
        u32 out = gevrWheelShade(categories[c], empty, lit, TRUE);

        for (s = 0; s < GEVR_WC_SEGS; s++, q++)
        {
            struct damage_display_val *qv = &v[q * 4];
            gevrWheelVtx(&qv[0], cx, cy, GEVR_WC_R0, a0 + step * s, in);
            gevrWheelVtx(&qv[1], cx, cy, r1, a0 + step * s, out);
            gevrWheelVtx(&qv[2], cx, cy, GEVR_WC_R0, a0 + step * (s + 1), in);
            gevrWheelVtx(&qv[3], cx, cy, r1, a0 + step * (s + 1), out);
            gSPVertex(rp++, osVirtualToPhysical(qv), 4, 0);
            gSP1Triangle(rp++, 0, 1, 2, 0);
            gSP1Triangle(rp++, 1, 2, 3, 0);
        }
    }
    gSPEndDisplayList(rp++);

    *viewport = g_CurrentPlayer->viewports[g_ViBackIndex];
    viewport->vp.vscale[0] = viewport->vp.vtrans[0] = viGetX() * 2;
    viewport->vp.vscale[1] = viewport->vp.vtrans[1] = viGetY() * 2;
    guOrtho(projection, 0, viGetX(), viGetY(), 0, -100, 100, 1);
    matrix_4x4_set_identity(&mtx);
    matrix_4x4_7F058C64();
    matrix_4x4_f32_to_s32(mtx.m, (s32 (*)[4])identity);
    matrix_4x4_7F058C88();
    gDPPipeSync(gdl++);
    gSPViewport(gdl++, osVirtualToPhysical(viewport));
    gSPMatrix(gdl++, osVirtualToPhysical(projection), G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH);
    gSPMatrix(gdl++, osVirtualToPhysical(identity), G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH|G_LIGHTING|G_ZBUFFER);
    gSPDisplayList(gdl++, osVirtualToPhysical(ring));
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_ZBUFFER);   /* back on for the next view, as gevrRenderRadarGauges */
    gSPMatrix(gdl++, osVirtualToPhysical(currentPlayerGetProjectionMatrix()), G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH);
    gSPViewport(gdl++, osVirtualToPhysical(&g_CurrentPlayer->viewports[g_ViBackIndex]));
    return gdl;
}

static Gfx *gevrWheelDrawRing(Gfx *gdl, s32 cx, s32 cy, s32 active)
{
    s32 categories[GEVR_WC_COUNT], empty[GEVR_WC_COUNT];
    for (s32 i = 0; i < GEVR_WC_COUNT; i++)
    {
        categories[i] = i;
        empty[i] = s_gevrWc.n[i] == 0;
    }
    return gevrWheelDrawSegments(gdl, cx, cy, active, GEVR_WC_COUNT, categories, empty);
}

extern s32 dynGetFreeGfx(Gfx *gdl);
extern s32 dynGetFreeVtx(void);

/*
 * Body slots (gevr_bodyslots.c) use the wheel's lists and rules through
 * these, so the slots and the wheel always agree on what a hand may hold.
 */
s32 gevrBodyHandSelected(s32 hand)
{
    return gevrHandSelected(hand);
}

/* the old hip holster's memory, from a new stage (gevrBodySlotsReset) */
void gevrHolsterReset(void)
{
}

/* the wheel's list for a hand (items and names), leaving the wheel's own as it was */
s32 gevrBodyHandList(s32 hand, s32 *items, char (*names)[48], s32 max)
{
    static GevrWpEntry saved[GEVR_WP_MAX];
    s32 n, i;

    memcpy(saved, s_gevrWpList, sizeof(saved));
    n = gevrWeaponBuildList(hand);
    for (i = 0; i < n && i < max; i++)
    {
        items[i] = hand == GUNLEFT ? s_gevrWpList[i].left : s_gevrWpList[i].right;
        if (names != NULL)
        {
            strcpy(names[i], s_gevrWpList[i].name);
        }
    }
    memcpy(s_gevrWpList, saved, sizeof(saved));
    return i;
}

/* the grip, view space (gevrGripAxesRaw's units) */
s32 gevrBodyGripPos(s32 ctrl, f32 pos[3])
{
    f32 r[3], u[3], b[3];

    return gevrGripAxesRaw(ctrl, pos, r, u, b);
}

/* the wheel's short name for a list name (its labels) */
void gevrBodyShortName(const char *in, char *out, s32 size)
{
    gevrWcShorten(in, out, size);
}

/* the wheel's tint for a category */
u32 gevrBodyCategoryTint(s32 cat)
{
    return cat >= 0 && cat < GEVR_WC_COUNT
        ? ((u32) s_gevrWcTint[cat][0] << 24) | ((u32) s_gevrWcTint[cat][1] << 16) | ((u32) s_gevrWcTint[cat][2] << 8)
        : 0x80808000;
}

/* a gadget with an in-hand pose (gevrStereoItemPose) */
s32 gevrBodyItemPosed(s32 item)
{
    return gevrItemPoseFind(item) != NULL;
}

/* the off hand is holding, or about to hold, the gun with both hands */
s32 gevrBodyTwoHandNear(void)
{
    extern s32 gevrDualWielding(void);   /* gunfire.c */
    f32 opos[3], snap[3], dist;

    if (gevrStereoTwoHandGrip())
    {
        return TRUE;
    }
    return !gevrDualWielding() && (gevrStereoTwoHandItem(getCurrentPlayerWeaponId(GUNRIGHT)) || gevrStereoHandClub(GUNRIGHT))
        && gevrTwoHandBarrel(opos, snap, &dist, FALSE) && dist < GEVR_TWOHAND_PRESS_CM * 1.5f;
}

/* The slot's exact grip choices, drawn with the wheel's ring, text and model. */
static Gfx *gevrDrawBodySlotWheel(Gfx *gdl, const GevrBodySlotWheel *slot)
{
    s32 categories[GEVR_BODY_WHEEL_MAX], empty[GEVR_BODY_WHEEL_MAX] = {0};
    const s32 bx0 = viGetX() > GEVR_WP_W ? (viGetX()-GEVR_WP_W)/2 : 0;
    const s32 by0 = viGetY() > GEVR_WP_H ? (viGetY()-GEVR_WP_H)/2 : 0;
    const s32 cx = bx0+GEVR_WP_W/2, cy = by0+GEVR_WP_H/2;
    const s32 lh = j_text_trigger ? 14 : 12;
    const s32 lp = (s32) lroundf(lh*GEVR_WC_TEXTS)+1;
    char name[48];
    gevrWeaponPanelBody = TRUE;
    gevrWeaponPanelRect[0] = (f32)bx0/viGetX();
    gevrWeaponPanelRect[1] = (f32)by0/viGetY();
    gevrWeaponPanelRect[2] = (f32)(bx0+GEVR_WP_W)/viGetX();
    gevrWeaponPanelRect[3] = (f32)(by0+GEVR_WP_H)/viGetY();
    gevrWeaponPanelAspect = (f32)GEVR_WP_W/GEVR_WP_H;
    for (s32 i = 0; i < slot->count; i++) categories[i] = slot->category;
    gDPNoOpTag(gdl++, 0x565C0000); /* shared VR_WEAPON_PANEL_CAPTURE_BEGIN */
    gdl = gevrWheelDrawSegments(gdl, cx, cy, slot->index, slot->count, categories, empty);
    gdl = microcode_constructor(gdl);
    for (s32 i = 0; i < slot->count; i++)
    {
        const f32 a = i*M_TAU_F/slot->count;
        const s32 pop = i == slot->index ? GEVR_WC_POP : 0;
        const s32 y = cy-(s32)lroundf(cosf(a)*GEVR_WC_TEXTR)-lp/2;
        s32 mid, width = gevrWheelSegmentRow(i,slot->count,y+lp/2-cy,pop,&mid);
        gevrWcShorten(slot->names[i],name,sizeof(name));
        if (width > 0) gdl = gevrWpText(gdl,name,cx+mid,y,
            i == slot->index ? 0xFFFFFFFF : 0xC0C8D2FF,lh,width,NULL);
    }
    /* Full selection below the small preview, even with many narrow wedges. */
    gdl = gevrWpText(gdl,s_gevrWcLabel[slot->category],cx,cy-40,0xFFE65AFF,lh,100,NULL);
    gevrWcShorten(slot->names[slot->index],name,sizeof(name));
    gdl = gevrWpText(gdl,name,cx,cy+27,0xFFFFFFFF,lh,120,NULL);
    gdl = gevrWpText(gdl,slot->ready ? "STICK: POINT  A/X: NEXT  GRIP: TAKE" : "PAUSE AT SLOT BEFORE GRIPPING",
        cx,by0+GEVR_WP_H-lp,slot->ready ? 0x80FF80FF : 0xFFE65AFF,lh,GEVR_WP_W-8,NULL);
    s32 shown = slot->items[slot->index];
    if (shown <= ITEM_UNARMED) shown = ITEM_FIST;   /* includes HOLSTER */
    else if (shown == ITEM_TRIGGER || GEVR_ITEM_AS(shown) == ITEM_WATCHLASER) shown = ITEM_WATCHMAGNETATTRACT;
    const s32 savedLeft = gevrWeaponPanelLeft;
    gevrWeaponPanelLeft = slot->ctrl == 0;
    gdl = gevrDrawWeaponPanelModel(gdl,shown,cx-GEVR_WP_MODEL_W/2,cy-GEVR_WP_MODEL_H/2,
                                   GEVR_WP_MODEL_W,GEVR_WP_MODEL_H);
    gevrWeaponPanelLeft = savedLeft;
    gdl = combiner_bayer_lod_perspective(gdl);
    gDPNoOpTag(gdl++, 0x565C0001); /* shared VR_WEAPON_PANEL_CAPTURE_END */
    return gdl;
}

Gfx *gevrDrawWeaponPanel(Gfx *gdl)
{
    s32 count;
    s32 hand;
    s32 i;
    s32 lh = j_text_trigger ? 14 : 12;
    s32 lp = (s32) lroundf(lh * GEVR_WC_TEXTS) + 1;   /* the scaled lines' pitch */
    s32 bx0;
    s32 by0;
    s32 cx;
    s32 cy;
    s32 active;

    gevrWeaponPanelBody = FALSE;

    if (!g_gevrStereo || g_CurrentPlayer == NULL)
    {
        gevrWeaponPanelOpen = 0;
        gevrWeaponPanelRelease = 0;
        gevrWeaponPanelStep = 0;
        s_gevrWpShown = FALSE;
        return gdl;
    }

    GevrBodySlotWheel slot;
    if (!gevrWeaponPanelOpen && !gevrWeaponPanelRelease && !s_gevrWpTuneOpen
        && gevrBodySlotWheelInfo(&slot))
    {
        s_gevrWpShown = FALSE;
        return gevrDrawBodySlotWheel(gdl, &slot);
    }

    if (gevrWeaponPanelLeft && !gevrLeftPanelAvailable())
    {
        gevrWeaponPanelOpen = 0;
        gevrWeaponPanelRelease = 0;
    }
    hand = gevrWeaponPanelLeft ? GUNLEFT : GUNRIGHT;
    gevrWeaponPanelTune();
    if (s_gevrWpTuneOpen)
    {
        gevrWeaponPanelOpen = 1;
    }
    /* closed and not being let go: no list to build (it walked the inventory
     * every frame); cycling and the body slots build their own */
    if (!gevrWeaponPanelOpen && !gevrWeaponPanelRelease)
    {
        gevrWeaponPanelStep = 0;
        s_gevrWpShown = FALSE;
        return gdl;
    }
    count = gevrWeaponPanelLeft ? gevrWeaponPanelBuildLeft() : gevrWeaponPanelBuild();

    if (gevrWeaponPanelRelease)
    {
        gevrWeaponPanelRelease = 0;

        if (s_gevrWpShown && s_gevrWpMoved && count > 0 && s_gevrWpIndex < count)
        {
            GevrWpEntry *e = &s_gevrWpList[s_gevrWpIndex];

            gevrWeaponPanelEquip(hand, e, 1);
        }
        s_gevrWpShown = FALSE;
    }

    if (!gevrWeaponPanelOpen || count <= 0)
    {
        gevrWeaponPanelStep = 0;
        s_gevrWpShown = FALSE;
        return gdl;
    }

    if (!s_gevrWpShown)
    {
        s32 item = gevrHandSelected(hand);
        s_gevrWpIndex = 0;
        for (i = 0; i < count; i++)
        {
            if (gevrWpItem(hand, i) == item)
            {
                s_gevrWpIndex = i;
                break;
            }
        }
        gevrWheelOpen(hand, count, s_gevrWpIndex);
        sysLogPrintf(LOG_NOTE, "wheel: open hand %d, %d items; free gfx %d cmds, vtx %d bytes",
                     hand, count, dynGetFreeGfx(gdl), dynGetFreeVtx());
        gevrWeaponPanelStep = 0;
        s_gevrWpMoved = FALSE;
        s_gevrWpShown = TRUE;
    }

    /* the list is rebuilt every frame (a pickup can join it while the wheel is up) */
    gevrWheelGroup(hand, count);
    if (s_gevrWpIndex >= count)
    {
        s_gevrWpIndex = count - 1;
    }
    {
        s32 next = gevrWheelStep(hand, s_gevrWpIndex, gevrWeaponPanelStickX, gevrWeaponPanelStickY);

        if (gevrWeaponPanelStep != 0)
        {
            next = gevrWheelCycle(hand, next, gevrWeaponPanelStep);
            gevrWeaponPanelStep = 0;
        }
        if (next != s_gevrWpIndex)
        {
            extern void vrHapticsGetRumble(int id, float *amp, float *dur, float *freq);
            extern s32 trigger_haptic_vibration_freq_c(int hand_index, float amplitude, float duration, float frequency);
            extern int vr_haptics_ready(void);
            f32 amp, dur, freq;

            s_gevrWpIndex = next;
            s_gevrWpMoved = TRUE;
            /* a tick in the hand whose stick moves the highlight (user, 2026-11-28:
             * "maybe even some haptic feedback when you move through the weapon
             * wheel"); a trigger's step ticks it too. Controller 1 is the right. */
            vrHapticsGetRumble(1009 /* GEVR_ACTION_WHEEL_STEP, vr_haptics.h */, &amp, &dur, &freq);
            if (vr_haptics_ready() && amp > 0.0f && dur > 0.0f)
                trigger_haptic_vibration_freq_c(hand == GUNRIGHT ? 0 : 1, amp, dur, freq);
        }
    }

    if (s_gevrWpTuneOpen && s_gevrWpTuneIndex >= 0)
    {
        s_gevrWpIndex = s_gevrWpTuneIndex < count ? s_gevrWpTuneIndex : count - 1;
    }

    active = gevrWeaponCategory(gevrWpItem(hand, s_gevrWpIndex));

    /* centred in the screen, so the layer's crop is the same whichever way the image is read */
    bx0 = (viGetX() - GEVR_WP_W) / 2;
    by0 = (viGetY() - GEVR_WP_H) / 2;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    cx = bx0 + GEVR_WP_W / 2;
    cy = by0 + GEVR_WP_H / 2;
    gevrWeaponPanelRect[0] = (float) bx0 / (float) viGetX();
    gevrWeaponPanelRect[1] = (float) by0 / (float) viGetY();
    gevrWeaponPanelRect[2] = (float) (bx0 + GEVR_WP_W) / (float) viGetX();
    gevrWeaponPanelRect[3] = (float) (by0 + GEVR_WP_H) / (float) viGetY();
    gevrWeaponPanelAspect = (float) GEVR_WP_W / (float) GEVR_WP_H;

    gDPNoOpTag(gdl++, 0x565C0000); /* VR_WEAPON_PANEL_CAPTURE_BEGIN */

    gdl = gevrWheelDrawRing(gdl, cx, cy, active);

    gdl = microcode_constructor(gdl);
    for (i = 0; i < GEVR_WC_COUNT; i++)
    {
        /*
         * each wedge: its category over a short list of its guns, the one it
         * gives in the middle with the trigger's previous and next around it
         */
        f32 a = i * GEVR_WC_SPAN * (M_TAU_F / 360.0f);
        f32 r = GEVR_WC_TEXTR + (i == active ? GEVR_WC_POP * 0.5f : 0.0f);
        s32 ty = cy - (s32) lroundf(cosf(a) * r);
        s32 pop = i == active ? GEVR_WC_POP : 0;
        s32 n = s_gevrWc.n[i];
        s32 at = 0, rows, k, y, mid, w;
        s32 given;
        char name[48];

        if (n == 0)
        {
            y = ty - lp / 2;
            w = gevrWheelRow(i, y + lp / 2 - cy, pop, &mid);
            gdl = gevrWpText(gdl, s_gevrWcLabel[i], cx + mid, y, 0x9098A0FF, lh, w, NULL);
            continue;
        }
        given = i == active ? s_gevrWpIndex : gevrWheelPick(hand, i);
        for (k = 0; k < n; k++)
        {
            if (s_gevrWc.idx[i][k] == given) at = k;
        }
        rows = n < GEVR_WC_ROWS ? n : GEVR_WC_ROWS;
        y = ty - (rows + 1) * lp / 2;
        w = gevrWheelRow(i, y + lp / 2 - cy, pop, &mid);
        gdl = gevrWpText(gdl, s_gevrWcLabel[i], cx + mid, y, i == active ? 0xFFE65AFF : 0xFFFFFFFF, lh, w, NULL);
        for (k = 0; k < rows; k++)
        {
            /* three or more: before, given, after (wrapping, as the trigger does); fewer: in list order */
            s32 j = rows == GEVR_WC_ROWS ? ((at + k - 1) % n + n) % n : k;
            s32 ly = y + (k + 1) * lp;

            gevrWcShorten(s_gevrWpList[s_gevrWc.idx[i][j]].name, name, sizeof(name));
            w = gevrWheelRow(i, ly + lp / 2 - cy, pop, &mid);
            gdl = gevrWpText(gdl, name, cx + mid, ly, j == at ? 0xFFFFFFFF : 0xC0C8D2FF, lh, w, NULL);
        }
    }

    {
        /*
         * The model shown: unarmed is the arm (the fist), even when the game
         * has swapped "unarmed" for the sniper rifle as a club; the watch's
         * own mapping for the trigger and watch laser.
         */
        /* a pair shows its right gun; the left hand's panel, the left one */
        s32 shown = gevrWpItem(hand, s_gevrWpIndex);

        if (shown == ITEM_UNARMED)
        {
            /*
             * The fist for both panels. The left hand's own arm (the watch
             * arm, ITEM_SUIT_LF_HAND) is a skeletal pause-animation model:
             * drawn through the watch's item renderer it crashed in
             * modelGetNodeRwData (2026-10-02, two headset crashes).
             */
            shown = ITEM_FIST;
        }
        else if (shown == ITEM_TRIGGER || GEVR_ITEM_AS(shown) == ITEM_WATCHLASER)
        {
            shown = ITEM_WATCHMAGNETATTRACT;
        }
        s_gevrWpShownItem = shown;
    }
    gdl = gevrDrawWeaponPanelModel(gdl, s_gevrWpShownItem,
                                   cx - GEVR_WP_MODEL_W / 2, cy - GEVR_WP_MODEL_H / 2, GEVR_WP_MODEL_W, GEVR_WP_MODEL_H);

    gdl = combiner_bayer_lod_perspective(gdl);
    gDPNoOpTag(gdl++, 0x565C0001); /* VR_WEAPON_PANEL_CAPTURE_END */
    return gdl;
}

Gfx *gevrDrawReturnPrompt(Gfx *gdl)
{
    extern const char *gevrFriendsNotice(void);   /* vr_friends.cpp: a new invite */
    static char text[256];
    s32 x, y, w = 0, h = 0;
    const char *notice = gevrFriendsNotice();

    if (!notice)
    {
        return gdl;
    }
    /* a friend's invite, low in the view for a few seconds (never on the wrist);
     * textMeasure counts a line at each break, the last line too */
    snprintf(text, sizeof(text), "%s\n", notice);
    gdl = microcode_constructor(gdl);
    textMeasure(&h, &w, (char *) text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    x = viGetViewLeft() + (viGetViewWidth() - w) / 2;
    y = viGetViewTop() + (viGetViewHeight() * 72) / 100;
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
    gdl = microcode_constructor_related_to_menus(gdl, x - 8, y - 6, x + w + 8, y + h + 6, 0x000000C0);
    gdl = textRender(gdl, &x, &y, (char *) text, ptrFontBankGothicChars, ptrFontBankGothic, -1, viGetX(), viGetY(), 0, 0);
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    return gdl;
}
#endif

/* Respawn may skip the subsequent blood/fade wait, but the falling body must
 * have time to play. Otherwise an owner can respawn before sending a dead pose. */
#ifdef GEVR
static s32 gevrOnlineRespawnReady(struct player *pl)
{
    return pl->bonddead && !pl->startnewbonddie
        && modelGetAnimEndFrame(&pl->model) > 0
        && modelGetAnimFrame(&pl->model) >= modelGetAnimEndFrame(&pl->model);
}
#endif

/* The host's bot (gevr_bot.c), as the current player: once its fall has
 * played it respawns, as an owner does with A below (YOLT's lives too) */
void gevrBotRespawn(void)
{
    s32 deaths = 0;
    s32 j;

    if (!gevrOnlineRespawnReady(g_CurrentPlayer) || g_stopPlayFlag || g_gameOverFlag)
    {
        return;
    }
    for (j = 0; j < getPlayerCount(); j++)
    {
        deaths += g_playerPlayerData[j].kill_counts[get_cur_playernum()];
    }
    if (get_scenario() != SCENARIO_YOLT || deaths < 2)
    {
        mp_respawn_handler();
    }
}

Gfx *maybe_mp_interface(Gfx *gdl)
{
    s32 ulx;
    s32 uly;
    s32 lrx;
    s32 lry;
    s32 doblood;
    s32 scenario;
    s32 cur;
    s32 count;
    s32 i;
    s32 total;

    if (g_CurrentPlayer->cameramode == 1)
    {
        bondviewIntroCameraTextTick();
#ifdef GEVR
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
#endif
        gdl = hudmsgBottomRender(gdl);
        bondviewUpperTextWindowTimerTick();
        gdl = sub_GAME_7F08AAE8(gdl);
        gdl = countdownTimerRender(gdl);
#ifdef GEVR
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
#endif
        gdl = currentPlayerDrawFade(gdl);
#ifdef GEVR
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);   /* the end credits */
        gdl = bondviewRenderCredits(gdl);
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
        return gdl;
#else
        return bondviewRenderCredits(gdl);
#endif
    }

    gunUpdateAndFireBothHands();
    gunRenderCasings(&gdl);
#ifdef GEVR
    /*
     * Issue #9, as Perfect Dark VR (bondgun.c "// VR": the gun models drawn
     * with culling off): in stereo the hands, guns and watch arm are seen from
     * every side, but the flat game only ever showed one, so their display
     * lists cull back faces that were never modelled closed - the left hand's
     * underside and the watch band's back were see-through. fast3d skips face
     * culling between these tags (VR_CULL_OFF_*, port/vr/vr_openxr.h).
     */
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x565B0000);
    }
#endif
#ifdef GEVR
    /* what the body slots hold, on the body, before the hands: drawn after,
     * they sort against a gun's wooden parts, which write no depth */
    if (g_gevrStereo && !(netIsActive() && g_CurrentPlayer->mpmenuon) && !gevrTpHidesGun())
    {
        extern Gfx *gevrBodySlotsDraw(Gfx *gdl);   /* gevr_bodyslots.c */

        gdl = gevrBodySlotsDraw(gdl);
    }
#endif
#ifdef GEVR
    /* A spectator is a camera on someone else: no hands, guns or watch arm of
     * its own (a late joiner saw its own watch arm, and no right hand, 2026-10-29) */
    if (!(netIsActive() && g_CurrentPlayer->mpmenuon) && !gevrSpectating())
    {
        Gfx *beforegun = gdl;

        gunRenderFirstPersonGunModels(&gdl);
        /* Third person: the guns' matrices (muzzle, throw, casings) are still
         * worked out; only what they drew is dropped. */
        if (gevrTpHidesGun()) gdl = beforegun;
    }
#else
    if (!(netIsActive() && g_CurrentPlayer->mpmenuon)) gunRenderFirstPersonGunModels(&gdl);
#endif
#ifdef GEVR
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x565B0001);
    }
#endif
#ifdef GEVR
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
#endif
    if (!(netIsActive() && g_CurrentPlayer->mpmenuon)) gdl = bondviewRenderWatch(gdl);
#ifdef GEVR
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
#endif

    if (g_CurrentPlayer->mpmenuon != 0)
    {
        ulx = viGetViewLeft();
        uly = viGetViewTop();
        lrx = viGetViewLeft() + viGetViewWidth();
        lry = viGetViewTop() + viGetViewHeight();
        gdl = microcode_constructor(gdl);
        gdl = microcode_constructor_related_to_menus(gdl, ulx, uly, lrx, lry, 160);
    }

#ifdef GEVR
    /*
     * Stereo: the health and armour arcs go on Perfect Dark VR's head-locked
     * HUD quad layer (VR_HUD_CAPTURE_*_H, healthbar.c in PD) instead of being
     * drawn into the eye buffers, where the per-eye shift of 2D elements at
     * the edge of a ~100 degree view left them doubled.
     */
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
#endif
    if (
        bondviewGetIfCurrentPlayerHealthShowTime() &&
        (g_CurrentPlayer->watch_animation_state == 0) && !g_CurrentPlayer->mpmenuon)
    {
        /* The temporary hit gauges are feedback, independent of radar,
         * watch-face preference and the three hit comfort settings. */
#ifdef GEVR
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
#endif
        gdl = bondviewRenderGaugeBars(gdl);
#ifdef GEVR
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
#endif
    }
    else if (mpwatchShouldDisplayGauges()
#ifdef GEVR
        && !(netIsActive() && !g_CurrentPlayer->mpmenuon && !cheatIsActive(CHEAT_NO_RADAR_MP))
#endif
        )
    {
        if (
#ifdef GEVR
            gevrWatchShowsStandard(g_gevrStereo, g_CurrentPlayer->mpmenuon, VrWatchFaceStatus)
#else
            TRUE
#endif
            )
        {
#ifdef GEVR
            PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
#endif
            gdl = bondviewRenderGaugeBars(gdl);
#ifdef GEVR
            PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
#endif
        }
        if (g_CurrentPlayer->healthdisplaytime > 0)
        {
            g_CurrentPlayer->healthdisplaytime -= g_ClockTimer;
        }
        if (g_CurrentPlayer->healthdisplaytime < 0)
        {
            g_CurrentPlayer->healthdisplaytime = 0;
        }
    }
#ifdef GEVR
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
#endif

#ifdef GEVR
    if (getPlayerCount() == 1 || gevrCoopActive())
#else
    if (getPlayerCount() == 1)
#endif
    {
        display_objective_status_text_on_status_change();
    }

#ifdef GEVR
    if (netIsActive() && gevrNetOwnsSlot(get_cur_playernum()) &&
        gevrOnlineRespawnReady(g_CurrentPlayer) && !g_CurrentPlayer->mpmenuon && !g_stopPlayFlag && !g_gameOverFlag &&
        !netPlayerIsSpectator(get_cur_playernum()) &&
        joyGetButtonsPressedThisFrame(get_cur_playernum(), A_BUTTON | B_BUTTON | Z_TRIG)) {
        s32 deaths = 0;
        for (s32 j=0;j<getPlayerCount();j++) deaths += g_playerPlayerData[j].kill_counts[get_cur_playernum()];
        if (get_scenario() != SCENARIO_YOLT || deaths < 2) mp_respawn_handler();
    }
#endif
    if (g_CurrentPlayer->bonddead != 0)
    {
        if (g_CurrentPlayer->deathanimfinished == 0)
        {
            doblood = 0;
            if (g_CurrentPlayer->bonddead == 1)
            {
                doblood                   = 1;
                g_CurrentPlayer->bonddead = 2;
            }
            if (doblood)
            {
                die_blood_image_routine(0);
                if (getPlayerCount() == 1)
                {
                    // This unusual comma-expression syntax is required for a byte match.
                    set_missionstate((musicStopSlot(-1), 0));
                    musicTrack1ApplySeqpVol(sub_GAME_7F0C0BF0());
                    g_musicXTrack1Fade = 0;
                    musicTrack2ApplySeqpVol(0);
                    g_musicXTrack2Fade = 0;
                    musicTrack1Play(27);
                }
                else
                {
                    set_missionstate(6);
                }
            }
            else
            {
                if (g_CurrentPlayer->redbloodfinished)
                {
                    currentPlayerSetFadeColour(150, 0, 0, 0.7058824f);
                }
                else
                {
#ifdef GEVR
                    /*
                     * The cartridge stepped the drip once a drawn frame, about
                     * 20 a second in multiplayer. At 72-90 Hz it ran out in
                     * 0.7 s, and its end brings the level music back (lv.c,
                     * MISSION_STATE_6), so the death sting was cut off at
                     * once (playtest log 2026-10-07: state 1 -> 6, 0.7 s,
                     * 6 -> 1). Step it every 3 ticks, the N64's pace; between
                     * steps it shows the same frame (2), as on a frame with
                     * no tick.
                     */
                    static s32 s_gevrBloodTicks;

                    s_gevrBloodTicks += g_ClockTimer;
                    if (s_gevrBloodTicks >= 3)
                    {
                        s_gevrBloodTicks -= 3;
                        doblood = 1;
                    }
                    else
                    {
                        doblood = 2;
                    }
#else
                    if (g_ClockTimer > 0)
                    {
                        doblood = 1;
                    }
                    else
                    {
                        doblood = 2;
                    }
#endif
                    if (die_blood_image_routine(doblood))
                    {
                        g_CurrentPlayer->redbloodfinished = TRUE;
                    }
                    gdl = gameplayBloodOverlayDL(gdl);
                }
            }
        }
        if (modelGetAnimFrame(&g_CurrentPlayer->model) >=
            modelGetAnimEndFrame(&g_CurrentPlayer->model))
        {
            if (g_CurrentPlayer->redbloodfinished)
            {
                if (!g_CurrentPlayer->deathanimfinished)
                {
                    g_CurrentPlayer->deathanimfinished = TRUE;
                    currentPlayerAdjustFade(60.0f, 0, 0, 0, 1.0f);
                    currentPlayerStartChrFade(120.0f, 0.0f);
                }
                if (currentPlayerIsFadeComplete())
                {
                    if (getPlayerCount() == 1)
                    {
                        bondviewSetCameraMode(CAMERAMODE_DEATH_CAM_SP);
                    }
                    else
                    {
                        scenario = get_scenario();
                        cur      = get_cur_playernum();
                        count    = getPlayerCount();
                        total    = 0;
                        for (i = 0; i < count; i++)
                        {
                            total += g_playerPlayerData[i].kill_counts[cur];
                        }
                        if ((scenario != SCENARIO_YOLT) || (total < 2))
                        {
                            if (
#ifdef GEVR
                                (netIsActive() && gevrNetOwnsSlot(get_cur_playernum())) ||
#endif
                                joyGetButtons(get_cur_playernum(), 0xB000)
#ifdef GEVR
                                && (!netIsActive() || gevrNetOwnsSlot(get_cur_playernum()))
#endif
                            )
                            {
                                mp_respawn_handler();
                            }
                        }
                    }
                }
            }
        }
    }

    bondviewIntroCameraTextTick();
#ifdef GEVR
    {
        extern int VrMrSpectatorCleanHud;
        const s32 cleanHud = gevrSpectating() && VrMrSpectatorCleanHud;
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
        if (!cleanHud)
        {
            gdl = hudmsgBottomRender(gdl);
            bondviewUpperTextWindowTimerTick();
            gdl = sub_GAME_7F08AAE8(gdl);
        }
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_LEFT);   /* the stats in the top-left corner keep their shape */
        gdl = gevrDrawStats(gdl);
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
        gdl = gevrDrawGunFit(gdl);
        gdl = gevrDrawSpectatorLabel(gdl);
        if (!cleanHud)
        {
            gunDrawSight(&gdl);
        }
    }
#else
    gdl = hudmsgBottomRender(gdl);
    bondviewUpperTextWindowTimerTick();
    gdl = sub_GAME_7F08AAE8(gdl);
    gunDrawSight(&gdl);
#endif
#ifdef GEVR
    if (!gevrTpHidesGun())
    {
        gdl = gevrDrawMuzzleMarker(gdl);
        {
            extern Gfx *gevrBodySlotsDrawLabels(Gfx *gdl);   /* gevr_bodyslots.c: what a reach takes */
            extern Gfx *gevrPullDraw(Gfx *gdl);              /* gevr_forcepull.c: the pull's target and line */

            gdl = gevrBodySlotsDrawLabels(gdl);
            gdl = gevrPullDraw(gdl);
        }
    }
    {
        {
            extern Gfx *gevrTeleportDraw(Gfx *gdl);      /* gevr_teleport.c: the arc and where it lands */

            gdl = gevrTeleportDraw(gdl);
        }
    }
    /*
     * Stereo: the ammo count goes on a small panel at the right controller,
     * Perfect Dark VR's weapon HUD (VR_WEP_HUD_CAPTURE_*_R round its ammo
     * draw in bondgun.c); vr_openxr.cpp crops the capture to the counter.
     */
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56560000); /* VR_WEP_HUD_CAPTURE_BEGIN_R */
        gdl = generate_ammo_total_microcode(gdl);
        gDPNoOpTag(gdl++, 0x56560001); /* VR_WEP_HUD_CAPTURE_END_R */
    }
    else
    {
        gdl = generate_ammo_total_microcode(gdl);
    }
#else
    gdl = generate_ammo_total_microcode(gdl);
#endif
#ifdef GEVR
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_CENTER);
#endif
    gdl = countdownTimerRender(gdl);
#ifdef GEVR
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
    {
        extern Gfx *gevrSpeedrunTimerRender(Gfx *gdl);   /* gevr_speedrun.c: the mission time, lower left */
        gdl = gevrSpeedrunTimerRender(gdl);
    }
#endif
#ifdef GEVR
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
#endif
    gdl = display_red_blue_on_radar(gdl);
#ifdef GEVR
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
#endif
    return currentPlayerDrawFade(gdl);
}





/**
 * Address 0x7F0896C0.
 */
Gfx *write_stan_tiles_in_yellow(Gfx *gdl)
{
    if (dword_CODE_bss_80079DA0 != NULL)
    {
        gdl = sub_GAME_7F0B3024(gdl, dword_CODE_bss_80079DA0, 0xFF00FF80U);
    }

    if (dword_CODE_bss_80079DA4 != NULL)
    {
        gdl = sub_GAME_7F0B3024(gdl, dword_CODE_bss_80079DA4, 0xFF00FF80U);
    }

    return gdl;
}


void sub_GAME_7F089718(f32 arg0)
{
    f32 scalar;
    struct collision434* col;

    scalar = D_800364D0 / arg0;

    col = &g_CurrentPlayer->field_488;
    col->collision_position.x *= scalar;
    col->collision_position.z *= scalar;

    D_800364D0 = arg0;
    D_800364D4 = 1.0f / arg0;
}


void sub_GAME_7F08976C(f32 param_1)
{
  D_800364CC = param_1;
}


/**
 * Address 0x7F089778.
 */
f32 bondviewGetPlayerStanHeight(struct player *player)
{
    return player->stanHeight;
}


/**
 * Address 0x7F089780.
 */
f32 bondviewGetPlayerDuckingHeightRelated(struct player *player)
{
    return player->eyeheight + player->field_88 + player->ducking_height_offset;
}


PropRecord* getCurrentPlayerProp(void) {
    return g_CurrentPlayer->prop;
}


/**
 * Address 0x7F0897A8.
 */
void bondviewKillCurrentPlayer(void)
{
    if ((g_CurrentPlayer->cheatBondInvincible == 0) && (g_CurrentPlayer->bonddead == FALSE))
    {
        if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0)
        {
            trigger_solo_watch_menu(1);
        }

#ifdef GEVR
        /* co-op: one player down does not end the mission (#94) */
        if (!gevrCoopActive())
#endif
        g_isBondKIA = 1;
        g_CurrentPlayer->bonddead = 1;

        g_CurrentPlayer->previous_collision_info = g_CurrentPlayer->field_488;

        g_CurrentPlayer->thetadie = g_CurrentPlayer->vv_theta;
        g_CurrentPlayer->vertadie = g_CurrentPlayer->vv_verta;

        if (g_PlayerTankProp != NULL)
        {
            g_ExplodeTankOnDeathFlag = 1;
        }

        currentPlayerEquipWeaponWrapper(GUNLEFT, 0);
        currentPlayerEquipWeaponWrapper(GUNRIGHT, 0);

        if ((getMissiontimer() - g_CurrentPlayer->lifestarttime60) < g_playerPerm->shortest_inning)
        {
            g_playerPerm->shortest_inning = getMissiontimer() - g_CurrentPlayer->lifestarttime60;
        }

        g_CurrentPlayer->lifestarttime60 = getMissiontimer();
    }
}


/**
 * Unreferenced.
 *
 * Address 0x7F0898E8.
 */
s32 sub_GAME_7F0898E8(void)
{
    return (s32) ((joyGetStickY(0) * 8) + 0x280) / 0xA0;
}


/**
 * @param damage_amount: damage amount
 * @param vectorx: damage source x coordinate
 * @param vectorz: damage source y coordinate
 * @param playerid: player index of player causing the damage
 * @param arg4: boolean, does the damage apply to body armor (e.g. false when gas)
 *
 * Address US 7F08991C.
 * Address EU 7F089A84.
 * Address JP 7F089FF0.
 */
#ifdef GEVR
/*
 * Online deathmatch: a hit counts a quarter second after the last (the
 * user's middle ground, the default), or every hit (as in Perfect Dark,
 * whose player damage, chraction.c, has no red-flash gate), or GoldenEye's
 * rule. GoldenEye ignored a hit for the half second to a second of the last
 * one's flash, longer the lower the health, so fast fire mostly did nothing:
 * eight DD44 hits on a bot counted twice, its three slower ones all counted
 * (user and a player's report, 2026-10-08). The host picks
 * (NET_FUN_HIT_IMMUNITY, NET_FUN_HIT_EVERY; net_rules.h); solo and co-op keep
 * GoldenEye's. damageshowtime counts the ticks since the last hit.
 */
static s32 gevrNetHitCounts(void)
{
    s32 immunity;

    if (!netIsActive() || gevrCoopActive())
    {
        return FALSE;
    }
    immunity = netHitImmunity(netActiveFunFlags());
    return immunity == 0 || (immunity == 1 && g_CurrentPlayer->damageshowtime >= NET_HIT_SHORT_TICKS);
}

/*
 * A hit's push (record_damage_kills: bondshotspeed += 2 * the vector). The
 * game hands it a unit vector from every hit: the shot's path, the blast's
 * xdist/zdist (normalised in explosion.c), the guard's sinf/cosf. So a push
 * is at most 2 units, gone in 30 ticks (it loses 1/15 a tick). Longer, it
 * runs the walk animation that much faster (bondhead.c
 * bheadAdjustAnimation) for that much longer: online punches that missed the
 * on-screen list sent the distance to the target (up to 100 units, chrprop.c
 * gevrPunchDir) through v0.5.27, and a flat player slapped beside a wall was
 * thrown hundreds of units a tick, far beyond what the wall collision's
 * slides and end hops are made for, into the wall (Slappers only,
 * 2026-11-25; stereo players have No knockback). Those builds still play
 * online, so the victim limits whatever arrives to unit length.
 */
static void gevrHitPushDir(f32 *x, f32 *z)
{
    f32 len2 = *x * *x + *z * *z;

    if (len2 <= 1.0f)
    {
        return;
    }
    if (len2 < 1.0e30f)
    {
        f32 scale = 1.0f / sqrtf(len2);

        *x *= scale;
        *z *= scale;
        return;
    }
    *x = 0.0f;   /* not a number, or past any level */
    *z = 0.0f;
}
#endif

void record_damage_kills(f32 damage_amount, f32 vectorx, f32 vectorz, s32 playerid, s32 affects_armor) {
#ifdef GEVR
    if (netPlayerIsSpectator(get_cur_playernum()) || !netDamageAllowed(playerid, get_cur_playernum())) return;
    /* co-op (#94): the host's guard hurting another player's copy: that player's headset takes it */
    if (gevrCoopForwardGuardDamage(damage_amount, vectorx, vectorz)) return;
    /* co-op revive: a downed player takes no more until a teammate brings them back */
    if (gevrCoopDowned(get_cur_playernum())) return;
    /*
     * A guard, an autogun or gas has no player (-1), and the bookkeeping
     * below indexes the players with it: g_playerPlayerData[-1] and
     * set_cur_player(-1) with two or more players. Such a death counts as
     * the victim's own, as SubDrag and Zoinkity's co-op patch has it
     * (GoldenEye 007 Plus; #94, #95).
     */
    if (playerid < 0 || playerid >= getPlayerCount())
    {
        playerid = get_cur_playernum();
    }
    const f32 gevrHealthBefore = g_CurrentPlayer->bondhealth, gevrArmourBefore = g_CurrentPlayer->bondarmour;
    const s32 gevrShowBefore = g_CurrentPlayer->damageshowtime;
#endif
    f32 damage_dealt = g_playerPerm->handicap * damage_amount;
    s32 cur_player_num;
    f32 angle;
    s32 padding;
    s32 sp2C;
    s32 sp28;

    if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0)
    {
        hudMakeDamageSegments(g_CurrentPlayer->armor_display_values, 0x2E, 1, currentPlayerGetArmor());
        hudMakeDamageSegments(g_CurrentPlayer->health_display_values, 0x2E, -1, currentPlayerGetHealth());
    }

    if (getPlayerCount() < 2 || (g_stopPlayFlag == 0 && g_gameOverFlag == 0))
    {
        if (g_PlayerIsInTank == 1)
        {
            damage_dealt *= 0.25f;
        }

        if (g_CurrentPlayer->cheatBondInvincible == FALSE)
        {
            extern void gevrRumbleDamage(f32 damage_amount, s32 is_explosion);
            extern s32 s_gevrExplosionDamage;
            extern bool netIsActive(void);
            extern int gevrNetSlotIsLocalHuman(int slot);
            if (!netIsActive() || gevrNetSlotIsLocalHuman(get_cur_playernum()))
            {
                gevrRumbleDamage(damage_amount, s_gevrExplosionDamage);
            }
        }

        if (getPlayerCount() >= 2 && get_scenario() == SCENARIO_LTK)
        {
            // the damage dealt is always equivalent to how much health and armor the player has
            // the result of this is to always kill the player regardless of how much damage he can sustain
            damage_dealt = (g_CurrentPlayer->bondhealth * g_CurrentPlayer->actual_health) + (g_CurrentPlayer->bondarmour * g_CurrentPlayer->actual_armor);
        }

        if (g_CurrentPlayer->cheatBondInvincible == FALSE && g_CurrentPlayer->bonddead == FALSE && g_PlayerInvincible == FALSE &&
            (g_CurrentPlayer->damageshowtime < 0 || (getPlayerCount() >= 2 && g_CurrentPlayer->damageshowtime == 0)
#ifdef GEVR
             || gevrNetHitCounts()
#endif
            ))
        {
#ifdef GEVR
            /* co-op (#94): the mission goes on while the watch is up, the guards' fire too */
            if (gevrCoopActive() ||
                (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x5 && g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0xc))
#else
            if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x5 && g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0xc)
#endif
            {
                g_CurrentPlayer->oldhealth = g_CurrentPlayer->bondhealth;
                g_CurrentPlayer->oldarmour = g_CurrentPlayer->bondarmour;

#ifdef GEVR
                if (gevrMpRules())
#else
                if (getPlayerCount() >= 2)
#endif
                {
                    cur_player_num = get_cur_playernum();
                    angle = g_playerPointers[cur_player_num]->vv_theta - (360.0f - ((atan2f(vectorx, vectorz) * 180.0f) / 3.1415927f));

                    if (angle < 0.0f)
                    {
                        angle = -angle;
                    }

                    if (angle < 90.0f || angle > 270.0f)
                    {
                        // danger: if Bond could be damaged by toxic gas in multiplayer, playerid would be -1
                        // thus causing an out of bounds access
                        g_playerPlayerData[playerid].damage_to_backside++;
                    }
                }

                if (affects_armor && damage_dealt <= g_CurrentPlayer->bondarmour * g_CurrentPlayer->actual_armor)
                {
                    g_CurrentPlayer->bondarmour = g_CurrentPlayer->bondarmour - (damage_dealt / g_CurrentPlayer->actual_armor);
                }
                else
                {
                    if (affects_armor)
                    {
                        damage_dealt -= g_CurrentPlayer->bondarmour / g_CurrentPlayer->actual_armor;
                        g_CurrentPlayer->bondarmour = 0.0f;
                        g_CurrentPlayer->actual_armor = 1.0f;
                    }

                    g_CurrentPlayer->bondhealth = g_CurrentPlayer->bondhealth - (damage_dealt / g_CurrentPlayer->actual_health);

                    if (g_CurrentPlayer->bondhealth <= 0.0f)
                    {
#ifdef GEVR
                        /* co-op: no match score or drop; the mission decides (#94) */
                        if (gevrMpRules())
#else
                        if (getPlayerCount() >= 2)
#endif
                        {
                            sp2C = get_cur_playernum();
                            sp28 = 0;

                            if (get_scenario() == 3 && bondinvHasGoldenGun())
                            {
                                sp28 = 1;
                            }

#if defined(VERSION_EU) || defined(VERSION_JP)
                            drop_inventory();
#endif
                            if (sp2C != playerid)
                            {
#if defined(VERSION_US)
                                drop_inventory();
#endif
                                increment_num_deaths();
                            }

                            set_cur_player(playerid);

                            if (sp2C == playerid)
                            {
                                increment_num_suicides_display_MP();
                            }
                            else
                            {
                                increment_num_kills_display_text_in_MP();

                                if (sp28 != 0)
                                {
                                    increment_num_times_killed_MwtGC();
                                }
                            }

                            set_cur_player(sp2C);

                            if(1);

                            g_playerPlayerData[playerid].kill_counts[sp2C]++;
#ifdef GEVR
                            if (netIsActive())
                            {
                                extern s32 get_points_for_mp_player(s32 playernum);
                                sysLogPrintf(LOG_NOTE, "net: kill: player %d killed player %d: points %d / %d, bank %d / %d",
                                             playerid, sp2C, get_points_for_mp_player(playerid), get_points_for_mp_player(sp2C),
                                             g_playerPlayerData[playerid].gevr_score_bank, g_playerPlayerData[sp2C].gevr_score_bank);
                            }
#endif
                        }

#ifdef GEVR
                        /* co-op (#94): down, not dead: a teammate beside them revives them */
                        if (!gevrCoopGoDown())
#endif
                        bondviewKillCurrentPlayer();
                    }
                }

#if defined(VERSION_EU) || defined(VERSION_JP)
    #define ZERO_7F08991C 0.0f
#else
    #define ZERO_7F08991C 0
#endif
                if (g_CurrentPlayer->damageshowtime < ZERO_7F08991C
#ifdef GEVR
                    /* the launcher's "No knockback" (#95): the push is motion
                     * the player didn't make */
                    && !(g_gevrStereo && VrNoKnockback)
#endif
                    )
                {
#ifdef GEVR
                    gevrHitPushDir(&vectorx, &vectorz);
#endif
                    g_CurrentPlayer->bondshotspeed.x = g_CurrentPlayer->bondshotspeed.x + 2.0f * vectorx;
                    g_CurrentPlayer->bondshotspeed.z = g_CurrentPlayer->bondshotspeed.z + 2.0f * vectorz;
                }

                g_CurrentPlayer->damageshowtime = ZERO_7F08991C;
                g_CurrentPlayer->healthshowtime = ZERO_7F08991C;

#undef ZERO_7F08991C

#if defined(VERSION_EU) || defined(VERSION_JP)
                if (!lvlGetControlsLockedFlag())
                {
                    sndPlaySfx(g_musicSfxBufferPtr, BOND_GET_HIT1_SFX, 0);
                }
#else
#ifdef GEVR
                extern int gevrNetSlotIsLocalHuman(int slot);
                if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum()))
                {
                    /* Another player took the hit: heard from where they
                     * stand, not as one's own (two-headset test: everyone
                     * heard every hit as if it were theirs). */
                    if (g_CurrentPlayer->prop != NULL)
                    {
                        chrobjSndCreatePostEventDamage(sndPlaySfx(g_musicSfxBufferPtr, BOND_GET_HIT1_SFX, 0), &g_CurrentPlayer->prop->pos);
                    }
                }
                else
#endif
                sndPlaySfx(g_musicSfxBufferPtr, BOND_GET_HIT1_SFX, 0);
#endif
            }
        }
    }
#ifdef GEVR
    /*
     * One line a hit taken (a guard's, gas, an explosion), to check the
     * player's damage against GoldenEye's rules on the headset: what the
     * difficulty and handicap made of it, what it took off, whether the last
     * hit's flash (show) or the watch held it off, and the guards' fire that
     * led to it (chraction.c chrlvUpdateShotbondsum).
     */
    {
        extern f32 g_AiDamageModifier, g_AiAccuracyModifier;
        extern void gevrGuardFireTake(s32 *aimed, s32 *off, s32 *held, f32 *chance);
        s32 aimed, off, held;
        f32 chance;

        gevrGuardFireTake(&aimed, &off, &held, &chance);
        /* gas calls every tick; its held-off ticks change nothing */
        if (aimed || gevrHealthBefore != g_CurrentPlayer->bondhealth || gevrArmourBefore != g_CurrentPlayer->bondarmour)
        sysLogPrintf(LOG_NOTE,
                     "damage: %.4f (x%.2f) from %d: health %.3f->%.3f armour %.3f->%.3f show %d->%d watch %d "
                     "inv %d/%d dead %d; ai dmg %.2f acc %.2f, dt %.2f clock %d; guard shots %d aimed %d off %d held, chance %.2f",
                     damage_amount, g_playerPerm->handicap, playerid, gevrHealthBefore, g_CurrentPlayer->bondhealth,
                     gevrArmourBefore, g_CurrentPlayer->bondarmour, gevrShowBefore, g_CurrentPlayer->damageshowtime,
                     g_CurrentPlayer->watch_animation_state, g_CurrentPlayer->cheatBondInvincible, g_PlayerInvincible,
                     g_CurrentPlayer->bonddead, g_AiDamageModifier, g_AiAccuracyModifier, g_GlobalTimerDelta, g_ClockTimer,
                     aimed, off, held, chance);
    }
#endif
}


/**
 * @param damage_amount: damage amount
 * @param rad:  damage source angle
 * @param player_id: player index of player causing the damage
 * @param affects_armor: boolean, does the damage apply to body armor (e.g. false when gas)
 *
 * Address 0x7F089E4C.
 */
void bondviewCallRecordDamageKills(f32 damage_amount, f32 angle, s32 playerid, s32 affects_armor)
{
    record_damage_kills(damage_amount, sinf(angle), cosf(angle), playerid, affects_armor);
}


int bondviewGetIfCurrentPlayerDamageShowTime(void)
{
    return (g_CurrentPlayer->damageshowtime >= (s32)0);
}


int bondviewGetIfCurrentPlayerHealthShowTime(void)
{
    return (g_CurrentPlayer->healthshowtime > (s32)0);
}


f32 bondviewGetBondBreathing(void)
{
    return g_CurrentPlayer->bondbreathing;
}


/**
 * Gets the current player's heading angle, converted from degrees to radians.
 * @return Heading (Yaw) in Radians
*/
f32 bondviewGetPlayerYawRadians(void)
{
    return DegToRad(360.0f - g_CurrentPlayer->vv_theta);
}


/**
 * Gets the current player's vertical look angle, converted from degrees to radians.
 * @return Pitch in radians.
 */
f32 bondviewGetPlayerPitchRadians(void)
{
    return DegToRad(g_CurrentPlayer->vv_verta);
}


s32 bond_pressed_reload_activate(void) {
    return g_CurrentPlayer->field_D0;
}


void set_bondata_invincible_flag(u32 arg0) {
    g_CurrentPlayer->cheatBondInvincible = arg0;
}


u8 get_bondata_invincible_flag(void) {
    return g_CurrentPlayer->cheatBondInvincible;
}


/**
 * Sets g_VisibleToGuardsFlag.
 * 1 = visible, 0 = not visible.
 */
void bondviewSetVisibleToGuardsFlag(s32 param_1)
{
  g_VisibleToGuardsFlag = param_1;
}

/**
 * Gets g_VisibleToGuardsFlag.
 * 1 = visible, 0 = not visible
 */
s32 bondviewGetVisibleToGuardsFlag(void)
{
    return g_VisibleToGuardsFlag;
}

void set_obj_collision_flag(s32 flag) {
  obj_collision_flag = flag;
}

s32 get_obj_collision_flag(void) {
    return obj_collision_flag;
}






/**
 * Address 0x7F089F98.
 */
u8 bondviewGetCurrentPlayersRoom(void)
{
    if ((g_CurrentPlayer->cameramode == 1) && (g_CurrentPlayer->cameratile != 0))
    {
        return g_CurrentPlayer->cameratile->room;
    }

    return g_CurrentPlayer->field_488.current_tile_ptr_for_portals->room;
}




/**
 * Address 0x7F089FD4.
 */
coord3d *bondviewGetCurrentPlayersPosition(void)
{
    if (g_CurrentPlayer->cameramode == 1)
    {
        return &g_CurrentPlayer->pos;
    }

    return &g_CurrentPlayer->field_488.pos;
}



coord3d * bondviewGetCurrentPlayersPosition3(void)
{

    if (g_CurrentPlayer->cameramode == 1)
    {
        return &g_CurrentPlayer->pos3;
    }

    return &g_CurrentPlayer->field_488.pos3;
}

struct coord3d *getCurrentPlayerPrevPos(void)
{
    return &g_CurrentPlayer->bondprevpos;
}


/**
 * Address 0x7F08A03C.
 */
void bondviewUpdateGuardTankFlagsRelated(PropRecord *prop, s32 flag)
{
    s32 playerIndex;

    playerIndex = getPlayerPointerIndex(prop);

    if (prop->chr != NULL)
    {
        chrSetMoving(prop->chr, flag);
    }

    if (g_PlayerTankProp != NULL)
    {
        // When commented out tank shells fired from the tank detonate immediately.
        sub_GAME_7F04F218(g_PlayerTankProp, flag);
    }

    g_playerPointers[playerIndex]->field_AC = flag;
}





/**
 * Address 0x7F08A0B0.
 */
void bondviewGetPropHeightRelatedValues(PropRecord *arg0, struct rect4f **field_B0, s32 *arg2, f32 *height_related, f32 *collision)
{
    s32 temp_v0;

    temp_v0 = getPlayerPointerIndex(arg0);
#ifdef GEVR
    /* Some callers ask for a footprint directly, without propIsOfCdType.
     * Reserved online slots never moved, so their old bounds may be garbage. */
    {
        extern int gevrSlotInWorld(int slot);   /* online: occupied; a couch match: seated */
        if (!gevrSlotInWorld(temp_v0))
        {
            *field_B0 = NULL;
            *arg2 = 0;
            return;
        }
    }
#endif
    if (g_playerPointers[temp_v0]->field_AC != 0)
    {
        // What is this doing and why is it 1 player only?
        if (getPlayerCount() == 1 || g_playerPointers[temp_v0]->bonddead == FALSE)
        {
            if (g_playerPointers[temp_v0]->cameramode != 1)
            {
                *arg2 = 4;
                *field_B0 = &g_playerPointers[temp_v0]->collision_bounds;
                *collision = g_playerPointers[temp_v0]->field_70;
                *height_related = *collision + bondviewGetPlayerDuckingHeightRelated(g_playerPointers[temp_v0]) + 10.0f;

                return;
            }
        }
    }

    *arg2 = 0;
}




/**
 * Address 0x7F08A19C.
 */
void bondviewUpdatePlayerCollisionBounds(void)
{

    if (g_PlayerIsInTank == 1)
    {
        bondviewGetTankCollisionBounds(&g_CurrentPlayer->collision_bounds, &g_CurrentPlayer->field_488.collision_position, g_TankOrientationAngle);

        return;
    }

    g_CurrentPlayer->collision_bounds.f[0] = (g_CurrentPlayer->field_488.collision_position.f[0] + g_CurrentPlayer->field_488.collision_radius);
    g_CurrentPlayer->collision_bounds.f[1] = g_CurrentPlayer->field_488.collision_position.f[2];
    g_CurrentPlayer->collision_bounds.f[2] = g_CurrentPlayer->field_488.collision_position.f[0];
    g_CurrentPlayer->collision_bounds.f[3] = (g_CurrentPlayer->field_488.collision_position.f[2] + g_CurrentPlayer->field_488.collision_radius);
    g_CurrentPlayer->collision_bounds.f[4] = (g_CurrentPlayer->field_488.collision_position.f[0] - g_CurrentPlayer->field_488.collision_radius);
    g_CurrentPlayer->collision_bounds.f[5] = g_CurrentPlayer->field_488.collision_position.f[2];
    g_CurrentPlayer->collision_bounds.f[6] = g_CurrentPlayer->field_488.collision_position.f[0];
    g_CurrentPlayer->collision_bounds.f[7] = (g_CurrentPlayer->field_488.collision_position.f[2] - g_CurrentPlayer->field_488.collision_radius);
}





/**
 * @param arg0: prop
 * @param width: out parameter, will be set to field_488.collision_radius
 * @param height: out parameter, will be set to character height - 30
 * @param always_30: out parameter, will be set to 30
 *
 * Address 0x7F08A274.
 */
void bondviewGetCollisionRadius(PropRecord* arg0, f32 *collision_radius, f32 *height, f32 *always_30)
{
    struct player **temp_v1;

    temp_v1 = &g_playerPointers[getPlayerPointerIndex(arg0)];
    *collision_radius = (*temp_v1)->field_488.collision_radius;
    *height = (bondviewGetPlayerDuckingHeightRelated(*temp_v1) + 10.0f) - 30.0f;
    *always_30 = 30.0f;
}





/**
 * Address 0x7F08A2EC.
 */
f32 currentPlayerGetHealth(void)
{
    return g_CurrentPlayer->bondhealth;
}


f32 currentPlayerGetArmor(void)
{
  return g_CurrentPlayer->bondarmour;
}





/**
 * Address 0x7F08A30C.
 */
void bondviewAddCurrentPlayerArmor(f32 arg0)
{
    g_playerPerm->body_armor_pickups += arg0;
    g_CurrentPlayer->bondarmour = arg0;
}





/**
 * Address 0x7F08A330.
 */
void bondviewResetIntroCameraMessageDialogs(void)
{
    g_CurrentPlayer->hudmessoff = FALSE;
    g_CurrentPlayer->bondmesscnt = -1;
    display_statusbar = 0;
    status_bar_text_buffer_index = 0;

#ifdef BUGFIX_R0
    copy_1stfonttable = (uintptr_t) ptrFontBankGothic;
    copy_2ndfonttable = (uintptr_t) ptrFontBankGothicChars;
#endif
}



void hudmsgsSetOn(s32 flag)
{
    g_CurrentPlayer->hudmessoff &= ~flag;
}





/**
 * Address 0x7F08A39C.
 */
void hudmsgsSetOff(s32 flags)
{
    g_CurrentPlayer->hudmessoff |= flags;
}


#if defined(VERSION_US) && !defined(BUGFIX_R1)
#ifdef GEVR
void setFontTables(void *arg0, void *arg1)
{
    copy_2ndfonttable = (uintptr_t) arg0;
    copy_1stfonttable = (uintptr_t) arg1;
}
#else
void setFontTables(s32 arg0, s32 arg1)
{
    copy_2ndfonttable = arg0;
    copy_1stfonttable = arg1;
}
#endif
#endif


#ifdef BUGFIX_R1
void hudmsgBottomShow(char *string, struct fontchar *font, struct font *arg2)
{
    s32 abs_index;
    s32 index;
#ifdef GEVR
    /* local human player rows only, as the US version below */
    extern int gevrNetSlotIsLocalHuman(int slot);
    if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum()))
    {
        return;
    }
#endif
    if (getPlayerCount() == 1)
    {
        if (display_statusbar < 5)
        {
            abs_index = status_bar_text_buffer_index + display_statusbar;
            index = abs_index % 5;
            abs_index = index;
            strncpy(stringbuffer_lowerleft[abs_index], string, (BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH-1));
            stringbuffer_lowerleft[abs_index][(BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH-1)] = 0;
            dword_CODE_bss_jp80079CEC[abs_index] = (s32)(uintptr_t)font;
            dword_CODE_bss_jp80079Cd8[abs_index] = (s32)(uintptr_t)arg2;
            display_statusbar++;
        }
    }
    else
    {
        index = get_cur_playernum();
        strncpy(stringbuffer_lowerleft[index], string, (BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH-1));
        stringbuffer_lowerleft[index][(BONDVIEW_HUD_MSG_BOTTOM_BUFFER_LENGTH-1)] = 0;
        dword_CODE_bss_jp80079CEC[index] = (s32)(uintptr_t)font;
        dword_CODE_bss_jp80079Cd8[index] = (s32)(uintptr_t)arg2;
#if defined(VERSION_EU)
        g_CurrentPlayer->bondmesscnt = 0x64;
#elif defined(VERSION_JP)
        g_CurrentPlayer->bondmesscnt = 0x78;
#endif
    }
}

#else
#ifdef DEBUG
void hudmsgBottomShow(char *mess, void *font)
#else
void hudmsgBottomShow(char *mess)
#endif
{
    s32 abs_index;
    s32 index;
    #ifdef DEBUG
        assert(font);
        assert(strlen(mess)<=MAXMESSAGELEN);
    #endif
#ifdef GEVR
    /* langGet() returns NULL for a bank or slot that is not loaded (logged there) */
    if (mess == NULL)
    {
        return;
    }
    /* Online only local human players' rows are drawn (hudmsgBottomRender from
     * maybe_mp_interface); a host's bot or another player's copy posts nothing
     * (user: the bots' pickups showed on the host's screen) */
    extern int gevrNetSlotIsLocalHuman(int slot);
    if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum()))
    {
        return;
    }
#endif
    if (getPlayerCount() == 1)
    {
        if (display_statusbar < 5)
        {
            abs_index = status_bar_text_buffer_index + display_statusbar;
            index = abs_index % 5;
            strncpy(stringbuffer_lowerleft[index], mess, MAXMESSAGELEN);
            display_statusbar++;
            stringbuffer_lowerleft[index][MAXMESSAGELEN] = 0;
        }
    }
    else
    {
        index = get_cur_playernum();
        strncpy(stringbuffer_lowerleft[index], mess, MAXMESSAGELEN);
        stringbuffer_lowerleft[index][MAXMESSAGELEN] = 0;
        g_CurrentPlayer->bondmesscnt = 0x78;
    }
}

#endif

#ifdef GEVR
/* A bottom message whose text changes while it shows (the Horde countdown):
 * rewrite it in place and hold it up, rather than queueing a copy each second,
 * which would back the queue up behind the clock. */
static s32 s_gevrLiveRow = -1;
static char s_gevrLiveText[sizeof(stringbuffer_lowerleft[0])];
void gevrHudmsgBottomLive(char *mess)
{
    extern int gevrNetSlotIsLocalHuman(int slot);
    s32 row = s_gevrLiveRow;
    if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum()))
    {
        return;
    }
    if (getPlayerCount() != 1)
    {
        HUDMESSAGEBOTTOM(mess); /* one row per player, rewritten in place */
        return;
    }
    if (row >= 0 && display_statusbar > 0
        && (row - status_bar_text_buffer_index + 5) % 5 < display_statusbar
        && strcmp(stringbuffer_lowerleft[row], s_gevrLiveText) == 0)
    {
        strncpy(stringbuffer_lowerleft[row], mess, sizeof(stringbuffer_lowerleft[row]) - 1);
        stringbuffer_lowerleft[row][sizeof(stringbuffer_lowerleft[row]) - 1] = 0;
        strcpy(s_gevrLiveText, stringbuffer_lowerleft[row]);
        /* alone on screen: keep it up; behind others: let the queue move */
        if (row == status_bar_text_buffer_index && display_statusbar == 1
            && g_CurrentPlayer->bondmesscnt < BONDVIEW_INTRO_CAMERA_BONDMESSCNT_C)
        {
            g_CurrentPlayer->bondmesscnt = BONDVIEW_INTRO_CAMERA_BONDMESSCNT_C;
        }
        return;
    }
    if (display_statusbar >= 5)
    {
        return;
    }
    row = (status_bar_text_buffer_index + display_statusbar) % 5;
    HUDMESSAGEBOTTOM(mess);
    s_gevrLiveRow = row;
    strcpy(s_gevrLiveText, stringbuffer_lowerleft[row]);
}
#endif


#if defined(BUGFIX_R1)
void jp_hudmsgBottomShow(char *string)
{
    hudmsgBottomShow(string, ptrFontBankGothicChars, ptrFontBankGothic);
}
#endif


/**
 * Address 0x7F08A4E4.
 */
void bondviewIntroCameraTextTick(void)
{
    if ((g_CurrentPlayer->hudmessoff == FALSE) && (g_CurrentPlayer->mpmenuon == FALSE))
    {
        if (g_CurrentPlayer->bondmesscnt >= 0)
        {
            g_CurrentPlayer->bondmesscnt -= g_ClockTimer;

            if (getPlayerCount() == 1)
            {
                if (g_CurrentPlayer->bondmesscnt < 0)
                {
                    status_bar_text_buffer_index = (s32) (status_bar_text_buffer_index + 1) % 5;
                    display_statusbar = display_statusbar - 1;
                }
                else if ((display_statusbar >= 2) && (g_CurrentPlayer->bondmesscnt >= BONDVIEW_INTRO_CAMERA_BONDMESSCNT_A))
                {
                    g_CurrentPlayer->bondmesscnt = BONDVIEW_INTRO_CAMERA_BONDMESSCNT_B;
                }
            }
        }

        if ((getPlayerCount() == 1) && (g_CurrentPlayer->bondmesscnt < 0) && (display_statusbar > 0))
        {
            if (display_statusbar >= 2)
            {
                g_CurrentPlayer->bondmesscnt = BONDVIEW_INTRO_CAMERA_BONDMESSCNT_B;
            }
            else
            {
                g_CurrentPlayer->bondmesscnt = BONDVIEW_INTRO_CAMERA_BONDMESSCNT_C;
            }
        }
    }
}


static struct fontchar *gevrBottomCaptionChars(s32 index)
{
#if defined(VERSION_US) && !defined(BUGFIX_R1)
    /* US: one font pair for every message, set by hudmsgsReset/setFontTables. */
    (void) index;
    return copy_2ndfonttable ? (struct fontchar *) copy_2ndfonttable : ptrFontZurichBoldChars;
#else
    s32 stored = dword_CODE_bss_jp80079CEC[index];

    if (stored == (s32) (uintptr_t) ptrFontBankGothicChars)
    {
        return ptrFontBankGothicChars;
    }
    return ptrFontZurichBoldChars;
#endif
}

static struct font *gevrBottomCaptionFont(s32 index)
{
#if defined(VERSION_US) && !defined(BUGFIX_R1)
    (void) index;
    return copy_1stfonttable ? (struct font *) copy_1stfonttable : ptrFontZurichBold;
#else
    s32 stored = dword_CODE_bss_jp80079Cd8[index];

    if (stored == (s32) (uintptr_t) ptrFontBankGothic)
    {
        return ptrFontBankGothic;
    }
    return ptrFontZurichBold;
#endif
}

#ifdef GEVR
static s32 gevrTopMessageLayout(TopMessageLocals *msg, char **text, char *wrapped);   /* below */
#endif

/**
 * Address: 7F08A5FC
 */
Gfx* hudmsgBottomRender(Gfx* arg0)
{
    s32 var_v1;
    s32 view_left;
    s32 view_vert;
    s32 view_horiz;
    s32 view_top;
    s32 view_top_offset;
    s32 view_left_offset;
    struct fontchar *captionchars;
    struct font *captionfont;

    if ((g_CurrentPlayer->hudmessoff == FALSE) && (g_CurrentPlayer->bondmesscnt >= 0) && (g_CurrentPlayer->mpmenuon == FALSE))
    {
        var_v1 = 0;
        if (getPlayerCount() == 1)
        {
            if ((u8) *stringbuffer_lowerleft[status_bar_text_buffer_index] != 0)
            {
                var_v1 = 1;
            }
        }
        else if (g_CurrentPlayer->bondmesscnt >= 0)
        {
            status_bar_text_buffer_index = get_cur_playernum();
            var_v1 = 1;
        }

        if (var_v1 != 0)
        {
            arg0 = microcode_constructor(arg0);
            view_left_offset = 0;
            view_top_offset = 0;
            captionchars = gevrBottomCaptionChars(status_bar_text_buffer_index);
            captionfont = gevrBottomCaptionFont(status_bar_text_buffer_index);
            textMeasure(&view_top_offset, &view_left_offset ,(u8* ) stringbuffer_lowerleft[status_bar_text_buffer_index], captionchars, captionfont, 0);

            /* Lay out by local viewport count/index so solo, 1P online (DM/co-op/Horde),
             * and 2-4P split-screen (offline or online) all anchor cleanly inside their view. */
#ifdef GEVR
            extern int gevrLocalViewCount(void);
            extern int gevrLocalViewIndex(int slot);
            s32 vcount = gevrLocalViewCount();
            s32 vidx = gevrLocalViewIndex(get_cur_playernum());
            if (vcount < 3 || vidx < 0)
            {
                view_left = viGetViewLeft() + 0x1E;
            }
            else if (vidx & 1)
            {
                view_left = viGetViewLeft() + 0xA;
            }
            else
            {
                view_left = viGetViewLeft() + 0x1E;
            }
#else
            if (getPlayerCount() < 3 || gevrCoopActive())
            {
                view_left = viGetViewLeft() + 0x1E;
            }
            else if (get_cur_playernum() & 1)
            {
                view_left = viGetViewLeft() + 0xA;
            }
            else
            {
                view_left = viGetViewLeft() + 0x1E;
            }
#endif

            view_horiz = view_left + view_left_offset;

#ifdef GEVR
            if (vcount < 3 || vidx < 0)
            {
                if ((get_ammo_type_for_weapon(getCurrentPlayerWeaponId(GUNLEFT)) == 0) && (is_clock_drawn_onscreen() == 0))
                {
                    view_top = (viGetViewTop() + viGetViewHeight()) - BONDVIEW_VIEW_TOP_OFFSET_1;
                }
                else
                {
                    view_top = (viGetViewTop() + viGetViewHeight()) - BONDVIEW_VIEW_TOP_OFFSET_2;
                }
#if !defined(VERSION_EU)
                if (vcount == 2 && vidx == 1)
                {
                    view_top -= 8;
                }
#endif
            }
#else
            if (getPlayerCount() < 3 || gevrCoopActive())
            {
                if ((get_ammo_type_for_weapon(getCurrentPlayerWeaponId(GUNLEFT)) == 0) && (is_clock_drawn_onscreen() == 0))
                {
                    view_top = (viGetViewTop() + viGetViewHeight()) - BONDVIEW_VIEW_TOP_OFFSET_1;
                }
                else
                {
                    view_top = (viGetViewTop() + viGetViewHeight()) - BONDVIEW_VIEW_TOP_OFFSET_2;
                }
#if !defined(VERSION_EU)
                if (get_cur_playernum() == 1 && !gevrCoopActive())
                {
                    view_top -= 8;
                }
#endif
            }
#endif
            else
            {
                view_top = viGetViewTop()
#if defined(VERSION_JP) || defined(VERSION_EU)
                         + (((j_text_trigger != 0) && (get_cur_playernum() < 2)) ? 8 : 0)
#endif
                         + BONDVIEW_VIEW_TOP_OFFSET_3;
            }

#ifdef GEVR
            /*
             * Stereo: the bottom-left messages (objectives, pickups) sat at
             * the edge of the lenses, drawn into the eye buffers. They go on
             * the head-locked HUD panel with the health and armour
             * (VR_HUD_CAPTURE_*_H), centred in the lower third of the view.
             */
            extern bool netIsActive(void);
            if (g_gevrStereo && (getPlayerCount() == 1 || netIsActive()))
            {
                view_left = viGetViewLeft() + (viGetViewWidth() - view_left_offset) / 2;
                view_horiz = view_left + view_left_offset;
                view_top = viGetViewTop() + (viGetViewHeight() * 92) / 100;
                /* (issue #42: the countdown is drawn full size at the panel's
                 * foot, below these, so they are not lifted for it) */
                gDPNoOpTag(arg0++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
            }
#endif
#ifdef GEVR
            /*
             * Quarter views put this line at the view's top, beside the radar
             * (the cartridge's place for 3-4 players). On a wide screen it was
             * stretched across the radar and its rings (owner's 4-view Horde
             * screenshot, 2026-11-24: "MENU: START WAVE 2"). Laid out as the
             * top message is: 4:3 proportions, left of the radar, wrapped if
             * longer, in the aspect anchor that reaches that stretch.
             */
            char *gevrBotText = stringbuffer_lowerleft[status_bar_text_buffer_index];
            char gevrBotWrapped[BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH * 2];
            s32 gevrBotMode = -1;
            if (!g_gevrStereo && vcount >= 3 && vidx >= 0)
            {
                TopMessageLocals bm;
                s32 line_top = view_top - view_top_offset;

                bm.textwidth = view_left_offset;
                bm.textheight = view_top_offset;
                gevrBotMode = gevrTopMessageLayout(&bm, &gevrBotText, gevrBotWrapped);
                if (gevrBotMode >= 0)
                {
                    view_left = bm.x;
                    view_horiz = bm.x + bm.textwidth;
                    if (bm.textheight > view_top_offset)
                    {
                        view_top = line_top + bm.textheight;   /* wrapped: grows downwards */
                        view_top_offset = bm.textheight;
                    }
                    if (portNativeAspect() > 1.3334f)
                    {
                        gSPHudAspectEXT(arg0++, gevrBotMode);
                    }
                }
            }
#endif
            view_vert = view_top - view_top_offset;
            arg0 = draw_blackbox_to_screen(arg0, &view_left, &view_vert, &view_horiz, &view_top); /* PORT: addresses were cast to s32 */
#ifdef GEVR
            arg0 = combiner_bayer_lod_perspective(textRenderOutlined(arg0, &view_left, &view_vert, gevrBotText, captionchars, captionfont, -1, 0x646464FFU, (s16) (s32) viGetX(), (s16) viGetY(), 0, 0));
            if (gevrBotMode >= 0 && portNativeAspect() > 1.3334f)
            {
                gSPHudAspectEXT(arg0++, GE_HUD_ASPECT_NONE);   /* back to the split screen's (PORT_HUD_ASPECT) */
            }
#else
            arg0 = combiner_bayer_lod_perspective(textRenderOutlined(arg0, &view_left, &view_vert, stringbuffer_lowerleft[status_bar_text_buffer_index], captionchars, captionfont, -1, 0x646464FFU, (s16) (s32) viGetX(), (s16) viGetY(), 0, 0));
#endif
#ifdef GEVR
            if (g_gevrStereo && (getPlayerCount() == 1 || netIsActive()))
            {
                gDPNoOpTag(arg0++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
            }
#endif
        }
    }

    return arg0;
}


void bondviewResetUpperTextDisplay(void)
{
    upper_text_window_timer = -1;
    display_upper_text_window = 0;
    upper_text_buffer_index = 0;
    g_UpperTextDisplayFlag = 0;
}


void bondviewClearUpperTextDisplayFlag(int param_1)
{
  int new_var;
  new_var = ~param_1;
  g_UpperTextDisplayFlag = g_UpperTextDisplayFlag & new_var;
}


void bondviewSetUpperTextDisplayFlag(PLAYERFLAG flag)
{
    g_UpperTextDisplayFlag |= flag;
}


void hudmsgTopShow(char* mess)
{
    s32 index;
    #ifdef DEBUG
        assert(strlen(mess)<=MAXTALKMESSLEN);
    #endif
#ifdef GEVR
    if (mess == NULL) { return; }   /* langGet(): bank or slot not loaded */
#endif
    if (display_upper_text_window >= 2) { return; }

    index = (upper_text_buffer_index + display_upper_text_window) % 2;
#if defined(LEFTOVERDEBUG) || defined(VERSION_US)
    strncpy(stringbuffer_top[index], mess, (BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH-1));
    display_upper_text_window += 1;
    stringbuffer_top[index][(BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH-1)] = 0;
#else
    strncpy(dword_CODE_bss_80079DC8[index], mess, (BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH-1));
    display_upper_text_window += 1;
    dword_CODE_bss_80079DC8[index][(BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH-1)] = 0;
#endif
}


#ifdef GEVR
/*
 * A message that replaces the one it follows: the top window queues two
 * messages, each up for about a second, so a countdown posting a new number
 * every second overflowed it and numbers went missing (user, 2026-09-30).
 * A queued message that starts with prefix is rewritten in place and kept
 * up; otherwise the message is queued as usual.
 * Kept up for two seconds, not the window's one (TIMER_A, a tick over a
 * second): a frame running long let a once-a-second update come after the
 * message had already dropped, and the warmup countdown blinked out and
 * back (user, 2026-10-07, a host running bots).
 */
void gevrHudTopReplace(const char *mess, const char *prefix)
{
    s32 k;
    size_t n = strlen(prefix);

    for (k = 0; k < display_upper_text_window && k < 2; k++)
    {
        s32 index = (upper_text_buffer_index + k) % 2;

        if (strncmp(stringbuffer_top[index], prefix, n) == 0)
        {
            strncpy(stringbuffer_top[index], mess, BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH - 1);
            stringbuffer_top[index][BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH - 1] = 0;
            if (k == 0 && upper_text_window_timer < BONDVIEW_UPPER_TEXT_TIMER_A * 2)
            {
                upper_text_window_timer = BONDVIEW_UPPER_TEXT_TIMER_A * 2;
            }
            return;
        }
    }
    hudmsgTopShow((char *)mess);
}
#endif

/**
 * Address 0x7F08A9F8.
 */
void bondviewUpperTextWindowTimerTick(void)
{
    if ((g_UpperTextDisplayFlag == FALSE) && (g_CurrentPlayer->mpmenuon == FALSE))
    {
        if (upper_text_window_timer >= 0)
        {
            upper_text_window_timer -= g_ClockTimer;

            if (upper_text_window_timer < 0)
            {
                upper_text_buffer_index = (s32) (upper_text_buffer_index + 1) % 2;
                display_upper_text_window += -1;
            }
            else if ((display_upper_text_window >= 2) && (upper_text_window_timer >= BONDVIEW_UPPER_TEXT_TIMER_A))
            {
                upper_text_window_timer = BONDVIEW_UPPER_TEXT_TIMER_B;
            }
        }

        if ((upper_text_window_timer < 0) && (display_upper_text_window > 0))
        {
            if (display_upper_text_window >= 2)
            {
                upper_text_window_timer = BONDVIEW_UPPER_TEXT_TIMER_B;
            }
            else
            {
                upper_text_window_timer = BONDVIEW_UPPER_TEXT_TIMER_C;
            }
        }
    }

}


#ifdef GEVR
/*
 * The top message on a flat screen beside a multiplayer radar (owner,
 * 2026-11-24: it ran across the radar and its rings, stretched, and the band
 * behind it spanned the whole screen, over the other players' views). Laid
 * out in the 4:3 canvas's own proportions, as the solo HUD is (hudaspect.h):
 * from the view's left edge to the radar's, wrapped onto more lines when it
 * is longer, in whichever aspect anchor (left, centre, right) reaches that
 * stretch of the screen. Returns the anchor, or -1 for the cartridge's place
 * (solo: no radar, one view). The radar itself is drawn stretched (radar.c).
 */
extern s32 gevrRadarClearX(void);   /* radar.c */
extern int gevrLocalViewCount(void);   /* net_core.c */
static int gevrTopMessageWidth(const char *line, void *ctx)
{
    s32 h = 0;
    s32 w = 0;
    (void)ctx;
    textMeasure(&h, &w, (char *)line, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    return w;
}
static s32 gevrTopMessageLayout(TopMessageLocals *msg, char **text, char *wrapped)
{
    const f32 nat = portNativeAspect();
    const f32 r = nat > 1.3334f ? (4.0f / 3.0f) / nat : 1.0f;   /* a canvas unit's share of a stretched one */
    const f32 cw = (f32)viGetX();
    const s32 radar = gevrRadarClearX();
    f32 s0, s1, avail, tw, a;
    s32 mode;

    if (radar < 0 && gevrLocalViewCount() <= 1)
    {
        return -1;
    }
    /* the stretch of the screen it may use, 0..1 across */
    s0 = ((f32)viGetViewLeft() + 10.0f) / cw;
    s1 = (radar >= 0 ? (f32)radar : (f32)(viGetViewLeft() + viGetViewWidth() - 10)) / cw;
    avail = (s1 - s0) * cw / r;
    if (avail < 60.0f)
    {
        avail = 60.0f;
    }
    if ((f32)msg->textwidth > avail)
    {
        /* a one-line status breaks first at a " - " ("WARMUP 1:45" / "HOST CAN START
         * EARLY"); the cartridge's own lines ("Valentin: Now I must leave - the
         * guards\n           are out...") keep theirs and are reflowed under the
         * speaker's name (#392) */
        char split[BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH];
        const char *in = *text;
        const s32 oneline = strchr(in, '\n') == NULL || strchr(in, '\n')[1] == '\0';
        s32 n = 0;
        while (*in != '\0' && n < (s32)sizeof(split) - 1)
        {
            if (oneline && in[0] == ' ' && in[1] == '-' && in[2] == ' ')
            {
                split[n++] = '\n';
                in += 3;
            }
            else
            {
                split[n++] = *in++;
            }
        }
        split[n] = '\0';
        gevrTextFlow(split, wrapped, BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH * 2, (s32)avail, gevrTopMessageWidth, NULL);
        *text = wrapped;
        textMeasure(&msg->textheight, &msg->textwidth, wrapped, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    }
    tw = (f32)msg->textwidth * r / cw;
    if (s0 + tw <= r)
    {
        mode = GE_HUD_ASPECT_LEFT;
        a = 0.0f;
    }
    else if (s0 >= 0.5f - 0.5f * r && s0 + tw <= 0.5f + 0.5f * r)
    {
        mode = GE_HUD_ASPECT_CENTER;
        a = 0.5f - 0.5f * r;
    }
    else
    {
        mode = GE_HUD_ASPECT_RIGHT;
        a = 1.0f - r;
        if (s0 < a)
        {
            s0 = a;
        }
    }
    msg->x = (s32)((s0 - a) * cw / r);
    msg->y = viGetViewTop() + 0xd;
    return mode;
}
#endif

Gfx *sub_GAME_7F08AAE8(Gfx *gdl)
{
    TopMessageLocals msg;
#ifdef GEVR
    char *gevrTopText;
    char gevrTopWrapped[BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH * 2];
    s32 gevrTopMode = -1;
#endif
    DebugTextBuffers debugtext;
    s32 debug_x;
    s32 debug_y;
    f32 theta_x;
    s32 debug_boxbottom;
    s32 pad;
    s32 *roomid;
    s32 debug_angle;
    DirectionLabels directions;

    struct
    {
        s16 screenwidth;
        s16 pad;
    } sw;

    if (g_UpperTextDisplayFlag == 0)
    {
        if (upper_text_window_timer >= 0)
        {
#if defined(LEFTOVERDEBUG) || defined(VERSION_US)
            if (stringbuffer_top[upper_text_buffer_index][0] != '\0')
#else
            if (dword_CODE_bss_80079DC8[upper_text_buffer_index][0] != '\0')
#endif
            {
                if (g_CurrentPlayer->mpmenuon == 0)
                {
                    gdl = microcode_constructor(gdl);
                    msg.textwidth = 0;
                    msg.textheight = 0;
#if defined(LEFTOVERDEBUG) || defined(VERSION_US)
                    textMeasure(&msg.textheight, &msg.textwidth, stringbuffer_top[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, 0);
#else
                    textMeasure(&msg.textheight, &msg.textwidth, dword_CODE_bss_80079DC8[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, 0);
#endif
                    if (cameraBufferToggle != 0)
                    {
                        msg.x = viGetViewLeft() + 0x46;
                        msg.y = viGetViewTop() + 0x10;
                        msg.y += 0x10;
                        msg.y = msg.y / 11;
                        msg.y *= 11;
                        msg.y -= 2;
                    }
                    else
                    {
                        msg.x = viGetViewLeft() + 0x1e;
#ifdef VERSION_EU
                        msg.y = viGetViewTop() + 0x10;
#else
                        msg.y = viGetViewTop() + 0xd;
#endif
                    }

#ifdef GEVR
                    /*
                     * Stereo: the top message ran along the top edge of the
                     * lenses, half out of view. It goes on the head-locked
                     * HUD panel (VR_HUD_CAPTURE_*_H) with the bottom message,
                     * centred. In the top fifth of the view, reading it was
                     * tiring (issue #43): 120 lines down from the flat place,
                     * as Perfect Dark VR's top subtitles (hudmsg.c,
                     * HUDMSGALIGN_TOP), just under the centre and clear of the
                     * bottom message and the countdown.
                     */
                    extern bool netIsActive(void);
                    if (g_gevrStereo && (getPlayerCount() == 1 || netIsActive()))
                    {
                        msg.x = viGetViewLeft() + (viGetViewWidth() - msg.textwidth) / 2;
                        msg.y = viGetViewTop() + (viGetViewHeight() * 55) / 100;
                        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
                    }
                    gevrTopText = stringbuffer_top[upper_text_buffer_index];
                    if (!g_gevrStereo && cameraBufferToggle == 0)
                    {
                        gevrTopMode = gevrTopMessageLayout(&msg, &gevrTopText, gevrTopWrapped);
                        if (gevrTopMode >= 0 && portNativeAspect() > 1.3334f)
                        {
                            gSPHudAspectEXT(gdl++, gevrTopMode);
                        }
                    }
#endif
#ifdef GEVR
                    {
                        /*
                         * textMeasure counts a line at its newline, and the
                         * cartridge's messages end with one; the port's own
                         * (the warmup and countdown notices, a guest's join,
                         * Horde's buys) don't, so the band behind them was
                         * two pixels high, a dark line through the text
                         * (owner, 2026-11-24). Their last line counts too.
                         */
                        const char *top = gevrTopText;
                        size_t len = strlen(top);
                        if (len != 0 && top[len - 1] != '\n')
                        {
                            s32 line = ptrFontZurichBoldChars['['].baseline + ptrFontZurichBoldChars['['].height;
                            if (j_text_trigger && line < 14)
                            {
                                line = 14;
                            }
                            msg.textheight += line;
                        }
                    }
#endif
                    msg.bottom = msg.y + msg.textheight;
#ifdef GEVR
                    if (!cameraBufferToggle && (g_gevrStereo || gevrTopMode >= 0 || getPlayerCount() == 1 || netIsActive()))
                    {
                        /* the band only behind the text, as the bottom message's box */
                        gdl = microcode_constructor_related_to_menus(gdl, msg.x - 4, msg.y - 2, msg.x + msg.textwidth + 4, msg.bottom, 0x64);
                    }
                    else
#endif
                    gdl = microcode_constructor_related_to_menus(gdl, 0, msg.y - 2, viGetX(), msg.bottom, 0x64);
#if defined(VERSION_US) && defined(GEVR)
                    sw.screenwidth = viGetX();
                    gdl = textRender(gdl, &msg.x, &msg.y, gevrTopText, ptrFontZurichBoldChars, ptrFontZurichBold, -1, sw.screenwidth, viGetY(), 0, 0);
#elif defined(VERSION_US)
                    sw.screenwidth = viGetX();
                    gdl = textRender(gdl, &msg.x, &msg.y, stringbuffer_top[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, -1, sw.screenwidth, viGetY(), 0, 0);
#else
                    if (j_text_trigger != 0)
                    {
                        sw.screenwidth = viGetX();
#if defined(LEFTOVERDEBUG)
                        gdl = textRenderOutlined(gdl, &msg.x, &msg.y, stringbuffer_top[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, -1, 0x646464FF, sw.screenwidth, viGetY(), 0, 0);
#else
                        gdl = textRenderOutlined(gdl, &msg.x, &msg.y, dword_CODE_bss_80079DC8[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, -1, 0x646464FF, sw.screenwidth, viGetY(), 0, 0);
#endif
                    }
                    else
                    {
                        sw.screenwidth = viGetX();
#if defined(LEFTOVERDEBUG)
                        gdl = textRender(gdl, &msg.x, &msg.y, stringbuffer_top[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, -1, sw.screenwidth, viGetY(), 0, 0);
#else
                        gdl = textRender(gdl, &msg.x, &msg.y, dword_CODE_bss_80079DC8[upper_text_buffer_index], ptrFontZurichBoldChars, ptrFontZurichBold, -1, sw.screenwidth, viGetY(), 0, 0);
#endif
                    }
#endif
#ifdef GEVR
                    if (g_gevrStereo && (getPlayerCount() == 1 || netIsActive()))
                    {
                        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
                    }
                    if (gevrTopMode >= 0 && portNativeAspect() > 1.3334f)
                    {
                        /* back to the anchor the callers set (PORT_HUD_ASPECT) */
                        gSPHudAspectEXT(gdl++, gevrLocalViewCount() < 2 ? GE_HUD_ASPECT_CENTER : GE_HUD_ASPECT_NONE);
                    }
#endif
                    gdl = combiner_bayer_lod_perspective(gdl);
                    goto end;
                }
            }
        }
    }

    if (get_debug_testingmanpos_flag())
    {
        theta_x = g_CurrentPlayer->field_488.theta_transform.x;
        debug_angle = (s32) ((atan2f(-theta_x, g_CurrentPlayer->field_488.theta_transform.z) * 180.0f) / M_PI_F);
        directions = g_DebugCompassLabels;
        roomid = bgDebPrintROOMID(g_CurrentPlayer->field_488.current_tile_ptr->room);

        sprintf(debugtext.room, a8s, roomid);
        sprintf(debugtext.x, aX4_0f, g_CurrentPlayer->field_488.collision_position.x);
        sprintf(debugtext.y, aY4_0f, g_CurrentPlayer->field_488.collision_position.y);
        sprintf(debugtext.z, aZ4_0f, g_CurrentPlayer->field_488.collision_position.z);
        sprintf(debugtext.angle, aS3d, ((char *) (&directions)) + (((debug_angle + 0x16) / 0x2d) * 3), debug_angle);

        debug_x = viGetViewLeft() + 0x11;
        debug_y = viGetViewTop() + 0x11;
        debug_boxbottom = debug_y + 0xa;
        gdl = microcode_constructor(gdl);
        gdl = microcode_constructor_related_to_menus(gdl, 0, debug_y, viGetX(), debug_boxbottom + 1, 0x64);
        sw.screenwidth = viGetX();
        gdl = textRender(gdl, &debug_x, &debug_y, debugtext.room, ptrFontBankGothicChars, ptrFontBankGothic, -1, sw.screenwidth, viGetY(), 0, 0);
        debug_x = viGetViewLeft() + 0x57;
        sw.screenwidth = viGetX();
        gdl = textRender(gdl, &debug_x, &debug_y, debugtext.x, ptrFontBankGothicChars, ptrFontBankGothic, -1, sw.screenwidth, viGetY(), 0, 0);
        debug_x = viGetViewLeft() + 0x8d;
        sw.screenwidth = viGetX();
        gdl = textRender(gdl, &debug_x, &debug_y, debugtext.y, ptrFontBankGothicChars, ptrFontBankGothic, -1, sw.screenwidth, viGetY(), 0, 0);
        debug_x = viGetViewLeft() + 0xc3;
        sw.screenwidth = viGetX();
        gdl = textRender(gdl, &debug_x, &debug_y, debugtext.z, ptrFontBankGothicChars, ptrFontBankGothic, -1, sw.screenwidth, viGetY(), 0, 0);
        debug_x = viGetViewLeft() + 0xf9;
        sw.screenwidth = viGetX();
        gdl = textRender(gdl, &debug_x, &debug_y, debugtext.angle, ptrFontBankGothicChars, ptrFontBankGothic, -1, sw.screenwidth, viGetY(), 0, 0);
        gdl = combiner_bayer_lod_perspective(gdl);
    }

    end:
    return gdl;
}


/**
 * Address: 0x7F08B0F0
 */
/* player.c: a view pass past the frame's first (lv.c gevrViewPass) */
extern s32 g_gevrExtraPass;

#ifdef GEVR
static s32 gevrPlayerModelTickOwner(void)
{
    /* Online renders one local viewport. Shuffle order belongs to retail's
     * split-screen passes; using it here leaves copies frozen on other frames. */
    if (netIsActive()) return get_cur_playernum() == netGetLocalSlot() && !g_gevrExtraPass;
    return get_player_position_in_shuffled(get_cur_playernum()) == 0;
}
#endif

/*
 * The multiplayer body's animation, chosen from a player's movement: the
 * chooser playerTick runs on another player's body, moved here unchanged
 * (ppointers[index] is pl, playerGetCrouchPos(index) is crouchpos) so the
 * speedrun ghost (gevr_ghost.c) can pose its body from a recorded run's
 * state, as Dab's Mod poses its ghost with Perfect Dark's
 * playerChooseThirdPersonAnimation. Returns the firing table the body's
 * action keeps (act_bondmulti.unk2c).
 */
struct weapon_firing_animation_table *gevrPlayerBodyChooseAnim(struct player *pl, ChrRecord *chr, s32 crouchpos)
{
    s32 group;
    s32 sub;
    PropRecord *leftprop;
    s32 anim;
    f32 angle;
    f32 frame;
    f32 local90;
    f32 local8c;
    f32 local88;
    f32 fwd;
    f32 startframe;
    struct weapon_firing_animation_table *firingtable;
    s32 i;
    s32 found;
    s32 cur;
    PropRecord *rightprop;
    struct WeaponObjRecord *leftobj;
    struct WeaponObjRecord *rightobj;
    s32 setanim;

    anim = 0;
    firingtable = NULL;
    local90 = -1.0f;
    frame = -1;
    leftprop = chrGetEquippedWeaponProp(chr, GUNLEFT);
    rightprop = chrGetEquippedWeaponProp(chr, GUNRIGHT);
    leftobj = NULL;
    rightobj = NULL;
    setanim = 0;
 
    if (leftprop != NULL)
    {
        leftobj = leftprop->weapon;
    }
    
    if (rightprop != NULL)
    {
        rightobj = rightprop->weapon;
    }
 

    local8c = pl->field_2A08;
    local88 = pl->field_2A0C;
 
    if (pl->bonddead != FALSE)
    {
        found = 0;
 
        for (i = 0; i < g_bondviewBondDeathAnimationsCount; i++)
        {
            cur = pl->players_cur_animation;
 
#ifdef GEVR
            /* offsets, not addresses: see the modelSetAnimation below */
            if (cur == g_bondviewBondDeathAnimations[i])
#else
            if (cur == (g_bondviewBondDeathAnimations[i] + ((s32) ptr_animation_table)))
#endif
            {
                found = 1;
            }
        }
 
        if (found)
        {
            anim = pl->players_cur_animation;
            angle = 0.5f;
        }
        else
        {
#ifdef GEVR
            anim = g_bondviewBondDeathAnimations[randomGetNext() % g_bondviewBondDeathAnimationsCount];
#else
            anim = g_bondviewBondDeathAnimations[randomGetNext() % g_bondviewBondDeathAnimationsCount] + ((s32) ptr_animation_table);
#endif
            angle = 0.5f;
        }
 
        cur = pl->players_cur_animation;
        local8c = 0.0f;
        local88 = 0.0f;
        goto join_768;
    }
 
    if ((leftprop != NULL) && (rightprop != NULL))
    {
        group = 3;
    }
    else if ((leftprop == NULL) && (rightprop == NULL))
    {
        group = 2;
    }
    else if ((leftobj != NULL) && (bondwalkItemCheckBitflags(leftobj->weaponnum, WEAPONSTATBITFLAG_HOLD_AS_GUN) == 0))
    {
        group = 2;
    }
    else if ((rightobj != NULL) && (bondwalkItemCheckBitflags(rightobj->weaponnum, WEAPONSTATBITFLAG_HOLD_AS_GUN) == 0))
    {
        group = 2;
    }
    else if ((leftobj != NULL) && (bondwalkItemCheckBitflags(leftobj->weaponnum, WEAPONSTATBITFLAG_ONLY_1_HANDED) != 0))
    {
        group = 0;
    }
    else if ((rightobj != NULL) && (bondwalkItemCheckBitflags(rightobj->weaponnum, WEAPONSTATBITFLAG_ONLY_1_HANDED) != 0))
    {
        group = 0;
    }
    else
    {
        group = 1;
    }
 
    if (crouchpos == 1)
    {
        goto set_crouch_lean;
    }
    else if (crouchpos == 0)
    {
set_crouch_lean:
        angle = 1.0f;
        sub = 5;
    }
    else if ((pl->speedsideways < -0.18f) && (fabsf(pl->speedsideways) > fabsf(pl->speedforwards) * 1.15f)
             && (firing_animation_groups[group][4].pointer != NULL))
    {
        sub = 4;
        angle = -pl->speedsideways;
 
        /*
         * The turn toward the step, 15 degrees a view pass as the split
         * screen had it: online the frame's one drawn view turns it, not
         * the copies' and the barrels' passes as well.
         */
        if (!g_gevrExtraPass && pl->field_1280 < 90.0f)
        {
            pl->field_1280 = pl->field_1280 + 15.0f;
        }
    }
    else if ((pl->speedsideways > 0.18f) && (fabsf(pl->speedsideways) > fabsf(pl->speedforwards) * 1.15f)
             && (firing_animation_groups[group][3].pointer != NULL))
    {
        sub = 3;
        angle = pl->speedsideways;
 
        if (!g_gevrExtraPass && pl->field_1280 > (-90.0f))
        {
            pl->field_1280 = pl->field_1280 - 15.0f;
        }
    }
    else
    {
        f32 planarMag;
        frame = pl->speedtheta;
 
        if (frame < 0.0f)
        {
            frame = -frame;
        }
 
        fwd = pl->speedforwards;
        planarMag = sqrtf(fwd * fwd + pl->speedsideways * pl->speedsideways);
        if (planarMag > 1.0f) planarMag = 1.0f;
        if (fwd < -0.050000001f)
        {
            fwd = -planarMag;
        }
        else if (fwd > 0.050000001f)
        {
            fwd = planarMag;
        }
 
        if (fwd < -0.050000001f)
        {
            frame = -frame;
 
            if (fwd < frame)
            {
                frame = fwd;
            }
 
            if (pl->headanim == 0 && planarMag < 0.45f)
            {
                goto shared_double_neg;
            }
 
            sub = 2;
 
            if (-0.40000001f < fwd)
            {
shared_double_neg:
                angle = frame + frame;
                sub = 1;
 
                if (angle < (-1.0f))
                {
                    angle = -1.0f;
                }
            }
            else
            {
                angle = frame;
                goto lean_return_to_centre;
            }
        }
        else
        {
            if (0.050000001f < fwd)
            {
                goto shared_framefwd;
            }
            else if (0.050000001f < frame)
            {
shared_framefwd:
                if (frame < fwd)
                {
                    frame = fwd;
                }
            }
            else
            {
                goto set_full_lean;
            }
 
            if (pl->headanim == 0 && planarMag < 0.45f)
            {
                goto shared_double_pos;
            }
 
            sub = 2;
 
            if (fwd < 0.40000001f)
            {
shared_double_pos:
                angle = frame + frame;
                sub = 1;
 
                if (1.0f < angle)
                {
                    angle = 1.0f;
                }
            }
            else
            {
                angle = frame;
                goto lean_return_to_centre;
            }
        }
 
        goto lean_return_to_centre;
 
set_full_lean:
        angle = 1.0f;
        sub = 0;
 
lean_return_to_centre:
        if (!g_gevrExtraPass && 0.0f < pl->field_1280)
        {
            pl->field_1280 = pl->field_1280 - 15.0f;
        }
 
        if (!g_gevrExtraPass && pl->field_1280 < 0.0f)
        {
            pl->field_1280 = pl->field_1280 + 15.0f;
        }
    }
 
    {
        struct firing_anim_struct *fa = &firing_animation_groups[group][sub];
 
        firingtable = fa->pointer;
 
        if (fa->anim != 0)
        {
#ifdef GEVR
            anim = fa->anim;
#else
            anim = fa->anim + (s32) ptr_animation_table;
#endif
        }
 
        angle *= fa->x;
        local90 = fa->z;
        frame = fa->y;
    }
 
    cur = pl->players_cur_animation;
 
join_768:
    if ((firingtable != NULL) && (anim == 0))
    {
#ifdef GEVR
    {
        /* initactorpropstuff.c turned the table's offset into a host
         * pointer in place; its low 32 bits are no animation */
        uintptr_t fp = (uintptr_t)firingtable->anim.anim;
        uintptr_t fb = (uintptr_t)ptr_animation_table;

        anim = (s32)(fp >= fb ? fp - fb : fp);
    }
#else
        anim = *((s32 *) firingtable);
#endif
    }
 
    if (anim != cur)
    {
        setanim = 1;
    }
 
    if (0.0f <= frame)
    {
        if ((pl->bodyModel->animlooping == 0) || (frame != pl->bodyModel->animloopframe))
        {
            setanim = 1;
        }
    }
 
    if (frame < 0.0f)
    {
        if (pl->bodyModel->animlooping)
        {
            setanim = 1;
        }
    }
 
    if (setanim != 0)
    {
        if (pl->bodyModel->anim2 == NULL)
        {
            startframe = (0.0f <= frame) ? (frame) : (0.0f);
#ifdef GEVR
            /*
             * anim, cur and players_cur_animation hold offsets into
             * ptr_animation_table, as the cartridge's tables do; the
             * address is made here at full width. As s32 addresses
             * ("offset + (s32) ptr_animation_table", and a pointer read
             * back through (s32 *)) the heap's top half was dropped: an
             * online match crashed in modelSetAnimFrame on a player body
             * (#62, x1 0x74073894).
             */
            modelSetAnimation(pl->bodyModel, (ModelAnimation *) ((uintptr_t)ptr_animation_table + (u32)anim), 0, startframe, angle, 16.0f);
#else
            modelSetAnimation(pl->bodyModel, (ModelAnimation *) anim, 0, startframe, angle, 16.0f);
#endif
            pl->players_cur_animation = anim;
            pl->field_1288 = angle;
 
            if (0.0f <= frame)
            {
                modelSetAnimLooping(pl->bodyModel, frame, 16.0f);
            }
 
            if (0.0f <= local90)
            {
                modelSetAnimEndFrame(pl->bodyModel, local90);
            }
        }
 
        cur = pl->players_cur_animation;
    }
    else
    {
        if (angle != pl->field_1288)
        {
            modelSetAnimSpeed(pl->bodyModel, angle, 1.0f);
            pl->field_1288 = angle;
        }
 
        cur = pl->players_cur_animation;
    }
 
    if (anim == cur)
    {
        if (firingtable != NULL)
        {
            chr->hidden &= ~CHRHIDDEN_0400;
            chrlvUpdateAimendbackShoulders(chr, firingtable, 0, 1, local8c);
        }
        else
        {
            chr->aimendrshoulder = 0.0f;
            chr->aimendlshoulder = 0.0f;
            chr->hidden |= CHRHIDDEN_0400;
            chr->aimendback = local8c;
        }
    }
 
    chr->aimendsideback = local88;
    chr->aimendcount = 10;

    return firingtable;
}


s32 playerTick(PropRecord *prop)
{
    s32 index;
    ChrRecord *chr;
    s32 group;
    s32 ret;
    s32 sub;
    PropRecord *leftprop;
#ifdef GEVR
    /*
     * Cast to Mtxf * and written by matrix_4x4_multiply_homogeneous, which
     * stores a full 4x4 - sixteen floats - so [15] is four bytes short. The
     * reference port has the same declaration and does not fix it: it builds
     * with -fno-stack-protector, where the overrun lands in adjacent scratch
     * as it did on the N64. Here the canary sits right after it and turns it
     * into __stack_chk_fail in playerTick. Pure local scratch, so widening is
     * the same remedy their notes sanction for this class.
     */
    f32 mtx[16];
#else
    f32 mtx[15];
#endif
    s32 tailret;
    s32 anim;
    f32 angle;
    f32 frame;
    f32 local90;
    f32 local8c;
    f32 local88;
    f32 fwd;
    f32 startframe;
    struct weapon_firing_animation_table *firingtable;
    coord3d off;
    s32 i;
    s32 found;
    s32 cur;
    PropRecord *rightprop;
    struct WeaponObjRecord *leftobj;
    struct WeaponObjRecord *rightobj;
    s32 setanim;
    struct player **ppointers;
 
    index = getPlayerPointerIndex(prop);
    chr = prop->chr;
#ifdef GEVR
    if (chr) gevrRagdollNeedsPose(chr); /* observe respawns even in first-person */
#endif
 
    if (chr != NULL)
    {
        if (
#ifdef GEVR
            gevrPlayerModelTickOwner()
#else
            get_player_position_in_shuffled(get_cur_playernum()) == 0
#endif
            )
        {
            chr->hidden &= ~CHRHIDDEN_FREEZE;
        }
    }
 
    if (chr != NULL)
    {
        if ((g_playerPointers[index]->bodyModel != NULL) && (!(get_debug_render_raster() && (g_playerPointers[index]->cameramode != 1))))
        {
            g_playerPointers[index]->field_AC = 0;
            ret = chrTick(prop);
            g_playerPointers[index]->field_AC = 1;
 
#ifdef GEVR
            /* The intro's root motion must not replace the cleared co-op
             * start (or an owner's network position) with an animated one.
             * Scripted/ending cinematics still move their actor normally. */
            if (!gevrCoopIntroActive())
#endif
            {
                g_playerPointers[index]->field_488.collision_position.x = g_playerPointers[index]->prop->pos.x;
                g_playerPointers[index]->field_488.collision_position.y = g_playerPointers[index]->prop->pos.y;
                g_playerPointers[index]->field_488.collision_position.z = g_playerPointers[index]->prop->pos.z;
                g_playerPointers[index]->field_488.current_tile_ptr = g_playerPointers[index]->prop->stan;
            }
            bondviewUpdatePlayerRoom(g_playerPointers[index]);
 
            if (prop->flags & PROPFLAG_ONSCREEN)
            {
                RenderPosView *rp = g_playerPointers[index]->bodyModel->render_pos;
                matrix_4x4_multiply_homogeneous(currentPlayerGetViewToWorldMtxf(), (Mtxf *) rp, (Mtxf *) mtx);
                g_playerPointers[index]->field_488.pos.x = mtx[12] + (mtx[4] * 7.0f);
                g_playerPointers[index]->field_488.pos.y = mtx[13] + (mtx[5] * 7.0f);
                g_playerPointers[index]->field_488.pos.z = mtx[14] + (mtx[6] * 7.0f);
#ifdef GEVR
                /*
                 * gepc-ref D243 M-190: the cutscene camera's look-at chases
                 * field_3C4/8/C, a leaky integrator of this position. When a
                 * shot change teleports Bond (chrai.c bumps the epoch), re-seed
                 * it at the new position instead of letting it glide there over
                 * ~20 ticks - the PC-only shake in the Dam bungee cutscene,
                 * checked against N64 footage in the reference (M-144).
                 */
                {
                    static u32 lastepoch = 0;
                    static s32 haveepoch = 0;
                    s32 justteleported = !haveepoch || (g_gevrTeleportEpoch != lastepoch);

                    lastepoch = g_gevrTeleportEpoch;
                    haveepoch = 1;

                    if ((g_CameraMode == CAMERAMODE_POSEND) && justteleported)
                    {
                        f32 fx = g_playerPointers[index]->field_488.pos.x;
                        f32 fy = g_playerPointers[index]->field_488.pos.y;
                        f32 fz = g_playerPointers[index]->field_488.pos.z;

                        g_playerPointers[index]->field_3B8.f[0] = fx / S7F081478_FACTOR_2;
                        g_playerPointers[index]->field_3B8.f[1] = fy / S7F081478_FACTOR_2;
                        g_playerPointers[index]->field_3B8.f[2] = fz / S7F081478_FACTOR_2;
                        g_playerPointers[index]->field_3C4 = fx;
                        g_playerPointers[index]->field_3C8 = fy;
                        g_playerPointers[index]->field_3CC = fz;
                    }
                }
#endif
            }
 
            return ret;
        }
    }
 
    if (chr == NULL)
    {
        goto clear_and_return;
    }

    if (g_playerPointers[index]->bodyModel == NULL)
    {
        goto clear_and_return;
    }

#ifdef GEVR
    /* third person (gevr_thirdperson.c): the player's own body, in its own pass */
    if (!gevrTpDrawsOwnBody(index))
#endif
    {
    if (getPlayerCount() < 2)
    {
        goto clear_and_return;
    }

    if (get_cur_playernum() == index)
    {
        goto clear_and_return;
    }
    }

#ifdef GEVR
    {
        extern int vr_mr_diorama_active(void);
        if (netPlayerIsSpectator(index) || (gevrSpectating() && index == netSpectatorTarget() && !g_gevrExtraPass && !vr_mr_diorama_active())
            || gevrCoopCinemaHides(index))   /* co-op (#94): out of a scripted cutscene's shot */
            goto clear_and_return;
    }
    /* When Bond is plucked out into MR room space, gevrMrRoomRender owns his body
     * animation, firing state, and model ticking; don't let playerTick clobber them. */
    if (g_playerPointers[index] == g_CurrentPlayer && vr_mr_active() && vr_mr_room_bond_active())
    {
        prop->flags &= ~PROPFLAG_ONSCREEN;
        return TICKOP_NONE;
    }
#endif
    firingtable = NULL;
    ppointers = g_playerPointers;
 
    if (
#ifdef GEVR
        gevrPlayerModelTickOwner()
#else
        get_player_position_in_shuffled(get_cur_playernum()) == 0
#endif
        )
    {
        g_PlayerTickCount = g_PlayerTickCount + 1;
    }
 
    /**
     * If the player count is 1 we jump to the bottom of the function with goto clear_and_return, so this block only applies to MP.
     * g_PlayerTickCount advances once for each remote player's prop ticked during the pass of the viewport whose player is first in the shuffle order.
     * That means g_PlayerTickCount reaches 2 after one frame of a 2 player game, and part way through the first frame of a 3 or 4 player game.
     * Nothing *ever* resets g_PlayerTickCount, so we're skipping this whole block only once per boot. The reason for doing this though
     * isn't quite clear so do chime in if you have any theories.
     */
    if (g_PlayerTickCount >= 2
#ifdef GEVR
        && !(ppointers[index] == g_CurrentPlayer && vr_mr_active() && vr_mr_room_bond_active())
#endif
    )
    {
        firingtable = gevrPlayerBodyChooseAnim(ppointers[index], chr, playerGetCrouchPos(index));
    }
 
    prop->pos.x = ppointers[index]->field_488.collision_position.x;
    prop->pos.y = ppointers[index]->field_488.collision_position.y;
    prop->pos.z = ppointers[index]->field_488.collision_position.z;
    prop->stan = ppointers[index]->field_488.current_tile_ptr;
 
    getsuboffset(chr->model, &off);
    off.x = prop->pos.x;
    off.z = prop->pos.z;
    setsuboffset(chr->model, &off);
    setsubroty(chr->model, (((360.0f - ppointers[index]->vv_theta) + ppointers[index]->field_1280) * M_TAU_F) / 360.0f);
 
    chr->chrflags |= CHRFLAG_INIT;
    chr->actiontype = ACT_BONDMULTI;
    chr->act_bondmulti.unk2c = (f32 *) firingtable;
 
    chrSetFiring(chr, GUNRIGHT, ppointers[index]->hands[GUNRIGHT].field_87D);
    chrSetFiring(chr, GUNLEFT, ppointers[index]->hands[GUNLEFT].field_87D);
 
    tailret = chrTick(prop);
 
    for (i = 0; i != 2; i++)
    {
        if (sub_GAME_7F02D630(chr, i, &ppointers[index]->field_2A18[i]) != 0)
        {
            (&ppointers[index]->field_2A30)[i] = D_80048380;
        }
        else if ((&ppointers[index]->field_2A30)[i] < (D_80048380 - 1))
        {
            ppointers[index]->field_2A18[i].x = ppointers[index]->hands[i].field_B58.x;
            ppointers[index]->field_2A18[i].y = ppointers[index]->hands[i].field_B58.y;
            ppointers[index]->field_2A18[i].z = ppointers[index]->hands[i].field_B58.z;
        }
    }
 
    chr->hidden |= CHRHIDDEN_FREEZE;
 
    prop->pos.x = ppointers[index]->field_488.collision_position.x;
    prop->pos.y = ppointers[index]->field_488.collision_position.y;
    prop->pos.z = ppointers[index]->field_488.collision_position.z;
    prop->stan = ppointers[index]->field_488.current_tile_ptr;
 
    return tailret;
 
clear_and_return:
#ifdef GEVR
    gevrRagdollCapturePlayer(chr);
#endif
    prop->flags &= ~PROPFLAG_ONSCREEN;

    return TICKOP_NONE;
}


/**
 * Address 0x7F08BCB8.
 */
Gfx * bondviewRemoved7F08BCB8(Gfx *arg0)
{
    #ifdef DEBUG
    // removed
    #endif

    return arg0;
}


/**
 * Address 0x7F08BCC0.
 */
Gfx *bondviewRenderProp(PropRecord *arg0, Gfx *arg1, s32 arg2)
{
    if (arg0->chr != NULL)
    {
        arg1 = chrRenderProp(arg0, arg1, arg2);
    }

    return arg1;
}





/**
 * Address 0x7F08BCF4.
 */
Gfx* bondviewGfxPlayerField5cMatrix(Gfx* gdl)
{
    gSPMatrix(gdl++, currentPlayerGetMatrix10C8(), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    return gdl;
}





/**
 * Unreferenced.
 *
 * Address 0x7F08BD18.
 */
void bondviewTransformPosToViewMatrix(RenderPosView *arg0)
{
    Mtxf sp18;

    matrix_4x4_copy(&arg0->pos, (Mtxf *) &sp18);
    matrix_4x4_f32_to_s32((Mtxf *) &sp18, &arg0->view);
}



/**
 * Address 0x7F08BD48.
 *
 * Notes: Similar to sub_GAME_7F08BE2C.
 *
 */
void bondviewTransformManyPosToViewMatrix(RenderPosView * arg0, s32 arg1)
{
    Mtxf mtx;
    RenderPosView* rpv_entry;
    s32 i;

    i = 0;
    if (arg1 <= 0) { return; }

    // Couldn't find a better matching loop
    rpv_entry = arg0;
    do
    {
        matrix_4x4_copy(&rpv_entry->pos, &mtx);
        matrix_4x4_f32_to_s32(&mtx, &arg0[i].pos);
        i++;
        rpv_entry++;
    } while (i != arg1);
}



/**
 * Unreferenced.
 *
 * Address 0x7F08BDC4.
 */
void sub_GAME_7F08BDC4(Mtxf *arg0)
{
    Mtxf sp20;

    matrix_4x4_copy(arg0, (Mtxf *) &sp20);
    sp20.m[3][0] -= g_CurrentPlayer->previous_model_pos.f[0];
    sp20.m[3][1] -= g_CurrentPlayer->previous_model_pos.f[1];
    sp20.m[3][2] -= g_CurrentPlayer->previous_model_pos.f[2];
    matrix_4x4_f32_to_s32((Mtxf *) &sp20, arg0);
}


/**
 * Unreferenced.
 *
 * Address 0x7F08BE2C.
 */
void sub_GAME_7F08BE2C(Mtxf *matrices, s32 count)
{
    Mtxf copy;
    s32 i;

    for (i = 0; i < count; i++)
    {
        matrix_4x4_copy((Mtxf *)((uintptr_t)matrices + i * sizeof(Mtxf)), &copy);

        copy.m[3][0] -= g_CurrentPlayer->previous_model_pos.x;
        copy.m[3][1] -= g_CurrentPlayer->previous_model_pos.y;
        copy.m[3][2] -= g_CurrentPlayer->previous_model_pos.z;

        matrix_4x4_f32_to_s32(&copy, matrices + i);
    }
}


void sub_GAME_7F08BEEC(Mtxf *matrices, s32 count)
{
    Mtxf sp40;
    s32 i;

    for (i = 0; i < count; i++)
    {
        matrix_4x4_multiply_homogeneous(currentPlayerGetViewToWorldMtxf(), matrices + i, &sp40);

        sp40.m[3][0] -= g_CurrentPlayer->current_model_pos.f[0];
        sp40.m[3][1] -= g_CurrentPlayer->current_model_pos.f[1];
        sp40.m[3][2] -= g_CurrentPlayer->current_model_pos.f[2];

        matrix_4x4_f32_to_s32(&sp40, matrices + i);
    }
}


s32 getMissiontimer(void) {
#ifdef VERSION_EU
    return (mission_timer * 60) / 50;
#else
    return mission_timer;
#endif
}


void SurroundWithExplosions(int delay)
{
    g_SurroundBondWithExplosionsFlag = 1;
    g_SurroundBondWithExplosionsTicks = delay + g_GlobalTimer;
    g_PlayerTickExplodeCreatePosition = 0;
}

#ifdef GEVR
/*
 * The player struct's size and the offset of a late field, as the game's own
 * files lay it out. port/src/input.c compares them with its view once at
 * startup: a mismatch means some member changes size across the C/port
 * boundary (see the bool note in bondtypes.h).
 */
void gevrPlayerLayout(u32 *size, u32 *pausestate)
{
    *size = sizeof(struct player);
    *pausestate = __builtin_offsetof(struct player, pause_state);
}
#endif
