#include <ultra64.h>
#include <limits.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <bondgame.h>
#include <music.h>
#include <snd.h>
#include "bondview.h"
#ifdef GEVR
#include "gevr_hand_reload.h"
#include "gevr_oddjobhat.h"
#endif
#include "bondinv.h"
#include "gun.h"
#include "chrobjdata.h"
#include "game/propobj.h"
#include "game/objective_status.h"
#include "quaternion.h"
#include "image_bank.h"
#include "bondwalk2.h"
#include "othermodemicrocode.h"
#include "player.h"
#include "lv.h"
#include "random.h"
#include "math_asinfacosf.h"
#include "loadobjectmodel.h"
#include "objecthandler.h"
#include "image.h"
#include "tex.h"
#include "debugmenu_handler.h"
#include "fr.h"
#include "assets/obseg/text/LgunE.h"
#include "textrelated.h"
#include "chrai.h"
#include "model.h"
#include "options.h"
#include "mpmenu.h"
#include "joy.h"
#include "matrixmath.h"
#include "bondinv.h"
#include "stan.h"
#include "gbi_extension.h"


// bss
ALSoundState *g_CasingSfxState;
ALSoundState* g_UnusedSfxState; // Unused, type assumed from surrounding variables.
ALSoundState* g_ImpactSfxStates[NUM_IMPACT_SFX_STATES];

CasingRecord g_Casings[20];
s32 dword_CODE_bss_80076A48; // Unused

#ifdef GEVR
s32 g_gevrMotionThrowActive[2] = { 0, 0 };
struct coord3d g_gevrMotionThrowVel[2];

/*
 * #384: the throw aim help (bondview2.c gevrMotionThrowAssist) on a motion
 * throw's velocity, from where the item leaves (the hand,
 * throw_item_pos_related) and with Bond's own movement that the throw adds
 * after, as below.
 */
static void gevrMotionThrowAssistAt(s32 hand, struct coord3d *vel)
{
    extern void gevrMotionThrowAssist(s32 hand, struct coord3d *vel, const struct coord3d *src, const struct coord3d *carry);
    struct PropRecord *pp = getCurrentPlayerProp();
    struct coord3d *prev = getCurrentPlayerPrevPos();
    struct coord3d src, carry;

    src.f[0] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][0];
    src.f[1] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][1];
    src.f[2] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][2];
    carry.f[0] = carry.f[1] = carry.f[2] = 0.0f;
    if (g_ClockTimer > 0 && pp != NULL && prev != NULL)
    {
        carry.f[0] = (pp->pos.f[0] - prev->f[0]) / g_GlobalTimerDelta;
        carry.f[1] = (pp->pos.f[1] - prev->f[1]) / g_GlobalTimerDelta;
        carry.f[2] = (pp->pos.f[2] - prev->f[2]) / g_GlobalTimerDelta;
    }
    gevrMotionThrowAssist(hand, vel, &src, &carry);
}

/*
 * Online projectiles, after Perfect Dark port-net's SVC_PROP_SPAWN with
 * GEVR's owner -> host -> peers relay. The owner's spawner sends its spawn
 * point, velocity and orientation; the other headsets run the same spawner
 * for that player's copy and it takes them instead of its own (a copy has
 * no first-person hand to throw from, and its view matrices are not built
 * online). The projectile then flies and bounces on every headset; the
 * explosion itself comes from the owner (explosion.c).
 */
static struct {
    s32 active;
    coord3d pos, vel, extra;
    f32 rot[9];
} s_gevrNetSpawn;

s32 gevrNetProjectile(s32 kind, s32 hand, coord3d *pos, coord3d *vel, Mtxf *rot, coord3d *extra)
{
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    extern void netSendProjectile(s32 kind, s32 hand, s32 item, const coord3d *pos, const coord3d *vel,
                                  const f32 *rot9, const coord3d *extra, s32 cooktimer);
    s32 i;

    if (s_gevrNetSpawn.active)
    {
        *pos = s_gevrNetSpawn.pos;
        *vel = s_gevrNetSpawn.vel;
        for (i = 0; i < 9; i++)
        {
            rot->m[i / 3][i % 3] = s_gevrNetSpawn.rot[i];
        }
        if (extra != NULL)
        {
            *extra = s_gevrNetSpawn.extra;
        }
        return TRUE;
    }

    if (netIsActive() && gevrNetOwnsSlot(get_cur_playernum()))
    {
        f32 rot9[9];

        for (i = 0; i < 9; i++)
        {
            rot9[i] = rot->m[i / 3][i % 3];
        }
        netSendProjectile(kind, hand, getCurrentPlayerWeaponId(hand), pos, vel, rot9, extra,
                          g_CurrentPlayer->last_z_trigger_timer);
    }
    return FALSE;
}

void gevrNetSpawnProjectile(s32 slot, s32 kind, s32 hand, s32 item, const coord3d *pos, const coord3d *vel,
                            const f32 *rot9, const coord3d *extra, s32 cooktimer)
{
    extern int netGetLocalSlot(void);
    extern int gevrNetSlotIsLocalHuman(int slot);
    extern void gevrSetCopyTrace(s32 on);
    s32 prev = get_cur_playernum();
    s32 local = netGetLocalSlot();
    struct player *pl;
    struct player *localpl;
    Mtxf *savedv2w;
    Mtxf *savedw2v;
    ITEM_IDS savedweapon;
    s32 savedcook;
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || gevrNetSlotIsLocalHuman(slot) || local < 0 || local >= MAX_PLAYER_COUNT || hand < 0 || hand > 1)
    {
        return;
    }
    pl = g_playerPointers[slot];
    localpl = g_playerPointers[local];
    if (pl == NULL || pl->prop == NULL || pl->prop->stan == NULL || localpl == NULL || localpl->viewtoworldmtxf == NULL)
    {
        return;
    }

    /* the spawners read the view matrices before taking the sent values */
    savedv2w = pl->viewtoworldmtxf;
    savedw2v = pl->field_10CC;
    savedweapon = pl->hands[hand].weaponnum;
    savedcook = pl->last_z_trigger_timer;
    pl->viewtoworldmtxf = localpl->viewtoworldmtxf;
    pl->field_10CC = localpl->field_10CC;
    pl->hands[hand].weaponnum = (ITEM_IDS)item;
    pl->last_z_trigger_timer = cooktimer;

    s_gevrNetSpawn.pos = *pos;
    s_gevrNetSpawn.vel = *vel;
    s_gevrNetSpawn.extra = *extra;
    for (i = 0; i < 9; i++)
    {
        s_gevrNetSpawn.rot[i] = rot9[i];
    }
    s_gevrNetSpawn.active = TRUE;

    set_cur_player(slot);
    gevrSetCopyTrace(TRUE);

    switch (kind)
    {
        case GEVR_NETPROJ_GRENADE:
            generate_player_thrown_grenade(hand);
            break;
        case GEVR_NETPROJ_KNIFE:
            generate_player_thrown_knife(hand);
            break;
        case GEVR_NETPROJ_OBJECT:
            generate_player_thrown_object(hand);
            break;
        case GEVR_NETPROJ_GLGRENADE:
            gunSpawnGLGrenade(hand);
            break;
        case GEVR_NETPROJ_ROCKET:
            gunFireTankShell(hand);
            {
                /* the rocket leaves the copy's launcher until its reload (gevr_heldgun.c) */
                extern void gevrHeldGunRocketFired(s32 slot, s32 hand);

                gevrHeldGunRocketFired(slot, hand);
            }
            break;
    }

    gevrSetCopyTrace(FALSE);
    set_cur_player(prev);
    s_gevrNetSpawn.active = FALSE;
    pl->viewtoworldmtxf = savedv2w;
    pl->field_10CC = savedw2v;
    pl->hands[hand].weaponnum = savedweapon;
    pl->last_z_trigger_timer = savedcook;
}
#endif

#ifdef REFRESH_PAL
    /* PAL */
    #define THROWN_ITEM_REFRESH_RATE                   50
    #define THROWN_ITEM_TIMER_SOLO                     250
    #define THROWN_ITEM_TIMER_MULTI                    150
    #define THROWN_ITEM_TIMER_DEFAULT                  200
    #define GLGRENADE_TIMER                            1000
    #define DUAL_WIELD_TRIGGER_SWAP_TICKS              24
    #define DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS       36
    #define WATCH_SOUND_DURATION_TICKS                 250
    #define GUN_SPRING_DAMP                            0.9402999877929688f
    #define GUN_SPRING_SCALE                           0.05970001220703125f
#else
    /* NTSC */
    #define THROWN_ITEM_REFRESH_RATE                   60
    #define THROWN_ITEM_TIMER_SOLO                     300
    #define THROWN_ITEM_TIMER_MULTI                    180
    #define THROWN_ITEM_TIMER_DEFAULT                  240
    #define GLGRENADE_TIMER                            1200
    #define DUAL_WIELD_TRIGGER_SWAP_TICKS              20
    #define DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS       30
    #define WATCH_SOUND_DURATION_TICKS                 300
    #define GUN_SPRING_DAMP                            0.95f
    #define GUN_SPRING_SCALE                           0.050000012f
#endif

extern f32 g_GLGrenadeLaunchUnk8C;
extern f32 g_GLGrenadeLaunchUnk94;
extern f32 g_TankShellSpeed;

// data
////D:80032440
//rgba_u8 D_80032440[] = {
//	{0x96, 0x96, 0x96, 0},
//	{0x96, 0x96, 0x96, 0}
//};
//
////D:80032448
//rgba_u8 D_80032448[] = {
//	{0xFF, 0xFF, 0xFF, 0},
//	{0xFF, 0xFF, 0xFF, 0},
//	{0xB2, 0x4D, 0x2E, 0}
//};
/**
 * Controls the lighting on environment mapped weapons such as the Cougar Magnum and Golden Gun.
 */
Lights1 g_WeaponEnvmapLight = gdSPDefLights1(
    0x96, 0x96, 0x96,   // ambient RGB
    0xff, 0xff, 0xff,   // diffuse RGB
    0xb2, 0x4d, 0x2e);  // direction
//D:80032454
//u32 D_80032454 = 0;

//D:80032458
u32 D_80032458 = 0;

//D:8003245C
#ifdef GEVR
/* D45 (gepc-ref): Gfx slots are 16 bytes on a 64-bit host, so a model file's
 * display-list regions double, and texLoadFromGdl's texture-marker expansion
 * adds more RDP commands on top. The per-hand buffer holds the model region
 * plus the texture pool after it, and bondview's body+head+held-prop chain
 * (bondview2.c, no-chr path) uses the same buffers; its worst case is
 * 0x1DB9A, and the suit path needs pool 0xA0B0 + region 0x18000 = 0x220B0. */
u32 size_item_buffer[] = {0x23000, 0x23000};
#else
u32 size_item_buffer[] = {0x14820, 0x14820};
#endif

//D:80032464
#ifdef GEVR
/* D45 (gepc-ref): the model region inside that buffer. The largest weapon
 * model file is GautoshotZ at 0xE788 once converted. At the N64's 0x7530,
 * sub_GAME_7F0762E0 moves the file's tail to the end of the region and writes
 * the expanded display lists back from the front; with host-sized files the
 * writer overtook the unread tail, and switching to a freshly loaded gun
 * (Gtt33Z, the DD44) walked into a display list of zeros:
 * "FATAL: Unknown GBI opcode 0x00". The silenced PP7 already logged
 * "no room to rewrite its display lists (file 25264, allocation 30000)".
 * Must grow together with size_item_buffer: the texture pool is the
 * difference, and growing this alone would shrink it from 0xD2F0 to 0x5820. */
u32 D_80032464[] ={0xF000, 0xF000};
#else
u32 D_80032464[] ={0x7530, 0x7530};
#endif



//D:8003246C
CartridgeModelFileRecord ejected_cartridge[] = {
	{&cartridge_header, "GcartridgeZ"},
	{&cartrifle_header, "GcartrifleZ"},
	{&cartblue_header, "GcartblueZ"},
	{&cartshell_header, "GcartshellZ"},
	{0, ""}
};

#include <assets/obseg/gun/gunWeaponStats.inc.c>

//D:80033924
#include <assets/obseg/gun/gunModelFileRecord.inc.c>

//D:80034C9C
u32 cartridges_eject = 0;
//D:80034CA0
u32 g_gunDebKeyframeIndex = 0;

//D:80034CA4
u32 D_80034CA4[] = {
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,    0x3F000000,
	0x41000000,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,           0x0,
	0x3F000000,    0x41000000,           0x0,    0x40C00000,
	0xBFC00000,           0x0,    0x40B487B1,    0x3E70C0AD,
	0x3E0AE536,    0x3F000000,    0x41000000,           0x0,
	0x41480000,    0xC0600000,           0x0,    0x40C159EC,
	0x3D374BC7,    0x3F0E4378,    0x3F000000,    0x41000000,
	       0x0,    0xC1200000,    0xC1300000,           0x0,
	0x3F9ED962,    0x3EA24C40,    0x3F8B0DF1,    0x3F000000,
	0x41000000,           0x0,    0xC1600000,    0xC1700000,
	       0x0,    0x3FEA4780,    0x40C498E3,    0x3FA316D3,
	0x3F000000,    0x41200000,           0x0,    0xBF800000,
	0xC1100000,           0x0,    0x3EC4BBA1,    0x3EB87C42,
	0x3DD75968,    0x3F000000,    0x41200000,           0x0,
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,    0x3F000000,    0x41A00000,
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,    0x3F000000,
	0x41A00000,           0x1,           0x0,           0x0,
	       0x0,           0x0,           0x0,           0x0,
	       0,           0
};

u32 D_80034E0C[] = {
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,    0x3F000000,
	0x41000000,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,           0x0,
	0x3F000000,    0x41000000,           0x0,    0xC1080000,
	0xC0C00000,           0x0,    0x40AF7506,    0x40BAB4B9,
	0x40C2A5C2,    0x3F000000,    0x41000000,           0x0,
	0xC0400000,    0xC0600000,           0x0,    0x3ECE08F2,
	0x40B75721,    0x40B62409,    0x3F000000,    0x41000000,
	       0x0,    0xBF000000,    0xC1080000,           0x0,
	0x3F9DFD7A,    0x40B768CD,    0x40B37BDF,    0x3F000000,
	0x41000000,           0x0,    0x40E00000,    0xC1E40000,
	0xBFC00000,    0x3FA74949,    0x40B63EBC,    0x40B6443D,
	0x3F000000,    0x41200000,           0x0,    0xBFC00000,
	0xC1100000,           0x0,    0x3D8ADEEC,    0x40C84E72,
	0x3E506749,    0x3F000000,    0x41200000,           0x0,
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,    0x3F000000,    0x41A00000,
	       0x0,           0x0,           0x0,           0x0,
	       0x0,           0x0,           0x0,    0x3F000000,
	0x41A00000,           0x1,           0x0,           0x0,
	       0x0,           0x0,           0x0,           0x0,
           0x0,           0x0
};

/**
 * Throwing Knife animation for when Z is pressed/held down.
 */
struct Weapon1PTransformKeyframe throwKnifeDrawBackKeyframes[6] = {
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 4.5f}, { 5.576369f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 20.5f}, { 5.26209f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 3.0f, 5.5f}, { 0.031375f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Throwing Knife animation for when Z is released.
 */
struct Weapon1PTransformKeyframe throwKnifeReleaseKeyframes[6] = {
    { 0, { 0.0f, 0.0f, 4.5f}, { 5.576369f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 20.5f}, { 5.26209f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 3.0f, 5.5f}, { 0.031375f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, -20.0f, 18.0f}, { 0.785458f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 0, { 0.0f, -20.0f, 18.0f}, { 0.785458f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Keyframes for the Grenade which is strange since you cannot see it on screen. Perhaps the developers once intended to have a proper first person Grenade throwing animation?
 */
struct Weapon1PTransformKeyframe grenadeThrowKeyframes[6] = {
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 10.0f, 12.5f, 17.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 10.0f, 34.5f, 25.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 0, { 10.0f, 34.5f, 25.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Keyframes for the Timed Mine, but changing the durations has no effect.
 */
struct Weapon1PTransformKeyframe timedMineThrowKeyframes[6] = {
    { 0, { 10.0f, 34.5f, 25.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 0, { 10.0f, 34.5f, 25.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 0, { 10.0f, 12.5f, 17.5f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Keyframes for the Proximity Mine. Changing the durations does effect the time it takes to throw the mine, although nothing is seen on screen.
 */
struct Weapon1PTransformKeyframe proxMineThrowKeyframes[6] = {
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 0.0f, 0.0f, 4.5f}, { 5.576369f, 0.0f, 0.0f}, 0.5f, 4.0f},
    { 0, { 0.0f, 0.0f, 20.5f}, { 5.26209f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 3.0f, 5.5f}, { 0.031375f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Keyframes for the Remote Mine. Changing the durations does not effect the time it takes to throw them,
 * but it does change the time it takes before you can throw another.
 */
struct Weapon1PTransformKeyframe remoteMineThrowKeyframes[7] = {
    { 0, { 0.0f, 0.0f, 4.5f}, { 5.576369f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 20.5f}, { 5.26209f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 3.0f, 5.5f}, { 0.031375f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, -20.0f, 18.0f}, { 0.785458f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Slapper attack when the hand starts at the right of the screen then chops downward and to the left.
 */
Weapon1PTransformKeyframe fistMeleeKeyframes1[10] = {
    { 0, {   0.0f,  0.0f, 0.0f }, {      0.0f,      0.0f,      0.0f }, 0.5f, 10.0f },
    { 0, {   0.0f,  0.0f, 0.0f }, {      0.0f,      0.0f,      0.0f }, 0.5f, 10.0f },
    { 0, {   6.0f, 23.0f, 0.0f }, {  5.91572f, 0.085832f, 0.219482f }, 0.5f, 10.0f },
    { 0, {  18.0f, 35.0f, 9.5f }, { 4.998193f, 0.084203f, 0.268954f }, 0.5f, 10.0f },
    { 0, { -20.0f, 25.5f, 4.0f }, { 0.126148f, 0.304284f, 0.548047f }, 0.5f, 10.0 },
    { 0, { -28.0f, -4.0f, 2.0f }, { 0.506821f,  0.51473f, 0.484098f }, 0.5f,  1.0f },
    { 0, { -28.0f, -4.0f, 2.0f }, { 0.506821f,  0.51473f, 0.484098f }, 0.5f,  1.0f },
    { 0, {   0.0f,  0.0f, 0.0f }, {      0.0f,      0.0f,      0.0f }, 0.5f, 20.0f },
    { 0, {   0.0f,  0.0f, 0.0f }, {      0.0f,      0.0f,      0.0f }, 0.5f, 20.0f },
    { 1, {   0.0f,  0.0f, 0.0f }, {      0.0f,      0.0f,      0.0f }, 0.0f,  0.0f }
};

/**
 * Slapper attack when the hand moves to the left of the screen then chops downward and to the right.
 */
Weapon1PTransformKeyframe fistMeleeKeyframes2[10] = {
       { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
       { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 10.0f},
       { 0, { -6.0f, 23.0f, 0.0f}, { 5.08683f, 6.131295f, 5.534376f}, 0.5f, 10.0f},
       { 0, { -18.0f, 35.0f, 9.5f}, { 4.880698f, 0.070396f, 5.53615f}, 0.5f, 10.0f},
       { 0, { 8.0f, 25.5f, 4.0f}, { 0.107213f, 6.062361f, 5.404225f}, 0.5f, 10.0f},
       { 0, { 28.0f, -4.0f, 2.0f}, { 0.107213f, 6.062361f, 5.404225f}, 0.5f, 1.0f},
       { 0, { 28.0f, -4.0f, 2.0f}, { 0.107213f, 6.062361f, 5.404225f}, 0.5f, 1.0f},
       { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
       { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
       { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Sniper swing right to left.
 */
Weapon1PTransformKeyframe sniperMeleeKeyframes1[11] = {
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 9.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, {9.5f, -0.5f, 3.5f}, { 0.291053f, 5.584375f, 6.212358f}, 0.5f, 8.0f},
    { 0, {18.0f, 7.5f, 3.5f}, { 0.439372f, 5.945201f, 5.993666f}, 0.5f, 8.0f},
    { 0, {-9.0f, 8.5f, 5.5f}, { 0.704803f, 0.194459f, 6.168447f}, 0.5f, 7.0f},
    { 0, {-29.0f, -5.5f, 5.5f}, { 2.281831f, 1.106353f, 1.489998f}, 0.5f, 7.0f},
    { 0, {-57.5f, -27.5f, 5.5f}, { 2.281831f, 1.106353f, 1.489998f}, 0.5f, 7.0f},
    { 0, {-19.5f, -20.0f, 5.5f}, { 1.22519f, 0.726087f, 1.210713f}, 0.5f, 15.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 20.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Sniper swing left to right.
 */
Weapon1PTransformKeyframe sniperMeleeKeyframes2[11] = {
    { 0, {   0.0f,  0.0f,  0.0f }, {                 0.0f,                 0.0f,                 0.0f }, 0.5f,  9.0f },
    { 0, {   0.0f,  0.0f,  0.0f }, {                 0.0f,                 0.0f,                 0.0f }, 0.5f,  8.0f },
    { 0, { -15.5f,  0.5f, 15.0f }, {  0.9344959855079651f,  0.6256099939346313f,  0.2237969934940338f }, 0.5f,  8.0f },
    { 0, { -23.0f,  2.0f, 12.0f }, {  1.8016400337219238f,  0.9494050145149231f,  0.6307389736175537f }, 0.5f,  8.0f },
    { 0, { -18.0f, -0.5f,  4.0f }, {  0.8478249907493591f,  0.9247649908065796f, 0.07744300365447998f }, 0.5f,  7.0f },
    { 0, {  10.5f,  5.0f,  2.5f }, { 0.22940599918365479f, 0.24570399522781372f, 0.09906300157308578f }, 0.5f,  7.0f },
    { 0, {  18.0f,  5.0f,  2.5f }, { 0.03281300142407417f,    6.20933723449707f,  0.1350640058517456f }, 0.5f,  7.0f },
    { 0, {   9.5f,  3.5f, -1.5f }, {   6.273238182067871f,   6.005795001983643f, 0.08971499651670456f }, 0.5f,  7.0f },
    { 0, {   0.0f,  0.0f,  0.0f }, {                 0.0f,                 0.0f,                 0.0f }, 0.5f, 20.0f },
    { 0, {   0.0f,  0.0f,  0.0f }, {                 0.0f,                 0.0f,                 0.0f }, 0.5f, 20.0f },
    { 1, {   0.0f,  0.0f,  0.0f }, {                 0.0f,                 0.0f,                 0.0f }, 0.0f,  0.0f },
};

/**
 * Animation when the Taser is lowering to fire position.
 */
Weapon1PTransformKeyframe taserFireKeyFrames[6] = {
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    { 0, { 0.5f, -6.0f, -8.0f}, { 0.439468f, 0.278829f, 0.195178f}, 0.5f, 8.0f},
    { 0, { -2.0f, -8.0f, -10.0f}, { 1.101655f, 0.460753f, 0.570961f}, 0.5f, 8.0f},
    { 0, { -2.0f, -8.0f, -10.0f}, { 1.101655f, 0.460753f, 0.570961f}, 0.5f, 8.0f},
    { 1, { 0.0f, 0.0f, 0.0f}, { 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

/**
 * Animation once the Taser has fired and goes back to idle position.
 */
Weapon1PTransformKeyframe taserRaiseKeyframes[6] = {
    {0, { -2.0f, -8.0f, -10.0f}, {1.101655f, 0.460753f, 0.570961f}, 0.5f, 8.0f},
    {0, { -2.0f, -8.0f, -10.0f}, {1.101655f, 0.460753f, 0.570961f}, 0.5f, 8.0f},
    {0, { 0.5f, -6.0f, -8.0f}, {0.439468f, 0.278829f, 0.195178f}, 0.5f, 8.0f},
    {0, { 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    {0, { 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 8.0f},
    {1, { 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}
};

coord3d D_80035C40 = {0.0f, 0.0f, 0.0f};
coord3d D_80035C4C = {0.0f, 0.0f, 0.0f};
coord3d D_80035C58 = {0.0f, 0.0f, -1.0f};
coord3d D_80035C64 = {0.0f, 1.0f, 0.0f};
coord3d D_80035C70 = {6.2536321f, 6.2592888f, 0.204238f};
coord3d D_80035C7C = {0.25044999f, 0.90482301f, 0.28716999f};
coord3d D_80035C88 = {1.715736f, 0.37460899f, 0.92193699f};

//D:80035C94
f32 D_80035C94 = 0;


//D:80035C98
Vtx D_80035C98 = {0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff };
//D:80035CA8
coord3d D_80035CA8 = { 0.0f, 0.0f, 0.0f };
//D:80035CB4
coord3d D_80035CB4 = { 0.0f, 0.0f, 0.0f };
//D:80035CC0
u32 D_80035CC0 = 0;



//D:80035CC4
u32 D_80035CC4[] =                      { 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,           0,  0};
/* ModelRenderData D_8002CCBC = {NULL,
                                TRUE,
                                0x00000003,
                                NULL,
                                NULL,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0,
                                {0, 0, 0, 0},
                                {0, 0, 0, 0},
                                CULLMODE_BOTH};
*/
//D:80035D00
u32 D_80035D00 = 0;
//D:80035D04
u32 D_80035D04[] = {1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
//D:80035D44
u32 watchControllerButtonBases[] = {
	1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

//D:0x80035E04
struct RicochetSoundsSmall ricochet_sounds_small = {
    RICO_8_AFDM_A_SFX, RICO_8_AFDM_B_SFX, RICO_8_AFDM_C_SFX, RICO_8_AFDM_D_SFX,
    RICO_8_AFDM_A_SFX, RICO_8_AFDM_B_SFX, RICO_8_AFDM_C_SFX, RICO_8_AFDM_D_SFX,
    RICO_8_AFDM_A_SFX, RICO_8_AFDM_B_SFX, RICO_8_AFDM_C_SFX, RICO_8_AFDM_D_SFX,
    RICO_5_A_SFX,      RICO_5_B_SFX,      RICO_5_C_SFX,      RICO_5_D_SFX,
    RICO_6_HBBA_A_SFX, RICO_6_HBBA_B_SFX, RICO_6_HBBA_C_SFX, RICO_6_HBBA_D_SFX
};

//D:80035E2C
struct PunchSounds punch_sounds = {
    PUNCH1_SFX,
    PUNCH2_SFX,
    PUNCH3_SFX
};

//D:80035E34
struct BulletFleshSounds bullet_flesh_sounds = {
    HIT_BULLET_FLESH_SFX,
    HIT_BULLET_FLESH_SFX
};

struct LaserRichochetSounds laser_ricochet_sounds = {
    RICO_LASER2_SFX,
    RICO_LASER3_SFX
};

struct RicochetSoundsLarge ricochet_sounds_large = {
	RICO_12_GBU_A_SFX, RICO_12_GBU_B_SFX, RICO_12_GBU_C_SFX, RICO_12_GBU_D_SFX,
    RICO_6_TAJ_A_SFX,  RICO_6_TAJ_B_SFX,  RICO_6_TAJ_C_SFX,  RICO_6_TAJ_D_SFX,
    RICO_6_TAJ_A_SFX,  RICO_6_TAJ_B_SFX,  RICO_6_TAJ_C_SFX,  RICO_6_TAJ_D_SFX,
    RICO_6_TAJ_A_SFX,  RICO_6_TAJ_B_SFX,  RICO_6_TAJ_C_SFX,  RICO_6_TAJ_D_SFX,
    RICO_4_A_SFX,      RICO_4_B_SFX,      RICO_4_B_SFX,      RICO_4_C_SFX,
    RICO_4_A_SFX,      RICO_4_B_SFX,      RICO_4_B_SFX,      RICO_4_C_SFX,
    RICO_4_A_SFX,      RICO_4_B_SFX,      RICO_4_B_SFX,      RICO_4_C_SFX,
    RICO_5_A_SFX,      RICO_5_B_SFX,      RICO_5_C_SFX,      RICO_5_D_SFX,
    RICO_6_HBBA_A_SFX, RICO_6_HBBA_B_SFX, RICO_6_HBBA_C_SFX, RICO_6_HBBA_D_SFX
};

//D:80035E84
struct EarWhistleSounds ear_whistle_sounds = {
    RICO_EAR_WHISTLE1_SFX,
    RICO_EAR_WHISTLE2_SFX,
    RICO_EAR_WHISTLE3_SFX,
    RICO_EAR_WHISTLE4_SFX,
    RICO_EAR_WHISTLE5_SFX
};

//D:80035E90
struct sfx2 watchlaser_fire_sounds = { RICO_LASER2_SFX, RICO_LASER3_SFX };
//D:80035E94
struct sfx3 knife_throw_sounds = { KNIFE_THROW1_SFX, KNIFE_THROW2_SFX, KNIFE_THROW3_SFX };
//D:80035E9C
struct gun_trigger_state g_ZeroTriggerState = { 0, 0 };
//D:80035EA0
//u32 D_80035EA0 = 0;
//D:80035EA4
u32 D_80035EA4 = 0;
//D:80035EA8
u32 D_80035EA8 = 0;
//D:80035EAC
u32 D_80035EAC = 0;
//D:80035EB0
u32 g_DefaultCasingModelRenderData[] = {0, 1, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
//D:80035EEC
u32 dword_D_80035EEC = 0; // Unused

//D:80035EF0
#define AMMO_RELATED_MAX 30
AmmoStats ammo_related[AMMO_RELATED_MAX] = {
    { 0x0    , 0x00000000,   0.0f, },
    { 0x320  , 0x02000C84,   0.0f, },
    { 0xC8   , 0x00000000,   0.0f, },
    { 0x190  , 0x02000C90,  -2.0f, },
    { 0x64   , 0x02000C9C,   0.0f, },
    { 0xC    , 0x02000CD8,   0.0f, },
    { 0x3    , 0x02000CC0,  -2.0f, },
    { 0xA    , 0x02000CFC,   1.0f, },
    { 0xA    , 0x02000D14,   1.0f, },
    { 0xA    , 0x02000D08,   1.0f, },
    { 0xA    , 0x02000CA8,   0.0f, },
    { 0xC    , 0x02000CB4,   0.0f, },
    { 0xC8   , 0x02000CE4,   0.0f, },
    { 0x64   , 0x02000CF0,   0.0f, },
    { 0x32   , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0x2    , 0x00000000,   0.0f, },
    { 0x8    , 0x00000000,   0.0f, },
    { 0x6    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0x1    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0x3E8  , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0xA    , 0x00000000,   0.0f, },
    { 0x32   , 0x02000D20,  -1.0f, },
    { 0x1    , 0x00000000,   0.0f, },
};

//was previously attached to ammo_related[] (array at D:80035EF0)
//D:80036058
u16 D_80036058[] = { 0, 0, 0, 0, };

extern struct ModelSkeleton skeleton_gun_kf7;

//i may belong to objecthandler.c
// D:80036060 canonically freedist
struct ModelHitEntry *g_ModelHitFreeList = NULL;

typedef struct ModelHeader {
            s16                unk00;
            s16                Type;
            struct ChrRecord  *chr;
            ModelFileHeader   *obj;
            RenderPosView     *render_pos;
            union ModelRwData **datas;
            f32               scale;
            struct Model     *attachedto;
            ModelNode        *attachedto_objinst;
} ModelHeader;


// forward declarations

void bullet_path_from_screen_center(coord3d* arg0, coord3d* arg1, enum GUNHAND arg2);
void gunInitProjectileFromPlayer(ObjectRecord *obj, coord3d *targetpos, Mtxf *arg2, coord3d *velocity, Mtxf *arg4);
s32 gunSample1PTransform(Weapon1PTransformKeyframe *keyframes, f32 time, Mtxf *matrix, GUNHAND hand);
void analyzeGEKey(void);
void give_weapon_case_items(void);
struct ModelFileHeader * get_ptr_weapon_model_header_line(ITEM_IDS weapon);
s32 get_ammo_in_hands_weapon(enum GUNHAND hand);
s32 get_ammo_type_for_weapon(ITEM_IDS weapon);
f32 gunSetHorizontalOffset(GUNHAND hand);
void give_weapon_case_items(void);
void sub_GAME_7F05DA8C(GUNHAND hand, ITEM_IDS weaponnum_watchmenu);
void sub_GAME_7F05E808(GUNHAND hand);
void sub_GAME_7F0649D8(enum GUNHAND hand);
void gunCreateBeamForHand(enum GUNHAND hand);
CasingRecord* casingCreate(ModelFileHeader* header, Mtxf* mtx);
void sub_GAME_7F068508(GUNHAND handnum, f32 floor_y_pos);
Vtx *dynAllocateVertices(s32 count);
Mtx *dynAllocateMatrix(void);
void divide3DCoordinates(coord3d *in, f32 divisor, coord3d *out);

// end forward declarations

// current debug keyframes
#define DEB_KEYFRAMES sniperMeleeKeyframes2


void set_cartridges_eject(u32 uParm1)
{
    cartridges_eject = uParm1;
}


u32 get_cartridges_eject(void)
{
    return cartridges_eject;
}


// Unreferenced debPrintKeyframe
// Address: ~ 7F05C538
void nullsub_73(void)
{
#ifdef DEBUG
    osSyncPrintf("\t{");
    osSyncPrintf("0");
    osSyncPrintf(",{%ff,%ff,%ff}", DEB_KEYFRAMES[g_gunDebKeyframeIndex].pos.x, DEB_KEYFRAMES[g_gunDebKeyframeIndex].pos.y, DEB_KEYFRAMES[g_gunDebKeyframeIndex].pos.z);
    osSyncPrintf(",{%ff,%ff,%ff}", DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot.x, DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot.y, DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot.z);
    osSyncPrintf(",0.5f,20.0f");
    osSyncPrintf("},\n");
#endif
    return;
}


// Unreferenced - force keyframe to position
// Address: 7F05C540
void sub_GAME_7F05C540(coord3d* pos)
{
    Weapon1PTransformKeyframe* temp_v0;

    temp_v0 = &DEB_KEYFRAMES[g_gunDebKeyframeIndex];
    temp_v0->pos.x += pos->x;
    temp_v0->pos.y += pos->y;
    temp_v0->pos.z += pos->z;
}


// Unreferenced
void sub_GAME_7F05C594(Mtxf* mtxf)
{
    Mtxf sp18;
    matrix_4x4_set_rotation_around_xyz(&DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot, &sp18);
    matrix_4x4_multiply_in_place(mtxf, &sp18);
    matrix_4x4_get_rotation_around_xyz(&sp18, &DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot);
}


void sub_GAME_7F05C614(void)
{
    if (!cartridges_eject) { return; }

    g_CurrentPlayer->hands[0].field_92C = 1;
    matrix_4x4_set_rotation_around_xyz(&DEB_KEYFRAMES[g_gunDebKeyframeIndex].rot, (Mtxf *)&g_CurrentPlayer->hands[0].field_8EC);
    matrix_4x4_set_position(&DEB_KEYFRAMES[g_gunDebKeyframeIndex].pos, (Mtxf *)&g_CurrentPlayer->hands[0].field_8EC);
    cartridges_eject = 0;
}


// Unreferenced increment keyframe index, loop back to start if final keyframe is reached
// Address: 7F05C6B8
void gunDebAdvanceKeyframe(void)
{
    g_gunDebKeyframeIndex++;
    if (DEB_KEYFRAMES[g_gunDebKeyframeIndex].isFinalKey & 1)
    {
        g_gunDebKeyframeIndex = 0;
    }
}


/**
 * Address: 7F05C6FC
 * 
 * Sample a first person weapon transform keyframe animation at `time` and
 * write the interpolated transform into `matrix`
 * 
 * @returns 1 when an in-progress frame was interpolated, 0 when `time` reached
 * the final keyframe and the static end pose was written.
 */
s32 gunSample1PTransform(Weapon1PTransformKeyframe *keyframes, f32 time, Mtxf *matrix, GUNHAND hand)
{
    Weapon1PTransformKeyframe *current;
    f32 frac;
    f32 tangent;
    coord3d posResult;
    quatf qResult;
    quatf q0;
    quatf q1;
    quatf q2;
    quatf q3;
    s32 i;

    i = 1;
    frac = keyframes[1].duration;
    current = keyframes + i;

    while (time >= current->duration)
    {
        time -= current->duration;
        i++;
        current++;

        if (current[2].isFinalKey & 1)
        {
            break;
        }
    }

     // Comma operator is intentional: nudges IDO to emit addu s0,a0,t8.
    current = (0, keyframes) + i;

    i = 2;

    if (current[i].isFinalKey & 1)
    {
        matrix_4x4_set_rotation_around_xyz(&current->rot, matrix);
        matrix_4x4_set_position(&current->pos, matrix);
        return 0;
    }

    frac = time / current->duration;
    tangent = current->interpParam;

    quaternion_set_rotation_around_xyzf(&current[-1].rot, &q0);
    quaternion_set_rotation_around_xyzf(&current->rot, &q1);
    quaternion_set_rotation_around_xyzf(&current[1].rot, &q2);
    quaternion_set_rotation_around_xyzf(&current[2].rot, &q3);

    quaternion_ensure_shortest_path(&q1, &q2);
    quaternion_ensure_shortest_path(&q2, &q3);
    quaternion_ensure_shortest_path(&q1, &q0);

    quaternion_7F05C2F0(&q0, &q1, &q2, &q3, frac, &qResult);

    coord3dCubicSplineInterp(&current[-1].pos, &current->pos, &current[1].pos, &current[2].pos, frac, tangent, &posResult);

    if (hand == GUNLEFT)
    {
        posResult.x = -posResult.x;
        qResult[0] = -qResult[0];
        qResult[1] = -qResult[1];
    }

    quaternion_to_matrix(&qResult, matrix);
    matrix_4x4_set_position(&posResult, matrix);

    return 1;
}


WeaponStats *get_ptr_item_statistics(ITEM_IDS item)
{
    if (gitem_structs[item].has_no_model == 0)
    { /* weapon has model, return stats struct */
        return gitem_structs[item].item_weapon_stats;
    }
    return &default_weaponstats; /* no model, return defaults */
}




void copy_item_in_hand(coord3d *pos)
{
    ITEM_IDS item;
    WeaponStats *stats;

    item = getCurrentPlayerWeaponId(0);
    stats = get_ptr_item_statistics(item);

    pos->x = stats->PosX;
    pos->y = stats->PosY;
    pos->z = stats->PosZ;
}


void copy_item_in_hand_to_main_list(coord3d *pos) {

    WeaponStats *stats;
    ITEM_IDS item;

    item = getCurrentPlayerWeaponId(0);
    stats = get_ptr_item_statistics(item);

    stats->PosX = pos->x;
    stats->PosY = pos->y;
    stats->PosZ = pos->z;
}


void bgunCalculateBlend(enum GUNHAND handnum)
{
    s32 sp60[2];
    s32 sp58[2];
    f32 mult = get_ptr_item_statistics(getCurrentPlayerWeaponId(handnum))->Sway;

    sp60[handnum] = (g_CurrentPlayer->hands[handnum].curblendpos + 2) % 4;
    sp58[handnum] = (g_CurrentPlayer->hands[handnum].curblendpos + 1) % 4;
    g_CurrentPlayer->hands[handnum].curblendpos = sp58[handnum];

    g_CurrentPlayer->hands[handnum].blendlook[sp60[handnum]].x = (RANDOMFRAC() - 0.5f) * 0.08f * mult;
    g_CurrentPlayer->hands[handnum].blendlook[sp60[handnum]].y = (RANDOMFRAC() - 0.5f) * 0.1f * mult;
    g_CurrentPlayer->hands[handnum].blendlook[sp60[handnum]].z = -1;

    g_CurrentPlayer->hands[handnum].blendup[sp60[handnum]].x = (RANDOMFRAC() - 0.5f) * 0.1f * mult;
    g_CurrentPlayer->hands[handnum].blendup[sp60[handnum]].y = 1;
    g_CurrentPlayer->hands[handnum].blendup[sp60[handnum]].z = (RANDOMFRAC() - 0.5f) * 0.1f * mult;

    g_CurrentPlayer->hands[handnum].blendpos[sp60[handnum]].x = (RANDOMFRAC() * 0.75f) + 1.5f;
    g_CurrentPlayer->hands[handnum].blendpos[sp60[handnum]].y = (2 + RANDOMFRAC()) * g_CurrentPlayer->hands[handnum].blendscale1;
    g_CurrentPlayer->hands[handnum].blendpos[sp60[handnum]].z = (RANDOMFRAC() - 0.5f) * 2.5f;

    if (g_CurrentPlayer->hands[handnum].sideflag < 0)
    {
        g_CurrentPlayer->hands[handnum].blendpos[sp60[handnum]].x *= -1;

        if (g_CurrentPlayer->hands[handnum].sideflag == -2)
        {
            g_CurrentPlayer->hands[handnum].sideflag = 1;
        }
        else
        {
            g_CurrentPlayer->hands[handnum].sideflag = -2;
        }
    }
    else
    {
        if (g_CurrentPlayer->hands[handnum].sideflag == 2)
        {
            g_CurrentPlayer->hands[handnum].sideflag = -1;
        }
        else
        {
            g_CurrentPlayer->hands[handnum].sideflag = 2;
        }
    }

    g_CurrentPlayer->hands[handnum].blendscale1 = -g_CurrentPlayer->hands[handnum].blendscale1;
}


s32 Gun_hand_without_item(enum GUNHAND arg0)
{
    return g_CurrentPlayer->hand_invisible[arg0] > 0
        || (g_CurrentPlayer->hand_item[arg0] == 0 && g_CurrentPlayer->field_2A44[arg0] < 0);
}


s32 get_itemtype_in_hand(GUNHAND hand)
{
    return g_CurrentPlayer->hand_item[hand];
}


ModelFileHeader *get_ptr_itemheader_in_hand(GUNHAND hand)
{
    return &g_CurrentPlayer->copy_of_body_obj_header[hand];
}


u8 * getPlayerWeaponBufferForHand(GUNHAND hand)
{
    return g_CurrentPlayer->ptr_hand_weapon_buffer[hand];
}


u32 getSizeBufferWeaponInHand(s32 hand)
{
    return size_item_buffer[hand];
}


void remove_item_in_hand(GUNHAND hand)
{
  g_CurrentPlayer->hand_invisible[hand] = 0;
  g_CurrentPlayer->hand_item[hand] = ITEM_UNARMED;
  g_CurrentPlayer->field_2A44[hand] = -1;
  g_CurrentPlayer->lock_hand_model[hand] = 1;
  return;
}


void place_item_in_hand_swap_and_make_visible(GUNHAND hand, ITEM_IDS item)
{
    if (g_CurrentPlayer->lock_hand_model[hand]) { return; }

    if (g_CurrentPlayer->hand_invisible[hand] >= 0)
    {
        if (item != g_CurrentPlayer->hand_item[hand])
        {
            g_CurrentPlayer->hand_invisible[hand] = -1;
            g_CurrentPlayer->field_2A44[hand] = item;
        }
        return;
    }

    if (item != g_CurrentPlayer->hand_item[hand])
    {
        g_CurrentPlayer->field_2A44[hand] = item;
        return;
    }

    g_CurrentPlayer->hand_invisible[hand] = 1;
}


char *get_ptr_item_text_call_line(ITEM_IDS item)
{
    if (item == ITEM_FIST)
    {
        item = g_CurrentPlayer->cur_item_weapon_getname;
    }
    return gitem_structs[item].item_file_name;
}


 ModelFileHeader *get_ptr_weapon_model_header_line(ITEM_IDS weapon)
{
    if (weapon == ITEM_FIST)
    {
        weapon = g_CurrentPlayer->cur_item_weapon_getname;
    }
    return gitem_structs[weapon].item_header;
}


int getCurrentWeaponOrItem(void)
{
    return g_CurrentPlayer->cur_item_weapon_getname;
}


#ifdef GEVR
#include <stdlib.h>
#include "gevr_gexmodel.h"
#include "gevr_gexweapon.h"
#include "net_game.h"
extern bool netIsActive(void);   /* net_core.c */
extern int netGetLocalSlot(void);
#include "gevr_pdanim.h"
#include "system.h"
#include "gevr_bean.h"
#include "gevr_scope.h"   /* a gun's own fit (gevrGunOffOwnOf): the PP7's, for the glove on Bean's bat */
extern int VrGexGuns;   /* goldeneye-vr.ini GexGuns: GoldenEye X's guns (docs/gex-weapons.md) */
extern s32 g_gevrHandPatchSkip;   /* gevr_handpatch.c: the hand shells are GoldenEye's model's */

/*
 * GoldenEye X's remote mines (user): GE-X holds the watch in the left hand and
 * the mines in the right, and detonates one-handed from the watch, so with its
 * models on the mines are one weapon. The gun hand's trigger throws, the off
 * hand's detonates (port/src/input.c), the Detonator leaves the weapon lists,
 * and the empty hand stays on the mines while any of this player's are out.
 */
static s32 s_gevrGexDetonate;   /* the off hand's trigger asked; the gun hand's tick detonates */

/* any of the current player's remote mines thrown or stuck */
s32 gevrGexRemoteMinesOut(void)
{
    PropRecord *prop;
    s32 me = get_cur_playernum();

    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        if (prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL && prop->weapon->weaponnum == ITEM_REMOTEMINE
            && RUNTIME_OWNER(prop->weapon->runtime_bitflags) == me)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/* the remote mines are out in the gun hand and detonate from the watch */
s32 gevrGexMineDetonates(void)
{
    return VrGexGuns && g_CurrentPlayer != NULL && !g_CurrentPlayer->bonddead
        && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE
        && getCurrentPlayerWeaponId(GUNLEFT) == ITEM_UNARMED
        && bondinvItemAvailable(ITEM_TRIGGER);
}

/* input.c: the off hand's trigger, pressed */
void gevrGexDetonateRequest(void)
{
    s_gevrGexDetonate = TRUE;
}

/* gunfire.c, the gun hand's tick: the request, as the Detonator's own trigger
 * would (chrprop.c chraiCheckUseHeldItem) */
void gevrGexDetonateTick(void)
{
    if (!s_gevrGexDetonate || (netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        return;   /* this headset's player only: a copy's mines go off on its owner's word */
    }
    s_gevrGexDetonate = FALSE;
    if (gevrGexMineDetonates())
    {
        trigger_remote_mine_detonation();
        sysLogPrintf(LOG_NOTE, "gex: remote mines detonated from the watch");
    }
}

/* the hand empty of mines stays on them while any are out (no Detonator to go to) */
s32 gevrGexMinesHold(GUNHAND hand)
{
    return VrGexGuns && hand == GUNRIGHT && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_REMOTEMINE
        && bondinvItemAvailable(ITEM_TRIGGER) && gevrGexRemoteMinesOut();
}

/* GoldenEye X's watch rig (WATCH_DEF): both arms are its own */
s32 gevrGexWatchItem(s32 item)
{
    const GexWeaponDef *def = VrGexGuns ? gevrGexWeaponGet(item) : NULL;

    return def != NULL && def->watch;
}

/*
 * gunfire.c, the gun hand's tick: a watch item in the gun hand with GE-X's
 * rig, whose raised left arm wears the watch, takes the left hand's gun
 * away (user: a gun in the left hand as well drew three arms, in 2D after
 * the headset).
 */
void gevrGexWatchHandsTick(void)
{
    extern s32 g_gevrStereo;
    extern void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection);   /* below */
    s32 st;

    if (g_CurrentPlayer == NULL || g_CurrentPlayer->bonddead
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        || !gevrGexWatchItem(getCurrentPlayerWeaponId(GUNRIGHT))
        || getCurrentPlayerWeaponId(GUNLEFT) == ITEM_UNARMED)
    {
        return;
    }
    /* Do not cancel a new offhand item while the old watch rig is lowering. */
    if (g_gevrStereo)
    {
        struct hand *primary = &g_CurrentPlayer->hands[GUNRIGHT];
        if ((primary->weapon_animation_trigger
             || primary->weapon_action_state == GUN_ANIM_STATE_SWITCH_LOWER
             || primary->weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP)
            && !gevrGexWatchItem(primary->weapon_next_weapon)) return;
    }
    st = g_CurrentPlayer->hands[GUNLEFT].weapon_action_state;
    if (st != GUN_ANIM_STATE_SWITCH_LOWER && st != GUN_ANIM_STATE_SWITCH_SWAP)
    {
        gunRequestHandWeaponChange(GUNLEFT, ITEM_UNARMED, 1);
        sysLogPrintf(LOG_NOTE, "gex: watch item in the gun hand, the left hand emptied");
    }
}

/*
 * gunfire.c's watch-page offsets (the weapon panel, the watch's pages): a GE-X
 * model centred on its own mesh (GexWeaponDef panelFit) spins about the
 * origin, not GoldenEye's mesh's place (user: they swung down and to the
 * side).
 */
s32 gevrGexPanelCentred(s32 item)
{
    const GexWeaponDef *def = VrGexGuns ? gevrGexWeaponGet(item) : NULL;

    return def != NULL && def->panelFit[0] > 0.0f;
}

/* each player's hands whose model is GoldenEye X's (gevrGexGunPrepare) */
static const GexWeaponDef *s_gevrGexHand[MAX_PLAYER_COUNT][2];
static void gevrGexResetModel(s32 hand, s32 rebuildCache);

static void gevrGexHandSet(GUNHAND hand, const GexWeaponDef *def)
{
    s32 p = get_cur_playernum();

    if (p >= 0 && p < MAX_PLAYER_COUNT && (hand == GUNRIGHT || hand == GUNLEFT))
    {
        gevrGexResetModel(hand, def != NULL);
        gevrGexReloadReset(hand);
        s_gevrGexHand[p][hand] = def;
    }
}

/* the current player's hand holds a GoldenEye X model: gunfire.c poses it,
 * bondview2.c and input.c give it its own gun fit */
s32 gevrGexHeld(s32 hand)
{
    s32 p = get_cur_playernum();

    return p >= 0 && p < MAX_PLAYER_COUNT && (hand == GUNRIGHT || hand == GUNLEFT) && s_gevrGexHand[p][hand] != NULL;
}

const GexWeaponDef *gevrGexWeaponForHand(s32 hand)
{
    s32 p = get_cur_playernum();
    return p >= 0 && p < MAX_PLAYER_COUNT && hand >= 0 && hand < 2 ? s_gevrGexHand[p][hand] : NULL;
}

/* gunfire.c: this hand's model is GE-X's, for this item (it has its own hand) */
s32 gevrGexShowsItem(s32 hand, s32 item)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    return def != NULL && def->item == item;
}

/* bondview2.c gevrStereoItemShown: either hand draws this item as GE-X's, not as a gadget */
s32 gevrGexDrawsItem(s32 item)
{
    return gevrGexShowsItem(GUNRIGHT, item) || gevrGexShowsItem(GUNLEFT, item);
}

/* a GE-X item the hand simply holds - knife, grenade, mine: no ammo payload, no
 * fire clip. In the headset the player's own hand swings and throws it. */
static s32 gevrGexIsHandHeld(const GexWeaponDef *def)
{
    return def != NULL && def->magMatrix < 0 && def->fireAnim == 0;
}

s32 gevrGexHandHeld(s32 hand)
{
    return gevrGexIsHandHeld(gevrGexWeaponForHand(hand));
}

/* a single-use item (throwable) that has left the hand: GoldenEye hid the
 * whole model; GE-X's hides the item alone and keeps the hand */
static s32 gevrGexItemSpent(const GexWeaponDef *def, GUNHAND hand)
{
    return g_CurrentPlayer != NULL && (hand == GUNRIGHT || hand == GUNLEFT)
        && g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine <= 0
        && bondwalkItemCheckBitflags(def->item, WEAPONSTATBITFLAG_SINGLE_USE_RELOAD);
}

static void gevrGexCollapse(Mtxf *m)
{
    s32 r, c;

    for (r = 0; r < 3; r++)
    {
        for (c = 0; c < 3; c++)
        {
            m->m[r][c] = 0.0f;
        }
    }
}

/* the own copies of an item's model (below): the weapon panel's and the Apple Watch's
 * (gevr_companion_game.c), each with its header and its GE-X model, so loading one never
 * leaves the other unposed */
#define GEVR_GEX_PANEL_SLOTS 2
static struct { ModelFileHeader *hdr; const GexWeaponDef *def; } s_gevrGexPanel[GEVR_GEX_PANEL_SLOTS];
static s32 s_gevrGexPanelPending = -1;   /* the slot gevrGexPanelPrepare filled, for gevrGexPanelDone */

static const GexWeaponDef *gevrGexPanelDefFor(ModelFileHeader *hdr)
{
    s32 i;
    for (i = 0; hdr != NULL && i < GEVR_GEX_PANEL_SLOTS; i++)
        if (s_gevrGexPanel[i].hdr == hdr) return s_gevrGexPanel[i].def;
    return NULL;
}

static const GexWeaponDef *gevrGexForHeader(ModelFileHeader *hdr)
{
    s32 hand;
    const GexWeaponDef *panel = gevrGexPanelDefFor(hdr);
    if (panel != NULL) return panel;
    for (hand = 0; hand < 2; hand++)
        if (hdr == &g_CurrentPlayer->copy_of_body_obj_header[hand]) return gevrGexWeaponForHand(hand);
    return gevrGexWeaponForHand(GUNRIGHT);
}

/*
 * The slide (user: it never stayed back on an empty gun). GoldenEye moves its
 * own model's slide (gunfire.c, Switches[7]) back by the gun's BoltRecoilBack on
 * each shot, and leaves it back while the magazine is empty (sub_GAME_7F05E83C);
 * Perfect Dark moves a rig's MODELPART_GUN_SLIDE the same way by the same stat
 * (pdvr bondgun.c bgunUpdateSlide; Dab's Mod gegunsOwnModelSlide). A GE-X rig
 * with that part gets GoldenEye's own slide: those whose gun has a bolt stat (the
 * PP7s and the DD44) cycle on each shot, lock open on the last round and close
 * once a loaded magazine is in. The rest have no slide part or no stat.
 */
#define GEVR_PD_PART_GUN_SLIDE 0x33   /* PD's MODELPART_GUN_SLIDE, a position */
static s8 s_gevrGexSlide[ITEM_IDS_MAX];   /* per item: its rig's slide matrix + 1; -1 none, 0 not looked up */
extern void sub_GAME_7F05E83C(GUNHAND hand);

/* each single-round gun's held payload's centre, in its held joint's frame
 * (gevr_gexmodel.c gevrGexPartCentre, when the rig is built); state 1 found,
 * -1 none, 0 not looked up */
typedef struct { s8 state; f32 centre[3]; } GevrGexPayloadAt;
static GevrGexPayloadAt s_gevrGexPayloadAt[ITEM_IDS_MAX];

static s32 gevrGexSlideMatrix(const GexWeaponDef *def)
{
    return def != NULL && def->item >= 0 && def->item < ITEM_IDS_MAX ? s_gevrGexSlide[def->item] - 1 : -1;
}

/* the slide is back: locked open on an empty magazine, or still closing after a shot */
static s32 gevrGexSlideLocked(const GexWeaponDef *def, s32 hand)
{
    return gevrGexSlideMatrix(def) > def->gunMatrix && g_CurrentPlayer != NULL && (hand == GUNRIGHT || hand == GUNLEFT)
        && g_CurrentPlayer->hands[hand].field_A88 > 0.0f;
}

/* The slide at GoldenEye's field_A88, back along its own z, as gunfire.c moves
 * GoldenEye's. A reload clip or the ready motion poses the slide itself (clip). */
static void gevrGexSlideTo(const GexWeaponDef *def, ModelFileHeader *hdr, Mtxf *rwmtx, GUNHAND hand, s32 clip)
{
    const s32 m = gevrGexSlideMatrix(def);
    f32 back;
    s32 i;

    if (m <= def->gunMatrix || m >= hdr->numMatrices || g_CurrentPlayer == NULL || (hand != GUNRIGHT && hand != GUNLEFT))
    {
        return;
    }
    sub_GAME_7F05E83C(hand);
    back = g_CurrentPlayer->hands[hand].field_A88;
    if (clip || back <= 0.0f)
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        rwmtx[m].m[3][i] -= back * rwmtx[m].m[2][i];
    }
}

/* Weapon definitions own the appended part switches and texture mapping.
 * Original GoldenEye switch indices stay clear for cuffs and gun logic. */
static void gevrGexGunPrepare(GUNHAND hand, ITEM_IDS item, ModelFileHeader *hdr)
{
    s32 parts[64];
    u32 len = 0;
    u16 mtx = 0, tex = 0;
    s32 i;
    const s32 n = hdr->numSwitches;
    /* GoldenEye's ITEM_FIST draws the named item's melee model (gun.c
     * get_ptr_weapon_model_header_line): the fist, or the sniper rifle's butt */
    const s32 named = item == ITEM_FIST && g_CurrentPlayer != NULL ? g_CurrentPlayer->cur_item_weapon_getname : item;
    const GexWeaponDef *def = gevrGexWeaponGet(named);

    if (item == ITEM_FIST)
    {
        sysLogPrintf(LOG_NOTE, "gex: hand %d unarmed loads item %d (%s), GE-X %d, net %d", hand, named,
                     def != NULL ? def->model : "GoldenEye's", VrGexGuns, netIsActive());
    }
    if (!VrGexGuns || def == NULL || n + def->numParts > 64)
    {
        return;
    }
    for (i = 0; i < 64; i++)
    {
        parts[i] = -1;
    }
    if (n > 1)
    {
        parts[1] = 90;
    }
    for (i = 0; i < def->numParts; i++) parts[n + i] = def->parts[i];
    gevrGexPendingFile = gevrGexBuildModel(def->model, n + def->numParts, parts, def->texturePairs, &len, &mtx, &tex);
    if (gevrGexPendingFile != NULL && def->item >= 0 && def->item < ITEM_IDS_MAX && s_gevrGexSlide[def->item] == 0)
    {
        s_gevrGexSlide[def->item] = (s8) (gevrGexPartMatrix(def->model, GEVR_PD_PART_GUN_SLIDE) + 1);
        if (s_gevrGexSlide[def->item] == 0) s_gevrGexSlide[def->item] = -1;
    }
    if (gevrGexPendingFile != NULL && def->singleRound && def->item < ITEM_IDS_MAX && s_gevrGexPayloadAt[def->item].state == 0)
    {
        /* the held round(s) the belt shows (gevrGexDrawPayloadGuide); a prop payload is centred on its origin */
        const s32 count = def->loaderRounds > 1 ? def->loaderRounds : 1;
        GevrGexPayloadAt *at = &s_gevrGexPayloadAt[def->item];

        at->state = def->payloadProp > 0 || (count < def->numParts
            && gevrGexPartCentre(def->model, &def->parts[1], count, at->centre)) ? 1 : -1;
    }
    if (gevrGexPendingFile != NULL)
    {
        for (i = 0; i < def->numParts; i++)
        {
            const u8 *sw = gevrGexPendingFile + 4*(n+i);
            if (def->parts[i] >= 0 && !(sw[0] | sw[1] | sw[2] | sw[3]))
            {
                sysLogPrintf(LOG_ERROR, "gex: %s missing configured part %d", def->model, def->parts[i]);
                free(gevrGexPendingFile);
                gevrGexPendingFile = NULL;
                break;
            }
        }
    }
    if (gevrGexPendingFile && (mtx > 64 || mtx <= def->magMatrix || mtx <= def->heldMatrix
        || len > D_80032464[hand] || gevrPdAnimNumFrames(gevrGexRestAnim(def)) <= 0
        || (def->reload.anim > 0 && gevrPdAnimNumFrames(def->reload.anim) <= 0)
        || (def->holdAnim > 0 && gevrPdAnimNumFrames(def->holdAnim) <= 0)
        || (def->fireAnimAlt > 0 && gevrPdAnimNumFrames(def->fireAnimAlt) <= 0)))
    {
        sysLogPrintf(LOG_ERROR, "gex: %s exceeds gun limits or animation unavailable", def->model);
        free(gevrGexPendingFile);
        gevrGexPendingFile = NULL;
    }
    gevrGexHandSet(hand, gevrGexPendingFile != NULL ? def : NULL);
    if (gevrGexPendingFile != NULL)
    {
        gevrGexPendingLen = len;
        hdr->numSwitches = n + def->numParts;
        hdr->numMatrices = mtx;
        hdr->numtextures = tex;
        g_gevrHandPatchSkip = TRUE;
    }
}

/*
 * A GoldenEye X gun plays Perfect Dark's animations (docs/gex-weapons.md;
 * tools/gex/gexguns.py lists each gun's scripts), driven by this hand's
 * state:
 *  - the reload plays its reload animation (the KF7's 1018, 90 frames)
 *    across GoldenEye's reload, with its ammo frame (50) where GoldenEye
 *    moves the ammo (the raise's start), so the game's timing stands; the
 *    magazines swap on the script's frames (18 out, 50 in);
 *  - a burst plays the fire animation (1017) once from the trigger, a
 *    frame a 60th, as Perfect Dark starts it per attack
 *    (bgunTickIncAttackingShoot);
 *  - at rest the gun holds the fire animation's first frame.
 * GoldenEye's own reload tilt stands down for it (gunfire.c).
 */

extern f32 gevrReloadPhase(GUNHAND hand);   /* gunfire.c */

/* each player's hands' fire animation frame, or -1 when it is not playing */
static f32 s_gevrGexFire[MAX_PLAYER_COUNT][2] = {
    { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f },
#if MAX_PLAYER_COUNT > 4
    { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f }, { -1.0f, -1.0f },
#endif
};
static s32 s_gevrGexFiring[MAX_PLAYER_COUNT][2];
static s32 s_gevrGexReloading[MAX_PLAYER_COUNT][2];
static f32 s_gevrGexReadyFrame[MAX_PLAYER_COUNT][2];

/* Physical insertion readies ammo immediately. PP7 retains GE-X's receiver
 * motion after its ammo frame, without animating either tracked hand. A slide
 * locked open closes on the magazine instead (gevrGexSlideTo), as it would on
 * the slide release. */
void gevrGexMagazineReady(s32 hand)
{
    s32 p = get_cur_playernum();
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    if (p >= 0 && p < MAX_PLAYER_COUNT && def != NULL && (def->pistol || def->singleRound) && def->reload.anim > 0
        && !gevrGexSlideLocked(def, hand))
        s_gevrGexReadyFrame[p][hand] = def->reload.ammoFrame;
}

static void gevrGexFallTick(s32 hand);   /* a dropped magazine's clock, below */

/* gunfire.c gunTickHandState, each tick: the fire animation's clock */
void gevrGexTick(GUNHAND hand, s32 firing, s32 shot)
{
    s32 p = get_cur_playernum();
    f32 *fire;

    if (p < 0 || p >= MAX_PLAYER_COUNT || (hand != GUNRIGHT && hand != GUNLEFT))
    {
        return;
    }
    fire = &s_gevrGexFire[p][hand];
    if (!gevrGexHeld(hand) || gevrGexWeaponForHand(hand)->fireAnim <= 0)
    {
        *fire = -1.0f;
    }
    else if (gevrGexWeaponForHand(hand)->pistol ? shot : firing && !s_gevrGexFiring[p][hand])
    {
        *fire = 0.0f;
    }
    else if (*fire >= 0.0f)
    {
        *fire += g_ClockTimer;
        if (*fire >= gevrPdAnimNumFrames(gevrGexWeaponForHand(hand)->fireAnim) - 1)
        {
            *fire = -1.0f;
        }
    }
    s_gevrGexFiring[p][hand] = firing;
    if (gevrGexHeld(hand) && s_gevrGexReadyFrame[p][hand] >= 0)
    {
        const GexWeaponDef *def = gevrGexWeaponForHand(hand);
        s_gevrGexReadyFrame[p][hand] += g_ClockTimer;
        if (shot || s_gevrGexReadyFrame[p][hand] >= gevrPdAnimNumFrames(def->reload.anim)-1)
            s_gevrGexReadyFrame[p][hand] = -1.0f;
    }
    gevrGexFallTick(hand);
}

/* a joint at a fractional frame, blended between the two either side as
 * Perfect Dark's models are (rotations the short way round) */
static void gevrGexAnimPart(s32 anim, f32 frame, s32 part, f32 rot[3], f32 trans[3])
{
    s32 f0 = (s32) frame;
    f32 t = frame - f0;
    f32 rot1[3], trans1[3], scale[3];
    s32 i;

    gevrPdAnimPart(anim, f0, part, rot, trans, scale);
    if (t <= 0.0f || f0 + 1 >= gevrPdAnimNumFrames(anim))
    {
        return;
    }
    gevrPdAnimPart(anim, f0 + 1, part, rot1, trans1, scale);
    for (i = 0; i < 3; i++)
    {
        f32 d = rot1[i] - rot[i];

        if (d > M_PI_F)
        {
            d -= 2.0f * M_PI_F;
        }
        else if (d < -M_PI_F)
        {
            d += 2.0f * M_PI_F;
        }
        rot[i] += d * t;
        trans[i] += (trans1[i] - trans[i]) * t;
    }
}

/*
 * Perfect Dark VR's fist clench (bondgun.c VrFistClenchAmt; user): a free or
 * unarmed hand closes while its grip is squeezed. PD VR's fists play its 1002;
 * GE-X's 1002 is its second chop, fingers straight throughout, and its 1055
 * holds both hands curled shut (read from the ROM: joints 3-16 the right
 * hand's, 19-32 the left's). So the fingers below a wrist turn that far
 * toward 1055's, the short way round; their lengths stay the pose's.
 */
#define GEVR_GEX_FIST_ANIM 1055
static struct
{
    s32 first, last;   /* the joints */
    f32 amt;           /* 0 the pose's, 1 the fist's */
} s_gevrGexClench;

static void gevrGexClenchPart(s32 part, f32 rot[3])
{
    f32 rot1[3], trans1[3], scale[3];
    s32 i;

    if (s_gevrGexClench.amt <= 0.0f || part < s_gevrGexClench.first || part > s_gevrGexClench.last
        || !gevrPdAnimPart(GEVR_GEX_FIST_ANIM, 0, part, rot1, trans1, scale))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        f32 d = rot1[i] - rot[i];

        if (d > M_PI_F)
        {
            d -= 2.0f * M_PI_F;
        }
        else if (d < -M_PI_F)
        {
            d += 2.0f * M_PI_F;
        }
        rot[i] += d * s_gevrGexClench.amt;
    }
}

/* each joint from its parent (the description below), the root from base */
static void gevrGexPoseWalk(ModelFileHeader *hdr, const Mtxf *base, s32 anim, f32 frame, Mtxf *rwmtx)
{
    ModelNode *node = hdr->RootNode;
    Mtxf offset;

    while (node != NULL)
    {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_GROUP)
        {
            ModelRoData_GroupRecord *group = &node->Data->Group;
            ModelNode *up = node->Parent;
            const Mtxf *parent = base;

            while (up != NULL && (up->Opcode & 0xff) != MODELNODE_OPCODE_GROUP)
            {
                up = up->Parent;
            }
            if (up != NULL && up->Data->Group.MatrixID0 < hdr->numMatrices)
            {
                parent = &rwmtx[up->Data->Group.MatrixID0];
            }
            if (group->MatrixID0 >= 0 && group->MatrixID0 < hdr->numMatrices)
            {
                f32 rot[3], trans[3], pos[3];

                gevrGexAnimPart(anim, frame, group->JointID, rot, trans);
                gevrGexClenchPart(group->JointID, rot);
                if (up == NULL)
                {
                    pos[0] = trans[0];
                    pos[1] = trans[1];
                    pos[2] = trans[2];
                }
                else
                {
                    pos[0] = trans[0] + group->Origin.x;
                    pos[1] = trans[1] + group->Origin.y;
                    pos[2] = trans[2] + group->Origin.z;
                }
                gevrPdMtxRotTrans(rot, pos, offset.m);
                matrix_4x4_multiply((Mtxf *) parent, &offset, &rwmtx[group->MatrixID0]);
            }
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
}

/*
 * On the screen (user: it did not look right) the gun body sits where
 * GoldenEye's KF7 did. GE-X's KF7 is GoldenEye's mesh on Perfect Dark's
 * skeleton: its vertices are GoldenEye's in the gun joint's frame (33),
 * 22 units lower (measured from both ROMs), where GoldenEye drew them in
 * the gun matrix's own. So the root goes where that joint, at rest, lands
 * on the gun matrix 22 units up: the gun matrix, the 22 units, then the
 * rest pose's joint undone. The animation then moves the gun from there,
 * hands and all. The headset keeps the root on the controller, as
 * Perfect Dark VR does, where Gun fit places it (the user fitted it so).
 */
static void gevrGexRigidInverse(const Mtxf *g, Mtxf *inv);
static void gevrGexMtxPoint(const Mtxf *m, const f32 local[3], f32 out[3]);
/*
 * Screen mode for the hand-held rigs (user: their arms came at the camera,
 * anchored where GoldenEye drew its own item). On the screen a GE-X gun sits as
 * the PP7's does, so the PP7's pose is a virtual controller: its root (the gun
 * joint squared at its screen offset, at the PP7's own screen place, gunfire.c)
 * moved back by its Gun fit. The item's root goes on that controller by its own
 * Gun fit, as in the headset: the difference of the two fits, cm right, up and
 * back, in the root's model units (x the gun's left, z ahead; 0.085 cm a unit).
 * So the headset's fitting places it on the screen too.
 */
static const Mtxf s_gevrGexPp7RestGun = { {
    { 0.99996f, -0.008036f, 0.003984f, 0.0f },
    { 0.00804f, 0.999967f, -0.001007f, 0.0f },
    { -0.003976f, 0.001039f, 0.999992f, 0.0f },
    { 2.799401f, 22.504885f, 131.922856f, 1.0f },
} };   /* GwppkZ's gun joint (33) at its rest, 236's frame 0 */
static const f32 s_gevrGexPp7ScreenOffset[3] = { 24.0f, 26.0f, 77.0f };

static void gevrGexScreenFitAnchor(const f32 fit[3], Mtxf *anchor)
{
    const f32 *pp7 = gevrGexGunFit(ITEM_WPPK);
    Mtxf up, inv, shift, tmp;
    s32 i;

    gevrGexRigidInverse(&s_gevrGexPp7RestGun, &inv);
    matrix_4x4_set_identity(&up);
    matrix_4x4_set_identity(&shift);
    for (i = 0; i < 3; i++)
    {
        up.m[3][i] = s_gevrGexPp7ScreenOffset[i];
    }
    shift.m[3][0] = -(fit[0] - pp7[0]) / 0.085f;
    shift.m[3][1] = (fit[1] - pp7[1]) / 0.085f;
    shift.m[3][2] = -(fit[2] - pp7[2]) / 0.085f;
    matrix_4x4_multiply(&inv, &shift, &tmp);
    matrix_4x4_multiply(&up, &tmp, anchor);
}

static void gevrGexScreenHandAnchor(const GexWeaponDef *def, Mtxf *anchor)
{
    if (def->screenFromPp7)
    {
        /* GE-X's own place beside its PP7, not the headset's fit */
        Mtxf pp7, shift;
        s32 i;

        gevrGexScreenFitAnchor(gevrGexGunFit(ITEM_WPPK), &pp7);
        matrix_4x4_set_identity(&shift);
        for (i = 0; i < 3; i++)
        {
            shift.m[3][i] = def->screenPp7Offset[i];
        }
        matrix_4x4_multiply(&pp7, &shift, anchor);
        return;
    }
    gevrGexScreenFitAnchor(gevrGexGunFit(def->item), anchor);
}

/*
 * gunfire.c, the screen, GoldenEye X's models on: a listed gadget, which the flat
 * game never drew (bondview2.c gevrScreenGadget), held as in the headset on the
 * PP7's virtual controller - the gadget by GoldenEye's own Gun fit and its gadget
 * pose (cm along the model's left, up and forward, 0.085 cm a model unit; a turn;
 * a size), GE-X's hand by the fist's (gevrGexDrawItemHand). m: the gun matrix after
 * the flat game's 0.1, at the PP7's place; it becomes the gadget's.
 */
static Mtxf s_gevrGexScreenRoot;
static s32 s_gevrGexScreenRootTimer = -1;

void gevrGexScreenGadget(s32 item, Mtxf *m)
{
    extern float VrGunOffX, VrGunOffY, VrGunOffZ;   /* vr_settings_defaults.c */
    extern s32 gevrGadgetFitPose(s32 item, f32 ofs[3], f32 rot[3], f32 *scale);   /* bondview2.c */
    const f32 gadgetFit[3] = { VrGunOffX, VrGunOffY, VrGunOffZ };
    f32 ofs[3], rot[3], scale;
    Mtxf anchor, base, turn;
    struct coord3d r;
    s32 i, j;

    s_gevrGexScreenRoot = *m;
    s_gevrGexScreenRootTimer = g_GlobalTimer;
    gevrGexScreenFitAnchor(gadgetFit, &anchor);
    matrix_4x4_multiply(m, &anchor, &base);
    *m = base;
    if (!gevrGadgetFitPose(item, ofs, rot, &scale))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            m->m[3][j] += ofs[i] / 0.085f * base.m[i][j];
        }
    }
    r.f[0] = rot[0] * (M_PI_F / 180.0f);
    r.f[1] = rot[1] * (M_PI_F / 180.0f);
    r.f[2] = rot[2] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&r, &turn);
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            m->m[i][j] = (turn.m[i][0] * base.m[0][j] + turn.m[i][1] * base.m[1][j] + turn.m[i][2] * base.m[2][j]) * scale;
        }
    }
}

/* gunfire.c: this hand's rig takes the PP7's place on the screen */
s32 gevrGexScreenHand(GUNHAND hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);

    return def != NULL && def->screenHand;
}

/* gunfire.c, the screen's muzzle (where beams and thrown things start), in the gun matrix's frame */
void gevrGexScreenMuzzle(GUNHAND hand, f32 out[3])
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    Mtxf anchor;

    if (def == NULL)
    {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    if (!def->screenHand)
    {
        out[0] = def->screenMuzzle[0];
        out[1] = def->screenMuzzle[1];
        out[2] = def->screenMuzzle[2];
        return;
    }
    gevrGexScreenHandAnchor(def, &anchor);
    gevrGexMtxPoint(&anchor, def->muzzle, out);
}

static void gevrGexScreenAnchor(ModelFileHeader *hdr, Mtxf *anchor)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    static Mtxf rest[64];
    Mtxf ident, up, inv;
    const Mtxf *g;
    s32 i, j;

    if (def->screenHand)
    {
        gevrGexScreenHandAnchor(def, anchor);
        return;
    }
    if (def->screenFromRoot)
    {
        matrix_4x4_set_identity(anchor);
        for (i = 0; i < 3; i++) anchor->m[3][i] = def->screenOffset[i];
        return;
    }
    matrix_4x4_set_identity(&ident);
    gevrGexPoseWalk(hdr, &ident, gevrGexRestAnim(def), 0.0f, rest);
    g = &rest[def->gunMatrix];

    /* the joint undone: rotation transposed, translation turned back */
    matrix_4x4_set_identity(&inv);
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            inv.m[i][j] = g->m[j][i];
        }
    }
    for (j = 0; j < 3; j++)
    {
        inv.m[3][j] = -(g->m[3][0] * g->m[j][0] + g->m[3][1] * g->m[j][1] + g->m[3][2] * g->m[j][2]);
    }
    matrix_4x4_set_identity(&up);
    for (i=0;i<3;i++) up.m[3][i] = def->screenOffset[i];
    matrix_4x4_multiply(&up, &inv, anchor);
}

/*
 * A GE-X gun's joints. GoldenEye's gun code sets each of its own models'
 * few matrices by hand (gunfire.c); Perfect Dark derives every joint from
 * its parent, its position record and the animation playing (pdvr
 * model.c modelPositionJointUsingVecRot): once the gun code has set the
 * gun's own matrix (rwmtx[0]), each group's matrix is its parent group's
 * (or that gun matrix, for the root) times the animation's rotation at
 * the joint's offset plus the animation's translation; the root takes the
 * animation's translation alone.
 */
/* the magazines: the one in the gun and the one in the left hand; for a
 * speedloader inHand counts its rounds, one switch each (parts[1..]) */
static void gevrGexShowMagazines(ModelFileHeader *hdr, Model *model, s32 inGun, s32 inHand)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    s32 i;

    for (i = 0; i < def->numParts; i++)
    {
        ModelNode *sw = hdr->Switches[hdr->numSwitches - def->numParts + i];
        s32 *visible = sw != NULL ? (s32 *) modelGetNodeRwData(model, sw) : NULL;

        if (visible != NULL)
        {
            *visible = i == 0 ? inGun : def->loaderRounds > 1 ? i <= inHand : i == 1 ? inHand : def->visible[i];
        }
    }
}

/* The Golden Gun's open cover and chamber are separate toggled meshes, not
 * a magazine. Source scripts provide their single/dual visibility intervals. */
static void gevrGexShowChamber(ModelFileHeader *hdr, Model *model, s32 open)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    if (def->reload.openHide <= 0) return;
    for (s32 i=2; i<def->numParts; i++) {
        ModelNode *sw = hdr->Switches[hdr->numSwitches-def->numParts+i];
        if (sw) *(s32 *)modelGetNodeRwData(model,sw) = open;
    }
}

/* every joint from the gun matrix (rwmtx[0]), anchored as on the screen or not */
static void gevrGexPoseFrom(ModelFileHeader *hdr, Mtxf *rwmtx, s32 anchored, s32 anim, f32 frame)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    Mtxf base;

    matrix_4x4_copy(&rwmtx[0], &base);
    if (anchored && hdr->numMatrices > def->gunMatrix && hdr->numMatrices <= 64)
    {
        Mtxf anchor;

        gevrGexScreenAnchor(hdr, &anchor);
        matrix_4x4_multiply(&rwmtx[0], &anchor, &base);
    }
    gevrGexPoseWalk(hdr, &base, anim, frame, rwmtx);
}

/* gunfire.c, the watch's weapon pages: at rest, where GoldenEye's KF7 shows */
static void gevrGexHandFitTo(const GexWeaponDef *def, Mtxf *rwmtx, s32 numMatrices);   /* below */
static void gevrGexInstalledMagFitTo(const GexWeaponDef *def, Mtxf *mag, const Mtxf *gun);   /* below */

void gevrGexPoseStill(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);

    gevrGexShowMagazines(hdr, model, TRUE, FALSE);
    if (def->screenHand && hdr->numMatrices > def->gunMatrix && hdr->numMatrices <= 64)
    {
        /* a hand-held item at rest on a page: the item itself (its joint) where
         * GoldenEye's own model has its origin, square to the page (user: the
         * panel's grenade was a speck and its unarmed off to one side) */
        Mtxf ident, rest[64], inverse, base;

        matrix_4x4_set_identity(&ident);
        gevrGexPoseWalk(hdr, &ident, gevrGexRestAnim(def), 0.0f, rest);
        gevrGexRigidInverse(&rest[def->gunMatrix], &inverse);
        if (def->panelFit[0] > 0.0f)
        {
            /* onto GoldenEye's own mesh's place and size (user: the grenade was
             * small, the unarmed huge and off to one side) */
            const s32 turned = def->panelRot[0][0] != 0.0f || def->panelRot[0][1] != 0.0f || def->panelRot[0][2] != 0.0f;
            Mtxf fit, moved;
            s32 i, j;

            matrix_4x4_set_identity(&fit);
            for (i = 0; i < 3; i++)
            {
                for (j = 0; j < 3; j++)
                {
                    fit.m[i][j] = def->panelFit[0] * (turned ? def->panelRot[i][j] : (f32) (i == j));
                }
                fit.m[3][i] = def->panelFit[1 + i];
            }
            matrix_4x4_multiply(&fit, &inverse, &moved);
            inverse = moved;
        }
        matrix_4x4_multiply(&rwmtx[0], &inverse, &base);
        gevrGexPoseWalk(hdr, &base, gevrGexRestAnim(def), 0.0f, rwmtx);
        if (def->hideMatrix > 0 && def->hideMatrix < hdr->numMatrices)
        {
            gevrGexCollapse(&rwmtx[def->hideMatrix]);
        }
        if (def->offHandMatrix > 0 && def->offHandMatrix < hdr->numMatrices)
        {
            gevrGexCollapse(&rwmtx[def->offHandMatrix]);   /* the remote mine's detonator */
        }
        return;
    }
    gevrGexPoseFrom(hdr, rwmtx, TRUE, gevrGexRestAnim(def), 0.0f);
    if (hdr->numMatrices > def->gunMatrix && hdr->numMatrices <= 64)
    {
        gevrGexHandFitTo(def, rwmtx, hdr->numMatrices);
    }
    if (gevrGexHasMagazine(def) && def->magMatrix < hdr->numMatrices)
    {
        /* the visible magazine where Gun fit put it (user: not on the watch's pages) */
        gevrGexInstalledMagFitTo(def, &rwmtx[def->magMatrix], &rwmtx[def->gunMatrix]);
    }
    if (def->item == ITEM_ROCKETLAUNCH && def->heldMatrix > 0 && def->heldMatrix < hdr->numMatrices
        && def->magMatrix >= 0 && def->magMatrix < hdr->numMatrices)
    {
        /* the rocket in its tube (user: missing on the watch and the wheel): in play
         * it is GoldenEye's own rocket prop, drawn on the gun (gunfire.c); here GE-X's
         * held rocket, put where it loads (heldToMag, as gevrGexLeftHandTo) */
        matrix_4x4_multiply(&rwmtx[def->magMatrix], (Mtxf *) def->heldToMag, &rwmtx[def->heldMatrix]);
        gevrGexShowMagazines(hdr, model, TRUE, TRUE);
    }
}

/*
 * The headset's reload by hand (bondview2.c gevrGexMagState; user): the
 * player does the magazine's moves, so nothing animates. The gun stays at
 * rest, its magazine shown where it is - in the gun, in the left hand, or
 * gone - and while the off hand holds it, GE-X's left hand is the
 * player's, in its pose holding the magazine (the reload animation's
 * weapon definition's hold frame and held-magazine matrix). The
 * magazine turns with the off hand as the gun's own is turned in the gun
 * (user: it followed the gun and would not line up), so with the hands
 * held alike it lines up with the well; the hand is placed round it, and
 * all moved so its palm, GEVR_GEX_PALM_Z along the hand from the wrist,
 * is on the off hand's grip, as Perfect Dark VR moves its left hand to the
 * real one (vrApplyReloadOffset).
 */
#define GEVR_GEX_RHAND_ARM   1    /* the right forearm: GE-X's sleeve (Ghand_jowetsuitZ) */
#define GEVR_GEX_RHAND_WRIST 2
#define GEVR_GEX_LHAND_ARM   17
#define GEVR_GEX_LHAND_FIRST 17
#define GEVR_GEX_LHAND_LAST  32
#define GEVR_GEX_LHAND_WRIST 18
#define GEVR_GEX_PALM_Z      50.0f

/* The selected gun's points from its last draw, for bondview2.c. */
static f32 s_gevrGexMagAt[3], s_gevrGexWellAt[3], s_gevrGexHeldAt[3];
static s32 s_gevrGexMagPointsGun = GUNRIGHT;
static s32 s_gevrGexMagPointsValid;   /* 1 the gun's magazine and well, 2 the held one */
static f32 s_gevrGexSaddleAt[3];      /* a shotgun's own shells, as drawn (GexWeaponDef.saddle) */
static s32 s_gevrGexSaddleValid;

/*
 * A magazine that leaves the gun by button, or the hand when let go,
 * falls (user: it just vanished): from where it was last drawn, taken
 * into the world as the casings' throw matrix is (gunfire.c: view units
 * over D_800364CC, then view to world), it drops under gravity (980
 * world units, cm, a second squared) until it passes the floor or a
 * second is up, drawn by its joint through the world-to-view matrix each
 * frame, so it falls in the room, not with the head.
 */
extern f32 D_800364CC;

static Mtxf s_gevrGexLastMag[2], s_gevrGexLastHeld;   /* installed matrix per gun hand, held matrix */
static Mtxf s_gevrGexLastGun[2];
static s32 s_gevrGexLastValid[2], s_gevrGexLastHeldValid;
static s32 s_gevrGexLastHeldGun = GUNRIGHT;

static struct
{
    s32 on;
    s32 matrix;
    s32 rounds;   /* a speedloader's, as it was held */
    f32 t;        /* seconds */
    Mtxf world;
} s_gevrGexFall[2];
/* gunfire.c gevrGexDrawPayload: a prop payload (payloadProp) is held or falling */
static s32 s_gevrGexPayloadOn[2];

static void gevrGexRigidInverse(const Mtxf *g, Mtxf *inv);

extern s32 gevrTpPlayerHasBody(void);   /* gevr_thirdperson.c */
extern s32 gevrGexHeldRoundCount(void);   /* bondview2.c: rounds in the off hand's payload */

static const Mtxf *gevrBeanMagLast(s32 hand, s32 fromHand);   /* below */

void gevrGexMagazineFalls(s32 hand, s32 fromHand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    const Mtxf *last;
    Mtxf unit;
    f32 inv = D_800364CC > 1e-6f ? 1.0f / D_800364CC : 1.0f;
    s32 r, c;

    if (hand < 0 || hand > 1 || v2w == NULL)
    {
        return;
    }
    if (def == NULL)
    {
        /* a Bean gun's (gevrBeanMagDraw): the magazine as it was last drawn */
        last = gevrBeanMagLast(hand, fromHand);
        if (last == NULL)
        {
            return;
        }
    }
    else if (!(fromHand ? (s_gevrGexLastHeldValid && s_gevrGexLastHeldGun == hand) : s_gevrGexLastValid[hand]))
    {
        return;
    }
    else
    {
        last = fromHand ? &s_gevrGexLastHeld : &s_gevrGexLastMag[hand];
    }
    for (r = 0; r < 4; r++)
    {
        for (c = 0; c < 3; c++)
        {
            unit.m[r][c] = last->m[r][c] * inv;
        }
        unit.m[r][3] = r == 3 ? 1.0f : 0.0f;
    }
    matrix_4x4_multiply(v2w, &unit, &s_gevrGexFall[hand].world);
    s_gevrGexFall[hand].on = TRUE;
    s_gevrGexFall[hand].matrix = def == NULL ? 0 : fromHand ? def->heldMatrix : def->magMatrix;
    s_gevrGexFall[hand].rounds = fromHand ? gevrGexHeldRoundCount() : 0;
    s_gevrGexFall[hand].t = 0.0f;
}

static void gevrGexFallTick(s32 hand)
{
    if (hand >= 0 && hand < 2 && s_gevrGexFall[hand].on)
    {
        s_gevrGexFall[hand].t += g_ClockTimer / 60.0f;
    }
}

/* the falling magazine's joint this frame, in view units; FALSE once it is gone */
static s32 gevrGexFallAt(s32 hand, Mtxf *out)
{
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    Mtxf world, w2v;
    s32 r, c;

    if (!s_gevrGexFall[hand].on || v2w == NULL)
    {
        return FALSE;
    }
    world = s_gevrGexFall[hand].world;
    world.m[3][1] -= 490.0f * s_gevrGexFall[hand].t * s_gevrGexFall[hand].t;
    if (s_gevrGexFall[hand].t > 1.0f || world.m[3][1] < bondviewGetPlayerStanHeight(g_CurrentPlayer))
    {
        s_gevrGexFall[hand].on = FALSE;
        return FALSE;
    }
    gevrGexRigidInverse(v2w, &w2v);
    matrix_4x4_multiply(&w2v, &world, out);
    for (r = 0; r < 4; r++)
    {
        for (c = 0; c < 3; c++)
        {
            out->m[r][c] *= D_800364CC;
        }
    }
    return TRUE;
}

static void gevrGexMtxPoint(const Mtxf *m, const f32 local[3], f32 out[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
    {
        out[i] = local[0] * m->m[0][i] + local[1] * m->m[1][i] + local[2] * m->m[2][i] + m->m[3][i];
    }
}

/*
 * Gun fit's Gun hand: GE-X's own right hand (joints 1..16) moved on the gun
 * (cm right, up, back) and turned about its palm (degrees pitch, yaw, roll, in
 * the gun's frame). A rig borrowed from another gun poses its hand at that
 * gun's grip (user: the grenade launcher's, built on the Cougar's, missed its
 * own). The gun matrix carries the gun's size, so its axes are normalised to
 * turn the joints' rows rather than inverted.
 */
static void gevrGexHandFitAt(const GexWeaponDef *def, Mtxf *rwmtx, s32 numMatrices, const f32 *pos, const f32 *rot);

static void gevrGexHandFitTo(const GexWeaponDef *def, Mtxf *rwmtx, s32 numMatrices)
{
    gevrGexHandFitAt(def, rwmtx, numMatrices, gevrGexHandFit(def->item), gevrGexHandRotFit(def->item));
}

/* the same with a given place and turn (the bat's, gevrGexBatPose) */
static void gevrGexHandFitAt(const GexWeaponDef *def, Mtxf *rwmtx, s32 numMatrices, const f32 *pos, const f32 *rot)
{
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    /* a hand-held item (knife, grenade, mine): the item moves, turns and is
     * sized about its own origin in the hand, the hand staying on the
     * controller (user: fit the grenade's size and place in the hand) */
    const s32 item = gevrGexIsHandHeld(def);
    const f32 size = item ? 1.0f + gevrGexItemSizeFit(def->item)[0] : 1.0f;
    const s32 first = item ? def->gunMatrix : GEVR_GEX_RHAND_ARM;
    const s32 last = item ? numMatrices : GEVR_GEX_LHAND_FIRST;
    Mtxf gunAt = rwmtx[def->gunMatrix];
    const Mtxf *gun = &gunAt;
    struct coord3d angles;
    Mtxf turn;
    f32 ax[3][3], palm[3], d[3], v[3], g[3], t[3];
    s32 i, j, k, r;

    if (pos[0] == 0.0f && pos[1] == 0.0f && pos[2] == 0.0f && rot[0] == 0.0f && rot[1] == 0.0f && rot[2] == 0.0f
        && size == 1.0f)
    {
        return;
    }
    if (size < 0.1f)
    {
        return;   /* never collapse it from a fit */
    }
    for (k = 0; k < 3; k++)
    {
        f32 len = sqrtf(gun->m[k][0] * gun->m[k][0] + gun->m[k][1] * gun->m[k][1] + gun->m[k][2] * gun->m[k][2]);

        for (i = 0; i < 3; i++)
        {
            ax[k][i] = len > 1e-9f ? gun->m[k][i] / len : 0.0f;
        }
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = (-pos[0] * gun->m[0][i] + pos[1] * gun->m[1][i] - pos[2] * gun->m[2][i]) / 0.085f;
        angles.f[i] = rot[i] * (M_PI / 180.0f);
    }
    matrix_4x4_set_rotation_around_xyz(&angles, &turn);
    if (item)
    {
        for (i = 0; i < 3; i++) palm[i] = gunAt.m[3][i];   /* the item's own origin */
    }
    else
    {
        gevrGexMtxPoint(&rwmtx[GEVR_GEX_RHAND_WRIST], palmLocal, palm);
    }
    for (j = first; j < last && j < 64; j++)
    {
        /* rows 0..2 its axes, row 3 its place about the pivot: into the gun's
         * frame, turned (and sized) there, and back */
        for (r = 0; r < 4; r++)
        {
            for (i = 0; i < 3; i++)
            {
                v[i] = (r == 3 ? rwmtx[j].m[3][i] - palm[i] : rwmtx[j].m[r][i]) * size;
            }
            for (k = 0; k < 3; k++)
            {
                g[k] = v[0] * ax[k][0] + v[1] * ax[k][1] + v[2] * ax[k][2];
            }
            for (i = 0; i < 3; i++)
            {
                t[i] = g[0] * turn.m[0][i] + g[1] * turn.m[1][i] + g[2] * turn.m[2][i];
            }
            for (i = 0; i < 3; i++)
            {
                v[i] = t[0] * ax[0][i] + t[1] * ax[1][i] + t[2] * ax[2][i];
                rwmtx[j].m[r][i] = r == 3 ? palm[i] + v[i] + d[i] : v[i];
            }
        }
    }
}

/* bondview2.c gevrReloadSaddle: the shells a GoldenEye X shotgun carries, as last drawn (camera space) */
s32 gevrGexSaddlePoint(f32 at[3])
{
    if (s_gevrGexMagPointsGun != gevrReloadSupportGun() || !(s_gevrGexMagPointsValid & 1) || !s_gevrGexSaddleValid)
    {
        return FALSE;
    }
    at[0] = s_gevrGexSaddleAt[0];
    at[1] = s_gevrGexSaddleAt[1];
    at[2] = s_gevrGexSaddleAt[2];
    return TRUE;
}

s32 gevrGexMagPoints(f32 centre[3], f32 well[3], f32 held[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
    {
        centre[i] = s_gevrGexMagAt[i];
        well[i] = s_gevrGexWellAt[i];
        held[i] = s_gevrGexHeldAt[i];
    }
    return s_gevrGexMagPointsGun == gevrReloadSupportGun() ? s_gevrGexMagPointsValid : 0;
}

/* bondview2.c gevrGexMagState */
enum { GEVR_GEXMAG_IN, GEVR_GEXMAG_GRIPPED, GEVR_GEXMAG_INHAND, GEVR_GEXMAG_OUT };
extern s32 gevrGexMagState(s32 hand, f32 off[3]);

/* Isolate some of the rig's parts (parts[first] on, count of them) in a scratch
 * model, on one matrix at pose. Its live switches, falling pose and hand
 * matrices remain untouched. ghost: the translucent guide in the gun. */
static Gfx *gevrGexDrawPartGuide(Gfx *gdl, ModelRenderData *templ, s32 hand, s32 matrix, const Mtxf *pose,
                                 s32 first, s32 count, u32 tint, s32 ghost)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    Model *source = &g_CurrentPlayer->hands[hand].weaponModel;
    Model copy;
    ModelFileHeader *hdr = source->obj;
    ModelRenderData rd = *templ;
    Mtxf *matrices;
    s32 i, j, p;
    if (hdr == NULL || matrix < 0 || hdr->numMatrices <= matrix || hdr->numMatrices > 64
        || hdr->numRecords <= 0 || source->datas == NULL || first < 0 || first + count > def->numParts) return gdl;
    copy = *source;
    copy.datas = dynAllocate(hdr->numRecords * sizeof(u32));
    memcpy(copy.datas, source->datas, hdr->numRecords * sizeof(u32));
    matrices = dynAllocate(hdr->numMatrices * sizeof(Mtxf));
    for (i = 0; i < hdr->numMatrices; i++)
    {
        matrix_4x4_set_identity(&matrices[i]);
        gevrGexCollapse(&matrices[i]);
    }
    matrices[matrix] = *pose;
    copy.render_pos = (RenderPosView *)matrices;
    /* Every other switch is off: no muzzle flash or extra rig parts. */
    for (j = 0; j < hdr->numSwitches; j++)
        if (hdr->Switches[j] != NULL)
            *(s32 *)modelGetNodeRwData(&copy, hdr->Switches[j]) = j >= hdr->numSwitches - def->numParts + first
                && j < hdr->numSwitches - def->numParts + first + count;
    rd.gdl = gdl;
    rd.flags = 3;
    rd.PropType = ghost ? GEVR_MODEL_RELOAD_GHOST : PROP_TYPE_CHR + 1;
    rd.envcolour.word = tint;
    rd.zbufferenabled = TRUE;
    rd.cullmode = CULLMODE_NONE;
    gSPClearGeometryMode(rd.gdl++, G_CULL_BOTH);
    gSPSegment(rd.gdl++, 3, osVirtualToPhysical(copy.render_pos));
    /* Walk only these switches' subtrees. A whole rig with collapsed matrices
     * still emits its gun's draw calls, three extra times per frame. */
    for (p = first; p < first + count; p++)
    {
        ModelNode *root = hdr->Switches[hdr->numSwitches - def->numParts + p], *node = root;
        ModelNode *savedChild = root != NULL ? root->Child : NULL;
        while (node != NULL)
        {
            sub_GAME_7F074534(&rd, &copy, node);
            if (node->Child != NULL) node = node->Child;
            else
            {
                while (node != root && node->Next == NULL) node = node->Parent;
                if (node == root) break;
                node = node->Next;
            }
        }
        if (root != NULL) root->Child = savedChild;
    }
    bondviewTransformManyPosToViewMatrix(copy.render_pos, hdr->numMatrices);
    return rd.gdl;
}

/* The installed magazine. beltPose == NULL draws the ghost exactly where the
 * fitted installed magazine would sit. */
Gfx *gevrGexDrawMagazineGuide(Gfx *gdl, ModelRenderData *templ, s32 hand, const Mtxf *beltPose, u32 tint)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    Mtxf mag;
    s32 i, j;
    if (def == NULL)
    {
        /* a Bean gun's magazine where the belt offers it (below); it has no ghost in the gun */
        extern Gfx *gevrBeanMagDrawBelt(Gfx *gdl, ModelRenderData *templ, s32 hand, const Mtxf *beltPose, u32 tint);
        return beltPose != NULL ? gevrBeanMagDrawBelt(gdl, templ, hand, beltPose, tint) : gdl;
    }
    if (!gevrHandReloadActive() || !gevrGexHasMagazine(def) || !s_gevrGexLastValid[hand]) return gdl;
    mag = s_gevrGexLastMag[hand];
    if (beltPose != NULL)
    {
        f32 size = sqrtf(mag.m[0][0]*mag.m[0][0] + mag.m[0][1]*mag.m[0][1] + mag.m[0][2]*mag.m[0][2]);
        mag = *beltPose;
        for (i = 0; i < 3; i++)
        {
            for (j = 0; j < 3; j++) mag.m[i][j] *= size;
        }
        for (i = 0; i < 3; i++)
        {
            mag.m[3][i] = beltPose->m[3][i] - def->magCentre[0]*mag.m[0][i]
                - def->magCentre[1]*mag.m[1][i] - def->magCentre[2]*mag.m[2][i];
        }
    }
    return gevrGexDrawPartGuide(gdl, templ, hand, def->magMatrix, &mag, 0, 1, tint, beltPose == NULL);
}

static Gfx *gevrGexDrawProp(Gfx *gdl, ModelRenderData *templ, const GexWeaponDef *def, const Mtxf *held);   /* below */

/*
 * A single-round gun's payload where the belt offers it (gevr_bodyslots.c;
 * user: nowhere showed where the shotgun reloads): the shell, the rocket, the
 * Golden Gun's round, the Cougar's speedloader with as many rounds as a grip
 * takes (rounds), the grenade launcher's round (its GoldenEye prop) - the
 * meshes the off hand then holds, at the gun's size, turned as they sit in the
 * gun (heldToMag), centred on the belt point, tinted as the belt's magazine.
 */
Gfx *gevrGexDrawPayloadGuide(Gfx *gdl, ModelRenderData *templ, s32 hand, const Mtxf *belt, u32 tint, s32 rounds)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    const Mtxf *gun = &s_gevrGexLastGun[hand];
    const f32 size = sqrtf(gun->m[0][0] * gun->m[0][0] + gun->m[0][1] * gun->m[0][1] + gun->m[0][2] * gun->m[0][2]);
    const f32 *at;
    ModelRenderData rd = *templ;
    Mtxf pose;
    s32 i, j, k;
    if (def == NULL && (hand == GUNRIGHT || hand == GUNLEFT))
    {
        /* a Bean gun's loose round where the belt offers it (below) */
        extern Gfx *gevrBeanMagDrawBelt(Gfx *gdl, ModelRenderData *templ, s32 hand, const Mtxf *beltPose, u32 tint);
        return gevrBeanMagDrawBelt(gdl, templ, hand, belt, tint);
    }
    if (hand < 0 || hand > 1 || !gevrHandReloadActive() || def == NULL || !def->singleRound || !s_gevrGexLastValid[hand]
        || def->item >= ITEM_IDS_MAX || s_gevrGexPayloadAt[def->item].state != 1 || size < 1e-6f) return gdl;
    at = s_gevrGexPayloadAt[def->item].centre;
    matrix_4x4_set_identity(&pose);
    for (k = 0; k < 3; k++)
        for (j = 0; j < 3; j++)
            for (pose.m[k][j] = 0.0f, i = 0; i < 3; i++) pose.m[k][j] += size * def->heldToMag[k][i] * belt->m[i][j];
    for (j = 0; j < 3; j++)
        pose.m[3][j] = belt->m[3][j] - at[0] * pose.m[0][j] - at[1] * pose.m[1][j] - at[2] * pose.m[2][j];
    if (def->payloadProp > 0)
    {
        rd.flags = 3;
        rd.PropType = PROP_TYPE_CHR + 1;
        rd.envcolour.word = tint;
        rd.zbufferenabled = TRUE;
        rd.cullmode = CULLMODE_NONE;
        return gevrGexDrawProp(gdl, &rd, def, &pose);
    }
    if (def->loaderRounds > 1)
        rounds = rounds < 1 ? 1 : rounds > def->loaderRounds ? def->loaderRounds : rounds;
    else
        rounds = 1;
    return gevrGexDrawPartGuide(gdl, templ, hand, def->heldMatrix, &pose, 1, rounds, tint, FALSE);
}

/*
 * The magazine's state and the next step on a small label over the gun (user:
 * hard to tell whether the magazine was in or out), as House of the Dead VR
 * labels its gun's reload (quest_xr.c draw_rack_hint: "DROP THE MAG", "INSERT A
 * MAGAZINE", "RACK THE SLIDE" on a dark panel 7 cm over the slide, facing the
 * head, drawn over everything): here GEVR_RELOAD_LABEL_UP_CM over the gun
 * joint along the gun's own up, the letters facing the eye, not depth-tested
 * (gunfire.c gevrDrawViewTagOverlay). Red: empty; blue, the missing-magazine
 * guide's colour: a magazine to take or put in; green: in.
 */
#define GEVR_RELOAD_LABEL_UP_CM 10.0f
static Gfx *gevrReloadLabelOn(Gfx *gdl, s32 hand, const Mtxf *gun);

static Gfx *gevrGexDrawReloadLabel(Gfx *gdl, s32 hand)
{
    return s_gevrGexLastValid[hand] ? gevrReloadLabelOn(gdl, hand, &s_gevrGexLastGun[hand]) : gdl;
}

/* ... over this gun joint (a GoldenEye X gun's, or a Bean gun's body) */
static Gfx *gevrReloadLabelOn(Gfx *gdl, s32 hand, const Mtxf *gun)
{
    extern Gfx *gevrDrawViewTagOverlay(Gfx *gdl, const char *name, const f32 at[3], f32 k, u32 panel);
    static const char *const text[GEVR_RELOAD_LABEL_COUNT] = {
        NULL, "EMPTY: EJECT B/Y", "NO AMMO", "MAG OUT: GRAB ONE", "INSERT MAGAZINE", "MAG IN: PULL", "MAG IN",
        "RACK THE SLIDE", "PULL THE BOLT", "PUMP IT" };
    static const u32 panel[GEVR_RELOAD_LABEL_COUNT] = {
        0, 0xB02020C0, 0xB02020C0, 0x2878A8C0, 0x2878A8C0, 0x209040C0, 0x209040C0, 0x2878A8C0, 0x2878A8C0, 0x2878A8C0 };
    const s32 label = gevrReloadLabel(hand);
    const f32 up = sqrtf(gun->m[1][0] * gun->m[1][0] + gun->m[1][1] * gun->m[1][1] + gun->m[1][2] * gun->m[1][2]);
    f32 at[3];
    s32 i;
    {
        /* where a gun waiting for its rack is taken hold of (bondview2.c; Gun fit's reload mode sets it) */
        extern s32 gevrRackPointShown(s32 hand, f32 at[3], s32 *held);
        extern Gfx *gevrDrawInteractionRing(Gfx *gdl, const f32 at[3], f32 radius, u32 rgba);
        f32 rack[3];
        s32 held;

        {
            /* ... and the shell on a shotgun's saddle the free hand takes (bondview2.c gevrReloadSaddleShown) */
            extern s32 gevrReloadSaddleShown(s32 hand, f32 at[3], s32 *hover);
            f32 shell[3];
            s32 hover;

            if (gevrReloadSaddleShown(hand, shell, &hover))
                gdl = gevrDrawInteractionRing(gdl, shell, 3.0f, (hover ? GEVR_RELOAD_READY_TINT : GEVR_RELOAD_TINT) | 0xE0);
        }
        /* green with the hand on it or at it, as the saddle's shell (bondview2.c gevrRackPointHover) */
        extern s32 gevrRackPointHover(s32 gunHand);
        if (gevrRackPointShown(hand, rack, &held))
            gdl = gevrDrawInteractionRing(gdl, rack, 3.0f,
                                          (held || gevrRackPointHover(hand) ? GEVR_RELOAD_READY_TINT : GEVR_RELOAD_TINT) | 0xE0);
    }
    if (label <= GEVR_RELOAD_LABEL_NONE || label >= GEVR_RELOAD_LABEL_COUNT
        || up < 1e-6f || D_800364CC < 1e-6f) return gdl;
    for (i = 0; i < 3; i++)
        at[i] = gun->m[3][i] + gun->m[1][i] / up * GEVR_RELOAD_LABEL_UP_CM * D_800364CC;
    if (at[2] > -5.0f * D_800364CC) return gdl;   /* behind the eye */
    return gevrDrawViewTagOverlay(gdl, text[label], at, 0.1f * D_800364CC, panel[label]);
}

Gfx *gevrGexDrawReloadGuide(Gfx *gdl, ModelRenderData *templ, s32 hand)
{
    extern Gfx *gevrDrawInteractionRing(Gfx *gdl, const f32 at[3], f32 radius, u32 rgba);
    f32 well[3];
    s32 hover = hand == gevrReloadSupportGun() && gevrReloadSeatHover(well);
    const s32 state = gevrGexMagState(hand, NULL);
    if (state == GEVR_GEXMAG_OUT || state == GEVR_GEXMAG_INHAND)
        gdl = gevrGexDrawMagazineGuide(gdl, templ, hand, NULL,
            (hover ? GEVR_RELOAD_READY_TINT : GEVR_RELOAD_TINT) | 0x50);
    if (hover)
        gdl = gevrDrawInteractionRing(gdl, well, 3.0f, GEVR_RELOAD_READY_TINT | 0xE0);
    return gevrGexDrawReloadLabel(gdl, hand);
}

/*
 * Bean guns' removable magazines (user, 2026-11-18: "removable magazines ...
 * like the gex weapons have but to the bean weapon meshes"; gevr_beanmag.h).
 * The release's gun has no magazine of its own, so gevr_bean.c lays the gun's
 * body out twice more when it has one to cut: with the magazine out, and the
 * magazine alone. Reloaded by hand (bondview2.c, GoldenEye X's own states) the
 * gun is drawn whole while its magazine is in, with the well empty while it is
 * out, and the magazine is drawn on its own in the off hand, then falling.
 * It lies in the gun's own space, so under the gun's body matrix it is seated;
 * in the hand it is turned as the gun would be in that hand (so with the hands
 * held alike it lines up with the well, as GE-X's) and held a third of the way
 * up its body. The hands are the player's own: nothing is animated.
 * The slide needs nothing here: GoldenEye's own clock holds it back on an
 * empty magazine and lets it home on a loaded one (sub_GAME_7F05E83C), and the
 * release's slide rides GoldenEye's matrix (gevr_bean.c gunParts).
 */
extern int gevrBeanIsEnabled(void);
extern s32 gevrBeanMagState(s32 hand, f32 off[3]);   /* bondview2.c: GEVR_GEXMAG_* */
extern s32 gevrBeanHeldPalm(f32 out[3]);             /* bondview2.c: the off hand's palm, Gun fit's held magazine */
extern s32 gevrStereoReloadHandMatrix(Mtxf *out);    /* bondview2.c */
extern s32 gevrReloadSeatHover(f32 out[3]);
extern float VrBeanMagFits[64][3][3];                /* vr_settings_defaults.c */
extern s32 g_gevrStereo;

/*
 * The magazine the gun's model has to take out, whichever model set draws it:
 * Bean's, cut from the release's mesh (gevr_beanmag.h), where Bean draws the
 * gun; else GoldenEye's own, from the cartridge's lists (gevr_n64mag.h; owner,
 * 2026-11-21: "and also original mode guns"). One state, one set of fits and
 * one draw for both: everything below named for Bean's serves either.
 * own: GoldenEye's own model's.
 */
#include "gevr_n64mag.h"

static s32 gevrGunMagazineOf(const void *header, struct gevrBeanMagInfo *out, s32 *own)
{
    const s32 bean = gevrBeanIsEnabled() && gevrBeanDrawsModel(header);

    if (own != NULL) *own = !bean;
    return bean ? gevrBeanGunMagazine(header, out) : gevrN64GunMagazine(header, out);
}

static s32 gevrGunMagazine(const void *header, struct gevrBeanMagInfo *out)
{
    return gevrGunMagazineOf(header, out, NULL);
}

static Mtxf s_gevrBeanMagGun[2], s_gevrBeanMagInHand;
static s32 s_gevrBeanMagGunValid[2], s_gevrBeanMagInHandValid, s_gevrBeanMagInHandGun = GUNRIGHT;
static f32 s_gevrBeanMagAt[3], s_gevrBeanWellAt[3], s_gevrBeanTipAt[3];
static s32 s_gevrBeanMagPointsGun = GUNRIGHT, s_gevrBeanMagPointsValid;

/* Gun fit's magazine modes for a Bean gun: 0 the magazine in the off hand (cm
 * right, up, back of its grip), 1 the well's mouth on the gun, 2 the magazine
 * in the primary hand, for a gun in the other (bondview2.c gevrBeanHeldPalm). The PP7s
 * share one. */
float *gevrBeanMagFit(s32 item, s32 which)
{
    if (item == ITEM_WPPKSIL || item == ITEM_SILVERWPPK || item == ITEM_GOLDWPPK) item = ITEM_WPPK;
    if (item == ITEM_MP5KSIL) item = ITEM_MP5K;
    return VrBeanMagFits[item >= 0 && item < 64 ? item : 0][which < 0 || which > 2 ? 0 : which];
}

/* Whether each gun's model, once drawn, had a magazine to take (gevr_beanmag.c's
 * table; a mesh that could not be cut has none): told once a change, for the log. */
static s8 s_gevrBeanMagKnown[ITEM_IDS_MAX];   /* 0 not drawn yet, 1 it has one, -1 it has not */

/* the hand's gun is a Bean model with a magazine to take out */
s32 gevrBeanMagHeld(s32 hand)
{
    Model *model;

    if (VrGexGuns || g_CurrentPlayer == NULL || (hand != GUNRIGHT && hand != GUNLEFT))
    {
        return FALSE;
    }
    model = &g_CurrentPlayer->hands[hand].weaponModel;
    return model->obj != NULL && g_CurrentPlayer->hand_item[hand] == getCurrentPlayerWeaponId(hand)
        && gevrGunMagazine(model->obj, NULL);
}

/* bondview2.c: the hand's Bean gun's magazine lifts off its top (the RC-P90's) */
s32 gevrBeanMagPullsUp(s32 hand)
{
    struct gevrBeanMagInfo info;

    return gevrBeanMagHeld(hand) && gevrGunMagazine(g_CurrentPlayer->hands[hand].weaponModel.obj, &info)
        && info.pullUp;
}

/* bondview2.c: what the hand's Bean gun loads (gevr_beanmag.h): 1 a loose round
 * at a time, 2 one that is gone once fired, 4 never pulled out by hand; 0 a
 * plain magazine, or no Bean gun with one */
s32 gevrBeanMagKind(s32 hand)
{
    struct gevrBeanMagInfo info;

    if (!gevrBeanMagHeld(hand) || !gevrGunMagazine(g_CurrentPlayer->hands[hand].weaponModel.obj, &info))
    {
        return 0;
    }
    return (info.single ? 1 : 0) | (info.consumed ? 2 : 0) | (info.noPull ? 4 : 0);
}

/* gunfire.c, round the gun's own draw: its magazine in the gun or out of it */
s32 gevrBeanMagShown(s32 hand)
{
    s32 state;

    if (!g_gevrStereo || !gevrBeanMagHeld(hand))
    {
        return GEVR_BEAN_MAG_IN;
    }
    if (gevrBeanMagKind(hand) & 1)
    {
        return GEVR_BEAN_MAG_IN;   /* a loose round goes into a gun that stays whole */
    }
    state = gevrBeanMagState(hand, NULL);
    return state == GEVR_GEXMAG_OUT || state == GEVR_GEXMAG_INHAND ? GEVR_BEAN_MAG_OUT : GEVR_BEAN_MAG_IN;
}

static const Mtxf *gevrBeanMagLast(s32 hand, s32 fromHand)
{
    if (!gevrBeanMagHeld(hand))
    {
        return NULL;
    }
    if (fromHand)
    {
        return s_gevrBeanMagInHandValid && s_gevrBeanMagInHandGun == hand ? &s_gevrBeanMagInHand : NULL;
    }
    return s_gevrBeanMagGunValid[hand] ? &s_gevrBeanMagGun[hand] : NULL;
}

/* bondview2.c: the gun's magazine (its foot, and the well's mouth) and the one in the hand (its top) */
s32 gevrBeanMagPoints(f32 centre[3], f32 well[3], f32 held[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
    {
        centre[i] = s_gevrBeanMagAt[i];
        well[i] = s_gevrBeanWellAt[i];
        held[i] = s_gevrBeanTipAt[i];
    }
    return s_gevrBeanMagPointsGun == gevrReloadSupportGun() ? s_gevrBeanMagPointsValid : 0;
}

/* a joint's axis r as it runs in the view, one centimetre long */
static void gevrBeanMagAxisCm(const Mtxf *joint, s32 r, f32 out[3])
{
    const f32 len = sqrtf(joint->m[r][0] * joint->m[r][0] + joint->m[r][1] * joint->m[r][1] + joint->m[r][2] * joint->m[r][2]);
    s32 i;

    for (i = 0; i < 3; i++)
    {
        out[i] = len > 1e-9f ? joint->m[r][i] / len * D_800364CC : 0.0f;
    }
}

/* the well's mouth on the gun as drawn, moved by Gun fit's magazine well (cm right, up, back) */
static void gevrBeanMagWell(const struct gevrBeanMagInfo *info, const Mtxf *gun, s32 item, f32 out[3])
{
    const f32 *fit = gevrBeanMagFit(item, 1);
    f32 x[3], y[3], z[3];
    s32 i;

    gevrGexMtxPoint(gun, info->mouth, out);
    gevrBeanMagAxisCm(gun, 0, x);
    gevrBeanMagAxisCm(gun, 1, y);
    gevrBeanMagAxisCm(gun, 2, z);
    for (i = 0; i < 3; i++)
    {
        out[i] += -fit[0] * x[i] + fit[1] * y[i] - fit[2] * z[i];
    }
}

/* Gun fit's magazine well, the off hand's trigger (input.c): the held magazine's
 * top is the mouth. Moves the gun-local target only, never the ammunition.
 * The gun is the hand reload's, the left one with the right hand bare. */
s32 gevrBeanMagFitSetWell(void)
{
    const s32 hand = gevrReloadSupportGun();
    const Mtxf *gun = &s_gevrBeanMagGun[hand];
    f32 *fit, axis[3], along;
    s32 r, i;

    if (!gevrBeanMagHeld(hand) || !s_gevrBeanMagGunValid[hand] || s_gevrBeanMagPointsGun != hand
        || (s_gevrBeanMagPointsValid & 3) != 3 || D_800364CC < 1e-6f)
    {
        return FALSE;
    }
    fit = gevrBeanMagFit(getCurrentPlayerWeaponId(hand), 1);
    for (r = 0; r < 3; r++)
    {
        gevrBeanMagAxisCm(gun, r, axis);
        for (along = 0.0f, i = 0; i < 3; i++)
        {
            along += (s_gevrBeanTipAt[i] - s_gevrBeanWellAt[i]) * axis[i];
        }
        fit[r] += (r == 1 ? 1.0f : -1.0f) * along / (D_800364CC * D_800364CC);
    }
    return TRUE;
}

/* The magazine in the off hand: turned as the gun would be in that hand, at the
 * gun's size, its hold point on the palm (a pistol's a third of the way up its
 * body, a rifle's its middle: gevr_beanmag.c). */
static s32 gevrBeanMagInHandPose(const struct gevrBeanMagInfo *info, const Mtxf *gun, Mtxf *out)
{
    const f32 size = sqrtf(gun->m[0][0] * gun->m[0][0] + gun->m[0][1] * gun->m[0][1] + gun->m[0][2] * gun->m[0][2]);
    Mtxf off;
    const f32 *hold = info->hold;
    f32 palm[3];
    s32 r, i;

    if (size < 1e-9f || !gevrStereoReloadHandMatrix(&off) || !gevrBeanHeldPalm(palm))
    {
        return FALSE;
    }
    matrix_4x4_set_identity(out);
    for (r = 0; r < 3; r++)
    {
        const f32 len = sqrtf(off.m[r][0] * off.m[r][0] + off.m[r][1] * off.m[r][1] + off.m[r][2] * off.m[r][2]);

        if (len < 1e-9f)
        {
            return FALSE;
        }
        for (i = 0; i < 3; i++)
        {
            out->m[r][i] = off.m[r][i] / len * size;
        }
    }
    for (i = 0; i < 3; i++)
    {
        out->m[3][i] = palm[i] - (hold[0] * out->m[0][i] + hold[1] * out->m[1][i] + hold[2] * out->m[2][i]);
    }
    return TRUE;
}

/* The magazine alone, at pose: the gun's body list in a scratch model whose
 * every other matrix is collapsed, as GE-X's parts are isolated (gevrGexDrawPartGuide). */
static Gfx *gevrBeanMagDrawAs(Gfx *gdl, ModelRenderData *templ, s32 hand, const struct gevrBeanMagInfo *info,
                              const Mtxf *pose, s32 as);

static Gfx *gevrBeanMagDrawAt(Gfx *gdl, ModelRenderData *templ, s32 hand, const struct gevrBeanMagInfo *info,
                              const Mtxf *pose)
{
    return gevrBeanMagDrawAs(gdl, templ, hand, info, pose, GEVR_BEAN_MAG_ITSELF);
}

/* GoldenEye's own magazine's placeholder: how solid, in the gun and (gevrBeanMagDrawBelt) at the belt */
static u32 s_gevrMagGhostAlpha = 0x50;
static Model s_gevrN64PropModel;
static ModelNode *s_gevrN64PropRoot;
static u32 s_gevrN64PropRw[64];

/* ... as itself, or as its see-through placeholder (GEVR_BEAN_MAG_GHOST, _READY) */
static Gfx *gevrBeanMagDrawAs(Gfx *gdl, ModelRenderData *templ, s32 hand, const struct gevrBeanMagInfo *info,
                              const Mtxf *pose, s32 as)
{
    Model *source = &g_CurrentPlayer->hands[hand].weaponModel;
    ModelFileHeader *hdr = source->obj;
    ModelRenderData rd = *templ;
    Model copy;
    Mtxf *matrices;
    s32 i, own = FALSE;

    if (hdr == NULL || info->node == NULL || info->matrix < 0 || hdr->numMatrices <= info->matrix || hdr->numMatrices > 64
        || hdr->numRecords <= 0 || source->datas == NULL)
    {
        return gdl;
    }
    gevrGunMagazineOf(hdr, NULL, &own);
    if (own && info->prop > 0)
    {
        /* GoldenEye's own prop (e.g. PROP_CHRROCKET on the original rocket launcher):
         * draw the actual projectile model in the hand, at the belt, or as the muzzle guide */
        extern struct ItemModelFileRecord *PitemZ_entries;
        extern s32 g_GevrPropCount;
        extern s32 modelLoad(s32 modelid);
        ModelFileHeader *ph;
        Mtxf offset, *pm;
        s32 n;

        if (PitemZ_entries == NULL || info->prop >= g_GevrPropCount)
        {
            return gdl;
        }
        ph = PitemZ_entries[info->prop].header;
        if (ph != NULL && ph->RootNode == NULL)
        {
            modelLoad(info->prop);
        }
        if (ph == NULL || ph->RootNode == NULL || ph->numMatrices <= 0
            || ph->numRecords > (s32) (sizeof(s_gevrN64PropRw) / sizeof(s_gevrN64PropRw[0])))
        {
            return gdl;
        }
        if (as == GEVR_BEAN_MAG_GHOST || as == GEVR_BEAN_MAG_GHOST_READY)
        {
            rd.flags = 3;
            rd.PropType = GEVR_MODEL_RELOAD_GHOST;
            rd.envcolour.word = (as == GEVR_BEAN_MAG_GHOST_READY ? GEVR_RELOAD_READY_TINT : GEVR_RELOAD_TINT) | s_gevrMagGhostAlpha;
            rd.zbufferenabled = TRUE;
            rd.cullmode = CULLMODE_NONE;
        }
        n = ph->numMatrices;
        pm = (Mtxf *) dynAllocate(n * (s32) sizeof(Mtxf));
        matrix_4x4_set_identity(&offset);
        offset.m[3][0] = info->propAt[0];
        offset.m[3][1] = info->propAt[1];
        offset.m[3][2] = info->propAt[2];
        matrix_4x4_multiply((Mtxf *) pose, &offset, &pm[0]);
        for (i = 1; i < n; i++)
        {
            pm[i] = pm[0];
        }
        if (s_gevrN64PropModel.obj != ph || s_gevrN64PropRoot != ph->RootNode)
        {
            modelInit(&s_gevrN64PropModel, ph, s_gevrN64PropRw);
            s_gevrN64PropRoot = ph->RootNode;
        }
        s_gevrN64PropModel.render_pos = (RenderPosView *) pm;
        modelUpdateRelationsQuick(&s_gevrN64PropModel, ph->RootNode);
        rd.gdl = gdl;
        if (rd.PropType == GEVR_MODEL_RELOAD_GHOST)
        {
            gSPClearGeometryMode(rd.gdl++, G_CULL_BOTH);
        }
        subdraw(&rd, &s_gevrN64PropModel);
        bondviewTransformManyPosToViewMatrix(s_gevrN64PropModel.render_pos, n);
        return rd.gdl;
    }
    if (own && (as == GEVR_BEAN_MAG_GHOST || as == GEVR_BEAN_MAG_GHOST_READY))
    {
        /* GoldenEye's own magazine's placeholder: its own triangles in the guide's flat,
         * see-through colour, as GoldenEye X's parts (gevrGexDrawPartGuide; model.c
         * modelApplyReloadGhost). Bean's has lists made in the colours. */
        rd.flags = 3;
        rd.PropType = GEVR_MODEL_RELOAD_GHOST;
        rd.envcolour.word = (as == GEVR_BEAN_MAG_GHOST_READY ? GEVR_RELOAD_READY_TINT : GEVR_RELOAD_TINT) | s_gevrMagGhostAlpha;
        rd.zbufferenabled = TRUE;
        rd.cullmode = CULLMODE_NONE;
    }
    copy = *source;
    copy.datas = dynAllocate(hdr->numRecords * sizeof(u32));
    memcpy(copy.datas, source->datas, hdr->numRecords * sizeof(u32));
    matrices = dynAllocate(hdr->numMatrices * sizeof(Mtxf));
    for (i = 0; i < hdr->numMatrices; i++)
    {
        matrix_4x4_set_identity(&matrices[i]);
        gevrGexCollapse(&matrices[i]);
    }
    matrices[info->matrix] = *pose;
    copy.render_pos = (RenderPosView *) matrices;
    rd.gdl = gdl;
    if (rd.PropType == GEVR_MODEL_RELOAD_GHOST)
    {
        gSPClearGeometryMode(rd.gdl++, G_CULL_BOTH);
    }
    gSPSegment(rd.gdl++, 3, osVirtualToPhysical(copy.render_pos));
    gevrBeanSetMagazine(as);
    sub_GAME_7F074534(&rd, &copy, (ModelNode *) info->node);
    gevrBeanSetMagazine(GEVR_BEAN_MAG_IN);
    bondviewTransformManyPosToViewMatrix(copy.render_pos, hdr->numMatrices);
    return rd.gdl;
}

/* gevr_bodyslots.c gevrReloadBeltDraw, through gevrGexDrawMagazineGuide: the
 * magazine the belt offers, at the gun's size, upright in the belt's frame and
 * centred on its point (GE-X's is its installed part there): its placeholder,
 * in the colour the belt asks - GE-X's blue, or its green with the hand there. */
Gfx *gevrBeanMagDrawBelt(Gfx *gdl, ModelRenderData *templ, s32 hand, const Mtxf *beltPose, u32 tint)
{
    struct gevrBeanMagInfo info;
    ModelRenderData rd = *templ;
    const Mtxf *gun;
    Mtxf pose;
    f32 size, middle[3];
    s32 i, j;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || !gevrHandReloadActive() || !gevrBeanMagHeld(hand)
        || !s_gevrBeanMagGunValid[hand]
        || !gevrGunMagazine(g_CurrentPlayer->hands[hand].weaponModel.obj, &info))
    {
        return gdl;
    }
    gun = &s_gevrBeanMagGun[hand];
    size = sqrtf(gun->m[0][0] * gun->m[0][0] + gun->m[0][1] * gun->m[0][1] + gun->m[0][2] * gun->m[0][2]);
    pose = *beltPose;
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++) pose.m[i][j] *= size;
        middle[i] = info.hold[i];
    }
    for (i = 0; i < 3; i++)
    {
        pose.m[3][i] = beltPose->m[3][i] - middle[0] * pose.m[0][i] - middle[1] * pose.m[1][i] - middle[2] * pose.m[2][i];
    }
    rd.PropType = PROP_TYPE_CHR + 1;
    rd.cullmode = CULLMODE_NONE;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    s_gevrMagGhostAlpha = 0xA0;
    gdl = gevrBeanMagDrawAs(gdl, &rd, hand, &info, &pose,
                            (tint & 0xFFFFFF00u) == GEVR_RELOAD_READY_TINT ? GEVR_BEAN_MAG_GHOST_READY
                                                                           : GEVR_BEAN_MAG_GHOST);
    s_gevrMagGhostAlpha = 0x50;
    return gdl;
}

/* gunfire.c, after the gun's own draw and before its matrices leave the view's
 * floats: the magazine out of the gun, the points bondview2.c reloads by, the
 * ring at the well and the label. */
Gfx *gevrBeanMagDraw(Gfx *gdl, ModelRenderData *templ, GUNHAND hand)
{
    extern Gfx *gevrDrawInteractionRing(Gfx *gdl, const f32 at[3], f32 radius, u32 rgba);
    struct gevrBeanMagInfo info;
    Model *model;
    Mtxf *rw, pose;
    f32 well[3];
    s32 state, item, hover;

    if (hand != GUNRIGHT && hand != GUNLEFT)
    {
        return gdl;
    }
    if (g_CurrentPlayer != NULL && !VrGexGuns
        && !(netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        const s32 loaded = g_CurrentPlayer->hand_item[hand];

        if (loaded == getCurrentPlayerWeaponId(hand) && loaded >= 0 && loaded < ITEM_IDS_MAX
            && g_CurrentPlayer->hands[hand].weaponModel.obj != NULL)
        {
            const s8 has = gevrGunMagazine(g_CurrentPlayer->hands[hand].weaponModel.obj, NULL) ? 1 : -1;

            if (has != s_gevrBeanMagKnown[loaded])
            {
                sysLogPrintf(LOG_NOTE, "stereo: magazine: item %d's model %s", loaded,
                             has > 0 ? "has one to take" : "has none: gestures run the game's reload");
                s_gevrBeanMagKnown[loaded] = has;
            }
        }
    }
    if (g_CurrentPlayer == NULL || !g_gevrStereo || !gevrBeanMagHeld(hand)
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        s_gevrBeanMagGunValid[hand] = FALSE;
        if (hand == s_gevrBeanMagPointsGun) s_gevrBeanMagPointsValid = 0;
        if (hand == s_gevrBeanMagInHandGun) s_gevrBeanMagInHandValid = FALSE;
        if (g_CurrentPlayer != NULL && !gevrGexHeld(hand)
            && !(netIsActive() && get_cur_playernum() != netGetLocalSlot())) s_gevrGexFall[hand].on = FALSE;
        return gdl;
    }
    model = &g_CurrentPlayer->hands[hand].weaponModel;
    rw = (Mtxf *) model->render_pos;
    if (rw == NULL || !gevrGunMagazine(model->obj, &info) || info.matrix < 0 || info.matrix >= model->obj->numMatrices)
    {
        return gdl;
    }
    item = getCurrentPlayerWeaponId(hand);
    state = gevrBeanMagState(hand, NULL);
    s_gevrBeanMagGun[hand] = rw[info.matrix];
    s_gevrBeanMagGunValid[hand] = TRUE;
    if (hand == gevrReloadSupportGun())
    {
        gevrGexMtxPoint(&rw[info.matrix], info.foot, s_gevrBeanMagAt);
        gevrBeanMagWell(&info, &rw[info.matrix], item, s_gevrBeanWellAt);
        s_gevrBeanMagPointsGun = hand;
        s_gevrBeanMagPointsValid = 1;
    }
    if (state == GEVR_GEXMAG_INHAND && hand == gevrReloadSupportGun()
        && gevrBeanMagInHandPose(&info, &rw[info.matrix], &pose))
    {
        s_gevrBeanMagInHand = pose;
        s_gevrBeanMagInHandValid = TRUE;
        s_gevrBeanMagInHandGun = hand;
        gevrGexMtxPoint(&pose, info.top, s_gevrBeanTipAt);
        s_gevrBeanMagPointsValid |= 2;
        gdl = gevrBeanMagDrawAt(gdl, templ, hand, &info, &pose);
    }
    else if (hand == s_gevrBeanMagInHandGun)
    {
        s_gevrBeanMagInHandValid = FALSE;
    }
    if (gevrGexFallAt(hand, &pose))
    {
        gdl = gevrBeanMagDrawAt(gdl, templ, hand, &info, &pose);
    }
    if (info.made && gevrManualReloadOn(hand) && (state == GEVR_GEXMAG_IN || state == GEVR_GEXMAG_GRIPPED))
    {
        /* a magazine the mesh has none of (the sniper rifle's): the gun's own list is without it,
         * so in the gun it is drawn here, under the gun's matrix */
        gdl = gevrBeanMagDrawAt(gdl, templ, hand, &info, &rw[info.matrix]);
    }
    hover = hand == gevrReloadSupportGun() && gevrReloadSeatHover(well);
    if ((state == GEVR_GEXMAG_OUT || state == GEVR_GEXMAG_INHAND) && !info.single)
    {
        /* where it goes: its placeholder in the gun, as GE-X's ghost (gevrGexDrawReloadGuide),
         * after the gun and the magazines so they show through it */
        gdl = gevrBeanMagDrawAs(gdl, templ, hand, &info, &rw[info.matrix],
                                hover ? GEVR_BEAN_MAG_GHOST_READY : GEVR_BEAN_MAG_GHOST);
    }
    if (hover)
    {
        gdl = gevrDrawInteractionRing(gdl, well, 3.0f, GEVR_RELOAD_READY_TINT | 0xE0);
    }
    return gevrReloadLabelOn(gdl, hand, &rw[info.matrix]);
}

/* a joint's matrix without scale, undone: rotation transposed, translation turned back */
static void gevrGexRigidInverse(const Mtxf *g, Mtxf *inv)
{
    s32 i, j;

    matrix_4x4_set_identity(inv);
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            inv->m[i][j] = g->m[j][i];
        }
    }
    for (j = 0; j < 3; j++)
    {
        inv->m[3][j] = -(g->m[3][0] * g->m[j][0] + g->m[3][1] * g->m[j][1] + g->m[3][2] * g->m[j][2]);
    }
}

/* a joint with the gun's size in its rows (uniform): rows transposed and divided
 * by the size squared, the translation turned back */
static void gevrGexScaledInverse(const Mtxf *g, Mtxf *inv)
{
    const f32 s2 = g->m[0][0] * g->m[0][0] + g->m[0][1] * g->m[0][1] + g->m[0][2] * g->m[0][2];
    s32 i, j;

    gevrGexRigidInverse(g, inv);
    if (s2 < 1e-12f)
    {
        return;
    }
    for (i = 0; i < 4; i++)
    {
        for (j = 0; j < 3; j++)
        {
            inv->m[i][j] /= s2;
        }
    }
}

/* the mechanism only (matrices after the gun's, bar the magazines) at a clip's
 * frame, on the gun as tracked: the hands and the body stay where they are */
static void gevrGexPoseMechanism(ModelFileHeader *hdr, Mtxf *rwmtx, s32 anim, f32 frame)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    Mtxf animated[64], ident, inverse, relative;
    s32 i;
    /* the converter appends one matrix for the muzzle flash (switch 1, part
     * 90) only when the rig has one; a grenade's last joint is its lever */
    const s32 end = hdr->Switches != NULL && hdr->numSwitches > 1 && hdr->Switches[1] != NULL
        ? hdr->numMatrices - 1 : hdr->numMatrices;
    if (anim <= 0 || frame < 0.0f || hdr->numMatrices > 64) return;
    matrix_4x4_set_identity(&ident);
    gevrGexPoseWalk(hdr, &ident, anim, frame, animated);
    gevrGexRigidInverse(&animated[def->gunMatrix], &inverse);
    for (i=def->gunMatrix+1; i<end; i++)
    {
        if (i == def->magMatrix || i == def->heldMatrix) continue;
        matrix_4x4_multiply(&inverse, &animated[i], &relative);
        matrix_4x4_multiply(&rwmtx[def->gunMatrix], &relative, &rwmtx[i]);
    }
}

static void gevrGexPoseReady(ModelFileHeader *hdr, Mtxf *rwmtx, f32 frame)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    if (!def->pistol && !def->singleRound) return;
    gevrGexPoseMechanism(hdr, rwmtx, def->reload.anim, frame);
}

static void gevrGexWellPoint(const GexWeaponDef *def, const Mtxf *mag, const Mtxf *gun, f32 out[3])
{
    const f32 *fit = gevrGexWellFit(def->item);
    const f32 noVisual[3] = {0,0,0};
    const f32 *visual = gevrGexHasMagazine(def) ? gevrGexInstalledMagFit(def->item) : noVisual;
    s32 i;
    gevrGexMtxPoint(mag, def->magWell, out);
    for (i = 0; i < 3; i++)
        out[i] += (-(fit[0]-visual[0]) * gun->m[0][i] + (fit[1]-visual[1]) * gun->m[1][i] - (fit[2]-visual[2]) * gun->m[2][i]) / 0.085f;
}

/* Off-hand trigger in well-fit mode: the held magazine's tip defines the
 * entrance. Change the gun-local target only, never the ammunition state. */
void gevrReloadFitSetWell(void)
{
    const s32 hand = gevrReloadSupportGun();   /* the gun the hands reload, either hand */
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    const Mtxf *gun = &s_gevrGexLastGun[hand];
    f32 length2[3], projection;
    f32 *fit;
    s32 r, i;
    if (def == NULL)
    {
        extern s32 gevrBeanMagFitSetWell(void);   /* below: a Bean gun's */
        gevrBeanMagFitSetWell();
        return;
    }
    if (s_gevrGexMagPointsGun != hand || (s_gevrGexMagPointsValid & 3) != 3) return;
    for (r = 0; r < 3; r++)
    {
        length2[r] = 0;
        for (i = 0; i < 3; i++) length2[r] += gun->m[r][i] * gun->m[r][i];
        if (length2[r] < 1e-12f) return;
    }
    fit = gevrGexWellFit(def->item);
    for (r = 0; r < 3; r++)
    {
        projection = 0;
        for (i = 0; i < 3; i++) projection += (s_gevrGexHeldAt[i] - s_gevrGexWellAt[i]) * gun->m[r][i];
        fit[r] += (r == 1 ? 1.0f : -1.0f) * projection / length2[r] * 0.085f;
    }
}

static void gevrGexLeftHandTo(ModelFileHeader *hdr, Mtxf *rwmtx, const f32 off[3])
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    extern s32 gevrStereoReloadHandMatrix(Mtxf *out);   /* bondview2.c */
    extern s32 gevrGexHeldPalm(f32 out[3]);           /* bondview2.c */
    static Mtxf rest[64], held[64];
    Mtxf ident, goff, mag, inv, rel, installed;
    f32 palm[3], d[3], at[3];
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    s32 i, j;

    if (hdr->numMatrices <= def->heldMatrix || hdr->numMatrices > 64 || !gevrStereoReloadHandMatrix(&goff))
    {
        return;
    }
    /* each joint from the gun's own frame: at rest, and holding the magazine */
    matrix_4x4_set_identity(&ident);
    gevrGexPoseWalk(hdr, &ident, gevrGexRestAnim(def), 0.0f, rest);
    gevrGexPoseWalk(hdr, &ident, gevrGexHoldAnim(def), def->holdFrame, held);

    /* the magazine as the gun's own sits in a gun held by the off hand */
    matrix_4x4_multiply(&goff, &rest[def->magMatrix], &installed);
    matrix_4x4_multiply(&installed, (Mtxf *) def->heldToMag, &mag);
    rwmtx[def->heldMatrix] = mag;
    /* the hand round it, as it holds it */
    gevrGexRigidInverse(&held[def->gripMatrix ? def->gripMatrix : def->heldMatrix], &inv);
    for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        matrix_4x4_multiply(&inv, &held[j], &rel);
        matrix_4x4_multiply(&mag, &rel, &rwmtx[j]);
    }
    /* all of it moved so the palm is where the player set it (Gun fit's
     * reload mode: VrGexHeldMag from the off hand's grip), else on the grip */
    if (!gevrGexHeldPalm(at))
    {
        for (i = 0; i < 3; i++)
        {
            at[i] = off[i];
        }
    }
    gevrGexMtxPoint(&rwmtx[GEVR_GEX_LHAND_WRIST], palmLocal, palm);
    for (i = 0; i < 3; i++)
    {
        d[i] = at[i] - palm[i];
    }
    for (j = GEVR_GEX_LHAND_FIRST; j <= def->heldMatrix; j++)
    {
        if (j <= GEVR_GEX_LHAND_LAST || j == def->heldMatrix)
        {
            for (i = 0; i < 3; i++)
            {
                rwmtx[j].m[3][i] += d[i];
            }
        }
    }
}

/*
 * The headset's arms (user: one arm look and size for every hand, the gun
 * hands keep their animated fingers, and the watch must not shrink - its
 * health, armor and radar would be too small to read): with VrGexGuns on,
 * GoldenEye X's own arms are every arm, as GE-X made them, and GoldenEye's
 * watch is drawn at its own size on the left one's wrist, at the end of its
 * sleeve (bondview2.c gevrRenderGexWatch): the two-handed grip hand, the
 * hand holding a magazine, the empty off hand, and a left gun's mirrored
 * hand. Holding the gun with both hands, GE-X's left hand grips it where
 * its animation has it, in place of the grip hand.
 */
#define GEVR_GEX_CUFF_Z 330.0f   /* where the hand model's sleeves end, on their arm joints' z */
static void gevrGexOffCache(ModelFileHeader *gunhdr);
static s32 gevrGexOffHandPose(Mtxf *m, s32 n);
extern s32 gevrStereoTwoHandGun(void);
extern s32 gevrStereoTwoHandGrip(void);   /* bondview2.c */
extern s32 gevrStereoClubBat(s32 hand);  /* bondview2.c: the rifle butt held as a bat */
extern float VrGexWatch[4];   /* vr_settings_defaults.c: the watch's place and size (Gun fit) */
extern float VrGexOffRot[3];  /* vr_settings_defaults.c: the empty off hand's turn (Gun fit) */

static struct
{
    s32 on;
    f32 pos[3], x[3], y[3];   /* the watch arm's wrist: its place, toward the hand, the back of the wrist */
} s_gevrGexWatch[2];          /* per gun hand */

static s32 gevrGexArmsOn(void)
{
    extern s32 g_gevrStereo;

    return g_gevrStereo && VrGexGuns;
}

/* The rig's support mesh follows its weapon, mirrored with an off-hand gun. */
s32 gevrGexSupportHandShown(s32 hand)
{
    return gevrGexArmsOn() && gevrGexHeld(hand) && gevrStereoTwoHandGrip() && !gevrStereoClubBat(hand)
        && gevrStereoTwoHandGun() == hand;
}

/* Magazine/watch paths specifically refer to the main gun's left rig hand. */
s32 gevrGexLeftHandShown(void)
{
    return gevrGexSupportHandShown(GUNRIGHT);
}

/*
 * The watch on a left forearm joint (+Z from the elbow toward the hand, +Y
 * its back): from its axis where the sleeve ends, the fitted cm ahead, up
 * and out. The joint's rows carry the gun's size, 0.085 cm a unit at size 1
 * (bondview2.c GEVR_VIEWMODEL_CM x 0.1), which turns the cm into its units.
 */
static s32 gevrGexWatchFrame(const Mtxf *forearm, f32 pos[3], f32 x[3], f32 y[3])
{
    const f32 *t = VrGexWatch;
    const f32 cuff[3] = { 0.0f, 0.0f, GEVR_GEX_CUFF_Z };
    f32 lx = 0.0f, ly = 0.0f, z[3], at[3], u;
    s32 i;

    for (i = 0; i < 3; i++)
    {
        lx += forearm->m[2][i] * forearm->m[2][i];
        ly += forearm->m[1][i] * forearm->m[1][i];
    }
    lx = sqrtf(lx);
    ly = sqrtf(ly);
    if (lx < 1e-6f || ly < 1e-6f)
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        x[i] = forearm->m[2][i] / lx;
        y[i] = forearm->m[1][i] / ly;
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    gevrGexMtxPoint(forearm, cuff, at);
    u = lx / 0.085f;   /* units a cm */
    for (i = 0; i < 3; i++)
    {
        pos[i] = at[i] + (t[0] * x[i] + t[1] * y[i] + t[2] * z[i]) * u;
    }
    return TRUE;
}

/* A watch face on a held joint (GexWeaponDef offHandFace): its centre, twelve
 * o'clock and out of the face as unit axes, and its radius, the joint's space */
static s32 gevrGexFaceFrame(const Mtxf *joint, const f32 face[4], f32 pos[3], f32 up[3], f32 normal[3],
                            f32 *radius)
{
    const f32 at[3] = { face[0], face[1], face[2] };
    f32 lx = 0.0f, ly = 0.0f, lz = 0.0f;
    s32 i;

    for (i = 0; i < 3; i++)
    {
        lx += joint->m[0][i] * joint->m[0][i];
        ly += joint->m[1][i] * joint->m[1][i];
        lz += joint->m[2][i] * joint->m[2][i];
    }
    lx = sqrtf(lx);
    ly = sqrtf(ly);
    lz = sqrtf(lz);
    if (face[3] <= 0.0f || lx < 1e-6f || ly < 1e-6f || lz < 1e-6f)
    {
        return FALSE;
    }
    gevrGexMtxPoint(joint, at, pos);
    for (i = 0; i < 3; i++)
    {
        up[i] = joint->m[1][i] / ly;
        normal[i] = -joint->m[2][i] / lz;
    }
    *radius = face[3] * lx;
    return TRUE;
}

/*
 * The rig's own item in the off hand (the remote mine's detonator watch; user:
 * it sat wrong in the hand, and the fit moved the arm): Gun fit's off hand mode
 * moves it in the hand (cm along the wrist's own x, y and back along its z) and
 * turns it about its own origin (degrees), the hand staying on the controller -
 * the support fits, which a one-handed item has no other use for. In the rig's
 * left wrist's frame, model units; `about` is the item's origin there.
 */
static void gevrGexOffHoldFit(const GexWeaponDef *def, const f32 about[3], Mtxf *out)
{
    const f32 *pos = gevrGexSupportFit(def->item);
    const f32 *rot = gevrGexSupportRotFit(def->item);
    const f32 *palm = about;
    struct coord3d angles;
    s32 j;

    angles.f[0] = rot[0] * (M_PI_F / 180.0f);
    angles.f[1] = rot[1] * (M_PI_F / 180.0f);
    angles.f[2] = rot[2] * (M_PI_F / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&angles, out);
    for (j = 0; j < 3; j++)
    {
        out->m[3][j] = palm[j] - (palm[0] * out->m[0][j] + palm[1] * out->m[1][j] + palm[2] * out->m[2][j]);
        out->m[j][3] = 0.0f;
    }
    out->m[3][0] += pos[0] / 0.085f;
    out->m[3][1] += pos[1] / 0.085f;
    out->m[3][2] -= pos[2] / 0.085f;
    out->m[3][3] = 1.0f;
}

static void gevrGexWatchAt(s32 hand, const Mtxf *forearm)
{
    s_gevrGexWatch[hand].on = gevrGexWatchFrame(forearm, s_gevrGexWatch[hand].pos, s_gevrGexWatch[hand].x,
                                                s_gevrGexWatch[hand].y);
}

/*
 * Where GE-X's left hand holds the gun with both hands (user: the hold was
 * taken too near the magazine): its resting palm in the gun's own frame,
 * moved VrGexForeHold cm forward, up and out along the gun (Gun fit's grip
 * mode), which moves the drawn hand too. bondview2.c gevrTwoHandBarrel
 * takes hold there.
 */
extern float VrGexForeHold[3];   /* vr_settings_defaults.c */
static f32 s_gevrGexForeAt[3], s_gevrGexForeOff[3];
static s32 s_gevrGexForeValid;
static s32 s_gevrGexForeGun = -1;
static Mtxf s_gevrGexRestPose[64];
static ModelNode *s_gevrGexOffFrom;

static void gevrGexForeFrom(s32 hand, ModelFileHeader *hdr, const Mtxf *rwmtx)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    const f32 *fit = gevrGexSupportFit(def->item);
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    const Mtxf *g = &rwmtx[def->gunMatrix];
    f32 l[3], u, original[3];
    Mtxf inverse, wrist, fitted[64];
    f32 restPalm[3], local[3];
    s32 i, r;
    s_gevrGexForeGun = hand;
    s_gevrGexForeValid = FALSE;
    if (hdr == NULL || hdr->RootNode == NULL || hdr->numMatrices <= GEVR_GEX_LHAND_LAST || hdr->numMatrices > 64) return;
    gevrGexOffCache(hdr);
    if (s_gevrGexOffFrom != hdr->RootNode) return;
    wrist = s_gevrGexRestPose[GEVR_GEX_LHAND_WRIST];
    if (def->compact)
    {
        memcpy(fitted, s_gevrGexRestPose, hdr->numMatrices * sizeof(Mtxf));
        gevrGexHandFitTo(def, fitted, hdr->numMatrices);
        wrist = fitted[GEVR_GEX_RHAND_WRIST];
    }
    gevrGexMtxPoint(&wrist, palmLocal, restPalm);
    gevrGexRigidInverse(&s_gevrGexRestPose[def->gunMatrix], &inverse);
    gevrGexMtxPoint(&inverse, restPalm, local);

    for (r = 0; r < 3; r++)
    {
        l[r] = sqrtf(g->m[r][0] * g->m[r][0] + g->m[r][1] * g->m[r][1] + g->m[r][2] * g->m[r][2]);
        if (l[r] < 1e-6f)
        {
            s_gevrGexForeValid = FALSE;
            return;
        }
    }
    u = l[2] / 0.085f;   /* units a cm */
    gevrGexMtxPoint(g, local, s_gevrGexForeAt);
    memcpy(original, s_gevrGexForeAt, sizeof(original));
    for (i = 0; i < 3; i++)
    {
        s_gevrGexForeOff[i] = (fit[0] * g->m[2][i] / l[2] + fit[1] * g->m[1][i] / l[1]
                              + fit[2] * g->m[0][i] / l[0]) * u;
        s_gevrGexForeAt[i] += s_gevrGexForeOff[i];
        if (def->compact) s_gevrGexForeOff[i] = s_gevrGexForeAt[i] - original[i];
    }
    s_gevrGexForeValid = TRUE;
}

/* bondview2.c: where GE-X's left hand holds the gun, camera space */
s32 gevrGexForePoint(f32 out[3])
{
    s32 i;

    const s32 hand = gevrStereoTwoHandGun();
    if (!s_gevrGexForeValid || s_gevrGexForeGun != hand || !gevrGexHeld(hand))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        out[i] = s_gevrGexForeAt[i];
    }
    return TRUE;
}

/*
 * The off hand, empty (user: GE-X's hand for the off hand all the time,
 * so changing grips does not jar): GE-X's left hand and arm on the off
 * controller as its right hand sits on the gun, mirrored, its palm where
 * the player set the held magazine's (VrGexHeldMag, so taking one does
 * not move it; Gun fit's off hand mode), with the watch. The hands are
 * drawn with the gun's skeleton (Perfect Dark's way; the hand model's own
 * puts the forearm elsewhere), so the KF7's resting pose is kept from its
 * last draw: the right wrist in the gun's frame, and the left hand's
 * joints from its wrist. The watch arm stays for the pause's watch and
 * until a GE-X gun has been held.
 */
/* the off hand holding the rig's own item (the remote mine's watch): the rig's
 * left hand, posed on the tracked one this frame (gevrGexPoseGun) */
static Mtxf s_gevrGexOffHeld[GEVR_GEX_LHAND_LAST + 1];
static Mtxf s_gevrGexOffHeldItem;   /* the held joint itself, for its watch face */
static s32 s_gevrGexOffHeldTimer = -1;
static Mtxf s_gevrGexOffR2;
static Mtxf s_gevrGexOffChain[GEVR_GEX_LHAND_LAST + 1];
/* A new gun was loaded, possibly into the same buffer: rebuild from it, but
 * keep drawing the last empty hand meanwhile. Clearing the cache made the off
 * hand fall back to GoldenEye's watch arm for the switch's hidden frames (user:
 * the original arm blinked between guns). The cache holds matrices only. */
static s32 s_gevrGexOffStale;
static ModelFileHeader *s_gevrGexOffHdr;   /* the rig it came from */

static void gevrGexOffCache(ModelFileHeader *gunhdr)
{
    const GexWeaponDef *def = gevrGexForHeader(gunhdr);
    Mtxf *rest = s_gevrGexRestPose;
    Mtxf ident, inv;
    s32 j;

    if (def == NULL || (gunhdr->RootNode == s_gevrGexOffFrom && !s_gevrGexOffStale)
        || gunhdr->numMatrices <= GEVR_GEX_LHAND_LAST || gunhdr->numMatrices > 64)
    {
        return;
    }
    matrix_4x4_set_identity(&ident);
    gevrGexPoseWalk(gunhdr, &ident, gevrGexRestAnim(def), 0.0f, rest);
    s_gevrGexOffR2 = rest[GEVR_GEX_RHAND_WRIST];
    gevrGexRigidInverse(&rest[GEVR_GEX_LHAND_WRIST], &inv);
    for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        matrix_4x4_multiply(&inv, &rest[j], &s_gevrGexOffChain[j]);
    }
    s_gevrGexOffFrom = gunhdr->RootNode;
    s_gevrGexOffHdr = gunhdr;
    s_gevrGexOffStale = FALSE;
}

/* the empty off hand's n joints (the right hand's on its wrist), its palm where
 * the held magazine's goes; FALSE until a GE-X gun has been posed */
static s32 gevrGexOffHandPose(Mtxf *m, s32 n)
{
    extern s32 gevrStereoReloadHandMatrix(Mtxf *out);   /* bondview2.c */
    extern s32 gevrGexHeldPalm(f32 out[3]);           /* bondview2.c */
    Mtxf goff, mx, a, b, wrist;
    f32 palm[3], at[3], d[3];
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    s32 i, j;

    if (s_gevrGexOffFrom == NULL || n <= GEVR_GEX_LHAND_LAST || !gevrStereoReloadHandMatrix(&goff))
    {
        return FALSE;
    }
    /* the left wrist: the right one on the gun, mirrored into the off hand */
    matrix_4x4_set_identity(&mx);
    mx.m[0][0] = -1.0f;
    matrix_4x4_multiply(&mx, &s_gevrGexOffR2, &a);
    matrix_4x4_multiply(&a, &mx, &b);
    if (VrGexOffRot[0] != 0.0f || VrGexOffRot[1] != 0.0f || VrGexOffRot[2] != 0.0f)
    {
        /* turned about its palm as Gun fit's off hand mode set it (user: the
         * mirrored gun hand's angle did not suit the off hand, the watch arm) */
        struct coord3d angles;
        Mtxf turn, turned;
        f32 pl[3];

        gevrGexMtxPoint(&b, palmLocal, pl);
        for (i = 0; i < 3; i++)
        {
            angles.f[i] = VrGexOffRot[i] * (M_PI_F / 180.0f);
        }
        matrix_4x4_set_rotation_around_xyz(&angles, &turn);
        for (j = 0; j < 3; j++)
        {
            turn.m[3][j] = pl[j] - (pl[0] * turn.m[0][j] + pl[1] * turn.m[1][j] + pl[2] * turn.m[2][j]);
            turn.m[j][3] = 0.0f;
        }
        turn.m[3][3] = 1.0f;
        matrix_4x4_multiply(&turn, &b, &turned);
        b = turned;
    }
    matrix_4x4_multiply(&goff, &b, &wrist);
    for (j = 0; j < n; j++)
    {
        if (j >= GEVR_GEX_LHAND_FIRST && j <= GEVR_GEX_LHAND_LAST)
        {
            matrix_4x4_multiply(&wrist, &s_gevrGexOffChain[j], &m[j]);
        }
        else
        {
            m[j] = wrist;   /* the right hand's joints: its mesh is switched off */
        }
    }
    /* its palm where the held magazine's is */
    if (gevrGexHeldPalm(at))
    {
        gevrGexMtxPoint(&m[GEVR_GEX_LHAND_WRIST], palmLocal, palm);
        for (i = 0; i < 3; i++)
        {
            d[i] = at[i] - palm[i];
        }
        for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
        {
            for (i = 0; i < 3; i++)
            {
                m[j].m[3][i] += d[i];
            }
        }
    }
    return TRUE;
}

/* the clench (gevrGexClenchPart): the off hand's, as PD VR's, and the gun hand's */
extern int VrFistClench;   /* goldeneye-vr.ini FistClench */
float VrFistClenchAmt;
static f32 s_gevrGexClenchGun;

/* once a frame, each toward its grip by 0.35 a 60 Hz frame, PD VR's ease */
static void gevrGexClenchTick(void)
{
    extern _Bool get_button_state(int hand_index, const char *button_name);
    static s32 s_timer = -1;
    f32 *amt[2] = { &VrFistClenchAmt, &s_gevrGexClenchGun };
    s32 h, i, n;

    if (s_timer == g_GlobalTimer)
    {
        return;
    }
    s_timer = g_GlobalTimer;
    n = (s32) (g_GlobalTimerDelta + 0.5f);
    n = n < 1 ? 1 : n > 8 ? 8 : n;
    for (h = 0; h < 2; h++)   /* get_button_state's 0 the off hand, 1 the gun hand */
    {
        const f32 want = VrFistClench && gevrGexArmsOn() && get_button_state(h, "grip") ? 1.0f : 0.0f;

        for (i = 0; i < n; i++)
        {
            *amt[h] += (want - *amt[h]) * 0.35f;
        }
    }
}

/* the empty off hand's fingers by the clench: its rig's rest walked again with
 * the fist in, each finger on m's wrist as the cache puts them (a held
 * magazine's hand is the gun's, gevrGexOffHandConsumed) */
static Mtxf s_gevrGexClenchPose[64];

static void gevrGexOffClench(Mtxf *m, f32 amt)
{
    ModelFileHeader *hdr = s_gevrGexOffHdr;
    const GexWeaponDef *def;
    Mtxf ident, inv, rel;
    s32 j;

    gevrGexClenchTick();
    if (amt <= 0.02f || hdr == NULL || s_gevrGexOffStale || hdr->RootNode != s_gevrGexOffFrom
        || hdr->numMatrices > 64)
    {
        return;
    }
    /* the cache keeps the rig's matrices, not its model: a GoldenEye-only item
     * loaded into the same hand's buffer (not stale, so the off hand does not
     * blink) can put its root at the same address, and has no GE-X rest
     * animation to walk (report 8e53cb27: holding the bug) */
    def = gevrGexForHeader(hdr);
    if (def == NULL)
    {
        return;
    }
    matrix_4x4_set_identity(&ident);
    s_gevrGexClench.first = GEVR_GEX_LHAND_WRIST + 1;
    s_gevrGexClench.last = GEVR_GEX_LHAND_LAST;
    s_gevrGexClench.amt = amt;
    gevrGexPoseWalk(hdr, &ident, gevrGexRestAnim(def), 0.0f, s_gevrGexClenchPose);
    s_gevrGexClench.amt = 0.0f;
    gevrGexRigidInverse(&s_gevrGexClenchPose[GEVR_GEX_LHAND_WRIST], &inv);
    for (j = GEVR_GEX_LHAND_WRIST + 1; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        matrix_4x4_multiply(&inv, &s_gevrGexClenchPose[j], &rel);
        matrix_4x4_multiply(&m[GEVR_GEX_LHAND_WRIST], &rel, &m[j]);
    }
}

/*
 * The gun hand's own fingers by its grip, when there is no empty off hand to
 * copy (gevrGexEmptyGunHand): the off hand holds a gun (user: a pulled gun in
 * the off hand left the empty gun hand open on its grip). As the off hand's
 * clench (gevrGexOffClench), on the right hand's joints of its own rig.
 */
static void gevrGexOwnClenchBy(ModelFileHeader *hdr, const GexWeaponDef *def, Mtxf *rwmtx, f32 amt);

static void gevrGexOwnClench(ModelFileHeader *hdr, const GexWeaponDef *def, Mtxf *rwmtx)
{
    gevrGexClenchTick();
    gevrGexOwnClenchBy(hdr, def, rwmtx, s_gevrGexClenchGun);
}

/* the same closed by amt, 1 a fist (the rifle butt's grip, gevrGexBatPose) */
static void gevrGexOwnClenchBy(ModelFileHeader *hdr, const GexWeaponDef *def, Mtxf *rwmtx, f32 amt)
{
    Mtxf ident, inv, rel;
    s32 j;

    if (amt <= 0.02f || hdr == NULL || def == NULL || hdr->numMatrices < GEVR_GEX_LHAND_FIRST
        || hdr->numMatrices > 64)
    {
        return;
    }
    matrix_4x4_set_identity(&ident);
    s_gevrGexClench.first = GEVR_GEX_RHAND_WRIST + 1;
    s_gevrGexClench.last = GEVR_GEX_LHAND_FIRST - 1;
    s_gevrGexClench.amt = amt;
    gevrGexPoseWalk(hdr, &ident, gevrGexRestAnim(def), 0.0f, s_gevrGexClenchPose);
    s_gevrGexClench.amt = 0.0f;
    gevrGexRigidInverse(&s_gevrGexClenchPose[GEVR_GEX_RHAND_WRIST], &inv);
    for (j = GEVR_GEX_RHAND_WRIST + 1; j < GEVR_GEX_LHAND_FIRST; j++)
    {
        matrix_4x4_multiply(&inv, &s_gevrGexClenchPose[j], &rel);
        matrix_4x4_multiply(&rwmtx[GEVR_GEX_RHAND_WRIST], &rel, &rwmtx[j]);
    }
}

/*
 * The empty gun hand (user: both hands alike): the empty off hand's fingers,
 * its fist by the gun hand's grip, on the gun hand's own wrist, where its
 * fit puts it (user: Gun fit moves it). Each finger takes its left twin's
 * place from the wrist mirrored in x, the skeleton's halves being mirror
 * images (joints 2-16 and 18-32, read from the ROM), so the right hand's own
 * mesh draws it unmirrored. The watch stays on the off arm.
 */
static s32 gevrGexEmptyGunHand(Mtxf *rwmtx)
{
    Mtxf off[GEVR_GEX_LHAND_LAST + 1], inv, rel;
    s32 i, j;

    if (!gevrGexOffHandPose(off, GEVR_GEX_LHAND_LAST + 1))
    {
        return FALSE;   /* no empty off hand to copy (gevrGexOwnClench instead) */
    }
    gevrGexOffClench(off, s_gevrGexClenchGun);
    gevrGexScaledInverse(&off[GEVR_GEX_LHAND_WRIST], &inv);
    for (j = GEVR_GEX_RHAND_WRIST + 1; j < GEVR_GEX_LHAND_FIRST; j++)
    {
        matrix_4x4_multiply(&inv, &off[j + GEVR_GEX_LHAND_FIRST - GEVR_GEX_RHAND_ARM], &rel);
        for (i = 1; i < 4; i++)
        {
            rel.m[0][i] = -rel.m[0][i];   /* mirrored in x: X rel X */
            rel.m[i][0] = -rel.m[i][0];
        }
        matrix_4x4_multiply(&rwmtx[GEVR_GEX_RHAND_WRIST], &rel, &rwmtx[j]);
    }
    return TRUE;
}

/*
 * Taking a magazine, the off hand's arm stays where the empty hand's was
 * (user: the hand may snap round it, the arm should not jump): the hand
 * holding it moves so its wrist is the empty hand's, and its forearm is
 * the empty hand's. Pistols also keep that wrist's tracked orientation.
 */
static Mtxf s_gevrGexOffEmpty[GEVR_GEX_LHAND_LAST + 1];

/* Some reloads (PP7, AR33) hold the magazine with the wrist turned backwards.
 * Keep its finger curl on the tracked wrist, and put the magazine's top
 * at that grip without changing the magazine's insertion orientation. */
static void gevrGexPistolMagGrip(ModelFileHeader *hdr, Mtxf *rwmtx, const Mtxf *empty)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    Mtxf held[64], ident, inverse, relative;
    f32 top[3], local[3], wanted[3], current[3];
    s32 i, j;

    matrix_4x4_set_identity(&ident);
    gevrGexPoseWalk(hdr, &ident, gevrGexHoldAnim(def), def->holdFrame, held);
    gevrGexRigidInverse(&held[GEVR_GEX_LHAND_WRIST], &inverse);
    gevrGexMtxPoint(&held[def->gripMatrix ? def->gripMatrix : def->heldMatrix],
        def->gripMatrix ? def->magTop : def->heldTop, top);
    gevrGexMtxPoint(&inverse, top, local);
    gevrGexMtxPoint(&empty[GEVR_GEX_LHAND_WRIST], local, wanted);
    gevrGexMtxPoint(&rwmtx[def->heldMatrix], def->heldTop, current);

    rwmtx[GEVR_GEX_LHAND_ARM] = empty[GEVR_GEX_LHAND_ARM];
    for (j = GEVR_GEX_LHAND_WRIST; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        matrix_4x4_multiply(&inverse, &held[j], &relative);
        matrix_4x4_multiply((Mtxf *) &empty[GEVR_GEX_LHAND_WRIST], &relative, &rwmtx[j]);
    }
    for (i = 0; i < 3; i++)
    {
        rwmtx[def->heldMatrix].m[3][i] += wanted[i] - current[i];
    }
}

static s32 gevrGexOffSteady(ModelFileHeader *hdr, Mtxf *rwmtx)
{
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    f32 d[3];
    s32 i, j;

    gevrGexOffCache(hdr);
    if (!gevrGexOffHandPose(s_gevrGexOffEmpty, GEVR_GEX_LHAND_LAST + 1))
    {
        return FALSE;
    }
    if (def->compact || def->trackedMagWrist)
    {
        gevrGexPistolMagGrip(hdr, rwmtx, s_gevrGexOffEmpty);
        return TRUE;
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = s_gevrGexOffEmpty[GEVR_GEX_LHAND_WRIST].m[3][i] - rwmtx[GEVR_GEX_LHAND_WRIST].m[3][i];
    }
    for (j = GEVR_GEX_LHAND_FIRST; j <= def->heldMatrix; j++)
    {
        if (j <= GEVR_GEX_LHAND_LAST || j == def->heldMatrix)
        {
            for (i = 0; i < 3; i++)
            {
                rwmtx[j].m[3][i] += d[i];
            }
        }
    }
    rwmtx[GEVR_GEX_LHAND_ARM] = s_gevrGexOffEmpty[GEVR_GEX_LHAND_ARM];
    return TRUE;
}

/* Every support joint stays in the resting gun frame through firing. */
static void gevrGexSupportPose(ModelFileHeader *hdr, Mtxf *rwmtx)
{
    /* Rotation is per model family, in the gun frame. */
    const GexWeaponDef *def = gevrGexForHeader(hdr);
    const f32 palmLocal[3] = {0,0,GEVR_GEX_PALM_Z};
    Mtxf *rest = s_gevrGexRestPose;
    Mtxf mirror, a, b, inverse, relative, wrist, rotation, rotated;
    struct coord3d angles;
    f32 palm[3];
    s32 i,j;
    gevrGexOffCache(hdr);
    matrix_4x4_set_identity(&mirror);
    mirror.m[0][0] = -1.0f;
    matrix_4x4_multiply(&mirror, &rest[GEVR_GEX_RHAND_WRIST], &a);
    matrix_4x4_multiply(&a, &mirror, &b);
    if (!def->compact) b = rest[GEVR_GEX_LHAND_WRIST];
    gevrGexRigidInverse(&rest[def->gunMatrix], &inverse);
    matrix_4x4_multiply(&inverse, &b, &relative);
    for (i = 0; i < 3; i++) angles.f[i] = gevrGexSupportRotFit(def->item)[i] * (M_PI / 180.0f);
    matrix_4x4_set_rotation_around_xyz(&angles, &rotation);
    matrix_4x4_multiply(&rotation, &relative, &rotated);
    matrix_4x4_multiply(&rwmtx[def->gunMatrix], &rotated, &wrist);
    gevrGexMtxPoint(&wrist, palmLocal, palm);
    for (j=GEVR_GEX_LHAND_FIRST; j<=GEVR_GEX_LHAND_LAST; j++)
    {
        matrix_4x4_multiply(&wrist, &s_gevrGexOffChain[j], &rwmtx[j]);
        for (i=0;i<3;i++) rwmtx[j].m[3][i] += s_gevrGexForeAt[i]-palm[i];
    }
}

/* Mesh-only fit, in off-controller cm. Its adjusted top is also the physical
 * seating point, and the same matrix is cached for a dropped magazine. */
static void gevrGexHeldMagFitTo(const GexWeaponDef *def, Mtxf *mag)
{
    extern s32 gevrStereoReloadHandMatrix(Mtxf *out);
    const f32 *fit = gevrGexHeldMagFit(def->item);
    Mtxf off;
    s32 i;
    if (!gevrStereoReloadHandMatrix(&off)) return;
    for (i = 0; i < 3; i++)
    {
        mag->m[3][i] += (-fit[0] * off.m[0][i] + fit[1] * off.m[1][i] - fit[2] * off.m[2][i]) / 0.085f;
    }
}

/* Installed-magazine fitting changes only the visible mesh. The well helper
 * removes this visual delta so existing insertion-target calibration stays put. */
static void gevrGexInstalledMagFitTo(const GexWeaponDef *def, Mtxf *mag, const Mtxf *gun)
{
    const f32 *fit = gevrGexInstalledMagFit(def->item);
    s32 i;
    for (i=0; i<3; i++)
        mag->m[3][i] += (-fit[0]*gun->m[0][i]+fit[1]*gun->m[1][i]-fit[2]*gun->m[2][i])/0.085f;
}

static s32 gevrGexInstalledMagazineFitting(void)
{
    extern int gevrInstalledMagFitting, gevrGunFitActive;
    extern s32 g_gevrStereo;
    const s32 hand = gevrReloadSupportGun();   /* the gun the hands reload, either hand (input.c) */
    return g_gevrStereo && gevrGunFitActive == 1 && gevrInstalledMagFitting && gevrGexHeld(hand) && gevrGexHasMagazine(gevrGexWeaponForHand(hand));
}

/* Fitting gets a visual magazine even when physical reload is disabled.
 * This changes rendering only; inventory and the reload state stay live. */
static s32 gevrGexMagazineFitting(void)
{
    extern int gevrHeldMagFitting, gevrWellFitting, gevrGunFitActive;
    extern s32 g_gevrStereo;
    const s32 hand = gevrReloadSupportGun();   /* the gun the hands reload, either hand (input.c) */
    return g_gevrStereo && gevrGunFitActive == 1 && (gevrHeldMagFitting || gevrWellFitting) && gevrGexHeld(hand) && gevrGexHasAmmo(gevrGexWeaponForHand(hand));
}

static s32 gevrGexOffHandConsumed(s32 mag, s32 *drawn)
{
    if (mag == GEVR_GEXMAG_GRIPPED || mag == GEVR_GEXMAG_INHAND || gevrGexMagazineFitting())
    {
        *drawn = TRUE; /* its mesh was already rendered with the gun's hands */
        return TRUE;
    }
    return FALSE;
}

Gfx *gevrGexDrawWatch(Gfx *gdl, ModelRenderData *templ, GUNHAND hand)
{
    extern Gfx *gevrRenderGexWatch(Gfx *gdl, ModelRenderData *templ, const f32 pos[3], const f32 x[3],
                                   const f32 y[3]);   /* bondview2.c */

    if ((hand == GUNRIGHT || hand == GUNLEFT) && s_gevrGexWatch[hand].on)
    {
        gdl = gevrRenderGexWatch(gdl, templ, s_gevrGexWatch[hand].pos, s_gevrGexWatch[hand].x, s_gevrGexWatch[hand].y);
    }
    return gdl;
}

/*
 * gunfire.c, with the gun's hands: a GoldenEye prop as the held payload of a
 * rig that has none (the grenade launcher's round), on the held matrix the
 * hand holds, scaled into the gun's units. Its matrices are this draw's own,
 * turned to the view's fixed point after it, as the launcher's rocket is.
 */
extern struct ItemModelFileRecord *PitemZ_entries;
static Model s_gevrGexPayloadModel;
static u32 s_gevrGexPayloadRw[64];

Gfx *gevrGexDrawPayload(Gfx *gdl, ModelRenderData *templ, GUNHAND hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    Mtxf *held;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || def == NULL || def->payloadProp <= 0 || !s_gevrGexPayloadOn[hand])
    {
        return gdl;
    }
    held = (Mtxf *) g_CurrentPlayer->hands[hand].weaponModel.render_pos;
    if (held == NULL || g_CurrentPlayer->copy_of_body_obj_header[hand].numMatrices <= def->heldMatrix)
    {
        return gdl;
    }
    return gevrGexDrawProp(gdl, templ, def, &held[def->heldMatrix]);
}

/* the payload's GoldenEye prop on the held joint's matrix held, at payloadScale
 * (in the hand, gevrGexDrawPayload; at the belt, gevrGexDrawPayloadGuide) */
static Gfx *gevrGexDrawProp(Gfx *gdl, ModelRenderData *templ, const GexWeaponDef *def, const Mtxf *held)
{
    ModelFileHeader *ph = PitemZ_entries[def->payloadProp].header;
    ModelRenderData renderdata;
    Mtxf *m, scale;
    s32 i, n;

    if (ph == NULL || ph->RootNode == NULL || ph->numMatrices <= 0
        || ph->numRecords > (s32) (sizeof(s_gevrGexPayloadRw) / sizeof(s_gevrGexPayloadRw[0])))
    {
        return gdl;
    }
    n = ph->numMatrices;
    m = (Mtxf *) dynAllocate(n * (s32) sizeof(Mtxf));
    matrix_4x4_set_identity(&scale);
    scale.m[0][0] = scale.m[1][1] = scale.m[2][2] = def->payloadScale;
    matrix_4x4_multiply((Mtxf *) held, &scale, &m[0]);
    for (i = 1; i < n; i++)
    {
        m[i] = m[0];
    }
    if (s_gevrGexPayloadModel.obj != ph)
    {
        modelInit(&s_gevrGexPayloadModel, ph, s_gevrGexPayloadRw);
    }
    s_gevrGexPayloadModel.render_pos = (RenderPosView *) m;
    modelUpdateRelationsQuick(&s_gevrGexPayloadModel, ph->RootNode);
    renderdata = *templ;
    renderdata.gdl = gdl;
    subdraw(&renderdata, &s_gevrGexPayloadModel);
    bondviewTransformManyPosToViewMatrix(s_gevrGexPayloadModel.render_pos, n);
    return renderdata.gdl;
}

/*
 * The rifle butt as a bat (bondview2.c gevrStereoClubBat; user, test.21: "it
 * still thinks arm and grip positions are like regular shooting"). The rifle
 * starts as the sniper is held to shoot (gunfire.c drops GoldenEye's
 * butt-first turn for it), so the hand is where it always is on the
 * controller. Then only the rifle's joints turn, about the palm: its barrel
 * runs down through the fist, held GEVR_GEX_BAT_HANDLE behind the muzzle
 * (anywhere along it with Gun fit, gevrGexBatHandle), the
 * butt up out of the thumb side, the scope away from the player, as a bat is
 * held. The other hand takes it below (bondview2.c gevrTwoHandBarrel) and
 * is drawn as itself, on its own controller.
 *
 * With both hands the off hand is the planted one (user, test.30: "the off
 * hand be the planted one and the primary hand be the one that can slide up
 * and down"): it holds the rifle's end, GEVR_GEX_BAT_OFF up from the muzzle,
 * and the rifle slides through the gun hand to keep it there - hands together
 * at the end swing it as a bat, the gun hand sliding down from its one-hand
 * hold to the off hand swings it as a sledgehammer. The one-hand hold is the
 * top of that slide, so letting go leaves the rifle where it was.
 */
#define GEVR_GEX_BAT_HANDLE 130.0f    /* model units (0.085 cm each): about 11 cm */
#define GEVR_GEX_BAT_LENGTH 1092.0f   /* muzzle to butt, GsniperrifleZ's 93 cm */
#define GEVR_GEX_BAT_OFF 59.0f        /* the off hand's palm on the end, up from the muzzle: 5 cm, the fist over it */
#define GEVR_GEX_BAT_GAP 106.0f       /* the gun hand no nearer the off hand than a fist's width, 9 cm */
static f32 s_gevrGexBatEnd[2][3];         /* the butt as drawn, per hand: the swing's end (bondview2.c) */
static s32 s_gevrGexBatAt[2];             /* g_GlobalTimer when drawn, 0 never */
/* the rifle's axis as drawn, per hand: a point on it (the fist's), its way to the
 * butt, how far it runs below and above that point, and one model unit (camera space) */
static f32 s_gevrGexBatLine[2][15];
/* and the rifle's own axes as drawn ([9] its left, [12] its forward; [3] is its back):
 * the off hand on it keeps its turn to them (gevrGexDrawOffHand) */
s32 gevrStereoBatOffHand(s32 hand, f32 opos[3], f32 *amt);   /* bondview2.c: both hands on the bat */

/*
 * Where the fist holds the bat, model units up from the muzzle: Gun fit's bat
 * (gevr_gexweapon.c gevrGexBatFit, user: "move the primary hand towards the
 * butt as the grip position") moves the rifle up or down through the fist,
 * anywhere from the muzzle to the butt.
 */
/* the rifle on the fist as Gun fit has it: GoldenEye X's rig, or Bean's rifle or
 * GoldenEye's own in a PP7's hand (gevrBeanBatPose, below; goldeneye-vr.ini
 * BeanBat, Bat) */
float *gevrBatFit(void)
{
    return VrGexGuns ? gevrGexBatFit() : VrGexBatFit[gevrBeanIsEnabled() ? 5 : 6];
}

static f32 gevrGexBatHandle(void)
{
    f32 handle = GEVR_GEX_BAT_HANDLE - gevrBatFit()[1] / 0.085f;

    if (!(handle > 0.0f)) handle = 0.0f;   /* NaN too */
    if (handle > GEVR_GEX_BAT_LENGTH) handle = GEVR_GEX_BAT_LENGTH;
    return handle;
}

/* bondview2.c gevrTwoHandBarrel: how far below the gun hand's one-hand hold the
 * off hand can take the bat, real cm - a fist's width to the rifle's end */
void gevrGexBatReachCm(f32 *nearest, f32 *farthest)
{
    const f32 handle = gevrGexBatHandle();

    *nearest = GEVR_GEX_BAT_GAP * 0.085f;
    *farthest = (handle - GEVR_GEX_BAT_OFF > GEVR_GEX_BAT_GAP ? handle - GEVR_GEX_BAT_OFF : GEVR_GEX_BAT_GAP) * 0.085f;
}

static void gevrGexBatPose(ModelFileHeader *hdr, const GexWeaponDef *def, Mtxf *rwmtx, s32 hand)
{
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    const s32 n = hdr->numMatrices;
    f32 handle = gevrGexBatHandle();
    const f32 *fit = gevrGexBatFit();
    Mtxf gun;
    f32 ex[3], ey[3], ez[3], palm[3], muzzle[3], h[3], opos[3], len, unit, reach, amt;
    s32 i, j, r;

    if (n > 64 || n <= def->gunMatrix || n <= GEVR_GEX_RHAND_WRIST || (hand != GUNRIGHT && hand != GUNLEFT))
    {
        return;
    }
    gun = rwmtx[def->gunMatrix];   /* after the check: a mismatched def must not read past the list */
    for (i = 0; i < 3; i++)
    {
        ex[i] = gun.m[0][i];
        ey[i] = gun.m[1][i];
        ez[i] = gun.m[2][i];
    }
    unit = sqrtf(ez[0] * ez[0] + ez[1] * ez[1] + ez[2] * ez[2]);   /* one model unit, drawn */
    if (unit < 1e-9f)
    {
        return;
    }
    len = sqrtf(ex[0] * ex[0] + ex[1] * ex[1] + ex[2] * ex[2]);
    for (i = 0; i < 3; i++) ex[i] = len > 1e-9f ? ex[i] / len : 0.0f;
    len = sqrtf(ey[0] * ey[0] + ey[1] * ey[1] + ey[2] * ey[2]);
    for (i = 0; i < 3; i++) ey[i] = len > 1e-9f ? ey[i] / len : 0.0f;
    for (i = 0; i < 3; i++) ez[i] /= unit;
    gevrGexMtxPoint(&rwmtx[GEVR_GEX_RHAND_WRIST], palmLocal, palm);
    /* the muzzle: its flash's joint when the rig has one (the converter's last), else the def's */
    if (hdr->Switches != NULL && hdr->numSwitches > 1 && hdr->Switches[1] != NULL)
    {
        for (i = 0; i < 3; i++) muzzle[i] = rwmtx[n - 1].m[3][i];
    }
    else
    {
        gevrGexMtxPoint(&gun, def->muzzle, muzzle);
    }
    for (i = 0; i < 3; i++)
    {
        /* the bat's fit across the fist, cm right and back (gevrGexHandFitAt's axes) */
        palm[i] += (-fit[0] * ex[i] - fit[2] * ez[i]) * unit / 0.085f;
    }
    if (gevrStereoBatOffHand(hand, opos, &amt))
    {
        /* both hands: the rifle's end in the off hand, the gun hand where it is along
         * the rifle above it (ey is the bat's way to the butt), eased in with the hold */
        f32 held = GEVR_GEX_BAT_OFF + ((palm[0] - opos[0]) * ey[0] + (palm[1] - opos[1]) * ey[1]
                                      + (palm[2] - opos[2]) * ey[2]) / unit;
        const f32 top = handle > GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP ? handle : GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP;

        if (!(held > GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP)) held = GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP;   /* NaN too */
        if (held > top) held = top;
        if (amt > 1.0f) amt = 1.0f;
        handle += (held - handle) * amt;
    }
    for (i = 0; i < 3; i++)
    {
        h[i] = muzzle[i] - ez[i] * handle * unit;
    }
    /* the rifle's joints, the gun's and after: about the gun's own left, its
     * forward to its down and its up to its forward, the handle onto the palm */
    for (j = def->gunMatrix; j < n; j++)
    {
        for (r = 0; r < 4; r++)
        {
            f32 v[3], a, b, c;

            for (i = 0; i < 3; i++) v[i] = r == 3 ? rwmtx[j].m[3][i] - h[i] : rwmtx[j].m[r][i];
            a = v[0] * ex[0] + v[1] * ex[1] + v[2] * ex[2];
            b = v[0] * ey[0] + v[1] * ey[1] + v[2] * ey[2];
            c = v[0] * ez[0] + v[1] * ez[1] + v[2] * ez[2];
            for (i = 0; i < 3; i++)
            {
                const f32 w = a * ex[i] + b * ez[i] - c * ey[i];

                rwmtx[j].m[r][i] = r == 3 ? palm[i] + w : w;
            }
        }
    }
    /* the swing's end: the butt, up from the palm along the old barrel's back, now
     * the gun's up - or the muzzle below, held nearer the butt than the muzzle */
    reach = GEVR_GEX_BAT_LENGTH - handle >= handle ? GEVR_GEX_BAT_LENGTH - handle : -handle;
    for (i = 0; i < 3; i++)
    {
        s_gevrGexBatEnd[hand][i] = palm[i] + ey[i] * reach * unit;
        s_gevrGexBatLine[hand][i] = palm[i];
        s_gevrGexBatLine[hand][3 + i] = ey[i];
    }
    s_gevrGexBatLine[hand][6] = handle * unit;
    s_gevrGexBatLine[hand][7] = (GEVR_GEX_BAT_LENGTH - handle) * unit;
    s_gevrGexBatLine[hand][8] = unit;
    for (i = 0; i < 3; i++)
    {
        /* the posed rifle: model x is ex, model y is ez, model z is -ey */
        s_gevrGexBatLine[hand][9 + i] = ex[i];
        s_gevrGexBatLine[hand][12 + i] = ez[i];
    }
    s_gevrGexBatAt[hand] = g_GlobalTimer ? g_GlobalTimer : 1;
}

/* bondview2.c gevrHandChopTick: the bat's butt as last drawn (camera space), within a few ticks */
s32 gevrGexBatEnd(s32 hand, f32 out[3])
{
    if ((hand != GUNRIGHT && hand != GUNLEFT) || s_gevrGexBatAt[hand] == 0
        || (u32) (g_GlobalTimer - s_gevrGexBatAt[hand]) > 4u)
    {
        return FALSE;
    }
    out[0] = s_gevrGexBatEnd[hand][0];
    out[1] = s_gevrGexBatEnd[hand][1];
    out[2] = s_gevrGexBatEnd[hand][2];
    return TRUE;
}

/*
 * bondview2.c gevrTwoHandBarrel and the off hand below: the rifle's axis as
 * last drawn (camera space), within a few ticks - a point on it at the fist,
 * its unit way toward the butt, and its length below and above that point.
 * The other hand takes the rifle on it (user: it did not attach to the gun).
 */
s32 gevrGexBatLine(s32 hand, f32 at[3], f32 dir[3], f32 *below, f32 *above)
{
    s32 i;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || s_gevrGexBatAt[hand] == 0
        || (u32) (g_GlobalTimer - s_gevrGexBatAt[hand]) > 4u)
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        at[i] = s_gevrGexBatLine[hand][i];
        dir[i] = s_gevrGexBatLine[hand][3 + i];
    }
    *below = s_gevrGexBatLine[hand][6];
    *above = s_gevrGexBatLine[hand][7];
    return TRUE;
}

/* bondview2.c gevrBatOffHandPin: the bat as last drawn (camera space), within a
 * few ticks - the point on it at the fist, its right, its way to the butt and its up */
s32 gevrGexBatFrame(s32 hand, f32 at[3], f32 ex[3], f32 ey[3], f32 ez[3])
{
    s32 i;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || s_gevrGexBatAt[hand] == 0
        || (u32) (g_GlobalTimer - s_gevrGexBatAt[hand]) > 4u)
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        at[i] = s_gevrGexBatLine[hand][i];
        ey[i] = s_gevrGexBatLine[hand][3 + i];
        ex[i] = s_gevrGexBatLine[hand][9 + i];
        ez[i] = s_gevrGexBatLine[hand][12 + i];
    }
    return TRUE;
}

/*
 * Bean's sniper rifle as the bat (owner, 2026-11-21: "we can use the bean
 * pistol grip hand for the right hand with bean sniper ... and then be able to
 * grab it with our left off-hand too which would be the same gex logic and it
 * switches to bat swing mode"). The release's rifle is one rigid mesh with no
 * hand on it, so the hand is the PP7's glove, drawn where the hand holds a PP7
 * (gunfire.c gevrBeanBatDrawHand), and the rifle is turned into it: its barrel
 * down the pistol grip's line through the fist, the butt up out of the thumb
 * side, the scope ahead. The numbers are the cartridge's models', which the
 * release's are fitted to: the PP7's grip runs from 0 -63 18 up to 0 27 33
 * (GwppkZ, the middle of the fingers at -25), the rifle's bore is at 0 53.25
 * and its muzzle at 804, 1092 from the butt, as GoldenEye X's (GsniperrifleZ).
 * The slide between two hands, the swing's end and the line the other hand
 * takes are GoldenEye X's (gevrGexBatPose): one set of records for both.
 *
 * rifle: the rifle's gun matrix (bondview2.c gevrStereoGunMatrix's form: rows
 * 0.85 cm, the model drawn a tenth of them), replaced. FALSE with no
 * controller: the rifle stays as it was.
 */
#define GEVR_BEAN_BAT_BORE_Y 53.25f
#define GEVR_BEAN_BAT_MUZZLE_Z 804.0f
#define GEVR_BEAN_BAT_GRIP_Y 0.986f    /* up the PP7's grip, in its own up and forward */
#define GEVR_BEAN_BAT_GRIP_Z 0.164f
static const f32 s_gevrBeanBatPalm[3] = { 0.0f, -25.0f, 24.0f };
static Mtxf s_gevrBeanBatHand[2];      /* the PP7's gun matrix the glove is drawn by */

/*
 * Both hands on it, the bat is a stick held in two hands (owner, 2026-11-22,
 * headset): the line between the two controllers sets where it points. As it
 * takes hold, where it lies is kept in that line's frame (the line, and the
 * fist's forward square to it for the roll), so taking hold moves nothing;
 * from then it turns as that frame does. A push of one hand past the other
 * turns a short line a lot and a long one little: hands together the wrists
 * break it ("they should be easier to break the wrists when my hands are
 * together"), hands apart it stays stiff until they slide together again.
 * The controllers, not the grip points: those sit off the controllers and
 * came within 2 cm of each other with the fists stacked, where their line was
 * noise; the controllers stay 10-13 cm apart. Before this the wrists' turn
 * steered it with the fists together, which the controllers stacked on a bat
 * can hardly make ("you can't break the wrist to complete the swing. It
 * swings kind of like a stiff axe"), and the line only with them apart -
 * the wrong way round. It turns about the fist, the glove with it; the off
 * hand is stuck to it as it took hold (bondview2.c gevrBatOffHandPin).
 *
 * That line at every distance still swung wrong (owner, 2026-11-22): with the
 * fists stacked a wrist break hardly moves it, and between game frames the
 * headset moves the rifle with the gun controller alone (gunfire.c's hand
 * tags), which the line then pulls back each frame. So by default
 * (VrBatTwoHand 0) it is GoldenEye X's (bondview2.c gevrTwoHandBatAim): the
 * controllers stacked (under GEVR_BEAN_BAT_WRIST_CM) the gun wrist alone
 * swings it, as with one hand - a wrist break swings it all the way - and
 * spread past GEVR_BEAN_BAT_SPREAD_CM the hands' line has it, stiff until they
 * slide together again, with both kept in step so neither takes over with a
 * jump. VrBatTwoHand 1 is the line at every distance, as above, to compare
 * (Gun fit, both hands on the bat: Y).
 */
#define GEVR_BEAN_BAT_WRIST_CM 14.0f    /* the controllers nearer: the gun wrist swings it */
#define GEVR_BEAN_BAT_SPREAD_CM 20.0f   /* farther: the hands' line */
extern int VrBatTwoHand;                /* vr_settings_defaults.c: 0 the wrist together, the line apart; 1 the line */
#define GEVR_BEAN_BAT_LINE_MIN_CM 4.0f   /* nearer, the controllers' line means nothing: it keeps the last */
#define GEVR_BEAN_BAT_SPREAD 0.5f        /* spread hands: the fist slides up to half the rifle from its end */
extern s32 gevrStereoBatBetween(s32 hand, f32 between[3], f32 *apartCm);   /* bondview2.c: the gun controller from the off one */
extern unsigned gevrVrGripSnapshotId(void);                                 /* vr_input.cpp */
static f32 s_gevrBeanBatGrip[2][2][3];       /* [0] the bat's way to the butt in the line's frame, [1] the last way, in the fist's */
static f32 s_gevrBeanBatGripBase[2][2][3];   /* the same as this controller snapshot began: every draw of it agrees */
static unsigned s_gevrBeanBatGripSnap[2];
static s32 s_gevrBeanBatGripAt[2];           /* g_GlobalTimer when last held, 0 never: a lapse is a new hold */

/* v in the unit axes a, b, c, and back out of them */
static void gevrBeanBatIn(const f32 v[3], const f32 a[3], const f32 b[3], const f32 c[3], f32 out[3])
{
    out[0] = v[0] * a[0] + v[1] * a[1] + v[2] * a[2];
    out[1] = v[0] * b[0] + v[1] * b[1] + v[2] * b[2];
    out[2] = v[0] * c[0] + v[1] * c[1] + v[2] * c[2];
}

static void gevrBeanBatOut(const f32 g[3], const f32 a[3], const f32 b[3], const f32 c[3], f32 out[3])
{
    s32 i;

    for (i = 0; i < 3; i++)
    {
        out[i] = g[0] * a[i] + g[1] * b[i] + g[2] * c[i];
    }
}

static s32 gevrBeanBatUnit(f32 v[3])
{
    const f32 len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (!(len > 1e-6f))
    {
        return FALSE;
    }
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
    return TRUE;
}

/* the controllers' line's frame: along it, the fist's forward (else right) square
 * to it, and the third; FALSE when the line is too short to mean anything */
static s32 gevrBeanBatLineFrame(const f32 between[3], f32 apart, const f32 fwd[3], const f32 right[3],
                                f32 e1[3], f32 e2[3], f32 e3[3])
{
    f32 along;
    s32 i;

    if (!(apart >= GEVR_BEAN_BAT_LINE_MIN_CM))
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        e1[i] = between[i];
    }
    if (!gevrBeanBatUnit(e1))
    {
        return FALSE;
    }
    along = fwd[0] * e1[0] + fwd[1] * e1[1] + fwd[2] * e1[2];
    for (i = 0; i < 3; i++)
    {
        e2[i] = fwd[i] - along * e1[i];
    }
    if (!gevrBeanBatUnit(e2))
    {
        along = right[0] * e1[0] + right[1] * e1[1] + right[2] * e1[2];
        for (i = 0; i < 3; i++)
        {
            e2[i] = right[i] - along * e1[i];
        }
        if (!gevrBeanBatUnit(e2))
        {
            return FALSE;
        }
    }
    e3[0] = e1[1] * e2[2] - e1[2] * e2[1];
    e3[1] = e1[2] * e2[0] - e1[0] * e2[2];
    e3[2] = e1[0] * e2[1] - e1[1] * e2[0];
    return TRUE;
}

/* v turned about the unit axis k by the angle whose sine and cosine are s and c (Rodrigues) */
static void gevrBeanBatTurn(const f32 k[3], f32 s, f32 c, f32 v[3])
{
    const f32 kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    f32 kx[3];
    s32 i;

    kx[0] = k[1] * v[2] - k[2] * v[1];
    kx[1] = k[2] * v[0] - k[0] * v[2];
    kx[2] = k[0] * v[1] - k[1] * v[0];
    for (i = 0; i < 3; i++)
    {
        v[i] = v[i] * c + kx[i] * s + k[i] * kv * (1.0f - c);
    }
}

s32 gevrBeanBatPose(s32 hand, Mtxf *rifle)
{
    extern s32 gevrStereoGunMatrixFit(s32 handnum, const f32 off[3], Mtxf *out);   /* bondview2.c */
    extern float VrBeanGunOff[3];
    extern float VrGunOffX, VrGunOffY, VrGunOffZ;
    /* the PP7's own fit in this model set: the hand is where it holds one */
    const s32 look = gevrBeanIsEnabled() ? 2 : 0;
    const f32 plain[3] = { VrGunOffX, VrGunOffY, VrGunOffZ };
    const f32 *own = gevrGunOffOwnOf(look, ITEM_WPPK);
    const f32 *fit = gevrBatFit();
    f32 handle = gevrGexBatHandle();
    Mtxf held;
    f32 ex[3], up[3], fwd[3], ey[3], ez[3], palm[3], opos[3], between[3], row, unit, len, reach, amt, apart;
    s32 i;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || !gevrStereoGunMatrixFit(hand, own != NULL ? own : look == 2 ? VrBeanGunOff : plain, &held))
    {
        return FALSE;
    }
    row = sqrtf(held.m[2][0] * held.m[2][0] + held.m[2][1] * held.m[2][1] + held.m[2][2] * held.m[2][2]);
    unit = row * 0.1f;   /* one model unit, drawn */
    if (unit < 1e-9f)
    {
        return FALSE;
    }
    len = sqrtf(held.m[0][0] * held.m[0][0] + held.m[0][1] * held.m[0][1] + held.m[0][2] * held.m[0][2]);
    for (i = 0; i < 3; i++)
    {
        ex[i] = len > 1e-9f ? held.m[0][i] / len : 0.0f;
        fwd[i] = held.m[2][i] / row;
    }
    len = sqrtf(held.m[1][0] * held.m[1][0] + held.m[1][1] * held.m[1][1] + held.m[1][2] * held.m[1][2]);
    for (i = 0; i < 3; i++)
    {
        up[i] = len > 1e-9f ? held.m[1][i] / len : 0.0f;
    }
    for (i = 0; i < 3; i++)
    {
        ey[i] = GEVR_BEAN_BAT_GRIP_Y * up[i] + GEVR_BEAN_BAT_GRIP_Z * fwd[i];    /* the bat's way to the butt */
        ez[i] = -GEVR_BEAN_BAT_GRIP_Z * up[i] + GEVR_BEAN_BAT_GRIP_Y * fwd[i];   /* the rifle's up: ahead of the fist */
        palm[i] = held.m[3][i] + (s_gevrBeanBatPalm[0] * ex[i] + s_gevrBeanBatPalm[1] * up[i] + s_gevrBeanBatPalm[2] * fwd[i]) * unit;
        /* the bat's fit across the fist, cm right and back, as GoldenEye X's */
        palm[i] += (-fit[0] * ex[i] - fit[2] * ez[i]) * unit / 0.085f;
    }
    if (gevrStereoBatOffHand(hand, opos, &amt) && gevrStereoBatBetween(hand, between, &apart))
    {
        /* both hands: where the controllers' line has it (above), its end in the off hand
         * and the gun hand where it is along it */
        f32 (*grip)[3] = s_gevrBeanBatGrip[hand];
        f32 (*base)[3] = s_gevrBeanBatGripBase[hand];
        f32 d[3], t[3], k[3], e1[3], e2[3], e3[3], s, c, len2, at, top;
        const s32 line = gevrBeanBatLineFrame(between, apart, fwd, ex, e1, e2, e3);
        s32 j;

        if (amt > 1.0f) amt = 1.0f;
        if (s_gevrBeanBatGripAt[hand] == 0 || (u32) (g_GlobalTimer - s_gevrBeanBatGripAt[hand]) > 4u)
        {
            /* a new hold: the bat where the fist has it, in the line's frame and the fist's */
            if (line)
            {
                gevrBeanBatIn(ey, e1, e2, e3, grip[0]);
            }
            else
            {
                grip[0][0] = 1.0f;   /* no line yet: along it, once there is one */
                grip[0][1] = grip[0][2] = 0.0f;
            }
            gevrBeanBatIn(ey, ex, up, fwd, grip[1]);
            s_gevrBeanBatGripSnap[hand] = gevrVrGripSnapshotId() - 1u;
        }
        s_gevrBeanBatGripAt[hand] = g_GlobalTimer ? g_GlobalTimer : 1;
        if (s_gevrBeanBatGripSnap[hand] != gevrVrGripSnapshotId())
        {
            s_gevrBeanBatGripSnap[hand] = gevrVrGripSnapshotId();
            for (j = 0; j < 2; j++)
            {
                for (i = 0; i < 3; i++)
                {
                    base[j][i] = grip[j][i];
                }
            }
        }
        {
            /* how much the hands' line has it: all of it (VrBatTwoHand 1), or none with the
             * controllers stacked and all spread (0); the gun wrist the rest */
            f32 w = VrBatTwoHand ? 1.0f : (apart - GEVR_BEAN_BAT_WRIST_CM) / (GEVR_BEAN_BAT_SPREAD_CM - GEVR_BEAN_BAT_WRIST_CM);
            f32 lineWay[3];

            if (!(w > 0.0f)) w = 0.0f;   /* NaN too */
            if (w > 1.0f) w = 1.0f;
            if (!line) w = 0.0f;         /* hands too near for a line: where it last was on the fist */
            gevrBeanBatOut(base[1], ex, up, fwd, t);
            if (w > 0.0f)
            {
                gevrBeanBatOut(base[0], e1, e2, e3, lineWay);
                for (i = 0; i < 3; i++)
                {
                    t[i] += (lineWay[i] - t[i]) * w;
                }
            }
            if (!gevrBeanBatUnit(t))
            {
                for (i = 0; i < 3; i++)
                {
                    t[i] = ey[i];
                }
            }
            /* both kept in step, so the one taking over starts where the other left it */
            gevrBeanBatIn(t, ex, up, fwd, grip[1]);
            if (line)
            {
                gevrBeanBatIn(t, e1, e2, e3, grip[0]);
            }
        }
        static s32 lastBatLog = -1;
        if (g_GlobalTimer / 120 != lastBatLog)   /* every two seconds, however many ticks a frame takes */
        {
            lastBatLog = g_GlobalTimer / 120;
            /* for tuning in the headset */
            sysLogPrintf(LOG_NOTE, "bat: controllers %.1f cm apart, %.0f degrees off the fist's own line, held %.2f",
                         apart, acosf(fminf(1.0f, fmaxf(-1.0f, t[0] * ey[0] + t[1] * ey[1] + t[2] * ey[2]))) * 57.29578f, amt);
        }
        /* eased in from the fist's own line */
        for (i = 0; i < 3; i++)
        {
            t[i] = ey[i] + (t[i] - ey[i]) * amt;
        }
        len2 = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        k[0] = ey[1] * t[2] - ey[2] * t[1];
        k[1] = ey[2] * t[0] - ey[0] * t[2];
        k[2] = ey[0] * t[1] - ey[1] * t[0];
        s = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]);
        if (len2 > 1e-6f && s > 1e-6f * len2)
        {
            c = (ey[0] * t[0] + ey[1] * t[1] + ey[2] * t[2]) / len2;
            s /= len2;
            for (i = 0; i < 3; i++)
            {
                k[i] /= s * len2;
            }
            /* the bat, and the glove's matrix with it, about the fist */
            gevrBeanBatTurn(k, s, c, ex);
            gevrBeanBatTurn(k, s, c, ey);
            gevrBeanBatTurn(k, s, c, ez);
            for (i = 0; i < 3; i++)
            {
                held.m[3][i] -= palm[i];
            }
            gevrBeanBatTurn(k, s, c, held.m[0]);
            gevrBeanBatTurn(k, s, c, held.m[1]);
            gevrBeanBatTurn(k, s, c, held.m[2]);
            gevrBeanBatTurn(k, s, c, held.m[3]);
            for (i = 0; i < 3; i++)
            {
                held.m[3][i] += palm[i];
            }
        }
        for (i = 0; i < 3; i++)
        {
            d[i] = palm[i] - opos[i];
        }
        at = GEVR_GEX_BAT_OFF + (d[0] * ey[0] + d[1] * ey[1] + d[2] * ey[2]) / unit;
        /* hands spread, as on a sledgehammer, the fist slides further up than its own place */
        top = handle > GEVR_GEX_BAT_LENGTH * GEVR_BEAN_BAT_SPREAD ? handle : GEVR_GEX_BAT_LENGTH * GEVR_BEAN_BAT_SPREAD;
        if (top < GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP) top = GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP;
        if (!(at > GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP)) at = GEVR_GEX_BAT_OFF + GEVR_GEX_BAT_GAP;   /* NaN too */
        if (at > top) at = top;
        handle += (at - handle) * amt;
    }
    s_gevrBeanBatHand[hand] = held;
    for (i = 0; i < 3; i++)
    {
        rifle->m[0][i] = held.m[0][i];
        rifle->m[1][i] = ez[i] * row;
        rifle->m[2][i] = -ey[i] * row;
    }
    for (i = 0; i < 3; i++)
    {
        /* the bore, the handle's length behind the muzzle, on the palm */
        rifle->m[3][i] = palm[i] - 0.1f * (GEVR_BEAN_BAT_BORE_Y * rifle->m[1][i]
                                           + (GEVR_BEAN_BAT_MUZZLE_Z - handle) * rifle->m[2][i]);
    }
    rifle->m[0][3] = rifle->m[1][3] = rifle->m[2][3] = 0.0f;
    rifle->m[3][3] = 1.0f;
    reach = GEVR_GEX_BAT_LENGTH - handle >= handle ? GEVR_GEX_BAT_LENGTH - handle : -handle;
    for (i = 0; i < 3; i++)
    {
        s_gevrGexBatEnd[hand][i] = palm[i] + ey[i] * reach * unit;
        s_gevrGexBatLine[hand][i] = palm[i];
        s_gevrGexBatLine[hand][3 + i] = ey[i];
        s_gevrGexBatLine[hand][9 + i] = ex[i];
        s_gevrGexBatLine[hand][12 + i] = ez[i];
    }
    s_gevrGexBatLine[hand][6] = handle * unit;
    s_gevrGexBatLine[hand][7] = (GEVR_GEX_BAT_LENGTH - handle) * unit;
    s_gevrGexBatLine[hand][8] = unit;
    s_gevrGexBatAt[hand] = g_GlobalTimer ? g_GlobalTimer : 1;
    return TRUE;
}

/* gunfire.c: the gun matrix the bat's glove is drawn by, as the rifle was last posed */
s32 gevrBeanBatHand(s32 hand, Mtxf *out)
{
    if ((hand != GUNRIGHT && hand != GUNLEFT) || s_gevrGexBatAt[hand] == 0 || VrGexGuns
        || (u32) (g_GlobalTimer - s_gevrGexBatAt[hand]) > 4u)
    {
        return FALSE;
    }
    *out = s_gevrBeanBatHand[hand];
    return TRUE;
}

/*
 * The off hand where it holds the bat, as Gun fit set it with both hands
 * (VrGexBatFit[3], [4]; user: it did not grip and sat off the rifle): its arm
 * and hand moved (cm, along its wrist's own axes, as gevrGexHandFitAt's) and
 * turned about its palm (degrees), after the palm is put on the rifle.
 */
static void gevrGexBatOffFitTo(Mtxf *m)
{
    const f32 *pos = VrGexBatFit[3];
    const f32 *rot = VrGexBatFit[4];
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    const Mtxf wrist = m[GEVR_GEX_LHAND_WRIST];
    struct coord3d angles;
    Mtxf turn;
    f32 ax[3][3], palm[3], d[3], v[3], g[3], t[3];
    s32 i, j, k, r;

    if (pos[0] == 0.0f && pos[1] == 0.0f && pos[2] == 0.0f && rot[0] == 0.0f && rot[1] == 0.0f && rot[2] == 0.0f)
    {
        return;
    }
    for (k = 0; k < 3; k++)
    {
        f32 len = sqrtf(wrist.m[k][0] * wrist.m[k][0] + wrist.m[k][1] * wrist.m[k][1] + wrist.m[k][2] * wrist.m[k][2]);

        for (i = 0; i < 3; i++)
        {
            ax[k][i] = len > 1e-9f ? wrist.m[k][i] / len : 0.0f;
        }
    }
    for (i = 0; i < 3; i++)
    {
        d[i] = (-pos[0] * wrist.m[0][i] + pos[1] * wrist.m[1][i] - pos[2] * wrist.m[2][i]) / 0.085f;
        angles.f[i] = rot[i] * (M_PI_F / 180.0f);
    }
    matrix_4x4_set_rotation_around_xyz(&angles, &turn);
    gevrGexMtxPoint(&wrist, palmLocal, palm);
    for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        for (r = 0; r < 4; r++)
        {
            for (i = 0; i < 3; i++)
            {
                v[i] = r == 3 ? m[j].m[3][i] - palm[i] : m[j].m[r][i];
            }
            for (k = 0; k < 3; k++)
            {
                g[k] = v[0] * ax[k][0] + v[1] * ax[k][1] + v[2] * ax[k][2];
            }
            for (i = 0; i < 3; i++)
            {
                t[i] = g[0] * turn.m[0][i] + g[1] * turn.m[1][i] + g[2] * turn.m[2][i];
            }
            for (i = 0; i < 3; i++)
            {
                v[i] = t[0] * ax[0][i] + t[1] * ax[1][i] + t[2] * ax[2][i];
                m[j].m[r][i] = r == 3 ? palm[i] + v[i] + d[i] : v[i];
            }
        }
    }
}

void gevrGexPoseGun(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx, GUNHAND hand)
{
    const GexWeaponDef *def = gevrGexWeaponForHand(hand);
    const GexReloadDef *reload = getCurrentPlayerWeaponId(GUNLEFT) > ITEM_FIST
        ? &def->dualReload : &def->reload;
    extern s32 g_gevrStereo;
    f32 off[3];
    const s32 mag = g_gevrStereo ? gevrGexMagState(hand, off) : GEVR_GEXMAG_IN;
    const s32 preview = hand == gevrReloadSupportGun() && gevrGexMagazineFitting()
        && mag != GEVR_GEXMAG_GRIPPED && mag != GEVR_GEXMAG_INHAND;
    const s32 installedPreview = hand == gevrReloadSupportGun() && gevrGexInstalledMagazineFitting();
    const s32 offHolds = preview || (hand == gevrReloadSupportGun() && (mag == GEVR_GEXMAG_GRIPPED || mag == GEVR_GEXMAG_INHAND));
    s32 p = get_cur_playernum();
    f32 phase = gevrReloadPhase(hand);
    f32 fire = (p >= 0 && p < MAX_PLAYER_COUNT) ? s_gevrGexFire[p][hand] : -1.0f;
    s32 anim = gevrGexRestAnim(def);
    f32 frame = 0.0f;
    s32 swapped = FALSE;
    s32 punching = FALSE;

    if (phase >= 0.0f && reload->anim > 0)
    {
        /* lowering and swapping up to the ammo frame, raising after it */
        f32 last = (f32) (gevrPdAnimNumFrames(reload->anim) - 1);

        anim = reload->anim;
        frame = phase < 2.0f ? phase * 0.5f * reload->ammoFrame
                             : reload->ammoFrame + (phase - 2.0f) * (last - reload->ammoFrame);
        swapped = frame >= reload->magOut && frame < reload->ammoFrame;
    }
    else if (fire >= 0.0f && def->fireAnim > 0 && def->fireAnimAlt <= 0)
    {
        anim = def->fireAnim; frame = fire;
    }
    else if (def->fireAnimAlt > 0 && g_CurrentPlayer != NULL && (hand == GUNRIGHT || hand == GUNLEFT))
    {
        /* the fist: the trigger's punch, as GE-X's (1001 or 1002), on GoldenEye's clock,
         * on the screen (in the headset the trigger punches no more: gunfire.c, user). The
         * trigger's fire clip had played it at a gun's pace. A gesture's swing never
         * sets these states: it is the player's own (bondview2.c gevrHandChopTick) */
        const s32 st = g_CurrentPlayer->hands[hand].weapon_action_state;
        const s32 punch = st == GUN_ANIM_STATE_PUNCH1_STRIKE || st == GUN_ANIM_STATE_PUNCH1_RECOVER ? def->fireAnim
                        : st == GUN_ANIM_STATE_PUNCH2_STRIKE || st == GUN_ANIM_STATE_PUNCH2_RECOVER ? def->fireAnimAlt : 0;

        if (punch > 0)
        {
            const f32 last = (f32) (gevrPdAnimNumFrames(punch) - 1);

            punching = TRUE;
            anim = punch;
            frame = g_CurrentPlayer->hands[hand].field_890 < last ? g_CurrentPlayer->hands[hand].field_890 : last;
        }
    }
    if (p >= 0 && p < MAX_PLAYER_COUNT && (phase >= 0.0f) != s_gevrGexReloading[p][hand])
    {
        s_gevrGexReloading[p][hand] = phase >= 0.0f;
        sysLogPrintf(LOG_NOTE, "gexanim: hand %d reload %s", hand, phase >= 0.0f ? "starts" : "ends");
    }

    s32 inGun = (mag == GEVR_GEXMAG_IN ? !swapped : mag == GEVR_GEXMAG_GRIPPED)
        && !(def->magMatrix < 0 && gevrGexItemSpent(def, hand));   /* a thrown knife or grenade's part */
    s32 inHand = mag == GEVR_GEXMAG_IN ? phase >= 0.0f && reload->heldShow >= 0
        && frame >= reload->heldShow && frame < reload->heldHide
        : mag == GEVR_GEXMAG_INHAND;
    inHand |= preview;
    inGun |= installedPreview;
    s32 offSteady = FALSE;
    s32 fell = FALSE;
    Mtxf falling;

    if (!preview && offHolds && s_gevrGexFall[hand].on && s_gevrGexFall[hand].matrix == def->heldMatrix)
    {
        s_gevrGexFall[hand].on = FALSE;   /* the hand has a new one: the old one's joint is its */
    }
    gevrGexPoseFrom(hdr, rwmtx, !g_gevrStereo, anim, frame);
    if (g_gevrStereo && p >= 0 && p < MAX_PLAYER_COUNT)
        gevrGexPoseReady(hdr, rwmtx, s_gevrGexReadyFrame[p][hand]);
    if (g_gevrStereo && offHolds && gevrGexOpensWhileHeld(def))
        gevrGexPoseReady(hdr,rwmtx,def->holdFrame);
    /* a grenade cooking on the trigger (the grip held or not): GE-X's own lever
     * pops off it, the grenade staying in the tracked hand (user); gone once
     * flown, until the next one */
    f32 cookFrame = -1.0f;
    if (g_gevrStereo && def->cookAnim > 0 && (hand == GUNRIGHT || hand == GUNLEFT) && g_CurrentPlayer != NULL
        && g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)
    {
        cookFrame = (f32) g_CurrentPlayer->hands[hand].field_890;
        if (cookFrame > def->cookEnd) cookFrame = def->cookEnd;
        gevrGexPoseMechanism(hdr, rwmtx, def->cookAnim, cookFrame);
    }
    gevrGexSlideTo(def, hdr, rwmtx, hand, phase >= 0.0f
        || (g_gevrStereo && p >= 0 && p < MAX_PLAYER_COUNT && s_gevrGexReadyFrame[p][hand] >= 0.0f));
    /* the fist's hand fit is the headset's gesture hand on the controller: on the
     * screen GE-X's own punches play from its own pose (user: the arm stood up
     * in the air to the right) */
    const s32 bat = g_gevrStereo && gevrStereoClubBat(hand);

    if (hdr->numMatrices > def->gunMatrix && hdr->numMatrices <= 64 && (g_gevrStereo || def->fireAnimAlt <= 0))
    {
        /* before the support point is taken from this hand; the bat's hand its own
         * (user: Gun fit could not move it), the rifle's until Gun fit moves it */
        if (bat)
            gevrGexHandFitAt(def, rwmtx, hdr->numMatrices, gevrGexBatHandFit(def->item), gevrGexBatHandRotFit(def->item));
        else
            gevrGexHandFitTo(def, rwmtx, hdr->numMatrices);
    }
    if (bat)
    {
        gevrGexBatPose(hdr, def, rwmtx, hand);   /* the hand fitted, the rifle turned into a bat about it */
        /* round it, a fist (user: the rifle's trigger-finger hand held nothing) */
        gevrGexOwnClenchBy(hdr, def, rwmtx, 1.0f);
    }
    if (def->fireAnimAlt > 0 && g_CurrentPlayer != NULL && hdr->numMatrices > GEVR_GEX_RHAND_WRIST)
    {
        /* the unarmed hand, solo and online (user: everything differed online):
         * once a second and whenever its state changes */
        extern f32 gevrGunSizeNow(s32 *setting, s32 *online);   /* bondview2.c */
        extern f32 D_800364CC;
        static u32 s_tick[2];
        static s32 s_state[2] = { -1, -1 };
        const s32 h = hand == GUNLEFT ? 1 : 0;
        const s32 st = g_CurrentPlayer->hands[hand].weapon_action_state;

        if ((s_tick[h]++ % 72) == 0 || st != s_state[h])
        {
            const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
            const f32 *gunFit = gevrGexGunFit(def->item), *handFit = gevrGexHandFit(def->item);
            const f32 *handRot = gevrGexHandRotFit(def->item);
            const Mtxf *r = &rwmtx[0], *w = &rwmtx[GEVR_GEX_RHAND_WRIST];
            f32 palm[3], rowlen;
            s32 setting, online;
            const f32 size = gevrGunSizeNow(&setting, &online);

            s_state[h] = st;
            gevrGexMtxPoint(w, palmLocal, palm);
            rowlen = sqrtf(r->m[0][0] * r->m[0][0] + r->m[0][1] * r->m[0][1] + r->m[0][2] * r->m[0][2]);
            sysLogPrintf(LOG_NOTE, "gexfist: hand %d player %d local %d online %d stereo %d item %d (%s) named %d"
                         " state %d frame %d anim %d at %.1f fire %.1f",
                         hand, p, online ? netGetLocalSlot() : -1, online, g_gevrStereo, def->item, def->model,
                         g_CurrentPlayer->cur_item_weapon_getname, st, g_CurrentPlayer->hands[hand].field_890,
                         anim, frame, fire);
            sysLogPrintf(LOG_NOTE, "gexfist:   size %.3f (setting %d) world %.4f gunfit %.2f %.2f %.2f handfit %.2f %.2f %.2f"
                         " rot %.1f %.1f %.1f",
                         size, setting, D_800364CC, gunFit[0], gunFit[1], gunFit[2], handFit[0], handFit[1], handFit[2],
                         handRot[0], handRot[1], handRot[2]);
            sysLogPrintf(LOG_NOTE, "gexfist:   root %.2f %.2f %.2f row %.4f  wrist %.2f %.2f %.2f  palm %.2f %.2f %.2f"
                         " keyframes %d mtx %d",
                         r->m[3][0], r->m[3][1], r->m[3][2], rowlen, w->m[3][0], w->m[3][1], w->m[3][2],
                         palm[0], palm[1], palm[2], g_CurrentPlayer->hands[hand].field_92C, hdr->numMatrices);
        }
    }
    if (g_gevrStereo && hand == gevrStereoTwoHandGun() && hdr->numMatrices > def->gunMatrix)
    {
        gevrGexForeFrom(hand, hdr, rwmtx);   /* before a magazine moves the support hand */
    }
    /* the visible magazine's fit is the model's: the screen too (user) */
    if (gevrGexHasMagazine(def))
        gevrGexInstalledMagFitTo(def, &rwmtx[def->magMatrix], &rwmtx[def->gunMatrix]);
    if (offHolds)
    {
        gevrGexLeftHandTo(hdr, rwmtx, off);
        offSteady = (def->compact || def->trackedMagWrist || gevrGexArmsOn()) && gevrGexOffSteady(hdr, rwmtx);
        gevrGexHeldMagFitTo(def, &rwmtx[def->heldMatrix]);
    }
    if (g_gevrStereo && gevrGexHasAmmo(def) && hdr->numMatrices > def->heldMatrix && (hand == GUNRIGHT || hand == GUNLEFT))
    {
        /* Cache the installed pose before a falling mesh occupies this matrix. */
        s_gevrGexLastMag[hand] = rwmtx[def->magMatrix];
        s_gevrGexLastGun[hand] = rwmtx[def->gunMatrix];
        s_gevrGexLastValid[hand] = TRUE;
        if (offHolds)
        {
            s_gevrGexLastHeld = rwmtx[def->heldMatrix];
            s_gevrGexLastHeldValid = TRUE;
            s_gevrGexLastHeldGun = hand;
        }
        if (!preview && !installedPreview && gevrGexFallAt(hand, &falling))
        {
            rwmtx[s_gevrGexFall[hand].matrix] = falling;
            if (s_gevrGexFall[hand].matrix == def->heldMatrix)
            {
                inHand = TRUE;
                fell = TRUE;
            }
            else
            {
                inGun = TRUE;
            }
        }
    }
    if (!g_gevrStereo && phase >= 0.0f && inHand && def->gripMatrix)
        rwmtx[def->heldMatrix] = rwmtx[def->gripMatrix];
    /* GE-X's launcher has no rocket in its tube (parts {-1, 40}). Loaded, its
     * own rocket sits where it loads (heldToMag), as the watch shows it, and as
     * Dab's Mod gives the borrowed launcher Perfect Dark's own missile:
     * GoldenEye's PchrrocketZ, sized for its own launcher, put its fins through
     * this barrel (user, 2026-10-16). gunfire.c no longer draws that prop here. */
    if (def->item == ITEM_ROCKETLAUNCH && !inHand && !preview && (hand == GUNRIGHT || hand == GUNLEFT)
        && g_CurrentPlayer != NULL && g_CurrentPlayer->hands[hand].rocket != NULL
        && !g_CurrentPlayer->hands[hand].firedrocket
        && def->heldMatrix > 0 && def->heldMatrix < hdr->numMatrices
        && def->magMatrix >= 0 && def->magMatrix < hdr->numMatrices)
    {
        matrix_4x4_multiply(&rwmtx[def->magMatrix], (Mtxf *) def->heldToMag, &rwmtx[def->heldMatrix]);
        inHand = TRUE;
    }
    if (hand == GUNRIGHT || hand == GUNLEFT)
    {
        s_gevrGexPayloadOn[hand] = def->payloadProp > 0 && inHand;
    }
    if (def->loaderRounds > 1 && inHand)
    {
        /* the loader's rounds: as held, as dropped, else full (screen reload, fit preview) */
        const s32 held = gevrGexHeldRoundCount();
        inHand = fell ? s_gevrGexFall[hand].rounds
               : (!preview && hand == gevrReloadSupportGun() && mag == GEVR_GEXMAG_INHAND && held > 0) ? held
               : def->loaderRounds;
    }
    gevrGexShowMagazines(hdr, model, inGun, inHand);
    if (def->reload.openHide > 0) {
        f32 chamberFrame = phase >= 0 ? frame : -1;
        if (g_gevrStereo && p >= 0 && p < MAX_PLAYER_COUNT) {
            chamberFrame = s_gevrGexReadyFrame[p][hand];
        }
        gevrGexShowChamber(hdr,model,gevrGexChamberOpen(reload,chamberFrame,g_gevrStereo && offHolds));
    }

    /* the headset's arms: the watch on the left one (a left gun's hand is mirrored into a left) */
    if (hand == GUNRIGHT || hand == GUNLEFT)
    {
        s_gevrGexWatch[hand].on = FALSE;
        if (gevrGexArmsOn() && hdr->numMatrices > GEVR_GEX_LHAND_WRIST)
        {
            if (!offHolds && s_gevrGexForeValid && s_gevrGexForeGun == hand && gevrGexSupportHandShown(hand))
            {
                gevrGexSupportPose(hdr, rwmtx);
            }
            if (hand == GUNLEFT)
            {
                gevrGexWatchAt(hand, &rwmtx[GEVR_GEX_RHAND_ARM]);
            }
            else if (offHolds || gevrGexLeftHandShown())
            {
                gevrGexWatchAt(hand, &rwmtx[GEVR_GEX_LHAND_ARM]);
            }
            if (hand == GUNRIGHT)
            {
                gevrGexOffCache(hdr);
            }
        }
    }
    if (g_gevrStereo && gevrGexHasAmmo(def) && hand == gevrReloadSupportGun() && hdr->numMatrices > def->heldMatrix)
    {
        gevrGexMtxPoint(&s_gevrGexLastMag[hand], def->magCentre, s_gevrGexMagAt);
        gevrGexWellPoint(def, &s_gevrGexLastMag[hand], &s_gevrGexLastGun[hand], s_gevrGexWellAt);
        gevrGexMtxPoint(&rwmtx[def->heldMatrix], def->heldTop, s_gevrGexHeldAt);
        s_gevrGexMagPointsGun = hand;
        s_gevrGexMagPointsValid = 1 | (offHolds ? 2 : 0);
        s_gevrGexSaddleValid = def->singleRound
            && (def->saddle[0] != 0.0f || def->saddle[1] != 0.0f || def->saddle[2] != 0.0f);
        if (s_gevrGexSaddleValid)
        {
            gevrGexMtxPoint(&s_gevrGexLastGun[hand], def->saddle, s_gevrGexSaddleAt);
        }
    }
    /*
     * A watch item in the headset (user: GE-X's watch laser rig): the tracked
     * left arm wears the watch (gevrGexDrawOffHand), so the rig's own device
     * goes; with the hand at the watch (bondview2.c gevrStereoWatchGrip) the
     * rig's right hand presses it as GE-X's raised arm has it, its left forearm
     * put on the tracked one's (the same joint of the same skeleton).
     */
    if (def->watch && g_gevrStereo && hand == GUNRIGHT && hdr->numMatrices <= 64)
    {
        extern s32 gevrStereoWatchGrip(void);   /* bondview2.c */
        Mtxf offArm[GEVR_GEX_LHAND_LAST + 1], inverse, onto, moved;
        s32 j;

        if (gevrStereoWatchGrip() && hdr->numMatrices > GEVR_GEX_LHAND_LAST
            && gevrGexOffHandPose(offArm, GEVR_GEX_LHAND_LAST + 1))
        {
            gevrGexScaledInverse(&rwmtx[GEVR_GEX_LHAND_ARM], &inverse);
            matrix_4x4_multiply(&offArm[GEVR_GEX_LHAND_ARM], &inverse, &onto);
            for (j = 0; j < hdr->numMatrices; j++)
            {
                matrix_4x4_multiply(&onto, &rwmtx[j], &moved);
                rwmtx[j] = moved;
            }
        }
        for (j = def->gunMatrix; j < hdr->numMatrices; j++)
        {
            gevrGexCollapse(&rwmtx[j]);
        }
    }
    /*
     * A joint the off hand holds (the remote mine's detonator; user: GE-X's
     * watch in the palm). In the headset the empty off hand is the player's
     * (gevrGexDrawOffHand): the joint goes there, as the rig's left wrist has
     * it; with no such hand it goes. On the screen the rig's own left hand
     * holds it.
     */
    if (def->offHandMatrix > 0 && def->offHandMatrix < hdr->numMatrices && g_gevrStereo)
    {
        extern s32 gevrStereoTwoHandGrip(void);
        Mtxf offArm[GEVR_GEX_LHAND_LAST + 1], inverse, onto, moved;
        s32 j, placed = FALSE;

        if (hand == GUNRIGHT && gevrGexArmsOn() && hdr->numMatrices > GEVR_GEX_LHAND_LAST && hdr->numMatrices <= 64
            && getCurrentPlayerWeaponId(GUNLEFT) == ITEM_UNARMED && !gevrStereoTwoHandGrip()
            && gevrGexOffHandPose(offArm, GEVR_GEX_LHAND_LAST + 1))
        {
            Mtxf holdFit, local, ontoItem;
            f32 about[3];

            gevrGexScaledInverse(&rwmtx[GEVR_GEX_LHAND_WRIST], &inverse);
            matrix_4x4_multiply(&offArm[GEVR_GEX_LHAND_WRIST], &inverse, &onto);
            /* the item itself as Gun fit's off hand mode has it in the hand (user) */
            gevrGexMtxPoint(&inverse, rwmtx[def->offHandMatrix].m[3], about);
            gevrGexOffHoldFit(def, about, &holdFit);
            matrix_4x4_multiply(&holdFit, &inverse, &local);
            matrix_4x4_multiply(&offArm[GEVR_GEX_LHAND_WRIST], &local, &ontoItem);
            /* GE-X's own left hand holding it (user: its watch in the palm), for
             * gevrGexDrawOffHand: the rig's hand as it holds it, on the tracked wrist */
            for (j = 0; j <= GEVR_GEX_LHAND_LAST; j++)
            {
                s_gevrGexOffHeld[j] = offArm[j];
            }
            for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
            {
                matrix_4x4_multiply(&onto, &rwmtx[j], &s_gevrGexOffHeld[j]);
            }
            s_gevrGexOffHeldTimer = g_GlobalTimer;
            for (j = def->offHandMatrix; j < hdr->numMatrices; j++)
            {
                matrix_4x4_multiply(&ontoItem, &rwmtx[j], &moved);
                rwmtx[j] = moved;
            }
            s_gevrGexOffHeldItem = rwmtx[def->offHandMatrix];
            placed = TRUE;
        }
        if (!placed)
        {
            gevrGexCollapse(&rwmtx[def->offHandMatrix]);
        }
    }
    /* last, once nothing else reads them: a stray mesh, and a thrown item that
     * is no toggled part (the mines' own bodies on the gun matrix) */
    if (def->hideMatrix > 0 && def->hideMatrix < hdr->numMatrices)
    {
        gevrGexCollapse(&rwmtx[def->hideMatrix]);
    }
    if (def->spentMatrix > 0 && def->spentMatrix < hdr->numMatrices && gevrGexItemSpent(def, hand))
    {
        gevrGexCollapse(&rwmtx[def->spentMatrix]);
    }
    if (def->cookMatrix > 0 && def->cookMatrix < hdr->numMatrices && cookFrame >= def->cookEnd)
    {
        gevrGexCollapse(&rwmtx[def->cookMatrix]);   /* the lever has flown */
    }
    /* the empty gun hand is the off hand's (gevrGexEmptyGunHand): unarmed but
     * for the trigger's punches, and a watch item's hand away from the watch
     * (at it, GE-X's own press, above) */
    extern s32 gevrStereoWatchGrip(void);   /* bondview2.c */
    if (hand == GUNRIGHT && g_gevrStereo && gevrGexArmsOn() && !punching && phase < 0.0f
        && hdr->numMatrices > GEVR_GEX_LHAND_LAST && hdr->numMatrices <= 64
        && gevrReloadSupportGun() == GUNRIGHT && !(netIsActive() && p != netGetLocalSlot())
        && (def->fireAnimAlt > 0 || (def->watch && !gevrStereoWatchGrip())))
    {
        if (!gevrGexEmptyGunHand(rwmtx))
        {
            gevrGexOwnClench(hdr, def, rwmtx);
        }
    }
    else if (hand == GUNRIGHT && g_gevrStereo && gevrGexArmsOn() && !punching && phase < 0.0f
             && hdr->numMatrices >= GEVR_GEX_LHAND_FIRST && hdr->numMatrices <= 64
             && gevrReloadSupportGun() == GUNLEFT && !(netIsActive() && p != netGetLocalSlot())
             && (def->fireAnimAlt > 0 || (def->watch && !gevrStereoWatchGrip()))
             && gevrReloadPhase(GUNLEFT) < 0.0f && !gevrStereoTwoHandGrip())
    {
        /* the off hand holds a gun: no empty off hand to copy; the gun hand closes on its
         * own, unless it is busy with the left gun (its magazine, a two-handed hold) */
        f32 loff[3];
        const s32 lmag = gevrGexMagState(GUNLEFT, loff);

        if (lmag != GEVR_GEXMAG_GRIPPED && lmag != GEVR_GEXMAG_INHAND)
        {
            gevrGexOwnClench(hdr, def, rwmtx);
        }
    }
}

static void gevrGexResetModel(s32 hand, s32 rebuildCache)
{
    s32 p = get_cur_playernum();
    if (p >= 0 && p < MAX_PLAYER_COUNT && hand >= 0 && hand < 2)
    {
        s_gevrGexFire[p][hand] = -1.0f;
        s_gevrGexReadyFrame[p][hand] = -1.0f;
        s_gevrGexFiring[p][hand] = s_gevrGexReloading[p][hand] = FALSE;
        if (netIsActive() && p != netGetLocalSlot()) return;
        s_gevrGexLastValid[hand] = s_gevrGexFall[hand].on = FALSE;
        s_gevrGexPayloadOn[hand] = FALSE;
        s_gevrGexWatch[hand].on = FALSE;
        if (s_gevrGexForeGun == hand) s_gevrGexForeValid = FALSE;
        if (rebuildCache) s_gevrGexOffStale = TRUE;
        if (hand == s_gevrGexMagPointsGun) s_gevrGexMagPointsValid = FALSE;
        if (hand == s_gevrGexLastHeldGun) s_gevrGexLastHeldValid = FALSE;
    }
}

static void gevrGexGunDone(void)
{
    free(gevrGexPendingFile);
    gevrGexPendingFile = NULL;
    gevrGexPendingLen = 0;
    g_gevrHandPatchSkip = FALSE;
}

/*
 * GoldenEye X's hands (docs/gex-weapons.md, Hands). Perfect Dark draws a
 * hand model - per outfit; GE-X's Bond wears Ghand_jowetsuitZ - with the
 * gun model's own matrices (pdvr bondgun.c: handmodel.matrices =
 * gunmodel.matrices), every first-person gun carrying the same hand
 * skeleton: 0 the root, 1-16 the right hand, 17-32 the left. So it
 * follows the gun's animation. Built as the gun is and loaded into its
 * own buffer through the KF7's file (ob.c takes it in that one's place),
 * a stage at a time as the taser hand is (gunfire.c). Its two meshes are
 * its switches: the left hand (PD part 53) and the right (54).
 * In the headset the left one stays hidden, as Perfect Dark VR hides it:
 * the player's own off hand is there.
 */
#define GEVR_GEX_HAND_BUFSIZE   0x50000
#define GEVR_GEX_HAND_MODELSIZE 0x20000
#define GEVR_GEX_HAND_SW_LEFT   0
#define GEVR_GEX_HAND_SW_RIGHT  1

/* the hand's one GoldenEye texture (the others are GE-X's own), by pixels */
static const u16 s_gevrGexHandTextures[] = {
    1273, 1921,
    0
};

extern LEVELID bossGetStageNum(void);
extern s32 g_gevrStereo;

static u8 *s_gevrGexHandBuf;
static struct texpool s_gevrGexHandPool;
static ModelFileHeader s_gevrGexHandHeader;
static Model s_gevrGexHandModel;
static u32 s_gevrGexHandRw[128];
static s32 s_gevrGexHandStage = -1;
static s32 s_gevrGexHandReady;

static s32 gevrGexHandLoad(void)
{
    const s32 parts[2] = { 53, 54 };
    ModelFileHeader *tmpl = gitem_structs[ITEM_AK47].item_header;
    const char *carrier = (const char *) gitem_structs[ITEM_AK47].item_file_name;
    u32 len = 0;
    u16 mtx = 0, tex = 0;

    if (s_gevrGexHandStage == bossGetStageNum())
    {
        return s_gevrGexHandReady;
    }
    s_gevrGexHandStage = bossGetStageNum();
    s_gevrGexHandReady = FALSE;
    if (tmpl == NULL || carrier == NULL)
    {
        return FALSE;
    }
    if (s_gevrGexHandBuf == NULL)
    {
        s_gevrGexHandBuf = malloc(GEVR_GEX_HAND_BUFSIZE);
        if (s_gevrGexHandBuf == NULL)
        {
            return FALSE;
        }
    }
    gevrGexPendingFile = gevrGexBuildModel("Ghand_jowetsuitZ", 2, parts, s_gevrGexHandTextures, &len, &mtx, &tex);
    if (gevrGexPendingFile == NULL)
    {
        return FALSE;
    }
    gevrGexPendingLen = len;
    s_gevrGexHandHeader = *tmpl;
    s_gevrGexHandHeader.numSwitches = 2;
    s_gevrGexHandHeader.numMatrices = mtx;
    s_gevrGexHandHeader.numtextures = tex;
    g_gevrHandPatchSkip = TRUE;
    texInitPool(&s_gevrGexHandPool, s_gevrGexHandBuf + GEVR_GEX_HAND_MODELSIZE,
                GEVR_GEX_HAND_BUFSIZE - GEVR_GEX_HAND_MODELSIZE);
    load_object_fill_header(&s_gevrGexHandHeader, (u8 *) carrier, s_gevrGexHandBuf, GEVR_GEX_HAND_MODELSIZE,
                            &s_gevrGexHandPool);
    gevrGexGunDone();
    modelCalculateRwDataLen(&s_gevrGexHandHeader);
    if (s_gevrGexHandHeader.RootNode == NULL
        || (u32) s_gevrGexHandHeader.numRecords > ARRAYCOUNT(s_gevrGexHandRw)
        || s_gevrGexHandHeader.Switches[GEVR_GEX_HAND_SW_RIGHT] == NULL)
    {
        sysLogPrintf(LOG_ERROR, "gex: hand model did not load (%d records)", s_gevrGexHandHeader.numRecords);
        return FALSE;
    }
    sysLogPrintf(LOG_NOTE, "gex: hands loaded (%u bytes, %d matrices)", len, s_gevrGexHandHeader.numMatrices);
    s_gevrGexHandReady = TRUE;
    return TRUE;
}

/* The free hand is already drawn by the gun rig while carrying a magazine. */
s32 gevrGexMagazineHandShown(s32 hand)
{
    const s32 gun = gevrReloadSupportGun();
    const s32 mag = gevrGexMagState(gun, NULL);
    return g_gevrStereo && hand == 1-gun && gevrGexHeld(gun)
        && (mag == GEVR_GEXMAG_GRIPPED || mag == GEVR_GEXMAG_INHAND);
}

/* gunfire.c, after a GoldenEye X gun: hands ready for its matrices, or NULL. */
Model *gevrGexHands(GUNHAND hand)
{
    ModelFileHeader *hdr = &s_gevrGexHandHeader;
    const s32 mag = gevrGexMagState(hand, NULL);
    const s32 leftShown = mag == GEVR_GEXMAG_GRIPPED || mag == GEVR_GEXMAG_INHAND   /* it holds the magazine */
                       || gevrGexSupportHandShown(hand) || (hand == gevrReloadSupportGun() && gevrGexMagazineFitting());
    const s32 dual = getCurrentPlayerWeaponId(GUNLEFT) != ITEM_UNARMED;
    const s32 watch = g_CurrentPlayer->watch_animation_state != 0;   /* its arm is up */
    s32 i;

    if (!gevrGexHandLoad())
    {
        return NULL;
    }
    modelInit(&s_gevrGexHandModel, hdr, s_gevrGexHandRw);
    for (i = 0; i < hdr->numSwitches; i++)
    {
        s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(&s_gevrGexHandModel, hdr->Switches[i]) : NULL;

        if (visible != NULL)
        {
            *visible = i == GEVR_GEX_HAND_SW_RIGHT || leftShown
                    || (!g_gevrStereo && !dual && !watch && (!gevrGexIsHandHeld(gevrGexWeaponForHand(hand))
                                                              || gevrGexWeaponForHand(hand)->offHandMatrix > 0));
        }
    }
    return &s_gevrGexHandModel;
}

/*
 * gunfire.c gevrRenderItemHand: a mission gadget's hand (user: GE-X's hand for
 * the gadgets, the gadget in its palm as GoldenEye's fist held it). The hand
 * model on its own skeleton (the combat hands' rig is the same) in the fist's
 * rest, 1001's frame 0, on the controller where the GE-X fist is fitted, so
 * the gadget - put into the fingers from the controller (bondview2.c
 * gevrStereoItemPose) - sits in it as in the fist. A left hand is the right
 * one mirrored, as the fist's was.
 */
static Gfx *gevrGexDrawItemWatch(Gfx *gdl, ModelRenderData *templ, GUNHAND hand, const Mtxf *forearm)
{
    extern Gfx *gevrRenderGexWatch(Gfx *gdl, ModelRenderData *templ, const f32 pos[3], const f32 x[3], const f32 y[3]);
    extern s32 g_gevrGexOffWatch;
    f32 pos[3], x[3], y[3];

    if (g_gevrStereo && hand == GUNLEFT && gevrGexWatchFrame(forearm, pos, x, y))
    {
        g_gevrGexOffWatch = TRUE;
        gdl = gevrRenderGexWatch(gdl, templ, pos, x, y);
        g_gevrGexOffWatch = FALSE;
    }
    return gdl;
}

Gfx *gevrGexDrawItemHand(Gfx *gdl, ModelRenderData *templ, GUNHAND hand, s32 mirror, s32 *drawn)
{
    extern s32 gevrStereoGunMatrixFit(s32 handnum, const f32 off[3], Mtxf *out);   /* bondview2.c */
    extern void matrix_4x4_7F058C64(void);
    extern void matrix_4x4_7F058C88(void);
    ModelFileHeader *hdr = &s_gevrGexHandHeader;
    const GexWeaponDef *fist = gevrGexWeaponGet(ITEM_FIST);
    ModelRenderData renderdata;
    Mtxf base;
    Mtxf *m;
    s32 i, n;

    *drawn = FALSE;
    if (!VrGexGuns || (g_gevrStereo && !gevrGexArmsOn()) || fist == NULL || fist->fireAnim <= 0
        || gevrPdAnimNumFrames(fist->fireAnim) <= 0
        || g_CurrentPlayer == NULL || !gevrGexHandLoad() || hdr->numMatrices <= GEVR_GEX_LHAND_LAST
        || hdr->numMatrices > 64)
    {
        return gdl;
    }
    if (!g_gevrStereo)
    {
        /* the screen: on the PP7's virtual controller (gevrGexScreenGadget), by the fist's fit */
        Mtxf anchor;

        if (s_gevrGexScreenRootTimer != g_GlobalTimer || hand != GUNRIGHT)
        {
            return gdl;
        }
        gevrGexScreenFitAnchor(gevrGexGunFit(ITEM_FIST), &anchor);
        matrix_4x4_multiply(&s_gevrGexScreenRoot, &anchor, &base);
    }
    else if (!gevrStereoGunMatrixFit(hand, gevrGexGunFit(ITEM_FIST), &base))
    {
        return gdl;
    }
    if (g_gevrStereo && hand == GUNLEFT)
    {
        for (i = 0; i < 3; i++)
        {
            base.m[0][i] = -base.m[0][i];   /* reflect model X, keeping the controller origin */
        }
    }
    for (i = 0; g_gevrStereo && i < 3; i++)
    {
        base.m[0][i] *= 0.1f;   /* the flat game's 0.1, as every viewmodel's (gunfire.c) */
        base.m[1][i] *= 0.1f;
        base.m[2][i] *= 0.1f;
    }
    n = hdr->numMatrices;
    m = (Mtxf *) dynAllocate(n * (s32) sizeof(Mtxf));
    gevrGexPoseWalk(hdr, &base, fist->fireAnim, 0.0f, m);

    modelInit(&s_gevrGexHandModel, hdr, s_gevrGexHandRw);
    for (i = 0; i < hdr->numSwitches; i++)
    {
        s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(&s_gevrGexHandModel, hdr->Switches[i]) : NULL;

        if (visible != NULL)
        {
            *visible = i == GEVR_GEX_HAND_SW_RIGHT;
        }
    }
    s_gevrGexHandModel.render_pos = (RenderPosView *) m;
    renderdata = *templ;
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                              | ((u32)g_CurrentPlayer->tileColor.r << 24)
                              | ((u32)g_CurrentPlayer->tileColor.g << 16)
                              | ((u32)g_CurrentPlayer->tileColor.b << 8);
    renderdata.zbufferenabled = 1;
    matrix_4x4_7F058C64();
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    subdraw(&renderdata, &s_gevrGexHandModel);
    gdl = renderdata.gdl;
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    /* Keep the watch on the actual posed offhand forearm, including gadgets. */
    gdl = gevrGexDrawItemWatch(gdl, &renderdata, hand, &m[GEVR_GEX_RHAND_ARM]);
    bondviewTransformManyPosToViewMatrix(s_gevrGexHandModel.render_pos, n);
    matrix_4x4_7F058C88();
    *drawn = TRUE;
    return gdl;
}

/*
 * bondview2.c's weapon panel (user: GE-X's models there too, unarmed and all):
 * its own copy of an item's model, built as GE-X's as a hand's is
 * (gevrGexGunPrepare), drawn at rest as the watch's pages draw a hand's
 * (gevrGexPoseStill). The fist shows its rig's own hands there, there being
 * no wetsuit hands drawn over it.
 */
/* before the panel loads `item` into hdr: TRUE when GE-X's model is pending for it */
s32 gevrGexPanelPrepare(s32 item, ModelFileHeader *hdr)
{
    s32 parts[64];
    u32 len = 0;
    u16 mtx = 0, tex = 0;
    s32 i;
    const s32 n = hdr->numSwitches;
    const GexWeaponDef *def = gevrGexWeaponGet(item);
    s32 slot;

    /* this copy's slot from before, else a free one, else the last */
    for (slot = 0; slot < GEVR_GEX_PANEL_SLOTS && s_gevrGexPanel[slot].hdr != hdr; slot++) {}
    if (slot == GEVR_GEX_PANEL_SLOTS)
        for (slot = 0; slot < GEVR_GEX_PANEL_SLOTS - 1 && s_gevrGexPanel[slot].hdr != NULL; slot++) {}
    s_gevrGexPanel[slot].hdr = NULL;
    s_gevrGexPanel[slot].def = NULL;
    s_gevrGexPanelPending = slot;
    if (!VrGexGuns || def == NULL || n < 0 || n + def->numParts > 64)
    {
        return FALSE;
    }
    for (i = 0; i < 64; i++)
    {
        parts[i] = -1;
    }
    if (n > 1)
    {
        parts[1] = 90;
    }
    for (i = 0; i < def->numParts; i++)
    {
        parts[n + i] = def->parts[i];
    }
    gevrGexPendingFile = gevrGexBuildModel(def->model, n + def->numParts, parts, def->texturePairs, &len, &mtx, &tex);
    if (gevrGexPendingFile == NULL || mtx > 64 || gevrPdAnimNumFrames(gevrGexRestAnim(def)) <= 0)
    {
        free(gevrGexPendingFile);
        gevrGexPendingFile = NULL;
        return FALSE;
    }
    gevrGexPendingLen = len;
    hdr->numSwitches = n + def->numParts;
    hdr->numMatrices = mtx;
    hdr->numtextures = tex;
    g_gevrHandPatchSkip = TRUE;
    s_gevrGexPanel[slot].hdr = hdr;
    s_gevrGexPanel[slot].def = def;
    return TRUE;
}

/* after the panel's load (whether it took or not) */
void gevrGexPanelDone(s32 loaded)
{
    gevrGexGunDone();
    if (!loaded && s_gevrGexPanelPending >= 0)
    {
        s_gevrGexPanel[s_gevrGexPanelPending].hdr = NULL;
        s_gevrGexPanel[s_gevrGexPanelPending].def = NULL;
    }
    s_gevrGexPanelPending = -1;
}

/* gunfire.c, the panel's draw: TRUE when this is GE-X's model, posed here */
s32 gevrGexPanelPose(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx)
{
    const GexWeaponDef *def = gevrGexPanelDefFor(hdr);
    s32 i;

    if (def == NULL)
    {
        return FALSE;
    }
    gevrGexPoseStill(hdr, model, rwmtx);
    for (i = 0; i < def->numParts; i++)
    {
        ModelNode *sw = hdr->Switches[hdr->numSwitches - def->numParts + i];
        s32 *visible = sw != NULL ? (s32 *) modelGetNodeRwData(model, sw) : NULL;

        if (visible != NULL && def->fireAnimAlt > 0)
        {
            *visible = def->parts[i] == 54;   /* the fist: its rig's own right hand */
        }
    }
    return TRUE;
}

/* the log, when what happened to an arm through the watch changes (user: it still showed GoldenEye's) */
static void gevrGexWatchNote(s32 *last, s32 code, const char *what)
{
    extern s32 g_gevrStereo;

    if (*last != code)
    {
        *last = code;
        sysLogPrintf(LOG_NOTE, "gex: watch %s (%d, watch state %d, stereo %d)", what, code,
                     g_CurrentPlayer != NULL ? g_CurrentPlayer->watch_animation_state : -1, g_gevrStereo);
    }
}

/* bondview2.c gevrRenderGexWatch: the watch it draws is the empty off hand's */
s32 g_gevrGexOffWatch;

/* gunfire.c, where the watch arm goes: the off hand, empty (gevrGexOffCache above) */
/*
 * The off hand on the bat keeps the turn it took hold with (user, test.31: "the
 * off hand at bottom of gun barrel should be pinned... its able to twist around
 * and pivot around its static grip point"): at the hold its wrist's axes are
 * kept in the rifle's (gevrGexBatPose), and while it holds, the hand is turned
 * about its palm to keep them there - it goes where the rifle goes, not where
 * its controller turns. Gun fit's off-hand turn (GexBatOff) still applies on top.
 */
static f32 s_gevrGexBatGrip[3][3];   /* the wrist's axes in the rifle's, at the hold */
static s32 s_gevrGexBatGripOn;
static s32 s_gevrGexBatGripAt;       /* g_GlobalTimer when last pinned: a lapse is a new hold */

static void gevrGexBatOffPin(Mtxf *m, s32 batGun)
{
    const f32 *line = s_gevrGexBatLine[batGun];
    const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
    f32 rifle[3][3], ax[3][3], to[3][3], palm[3], v[3], g[3];
    s32 i, j, k, r;

    for (i = 0; i < 3; i++)
    {
        rifle[0][i] = line[9 + i];
        rifle[1][i] = line[12 + i];
        rifle[2][i] = -line[3 + i];
    }
    for (k = 0; k < 3; k++)
    {
        const f32 len = sqrtf(m[GEVR_GEX_LHAND_WRIST].m[k][0] * m[GEVR_GEX_LHAND_WRIST].m[k][0]
                              + m[GEVR_GEX_LHAND_WRIST].m[k][1] * m[GEVR_GEX_LHAND_WRIST].m[k][1]
                              + m[GEVR_GEX_LHAND_WRIST].m[k][2] * m[GEVR_GEX_LHAND_WRIST].m[k][2]);

        if (len < 1e-9f)
        {
            return;
        }
        for (i = 0; i < 3; i++)
        {
            ax[k][i] = m[GEVR_GEX_LHAND_WRIST].m[k][i] / len;
        }
    }
    if (!s_gevrGexBatGripOn || (u32) (g_GlobalTimer - s_gevrGexBatGripAt) > 4u)
    {
        for (k = 0; k < 3; k++)
        {
            for (j = 0; j < 3; j++)
            {
                s_gevrGexBatGrip[k][j] = ax[k][0] * rifle[j][0] + ax[k][1] * rifle[j][1] + ax[k][2] * rifle[j][2];
            }
        }
        s_gevrGexBatGripOn = TRUE;
    }
    s_gevrGexBatGripAt = g_GlobalTimer;
    for (k = 0; k < 3; k++)
    {
        for (i = 0; i < 3; i++)
        {
            to[k][i] = s_gevrGexBatGrip[k][0] * rifle[0][i] + s_gevrGexBatGrip[k][1] * rifle[1][i]
                     + s_gevrGexBatGrip[k][2] * rifle[2][i];
        }
    }
    gevrGexMtxPoint(&m[GEVR_GEX_LHAND_WRIST], palmLocal, palm);
    for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
    {
        for (r = 0; r < 4; r++)
        {
            for (i = 0; i < 3; i++)
            {
                v[i] = r == 3 ? m[j].m[3][i] - palm[i] : m[j].m[r][i];
            }
            for (k = 0; k < 3; k++)
            {
                g[k] = v[0] * ax[k][0] + v[1] * ax[k][1] + v[2] * ax[k][2];
            }
            for (i = 0; i < 3; i++)
            {
                const f32 w = g[0] * to[0][i] + g[1] * to[1][i] + g[2] * to[2][i];

                m[j].m[r][i] = r == 3 ? palm[i] + w : w;
            }
        }
    }
}

Gfx *gevrGexDrawOffHand(Gfx *gdl, ModelRenderData *templ, s32 *drawn)
{
    extern void matrix_4x4_7F058C64(void);
    extern void matrix_4x4_7F058C88(void);
    extern Gfx *gevrRenderGexWatch(Gfx *gdl, ModelRenderData *templ, const f32 pos[3], const f32 x[3],
                                   const f32 y[3]);   /* bondview2.c */
    extern s32 gevrStereoWatchItem(s32 item);   /* bondview2.c: the watch laser's and detonator's arm */
    extern Gfx *gevrRenderWatchFace(Gfx *gdl, const f32 centre[3], const f32 up[3], const f32 normal[3],
                                    f32 radius);   /* bondview2.c */
    ModelFileHeader *hdr = &s_gevrGexHandHeader;
    ModelRenderData renderdata;
    Mtxf *m;
    f32 pos[3], x[3], y[3], up[3], normal[3], radius = 0.0f;
    s32 mag, i, n, watch, face = FALSE;
    const s32 left = g_CurrentPlayer != NULL ? get_item_in_hand_or_watch_menu(GUNLEFT) : ITEM_UNARMED;
    static s32 s_note = -1;

    *drawn = FALSE;
    /* Gun-attached magazine hands own this render slot even if the optional
     * standalone GE-X arms are off. Do not append a second legacy arm. */
    if (g_CurrentPlayer != NULL && !g_CurrentPlayer->bonddead && gevrGexHeld(GUNRIGHT)
        && s_gevrGexHandReady && (left == ITEM_UNARMED || left == ITEM_SUIT_LF_HAND)
        && !gevrStereoWatchItem(get_item_in_hand_or_watch_menu(GUNRIGHT)))
    {
        mag = gevrGexMagState(GUNRIGHT, NULL);
        if (gevrGexOffHandConsumed(mag, drawn)) return gdl;
    }
    /* through the watch's pages too (user: keep GE-X's arm), but the watch's own
     * items fire from the watch arm's face (bondview2.c gevrStereoWatchPoint) */
    /* the watch items too (user): this arm wears their watch, GE-X's rig the hand at it */
    if (!gevrGexArmsOn() || !VrGexGuns || s_gevrGexOffFrom == NULL || g_CurrentPlayer == NULL
        || g_CurrentPlayer->bonddead || (left != ITEM_UNARMED && left != ITEM_SUIT_LF_HAND)
        || (gevrStereoWatchItem(get_item_in_hand_or_watch_menu(GUNRIGHT)) && !gevrGexHeld(GUNRIGHT))
        || (gevrStereoTwoHandGrip() && !gevrStereoClubBat(gevrStereoTwoHandGun())))
    {
        if (g_CurrentPlayer != NULL && g_CurrentPlayer->watch_animation_state != 0)
        {
            gevrGexWatchNote(&s_note, !gevrGexArmsOn() ? 11 : s_gevrGexOffFrom == NULL ? 12
                                      : (left != ITEM_UNARMED && left != ITEM_SUIT_LF_HAND) ? 13 : 14,
                             "arm in the headset stays GoldenEye's");
        }
        return gdl;
    }
    if (g_CurrentPlayer->watch_animation_state != 0)
    {
        gevrGexWatchNote(&s_note, 10, "arm in the headset is GE-X's");
    }
    if (!gevrGexHandLoad() || hdr->numMatrices <= GEVR_GEX_LHAND_LAST)
    {
        return gdl;
    }
    n = hdr->numMatrices;
    m = (Mtxf *) dynAllocate(n * (s32) sizeof(Mtxf));
    if (s_gevrGexOffHeldTimer == g_GlobalTimer && gevrGexHeld(GUNRIGHT)
        && gevrGexWeaponForHand(GUNRIGHT)->offHandMatrix > 0)
    {
        /* holding the rig's own item (the remote mine's watch, gevrGexPoseGun):
         * GE-X's hand round it, and no second watch on the wrist */
        for (i = 0; i < n; i++)
        {
            m[i] = s_gevrGexOffHeld[i <= GEVR_GEX_LHAND_LAST ? i : 0];
        }
        watch = FALSE;
        /* its own watch carries the readout, and the look at it pauses (bondview2.c) */
        face = gevrGexFaceFrame(&s_gevrGexOffHeldItem, gevrGexWeaponForHand(GUNRIGHT)->offHandFace, pos, up,
                                normal, &radius);
    }
    else
    {
        f32 at[3], dir[3], below, above;
        const s32 batGun = gevrStereoTwoHandGrip() && gevrStereoClubBat(gevrStereoTwoHandGun())
            ? gevrStereoTwoHandGun() : -1;

        if (!gevrGexOffHandPose(m, n))
        {
            return gdl;
        }
        if (batGun >= 0 && gevrGexBatLine(batGun, at, dir, &below, &above))
        {
            /* holding the rifle butt with both hands (user: the off hand did not
             * attach to the gun): its palm moves onto the rifle as drawn, on its
             * end (gevrGexBatPose) - from the nearest point along it as the hold
             * eases in - and closes round it */
            const f32 palmLocal[3] = { 0.0f, 0.0f, GEVR_GEX_PALM_Z };
            const f32 end = -(below - GEVR_GEX_BAT_OFF * s_gevrGexBatLine[batGun][8]);
            f32 palm[3], t, dd[3], ignore[3], amt;
            s32 j;

            gevrGexBatOffPin(m, batGun);

            gevrGexMtxPoint(&m[GEVR_GEX_LHAND_WRIST], palmLocal, palm);
            t = (palm[0] - at[0]) * dir[0] + (palm[1] - at[1]) * dir[1] + (palm[2] - at[2]) * dir[2];
            if (t < -below) t = -below;
            if (t > above) t = above;
            if (gevrStereoBatOffHand(batGun, ignore, &amt))
            {
                t += (end - t) * (amt > 1.0f ? 1.0f : amt);
            }
            for (i = 0; i < 3; i++)
            {
                dd[i] = at[i] + dir[i] * t - palm[i];
            }
            for (j = GEVR_GEX_LHAND_FIRST; j <= GEVR_GEX_LHAND_LAST; j++)
            {
                for (i = 0; i < 3; i++)
                {
                    m[j].m[3][i] += dd[i];
                }
            }
            gevrGexOffClench(m, 1.0f);
            gevrGexBatOffFitTo(m);
        }
        else
        {
            gevrGexOffClench(m, VrFistClenchAmt);
            s_gevrGexBatGripOn = FALSE;
        }
        watch = gevrGexWatchFrame(&m[GEVR_GEX_LHAND_ARM], pos, x, y);
    }

    modelInit(&s_gevrGexHandModel, hdr, s_gevrGexHandRw);
    for (i = 0; i < hdr->numSwitches; i++)
    {
        s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(&s_gevrGexHandModel, hdr->Switches[i]) : NULL;

        if (visible != NULL)
        {
            *visible = i == GEVR_GEX_HAND_SW_LEFT;
        }
    }
    s_gevrGexHandModel.render_pos = (RenderPosView *) m;

    renderdata = *templ;
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                              | ((u32)g_CurrentPlayer->tileColor.r << 24)
                              | ((u32)g_CurrentPlayer->tileColor.g << 16)
                              | ((u32)g_CurrentPlayer->tileColor.b << 8);
    renderdata.zbufferenabled = 1;
    matrix_4x4_7F058C64();
    subdraw(&renderdata, &s_gevrGexHandModel);
    /* its face is where the watch items' beam leaves and the hand presses (bondview2.c) */
    g_gevrGexOffWatch = TRUE;
    gdl = watch ? gevrRenderGexWatch(renderdata.gdl, &renderdata, pos, x, y)
        : face ? gevrRenderWatchFace(renderdata.gdl, pos, up, normal, radius) : renderdata.gdl;
    g_gevrGexOffWatch = FALSE;
    bondviewTransformManyPosToViewMatrix(s_gevrGexHandModel.render_pos, n);
    matrix_4x4_7F058C88();
    *drawn = TRUE;
    return gdl;
}

/*
 * The screen's watch (the pause button's raise, and every close; user: keep
 * GE-X's arm through the watch; bondview2.c bondviewRenderWatch draws the
 * pause's own watch arm): GoldenEye's arm keeps its watch, which the
 * pages are drawn on, without its hand or sleeve, and GE-X's left arm is
 * drawn under it, where the watch sits on it in the headset
 * (gevrGexWatchFrame, the other way round), in the KF7's resting grip (the
 * off hand's cache). On the screen and in the headset alike (user: the
 * screen game shows GE-X's arms too).
 */
static ModelNode *s_gevrGexSwapDl;
static Gfx *s_gevrGexSwapSaved[2];
static s32 s_gevrGexSwapCuff[10];

/* bondview2.c, round the pause's watch arm: begin hides its hand and sleeve (TRUE if it did), end puts them back */
s32 gevrGexWatchArmSwap(Model *arm, s32 begin)
{
    static s32 s_note = -1;
    ModelFileHeader *hdr = arm != NULL ? arm->obj : NULL;
    ModelNode *node;
    s32 i;

    if (!begin)
    {
        if (s_gevrGexSwapDl != NULL)
        {
            s_gevrGexSwapDl->Data->DisplayList.Primary = s_gevrGexSwapSaved[0];
            s_gevrGexSwapDl->Data->DisplayList.Secondary = s_gevrGexSwapSaved[1];
            s_gevrGexSwapDl = NULL;
        }
        for (i = 4; hdr != NULL && i < hdr->numSwitches && i < 10; i++)
        {
            s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(arm, hdr->Switches[i]) : NULL;

            if (visible != NULL)
            {
                *visible = s_gevrGexSwapCuff[i];
            }
        }
        return FALSE;
    }
    if (hdr == NULL || !VrGexGuns || s_gevrGexOffFrom == NULL || hdr->numSwitches < 4
        || !gevrGexHandLoad())
    {
        gevrGexWatchNote(&s_note, hdr == NULL ? 1 : !VrGexGuns ? 4
                                  : s_gevrGexOffFrom == NULL ? 5 : hdr->numSwitches < 4 ? 6 : 7,
                         "arm on the screen stays GoldenEye's");
        return FALSE;
    }
    /* its hand: the first display list right under a joint, not under a switch */
    for (node = hdr->RootNode; node != NULL && s_gevrGexSwapDl == NULL;)
    {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_DL && node->Parent != NULL
            && (node->Parent->Opcode & 0xff) == MODELNODE_OPCODE_GROUP)
        {
            s_gevrGexSwapDl = node;
        }
        else if (node->Child != NULL)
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
    if (s_gevrGexSwapDl == NULL)
    {
        gevrGexWatchNote(&s_note, 8, "arm on the screen: no hand list found");
        return FALSE;
    }
    gevrGexWatchNote(&s_note, 0, "arm on the screen is GE-X's");
    s_gevrGexSwapSaved[0] = s_gevrGexSwapDl->Data->DisplayList.Primary;
    s_gevrGexSwapSaved[1] = s_gevrGexSwapDl->Data->DisplayList.Secondary;
    s_gevrGexSwapDl->Data->DisplayList.Primary = NULL;
    s_gevrGexSwapDl->Data->DisplayList.Secondary = NULL;
    for (i = 4; i < hdr->numSwitches && i < 10; i++)
    {
        s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(arm, hdr->Switches[i]) : NULL;

        s_gevrGexSwapCuff[i] = visible != NULL ? *visible : 0;
        if (visible != NULL)
        {
            *visible = 0;
        }
    }
    return TRUE;
}

/* bondview2.c, before the pause's watch arm: GE-X's left arm under its watch (w: its wrist, the watch's frame) */
Gfx *gevrGexArmOnWatch(Gfx *gdl, ModelRenderData *templ, const Mtxf *w)
{
    ModelFileHeader *hdr = &s_gevrGexHandHeader;
    ModelRenderData renderdata;
    Mtxf f, inv, wrist;
    Mtxf *m;
    const f32 *t = VrGexWatch;
    f32 x[3], y[3], z[3], lx = 0.0f, ly = 0.0f, k, u;
    s32 i, j, n;

    for (i = 0; i < 3; i++)
    {
        lx += w->m[0][i] * w->m[0][i];
        ly += w->m[1][i] * w->m[1][i];
    }
    lx = sqrtf(lx);
    ly = sqrtf(ly);
    if (lx < 1e-6f || ly < 1e-6f || hdr->numMatrices <= GEVR_GEX_LHAND_LAST)
    {
        return gdl;
    }
    for (i = 0; i < 3; i++)
    {
        x[i] = w->m[0][i] / lx;
        y[i] = w->m[1][i] / ly;
    }
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
    /* GE-X's units against the watch's: 0.085 cm, and 26 cm to 2392 (bondview2.c), at the watch's size */
    k = lx * (0.085f * 2392.0f / 26.0f) / (t[3] > 0.1f ? t[3] : 1.0f);
    u = k / 0.085f;
    for (i = 0; i < 3; i++)
    {
        f.m[0][i] = -z[i] * k;
        f.m[1][i] = y[i] * k;
        f.m[2][i] = x[i] * k;
        f.m[3][i] = w->m[3][i] - (t[0] * x[i] + t[1] * y[i] + t[2] * z[i]) * u - GEVR_GEX_CUFF_Z * x[i] * k;
    }
    f.m[0][3] = f.m[1][3] = f.m[2][3] = 0.0f;
    f.m[3][3] = 1.0f;
    gevrGexRigidInverse(&s_gevrGexOffChain[GEVR_GEX_LHAND_ARM], &inv);
    matrix_4x4_multiply(&f, &inv, &wrist);

    n = hdr->numMatrices;
    m = (Mtxf *) dynAllocate(n * (s32) sizeof(Mtxf));
    for (j = 0; j < n; j++)
    {
        if (j >= GEVR_GEX_LHAND_FIRST && j <= GEVR_GEX_LHAND_LAST)
        {
            matrix_4x4_multiply(&wrist, &s_gevrGexOffChain[j], &m[j]);
        }
        else
        {
            m[j] = wrist;   /* the right hand's joints: its mesh is switched off */
        }
    }
    modelInit(&s_gevrGexHandModel, hdr, s_gevrGexHandRw);
    for (i = 0; i < hdr->numSwitches; i++)
    {
        s32 *visible = hdr->Switches[i] != NULL ? (s32 *) modelGetNodeRwData(&s_gevrGexHandModel, hdr->Switches[i]) : NULL;

        if (visible != NULL)
        {
            *visible = i == GEVR_GEX_HAND_SW_LEFT;
        }
    }
    s_gevrGexHandModel.render_pos = (RenderPosView *) m;
    renderdata = *templ;
    renderdata.gdl = gdl;
    subdraw(&renderdata, &s_gevrGexHandModel);
    bondviewTransformManyPosToViewMatrix(s_gevrGexHandModel.render_pos, n);
    return renderdata.gdl;
}
#endif

#ifdef GEVR
/*
 * A mod's model for a hand's gun (mod.weapon.model, gevr_modgame.c): when the
 * local player's hand draws item, assets/models/<name> from the run's mod in
 * place of the item's cartridge model, built over the item's header (its
 * switches, textures and skeleton), as assets/models' replacements are; in
 * place of GoldenEye X's and Bean's for that hand. A file that doesn't load
 * leaves the cartridge's (ob.c logs why). The choices are only a table:
 * each tick, a hand showing another model than its gun's choice loads its gun
 * again (gevrModGunReconcile), so setting one, clearing one and the reset (a
 * new mission, a mod stopped) never touch a player that may be gone.
 */
#include "gevr_modaction.h"
#include "gevr_modassets.h"
#include "gevr_modmesh.h"
#define GEVR_MODGUN_NAME 64
static char s_gevrModGun[2][ITEM_IDS_MAX][GEVR_MODGUN_NAME];
static Mtxf s_gevrModGunFit[2][ITEM_IDS_MAX];
static u8 s_gevrModGunHasFit[2][ITEM_IDS_MAX];
static f32 s_gevrModGunMuzzle[2][ITEM_IDS_MAX][3];
static u8 s_gevrModGunHasMuzzle[2][ITEM_IDS_MAX];
static f32 s_gevrModGunSupport[2][ITEM_IDS_MAX][3];
static u8 s_gevrModGunHasSupport[2][ITEM_IDS_MAX];
static GevrModGunParts s_gevrModGunPartsFor[2][ITEM_IDS_MAX];
static u8 s_gevrModGunHasParts[2][ITEM_IDS_MAX];
static struct
{
    const void *owner;           /* the player it was loaded for: another stage's is stale */
    char name[GEVR_MODGUN_NAME]; /* the mod's model tried at the hand's last load, "" none */
    s32 in;                      /* and loaded */
    const GevrModMesh *mesh;      /* self-contained model (the stock skeleton still poses the hand) */
} s_gevrModGunShown[MAX_PLAYER_COUNT][2];

static const char *gevrModGunModelFor(s32 hand, s32 item)
{
    if (hand < 0 || hand > 1 || item <= ITEM_UNARMED || item >= ITEM_IDS_MAX || !s_gevrModGun[hand][item][0]
        || (netIsActive() && get_cur_playernum() != netGetLocalSlot()))
    {
        return NULL;   /* the local human's hands only */
    }
    return s_gevrModGun[hand][item];
}

static s32 gevrModGunShownOk(s32 p, s32 hand)
{
    return g_CurrentPlayer != NULL && p >= 0 && p < MAX_PLAYER_COUNT && hand >= 0 && hand <= 1
        && s_gevrModGunShown[p][hand].owner == g_CurrentPlayer;
}

/* the hand's gun is drawn with a mod's model now (bondview2.c gevrFitLook, gevr_modgame.c) */
s32 gevrModGunHeld(s32 hand)
{
    const s32 p = get_cur_playernum();

    return gevrModGunShownOk(p, hand) && s_gevrModGunShown[p][hand].in;
}

const GevrModMesh *gevrModGunMesh(s32 hand)
{
    const s32 p = get_cur_playernum();
    return gevrModGunShownOk(p, hand) ? s_gevrModGunShown[p][hand].mesh : NULL;
}

/* A new fit for the same file takes effect at the next draw. A different
 * file or item still loading must not borrow a fit from the pending choice. */
static s32 gevrModGunFittedItem(s32 hand)
{
    const s32 p = get_cur_playernum();
    if (!gevrModGunShownOk(p, hand) || s_gevrModGunShown[p][hand].mesh == NULL) return -1;
    const s32 item = g_CurrentPlayer->hand_item[hand];
    const char *name = gevrModGunModelFor(hand, item);
    return name != NULL && strcmp(name, s_gevrModGunShown[p][hand].name) == 0 ? item : -1;
}

const Mtxf *gevrModGunFrame(s32 hand)
{
    const s32 item = gevrModGunFittedItem(hand);
    return item >= 0 && s_gevrModGunHasFit[hand][item] ? &s_gevrModGunFit[hand][item] : NULL;
}

s32 gevrModGunMuzzle(s32 hand, coord3d *out)
{
    const s32 item = gevrModGunFittedItem(hand);
    if (item < 0 || !s_gevrModGunHasMuzzle[hand][item]) return FALSE;
    const Mtxf *fit = s_gevrModGunHasFit[hand][item] ? &s_gevrModGunFit[hand][item] : NULL;
    gevrModMeshPoint(fit, s_gevrModGunMuzzle[hand][item], out->f);
    return TRUE;
}

s32 gevrModGunSupport(s32 hand, coord3d *out)
{
    const s32 item = gevrModGunFittedItem(hand);
    if (item < 0 || !s_gevrModGunHasSupport[hand][item]) return FALSE;
    const Mtxf *fit = s_gevrModGunHasFit[hand][item] ? &s_gevrModGunFit[hand][item] : NULL;
    gevrModMeshPoint(fit, s_gevrModGunSupport[hand][item], out->f);
    return TRUE;
}

/*
 * A pack gun's moving parts (gevr_modaction.h): each hand's action, opened by
 * the same shot that opens GoldenEye's slide (sub_GAME_7F05E808) and stepped
 * by its rule each tick, with the hand rack's pull (bondview2.c).
 */
static GevrModAction s_gevrModAction[MAX_PLAYER_COUNT][2];
static u8 s_gevrModShot[MAX_PLAYER_COUNT][2];   /* a shot this tick, for gun parts with their own timing */
extern f32 gevrRackPullShare(s32 hand);   /* bondview2.c */
extern s32 gevrModGameShotInterval(s32 item);   /* gevr_modgame.c */

static GevrModAction *gevrModGunAction(s32 hand)
{
    const s32 p = get_cur_playernum();
    return p >= 0 && p < MAX_PLAYER_COUNT && hand >= 0 && hand <= 1 ? &s_gevrModAction[p][hand] : NULL;
}

/* the body's own timing, NULL for GoldenEye's */
static const GevrModActionTiming *gevrModGunTiming(s32 hand)
{
    const s32 item = gevrModGunFittedItem(hand);
    return item >= 0 && s_gevrModGunHasParts[hand][item] ? &s_gevrModGunPartsFor[hand][item].timing : NULL;
}

void gevrModGunActionShot(s32 hand)
{
    GevrModAction *a = gevrModGunAction(hand);
    if (a != NULL)
    {
        gevrModActionShot(a, g_CurrentPlayer->hand_item[hand]);
        s_gevrModShot[get_cur_playernum()][hand] = TRUE;
    }
}

static void gevrModGunActionTick(s32 hand)
{
    GevrModAction *a = gevrModGunAction(hand);
    const s32 item = gevrModGunFittedItem(hand);
    const s32 holdOpen = item < 0 || !s_gevrModGunHasParts[hand][item] || s_gevrModGunPartsFor[hand][item].holdOpen;
    const s32 held = g_CurrentPlayer->hand_item[hand];
    const s32 interval = gevrModGameShotInterval(held);
    const s32 loaded = g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;
    int open, close;
    if (a == NULL || (netIsActive() && get_cur_playernum() != netGetLocalSlot())) return;   /* a copy: below */
    gevrModActionTicks(gevrModGunTiming(hand), interval, &open, &close);
    gevrModActionStep(a, held, g_GlobalTimerDelta, loaded, holdOpen, open, close);
    /* gun parts with timing of their own step beside it (gevr_modattach.c) */
    gevrModAttachActionTick(hand, held, s_gevrModShot[get_cur_playernum()][hand], g_GlobalTimerDelta, loaded, holdOpen, interval);
    s_gevrModShot[get_cur_playernum()][hand] = FALSE;
}

/* another player's copy (#335), each tick: its pack parts move with the
 * shots its own gun fires here (gunfire.c fires it as the owner's trigger
 * says, at the gun's own rate), by that player's timing as it was told
 * (gevr_modattach.c); asked before the hand's buffer is, as a low-memory
 * copy's left hand has none */
static void gevrModGunCopyActionTick(s32 hand)
{
    const s32 p = get_cur_playernum();
    s32 held;
    if (!netIsActive() || p == netGetLocalSlot() || p < 0 || p >= MAX_PLAYER_COUNT || hand < 0 || hand > 1) return;
    held = g_CurrentPlayer->hands[hand].weaponnum;   /* its owner's, as net_player_sync.c gives it */
    gevrModAttachRemoteActionTick(p, hand, held, s_gevrModShot[p][hand], g_GlobalTimerDelta, gevrModGameShotInterval(held));
    s_gevrModShot[p][hand] = FALSE;
}

f32 gevrModGunActionShare(s32 hand, s32 handle)
{
    const GevrModAction *a = gevrModGunAction(hand);
    if (a == NULL || a->item != g_CurrentPlayer->hand_item[hand]) a = NULL;
    return gevrModActionShare(a, gevrRackPullShare(hand), handle, gevrModGunTiming(hand));
}

const GevrModGunParts *gevrModGunParts(s32 hand, f32 offset[GEVR_MODPART_GROUPS][3])
{
    const s32 item = gevrModGunFittedItem(hand);
    const GevrModGunParts *parts;
    s32 group, axis;
    if (item < 0 || !s_gevrModGunHasParts[hand][item]) return NULL;
    parts = &s_gevrModGunPartsFor[hand][item];
    for (group = 0; group < GEVR_MODPART_GROUPS; ++group) {
        const f32 share = gevrModGunActionShare(hand, group == GEVR_MODPART_HANDLE);
        for (axis = 0; axis < 3; ++axis) offset[group][axis] = share * parts->travel[group][axis];
    }
    return parts;
}

/* each tick: a hand showing another model than its gun's choice loads it
 * again, as gevrUnarmedModelUpdate queues the club's replacement */
static void gevrModGunReconcile(s32 hand)
{
    const s32 p = get_cur_playernum();
    const char *want, *shown;
    s32 item;

    if (g_CurrentPlayer->lock_hand_model[hand] || g_CurrentPlayer->hand_invisible[hand] < 0)
    {
        return;   /* already loading, or held as it is */
    }
    item = g_CurrentPlayer->hand_item[hand];
    want = gevrModGunModelFor(hand, item);
    shown = gevrModGunShownOk(p, hand) ? s_gevrModGunShown[p][hand].name : "";
    if (strcmp(want != NULL ? want : "", shown) != 0)
    {
        g_CurrentPlayer->field_2A44[hand] = item;
        g_CurrentPlayer->hand_invisible[hand] = -3;
    }
}

/* the pack gun body the current player's hand draws now (#335: the others
 * draw it on this player's copy): its file, the item, its fit, its authored
 * muzzle and its moving parts; FALSE when the hand draws a cartridge model */
s32 gevrModGunBodyNow(s32 hand, char *name, s32 cap, s32 *item, f32 fit[4][4], s32 *fitted, f32 muzzle[3], s32 *muzzled,
                      GevrModGunParts *parts, s32 *hasParts)
{
    const s32 p = get_cur_playernum();
    const s32 at = gevrModGunFittedItem(hand);

    if (at < 0 || cap <= 0) return FALSE;
    snprintf(name, (size_t)cap, "%s", s_gevrModGunShown[p][hand].name);
    *item = at;
    *fitted = s_gevrModGunHasFit[hand][at];
    if (*fitted) memcpy(fit, s_gevrModGunFit[hand][at].m, sizeof(s_gevrModGunFit[hand][at].m));
    *muzzled = s_gevrModGunHasMuzzle[hand][at];
    if (*muzzled) memcpy(muzzle, s_gevrModGunMuzzle[hand][at], sizeof(s_gevrModGunMuzzle[hand][at]));
    *hasParts = s_gevrModGunHasParts[hand][at];
    if (*hasParts) *parts = s_gevrModGunPartsFor[hand][at];
    return TRUE;
}

void gevrModGunModelSet(s32 hand, s32 item, const char *name, const float frame[4][4], const float muzzle[3], const float support[3],
                        const GevrModGunParts *parts)
{
    if (hand >= 0 && hand <= 1 && item > ITEM_UNARMED && item < ITEM_IDS_MAX)
    {
        snprintf(s_gevrModGun[hand][item], GEVR_MODGUN_NAME, "%s", name != NULL ? name : "");
        s_gevrModGunHasFit[hand][item] = name != NULL && frame != NULL;
        if (s_gevrModGunHasFit[hand][item]) {
            memcpy(s_gevrModGunFit[hand][item].m, frame, sizeof(s_gevrModGunFit[hand][item].m));
        }
        s_gevrModGunHasMuzzle[hand][item] = name != NULL && muzzle != NULL;
        if (s_gevrModGunHasMuzzle[hand][item]) {
            memcpy(s_gevrModGunMuzzle[hand][item], muzzle, sizeof(s_gevrModGunMuzzle[hand][item]));
        }
        s_gevrModGunHasSupport[hand][item] = name != NULL && support != NULL;
        if (s_gevrModGunHasSupport[hand][item]) {
            memcpy(s_gevrModGunSupport[hand][item], support, sizeof(s_gevrModGunSupport[hand][item]));
        }
        s_gevrModGunHasParts[hand][item] = name != NULL && parts != NULL;
        if (s_gevrModGunHasParts[hand][item]) {
            s_gevrModGunPartsFor[hand][item] = *parts;
        }
    }
}

void gevrModGunModelReset(void)
{
    s32 p, hand;
    memset(s_gevrModGun, 0, sizeof(s_gevrModGun));
    memset(s_gevrModGunHasFit, 0, sizeof(s_gevrModGunHasFit));
    memset(s_gevrModGunHasMuzzle, 0, sizeof(s_gevrModGunHasMuzzle));
    memset(s_gevrModGunHasSupport, 0, sizeof(s_gevrModGunHasSupport));
    memset(s_gevrModGunHasParts, 0, sizeof(s_gevrModGunHasParts));
    for (p = 0; p < MAX_PLAYER_COUNT; ++p) {
        for (hand = 0; hand < 2; ++hand) {
            if (s_gevrModGunShown[p][hand].mesh != NULL) s_gevrModGunShown[p][hand].in = FALSE;
            s_gevrModGunShown[p][hand].mesh = NULL;
        }
    }
    gevrModMeshReset();
}
#endif

void used_to_load_1st_person_model_on_demand(GUNHAND hand)
{
    u32              size_buffer_weapon;
    s8              *ptr_item_text;
    ModelFileHeader *ptr_weapon_model;
    u8              *buffer_weapon;
    enum ITEM_IDS    item;
#ifdef GEVR
    const char      *gevrModTried = NULL;   /* a mod's model tried at this load (mod.weapon.model) */
    const GevrModMesh *gevrMesh = NULL;
    s32              gevrModUsed = FALSE;
#endif

#ifdef GEVR
    gevrModGunCopyActionTick(hand);   /* another player's copy, even a hand without a buffer */
#endif
    if (!g_CurrentPlayer->ptr_hand_weapon_buffer[hand]) return;
#ifdef GEVR
    gevrModGunActionTick(hand);
    gevrModGunReconcile(hand);
#endif

    if ((g_CurrentPlayer->hand_invisible[hand] < 0) && (g_CurrentPlayer->lock_hand_model[hand] == 0))
    {
        if ((g_CurrentPlayer->hand_invisible[hand] < -2) || (g_CurrentPlayer->hand_item[hand] == ITEM_UNARMED))
        {
            item             = g_CurrentPlayer->field_2A44[hand];
#ifdef GEVR
            gevrGexHandSet(hand, NULL);   /* until gevrGexGunPrepare says otherwise */
#endif
            ptr_item_text    = (s8 *)get_ptr_item_text_call_line(item);
            ptr_weapon_model = get_ptr_weapon_model_header_line(item);

            if ((ptr_item_text != NULL) && (ptr_weapon_model != NULL))
            {
                buffer_weapon      = getPlayerWeaponBufferForHand(hand);
                size_buffer_weapon = getSizeBufferWeaponInHand(hand);

                g_CurrentPlayer->copy_of_body_obj_header[hand] = *ptr_weapon_model;

                if (item == ITEM_SUIT_LF_HAND)
                {
#ifdef GEVR
                    /* D45 (gepc-ref): Csuit_lf_handZ expands to 0x16F9C. */
                    texInitPool(&g_CurrentPlayer->item_related[hand], buffer_weapon + 0x18000, size_buffer_weapon - 0x18000);
                    load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, 0x18000, &g_CurrentPlayer->item_related[hand]);
#else
                    texInitPool(&g_CurrentPlayer->item_related[hand], buffer_weapon + 0xBD70, size_buffer_weapon + 0xFFFF4290);
                    load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, 0xBD70, &g_CurrentPlayer->item_related[hand]);
#endif
                }
                else if ((item == ITEM_TRIGGER) || (GEVR_ITEM_AS(item) == ITEM_WATCHLASER))
                {
#ifdef GEVR
                    /* GoldenEye X's watch rig (user: the watch laser kept GoldenEye's arm,
                     * this branch never asked for it): built as a gun's, in a gun's room
                     * (gevrGexGunPrepare checks it fits); else GoldenEye's own arm */
                    gevrGexGunPrepare(hand, item, &g_CurrentPlayer->copy_of_body_obj_header[hand]);
                    if (gevrGexHeld(hand))
                    {
                        texInitPool(&g_CurrentPlayer->item_related[hand], &buffer_weapon[D_80032464[hand]], size_buffer_weapon - D_80032464[hand]);
                        load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, D_80032464[hand], &g_CurrentPlayer->item_related[hand]);
                        gevrGexGunDone();
                        if (hand == GUNRIGHT && !(netIsActive() && get_cur_playernum() != netGetLocalSlot()))
                        {
                            gevrGexOffCache(&g_CurrentPlayer->copy_of_body_obj_header[hand]);
                        }
                    }
                    else
                    {
                    gevrGexGunDone();
                    /* D45 (gepc-ref): GtriggerZ / GwatchlaserZ expand to 0x16030. */
                    texInitPool(&g_CurrentPlayer->item_related[hand], buffer_weapon + 0x17000, size_buffer_weapon - 0x17000);
                    load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, 0x17000, &g_CurrentPlayer->item_related[hand]);
                    }
#else
                    texInitPool(&g_CurrentPlayer->item_related[hand], buffer_weapon + 0xAFD0, size_buffer_weapon + 0xFFFF5030);
                    load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, 0xAFD0, &g_CurrentPlayer->item_related[hand]);
#endif
                }
                else
                {
                    texInitPool(&g_CurrentPlayer->item_related[hand], &buffer_weapon[D_80032464[hand]], size_buffer_weapon - D_80032464[hand]);
#ifdef GEVR
                    /* a mod's model for this hand's gun (mod.weapon.model), in GoldenEye X's place */
                    gevrModTried = gevrModGunModelFor(hand, item);
                    const int packModel = gevrModMeshLoad(gevrModTried, &gevrMesh);
                    gevrModAssetPendingName = packModel == 0 ? gevrModTried : NULL;
                    gevrModAssetPendingUsed = FALSE;
                    if (gevrModTried == NULL)
                    {
                        gevrGexGunPrepare(hand, item, &g_CurrentPlayer->copy_of_body_obj_header[hand]);
                    }
#endif
                    load_object_fill_header(&g_CurrentPlayer->copy_of_body_obj_header[hand], (u8 *)ptr_item_text, buffer_weapon, D_80032464[hand], &g_CurrentPlayer->item_related[hand]);
#ifdef GEVR
                    gevrModUsed = gevrMesh != NULL || (gevrModTried != NULL && gevrModAssetPendingUsed);
                    gevrModAssetPendingName = NULL;
                    gevrGexGunDone();
                    /* the new gun's empty off hand now, not at its first draw after the switch */
                    if (hand == GUNRIGHT && gevrGexHeld(GUNRIGHT)
                        && !(netIsActive() && get_cur_playernum() != netGetLocalSlot()))
                    {
                        gevrGexOffCache(&g_CurrentPlayer->copy_of_body_obj_header[hand]);
                    }
                    /* the prop the hand holds as this gun's payload, loaded as GoldenEye loads a projectile's */
                    if (gevrGexHeld(hand) && gevrGexWeaponForHand(hand)->payloadProp > 0)
                    {
                        extern s32 modelLoad(s32 modelid);

                        modelLoad(gevrGexWeaponForHand(hand)->payloadProp);
                    }
#endif
                }
            }

            g_CurrentPlayer->hand_invisible[hand] = 1;
            g_CurrentPlayer->hand_item[hand]      = item;
            g_CurrentPlayer->field_2A44[hand]     = -1;
#ifdef GEVR
            {
                /* what this hand shows now: tried, even when its file fell back to the cartridge's, so a
                 * broken one isn't tried every tick (gevrModGunReconcile) */
                const s32 p = get_cur_playernum();

                if (p >= 0 && p < MAX_PLAYER_COUNT)
                {
                    s_gevrModGunShown[p][hand].owner = g_CurrentPlayer;
                    snprintf(s_gevrModGunShown[p][hand].name, GEVR_MODGUN_NAME, "%s", gevrModTried != NULL ? gevrModTried : "");
                    s_gevrModGunShown[p][hand].in = gevrModUsed;
                    s_gevrModGunShown[p][hand].mesh = gevrMesh;
                }
            }
#endif
        }
        else
        {
            g_CurrentPlayer->hand_invisible[hand]--;
        }
    }
}


// Called by unused functions.
ITEM_IDS sub_GAME_7F05D334(ITEM_IDS item, s32 arg1)
{
    while (arg1 > 0)
    {
        do
        {
            item = (item + 1) % ITEM_BOMBCASE;
        } while (bondinvItemAvailable(item) == 0);
        arg1--;
    }

    while (arg1 < 0)
    {
        do
        {
            item--;
            if (item < 0)
            {
                item = 0x20 - (-(item + 1) % ITEM_BOMBCASE);
            }
        } while (bondinvItemAvailable(item) == 0);
        arg1++;
    }

    return item;
}


ITEM_IDS get_next_weapon_in_cycle_for_hand(GUNHAND hand, s32 direction)
{
	if (g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_SWITCH_LOWER) 
    {
		if (
			(direction < 0 && (g_CurrentPlayer->hands[hand].field_8B8 > 0)) ||
			(direction > 0 && (g_CurrentPlayer->hands[hand].field_8B8 < 0)) ) 
        {
			return getCurrentPlayerWeaponId(hand);
		}
		else 
        {
			return g_CurrentPlayer->hands[hand].weapon_next_weapon;
		}

    }
    
    if (g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP) 
    {
        return g_CurrentPlayer->hands[hand].weapon_next_weapon;
    }

    return getCurrentPlayerWeaponId(hand);
}


void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection)
{
#ifdef GEVR
    extern s32 g_gevrStereo;
    extern s32 gevrMissionItemClaimed(s32 hand, s32 item);

    /* The watch laser has fixed roles even when picked with the off hand. */
    if (g_gevrStereo && GEVR_ITEM_AS(nextWeapon) == ITEM_WATCHLASER)
    {
        gunRequestHandWeaponChange(GUNLEFT, ITEM_UNARMED, cycleDirection);
        hand = GUNRIGHT;
    }
    /* Recheck stale wheel/body picks and back-to-back requests from both hands. */
    if (g_gevrStereo && gevrMissionItemClaimed(hand, nextWeapon)) return;
    if (g_gevrStereo && hand == GUNLEFT && nextWeapon != ITEM_UNARMED)
    {
        struct hand *primary = &g_CurrentPlayer->hands[GUNRIGHT];
        s32 selected = primary->weapon_animation_trigger ? primary->weapon_next_weapon
            : get_next_weapon_in_cycle_for_hand(GUNRIGHT, 0);
        if (GEVR_ITEM_AS(selected) == ITEM_WATCHLASER)
            gunRequestHandWeaponChange(GUNRIGHT, ITEM_FIST, cycleDirection);
    }
#endif
    if ((g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_SWITCH_LOWER) || (g_CurrentPlayer->hands[hand].weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP))
    {
        g_CurrentPlayer->hands[hand].field_8B0 = g_CurrentPlayer->hands[hand].field_890;

#ifdef VERSION_EU
        if (getPlayerCount() == 1) {
            g_CurrentPlayer->hands[hand].field_8B0 += 0xE;
        } else {
            g_CurrentPlayer->hands[hand].field_8B0 += 0xA;
        }
#else
        if (getPlayerCount() == 1) {
            g_CurrentPlayer->hands[hand].field_8B0 += 0x11;
        } else {
            g_CurrentPlayer->hands[hand].field_8B0 += 0xD;
        }
#endif
    }

    /* A tap can reverse a queued request before its lowering tick starts. */
    s32 selected = get_next_weapon_in_cycle_for_hand(hand, 0);
#ifdef GEVR
    extern s32 g_gevrStereo;
    if (g_gevrStereo && g_CurrentPlayer->hands[hand].weapon_animation_trigger)
        selected = g_CurrentPlayer->hands[hand].weapon_next_weapon;
#endif
    if (selected != nextWeapon)
    {
        if ((g_CurrentPlayer->hands[hand].weapon_action_state != GUN_ANIM_STATE_SWITCH_LOWER) && (g_CurrentPlayer->hands[hand].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP))
        {
            g_CurrentPlayer->hands[hand].weapon_current_animation = 5;
        }

        g_CurrentPlayer->hands[hand].weapon_next_weapon = nextWeapon;
        g_CurrentPlayer->hands[hand].weapon_animation_trigger = 1;
        g_CurrentPlayer->hands[hand].field_8B8 = cycleDirection;
    }
}


// Unused
void sub_GAME_7F05D610(GUNHAND hand)
{
    gunRequestHandWeaponChange(hand, sub_GAME_7F05D334(get_next_weapon_in_cycle_for_hand(hand, 0), 1), 0);
}


// Unused
void sub_GAME_7F05D650(GUNHAND hand)
{
    gunRequestHandWeaponChange(hand, sub_GAME_7F05D334(get_next_weapon_in_cycle_for_hand(hand, 0), -1), 0);
}


void sub_GAME_7F05D690(void)
{
    currentPlayerEquipWeaponWrapper(GUNRIGHT, g_CurrentPlayer->hands[GUNRIGHT].previous_weapon);
    currentPlayerEquipWeaponWrapper(GUNLEFT, g_CurrentPlayer->hands[GUNLEFT].previous_weapon);
}


void advance_through_inventory(void)
{
    ITEM_IDS nextright;
    ITEM_IDS nextleft;

    nextright = get_next_weapon_in_cycle_for_hand(GUNRIGHT, 1);
    nextleft = get_next_weapon_in_cycle_for_hand(GUNLEFT, 1);

    if ((nextright >= ITEM_BOMBCASE) || (nextleft >= ITEM_BOMBCASE))
    {
        nextright = g_CurrentPlayer->hands[GUNRIGHT].previous_weapon;
        nextleft = g_CurrentPlayer->hands[GUNLEFT].previous_weapon;
    }
    else
    {
        bondinvCycleForward(&nextright, &nextleft, FALSE);
    }

    gunRequestHandWeaponChange(GUNRIGHT, nextright, 1);
    gunRequestHandWeaponChange(GUNLEFT, nextleft, 1);
}


void backstep_through_inventory(void)
{
    ITEM_IDS nextright;
    ITEM_IDS nextleft;

    nextright = get_next_weapon_in_cycle_for_hand(GUNRIGHT, -1);
    nextleft = get_next_weapon_in_cycle_for_hand(GUNLEFT, -1);

    if ((nextright >= ITEM_BOMBCASE) || (nextleft >= ITEM_BOMBCASE))
    {
        nextright = g_CurrentPlayer->hands[GUNRIGHT].previous_weapon;
        nextleft = g_CurrentPlayer->hands[GUNLEFT].previous_weapon;
    }
    else
    {
        bondinvCycleBackward(&nextright, &nextleft, FALSE);
    }

    gunRequestHandWeaponChange(GUNRIGHT, nextright, -1);
    gunRequestHandWeaponChange(GUNLEFT, nextleft, -1);
}

void autoadvance_on_deplete_all_ammo(void)
{
#ifdef GEVR
    extern s32 g_gevrStereo;
    if (gevrGexMinesHold(GUNRIGHT))
    {
        return;   /* GE-X's remote mines: the watch detonates them, the hand stays */
    }
    if (g_gevrStereo)
    {
        gevrAutoAdvanceHand(GUNRIGHT);
        gevrAutoAdvanceHand(GUNLEFT);
        return;
    }
#endif

	ITEM_IDS nextright;
	ITEM_IDS nextleft;
	ITEM_IDS duperight;
	ITEM_IDS dupeleft;

    nextright = get_next_weapon_in_cycle_for_hand(GUNRIGHT, 1);
    duperight = nextright;

    nextleft = get_next_weapon_in_cycle_for_hand(GUNLEFT, 1);
    dupeleft = nextleft;

    if ((duperight >= ITEM_BOMBCASE) || (dupeleft >= ITEM_BOMBCASE))
    {
        duperight = g_CurrentPlayer->hands[GUNRIGHT].previous_weapon;
        dupeleft = g_CurrentPlayer->hands[GUNLEFT].previous_weapon;
    }
    else if ((duperight == ITEM_REMOTEMINE) && ((bondinvItemAvailable(ITEM_TRIGGER)))
#ifdef GEVR
             && !VrGexGuns   /* GE-X's remote mines detonate themselves: no Detonator */
#endif
             )
    {
        duperight = ITEM_TRIGGER;
        dupeleft = ITEM_UNARMED;
    }
    else
    {
        bondinvCycleForward(&duperight, &dupeleft, TRUE);

        if ((duperight < nextright) || ((duperight == nextright) && (nextleft >= dupeleft)))
        {
			duperight = nextright;
			dupeleft = nextleft;
			bondinvCycleBackward(&duperight, &dupeleft, TRUE);
        }
    }

    gunRequestHandWeaponChange(GUNRIGHT, duperight, 1);
    gunRequestHandWeaponChange(GUNLEFT, dupeleft, 1);
}

s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon) {
    g_CurrentPlayer->hands[hand].weapon_current_animation = 5;
    g_CurrentPlayer->hands[hand].weapon_next_weapon = next_weapon;
    g_CurrentPlayer->hands[hand].weapon_animation_trigger = 0;
}

void attempt_reload_item_in_hand(GUNHAND hand) {
    s32 ammo_type = get_ammo_type_for_weapon(getCurrentPlayerWeaponId(hand));
    if (ammo_type != 0) {
        if (g_CurrentPlayer->hands[hand].weapon_current_animation == 0) {
            g_CurrentPlayer->hands[hand].weapon_current_animation = 9;
        }
    }
}

ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand) {
    return g_CurrentPlayer->hands[hand].weaponnum;
}

void draw_item_in_hand(GUNHAND hand, s32 next_weapon) {
	g_CurrentPlayer->hands[hand].weapon_current_animation = 0xE;
	g_CurrentPlayer->hands[hand].weapon_next_weapon = next_weapon;
}

ITEM_IDS get_item_in_hand_or_watch_menu(GUNHAND hand) {
	if (g_CurrentPlayer->hands[hand].weaponnum_watchmenu >= 0) {
		return g_CurrentPlayer->hands[hand].weaponnum_watchmenu;
	} else {
		return g_CurrentPlayer->hands[hand].weaponnum;
	}
}

void sub_GAME_7F05DA8C(GUNHAND hand, ITEM_IDS weaponnum_watchmenu) {
    place_item_in_hand_swap_and_make_visible(hand, weaponnum_watchmenu);
	g_CurrentPlayer->hands[hand].weaponnum_watchmenu = weaponnum_watchmenu;
}

void sub_GAME_7F05DAE4(GUNHAND hand) {
    if (g_CurrentPlayer->hands[hand].weaponnum_watchmenu >= 0) {
        place_item_in_hand_swap_and_make_visible(hand, g_CurrentPlayer->hands[hand].weaponnum);
		g_CurrentPlayer->hands[hand].weaponnum_watchmenu = -1;
    }
}


void currentPlayerUnEquipWeaponWrapper(enum GUNHAND hand, enum ITEM_IDS weapid)
{
    enum ITEM_IDS weapon_num;
    s32 ammo_type;

    weapon_num = g_CurrentPlayer->hands[hand].weaponnum;
    ammo_type = get_ammo_type_for_weapon(weapon_num);

#ifdef GEVR
    /* Store before loading another model clears its magazine gesture state. */
    extern s32 gevrReloadStow(s32 hand, s32 item);
    gevrReloadStow(hand, weapon_num);
#endif

    if (g_CurrentPlayer->hands[hand].weaponnum_watchmenu < 0)
    {
        place_item_in_hand_swap_and_make_visible(hand, weapid);
    }

    if (g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine > 0)
    {
        g_CurrentPlayer->ammoheldarr[ammo_type] += g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;
    }

    if (weapon_num < ITEM_BOMBCASE)
    {
        g_CurrentPlayer->hands[hand].previous_weapon = weapon_num;
    }

#ifdef GEVR
    if (gevrTpPlayerHasBody())   /* or a third-person body */
#else
    if (getPlayerCount() >= 2)
#endif
    {
        sub_GAME_7F09B368(hand);
    }

    sub_GAME_7F05FB00(hand);
    g_CurrentPlayer->hands[hand].weaponnum = weapid;
    g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine = 0;
    g_CurrentPlayer->hands[hand].field_A4C = 0;
    g_CurrentPlayer->hands[hand].field_A50 = 0;
    bondinvDetermineEquippedItem();
}


s8 get_hands_firing_status(GUNHAND hand) {
    return g_CurrentPlayer->hands[hand].weapon_firing_status;
}

f32 sub_GAME_7F05DCB8(GUNHAND hand) {
	return g_CurrentPlayer->hands[hand].field_A34;
}

/**
 * Positions the gun to the right or left side of the screen depending on which hand is holding it.
 */
f32 gunSetHorizontalOffset(GUNHAND hand)
{
	f32 offset;

	if (hand == GUNRIGHT)
	{
		offset = get_ptr_item_statistics(get_item_in_hand_or_watch_menu(GUNRIGHT))->PosX;
	}
	else
	{
		offset = -get_ptr_item_statistics(get_item_in_hand_or_watch_menu(GUNLEFT))->PosX;
	}

	return offset;
}

f32 get_item_in_hand_zoom(void) {
    if (get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_SNIPERRIFLE) {
#ifdef GEVR
        /* the screen: the N64's closest, whatever the scope zoomed to (issue #58) */
        if (g_CurrentPlayer->sniper_zoom < 7.0f) {
            return 7.0f;
        }
#endif
        return g_CurrentPlayer->sniper_zoom;
    }
    if (get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_CAMERA) {
        return g_CurrentPlayer->camera_zoom;
    }
    return get_ptr_item_statistics(get_item_in_hand_or_watch_menu(GUNRIGHT))->Zoom;
}

#ifdef GEVR
/* the sniper in either hand: in stereo the left hand can carry it, with its own scope */
static s32 gevrSniperHeld(void)
{
    extern s32 g_gevrStereo;

    return get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_SNIPERRIFLE
        || (g_gevrStereo && get_item_in_hand_or_watch_menu(GUNLEFT) == ITEM_SNIPERRIFLE);
}
#else
#define gevrSniperHeld() (get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_SNIPERRIFLE)
#endif

void camera_sniper_zoom_out(f32 zoom)
{
	if (gevrSniperHeld()) {
		g_CurrentPlayer->sniper_zoom *= (1.0f + (zoom * 0.1f));
#ifdef GEVR
		{
			/*
			 * Issue #58: in stereo no wider than the scope starts, the
			 * sniper's own zoom (4.4x). Out to the N64's 60 degrees the lens
			 * showed the world at its own size, which the eyes see round it
			 * anyway (user: "should be more zoomed than just normal").
			 */
			extern s32 g_gevrStereo;

			if (g_gevrStereo && g_CurrentPlayer->sniper_zoom > sniperrifle_stats.Zoom) {
				g_CurrentPlayer->sniper_zoom = sniperrifle_stats.Zoom;
			}
		}
#endif
		if (g_CurrentPlayer->sniper_zoom > 60.0f) {
			g_CurrentPlayer->sniper_zoom = 60.0f;
		}
	}
	else
	{
		if (get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_CAMERA) {
			g_CurrentPlayer->camera_zoom *= (1.0f + (zoom * 0.1f));
			if (g_CurrentPlayer->camera_zoom > 60.0f) {
				g_CurrentPlayer->camera_zoom = 60.0f;
			}
		}
	}
}

void camera_sniper_zoom_in(f32 zoom)
{
	if (gevrSniperHeld()) {
		g_CurrentPlayer->sniper_zoom /= (1.0f + (zoom * 0.1f));
#ifdef GEVR
		{
			/*
			 * Issue #58: in stereo on to 2.65 degrees, 25x, past the
			 * N64's 7 degrees (9.4x). That filled the screen; the lens fills
			 * a fifth of the view. 15x (4.4 degrees, the figure players
			 * quote) still was not as much as it could (user).
			 */
			extern s32 g_gevrStereo;
			f32 closest = g_gevrStereo ? 2.65f : 7.0f;

			if (g_CurrentPlayer->sniper_zoom < closest) {
				g_CurrentPlayer->sniper_zoom = closest;
			}
		}
#else
		if (g_CurrentPlayer->sniper_zoom < 7.0f) {
			g_CurrentPlayer->sniper_zoom = 7.0f;
		}
#endif
	}
	else
	{
		if (get_item_in_hand_or_watch_menu(GUNRIGHT) == ITEM_CAMERA) {
			g_CurrentPlayer->camera_zoom /= (1.0f + (zoom * 0.1f));
			if (g_CurrentPlayer->camera_zoom < 7.0f) {
				g_CurrentPlayer->camera_zoom = 7.0f;
			}
		}
	}
}

f32 gunItemGetDestructionAmount(ITEM_IDS item)
{
  return get_ptr_item_statistics(item)->DestructionAmount;
}


f32 bondwalkItemGetForceOfImpact(ITEM_IDS item)
{
	return get_ptr_item_statistics(item)->ForceOfImpact;
}

/**
 * Address 0x7F05DFCC
 */
s8 bondwalkItemGetAutomaticFiringRate(ITEM_IDS item) {
    return get_ptr_item_statistics(item)->AutomaticFiringRate;
}


u8 bondwalkItemGetSoundTriggerRate(ITEM_IDS item) {
    return get_ptr_item_statistics(item)->SoundTriggerRate;
}


u16 bondwalkItemGetSound(ITEM_IDS item)
{
  return get_ptr_item_statistics(item)->Sound;
}


u8 bondwalkItemGetObjectsShootThrough(ITEM_IDS item)
{
  return get_ptr_item_statistics(item)->ObjectsShootThrough;
}


s32 bondwalkItemHasAmmo(ITEM_IDS item)
{
#ifdef GEVR
    /* GE-X's remote mines (gevrGexMineDetonates): the Detonator is theirs, out of
     * the lists; the mines stay while any are out to detonate */
    if (VrGexGuns && item == ITEM_TRIGGER)
    {
        return 0;
    }
    if (gevrReloadStoredRounds(GUNRIGHT, item) > 0 || gevrReloadStoredRounds(GUNLEFT, item) > 0) return 1;
    if (VrGexGuns && item == ITEM_REMOTEMINE && get_ammo_count_for_weapon(item) <= 0
        && bondinvItemAvailable(ITEM_TRIGGER) && gevrGexRemoteMinesOut())
    {
        return 1;
    }
#endif
    if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_HAS_AMMO) != 0)
    {
        if ((get_ammo_type_for_weapon(item) == 0) || (get_ammo_count_for_weapon(item) > 0))
        {
            return 1;
        }
    }
    return 0;
}


u32 bondwalkItemCheckBitflags(ITEM_IDS item, u32 mask)
{
  return ((get_ptr_item_statistics(item)->BitFlags & mask) != 0);
}


void gunSetBondWeaponSway(f32 breathing, f32 arg1, f32 arg2, f32 arg3)
{
    f32 dampt[2];
    s32 i;
    u32 unused[2];
    f32 sp50 = arg2;
    f32 sp4c;
    u32 stack2;
    f32 minbreathing;

    if (sp50 < 0.0f) { sp50 = -sp50; }

    if (arg1 > 0.8f)
    {
        g_CurrentPlayer->gunposamplitude = 1.0f;
    }
    else
    {
        if (arg1 > 0.1f)
        {
            f32 tmp = (1.0f - cosf((arg1 - 0.1f) * M_TAU_F / 2.8f));
            g_CurrentPlayer->gunposamplitude = 0.8f * tmp + 0.2f;
        }
        else
        {
            g_CurrentPlayer->gunposamplitude = 0.1f;
        }
    }

    if (g_CurrentPlayer->gunposamplitude < (bondviewGetBondBreathing() * 0.3f))
    {
        g_CurrentPlayer->gunposamplitude = bondviewGetBondBreathing() * 0.3f;
    }

    if (g_CurrentPlayer->gunposamplitude < 0.5f * sp50)
    {
        g_CurrentPlayer->gunposamplitude = 0.5f * sp50;
    }

    for (i = 0; i < g_ClockTimer; i++)
    {
        g_CurrentPlayer->field_1080 = (g_CurrentPlayer->field_1080 * (PAL ? 0.9403f : 0.95f)) + g_CurrentPlayer->gunposamplitude;
    }

    g_CurrentPlayer->gunposamplitude = g_CurrentPlayer->field_1080 * (PAL ? 0.059700012f : 0.050000012f);

    minbreathing = 0.016666668f * sp50;
    if (breathing < minbreathing)
    {
        breathing = minbreathing;
    }

    for (i = 0; i < g_ClockTimer; i++)
    {
        g_CurrentPlayer->field_107C = (g_CurrentPlayer->field_107C * (PAL ? 0.9403f : 0.95f)) + breathing;
    }

    breathing = g_CurrentPlayer->field_107C * (PAL ? 0.059700012f : 0.050000012f);

    sp4c = breathing * g_GlobalTimerDelta;
    dampt[0] = g_CurrentPlayer->hands[0].dampt + sp4c;

    while (dampt[0] >= 1.0f)
    {
        bgunCalculateBlend(GUNRIGHT);
        dampt[0] -= 1.0f;
        g_CurrentPlayer->syncoffset++;
    }

    g_CurrentPlayer->synccount += g_GlobalTimerDelta;

    if (g_CurrentPlayer->synccount > 60.0f)
    {
        g_CurrentPlayer->synccount = 0.0f;
        g_CurrentPlayer->syncchange = (RANDOMFRAC() - 0.5f) * 0.2f / 60.0f;
    }

    if (g_CurrentPlayer->syncchange + sp4c > 0.0f)
    {
        g_CurrentPlayer->gunsync += g_CurrentPlayer->syncchange;
    }

    if (g_CurrentPlayer->gunsync > 0.5f)
    {
        g_CurrentPlayer->gunsync = 0.5f;
    }
    else if (g_CurrentPlayer->gunsync < -0.5f)
    {
        g_CurrentPlayer->gunsync = -0.5f;
    }
    else if (g_CurrentPlayer->gunsync < 0.1f && g_CurrentPlayer->gunsync > -0.1f)
    {
        if (g_CurrentPlayer->gunsync > 0.0f)
        {
            g_CurrentPlayer->gunsync = -0.1f;
        }
        else
        {
            g_CurrentPlayer->gunsync = 0.1f;
        }
    }

    dampt[1] = dampt[0] + g_CurrentPlayer->syncoffset + g_CurrentPlayer->gunsync;

    while (dampt[1] >= 1.0f)
    {
        bgunCalculateBlend(GUNLEFT);
        dampt[1] -= 1.0f;
        g_CurrentPlayer->syncoffset--;
    }

    for (i = 0; i < 2; i++)
    {
        g_CurrentPlayer->hands[i].dampt = dampt[i];
        g_CurrentPlayer->hands[i].weapon_theta_displacement = -1.75f * arg3;
        g_CurrentPlayer->hands[i].weapon_verta_displacement = -2.0f * arg2;
    }
}


void gunSetOffsetRelated(f32 param_1)
{
    g_CurrentPlayer->hands[GUNRIGHT].gunofs2_z = (1.0f - cosf(param_1)) * 5.0f;
    g_CurrentPlayer->hands[GUNLEFT].gunofs2_z = (1.0f - cosf(param_1)) * 5.0f;
}


f32 get_value_if_watch_is_on_hand_or_not(GUNHAND hand)
{
  if ((getCurrentPlayerWeaponId(hand) == ITEM_TRIGGER) || (GEVR_ITEM_AS(getCurrentPlayerWeaponId(hand)) == ITEM_WATCHLASER))
  {
    return 0.08726647f;
  }
  else
  {
    return 0.17453294f;
  }
}


void sub_GAME_7F05E6B4(enum GUNHAND hand, s32 arg1)
{
    if (arg1 != 0)
    {
        if (g_CurrentPlayer->hands[hand].field_A84 < get_value_if_watch_is_on_hand_or_not(hand))
        {
            g_CurrentPlayer->hands[hand].field_A84 += (0.029088823f * g_GlobalTimerDelta);
        }
        if (g_CurrentPlayer->hands[hand].field_A84 > get_value_if_watch_is_on_hand_or_not(hand)) {
            g_CurrentPlayer->hands[hand].field_A84 = get_value_if_watch_is_on_hand_or_not(hand);
        }
    }
    else
    {
        if (g_CurrentPlayer->hands[hand].field_A84 > 0.0f)
        {
            g_CurrentPlayer->hands[hand].field_A84 -= (0.017453294f * g_GlobalTimerDelta);
        }
        if (g_CurrentPlayer->hands[hand].field_A84 < 0.0f)
        {
            g_CurrentPlayer->hands[hand].field_A84 = 0.0f;
        }
    }
}


void sub_GAME_7F05E808(GUNHAND hand) {
	g_CurrentPlayer->hands[hand].field_A8C = 1;
#ifdef GEVR
	gevrModGunActionShot(hand);   /* and a pack gun's moving parts (gevr_modaction.h) */
#endif
}


void sub_GAME_7F05E83C(GUNHAND hand)
{
    f32 recoil_back;

    recoil_back = get_ptr_item_statistics(get_item_in_hand_or_watch_menu(hand))->BoltRecoilBack;

    if (g_CurrentPlayer->hands[hand].field_A8C != 0)
    {
        if (g_CurrentPlayer->hands[hand].field_A88 < recoil_back)
        {
            g_CurrentPlayer->hands[hand].field_A88 = (g_CurrentPlayer->hands[hand].field_A88 + (recoil_back * 0.25f * g_GlobalTimerDelta));

        }
        if (recoil_back <= g_CurrentPlayer->hands[hand].field_A88) {
            g_CurrentPlayer->hands[hand].field_A88 = recoil_back;
            g_CurrentPlayer->hands[hand].field_A8C = 0;
        }
    }
    else if (g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine > 0)
    {
        if (g_CurrentPlayer->hands[hand].field_A88 > 0.0f)
        {
            g_CurrentPlayer->hands[hand].field_A88 = (g_CurrentPlayer->hands[hand].field_A88 - (recoil_back * 0.16666667f * g_GlobalTimerDelta));

        }
        if (g_CurrentPlayer->hands[hand].field_A88 < 0.0f)
        {
            g_CurrentPlayer->hands[hand].field_A88 = 0.0f;
        }
    }
}


void sub_GAME_7F05E978(Model* model, s32 val)
{
    if (model->obj->Switches[8] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[8])->DisplayList.unk00 = val;
    }

    if (model->obj->Switches[9] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[9])->DisplayList.unk00 = val;
    }

    if (model->obj->Switches[10] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[10])->DisplayList.unk00 = val;
    }

    if (model->obj->Switches[11] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[11])->DisplayList.unk00 = val;
    }

    if (model->obj->Switches[12] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[12])->DisplayList.unk00 = val;
    }

    if (model->obj->Switches[13] != NULL)
    {
        modelGetNodeRwData(model, model->obj->Switches[13])->DisplayList.unk00 = val;
    }

    if (model->obj->numSwitches >= 0x24)
    {
        if (model->obj->Switches[35] != NULL)
        {
            modelGetNodeRwData(model, model->obj->Switches[35])->DisplayList.unk00 = val;
        }
    }
}


void sub_GAME_7F05EA94(Model* model, s32 val)
{
    ModelNode* switch_14;
    ModelNode* switch_15;

    if (model->obj->numSwitches >= 0x10)
    {
        switch_14 = model->obj->Switches[14];
        if (switch_14 != NULL)
        {
            // Guessing DisplayList here
            modelGetNodeRwData(model, switch_14)->DisplayList.unk00 = val;
        }

        switch_15 = model->obj->Switches[15];
        if (switch_15 != NULL)
        {
            // Guessing DisplayList here
            modelGetNodeRwData(model, switch_15)->DisplayList.unk00 = val;
        }
    }
}


/**
 * Address 0x7F05EB0C.
*/
void gunInitProjectileObject(ObjectRecord *obj, coord3d *pos, StandTile *stan, Mtxf *matrix, coord3d *velocity, Mtxf *arg5, PropRecord *owner)
{
    PropRecord *temp_s1;
    Projectile *temp_v0;

    temp_s1 = obj->prop;

    if (temp_s1 != NULL)
    {
        chrpropActivate(temp_s1);
        chrpropEnable(temp_s1);
        matrix_scalar_multiply(obj->model->scale, matrix);
        objChangeShading(obj, pos, matrix, stan);

        // loadobjectmodel.c
        setupUpdateObjectRoomPosition(obj);

        chrobjCollisionRelated(obj);
        sub_GAME_7F03FDA8(temp_s1);

        if (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)
        {
            temp_v0 = obj->projectile;
            temp_v0->flags |= 0x41;
            obj->projectile->ownerprop = owner;
            projectileSetSticky(temp_s1);
            matrix_4x4_copy(arg5, &obj->projectile->mtx);
            obj->projectile->speed.f[0] = velocity->f[0];
            obj->projectile->speed.f[1] = velocity->f[1];
            obj->projectile->speed.f[2] = velocity->f[2];
            obj->projectile->obj = obj;
            obj->projectile->unkE8 = D_80048380;
        }
    }
}


/**
 * Address: 7F05EC1C
 *
 * Determines where the projectile may safely enter the world. Ideally that is the targetpos position, but if targetpos
 * is obstructed the player's position used as a fallback. This prevents the player from launching
 * projectiles through nearby surfaces.
 */
void gunInitProjectileFromPlayer(ObjectRecord *obj, coord3d *targetpos, Mtxf *arg2, coord3d *velocity, Mtxf *arg4)
{
    PropRecord *playerprop;
    coord3d pos;
    StandTile *tile;
    u32 pad_c[2];
    f32 yhi;
    f32 ylo;
    s32 usedfallback;
    f32 stanheight;
#ifdef GEVR
    /*
     * bgFindRoomsAlongSegment reads 8 start rooms and writes up to 20 rooms
     * crossed (the 0x14 below). The N64 frame had them in pad_a's padding;
     * a host compiler lays locals out as it likes, so with rooms[2] and one
     * s32 it read past the first and wrote over the saved registers above
     * the second as soon as the throw crossed a portal. The v0.5.27 Linux
     * build kept the thrower's projectile pointer there (rbx in
     * generate_player_thrown_knife/grenade): a knife or mine thrown through
     * a doorway, or a remote player's copied throw, crashed on the next use.
     */
    u8 rooms[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    s32 sp54[0x14];
    s32 sp50;
#else
    u8 rooms[2];
    s32 pad_rooms;
    u8 pad_a[0x4c];
    s32 sp54;
    s32 sp50;
    s32 pad_sp;
#endif

    // fake
    if (obj->prop);
    if (obj->prop == NULL) {
        return;
    }

    playerprop = getCurrentPlayerProp();
    stanheight = bondviewGetPlayerStanHeight(g_CurrentPlayer);

    usedfallback = 0;

    if (targetpos->y < playerprop->pos.y) {
        yhi = playerprop->pos.y - stanheight;
        ylo = targetpos->y - stanheight;
    }
    else
    {
        yhi = targetpos->y - stanheight;
        ylo = playerprop->pos.y - stanheight;
    }

    tile = playerprop->stan;
    bondviewUpdateGuardTankFlagsRelated(playerprop, 0);

    // If there is no obstruction, spawn the projectile at the target position.
    if (stanTestLineUnobstructed(&tile, playerprop->pos.x, playerprop->pos.z, targetpos->x, targetpos->z, 0x1f, yhi, ylo, 0.0f, 1.0f))
    {
        pos.x = targetpos->x;
        pos.y = targetpos->y;
        pos.z = targetpos->z;
    }
    // Otherwise spawn it from the player's position.
    else
    {
        tile = playerprop->stan;
        pos.x = playerprop->pos.x;
        pos.y = playerprop->pos.y;
        pos.z = playerprop->pos.z;
        usedfallback = 1;
    }

    bondviewUpdateGuardTankFlagsRelated(playerprop, 1);

    gunInitProjectileObject(obj, &pos, tile, arg2, velocity, arg4, playerprop);

    if (obj->runtime_bitflags & 0x80) {
        if (usedfallback) {
            obj->projectile->flags |= PROJECTILEFLAG_00000100;
            ((coord3d *)&obj->projectile->unkd4)->x = targetpos->x;
            ((coord3d *)&obj->projectile->unkd4)->y = targetpos->y;
            ((coord3d *)&obj->projectile->unkd4)->z = targetpos->z;
        }

        rooms[0] = bondviewGetCurrentPlayersRoom();
        rooms[1] = 0xff;

#ifdef GEVR
        bgFindRoomsAlongSegment(bondviewGetCurrentPlayersPosition3(), &pos, rooms, obj->projectile->unkCC, sp54, &sp50, 0x14);
#else
        bgFindRoomsAlongSegment(bondviewGetCurrentPlayersPosition3(), &pos, rooms, obj->projectile->unkCC, &sp54, &sp50, 0x14);
#endif
    }
}


#ifdef GEVR
/*
 * The trigger throw (one the motion throw didn't make), as the game launches
 * it: along the aim (world), at the item's speed with a lift upward, then the
 * player's own motion added. The speed and lift are a mod's for that item if
 * set (setStats' throwSpeed and throwLift), else the game's own. The thrown
 * grenades, knives and objects below launch with these, and the throw guide
 * (gunfire.c gevrThrowGuideDraw) is drawn from the same.
 */
extern void gevrModThrowStats(s32 item, f32 *speed, f32 *lift);   /* gevr_modgame.c */

/* the game's own speed for an item's trigger throw (base_velocity below) */
f32 gevrThrowBaseSpeed(s32 item)
{
    if (item == ITEM_THROWKNIFE)
    {
        return 25.0f;   /* generate_player_thrown_knife */
    }
    if (item == ITEM_GOLDENEYEKEY)
    {
        return 6.6666665f;   /* generate_player_thrown_object's key */
    }
    return 16.666666f;
}

void gevrThrowTrigger(s32 hand, f32 speed, const struct coord3d *aim, struct coord3d *out)
{
    f32 lift = 5.0f;

    gevrModThrowStats(getCurrentPlayerWeaponId(hand), &speed, &lift);
    out->f[0] = (aim->f[0] * speed);
    out->f[1] = (aim->f[1] * speed) + lift;
    out->f[2] = (aim->f[2] * speed);
}

void gevrThrowAddMotion(struct coord3d *v)
{
    struct PropRecord *me = getCurrentPlayerProp();
    struct coord3d *prev = getCurrentPlayerPrevPos();

    if (g_ClockTimer > 0)
    {
        v->f[0] = ((me->pos.f[0] - prev->f[0]) / g_GlobalTimerDelta) + v->f[0];
        v->f[1] = ((me->pos.f[1] - prev->f[1]) / g_GlobalTimerDelta) + v->f[1];
        v->f[2] = ((me->pos.f[2] - prev->f[2]) / g_GlobalTimerDelta) + v->f[2];
    }
}
#endif

/**
 * Address 0x7F05EE24 (NTSC)
 * Address 0x7F05F2DC (PAL)
*/
void generate_player_thrown_grenade(s32 hand)
{
    s32 padding;
    Mtxf spFC;
    struct coord3d throw_speed_vec;
    f32 base_velocity;
    struct coord3d spE0;
    Mtxf spA0_a;
    struct WeaponObjRecord *wor;
    s32 new_prop_type;
    s32 sp94; // sp148
    struct coord3d base_speed_vec; // sp136
    struct PropRecord* player_prop; // sp132
    struct coord3d *bondprevpos;  // sp128
    Mtxf sp40_f;
    ALSoundState *sfx_state;
    s32 current_weapon;
    s32 unused;

    wor = NULL;
    base_velocity = 16.666666f;

    player_prop = getCurrentPlayerProp();
    bondprevpos = getCurrentPlayerPrevPos();
    current_weapon = getCurrentPlayerWeaponId(hand);

    sub_GAME_7F057C14(&throw_speed_vec, &spFC);
    bullet_path_from_screen_center(&sp94, &base_speed_vec, hand);
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (f32*)&base_speed_vec);

#ifdef GEVR
    if (g_gevrMotionThrowActive[hand])
    {
        throw_speed_vec.f[0] = g_gevrMotionThrowVel[hand].x;
        throw_speed_vec.f[1] = g_gevrMotionThrowVel[hand].y;
        throw_speed_vec.f[2] = g_gevrMotionThrowVel[hand].z;
        g_gevrMotionThrowActive[hand] = 0;
        gevrMotionThrowAssistAt(hand, &throw_speed_vec);   /* #384: the throw aim help */
    }
    else
#endif
    {
#ifdef GEVR
        /* the trigger throw: the item's speed and lift, a mod's if set (the guide's own calculation) */
        gevrThrowTrigger(hand, base_velocity, &base_speed_vec, &throw_speed_vec);
#else
        throw_speed_vec.f[0] = (base_speed_vec.f[0] * base_velocity);
        throw_speed_vec.f[1] = (base_speed_vec.f[1] * base_velocity) + 5.0f;
        throw_speed_vec.f[2] = (base_speed_vec.f[2] * base_velocity);
#endif
    }

#ifdef GEVR
    gevrThrowAddMotion(&throw_speed_vec);   /* the player's own motion */
#else
    if (g_ClockTimer > 0)
    {
        throw_speed_vec.f[0] = ((player_prop->pos.f[0] - bondprevpos->f[0]) / g_GlobalTimerDelta) + throw_speed_vec.f[0];
        throw_speed_vec.f[1] = ((player_prop->pos.f[1] - bondprevpos->f[1]) / g_GlobalTimerDelta) + throw_speed_vec.f[1];
        throw_speed_vec.f[2] = ((player_prop->pos.f[2] - bondprevpos->f[2]) / g_GlobalTimerDelta) + throw_speed_vec.f[2];
    }
#endif

    spE0.f[0] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][0];
    spE0.f[1] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][1];
    spE0.f[2] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][2];

    matrix_4x4_set_identity(&spA0_a);
    matrix_4x4_copy(&g_CurrentPlayer->hands[hand].throw_item_pos_related, &sp40_f);
    sp40_f.m[3][0] = 0.0f;
    sp40_f.m[3][1] = 0.0f;
    sp40_f.m[3][2] = 0.0f;
    matrix_4x4_multiply_in_place(&sp40_f, &spA0_a);

#ifdef GEVR
    gevrNetProjectile(GEVR_NETPROJ_GRENADE, hand, &spE0, &throw_speed_vec, &spA0_a, NULL);
#endif

    wor = create_new_item_instance_of_model(PROP_CHRGRENADE, current_weapon);

    if (wor != NULL)
    {
        wor->timer = THROWN_ITEM_TIMER_DEFAULT - g_CurrentPlayer->last_z_trigger_timer;

        if (wor->timer < 0)
        {
            wor->timer = 0;
        }

        wor->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER_ALL);
        wor->runtime_bitflags |= RUNTIME_OWNER_BITS(get_cur_playernum());

        gunInitProjectileFromPlayer(wor, &spE0, &spA0_a, &throw_speed_vec, &spFC);

        if ((wor->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) != 0)
        {
            wor->projectile->flags = (s32) (wor->projectile->flags | 2);

            wor->projectile->unk8C = 0.3f;
            wor->projectile->unk94 = 0.13333333f;
            wor->projectile->refreshrate = THROWN_ITEM_REFRESH_RATE;

            sfx_state = sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GRENADE_THROW_SFX, NULL);

            if (sfx_state != NULL)
            {
                chrobjSndCreatePostEventDefault(sfx_state, (struct coord3d *) &wor->runtime_pos);
            }
        }
    }
}


/**
 * Address 0x7F05F09C (NTSC)
 * Address 0x7F05F554 (PAL)
*/
void generate_player_thrown_knife(s32 hand)
{
    struct WeaponObjRecord *wor;
    Mtxf spFC;
    struct coord3d throw_speed_vec;
    f32 base_velocity;
    struct coord3d spE0;
    Mtxf spA0_a;
    s32 padding;
    s32 new_prop_type;
    s32 sp94;
    struct coord3d base_speed_vec;
    Mtxf sp40_f;
    struct PropRecord* player_prop;
    struct coord3d *bondprevpos;

    wor = NULL;
    base_velocity = 25.0f;

    player_prop = getCurrentPlayerProp();
    bondprevpos = getCurrentPlayerPrevPos();

    sub_GAME_7F057C14(&throw_speed_vec, &spFC);
    bullet_path_from_screen_center(&sp94, &base_speed_vec, hand);
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (f32*)&base_speed_vec);

#ifdef GEVR
    {
        /* achievements (gevr_achievements_game.c): thrown with the arm, or the trigger */
        extern void gevrAchGameKnifeThrown(s32 byArm);
        gevrAchGameKnifeThrown(g_gevrMotionThrowActive[hand]);
    }
    if (g_gevrMotionThrowActive[hand])
    {
        throw_speed_vec.f[0] = g_gevrMotionThrowVel[hand].x;
        throw_speed_vec.f[1] = g_gevrMotionThrowVel[hand].y;
        throw_speed_vec.f[2] = g_gevrMotionThrowVel[hand].z;
        g_gevrMotionThrowActive[hand] = 0;
        gevrMotionThrowAssistAt(hand, &throw_speed_vec);   /* #384: the throw aim help */
    }
    else
#endif
    {
#ifdef GEVR
        /* the trigger throw: the item's speed and lift, a mod's if set (the guide's own calculation) */
        gevrThrowTrigger(hand, base_velocity, &base_speed_vec, &throw_speed_vec);
#else
        throw_speed_vec.f[0] = (base_speed_vec.f[0] * base_velocity);
        throw_speed_vec.f[1] = (base_speed_vec.f[1] * base_velocity) + 5.0f;
        throw_speed_vec.f[2] = (base_speed_vec.f[2] * base_velocity);
#endif
    }

#ifdef GEVR
    gevrThrowAddMotion(&throw_speed_vec);   /* the player's own motion */
#else
    if (g_ClockTimer > 0)
    {
        throw_speed_vec.f[0] = ((player_prop->pos.f[0] - bondprevpos->f[0]) / g_GlobalTimerDelta) + throw_speed_vec.f[0];
        throw_speed_vec.f[1] = ((player_prop->pos.f[1] - bondprevpos->f[1]) / g_GlobalTimerDelta) + throw_speed_vec.f[1];
        throw_speed_vec.f[2] = ((player_prop->pos.f[2] - bondprevpos->f[2]) / g_GlobalTimerDelta) + throw_speed_vec.f[2];
    }
#endif

    spE0.f[0] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][0];
    spE0.f[1] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][1];
    spE0.f[2] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][2];

    matrix_4x4_set_rotation_around_z(4.712389f, &spA0_a);
    matrix_4x4_set_rotation_around_x(M_PI_F, &sp40_f);
    matrix_4x4_multiply_in_place(&sp40_f, &spA0_a);
    matrix_4x4_copy(&g_CurrentPlayer->hands[hand].throw_item_pos_related, &sp40_f);

    sp40_f.m[3][0] = 0.0f;
    sp40_f.m[3][1] = 0.0f;
    sp40_f.m[3][2] = 0.0f;
    matrix_4x4_multiply_in_place(&sp40_f, &spA0_a);

#ifdef GEVR
    gevrNetProjectile(GEVR_NETPROJ_KNIFE, hand, &spE0, &throw_speed_vec, &spA0_a, NULL);
#endif

    guRotateF(&spFC, 360.0f / ((randomGetNext() * (0.5f / (f32)INT_MAX)) + 12.1f), spA0_a.m[1][0], spA0_a.m[1][1], spA0_a.m[1][2]);

    wor = create_new_item_instance_of_model(PROP_CHRKNIFE, ITEM_THROWKNIFE);
#ifdef GEVR
    /* Mods: the hat is drawn for thrown knives, not the hunting knives sharing the model */
    if (wor != NULL) gevrHatThrown(wor->model);
#endif

    if (wor != NULL)
    {
        wor->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER_ALL);
        wor->runtime_bitflags |= RUNTIME_OWNER_BITS(get_cur_playernum());

        gunInitProjectileFromPlayer(wor, &spE0, &spA0_a, &throw_speed_vec, &spFC);

        if ((wor->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) != 0)
        {
            wor->projectile->flags = (s32) (wor->projectile->flags | 2);

            wor->projectile->unk8C = 0.1f;
            wor->projectile->refreshrate = THROWN_ITEM_REFRESH_RATE;

            wor->runtime_bitflags |= RUNTIMEBITFLAG_THROWING_KNIFE_RELATED;
        }

        objUpdateThrowKnifeSound(wor);
    }
}





/**
 * Address 0x7F05F358 (NTSC)
 * Address 0x7F05F810 (PAL)
*/
void generate_player_thrown_object(s32 hand)
{
/*
    else {
        assertPrint_8291E690(".\\ported\\gun.cpp",0x8df,"throwmineremote - Not a mine!");
    }
*/

    s32 padding;
    Mtxf unk_mtxf;
    struct coord3d throw_speed_vec;
    f32 base_velocity;
    struct coord3d spE0;
    Mtxf spA0_a;
    struct WeaponObjRecord *wor;
    s32 new_prop_type;
    s32 sp94; // sp148
    struct coord3d base_speed_vec; // sp136
    struct PropRecord* player_prop; // sp132
    struct coord3d *bondprevpos;  // sp128
    Mtxf sp40_f;
    ALSoundState *sfx_state;
    s32 current_weapon;
    s32 unused;

    wor = NULL;
    base_velocity = 16.666666f;

    player_prop = getCurrentPlayerProp();
    bondprevpos = getCurrentPlayerPrevPos();
    current_weapon = getCurrentPlayerWeaponId(hand);

    if (current_weapon == ITEM_GOLDENEYEKEY)
    {
        base_velocity = 6.6666665f;
    }

    sub_GAME_7F057C14(&throw_speed_vec, &unk_mtxf);
    bullet_path_from_screen_center(&sp94, &base_speed_vec, hand);
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (f32*)&base_speed_vec);

#ifdef GEVR
    if (g_gevrMotionThrowActive[hand])
    {
        throw_speed_vec.f[0] = g_gevrMotionThrowVel[hand].x;
        throw_speed_vec.f[1] = g_gevrMotionThrowVel[hand].y;
        throw_speed_vec.f[2] = g_gevrMotionThrowVel[hand].z;
        g_gevrMotionThrowActive[hand] = 0;
        gevrMotionThrowAssistAt(hand, &throw_speed_vec);   /* #384: the throw aim help */
    }
    else
#endif
    {
#ifdef GEVR
        /* the trigger throw: the item's speed and lift, a mod's if set (the guide's own calculation) */
        gevrThrowTrigger(hand, base_velocity, &base_speed_vec, &throw_speed_vec);
#else
        throw_speed_vec.f[0] = (base_speed_vec.f[0] * base_velocity);
        throw_speed_vec.f[1] = (base_speed_vec.f[1] * base_velocity) + 5.0f;
        throw_speed_vec.f[2] = (base_speed_vec.f[2] * base_velocity);
#endif
    }

#ifdef GEVR
    gevrThrowAddMotion(&throw_speed_vec);   /* the player's own motion */
#else
    if (g_ClockTimer > 0)
    {
        throw_speed_vec.f[0] = ((player_prop->pos.f[0] - bondprevpos->f[0]) / g_GlobalTimerDelta) + throw_speed_vec.f[0];
        throw_speed_vec.f[1] = ((player_prop->pos.f[1] - bondprevpos->f[1]) / g_GlobalTimerDelta) + throw_speed_vec.f[1];
        throw_speed_vec.f[2] = ((player_prop->pos.f[2] - bondprevpos->f[2]) / g_GlobalTimerDelta) + throw_speed_vec.f[2];
    }
#endif

    spE0.f[0] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][0];
    spE0.f[1] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][1];
    spE0.f[2] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][2];

    matrix_4x4_set_identity(&spA0_a);
    matrix_4x4_copy(&g_CurrentPlayer->hands[hand].throw_item_pos_related, &sp40_f);
    sp40_f.m[3][0] = 0.0f;
    sp40_f.m[3][1] = 0.0f;
    sp40_f.m[3][2] = 0.0f;
    matrix_4x4_multiply_in_place(&sp40_f, &spA0_a);

#ifdef GEVR
    gevrNetProjectile(GEVR_NETPROJ_OBJECT, hand, &spE0, &throw_speed_vec, &spA0_a, NULL);
#endif

    if (current_weapon == ITEM_GOLDENEYEKEY)
    {
        wor = bondinvRemovePropWeaponByID(current_weapon);
        bondinvRemoveItemByID(current_weapon);

        if (wor != NULL)
        {
            objDetach(wor->prop);
        }

        sub_GAME_7F05D690();
    }

    if (wor == NULL)
    {
        new_prop_type = PROP_CHRREMOTEMINE;

        switch (current_weapon)
        {
        case ITEM_PROXIMITYMINE:
            new_prop_type = PROP_CHRPROXIMITYMINE;
            break;
        case ITEM_TIMEDMINE:
            new_prop_type = PROP_CHRTIMEDMINE;
            break;
        case ITEM_BOMBCASE:
            new_prop_type = PROP_CHRBOMBCASE;
            break;
        case ITEM_BUG:
            new_prop_type = PROP_CHRBUG;
            break;
        case ITEM_MICROCAMERA:
            new_prop_type = PROP_CHRMICROCAMERA;
            break;
        case ITEM_GOLDENEYEKEY:
            new_prop_type = PROP_CHRGOLDENEYEKEY;
            break;
        case ITEM_PLASTIQUE:
            new_prop_type = PROP_CHRPLASTIQUE;
            break;
#ifdef DEBUG
        default:
            assertmsg2(current_weapon = PROP_CHRREMOTEMINE, "throwmineremote - Not a mine!");
#endif

        }

        wor = create_new_item_instance_of_model(new_prop_type, current_weapon);
    }

    if (wor != NULL)
    {
        switch (current_weapon)
        {
            case ITEM_REMOTEMINE:
#ifdef GEVR
            if (gevrSoloRules())
#else
            if (getPlayerCount() == 1)
#endif
            {
                wor->timer = THROWN_ITEM_TIMER_SOLO;
            }
            else
            {
                wor->timer = THROWN_ITEM_TIMER_MULTI;
            }
            break;

            case ITEM_PROXIMITYMINE:
#ifdef GEVR
            if (gevrSoloRules())
#else
            if (getPlayerCount() == 1)
#endif
            {
                wor->timer = THROWN_ITEM_TIMER_SOLO;
            }
            else
            {
                wor->timer = THROWN_ITEM_TIMER_MULTI;
            }
            break;

            case ITEM_TIMEDMINE:
#ifdef GEVR
            if (gevrSoloRules())
#else
            if (getPlayerCount() == 1)
#endif
            {
                wor->timer = THROWN_ITEM_TIMER_SOLO;
            }
            else
            {
                wor->timer = THROWN_ITEM_TIMER_MULTI;
            }
            break;

            case ITEM_BOMBCASE:
#ifdef GEVR
            if (gevrSoloRules())
#else
            if (getPlayerCount() == 1)
#endif
            {
                wor->timer = THROWN_ITEM_TIMER_SOLO;
            }
            else
            {
                wor->timer = THROWN_ITEM_TIMER_MULTI;
            }
            break;

            case ITEM_PLASTIQUE:
            case ITEM_BUG:
            case ITEM_MICROCAMERA:
            case ITEM_GOLDENEYEKEY:
                wor->timer = 1;
            break;

            default:
                wor->timer = THROWN_ITEM_TIMER_DEFAULT;
            break;
        }

        wor->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER_ALL);
        wor->runtime_bitflags |= RUNTIME_OWNER_BITS(get_cur_playernum());

        gunInitProjectileFromPlayer(wor, &spE0, &spA0_a, &throw_speed_vec, &unk_mtxf);

        if ((wor->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) != 0)
        {
            wor->projectile->flags = (s32) (wor->projectile->flags | 2);

            wor->projectile->unk8C = 0.1f;
            wor->projectile->refreshrate = THROWN_ITEM_REFRESH_RATE;

            sfx_state = sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GRENADE_THROW_SFX, NULL);

            if (sfx_state != NULL)
            {
                chrobjSndCreatePostEventDefault(sfx_state, (struct coord3d *) &wor->runtime_pos);
            }
        }
    }
}


/**
 * Address: 7F05F73C
 *
 * Spawns Grenade Launcher rounds and makes them inherit the player's momentum.
 */
void gunSpawnGLGrenade(s32 handnum)
{
    WeaponObjRecord *grenadeobj;
    struct hand *hand;
    Mtxf identitymtx;
    coord3d launchvel;
    s32 pad;
    Mtxf launchmtx;
    coord3d aimpos;
    coord3d aimdir;
    PropRecord *playerprop;
    coord3d *prevplayerpos;

    hand = &g_CurrentPlayer->hands[handnum];

    playerprop = getCurrentPlayerProp();
    prevplayerpos = getCurrentPlayerPrevPos();

    matrix_4x4_set_identity(&identitymtx);
    bullet_path_from_screen_center(&aimpos, &aimdir, handnum);
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &aimdir);

    launchvel.x = aimdir.x * 33.333332f;
    launchvel.y = aimdir.y * 33.333332f;
    launchvel.z = aimdir.z * 33.333332f;

    if (g_ClockTimer > 0)
    {
        launchvel.x += (playerprop->pos.x - prevplayerpos->x) / g_GlobalTimerDelta;
        launchvel.y += (playerprop->pos.y - prevplayerpos->y) / g_GlobalTimerDelta;
        launchvel.z += (playerprop->pos.z - prevplayerpos->z) / g_GlobalTimerDelta;
    }

    matrix_4x4_copy(&g_CurrentPlayer->hands[handnum].throw_item_pos_related, &launchmtx);

    launchmtx.m[3][0] = 0.0f;
    launchmtx.m[3][1] = 0.0f;
    launchmtx.m[3][2] = 0.0f;

#ifdef GEVR
    coord3d glspawn = hand->field_B58;

    gevrNetProjectile(GEVR_NETPROJ_GLGRENADE, handnum, &glspawn, &launchvel, &launchmtx, NULL);
#endif

    grenadeobj = create_new_item_instance_of_model(PROP_CHRGRENADEROUND, ITEM_GRENADEROUND);

    if (grenadeobj != NULL)
    {
        grenadeobj->timer = GLGRENADE_TIMER;
        grenadeobj->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER_ALL);
        grenadeobj->runtime_bitflags |= RUNTIME_OWNER_BITS(get_cur_playernum());

#ifdef GEVR
        gunInitProjectileFromPlayer(grenadeobj, &glspawn, &launchmtx, &launchvel, (s32 *)&identitymtx);
#else
        gunInitProjectileFromPlayer(grenadeobj, &hand->field_B58, &launchmtx, &launchvel, (s32 *)&identitymtx);
#endif

        if (grenadeobj->runtime_bitflags & RUNTIMEBITFLAG_00000080)
        {
            grenadeobj->projectile->unk8C = g_GLGrenadeLaunchUnk8C;
            grenadeobj->projectile->unk94 = g_GLGrenadeLaunchUnk94;
            grenadeobj->projectile->refreshrate = THROWN_ITEM_REFRESH_RATE;
        }
    }
}


/**
 * Address: 0x7F05F928
 * This function is responsible for attaching a rocket to the end of the Rocket Launcher and updating its matrices.
 */
void gunUpdateAttachedRocket(s32 handIndex)
{
    struct hand *entry;
    AttachedObj *attachedRocket;
    Model *rocketModel;
    Mtxf worldMtx;
    PropRecord *prop;
    AttachmentChild *attachmentChild;

    entry = &g_CurrentPlayer->hands[handIndex];

    attachedRocket = entry->rocket;

    if (attachedRocket == NULL)
    {
        return;
    }

    attachmentChild = attachedRocket->child;

    if (attachmentChild == NULL)
    {
        return;
    }

    prop = getCurrentPlayerProp();
    rocketModel = attachedRocket->model;

    matrix_4x4_copy(&entry->throw_item_pos_related, &worldMtx);

    worldMtx.m[3][0] = 0.0f;
    worldMtx.m[3][1] = 0.0f;
    worldMtx.m[3][2] = 0.0f;

    matrix_scalar_multiply(attachedRocket->model->scale, (f32 *)&worldMtx);

    objChangeShading(attachedRocket, &entry->field_B58, &worldMtx, prop->stan);
    chrobjCollisionRelated(attachedRocket);

    rocketModel->render_pos = dynAllocate((s32)rocketModel->obj->numMatrices << 6);

    matrix_4x4_copy(&attachedRocket->transform, &worldMtx);
    matrix_4x4_set_position((Mtxf *)&attachedRocket->position, &worldMtx);

    matrix_4x4_multiply_homogeneous(camGetWorldToScreenMtxf(), &worldMtx, rocketModel->render_pos);
    modelUpdateRelationsQuick(rocketModel, rocketModel->obj->RootNode);

    attachmentChild->flags1 |= 2;
    attachmentChild->unk18 = -rocketModel->render_pos->pos.m[3][2];
}


/*
* Address: 0x7f05fa7c
*/
void currentPlayerCreateRocket(GUNHAND hand)
{
    struct hand * hand_ptr;
    struct WeaponObjRecord * rocket;

    hand_ptr = &g_CurrentPlayer->hands[hand];

    if ((hand_ptr->rocket == NULL) && (hand_ptr->weapon_ammo_in_magazine > 0))
    {
        rocket = (struct WeaponObjRecord *)create_new_item_instance_of_model(PROP_CHRROCKET, ITEM_ROCKETROUND);

        if (rocket != NULL)
        {
            hand_ptr->rocket = (ObjectRecord *)rocket;
            hand_ptr->firedrocket = 0;
            rocket->timer = 1;
        }
    }
}


/*
* Address: 0x7F05FB00
* This function frees some sort of ObjectRecord from the given hand
*/
#if defined(VERSION_EU)
void sub_GAME_7F05FB00(enum GUNHAND hand)
{
    struct hand* hand_ptr;
    ObjectRecord* hand_obj_record;

    hand_ptr = &g_CurrentPlayer->hands[hand];
    hand_obj_record = hand_ptr->rocket;

    if (hand_obj_record != NULL)
    {
        objFreePermanently(hand_obj_record, 1);
        hand_ptr->rocket = NULL;
    }
}


extern f32 D_80053DDC;

/*
* Address: 0x7F05FB64
*/
void gunFireTankShell(s32 handnum)
{
    WeaponObjRecord *obj;
    struct hand *hand;
    Mtxf identitymtx;
    coord3d velocity;
    ObjectRecord *tankobj;
    coord3d unscaledvelocity;
    Mtxf shellmtx;
    coord3d screenpos;
    coord3d aimdir;
    PropRecord *playerprop;
    coord3d *prevplayerpos;
    ITEM_IDS weaponid;
    coord3d spawnpos;
    PropRecord *tankprop;

    hand = &g_CurrentPlayer->hands[handnum];

    playerprop = getCurrentPlayerProp();
    prevplayerpos = getCurrentPlayerPrevPos();
    weaponid = getCurrentPlayerWeaponId(handnum);

    matrix_4x4_set_identity(&identitymtx);

    if (weaponid == ITEM_TANKSHELLS) 
    {
        tankprop = get_ptr_for_players_tank();

        if (1);

        if ((tankprop != NULL) && (tankprop->flags & TANK_RUN_STATE_RUNNING)) 
        {
            bondviewSet3dCoord7F07CEB0(&aimdir);
        } 
        else 
        {
            sub_GAME_7F068190(&screenpos, &aimdir);
            mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &aimdir);
        }

        velocity.x = aimdir.x * g_TankShellSpeed;
        velocity.y = aimdir.y * g_TankShellSpeed;
        velocity.z = aimdir.z * g_TankShellSpeed;

        if (g_ClockTimer > 0) {
            velocity.x += (playerprop->pos.x - prevplayerpos->x) / g_GlobalTimerDelta;
            velocity.y += (playerprop->pos.y - prevplayerpos->y) / g_GlobalTimerDelta;
            velocity.z += (playerprop->pos.z - prevplayerpos->z) / g_GlobalTimerDelta;
        }

        if ((tankprop != NULL) && (tankprop->flags & TANK_RUN_STATE_RUNNING)) 
        {
            tankobj = tankprop->obj;
            spawnpos.x = tankobj->model->render_pos[4].pos.m[3][0];
            spawnpos.y = tankobj->model->render_pos[4].pos.m[3][1];
            spawnpos.z = tankobj->model->render_pos[4].pos.m[3][2];

            mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &spawnpos);
        } 
        else 
        {
            spawnpos.x = playerprop->pos.x;
            spawnpos.y = playerprop->pos.y;
            spawnpos.z = playerprop->pos.z;
        }

        if ((g_CurrentPlayer && g_CurrentPlayer));

        setSixExplosionAndSmokeEntries();
    } 
    else 
    {
        bullet_path_from_screen_center(&screenpos, &aimdir, handnum);
        mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &aimdir);

        spawnpos.x = hand->field_B58.x;
        spawnpos.y = hand->field_B58.y;
        spawnpos.z = hand->field_B58.z;

        if (1);

        unscaledvelocity.x = aimdir.x * D_80053DDC;
        unscaledvelocity.y = aimdir.y * D_80053DDC;
        unscaledvelocity.z = aimdir.z * D_80053DDC;

        velocity.x = unscaledvelocity.x * g_GlobalTimerDelta;
        velocity.y = unscaledvelocity.y * g_GlobalTimerDelta;
        velocity.z = unscaledvelocity.z * g_GlobalTimerDelta;

        if (g_ClockTimer > 0) 
        {
            velocity.x += (playerprop->pos.x - prevplayerpos->x) / g_GlobalTimerDelta;
            velocity.y += (playerprop->pos.y - prevplayerpos->y) / g_GlobalTimerDelta;
            velocity.z += (playerprop->pos.z - prevplayerpos->z) / g_GlobalTimerDelta;
        }
    }

    matrix_4x4_copy(&g_CurrentPlayer->hands[handnum].throw_item_pos_related, &shellmtx);

    shellmtx.m[3][0] = 0.0f;
    shellmtx.m[3][1] = 0.0f;
    shellmtx.m[3][2] = 0.0f;

    if (hand->rocket != NULL) 
    {
        obj = (WeaponObjRecord *) hand->rocket;
        hand->firedrocket = 1;
    } 
    else 
    {
        obj = (WeaponObjRecord *) create_new_item_instance_of_model(PROP_CHRROCKET, ITEM_ROCKETROUND);
    }

    if (obj == NULL) 
    {
        return;
    }

    obj->timer = -1;
    obj->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER_ALL);
    obj->runtime_bitflags |= RUNTIME_OWNER_BITS(get_cur_playernum());

    gunInitProjectileFromPlayer(obj, &spawnpos, &shellmtx, &velocity, (s32 *) &identitymtx);

    if (obj->runtime_bitflags & RUNTIMEBITFLAG_00000080)
    {
        obj->projectile->flags |= PROJECTILEFLAG_LAUNCHING;

        if (weaponid != ITEM_TANKSHELLS)
        {
            obj->projectile->flags |= PROJECTILEFLAG_00000020;
            obj->projectile->unkB0 = obj->runtime_pos.y;
            obj->projectile->unkB4 = obj->projectile->speed.y;
            obj->projectile->unk10.x = unscaledvelocity.x;
            obj->projectile->unk10.y = unscaledvelocity.y;
            obj->projectile->unk10.z = unscaledvelocity.z;
            obj->projectile->refreshrate = THROWN_ITEM_REFRESH_RATE;

            if (obj->projectile->sounds[0] == NULL)
            {
                sndPlaySfx(g_musicSfxBufferPtr, 1, &obj->projectile->sounds[0]);
            } 
            else if (obj->projectile->sounds[1] == NULL)
            {
                sndPlaySfx(g_musicSfxBufferPtr, 1, &obj->projectile->sounds[1]);
            }
        }
    }
}
#endif

#ifdef GEVR
/*
 * Another player's first-person hands (gunfire.c gevrRemoteHandsRender) are
 * drawn by this file's own stereo code, as that player is the current one.
 * Everything that draw leaves behind for the local hands (where the magazine,
 * the off hand, the bat grip were drawn) is kept aside and put back, and the
 * empty GE-X off hand is the one that player's gun gives, its fists clenched
 * as that player grips (0..1: the off hand's, the gun hand's). This player's
 * own clench has had this frame's tick first.
 */
static struct
{
    f32 clenchOff, clenchGun;
    __typeof__(s_gevrGexDetonate) gevrGexDetonate;
    __typeof__(s_gevrGexScreenRoot) gevrGexScreenRoot;
    __typeof__(s_gevrGexScreenRootTimer) gevrGexScreenRootTimer;
    __typeof__(s_gevrGexMagAt) gevrGexMagAt;
    __typeof__(s_gevrGexWellAt) gevrGexWellAt;
    __typeof__(s_gevrGexHeldAt) gevrGexHeldAt;
    __typeof__(s_gevrGexMagPointsGun) gevrGexMagPointsGun;
    __typeof__(s_gevrGexMagPointsValid) gevrGexMagPointsValid;
    __typeof__(s_gevrGexSaddleAt) gevrGexSaddleAt;
    __typeof__(s_gevrGexSaddleValid) gevrGexSaddleValid;
    __typeof__(s_gevrGexLastMag) gevrGexLastMag;
    __typeof__(s_gevrGexLastHeld) gevrGexLastHeld;
    __typeof__(s_gevrGexLastGun) gevrGexLastGun;
    __typeof__(s_gevrGexLastValid) gevrGexLastValid;
    __typeof__(s_gevrGexLastHeldValid) gevrGexLastHeldValid;
    __typeof__(s_gevrGexLastHeldGun) gevrGexLastHeldGun;
    __typeof__(s_gevrGexPayloadOn) gevrGexPayloadOn;
    __typeof__(s_gevrGexFall) gevrGexFall;
    __typeof__(s_gevrBeanMagGun) gevrBeanMagGun;
    __typeof__(s_gevrBeanMagInHand) gevrBeanMagInHand;
    __typeof__(s_gevrBeanMagGunValid) gevrBeanMagGunValid;
    __typeof__(s_gevrBeanMagInHandValid) gevrBeanMagInHandValid;
    __typeof__(s_gevrBeanMagInHandGun) gevrBeanMagInHandGun;
    __typeof__(s_gevrBeanMagAt) gevrBeanMagAt;
    __typeof__(s_gevrBeanWellAt) gevrBeanWellAt;
    __typeof__(s_gevrBeanTipAt) gevrBeanTipAt;
    __typeof__(s_gevrBeanMagPointsGun) gevrBeanMagPointsGun;
    __typeof__(s_gevrBeanMagPointsValid) gevrBeanMagPointsValid;
    __typeof__(s_gevrGexForeAt) gevrGexForeAt;
    __typeof__(s_gevrGexForeOff) gevrGexForeOff;
    __typeof__(s_gevrGexForeValid) gevrGexForeValid;
    __typeof__(s_gevrGexForeGun) gevrGexForeGun;
    __typeof__(s_gevrGexRestPose) gevrGexRestPose;
    __typeof__(s_gevrGexOffFrom) gevrGexOffFrom;
    __typeof__(s_gevrGexOffHeld) gevrGexOffHeld;
    __typeof__(s_gevrGexOffHeldItem) gevrGexOffHeldItem;
    __typeof__(s_gevrGexOffHeldTimer) gevrGexOffHeldTimer;
    __typeof__(s_gevrGexOffR2) gevrGexOffR2;
    __typeof__(s_gevrGexOffChain) gevrGexOffChain;
    __typeof__(s_gevrGexOffStale) gevrGexOffStale;
    __typeof__(s_gevrGexOffHdr) gevrGexOffHdr;
    __typeof__(s_gevrGexClenchGun) gevrGexClenchGun;
    __typeof__(s_gevrGexClench) gevrGexClench;
    __typeof__(s_gevrGexClenchPose) gevrGexClenchPose;
    __typeof__(s_gevrGexOffEmpty) gevrGexOffEmpty;
    __typeof__(s_gevrGexBatEnd) gevrGexBatEnd;
    __typeof__(s_gevrGexBatAt) gevrGexBatAt;
    __typeof__(s_gevrGexBatLine) gevrGexBatLine;
    __typeof__(s_gevrBeanBatHand) gevrBeanBatHand;
    __typeof__(s_gevrBeanBatGrip) gevrBeanBatGrip;
    __typeof__(s_gevrBeanBatGripBase) gevrBeanBatGripBase;
    __typeof__(s_gevrBeanBatGripSnap) gevrBeanBatGripSnap;
    __typeof__(s_gevrBeanBatGripAt) gevrBeanBatGripAt;
    __typeof__(s_gevrGexBatGrip) gevrGexBatGrip;
    __typeof__(s_gevrGexBatGripOn) gevrGexBatGripOn;
    __typeof__(s_gevrGexBatGripAt) gevrGexBatGripAt;
    __typeof__(s_gevrGexWatch) gevrGexWatch;
} s_gevrGexRemoteSaved;

void gevrGexRemoteBegin(f32 clenchOff, f32 clenchGun)
{
    gevrGexClenchTick();
    s_gevrGexRemoteSaved.clenchOff = VrFistClenchAmt;
    s_gevrGexRemoteSaved.clenchGun = s_gevrGexClenchGun;
    VrFistClenchAmt = VrFistClench ? clenchOff : 0.0f;
    s_gevrGexClenchGun = VrFistClench ? clenchGun : 0.0f;
    memcpy(&s_gevrGexRemoteSaved.gevrGexDetonate, &s_gevrGexDetonate, sizeof(s_gevrGexDetonate));
    memcpy(&s_gevrGexRemoteSaved.gevrGexScreenRoot, &s_gevrGexScreenRoot, sizeof(s_gevrGexScreenRoot));
    memcpy(&s_gevrGexRemoteSaved.gevrGexScreenRootTimer, &s_gevrGexScreenRootTimer, sizeof(s_gevrGexScreenRootTimer));
    memcpy(&s_gevrGexRemoteSaved.gevrGexMagAt, &s_gevrGexMagAt, sizeof(s_gevrGexMagAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexWellAt, &s_gevrGexWellAt, sizeof(s_gevrGexWellAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexHeldAt, &s_gevrGexHeldAt, sizeof(s_gevrGexHeldAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexMagPointsGun, &s_gevrGexMagPointsGun, sizeof(s_gevrGexMagPointsGun));
    memcpy(&s_gevrGexRemoteSaved.gevrGexMagPointsValid, &s_gevrGexMagPointsValid, sizeof(s_gevrGexMagPointsValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexSaddleAt, &s_gevrGexSaddleAt, sizeof(s_gevrGexSaddleAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexSaddleValid, &s_gevrGexSaddleValid, sizeof(s_gevrGexSaddleValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastMag, &s_gevrGexLastMag, sizeof(s_gevrGexLastMag));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastHeld, &s_gevrGexLastHeld, sizeof(s_gevrGexLastHeld));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastGun, &s_gevrGexLastGun, sizeof(s_gevrGexLastGun));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastValid, &s_gevrGexLastValid, sizeof(s_gevrGexLastValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastHeldValid, &s_gevrGexLastHeldValid, sizeof(s_gevrGexLastHeldValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexLastHeldGun, &s_gevrGexLastHeldGun, sizeof(s_gevrGexLastHeldGun));
    memcpy(&s_gevrGexRemoteSaved.gevrGexPayloadOn, &s_gevrGexPayloadOn, sizeof(s_gevrGexPayloadOn));
    memcpy(&s_gevrGexRemoteSaved.gevrGexFall, &s_gevrGexFall, sizeof(s_gevrGexFall));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagGun, &s_gevrBeanMagGun, sizeof(s_gevrBeanMagGun));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagInHand, &s_gevrBeanMagInHand, sizeof(s_gevrBeanMagInHand));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagGunValid, &s_gevrBeanMagGunValid, sizeof(s_gevrBeanMagGunValid));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagInHandValid, &s_gevrBeanMagInHandValid, sizeof(s_gevrBeanMagInHandValid));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagInHandGun, &s_gevrBeanMagInHandGun, sizeof(s_gevrBeanMagInHandGun));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagAt, &s_gevrBeanMagAt, sizeof(s_gevrBeanMagAt));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanWellAt, &s_gevrBeanWellAt, sizeof(s_gevrBeanWellAt));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanTipAt, &s_gevrBeanTipAt, sizeof(s_gevrBeanTipAt));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagPointsGun, &s_gevrBeanMagPointsGun, sizeof(s_gevrBeanMagPointsGun));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanMagPointsValid, &s_gevrBeanMagPointsValid, sizeof(s_gevrBeanMagPointsValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexForeAt, &s_gevrGexForeAt, sizeof(s_gevrGexForeAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexForeOff, &s_gevrGexForeOff, sizeof(s_gevrGexForeOff));
    memcpy(&s_gevrGexRemoteSaved.gevrGexForeValid, &s_gevrGexForeValid, sizeof(s_gevrGexForeValid));
    memcpy(&s_gevrGexRemoteSaved.gevrGexForeGun, &s_gevrGexForeGun, sizeof(s_gevrGexForeGun));
    memcpy(&s_gevrGexRemoteSaved.gevrGexRestPose, &s_gevrGexRestPose, sizeof(s_gevrGexRestPose));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffFrom, &s_gevrGexOffFrom, sizeof(s_gevrGexOffFrom));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffHeld, &s_gevrGexOffHeld, sizeof(s_gevrGexOffHeld));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffHeldItem, &s_gevrGexOffHeldItem, sizeof(s_gevrGexOffHeldItem));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffHeldTimer, &s_gevrGexOffHeldTimer, sizeof(s_gevrGexOffHeldTimer));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffR2, &s_gevrGexOffR2, sizeof(s_gevrGexOffR2));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffChain, &s_gevrGexOffChain, sizeof(s_gevrGexOffChain));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffStale, &s_gevrGexOffStale, sizeof(s_gevrGexOffStale));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffHdr, &s_gevrGexOffHdr, sizeof(s_gevrGexOffHdr));
    memcpy(&s_gevrGexRemoteSaved.gevrGexClenchGun, &s_gevrGexClenchGun, sizeof(s_gevrGexClenchGun));
    memcpy(&s_gevrGexRemoteSaved.gevrGexClench, &s_gevrGexClench, sizeof(s_gevrGexClench));
    memcpy(&s_gevrGexRemoteSaved.gevrGexClenchPose, &s_gevrGexClenchPose, sizeof(s_gevrGexClenchPose));
    memcpy(&s_gevrGexRemoteSaved.gevrGexOffEmpty, &s_gevrGexOffEmpty, sizeof(s_gevrGexOffEmpty));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatEnd, &s_gevrGexBatEnd, sizeof(s_gevrGexBatEnd));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatAt, &s_gevrGexBatAt, sizeof(s_gevrGexBatAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatLine, &s_gevrGexBatLine, sizeof(s_gevrGexBatLine));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanBatHand, &s_gevrBeanBatHand, sizeof(s_gevrBeanBatHand));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanBatGrip, &s_gevrBeanBatGrip, sizeof(s_gevrBeanBatGrip));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanBatGripBase, &s_gevrBeanBatGripBase, sizeof(s_gevrBeanBatGripBase));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanBatGripSnap, &s_gevrBeanBatGripSnap, sizeof(s_gevrBeanBatGripSnap));
    memcpy(&s_gevrGexRemoteSaved.gevrBeanBatGripAt, &s_gevrBeanBatGripAt, sizeof(s_gevrBeanBatGripAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatGrip, &s_gevrGexBatGrip, sizeof(s_gevrGexBatGrip));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatGripOn, &s_gevrGexBatGripOn, sizeof(s_gevrGexBatGripOn));
    memcpy(&s_gevrGexRemoteSaved.gevrGexBatGripAt, &s_gevrGexBatGripAt, sizeof(s_gevrGexBatGripAt));
    memcpy(&s_gevrGexRemoteSaved.gevrGexWatch, &s_gevrGexWatch, sizeof(s_gevrGexWatch));
    s_gevrGexOffFrom = NULL;
    s_gevrGexOffHdr = NULL;
    s_gevrGexOffStale = FALSE;
    s_gevrGexOffHeldTimer = -1;
    s_gevrGexScreenRootTimer = -1;
    s_gevrGexDetonate = FALSE;
    memset(s_gevrGexFall, 0, sizeof(s_gevrGexFall));
    memset(s_gevrGexPayloadOn, 0, sizeof(s_gevrGexPayloadOn));
    memset(s_gevrGexWatch, 0, sizeof(s_gevrGexWatch));
    memset(&s_gevrGexClench, 0, sizeof(s_gevrGexClench));
    s_gevrGexBatGripOn = FALSE;
    if (g_CurrentPlayer != NULL && gevrGexHeld(GUNRIGHT))
    {
        gevrGexOffCache(&g_CurrentPlayer->copy_of_body_obj_header[GUNRIGHT]);
    }
}

void gevrGexRemoteEnd(void)
{
    VrFistClenchAmt = s_gevrGexRemoteSaved.clenchOff;
    s_gevrGexClenchGun = s_gevrGexRemoteSaved.clenchGun;
    memcpy(&s_gevrGexDetonate, &s_gevrGexRemoteSaved.gevrGexDetonate, sizeof(s_gevrGexDetonate));
    memcpy(&s_gevrGexScreenRoot, &s_gevrGexRemoteSaved.gevrGexScreenRoot, sizeof(s_gevrGexScreenRoot));
    memcpy(&s_gevrGexScreenRootTimer, &s_gevrGexRemoteSaved.gevrGexScreenRootTimer, sizeof(s_gevrGexScreenRootTimer));
    memcpy(&s_gevrGexMagAt, &s_gevrGexRemoteSaved.gevrGexMagAt, sizeof(s_gevrGexMagAt));
    memcpy(&s_gevrGexWellAt, &s_gevrGexRemoteSaved.gevrGexWellAt, sizeof(s_gevrGexWellAt));
    memcpy(&s_gevrGexHeldAt, &s_gevrGexRemoteSaved.gevrGexHeldAt, sizeof(s_gevrGexHeldAt));
    memcpy(&s_gevrGexMagPointsGun, &s_gevrGexRemoteSaved.gevrGexMagPointsGun, sizeof(s_gevrGexMagPointsGun));
    memcpy(&s_gevrGexMagPointsValid, &s_gevrGexRemoteSaved.gevrGexMagPointsValid, sizeof(s_gevrGexMagPointsValid));
    memcpy(&s_gevrGexSaddleAt, &s_gevrGexRemoteSaved.gevrGexSaddleAt, sizeof(s_gevrGexSaddleAt));
    memcpy(&s_gevrGexSaddleValid, &s_gevrGexRemoteSaved.gevrGexSaddleValid, sizeof(s_gevrGexSaddleValid));
    memcpy(&s_gevrGexLastMag, &s_gevrGexRemoteSaved.gevrGexLastMag, sizeof(s_gevrGexLastMag));
    memcpy(&s_gevrGexLastHeld, &s_gevrGexRemoteSaved.gevrGexLastHeld, sizeof(s_gevrGexLastHeld));
    memcpy(&s_gevrGexLastGun, &s_gevrGexRemoteSaved.gevrGexLastGun, sizeof(s_gevrGexLastGun));
    memcpy(&s_gevrGexLastValid, &s_gevrGexRemoteSaved.gevrGexLastValid, sizeof(s_gevrGexLastValid));
    memcpy(&s_gevrGexLastHeldValid, &s_gevrGexRemoteSaved.gevrGexLastHeldValid, sizeof(s_gevrGexLastHeldValid));
    memcpy(&s_gevrGexLastHeldGun, &s_gevrGexRemoteSaved.gevrGexLastHeldGun, sizeof(s_gevrGexLastHeldGun));
    memcpy(&s_gevrGexPayloadOn, &s_gevrGexRemoteSaved.gevrGexPayloadOn, sizeof(s_gevrGexPayloadOn));
    memcpy(&s_gevrGexFall, &s_gevrGexRemoteSaved.gevrGexFall, sizeof(s_gevrGexFall));
    memcpy(&s_gevrBeanMagGun, &s_gevrGexRemoteSaved.gevrBeanMagGun, sizeof(s_gevrBeanMagGun));
    memcpy(&s_gevrBeanMagInHand, &s_gevrGexRemoteSaved.gevrBeanMagInHand, sizeof(s_gevrBeanMagInHand));
    memcpy(&s_gevrBeanMagGunValid, &s_gevrGexRemoteSaved.gevrBeanMagGunValid, sizeof(s_gevrBeanMagGunValid));
    memcpy(&s_gevrBeanMagInHandValid, &s_gevrGexRemoteSaved.gevrBeanMagInHandValid, sizeof(s_gevrBeanMagInHandValid));
    memcpy(&s_gevrBeanMagInHandGun, &s_gevrGexRemoteSaved.gevrBeanMagInHandGun, sizeof(s_gevrBeanMagInHandGun));
    memcpy(&s_gevrBeanMagAt, &s_gevrGexRemoteSaved.gevrBeanMagAt, sizeof(s_gevrBeanMagAt));
    memcpy(&s_gevrBeanWellAt, &s_gevrGexRemoteSaved.gevrBeanWellAt, sizeof(s_gevrBeanWellAt));
    memcpy(&s_gevrBeanTipAt, &s_gevrGexRemoteSaved.gevrBeanTipAt, sizeof(s_gevrBeanTipAt));
    memcpy(&s_gevrBeanMagPointsGun, &s_gevrGexRemoteSaved.gevrBeanMagPointsGun, sizeof(s_gevrBeanMagPointsGun));
    memcpy(&s_gevrBeanMagPointsValid, &s_gevrGexRemoteSaved.gevrBeanMagPointsValid, sizeof(s_gevrBeanMagPointsValid));
    memcpy(&s_gevrGexForeAt, &s_gevrGexRemoteSaved.gevrGexForeAt, sizeof(s_gevrGexForeAt));
    memcpy(&s_gevrGexForeOff, &s_gevrGexRemoteSaved.gevrGexForeOff, sizeof(s_gevrGexForeOff));
    memcpy(&s_gevrGexForeValid, &s_gevrGexRemoteSaved.gevrGexForeValid, sizeof(s_gevrGexForeValid));
    memcpy(&s_gevrGexForeGun, &s_gevrGexRemoteSaved.gevrGexForeGun, sizeof(s_gevrGexForeGun));
    memcpy(&s_gevrGexRestPose, &s_gevrGexRemoteSaved.gevrGexRestPose, sizeof(s_gevrGexRestPose));
    memcpy(&s_gevrGexOffFrom, &s_gevrGexRemoteSaved.gevrGexOffFrom, sizeof(s_gevrGexOffFrom));
    memcpy(&s_gevrGexOffHeld, &s_gevrGexRemoteSaved.gevrGexOffHeld, sizeof(s_gevrGexOffHeld));
    memcpy(&s_gevrGexOffHeldItem, &s_gevrGexRemoteSaved.gevrGexOffHeldItem, sizeof(s_gevrGexOffHeldItem));
    memcpy(&s_gevrGexOffHeldTimer, &s_gevrGexRemoteSaved.gevrGexOffHeldTimer, sizeof(s_gevrGexOffHeldTimer));
    memcpy(&s_gevrGexOffR2, &s_gevrGexRemoteSaved.gevrGexOffR2, sizeof(s_gevrGexOffR2));
    memcpy(&s_gevrGexOffChain, &s_gevrGexRemoteSaved.gevrGexOffChain, sizeof(s_gevrGexOffChain));
    memcpy(&s_gevrGexOffStale, &s_gevrGexRemoteSaved.gevrGexOffStale, sizeof(s_gevrGexOffStale));
    memcpy(&s_gevrGexOffHdr, &s_gevrGexRemoteSaved.gevrGexOffHdr, sizeof(s_gevrGexOffHdr));
    memcpy(&s_gevrGexClenchGun, &s_gevrGexRemoteSaved.gevrGexClenchGun, sizeof(s_gevrGexClenchGun));
    memcpy(&s_gevrGexClench, &s_gevrGexRemoteSaved.gevrGexClench, sizeof(s_gevrGexClench));
    memcpy(&s_gevrGexClenchPose, &s_gevrGexRemoteSaved.gevrGexClenchPose, sizeof(s_gevrGexClenchPose));
    memcpy(&s_gevrGexOffEmpty, &s_gevrGexRemoteSaved.gevrGexOffEmpty, sizeof(s_gevrGexOffEmpty));
    memcpy(&s_gevrGexBatEnd, &s_gevrGexRemoteSaved.gevrGexBatEnd, sizeof(s_gevrGexBatEnd));
    memcpy(&s_gevrGexBatAt, &s_gevrGexRemoteSaved.gevrGexBatAt, sizeof(s_gevrGexBatAt));
    memcpy(&s_gevrGexBatLine, &s_gevrGexRemoteSaved.gevrGexBatLine, sizeof(s_gevrGexBatLine));
    memcpy(&s_gevrBeanBatHand, &s_gevrGexRemoteSaved.gevrBeanBatHand, sizeof(s_gevrBeanBatHand));
    memcpy(&s_gevrBeanBatGrip, &s_gevrGexRemoteSaved.gevrBeanBatGrip, sizeof(s_gevrBeanBatGrip));
    memcpy(&s_gevrBeanBatGripBase, &s_gevrGexRemoteSaved.gevrBeanBatGripBase, sizeof(s_gevrBeanBatGripBase));
    memcpy(&s_gevrBeanBatGripSnap, &s_gevrGexRemoteSaved.gevrBeanBatGripSnap, sizeof(s_gevrBeanBatGripSnap));
    memcpy(&s_gevrBeanBatGripAt, &s_gevrGexRemoteSaved.gevrBeanBatGripAt, sizeof(s_gevrBeanBatGripAt));
    memcpy(&s_gevrGexBatGrip, &s_gevrGexRemoteSaved.gevrGexBatGrip, sizeof(s_gevrGexBatGrip));
    memcpy(&s_gevrGexBatGripOn, &s_gevrGexRemoteSaved.gevrGexBatGripOn, sizeof(s_gevrGexBatGripOn));
    memcpy(&s_gevrGexBatGripAt, &s_gevrGexRemoteSaved.gevrGexBatGripAt, sizeof(s_gevrGexBatGripAt));
    memcpy(&s_gevrGexWatch, &s_gevrGexRemoteSaved.gevrGexWatch, sizeof(s_gevrGexWatch));
}
#endif

const char g_GunHudIntegerFormat[] = "%d\n";
const char aSD[] = "%s: %d\n";
const char g_GunDeathCountFormat[] = "%s %d %s\n";
const char aSD_0[] = "%s: %d\n";

