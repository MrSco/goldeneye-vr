#ifdef GEVR
#include "net_game.h"
#include "net_coop.h"
#include "gevr_scope.h"   /* the per-hand VR scope (issue #40) */
#include "gevr_model.h"
#include "gevr_gexweapon.h"
#include "gevr_hand_reload.h"
#include "gevr_romlayout.h"
#include "gevr_oddjobhat.h"
#endif
#include <ultra64.h>
#include <limits.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <bondgame.h>
#include <music.h>
#include <snd.h>
#include "bondview.h"
#include "bondinv.h"
#include "gun.h"
#ifdef GEVR
#include "gevr_modmesh.h"
#include "gevr_modattach.h"
#endif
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
#include "system.h" /* PORT probe logging */
#ifdef GEVR
#include "gevr_textflow.h"
#endif
#ifdef GEVR
extern bool netIsActive(void);
#endif
/*
 * WeaponStats.RecoilSpeed is initialised as one 32-bit literal per weapon
 * (gunWeaponStats.inc.c: the KF7's is 0x40C0006) and read back as four bytes
 * through the b44[4] union: fire cycle, recoil return, re-fire window and
 * re-fire offset. On the N64 b44[0] is the top byte; on this little-endian
 * host the union hands the bytes back in reverse, so every weapon's timings
 * were permuted - the automatic cadence of the KF7 among them. Read the bytes
 * in cartridge order. (gepc-ref has the same union and an open report, D240,
 * that player gunshot cadence does not match the N64.)
 */
#ifdef GEVR
#define GEVR_RECOIL_BYTE(stats, i) ((s8)((u32)(stats)->RecoilSpeed >> (24 - 8 * (i))))
#else
#define GEVR_RECOIL_BYTE(stats, i) ((stats)->b44[i])
#endif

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
#ifdef GEVR
#include "hudaspect.h"   /* Screen shape 16:9 (gepc-ref D334/D335) */
#ifdef GEVR
#include "gevr_modapi.h"   /* mods' weapons area: fire, reload, draw */
#endif
#endif


#ifdef REFRESH_PAL
#define THROWN_ITEM_REFRESH_RATE 50
#define DUAL_WIELD_TRIGGER_SWAP_TICKS 24
#define DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS 36
#define WATCH_SOUND_DURATION_TICKS 250
#define GUN_SPRING_DAMP 0.9402999877929688f
#define GUN_SPRING_SCALE 0.05970001220703125f
#else
#define THROWN_ITEM_REFRESH_RATE 60
#define DUAL_WIELD_TRIGGER_SWAP_TICKS 20
#define DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS 30
#define WATCH_SOUND_DURATION_TICKS 300
#define GUN_SPRING_DAMP 0.95f
#define GUN_SPRING_SCALE 0.050000012f
#endif

extern f32 g_TankShellSpeed;

extern coord3d D_80035C40;
extern coord3d D_80035C4C;
extern coord3d D_80035C58;
extern coord3d D_80035C64;
extern coord3d D_80035C70;
extern coord3d D_80035C7C;
extern coord3d D_80035C88;
extern Vtx D_80035C98;
extern coord3d D_80035CA8;
extern coord3d D_80035CB4;
extern u32 D_80035CC0;
extern u32 D_80035D00;
extern u32 D_80035D04[];
extern u32 D_80035EA4;
extern u32 watchControllerButtonBases[];
extern GunModelFileRecord gitem_structs[];
extern struct gun_trigger_state g_ZeroTriggerState;
extern Lights1 g_WeaponEnvmapLight;
extern ALSoundState *g_ImpactSfxStates[NUM_IMPACT_SFX_STATES];
extern struct RicochetSoundsSmall ricochet_sounds_small;
extern struct PunchSounds punch_sounds;
extern struct BulletFleshSounds bullet_flesh_sounds;
extern struct LaserRichochetSounds laser_ricochet_sounds;
extern struct RicochetSoundsLarge ricochet_sounds_large;
extern struct EarWhistleSounds ear_whistle_sounds;
extern struct sfx2 watchlaser_fire_sounds;
extern struct sfx3 knife_throw_sounds;
extern u32 D_80032458;
extern u32 D_80034CA4[];
extern u32 D_80034E0C[];
extern Weapon1PTransformKeyframe throwKnifeDrawBackKeyframes[];
extern Weapon1PTransformKeyframe throwKnifeReleaseKeyframes[];
extern Weapon1PTransformKeyframe grenadeThrowKeyframes[];
extern Weapon1PTransformKeyframe timedMineThrowKeyframes[];
extern Weapon1PTransformKeyframe proxMineThrowKeyframes[];
extern Weapon1PTransformKeyframe remoteMineThrowKeyframes[];
extern Weapon1PTransformKeyframe fistMeleeKeyframes1[];
extern Weapon1PTransformKeyframe fistMeleeKeyframes2[];
extern Weapon1PTransformKeyframe sniperMeleeKeyframes1[];
extern Weapon1PTransformKeyframe sniperMeleeKeyframes2[];
extern Weapon1PTransformKeyframe taserFireKeyFrames[];
extern Weapon1PTransformKeyframe taserRaiseKeyframes[];
extern struct ModelSkeleton skeleton_gun_kf7;

typedef struct ModelHeader {
    s16 unk00;
    s16 Type;
    struct ChrRecord *chr;
    ModelFileHeader *obj;
    RenderPosView *render_pos;
    union ModelRwData **datas;
    f32 scale;
    struct Model *attachedto;
    ModelNode *attachedto_objinst;
} ModelHeader;

void gunCreateBeamForHand(enum GUNHAND hand);
void bullet_path_from_screen_center(coord3d *arg0, coord3d *arg1, enum GUNHAND arg2);
void gunInitProjectileFromPlayer(ObjectRecord *obj, coord3d *targetpos, Mtxf *arg2, coord3d *velocity, Mtxf *arg4);
s32 gunSample1PTransform(Weapon1PTransformKeyframe *keyframes, f32 time, Mtxf *matrix, GUNHAND hand);
void analyzeGEKey(void);
void give_weapon_case_items(void);
static void analyzeGEKeyInHand(GUNHAND hand);
static void giveWeaponCaseItemsInHand(GUNHAND hand);
struct ModelFileHeader *get_ptr_weapon_model_header_line(ITEM_IDS weapon);
s32 get_ammo_in_hands_weapon(enum GUNHAND hand);
s32 get_ammo_type_for_weapon(ITEM_IDS weapon);
f32 gunSetHorizontalOffset(GUNHAND hand);
f32 get_value_if_watch_is_on_hand_or_not(GUNHAND hand);
void sub_GAME_7F05DA8C(GUNHAND hand, ITEM_IDS weaponnum_watchmenu);
void sub_GAME_7F05E6B4(GUNHAND hand, s32 arg1);
void sub_GAME_7F05E808(GUNHAND hand);
void sub_GAME_7F05EA94(Model *model, s32 val);
void sub_GAME_7F0649D8(enum GUNHAND hand);
void sub_GAME_7F068508(GUNHAND handnum, f32 floor_y_pos);
Vtx *dynAllocateVertices(s32 count);
Mtx *dynAllocateMatrix(void);
void divide3DCoordinates(coord3d *in, f32 divisor, coord3d *out);

#if !defined(VERSION_EU)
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

#ifdef GEVR
    /* A received rocket (gun.c gevrNetSpawnProjectile) is a new one: the
     * copy's launcher never has its first-person rocket attached. */
    if (weaponid != ITEM_TANKSHELLS
        && gevrNetProjectile(GEVR_NETPROJ_ROCKET, handnum, &spawnpos, &velocity, &shellmtx, &unscaledvelocity))
    {
        obj = (WeaponObjRecord *) create_new_item_instance_of_model(PROP_CHRROCKET, ITEM_ROCKETROUND);
    }
    else
#endif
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


/**
 * D_80053DDC belongs to gunFireTankShell, but must sit here
 * immediately ahead of this function's pool for that function to match.
 */
#endif

#ifdef GEVR
/*
 * Stereo: gadgets the flat game keeps out of view (WEAPONSTATBITFLAG_
 * HIDE_FIRST_PERSON_HAND: mines, grenades, the bug / covert modem, the
 * cameras, plastique). Their G models load with every other item
 * (used_to_load_1st_person_model_on_demand) and are drawn at the controller
 * as GEVR PC shows throwables in the hand, posed per item (bondview2.c
 * gevrStereoItem*). The game's own field_87F keeps its meaning: its reload
 * and watch-lowering timings read it.
 */
extern s32 g_gevrStereo;
extern s32 gevrTpPlayerHasBody(void);   /* gevr_thirdperson.c */
extern s32 gevrStereoMirrored(void);
extern s32 gevrHandsMirrored(void);
extern s32 gevrStereoItemShown(s32 item);
extern s32 gevrGexHeld(s32 hand);     /* gun.c: this hand's model is GoldenEye X's */
extern int gevrNetSlotIsBot(int slot);    /* net_core.c: a host-run bot's slot */
extern void gevrStereoItemPose(s32 item, Mtxf *m);
extern s32 gevrStereoGunMatrix(s32 handnum, Mtxf *out);
extern s32 g_gevrStereo;
extern int gevrVrTriggerDown[2];   /* port/src/input.c: each controller's trigger, by gun hand */

/* An equipped off hand fires independently, even with the dominant hand holstered. */
s32 gevrDualWielding(void)
{
    return g_CurrentPlayer != NULL
        && getCurrentPlayerWeaponId(GUNLEFT) != ITEM_UNARMED;
}
extern s32 gevrStereoTwoHandItem(s32 item);
extern s32 gevrStereoTwoHandGrip(void);
extern s32 gevrStereoTwoHandGun(void);
extern s32 gevrStereoTwoHandSupportCtrl(void);

/* Unarmed remains a bare support hand while the off hand holds a gun, even
 * when the inventory contains a sniper. With the off hand empty, keep the
 * original sniper-club substitution. Include queued weapon changes. */
static s32 gevrUnarmedModelItem(void)
{
    struct hand *left = &g_CurrentPlayer->hands[GUNLEFT];
    s32 item = left->weapon_animation_trigger ? left->weapon_next_weapon : left->weaponnum;
    if (g_gevrStereo && (gevrStereoTwoHandItem(left->weaponnum) || gevrStereoTwoHandItem(item))) return ITEM_FIST;
    /* Goldfinger has no rifle-butt melee (its button tests 153) */
    return bondinvItemAvailable(gevrRomButtMelee()) ? ITEM_SNIPERRIFLE : ITEM_FIST;
}

static void gevrUnarmedModelUpdate(void)
{
    if (!g_gevrStereo) return;
    s32 item = gevrUnarmedModelItem();
    if (item == g_CurrentPlayer->cur_item_weapon_getname) return;
    g_CurrentPlayer->cur_item_weapon_getname = item;
    /* The item slot is still FIST; changing only the name would leave its
     * previously loaded club model in the hand. Queue the replacement too. */
    for (s32 hand = 0; hand < 2; hand++)
    {
        if (g_CurrentPlayer->hand_item[hand] == ITEM_FIST
            && !g_CurrentPlayer->lock_hand_model[hand]
            && g_CurrentPlayer->field_2A44[hand] < 0)
        {
            g_CurrentPlayer->field_2A44[hand] = ITEM_FIST;
            g_CurrentPlayer->hand_invisible[hand] = -3;
        }
    }
}

static s32 s_gevrHiddenShown[2];
s32 gevrHandGadgetShown(s32 hand) { return s_gevrHiddenShown[hand]; }
/* the stereo gun matrix's row length (the viewmodel scale), 1 when flat:
 * throw_item_pos_related is kept a plain rotation as in the flat game, and
 * casing offsets in the model frame are scaled by this instead */
static f32 s_gevrThrowScale[2] = { 1.0f, 1.0f };

/*
 * A gadget in the left hand (#56) is held as in the right, mirrored: the hand
 * round it is the right's own mirrored into a left hand (gevrRenderItemHand),
 * so the gadget is mirrored with it, as GoldenEye mirrors a dual-wielded left
 * gun (WEAPONSTATBITFLAG_MIRROR_DUAL, whose own cull modes then apply).
 */
static s32 gevrLeftGadgetMirrored(GUNHAND handnum, s32 item)
{
    return g_gevrStereo && handnum == GUNLEFT && s_gevrHiddenShown[handnum]
        && bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_MIRROR_DUAL) == 0;
}

/*
 * A GoldenEye X gun in the left hand is mirrored, its hands with it (they
 * share its matrices), as Perfect Dark flips a dual-wielded left gun
 * (WEAPONFLAG_DUALFLIP; user: the left KF7 was held in a right hand).
 * Its display lists set their own culling, so the mirror swaps the faces
 * in the renderer (VR_CULL_MIRROR) rather than by GoldenEye's cull modes.
 */
static s32 gevrGexLeftMirrored(GUNHAND handnum)
{
    extern s32 gevrGexHeld(s32 hand);

    return handnum == GUNLEFT && gevrGexHeld(GUNLEFT);
}

/*
 * The mirror is taken across the hand's mirror plane (the gun matrix's model
 * x = 0), not in the gadget's own frame: negating the posed gadget's row 0
 * flips it about its own x, which turns an item posed with a turn (a mine,
 * -90 degrees about z) the other way, its top into the palm.
 */
static void gevrLeftGadgetMirror(Mtxf *m)
{
    Mtxf g;
    f32 u[3], v[3], len, d;
    s32 i, j;

    extern int VrGexGuns;
    extern s32 gevrStereoGunMatrixFit(s32 hand, const f32 off[3], Mtxf *out);

    /* The GE-X hand has its own fitted origin. Reflect the gadget about that
     * hand, so its primary-hand calibration carries over to the off hand. */
    if (!(VrGexGuns ? gevrStereoGunMatrixFit(GUNLEFT, gevrGexGunFit(ITEM_FIST), &g)
                    : gevrStereoGunMatrix(GUNLEFT, &g)))
    {
        return;
    }
    len = sqrtf(g.m[0][0] * g.m[0][0] + g.m[0][1] * g.m[0][1] + g.m[0][2] * g.m[0][2]);
    if (len < 1e-6f)
    {
        return;
    }
    for (j = 0; j < 3; j++)
    {
        u[j] = g.m[0][j] / len;
    }
    for (i = 0; i < 4; i++)
    {
        /* the rows are directions; the position is taken about the hand's origin */
        for (j = 0; j < 3; j++)
        {
            v[j] = m->m[i][j] - (i == 3 ? g.m[3][j] : 0.0f);
        }
        d = v[0] * u[0] + v[1] * u[1] + v[2] * u[2];
        for (j = 0; j < 3; j++)
        {
            m->m[i][j] -= 2.0f * d * u[j];
        }
    }
}

/* The watch's normal weapon model is hidden in stereo. Advance its finger
 * once in the game tick, even then; the private grip renderer only reads it. */
static void gevrWatchHandTickHiddenFinger(GUNHAND handnum, s32 item, s32 visible)
{
    if (g_gevrStereo && handnum == GUNRIGHT && !visible
        && (GEVR_ITEM_AS(item) == ITEM_WATCHLASER || item == ITEM_TRIGGER))
    {
        sub_GAME_7F05E6B4(handnum, g_CurrentPlayer->hands[handnum].weapon_hold_time);
    }
}
#endif

#ifdef GEVR
/*
 * The muzzle flash's star in stereo (owner, 2026-11-30): turned square to the line from it
 * to the eye, as the held copy's is (gevr_heldgun.c), whatever the hand's turn. The flash's
 * matrices are in the camera's space, the eye at its origin; the star keeps its place and
 * size, takes a fresh roll, and drops the barrel's stretch (a flat star seen face on).
 */
static void gevrMuzzleStarFaceEye(Mtxf *m)
{
    coord3d p;
    f32 s;

    if (!g_gevrStereo)
    {
        return;
    }
    p.x = m->m[3][0];
    p.y = m->m[3][1];
    p.z = m->m[3][2];
    s = sqrtf(m->m[0][0] * m->m[0][0] + m->m[0][1] * m->m[0][1] + m->m[0][2] * m->m[0][2]);
    if (s <= 0.0f || p.x * p.x + p.y * p.y + p.z * p.z < 1e-6f)
    {
        return;
    }
    matrix_4x4_align(m, (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F, -p.x, -p.y, -p.z);
    matrix_scalar_multiply(s, m->m[0]);
    matrix_4x4_set_position(&p, m);
}
#endif

#ifdef GEVR
extern s32 gevrDioHandPlace(Mtxf *m, coord3d *at);   /* bondview2.c: the Diorama's, at Bond's own gun */
#endif

/* The thrown and launched items' shot, from the hand's throw matrix and muzzle
 * (throw_item_pos_related, field_B58); FALSE for an item that launches nothing.
 * GEVR: also gevrUnseenHandFire's, for a copy no view draws. */
static s32 gunLaunchHandProjectile(GUNHAND handnum, ITEM_IDS item)
{
#ifdef GEVR
    {
        coord3d at;   /* for a log: a Diorama's throws and rounds leave Bond's gun, not the camera (gevrDioHandPlace) */
        static s32 s_said = -1;
        if (item != s_said && gevrDioHandPlace(NULL, &at))
        {
            const coord3d *me = &g_CurrentPlayer->prop->pos;
            const struct hand *h = &g_CurrentPlayer->hands[handnum];
            const f32 dx = h->throw_item_pos_related.m[3][0] - me->x, dz = h->throw_item_pos_related.m[3][2] - me->z;
            const f32 bx = h->field_B58.x - me->x, bz = h->field_B58.z - me->z;
            s_said = item;
            sysLogPrintf(LOG_NOTE, "diorama: item %d fires %.0f cm from Bond, its muzzle %.0f", item, sqrtf(dx * dx + dz * dz), sqrtf(bx * bx + bz * bz));
        }
    }
#endif
    if (item == ITEM_GRENADELAUNCH)
    {
        gunSpawnGLGrenade(handnum);
        return TRUE;
    }

    if (item == ITEM_GRENADE)
    {
        generate_player_thrown_grenade(handnum);
        return TRUE;
    }

    if (item == ITEM_ROCKETLAUNCH)
    {
        gunFireTankShell(handnum);
        return TRUE;
    }

    if (item == ITEM_THROWKNIFE)
    {
        generate_player_thrown_knife(handnum);
        return TRUE;
    }

    if ((((((((item == ITEM_REMOTEMINE) || (item == ITEM_PROXIMITYMINE)) || (item == ITEM_TIMEDMINE)) || (item == ITEM_BOMBCASE)) || (item == ITEM_BUG)) || (item == ITEM_MICROCAMERA)) || (item == ITEM_GOLDENEYEKEY)) || (item == ITEM_PLASTIQUE))
    {
        generate_player_thrown_object(handnum);
        return TRUE;
    }

    if (item == ITEM_FLAREPISTOL)
    {
        gunSpawnGLGrenade(handnum);
        return TRUE;
    }

    if (item == ITEM_PITONGUN)
    {
        gunSpawnGLGrenade(handnum);
        return TRUE;
    }
    return FALSE;
}


#ifdef GEVR
/*
 * gunUpdateAndFire runs for a drawn view only, and it is where a thrown or
 * launched item leaves the hand: a copy no view draws (the host's bots, lv.c
 * gevrViewPass) fired its grenade launcher, rocket launcher, grenades, knives
 * and mines without a round coming out - a Gun Game bot emptied the launcher
 * and reloaded it for four minutes (2026-12-03). Its pass's camera is set, so
 * the hand gets the throw matrix and muzzle a flat view holds them at (the
 * gun's own camera-space place, GEVR_UNSEEN_GUN), then the same launch.
 */
#define GEVR_UNSEEN_GUN_X 9.5f     /* the flat launcher's gunmtx_camspace, measured on Bunker II */
#define GEVR_UNSEEN_GUN_Y -18.0f
#define GEVR_UNSEEN_GUN_Z -18.5f
void gevrUnseenHandFire(GUNHAND handnum)
{
    struct hand *hand = &g_CurrentPlayer->hands[handnum];
    ITEM_IDS item;
    Mtxf cam;

    if (hand->rocket != NULL && hand->firedrocket)
    {
        /* gunRenderFirstPersonGunModels lets a fired rocket go: else the next shot
         * launched the one in flight again (no bot's rocket ever landed) */
        hand->rocket = NULL;
    }
    if (hand->weapon_firing_status == 0)
    {
        return;
    }
    item = get_item_in_hand_or_watch_menu(handnum);
    matrix_4x4_set_identity(&cam);
    cam.m[3][0] = handnum == GUNRIGHT ? GEVR_UNSEEN_GUN_X : -GEVR_UNSEEN_GUN_X;
    cam.m[3][1] = GEVR_UNSEEN_GUN_Y;
    cam.m[3][2] = GEVR_UNSEEN_GUN_Z;
    matrix_4x4_copy(&hand->throw_item_pos_related, &hand->throw_item_pos_related_prev);
    matrix_4x4_multiply_homogeneous(currentPlayerGetViewToWorldMtxf(), &cam, &hand->throw_item_pos_related);
    hand->field_B58.x = hand->throw_item_pos_related.m[3][0];
    hand->field_B58.y = hand->throw_item_pos_related.m[3][1];
    hand->field_B58.z = hand->throw_item_pos_related.m[3][2];
    if (gunLaunchHandProjectile(handnum, item))
    {
        /* the first and the third per player and item (test_bot_projectiles.py
         * reads both: a third shows the hand ready again, which a bot holding
         * a throwing knife drawn back never was) */
        static u8 s_said[MAX_PLAYER_COUNT][ITEM_IDS_MAX];
        const s32 slot = get_cur_playernum();

        if (slot >= 0 && slot < MAX_PLAYER_COUNT && item >= 0 && item < ITEM_IDS_MAX && s_said[slot][item] < 3)
        {
            s_said[slot][item]++;
            if (s_said[slot][item] == 1)
            {
                sysLogPrintf(LOG_NOTE, "bots: slot %d launches item %d", slot, item);
            }
            else if (s_said[slot][item] == 3)
            {
                sysLogPrintf(LOG_NOTE, "bots: slot %d launched item %d a third time", slot, item);
            }
        }
    }
}
#endif


/*
 * The item's own fixed turn in the model frame (gunUpdateAndFire), and the flat
 * viewmodel's offset that comes with the club. With GEVR, itemRot is the turn as
 * stereo takes it: #423's still pose of another player's hands takes it too
 * (gevrViewmodelPoseStill).
 */
static void gunViewmodelItemTurn(GUNHAND handnum, ITEM_IDS item, Mtxf *rotmtx, coord3d *gunofs, Mtxf *itemRot)
{
    coord3d trigrot;
    coord3d taserrot;
    coord3d fistrot;
    Mtxf tmpmtx;

    matrix_4x4_set_identity(rotmtx);

    if (((item == ITEM_TRIGGER) || (GEVR_ITEM_AS(item) == ITEM_WATCHLASER))
#ifdef GEVR
        && !gevrGexHeld(handnum)   /* GE-X's watch rig holds itself as posed */
#endif
        )
    {
            trigrot = D_80035C70;
            matrix_4x4_set_rotation_around_xyz(&trigrot, &tmpmtx);
            matrix_4x4_multiply_homogeneous_in_place(&tmpmtx, rotmtx);
    }
#ifdef GEVR
    else if (GEVR_ITEM_AS(item) == ITEM_TASER && !gevrGexHeld(handnum))   /* GE-X's taser rig holds itself as posed */
#else
    else if (item == ITEM_TASER)
#endif
    {
        taserrot = D_80035C7C;
        matrix_4x4_set_rotation_around_xyz(&taserrot, &tmpmtx);
        matrix_4x4_multiply_homogeneous_in_place(&tmpmtx, rotmtx);
    }
#ifdef GEVR
    else if ((item == ITEM_FIST) && (g_CurrentPlayer->cur_item_weapon_getname == gevrRomButtMelee()))
#else
    else if ((item == ITEM_FIST) && (g_CurrentPlayer->cur_item_weapon_getname == ITEM_SNIPERRIFLE))
#endif
    {
        fistrot = D_80035C88;
        matrix_4x4_set_rotation_around_xyz(&fistrot, &tmpmtx);
        matrix_4x4_multiply_homogeneous_in_place(&tmpmtx, rotmtx);
        gunofs->x += -2.5f;
        gunofs->y += 27.8f;
        gunofs->z += 2.0f;
    }
#ifdef GEVR
    /*
     * The item's own fixed pose in the model frame: the sniper rifle held as a
     * club (the fist slot while carrying the sniper: butt first), the remote
     * detonator, the watch laser, the taser. Stereo builds the gun matrix from
     * the controller and would otherwise drop it (the club stayed barrel first).
     */
    extern s32 gevrStereoClubBat(s32 hand);   /* bondview2.c: the rifle butt as a bat (gun.c gevrGexBatPose) */
    matrix_4x4_copy(rotmtx, itemRot);
    if (g_gevrStereo && gevrStereoClubBat(handnum))
    {
        /* held as the sniper is to shoot: GE-X turns the rifle about the hand itself */
        matrix_4x4_set_identity(itemRot);
    }
#endif
}

#ifdef GEVR
/*
 * Stereo: the right controller places and turns the gun (bondview2.c
 * gevrStereoGunMatrix) in place of the flat viewmodel's offset, sway,
 * duck and crosshair lead, as Perfect Dark VR's useposrot branch does.
 * A reload/throw keyframe animation still plays in the gun's own frame.
 * #423: shared with another player's hands (gevrViewmodelPoseStill), there
 * `animated` FALSE: their hands are posed still, the keyframe animation is
 * this player's own.
 */
static s32 gevrViewmodelStereoMtx(GUNHAND handnum, ITEM_IDS item, struct hand *hand, Mtxf *itemRot, s32 animated,
                                  Mtxf *vrmtx)
{
    extern s32 gevrStereoGunMatrix(s32 handnum, Mtxf *out);
    /* Bean's rifle as the bat: turned whole into the PP7's glove (gun.c) */
    extern s32 gevrStereoClubBatGlove(s32 hand);
    extern s32 gevrBeanBatPose(s32 hand, Mtxf *rifle);
    extern s32 gevrMotionThrowOwnsHand(s32 hand);   /* bondview2.c */
    extern s32 gevrStereoClubBat(s32 hand);   /* bondview2.c: the rifle butt as a bat (gun.c gevrGexBatPose) */
    /* as the flat game nests them: item pose, then the keyframe
     * animation, then (instead of sway and aim) the controller */
    Mtxf pose;

    if (!gevrStereoGunMatrix(handnum, vrmtx))
    {
        return FALSE;
    }
    if (gevrStereoClubBatGlove(handnum))
    {
        gevrBeanBatPose(handnum, vrmtx);
    }
    matrix_4x4_copy(itemRot, &pose);
    /* not while the grip's motion throw owns the hand - winding up,
     * cooking or recovering (user: GoldenEye's throw swung the arm a
     * second time); a trigger stab or throw keeps its animation. Nor
     * the taser's thrust, either model: the arm itself reaches (user) */
    if (animated && hand->field_92C != 0 && !gevrStereoItemShown(item) && !gevrMotionThrowOwnsHand(handnum)
        && GEVR_ITEM_AS(item) != ITEM_TASER && !gevrStereoClubBat(handnum))
    {
        /*
         * The keyframe turn is in the model frame, which the flat
         * align also makes (-right, up, forward), but its offset is
         * added to gunofs in camera axes (right, up, back). In the
         * model frame x and z flip; kept as they were, the sniper
         * club's swing ran mirrored and the barrel end led.
         */
        Mtxf anim;

        matrix_4x4_copy(&hand->field_8EC, &anim);
        anim.m[3][0] = -anim.m[3][0];
        anim.m[3][2] = -anim.m[3][2];
        matrix_4x4_multiply_homogeneous_in_place(&anim, &pose);
    }
    matrix_4x4_multiply_homogeneous_in_place(vrmtx, &pose);
    matrix_4x4_copy(&pose, vrmtx);
    if (gevrStereoItemShown(item))
    {
        /* a gadget: into the fingers, at its real size */
        gevrStereoItemPose(item, vrmtx);
    }
    return TRUE;
}
#endif

/*
 * Whether the hand shows its first-person model (field_87F) and, with GEVR, a
 * gadget the flat game never showed (s_gevrHiddenShown): gunUpdateAndFire, and
 * #423's still pose of another player's hands (gevrViewmodelPoseStill).
 */
static void gunViewmodelShownTest(GUNHAND handnum, ITEM_IDS item, struct hand *hand)
{
#ifdef GEVR
    extern s32 gevrScreenGadget(s32 hand, s32 item);   /* bondview2.c */
#endif

    hand->field_87F = 1;

    if (((((((get_ptr_weapon_model_header_line(item) == 0) || (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) == 0)) || (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_HAND) != 0))
    || (hand->weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP)) || (hand->weapon_action_state == GUN_ANIM_STATE_SWITCH_HOLD)) || (Gun_hand_without_item(handnum) == 0)) || (get_itemtype_in_hand(handnum) == 0))
    {
        hand->field_87F = 0;
    }

    if ((hand->weapon_ammo_in_magazine <= 0) && (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_SINGLE_USE_RELOAD) != 0))
    {
        hand->field_87F = 0;
    }

#ifdef GEVR
    {
        /*
         * A GoldenEye X knife, grenade or mine holds the item in its own hand
         * (gun.c): GoldenEye's hidden hand (HIDE_FIRST_PERSON_HAND) and its
         * spent single-use item no longer hide it - gun.c hides the item alone,
         * so the GE-X hand stays (user: no original fist between throws). Every
         * other reason to hide it still does.
         */
        extern s32 gevrGexShowsItem(s32 hand, s32 item);
        const GexWeaponDef *gexItem = gevrGexWeaponForHand(handnum);

        if (hand->field_87F == 0 && gevrGexShowsItem(handnum, item) && gexItem->magMatrix < 0
            && get_ptr_weapon_model_header_line(item) != 0
            && bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) != 0
            && hand->weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP
            && hand->weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD
            && Gun_hand_without_item(handnum) != 0 && get_itemtype_in_hand(handnum) != 0)
        {
            hand->field_87F = 1;
        }
    }
#endif

#ifdef GEVR
    /* the flat test above without the hide flag, for the listed gadgets */
    s_gevrHiddenShown[handnum] = (g_gevrStereo ? gevrStereoItemShown(item) : gevrScreenGadget(handnum, item))
        && hand->field_87F == 0
        /* the gadget itself in the hand, not only picked on the watch: a mine
         * chosen while the sniper rifle was still out showed with it (#19) */
        && getCurrentPlayerWeaponId(handnum) == item
        && get_ptr_weapon_model_header_line(item) != 0
        /* mission devices have only the default stats, which never set the flag */
        && (gitem_structs[item].has_no_model != 0
            || bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) != 0)
        && hand->weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP
        && hand->weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD
        && Gun_hand_without_item(handnum) != 0
        && get_itemtype_in_hand(handnum) != 0
        && hand->field_92C == 0
        && !((hand->weapon_ammo_in_magazine <= 0) && (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_SINGLE_USE_RELOAD) != 0));
#endif
}

/* the gun matrix mirrored into a left hand where it is one, and at the model's 0.1 */
static void gunViewmodelMirrorScale(GUNHAND handnum, ITEM_IDS item, Mtxf *gunmtx)
{
#ifdef GEVR
    if (gevrLeftGadgetMirrored(handnum, item))
    {
        gevrLeftGadgetMirror(gunmtx);
    }
#endif
#ifdef GEVR
    if (((bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_MIRROR_DUAL) != 0) && (handnum == GUNLEFT))
        || gevrGexLeftMirrored(handnum))
#else
    if ((bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_MIRROR_DUAL) != 0) && (handnum == GUNLEFT))
#endif
    {
        matrix_column_1_scalar_multiply(-1.0f, gunmtx->m[0]);
    }

    matrix_scalar_multiply(IDO_POINT_ONE, gunmtx->m[0]);
}

/*
 * The first-person model's parts on the gun matrix (rwmtx[0]): the revolvers'
 * cylinder and hammer, the trigger finger, the cuff, the slide, the shotguns'
 * shells, and with GEVR GoldenEye X's joints. `still` (#423, another player's
 * hands, gevrViewmodelPoseStill): the finger and slide as they are, not stepped.
 */
static void gunViewmodelParts(GUNHAND handnum, ITEM_IDS item, struct hand *hand, ModelFileHeader *mdlhdr, Model *model,
                              Mtxf *gunmtx, Mtxf *rwmtx, s32 still)
{
    Mtxf tmpmtx;
    f32 rndf;
    f32 *swdata;
    f32 *cylinderdata;
    ModelNode **hammerdata;
    ModelNode *node;
    f32 *nodeptr;
    s32 sw6mtxidx;
    f32 *hingedata;
    f32 *sw7data;
    s32 sw7mtxidx;
    s32 shellidx;

    if (mdlhdr->Skeleton == (&skeleton_gun_revolver))
    {
        swdata = (f32 *) mdlhdr->Switches[4];

        if (swdata != NULL)
        {
            rndf = 0.0f;
            cylinderdata = (f32 *) ((ModelNode *) swdata)->Data;

            if (item == ITEM_RUGER)
            {
                if (hand->weapon_action_state == 1)
                {
#if defined(VERSION_EU)
                    rndf = (((hand->field_890 - (hand->weapon_ammo_in_magazine * 5)) + 0x19) * M_TAU_F) / 30.0f;
#else
                    rndf = (((hand->field_890 - (hand->weapon_ammo_in_magazine * 6)) + 0x1E) * M_TAU_F) / 36.0f;
#endif
                }
                else
                {
                    rndf = ((6 - hand->weapon_ammo_in_magazine) * M_TAU_F) / 6.0f;
                }
            }
            else if (hand->weapon_action_state == 1)
            {
#if defined(VERSION_EU)
            if (hand->field_890 < 5)
            {
                rndf = (hand->field_890 * M_TAU_F) / 30.0f;
            }
#else
            if (hand->field_890 < 6)
            {
                rndf = (hand->field_890 * M_TAU_F) / 36.0f;
            }
#endif
        }

            matrix_4x4_set_rotation_around_z(rndf, &tmpmtx);
            matrix_4x4_set_position((coord3d *) cylinderdata, &tmpmtx);
            matrix_4x4_multiply(gunmtx, &tmpmtx, &rwmtx[3]);
        }

        swdata = (f32 *) mdlhdr->Switches[5];

        if (swdata != NULL)
        {
            hammerdata = (ModelNode **) ((ModelNode *) swdata)->Data;

            if (hand->weapon_action_state == 1)
            {
#if defined(VERSION_EU)
                if (hand->field_890 < 2)
                {
                    rndf = (2.0f * ((-((f32) hand->field_890)) * DegToRad(30.0f))) / 5.0f;
                }
                else
                {
                    rndf = (2.0f * ((-((f32) (5 - hand->field_890))) * DegToRad(30.0f))) / 5.0f;
                }
#else
                if (hand->field_890 < 3)
                {
                    rndf = (2.0f * ((-((f32) hand->field_890)) * DegToRad(30.0f))) / 6.0f;
                }
                else
                {
                    rndf = (2.0f * ((-((f32) (6 - hand->field_890))) * DegToRad(30.0f))) / 6.0f;
                }
#endif
                matrix_4x4_set_rotation_around_x(rndf, &tmpmtx);
                matrix_4x4_set_position((coord3d *) hammerdata, &tmpmtx);
            }
            else
            {
                matrix_4x4_set_identity_and_position((coord3d *) hammerdata, &tmpmtx);
            }

            matrix_4x4_multiply(gunmtx, &tmpmtx, &rwmtx[4]);
        }
    }

    node = mdlhdr->Switches[6];

    if (node != NULL)
    {
        swdata = (f32 *) node->Data;
        sw6mtxidx = modelFindNodeMtxIndex(node, 0);
        if (!still)
        {
            sub_GAME_7F05E6B4(handnum, hand->weapon_hold_time);
        }

        if ((mdlhdr->numSwitches >= 0x1D) && (mdlhdr->Switches[28] != NULL))
        {
            hingedata = (f32 *) mdlhdr->Switches[28]->Data;
            guRotateF(tmpmtx.m, (((hand->field_A84 + M_TAU_F) - get_value_if_watch_is_on_hand_or_not(handnum)) * 360.0f) / M_TAU_F, hingedata[0] - hingedata[3], hingedata[1] - hingedata[4], hingedata[2] - hingedata[5]);
            matrix_4x4_set_position((coord3d *) swdata, &tmpmtx);
        }
        else
        {
            matrix_4x4_set_position_and_rotation_around_y(swdata, hand->field_A84, &tmpmtx);
        }

        matrix_4x4_multiply_homogeneous(gunmtx, &tmpmtx, &rwmtx[sw6mtxidx]);
    }

    if (mdlhdr->numSwitches >= 0x1E)
    {
        bondviewSelectCuff(model, mdlhdr, 0x1D);
    }

    node = mdlhdr->Switches[7];

    if (node != NULL)
    {
        sw7data = (f32 *) node->Data;
        sw7mtxidx = modelFindNodeMtxIndex(node, 0);
        if (!still)
        {
            sub_GAME_7F05E83C(handnum);
        }
        matrix_4x4_set_identity_and_position((coord3d *) sw7data, &tmpmtx);
        tmpmtx.m[3][2] -= hand->field_A88;
        matrix_4x4_multiply(gunmtx, &tmpmtx, &rwmtx[sw7mtxidx]);
    }

    shellidx = 0;

    /**
     * For the shotguns, show or hide the shells in the shell holder based on how much ammunition is in the player's reserve.
     */
    if (mdlhdr->numSwitches >= 0x13)
    {
        do
        {
            if (mdlhdr->Switches[18 + shellidx] != 0)
            {
                nodeptr = (f32 *) modelGetNodeRwData(model, mdlhdr->Switches[18 + shellidx]);

                if (nodeptr != NULL)
                {
                    *((s32 *) nodeptr) = hand->numvisibleshells >= (5 - shellidx);
                }
            }

            if (mdlhdr->Switches[23 + shellidx] != 0)
            {
                nodeptr = (f32 *) modelGetNodeRwData(model, mdlhdr->Switches[23 + shellidx]);

                if (nodeptr != NULL)
                {
                    *((s32 *) nodeptr) = hand->numvisibleshells >= (5 - shellidx);
                }
            }

            shellidx += 1;
        }
        while (shellidx != 5);
    }

    modelUpdateNodeRelations(model);
#ifdef GEVR
    {
        /* a GoldenEye X model: every joint from its parent (gun.c) */
        extern s32 gevrGexHeld(s32 hand);
        extern void gevrGexPoseGun(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx, GUNHAND hand);

        if (gevrGexHeld(handnum))
        {
            gevrGexPoseGun(mdlhdr, model, rwmtx, handnum);
        }
        else if (item == ITEM_FIST)
        {
            /* the unarmed hand drawn as GoldenEye's (gun.c gexfist logs GE-X's) */
            static u32 s_fistTick;

            if ((s_fistTick++ % 72) == 0)
            {
                sysLogPrintf(LOG_NOTE, "gexfist: hand %d is GoldenEye's own fist (named %d, matrices %d, root %.2f %.2f %.2f)",
                             handnum, g_CurrentPlayer->cur_item_weapon_getname, mdlhdr->numMatrices,
                             rwmtx[0].m[3][0], rwmtx[0].m[3][1], rwmtx[0].m[3][2]);
            }
        }
    }
#endif
}

void gunUpdateAndFire(GUNHAND handnum)
{
    Mtxf *rwmtx;
    Mtxf gunmtx;
    Mtxf flashmtx;
    Mtxf flash2mtx;
    Mtxf tmpmtx;
    ModelFileHeader *mdlhdr;
    coord3d gunofs = D_80035C40;
    Mtxf rotmtx;
    Mtxf aimmtx;
    struct hand *hand;
    s32 *flashvisptr;
    f32 *flashdata;
    ModelNode *node;
    s32 j;
    ITEM_IDS item;
    WeaponStats *itemstats;
    f32 rndf;
    u32 rnd;
    f32 stackpad_scale;
    coord3d blendedpos;
    coord3d blendedlook;
    coord3d blendedup;
    s32 i;
    u8 stackpad1[4];
    Model *model;
    coord3d flashpos;
    f32 flashscale;
    f32 flashext;
    f32 *nodeptr;
    f32 *nodepos;
    u8 stackpad2[4];

    flashvisptr = NULL;
    flashdata = NULL;
    hand = &g_CurrentPlayer->hands[handnum];
    item = get_item_in_hand_or_watch_menu(handnum);
    itemstats = get_ptr_item_statistics(item);

    /**
     * When switching from a single weapon to dual wielding, both gun models interpolate a little to the sides of the screen
     * over a period of 4 seconds. And when switching back to a single weapon that weapon moves back more towards the
     * center of the screen.
     */
    if (handnum == GUNRIGHT)
    {
        if (bondwalkItemCheckBitflags(get_item_in_hand_or_watch_menu(1), WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) != 0)
        {
            hand->field_A34 += (2.0f * g_GlobalTimerDelta) / 240.0f;

            if (hand->field_A34 > 2.0f)
            {
                hand->field_A34 = 2.0f;
            }
        }
        else
        {
            hand->field_A34 -= (2.0f * g_GlobalTimerDelta) / 240.0f;

            if (hand->field_A34 < 0.0f)
            {
                hand->field_A34 = 0.0f;
            }
        }
    }
    else if (bondwalkItemCheckBitflags(get_item_in_hand_or_watch_menu(0), WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) != 0)
    {
        hand->field_A34 -= (2.0f * g_GlobalTimerDelta) / 240.0f;

        if (hand->field_A34 < (-2.0f))
        {
            hand->field_A34 = -2.0f;
        }
    }
    else
    {
        hand->field_A34 += (2.0f * g_GlobalTimerDelta) / 240.0f;

        if (hand->field_A34 > 0.0f)
        {
            hand->field_A34 = 0.0f;
        }
    }

    /**
     * Gun sway system. This moves the held weapons in figure-eight pattern which becomes bigger depending how fast the player is moving.
     */
    blendedpos = D_80035C4C;
    blendedlook = D_80035C58;
    blendedup = D_80035C64;

    i = hand->curblendpos;

    coord3dCatmullRomInterp(&hand->blendpos[(i + 3) % 4], &hand->blendpos[i], &hand->blendpos[(i + 1) % 4], &hand->blendpos[(i + 2) % 4], hand->dampt, &blendedpos);
    coord3dCatmullRomInterp(&hand->blendlook[(i + 3) % 4], &hand->blendlook[i], &hand->blendlook[(i + 1) % 4], &hand->blendlook[(i + 2) % 4], hand->dampt, &blendedlook);
    coord3dCatmullRomInterp(&hand->blendup[(i + 3) % 4], &hand->blendup[i], &hand->blendup[(i + 1) % 4], &hand->blendup[(i + 2) % 4], hand->dampt, &blendedup);

    blendedpos.x *= g_CurrentPlayer->gunposamplitude;
    blendedpos.y *= g_CurrentPlayer->gunposamplitude;
    blendedpos.z *= g_CurrentPlayer->gunposamplitude;
    blendedpos.x += hand->weapon_theta_displacement;
    blendedpos.y += hand->weapon_verta_displacement;
    blendedpos.x += sub_GAME_7F05DCB8(handnum);

    j = 0;

    if (g_ClockTimer > 0)
    {
        do
        {
            j += 1;
            hand->spring_pos_x = (GUN_SPRING_DAMP * hand->spring_pos_x) + ((f32 *) (&blendedpos))[0];
            hand->spring_pos_y = (GUN_SPRING_DAMP * hand->spring_pos_y) + ((f32 *) (&blendedpos))[1];
            hand->spring_pos_z = (GUN_SPRING_DAMP * hand->spring_pos_z) + ((f32 *) (&blendedpos))[2];
            hand->spring_look_x = (GUN_SPRING_DAMP * hand->spring_look_x) + ((f32 *) (&blendedlook))[0];
            hand->spring_look_y = (GUN_SPRING_DAMP * hand->spring_look_y) + ((f32 *) (&blendedlook))[1];
            hand->spring_look_z = (GUN_SPRING_DAMP * hand->spring_look_z) + ((f32 *) (&blendedlook))[2];
            hand->spring_up_x = (GUN_SPRING_DAMP * hand->spring_up_x) + ((f32 *) (&blendedup))[0];
            hand->spring_up_y = (GUN_SPRING_DAMP * hand->spring_up_y) + ((f32 *) (&blendedup))[1];
            hand->spring_up_z = (GUN_SPRING_DAMP * hand->spring_up_z) + ((f32 *) (&blendedup))[2];
        }
        while (j < g_ClockTimer);
    }

    hand->sway_pos_x = hand->spring_pos_x * GUN_SPRING_SCALE;
    hand->sway_pos_y = hand->spring_pos_y * GUN_SPRING_SCALE;
    hand->sway_pos_z = hand->spring_pos_z * GUN_SPRING_SCALE;
    hand->sway_look_x = hand->spring_look_x * GUN_SPRING_SCALE;
    hand->sway_look_y = hand->spring_look_y * GUN_SPRING_SCALE;
    hand->sway_look_z = hand->spring_look_z * GUN_SPRING_SCALE;
    hand->sway_up_x = hand->spring_up_x * GUN_SPRING_SCALE;
    hand->sway_up_y = hand->spring_up_y * GUN_SPRING_SCALE;
    hand->sway_up_z = hand->spring_up_z * GUN_SPRING_SCALE;

    // Offset the weapon to the right or left side of the screen depending on which hand it's in.
    if (handnum == GUNRIGHT)
    {
        gunofs.x = (gunSetHorizontalOffset(handnum) + hand->sway_pos_x) + (*hand).gunofs2_x;
    }
    else
    {
        gunofs.x = (gunSetHorizontalOffset(handnum) + hand->sway_pos_x) - hand->gunofs2_x;
    }

    gunofs.y = hand->gunofs2_y + (itemstats->PosY + hand->sway_pos_y);
    gunofs.z = hand->gunofs2_z + (itemstats->PosZ + hand->sway_pos_z);
#ifdef GEVR
    {
        /* GE-X's hand-held rigs on the screen: at the PP7's place (gun.c gevrGexScreenAnchor) */
        extern s32 gevrGexScreenHand(GUNHAND hand);

        extern s32 gevrScreenGadget(s32 hand, s32 item);   /* bondview2.c */

        if (!g_gevrStereo && (gevrGexScreenHand(handnum) || gevrScreenGadget(handnum, item)))
        {
            WeaponStats *pp7 = get_ptr_item_statistics(ITEM_WPPK);

            gunofs.x += (handnum == GUNRIGHT ? 1.0f : -1.0f) * (pp7->PosX - itemstats->PosX);
            gunofs.y += pp7->PosY - itemstats->PosY;
            gunofs.z += pp7->PosZ - itemstats->PosZ;
        }

        /* Oddjob's hats in both hands: the knives' fists sit too close for two
         * brims, so on the flat screen each hand moves out (gevr_oddjobhat.c).
         * Eased: the gun hand stays up while the off hand rises, and slides
         * over instead of jumping. */
        {
            static f32 spread[MAX_PLAYER_COUNT][2];
            const s32 pl = get_cur_playernum();

            if (pl >= 0 && pl < MAX_PLAYER_COUNT)
            {
                f32 *cur = &spread[pl][handnum == GUNRIGHT ? 0 : 1];
                const f32 want = (!g_gevrStereo && item == ITEM_THROWKNIFE
                                  && get_item_in_hand_or_watch_menu(handnum == GUNRIGHT ? GUNLEFT : GUNRIGHT) == ITEM_THROWKNIFE)
                                 ? gevrHatDualSpread() : 0.0f;
                const f32 step = 0.7f * g_GlobalTimerDelta;   /* 10 units in about a quarter second */

                if (g_gevrStereo) *cur = 0.0f;
                else if (*cur < want) *cur = (want - *cur > step) ? *cur + step : want;
                else if (*cur > want) *cur = (*cur - want > step) ? *cur - step : want;
                gunofs.x += (handnum == GUNRIGHT ? 1.0f : -1.0f) * *cur;
            }
        }
    }
#endif

    if (((item == ITEM_ROCKETLAUNCH) || (item == ITEM_TRIGGER)) || (GEVR_ITEM_AS(item) == ITEM_WATCHLASER))
    {
        gunofs.y += g_CurrentPlayer->ducking_height_offset / (-100.0f);
        gunofs.z += (3.0f * g_CurrentPlayer->ducking_height_offset) / (-100.0f);

#ifdef GEVR
        /* Screen shape (gepc-ref D334): a 16:9 screen counts as the N64's
         * 16:9 ratio for the rocket launcher's lowered view model. */
        if ((item == ITEM_ROCKETLAUNCH) && portNativeAspect() >= 1.55f)
        {
            gunofs.y -= 3.0f;
        }
        else
#endif
        if ((item == ITEM_ROCKETLAUNCH) && (((cur_player_get_screen_setting() == SCREEN_SIZE_WIDESCREEN) || (cur_player_get_screen_setting() == SCREEN_SIZE_CINEMA)) || (get_screen_ratio() == SCREEN_RATIO_16_9)))
        {
            gunofs.y -= 3.0f;
        }
    }
    else if (GEVR_ITEM_AS(item) == ITEM_TASER)
    {
        gunofs.y += (2.5f * g_CurrentPlayer->ducking_height_offset) / (-100.0f);
        gunofs.z += (7.5f * g_CurrentPlayer->ducking_height_offset) / (-100.0f);
    }
    else
    {
        gunofs.y += (5.0f * g_CurrentPlayer->ducking_height_offset) / (-100.0f);
        gunofs.z += (15.0f * g_CurrentPlayer->ducking_height_offset) / (-100.0f);
    }

    if ((hand->weapon_firing_status != 0) && (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_00000020) != 0))
    {
        if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_00000040) != 0)
        {
            rnd = randomGetNext();
            rndf = (f32) ((u32) rnd);
            gunofs.x += 0.3f - ((rndf * (1.0f / M_U32_MAX_VALUE_F)) * 0.6f);
        }

        rnd = randomGetNext();
        rndf = (f32) ((u32) rnd);
        gunofs.y += 0.3f - ((rndf * (1.0f / M_U32_MAX_VALUE_F)) * 0.6f);
        rnd = randomGetNext();
        rndf = (f32) ((u32) rnd);
        gunofs.z += 0.3f - ((rndf * (1.0f / M_U32_MAX_VALUE_F)) * 0.6f);
    }

    gunofs.x += (((g_CurrentPlayer->field_FFC.x - getPlayer_c_screenleft()) - (getPlayer_c_screenwidth() * 0.5f)) * itemstats->PlayZ) / (getPlayer_c_screenwidth() * 0.5f);

    if ((g_CurrentPlayer->field_FFC.y - getPlayer_c_screentop()) > (getPlayer_c_screenheight() * 0.5f))
    {
        gunofs.y -= (((g_CurrentPlayer->field_FFC.y - getPlayer_c_screentop()) - (getPlayer_c_screenheight() * 0.5f)) * itemstats->PlayY) / (getPlayer_c_screenheight() * 0.5f);
    }
    else
    {
        gunofs.y -= (((g_CurrentPlayer->field_FFC.y - getPlayer_c_screentop()) - (getPlayer_c_screenheight() * 0.5f)) * itemstats->PlayX) / (getPlayer_c_screenheight() * 0.5f);
    }

    sub_GAME_7F05C614();
#ifdef GEVR
    Mtxf gevrItemRot;
    gunViewmodelItemTurn(handnum, item, &rotmtx, &gunofs, &gevrItemRot);
#else
    gunViewmodelItemTurn(handnum, item, &rotmtx, &gunofs, NULL);
#endif

    if (hand->field_92C != 0)
    {
        gunofs.x += hand->field_8EC.m[3][0];
        gunofs.y += hand->field_8EC.m[3][1];
        gunofs.z += hand->field_8EC.m[3][2];
        matrix_4x4_multiply_homogeneous_in_place(&hand->field_8EC, &rotmtx);
        rotmtx.m[3][0] = 0.0f;
        rotmtx.m[3][1] = 0.0f;
        rotmtx.m[3][2] = 0.0f;
    }
    else
    {
        hand->field_8E8 = 0.0f;
        hand->field_8DC = (-0.0f) + 0.0f;
        hand->field_8E0 = 0.0f;
        hand->field_8E4 = (-0.0f) + 0.0f;
    }

    matrix_4x4_set_basis_and_position_target(&tmpmtx, 0.0f, 0.0f, 0.0f, hand->sway_look_x, hand->sway_look_y, hand->sway_look_z, hand->sway_up_x, hand->sway_up_y, hand->sway_up_z);
    matrix_4x4_multiply_homogeneous_in_place(&tmpmtx, &rotmtx);
    matrix_4x4_align(&tmpmtx, 0.0f, gunofs.x - hand->field_A38, gunofs.y - hand->field_A3C, gunofs.z - hand->field_A40);
    matrix_4x4_multiply_homogeneous_in_place(&tmpmtx, &rotmtx);
#ifdef GEVR
    {
        Mtxf vrmtx;

        if (gevrViewmodelStereoMtx(handnum, item, hand, &gevrItemRot, TRUE, &vrmtx))
        {
            gunofs.x = vrmtx.m[3][0];
            gunofs.y = vrmtx.m[3][1];
            gunofs.z = vrmtx.m[3][2];
            matrix_4x4_copy(&vrmtx, &rotmtx);
            rotmtx.m[3][0] = 0.0f;
            rotmtx.m[3][1] = 0.0f;
            rotmtx.m[3][2] = 0.0f;
        }
    }
#endif
    matrix_4x4_copy(&rotmtx, &gunmtx);
    matrix_4x4_set_position(&gunofs, &gunmtx);
#ifdef GEVR
    if (!g_gevrStereo && gevrHandsMirrored())
    {
        /*
         * Left-handed mode on the screen, as in stereo: the whole camera-space
         * viewmodel mirrored across the view's centre line (x -> -x), so the
         * gun sits on the left, still pointing at the crosshair, held in a
         * left hand; a dual-wielded second gun moves to the right. The draw
         * swaps face culling (gunRenderFirstPersonGunModels).
         */
        s32 r;

        for (r = 0; r < 4; r++)
        {
            gunmtx.m[r][0] = -gunmtx.m[r][0];
        }
    }
#endif
    matrix_4x4_copy(&gunmtx, &hand->gunmtx_camspace);
    matrix_4x4_copy(&hand->throw_item_pos_related, &hand->throw_item_pos_related_prev);
#ifdef GEVR
    /*
     * Stereo: the gun matrix's rows carry the viewmodel scale (0.17, and a
     * gadget's own size). Thrown props, grenades, rockets and casings take
     * their world matrix from this one and multiply in their model scale, so
     * they came out a fraction of their size. Give them the flat game's plain
     * rotation; casings take the gun's scale back (gevrCasingThrowMtx).
     *
     * Units: stereo places the gun in view units of GEVR_UNITS_PER_METRE x
     * D_800364CC to the metre (5 cm each on the Dam), but the view-to-world
     * matrix has no scale, so the gun's offset from the eye (and its row
     * length) is divided by D_800364CC first. Without it thrown things and
     * casings started a fifth of the way from the eye to the gun, and casings
     * were a fifth of their size (probe log, HANDOFF 71).
     */
    s_gevrThrowScale[handnum] = 1.0f;
    if (g_gevrStereo)
    {
        extern f32 D_800364CC;
        f32 inv = D_800364CC > 1e-6f ? 1.0f / D_800364CC : 1.0f;
        Mtxf unit;
        s32 r, c;

        matrix_4x4_copy(&hand->gunmtx_camspace, &unit);
        for (r = 0; r < 3; r++)
        {
            f32 len = sqrtf(unit.m[r][0] * unit.m[r][0] + unit.m[r][1] * unit.m[r][1] + unit.m[r][2] * unit.m[r][2]);

            if (len > 1e-6f)
            {
                for (c = 0; c < 3; c++)
                {
                    unit.m[r][c] /= len;
                }
                if (r == 0)
                {
                    s_gevrThrowScale[handnum] = len * inv;
                }
            }
        }
        unit.m[3][0] *= inv;
        unit.m[3][1] *= inv;
        unit.m[3][2] *= inv;
        matrix_4x4_multiply_homogeneous(currentPlayerGetViewToWorldMtxf(), &unit, &hand->throw_item_pos_related);
    }
    else
#endif
    matrix_4x4_multiply_homogeneous(currentPlayerGetViewToWorldMtxf(), &hand->gunmtx_camspace, &hand->throw_item_pos_related);
#ifdef GEVR
    gevrDioHandPlace(&hand->throw_item_pos_related, NULL);   /* the Diorama: Bond's own gun (bondview2.c) */
#endif
    gunViewmodelShownTest(handnum, item, hand);

#ifdef GEVR

    gevrWatchHandTickHiddenFinger(handnum, item, hand->field_87F != 0 || s_gevrHiddenShown[handnum]);

    if (hand->field_87F != 0 || s_gevrHiddenShown[handnum])
#else
    if (hand->field_87F != 0)
#endif
    {
        mdlhdr = &g_CurrentPlayer->copy_of_body_obj_header[handnum];
        rwmtx = (Mtxf *) dynAllocate(mdlhdr->numMatrices * ((s32) (sizeof(Mtxf))));
        j = 0;

        if (mdlhdr->numMatrices > 0)
        {
            do
            {
                matrix_4x4_set_identity((Mtxf *) (((u8 *) rwmtx) + (j * ((s32) (sizeof(Mtxf))))));
                j += 1;
            }
            while (j < mdlhdr->numMatrices);
        }

        modelCalculateRwDataLen(mdlhdr);
#ifdef DEBUG
        /* RW capacity is in 32-bit words, as are numRecords and RwDataIndex. */
        if (mdlhdr->numRecords > sizeof(hand->weaponRwPool) / sizeof(hand->weaponRwPool[0]))
        {
                osSyncPrintf("Increase GUNSAVESIZE to %d!!! ", mdlhdr->numRecords);
        }
#endif
        model = &hand->weaponModel;

        if (mdlhdr->Switches);

        modelInit(model, mdlhdr, (s32 *)hand->weaponRwPool);
        sub_GAME_7F05E978(model, 1);
        sub_GAME_7F05EA94(model, hand->field_87E);
        node = mdlhdr->Switches[1];

        if (node != NULL)
        {
            if (&node->Data->Switch);

            flashvisptr = ((s32 *)hand->weaponRwPool) + node->Data->Switch.RwDataIndex;
        }

        if (mdlhdr->Switches[3] != NULL)
        {
            flashdata = (f32 *) mdlhdr->Switches[3]->Data;
        }
#ifdef GEVR
        else if (gevrGexHeld(handnum))
        {
            const GexWeaponDef *def = gevrGexWeaponForHand(handnum);
            extern s32 g_gevrStereo;
            extern void gevrGexScreenMuzzle(GUNHAND hand, f32 out[3]);
            static f32 s_screenMuzzle[2][3];

            gevrGexScreenMuzzle(handnum, s_screenMuzzle[handnum]);
            flashdata = (f32 *) (g_gevrStereo ? def->muzzle : s_screenMuzzle[handnum]);
        }
#endif

        hand->mtxlist = rwmtx;
        hand->weaponModel.render_pos = (RenderPosView *)rwmtx;

        gunViewmodelMirrorScale(handnum, item, &gunmtx);
#ifdef GEVR
        if (!g_gevrStereo && s_gevrHiddenShown[handnum])
        {
            extern void gevrGexScreenGadget(s32 item, Mtxf *m);   /* gun.c: in GE-X's hand */

            gevrGexScreenGadget(item, &gunmtx);
        }
#endif
        matrix_4x4_copy(&gunmtx, rwmtx);

        if (flashvisptr != NULL)
        {
            *flashvisptr = 0;
        }

        if (flashdata != NULL)
        {
            rnd = randomGetNext();
            rndf = (f32) ((u32) rnd);
            flashscale = ((rndf * (1.0f / M_U32_MAX_VALUE_F)) * 0.25f) + 1.0f;
            flashext = itemstats->MuzzleFlashExtension;

            flashpos = *(coord3d *) flashdata;
#ifdef GEVR
            /* A pack body's authored muzzle (gevrModGunMuzzle): the carrier's
             * flash is drawn there (the pack draw below), without its trim. */
            coord3d packFlash;
            const s32 packFlashed = gevrModGunMuzzle(handnum, &packFlash);
            if (packFlashed)
            {
                flashpos = packFlash;
            }
            else
            {
                if (item >= 0 && item < GEVR_MAX_WEAPONS)
                {
                    /* GoldenEye's, GoldenEye X's or Bean's models' own (gevr_scope.h) */
                    const float *trim = gevrMuzzleTrimOf(gevrFitLook(handnum), item);

                    flashpos.x += trim[0] * 10.0f;
                    flashpos.y += trim[1] * 10.0f;
                    flashpos.z += trim[2] * 10.0f;
                }
            }
#endif
            if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_00000001) != 0)
            {
                rnd = randomGetNext();
                rndf = (f32) ((u32) rnd);
                matrix_4x4_set_rotation_around_z((rndf * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F, &flashmtx);
                matrix_4x4_set_position(&flashpos, &flashmtx);
            }
            else
            {
                matrix_4x4_set_identity_and_position(&flashpos, &flashmtx);
            }

            matrix_scalar_multiply(flashscale, flashmtx.m[0]);
            matrix_column_3_scalar_multiply(flashext, flashmtx.m[0]);
            matrix_4x4_multiply_in_place(&gunmtx, &flashmtx);
#ifdef GEVR
            if (gevrGexHeld(handnum))
            {
                /* The converter appends a matrix for both flash lists. PD's
                 * joint 1 belongs to the forearm, and its animation matrices
                 * are filled later by gevrGexPoseGun. */
                matrix_4x4_copy(&flashmtx, &rwmtx[mdlhdr->numMatrices - 1]);
            }
            else
#endif
            {
                matrix_4x4_copy(&flashmtx, &rwmtx[1]);
            }

#ifdef GEVR
            {
                /* issue #31: the watch laser's beam leaves the watch on the left arm */
                extern s32 gevrStereoWatchItem(s32 item);
                extern s32 gevrStereoWatchPoint(f32 out[3]);
                f32 watch[3];

                if (handnum == GUNRIGHT && gevrStereoWatchItem(item) && gevrStereoWatchPoint(watch))
                {
                    flashmtx.m[3][0] = watch[0];
                    flashmtx.m[3][1] = watch[1];
                    flashmtx.m[3][2] = watch[2];
                }
            }
            { extern void gevrStereoNoteMuzzle(s32 handnum, f32 x, f32 y, f32 z);
              gevrStereoNoteMuzzle(handnum, flashmtx.m[3][0], flashmtx.m[3][1], flashmtx.m[3][2]); }
#endif
            hand->field_B58.x = flashmtx.m[3][0];
            hand->field_B58.y = flashmtx.m[3][1];
            hand->field_B58.z = flashmtx.m[3][2];
#ifdef GEVR
            /*
             * The muzzle point, where beams, tracers and launched grenades and
             * rockets start. In stereo the gun sits in view units (1 / D_800364CC
             * cm) but the view-to-world matrix carries no scale, the same
             * mismatch the throw matrix above corrects (HANDOFF 71): on the Dam
             * (0.2) the point landed a fifth of the way from the eye to the
             * muzzle - the watch laser's beam and the grenade launcher's rounds
             * came out of the face. Frigate (1.0) was right.
             */
            {
                extern s32 g_gevrStereo;
                extern f32 D_800364CC;

                if (g_gevrStereo && D_800364CC > 1e-6f)
                {
                    hand->field_B58.x /= D_800364CC;
                    hand->field_B58.y /= D_800364CC;
                    hand->field_B58.z /= D_800364CC;
                }
            }
#endif
            mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &hand->field_B58);
            hand->field_B64 = -flashmtx.m[3][2];
#ifdef GEVR
            {
                extern s32 g_gevrStereo;
                extern f32 D_800364CC;

                if (g_gevrStereo && D_800364CC > 1e-6f)
                {
                    hand->field_B64 /= D_800364CC;
                }
            }
            if (gevrDioHandPlace(NULL, &hand->field_B58)) hand->field_B64 = 0.0f;
#endif

            if (hand->field_87D != 0)
            {
#ifdef GEVR
                {
                    /* #386: the flash lights the room round the muzzle (field_B58, world) */
                    extern void gevrDlightPlayerGunFlash(s32 handnum, const coord3d *muzzle, s32 item);

                    gevrDlightPlayerGunFlash(handnum, &hand->field_B58, item);
                }
#endif
                if (flashvisptr != NULL)
                {
                    *flashvisptr = 1;
                }

                nodeptr = (f32 *) mdlhdr->Switches[2];

                if (nodeptr != NULL)
                {
                    nodepos = (f32 *) ((ModelNode *) nodeptr)->Data;
                    flashpos.x = (((((f32 *) nodepos)[0] * flashmtx.m[0][0]) + (((f32 *) nodepos)[1] * flashmtx.m[1][0])) + (((f32 *) nodepos)[2] * flashmtx.m[2][0])) + flashmtx.m[3][0];
                    flashpos.y = (((((f32 *) nodepos)[0] * flashmtx.m[0][1]) + (((f32 *) nodepos)[1] * flashmtx.m[1][1])) + (((f32 *) nodepos)[2] * flashmtx.m[2][1])) + flashmtx.m[3][1];
                    flashpos.z = (((((f32 *) nodepos)[0] * flashmtx.m[0][2]) + (((f32 *) nodepos)[1] * flashmtx.m[1][2])) + (((f32 *) nodepos)[2] * flashmtx.m[2][2])) + flashmtx.m[3][2];

                    matrix_4x4_align(&flash2mtx, (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F, -flashpos.x, -flashpos.y, -flashpos.z);
                    matrix_scalar_multiply(IDO_POINT_ONE * flashscale, flash2mtx.m[0]);
                    matrix_4x4_set_rotation_axis_angle(&aimmtx, 0, gunofs.x - hand->field_A38, gunofs.y - hand->field_A3C, gunofs.z - hand->field_A40);
                    matrix_4x4_multiply_in_place(&aimmtx, &flash2mtx);
                    matrix_row_3_scalar_multiply(flashext, flash2mtx.m[0]);
                    matrix_4x4_multiply_in_place(&rotmtx, &flash2mtx);
                    matrix_4x4_set_position(&flashpos, &flash2mtx);
                    matrix_4x4_copy(&flash2mtx, &rwmtx[2]);
#ifdef GEVR
                    gevrMuzzleStarFaceEye(&rwmtx[2]);
#endif
                }

                if (mdlhdr->Skeleton == (&skeleton_gun_kf7))
                {
                    nodeptr = (f32 *) mdlhdr->Switches[4];

                    if (nodeptr != NULL)
                    {
                        nodepos = (f32 *) ((ModelNode *) nodeptr)->Data;
                        flashpos.x = (((((f32 *) nodepos)[0] * flashmtx.m[0][0]) + (((f32 *) nodepos)[1] * flashmtx.m[1][0])) + (((f32 *) nodepos)[2] * flashmtx.m[2][0])) + flashmtx.m[3][0];
                        flashpos.y = (((((f32 *) nodepos)[0] * flashmtx.m[0][1]) + (((f32 *) nodepos)[1] * flashmtx.m[1][1])) + (((f32 *) nodepos)[2] * flashmtx.m[2][1])) + flashmtx.m[3][1];
                        flashpos.z = (((((f32 *) nodepos)[0] * flashmtx.m[0][2]) + (((f32 *) nodepos)[1] * flashmtx.m[1][2])) + (((f32 *) nodepos)[2] * flashmtx.m[2][2])) + flashmtx.m[3][2];
#ifdef GEVR
                        /* PORT: the decomp kept this scale in stackpad2[-8] (a
                         * slot before the array, to match the N64 stack) -
                         * undefined behaviour an optimised build may break, as
                         * init_path_table_links' did. */
                        {
                            f32 kf7scale = IDO_POINT_ONE * flashscale;
                            matrix_4x4_align(&flash2mtx, (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F, -flashpos.x, -flashpos.y, -flashpos.z);
                            matrix_scalar_multiply(kf7scale, flash2mtx.m[0]);
                        }
#else
                        ((f32 *) stackpad2)[-8] = IDO_POINT_ONE * flashscale;
                        matrix_4x4_align(&flash2mtx, (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F, -flashpos.x, -flashpos.y, -flashpos.z);
                        matrix_scalar_multiply(((f32 *) stackpad2)[-8], flash2mtx.m[0]);
#endif
                        matrix_4x4_set_rotation_axis_angle(&aimmtx, 0, gunofs.x - hand->field_A38, gunofs.y - hand->field_A3C, gunofs.z - hand->field_A40);
                        matrix_4x4_multiply_in_place(&aimmtx, &flash2mtx);
                        matrix_row_3_scalar_multiply(flashext, flash2mtx.m[0]);
                        matrix_4x4_multiply_in_place(&rotmtx, &flash2mtx);
                        matrix_4x4_set_position(&flashpos, &flash2mtx);
                        matrix_4x4_copy(&flash2mtx, &rwmtx[3]);
#ifdef GEVR
                        gevrMuzzleStarFaceEye(&rwmtx[3]);
#endif
                    }
                }
            }
        }
        else
        {
            hand->field_B58.x = hand->throw_item_pos_related.m[3][0];
            hand->field_B58.y = hand->throw_item_pos_related.m[3][1];
            hand->field_B58.z = hand->throw_item_pos_related.m[3][2];
            hand->field_B64 = -hand->gunmtx_camspace.m[3][2];
#ifdef GEVR
            {
                extern s32 g_gevrStereo;
                extern f32 D_800364CC;

                if (g_gevrStereo && D_800364CC > 1e-6f)
                {
                    hand->field_B64 /= D_800364CC;   /* as the muzzle point above */
                }
            }
            if (gevrDioHandPlace(NULL, NULL)) hand->field_B64 = 0.0f;   /* (its point is the throw matrix's) */
#endif
        }

#ifdef GEVR
        /* The authored point changes only the launch origin. Keep the
         * cartridge's own flash matrices and random draws, including models
         * that have no flash node or matrix at all. */
        extern s32 gevrStereoWatchItem(s32 item);
        coord3d packMuzzle;
        if (!gevrStereoWatchItem(item) && gevrModGunMuzzle(handnum, &packMuzzle)) {
            extern void gevrStereoNoteMuzzle(s32 hand, f32 x, f32 y, f32 z);
            extern f32 D_800364CC;
            mtx4TransformVecInPlace(&gunmtx, &packMuzzle);
            gevrStereoNoteMuzzle(handnum, packMuzzle.x, packMuzzle.y, packMuzzle.z);
            if (g_gevrStereo && D_800364CC > 1e-6f) {
                for (int axis = 0; axis < 3; ++axis) packMuzzle.f[axis] /= D_800364CC;
            }
            hand->field_B64 = -packMuzzle.z;
            mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &packMuzzle);
            hand->field_B58 = packMuzzle;
        }
#endif
        gunViewmodelParts(handnum, item, hand, mdlhdr, model, &gunmtx, rwmtx, FALSE);

        if (hand->weapon_firing_status != 0)
        {
            switch (GEVR_ITEM_AS(item))
            {
            case ITEM_WPPK:
            case ITEM_WPPKSIL:
            case ITEM_TT33:
            case ITEM_SKORPION:
            case ITEM_AK47:
            case ITEM_UZI:
            case ITEM_MP5K:
            case ITEM_MP5KSIL:
            case ITEM_SPECTRE:
            case ITEM_M16:
            case ITEM_FNP90:
            case ITEM_SNIPERRIFLE:
            case ITEM_RUGER:
            case ITEM_GOLDENGUN:
            case ITEM_SILVERWPPK:
            case ITEM_GOLDWPPK:
                gunCreateBeamForHand(handnum);
                hand->field_8A0 = hand->field_8A0 + 1;
                break;
            case ITEM_LASER:
            case ITEM_WATCHLASER:
#if defined(VERSION_JP) || defined(VERSION_EU)
                hand->field_8A0 = hand->field_8A0 + 1;
#endif
                gunCreateBeamForHand(handnum);
                break;
            }
        }
    }

    if (item == ITEM_ROCKETLAUNCH)
    {
        gunUpdateAttachedRocket(handnum);
    }

    if (hand->weapon_firing_status != 0)
    {
        sub_GAME_7F068508(handnum, bondviewGetPlayerStanHeight(g_CurrentPlayer));
        gunLaunchHandProjectile(handnum, item);
    }
}


void gunUpdateAndFireBothHands(void)
{
    gunUpdateAndFire(GUNRIGHT);
    gunUpdateAndFire(GUNLEFT);
}


/**
 * @param arg0:
 * @param item:
 * @param arg2:
 * @param arg3:
 *
 * Address 0x7F061948.
 *
 * This function adjusts the length of the bullet beam that's rendered on screen.
 * This function is used for both player and guard beams.
 *
 * The watch laser has a very short beam, in accordance with its range.
 * The laser also has a shortened one, but it appears this is to avoid graphical glitches.
 * Other weapons have their bullet beam capped at 10000 max length, otherwise if the player
 * fires into the void, there may be graphical glitches with the beam.
 *
*/
void CapBeamLengthAndDecideIfRendered(struct BeamRecord *arg0, ITEM_IDS item, coord3d *arg2, coord3d *arg3)
{
    f32 phi_f12_2;

    //arg0->pos.x = arg2->x;
    //arg0->pos.y = arg2->y;
    //arg0->pos.z = arg2->z;

    //arg0->delta.x = arg3->x - arg2->x;
    //arg0->delta.y = arg3->y - arg2->y;
    //arg0->delta.z = arg3->z - arg2->z;

    //phi_f12_2 = sqrtf((arg0->delta.f[0] * arg0->delta.f[0]) + (arg0->delta.f[1] * arg0->delta.f[1]) + (arg0->delta.f[2] * arg0->delta.f[2]));

    //arg0->delta.x *= 1.0f / phi_f12_2;
    //arg0->delta.y *= 1.0f / phi_f12_2;
    //arg0->delta.z *= 1.0f / phi_f12_2;


    arg0->pos.f[0] = arg2->f[0];
    arg0->pos.f[1] = arg2->f[1];
    arg0->pos.f[2] = arg2->f[2];

    arg0->delta.f[0] = arg3->x - arg2->x;
    arg0->delta.f[1] = arg3->f[1] - arg2->f[1];
    arg0->delta.f[2] = arg3->f[2] - arg2->f[2];

    phi_f12_2 = sqrtf((arg0->delta.f[0] * arg0->delta.f[0]) + (arg0->delta.f[1] * arg0->delta.f[1]) + (arg0->delta.f[2] * arg0->delta.f[2]));

    arg0->delta.f[0] *= 1.0f / phi_f12_2;
    arg0->delta.f[1] *= 1.0f / phi_f12_2;
    arg0->delta.f[2] *= 1.0f / phi_f12_2;

    if (GEVR_ITEM_AS(item) == ITEM_WATCHLASER)
    {
        if (phi_f12_2 > 300.0f)
        {
            phi_f12_2 = 300.0f;
        }
    }
    else
    {
        if (phi_f12_2 > 10000.0f)
        {
            phi_f12_2 = 10000.0f;
        }
    }

    arg0->unk00 = 0;
    arg0->item_id = (s8) item;
    arg0->unk1c = phi_f12_2;

    if (phi_f12_2 < 500.0f)
    {
        phi_f12_2 = 500.0f;
    }

    if (item == ITEM_LASER)
    {
        arg0->unk20 = 0.25f * phi_f12_2;
        arg0->unk24 = 0.6f * phi_f12_2;

        if (arg0->unk24 > 3000.0f)
        {
            arg0->unk24 = 3000.0f;
        }

        // Laser beams are rendered more often than other normal weapons
        arg0->unk28 = (-0.1f - ((f32) (u32)randomGetNext() * (1.0f / UINT_MAX) * 0.3f)) * phi_f12_2;
    }
    else if (GEVR_ITEM_AS(item) == ITEM_WATCHLASER)
    {
        arg0->unk24 = phi_f12_2;
        arg0->unk20 = 2.0f * phi_f12_2;

        if (phi_f12_2 > 3000.0f)
        {
            arg0->unk24 = 3000.0f;
        }

        // Always render the beam for the watch laser
        arg0->unk28 = 0.0f;
    }
    else
    {
        arg0->unk20 = 0.2f * phi_f12_2;
        arg0->unk24 = arg0->unk20;

        if (arg0->unk20 > 3000.0f)
        {
            arg0->unk24 = 3000.0f;
        }

        // Decide if a beam should be rendered for normal weapon bullets
        arg0->unk28 = ((2.0f * ((f32) (u32)randomGetNext() * (1.0f / UINT_MAX))) - 1.0f) * arg0->unk20;
    }

    if (arg0->unk1c <= arg0->unk28)
    {
        // No beam will be rendered
        arg0->unk00 = -1;
    }
}


void gunCreateBeamForHand(enum GUNHAND hand)
{
    coord3d *field_2A18;
    Mtxf *player_matrix;
    struct hand *hand_ptr;
    f32 val;
    struct ChrRecord *chr;
    f32 diff1_z;
    f32 diff1_y;
    f32 diff1_x;
    f32 diff2_z;
    f32 diff2_y;
    f32 diff2_x;
    BeamRecord *weapon_beam;

    hand_ptr = &g_CurrentPlayer->hands[hand];
    player_matrix = camGetWorldToScreenMtxf();

    val = -((((hand_ptr->item_related.x * player_matrix->m[0][2]) + (hand_ptr->item_related.y * player_matrix->m[1][2])) + (hand_ptr->item_related.z * player_matrix->m[2][2])) + player_matrix->m[3][2]);

    if (val < hand_ptr->field_B64)
    { 
        return; 
    }

    weapon_beam = &hand_ptr->weapon_beam;

    CapBeamLengthAndDecideIfRendered(weapon_beam, getCurrentPlayerWeaponId(hand), &hand_ptr->field_B58, &hand_ptr->item_related);

    if ((g_CurrentPlayer->prop->chr == NULL) || (getPlayerCount() < 2)) 
    { 
        return; 
    }

    chr = g_CurrentPlayer->prop->chr;

    diff1_x = hand_ptr->item_related.x - g_CurrentPlayer->field_2A18[hand].x;
    diff1_y = hand_ptr->item_related.y - g_CurrentPlayer->field_2A18[hand].y;
    diff1_z = hand_ptr->item_related.z - g_CurrentPlayer->field_2A18[hand].z;
    guNormalize(&diff1_x, &diff1_y, &diff1_z);

    diff2_x = hand_ptr->item_related.x - hand_ptr->field_B58.x;
    diff2_y = hand_ptr->item_related.y - hand_ptr->field_B58.y;
    diff2_z = hand_ptr->item_related.z - hand_ptr->field_B58.z;
    guNormalize(&diff2_x, &diff2_y, &diff2_z);

    val = acosf(
        + (diff2_z * diff1_z)
        + ((diff1_x * diff2_x)
        + (diff1_y * diff2_y)));

    if (val > 0.08726647f) 
    { 
        return; 
    }

    CapBeamLengthAndDecideIfRendered(&chr->beams[hand], getCurrentPlayerWeaponId(hand), &g_CurrentPlayer->field_2A18[hand], &hand_ptr->item_related);
}

#ifdef GEVR
/*
 * Online, another player's copy fires on this machine in its view pass (lv.c
 * gevrViewPass): the shot is traced there and its impact, sparks and sound
 * made, but that player's first-person gun is never drawn here, and
 * gunUpdateAndFire - whose gunCreateBeamForHand above gives a player's body
 * its tracer in a multiplayer game, the beam weaponRenderTracers draws for
 * the other players as split screen shows them - runs only for a view drawn
 * here. So a teammate's, an opponent's or a bot's shots showed their impacts
 * and no tracer, on every machine, host or guest, VR or flat (owner 2026-12-20, a
 * Quest and a PC in co-op). The pass brackets the copy's trace with these two
 * and gets the body's beam as gunCreateBeamForHand makes it, for the guns
 * gunUpdateAndFire gives one: from the body's gun (field_2A18) to the hit. As
 * Dab's Mod draws another player's shot online (netevents.c netEvPlayerShot:
 * the body's muzzle, chrmuzzlelastpos, to the hit, on that player's puppet),
 * without gunCreateBeamForHand's last test, that the body's gun is within 5
 * degrees of first person's muzzle as seen from the hit: a copy has no first
 * person muzzle here (a flat owner's shot leaves its eye, 30-40 units above
 * the body's gun, and a hit on the floor 4 m off was 6 degrees out).
 */
static s32 s_gevrTracerSet[2];   /* gunSetTracerTarget wrote the hand's hit since gevrCopyBeamBegin */

void gevrCopyBeamBegin(s32 hand)
{
    if (hand == GUNRIGHT || hand == GUNLEFT)
    {
        s_gevrTracerSet[hand] = FALSE;
    }
}

/* origin: where the copy's shot left, world; the pass's camera still on it */
void gevrCopyBeamEnd(s32 hand, const coord3d *origin)
{
    extern s32 D_80048380;
    static u32 s_logged[MAX_PLAYER_COUNT][2][2];   /* a beam or none, each logged now and then */
    struct hand *hand_ptr;
    ChrRecord *chr;
    Mtxf *w2s;
    coord3d start;
    const char *why = NULL;
    s32 item;
    s32 pn;
    s32 hit;

    if ((hand != GUNRIGHT && hand != GUNLEFT) || origin == NULL || g_CurrentPlayer == NULL
        || g_CurrentPlayer->prop == NULL || g_CurrentPlayer->prop->chr == NULL)
    {
        return;
    }
    hit = s_gevrTracerSet[hand];
    s_gevrTracerSet[hand] = FALSE;
    chr = g_CurrentPlayer->prop->chr;
    hand_ptr = &g_CurrentPlayer->hands[hand];
    item = getCurrentPlayerWeaponId(hand);
    if (hand_ptr->weapon_firing_status == 0)
    {
        return;
    }
    /* gunUpdateAndFire's list: the guns that make a beam */
    switch (GEVR_ITEM_AS(item))
    {
    case ITEM_WPPK:
    case ITEM_WPPKSIL:
    case ITEM_TT33:
    case ITEM_SKORPION:
    case ITEM_AK47:
    case ITEM_UZI:
    case ITEM_MP5K:
    case ITEM_MP5KSIL:
    case ITEM_SPECTRE:
    case ITEM_M16:
    case ITEM_FNP90:
    case ITEM_SNIPERRIFLE:
    case ITEM_RUGER:
    case ITEM_GOLDENGUN:
    case ITEM_SILVERWPPK:
    case ITEM_GOLDWPPK:
    case ITEM_LASER:
    case ITEM_WATCHLASER:
        break;
    default:
        return;
    }
    if (!hit)
    {
        why = "it hit nothing";
    }
    /* gunCreateBeamForHand's first test, the hit beyond the muzzle: the pass's
     * camera sits on the shot's origin, the muzzle at its depth 0 */
    w2s = camGetWorldToScreenMtxf();
    if (why == NULL && w2s != NULL
        && -((hand_ptr->item_related.x * w2s->m[0][2]) + (hand_ptr->item_related.y * w2s->m[1][2])
             + (hand_ptr->item_related.z * w2s->m[2][2]) + w2s->m[3][2]) < 0.0f)
    {
        why = "the hit is behind the muzzle";
    }
    /* the body's gun, as the body tick last placed it (bondview2.c, the gun on
     * screen this frame or the last); else the shot's origin, as that tick
     * falls back to first person's muzzle */
    start = (&g_CurrentPlayer->field_2A30)[hand] >= D_80048380 - 1 ? g_CurrentPlayer->field_2A18[hand] : *origin;
    if (why == NULL)
    {
        CapBeamLengthAndDecideIfRendered(&chr->beams[hand], item, &start, &hand_ptr->item_related);
    }
    /* play tests (test_coop_tracers_play.py): what the copy's shot made */
    pn = get_cur_playernum();
    if (pn >= 0 && pn < MAX_PLAYER_COUNT && (s_logged[pn][hand][why == NULL]++ % 30) == 0)
    {
        if (why == NULL)
        {
            sysLogPrintf(LOG_NOTE, "tracer: player %d hand %d's shot (item %d) makes its body's beam, %.0f long, %s "
                         "(gun %.0f %.0f %.0f, shot from %.0f %.0f %.0f to %.0f %.0f %.0f)",
                         pn, hand, item, chr->beams[hand].unk1c, chr->beams[hand].unk00 >= 0 ? "drawn" : "skipped by the game's chance",
                         start.x, start.y, start.z, origin->x, origin->y, origin->z,
                         hand_ptr->item_related.x, hand_ptr->item_related.y, hand_ptr->item_related.z);
        }
        else
        {
            sysLogPrintf(LOG_NOTE, "tracer: player %d hand %d's shot (item %d) makes no beam: %s "
                         "(gun %.0f %.0f %.0f, shot from %.0f %.0f %.0f to %.0f %.0f %.0f)",
                         pn, hand, item, why, start.x, start.y, start.z, origin->x, origin->y, origin->z,
                         hand_ptr->item_related.x, hand_ptr->item_related.y, hand_ptr->item_related.z);
        }
    }
}

/* a point, world, to the current view's normalised screen (-1..1, y up); FALSE behind the eye */
static s32 gevrBeamToScreen(const coord3d *p, f32 out[2])
{
    Mtxf *w2s = camGetWorldToScreenMtxf();
    Mtxf *proj = currentPlayerGetProjectionMatrixF();
    f32 v[3];
    f32 c[4];
    s32 i;

    if (w2s == NULL || proj == NULL)
    {
        return FALSE;
    }
    for (i = 0; i < 3; i++)
    {
        v[i] = p->x * w2s->m[0][i] + p->y * w2s->m[1][i] + p->z * w2s->m[2][i] + w2s->m[3][i];
    }
    for (i = 0; i < 4; i++)
    {
        c[i] = v[0] * proj->m[0][i] + v[1] * proj->m[1][i] + v[2] * proj->m[2][i] + proj->m[3][i];
    }
    if (!(c[3] > 1e-3f))
    {
        return FALSE;
    }
    out[0] = c[0] / c[3];
    out[1] = c[1] / c[3];
    return TRUE;
}

/* a point's depth in front of the current view's eye, world units */
static f32 gevrBeamDepth(const coord3d *p)
{
    Mtxf *w2s = camGetWorldToScreenMtxf();

    return w2s == NULL ? 0.0f : -(p->x * w2s->m[0][2] + p->y * w2s->m[1][2] + p->z * w2s->m[2][2] + w2s->m[3][2]);
}

/* a body's beam drawn in this view ("player N" or "guard N"), with its line on this screen;
 * a beam that runs past the eye (a shot at a player beside or in front of the viewer) is
 * cut 10 units in front of it, as the drawing clips it */
static void gevrLogBeamDrawn(const char *who, s32 n, s32 hand, BeamRecord *beam)
{
    coord3d a;
    coord3d b;
    f32 sa[2];
    f32 sb[2];
    f32 da;
    f32 db;

    a = beam->pos;
    b.x = beam->pos.x + beam->delta.x * beam->unk1c;
    b.y = beam->pos.y + beam->delta.y * beam->unk1c;
    b.z = beam->pos.z + beam->delta.z * beam->unk1c;
    da = gevrBeamDepth(&a);
    db = gevrBeamDepth(&b);
    if ((da > 10.0f) != (db > 10.0f))
    {
        const f32 t = (da - 10.0f) / (da - db);   /* where the depth is 10 */
        coord3d cut;

        cut.x = a.x + (b.x - a.x) * t;
        cut.y = a.y + (b.y - a.y) * t;
        cut.z = a.z + (b.z - a.z) * t;
        if (da > 10.0f)
        {
            b = cut;
        }
        else
        {
            a = cut;
        }
    }
    if (gevrBeamToScreen(&a, sa) && gevrBeamToScreen(&b, sb))
    {
        sysLogPrintf(LOG_NOTE, "tracer: player %d's view draws %s %d hand %d's beam (item %d), screen %.3f %.3f to %.3f %.3f",
                     get_cur_playernum(), who, n, hand, beam->item_id, sa[0], sa[1], sb[0], sb[1]);
    }
    else
    {
        sysLogPrintf(LOG_NOTE, "tracer: player %d's view draws %s %d hand %d's beam (item %d), an end behind the eye",
                     get_cur_playernum(), who, n, hand, beam->item_id);
    }
}

/*
 * propobj.c weaponRenderTracers: another player's body beam, drawn in this
 * view. Logged now and then for the play tests (test_coop_tracers_play.py),
 * with the whole shot line on this screen: where to look for it.
 */
void gevrNoteBeamDrawn(s32 playernum, s32 hand, BeamRecord *beam)
{
    static u32 s_drawn[MAX_PLAYER_COUNT][2];

    if (beam == NULL || beam->unk00 < 0 || playernum < 0 || playernum >= MAX_PLAYER_COUNT || hand < 0 || hand > 1
        || (s_drawn[playernum][hand]++ % 20) != 0)
    {
        return;
    }
    gevrLogBeamDrawn("player", playernum, hand, beam);
}

/* the same for a guard's beam (its chrnum), the guards' tracers online (test_coop_guard_tracers_play.py) */
void gevrNoteGuardBeamDrawn(ChrRecord *chr, s32 hand, BeamRecord *beam)
{
    static u32 s_drawn[64][2];

    if (chr == NULL || beam == NULL || beam->unk00 < 0 || hand < 0 || hand > 1
        || (s_drawn[chr->chrnum & 63][hand]++ % 20) != 0)
    {
        return;
    }
    gevrLogBeamDrawn("guard", chr->chrnum, hand, beam);
}
#endif


#ifdef GEVR
/* A beam in a look of its own (gevrThrowGuideDraw: a pack's throw guide): its
 * radius in the beam's vertex units (a tenth of a world unit; the tracer's
 * 30), its colour over the game's own image and alpha, and fading to nothing
 * at its far end. NULL: the game's own looks. */
typedef struct
{
    f32 radius;
    u8 rgb[3];
    s32 fade;
} GevrBeamStyle;
static const GevrBeamStyle *s_gevrBeamStyle;
#endif

Gfx *sub_GAME_7F061E18(Gfx *gdl, BeamRecord *flash, s32 arg2)
{
    f32 posz;
    Mtx *mtx;
    Mtxf mtxf;
    Vtx templatevtx;
    coord3d pos;
    coord3d *playerpos;
    f32 radius;
    f32 pad_after_radius[2];
    f32 startoffset;
    coord3d up;
    coord3d right;
    coord3d flareoffset;
    coord3d extraorigin;
    f32 extra_scale;
    struct sImageTableEntry *image;
    f32 d;
    Mtxf *worldtoscreen;
    coord3d tmp;
    coord3d divout;
    f32 divin[2];
    f32 f14;
    f32 f16;
    f32 f18;
    f32 dist_to_start;
    Vtx *vtx;
    f32 dist;
    Gfx *cmd;

    if (flash->unk00 >= 0)
    {
        templatevtx = D_80035C98;
        playerpos = bondviewGetCurrentPlayersPosition();
        startoffset = flash->unk28;
        dist = flash->unk24;
        flareoffset = D_80035CA8;
        extraorigin = D_80035CB4;
        extra_scale = 1.4142f; // ~√2
        image = flareimage3;
        worldtoscreen = camGetWorldToScreenMtxf();

        if (flash->item_id == ITEM_LASER)
        {
            radius = 50.0f;
            image = flareimage4;
        }
        else if (GEVR_ITEM_AS(flash->item_id) == ITEM_WATCHLASER)
        {
            radius = 10.0f;
            image = flareimage4;
            templatevtx.v.cn[3] = (randomGetNext() % 50) + 150;

            if ((randomGetNext() % 5) == 0)
            {
                templatevtx.v.cn[0] = (templatevtx.v.cn[1] = 255 - (randomGetNext() % 100));
            }
        }
        else
        {
            radius = 30.0f;
        }
#ifdef GEVR
        if (s_gevrBeamStyle != NULL)
        {
            radius = s_gevrBeamStyle->radius;
            templatevtx.v.cn[0] = s_gevrBeamStyle->rgb[0];
            templatevtx.v.cn[1] = s_gevrBeamStyle->rgb[1];
            templatevtx.v.cn[2] = s_gevrBeamStyle->rgb[2];
        }
#endif

        pos.f[0] = flash->pos.f[0];
        pos.f[1] = flash->pos.f[1];
        pos.f[2] = flash->pos.f[2];

        if (startoffset > 0.0f)
        {
            pos.f[0] += startoffset * flash->delta.f[0];
            pos.f[1] += startoffset * flash->delta.f[1];
            pos.f[2] += startoffset * flash->delta.f[2];
        }
        else
        {
            dist += startoffset;
            startoffset = 0.0f;
        }

        if (flash->unk1c < (startoffset + dist))
        {
            dist = flash->unk1c - startoffset;
        }

        right.f[0] = (flash->delta.f[1] * (playerpos->f[2] - (pos.f[2] + (dist * flash->delta.f[2])))) - (flash->delta.f[2] * (playerpos->f[1] - (pos.f[1] + (dist * flash->delta.f[1]))));
        right.f[1] = (flash->delta.f[2] * (playerpos->f[0] - (pos.f[0] + (dist * flash->delta.f[0])))) - (flash->delta.f[0] * (playerpos->f[2] - (pos.f[2] + (dist * flash->delta.f[2]))));
        right.f[2] = (flash->delta.f[0] * (playerpos->f[1] - (pos.f[1] + (dist * flash->delta.f[1])))) - (flash->delta.f[1] * (playerpos->f[0] - (pos.f[0] + (dist * flash->delta.f[0]))));

        if (((right.f[0] != 0.0f) || (right.f[1] != 0.0f)) || (right.f[2] != 0.0f))
        {
            guNormalize(&right.f[0], &right.f[1], &right.f[2]);
            right.f[0] *= radius;
            right.f[1] *= radius;
            right.f[2] *= radius;
        }
        else
        {
            right.f[0] = 0.0f;
            right.f[1] = radius;
            right.f[2] = 0.0f;
        }

        up.f[0] = (flash->delta.f[1] * right.f[2]) - (flash->delta.f[2] * right.f[1]);
        up.f[1] = (flash->delta.f[2] * right.f[0]) - (flash->delta.f[0] * right.f[2]);
        up.f[2] = (flash->delta.f[0] * right.f[1]) - (flash->delta.f[1] * right.f[0]);

        guNormalize(&up.f[0], &up.f[1], &up.f[2]);

        up.f[0] *= radius;
        up.f[1] *= radius;
        up.f[2] *= radius;

        if (flash->item_id == ITEM_LASER)
        {
            vtx = dynAllocateVertices(8);
        }
        else
        {
            vtx = dynAllocateVertices(4);
        }

        mtx = dynAllocateMatrix();

        matrix_4x4_set_identity_and_position(&pos, &mtxf);
        matrix_scalar_multiply(0.1f, (f32 *)&mtxf);
        matrix_4x4_multiply_homogeneous_in_place(worldtoscreen, &mtxf);
        matrix_4x4_f32_to_s32(&mtxf, (Mtxf *)mtx);

        vtx[0] = templatevtx;
        vtx[1] = templatevtx;
        vtx[2] = templatevtx;
        vtx[3] = templatevtx;

        if (flash->item_id == ITEM_LASER)
        {
            vtx[4] = templatevtx;
            vtx[5] = templatevtx;
            vtx[6] = templatevtx;
            vtx[7] = templatevtx;
        }

        if (GEVR_ITEM_AS(flash->item_id) == ITEM_WATCHLASER)
        {
            tmp.f[0] = pos.f[0] + flash->delta.f[0] * dist;
            tmp.f[1] = pos.f[1] + flash->delta.f[1] * dist;
            tmp.f[2] = pos.f[2] + flash->delta.f[2] * dist;

            mtx4TransformVecInPlace(worldtoscreen, &tmp);

            divin[0] = divin[1] = radius / 10.0f;

            dist_to_start = -tmp.f[2];
            divide3DCoordinates((coord3d *)divin, dist_to_start, &divout);

            if (divout.f[0] < 2.0f)
            {
                tmp.f[0] *= divout.f[0] * 0.5f;
                tmp.f[1] *= divout.f[0] * 0.5f;
                tmp.f[2] *= divout.f[0] * 0.5f;
            }

            mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &tmp);

            tmp.f[0] -= pos.f[0];
            tmp.f[1] -= pos.f[1];
            tmp.f[2] -= pos.f[2];

            flareoffset.x = tmp.f[0] * 10.0f;
            flareoffset.y = tmp.f[1] * 10.0f;
            flareoffset.z = tmp.f[2] * 10.0f;
        }
        else
        {
            flareoffset.x = flash->delta.f[0] * (dist * 10.0f);
            flareoffset.y = flash->delta.f[1] * (dist * 10.0f);
            flareoffset.z = flash->delta.f[2] * (dist * 10.0f);
        }

        vtx[0].v.ob[0] = right.f[0];
        vtx[0].v.ob[1] = right.f[1];
        vtx[0].v.ob[2] = right.f[2];
        vtx[0].v.tc[0] = image->width << 5;
        vtx[0].v.tc[1] = 0;

        vtx[1].v.ob[0] = -right.f[0];
        vtx[1].v.ob[1] = -right.f[1];
        vtx[1].v.ob[2] = -right.f[2];
        vtx[1].v.tc[0] = 0;
        vtx[1].v.tc[1] = 0;

        vtx[2].v.ob[0] = flareoffset.f[0] + (right.f[0] * 0.9f);
        vtx[2].v.ob[1] = flareoffset.f[1] + (right.f[1] * 0.9f);
        vtx[2].v.ob[2] = flareoffset.f[2] + (right.f[2] * 0.9f);
        vtx[2].v.tc[0] = image->width << 5;
        vtx[2].v.tc[1] = image->height << 5;

        vtx[3].v.ob[0] = flareoffset.f[0] - (right.f[0] * 0.9f);
        vtx[3].v.ob[1] = flareoffset.f[1] - (right.f[1] * 0.9f);
        vtx[3].v.ob[2] = flareoffset.f[2] - (right.f[2] * 0.9f);
        vtx[3].v.tc[0] = 0;
        vtx[3].v.tc[1] = image->height << 5;
#ifdef GEVR
        if (s_gevrBeamStyle != NULL && s_gevrBeamStyle->fade)
        {
            vtx[2].v.cn[3] = 0;   /* the far end: faded to nothing */
            vtx[3].v.cn[3] = 0;
        }
#endif

        if (flash->item_id == ITEM_LASER)
        {
            f14 = playerpos->f[0] - pos.f[0];
            f16 = playerpos->f[1] - pos.f[1];
            f18 = playerpos->f[2] - pos.f[2];

            dist_to_start = (f14 * f14) + (f16 * f16) + (f18 * f18);

            f14 = playerpos->f[0] - (pos.f[0] + (flash->delta.f[0] * dist));
            f16 = playerpos->f[1] - (pos.f[1] + (flash->delta.f[1] * dist));
            f18 = playerpos->f[2] - (pos.f[2] + (flash->delta.f[2] * dist));

            d = (f14 * f14) + (f16 * f16) + (f18 * f18);

            if (d < dist_to_start)
            {
                extraorigin.f[0] = flareoffset.f[0];
                extraorigin.f[1] = flareoffset.f[1];
                extraorigin.f[2] = flareoffset.f[2];
                extra_scale *= 0.9f;
            }

            vtx[4].v.ob[0] = extraorigin.f[0] + (up.f[0] * extra_scale);
            vtx[4].v.ob[1] = extraorigin.f[1] + (up.f[1] * extra_scale);
            vtx[4].v.ob[2] = extraorigin.f[2] + (up.f[2] * extra_scale);
            vtx[4].v.tc[0] = flareimage5->width << 5;
            vtx[4].v.tc[1] = flareimage5->height << 5;

            vtx[5].v.ob[0] = extraorigin.f[0] - (up.f[0] * extra_scale);
            vtx[5].v.ob[1] = extraorigin.f[1] - (up.f[1] * extra_scale);
            vtx[5].v.ob[2] = extraorigin.f[2] - (up.f[2] * extra_scale);
            vtx[5].v.tc[0] = 0;
            vtx[5].v.tc[1] = 0;

            vtx[6].v.ob[0] = extraorigin.f[0] + (right.f[0] * extra_scale);
            vtx[6].v.ob[1] = extraorigin.f[1] + (right.f[1] * extra_scale);
            vtx[6].v.ob[2] = extraorigin.f[2] + (right.f[2] * extra_scale);
            vtx[6].v.tc[0] = 0;
            vtx[6].v.tc[1] = flareimage5->height << 5;

            vtx[7].v.ob[0] = extraorigin.f[0] - (right.f[0] * extra_scale);
            vtx[7].v.ob[1] = extraorigin.f[1] - (right.f[1] * extra_scale);
            vtx[7].v.ob[2] = extraorigin.f[2] - (right.f[2] * extra_scale);
            vtx[7].v.tc[0] = flareimage5->width << 5;
            vtx[7].v.tc[1] = 0;
        }

        gSPClearGeometryMode(gdl++, G_CULL_BACK);

        // Ideally this should be something like gSPMatrix(gdl++ or cmd++, osVirtualToPhysical(mtx), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH) but I can't get these or similar forms to match
        {
            cmd = gdl++;
            cmd->words.w0 = _SHIFTL(G_MTX, 24, 8)
                | _SHIFTL(G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH, 16, 8)
                | _SHIFTL(sizeof(Mtx), 0, 16);
            cmd->words.w1 = osVirtualToPhysical(mtx);
        }

        if (flash->item_id == ITEM_LASER)
        {
            texSelect(&gdl, flareimage5, 4, arg2, 2);

            gSPVertex(gdl++, osVirtualToPhysical(vtx), 8, 0);

            gSP4Triangles(gdl++, 4, 5, 6, 4, 5, 7, 0, 0, 0, 0, 0, 0);

            texSelect(&gdl, image, 4, arg2, 2);

            gSP4Triangles(gdl++, 0, 2, 3, 0, 3, 1, 0, 0, 0, 0, 0, 0);
        }
        else
        {
            texSelect(&gdl, image, 4, arg2, 2);

            gSPVertex(gdl++, osVirtualToPhysical(vtx), 4, 0);

            gSP4Triangles(gdl++, 0, 2, 3, 0, 3, 1, 0, 0, 0, 0, 0, 0);
        }
    }

    return gdl;
}


#ifdef GEVR
/* The aim a shot or throw leaves along (bullet_path_from_screen_center's)
 * without the item's random spread, which draws random numbers: for what's
 * drawn every frame, the throw guide. The cartridge's thrown items' own
 * spread is the only difference from a throw's aim. */
static void gevrAimNoSpread(coord3d *origin, coord3d *dir, s32 hand)
{
    extern s32 gevrStereoShotFromEye(s32 handnum, coord2d *spreadpos, coord3d *origin, coord3d *dir);
    coord2d crosspos;

    crosspos.x = g_CurrentPlayer->crosshair_angle.f[0];
    crosspos.y = g_CurrentPlayer->crosshair_angle.f[1];
    if (gevrStereoShotFromEye(hand, &crosspos, origin, dir))
    {
        return;
    }
    origin->x = 0.0f;
    origin->y = 0.0f;
    origin->z = 0.0f;
    transformAndNormalizeByLength2Dto3D(&crosspos, dir, 1.0f);
}

#define GEVR_THROW_GUIDE_LENGTH 100.0f   /* world units: the launch's first stretch */

/*
 * The trigger throw's guide (#291): a short line from where a throw leaves
 * the hand along the way it would leave now, drawn as the game draws a
 * tracer (sub_GAME_7F061E18), from the throw's own calculation (gun.c
 * gevrThrowTrigger and gevrThrowAddMotion) less the item's random spread.
 * For a thrown weapon or gadget ready in the hand (idle, or the trigger
 * pressed: not while a throw leaves or the next one comes up), when the Throw
 * guide setting is on or a mod turned it on for the item (setStats'
 * throwGuide, in its look if the mod gave one), and not while the grip winds
 * up a motion throw.
 */
Gfx *gevrThrowGuideDraw(Gfx *gdl, s32 hand, s32 item)
{
    extern int VrThrowGuide;                          /* vr_settings_defaults.c */
    extern s32 gevrIsThrowable(s32 item);             /* input.c */
    extern s32 gevrMotionThrowOwnsHand(s32 hand);     /* bondview2.c */
    extern s32 gevrModThrowGuide(s32 item);           /* gevr_modgame.c */
    extern f32 gevrThrowBaseSpeed(s32 item);          /* gun.c */
    extern void gevrThrowTrigger(s32 hand, f32 speed, const coord3d *aim, coord3d *out);
    extern void gevrThrowAddMotion(coord3d *v);
    extern s32 gevrModThrowGuideLook(s32 item, f32 *length, f32 *width, u8 rgb[3], s32 *fade);   /* gevr_modgame.c */
    BeamRecord guide;
    GevrBeamStyle style;
    coord3d origin, aim, v;
    f32 len, length = GEVR_THROW_GUIDE_LENGTH, width = 0.0f;
    s32 k, styled;

    if (g_CurrentPlayer == NULL || !gevrIsThrowable(item) || gevrMotionThrowOwnsHand(hand)
        || !(VrThrowGuide || gevrModThrowGuide(item)))
    {
        return gdl;
    }
    if (g_CurrentPlayer->hands[hand].weapon_action_state != GUN_ANIM_STATE_IDLE
        && g_CurrentPlayer->hands[hand].weapon_action_state != GUN_ANIM_STATE_TRIGGER_PRESS)
    {
        return gdl;   /* nothing ready in the hand: a throw leaving, the next coming up */
    }
    styled = gevrModThrowGuideLook(item, &length, &width, style.rgb, &style.fade);
    style.radius = width * 5.0f;   /* half the width, in the beam's tenths */
    gevrAimNoSpread(&origin, &aim, hand);
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), (f32 *)&aim);
    gevrThrowTrigger(hand, gevrThrowBaseSpeed(item), &aim, &v);
    gevrThrowAddMotion(&v);
    len = sqrtf((v.f[0] * v.f[0]) + (v.f[1] * v.f[1]) + (v.f[2] * v.f[2]));
    if (!(len > 0.0f))
    {
        return gdl;
    }
    memset(&guide, 0, sizeof(guide));
    for (k = 0; k < 3; k++)
    {
        guide.pos.f[k] = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][k];   /* where a throw leaves */
        guide.delta.f[k] = v.f[k] / len;
    }
    guide.unk00 = 0;             /* drawn */
    guide.item_id = (s8)item;    /* a tracer's look: not a laser's */
    guide.unk1c = length;
    guide.unk20 = length;
    guide.unk24 = length;
    guide.unk28 = 0.0f;          /* from its start */
    s_gevrBeamStyle = styled ? &style : NULL;
    gdl = sub_GAME_7F061E18(gdl, &guide, 0);
    s_gevrBeamStyle = NULL;
    return gdl;
}
#endif


/*
* Address: 0x7F062B00
*/
void gunAdvanceBeamTimer(BeamRecord* beam)
{
    if (beam->unk00 >= 0)
    {
        if (g_ClockTimer < 3)
        {
#ifdef VERSION_US
            beam->unk28 += beam->unk20 * g_GlobalTimerDelta;
#else
            beam->unk28 += beam->unk20 * g_JP_GlobalTimerDelta;
#endif
        }
        else
        {
            beam->unk28 += beam->unk20 * (2.0f + ((f32) randomGetNext() * 2.3283064e-10f * 0.5f));
        }

        if (beam->unk1c <= beam->unk28)
        {
            beam->unk00 = -1;
            return;
        }

        beam->unk00++;
    }
}

#ifdef GEVR
/*
 * Stereo: a left arm. When the left hand holds no weapon, the unarmed (fist)
 * viewmodel the right hand uses is drawn on the left controller as well,
 * mirrored in its own frame the way GoldenEye draws a dual-wielded left gun
 * (row 0 negated, cull mode 2), with Bond's current sleeve. It has its own
 * buffer and model instance: the game's left-hand slot also carries the pause
 * watch, so it cannot be borrowed. Loaded once per level.
 */
#include <stdlib.h>

#define GEVR_FIST_BUFSIZE 0x23000
#define GEVR_FIST_MODELSIZE 0xF000

extern s32 g_gevrStereo;
extern s32 gevrStereoGunMatrix(s32 handnum, Mtxf *out);
extern s8 *get_ptr_item_text_call_line(ITEM_IDS item);

/*
 * Issue #53: tag the draws that follow a controller (0 left, 1 right; -1
 * ends). fast3d keeps them apart, and on the XR frames between game frames it
 * moves them by that controller's motion since the game frame instead of
 * leaving them where they were in the world (gfx_opengl.cpp gfx_vr_eye_replay).
 */
extern s32 g_gevrRemoteHands;   /* bondview2.c: another player's hands are drawn (#423, gevrRemoteHandsRender) */

static Gfx *gevrHandTag(Gfx *gdl, s32 ctrl)
{
    if (g_gevrRemoteHands)
    {
        return gdl;   /* in the world: on none of this player's controllers, nor the screen */
    }
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x565F0000 | (u32)(ctrl + 1)); /* VR_HAND_DRAW */
    }
#ifdef GEVR_FLAT
    else
    {
        /* A flat game: the gun is fixed to the screen. On a fast monitor's refreshes between
         * game frames the world is drawn again from the camera's newer turn (#274,
         * gfx_pc.cpp gfx_flat_redraw_frame) and the gun must not turn with it. */
        gDPNoOpTag(gdl++, 0x565F0000 | (u32)(ctrl < 0 ? 0 : 4)); /* VR_HAND_DRAW 4: the screen */
    }
#endif
    return gdl;
}

static u8 *s_gevrFistBuf;
static struct texpool s_gevrFistPool;
static ModelFileHeader s_gevrFistHeader;
static Model s_gevrFistModel;
static u32 s_gevrFistRw[256];
static s32 s_gevrFistStage = -1;
static s32 s_gevrFistReady;

static s32 gevrLeftFistLoad(void)
{
    ModelFileHeader *tmpl;
    s8 *name;

    if (s_gevrFistReady && s_gevrFistStage == bossGetStageNum())
    {
        return TRUE;
    }

    s_gevrFistReady = FALSE;
    s_gevrFistStage = bossGetStageNum();

    /*
     * The fist itself, not through get_ptr_*_line(ITEM_FIST): once Bond owns
     * the sniper rifle the game swaps "unarmed" for the rifle as a club
     * (cur_item_weapon_getname), and the hand that holds gadgets, keycards
     * and the empty hand after a throw came out as a sniper rifle.
     */
    tmpl = gitem_structs[ITEM_FIST].item_header;
    name = (s8 *) gitem_structs[ITEM_FIST].item_file_name;
    if (tmpl == NULL || name == NULL)
    {
        return FALSE;
    }
    if (s_gevrFistBuf == NULL)
    {
        s_gevrFistBuf = malloc(GEVR_FIST_BUFSIZE);
        if (s_gevrFistBuf == NULL)
        {
            return FALSE;
        }
    }

    s_gevrFistHeader = *tmpl;
    texInitPool(&s_gevrFistPool, s_gevrFistBuf + GEVR_FIST_MODELSIZE, GEVR_FIST_BUFSIZE - GEVR_FIST_MODELSIZE);
    load_object_fill_header(&s_gevrFistHeader, (u8 *)name, s_gevrFistBuf, GEVR_FIST_MODELSIZE, &s_gevrFistPool);
    modelCalculateRwDataLen(&s_gevrFistHeader);

    if (s_gevrFistHeader.RootNode == NULL || (u32)s_gevrFistHeader.numRecords > ARRAYCOUNT(s_gevrFistRw))
    {
        sysLogPrintf(LOG_ERROR, "stereo: left arm model did not load (%d records)", s_gevrFistHeader.numRecords);
        return FALSE;
    }

    sysLogPrintf(LOG_NOTE, "stereo: left arm loaded (%s, %d matrices)", name, s_gevrFistHeader.numMatrices);
    s_gevrFistReady = TRUE;
    return TRUE;
}

/*
 * Issue #41: a grenade held in the fist viewmodel (the open karate-chop
 * hand) looked wrong; the taser viewmodel's hand is curled round a grip, as
 * a hand holding a grenade is (user). A private copy of GtaserZ with the
 * taser itself taken out: its hand and sleeve are the display lists under
 * the hand switches (8-11, the ones sub_GAME_7F05E978 shows; they draw with
 * the fist's skin and cuff textures 0x701-0x706), the taser's body parts sit
 * under BSP nodes (textures 0x581-0x589, 0x394, 0x17/0x18), and its arc is
 * a collision display list (switch 16). Measured from the ROM. Drawn through
 * the same gun matrix as the taser, the hand lands where the taser's does.
 */
#define GEVR_TASERHAND_BUFSIZE 0x40000
#define GEVR_TASERHAND_MODELSIZE 0x10000

static u8 *s_gevrTaserHandBuf;
static struct texpool s_gevrTaserHandPool;
static ModelFileHeader s_gevrTaserHandHeader;
static Model s_gevrTaserHandModel;
static u32 s_gevrTaserHandRw[256];
static s32 s_gevrTaserHandStage = -1;
static s32 s_gevrTaserHandReady;

/* the display lists not under a switch: the taser's own parts */
static s32 gevrHideUnswitchedDls(ModelNode *node)
{
    s32 n = 0;

    while (node != NULL)
    {
        u32 op = node->Opcode & 0xFF;

        if ((op == MODELNODE_OPCODE_DL
             && (node->Parent == NULL || (node->Parent->Opcode & 0xFF) != MODELNODE_OPCODE_SWITCH))
            || op == MODELNODE_OPCODE_DLCOLLISION)
        {
            if (op == MODELNODE_OPCODE_DL)
            {
                node->Data->DisplayList.Primary = NULL;
                node->Data->DisplayList.Secondary = NULL;
            }
            else
            {
                node->Data->DisplayListCollisions.Primary = NULL;
                node->Data->DisplayListCollisions.Secondary = NULL;
            }
            n++;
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
            if (node != NULL)
            {
                node = node->Next;
            }
        }
    }
    return n;
}

static s32 gevrTaserHandLoad(void)
{
    ModelFileHeader *tmpl;
    s8 *name;
    s32 hidden;

    if (s_gevrTaserHandReady && s_gevrTaserHandStage == bossGetStageNum())
    {
        return TRUE;
    }

    s_gevrTaserHandReady = FALSE;
    s_gevrTaserHandStage = bossGetStageNum();

    if (GEVR_ITEM_AS(ITEM_TASER) != ITEM_TASER)
    {
        return FALSE;   /* a hack campaign's own gun is on the taser's file */
    }
    tmpl = gitem_structs[ITEM_TASER].item_header;
    name = (s8 *) gitem_structs[ITEM_TASER].item_file_name;
    if (tmpl == NULL || name == NULL)
    {
        return FALSE;
    }
    if (s_gevrTaserHandBuf == NULL)
    {
        s_gevrTaserHandBuf = malloc(GEVR_TASERHAND_BUFSIZE);
        if (s_gevrTaserHandBuf == NULL)
        {
            return FALSE;
        }
    }

    s_gevrTaserHandHeader = *tmpl;
    texInitPool(&s_gevrTaserHandPool, s_gevrTaserHandBuf + GEVR_TASERHAND_MODELSIZE,
                GEVR_TASERHAND_BUFSIZE - GEVR_TASERHAND_MODELSIZE);
    load_object_fill_header(&s_gevrTaserHandHeader, (u8 *)name, s_gevrTaserHandBuf, GEVR_TASERHAND_MODELSIZE,
                            &s_gevrTaserHandPool);
    modelCalculateRwDataLen(&s_gevrTaserHandHeader);

    if (s_gevrTaserHandHeader.RootNode == NULL
        || (u32)s_gevrTaserHandHeader.numRecords > ARRAYCOUNT(s_gevrTaserHandRw))
    {
        sysLogPrintf(LOG_ERROR, "stereo: taser hand model did not load (%d records)", s_gevrTaserHandHeader.numRecords);
        return FALSE;
    }

    hidden = gevrHideUnswitchedDls(s_gevrTaserHandHeader.RootNode);
    sysLogPrintf(LOG_NOTE, "stereo: taser hand loaded (%s, %d matrices, %d taser parts hidden)",
                 name, s_gevrTaserHandHeader.numMatrices, hidden);
    s_gevrTaserHandReady = TRUE;
    return TRUE;
}

/*
 * The fist viewmodel (the right hand's own) on the right controller while
 * the game draws nothing there: a hand-held item with no model (keycards),
 * the empty hand after a mine or grenade leaves it, and the hand holding a
 * gadget whose model is only the object. Not during a weapon switch.
 *
 * The same for the left hand when it holds a gadget (#56: picked on its
 * panel): the right's hand mirrored into a left hand, as the two-handed
 * hold's (gevrRenderLeftArm), round the mirrored gadget
 * (gevrLeftGadgetMirrored). Its empty hand is that arm's.
 */
extern s32 gevrStereoItemNeedsFist(s32 item);
extern s32 gevrStereoItemHand(s32 item);   /* bondview2.c: GEVR_ITEM_HAND_* */
extern s32 gevrGexShowsItem(s32 hand, s32 item);   /* gun.c: GoldenEye X's rig, with its own hand */
extern s32 gevrStereoWatchItem(s32 item);  /* bondview2.c: the watch laser, the detonator (#31) */
extern s32 gevrStereoWatchGrip(void);      /* bondview2.c: the gun hand is at the watch (#31) */
extern s32 gevrStereoWatchHandMatrix(Mtxf *out);

static Gfx *gevrRenderItemHand(Gfx *gdl, ModelRenderData *templ, GUNHAND handnum)
{
    ModelRenderData renderdata;
    Mtxf armmtx;
    Mtxf *rwmtx;
    s32 item = get_item_in_hand_or_watch_menu(handnum);
    s32 j;
    Model *mdl = &s_gevrFistModel;
    ModelFileHeader *hdr = &s_gevrFistHeader;
    u32 *rw = s_gevrFistRw;
    /* left-handed mode mirrors the gun matrix too: the left hand's then cancels */
    s32 mirror = gevrStereoMirrored() != (handnum == GUNLEFT);

    if (!g_gevrStereo)
    {
        /* the screen: GE-X's hand holds a gadget the flat game never drew (gun.c) */
        extern Gfx *gevrGexDrawItemHand(Gfx *gdl, ModelRenderData *templ, GUNHAND hand, s32 mirror, s32 *drawn);
        s32 drawn = FALSE;

        if (handnum == GUNRIGHT && s_gevrHiddenShown[handnum] && !g_CurrentPlayer->bonddead
            && g_CurrentPlayer->watch_animation_state == 0)
        {
            gdl = gevrGexDrawItemHand(gdl, templ, handnum, FALSE, &drawn);
        }
        return gdl;
    }
    if (g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state != 0
        || item == ITEM_UNARMED || item == ITEM_TANKSHELLS || item == ITEM_SUIT_LF_HAND)
    {
        return gdl;
    }
    if (g_CurrentPlayer->hands[handnum].field_87F != 0 && !gevrStereoWatchItem(item))
    {
        return gdl;     /* the game draws the weapon (with its hand) */
    }
    if (gevrGexShowsItem(handnum, item))
    {
        return gdl;     /* GoldenEye X's rig has its own hand (gun.c) */
    }
    if (gevrStereoWatchItem(item) && gevrStereoWatchGrip())
    {
        return gdl;     /* the hand is holding the watch (gevrRenderWatchGripHand) */
    }
    switch (g_CurrentPlayer->hands[handnum].weapon_action_state)
    {
        case GUN_ANIM_STATE_SWITCH_LOWER:
        case GUN_ANIM_STATE_SWITCH_SWAP:
        case GUN_ANIM_STATE_SWITCH_HOLD:
        case GUN_ANIM_STATE_SWITCH_RAISE:
            return gdl; /* between weapons the flat game shows no hand either */
        default:
            break;
    }
    if (s_gevrHiddenShown[handnum] && !gevrStereoItemNeedsFist(item))
    {
        return gdl;     /* the gadget's model has its own hand */
    }
    if (!gevrStereoGunMatrix(handnum, &armmtx))
    {
        return gdl;
    }
    {
        /* GoldenEye X's models: its hand holds the gadget (gun.c), not GoldenEye's fist */
        extern Gfx *gevrGexDrawItemHand(Gfx *gdl, ModelRenderData *templ, GUNHAND hand, s32 mirror, s32 *drawn);
        s32 drawn = FALSE;

        gdl = gevrGexDrawItemHand(gdl, templ, handnum, mirror, &drawn);
        if (drawn)
        {
            return gdl;
        }
    }
    /* issue #41: a grenade in the taser's gripping hand, not the open fist */
    if (s_gevrHiddenShown[handnum] && gevrStereoItemHand(item) == 2 && gevrTaserHandLoad())
    {
        mdl = &s_gevrTaserHandModel;
        hdr = &s_gevrTaserHandHeader;
        rw = s_gevrTaserHandRw;
    }
    else if (!gevrLeftFistLoad())
    {
        return gdl;
    }

    if (handnum == GUNLEFT)
    {
        /* a left hand: mirrored in the model's own frame */
        matrix_column_1_scalar_multiply(-1.0f, armmtx.m[0]);
    }
    matrix_scalar_multiply(IDO_POINT_ONE, armmtx.m[0]);

    rwmtx = (Mtxf *) dynAllocate(hdr->numMatrices * ((s32) sizeof(Mtxf)));
    for (j = 0; j < hdr->numMatrices; j++)
    {
        matrix_4x4_set_identity(&rwmtx[j]);
    }
    matrix_4x4_copy(&armmtx, &rwmtx[0]);

    modelInit(mdl, hdr, (s32 *) rw);
    sub_GAME_7F05E978(mdl, 1);
    sub_GAME_7F05EA94(mdl, g_CurrentPlayer->hands[handnum].field_87E);
    if (hdr->numSwitches >= 0x1E)
    {
        bondviewSelectCuff(mdl, hdr, 0x1D);
    }
    if (mdl == &s_gevrTaserHandModel && hdr->numSwitches > 16 && hdr->Switches[16] != NULL
        && (hdr->Switches[16]->Opcode & 0xFF) == MODELNODE_OPCODE_DLCOLLISION)
    {
        /* the taser's arc draws from its run-time data, not the file's */
        modelGetNodeRwData(mdl, hdr->Switches[16])->DisplayListCollisions.gdl = NULL;
    }
    mdl->render_pos = (RenderPosView *) rwmtx;

    renderdata = *templ;
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.envcolour.word = gevrPlayerFloorShade(hdr);   /* #441: no floor shade on a model Bean draws */
    renderdata.zbufferenabled = 1;

    matrix_4x4_7F058C64();
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    subdraw(&renderdata, mdl);
    gdl = renderdata.gdl;
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    bondviewTransformManyPosToViewMatrix(mdl->render_pos, hdr->numMatrices);
    matrix_4x4_7F058C88();

    return gdl;
}

static Gfx *gevrRenderLeftArm(Gfx *gdl, ModelRenderData *templ)
{
    ModelRenderData renderdata;
    Mtxf armmtx;
    Mtxf *rwmtx;
    s32 j;
    Model *mdl = &s_gevrFistModel;
    ModelFileHeader *hdr = &s_gevrFistHeader;
    u32 *rw = s_gevrFistRw;
    s32 held = gevrStereoTwoHandGrip();
    s32 gun = held ? gevrStereoTwoHandGun() : GUNRIGHT;
    s32 support = held ? 1 - gun : GUNLEFT;
    s32 item = get_item_in_hand_or_watch_menu(support);
    s32 mirror = (support == GUNLEFT) != gevrStereoMirrored();

    if (!g_gevrStereo
        || (item != ITEM_UNARMED && item != ITEM_FIST)
        || g_CurrentPlayer->watch_animation_state != 0
        || g_CurrentPlayer->bonddead)
    {
        return gdl;
    }
    /*
     * Issue #35: holding the gun, it is the taser's gripping hand (#41, the
     * grenade's hand; user) rather than the clenched fist, and bondview2.c
     * gevrStereoTwoHandMatrix trims its turn and puts its palm where it
     * holds (user: it should cup the bottom of the gun). It is turned as
     * the gun is - the gun hand's matrix, mirrored into the other hand - so
     * it is pinned to the gun in turn as well as place (user: it still
     * pivoted with the off-hand controller). Its turn is set with the
     * launcher's Gun fit, holding with both hands.
     */
    {
        extern s32 gevrGexMagState(s32 hand, f32 off[3]);
        const s32 mag = gun == GUNRIGHT ? gevrGexMagState(GUNRIGHT, NULL) : 0;

        if (mag == 1 || mag == 2)   /* GEVR_GEXMAG_GRIPPED, _INHAND */
        {
            return gdl;   /* GoldenEye X's left hand has the magazine (gun.c) */
        }
    }
    if (!gevrStereoGunMatrix(held ? gun : support, &armmtx))
    {
        return gdl;
    }
    if (held && gevrTaserHandLoad())
    {
        mdl = &s_gevrTaserHandModel;
        hdr = &s_gevrTaserHandHeader;
        rw = s_gevrTaserHandRw;
    }
    if (mdl == &s_gevrFistModel && !gevrLeftFistLoad())
    {
        return gdl;
    }

    /* Mirror only a logical left support hand, then apply the viewmodel scale. */
    if (support == GUNLEFT) matrix_column_1_scalar_multiply(-1.0f, armmtx.m[0]);
    matrix_scalar_multiply(IDO_POINT_ONE, armmtx.m[0]);
    if (held)
    {
        extern s32 gevrStereoTwoHandMatrix(Mtxf *m);

        gevrStereoTwoHandMatrix(&armmtx);
    }

    rwmtx = (Mtxf *) dynAllocate(hdr->numMatrices * ((s32) sizeof(Mtxf)));
    for (j = 0; j < hdr->numMatrices; j++)
    {
        matrix_4x4_set_identity(&rwmtx[j]);
    }
    matrix_4x4_copy(&armmtx, &rwmtx[0]);

    modelInit(mdl, hdr, (s32 *) rw);
    sub_GAME_7F05E978(mdl, 1);
    sub_GAME_7F05EA94(mdl, g_CurrentPlayer->hands[gun].field_87E);
    if (hdr->numSwitches >= 0x1E)
    {
        bondviewSelectCuff(mdl, hdr, 0x1D);
    }
    if (mdl == &s_gevrTaserHandModel && hdr->numSwitches > 16 && hdr->Switches[16] != NULL
        && (hdr->Switches[16]->Opcode & 0xFF) == MODELNODE_OPCODE_DLCOLLISION)
    {
        /* the taser's arc draws from its run-time data, not the file's */
        modelGetNodeRwData(mdl, hdr->Switches[16])->DisplayListCollisions.gdl = NULL;
    }
    mdl->render_pos = (RenderPosView *) rwmtx;

    renderdata = *templ;
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.envcolour.word = gevrPlayerFloorShade(hdr);   /* #441: no floor shade on a model Bean draws */
    renderdata.zbufferenabled = 1;

    matrix_4x4_7F058C64();
    /* The fist's display lists turn on back-face culling themselves, and the
     * mirror inverts every winding, so their culling would keep only the
     * inside faces (a hollow, inside-out arm). fast3d swaps front and back
     * between these tags (VR_CULL_MIRROR_BEGIN/END, port/vr/vr_openxr.h). */
    /* Handedness swaps physical controllers; culling follows the final hand mirror. */
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000);
    }
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH);
    renderdata.cullmode = CULLMODE_NONE;
    subdraw(&renderdata, mdl);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001);
    }
    bondviewTransformManyPosToViewMatrix(mdl->render_pos, hdr->numMatrices);
    matrix_4x4_7F058C88();

    return gdl;
}

/*
 * Mixed Reality (Window / Diorama): render James Bond's authentic 3D off-hand
 * (s_gevrFistModel while open/reaching, s_gevrTaserHandModel while gripping or
 * holding a plucked character — complete with Bond's mission tuxedo/suit cuff)
 * at the user's real 1:1 physical hand pose inside VR_MR_ROOM_PASS. The watch
 * arm when it loads (bondview2.c gevrMrRenderWatchArm), the fist as a fallback.
 * A spectator's other hand: the same arm mirrored, without the watch (owner,
 * 2026-12-03), while it points or holds a player; no fallback there.
 */
static Gfx *gevrMrRenderHand(Gfx *gdl, s32 hand);

Gfx *gevrMrRenderOffHand(Gfx *gdl)
{
    gdl = gevrMrRenderHand(gdl, 0);
    return gevrMrRenderHand(gdl, 1);
}

static Gfx *gevrMrRenderHand(Gfx *gdl, s32 hand)
{
    extern Gfx *gevrMrRenderWatchArm(Gfx *gdl, s32 hand, s32 *drawnOut);
    extern int vr_mr_hand_state(int hand, float *scaleOut, int *grippingOut);
    extern int vr_mr_diorama_active(void);
    extern int gevrVrGripPoseCamera(int ctrl, float pos[3], float quat[4]);
    extern int VrLeftHandedMode;
    s32 watchDrawn = FALSE;
    float mrScale = 1.0f;
    int gripping = 0;
    float pos[3], q[4];
    float right[3], up[3], back[3];
    float x, y, z, w;
    f32 cm, k;
    Mtxf armmtx;
    Mtxf *rwmtx;
    ModelRenderData renderdata;
    Model *mdl = &s_gevrFistModel;
    ModelFileHeader *hdr = &s_gevrFistHeader;
    u32 *rw = s_gevrFistRw;
    s32 mirror = !VrLeftHandedMode;
    s32 i, j;
    u8 er, eg, eb;

    if (!g_gevrStereo || g_CurrentPlayer == NULL || !vr_mr_hand_state(hand, &mrScale, &gripping))
    {
        return gdl;
    }

    /* Prefer Bond's authentic left watch arm (sleeve + cuff + ticking Omega watch + Bean HD upgrade) */
    if (!vr_mr_diorama_active())
    {
        gdl = gevrHandTag(gdl, hand);
    }
    gdl = gevrMrRenderWatchArm(gdl, hand, &watchDrawn);
    if (!vr_mr_diorama_active())
    {
        gdl = gevrHandTag(gdl, -1);
    }
    if (watchDrawn || hand != 0)
    {
        return gdl;
    }

    if (!gevrVrGripPoseCamera(0, pos, q))
    {
        return gdl;
    }

    if (gripping && gevrTaserHandLoad())
    {
        mdl = &s_gevrTaserHandModel;
        hdr = &s_gevrTaserHandHeader;
        rw = s_gevrTaserHandRw;
    }
    else if (!gevrLeftFistLoad())
    {
        return gdl;
    }

    x = q[0]; y = q[1]; z = q[2]; w = q[3];
    right[0] = 1.0f - 2.0f * (y * y + z * z);
    right[1] = 2.0f * (x * y + w * z);
    right[2] = 2.0f * (x * z - w * y);
    up[0]    = -(2.0f * (x * z + w * y));
    up[1]    = -(2.0f * (y * z - w * x));
    up[2]    = -(1.0f - 2.0f * (x * x + y * y));
    back[0]  = 2.0f * (x * y - w * z);
    back[1]  = 1.0f - 2.0f * (x * x + z * z);
    back[2]  = 2.0f * (y * z + w * x);

    /* Exact 1:1 physical hand scale in view space (matches gevrStereoGunMatrix * mrScale) */
    cm = mrScale * D_800364CC;
    k  = 0.85f * cm;
    for (i = 0; i < 3; i++)
    {
        pos[i] *= 100.0f * cm;
        armmtx.m[0][i] = (VrLeftHandedMode ? right[i] : -right[i]) * k;
        armmtx.m[1][i] = up[i] * k;
        armmtx.m[2][i] = -back[i] * k;
        armmtx.m[3][i] = pos[i];
    }
    armmtx.m[0][3] = armmtx.m[1][3] = armmtx.m[2][3] = 0.0f;
    armmtx.m[3][3] = 1.0f;

    /* Mirror into a physical off-hand and apply the viewmodel 0.1 scale (same as gevrRenderLeftArm) */
    matrix_column_1_scalar_multiply(-1.0f, armmtx.m[0]);
    matrix_scalar_multiply(IDO_POINT_ONE, armmtx.m[0]);

    /* Pin Bond's measured 3D palm centre ({1.0, 79.5, 57.5} from s_gevrTwoHandPalm)
     * directly onto the controller grip center `pos`, matching vr_mr.cpp holdTip 1:1. */
    {
        static const f32 mrPalm[3] = { 1.0f, 79.5f, 57.5f };
        for (i = 0; i < 3; i++)
        {
            f32 palmOff = mrPalm[0] * armmtx.m[0][i]
                        + mrPalm[1] * armmtx.m[1][i]
                        + mrPalm[2] * armmtx.m[2][i];
            armmtx.m[3][i] = pos[i] - palmOff;
        }
        armmtx.m[3][3] = 1.0f;
    }

    rwmtx = (Mtxf *) dynAllocate(hdr->numMatrices * ((s32) sizeof(Mtxf)));
    for (j = 0; j < hdr->numMatrices; j++)
    {
        matrix_4x4_set_identity(&rwmtx[j]);
    }
    matrix_4x4_copy(&armmtx, &rwmtx[0]);

    modelInit(mdl, hdr, (s32 *) rw);
    sub_GAME_7F05E978(mdl, 1);
    sub_GAME_7F05EA94(mdl, g_CurrentPlayer->hands[GUNRIGHT].field_87E);
    if (hdr->numSwitches >= 0x1E)
    {
        bondviewSelectCuff(mdl, hdr, 0x1D);
    }
    if (mdl == &s_gevrTaserHandModel && hdr->numSwitches > 16 && hdr->Switches[16] != NULL
        && (hdr->Switches[16]->Opcode & 0xFF) == MODELNODE_OPCODE_DLCOLLISION)
    {
        modelGetNodeRwData(mdl, hdr->Switches[16])->DisplayListCollisions.gdl = NULL;
    }
    mdl->render_pos = (RenderPosView *) rwmtx;

    er = g_CurrentPlayer->tileColor.r < 190 ? 190 : g_CurrentPlayer->tileColor.r;
    eg = g_CurrentPlayer->tileColor.g < 190 ? 190 : g_CurrentPlayer->tileColor.g;
    eb = g_CurrentPlayer->tileColor.b < 190 ? 190 : g_CurrentPlayer->tileColor.b;

    renderdata = (ModelRenderData){0};
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.flags = 3;
    renderdata.zbufferenabled = TRUE;
    renderdata.cullmode = CULLMODE_NONE;
    /* Force envcolour alpha = 0x00 and clear G_FOG so foggy stages never put white haze on the hand */
    renderdata.envcolour.word = ((u32)er << 24)
                              | ((u32)eg << 16)
                              | ((u32)eb << 8)
                              | 0x00u;

    if (!vr_mr_diorama_active())
    {
        renderdata.gdl = gevrHandTag(renderdata.gdl, 0);
    }
    gDPNoOpTag(renderdata.gdl++, 0x565B0000); /* VR_CULL_OFF_BEGIN */
    matrix_4x4_7F058C64();
    if (mirror)
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH | G_FOG);
    subdraw(&renderdata, mdl);
    gdl = renderdata.gdl;
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    if (mirror)
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    bondviewTransformManyPosToViewMatrix(mdl->render_pos, hdr->numMatrices);
    matrix_4x4_7F058C88();
    gDPNoOpTag(gdl++, 0x565B0001); /* VR_CULL_OFF_END */
    if (!vr_mr_diorama_active())
    {
        gdl = gevrHandTag(gdl, -1);
    }
    return gdl;
}

/* #60: retain the original primary watch hand and pose, with its left side hidden. */
#define GEVR_WATCHHAND_BUFSIZE 0x48000
#define GEVR_WATCHHAND_MODELSIZE 0x18000
#define GEVR_WATCHHAND_DLS 9

static u8 *s_gevrWatchHandBuf;
static struct texpool s_gevrWatchHandPool;
static ModelFileHeader s_gevrWatchHandHeader;
static Model s_gevrWatchHandModel;
static u32 s_gevrWatchHandRw[256];
static s32 s_gevrWatchHandStage = -1;
static s32 s_gevrWatchHandReady;

/* the next node in walk order (child first, then the next, climbing back up) */
static ModelNode *gevrNextNode(ModelNode *node)
{
    if (node->Child != NULL)
    {
        return node->Child;
    }
    while (node != NULL && node->Next == NULL)
    {
        node = node->Parent;
    }
    return node != NULL ? node->Next : NULL;
}

static s32 gevrWatchHandKeepPressingHand(ModelNode *lists[GEVR_WATCHHAND_DLS])
{
    s32 i;
    ModelNode *left = NULL;
    ModelNode *palm = NULL;
    ModelNode *finger = NULL;

    /* Keep only the original pressing palm (0x0300) and animated finger
     * (0x0330). The regular watch-arm renderer supplies the complete arm:
     * neither the old left hand nor any of this model's six small sleeves
     * should draw. Their shell additions hide on those same source nodes. */
    for (i = 0; i < GEVR_WATCHHAND_DLS; i++)
    {
        switch (lists[i]->Data->DisplayList.numVertices)
        {
            case 566:
                if (left != NULL) return FALSE;
                left = lists[i];
                break;
            case 886:
                if (palm != NULL) return FALSE;
                palm = lists[i];
                break;
            case 104:
                if (finger != NULL) return FALSE;
                finger = lists[i];
                break;
        }
    }
    if (left == NULL || palm == NULL || finger == NULL) return FALSE;
    for (i = 0; i < GEVR_WATCHHAND_DLS; i++)
    {
        if (lists[i] != palm && lists[i] != finger)
        {
            lists[i]->Data->DisplayList.Primary = NULL;
            lists[i]->Data->DisplayList.Secondary = NULL;
        }
    }
    return TRUE;
}

static s32 gevrWatchHandLoad(void)
{
    ModelFileHeader *tmpl;
    ModelFileHeader *previousGripHeader;
    s8 *name;
    ModelNode *node;
    s32 dls = 0;
    ModelNode *lists[GEVR_WATCHHAND_DLS];

    if (s_gevrWatchHandReady && s_gevrWatchHandStage == bossGetStageNum())
    {
        return TRUE;
    }
    if (s_gevrWatchHandStage == bossGetStageNum() && s_gevrWatchHandStage != -1 && !s_gevrWatchHandReady)
    {
        return FALSE;   /* failed on this stage already */
    }

    s_gevrWatchHandReady = FALSE;
    s_gevrWatchHandStage = bossGetStageNum();

    if (GEVR_ITEM_AS(ITEM_WATCHLASER) != ITEM_WATCHLASER)
    {
        return FALSE;   /* a hack campaign's own gun is on the watch laser's file */
    }
    tmpl = gitem_structs[ITEM_WATCHLASER].item_header;
    name = (s8 *) gitem_structs[ITEM_WATCHLASER].item_file_name;
    if (tmpl == NULL || name == NULL)
    {
        return FALSE;
    }
    if (s_gevrWatchHandBuf == NULL)
    {
        s_gevrWatchHandBuf = malloc(GEVR_WATCHHAND_BUFSIZE);
        if (s_gevrWatchHandBuf == NULL)
        {
            return FALSE;
        }
    }

    s_gevrWatchHandHeader = *tmpl;
    texInitPool(&s_gevrWatchHandPool, s_gevrWatchHandBuf + GEVR_WATCHHAND_MODELSIZE,
                GEVR_WATCHHAND_BUFSIZE - GEVR_WATCHHAND_MODELSIZE);
    /* The right palm's DL also contains the old left watch face/band.
     * Filter only this private load, before texture markers are expanded. */
    previousGripHeader = gevrModelWatchGripHeader;
    gevrModelWatchGripHeader = &s_gevrWatchHandHeader;
    load_object_fill_header(&s_gevrWatchHandHeader, (u8 *)name, s_gevrWatchHandBuf, GEVR_WATCHHAND_MODELSIZE,
                            &s_gevrWatchHandPool);
    gevrModelWatchGripHeader = previousGripHeader;
    modelCalculateRwDataLen(&s_gevrWatchHandHeader);

    if (s_gevrWatchHandHeader.RootNode == NULL
        || (u32)s_gevrWatchHandHeader.numRecords > ARRAYCOUNT(s_gevrWatchHandRw))
    {
        sysLogPrintf(LOG_ERROR, "stereo: watch hand model did not load (%d records)", s_gevrWatchHandHeader.numRecords);
        return FALSE;
    }

    for (node = s_gevrWatchHandHeader.RootNode; node != NULL; node = gevrNextNode(node))
    {
        if ((node->Opcode & 0xFF) == MODELNODE_OPCODE_DL)
        {
            if (dls < GEVR_WATCHHAND_DLS) lists[dls] = node;
            dls++;
        }
    }
    if (dls != GEVR_WATCHHAND_DLS)
    {
        sysLogPrintf(LOG_ERROR, "stereo: watch hand model has %d display lists, not %d", dls, GEVR_WATCHHAND_DLS);
        return FALSE;
    }

    if (!gevrWatchHandKeepPressingHand(lists))
    {
        sysLogPrintf(LOG_ERROR, "stereo: watch hand model has unexpected hand/finger nodes");
        return FALSE;
    }

    sysLogPrintf(LOG_NOTE, "stereo: original right watch hand loaded (%s, %d matrices, %d switches)", name,
                 s_gevrWatchHandHeader.numMatrices, s_gevrWatchHandHeader.numSwitches);
    s_gevrWatchHandReady = TRUE;
    return TRUE;
}

static void gevrWatchHandAnimateFinger(ModelFileHeader *header, Mtxf *base, Mtxf *matrices, f32 angle)
{
    ModelNode *finger;
    Mtxf local;
    s32 idx;

    if (header->numSwitches <= 6 || (finger = header->Switches[6]) == NULL) return;
    idx = modelFindNodeMtxIndex(finger, 0);
    if (idx < 0 || idx >= header->numMatrices) return;

    /* Same hinge and angle as gunUpdateAndFire, in the attached hand's
     * frame. Rendering must not advance field_A84 a second time. */
    if (header->numSwitches > 28 && header->Switches[28] != NULL)
    {
        f32 *hinge = (f32 *)header->Switches[28]->Data;
        guRotateF(local.m, ((angle + M_TAU_F - get_value_if_watch_is_on_hand_or_not(GUNRIGHT)) * 360.0f) / M_TAU_F,
                  hinge[0] - hinge[3], hinge[1] - hinge[4], hinge[2] - hinge[5]);
        matrix_4x4_set_position(&finger->Data->Group.Origin, &local);
    }
    else
    {
        matrix_4x4_set_position_and_rotation_around_y((f32 *)&finger->Data->Group.Origin, angle, &local);
    }
    matrix_4x4_multiply_homogeneous(base, &local, &matrices[idx]);
}

static Gfx *gevrRenderWatchGripHand(Gfx *gdl, ModelRenderData *templ)
{
    ModelRenderData renderdata;
    Mtxf base;
    Mtxf *rwmtx;
    ModelNode *node;
    s32 n, j;

    if (!g_gevrStereo
        || g_CurrentPlayer->bonddead
        || g_CurrentPlayer->watch_animation_state != 0
        || !gevrStereoWatchItem(get_item_in_hand_or_watch_menu(GUNRIGHT))
        || !gevrStereoWatchGrip()
        || gevrGexShowsItem(GUNRIGHT, get_item_in_hand_or_watch_menu(GUNRIGHT)))   /* GE-X's own hand presses it */
    {
        return gdl;
    }
    if (!gevrStereoWatchHandMatrix(&base) || !gevrWatchHandLoad())
    {
        return gdl;
    }

    /* every matrix the placement; a joint's, its offset from the root first
     * (the root's own offset is not drawn, as for every viewmodel) */
    n = s_gevrWatchHandHeader.numMatrices;
    rwmtx = (Mtxf *) dynAllocate(n * ((s32) sizeof(Mtxf)));
    for (j = 0; j < n; j++)
    {
        matrix_4x4_copy(&base, &rwmtx[j]);
    }
    for (node = s_gevrWatchHandHeader.RootNode; node != NULL; node = gevrNextNode(node))
    {
        if ((node->Opcode & 0xFF) == MODELNODE_OPCODE_GROUP && node->Parent != NULL)
        {
            s32 idx = node->Data->Group.MatrixID0;
            coord3d acc = { 0.0f, 0.0f, 0.0f };
            ModelNode *up;

            for (up = node; up != NULL && up->Parent != NULL; up = up->Parent)
            {
                if ((up->Opcode & 0xFF) == MODELNODE_OPCODE_GROUP)
                {
                    acc.x += up->Data->Group.Origin.x;
                    acc.y += up->Data->Group.Origin.y;
                    acc.z += up->Data->Group.Origin.z;
                }
            }
            if (idx >= 0 && idx < n)
            {
                for (j = 0; j < 3; j++)
                {
                    rwmtx[idx].m[3][j] = acc.x * base.m[0][j] + acc.y * base.m[1][j] + acc.z * base.m[2][j] + base.m[3][j];
                }
            }
        }
    }

    gevrWatchHandAnimateFinger(&s_gevrWatchHandHeader, &base, rwmtx, g_CurrentPlayer->hands[GUNRIGHT].field_A84);

    /* Only the pressing hand draws here. Outfit sleeves belong to the
     * separately rendered regular watch arm. */
    modelInit(&s_gevrWatchHandModel, &s_gevrWatchHandHeader, (s32 *) s_gevrWatchHandRw);
    sub_GAME_7F05E978(&s_gevrWatchHandModel, 1);
    sub_GAME_7F05EA94(&s_gevrWatchHandModel, g_CurrentPlayer->hands[GUNRIGHT].field_87E);
    s_gevrWatchHandModel.render_pos = (RenderPosView *) rwmtx;

    renderdata = *templ;
    renderdata.gdl = gdl;
    renderdata.PropType = 4;
    renderdata.envcolour.word = gevrPlayerFloorShade(&s_gevrWatchHandHeader);   /* #441: no floor shade on a model Bean draws */
    renderdata.zbufferenabled = 1;

    matrix_4x4_7F058C64();
    if (gevrStereoMirrored())
    {
        gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
    }
    subdraw(&renderdata, &s_gevrWatchHandModel);
    gdl = renderdata.gdl;
    if (gevrStereoMirrored())
    {
        gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
    }
    bondviewTransformManyPosToViewMatrix(s_gevrWatchHandModel.render_pos, n);
    matrix_4x4_7F058C88();

    return gdl;
}

/*
 * The hand on Bean's sniper rifle held as a bat (bondview2.c
 * gevrStereoClubBatGlove; owner, 2026-11-21: "we don't have a hand ... we can
 * use the bean pistol grip hand for the right hand with bean sniper"). The
 * release's rifle has no hand on it, so the PP7's is borrowed: its model
 * loaded privately, as the watch's pressing hand above, with every list but
 * the hand's and the sleeve's emptied. Bean lays its glove on the hand's list
 * as it does for the PP7 in the hand (gevr_bean.c), and honours an emptied
 * list, so the pistol itself is not drawn. It is drawn by the gun matrix a PP7
 * would have in that hand (gun.c gevrBeanBatPose turns the rifle into its
 * grip), in the rifle's own draw: its tag, mirror and depth.
 */
#define GEVR_BATHAND_BUFSIZE 0x48000
#define GEVR_BATHAND_MODELSIZE 0x18000

static u8 *s_gevrBatHandBuf;
static struct texpool s_gevrBatHandPool;
static ModelFileHeader s_gevrBatHandHeader;
static Model s_gevrBatHandModel;
static u32 s_gevrBatHandRw[256];
static s32 s_gevrBatHandStage = -1;
static s32 s_gevrBatHandReady;
static s32 s_gevrBatHandBean = -1;   /* the hand was cut for Bean (1) or GoldenEye's own model (0) */

static s32 gevrBatHandLoad(void)
{
    ModelFileHeader *tmpl;
    ModelNode *node;
    s8 *name;
    s32 kept = 0;
    extern int gevrBeanIsEnabled(void);
    const s32 bean = gevrBeanIsEnabled() ? 1 : 0;

    if (s_gevrBatHandStage == bossGetStageNum() && s_gevrBatHandStage != -1 && s_gevrBatHandBean == bean)
    {
        return s_gevrBatHandReady;   /* loaded, or failed on this stage already */
    }
    s_gevrBatHandReady = FALSE;
    s_gevrBatHandStage = bossGetStageNum();
    s_gevrBatHandBean = bean;
    if (GEVR_ITEM_AS(ITEM_WPPK) != ITEM_WPPK)
    {
        return FALSE;   /* a hack campaign's own gun is on the PP7's file */
    }
    tmpl = gitem_structs[ITEM_WPPK].item_header;
    name = (s8 *) gitem_structs[ITEM_WPPK].item_file_name;
    if (tmpl == NULL || name == NULL)
    {
        return FALSE;
    }
    if (s_gevrBatHandBuf == NULL && (s_gevrBatHandBuf = malloc(GEVR_BATHAND_BUFSIZE)) == NULL)
    {
        return FALSE;
    }
    s_gevrBatHandHeader = *tmpl;
    texInitPool(&s_gevrBatHandPool, s_gevrBatHandBuf + GEVR_BATHAND_MODELSIZE, GEVR_BATHAND_BUFSIZE - GEVR_BATHAND_MODELSIZE);
    load_object_fill_header(&s_gevrBatHandHeader, (u8 *) name, s_gevrBatHandBuf, GEVR_BATHAND_MODELSIZE, &s_gevrBatHandPool);
    modelCalculateRwDataLen(&s_gevrBatHandHeader);
    if (s_gevrBatHandHeader.RootNode == NULL || s_gevrBatHandHeader.numMatrices <= 0
        || (u32) s_gevrBatHandHeader.numRecords > ARRAYCOUNT(s_gevrBatHandRw))
    {
        sysLogPrintf(LOG_ERROR, "stereo: the bat's hand (the PP7's) did not load (%d records)", s_gevrBatHandHeader.numRecords);
        return FALSE;
    }
    for (node = s_gevrBatHandHeader.RootNode; node != NULL; node = gevrNextNode(node))
    {
        if ((node->Opcode & 0xFF) != MODELNODE_OPCODE_DL)
        {
            continue;
        }
        /* GoldenEye's hand and sleeve, less the PP7's tube ahead of the grip,
         * which was left floating by the fist on GoldenEye's own rifle bat
         * (owner, 2026-11-22, headset: "leftover barrel on original sniper
         * melee hand"); Bean's own list in its place stays (model.c
         * modelGunHandList) */
        if (modelGunHandList(&s_gevrBatHandHeader, node, (const char *) name))
        {
            kept++;
        }
        else
        {
            node->Data->DisplayList.Primary = NULL;   /* the pistol, its flash, its slide */
            node->Data->DisplayList.Secondary = NULL;
        }
    }
    if (kept == 0)
    {
        sysLogPrintf(LOG_ERROR, "stereo: the bat's hand: the PP7's model has no hand lists");
        return FALSE;
    }
    sysLogPrintf(LOG_NOTE, "stereo: the bat's hand loaded (%s, %d hand lists, %d matrices)", name, kept,
                 s_gevrBatHandHeader.numMatrices);
    s_gevrBatHandReady = TRUE;
    return TRUE;
}

static Gfx *gevrBeanBatDrawHand(Gfx *gdl, ModelRenderData *templ, s32 handnum)
{
    extern s32 gevrStereoClubBatGlove(s32 hand);        /* bondview2.c */
    extern s32 gevrBeanBatHand(s32 hand, Mtxf *out);   /* gun.c */
    ModelRenderData renderdata;
    Mtxf base;
    Mtxf *rwmtx;
    ModelNode *node;
    s32 n, j;

    if (!gevrStereoClubBatGlove(handnum) || g_CurrentPlayer->bonddead || !gevrBeanBatHand(handnum, &base)
        || !gevrBatHandLoad())
    {
        return gdl;
    }
    /* as the rifle's own matrix is made from its gun matrix (gunUpdateAndFire) */
    if (bondwalkItemCheckBitflags(get_item_in_hand_or_watch_menu(handnum), WEAPONSTATBITFLAG_MIRROR_DUAL) != 0
        && handnum == GUNLEFT)
    {
        matrix_column_1_scalar_multiply(-1.0f, base.m[0]);
    }
    matrix_scalar_multiply(IDO_POINT_ONE, base.m[0]);
    /* every matrix the placement; a joint's, its offset from the root first */
    n = s_gevrBatHandHeader.numMatrices;
    rwmtx = (Mtxf *) dynAllocate(n * ((s32) sizeof(Mtxf)));
    for (j = 0; j < n; j++)
    {
        matrix_4x4_copy(&base, &rwmtx[j]);
    }
    for (node = s_gevrBatHandHeader.RootNode; node != NULL; node = gevrNextNode(node))
    {
        if ((node->Opcode & 0xFF) == MODELNODE_OPCODE_GROUP && node->Parent != NULL)
        {
            s32 idx = node->Data->Group.MatrixID0;
            coord3d acc = { 0.0f, 0.0f, 0.0f };
            ModelNode *up;

            for (up = node; up != NULL && up->Parent != NULL; up = up->Parent)
            {
                if ((up->Opcode & 0xFF) == MODELNODE_OPCODE_GROUP)
                {
                    acc.x += up->Data->Group.Origin.x;
                    acc.y += up->Data->Group.Origin.y;
                    acc.z += up->Data->Group.Origin.z;
                }
            }
            if (idx >= 0 && idx < n)
            {
                for (j = 0; j < 3; j++)
                {
                    rwmtx[idx].m[3][j] = acc.x * base.m[0][j] + acc.y * base.m[1][j] + acc.z * base.m[2][j] + base.m[3][j];
                }
            }
        }
    }
    modelInit(&s_gevrBatHandModel, &s_gevrBatHandHeader, (s32 *) s_gevrBatHandRw);
    sub_GAME_7F05E978(&s_gevrBatHandModel, 1);
    sub_GAME_7F05EA94(&s_gevrBatHandModel, g_CurrentPlayer->hands[handnum].field_87E);
    s_gevrBatHandModel.render_pos = (RenderPosView *) rwmtx;
    renderdata = *templ;
    renderdata.gdl = gdl;
    subdraw(&renderdata, &s_gevrBatHandModel);
    bondviewTransformManyPosToViewMatrix(s_gevrBatHandModel.render_pos, n);
    return renderdata.gdl;
}
#endif

// Address: 0x7F062BE4
void gunRenderFirstPersonGunModels(Gfx **gdlptr)
{
    Gfx *gdl = *gdlptr;
    ModelRenderData renderdata;
    s32 handnum;
    Model *model;
 
    /* The retail template spans separate globals and assumes 32-bit fields. */
    renderdata = (ModelRenderData){0};
    renderdata.zbufferenabled = TRUE;
    renderdata.flags = 3;
#ifdef GEVR
    gevrModAttachBeginGunDraw();
    /*
     * The right fist first (issue #19): a gadget held in it does not write
     * depth, so a fist drawn after it painted over the gadget wherever the two
     * overlapped - from outside, the hand behind the mine showed through it
     * and it looked hollow. Drawn first, the fist is hidden only where the
     * gadget is in front.
     *
     * Issue #53: what each controller holds is tagged with it
     * (VR_HAND_DRAW_BEGIN | controller + 1, gevrHandTag), so the XR frames
     * between game frames move it by that controller's own motion.
     */
    gdl = gevrHandTag(gdl, 0);
    gdl = gevrRenderItemHand(gdl, &renderdata, GUNLEFT);   /* a gadget in the left hand (#56) */
    gdl = gevrHandTag(gdl, 1);
    gdl = gevrRenderItemHand(gdl, &renderdata, GUNRIGHT);
    /*
     * #35: the hand holding the gun goes first too, for the same reason: the
     * gun's wooden parts (its second display list, drawn without writing
     * depth) did not hide it, and it showed through the KF7's wooden fore-end
     * but not its metal (user). It is on the gun, so it is tagged with the
     * gun's hand (#53; on its own it wobbled against the gun).
     */
    {
        extern s32 gevrStereoTwoHandGrip(void);
        extern s32 gevrGexSupportHandShown(s32 hand);   /* gun.c: the gun rig draws its support hand */

        extern s32 gevrStereoClubBat(s32 hand);   /* bondview2.c: the other hand on the bat is its own */

        if (gevrStereoTwoHandGrip() && !gevrGexSupportHandShown(gevrStereoTwoHandGun())
            && !gevrStereoClubBat(gevrStereoTwoHandGun()))
        {
            /* Bean's own off hand holds (bondview2.c), else the taser's hand */
            extern Gfx *gevrRenderBeanGripArm(Gfx *gdl, ModelRenderData *templ, s32 *drawn);
            s32 drawn = FALSE;

            gdl = gevrHandTag(gdl, 1 - gevrStereoTwoHandGun());
            gdl = gevrRenderBeanGripArm(gdl, &renderdata, &drawn);
            if (!drawn)
            {
                gdl = gevrRenderLeftArm(gdl, &renderdata);
            }
        }
    }
    gdl = gevrHandTag(gdl, -1);
#endif

    for (handnum = 0; handnum != 2; handnum++) 
    {
        struct hand *handptr = &g_CurrentPlayer->hands[handnum];
        s32 item = get_item_in_hand_or_watch_menu(handnum);

#ifdef GEVR
        if (handptr->field_87F == 0 && !s_gevrHiddenShown[handnum])
#else
        if (handptr->field_87F == 0)
#endif
        {
            continue;
        }
#ifdef GEVR
        /* The support hand was drawn attached to the gun before this pass. */
        extern s32 gevrGexMagazineHandShown(s32 hand);
        if (gevrGexMagazineHandShown(handnum)
            || (gevrStereoTwoHandGrip() && handnum == 1 - gevrStereoTwoHandGun())) continue;
        /* stereo: the watch arm is drawn on the left controller instead
         * (gevrRenderLeftWatchArm), not as a weapon in the left hand */
        if (g_gevrStereo && item == ITEM_SUIT_LF_HAND)
        {
            continue;
        }
        gdl = gevrHandTag(gdl, handnum == GUNRIGHT ? 1 : 0);
#endif

#ifdef GEVR
        if (GEVR_ITEM_AS(item) != ITEM_WATCHLASER && !g_gevrRemoteHands)   /* #423: a copy's beams are drawn as its shots' */
#else
        if (GEVR_ITEM_AS(item) != ITEM_WATCHLASER)
#endif
        {
            gdl = sub_GAME_7F061E18(gdl, &handptr->weapon_beam, 0);
        }
#ifdef GEVR
        {
            /* a trigger throw's guide from this hand, with the hand's own draws */
            extern Gfx *gevrThrowGuideDraw(Gfx *gdl, s32 hand, s32 item);

            gdl = gevrThrowGuideDraw(gdl, handnum, item);
        }
#endif
 
        if (item == ITEM_GOLDENGUN || item == ITEM_RUGER || item == ITEM_KNIFE || item == ITEM_THROWKNIFE || item == ITEM_SILVERWPPK || item == ITEM_GOLDWPPK) 
        {
            gSPSetLights1(gdl++, g_WeaponEnvmapLight);
            gSPLookAt(gdl++, sub_GAME_7F078474());
        }
 
        gSPPerspNormalize(gdl++, matrix_4x4_calc_depth_scale(0.0f, 300.0f));
 
        if ((handptr->weaponModel).obj->numSwitches >= 0x11 && (handptr->weaponModel).obj->Switches[16] != NULL)
        {
            union ModelRwData *rwdata;
            model = &handptr->weaponModel;
            rwdata = modelGetNodeRwData(model, (handptr->weaponModel).obj->Switches[17]);
 
            if (rwdata != NULL) 
            {
                rwdata->Raw.unk00 = 1;
            }
 
            if (item == ITEM_ROCKETLAUNCH) 
            {
                save_img_index_to_obj_ani_slot(&g_UnknownAnimController, crosshairimage);
                gdl = process_monitor_animation_microcode(model, (handptr->weaponModel).obj->Switches[16], &g_UnknownAnimController, gdl, 0, 4);
            } 
            else 
            {
                gdl = process_monitor_animation_microcode(model, (handptr->weaponModel).obj->Switches[16], &g_TaserAnimController, gdl, 0, 1);
            }
        }
 
        renderdata.gdl = gdl;
        renderdata.PropType = 4;
#ifdef GEVR
        renderdata.envcolour.word = gevrPlayerFloorShade((handptr->weaponModel).obj);   /* #441: no floor shade on a model Bean draws */
#else
        renderdata.envcolour.word = g_CurrentPlayer->tileColor.a
                                  | ((u32)g_CurrentPlayer->tileColor.r << 24)
                                  | ((u32)g_CurrentPlayer->tileColor.g << 16)
                                  | ((u32)g_CurrentPlayer->tileColor.b << 8);
#endif
        renderdata.zbufferenabled = 0;
#ifdef GEVR
        {
            /*
             * Stereo: the viewmodel is drawn without depth, its parts in the
             * model's own order, which is right only from the flat game's one
             * viewpoint. Turned by the controller, hidden parts painted over
             * visible ones (the "missing" underside, the odd perspective).
             * Depth-test it; at arm's length it also meets walls correctly.
             */
            extern s32 g_gevrStereo;

            if (g_gevrStereo)
            {
                renderdata.zbufferenabled = 1;
            }
            else
            {
                /*
                 * A GoldenEye X gun on the screen: its model is Perfect
                 * Dark's, whose parts come in no order for one viewpoint,
                 * so undepthed it looked hollow (user). Drawn as Perfect
                 * Dark draws its guns (bondgun.c bgunRender: viPrepareZbuf):
                 * depth-tested, on a depth buffer cleared first, so it
                 * never sinks into a wall (gfx_pc.h G_CLEAR_DEPTH_EXT).
                 */
                /* Bean's guns too: their meshes test depth, so against the
                 * level's they sank into the floor as the view looked down
                 * (user: "the more down you look the worse it is").
                 * And GoldenEye's own (issue #238): the hand patches
                 * (gevr_handpatch.h) close the hands for the headset and are
                 * drawn after each node's list, so undepthed the insides of
                 * the fingers and the sleeve painted over the outside. */
                renderdata.zbufferenabled = 1;
                gDPParam(renderdata.gdl++, 0x7E /* G_CLEAR_DEPTH_EXT */, 0);
            }
        }
#endif
 
#ifdef GEVR
        /*
         * The rocket loaded in the launcher is a world prop placed at the
         * muzzle, in world-unit camera space (gun.c gunUpdateAttachedRocket).
         * Drawn after matrix_4x4_7F058C64, which turns the level's fixed-point
         * world scale off for the view model, it missed that scale: in stereo,
         * where the gun is in view units, it came out 1 / (0.85 * D_800364CC)
         * too big - about six times on the Dam, barely on Frigate. Draw it while
         * the world scale is still on.
         */
        {
            extern s32 g_gevrStereo;

            if (g_gevrStereo && item == ITEM_ROCKETLAUNCH && handptr->rocket != NULL && !g_gevrRemoteHands)
            {
                extern int gevrBeanHasRound(const void *header);

                model = handptr->rocket->model;

                /* Bean's launcher carries its own round (DAB fpRound), GE-X's
                 * its own rocket (gun.c gevrGexPoseGun) */
                if (!gevrBeanHasRound(handptr->weaponModel.obj) && !gevrGexHeld(handnum))
                {
                    subdraw(&renderdata, model);
                }
                bondviewTransformManyPosToViewMatrix(model->render_pos, model->obj->numMatrices);

                if (handptr->firedrocket != 0)
                {
                    handptr->rocket = NULL;
                }
            }
        }
#endif
        matrix_4x4_7F058C64();

#ifdef GEVR
        if (!g_gevrStereo && item == ITEM_ROCKETLAUNCH && handptr->rocket != NULL)
#else
        if (item == ITEM_ROCKETLAUNCH && handptr->rocket != NULL)
#endif
        {
            model = handptr->rocket->model;
 
#ifdef GEVR
            extern int gevrBeanHasRound(const void *header);
            extern s32 gevrGexHeld(s32 hand);

            if (!gevrBeanHasRound(handptr->weaponModel.obj) && !gevrGexHeld(handnum))
#endif
            subdraw(&renderdata, model);
            bondviewTransformManyPosToViewMatrix(model->render_pos, model->obj->numMatrices);
 
            if (handptr->firedrocket != 0) 
            {
                handptr->rocket = NULL;
            }
        }
 
        if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_MIRROR_DUAL) != 0
#ifdef GEVR
            /* GE-X's left gun is mirrored with its cull flipped (VR_CULL_MIRROR below):
             * GoldenEye's own mirrored cull mode flipped it back (user: half the gun) */
            && !gevrGexHeld(handnum)
#endif
            ) 
        {
            gSPClearGeometryMode(renderdata.gdl++, G_CULL_BOTH);
 
            if (handnum == 0) 
            {
                renderdata.cullmode = 3;
            } 
            else 
            {
                renderdata.cullmode = 2;
            }
        }
 
#ifdef GEVR
        /*
         * A gadget the flat game never showed (s_gevrHiddenShown) keeps its own
         * face culling: its models do not write depth, so drawn with culling
         * off (VR_CULL_OFF, bondview2.c) the inside faces painted over the
         * outside and a mine looked like a see-through shell.
         */
        if (g_gevrStereo && s_gevrHiddenShown[handnum])
        {
            gDPNoOpTag(renderdata.gdl++, 0x565B0001); /* VR_CULL_OFF_END */
        }
        /* left-handed mode mirrors the gun matrix (stereo: bondview2.c, screen: gunUpdateAndFire),
         * and a left-hand gadget is mirrored once more (gevrLeftGadgetMirrored) */
        if ((gevrHandsMirrored() != gevrLeftGadgetMirrored(handnum, item)) != gevrGexLeftMirrored(handnum))
        {
            gDPNoOpTag(renderdata.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
        }
        /* Bean's rocket launcher with its round in the tube or without (DAB fpRound) */
        extern void gevrBeanSetLoaded(int loaded);
        gevrBeanSetLoaded(item != ITEM_ROCKETLAUNCH || handptr->rocket != NULL);
        /* a Bean gun reloaded by hand: with its magazine, or its well empty (gun.c) */
        extern void gevrBeanSetMagazine(int state);
        extern s32 gevrBeanMagShown(s32 hand);
        gevrBeanSetMagazine(gevrBeanMagShown(handnum));
        {
            /* a headset-free optic check (gevr_modoptic.c): the eye behind the first lens */
            extern void gevrModOpticPreviewAlign(s32 hand, Model *gun);
            gevrModOpticPreviewAlign(handnum, &handptr->weaponModel);
        }
        /* issue #31: the watch items' arm is the tracked watch arm (bondview2.c gevrStereoWatchItem) */
        {
            const GevrModMesh *mesh = gevrModGunMesh(handnum);
            if (!gevrStereoWatchItem(item)) {
                if (mesh != NULL) {
                    Mtxf *root = (Mtxf *)handptr->weaponModel.render_pos;
                    const Mtxf *fit = gevrModGunFrame(handnum);
                    Mtxf fitted;
                    if (fit != NULL) {
                        Mtxf offset = *fit;
                        matrix_4x4_multiply(root, &offset, &fitted);
                    }
                    /* its moving parts, if the mod gave any, where the action is now */
                    f32 partOffset[GEVR_MODPART_GROUPS][3];
                    const GevrModGunParts *parts = gevrModGunParts(handnum, partOffset);
                    renderdata.gdl = gevrModMeshDrawParts(renderdata.gdl, fit != NULL ? &fitted : root, mesh,
                                                          parts != NULL ? parts->pictures : NULL,
                                                          (const f32 (*)[3])partOffset);
                    /* the stock hand, less the gun pieces some models file under it
                     * (model.c modelGunHandList), known by the item's cartridge file */
                    modelDrawGunHand(&renderdata, &handptr->weaponModel,
                                     (const char *)get_ptr_item_text_call_line(item));
                    /* with an authored muzzle, the carrier's own flash, which
                     * gunUpdateAndFire placed there (model.c modelGunFlashList) */
                    coord3d packMuzzle;
                    if (gevrModGunMuzzle(handnum, &packMuzzle))
                    {
                        modelDrawGunFlash(&renderdata, &handptr->weaponModel);
                    }
                } else {
                    subdraw(&renderdata, &handptr->weaponModel);
                }
            }
        }
#else
        subdraw(&renderdata, &handptr->weaponModel);
#endif
#ifdef GEVR
        gevrBeanSetLoaded(1);
        gevrBeanSetMagazine(0);
        /* Bean's rifle as the bat: the PP7's glove holds it (above) */
        renderdata.gdl = gevrBeanBatDrawHand(renderdata.gdl, &renderdata, handnum);
        {
            /* a GoldenEye X gun's hands, on its matrices (gun.c) */
            extern s32 gevrGexHeld(s32 hand);
            extern Model *gevrGexHands(GUNHAND hand);
            Model *hands = gevrGexHeld(handnum) ? gevrGexHands(handnum) : NULL;

            if (hands != NULL)
            {
                extern Gfx *gevrGexDrawWatch(Gfx *gdl, ModelRenderData *templ, GUNHAND hand);

                hands->render_pos = handptr->weaponModel.render_pos;
                subdraw(&renderdata, hands);
                renderdata.gdl = gevrGexDrawWatch(renderdata.gdl, &renderdata, handnum);
            }
            if (gevrGexHeld(handnum))
            {
                /* a prop payload in the hand (the grenade launcher's round), arms on or off */
                extern Gfx *gevrGexDrawPayload(Gfx *gdl, ModelRenderData *templ, GUNHAND hand);

                renderdata.gdl = gevrGexDrawPayload(renderdata.gdl, &renderdata, handnum);
                extern Gfx *gevrGexDrawReloadGuide(Gfx *gdl, ModelRenderData *templ, s32 hand);
                if (!g_gevrRemoteHands)
                {
                    renderdata.gdl = gevrGexDrawReloadGuide(renderdata.gdl, &renderdata, handnum);
                }
            }
            else if (!gevrStereoWatchItem(item) && !g_gevrRemoteHands)
            {
                /* a Bean gun's magazine out of the gun, in the off hand or falling (gun.c) */
                extern Gfx *gevrBeanMagDraw(Gfx *gdl, ModelRenderData *templ, GUNHAND hand);

                renderdata.gdl = gevrBeanMagDraw(renderdata.gdl, &renderdata, handnum);
            }
            {
                /* a mod's models on this gun, on its root as drawn (mod.attach, gevr_modattach.c) */
                extern Gfx *gevrModAttachDrawGun(Gfx *gdl, ModelRenderData *templ, s32 hand, Model *gun);

                renderdata.gdl = gevrModAttachDrawGun(renderdata.gdl, &renderdata, handnum, &handptr->weaponModel);
            }
        }
#endif
        gdl = renderdata.gdl;
#ifdef GEVR
        if ((gevrHandsMirrored() != gevrLeftGadgetMirrored(handnum, item)) != gevrGexLeftMirrored(handnum))
        {
            gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
        }
        if (g_gevrStereo && s_gevrHiddenShown[handnum])
        {
            gDPNoOpTag(gdl++, 0x565B0000); /* VR_CULL_OFF_BEGIN again */
        }
#endif

        if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_MIRROR_DUAL) != 0) 
        {
            gSPClearGeometryMode(gdl++, G_CULL_BOTH);
        }
 
        bondviewTransformManyPosToViewMatrix((handptr->weaponModel).render_pos, (handptr->weaponModel).obj->numMatrices);
        matrix_4x4_7F058C88();

        gSPPerspNormalize(gdl++, viGetPerspNorm());
#ifdef GEVR
        gdl = gevrHandTag(gdl, -1);
#endif

#ifdef GEVR
        if (GEVR_ITEM_AS(item) == ITEM_WATCHLASER && !g_gevrRemoteHands)
#else
        if (GEVR_ITEM_AS(item) == ITEM_WATCHLASER)
#endif
        {
            gdl = sub_GAME_7F061E18(gdl, &handptr->weapon_beam, 0);
        }
    }
 
#ifdef GEVR
    {
        /* Bond's watch arm on the left controller; the mirrored fist if it cannot load */
        extern Gfx *gevrRenderLeftWatchArm(Gfx *gdl, ModelRenderData *templ, s32 *drawn);
        s32 drawn = FALSE;

        /* also for the watch laser and the detonator: it is their arm (issue #31),
         * held by the original right watch hand (#60, gevrRenderWatchGripHand) */
        {
            /* stuck to the glove-held bat, it moves with the bat's controller between game
             * frames (#53), or it slid against the rifle (bondview2.c gevrBatOffHandPin) */
            extern s32 gevrStereoBatOffPinned(void);

            gdl = gevrHandTag(gdl, gevrStereoBatOffPinned() ? 1 - gevrStereoTwoHandGun() : 0);
        }
        /* #35: holding the gun, the hand was drawn before the guns, instead of the watch arm */
        extern s32 gevrStereoTwoHandGrip(void);

        extern s32 gevrStereoClubBat(s32 hand);   /* bondview2.c: on the bat the other hand is its own */

        if (!gevrStereoTwoHandGrip() || gevrStereoClubBat(gevrStereoTwoHandGun()))
        {
            /* GoldenEye X's left arm with the watch (gun.c), else the watch arm */
            extern Gfx *gevrGexDrawOffHand(Gfx *gdl, ModelRenderData *templ, s32 *drawn);

            gdl = gevrGexDrawOffHand(gdl, &renderdata, &drawn);
            if (!drawn)
            {
                gdl = gevrRenderLeftWatchArm(gdl, &renderdata, &drawn);
            }
            if (!drawn)
            {
                gdl = gevrRenderLeftArm(gdl, &renderdata);
            }
        }
        gdl = gevrRenderWatchGripHand(gdl, &renderdata);
        gdl = gevrHandTag(gdl, -1);
    }
#endif
    *gdlptr = gdl;
}


#ifdef GEVR
/*
 * #423 Floating arms: the current player's first-person model in a hand, posed
 * as gunUpdateAndFire poses it in stereo but still - no sway, firing, recoil,
 * reload or switch animation, no muzzle flash - for another player's hands,
 * which this machine never animates (gevrRemoteHandsRender). The model is the
 * one this machine loaded for that player's hand (gun.c
 * used_to_load_1st_person_model_on_demand), with its hand patches; nothing of
 * the hand but its model and what gunRenderFirstPersonGunModels asks of it
 * (field_87F, s_gevrHiddenShown) is written.
 */
static void gevrViewmodelPoseStill(GUNHAND handnum)
{
    struct hand *hand = &g_CurrentPlayer->hands[handnum];
    const ITEM_IDS item = get_item_in_hand_or_watch_menu(handnum);
    ModelFileHeader *mdlhdr = &g_CurrentPlayer->copy_of_body_obj_header[handnum];
    Model *model = &hand->weaponModel;
    Mtxf rotmtx, itemRot, gunmtx;
    coord3d gunofs = { 0.0f, 0.0f, 0.0f };
    Mtxf *rwmtx;
    ModelNode *flash;
    s32 j;

    hand->field_87F = 0;
    s_gevrHiddenShown[handnum] = FALSE;
    /* the model loaded is this item's: not one still loading after a switch */
    if (g_CurrentPlayer->ptr_hand_weapon_buffer[handnum] == NULL || mdlhdr->RootNode == NULL
        || mdlhdr->numMatrices <= 0 || g_CurrentPlayer->hand_item[handnum] != item
        || g_CurrentPlayer->hand_invisible[handnum] < 0)
    {
        return;
    }
    gunViewmodelItemTurn(handnum, item, &rotmtx, &gunofs, &itemRot);
    if (!gevrViewmodelStereoMtx(handnum, item, hand, &itemRot, FALSE, &gunmtx))
    {
        return;   /* that hand is not tracked */
    }
    gunViewmodelShownTest(handnum, item, hand);
    if (hand->field_87F == 0 && !s_gevrHiddenShown[handnum])
    {
        return;
    }
    rwmtx = (Mtxf *) dynAllocate(mdlhdr->numMatrices * ((s32) sizeof(Mtxf)));
    for (j = 0; j < mdlhdr->numMatrices; j++)
    {
        matrix_4x4_set_identity(&rwmtx[j]);
    }
    modelCalculateRwDataLen(mdlhdr);
    modelInit(model, mdlhdr, (s32 *) hand->weaponRwPool);
    sub_GAME_7F05E978(model, 1);
    sub_GAME_7F05EA94(model, hand->field_87E);
    flash = mdlhdr->Switches[1];
    if (flash != NULL)
    {
        ((s32 *) hand->weaponRwPool)[flash->Data->Switch.RwDataIndex] = 0;   /* no flash */
    }
    model->render_pos = (RenderPosView *) rwmtx;
    gunViewmodelMirrorScale(handnum, item, &gunmtx);
    matrix_4x4_copy(&gunmtx, rwmtx);
    gunViewmodelParts(handnum, item, hand, mdlhdr, model, &gunmtx, rwmtx, TRUE);
}

/* #423: this player's hand has its first-person model loaded, for its floating hand
 * to draw (gevr_remote_arms.c gevrRemoteArmsWeaponBaseMtx: the held gun not drawn too) */
s32 gevrRemoteHandModelReady(s32 slot, s32 hand)
{
    struct player *pl = slot >= 0 && slot < MAX_PLAYER_COUNT ? g_playerPointers[slot] : NULL;

    return pl != NULL && (hand == GUNRIGHT || hand == GUNLEFT) && pl->ptr_hand_weapon_buffer[hand] != NULL
        && pl->copy_of_body_obj_header[hand].RootNode != NULL && pl->hand_invisible[hand] >= 0;
}

/*
 * #423 Floating arms: another VR player's hands, exactly as their headset draws
 * them, drawn by this player's own first-person draw
 * (gunRenderFirstPersonGunModels): the copy is made the current player (its
 * weapons, the first-person models this machine loaded for it in this machine's
 * look, its sleeve: bondview2.c gevrPlayerCuff), its tracked grips are the
 * controllers (bondview2.c gevrRemoteGripBegin: view units and axes, have[c]
 * per controller, 1 the gun hand's), stereo is on for the draw, left-handed as
 * it plays, its grips the fists' clench (gun.c gevrGexRemoteBegin), and its models are posed still
 * (gevrViewmodelPoseStill). Culling off as the headset draws its hands. The
 * world's: bondview2.c maybe_mp_interface calls it before this player's own.
 */
Gfx *gevrRemoteHandsRender(Gfx *gdl, s32 slot, const s32 have[2], const f32 pos[2][3], const f32 right[2][3],
                           const f32 up[2][3], const f32 back[2][3], s32 leftHanded, f32 clenchOff, f32 clenchGun)
{
    extern void gevrRemoteGripBegin(const s32 have[2], const f32 pos[2][3], const f32 right[2][3],
                                    const f32 up[2][3], const f32 back[2][3]);   /* bondview2.c */
    extern void gevrRemoteGripEnd(void);
    extern void gevrGexRemoteBegin(f32 clenchOff, f32 clenchGun);   /* gun.c */
    extern void gevrGexRemoteEnd(void);
    extern int VrLeftHandedMode;            /* vr_input.cpp */
    const s32 prev = get_cur_playernum();
    const s32 stereo = g_gevrStereo;
    const int lefty = VrLeftHandedMode;
    s32 shown[2];
    s8 drawn[2];
    struct player *pl;
    s32 h;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || slot == prev || (pl = g_playerPointers[slot]) == NULL
        || pl->bonddead || g_CurrentPlayer == NULL)
    {
        return gdl;
    }
    shown[0] = s_gevrHiddenShown[0];
    shown[1] = s_gevrHiddenShown[1];
    drawn[0] = pl->hands[0].field_87F;
    drawn[1] = pl->hands[1].field_87F;
    set_cur_player(slot);
    gevrRemoteGripBegin(have, pos, right, up, back);
    g_gevrStereo = TRUE;
    VrLeftHandedMode = leftHanded != 0;
    gevrGexRemoteBegin(clenchOff, clenchGun);
    for (h = 0; h < 2; h++)
    {
        gevrViewmodelPoseStill((GUNHAND) h);
    }
    gDPNoOpTag(gdl++, 0x565B0000); /* VR_CULL_OFF_BEGIN */
    gunRenderFirstPersonGunModels(&gdl);
    gDPNoOpTag(gdl++, 0x565B0001); /* VR_CULL_OFF_END */
    gevrGexRemoteEnd();
    VrLeftHandedMode = lefty;
    g_gevrStereo = stereo;
    gevrRemoteGripEnd();
    pl->hands[0].field_87F = drawn[0];
    pl->hands[1].field_87F = drawn[1];
    set_cur_player(prev);
    s_gevrHiddenShown[0] = shown[0];
    s_gevrHiddenShown[1] = shown[1];
    return gdl;
}
#endif


#ifdef GEVR
/* bondview2.c weapon panel (issue #10): draw this model instead of loading the item into the right hand */
ModelFileHeader *g_gevrItemModelOverride;
#endif

Gfx *set_enviro_fog_for_items_in_solo_watch_menu(Gfx *gdl, ITEM_IDS itemid, Mtxf *mtx, s32 arg3, s32 arg4)
{
#ifdef GEVR
    /* D264 (gepc-ref): on the N64 this 64-byte copy spans two adjacent
     * globals, D_80035D00 (zero) and D_80035D04 {1, 3, 0..} -- the
     * ModelRenderData template documented above D_80035D00 in gun.c. A host
     * link puts them in separate sections, so the read comes back all zeros,
     * and flags == 0 gates every geometry node in subdraw(): the watch item
     * preview draws nothing. Use the explicit template. */
    ModelRenderData renderdata = {0};
    renderdata.zbufferenabled = TRUE;
    renderdata.flags = 3;
#else
    ModelRenderData renderdata = *((ModelRenderData *) (&D_80035D00));
#endif
    ModelHeader model;
    u8 spb8[0x80];
    s32 padb4;
    Mtxf sp74;
    Mtxf *matrices;
    union ModelRwData *rwdata;
    s32 i;
    s32 j;
    ModelFileHeader *bodymodel;

    if ((itemid == ITEM_TRIGGER) || (GEVR_ITEM_AS(itemid) == ITEM_WATCHLASER))
    {
        itemid = ITEM_WATCHMAGNETATTRACT;
    }

#ifdef GEVR
    if (g_gevrItemModelOverride != NULL)
    {
        bodymodel = g_gevrItemModelOverride;
    }
    else
#endif
    {
    sub_GAME_7F05DA8C(GUNRIGHT, itemid);

    if ((!Gun_hand_without_item(GUNRIGHT)) || (!get_itemtype_in_hand(GUNRIGHT)))
    {
        return gdl;
    }

    bodymodel = &g_CurrentPlayer->copy_of_body_obj_header[GUNRIGHT];
    }

#ifdef GEVR
    /* the panel brings its own loaded model (the fist for unarmed, never shown in the watch) */
    if (g_gevrItemModelOverride == NULL)
#endif
    {
    if (!get_ptr_weapon_model_header_line(itemid))
    {
        goto earlyreturn;
    }

    if (bondwalkItemCheckBitflags(itemid, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_MENU))
    {
        goto earlyreturn;
    }
    }

    matrices = dynAllocate(bodymodel->numMatrices << 6);
    
    for (i = 0; i < bodymodel->numMatrices; i++)
    {
        matrix_4x4_set_identity(&matrices[i]);
    }

    i = 0;
    ((Model *) &model)->render_pos = matrices;
    modelCalculateRwDataLen(bodymodel);
    modelInit((Model *) &model, bodymodel, spb8);
    sub_GAME_7F05E978((Model *) &model, 0);
    sub_GAME_7F05EA94((Model *) &model, 1);

    if (bodymodel->Switches[1] != NULL)
    {
        rwdata = modelGetNodeRwData((Model *) &model, bodymodel->Switches[1]);

        if (rwdata != 0)
        {
            rwdata->Raw.unk00 = 0;
        }
    }

    matrix_4x4_copy(mtx, matrices);
    if (bodymodel->Skeleton == (&skeleton_gun_revolver))
    {
        if (bodymodel->Switches[4] != NULL)
        {
            matrix_4x4_set_identity_and_position((coord3d *) bodymodel->Switches[4]->Data, &sp74);
            matrix_4x4_multiply(mtx, &sp74, &matrices[3]);
        }
        if (bodymodel->Switches[5] != NULL)
        {
            matrix_4x4_set_identity_and_position((coord3d *) bodymodel->Switches[5]->Data, &sp74);
            matrix_4x4_multiply(mtx, &sp74, &matrices[4]);
        }
    }

    if (bodymodel->Switches[6] != NULL)
    {
        coord3d *pos;
        s32 index;

        pos = (coord3d *) bodymodel->Switches[6]->Data;
        index = modelFindNodeMtxIndex(bodymodel->Switches[6], 0);
        matrix_4x4_set_identity_and_position(pos, &sp74);
        matrix_4x4_multiply(mtx, &sp74, &matrices[index]);
    }

    if (bodymodel->Switches[7] != NULL)
    {
        coord3d *pos;
        s32 index;
        u8 pad[8];

        pos = (coord3d *) bodymodel->Switches[7]->Data;
        index = modelFindNodeMtxIndex(bodymodel->Switches[7], 0);
        matrix_4x4_set_identity_and_position(pos, &sp74);
        matrix_4x4_multiply(mtx, &sp74, &matrices[index]);
    }

    if (bodymodel->numSwitches >= 19)
    {
        for (j = 0; j != 20; j += 4)
        {
#ifdef GEVR
            /* D140 (gepc-ref): the raw byte offsets 0x48/0x5c into `Switches`
             * (a ModelNode* array) assume 4-byte N64 pointers. 0x48/4 = 18,
             * 0x5c/4 = 23; j steps 0..16 by 4, so k = j>>2 selects
             * Switches[18+k] / [23+k]. At the host's 8-byte stride the raw
             * math reads misaligned garbage -- half of one pointer and half
             * of the next -- giving a bogus non-NULL ModelNode* and a crash
             * in modelGetNodeRwData. */
            ModelNode *sw48 = bodymodel->Switches[18 + (j >> 2)];
            ModelNode *sw5c = bodymodel->Switches[23 + (j >> 2)];

            if (sw48 != NULL)
            {
                rwdata = modelGetNodeRwData((Model *) &model, sw48);

                if (rwdata != NULL)
                {
                    rwdata->Raw.unk00 = 1;
                }
            }

            if (sw5c != NULL)
            {
                rwdata = modelGetNodeRwData((Model *) &model, sw5c);

                if (rwdata != NULL)
                {
                    rwdata->Raw.unk00 = 1;
                }
            }
#else
            if ((*((ModelNode **) ((((u8 *) bodymodel->Switches) + j) + 0x48))) != NULL)
            {
                rwdata = modelGetNodeRwData((Model *) &model, *((ModelNode **) ((((u8 *) bodymodel->Switches) + j) + 0x48)));

                if (rwdata != NULL)
                {
                    rwdata->Raw.unk00 = 1;
                }
            }

            if ((*((ModelNode **) ((((u8 *) bodymodel->Switches) + j) + 0x5c))) != NULL)
            {
                rwdata = modelGetNodeRwData((Model *) &model, *((ModelNode **) ((((u8 *) bodymodel->Switches) + j) + 0x5c)));

                if (rwdata != NULL)
                {
                    rwdata->Raw.unk00 = 1;
                }
            }
#endif
        }
    }

    modelUpdateNodeRelations((Model *) &model);
#ifdef GEVR
    {
        /* a GoldenEye X gun sets every joint itself (gun.c; user: the KF7 was missing here) */
        extern s32 gevrGexHeld(s32 hand);
        extern void gevrGexPoseStill(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx);

        extern s32 gevrGexPanelPose(ModelFileHeader *hdr, Model *model, Mtxf *rwmtx);

        if (g_gevrItemModelOverride == NULL && bodymodel == &g_CurrentPlayer->copy_of_body_obj_header[GUNRIGHT]
            && gevrGexHeld(GUNRIGHT))
        {
            gevrGexPoseStill(bodymodel, (Model *) &model, matrices);
        }
        else if (g_gevrItemModelOverride != NULL)
        {
            gevrGexPanelPose(bodymodel, (Model *) &model, matrices);   /* the panel's GE-X model (gun.c) */
        }
    }
#endif

    if ((((((itemid == ITEM_GOLDENGUN) || (itemid == ITEM_RUGER)) || (itemid == ITEM_KNIFE)) || (itemid == ITEM_THROWKNIFE)) || (itemid == ITEM_SILVERWPPK)) || (itemid == ITEM_GOLDWPPK))
    {
        gSPSetLights1(gdl++, g_WeaponEnvmapLight);
        gSPLookAt(gdl++, sub_GAME_7F078474());
    }

    if (bodymodel->numSwitches >= 17)
    {
        if (bodymodel->Switches[16] != NULL)
        {
            rwdata = modelGetNodeRwData((Model *) &model, bodymodel->Switches[17]);

            if (rwdata != 0)
            {
                rwdata->Raw.unk00 = 0;
            }
        }
    }

    renderdata.gdl = gdl;

    if (arg3 >= 0xff)
    {
        renderdata.PropType = PROP_TYPE_WEAPON;
        renderdata.envcolour.word = arg4;
    }
    else
    {
        renderdata.PropType = PROP_TYPE_PLAYER;
        renderdata.envcolour.word = arg3;
        renderdata.fogcolour.word = arg4;
    }

    renderdata.zbufferenabled = FALSE;
#ifdef GEVR
    {
        extern int gevrBeanPreviewPose(Model *, const float [4][4]);
        if (gevrBeanPreviewPose((Model *) &model, mtx->m))
        {
            /* The Bean dial writes depth. Give its inventory preview its own
             * depth, so the gun can sit behind the dial without being hidden. */
            gDPParam(renderdata.gdl++, 0x7E /* G_CLEAR_DEPTH_EXT */, 0);
            renderdata.zbufferenabled = TRUE;
        }
    }
    if (g_gevrItemModelOverride != NULL)
    {
        /*
         * The weapon panel (bondview2.c): drawn as the hand in play is
         * (gunRenderFirstPersonGunModels in stereo), with the depth test and
         * the room's tint on the model, not the watch's green environment
         * colour and no depth. Without depth the fist's inner faces painted
         * over its outer ones and it read as a hollow tube (user, 2026-10-02).
         */
        renderdata.zbufferenabled = TRUE;
        renderdata.envcolour.word = gevrPlayerFloorShade(bodymodel);   /* #441: no floor shade on a model Bean draws */
    }
#endif
    subdraw(&renderdata, (Model *) &model);
    gdl = renderdata.gdl;
    matrix_4x4_7F058C64();
    j = 0;

    if (bodymodel->numMatrices > 0)
    {
        do
        {
            matrix_4x4_copy((Mtxf *) (((u8 *) ((Model *) &model)->render_pos) + j), &sp74);
            matrix_4x4_f32_to_s32(&sp74, (Mtxf *) ((i << 6) + (u8 *) ((Model *) &model)->render_pos));
            i++;
            j += 0x40;
        }
        while (i < bodymodel->numMatrices);
    }

    matrix_4x4_7F058C88();

earlyreturn:
    return gdl;

}


void sub_GAME_7F0634D8(s32 arg0, s32 arg1, s32 arg2, s32 arg3)
{
    set_enviro_fog_for_items_in_solo_watch_menu(arg0, arg1, arg2, arg3, -256);
}


// Unreferenced
void sub_GAME_7F0634FC(s32 arg0, s32 arg1, s32 arg2)
{
    sub_GAME_7F0634D8(arg0, arg1, arg2, 0xFF);
}


void sub_GAME_7F06351C(struct coord3d* arg0, Mtxf* arg1, Mtxf* arg2, Mtxf* arg3, struct coord3d* arg4, Mtxf* arg5, Mtxf* arg6)
{
    Mtxf sp20;

    matrix_4x4_set_identity_and_position(arg0, arg6);
    matrix_4x4_multiply_in_place(arg1, arg6);
    matrix_4x4_multiply_in_place(arg2, arg6);
    matrix_4x4_multiply_in_place(arg3, arg6);
    matrix_4x4_set_identity_and_position(arg4, &sp20);
    matrix_4x4_multiply_in_place(&sp20, arg6);
    matrix_4x4_multiply_in_place(arg5, arg6);
}


/**
 * Address: 7F06359C
 */
Gfx* watchRenderController(Gfx* gdl, Mtxf* basemtx, s32 envcolour, bool animatebuttons, WatchContButtonPositions* buttonpositions, s8* contpadnum)
{
    ModelRenderData renderdata;
    struct ModelHeader modelstack;
    s32 i;
    s32 j;
    s32 offset;
    f32 angle;
#ifdef GEVR
    /* numRecords words, counted with host record sizes (wider than the
     * N64's 26); checked below before modelInit writes them. */
    u32 rwdata[128];
#else
    u32 rwdata[26];
#endif
    u32 pad2;
    Mtxf sp41c;
    Mtxf sp3dc;
    struct ModelFileHeader* objheader;
    struct coord3d* position;
    Mtxf* matrices;
    ModelNode* node;
    Mtxf sp38c;
    Mtxf sp34c;
    Mtxf sp30c;
    Mtxf sp2cc;
    Mtxf sp28c;
    Mtxf sp24c;
    Mtxf sp20c;
    Mtxf sp1cc;
    struct coord3d coord_node2;
    struct coord3d coord_node11_pos;
    struct coord3d coord_node11_base;
    struct coord3d coord_node4_pos;
    struct coord3d coord_node4_base;
    struct coord3d coord_node5_pos;
    struct coord3d coord_node5_base;
    struct coord3d coord_node6_pos;
    struct coord3d coord_node6_base;
    struct coord3d coord_node7_pos;
    struct coord3d coord_node7_base;
    struct coord3d coord_node9_pos;
    struct coord3d coord_node9_base;
    struct coord3d coord_node8_pos;
    struct coord3d coord_node8_base;
    struct coord3d coord_node10_pos;
    struct coord3d coord_node10_base;
    struct coord3d coord_node3_pos;
    Mtxf spb4;
    struct coord3d coord_node3_base;
    struct coord3d coord_node1_pos;
    struct coord3d coord_node1_base;
    struct coord3d coord_node12_pos;
    struct coord3d coord_node12_base;

#ifdef GEVR
    /*
     * Same defect as gepc-ref D264 (set_enviro_fog_for_items_in_solo_watch_menu):
     * on the N64 this reads the ModelRenderData template spanning the last word
     * of D_80035D04 and the next global, watchControllerButtonBases {1, 3, 0..}
     * - basemtx 0, zbufferenabled 1, flags 3. On the host those globals are not
     * adjacent and the struct is wider, so flags read 0 and subdraw drew none
     * of the controller's nodes: the watch Controls page showed no controller.
     */
    renderdata = (ModelRenderData){0};
    renderdata.zbufferenabled = TRUE;
    renderdata.flags = 3;
#else
    renderdata = *(ModelRenderData *)((u8 *)D_80035D04 + 0x3c);
#endif

    sub_GAME_7F05DA8C(GUNRIGHT, 0x55);

    if (!(Gun_hand_without_item(GUNRIGHT) && get_itemtype_in_hand(GUNRIGHT)))
    {
        return gdl;
    }

    objheader = g_CurrentPlayer->copy_of_body_obj_header;
    matrices = dynAllocate(objheader->numMatrices * (sizeof(Mtxf)));
    modelCalculateRwDataLen(objheader);

    if (objheader);
#ifdef GEVR
    if ((u32) objheader->numRecords > ARRAYCOUNT(rwdata))
    {
        sysLogPrintf(LOG_ERROR, "watch: controller model needs %d rwdata words, have %d",
                (s32) objheader->numRecords, (s32) ARRAYCOUNT(rwdata));
        return gdl;
    }
#endif

    modelInit(&modelstack, objheader, rwdata);
    modelstack.render_pos = (RenderPosView*) matrices;
    matrix_4x4_copy(basemtx, &matrices[0]);
    
    for (i = 1; i < 13; i++)
    {
        position = objheader->Switches[i]->Data;

        // Update joy stick position and rotation.
        if (i == 2)
        {
            angle = ((((-(f32) joyGetStickX(*contpadnum)) * M_TAU_F) * 0.6f)) / 360.0f;
            matrix_4x4_set_rotation_around_z(angle, &sp41c);
            angle = ((((-(f32) joyGetStickY(*contpadnum)) * M_TAU_F) * 0.6f)) / 360.0f;
            matrix_4x4_set_rotation_around_x(angle, &sp3dc);
            matrix_4x4_multiply_in_place(&sp3dc, &sp41c);
            matrix_4x4_set_position(position, &sp41c);
        }
        else
        {
            matrix_4x4_set_identity_and_position(position, &sp41c);
        }

        matrix_4x4_multiply(basemtx, &sp41c, &matrices[i]);
    }

    modelUpdateNodeRelations(&modelstack);
    renderdata.gdl = gdl;

    if (envcolour >= 0xff)
    {
        renderdata.PropType = PROP_TYPE_OBJ;
    }
    else
    {
        renderdata.PropType = PROP_TYPE_PLAYER;
        renderdata.envcolour.word = envcolour;
        renderdata.fogcolour.word = 0xFFFFFF00;
    }

    renderdata.zbufferenabled = TRUE;
    subdraw(&renderdata, &modelstack);
    gdl = renderdata.gdl;
    matrix_4x4_7F058C64();

    for (i = 0; i < objheader->numMatrices; i++)
    {
        matrix_4x4_copy((Mtxf *)((u8 *)modelstack.render_pos + i * sizeof(Mtxf)), &sp41c); /* was (u32): the watch controls page crashed on the cut pointer */
        matrix_4x4_f32_to_s32(&sp41c, &modelstack.render_pos[i]);
    }

    matrix_4x4_7F058C88();

    if (animatebuttons)
    {
        node = objheader->Switches[13];

        if (node)
        {
            *((s32*) modelGetNodeRwData(&modelstack, node)) = 0;
        }

        matrices = dynAllocate(objheader->numMatrices * (sizeof(Mtxf)));
        modelstack.render_pos = (RenderPosView*) matrices;

        // Update the positions and/or rotations of the free floating buttons on the sides of the screen.
        for (i = 0; i < 13; i++)
        {
            matrix_4x4_set_lookat_target(&sp20c, -5.0f, 2000.0f, -168.0f, -5.0f, 0.0f, -168.0f, 0.0f, 0.0f, -1.0f);
            matrix_4x4_set_lookat_target(&sp38c, -5.0f, 2000.0f, -168.0f, -5.0f, 0.0f, -168.0f, 0.0f, 0.0f, -1.0f);
            matrix_4x4_set_identity(&sp24c);
            matrix_4x4_set_identity(&sp1cc);
            matrix_4x4_copy(&sp1cc, &sp2cc);
            
            // Joy stick
            if (i == 2)
            {
                coord_node2 = buttonpositions->joystick;
                matrix_4x4_set_identity_and_position(&coord_node2, &sp34c);
                angle = ((((-(f32) joyGetStickX(*contpadnum)) * M_TAU_F) * 0.6f)) / 360.0f;
                matrix_4x4_set_rotation_around_z(angle, &sp41c);
                angle = ((((-(f32) joyGetStickY(*contpadnum)) * M_TAU_F) * 0.6f)) / 360.0f;
                matrix_4x4_set_rotation_around_x(angle, &sp3dc);
                matrix_4x4_multiply_in_place(&sp3dc, &sp41c);
                matrix_4x4_multiply_in_place(&sp34c, &sp41c);
                matrix_4x4_multiply(&sp20c, &sp41c, &sp30c);
                matrix_4x4_copy(&sp30c, &matrices[i]);
            }
            // R
            else if (i == 11)
            {
                coord_node11_base = ((struct coord3d *)watchControllerButtonBases)[5];
                coord_node11_pos = buttonpositions->r;

                if (joyGetButtons(*contpadnum, R_TRIG))
                {
                    matrix_4x4_set_rotation_around_y(-0.17453294f, &sp24c);
                }

                matrix_4x4_set_rotation_around_x(1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node11_base, &sp24c, &sp28c, &sp1cc, &coord_node11_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // C-Up
            else if (i == 4)
            {
                coord_node4_base = ((struct coord3d *)watchControllerButtonBases)[6];
                coord_node4_pos = buttonpositions->cUp;

                if (joyGetButtons(*contpadnum, U_CBUTTONS))
                {
                    coord_node4_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node4_base, &sp24c, &sp28c, &sp1cc, &coord_node4_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // C-Down
            else if (i == 5)
            {
                coord_node5_base = ((struct coord3d *)watchControllerButtonBases)[7];
                coord_node5_pos = buttonpositions->cDown;

                if (joyGetButtons(*contpadnum, D_CBUTTONS))
                {
                    coord_node5_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node5_base, &sp24c, &sp28c, &sp1cc, &coord_node5_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // C-Left
            else if (i == 6)
            {
                coord_node6_base = ((struct coord3d *)watchControllerButtonBases)[8];
                coord_node6_pos = buttonpositions->cLeft;

                if (joyGetButtons(*contpadnum, L_CBUTTONS))
                {
                    coord_node6_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node6_base, &sp24c, &sp28c, &sp1cc, &coord_node6_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // C-Right
            else if (i == 7)
            {
                coord_node7_base = ((struct coord3d *)watchControllerButtonBases)[9];
                coord_node7_pos = buttonpositions->cRight;

                if (joyGetButtons(*contpadnum, R_CBUTTONS))
                {
                    coord_node7_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node7_base, &sp24c, &sp28c, &sp1cc, &coord_node7_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // B
            else if (i == 9)
            {
                coord_node9_base = ((struct coord3d *)watchControllerButtonBases)[10];
                coord_node9_pos = buttonpositions->b;

                if (joyGetButtons(*contpadnum, B_BUTTON))
                {
                    coord_node9_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976, &sp28c);
                sub_GAME_7F06351C(&coord_node9_base, &sp24c, &sp28c, &sp1cc, &coord_node9_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // A
            else if (i == 8)
            {
                coord_node8_base = ((struct coord3d *)watchControllerButtonBases)[11];
                coord_node8_pos = buttonpositions->a;

                if (joyGetButtons(*contpadnum, A_BUTTON))
                {
                    coord_node8_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node8_base, &sp24c, &sp28c, &sp1cc, &coord_node8_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // L
            else if (i == 10)
            {
                coord_node10_base = ((struct coord3d *)watchControllerButtonBases)[12];
                coord_node10_pos = buttonpositions->l;

                if (joyGetButtons(*contpadnum, L_TRIG))
                {
                    matrix_4x4_set_rotation_around_y(0.17453294f, &sp24c);
                }

                matrix_4x4_set_rotation_around_x(1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node10_base, &sp24c, &sp28c, &sp1cc, &coord_node10_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // D-pad
            else if (i == 3)
            {
                coord_node3_base = ((struct coord3d *)watchControllerButtonBases)[13];
                coord_node3_pos = buttonpositions->dPad;
                matrix_4x4_set_identity(&spb4);

                if (joyGetButtons(*contpadnum, U_JPAD))
                {
                    matrix_4x4_set_rotation_around_x(-0.17453294f, &sp24c);
                }
                else if (joyGetButtons(*contpadnum, D_JPAD))
                {
                    matrix_4x4_set_rotation_around_x(0.17453294f, &sp24c);
                }

                if (joyGetButtons(*contpadnum, L_JPAD))
                {
                    matrix_4x4_set_rotation_around_z(0.17453294f, &spb4);
                }
                else if (joyGetButtons(*contpadnum, R_JPAD))
                {
                    matrix_4x4_set_rotation_around_z(-0.17453294f, &spb4);
                }

                matrix_4x4_multiply_in_place(&spb4, &sp24c);
                matrix_4x4_set_rotation_around_x(-0.89759791f, &sp28c);
                sub_GAME_7F06351C(&coord_node3_base, &sp24c, &sp28c, &sp1cc, &coord_node3_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // Start
            else if (i == 1)
            {
                coord_node1_base = ((struct coord3d *)watchControllerButtonBases)[14];
                coord_node1_pos = buttonpositions->start;

                if (joyGetButtons(*contpadnum, START_BUTTON))
                {
                    coord_node1_base.y += -10.0f;
                }

                matrix_4x4_set_rotation_around_x(-1.0471976f, &sp28c);
                sub_GAME_7F06351C(&coord_node1_base, &sp24c, &sp28c, &sp1cc, &coord_node1_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            // Z
            else if (i == 12)
            {
                coord_node12_base = ((struct coord3d *)watchControllerButtonBases)[15];
                coord_node12_pos = buttonpositions->z;

                if (joyGetButtons(*contpadnum, Z_TRIG))
                {
                    matrix_4x4_set_rotation_around_x(-0.17453294f, &sp24c);
                }

                matrix_4x4_set_rotation_around_z(M_PI_F, &sp28c);
                sub_GAME_7F06351C(&coord_node12_base, &sp24c, &sp28c, &sp1cc, &coord_node12_pos, &sp20c, &sp38c);
                matrix_4x4_copy(&sp38c, &matrices[i]);
            }
            else
            {
                matrix_4x4_copy(basemtx, &matrices[i]);
            }
        }

        modelUpdateNodeRelations(&modelstack);
        renderdata.gdl = gdl;
        subdraw(&renderdata, &modelstack);
        gdl = renderdata.gdl;
        matrix_4x4_7F058C64();

        for (i = 0; i < objheader->numMatrices; i++)
        {
            matrix_4x4_copy((Mtxf *)((u8 *)modelstack.render_pos + i * sizeof(Mtxf)), &sp41c); /* was (u32): the watch controls page crashed on the cut pointer */
            matrix_4x4_f32_to_s32(&sp41c, &modelstack.render_pos[i]);
        }

        matrix_4x4_7F058C88();
    }

    return gdl;
}


/**
 * Address: 7F064364
 */
Gfx *watchRenderControllerOpaque(Gfx *gdl, Mtxf *basemtx, bool animatebuttons, WatchContButtonPositions *buttonpositions, s8 *contpadnum)
{
    return watchRenderController(gdl, basemtx, 0xff, animatebuttons, buttonpositions, contpadnum);
}


/**
 * Address: 7F0643A0
 */
ALSoundState* gunGetFreeSfxState(void)
{
    s32 i;

    for (i = 0; i < NUM_IMPACT_SFX_STATES; i++) 
    {
        if (g_ImpactSfxStates[i] == NULL) 
        {
            return &g_ImpactSfxStates[i];
        }
    }
    
    return NULL;
}


void recall_joy2_hits_edit_detail_edit_flag(enum ITEM_IDS item, PropRecord* prop, s32 texture_index)
{
    s32 sp6C;
    u32 rnd1;
    u32 rnd2;
    ALSoundState* sound_state;
    struct RicochetSoundsSmall ricochet_sounds_small_copy;
    struct PunchSounds punch_sounds_copy;
    struct BulletFleshSounds bullet_flesh_sounds_copy;
    u32 sfx_index;

    sp6C = sub_GAME_7F0539E4(&prop->pos);

    rnd1 = randomGetNext();
    rnd2 = randomGetNext();

    D_800483C4 = texture_index;

    if (get_debug_joy2hitsedit_flag() == 0)
    {
        get_debug_joy2detailedit_flag();
    }

    if ((item == ITEM_REMOTEMINE)
        || (item == ITEM_PROXIMITYMINE)
        || (item == ITEM_TIMEDMINE)
        || (item == ITEM_BOMBCASE)
        || (item == ITEM_BUG)
        || (item == ITEM_MICROCAMERA)
        || (item == ITEM_PLASTIQUE)
        || (GEVR_ITEM_AS(item) == ITEM_WATCHLASER)
        || (item == ITEM_WATCHMAGNETATTRACT))
    {
        return;
    }

#ifdef BUGFIX_R1
    if (g_ClockTimer <= 0) { return; }
#endif

    sound_state = gunGetFreeSfxState();
    if (sound_state != NULL)
    {
        if ((prop->type != PROP_TYPE_CHR) && (prop->type != PROP_TYPE_VIEWER))
        {
            if (item == ITEM_LASER)
            {
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, RICO_LASER1_SFX, sound_state);
            }
            else
            {
                ricochet_sounds_small_copy = ricochet_sounds_small;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, ricochet_sounds_small_copy.arr[rnd1 % 20], sound_state);
            }

            if (sound_state->link.next != NULL)
            {
                sndCreatePostEvent((ALSoundState* ) sound_state->link.next, 8, sp6C);
#ifdef GEVR
                {
                    extern void gevrSndSpatialPlace(ALSoundState *state, const coord3d *pos);   /* gevr_sndpath.c */
                    gevrSndSpatialPlace((ALSoundState *) sound_state->link.next, &prop->pos);
                }
#endif
            }
        }
        else
        {
            if (item == ITEM_KNIFE)
            {
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, HIT_BULLET_SNOW_SFX, sound_state);
            }
            else if (item == ITEM_FIST)
            {
                punch_sounds_copy = punch_sounds;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, punch_sounds_copy.arr[rnd1 % 3], sound_state);
            }
            else
            {
                bullet_flesh_sounds_copy = bullet_flesh_sounds;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, bullet_flesh_sounds_copy.arr[rnd1 % 2], sound_state);
            }

            if (sound_state->link.next != NULL) {
                sndCreatePostEvent((ALSoundState* ) sound_state->link.next, 8, sp6C);
#ifdef GEVR
                {
                    extern void gevrSndSpatialPlace(ALSoundState *state, const coord3d *pos);   /* gevr_sndpath.c */
                    gevrSndSpatialPlace((ALSoundState *) sound_state->link.next, &prop->pos);
                }
#endif
            }
        }
    }

    sound_state = gunGetFreeSfxState();
    if ((sound_state != NULL) && (texture_index >= 0))
    {
        if (g_HitTypeSounds[g_Textures[texture_index].hitSound] != NULL)
        {
            if (g_HitTypeSounds[g_Textures[texture_index].hitSound]->sfx_len > 0)
            {
                sfx_index = rnd2 % g_HitTypeSounds[g_Textures[texture_index].hitSound]->sfx_len;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, g_HitTypeSounds[g_Textures[texture_index].hitSound]->sfx[sfx_index], sound_state);
            }

            if (sound_state->link.next != NULL)
            {
                chrobjSndCreatePostEventDefault((ALSoundState* ) sound_state->link.next, &prop->pos);
            }
        }
    }
#ifdef DEBUG
    osSyncPrintf("Shot prop: hittype %d\n", g_Textures[texture_index].hitSound);
#endif
#ifdef ENABLE_LOG
    osSyncPrintf("Shot prop:  %S\n", HIT_TYPE_ToString[g_Textures[texture_index].hitSound]);
#endif
}


void sub_GAME_7F064720(coord3d* pos)
{
    ALSoundState* sound;
    ALLink* link;

#ifdef BUGFIX_R1
    if (g_ClockTimer <= 0) { return; }
#endif

    sound = gunGetFreeSfxState();

    if (sound != NULL)
    {
        sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, HIT_BULLET_GLASS_SFX, sound);

        link = sound->link.next;
        if (link != NULL)
        {
            chrobjSndCreatePostEventDefault((ALSoundState* ) link, pos);
        }
    }
}


void recall_joy2_hits_edit_flag(enum ITEM_IDS item, coord3d* arg1, s32 texture_index)
{
    ALSoundState *sound_state;
    u32 rnd1;
    u32 rnd2;
    struct LaserRichochetSounds laser_copied;
    struct RicochetSoundsLarge rico_copied;
    u32 sfx_index;
    struct image_sound *img_sound;

    rnd1 = randomGetNext();
    rnd2 = randomGetNext();

    D_800483C4 = texture_index;
    get_debug_joy2hitsedit_flag();

#ifdef BUGFIX_R1
    if (g_ClockTimer <= 0) { return; }
#endif

    sound_state = gunGetFreeSfxState();
    if (sound_state != NULL)
    {
        if (GEVR_ITEM_AS(item) != ITEM_WATCHLASER)
        {
            if (item == ITEM_LASER)
            {
                laser_copied = laser_ricochet_sounds;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, laser_copied.arr[rnd1 % 2], sound_state);
            }
            else
            {
                rico_copied = ricochet_sounds_large;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, rico_copied.arr[rnd1 % 36], sound_state);
            }
        }

        if (sound_state->link.next != NULL)
        {
            chrobjSndCreatePostEventDefault((ALSoundState* ) sound_state->link.next, arg1);
        }
    }

    sound_state = gunGetFreeSfxState();
    if ((sound_state != NULL) && (texture_index >= 0))
    {
        img_sound = g_HitTypeSounds[g_Textures[texture_index].hitSound];
        if (img_sound->sfx_len > 0)
        {
            if (img_sound != NULL)
            {
                sfx_index = rnd2 % img_sound->sfx_len;
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, img_sound->sfx[sfx_index], sound_state);
            }

            if (sound_state->link.next != NULL)
            {
                chrobjSndCreatePostEventDefault((ALSoundState* ) sound_state->link.next, arg1);
            }
        }
    }
}


void sub_GAME_7F064934(ITEM_IDS item)
{
    struct EarWhistleSounds copied;

#ifdef BUGFIX_R1
    if (g_ClockTimer <= 0) { return; }
#endif
    if ((GEVR_ITEM_AS(item) != ITEM_LASER) && (GEVR_ITEM_AS(item) != ITEM_WATCHLASER))
    {
        copied = ear_whistle_sounds;
        sndPlaySfx((struct ALBankAlt_s*) g_musicSfxBufferPtr, copied.arr[randomGetNext() % 5], 0);
    }
}


f32 sub_GAME_7F0649AC(s32 param_1)
{
  f32 fVar1;

  fVar1 = -60.0f;
  if (param_1 == 0x19) {
    fVar1 -= 20.0f;
  }
  return fVar1;
}



void sub_GAME_7F0649D8(enum GUNHAND hand)
{
    struct hand* hand_ptr;
    enum ITEM_IDS item_id;
    s32 ammo_in_magazine;
    s32 ammo_in_hands;
    WeaponStats* item_stats;
    s32 magsize;
    s32 ammo_total;

    hand_ptr = &g_CurrentPlayer->hands[hand];
    item_id = getCurrentPlayerWeaponId(hand);
    ammo_in_magazine = hand_ptr->weapon_ammo_in_magazine;
    ammo_in_hands = get_ammo_in_hands_weapon(hand);
    item_stats = get_ptr_item_statistics(item_id);
    ammo_total = ammo_in_hands + ammo_in_magazine;

    hand_ptr->weapon_ammo_in_magazine = (ammo_total >= item_stats->MagSize)
        ? item_stats->MagSize
        : ammo_total;

    g_CurrentPlayer->ammoheldarr[item_stats->AmmoType] = (bondwalkItemCheckBitflags(item_id, WEAPONSTATBITFLAG_AMMO_CLIP_LIMIT) != 0)
        ? 0
        : (g_CurrentPlayer->ammoheldarr[item_stats->AmmoType] - hand_ptr->weapon_ammo_in_magazine) + ammo_in_magazine;

    if (item_id == ITEM_ROCKETLAUNCH)
    {
        currentPlayerCreateRocket(hand);
        return;
    }

    if ((item_id == ITEM_SHOTGUN) || (item_id == ITEM_AUTOSHOT))
    {
        ammo_in_hands = get_ammo_in_hands_weapon(hand);
        if (ammo_in_hands >= 5)
        {
            hand_ptr->numvisibleshells = 5;
            return;
        }
        hand_ptr->numvisibleshells = ammo_in_hands;
    }
}

#if defined(VERSION_US) || defined(VERSION_JP)
    #define WEAPON_1P_ANIM_TIME(x) ((f32)(x))
    #define WHEN_1_CASE_GRENADELAUNCH_FLD890 6
    #define WHEN_1_CASE_GRENADE_FLD890 0xf0
    #define WHEN_D_FLD890 0x14
    #define WHEN_5_SP188_INIT 0x10
    #define WHEN_5_SP188_MULTI 0xc
    #define WHEN_5_FLD8B0_SP 0x11
    #define WHEN_5_FLD8B0_MULTI 0xd
    #define WHEN_8_SP178_INIT 0x17
    #define WHEN_8_SP178_MULTI 0xc
    #define WHEN_A_FLD890 0x10
    #define WHEN_A_FLD8B0 0x11
    #define WHEN_C_FLD890 0x17
    #define WHEN_E_FLD890 0x10
    #define WHEN_10_FLD890 0x17
    #define WHEN_11_FLD890_1 0x10
    #define WHEN_11_FLD890_2 0x18
    #define WHEN_1E_FLD890 0x1e
#endif
#if defined(VERSION_EU)
    #define WEAPON_1P_ANIM_TIME(x) ((f32)(x)) * 60.0f / 50.0f
    #define WHEN_1_CASE_GRENADELAUNCH_FLD890 5
    #define WHEN_1_CASE_GRENADE_FLD890 0xc8
    #define WHEN_D_FLD890 0x10
    #define WHEN_5_SP188_INIT 0xd
    #define WHEN_5_SP188_MULTI 0xa
    #define WHEN_5_FLD8B0_SP 0xe
    #define WHEN_5_FLD8B0_MULTI 0xa
    #define WHEN_8_SP178_INIT 0x13
    #define WHEN_8_SP178_MULTI 0xa
    #define WHEN_A_FLD890 0xd
    #define WHEN_A_FLD8B0 0xe
    #define WHEN_C_FLD890 0x13
    #define WHEN_E_FLD890 0xd
    #define WHEN_10_FLD890 0x13
    #define WHEN_11_FLD890_1 0xd
    #define WHEN_11_FLD890_2 0x14
    #define WHEN_1E_FLD890 0x19
#endif


#ifdef GEVR
/*
 * Online, another player's copy fires on this headset. Its gun's sound was
 * played like the local player's own gun, at full volume from anywhere; place
 * it at the copy as a guard's shots are (chraction.c sub_GAME_7F02BFE4:
 * volume by distance, propobj.c measuring from the local player online), and
 * pan it toward the copy the way remote voices are (net_voice.c netVoiceMix).
 */
static void gevrPlaceRemoteSound(ALSoundState *state, s32 hand, f32 low, f32 high);
static void gevrPlaceRemoteGunSound(ALSoundState *state, s32 hand)
{
    gevrPlaceRemoteSound(state, hand, 5000.0f, 6000.0f);   /* a gunshot: chrobjSndCreatePostEventDefault's reach */
}

/* A gun's handling (a dry click, a reload, a draw): full volume within 2 m, a third by 4 m, gone by 12 m */
static void gevrPlaceRemoteHandSound(ALSoundState *state, s32 hand)
{
    gevrPlaceRemoteSound(state, hand, 400.0f, 1200.0f);
}

static void gevrPlaceRemoteSound(ALSoundState *state, s32 hand, f32 low, f32 high)
{
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    extern int gevrNetSlotIsLocalHuman(int slot);
    struct player *listener;
    s32 local;
    f32 dx, dz, dist, pan, yaw;

    if (state == NULL || !netIsActive() || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL)
    {
        return;
    }
    local = netGetLocalSlot();
    if (gevrNetSlotIsLocalHuman(get_cur_playernum()) || local < 0 || local >= MAX_PLAYER_COUNT)
    {
        return;
    }
    extern int netGetRemoteAim(int slot, int hand, coord3d *origin, coord3d *dir);
    coord3d origin = g_CurrentPlayer->prop->pos, direction;
    netGetRemoteAim(get_cur_playernum(), hand, &origin, &direction);
    {
        /* the way the sound travels, through the portals (gevr_sndpath.c, PD's dlights.c) */
        extern void gevrSndPlaceFromProp(ALSoundState *state, PropRecord *source, coord3d *pos, f32 low, f32 high);

        gevrSndPlaceFromProp(state, g_CurrentPlayer->prop, &origin, low, high);
    }

    listener = g_playerPointers[local];
    if (listener == NULL || listener->prop == NULL)
    {
        return;
    }
    dx = origin.x - listener->prop->pos.x;
    dz = origin.z - listener->prop->pos.z;
    dist = sqrtf(dx * dx + dz * dz);
    pan = 0.0f;
    if (dist > 1.0f)
    {
        /* the listener's right is (-cos theta, -sin theta) in x/z (radar.c) */
        yaw = listener->vv_theta * (M_PI_F / 180.0f);
        pan = -(dx * cosf(yaw) + dz * sinf(yaw)) / dist * 0.7f;
    }
    sndCreatePostEvent(state, AL_SNDP_PAN_EVT, (s32)(AL_PAN_CENTER + pan * 63.0f));
}
#endif


/**
 * Address: 7F064B28
 */
#ifdef GEVR
/*
 * How far this hand's reload has got, for a GoldenEye X gun's reload
 * animation (gun.c gevrGexPoseGun): 0..1 lowering, 1..2 swapping, 2..3
 * raising (the ammo moves at 2), or -1 when not reloading.
 */
f32 gevrReloadPhase(GUNHAND hand)
{
    struct hand *h = &g_CurrentPlayer->hands[hand];
    f32 t;

    switch (h->weapon_action_state)
    {
    case GUN_ANIM_STATE_RELOAD_START:
        return 0.0f;
    case GUN_ANIM_STATE_RELOAD_LOWER:
        t = (f32) h->field_890 / WHEN_A_FLD890;
        return t < 1.0f ? t : 1.0f;
    case GUN_ANIM_STATE_RELOAD_SWAP:
        t = h->field_8B0 > 0 ? (f32) h->field_890 / h->field_8B0 : 1.0f;
        return 1.0f + (t < 1.0f ? t : 1.0f);
    case GUN_ANIM_STATE_RELOAD_RAISE:
        t = (f32) h->field_890 / WHEN_C_FLD890;
        return 2.0f + (t < 1.0f ? t : 1.0f);
    default:
        return -1.0f;
    }
}
#endif

#ifdef GEVR
/* force pull (bondview2.c gevrPullEquip): the caught gun is in the hand at once,
 * the empty hand's lowering and the gun's raise skipped; cleared when it is up */
s32 g_gevrSwitchInstant[2];
#endif

void gunTickHandState(enum GUNHAND hand, s32 triggerOn)
{
#if defined(VERSION_US)
    s32 stack1;
    s32 stack2;
    s32 sp1C4;
    s32 stack3;
    struct hand *sp1BC;
    s32 stack4;
    s32 sp1B4;
    struct sfx2 sp1B0;
    s32 stack5;
    struct WeaponStats *weapon_stats;
    s32 sp1A4;
    s32 sp1A0;
    f32 sp19C;
    f32 sp198;
    s32 stack7;
    f32 sp190;
    f32 sp18C;
    s32 sp188;
    f32 sp184;
    s32 stack8;
    s32 stack9;
    s32 sp178;
    f32 sp174;
    s32 stack10;
    s32 stack11;
    Mtxf sp12C;
    f32 sp128;
    s32 stack12;
    Mtxf spE4;
    f32 tempf;
    struct hand *handptr;
    Mtxf sp9C;
    f32 sp98;
    f32 sp94;
    enum ITEM_IDS temp_v0_3;
    f32 sp8C;
    f32 sp88;
    enum ITEM_IDS var_s1;
    struct sfx3 sp7C;
    struct PropRecord *temp_v0_8;
    Weapon1PTransformKeyframe *sp74;
    f32 temp_f0_2;
    Weapon1PTransformKeyframe *var_a0_2; /* a keyframe table; as u32 the pointer was cut in half */
    f32 temp_v1_9;
    struct hand *temp_v1_5;
    f32 un_f32_num = 0.0f;
    f32 un_f32_div_1 = 16.0f;
    f32 un_f32_div_2 = 23.0f;
    s32 stack14;
    s32 stack15;
#endif
#if defined(VERSION_JP)
    s32 stack1;
    s32 stack2;
    s32 sp1C4;
    s32 stack3;
    struct hand *sp1BC;
    s32 stack4;
    s32 sp1B4;
    struct sfx2 sp1B0;
    s32 stack5;
    struct WeaponStats *weapon_stats;
    s32 sp1A4;
    s32 sp1A0;
    f32 sp19C;
    s32 stat_2;
    s32 stat_3;
    s32 stat_4;
    f32 sp198;
    s32 stack14;
    f32 sp190;
    f32 sp18C;
    s32 sp188;
    f32 sp184;
    s32 stack7;
    s32 stack8;
    s32 sp178;
    f32 sp174;
    s32 stack9;
    s32 stack10;
    Mtxf sp12C;
    f32 sp128;
    s32 stack11;
    Mtxf spE4;
    s32 stack12;
    f32 tempf;
    Mtxf sp9C;
    f32 sp98;
    f32 sp94;
    struct hand *handptr;
    f32 sp8C;
    f32 sp88;
    enum ITEM_IDS temp_v0_3;
    struct sfx3 sp7C;
    enum ITEM_IDS var_s1;
    Weapon1PTransformKeyframe *sp74;
    struct PropRecord *temp_v0_8;
    f32 temp_f0_2;
    Weapon1PTransformKeyframe *var_a0_2; /* a keyframe table; as u32 the pointer was cut in half */
    f32 temp_v1_9;
    struct hand *temp_v1_5;
    f32 un_f32_num = 0.0f;
    f32 un_f32_div_1 = 16.0f;
    f32 un_f32_div_2 = 23.0f;
    s32 stack15;
#endif
#if defined(VERSION_EU)
    s32 stack1;
    s32 stack2;
    s32 sp1C4;
    s32 stack3;
    struct hand *sp1BC;
    s32 stack4;
    s32 sp1B4;
    struct sfx2 sp1B0;
    s32 stack5;
    struct WeaponStats *weapon_stats;
    s32 sp1A4;
    s32 sp1A0;
    f32 sp19C;
    s32 stat_2;
    s32 stat_3;
    s32 stat_4;
    f32 sp198;
    s32 stack14;
    f32 sp190;
    f32 sp18C;
    s32 sp188;
    f32 sp184;
    s32 stack7;
    s32 stack8;
    s32 sp178;
    f32 sp174;
    s32 stack9;
    s32 stack10;
    Mtxf sp12C;
    f32 sp128;
    s32 stack11;
    Mtxf spE4;
    s32 stack12;
    f32 tempf;
    Mtxf sp9C;
    f32 sp98;
    f32 sp94;
    struct hand *handptr;
    f32 sp8C;
    f32 sp88;
    enum ITEM_IDS temp_v0_3;
    struct sfx3 sp7C;
    enum ITEM_IDS var_s1;
    Weapon1PTransformKeyframe *sp74;
    struct PropRecord *temp_v0_8;
    f32 temp_f0_2;
    Weapon1PTransformKeyframe *var_a0_2; /* a keyframe table; as u32 the pointer was cut in half */
    f32 temp_v1_9;
    struct hand *temp_v1_5;
    f32 un_f32_num = 0.0f;
    f32 un_f32_div_1 = 13.0f;
    f32 un_f32_div_2 = 19.0f;
    s32 stack15;
#endif

    handptr = &g_CurrentPlayer->hands[hand];
    var_s1 = get_item_in_hand_or_watch_menu(hand);
    sp1C4 = get_ammo_type_for_weapon(var_s1);

    handptr->field_884 = handptr->weapon_hold_time;
    handptr->weapon_hold_time = triggerOn;

    if (triggerOn == 0)
    {
        handptr->field_888 = 1;
    }

    handptr->weapon_firing_status = 0;
    handptr->field_87D = 0;

    if (g_ClockTimer > 0)
    {
        handptr->field_890 += g_ClockTimer;
        handptr->field_88C += 1;
    }

    handptr->field_92C = 0;

    if (handptr->weapon_action_state == GUN_ANIM_STATE_IDLE)
    {
#if defined(VERSION_JP) || defined(VERSION_EU)
        if ((var_s1 == ITEM_LASER) && (handptr->field_888 != 0))
        {
            handptr->field_8A0 = 0;
        }
#endif
        if (
            (handptr->weapon_hold_time != 0)
            && (var_s1 != ITEM_UNARMED)
#ifdef GEVR
            /* in the headset melee is the player's own arm only (bondview2.c
             * gevrHandChopTick; user: "normalize it for vr to not have trigger do
             * any melee weapon attacks"): no trigger punch, rifle butt (any model)
             * or knife stab. Throwing knives keep the trigger (a thrown gesture is
             * not accurate enough), and bots keep theirs (their pad presses it) */
            && !(g_gevrStereo && (GEVR_ITEM_AS(var_s1) == ITEM_FIST || GEVR_ITEM_AS(var_s1) == ITEM_KNIFE)
                 && !gevrNetSlotIsBot(get_cur_playernum()))
#endif
            && (((bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_CLICKY) != 0)) || (handptr->weapon_ammo_in_magazine > 0))
#if defined(VERSION_JP) || defined(VERSION_EU)
            && ((var_s1 != ITEM_LASER) || (handptr->field_8A0 < 0xC8))
#endif
        )
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_TRIGGER_PRESS;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            handptr->field_888 = 0;
        }
        else
        {
            if (handptr->weapon_current_animation != 0)
            {
                handptr->weapon_action_state = handptr->weapon_current_animation;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
            }
        }

        handptr->weapon_current_animation = 0;

        if ((handptr->weapon_action_state == GUN_ANIM_STATE_IDLE)
            && (handptr->weapon_ammo_in_magazine == 0)
            && (sp1C4 != 0))
        {
            if ((lvlGetControlsLockedFlag() == 0) && (g_CurrentPlayer->mpmenuon == 0))
            {
                /**
                 * D_80032458 is always 0 so this branch can never execute.
                 */
                if ((D_80032458 != 0) && (sp1C4 == 1) && (g_CurrentPlayer->ammoheldarr[sp1C4] <= 0))
                {
                    g_CurrentPlayer->ammoheldarr[sp1C4] = 1;
                }

                if (get_ammo_in_hands_weapon(hand) > 0)
                {
#ifdef GEVR
                    /* hand reload (bondview2.c gevrHandReloadTick): the gesture reloads, not the empty magazine */
                    extern s32 gevrManualReloadOn(s32 hand);

                    if (!gevrManualReloadOn(hand)
                        /* a mod declined it (reload_attempt): not asked again until the item or its reserve changes */
                        && !gevrModApiReloadDeclined(hand, var_s1, get_ammo_in_hands_weapon(hand)))
#endif
                    {
                        handptr->weapon_action_state = GUN_ANIM_STATE_RELOAD_START;
                        handptr->field_890 = 0;
                        handptr->field_88C = 0;
                    }
                }
                else
                {
                    if (
#ifdef GEVR
                        g_gevrStereo ? !gevrVrTriggerDown[hand] :
#endif
                        g_CurrentPlayer->trigger_released != 0)
                    {
#ifdef GEVR
                        if (g_gevrStereo)
                        {
                            gevrAutoAdvanceHand(hand);
                            handptr->field_88C = 0;
                            handptr->field_890 = 0;
                            handptr->weapon_action_state = handptr->weapon_current_animation;
                            handptr->weapon_current_animation = 0;
                        }
                        else
#endif
                        {
                            temp_v0_3 = get_item_in_hand_or_watch_menu(1 - hand);

                            sp1BC = (g_CurrentPlayer->hands - hand) + 1;

                            if ((sp1BC->weapon_action_state == GUN_ANIM_STATE_IDLE)
                                && (sp1BC->weapon_current_animation == 0)
                                && (
                                    (temp_v0_3 == ITEM_UNARMED)
                                    || ((sp1BC->weapon_ammo_in_magazine == 0)
                                        && ((get_ammo_type_for_weapon(temp_v0_3) != 0))
                                        && ((get_ammo_in_hands_weapon(1 - hand) <= 0)))))
                            {
#ifdef GEVR
                                /* a mod can keep the empty gun in hand (out_of_ammo, gevr_modapi.c) */
                                if (!gevrModApiOutOfAmmo(hand, var_s1))
#endif
                                autoadvance_on_deplete_all_ammo();

                                handptr->field_88C = 0;
                                handptr->field_890 = 0;
                                handptr->weapon_action_state = handptr->weapon_current_animation;
                                handptr->weapon_current_animation = 0;

                                sp1BC->field_88C = 0;
                                sp1BC->field_890 = 0;
                                sp1BC->weapon_action_state = sp1BC->weapon_current_animation;
                                sp1BC->weapon_current_animation = 0;
                            }
                        }
                    }
                }
            }
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)
    {
        switch (GEVR_ITEM_AS(var_s1))
        {
        case ITEM_RUGER:
        case ITEM_GRENADELAUNCH:
            if (handptr->field_890 >= WHEN_1_CASE_GRENADELAUNCH_FLD890)
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_FIRE;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
            }
            break;
        case ITEM_CAMERA:
            if (handptr->field_88C == 0)
            {
                currentPlayerSetFadeColour(0, 0, 0, 1.0f);
            }
            else if (handptr->field_890 > 0)
            {
                currentPlayerAdjustFade(8.0f, 0, 0, 0, 0.0f);
                handptr->weapon_action_state = GUN_ANIM_STATE_FIRE;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
            }
            break;
        case ITEM_WPPK:
        case ITEM_WPPKSIL:
        case ITEM_TT33:
        case ITEM_SKORPION:
        case ITEM_AK47:
        case ITEM_UZI:
        case ITEM_MP5K:
        case ITEM_MP5KSIL:
        case ITEM_SPECTRE:
        case ITEM_M16:
        case ITEM_FNP90:
        case ITEM_SHOTGUN:
        case ITEM_AUTOSHOT:
        case ITEM_SNIPERRIFLE:
        case ITEM_GOLDENGUN:
        case ITEM_SILVERWPPK:
        case ITEM_GOLDWPPK:
        case ITEM_LASER:
        case ITEM_WATCHLASER:
        case ITEM_ROCKETLAUNCH:
        case ITEM_TRIGGER:
        case ITEM_TANKSHELLS:
        case ITEM_FLAREPISTOL:
        case ITEM_PITONGUN:
        case ITEM_WATCHMAGNETATTRACT:
            handptr->weapon_action_state = GUN_ANIM_STATE_FIRE;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_TIMEDMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_REMOTEMINE:
        case ITEM_BOMBCASE:
        case ITEM_PLASTIQUE:
        case ITEM_BUG:
        case ITEM_MICROCAMERA:
        case ITEM_GOLDENEYEKEY:
            handptr->weapon_action_state = GUN_ANIM_STATE_MINE_PLACE;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_KNIFE:
            if (!(randomGetNext() & 1))
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH2_BEGIN;
            }
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_GRENADE:
#ifdef GEVR
            if (gevrIsMotionThrowGripping(hand))
            {
                /* Grip is held on grenade: trigger cooks it, but releasing trigger must NOT fire.
                 * Only detonate in hand if cooked for too long (field_890 >= WHEN_1_CASE_GRENADE_FLD890)! */
                if (handptr->field_890 >= WHEN_1_CASE_GRENADE_FLD890)
                {
                    g_CurrentPlayer->last_z_trigger_timer = handptr->field_890;
                    handptr->weapon_action_state = GUN_ANIM_STATE_GRENADE_THROW;
                    handptr->field_88C = 0;
                    handptr->field_890 = 0;
                }
            }
            else
#endif
            if ((handptr->field_888 != 0) || (handptr->field_890 >= WHEN_1_CASE_GRENADE_FLD890))
            {
                g_CurrentPlayer->last_z_trigger_timer = handptr->field_890;
                handptr->weapon_action_state = GUN_ANIM_STATE_GRENADE_THROW;
                handptr->field_88C = 0;
                handptr->field_890 = 0;
            }
#ifdef GEVR
            if (handptr->weapon_action_state == GUN_ANIM_STATE_TRIGGER_PRESS)
            {
                gevrGrenadeCookHapticTick(hand, (s32)handptr->field_890);
            }
#endif
            break;
        case ITEM_FIST:
            if (!(randomGetNext() & 1))
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_PUNCH1_STRIKE;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_PUNCH2_STRIKE;
            }
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_THROWKNIFE:
            handptr->weapon_action_state = GUN_ANIM_STATE_THROWKNIFE_DRAW;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_TASER:
            tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
            if (gunSample1PTransform(taserFireKeyFrames, tempf, &handptr->field_8EC, hand) != 0)
            {
                handptr->field_92C = 1;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_FIRE;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
            }
            break;
        case ITEM_BUNGEE:
        case ITEM_DOORDECODER:
        case ITEM_BOMBDEFUSER:
        case ITEM_LOCKEXPLODER:
        case ITEM_DOOREXPLODER:
        case ITEM_WEAPONCASE:
        case ITEM_SAFECRACKERCASE:
        case ITEM_KEYANALYSERCASE:
        case ITEM_BUGDETECTOR:
        case ITEM_EXPLOSIVEFLOPPY:
        case ITEM_POLARIZEDGLASSES:
        case ITEM_DARKGLASSES:
        case ITEM_CREDITCARD:
        case ITEM_GASKEYRING:
        case ITEM_DATATHIEF:
        case ITEM_WATCHIDENTIFIER:
        case ITEM_WATCHCOMMUNICATOR:
        case ITEM_WATCHGEIGERCOUNTER:
        case ITEM_WATCHMAGNETREPEL:
        case ITEM_DATTAPE:
        case ITEM_KEYCARD:
        case ITEM_KEYYALE:
        case ITEM_KEYBOLT:
            handptr->weapon_action_state = GUN_ANIM_STATE_USE_ITEM;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        case ITEM_SUIT_LF_HAND:
        case ITEM_JOYPAD:
        case ITEM_ROCKETROUND:
        case ITEM_GRENADEROUND:
        case ITEM_TOKEN:
        default:
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
            break;
        }

        handptr->volley = 0;
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_FIRE)
    {
        if ((get_ammo_type_for_weapon(var_s1) == 0) || (handptr->weapon_ammo_in_magazine > 0))
        {
#ifdef GEVR
            /* a mod's automatic or a-shot-a-press fire for this gun (setStats' automatic, gevr_modgame.c) */
            extern s32 gevrModFireAs(s32 item, s32 as);

            switch (gevrModFireAs(var_s1, GEVR_ITEM_AS(var_s1)))
#else
            switch (GEVR_ITEM_AS(var_s1))
#endif
            {
            case ITEM_CAMERA:
            case ITEM_WATCHMAGNETATTRACT:
                if (handptr->field_88C == 0)
                {
                    handptr->weapon_firing_status = (lvlGetControlsLockedFlag() == 0) && (g_CurrentPlayer->mpmenuon == 0);
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
                    handptr->field_890 = 0;
                    handptr->field_88C = 0;
                }
                break;
            case ITEM_WPPK:
            case ITEM_WPPKSIL:
            case ITEM_TT33:
            case ITEM_SHOTGUN:
            case ITEM_AUTOSHOT:
            case ITEM_SNIPERRIFLE:
            case ITEM_RUGER:
            case ITEM_GOLDENGUN:
            case ITEM_SILVERWPPK:
            case ITEM_GOLDWPPK:
            case ITEM_LASER:
            case ITEM_WATCHLASER:
            case ITEM_GRENADELAUNCH:
            case ITEM_ROCKETLAUNCH:
            case ITEM_TRIGGER:
            case ITEM_TANKSHELLS:
            case ITEM_FLAREPISTOL:
            case ITEM_PITONGUN:
                if (handptr->field_88C == 0)
                {
                    if ((getPlayerCount() == 1) || ((checkGamePaused() == 0) && (g_CurrentPlayer->mpmenuon == 0)))
                    {
                        handptr->field_87D = 1;
                    }

                    handptr->weapon_firing_status = (lvlGetControlsLockedFlag() == 0) && (g_CurrentPlayer->mpmenuon == 0);

                    sub_GAME_7F05E808(hand);
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
                    handptr->field_890 = 0;
                    handptr->field_88C = 0;
                }
                break;
            case ITEM_SKORPION:
            case ITEM_AK47:
            case ITEM_UZI:
            case ITEM_MP5K:
            case ITEM_MP5KSIL:
            case ITEM_SPECTRE:
            case ITEM_M16:
            case ITEM_FNP90:
                if ((handptr->field_88C == 0)
                    || (handptr->weapon_hold_time != 0)
                    || ((bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_BURST_FIRE) != 0)
                        && (currentPlayerGetIsAiming() == 0)
                        && (((s32) handptr->volley % 3) != 0)))
                {
                    if (((s32) handptr->field_88C % bondwalkItemGetAutomaticFiringRate(var_s1)) == 0)
                    {
                        if ((getPlayerCount() == 1) || ((checkGamePaused() == 0) && (g_CurrentPlayer->mpmenuon == 0)))
                        {
                            handptr->field_87D = 1;
                        }

                        handptr->weapon_firing_status = (lvlGetControlsLockedFlag() == 0)
                            && (g_CurrentPlayer->mpmenuon == 0);
                    }
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
                    handptr->field_890 = 0;
                    handptr->field_88C = 0;
                }
                break;
            case ITEM_KNIFE:
                if ((handptr->field_88C == 0) || (handptr->weapon_hold_time != 0))
                {
                    handptr->weapon_firing_status = 0;
                    handptr->field_87D = handptr->weapon_firing_status;
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
                    handptr->field_890 = 0;
                    handptr->field_88C = 0;
                }
                break;
            case ITEM_TASER:
                if ((handptr->field_88C == 0) || (handptr->weapon_hold_time != 0))
                {
                    gunSample1PTransform(taserRaiseKeyframes, 0.0f, &handptr->field_8EC, hand);

                    handptr->weapon_firing_status = 0;
                    handptr->field_92C = 1;
                    handptr->field_87D = handptr->weapon_firing_status;

                    if (handptr->field_88C == 0)
                    {
                        handptr->weapon_firing_status = (lvlGetControlsLockedFlag() == 0)
                            && (g_CurrentPlayer->mpmenuon == 0);
                    }
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
                    handptr->field_890 = 0;
                    handptr->field_88C = 0;
                }
                break;
            }

#ifdef GEVR
            /* a mod's weapon_fire_attempt (gevr_modapi.c): asked before the round,
             * the sound, the beam or the damage; a shot it declines clicks dry, as
             * an empty gun does (DRY_FIRE: nothing more until the trigger is let go) */
            if ((handptr->weapon_firing_status != 0) && gevrModApiFireAttempt(hand, var_s1))
            {
                handptr->weapon_firing_status = 0;
                handptr->field_87D = 0;
                handptr->field_A8C = 0;
                handptr->weapon_action_state = GUN_ANIM_STATE_DRY_FIRE;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
                gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, EMPTY_GUN_FIRE_SFX, NULL), hand);
            }
#endif
            if (handptr->weapon_firing_status != 0)
            {
                if (var_s1 != ITEM_CAMERA)
                {
                    extern void gevrRumbleGunfire(s32 hand, s32 item_id);
                    gevrRumbleGunfire(hand, var_s1);
                }

                handptr->weapon_ammo_in_magazine -= 1;
                handptr->volley += 1;
#ifdef GEVR
                gevrModApiFired(hand, var_s1);   /* weapon_fire: the round spent */
#endif
            }

            if (handptr->weapon_action_state == GUN_ANIM_STATE_FIRE)
            {
                sp1B4 = 0;

                if (bondwalkItemGetSoundTriggerRate(var_s1) > 0)
                {
                    if ((g_CurrentPlayer->hands[1 - hand].field_A50 != g_GlobalTimer)
                        && (handptr->field_A4C < g_GlobalTimer))
                    {
                        handptr->field_A4C = bondwalkItemGetSoundTriggerRate(var_s1) + g_GlobalTimer;
                        sp1B4 = 1;
                    }
                }
                else if (handptr->weapon_firing_status != 0)
                {
                    sp1B4 = 1;
                }

                if ((getPlayerCount() == 1) || ((checkGamePaused() == 0) && (g_CurrentPlayer->mpmenuon == 0)))
                {
                    if (sp1B4 != 0)
                    {
                        if ((handptr->audioHandle != NULL) && (sndGetPlayingState(handptr->audioHandle) != 0))
                        {
                            sndDeactivate(handptr->audioHandle);
                        }

                        if (((struct ALSoundState *)handptr->field_A48 != 0)
                            && (sndGetPlayingState((struct ALSoundState *) handptr->field_A48) != 0))
                        {
                            sndDeactivate((struct ALSoundState *) handptr->field_A48);
                        }

                        if (bondwalkItemGetSound(var_s1) != 0)
                        {
                            if (handptr->audioHandle == NULL)
                            {
                                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, bondwalkItemGetSound(var_s1), (struct ALSoundState *) &handptr->audioHandle);
#ifdef GEVR
                                gevrPlaceRemoteGunSound(handptr->audioHandle, hand);
#endif
                            }
                            else if ((struct ALSoundState *)handptr->field_A48 == 0)
                            {
                                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, bondwalkItemGetSound(var_s1), (struct ALSoundState *) &handptr->field_A48);
#ifdef GEVR
                                gevrPlaceRemoteGunSound((ALSoundState *) handptr->field_A48, hand);
#endif
                            }

                            handptr->field_A50 = g_GlobalTimer;
                        }
                    }

                    if (GEVR_ITEM_AS(var_s1) == ITEM_WATCHLASER)
                    {
                        sp1B0 = watchlaser_fire_sounds;
#ifdef GEVR
                        gevrPlaceRemoteGunSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, sp1B0.half[randomGetNext() & 1], NULL), hand);
#else
                        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, sp1B0.half[randomGetNext() & 1], NULL);
#endif
                    }
                }
            }
        }
        else if (handptr->field_88C > 0)
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL1;
            handptr->field_890 = 0;
            handptr->field_88C = 0;
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_DRY_FIRE;
            handptr->field_890 = 0;
            handptr->field_88C = 0;

            if ((getPlayerCount() == 1)
#if defined(VERSION_JP) || defined(VERSION_EU)
                || ((checkGamePaused() == 0) && (g_CurrentPlayer->mpmenuon == 0))
#else
                || (checkGamePaused() == 0)
#endif
               )
            {
                gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, EMPTY_GUN_FIRE_SFX, NULL), hand);   /* another player's (a copy, a bot): from where they stand */
            }
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RECOIL1)
    {
        if (GEVR_ITEM_AS(var_s1) == ITEM_TASER)
        {
            tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
            if (gunSample1PTransform(taserRaiseKeyframes, tempf, &handptr->field_8EC, hand) != 0)
            {
                handptr->field_92C = 1;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
        }
        else
        {
            weapon_stats = get_ptr_item_statistics(var_s1);

#if defined(VERSION_US)
            sp1A4 = GEVR_RECOIL_BYTE(weapon_stats, 0);
            sp1A0 = GEVR_RECOIL_BYTE(weapon_stats, 1);
#endif
#if defined(VERSION_JP)
            sp1A4 = GEVR_RECOIL_BYTE(weapon_stats, 0);
            sp1A0 = GEVR_RECOIL_BYTE(weapon_stats, 1);
            stat_2 = GEVR_RECOIL_BYTE(weapon_stats, 2);
            stat_3 = GEVR_RECOIL_BYTE(weapon_stats, 3);
            stat_4 = weapon_stats->SingleFiringRate;
#endif
#if defined(VERSION_EU)
            sp1A4 = ((s32)GEVR_RECOIL_BYTE(weapon_stats, 0) * 50) / 60;
            sp1A0 = ((s32)GEVR_RECOIL_BYTE(weapon_stats, 1) * 50) / 60;
            stat_2 = ((s32)GEVR_RECOIL_BYTE(weapon_stats, 2) * 50) / 60;
            stat_3 = ((s32)GEVR_RECOIL_BYTE(weapon_stats, 3) * 50) / 60;
            stat_4 = weapon_stats->SingleFiringRate * 50 / 60;
#endif

            if ((
                    (handptr->field_888 != 0)
                    && (handptr->field_890 >= (sp1A4 + sp1A0))
                )
                ||
                (
                    ((weapon_stats->SingleFiringRate >= 0))
                    && (handptr->field_888 == 0)
#if defined(VERSION_US)
                    && (handptr->field_890 >= (sp1A4 + sp1A0 + weapon_stats->SingleFiringRate))
#endif
#if defined(VERSION_JP) ||  defined(VERSION_EU)
                    && (handptr->field_890 >= (sp1A4 + sp1A0 + stat_4))
#endif
                )
               )
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
            else if (
                (handptr->field_888 != 0)
                && (handptr->weapon_hold_time != 0)

#if defined(VERSION_US)
                && (handptr->field_890 >= GEVR_RECOIL_BYTE(weapon_stats, 2))
#endif
#if defined(VERSION_JP) ||  defined(VERSION_EU)
                && (handptr->field_890 >= stat_2)
#endif

                && (GEVR_RECOIL_BYTE(weapon_stats, 3) >= 0)

#if defined(VERSION_US)
                // HACK: registers are swapped
                // addu a1, v1, a0
                && (handptr->field_890 + GEVR_RECOIL_BYTE(weapon_stats, 3) < (0,sp1A4) + sp1A0)
                && (handptr->field_890 + GEVR_RECOIL_BYTE(weapon_stats, 3) >= (s32)GEVR_RECOIL_BYTE(weapon_stats, 2))
#endif
#if defined(VERSION_JP) ||  defined(VERSION_EU)
                && (handptr->field_890 + stat_3 < sp1A4 + sp1A0)
                && (handptr->field_890 + stat_3 >= (s32)stat_2)
#endif
            )
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_RECOIL2;
                handptr->field_890 = 0;
                handptr->field_88C = 0;
#if defined(VERSION_US)
                handptr->field_8A8 = GEVR_RECOIL_BYTE(weapon_stats, 3);
#endif
#if defined(VERSION_JP) ||  defined(VERSION_EU)
                handptr->field_8A8 = stat_3;
#endif
            }
            else if (handptr->field_890 < sp1A4 + sp1A0)
            {
                sp198 = weapon_stats->RecoilBack;
                sp19C = weapon_stats->RecoilUp;

                if (handptr->field_890 == 0)
                {
                    handptr->field_8C8 = handptr->field_8E8;
                    handptr->field_8BC = handptr->field_8DC;
                    handptr->field_8C0 = handptr->field_8E0;
                    handptr->field_8C4 = handptr->field_8E4;
                }

                if (handptr->field_890 < sp1A4)
                {
                    handptr->field_8D8 = M_TAU_F - ((sp19C * M_TAU_F) / 360.0f);

                    handptr->field_8CC = ((gunSetHorizontalOffset(hand) - handptr->field_A38) * sp198) / 1000.0f;
                    handptr->field_8D0 = 0;
                    handptr->field_8D4 = ((weapon_stats->PosZ - handptr->field_A40) * sp198) / 1000.0f;

                    sp190 = sinf(((f32) handptr->field_890 * M_PI_2F) / (f32) sp1A4);
                }
                else
                {
                    handptr->field_8D8 = M_TAU_F - ((sp19C * M_TAU_F) / 360.0f);

                    handptr->field_8CC = ((gunSetHorizontalOffset(hand) - handptr->field_A38) * sp198) / 1000.0f;
                    handptr->field_8D0 = 0;
                    handptr->field_8D4 = ((weapon_stats->PosZ - handptr->field_A40) * sp198) / 1000.0f;

                    sp190 = (cosf(((f32) (handptr->field_890 - sp1A4) * M_PI_F) / (f32) sp1A0) * 0.5f) + 0.5f;
                }

                temp_f0_2 = sub_GAME_7F06D0CC(handptr->field_8C8, handptr->field_8D8, sp190);

                handptr->field_8E8 = temp_f0_2;
                handptr->field_92C = 1;
                handptr->field_8DC = ((handptr->field_8CC - handptr->field_8BC) * sp190) + handptr->field_8BC;
                handptr->field_8E0 = ((handptr->field_8D0 - handptr->field_8C0) * sp190) + handptr->field_8C0;
                handptr->field_8E4 = ((handptr->field_8D4 - handptr->field_8C4) * sp190) + handptr->field_8C4;

                matrix_4x4_set_rotation_around_x(temp_f0_2, &handptr->field_8EC);
                matrix_4x4_set_position((struct coord3d *)&handptr->field_8DC, &handptr->field_8EC);
            }
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RECOIL2)
    {
        if (handptr->field_890 == 0)
        {
            handptr->field_8C8 = handptr->field_8E8;
            handptr->field_8BC = handptr->field_8DC;
            handptr->field_8C0 = handptr->field_8E0;
            handptr->field_8C4 = handptr->field_8E4;
            handptr->field_8D8 = 0.0f;
            handptr->field_8CC = 0.0f;
            handptr->field_8D0 = 0.0f;
            handptr->field_8D4 = 0.0f;
        }

        if (handptr->field_890 < handptr->field_8A8)
        {
            sp18C = (cosf(((f32) (handptr->field_8A8 - handptr->field_890) * M_PI_2F) / (f32) handptr->field_8A8) * 0.5f) + 0.5f;

            temp_f0_2 = sub_GAME_7F06D0CC(handptr->field_8C8, handptr->field_8D8, sp18C);

            handptr->field_8E8 = temp_f0_2;
            handptr->field_92C = 1;
            handptr->field_8DC = ((handptr->field_8CC - handptr->field_8BC) * sp18C) + handptr->field_8BC;
            handptr->field_8E0 = ((handptr->field_8D0 - handptr->field_8C0) * sp18C) + handptr->field_8C0;
            handptr->field_8E4 = ((handptr->field_8D4 - handptr->field_8C4) * sp18C) + handptr->field_8C4;

            matrix_4x4_set_rotation_around_x(temp_f0_2, &handptr->field_8EC);
            matrix_4x4_set_position((struct coord3d *)&handptr->field_8DC, &handptr->field_8EC);
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_DRY_FIRE)
    {
        if (handptr->field_88C == 0)
        {
            sub_GAME_7F05E808(hand);
        }

        if ((handptr->field_888 != 0) || ((handptr->field_888 == 0) && (handptr->field_890 >= WHEN_D_FLD890)))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    sp188 = WHEN_5_SP188_INIT;
    if (handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_LOWER)
    {
        if (getPlayerCount() >= 2)
        {
            sp188 = WHEN_5_SP188_MULTI;
        }

        if (handptr->field_88C == 0)
        {
            if (getPlayerCount() == 1)
            {
                handptr->field_8B0 = WHEN_5_FLD8B0_SP;
            }
            else
            {
                handptr->field_8B0 = WHEN_5_FLD8B0_MULTI;
            }
        }

        if (handptr->field_890 >= sp188
#ifdef GEVR
            || g_gevrSwitchInstant[hand]
#endif
            )
        {
#ifdef GEVR
            extern s32 gevrReloadStow(s32 hand, s32 item);
            if (!gevrReloadStow(hand, var_s1))
#endif
            g_CurrentPlayer->ammoheldarr[get_ammo_type_for_weapon(var_s1)] += handptr->weapon_ammo_in_magazine;
            handptr->weapon_ammo_in_magazine = 0;

#ifdef GEVR
            if (gevrTpPlayerHasBody())   /* or a third-person body */
#else
            if (getPlayerCount() >= 2)
#endif
            {
                sub_GAME_7F09B368(hand);
            }

            sub_GAME_7F05FB00(hand);

            handptr->weapon_action_state = GUN_ANIM_STATE_SWITCH_SWAP;

#ifdef GEVR
            if (g_gevrStereo) gevrUnarmedModelUpdate();
            else g_CurrentPlayer->cur_item_weapon_getname = gevrUnarmedModelItem();
#else
            if (bondinvItemAvailable(ITEM_SNIPERRIFLE) != 0)
            {
                g_CurrentPlayer->cur_item_weapon_getname = ITEM_SNIPERRIFLE;
            }
            else
            {
                g_CurrentPlayer->cur_item_weapon_getname = ITEM_FIST;
            }
#endif
        }
        else
        {
            sp184 = ((f32) handptr->field_890 * M_LN2F) / (f32) sp188;
            handptr->field_92C = 1;

            matrix_4x4_set_rotation_around_x(sp184, &handptr->field_8EC);

            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(sp184)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(sp184) * 15.0f;
        }
    }

    if ((handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP) || (handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_HOLD))
    {
        if ((handptr->weapon_animation_trigger == 0) || (handptr->field_890 >= handptr->field_8B0)
#ifdef GEVR
            || g_gevrSwitchInstant[hand]
#endif
            )
        {
            if (handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP)
            {
                temp_v1_5 = (g_CurrentPlayer->hands - hand) + 1;

                /* Stereo hands are independent; native pair validation would
                 * holster the other hand or reject a carried mixed weapon. */
#ifdef GEVR
                {
                    extern s32 gevrMissionItemClaimed(s32 hand, s32 item);

                    if (g_gevrStereo && gevrMissionItemClaimed(hand, handptr->weapon_next_weapon))
                        handptr->weapon_next_weapon = hand == GUNLEFT ? ITEM_UNARMED : ITEM_FIST;
                }
#endif
                if (
#ifdef GEVR
                    !g_gevrStereo &&
#endif
                    (temp_v1_5->weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP) && (temp_v1_5->weapon_action_state != GUN_ANIM_STATE_SWITCH_LOWER))
                {
                    if (
                        (temp_v1_5->weapon_current_animation != 5)
                        && (temp_v1_5->weapon_action_state != GUN_ANIM_STATE_WATCH_LOWER)
                        && (temp_v1_5->weapon_action_state != GUN_ANIM_STATE_WATCH_SWAP)
                        && (temp_v1_5->weapon_action_state != GUN_ANIM_STATE_WATCH_RAISE)
                        && (temp_v1_5->weapon_current_animation != 0xE))
                    {
                        if (hand == GUNRIGHT)
                        {
                            if (bondinvItemAvailableForHand(handptr->weapon_next_weapon, getCurrentPlayerWeaponId(GUNLEFT)) == 0)
                            {
                                currentPlayerEquipWeaponWrapper(GUNLEFT, 0);
                            }
                        }
                        else if (bondinvItemAvailableForHand(getCurrentPlayerWeaponId(GUNRIGHT), handptr->weapon_next_weapon) == 0)
                        {
                            handptr->weapon_next_weapon = ITEM_UNARMED;
                        }
                    }
                }
                currentPlayerUnEquipWeaponWrapper(hand, handptr->weapon_next_weapon);
                var_s1 = get_item_in_hand_or_watch_menu(hand);
                handptr->weapon_action_state = GUN_ANIM_STATE_SWITCH_HOLD;
            }
            else if (Gun_hand_without_item(hand) != 0)
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_SWITCH_RAISE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
        }

        if ((handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_SWAP) || (handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_HOLD))
        {
            handptr->field_92C = 1;
            matrix_4x4_set_rotation_around_x(M_LN2F, &handptr->field_8EC);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(M_LN2F)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(M_LN2F) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_SWITCH_RAISE)
    {
        sp178 = WHEN_8_SP178_INIT;

        if (getPlayerCount() >= 2)
        {
            sp178 = WHEN_8_SP178_MULTI;
        }

        if (handptr->field_88C == 0)
        {
#ifdef GEVR
            if (gevrTpPlayerHasBody())   /* or a third-person body */
#else
            if (getPlayerCount() >= 2)
#endif
            {
                sub_GAME_7F09B398(hand);
            }

#ifdef GEVR
            extern s32 gevrReloadDraw(s32 hand);
            if (!gevrReloadDraw(hand))
#endif
            sub_GAME_7F0649D8(hand);

            g_CurrentPlayer->trigger_released = 0;

            if ((g_ClockTimer > 0)
                && (g_CurrentPlayer->cameramode != CAMERAMODE_INTRO)
                && (Gun_hand_without_item(hand) != 0)
                && (g_PlayerInvincible == FALSE)
#if defined(VERSION_JP) || defined(VERSION_EU)
                && (g_CurrentPlayer->bonddead == 0)
#endif
               )
            {
                switch (GEVR_ITEM_AS(var_s1))
                {
                    case ITEM_LASER:
                        gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, PICKUP_LASER_SFX, NULL), hand);
                        break;

                    case ITEM_KNIFE:
                    case ITEM_THROWKNIFE:
                        gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, PICKUP_KNIFE_SFX, NULL), hand);
                        break;

                    case ITEM_TIMEDMINE:
                    case ITEM_PROXIMITYMINE:
                    case ITEM_REMOTEMINE:
                        gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, PICKUP_MINE_SFX, NULL), hand);
                        break;

                    case ITEM_UNARMED:
                    case ITEM_FIST:
                    case ITEM_WATCHLASER:
                    case ITEM_GRENADE:
                    case ITEM_TRIGGER:
                    case ITEM_TASER:
                    case ITEM_TANKSHELLS:
                    case ITEM_BOMBCASE:
                    case ITEM_PLASTIQUE:
                    case ITEM_CAMERA:
                    case ITEM_BUG:
                    case ITEM_MICROCAMERA:
                    case ITEM_WATCHMAGNETATTRACT:
                    case ITEM_GOLDENEYEKEY:
                    case ITEM_TOKEN:
                        break;

                    default:
                        gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, PICKUP_GUN_SFX, NULL), hand);
                        break;
                }
            }
        }

        if ((handptr->field_890 >= sp178)
#ifdef GEVR
            || g_gevrSwitchInstant[hand]
#endif
            || (get_ptr_weapon_model_header_line(var_s1) == NULL)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) == 0)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_HAND) != 0))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
#ifdef GEVR
            g_gevrSwitchInstant[hand] = 0;
            gevrModApiDrawn(hand, var_s1);   /* weapon_drawn (gevr_modapi.c) */
#endif
        }
        else
        {
            sp174 = ((f32) (sp178 - handptr->field_890) * M_LN2F) / (f32) sp178;
            handptr->field_92C = 1;
            matrix_4x4_set_rotation_around_x(sp174, &handptr->field_8EC);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(sp174)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(sp174) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RELOAD_START)
    {
        if (((handptr->weapon_ammo_in_magazine < get_ptr_item_statistics(var_s1)->MagSize)
             || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_AMMO_CLIP_LIMIT) != 0))
            && ((get_ammo_in_hands_weapon(hand) > 0))
#ifdef GEVR
            /* reload_attempt (gevr_modapi.c): a mod can decline it, and the gun stays as it is */
            && !gevrModApiReloadAttempt(hand, var_s1, get_ammo_in_hands_weapon(hand))
#endif
            )
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_RELOAD_LOWER;
#ifdef GEVR
            gevrModApiReloadStart(hand, var_s1);   /* reload_start (gevr_modapi.c) */
#endif
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RELOAD_LOWER)
    {
        if ((handptr->field_890 >= WHEN_A_FLD890) || (handptr->field_87F == 0))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_RELOAD_SWAP;
            handptr->field_8B0 = WHEN_A_FLD8B0;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            sp128 = ((f32) handptr->field_890 * M_LN2F) / un_f32_div_1;
            handptr->field_92C = 1;

            if (hand == GUNRIGHT)
            {
                matrix_4x4_set_rotation_around_z((un_f32_num / un_f32_div_1), &handptr->field_8EC);
            }
            else
            {
                matrix_4x4_set_rotation_around_z(-(un_f32_num / un_f32_div_1), &handptr->field_8EC);
            }

            matrix_4x4_set_rotation_around_x(sp128, &sp12C);
            matrix_4x4_multiply_in_place(&sp12C, &handptr->field_8EC);
            sinf((un_f32_num / un_f32_div_1));
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = sub_GAME_7F0649AC(var_s1) * (1.0f - cosf(sp128));
            handptr->field_8EC.m[3][2] = sinf(sp128) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RELOAD_SWAP)
    {
        if ((handptr->field_88C == 0)
#if defined(VERSION_JP) || defined(VERSION_EU)
            && (g_ClockTimer > 0)
#endif
            && (g_CurrentPlayer->cameramode != CAMERAMODE_INTRO)
            && (Gun_hand_without_item(hand) != 0)
            && (g_PlayerInvincible == FALSE)
#if defined(VERSION_JP) || defined(VERSION_EU)
            && (g_CurrentPlayer->bonddead == 0)
#endif
           )
        {
            switch (GEVR_ITEM_AS(var_s1))
            {
            case ITEM_UNARMED:
            case ITEM_FIST:
            case ITEM_KNIFE:
            case ITEM_THROWKNIFE:
            case ITEM_LASER:
            case ITEM_WATCHLASER:
            case ITEM_GRENADE:
            case ITEM_TIMEDMINE:
            case ITEM_PROXIMITYMINE:
            case ITEM_REMOTEMINE:
            case ITEM_TRIGGER:
            case ITEM_TASER:
            case ITEM_TANKSHELLS:
            case ITEM_BOMBCASE:
            case ITEM_PLASTIQUE:
            case ITEM_CAMERA:
            case ITEM_BUG:
            case ITEM_MICROCAMERA:
            case ITEM_WATCHMAGNETATTRACT:
            case ITEM_GOLDENEYEKEY:
            case ITEM_TOKEN:
                break;
            default:
            case ITEM_WPPK:
            case ITEM_WPPKSIL:
            case ITEM_TT33:
            case ITEM_SKORPION:
            case ITEM_AK47:
            case ITEM_UZI:
            case ITEM_MP5K:
            case ITEM_MP5KSIL:
            case ITEM_SPECTRE:
            case ITEM_M16:
            case ITEM_FNP90:
            case ITEM_SHOTGUN:
            case ITEM_AUTOSHOT:
            case ITEM_SNIPERRIFLE:
            case ITEM_RUGER:
            case ITEM_GOLDENGUN:
            case ITEM_SILVERWPPK:
            case ITEM_GOLDWPPK:
            case ITEM_GRENADELAUNCH:
            case ITEM_ROCKETLAUNCH:
            case ITEM_FLAREPISTOL:
            case ITEM_PITONGUN:
            case ITEM_BUNGEE:
            case ITEM_DOORDECODER:
            case ITEM_BOMBDEFUSER:
            case ITEM_LOCKEXPLODER:
            case ITEM_DOOREXPLODER:
            case ITEM_BRIEFCASE:
            case ITEM_WEAPONCASE:
            case ITEM_SAFECRACKERCASE:
            case ITEM_KEYANALYSERCASE:
            case ITEM_BUGDETECTOR:
            case ITEM_EXPLOSIVEFLOPPY:
            case ITEM_POLARIZEDGLASSES:
            case ITEM_DARKGLASSES:
            case ITEM_CREDITCARD:
            case ITEM_GASKEYRING:
            case ITEM_DATATHIEF:
            case ITEM_WATCHIDENTIFIER:
            case ITEM_WATCHCOMMUNICATOR:
            case ITEM_WATCHGEIGERCOUNTER:
            case ITEM_WATCHMAGNETREPEL:
                gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GUN_RIFLECOCK_SFX, NULL), hand);
                break;
            }
        }

        if ((handptr->field_890 >= handptr->field_8B0) && !(((handptr->field_88C < 2))))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_RELOAD_RAISE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            handptr->field_92C = 1;

            if (hand == GUNRIGHT)
            {
                matrix_4x4_set_rotation_around_z(un_f32_num, &handptr->field_8EC);
            }
            else
            {
                matrix_4x4_set_rotation_around_z(-un_f32_num, &handptr->field_8EC);
            }

            matrix_4x4_set_rotation_around_x(M_LN2F, &spE4);
            matrix_4x4_multiply_in_place(&spE4, &handptr->field_8EC);
            sinf(un_f32_num);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = sub_GAME_7F0649AC(var_s1) * (1.0f - cosf(M_LN2F));
            handptr->field_8EC.m[3][2] = sinf(M_LN2F) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_RELOAD_RAISE)
    {
        if (handptr->field_88C == 0)
        {
            sub_GAME_7F0649D8(hand);
            g_CurrentPlayer->trigger_released = 0;
#ifdef GEVR
            gevrModApiReloadEnd(hand, var_s1);   /* reload_end: the rounds are in */
#endif
        }

        if ((handptr->field_890 >= WHEN_C_FLD890)
            || (get_ptr_weapon_model_header_line(var_s1) == NULL)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) == 0)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_HAND) != 0))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            sp98 = ((f32) (WHEN_C_FLD890 - handptr->field_890) * M_LN2F) / un_f32_div_2;
            handptr->field_92C = 1;

            if (hand == GUNRIGHT)
            {
                matrix_4x4_set_rotation_around_z((un_f32_num / un_f32_div_2), &handptr->field_8EC);
            }
            else
            {
                matrix_4x4_set_rotation_around_z(-(un_f32_num / un_f32_div_2), &handptr->field_8EC);
            }

            matrix_4x4_set_rotation_around_x(sp98, &sp9C);
            matrix_4x4_multiply_in_place(&sp9C, &handptr->field_8EC);
            sinf(un_f32_num / un_f32_div_2);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = sub_GAME_7F0649AC(var_s1) * (1.0f - cosf(sp98));
            handptr->field_8EC.m[3][2] = sinf(sp98) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_WATCH_LOWER)
    {
        if ((handptr->field_890 >= WHEN_E_FLD890) || (handptr->field_87F == 0))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_WATCH_SWAP;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            sp94 = ((f32) handptr->field_890 * M_LN2F) / un_f32_div_1;
            handptr->field_92C = 1;

            matrix_4x4_set_rotation_around_x(sp94, &handptr->field_8EC);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(sp94)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(sp94) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_WATCH_SWAP)
    {
        if ((handptr->field_88C == 0) || (Gun_hand_without_item(hand) == 0))
        {
            sub_GAME_7F05DA8C(hand, handptr->weapon_next_weapon);
            var_s1 = get_item_in_hand_or_watch_menu(hand);
        }

        if (Gun_hand_without_item(hand) != 0)
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_WATCH_RAISE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            handptr->field_92C = 1;
            matrix_4x4_set_rotation_around_x(M_LN2F, &handptr->field_8EC);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(M_LN2F)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(M_LN2F) * 15.0f;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_WATCH_RAISE)
    {
        if ((handptr->field_88C == 0) && (var_s1 < 0x21))
        {
#ifdef GEVR
            if (gevrTpPlayerHasBody())   /* or a third-person body */
#else
            if (getPlayerCount() >= 2)
#endif
            {
                sub_GAME_7F09B398(hand);
            }
#ifdef GEVR
            /* Closing the watch must not top up a hand-reloaded gun. */
            if (!gevrManualReloadOn(hand))
#endif
            sub_GAME_7F0649D8(hand);
            g_CurrentPlayer->trigger_released = 0;
        }

        if ((handptr->field_890 >= WHEN_10_FLD890)
            || (get_ptr_weapon_model_header_line(var_s1) == NULL)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_SHOW_FIRST_PERSON) == 0)
            || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_HIDE_FIRST_PERSON_HAND) != 0))
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
        else
        {
            sp8C = ((f32) (WHEN_10_FLD890 - handptr->field_890) * M_LN2F) / un_f32_div_2;
            handptr->field_92C = 1;
            matrix_4x4_set_rotation_around_x(sp8C, &handptr->field_8EC);
            handptr->field_8EC.m[3][0] = 0.0f;
            handptr->field_8EC.m[3][1] = (1.0f - cosf(sp8C)) * -60.0f;
            handptr->field_8EC.m[3][2] = sinf(sp8C) * 15.0f;
        }
    }

    if ((handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_STRIKE)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_RECOVER)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH2_BEGIN)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH2_STRIKE)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH2_RECOVER))
    {
        sp88 = WEAPON_1P_ANIM_TIME(handptr->field_890);

        if (((handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN)
                || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH2_BEGIN))
                && (handptr->field_890 >= WHEN_11_FLD890_1))
        {
            sp7C = knife_throw_sounds;
            gevrPlaceRemoteHandSound(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, sp7C.half[randomGetNext() % 3U], NULL), hand);


            if (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN)
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH1_STRIKE;
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH1_STRIKE;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH2_STRIKE;
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH2_STRIKE;
            }
        }

        if ((handptr->weapon_action_state != GUN_ANIM_STATE_KNIFE_SLASH1_RECOVER)
            && (handptr->weapon_action_state != GUN_ANIM_STATE_KNIFE_SLASH2_RECOVER)
            && (handptr->field_890 >= WHEN_11_FLD890_2))
        {
            extern void gevrRumbleGunfire(s32 hand, s32 item_id);
            handptr->weapon_firing_status = 1;
            gevrRumbleGunfire(hand, var_s1);
            if ((handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN) || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_STRIKE))
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH1_RECOVER;
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH1_RECOVER;
            }
            else
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH2_RECOVER;
                handptr->weapon_action_state = GUN_ANIM_STATE_KNIFE_SLASH2_RECOVER;
            }
        }

        if ((handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_BEGIN)
            || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_STRIKE)
            || (handptr->weapon_action_state == GUN_ANIM_STATE_KNIFE_SLASH1_RECOVER))
        {
            var_a0_2 = (Weapon1PTransformKeyframe *)D_80034CA4;
        }
        else
        {
            var_a0_2 = (Weapon1PTransformKeyframe *)D_80034E0C;
        }

        if (gunSample1PTransform(var_a0_2, sp88, &handptr->field_8EC, hand) != 0)
        {
            handptr->field_92C = 1;
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if ((handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH1_STRIKE)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH1_RECOVER)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH2_STRIKE)
        || (handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH2_RECOVER))
    {
        temp_v1_9 = WEAPON_1P_ANIM_TIME(handptr->field_890);

        if ((handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH1_STRIKE) || (handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH1_RECOVER))
        {
            if (g_CurrentPlayer->cur_item_weapon_getname == ITEM_SNIPERRIFLE)
            {
                sp74 = sniperMeleeKeyframes1;
            }
            else
            {
                sp74 = fistMeleeKeyframes1;
            }

            if ((handptr->weapon_action_state != GUN_ANIM_STATE_PUNCH1_RECOVER) && (handptr->field_890 >= WHEN_1E_FLD890))
            {
                handptr->weapon_firing_status = 1;
                handptr->weapon_action_state = GUN_ANIM_STATE_PUNCH1_RECOVER;
                gevrRumbleGunfire(hand, var_s1);
            }
        }
        else if ((handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH2_STRIKE) || (handptr->weapon_action_state == GUN_ANIM_STATE_PUNCH2_RECOVER))
        {
            if (g_CurrentPlayer->cur_item_weapon_getname == ITEM_SNIPERRIFLE)
            {
                sp74 = sniperMeleeKeyframes2;
            }
            else
            {
                sp74 = fistMeleeKeyframes2;
            }

            if ((handptr->weapon_action_state != GUN_ANIM_STATE_PUNCH2_RECOVER) && (handptr->field_890 >= WHEN_1E_FLD890))
            {
                handptr->weapon_firing_status = 1;
                handptr->weapon_action_state = GUN_ANIM_STATE_PUNCH2_RECOVER;
                gevrRumbleGunfire(hand, var_s1);
            }
        }

        if (gunSample1PTransform(sp74, temp_v1_9, &handptr->field_8EC, hand) != 0)
        {
            handptr->field_92C = 1;
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_GRENADE_THROW)
    {
        if (handptr->weapon_ammo_in_magazine > 0)
        {
            tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
            if (gunSample1PTransform(grenadeThrowKeyframes, tempf, &handptr->field_8EC, hand) != 0)
            {
                handptr->field_92C = 1;
            }
#ifdef GEVR
            else if (gevrModApiFireAttempt(hand, var_s1))
            {
                /* a mod's weapon_fire_attempt declined the throw: nothing leaves the hand */
                handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
#endif
            else
            {
                handptr->field_87E = 0;
                handptr->weapon_firing_status = 1;
                handptr->weapon_ammo_in_magazine -= 1;
#ifdef GEVR
                gevrModApiFired(hand, var_s1);
#endif
                handptr->weapon_action_state = GUN_ANIM_STATE_GRENADE_RECOVER;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
                gevrRumbleGunfire(hand, var_s1);
            }
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_GRENADE_RECOVER)
    {
        tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
        if (gunSample1PTransform(timedMineThrowKeyframes, tempf, &handptr->field_8EC, hand) != 0)
        {
            handptr->field_92C = 1;
        }
        else
        {
            handptr->field_87E = 1;
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_THROWKNIFE_DRAW)
    {
        if (handptr->weapon_ammo_in_magazine > 0)
        {
            if (handptr->field_888 != 0)
            {
                handptr->weapon_action_state = GUN_ANIM_STATE_THROWKNIFE_THROW;
            }
            else
            {
                tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
                if (gunSample1PTransform(throwKnifeDrawBackKeyframes, tempf, &handptr->field_8EC, hand) != 0)
                {
                    handptr->field_92C = 1;
                }
                else if (gunSample1PTransform(throwKnifeReleaseKeyframes, 0.0f, &handptr->field_8EC, hand) != 0)
                {
                    handptr->field_92C = 1;
                }
                else
                {
                    handptr->weapon_action_state = GUN_ANIM_STATE_THROWKNIFE_THROW;
                }
            }
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_THROWKNIFE_THROW)
    {
        if (handptr->weapon_ammo_in_magazine > 0)
        {
            tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
            if (gunSample1PTransform(throwKnifeDrawBackKeyframes, tempf, &handptr->field_8EC, hand) != 0)
            {
                handptr->field_92C = 1;
            }
#ifdef GEVR
            else if (gevrModApiFireAttempt(hand, var_s1))
            {
                /* a mod's weapon_fire_attempt declined the throw */
                handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
#endif
            else
            {
                handptr->field_87E = 0;
                handptr->weapon_firing_status = 1;
                handptr->weapon_ammo_in_magazine -= 1;
#ifdef GEVR
                gevrModApiFired(hand, var_s1);
#endif
                handptr->weapon_action_state = GUN_ANIM_STATE_THROWKNIFE_RECOVER;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
                gevrRumbleGunfire(hand, var_s1);
            }
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_THROWKNIFE_RECOVER)
    {
        tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
        if (gunSample1PTransform(throwKnifeReleaseKeyframes, tempf, &handptr->field_8EC, hand) != 0)
        {
            handptr->field_92C = 1;
        }
        else
        {
            handptr->field_87E = 1;
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_MINE_PLACE)
    {
        if ((handptr->weapon_ammo_in_magazine > 0) || (bondwalkItemCheckBitflags(var_s1, WEAPONSTATBITFLAG_CLICKY) != 0))
        {
            tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
            
            if (gunSample1PTransform(proxMineThrowKeyframes, tempf, &handptr->field_8EC, hand) != 0)
            {
                handptr->field_92C = 1;
            }
#ifdef GEVR
            else if (gevrModApiFireAttempt(hand, var_s1))
            {
                /* a mod's weapon_fire_attempt declined the placing */
                handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
            }
#endif
            else
            {
                handptr->field_87E = 0;
                handptr->weapon_firing_status = 1;
                handptr->weapon_ammo_in_magazine -= 1;
#ifdef GEVR
                gevrModApiFired(hand, var_s1);
#endif
                handptr->weapon_action_state = GUN_ANIM_STATE_MINE_RECOVER;
                handptr->field_890 = 0.0f;
                handptr->field_88C = 0;
                gevrRumbleGunfire(hand, var_s1);
            }
        }
        else
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_MINE_RECOVER)
    {
        tempf = WEAPON_1P_ANIM_TIME(handptr->field_890);
        if (gunSample1PTransform(remoteMineThrowKeyframes, tempf, &handptr->field_8EC, hand) != 0)
        {
            handptr->field_92C = 1;
        }
        else
        {
            handptr->field_87E = 1;
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }

    if (handptr->weapon_action_state == GUN_ANIM_STATE_USE_ITEM)
    {
        if (var_s1 == ITEM_KEYANALYSERCASE)
        {
            if (handptr->field_88C == 0)
            {
                analyzeGEKeyInHand(hand);
            }
        }
        else if (var_s1 == ITEM_WEAPONCASE)
        {
            if (handptr->field_88C == 0)
            {
                giveWeaponCaseItemsInHand(hand);
            }
        }
#ifdef GEVR
        /* Goldfinger uses its Phone Tap (49) and item 57 where GoldenEye uses these two */
        else if ((var_s1 == gevrRomGadgetUse(0))
            || (var_s1 == gevrRomGadgetUse(1))
#else
        else if ((var_s1 == ITEM_BOMBDEFUSER)
            || (var_s1 == ITEM_DATATHIEF)
#endif
            || (var_s1 == ITEM_DOORDECODER)
            || (var_s1 == ITEM_EXPLOSIVEFLOPPY)
            || (var_s1 == ITEM_DATTAPE))
        {
            if (handptr->field_88C == 0)
            {
#ifdef GEVR
                /* What the gadget is used on is found where the B press finds
                 * it, after this frame's own view (chrprop.c gevrGadgetUseFlush):
                 * here the on-screen props are a barrel pass's, along the gun
                 * (lv.c), which missed the object in front (#357). */
                extern void gevrGadgetUseQueue(void);
                gevrGadgetUseQueue();
                (void)temp_v0_8;
#else
                temp_v0_8 = propFindForInteract();

                if (temp_v0_8 != NULL)
                {
                    temp_v0_8->obj->state |= 0x40;
                }
#endif
            }
        }
        else if ((var_s1 != ITEM_POLARIZEDGLASSES)
            && (var_s1 != ITEM_DARKGLASSES)
            && (var_s1 != ITEM_WATCHGEIGERCOUNTER)
            && (var_s1 != ITEM_WATCHMAGNETREPEL)
            && (var_s1 != ITEM_KEYCARD)
            && (var_s1 != ITEM_KEYYALE)
            && (var_s1 != ITEM_KEYBOLT)
            && (var_s1 != ITEM_SAFECRACKERCASE)
            && (var_s1 != ITEM_LOCKEXPLODER)
            && (var_s1 != ITEM_DOOREXPLODER)
            && (var_s1 != ITEM_CREDITCARD)
            && (var_s1 != ITEM_GASKEYRING)
            && (var_s1 == ITEM_BUNGEE))
        {
            // removed
        }
        else if (var_s1 == ITEM_PITONGUN
            || var_s1 == ITEM_GASKEYRING
            || var_s1 == ITEM_BUNGEE)
        {
            // removed
        }

        if (handptr->field_888 != 0)
        {
            handptr->weapon_action_state = GUN_ANIM_STATE_IDLE;
            handptr->field_890 = 0.0f;
            handptr->field_88C = 0;
        }
    }
#ifdef GEVR
    {
        /* a GoldenEye X gun animates itself (gun.c): its fire animation's
         * clock, and its reload animation in place of the reload tilt */
        extern s32 gevrGexHeld(s32 hand);
        extern void gevrGexTick(GUNHAND hand, s32 firing, s32 shot);
        const s32 st = handptr->weapon_action_state;

        gevrGexTick(hand, st == GUN_ANIM_STATE_TRIGGER_PRESS || st == GUN_ANIM_STATE_FIRE
                || st == GUN_ANIM_STATE_RECOIL1 || st == GUN_ANIM_STATE_RECOIL2,
                handptr->weapon_firing_status != 0);
        /* GE-X's remote mines: the off hand's trigger detonated them (gun.c) */
        if (hand == GUNRIGHT)
        {
            extern void gevrGexDetonateTick(void);

            gevrGexDetonateTick();
            {
                extern void gevrGexWatchHandsTick(void);   /* gun.c: GE-X's watch rig has both arms */

                gevrGexWatchHandsTick();
            }
            {
                extern void gevrCopyPairsTick(void);   /* bondinv.c: a flat screen puts the headset's copy pairs away */

                gevrCopyPairsTick();
            }
        }
        /* GE-X's fist punches with its own clips (gun.c): GoldenEye's keyframed swing stands down */
        if (gevrGexHeld(hand) && gevrGexWeaponForHand(hand)->fireAnimAlt > 0)
        {
            handptr->field_92C = 0;
        }
        /* a rig without a reload clip (the grenade launcher) keeps GoldenEye's tilt */
        if (gevrGexHeld(hand) && gevrReloadPhase(hand) >= 0.0f && gevrGexWeaponForHand(hand)->reload.anim > 0)
        {
            handptr->field_92C = 0;
        }
    }
    /*
     * A body (multiplayer, co-op, third person) holds the hand's weapon (#399).
     * GoldenEye takes the body's copy away whenever the hand's item is replaced
     * (gun.c currentPlayerUnEquipWeaponWrapper) and gives it back only at a
     * weapon switch's or the watch's raise. The watch's equip (options.c
     * sub_GAME_7F0A8378, A or START on a new item), an AI's gift (chrai.c) and
     * a forced disarm (bondview2.c) replace the item with no raise: the new gun
     * comes up through a reload instead, and the body stayed unarmed while the
     * player held a PP7. Once the old copy is freed (the chr tick frees what
     * chrSetWeaponFlag4 marks), the body gets the hand's weapon back, except
     * between a switch's lower and raise, where it is empty on purpose, and on
     * a dead player (drop_inventory, propobj.c).
     */
    {
        const s32 st = handptr->weapon_action_state;

        if (gevrTpPlayerHasBody() && g_CurrentPlayer->prop != NULL && g_CurrentPlayer->prop->chr != NULL
            && !g_CurrentPlayer->bonddead && g_CurrentPlayer->prop->chr->weapons_held[hand] == NULL
            && st != GUN_ANIM_STATE_SWITCH_SWAP && st != GUN_ANIM_STATE_SWITCH_HOLD)
        {
            sub_GAME_7F09B398(hand);
        }
    }
#endif
}

#undef WEAPON_1P_ANIM_TIME
#undef WHEN_1_CASE_GRENADELAUNCH_FLD890
#undef WHEN_1_CASE_GRENADE_FLD890
#undef WHEN_D_FLD890
#undef WHEN_5_SP188_INIT
#undef WHEN_5_SP188_MULTI
#undef WHEN_5_FLD8B0_SP
#undef WHEN_5_FLD8B0_MULTI
#undef WHEN_8_SP178_INIT
#undef WHEN_8_SP178_MULTI
#undef WHEN_A_FLD890
#undef WHEN_A_FLD8B0
#undef WHEN_C_FLD890
#undef WHEN_E_FLD890
#undef WHEN_10_FLD890
#undef WHEN_11_FLD890_1
#undef WHEN_11_FLD890_2
#undef WHEN_1E_FLD890


/* In stereo a gadget's result belongs to the hand which used it. Flat play
 * keeps GoldenEye's original result in the right hand with the left cleared. */
static void gevrEquipGadgetResult(GUNHAND hand, ITEM_IDS item)
{
#ifdef GEVR
    if (g_gevrStereo)
    {
        currentPlayerEquipWeaponWrapper(hand, item);
        return;
    }
#endif
    currentPlayerEquipWeaponWrapper(GUNRIGHT, item);
    currentPlayerEquipWeaponWrapper(GUNLEFT, ITEM_UNARMED);
}

static void analyzeGEKeyInHand(GUNHAND hand)
{
    if (bondinvHasGEKey())
    {
   	    HUDMESSAGEBOTTOM(langGet(getStringID(LGUN, GUN_STR_D8_ANALYZINGTHEGOLDENEYEKEY_LF))); //Analyzing the GoldenEye key...
    	g_CurrentPlayer->copiedgoldeneye = TRUE;
#ifdef GEVR
    	gevrCoopReportKeyCopy();   /* co-op (#94): the copy counts for the team, on the host */
#endif
    	sndPlaySfx(g_musicSfxBufferPtr, KEY_ANALYSER_SFX, 0x0);
        gevrEquipGadgetResult(hand, ITEM_GOLDENEYEKEY);
  	}
  	else
  	{
	    HUDMESSAGEBOTTOM(langGet(getStringID(LGUN, GUN_STR_D9_YOUDONOTHAVETHEGOLDENEYEKEY_LF))); //You do not have the GoldenEye key.
	    sub_GAME_7F05D690();
  	}
  	return;
}

void analyzeGEKey(void)
{
    analyzeGEKeyInHand(GUNRIGHT);
}


s32 get_keyanalyzer_flag(void)
{
  return g_CurrentPlayer->copiedgoldeneye;
}


static void giveWeaponCaseItemsInHand(GUNHAND hand)
{
#ifdef GEVR
  add_ammo_to_inventory(gevrRomCaseAmmo(), 2, 0, 1);   /* Goldfinger's case: grenades, no throwing hats */
#else
  add_ammo_to_inventory(AMMO_KNIFE, 2, 0, 1);
#endif
  add_ammo_to_inventory(AMMO_GRENADE, 2, 0, 1);
  bondinvAddInvItem(ITEM_SNIPERRIFLE);
  set_sound_effect_for_weapontype_collection(ITEM_SNIPERRIFLE);
  display_text_for_weapon_in_lower_left_corner(ITEM_SNIPERRIFLE);
  give_cur_player_ammo(sniperrifle_stats.AmmoType, check_cur_player_ammo_amount_in_inventory(sniperrifle_stats.AmmoType) + sniperrifle_stats.MagSize);
  bondinvRemoveItemByID(ITEM_WEAPONCASE);
  gevrEquipGadgetResult(hand, ITEM_SNIPERRIFLE);
}

void give_weapon_case_items(void)
{
    giveWeaponCaseItemsInHand(GUNRIGHT);
}


#ifdef GEVR
extern s32 gevrGexPanelCentred(s32 item);   /* gun.c: the model spins about its own centre */
#endif
f32 get_vertical_position_solo_watch_menu_main_page_for_item(ITEM_IDS item)
{
#ifdef GEVR
  if (gevrGexPanelCentred(item)) return 0.0f;
#endif
  return gitem_structs[item].watch_pos_x;
}


f32 get_lateral_position_solo_watch_menu_main_page_for_item(ITEM_IDS item)
{
#ifdef GEVR
  if (gevrGexPanelCentred(item)) return 0.0f;
#endif
  return gitem_structs[item].watch_pos_y;
}


f32 get_depth_on_solo_watch_menu_page_for_item(ITEM_IDS item)
{
  return gitem_structs[item].watch_pos_z;
}


f32 get_xrotation_solo_watch_menu_for_item(ITEM_IDS item)

{
  return gitem_structs[item].x_rotation;
}


f32 get_yrotation_solo_watch_menu_for_item(ITEM_IDS item)
{
  return gitem_structs[item].y_rotation;
}


f32 get_45_degree_angle(s32 unk) {
  return 45.0f;
}


u16 *get_ptr_first_title_line_item(ITEM_IDS item)
{
  return langGet(gitem_structs[item].upper_watch_text);
}


u16 *get_ptr_second_title_line_item(ITEM_IDS item)
{
    return langGet(gitem_structs[item].lower_watch_text);
}


u16 *get_ptr_short_watch_text_for_item(ITEM_IDS item)
{
    return langGet(gitem_structs[item].watch_equipment_text);
}


u16 *get_ptr_long_watch_text_for_item(ITEM_IDS item)
{
    return langGet(gitem_structs[item].weapon_of_choice_text);
}


f32 get_45_degree_angle_0(s32 unk)
{
	return 45.0f;
}


f32 get_horizontal_offset_on_solo_watch_menu_for_item(ITEM_IDS item)
{
#ifdef GEVR
  if (gevrGexPanelCentred(item)) return 0.0f;
#endif
  return gitem_structs[item].equip_watch_x;
}


f32 get_vertical_offset_on_solo_watch_menu_for_item(ITEM_IDS item)
{
#ifdef GEVR
  if (gevrGexPanelCentred(item)) return 0.0f;
#endif
  return gitem_structs[item].equip_watch_y;
}


f32 get_depth_offset_solo_watch_menu_inventory_page_for_item(ITEM_IDS item)
{
  return gitem_structs[item].equip_watch_z;
}


f32 getCurrentPlayerNoise(GUNHAND hand)
{
    return g_CurrentPlayer->hands[hand].noise;
}


void gunTickNoise(void)
{
    enum ITEM_IDS weapon_id_right;
    enum ITEM_IDS weapon_id_left;
    s32 unused2;
    f32 noise_reduction;
    WeaponStats *item_right_stats;
    WeaponStats *item_left_stats;
    f32 noise_reduction_max;
    s32 unused;

    weapon_id_right = getCurrentPlayerWeaponId(GUNRIGHT);
    weapon_id_left = getCurrentPlayerWeaponId(GUNLEFT);
    item_right_stats = get_ptr_item_statistics(weapon_id_right);
    item_left_stats = get_ptr_item_statistics(weapon_id_left);

    if (weapon_id_right != ITEM_UNARMED && get_hands_firing_status(GUNRIGHT))
    {
        g_CurrentPlayer->hands[GUNRIGHT].noise += item_right_stats->NoiseIncreasePerShot;

        if (item_right_stats->LoudnessMax < g_CurrentPlayer->hands[GUNRIGHT].noise)
        {
            g_CurrentPlayer->hands[GUNRIGHT].noise = item_right_stats->LoudnessMax;
        }
    }

    if (weapon_id_left != ITEM_UNARMED && get_hands_firing_status(GUNLEFT))
    {
        g_CurrentPlayer->hands[GUNLEFT].noise += item_left_stats->NoiseIncreasePerShot;

        if (item_left_stats->LoudnessMax < g_CurrentPlayer->hands[GUNLEFT].noise)
        {
            g_CurrentPlayer->hands[GUNLEFT].noise = item_left_stats->LoudnessMax;
        }
    }

    noise_reduction = (item_right_stats->NoiseIncreasePerShot * g_GlobalTimerDelta) / (item_right_stats->NoiseDecayLinearTime * 60.0f);
    noise_reduction_max = ((g_CurrentPlayer->hands[GUNRIGHT].noise - item_right_stats->LoudnessMin) * g_GlobalTimerDelta) / (item_right_stats->NoiseDecayScaledTime * 60.0f);

    if (noise_reduction < noise_reduction_max)
    {
        noise_reduction = noise_reduction_max;
    }

    g_CurrentPlayer->hands[GUNRIGHT].noise -= noise_reduction;

    if (g_CurrentPlayer->hands[GUNRIGHT].noise < item_right_stats->LoudnessMin)
    {
        g_CurrentPlayer->hands[GUNRIGHT].noise = item_right_stats->LoudnessMin;
    }

    noise_reduction = (item_left_stats->NoiseIncreasePerShot * g_GlobalTimerDelta) / (item_left_stats->NoiseDecayLinearTime * 60.0f);
    noise_reduction_max = ((g_CurrentPlayer->hands[GUNLEFT].noise - item_left_stats->LoudnessMin) * g_GlobalTimerDelta) / (item_left_stats->NoiseDecayScaledTime * 60.0f);

    if (noise_reduction < noise_reduction_max)
    {
        noise_reduction = noise_reduction_max;
    }

    g_CurrentPlayer->hands[GUNLEFT].noise -= noise_reduction;

    if (g_CurrentPlayer->hands[GUNLEFT].noise < item_left_stats->LoudnessMin)
    {
        g_CurrentPlayer->hands[GUNLEFT].noise = item_left_stats->LoudnessMin;
    }
}


/**
 * Returns true if the hand has a melee weapon or has ammo in the magazine.
 */
s32 gunCanUseWeapon(enum GUNHAND hand)
{
    return (get_ammo_type_for_weapon(getCurrentPlayerWeaponId(hand)) == 0)
        || (g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine > 0);
}


/**
 * US address 7F067420.
 * Perfect Dark method bgunTickGameplay.
 *
 * Handles logic for single gun and dual wield trigger presses.
 * Calls updates to first person gun animations, gun model loading, noise to AI, and updating color from collision tiles.
 * Also handles the Watch Magnet Attract hum noise.
*/
#ifdef GEVR
/*
 * Each pull of this machine's own player's trigger, for the log: what it fired, or, nothing half a
 * second on, what the gun was doing. "I couldn't shoot" (owner, 2026-12-23) could not be read from a log.
 */
static void gevrTriggerNote(s32 hand, s32 on)
{
    extern int gevrNetSlotIsLocalHuman(int slot);
    extern s32 gevrManualReloadOn(s32 hand);
    extern void gevrReloadState(s32 hand, s32 *mag, s32 *pending);
    static struct { s32 was, at, open, fired, dry, click; } s_pull[2];
    const struct hand *h = &g_CurrentPlayer->hands[hand];
    const s32 item = getCurrentPlayerWeaponId(hand);
    s32 mag, pending;

    if (getPlayerCount() != 1 && !(netIsActive() && get_cur_playernum() == netGetLocalSlot())) return;
    if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum())) return;
    if (on && !s_pull[hand].was && item > ITEM_FIST)
    {
        s_pull[hand].open = TRUE;
        s_pull[hand].at = g_GlobalTimer;
        s_pull[hand].click = FALSE;
    }
    s_pull[hand].was = on;
    if (!s_pull[hand].open) return;
    if (h->weapon_action_state == GUN_ANIM_STATE_DRY_FIRE) s_pull[hand].click = TRUE;
    if (h->field_87D || h->weapon_firing_status)
    {
        s_pull[hand].open = FALSE;
        s_pull[hand].dry = 0;
        if (s_pull[hand].fired++ < 20 || s_pull[hand].fired % 10 == 0)
            sysLogPrintf(LOG_NOTE, "trigger: hand %d fires item %d (shot %d; %d in the magazine, %d spare)", hand, item,
                         s_pull[hand].fired, h->weapon_ammo_in_magazine, get_ammo_in_hands_weapon(hand));
    }
    else if (g_GlobalTimer - s_pull[hand].at > 30)
    {
        s_pull[hand].open = FALSE;
        if (s_pull[hand].dry++ < 5)   /* a player pulling on an empty gun: once more is enough */
        {
            gevrReloadState(hand, &mag, &pending);
            sysLogPrintf(LOG_NOTE, "trigger: hand %d %s: item %d, %d in the magazine, %d spare, state %d next %d, "
                         "hand reload %d (magazine %d, %d unracked), stereo %d, locked %d, menu %d", hand,
                         s_pull[hand].click ? "clicks empty" : "does nothing", item,
                         h->weapon_ammo_in_magazine, get_ammo_in_hands_weapon(hand), h->weapon_action_state,
                         h->weapon_current_animation, gevrManualReloadOn(hand), mag, pending, g_gevrStereo,
                         lvlGetControlsLockedFlag(), g_CurrentPlayer->mpmenuon);
        }
    }
}
#endif

void gunTickGameplay(s32 triggerOn)
{
    struct gun_trigger_state trigger_state;
    enum ITEM_IDS weapon_id_right;
    enum ITEM_IDS weapon_id_left;
    enum GUNHAND hand = GUNLEFT;
    struct rgba_u8 weapon_color;

    trigger_state = g_ZeroTriggerState;

    // Save previous trigger state.
    g_CurrentPlayer->prev_trigger_down = g_CurrentPlayer->trigger_down;

    // Save raw trigger state.
    g_CurrentPlayer->trigger_down = triggerOn;

    if ((g_CurrentPlayer->trigger_down == 0) && (g_CurrentPlayer->prev_trigger_down != 0))
    {
        g_CurrentPlayer->trigger_released = 1;
    }

    // Z button pressed this frame.
    if (g_CurrentPlayer->trigger_down != 0)
    {
        weapon_id_right = getCurrentPlayerWeaponId(GUNRIGHT);
        weapon_id_left = getCurrentPlayerWeaponId(GUNLEFT);

        g_CurrentPlayer->z_trigger_timer += g_ClockTimer;

        // Dual wielding.
        if ((weapon_id_right != ITEM_UNARMED) && (weapon_id_left != ITEM_UNARMED))
        {
            // Both guns prefer to take turns firing in dual wield.
            if ((bondwalkItemCheckBitflags(weapon_id_right, WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE) != 0) && (bondwalkItemCheckBitflags(weapon_id_left, WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE) != 0))
            {
                // Trigger has been held longer than 20 ticks on NTSC (24 on PAL).
                if (g_CurrentPlayer->z_trigger_timer > DUAL_WIELD_TRIGGER_SWAP_TICKS)
                {
                    // 'hand' still has its default value here, which behaves like trigger-on.
                    trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = hand;

                    // If the gun in the other hand is usable or has been held for any amount of time, depress its trigger as well.
                    if (gunCanUseWeapon(1 - g_CurrentPlayer->current_trigger_hand) || g_CurrentPlayer->hands[1 - g_CurrentPlayer->current_trigger_hand].weapon_hold_time)
                    {
                        trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 1;
                    }
                }
                // Z has been held for less than or equal to 20 ticks on NTSC (24 on PAL).
                else
                {
                    if ((g_CurrentPlayer->prev_trigger_down == 0) &&
                        ((gunCanUseWeapon(1 - g_CurrentPlayer->current_trigger_hand) != 0) || (gunCanUseWeapon(g_CurrentPlayer->current_trigger_hand) == 0)))
                    {
                        g_CurrentPlayer->current_trigger_hand = 1 - g_CurrentPlayer->current_trigger_hand;
                    }

                    trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = 1;
                    trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 0;
                }
            }
            /**
             * One gun prefers to take turns firing in dual wield.
             * This doesn't happen much in the vanilla US version with the notable
             * exception of equipping Xenia's RC-P90 and Grenade Launcher in Jungle
            */
            else if ((bondwalkItemCheckBitflags(weapon_id_right, WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE) != 0) || (bondwalkItemCheckBitflags(weapon_id_left, WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE) != 0))
            {
                // Z has been held more than 30 ticks on NTSC (36 for PAL), depress trigger on both guns.
                if (g_CurrentPlayer->z_trigger_timer > DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS)
                {
                    trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = hand;

                    if ((gunCanUseWeapon(1 - g_CurrentPlayer->current_trigger_hand) != 0) || g_CurrentPlayer->hands[1 - g_CurrentPlayer->current_trigger_hand].weapon_hold_time != 0)
                    {
                        trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 1;
                    }
                }
                // Before the hold threshold (30 ticks NTSC or 36 PAL), prefer the hand whose weapon uses alternating dual wield fire.
                else
                {
                    hand = bondwalkItemCheckBitflags(weapon_id_right, WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE) ? GUNRIGHT : GUNLEFT;

                    if (gunCanUseWeapon(hand) != 0 || g_CurrentPlayer->hands[hand].weapon_hold_time != 0)
                    {
                        g_CurrentPlayer->current_trigger_hand = hand;
                    }
                    else
                    {
                        if ((gunCanUseWeapon(1 - hand) != 0) || g_CurrentPlayer->hands[1 - hand].weapon_hold_time != 0)
                        {
                            g_CurrentPlayer->current_trigger_hand = 1 - hand;
                        }
                        else
                        {
                            g_CurrentPlayer->current_trigger_hand = 1 - g_CurrentPlayer->current_trigger_hand;
                        }
                    }

                    trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = 1;
                    trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 0;
                }
            }
            /**
             * Neither weapon uses alternating dual wield fire.
             * Once the hold threshold is exceeded, allow the off-hand to become active too.
             */
            else if (g_CurrentPlayer->z_trigger_timer > DUAL_WIELD_SINGLE_TRIGGER_SWAP_TICKS)
            {
                trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = hand;

                if (gunCanUseWeapon(1 - g_CurrentPlayer->current_trigger_hand) || g_CurrentPlayer->hands[1 - g_CurrentPlayer->current_trigger_hand].weapon_hold_time)
                {
                    trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 1;
                }
            }
            /**
             * Neither weapon uses alternating dual wield fire.
             * On a fresh Z press, switch lead hands if the other hand is usable or the current hand cannot be used.
             * The lead hand continues being the lead hand.
             */
            else
            {
                if ((g_CurrentPlayer->prev_trigger_down == 0) &&
                    ((gunCanUseWeapon(1 - g_CurrentPlayer->current_trigger_hand) != 0) || (gunCanUseWeapon(g_CurrentPlayer->current_trigger_hand) == 0)))
                {
                    g_CurrentPlayer->current_trigger_hand = 1 - g_CurrentPlayer->current_trigger_hand;
                }

                trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = 1;
                trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 0;
            }
        }
        // Not dual wielding.
        else
        {
            if ((getCurrentPlayerWeaponId(g_CurrentPlayer->current_trigger_hand) == ITEM_UNARMED) && (getCurrentPlayerWeaponId(1 - g_CurrentPlayer->current_trigger_hand) != ITEM_UNARMED))
            {
                g_CurrentPlayer->current_trigger_hand = 1 - g_CurrentPlayer->current_trigger_hand;
            }

            trigger_state.triggerOn[g_CurrentPlayer->current_trigger_hand] = 1;
            trigger_state.triggerOn[1 - g_CurrentPlayer->current_trigger_hand] = 0;
        }
    }
    // Z button not pressed. Reset the trigger timer.
    else
    {
        g_CurrentPlayer->z_trigger_timer = 0;
    }

#ifdef GEVR
    /*
     * Issue #15, as Perfect Dark VR (bondgun.c bgunTickGameplay "bypass the
     * alternating behavior, map 1:1"): dual-wielding in stereo, each
     * controller's trigger fires its own gun - the game's single trigger and
     * its turn-taking above only fit one pad aiming both guns at one crosshair.
     */
    if (netIsActive() && !gevrNetOwnsSlot(get_cur_playernum()))
    {
        /* a copy fires as its owner says; a bot (the host) by its own pad, below */
        trigger_state.triggerOn[GUNRIGHT] = netRemoteTrigger(get_cur_playernum(), GUNRIGHT);
        trigger_state.triggerOn[GUNLEFT] = netRemoteTrigger(get_cur_playernum(), GUNLEFT);
    }
    else if (g_gevrStereo && gevrDualWielding())
    {
        trigger_state.triggerOn[GUNRIGHT] = triggerOn && gevrVrTriggerDown[GUNRIGHT];
        trigger_state.triggerOn[GUNLEFT] = triggerOn && gevrVrTriggerDown[GUNLEFT];
    }
    /*
     * Issue #31 (user): the watch laser and the detonator fire only with the
     * gun hand at the watch, as Bond's right hand presses it in their
     * viewmodels (bondview2.c gevrStereoWatchGripUpdate). Kept every tick, not
     * only while the trigger is down: the hand shows the grip whenever a pull
     * would fire.
     */
    {
        extern s32 gevrStereoWatchGripUpdate(s32 held, f32 *cmOut);
        static s32 wasAt = -1;
        s32 held = g_gevrStereo && gevrStereoWatchItem(getCurrentPlayerWeaponId(GUNRIGHT));
        f32 cm = 0.0f;
        s32 at = gevrStereoWatchGripUpdate(held, &cm);

        if (held && at != wasAt)
        {
            sysLogPrintf(LOG_NOTE, "stereo: watch grip %s, hand %.1f cm from the watch", at ? "on" : "off", cm);
        }
        wasAt = held ? at : -1;
        if (held && !at)
        {
            trigger_state.triggerOn[GUNRIGHT] = 0;
        }
    }
    /* issue #35: the off hand's hold on the gun (bondview2.c gevrStereoTwoHandUpdate) */
    {
        extern s32 gevrStereoTwoHandUpdate(void);

        gevrUnarmedModelUpdate();
        if (gevrStereoTwoHandUpdate())
        {
            trigger_state.triggerOn[1 - gevrStereoTwoHandGun()] = 0;
        }
    }
    /* Motion throwing for throwables (grenades, knives, mines) */
    {
        extern void gevrMotionThrowUpdate(void);

        if (!gevrSpectating() && (!netIsActive() || get_cur_playernum() == netGetLocalSlot())) gevrMotionThrowUpdate();
    }
    /* Suppress trigger on non-grenade throwables when gripping */
    for (s32 h = 0; h < 2; h++)
    {
        if (gevrIsMotionThrowGripping(h))
        {
            s32 it = getCurrentPlayerWeaponId(h);
            if (it != ITEM_GRENADE)
            {
                trigger_state.triggerOn[h] = 0;
            }
        }
    }
#endif
#ifdef GEVR
    if (gevrSpectating()) trigger_state.triggerOn[0] = trigger_state.triggerOn[1] = 0;
#endif
    gunTickHandState(0, trigger_state.triggerOn[0]); // Right hand
#ifdef GEVR
    {
        extern int gevrNetSlotIsLocalHuman(int slot);
        if (netIsActive() && !gevrNetSlotIsLocalHuman(get_cur_playernum()) && !g_CurrentPlayer->ptr_hand_weapon_buffer[GUNLEFT]) {
            /* A low-memory copy needs shot timing and its third-person gun, never a 1P model. */
            static s32 next_fire[MAX_PLAYER_COUNT];
            int slot = get_cur_playernum(), item = netRemoteWeapon(slot, GUNLEFT);
            struct hand *left = &g_CurrentPlayer->hands[GUNLEFT];
            left->weapon_firing_status = left->field_87D = 0;
            if (!trigger_state.triggerOn[GUNLEFT] || item == ITEM_UNARMED) next_fire[slot] = 0;
            else if (g_GlobalTimer >= next_fire[slot] && !lvlGetControlsLockedFlag() && !g_CurrentPlayer->bonddead) {
                int rate = bondwalkItemGetAutomaticFiringRate(item);
                next_fire[slot] = g_GlobalTimer + (rate > 0 ? rate : 6);
                left->weapon_firing_status = left->field_87D = 1;
                {
                    extern void gevrModGunActionShot(s32 hand);   /* gun.c: its pack parts' shot (#335) */
                    gevrModGunActionShot(GUNLEFT);
                }
                if (bondwalkItemGetSound(item)) gevrPlaceRemoteGunSound(sndPlaySfx(g_musicSfxBufferPtr, bondwalkItemGetSound(item), NULL), GUNLEFT);
            }
        } else {
            gunTickHandState(1, trigger_state.triggerOn[1]); // Left hand
        }
    }
#else
    gunTickHandState(1, trigger_state.triggerOn[1]); // Left hand
#endif
#ifdef GEVR
    gevrTriggerNote(GUNRIGHT, trigger_state.triggerOn[GUNRIGHT]);
    gevrTriggerNote(GUNLEFT, trigger_state.triggerOn[GUNLEFT]);
    /*
     * #423 Floating arms: another player's hands are drawn by this machine's
     * first-person draw (gevrRemoteHandsRender), with the model this copy loads
     * for each hand. A copy's weapon comes over the network, not through the
     * hand's switch, so nothing asked for its model: the fist it spawned with
     * stayed in the hand whatever it held. Its hand now loads what it holds, as
     * a switch's hidden frames load it (place_item_in_hand_swap_and_make_visible).
     */
    extern int VrRemoteArms;   /* vr_settings: VR player arms, 1 Floating */

    if (netIsActive() && !gevrNetOwnsSlot(get_cur_playernum()) && VrRemoteArms)
    {
        s32 h;

        for (h = 0; h < 2; h++)
        {
            const ITEM_IDS want = get_item_in_hand_or_watch_menu(h);

            if (g_CurrentPlayer->ptr_hand_weapon_buffer[h] != NULL && !g_CurrentPlayer->lock_hand_model[h]
                && want > ITEM_UNARMED && want != g_CurrentPlayer->hand_item[h] && g_CurrentPlayer->field_2A44[h] < 0)
            {
                g_CurrentPlayer->field_2A44[h] = want;
                g_CurrentPlayer->hand_invisible[h] = -3;
            }
        }
    }
#endif
    used_to_load_1st_person_model_on_demand(0);
    used_to_load_1st_person_model_on_demand(1);
    gunTickNoise();

    if (g_CurrentPlayer->resetshadecol)
    {
        set_color_shading_from_tile(getCurrentPlayerProp(), (struct rgba_u8 *) &g_CurrentPlayer->tileColor);
        g_CurrentPlayer->resetshadecol = FALSE;
    }
    else
    {
        set_color_shading_from_tile(getCurrentPlayerProp(), &weapon_color);
        update_color_shading(&g_CurrentPlayer->tileColor, &weapon_color);
    }

    bondinvIncrementHeldTime(getCurrentPlayerWeaponId(GUNRIGHT), getCurrentPlayerWeaponId(GUNLEFT));

    if(1);

    if (g_CurrentPlayer->magnetattracttime >= 0)
    {
        struct hand *hand_right = &g_CurrentPlayer->hands[0];

        g_CurrentPlayer->magnetattracttime += g_ClockTimer;

        if (g_CurrentPlayer->magnetattracttime < WATCH_SOUND_DURATION_TICKS)
        {
            // Start or restart the hum sound if needed
            if (hand_right->audioHandle == NULL
                || sndGetPlayingState((struct ALSoundState *) hand_right->audioHandle) == 0)
            {
                if (lvlGetControlsLockedFlag() == 0)
                {
                    sndPlaySfx(
                        (struct ALBankAlt_s *) g_musicSfxBufferPtr,
                        MAGNETIC_HUM_SFX,
                        (struct ALSoundState *) &hand_right->audioHandle);
                }
            }
        }
        else
        {
            g_CurrentPlayer->magnetattracttime = -1;

            if (hand_right->audioHandle != NULL)
            {
                if (sndGetPlayingState((struct ALSoundState *) hand_right->audioHandle) != 0)
                {
                    sndDeactivate((struct ALSoundState *) hand_right->audioHandle);
                }
            }
        }
    }
}


void gunSetAimType(s32 param_1)
{
  g_CurrentPlayer->aimtype = param_1;
}


void sub_GAME_7F067AB4(coord3d *param_1)
{
  g_CurrentPlayer->hands[GUNRIGHT].field_A38 = sub_GAME_7F05DCB8(GUNRIGHT) + param_1->x;
  g_CurrentPlayer->hands[GUNRIGHT].field_A3C = param_1->y;
  g_CurrentPlayer->hands[GUNRIGHT].field_A40 = param_1->z;

  g_CurrentPlayer->hands[GUNLEFT].field_A38 = sub_GAME_7F05DCB8(GUNLEFT) + param_1->x;
  g_CurrentPlayer->hands[GUNLEFT].field_A3C = param_1->y;
  g_CurrentPlayer->hands[GUNLEFT].field_A40 = param_1->z;

}


#ifdef GEVR
/* chrprop.c chraiCheckUseHeldItems: the hand whose shot is being traced, or -1 */
s32 g_gevrShotHand = -1;
#endif

void gunSetTracerTarget(coord3d* pos)
{
#ifdef GEVR
    /*
     * Issue #15: both hands' tracers end at the one hit point, right for the
     * N64 where both guns fire through the crosshair. In stereo each gun aims
     * down its own barrel, so the other gun's tracer bent toward this shot's
     * hit. Only the hand that fired takes it.
     */
    if (g_gevrShotHand == GUNRIGHT || g_gevrShotHand == GUNLEFT)
    {
        s_gevrTracerSet[g_gevrShotHand] = TRUE;   /* a copy's shot's beam (gevrCopyBeamEnd) */
    }
    else
    {
        s_gevrTracerSet[GUNRIGHT] = s_gevrTracerSet[GUNLEFT] = TRUE;
    }
    if (g_gevrStereo && (g_gevrShotHand == GUNRIGHT || g_gevrShotHand == GUNLEFT))
    {
        g_CurrentPlayer->hands[g_gevrShotHand].item_related.x = pos->x;
        g_CurrentPlayer->hands[g_gevrShotHand].item_related.y = pos->y;
        g_CurrentPlayer->hands[g_gevrShotHand].item_related.z = pos->z;
        return;
    }
#endif
    g_CurrentPlayer->hands[GUNLEFT].item_related.x = g_CurrentPlayer->hands[GUNRIGHT].item_related.x = pos->x;
    g_CurrentPlayer->hands[GUNLEFT].item_related.y = g_CurrentPlayer->hands[GUNRIGHT].item_related.y = pos->y;
    g_CurrentPlayer->hands[GUNLEFT].item_related.z = g_CurrentPlayer->hands[GUNRIGHT].item_related.z = pos->z;
}


void caclulate_gun_crosshair_position_rotation(f32 turn_x, f32 turn_y, f32 guncrossdamp, f32 gunaimdamp)
{
    s32 i;
    f32 screen_width;
    f32 screen_height;
    coord3d coords;

    screen_width = getPlayer_c_screenwidth();
    screen_height = getPlayer_c_screenheight();

#ifdef GEVR
    {
        /*
         * Stereo: aim where the right controller points (Perfect Dark VR
         * bgunSwivel projects the barrel ray to crosspos the same way). The
         * crosshair, the gun's aim point and every shot through
         * bullet_path_from_screen_center follow this screen position.
         */
        extern s32 gevrStereoAimTarget(coord3d *target);

        if (gevrStereoAimTarget(&coords))
        {
            transform3Dto2DCoords(&coords, &g_CurrentPlayer->crosshair_angle);
            g_CurrentPlayer->field_FFC.x = g_CurrentPlayer->crosshair_angle.f[0];
            g_CurrentPlayer->field_FFC.y = g_CurrentPlayer->crosshair_angle.f[1];
            g_CurrentPlayer->crosshair_x_pos = 0.0f;
            g_CurrentPlayer->crosshair_y_pos = 0.0f;
            g_CurrentPlayer->gun_azimuth_angle = 0.0f;
            g_CurrentPlayer->gun_azimuth_turning = 0.0f;
            sub_GAME_7F067AB4(&coords);
            return;
        }
    }
#endif

    if (guncrossdamp != g_CurrentPlayer->guncrossdamp)
    {
        g_CurrentPlayer->crosshair_x_pos = (g_CurrentPlayer->crosshair_x_pos * (1.0f - g_CurrentPlayer->guncrossdamp)) / (1.0f - guncrossdamp);
        g_CurrentPlayer->crosshair_y_pos = (g_CurrentPlayer->crosshair_y_pos * (1.0f - g_CurrentPlayer->guncrossdamp)) / (1.0f - guncrossdamp);
        g_CurrentPlayer->guncrossdamp = guncrossdamp;
    }

    if (gunaimdamp != g_CurrentPlayer->gunaimdamp)
    {
        g_CurrentPlayer->gun_azimuth_angle = (g_CurrentPlayer->gun_azimuth_angle * (1.0f - g_CurrentPlayer->gunaimdamp)) / (1.0f - gunaimdamp);
        g_CurrentPlayer->gun_azimuth_turning = (g_CurrentPlayer->gun_azimuth_turning * (1.0f - g_CurrentPlayer->gunaimdamp)) / (1.0f - gunaimdamp);
        g_CurrentPlayer->gunaimdamp = gunaimdamp;
    }

    for (i = 0; i < g_ClockTimer; i++)
    {
        g_CurrentPlayer->crosshair_x_pos = (g_CurrentPlayer->crosshair_x_pos * guncrossdamp) + turn_x;
        g_CurrentPlayer->crosshair_y_pos = (g_CurrentPlayer->crosshair_y_pos * guncrossdamp) + turn_y;
    }

    g_CurrentPlayer->crosshair_angle.f[0] = (g_CurrentPlayer->crosshair_x_pos * (1.0f - guncrossdamp) * screen_width * 0.5f) + (screen_width * 0.5f);
    g_CurrentPlayer->crosshair_angle.f[1] = (g_CurrentPlayer->crosshair_y_pos * (1.0f - guncrossdamp) * screen_height * 0.5f) + (screen_height * 0.5f);

    if (g_CurrentPlayer->crosshair_angle.f[0] < 3.0f)
    {
        g_CurrentPlayer->crosshair_angle.f[0] = 3.0f;
    }
    else if ((screen_width - 4.0f) < g_CurrentPlayer->crosshair_angle.f[0])
    {
        g_CurrentPlayer->crosshair_angle.f[0] = screen_width - 4.0f;
    }

    if (g_CurrentPlayer->crosshair_angle.f[1] < 3.0f)
    {
        g_CurrentPlayer->crosshair_angle.f[1] = 3.0f;
    }
    else if ((screen_height - 4.0f) < g_CurrentPlayer->crosshair_angle.f[1])
    {
        g_CurrentPlayer->crosshair_angle.f[1] = (screen_height - 4.0f);
    }

    g_CurrentPlayer->crosshair_angle.f[0] += getPlayer_c_screenleft();
    g_CurrentPlayer->crosshair_angle.f[1] += getPlayer_c_screentop();

    for (i = 0; i < g_ClockTimer; i++)
    {
        g_CurrentPlayer->gun_azimuth_angle = (g_CurrentPlayer->gun_azimuth_angle * gunaimdamp) + turn_x;
        g_CurrentPlayer->gun_azimuth_turning = (g_CurrentPlayer->gun_azimuth_turning * gunaimdamp) + turn_y;
    }

    g_CurrentPlayer->field_FFC.x = (g_CurrentPlayer->gun_azimuth_angle * (1.0f - gunaimdamp) * screen_width * 0.5f) + (screen_width * 0.5f);
    g_CurrentPlayer->field_FFC.y = (g_CurrentPlayer->gun_azimuth_turning * (1.0f - gunaimdamp) * screen_height * 0.5f) + (screen_height * 0.5f);

    g_CurrentPlayer->field_FFC.x += getPlayer_c_screenleft();
    g_CurrentPlayer->field_FFC.y += getPlayer_c_screentop();

    transformAndNormalizeByLength2Dto3D(&g_CurrentPlayer->field_FFC, &coords, 1000.0f);
    sub_GAME_7F067AB4(&coords);
}


void sub_GAME_7F067F58(f32 turn_x, f32 turn_y, f32 max_aim_lock_speed)
{
    f32 aim_lock_speed;

#if defined(VERSION_US) || defined(VERSION_JP)
    aim_lock_speed = get_ptr_item_statistics(getCurrentPlayerWeaponId(GUNRIGHT))->AimLockSpeed;
#elif defined(VERSION_EU)
    aim_lock_speed = get_ptr_item_statistics(getCurrentPlayerWeaponId(GUNRIGHT))->CrosshairSpeed;
#endif

    if (aim_lock_speed < max_aim_lock_speed)
    {
        aim_lock_speed = max_aim_lock_speed;
    }

    caclulate_gun_crosshair_position_rotation(turn_x, turn_y, max_aim_lock_speed, aim_lock_speed);
}


void sub_GAME_7F067FBC(f32 turn_x, f32 turn_y)
{
    WeaponStats * item_stats;
    f32 guncrossdamp;
    f32 gunaimdamp;

    item_stats = get_ptr_item_statistics(getCurrentPlayerWeaponId(GUNRIGHT));

#if defined(VERSION_US)
    guncrossdamp = item_stats->CrosshairSpeed;
    gunaimdamp = item_stats->AimLockSpeed;
#elif defined(VERSION_EU)
    guncrossdamp = 0.7651f;
    gunaimdamp = item_stats->CrosshairSpeed;
#elif defined(VERSION_JP)
    guncrossdamp = 0.8f;
    gunaimdamp = item_stats->AimLockSpeed;
#endif

    caclulate_gun_crosshair_position_rotation(turn_x, turn_y, guncrossdamp, gunaimdamp);
}


/*
* Address: 0x7f068008
*/
void get_bullet_angle(f32* horizontal_angle, f32* vertical_angle) {
	*horizontal_angle = g_CurrentPlayer->crosshair_angle.f[0];
	*vertical_angle = g_CurrentPlayer->crosshair_angle.f[1];
}


void sub_GAME_7F06802C(void)
{
    coord3d coord;
    f32 tmp;

    tmp = getPlayer_c_screenleft() + (getPlayer_c_screenwidth() * 0.5f);
    g_CurrentPlayer->crosshair_angle.x = tmp;
    g_CurrentPlayer->field_FFC.x = tmp;

    tmp = getPlayer_c_screentop() + (getPlayer_c_screenheight() * 0.5f);
    g_CurrentPlayer->crosshair_angle.y = tmp;
    g_CurrentPlayer->field_FFC.y = tmp;

    transformAndNormalizeByLength2Dto3D((coord2d *) &g_CurrentPlayer->field_FFC, &coord, 1000.0f);
    sub_GAME_7F067AB4(&coord);
}


void sub_GAME_7F0680D4(coord3d * coord)
{
    coord3d tmp;

    g_CurrentPlayer->field_1010.x = coord->x;
    g_CurrentPlayer->field_1010.y = coord->y;
    g_CurrentPlayer->field_1010.z = coord->z;
    matrix_4x4_set_rotation_around_xyz(coord->f, &g_CurrentPlayer->field_101C);

    tmp.x = g_CurrentPlayer->field_101C.m[2][0] * 1000.0f;
    tmp.y = g_CurrentPlayer->field_101C.m[2][1] * 1000.0f;
    tmp.z = g_CurrentPlayer->field_101C.m[2][2] * 1000.0f;
    transform3Dto2DCoords(&tmp, (coord3d* ) &g_CurrentPlayer->crosshair_angle);

    g_CurrentPlayer->field_FFC.x = g_CurrentPlayer->crosshair_angle.x;
    g_CurrentPlayer->field_FFC.y = g_CurrentPlayer->crosshair_angle.y;

    sub_GAME_7F067AB4(&tmp);
}

extern const f32 g_GunScreenAspectRatio;


/**
 * Address 0x7F068190.
*/
#if !defined(VERSION_US)
void sub_GAME_7F068190(coord3d *zeropos, coord3d *vec)
{
    zeropos->x = 0.0f;
    zeropos->y = 0.0f;
    zeropos->z = 0.0f;

    transformAndNormalizeByLength2Dto3D(&g_CurrentPlayer->crosshair_angle, vec, 1.0f);
}


/*
* Address: 0x7f0681cc
* This function computes the angle the player's bullets are fired at
*/
void bullet_path_from_screen_center(coord3d* arg0, coord3d* result, enum GUNHAND arg2)
{
    coord2d crosspos;
    s32 unused;
    f32 inaccuracy;
    f32 scaledspread;
    f32 randfactor;

    inaccuracy = get_ptr_item_statistics(getCurrentPlayerWeaponId(arg2))->Inaccuracy;
    if ((bondwalkItemCheckBitflags(get_item_in_hand_or_watch_menu(arg2), WEAPONSTATBITFLAG_FIRST_SHOT_ACCURACY) != 0) && (g_CurrentPlayer->hands[arg2].volley == 1))
    {
        // Single shots are four times more accurate
        inaccuracy *= 0.25f;
    }

    scaledspread = (120.0f * inaccuracy) / viGetFovY();

    randfactor = (RANDOMFRAC() - 0.5f) * RANDOMFRAC();
    crosspos.x = g_CurrentPlayer->crosshair_angle.f[0] + randfactor * scaledspread * getPlayer_c_screenwidth() * g_GunScreenAspectRatio
        / (getPlayer_c_perspaspect() * 320.0f);

    randfactor = (RANDOMFRAC() - 0.5f) * RANDOMFRAC();
    crosspos.y =  g_CurrentPlayer->crosshair_angle.f[1] + randfactor * scaledspread * getPlayer_c_screenheight()
        / (PAL ? (f32)(SCREEN_HEIGHT_272) : (f32)(SCREEN_HEIGHT_240));

#ifdef GEVR
    {
        extern s32 gevrStereoShotFromEye(s32 handnum, coord2d *spreadpos, coord3d *origin, coord3d *dir);

        /* the shot leaves at the eye's depth along the barrel (bondview2.c) */
        if (gevrStereoShotFromEye(arg2, &crosspos, arg0, result))
        {
            return;
        }
    }
#endif

    arg0->x = 0.0f;
    arg0->y = 0.0f;
    arg0->z = 0.0f;

    // Result is a normalized vector describing the path the bullet will follow
    // Can be used to compute x,y,z displacement off the center of the screen if done for a projectile
    transformAndNormalizeByLength2Dto3D(&crosspos, result, 1.0f);
}


/*
* Address: 0x7f068420
*/
CasingRecord* casingCreate(ModelFileHeader* header, Mtxf* mtx)
{
    CasingRecord* entry = g_Casings;
    CasingRecord* end = g_Casings + ARRAYCOUNT(g_Casings);

    while (entry < end && entry->header != NULL)
    {
        entry++;
    }

#ifdef GEVR
    if (entry >= end)
    {
        static u32 fullcount;

        if ((fullcount++ % 100) == 0)
        {
            sysLogPrintf(LOG_NOTE, "casings: all %d slots in use (%u refused)", (s32) ARRAYCOUNT(g_Casings), fullcount);
        }
    }
#endif
    if (entry < end)
    {
        entry->header = header;

        entry->pos.x = mtx->m[3][0];
        entry->pos.y = mtx->m[3][1];
        entry->pos.z = mtx->m[3][2];
#if VERSION_EU
        matrix_7f05842c_eu(mtx, entry->rot_mtx);
#else
        entry->rot_mtx.m[0][0] = mtx->m[0][0];
        entry->rot_mtx.m[0][1] = mtx->m[0][1];
        entry->rot_mtx.m[0][2] = mtx->m[0][2];
        entry->rot_mtx.m[0][3] = 0.0f;

        entry->rot_mtx.m[1][0] = mtx->m[1][0];
        entry->rot_mtx.m[1][1] = mtx->m[1][1];
        entry->rot_mtx.m[1][2] = mtx->m[1][2];
        entry->rot_mtx.m[1][3] = 0.0f;

        entry->rot_mtx.m[2][0] = mtx->m[2][0];
        entry->rot_mtx.m[2][1] = mtx->m[2][1];
        entry->rot_mtx.m[2][2] = mtx->m[2][2];
        entry->rot_mtx.m[2][3] = 0.0f;

        entry->rot_mtx.m[3][0] = 0.0f;
        entry->rot_mtx.m[3][1] = 0.0f;
        entry->rot_mtx.m[3][2] = 0.0f;
        entry->rot_mtx.m[3][3] = 1.0f;
#endif
        return entry;
    }

    return NULL;
}
#endif


#if VERSION_EU
#define THROWMTX_OFFSET      0xAD0
#define THROWPOS_OFFSET      0xB00
#define THROWPOS_PREV_OFFSET 0xB40
#else
#define THROWMTX_OFFSET      0xAD8
#define THROWPOS_OFFSET      0xB08
#define THROWPOS_PREV_OFFSET 0xB48
#endif
 
#ifdef GEVR
/*
 * D115 in the reference port. These were raw byte offsets into struct
 * player - handnum * sizeof(struct hand) plus a hardcoded intra-hand
 * offset - and both the stride and the offset are N64-sized. struct player
 * and struct hand are much larger here, so the raw arithmetic lands inside
 * the inline gait Model and bondhead matrix region, and
 * matrix_4x4_copy(THROWMTX, ..) scribbles 64 bytes of live state on every
 * shot. The offsets are exactly these fields, so name them.
 */
/*
 * Casings belong to the viewmodel: their spawn offset, model size and
 * ejection speed are tuned to the flat game's gun, drawn big about 1.7 m
 * out. Stereo draws the gun at real size (its matrix rows carry the
 * viewmodel scale, s_gevrThrowScale), so casings take that scale back on:
 * through the plain world rotation of HANDOFF 67 a rifle case left at 5 m/s
 * and rose past the player's face. Gravity stays as it is (real, 10 m/s^2).
 */
static Mtxf *gevrCasingThrowMtx(s32 handnum)
{
    static Mtxf m;
    s32 r, c;

    matrix_4x4_copy(&g_CurrentPlayer->hands[handnum].throw_item_pos_related, &m);
    for (r = 0; r < 3; r++)
    {
        for (c = 0; c < 3; c++)
        {
            m.m[r][c] *= s_gevrThrowScale[handnum];
        }
    }
    return &m;
}
#define THROWMTX     (gevrCasingThrowMtx(handnum))
#define THROWPOS(k)  (g_CurrentPlayer->hands[handnum].throw_item_pos_related.m[3][k])
#define THROWPREV(k) (g_CurrentPlayer->hands[handnum].throw_item_pos_related_prev.m[3][k])
#else
#define THROWMTX     ((Mtxf *) ((u8 *) g_CurrentPlayer + handoffset + THROWMTX_OFFSET))
#define THROWPOS(k)  (((f32 *) ((u8 *) g_CurrentPlayer + handoffset + THROWPOS_OFFSET))[k])
#define THROWPREV(k) (((f32 *) ((u8 *) g_CurrentPlayer + handoffset + THROWPOS_PREV_OFFSET))[k])
#endif
 
extern const f32 g_CasingSwitchScale;
extern const f32 g_PistolCasingHorizontalSpeed;
extern const f32 g_PistolCasingRotationScaleX;
extern const f32 g_PistolCasingRotationOffsetX;
extern const f32 g_PistolCasingRotationScaleY;
extern const f32 g_PistolCasingRotationOffsetY;
extern const f32 g_PistolCasingRotationScaleZ;
extern const f32 g_PistolCasingRotationOffsetZ;
extern const f32 g_PistolCasingRandomDivisor;
extern const f32 g_PistolCasingGravity;
extern const f32 g_RifleCasingHorizontalSpeed;
extern const f32 g_RifleCasingVerticalSpeed;
extern const f32 g_RifleCasingRotationScaleX;
extern const f32 g_RifleCasingRotationOffsetX;
extern const f32 g_RifleCasingRotationScaleY;
extern const f32 g_RifleCasingRotationOffsetY;
extern const f32 g_RifleCasingRotationScaleZ;
extern const f32 g_RifleCasingRotationOffsetZ;
extern const f32 g_RifleCasingRandomDivisor;
extern const f32 g_RifleCasingGravity;
 
 
/**
 * Address: 7F068508
 * 
 * Ejects a spent cartridge casing from the gun in the given hand.
 */
#if defined(VERSION_EU)
void sub_GAME_7F068508(GUNHAND handnum, f32 floor_y_pos)
{
    CasingRecord *casing;
    Mtxf mtx;
    ITEM_IDS weaponid;
    coord3d *switchdata;
    ModelFileHeader *cartridge_header;
    coord3d switchpos;
    ModelNode *switch0;
    coord3d rot;
#if VERSION_EU
    Mtxf rotmtx;
#endif
    f32 rand;
    s32 new_var; /* dead but declared on EU â€” still reserves its frame slot */
    f32 frac;
#if VERSION_EU
    s32 randlimit;
#endif
    f32 oldvely;
    f32 newvely;
#ifndef VERSION_EU
    s32 randlimit;
#endif
    s32 handoffset;
    u32 randval;
#if VERSION_EU
    s32 pad[2];
#endif
 
    weaponid = getCurrentPlayerWeaponId(handnum);
#ifdef GEVR
    /* the pistol branch sets vel.z = frac * 0.0f before frac is assigned:
     * stack garbage that is NaN or Inf made the whole casing NaN, and a NaN
     * casing never falls below its floor, so it held its slot for good */
    frac = 0.0f;
#endif
    cartridge_header = get_ptr_item_statistics(weaponid)->ptr_cartridge_struct;
 
    // Do not create ejected casings in multiplayer.
    if ((cartridge_header == NULL) || (getPlayerCount() >= 2))
    {
        return;
    }
 
    handoffset = handnum * sizeof(struct hand);
    switch0 = g_CurrentPlayer->copy_of_body_obj_header[handnum].Switches[0];
 
    if (switch0 != NULL)
    {
        switchdata = (coord3d *) switch0->Data;
 
        switchpos.x = switchdata->x * g_CasingSwitchScale;
        switchpos.y = switchdata->y * g_CasingSwitchScale;
        switchpos.z = switchdata->z * g_CasingSwitchScale;
 
        matrix_4x4_set_identity_and_position(&switchpos, &mtx);
        matrix_4x4_multiply_in_place(THROWMTX, &mtx);
    }
    else
    {
        matrix_4x4_copy(THROWMTX, &mtx);
    }
 
    casing = casingCreate(cartridge_header, &mtx);
 
    if (casing == NULL)
    {
        return;
    }
 
    rot = *((coord3d *) (&D_80035EA4));
    casing->floor_y_pos = floor_y_pos;
 
    if (((((weaponid == ITEM_WPPK) || (weaponid == ITEM_WPPKSIL)) || (weaponid == ITEM_TT33)) || (weaponid == ITEM_SILVERWPPK)) || (weaponid == ITEM_GOLDWPPK))
    {
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        newvely = 0.0625f;
        casing->vel.x = -(((rand * g_PistolCasingHorizontalSpeed) * newvely) + g_PistolCasingHorizontalSpeed);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.y = ((rand * 2.5f) * 0.0625f) + 2.5f;
        casing->vel.z = frac * 0.0f;
 
        mtx4RotateVecInPlace(THROWMTX, &casing->vel);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.x = (((rand + rand) * g_PistolCasingRotationScaleX) * newvely) - g_PistolCasingRotationOffsetX;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.y = (((rand + rand) * g_PistolCasingRotationScaleY) * newvely) - g_PistolCasingRotationOffsetY;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.z = (((rand + rand) * g_PistolCasingRotationScaleZ) * newvely) - g_PistolCasingRotationOffsetZ;
 
#if VERSION_EU
        matrix_4x4_set_rotation_around_xyz(&rot, &rotmtx);
        matrix_7f05842c_eu(&rotmtx, casing->rot_velocity_mtx);
        if (handoffset);
#else
        matrix_4x4_set_rotation_around_xyz(&rot, &casing->rot_velocity_mtx);
#endif
 
#if VERSION_EU
        randlimit = ((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10;
        randlimit = randlimit + 0x158679;
        randval = randomGetNext();
        oldvely = casing->vel.y;
        frac = ((f32) ((u32) (randval % randlimit))) / g_PistolCasingRandomDivisor;
#else
        randlimit = (((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10) + 0x158679;
        new_var = randlimit;
        randval = randomGetNext();
        oldvely = casing->vel.y;
        frac = ((f32) ((u32) (randval % new_var))) / g_PistolCasingRandomDivisor;
#endif
        newvely = oldvely - (frac * g_PistolCasingGravity);
 
        casing->vel.y = newvely;
        casing->pos.y += (frac * (oldvely + newvely)) * 0.5f;
        casing->pos.x += frac * casing->vel.x;
        casing->pos.z += frac * casing->vel.z;
 
        // Keep the 0 + 1 for matching.
        if (g_ClockTimer >= (0 + 1))
        {
            casing->vel.x += (THROWPOS(0) - THROWPREV(0)) / g_GlobalTimerDelta;
            casing->vel.y += (THROWPOS(1) - THROWPREV(1)) / g_GlobalTimerDelta;
            casing->vel.z += (THROWPOS(2) - THROWPREV(2)) / g_GlobalTimerDelta;
        }
    }
    else
    {
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.x = -(((rand * g_RifleCasingHorizontalSpeed) * 0.125f) + g_RifleCasingHorizontalSpeed);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.y = ((rand * g_RifleCasingVerticalSpeed) * 0.125f) + g_RifleCasingVerticalSpeed;
        casing->vel.z = 0.0f;
 
        mtx4RotateVecInPlace(THROWMTX, &casing->vel);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.x = (((rand + rand) * g_RifleCasingRotationScaleX) * 0.0625f) - g_RifleCasingRotationOffsetX;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.y = (((rand + rand) * g_RifleCasingRotationScaleY) * 0.0625f) - g_RifleCasingRotationOffsetY;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.z = (((rand + rand) * g_RifleCasingRotationScaleZ) * 0.0625f) - g_RifleCasingRotationOffsetZ;
 
#if VERSION_EU
        matrix_4x4_set_rotation_around_xyz(&rot, &rotmtx);
        matrix_7f05842c_eu(&rotmtx, casing->rot_velocity_mtx);
        if (handoffset);
#else
        matrix_4x4_set_rotation_around_xyz(&rot, &casing->rot_velocity_mtx);
#endif
        randval = ((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10;
#if VERSION_EU
        randval = randval + 0x158679;
        randlimit = randomGetNext();
        oldvely = (&casing->vel)->y;
        frac = ((f32) ((u32) (randlimit % randval))) / g_RifleCasingRandomDivisor;
#else
        randlimit = randval + 0x158679;
        randval = randomGetNext();
        oldvely = (&casing->vel)->y;
        frac = ((f32) ((u32) (randval % randlimit))) / g_RifleCasingRandomDivisor;
#endif
        newvely = (casing->vel.y = oldvely - (frac * g_RifleCasingGravity));
 
        casing->pos.y += (frac * (oldvely + newvely)) * 0.5f;
        casing->pos.x += frac * casing->vel.x;
        casing->pos.z += frac * casing->vel.z;
 
        if (g_ClockTimer > 0)
        {
            casing->vel.x += (THROWPOS(0) - THROWPREV(0)) / g_GlobalTimerDelta;
            casing->vel.y += (THROWPOS(1) - THROWPREV(1)) / g_GlobalTimerDelta;
            casing->vel.z += (THROWPOS(2) - THROWPREV(2)) / g_GlobalTimerDelta;
        }
    }

    if (handoffset);
}
#endif



/* ===== merged from gun2.c ===== */

#if VERSION_EU
extern const f32 g_GunSightAspectRatio;
#endif
extern ALSoundState *g_CasingSfxState;
extern u32 g_DefaultCasingModelRenderData[];

#define AMMO_RELATED_MAX 30
extern AmmoStats ammo_related[AMMO_RELATED_MAX];
extern const char g_GunHudIntegerFormat[];
extern const char aSD[];
extern const char g_GunDeathCountFormat[];
extern const char aSD_0[];


#if defined(VERSION_US)
/**
 * Address 0x7F068190.
*/
void sub_GAME_7F068190(coord3d *zeropos, coord3d *vec)
{
    zeropos->x = 0.0f;
    zeropos->y = 0.0f;
    zeropos->z = 0.0f;

    transformAndNormalizeByLength2Dto3D(&g_CurrentPlayer->crosshair_angle, vec, 1.0f);
}


/*
* Address: 0x7f0681cc
* This function computes the angle the player's bullets are fired at
*/
void bullet_path_from_screen_center(coord3d* arg0, coord3d* result, enum GUNHAND arg2)
{
    coord2d crosspos;
    s32 unused;
    f32 inaccuracy;
    f32 scaledspread;
    f32 randfactor;

    inaccuracy = get_ptr_item_statistics(getCurrentPlayerWeaponId(arg2))->Inaccuracy;
    if ((bondwalkItemCheckBitflags(get_item_in_hand_or_watch_menu(arg2), WEAPONSTATBITFLAG_FIRST_SHOT_ACCURACY) != 0) && (g_CurrentPlayer->hands[arg2].volley == 1))
    {
        // Single shots are four times more accurate
        inaccuracy *= 0.25f;
    }

    scaledspread = (120.0f * inaccuracy) / viGetFovY();

    randfactor = (RANDOMFRAC() - 0.5f) * RANDOMFRAC();
    crosspos.x = g_CurrentPlayer->crosshair_angle.f[0] + randfactor * scaledspread * getPlayer_c_screenwidth() * g_GunScreenAspectRatio
        / (getPlayer_c_perspaspect() * 320.0f);

    randfactor = (RANDOMFRAC() - 0.5f) * RANDOMFRAC();
    crosspos.y =  g_CurrentPlayer->crosshair_angle.f[1] + randfactor * scaledspread * getPlayer_c_screenheight()
        / (PAL ? (f32)(SCREEN_HEIGHT_272) : (f32)(SCREEN_HEIGHT_240));

#ifdef GEVR
    {
        extern s32 gevrStereoShotFromEye(s32 handnum, coord2d *spreadpos, coord3d *origin, coord3d *dir);

        /* the shot leaves at the eye's depth along the barrel (bondview2.c) */
        if (gevrStereoShotFromEye(arg2, &crosspos, arg0, result))
        {
            return;
        }
    }
#endif

    arg0->x = 0.0f;
    arg0->y = 0.0f;
    arg0->z = 0.0f;

    // Result is a normalized vector describing the path the bullet will follow
    // Can be used to compute x,y,z displacement off the center of the screen if done for a projectile
    transformAndNormalizeByLength2Dto3D(&crosspos, result, 1.0f);
}


/*
* Address: 0x7f068420
*/
CasingRecord* casingCreate(ModelFileHeader* header, Mtxf* mtx)
{
    CasingRecord* entry = g_Casings;
    CasingRecord* end = g_Casings + ARRAYCOUNT(g_Casings);

    while (entry < end && entry->header != NULL)
    {
        entry++;
    }

#ifdef GEVR
    if (entry >= end)
    {
        static u32 fullcount;

        if ((fullcount++ % 100) == 0)
        {
            sysLogPrintf(LOG_NOTE, "casings: all %d slots in use (%u refused)", (s32) ARRAYCOUNT(g_Casings), fullcount);
        }
    }
#endif
    if (entry < end)
    {
        entry->header = header;

        entry->pos.x = mtx->m[3][0];
        entry->pos.y = mtx->m[3][1];
        entry->pos.z = mtx->m[3][2];
#if VERSION_EU
        matrix_7f05842c_eu(mtx, entry->rot_mtx);
#else
        entry->rot_mtx.m[0][0] = mtx->m[0][0];
        entry->rot_mtx.m[0][1] = mtx->m[0][1];
        entry->rot_mtx.m[0][2] = mtx->m[0][2];
        entry->rot_mtx.m[0][3] = 0.0f;

        entry->rot_mtx.m[1][0] = mtx->m[1][0];
        entry->rot_mtx.m[1][1] = mtx->m[1][1];
        entry->rot_mtx.m[1][2] = mtx->m[1][2];
        entry->rot_mtx.m[1][3] = 0.0f;

        entry->rot_mtx.m[2][0] = mtx->m[2][0];
        entry->rot_mtx.m[2][1] = mtx->m[2][1];
        entry->rot_mtx.m[2][2] = mtx->m[2][2];
        entry->rot_mtx.m[2][3] = 0.0f;

        entry->rot_mtx.m[3][0] = 0.0f;
        entry->rot_mtx.m[3][1] = 0.0f;
        entry->rot_mtx.m[3][2] = 0.0f;
        entry->rot_mtx.m[3][3] = 1.0f;
#endif
        return entry;
    }

    return NULL;
}
#endif


#if VERSION_EU
#else
#endif
 
 
 
 
/**
 * Address: 7F068508
 * 
 * Ejects a spent cartridge casing from the gun in the given hand.
 */
#if !defined(VERSION_EU)
void sub_GAME_7F068508(GUNHAND handnum, f32 floor_y_pos)
{
    CasingRecord *casing;
    Mtxf mtx;
    ITEM_IDS weaponid;
    coord3d *switchdata;
    ModelFileHeader *cartridge_header;
    coord3d switchpos;
    ModelNode *switch0;
    coord3d rot;
#if VERSION_EU
    Mtxf rotmtx;
#endif
    f32 rand;
    s32 new_var; /* dead but declared on EU â€” still reserves its frame slot */
    f32 frac;
#if VERSION_EU
    s32 randlimit;
#endif
    f32 oldvely;
    f32 newvely;
#ifndef VERSION_EU
    s32 randlimit;
#endif
    s32 handoffset;
    u32 randval;
#if VERSION_EU
    s32 pad[2];
#endif
 
    weaponid = getCurrentPlayerWeaponId(handnum);
#ifdef GEVR
    /* the pistol branch sets vel.z = frac * 0.0f before frac is assigned:
     * stack garbage that is NaN or Inf made the whole casing NaN, and a NaN
     * casing never falls below its floor, so it held its slot for good */
    frac = 0.0f;
#endif
    cartridge_header = get_ptr_item_statistics(weaponid)->ptr_cartridge_struct;
 
    // Do not create ejected casings in multiplayer.
    if ((cartridge_header == NULL) || (getPlayerCount() >= 2))
    {
        return;
    }
 
    handoffset = handnum * sizeof(struct hand);
    switch0 = g_CurrentPlayer->copy_of_body_obj_header[handnum].Switches[0];
 
    if (switch0 != NULL)
    {
        switchdata = (coord3d *) switch0->Data;
 
        switchpos.x = switchdata->x * g_CasingSwitchScale;
        switchpos.y = switchdata->y * g_CasingSwitchScale;
        switchpos.z = switchdata->z * g_CasingSwitchScale;
 
        matrix_4x4_set_identity_and_position(&switchpos, &mtx);
        matrix_4x4_multiply_in_place(THROWMTX, &mtx);
    }
    else
    {
        matrix_4x4_copy(THROWMTX, &mtx);
    }
 
    casing = casingCreate(cartridge_header, &mtx);
 
    if (casing == NULL)
    {
        return;
    }
 
    rot = *((coord3d *) (&D_80035EA4));
    casing->floor_y_pos = floor_y_pos;
 
    if (((((weaponid == ITEM_WPPK) || (weaponid == ITEM_WPPKSIL)) || (weaponid == ITEM_TT33)) || (weaponid == ITEM_SILVERWPPK)) || (weaponid == ITEM_GOLDWPPK))
    {
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        newvely = 0.0625f;
        casing->vel.x = -(((rand * g_PistolCasingHorizontalSpeed) * newvely) + g_PistolCasingHorizontalSpeed);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.y = ((rand * 2.5f) * 0.0625f) + 2.5f;
        casing->vel.z = frac * 0.0f;
 
        mtx4RotateVecInPlace(THROWMTX, &casing->vel);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.x = (((rand + rand) * g_PistolCasingRotationScaleX) * newvely) - g_PistolCasingRotationOffsetX;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.y = (((rand + rand) * g_PistolCasingRotationScaleY) * newvely) - g_PistolCasingRotationOffsetY;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.z = (((rand + rand) * g_PistolCasingRotationScaleZ) * newvely) - g_PistolCasingRotationOffsetZ;
 
#if VERSION_EU
        matrix_4x4_set_rotation_around_xyz(&rot, &rotmtx);
        matrix_7f05842c_eu(&rotmtx, casing->rot_velocity_mtx);
        if (handoffset);
#else
        matrix_4x4_set_rotation_around_xyz(&rot, &casing->rot_velocity_mtx);
#endif
 
#if VERSION_EU
        randlimit = ((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10;
        randlimit = randlimit + 0x158679;
        randval = randomGetNext();
        oldvely = casing->vel.y;
        frac = ((f32) ((u32) (randval % randlimit))) / g_PistolCasingRandomDivisor;
#else
        randlimit = (((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10) + 0x158679;
        new_var = randlimit;
        randval = randomGetNext();
        oldvely = casing->vel.y;
        frac = ((f32) ((u32) (randval % new_var))) / g_PistolCasingRandomDivisor;
#endif
        newvely = oldvely - (frac * g_PistolCasingGravity);
 
        casing->vel.y = newvely;
        casing->pos.y += (frac * (oldvely + newvely)) * 0.5f;
        casing->pos.x += frac * casing->vel.x;
        casing->pos.z += frac * casing->vel.z;
 
        // Keep the 0 + 1 for matching.
        if (g_ClockTimer >= (0 + 1))
        {
            casing->vel.x += (THROWPOS(0) - THROWPREV(0)) / g_GlobalTimerDelta;
            casing->vel.y += (THROWPOS(1) - THROWPREV(1)) / g_GlobalTimerDelta;
            casing->vel.z += (THROWPOS(2) - THROWPREV(2)) / g_GlobalTimerDelta;
        }
    }
    else
    {
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.x = -(((rand * g_RifleCasingHorizontalSpeed) * 0.125f) + g_RifleCasingHorizontalSpeed);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        casing->vel.y = ((rand * g_RifleCasingVerticalSpeed) * 0.125f) + g_RifleCasingVerticalSpeed;
        casing->vel.z = 0.0f;
 
        mtx4RotateVecInPlace(THROWMTX, &casing->vel);
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.x = (((rand + rand) * g_RifleCasingRotationScaleX) * 0.0625f) - g_RifleCasingRotationOffsetX;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.y = (((rand + rand) * g_RifleCasingRotationScaleY) * 0.0625f) - g_RifleCasingRotationOffsetY;
 
        rand = ((f32) ((u32) randomGetNext())) * 2.3283064e-10f;
        rot.z = (((rand + rand) * g_RifleCasingRotationScaleZ) * 0.0625f) - g_RifleCasingRotationOffsetZ;
 
#if VERSION_EU
        matrix_4x4_set_rotation_around_xyz(&rot, &rotmtx);
        matrix_7f05842c_eu(&rotmtx, casing->rot_velocity_mtx);
        if (handoffset);
#else
        matrix_4x4_set_rotation_around_xyz(&rot, &casing->rot_velocity_mtx);
#endif
        randval = ((s32) ((randomGetNext() >> 24) * 0x158679)) >> 10;
#if VERSION_EU
        randval = randval + 0x158679;
        randlimit = randomGetNext();
        oldvely = (&casing->vel)->y;
        frac = ((f32) ((u32) (randlimit % randval))) / g_RifleCasingRandomDivisor;
#else
        randlimit = randval + 0x158679;
        randval = randomGetNext();
        oldvely = (&casing->vel)->y;
        frac = ((f32) ((u32) (randval % randlimit))) / g_RifleCasingRandomDivisor;
#endif
        newvely = (casing->vel.y = oldvely - (frac * g_RifleCasingGravity));
 
        casing->pos.y += (frac * (oldvely + newvely)) * 0.5f;
        casing->pos.x += frac * casing->vel.x;
        casing->pos.z += frac * casing->vel.z;
 
        if (g_ClockTimer > 0)
        {
            casing->vel.x += (THROWPOS(0) - THROWPREV(0)) / g_GlobalTimerDelta;
            casing->vel.y += (THROWPOS(1) - THROWPREV(1)) / g_GlobalTimerDelta;
            casing->vel.z += (THROWPOS(2) - THROWPREV(2)) / g_GlobalTimerDelta;
        }
    }

    if (handoffset);
}
#endif


extern const f32 g_CasingGravity;
extern const f32 g_CasingModelScale;
extern const f32 g_CasingMinMatrixTranslation;
extern const f32 g_CasingMaxMatrixTranslation;

void update_bullet_casing(CasingRecord* casing)
{
    f32 new_val_y;
    f32 delta;
    s32 i;
    struct player* current_player;

    delta = g_GlobalTimerDelta;
    new_val_y = casing->vel.y - (delta * g_CasingGravity);

    casing->pos.y += delta * 0.5f * (casing->vel.y + new_val_y);

#ifdef GEVR
    /* a casing whose position went bad would never pass the floor test and
     * would hold its slot for good: 20 of them and no gun ejects again */
    if (!(casing->pos.x == casing->pos.x) || !(casing->pos.y == casing->pos.y) || !(casing->pos.z == casing->pos.z)
        || casing->pos.y > casing->floor_y_pos + 100000.0f)
    {
        sysLogPrintf(LOG_WARNING, "casings: dropping one at %.1f %.1f %.1f (floor %.1f)",
                     casing->pos.x, casing->pos.y, casing->pos.z, casing->floor_y_pos);
        casing->header = NULL;
        return;
    }
#endif
    if (casing->pos.y < casing->floor_y_pos)
    {
#if defined(BUGFIX_R1)
        if (g_CasingSfxState == 0 && (g_ClockTimer > 0))
#else
        if (g_CasingSfxState == 0)
#endif
        {
            if ((g_CurrentPlayer->hands[0].weapon_action_state != GUN_ANIM_STATE_FIRE) && (g_CurrentPlayer->hands[1].weapon_action_state != GUN_ANIM_STATE_FIRE))
            {
                // Play bullet casing rolling on floor sound
                sndPlaySfx((struct ALBankAlt_s* ) g_musicSfxBufferPtr, CART_SPENT_SFX, (ALSoundState* ) &g_CasingSfxState);
            }
        }

        // This casing is removed and not updated anymore
        casing->header = NULL;
        return;
    }

    casing->vel.y = new_val_y;
    casing->pos.x += delta * casing->vel.x;
    casing->pos.z += delta * casing->vel.z;

    for (i = 0; i < g_ClockTimer; i++)
    {
#if defined(VERSION_US) || defined(VERSION_JP)
        matrix_4x4_multiply_homogeneous_in_place(&casing->rot_velocity_mtx, &casing->rot_mtx);
#else
        matrix_4x4_multiply_homogeneous_in_place_eu(casing->rot_velocity_mtx, casing->rot_mtx);
#endif
    }
}


void update_bullet_casings(void)
{
    CasingRecord* end = g_Casings + ARRAYCOUNT(g_Casings);
    CasingRecord* entry = g_Casings;

    while (entry < end)
    {
        if (entry->header)
        {
            update_bullet_casing(entry);
        }

        entry++;
    }
}

typedef struct ModelHead {
    s16 unk00;
    s16 rwdatalen;
    void *chr;
    ModelFileHeader *obj;
    RenderPosView *render_pos;
    union ModelRwData **datas;
    f32 scale;
    Model *attachedto;
    ModelNode *attachedto_objinst;
} ModelHead;

void sub_GAME_7F068EC4(CasingRecord *casing, Gfx **gdl)
{
    Gfx             *savedgdl = *gdl;
    ModelFileHeader *model_header = casing->header;
    RenderPosView   *model_matrices = dynAllocate(model_header->numMatrices * sizeof(RenderPosView));
    ModelHead        model;
#ifdef GEVR
    /* D264's twin: g_DefaultCasingModelRenderData is {0, 1, 3, ...} as 32-bit
     * words - basemtx NULL, zbufferenabled 1, flags 3. Read as this struct
     * on a 64-bit host the pointer swallows the first two words and flags
     * comes back 0, which gates every node in subdraw: no casing ever drew
     * (and the copy ran past the array). Build it field by field. */
    ModelRenderData  render_data = {0};
    render_data.zbufferenabled = TRUE;
    render_data.flags = 3;
#else
    ModelRenderData  render_data = *(ModelRenderData *)g_DefaultCasingModelRenderData;
#endif
    Mtxf             casing_model_mtx;
    s32              axis_offset;
    s32              matrix_translation_in_range = TRUE;
    f32              max_matrix_translation;
    f32              model_scale_or_min_translation;
    u8              *matrix_axis_ptr;

    modelCalculateRwDataLen(model_header);
    modelInit((Model *)&model, model_header, NULL);

    model.render_pos = model_matrices;

#if defined(VERSION_EU)
    matrix_4x4_copy_eu(casing->rot_mtx, casing_model_mtx.m);
#else
    matrix_4x4_copy(&casing->rot_mtx, &casing_model_mtx);
#endif

    model_scale_or_min_translation = g_CasingModelScale;
    matrix_scalar_multiply(model_scale_or_min_translation, &casing_model_mtx);

    matrix_4x4_set_position(&casing->pos, &casing_model_mtx);

    matrix_4x4_multiply_homogeneous(
        camGetWorldToScreenMtxf(),
        &casing_model_mtx,
        (Mtxf *)model.render_pos);

    model_scale_or_min_translation = g_CasingMinMatrixTranslation;
    max_matrix_translation         = g_CasingMaxMatrixTranslation;

    axis_offset     = 0;
    matrix_axis_ptr = (u8 *)model.render_pos;

    // Offset 0x30 is m[3][0]; advancing the pointer checks translation X, Y and Z.
    while (axis_offset != 12)
    {
        if (max_matrix_translation < *(f32 *)(matrix_axis_ptr + 0x30))
        {
            matrix_translation_in_range = FALSE;
        }
        else if (*(f32 *)(matrix_axis_ptr + 0x30) < model_scale_or_min_translation)
        {
            matrix_translation_in_range = FALSE;
        }

        axis_offset += 4;
        matrix_axis_ptr += 4;
    }

    if (matrix_translation_in_range)
    {
        render_data.zbufferenabled = 0;
        render_data.gdl            = savedgdl;
        render_data.mtxlist        = (Mtxf *)model_matrices;
        render_data.PropType       = PROP_TYPE_WEAPON;

#ifdef GEVR
        render_data.envcolour.word = gevrPlayerFloorShade(model_header);   /* #441: no floor shade on a model Bean draws */
#else
        render_data.envcolour.word =
            ((g_CurrentPlayer->tileColor.a |
              (g_CurrentPlayer->tileColor.r << 24)) |
             (g_CurrentPlayer->tileColor.g << 16)) |
            (g_CurrentPlayer->tileColor.b << 8);
#endif

        subdraw(&render_data, (Model *)&model);

        *gdl = render_data.gdl;

        bondviewTransformManyPosToViewMatrix(model_matrices, model_header->numMatrices);
    }
}


// Address: 0x7F06908C
void gunRenderCasings(Gfx **gdl)
{
    CasingRecord* end = g_Casings + ARRAYCOUNT(g_Casings);
    CasingRecord* entry = g_Casings;

    while (entry < end)
    {
        if (entry->header)
        {
            sub_GAME_7F068EC4(entry, gdl);
        }
        
        entry++;
    }
}


void gunSetGunAmmoVisible(s32 reason, bool enable) {

	if (enable)
    {
		g_CurrentPlayer->gunammooff &= ~reason;
		return;
	}

	g_CurrentPlayer->gunammooff |= reason;
}



void give_cur_player_ammo(s32 ammo_type, s32 ammo_amount) {
    enum ITEM_IDS weapon_id;
    s32 max_ammo;

    weapon_id = getCurrentPlayerWeaponId(GUNRIGHT);
    if ((get_ammo_type_for_weapon(weapon_id) == ammo_type) && (bondwalkItemCheckBitflags(weapon_id, WEAPONSTATBITFLAG_AMMO_CLIP_LIMIT) != 0))
    {
        g_CurrentPlayer->hands[0].weapon_ammo_in_magazine += ammo_amount;
        if (get_ptr_item_statistics(weapon_id)->MagSize < g_CurrentPlayer->hands[0].weapon_ammo_in_magazine)
        {
            g_CurrentPlayer->hands[0].weapon_ammo_in_magazine = (s32) get_ptr_item_statistics(weapon_id)->MagSize;
        }
        g_CurrentPlayer->ammoheldarr[ammo_type] = 0;
        return;
    }

    max_ammo = ammo_related[ammo_type].MaxAmmo;
    if (max_ammo < ammo_amount)
    {
        g_CurrentPlayer->ammoheldarr[ammo_type] = max_ammo;
        return;
    }

    g_CurrentPlayer->ammoheldarr[ammo_type] = ammo_amount;
}




s32 check_cur_player_ammo_amount_in_inventory(AMMOTYPE ammotype) {
    return g_CurrentPlayer->ammoheldarr[ammotype];
}

s32 currentPlayerGetAmmoCount(AMMOTYPE ammotype) {

    s32 total_ammo = check_cur_player_ammo_amount_in_inventory(ammotype);
#ifdef GEVR
    extern s32 gevrReloadReservedRounds(s32 ammoType);
    total_ammo += gevrReloadReservedRounds(ammotype);
#endif

    if (get_ammo_type_for_weapon(getCurrentPlayerWeaponId(GUNRIGHT)) == ammotype) {
        total_ammo += get_ammo_in_hands_magazine(GUNRIGHT);
    }

    if (get_ammo_type_for_weapon(getCurrentPlayerWeaponId(GUNLEFT)) == ammotype) {
        total_ammo += get_ammo_in_hands_magazine(GUNLEFT);
    }

    return total_ammo;
}



s32 get_max_ammo_for_type(s32 arg0)
{
    return ammo_related[arg0].MaxAmmo;
}




void set_max_ammo_for_cur_player(void)
{
    s32 ammo_type;

    for (ammo_type = 0; ammo_type < AMMO_RELATED_MAX; ammo_type++)
    {
        give_cur_player_ammo(ammo_type, ammo_related[ammo_type].MaxAmmo);
    }
}



s32 get_ammo_in_hands_magazine(GUNHAND hand) {
    return g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;
}



s32 get_ammo_in_hands_weapon(enum GUNHAND hand)
{
    s32 weapon_id;
    s32 ammo_count;

    weapon_id = getCurrentPlayerWeaponId(hand);
    ammo_count = get_ammo_count_for_weapon(weapon_id);

    if ((weapon_id == ITEM_SHOTGUN) || (weapon_id == ITEM_AUTOSHOT))
    {
        s32 other_weapon_id;
        other_weapon_id = getCurrentPlayerWeaponId(1 - hand);

        if ((other_weapon_id == ITEM_SHOTGUN) || (other_weapon_id == ITEM_AUTOSHOT))
        {
            return ammo_count - g_CurrentPlayer->hands[1 - hand].numvisibleshells;
        }

        /* I don't know why there's an extra return here, but it's needed to match */
        return ammo_count;
    }

    return ammo_count;
}



s32 get_ammo_type_for_weapon(ITEM_IDS weapon) {
    return get_ptr_item_statistics(weapon)->AmmoType;
}

s32 get_ammo_count_for_weapon(ITEM_IDS weapon) {
  WeaponStats *weaponstats = get_ptr_item_statistics(weapon);
  return g_CurrentPlayer->ammoheldarr[weaponstats->AmmoType];
}

void add_ammo_to_weapon(ITEM_IDS weapon, s32 ammo) {
    give_cur_player_ammo(get_ptr_item_statistics(weapon)->AmmoType, ammo);
}

s32 get_max_ammo_for_weapon(enum ITEM_IDS weapon)
{
    return ammo_related[get_ptr_item_statistics(weapon)->AmmoType].MaxAmmo;
}


Gfx *microcode_generation_ammo_related(Gfx *gdl, struct sImageTableEntry *tconfig, f32 x, f32 y, f32 arg4, s32 arg5, f32 arg6, s32 arg7, s32 red, s32 green, s32 blue, s32 alpha)
{
    f32 xy[2];
    f32 halfed[2];
 
    gDPSetColorDither(gdl++, G_CD_DISABLE);
    gDPSetTexturePersp(gdl++, G_TP_NONE);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetTextureLOD(gdl++, G_TL_TILE);
    gDPSetTextureFilter(gdl++, G_TF_POINT);
    gDPSetTextureConvert(gdl++, G_TC_FILT);
    gDPSetTextureLUT(gdl++, G_TT_NONE);
 
    xy[0] = ((u32)tconfig->width * 0.5f) - (f32)(tconfig->width / 2);

    if (arg5 != 0) 
    { 
        xy[0] = -xy[0]; 
    }

    xy[0] = xy[0] + x;
 
    if (0.0f <= y)
    {
        xy[1] = y - (((f32) ((u32) tconfig->height)) * 0.5f);
    }
    else
    {
        xy[1] = -((((f32)((u32)tconfig->height)) * 0.5f) - ((f32)(tconfig->height / 2)));
        xy[1] = arg4 + xy[1];
        xy[1] = xy[1] + arg6;
    }
 
    halfed[0] = ((f32) ((u32) tconfig->width)) * 0.5f;
    halfed[1] = ((f32) ((u32) tconfig->height)) * 0.5f;
 
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(gdl++, 0, 0, 0, 0, 0, 0);
    gDPFillRectangle(gdl++, ((s32)(xy[0] - halfed[0])) - 1, ((s32)(xy[1] - halfed[1])) - 1, ((s32)(xy[0] + halfed[0])) + 1, ((s32)(xy[1] + halfed[1])) + 1);
 
    texSelect(&gdl, tconfig, (arg7 != 0) ? (2) : (1), 0, 0);
    display_image_at_position(&gdl, xy, halfed, tconfig->width, tconfig->height, 0, 0, 1, red, green, blue, alpha, 0 < tconfig->level, 0);
 
    gDPPipeSync(gdl++);
    gDPSetColorDither(gdl++, G_CD_BAYER);
    gDPSetTexturePersp(gdl++, G_TP_PERSP);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetTextureLOD(gdl++, G_TL_LOD);
    gDPSetTextureFilter(gdl++, G_TF_BILERP);
    gDPSetTextureConvert(gdl++, G_TC_FILT);
    gDPSetTextureLUT(gdl++, G_TT_NONE);
 
    return gdl;
}


/**
 * Address: TODO
 */
Gfx *set_rgba_redirect_generate_microcode(Gfx *gdl, sImageTableEntry *tconfig, f32 x, f32 y, f32 arg4, s32 arg5, f32 arg6, s32 arg7)
{
    return microcode_generation_ammo_related(gdl, tconfig, x, y, arg4, arg5, arg6, arg7, 0xff, 0xff, 0xff, 0xff);
}


/**
 * Address: TODO
 */
Gfx *gunDrawHudString(Gfx *gdl, s8 *text, s32 x, s32 halign, s32 y, s32 valign, bool outline)
{
    s32 x1;
    s32 y1;
    s32 x2;
    s32 y2;
    s32 textheight;
    s32 textwidth;

    x1 = 0;
    y1 = 0;
    x2 = 0;
    y2 = 0;
    textwidth = 0;
    textheight = 0;

    textMeasure(&textheight, &textwidth, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);

    if (halign == HUDHALIGN_LEFT) { // left
		x2 = x + textwidth;
		x1 = x;
	} else if (halign == HUDHALIGN_RIGHT) { // right
		x1 = x - textwidth;
		x2 = x;
	} else if (halign == HUDHALIGN_MIDDLE) { // middle
		x2 = x + textwidth / 2;
		x1 = x2 - textwidth;
	}

    if (valign == HUDVALIGN_TOP) { // top
		y2 = y + textheight;
		y1 = y;
	} else if (valign == HUDVALIGN_BOTTOM) { // bottom
		y1 = y - textheight;
		y2 = y;
	} else if (valign == HUDVALIGN_MIDDLE) { // middle
		y2 = y + textheight / 2;
		y1 = y2 - textheight;
	}

    gdl = draw_blackbox_to_screen(gdl, &x1, &y1, &x2, &y2);

    if (outline) {
        gdl = textRenderOutlined(gdl, &x1, &y1, text, ptrFontBankGothicChars, ptrFontBankGothic, -1, 0x646464FF, (s32) viGetX(), viGetY(), 0, 0);
    } else {
        gdl = textRender(gdl, &x1, &y1, text, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF00B0, (s32) viGetX(), viGetY(), 0, 0);
    }

    return gdl;
}


/**
 * Address: TODO
 */
Gfx *gunDrawHudInteger(Gfx *gdl, s32 value, s32 x, s32 halign, s32 y, s32 valign, bool outline)
{
    char buffer[12];
    sprintf(buffer, g_GunHudIntegerFormat, value);
    return gunDrawHudString(gdl, buffer, x, halign, y, valign, outline);
}


/**
 * Draw magazine ammo number, ammo type icon, and total ammo number at the bottom right of the viewport.
 * Render an additional ammo counter at the bottom left of the viewport when dual wielding.
 */
Gfx *generate_ammo_total_microcode(Gfx *gdl)
{
    GUNHAND rightDisplayHand = GUNRIGHT;
    GUNHAND leftDisplayHand = GUNLEFT;
#ifdef GEVR
    extern int VrLeftHandedMode;
    if (VrLeftHandedMode) {
        rightDisplayHand = GUNLEFT;
        leftDisplayHand = GUNRIGHT;
    }
#endif
    ITEM_IDS weapon_left;
    ITEM_IDS weapon_right;
    s32 ammotype;
    s32 leftx;
    s32 rightx;
    s32 reserveammo;
    s32 magammo;
    struct sImageTableEntry *imageoffset_r;
    s32 textwidth_r;
    struct sImageTableEntry *imageoffset_l;
    s32 textwidth_l;

    if (g_CurrentPlayer->gunammooff == 0)
    {
        if (g_CurrentPlayer->mpmenuon == 0)
        {
            weapon_left = getCurrentPlayerWeaponId(leftDisplayHand);
            weapon_right = getCurrentPlayerWeaponId(rightDisplayHand);

#ifdef GEVR
            /* the views on this screen, not the players in the game (#377): online every
             * machine has the whole party's slots, so a deathmatch's one full view took a
             * quarter's offsets (viewport.c lays the views out the same way) */
            const s32 ammo_views = gevrLocalViewCount();
            const s32 ammo_view = gevrLocalViewIndex(get_cur_playernum());

            if (ammo_views < 3 || ammo_view < 0)
#else
            if (getPlayerCount() < 3)
#endif
            {
                leftx = 59;
                rightx = 59;
            }
#ifdef GEVR
            else if (ammo_view & 1)
#else
            else if (get_cur_playernum() & 1)
#endif
            {
                leftx = 43;
                rightx = 127;
            }
            else
            {
                leftx = 59;
                rightx = 109;
            }

#ifdef GEVR
            PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_RIGHT);   /* gepc-ref D335 */
#endif
            if (weapon_right != ITEM_UNARMED)
            {
                ammotype = get_ammo_type_for_weapon(weapon_right);

                if (ammotype != 0
                    && g_CurrentPlayer->hands[rightDisplayHand].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP
                    && g_CurrentPlayer->hands[rightDisplayHand].weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD
                    && !bondwalkItemCheckBitflags(weapon_right, WEAPONSTATBITFLAG_HIDE_AMMO_DISPLAY))
                {
                    imageoffset_r = texGetAmmoIcon(ammo_related[ammotype].IconImage);
                    textwidth_r = 5;

                    if (imageoffset_r != 0)
                    {
                        gdl = set_rgba_redirect_generate_microcode(gdl, imageoffset_r, (getPlayer_c_screenleft() + getPlayer_c_screenwidth()) - (f32)rightx, -1.0f,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 30, 0,
#else
                            (viGetViewTop() + viGetViewHeight()) - 20, 0,
#endif
                            ammo_related[ammotype].IconYOffset, 1);
                        textwidth_r = imageoffset_r->width;
                    }

                    gdl = microcode_constructor(gdl);

                    if (bondwalkItemCheckBitflags(weapon_right, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        magammo = 0;
                        reserveammo = g_CurrentPlayer->ammoheldarr[ammotype] + g_CurrentPlayer->hands[rightDisplayHand].weapon_ammo_in_magazine;
                        if (weapon_left == weapon_right)
                        {
                            reserveammo += g_CurrentPlayer->hands[leftDisplayHand].weapon_ammo_in_magazine;
                        }
                    }
                    else
                    {
                        magammo = g_CurrentPlayer->hands[rightDisplayHand].weapon_ammo_in_magazine;
                        reserveammo = g_CurrentPlayer->ammoheldarr[ammotype];
                    }

                    if (!bondwalkItemCheckBitflags(weapon_right, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        gdl = gunDrawHudInteger(gdl, magammo, (((viGetViewLeft() + viGetViewWidth()) - rightx) - (textwidth_r / 2)) - 4, 0,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 28, 2, 1);
#else
                            (viGetViewTop() + viGetViewHeight()) - 18, 2, 1);
#endif
                    }

                    if (reserveammo > 0 || bondwalkItemCheckBitflags(weapon_right, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        gdl = gunDrawHudInteger(gdl, reserveammo, (((viGetViewLeft() + viGetViewWidth()) - rightx) + ((textwidth_r + 1) / 2)) + 3, 1,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 28, 2, 1);
#else
                            (viGetViewTop() + viGetViewHeight()) - 18, 2, 1);
#endif
                    }

                    gdl = combiner_bayer_lod_perspective(gdl);
                }
            }

#ifdef GEVR
            PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_LEFT);   /* dual wield */
#endif
            if (weapon_left != ITEM_UNARMED)
            {
                ammotype = get_ammo_type_for_weapon(weapon_left);

                if (ammotype != 0
                    && g_CurrentPlayer->hands[leftDisplayHand].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP
                    && g_CurrentPlayer->hands[leftDisplayHand].weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD
                    && !bondwalkItemCheckBitflags(weapon_left, WEAPONSTATBITFLAG_HIDE_AMMO_DISPLAY))
                {
                    imageoffset_l = texGetAmmoIcon(ammo_related[ammotype].IconImage);
                    textwidth_l = 5;

                    if (imageoffset_l != 0)
                    {
                        gdl = set_rgba_redirect_generate_microcode(gdl, imageoffset_l, getPlayer_c_screenleft() + (f32)leftx, -1.0f,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 30, 1,
#else
                            (viGetViewTop() + viGetViewHeight()) - 20, 1,
#endif
                            ammo_related[ammotype].IconYOffset, 1);
                        textwidth_l = imageoffset_l->width;
                    }

                    gdl = microcode_constructor(gdl);

                    if (bondwalkItemCheckBitflags(weapon_left, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        magammo = 0;
                        reserveammo = g_CurrentPlayer->ammoheldarr[ammotype] + g_CurrentPlayer->hands[leftDisplayHand].weapon_ammo_in_magazine;
                        if (weapon_left == weapon_right)
                        {
                            reserveammo += g_CurrentPlayer->hands[rightDisplayHand].weapon_ammo_in_magazine;
                        }
                    }
                    else
                    {
                        magammo = g_CurrentPlayer->hands[leftDisplayHand].weapon_ammo_in_magazine;
                        reserveammo = g_CurrentPlayer->ammoheldarr[ammotype];
                    }

                    if (!bondwalkItemCheckBitflags(weapon_left, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        gdl = gunDrawHudInteger(gdl, magammo, ((viGetViewLeft() + leftx) + (textwidth_l / 2)) + 3, 1,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 28, 2, 1);
#else
                            (viGetViewTop() + viGetViewHeight()) - 18, 2, 1);
#endif
                    }

                    if (reserveammo > 0 || bondwalkItemCheckBitflags(weapon_left, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
                    {
                        gdl = gunDrawHudInteger(gdl, reserveammo, ((viGetViewLeft() + leftx) - ((textwidth_l + 1) / 2)) - 4, 0,
#if defined(VERSION_EU)
                            (viGetViewTop() + viGetViewHeight()) - 28, 2, 1);
#else
                            (viGetViewTop() + viGetViewHeight()) - 18, 2, 1);
#endif
                    }

                    gdl = combiner_bayer_lod_perspective(gdl);
                }
            }
        }
    }

#ifdef GEVR
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
#endif
    return gdl;
}


/**
 * Address: 7F06A334
 */
Gfx *gunDrawWatchAmmoDisplay(Gfx *gdl)
{
    ITEM_IDS offhanditem;
    ITEM_IDS item;
    s32 ammotype;
    s32 reserveammo;
    s32 magammo;
    struct sImageTableEntry *imageoffset;
    s32 textwidth;
    s32 pad;

    offhanditem = getCurrentPlayerWeaponId(1);
    item = getCurrentPlayerWeaponId(0);

    if (item != ITEM_UNARMED)
    {
        ammotype = get_ammo_type_for_weapon(item);

        if (ammotype != 0
            && g_CurrentPlayer->hands[GUNRIGHT].weapon_action_state != GUN_ANIM_STATE_SWITCH_SWAP
            && g_CurrentPlayer->hands[GUNRIGHT].weapon_action_state != GUN_ANIM_STATE_SWITCH_HOLD
            && !bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_HIDE_AMMO_DISPLAY))
        {
            imageoffset = texGetAmmoIcon(ammo_related[ammotype].IconImage);
            textwidth = 5;

            get_ptr_item_statistics(item);

            if (imageoffset != 0)
            {

                // Draw the ammo icon
#if defined(VERSION_EU)
                gdl = set_rgba_redirect_generate_microcode(gdl, imageoffset, 200.0f, 208.0f, (viGetViewTop() + viGetViewHeight()) - 30, 0, ammo_related[ammotype].IconYOffset, 1);
#else
                gdl = set_rgba_redirect_generate_microcode(gdl, imageoffset, 200.0f, 180.0f, (viGetViewTop() + viGetViewHeight()) - 20, 0, ammo_related[ammotype].IconYOffset, 1);
#endif

                textwidth = imageoffset->width;
            }

            gdl = microcode_constructor(gdl);

            if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
            {
                magammo = 0;
                reserveammo = g_CurrentPlayer->ammoheldarr[ammotype] + g_CurrentPlayer->hands[0].weapon_ammo_in_magazine;

                if (offhanditem == item)
                {
                    reserveammo += g_CurrentPlayer->hands[1].weapon_ammo_in_magazine;
                }
            }
            else
            {
                magammo = g_CurrentPlayer->hands[0].weapon_ammo_in_magazine;
                reserveammo = g_CurrentPlayer->ammoheldarr[ammotype];
            }

            if (!bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
            {
                // Draw the magazine ammo count.
#if defined(VERSION_EU)
                gdl = gunDrawHudInteger(gdl, magammo, 196 - (textwidth / 2), 0, 205, 2, 0);
#else
                gdl = gunDrawHudInteger(gdl, magammo, 196 - (textwidth / 2), 0, 177, 2, 0);
#endif
            }

            if (reserveammo > 0 || bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
            {
                // Draw the reserve ammo count.
#if defined(VERSION_EU)
                gdl = gunDrawHudInteger(gdl, reserveammo, 203 + ((textwidth + 1) / 2), 1, 205, 2, 0);
#else
                gdl = gunDrawHudInteger(gdl, reserveammo, 203 + ((textwidth + 1) / 2), 1, 177, 2, 0);
#endif
            }

            gdl = combiner_bayer_lod_perspective(gdl);
        }
    }

    return gdl;
}


void gunSetSightVisible(s32 reason, bool visible)
{
    if (visible)
    {
        g_CurrentPlayer->gunsightmode &= ~reason;
        return;
    }

    g_CurrentPlayer->gunsightmode |= reason;
}


#ifdef GEVR
/*
 * scope: the sniper scope's copy (issue #40, bondview2.c gevrScopeBegin), seen
 * from the scope's camera on the shot line - the aim point is the lens's
 * centre - and a quarter of the lens across at any zoom.
 */
static Gfx *gevrDrawSight3D(Gfx *gdl, s32 hand, s32 scope)
{
    extern s32 gevrStereoAimCached(s32 hand, coord3d *out);
    const GevrScopeState *st = &gevrScope[hand];   /* this hand's scope (port/include/gevr_scope.h) */
    coord3d p;
    Mtxf mf;
    Mtx *mv;
    Vtx *v;
    f32 dist;
    f32 half;
    f32 k;
    s32 i;

    if ((gevrStereoTwoHandGrip() && hand != gevrStereoTwoHandGun()) || !gevrStereoAimCached(hand, &p))
    {
        return gdl;
    }
    if (getCurrentPlayerWeaponId(hand) == ITEM_UNARMED || getCurrentPlayerWeaponId(hand) == ITEM_FIST)
    {
        return gdl;   /* an empty hand, fists or none: no sight (user; the trigger still punches) */
    }

    if (scope)
    {
        f32 dx = p.x - st->origin[0], dy = p.y - st->origin[1], dz = p.z - st->origin[2];

        half = sqrtf(dx * dx + dy * dy + dz * dz) * tanf(DegToRad(st->fovDeg * 0.125f));
    }
    else
    {
        extern int vr_mr_diorama_active(void);
        dist = sqrtf(p.x * p.x + p.y * p.y + p.z * p.z);
        /* the flat sight is 32 of 320 pixels across a 60 degree view: ~3 degrees;
         * tighten slightly in Diorama so it sits crisply on miniature guards */
        half = dist * tanf(DegToRad(vr_mr_diorama_active() ? 1.05f : 1.5f));
    }
    k = half / 16.0f;

    /* a quad facing the eye at p: vertices at +-16 in the view plane */
    matrix_4x4_set_identity(&mf);
    mf.m[0][0] = k;
    mf.m[1][1] = k;
    mf.m[2][2] = k;
    mf.m[3][0] = p.x;
    mf.m[3][1] = p.y;
    mf.m[3][2] = p.z;
    {
        /*
         * Its up is not the head's (user, 2026-11-18: "the red crosshair ...
         * follows your head tilt, and it rotates. It should stay static"). The
         * quad's axes were the view's own, so a tilted head rolled the sight
         * with it. Up is now the world's, as it runs in the view (the view-to-
         * world matrix's second column), square to the line from the eye; the
         * scope's copy keeps the scope's up, the gun's, as a reticle would.
         * Looking straight up or down, where that has no direction, the view's.
         */
        Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
        f32 to[3] = { p.x, p.y, p.z }, up[3] = { 0.0f, 1.0f, 0.0f }, x[3], len, along;

        len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        if (scope && st->gunValid)
        {
            up[0] = st->gunAxes[1][0]; up[1] = st->gunAxes[1][1]; up[2] = st->gunAxes[1][2];
        }
        else if (v2w != NULL)
        {
            up[0] = v2w->m[0][1]; up[1] = v2w->m[1][1]; up[2] = v2w->m[2][1];
        }
        if (len > 1e-6f)
        {
            for (i = 0; i < 3; i++) to[i] /= len;
            along = up[0] * to[0] + up[1] * to[1] + up[2] * to[2];
            for (i = 0; i < 3; i++) up[i] -= along * to[i];
            len = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
            if (len > 0.05f)
            {
                for (i = 0; i < 3; i++) up[i] /= len;
                /* its face to the eye (-to), its right = up x face */
                x[0] = up[1] * -to[2] - up[2] * -to[1];
                x[1] = up[2] * -to[0] - up[0] * -to[2];
                x[2] = up[0] * -to[1] - up[1] * -to[0];
                for (i = 0; i < 3; i++)
                {
                    mf.m[0][i] = x[i] * k;
                    mf.m[1][i] = up[i] * k;
                    mf.m[2][i] = -to[i] * k;
                }
            }
        }
    }
    mv = dynAllocateMatrix();
    guMtxF2L(mf.m, mv);

    v = dynAllocateVertices(4);
    for (i = 0; i < 4; i++)
    {
        s16 sx = (i == 1 || i == 2) ? 16 : -16;
        s16 sy = (i >= 2) ? 16 : -16;
        v[i].v.ob[0] = sx;
        v[i].v.ob[1] = sy;
        v[i].v.ob[2] = 0;
        v[i].v.flag = 0;
        v[i].v.tc[0] = (sx > 0 ? 32 : 0) << 5;
        v[i].v.tc[1] = (sy > 0 ? 0 : 32) << 5;
        v[i].v.cn[0] = v[i].v.cn[1] = v[i].v.cn[2] = v[i].v.cn[3] = 0xff;
    }

    gSPMatrix(gdl++, osVirtualToPhysical((void *)currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_ZBUFFER | G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gSPTexture(gdl++, 0xffff, 0xffff, 0, G_TX_RENDERTILE, G_ON);
    texSelect(&gdl, crosshairimage, 4, 0, 0);
    if (hand == GUNLEFT)
    {
        /*
         * Issue #37: the left gun's sight in blue, so the two can be told
         * apart. The colour is the env colour itself and only the shape
         * (alpha) comes from the texture: tinting the texture would darken
         * whatever colours the ROM's sight has instead of turning it blue.
         */
        gDPSetEnvColor(gdl++, 0x40, 0x90, 0xff, 0x6e);
        gDPSetCombineLERP(gdl++, 0, 0, 0, ENVIRONMENT, TEXEL0, 0, ENVIRONMENT, 0,
                          0, 0, 0, ENVIRONMENT, TEXEL0, 0, ENVIRONMENT, 0);
    }
    else
    {
        gDPSetEnvColor(gdl++, 0xff, 0xff, 0xff, 0x6e);
        gDPSetCombineMode(gdl++, G_CC_FADEA, G_CC_FADEA);
    }
    gSPVertex(gdl++, osVirtualToPhysical(v), 4, 0);
    gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_ZBUFFER);
    return gdl;
}

/*
 * Online multiplayer: the other players' names over their heads, in the
 * game's Zurich Bold on a dim panel. Drawn in the world pass with the depth
 * test (lv.c), so a wall that hides a player hides the name. The letters face
 * the eye, as the 3D sight does; up close a font pixel is 0.7 cm of world, and
 * far off never under ~0.07 degrees, so a name stays readable to the end of
 * its range. Past 25 m no name: on the big campaign maps a tag gave a player
 * away, and was aimed at, from much further than the body could be made out
 * (Cradle, 2026-10-26).
 */
#define GEVR_NAME_TAG_RANGE 2500.0f   /* world units are centimetres */
/*
 * A name on its panel, facing the eye, the panel's foot at the view-space
 * point v; k view units a font pixel; the panel's colour (RGBA). The name
 * tags below, the body slots' labels (gevr_bodyslots.c), and a Horde station's
 * prompt over the station (gevrDrawWorldLabel). A '\n' starts a new line, each
 * centred, the first on top; cap: the most letters drawn (a name's 16); laid
 * (may be NULL): the letters and the lines laid out.
 */
#define GEVR_VIEW_TAG_GLYPHS 160
/* lines after the world label's wrap (a Horde prompt's four parts can wrap to seven or more:
 * 6 dropped its last line, the NEED one); each costs only its width */
#define GEVR_VIEW_TAG_LINES 16
static Gfx *gevrDrawViewTagMode(Gfx *gdl, const char *name, const f32 at[3], f32 k, s32 speaking, u32 panel, s32 overlay,
                                s32 cap, s32 *laid)
{
    struct fontchar *chars = ptrFontZurichBoldChars;
    struct font *font = ptrFontZurichBold;

    {
        struct fontchar *glyph[GEVR_VIEW_TAG_GLYPHS + 4];
        s32 gx[GEVR_VIEW_TAG_GLYPHS + 4];
        u8 gline[GEVR_VIEW_TAG_GLYPHS + 4];
        s32 linew[GEVR_VIEW_TAG_LINES];
        s32 n = 0, x = 0, top = 0x7fff, bottom = 0, prev = 'H', g, line = 0, widest = 0, lh;
        const char *c;
        Mtxf mf;
        Mtx *mv;
        Vtx *vtx;

        if (chars == NULL || font == NULL)
        {
            return gdl;
        }
        if (cap > GEVR_VIEW_TAG_GLYPHS)
        {
            cap = GEVR_VIEW_TAG_GLYPHS;
        }

        /* lay the name out as textRender does, in font pixels */
        for (c = name; *c != '\0' && n < cap; c++)
        {
            struct fontchar *ch;

            if (*c == '\n')
            {
                if (line + 1 >= GEVR_VIEW_TAG_LINES)
                {
                    break;
                }
                linew[line++] = x;
                x = 0;
                prev = 'H';
                continue;
            }
            if (*c < 0x21 || *c > 0x7e)
            {
                x += 5;
                prev = 'H';
                continue;
            }
            ch = &chars[*c - 0x21];
            x -= font->kerning[chars[prev - 0x21].kerningindex * 13 + ch->kerningindex] - 1;
            glyph[n] = ch;
            gx[n] = x;
            gline[n] = (u8) line;
            n++;
            if (ch->baseline < top) top = ch->baseline;
            if (ch->baseline + ch->height > bottom) bottom = ch->baseline + ch->height;
            x += ch->width;
            prev = *c;
        }
        linew[line] = x;
        if (laid != NULL)
        {
            laid[0] = n;
            laid[1] = line + 1;
        }
        if (n == 0)
        {
            return gdl;
        }
        for (g = 0; g <= line; g++)
        {
            if (linew[g] > widest) widest = linew[g];
        }
        lh = bottom - top + 2;   /* a line's step: the font's tallest letter and a gap */

        /* Keep x (the name's width), top and bottom unchanged when speaking. */
        if (speaking && line == 0) {
            s32 icon_x=x+6;
            for (c="<))"; *c && n<GEVR_VIEW_TAG_GLYPHS+4; c++) {
                struct fontchar *ch=&chars[*c-0x21];
                glyph[n]=ch; gx[n]=icon_x; gline[n++]=0; icon_x+=ch->width+1;
            }
        }
        matrix_4x4_set_identity(&mf);
        mf.m[0][0] = k;
        mf.m[1][1] = k;
        mf.m[2][2] = k;
        mf.m[3][0] = at[0];
        mf.m[3][1] = at[1];
        mf.m[3][2] = at[2];
        mv = dynAllocateMatrix();
        guMtxF2L(mf.m, mv);

        /* font y runs down; here up, the panel's foot at the anchor */
        vtx = dynAllocateVertices(4 * (n + 1));
        for (g = 0; g <= n; g++)
        {
            Vtx *q = &vtx[g * 4];
            s32 x0, x1, y0, y1, w, h, j;

            if (g == 0)
            {
                x0 = -widest / 2 - 3;
                x1 = widest - widest / 2 + 3;
                y0 = 0;
                y1 = bottom - top + 6 + line * lh;
                w = h = 0;
            }
            else
            {
                struct fontchar *ch = glyph[g - 1];

                x0 = gx[g - 1] - linew[gline[g - 1]] / 2;
                x1 = x0 + ch->width;
                y1 = bottom + 3 - ch->baseline + (line - gline[g - 1]) * lh;
                y0 = y1 - ch->height;
                w = ch->width;
                h = ch->height;
            }
            for (j = 0; j < 4; j++)
            {
                q[j].v.ob[0] = (j == 1 || j == 2) ? x1 : x0;
                q[j].v.ob[1] = (j >= 2) ? y1 : y0;
                q[j].v.ob[2] = 0;
                q[j].v.flag = 0;
                q[j].v.tc[0] = ((j == 1 || j == 2) ? w : 0) << 5;
                q[j].v.tc[1] = ((j >= 2) ? 0 : h) << 5;
                q[j].v.cn[0] = q[j].v.cn[1] = q[j].v.cn[2] = q[j].v.cn[3] = 0xff;
            }
        }

        gSPMatrix(gdl++, osVirtualToPhysical((void *)currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
        gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gDPPipeSync(gdl++);
        gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
        if (overlay) gSPClearGeometryMode(gdl++, G_ZBUFFER);
        gSPSetGeometryMode(gdl++, (overlay ? 0 : G_ZBUFFER) | G_SHADE | G_SHADING_SMOOTH);
        gDPSetCycleType(gdl++, G_CYC_1CYCLE);
        gDPSetRenderMode(gdl++, overlay ? G_RM_XLU_SURF : G_RM_ZB_XLU_SURF,
                        overlay ? G_RM_XLU_SURF2 : G_RM_ZB_XLU_SURF2);
        gDPSetAlphaCompare(gdl++, G_AC_NONE);
        gDPSetTexturePersp(gdl++, G_TP_PERSP);
        gDPSetTextureLOD(gdl++, G_TL_TILE);
        gDPSetTextureLUT(gdl++, G_TT_NONE);
        gDPSetTextureFilter(gdl++, G_TF_BILERP);
        gSPTexture(gdl++, 0xffff, 0xffff, 0, G_TX_RENDERTILE, G_ON);

        /* the panel */
        gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
        gDPSetPrimColor(gdl++, 0, 0, panel >> 24, (panel >> 16) & 0xff, (panel >> 8) & 0xff, panel & 0xff);
        gSPVertex(gdl++, osVirtualToPhysical(vtx), 4, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);

        /* the letters: the font's own combiner (textrelated.c), white */
        gDPPipeSync(gdl++);
        gDPSetCombineLERP(gdl++, 0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0,
                          0, 0, 0, PRIMITIVE, TEXEL0, 0, PRIMITIVE, 0);
        gDPSetPrimColor(gdl++, 0, 0, 0xff, 0xff, 0xff, 0xff);
        for (g = 0; g < n; g++)
        {
            gDPLoadTextureBlock(gdl++, glyph[g]->pixeldata, G_IM_FMT_I, G_IM_SIZ_8b,
                                (glyph[g]->width + 7) & ~7, glyph[g]->height, 0,
                                G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP,
                                G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
            gSPVertex(gdl++, osVirtualToPhysical(&vtx[(g + 1) * 4]), 4, 0);
            gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
        }
        gDPPipeSync(gdl++);
        if (overlay)
        {
            gSPSetGeometryMode(gdl++, G_ZBUFFER);
            gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
        }
    }
    return gdl;
}

Gfx *gevrDrawViewTag(Gfx *gdl, const char *name, const f32 at[3], f32 k, s32 speaking, u32 panel)
{
    return gevrDrawViewTagMode(gdl, name, at, k, speaking, panel, FALSE, 16, NULL);
}

Gfx *gevrDrawViewTagOverlay(Gfx *gdl, const char *name, const f32 at[3], f32 k, u32 panel)
{
    return gevrDrawViewTagMode(gdl, name, at, k, FALSE, panel, TRUE, 16, NULL);
}

/* The world point at in view space (view, the eye's units) and its distance in cm;
 * 0 behind the eye or past range */
static s32 gevrWorldTagView(coord3d at, f32 range, f32 view[3], f32 *dist)
{
    extern f32 D_800364CC;
    coord3d v;

    if (D_800364CC <= 1e-6f)
    {
        return FALSE;
    }
    v = at;
    mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &v);
    v.x *= D_800364CC;   /* view space is world * D_800364CC (bondviewUpdateCameraMatrices) */
    v.y *= D_800364CC;
    v.z *= D_800364CC;
    if (v.z > -1.0f)
    {
        return FALSE;   /* behind the eye */
    }
    *dist = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z) / D_800364CC;
    if (*dist > range)
    {
        return FALSE;
    }
    view[0] = v.x;
    view[1] = v.y;
    view[2] = v.z;
    return TRUE;
}

/* one name, its panel's foot at the world point at */
static Gfx *gevrDrawNameTag(Gfx *gdl, const char *name, coord3d at, s32 speaking)
{
    extern f32 D_800364CC;
    f32 dist, k, view[3];

    if (!gevrWorldTagView(at, GEVR_NAME_TAG_RANGE, view, &dist))
    {
        return gdl;
    }
    k = dist * 0.0012f;
    if (k < 0.7f)
    {
        k = 0.7f;
    }
    return gevrDrawViewTag(gdl, name, view, k * D_800364CC, speaking, 0x00000070);
}

/*
 * A label in the world, its panel's foot at the world point at, facing the eye
 * (a Horde station's prompt over the station, gevr_horde.c): placed where the
 * thing is, never on the head or a hand (no head-locked text in VR). Its lines
 * ('\n') are wrapped further, at word breaks (gevrTextFlow, the top message's
 * wrap), so none is wider than GEVR_WORLD_LABEL_WIDTH font pixels: the whole
 * text is drawn, never cut off at a screen's or a panel's edge. A font pixel is
 * a fixed angle (0.13 degrees, ~2 cm at 9 m, a millimetre at 45 cm) so it reads the
 * same in a headset, on a flat screen and in a quarter view. Drawn over the
 * world (no depth test), as the body slots' labels are: the marker gun it
 * stands over, or the house's real wall behind it, never hides a word. laid
 * (may be NULL): the letters and lines drawn, for the log; 0 when not drawn.
 */
#define GEVR_WORLD_LABEL_WIDTH 180
static int gevrWorldLabelWidth(const char *line, void *ctx)
{
    struct fontchar *chars = ptrFontZurichBoldChars;
    struct font *font = ptrFontZurichBold;
    s32 x = 0, prev = 'H';

    (void)ctx;
    for (; *line != '\0' && *line != '\n'; line++)
    {
        struct fontchar *ch;

        if (*line < 0x21 || *line > 0x7e)
        {
            x += 5;
            prev = 'H';
            continue;
        }
        ch = &chars[*line - 0x21];
        x -= font->kerning[chars[prev - 0x21].kerningindex * 13 + ch->kerningindex] - 1;
        x += ch->width;
        prev = *line;
    }
    return x;
}

s32 gevrWorldLabelLayout(const char *text, char *out, s32 size)
{
    if (ptrFontZurichBoldChars == NULL || ptrFontZurichBold == NULL)
    {
        if (size > 0)
        {
            out[0] = '\0';
        }
        return 0;
    }
    return gevrTextFlow(text, out, size, GEVR_WORLD_LABEL_WIDTH, gevrWorldLabelWidth, NULL);
}

Gfx *gevrDrawWorldLabel(Gfx *gdl, const char *text, const f32 at[3], f32 range, u32 panel, s32 *laid)
{
    extern f32 D_800364CC;
    char flowed[GEVR_VIEW_TAG_GLYPHS * 2];
    coord3d where;
    f32 dist, k, view[3];

    if (laid != NULL)
    {
        laid[0] = laid[1] = 0;
    }
    where.x = at[0];
    where.y = at[1];
    where.z = at[2];
    if (text == NULL || !gevrWorldTagView(where, range, view, &dist))
    {
        return gdl;
    }
    gevrWorldLabelLayout(text, flowed, sizeof(flowed));
    k = dist * 0.0022f;
    if (k < 0.05f)
    {
        k = 0.05f;
    }
    return gevrDrawViewTagMode(gdl, flowed, view, k * D_800364CC, FALSE, panel, TRUE, GEVR_VIEW_TAG_GLYPHS, laid);
}

Gfx *gevrDrawNameTags(Gfx *gdl)
{
    extern const char *netGetSlotName(int slot);
    extern bool netIsActive(void);
    extern int netGetLocalSlot(void);
    extern int netVoiceSlotSpeaking(unsigned char slot);
    extern s32 fogGetPropDistColor(PropRecord *prop, rgba_f32 *color);
    s32 i;

    extern int vr_mr_diorama_active(void);
    extern int VrMrSpectatorCleanHud;
    if (gevrSpectating() && VrMrSpectatorCleanHud)
        return gdl;
    {
        /* a permanent spectator's Diorama names every player itself (flat_spectator.cpp,
         * vr_mr.cpp): this tag came out under its label once the view was close enough,
         * the name twice (owner, 2026-12-02). A player's eyes keep theirs. */
        extern int gevrSpecActive(void);
        extern int gevrSpecView(void);
        if (gevrSpecActive() && gevrSpecView() == 0 /* GEVR_SPEC_DIORAMA */)
            return gdl;
    }
    for (i = 0; i < getPlayerCount(); i++)
    {
        struct player *pl = g_playerPointers[i];
        const char *name;
        coord3d at;
        rgba_f32 fog;
        s32 fogged;

        if (i == get_cur_playernum() || netPlayerIsSpectator(i) || (i == netSpectatorTarget() && !vr_mr_diorama_active()) || pl == NULL || pl->prop == NULL || pl->bonddead
            || !(pl->prop->flags & PROPFLAG_ONSCREEN))
        {
            continue;
        }
        /*
         * Not through fog: the body fades into it (the prop's own fog,
         * bgfog.c fogGetPropDistColor), and a tag drawn past that gave a
         * player away across Cradle before they were in sight (user report,
         * 2026-10-07). Gone once the fog has most of the body.
         */
        fogged = fogGetPropDistColor(pl->prop, &fog);
        if (fogged == 0 || (fogged == 1 && fog.rgba[3] >= 0.7f))
        {
            continue;
        }
        name = netGetSlotName(i);
        if (name == NULL)
        {
            continue;
        }
        /* Over the head: the body stands eyeheight below the prop (its eye)
         * and is about 185 tall, whatever the owner's own eye height in VR.
         * From the eye alone the tag sat on the head (two-headset test). */
        at = pl->prop->pos;
        at.y = at.y - pl->eyeheight + 205.0f;
        gdl = gevrDrawNameTag(gdl, name, at, netVoiceSlotSpeaking((unsigned char)i));
    }
    return gdl;
}
#endif

void gunDrawSight(Gfx **gdl) {

    Gfx *sp54;
    f32 xypos[2];
    f32 halfedxy[2];

#ifdef GEVR
    {
        /*
         * Stereo: a screen-space sight sits at one depth for both eyes (the
         * HUD's), so it doubles against anything nearer or further. Perfect
         * Dark VR's answer (sight.c) is a sight drawn in 3D at the aim ray's
         * hit point; here GoldenEye's own crosshair texture goes on a quad
         * facing the eye at that point (chrprop.c gevrStereoAimPoint), sized
         * to the same angle as the flat one.
         */
        extern s32 g_gevrStereo;
        extern int vr_button_L_grip;

        if (g_gevrStereo)
        {
            extern int VrAimSight;   /* launcher / VR options "Aim: crosshair" (user) */

            if (!VrAimSight)
            {
                return;   /* neither hand's sight, nor the scopes' */
            }
            extern s32 gevrThrowSightWanted(s32 hand);   /* bondview2.c: #384, a trigger throw's sight */

            {
                extern int vr_mr_active(void);
                extern int vr_mr_diorama_active(void);
                extern int vr_mr_room_bond_active(void);
                extern int gevrMrDioramaShowSight(void);
                extern int vr_mr_wants_third_person(void);
                const int mrActive = vr_mr_wants_third_person();   /* a third-person MR view; a first-person Window aims as VR */
                const int mrDiorama = vr_mr_diorama_active();
                const int showMainSight = (g_CurrentPlayer->mpmenuon == FALSE) &&
                    ((g_CurrentPlayer->gunsightmode == 0)
                     || (gevrThrowSightWanted(GUNRIGHT) && (g_CurrentPlayer->gunsightmode & ~GUNSIGHTREASON_NOTAIMING) == 0)
                     || (mrDiorama && gevrMrDioramaShowSight()));
                if (showMainSight)
                {
                    if (!mrActive || !vr_mr_room_bond_active())
                    {
                        if (!mrActive) *gdl = gevrHandTag(*gdl, 1);   /* issue #53: follows the gun in 1P VR, world-locked in MR */
                        /* In Diorama mode, bypass the cutaway clip box so the 3D red sight is never
                         * sliced off near the tabletop edge or foreground cutaway plane. */
                        if (mrDiorama) gDPNoOpTag((*gdl)++, 0x56670000); /* VR_MR_ROOM_PASS_BEGIN */
                        *gdl = gevrDrawSight3D(*gdl, GUNRIGHT, FALSE);
                        if (mrDiorama) gDPNoOpTag((*gdl)++, 0x56670001); /* VR_MR_ROOM_PASS_END */
                        if (!mrActive) *gdl = gevrHandTag(*gdl, -1);
                    }
                    /* issue #40: the same sight in the sniper scope, for the scope only */
                    if (!mrActive && (gevrScopeOn & (1 << GUNRIGHT)))
                    {
                        gDPNoOpTag((*gdl)++, 0x565E0000); /* VR_SCOPE_ONLY_BEGIN */
                        *gdl = gevrDrawSight3D(*gdl, GUNRIGHT, TRUE);
                        gDPNoOpTag((*gdl)++, 0x565E0001); /* VR_SCOPE_ONLY_END */
                    }
                }
            }
            /*
             * Issue #37: dual-wielding, the left gun's own sight while its grip
             * is held (Perfect Dark VR sight.c sightDrawLeftHand: the left
             * grip, not the aim state). Every other reason to hide the sight
             * (the option, damage, no control) still applies.
             */
            if (vr_button_L_grip && ((g_CurrentPlayer->gunsightmode & ~GUNSIGHTREASON_NOTAIMING) == 0)
                && (g_CurrentPlayer->mpmenuon == FALSE))
            {
                *gdl = gevrHandTag(*gdl, 0);
                *gdl = gevrDrawSight3D(*gdl, GUNLEFT, FALSE);
                *gdl = gevrHandTag(*gdl, -1);
            }
            /* the left gun's scope has its sight under the same rule as its flat sight: the left grip (user, 2026-10-02) */
            if (vr_button_L_grip && (gevrScopeOn & (1 << GUNLEFT)) && ((g_CurrentPlayer->gunsightmode & ~GUNSIGHTREASON_NOTAIMING) == 0)
                && (g_CurrentPlayer->mpmenuon == FALSE))
            {
                gDPNoOpTag((*gdl)++, 0x565E0002); /* VR_SCOPE_ONLY_BEGIN_L */
                *gdl = gevrDrawSight3D(*gdl, GUNLEFT, TRUE);
                gDPNoOpTag((*gdl)++, 0x565E0001); /* VR_SCOPE_ONLY_END */
            }
            return;
        }
    }
#endif

#ifdef GEVR_FLAT
    /* the Diorama on a flat screen: where the mouse points, or the aim lands (bondview2.c) */
    extern s32 gevrFlatDioSight(f32 xy[2]);
    f32 dioxy[2];
    const s32 diosight = gevrFlatDioSight(dioxy);
    if (diosight == 0) return;
    if (diosight > 0 || ((g_CurrentPlayer->gunsightmode == 0) && (g_CurrentPlayer->mpmenuon == FALSE))) {
#else
    if ((g_CurrentPlayer->gunsightmode == 0) && (g_CurrentPlayer->mpmenuon == FALSE)) {
#endif
        sp54 = *gdl;
        texSelect(&sp54, crosshairimage, 4, 0, 0);

        xypos[0] = g_CurrentPlayer->crosshair_angle.f[0];
        xypos[1] = g_CurrentPlayer->crosshair_angle.f[1];
#ifdef GEVR_FLAT
        if (diosight > 0) {
            xypos[0] = dioxy[0];
            xypos[1] = dioxy[1];
        }
#endif
        halfedxy[0] = 16.0f;
        halfedxy[1] = 16.0f;

#ifdef GEVR
        /* Screen shape (gepc-ref D334): the N64 16:9 sprite fix (x0.75 =
         * (4/3)/(16/9)) for the 2D screen's aspect, so the stretched canvas
         * doesn't widen the crosshair. */
        if (portNativeAspect() > 0.0f) {
            halfedxy[0] = halfedxy[0] * ((4.0f / 3.0f) / portNativeAspect());
        } else
#endif
        if (get_screen_ratio() == SCREEN_RATIO_16_9) {
            halfedxy[0] = halfedxy[0] * 0.75f;
        }
#ifdef VERSION_EU
        halfedxy[1] = halfedxy[1] * g_GunSightAspectRatio;
#endif
        display_image_at_position(&sp54, xypos, halfedxy, 0x20, 0x20, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0x6E, (crosshairimage->level > 0), 0);
        *gdl = sp54;
    }
}


void inc_curplayer_hitcount_with_weapon(ITEM_IDS item, SHOT_REGISTER shot_register) {

    if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_PLAYER_STAT_HIT)) {
        g_playerPerm->shot_count[shot_register] = g_playerPerm->shot_count[shot_register]+1;
    }
}


s32 get_curplayer_shot_register(SHOT_REGISTER shot_register)
{
  return g_playerPerm->shot_count[shot_register];
}


void inc_cur_civilian_casualties(void)
{
    g_playerPerm->killed_civilians++;
}


s32 get_civilian_casualties(void)
{
#ifdef GEVR
    /* co-op (#241): the team's. A hostage counts against whoever shot it, and
     * a mission list asks as whichever player it runs as (Frigate's
     * "Unacceptable hostage casualties"). */
    if (gevrCoopActive())
    {
        s32 i, total = 0;
        for (i = 0; i < getPlayerCount(); i++)
        {
            total += g_playerPlayerData[i].killed_civilians;
        }
        return total;
    }
#endif
    return g_playerPerm->killed_civilians;
}


void increment_num_kills_display_text_in_MP(void)
{
    s8 buffer[256];
    s32 time_since_kill;
    s32 recent_kill_count;
    s32 mission_time;
    s32 unused; // needed this variable to match

    g_playerPerm->kill_count += 1;
    g_CurrentPlayer->kills_this_life += 1;

    if (getPlayerCount() < 2) { return; }

    mission_time = getMissiontimer();
    sprintf(&buffer, aSD, langGet(getStringID(LGUN, GUN_STR_DA_KILLCOUNT)), g_playerPerm->kill_count); // "kill count"

#if defined(VERSION_US) && !defined(BUGFIX_R1)
    hudmsgBottomShow(&buffer);
#else
    jp_hudmsgBottomShow(&buffer);
#endif

    if (g_playerPerm->kill_count >= 2)
    {
        time_since_kill = mission_time - g_CurrentPlayer->last_kill_time[0];
        if (g_playerPerm->max_time_between_kills < time_since_kill)
        {
            g_playerPerm->max_time_between_kills = time_since_kill;
        }

        if (time_since_kill < g_playerPerm->min_time_between_kills)
        {
            g_playerPerm->min_time_between_kills = time_since_kill;
        }
    }

    recent_kill_count = 1;
    g_CurrentPlayer->last_kill_time[3] = g_CurrentPlayer->last_kill_time[2];
    g_CurrentPlayer->last_kill_time[2] = g_CurrentPlayer->last_kill_time[1];
    g_CurrentPlayer->last_kill_time[1] = g_CurrentPlayer->last_kill_time[0];
    g_CurrentPlayer->last_kill_time[0] = mission_time;

    // I tried to turn this into a loop but it didn't match
    if (g_CurrentPlayer->last_kill_time[1] != -1 && (g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[1]) < 0x78)
    {
        recent_kill_count++;
        if ((g_CurrentPlayer->last_kill_time[2] != -1) && ((g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[2]) < 0x78))
        {
            recent_kill_count++;
            if ((g_CurrentPlayer->last_kill_time[3] != -1) && ((g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[3]) < 0x78))
            {
                recent_kill_count++;
            }
        }
    }

    if (g_playerPerm->most_killed_one_time < recent_kill_count)
    {
        g_playerPerm->most_killed_one_time = recent_kill_count;
    }
}



s32 get_curplay_killcount(void) {
    return g_playerPerm->kill_count;
}

void increment_num_times_killed_MwtGC(void){
    g_playerPerm->killed_gg_owner_count++;
}

s32 get_times_killed_mwtgx(void) {
    return g_playerPerm->killed_gg_owner_count;
}


void increment_num_deaths(void)
{
	char buffer[256];
    g_CurrentPlayer->deathcount = (s32) (g_CurrentPlayer->deathcount + 1);
    if (getPlayerCount() >= 2)
    {
        if (g_CurrentPlayer->deathcount == 1)
        {
            sprintf(buffer, langGet(getStringID(LGUN, GUN_STR_DB_DIEDONCE_LF))); //died once
        }
        else
        {
            sprintf(buffer, g_GunDeathCountFormat, langGet(getStringID(LGUN, GUN_STR_DC_DIED)), g_CurrentPlayer->deathcount, langGet(getStringID(LGUN, GUN_STR_DD_TIMES))); //died times
        }
#if defined(VERSION_JP) || defined(VERSION_EU) || defined(BUGFIX_R1)
		jp_hudmsgBottomShow(buffer);
#else
		hudmsgBottomShow(buffer);
#endif
    }
}


s32 get_curplayer_numdeaths(void) {
    return g_CurrentPlayer->deathcount;
}

void increment_num_suicides_display_MP(void) {
    char buffer[256];
    s32 time_diff;
    s32 recent_kill_count;
    s32 currentTime;

    g_CurrentPlayer->num_suicides += 1;
    if (getPlayerCount() >= 2) {

        currentTime = getMissiontimer();

        sprintf(&buffer, &aSD_0, langGet(getStringID(LGUN, GUN_STR_DE_SUICIDECOUNT)), g_CurrentPlayer->num_suicides); // "suicide count"

#if defined(VERSION_JP) || defined(VERSION_EU) || defined(BUGFIX_R1)
		jp_hudmsgBottomShow(&buffer);
#else
		hudmsgBottomShow(&buffer);
#endif

        if (g_playerPerm->kill_count >= 2) {
            time_diff = currentTime - g_CurrentPlayer->last_kill_time[0];
            if (g_playerPerm->max_time_between_kills < time_diff) {
                g_playerPerm->max_time_between_kills = time_diff;
            }
            if (time_diff < g_playerPerm->min_time_between_kills) {
                g_playerPerm->min_time_between_kills = time_diff;
            }
        }
        recent_kill_count = 1;
        g_CurrentPlayer->last_kill_time[3] = g_CurrentPlayer->last_kill_time[2];
        g_CurrentPlayer->last_kill_time[2] = g_CurrentPlayer->last_kill_time[1];
        g_CurrentPlayer->last_kill_time[1] = g_CurrentPlayer->last_kill_time[0];
        g_CurrentPlayer->last_kill_time[0] = currentTime;

        if ( g_CurrentPlayer->last_kill_time[1] != -1) {

            if ((g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[1]) < 0x78) {

                recent_kill_count += 1;

                if ((g_CurrentPlayer->last_kill_time[2] != -1) && ((g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[2]) < 0x78)) {

                    recent_kill_count += 1;

                    if ((g_CurrentPlayer->last_kill_time[3] != -1) && ((g_CurrentPlayer->last_kill_time[0] - g_CurrentPlayer->last_kill_time[3]) < 0x78)) {
                        recent_kill_count += 1;
                    }
                }
            }
        }

        if (g_playerPerm->most_killed_one_time < recent_kill_count) {
            g_playerPerm->most_killed_one_time = recent_kill_count;
        }
    }
}

s32 get_curplayer_numsuicides(void) {
    return g_CurrentPlayer->num_suicides;
}

/*
 * IDO emits scalar const objects to .data. The linker keeps this block directly
 * after gunfire's .rodata so these values retain their original ROM layout.
 */
#if VERSION_EU
const f32 g_GunScreenAspectRatio = 20.0f / 17.0f;
#else
const f32 g_GunScreenAspectRatio = 4.0f / 3.0f;
#endif
const f32 g_CasingSwitchScale = 0.10000001f;
const f32 g_PistolCasingHorizontalSpeed = 0.5333333f;
const f32 g_PistolCasingRotationScaleX = M_TAU_F;
const f32 g_PistolCasingRotationOffsetX = M_PI_F / 8.0f;
const f32 g_PistolCasingRotationScaleY = M_TAU_F;
const f32 g_PistolCasingRotationOffsetY = M_PI_F / 8.0f;
const f32 g_PistolCasingRotationScaleZ = M_TAU_F;
const f32 g_PistolCasingRotationOffsetZ = M_PI_F / 8.0f;
#if VERSION_EU
const f32 g_PistolCasingRandomDivisor = 931050.0f;
#else
const f32 g_PistolCasingRandomDivisor = 775875.0f;
#endif
const f32 g_PistolCasingGravity = 0.2777778f;
const f32 g_RifleCasingHorizontalSpeed = 1.4166666f;
const f32 g_RifleCasingVerticalSpeed = 1.6666666f;
const f32 g_RifleCasingRotationScaleX = M_TAU_F;
const f32 g_RifleCasingRotationOffsetX = M_PI_F / 8.0f;
const f32 g_RifleCasingRotationScaleY = M_TAU_F;
const f32 g_RifleCasingRotationOffsetY = M_PI_F / 8.0f;
const f32 g_RifleCasingRotationScaleZ = M_TAU_F;
const f32 g_RifleCasingRotationOffsetZ = M_PI_F / 8.0f;
#if VERSION_EU
const f32 g_RifleCasingRandomDivisor = 931050.0f;
#else
const f32 g_RifleCasingRandomDivisor = 775875.0f;
#endif
const f32 g_RifleCasingGravity = 0.2777778f;
const f32 g_CasingGravity = 0.2777778f;
const f32 g_CasingModelScale = 0.10000001f;
const f32 g_CasingMinMatrixTranslation = -30000.0f;
const f32 g_CasingMaxMatrixTranslation = 30000.0f;
#if VERSION_EU
const f32 g_GunSightAspectRatio = 25.0f / 21.0f;
#endif
