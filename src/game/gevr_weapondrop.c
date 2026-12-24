/*
 * Co-op & Horde Drop Weapon gameplay & sync state (Discussion #409).
 *
 * Implements:
 *  - Droppable check (gevrCanDropWeapon)
 *  - Zero-duping ammo transfer (loaded mag + VR manual reload stowed/racked
 *    rounds, or <= 1 clip / 1 unit from reserve; never conjures free ammo)
 *  - Dual-wield downgrade (drops only the active hand's copy)
 *  - Wall-safe forward toss via gunInitProjectileFromPlayer
 *  - Side table mapping WeaponObjRecord* -> exact transferred ammo, drop_id,
 *    dropper_slot, and the dropper's self-pickup rule: 1.5 s, then out of its reach
 *    once before walking back takes it (teammates pick up immediately)
 *  - Atomic host-mediated pickup & rest synchronization across Co-op, Horde,
 *    dedicated servers and local couch co-op.
 */
#include <ultra64.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bondinv.h"
#include "game/gun.h"
#include "game/objecthandler.h"
#include "game/player.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/bondview.h"
#include "game/matrixmath.h"
#include "game/gevr_weapondrop.h"
#include "net_game.h"
#include "system.h"

#define GEVR_PLAYER_DROPS_MAX   32
#define GEVR_DROP_CLAIM_RETRY_US 2000000ULL
#define GEVR_DROP_GLIDE_TICKS   18   /* a client's copy slides to the host's rest place in 0.3 s (as net_coop.c's guard guns) */

/* gevr_drop.h mirrors these for its engine-free tests: keep them the game's */
_Static_assert(GEVR_DROP_ITEM_UNARMED == ITEM_UNARMED && GEVR_DROP_ITEM_FIST == ITEM_FIST &&
               GEVR_DROP_ITEM_THROWKNIFE == ITEM_THROWKNIFE && GEVR_DROP_ITEM_WATCHLASER == ITEM_WATCHLASER &&
               GEVR_DROP_ITEM_GRENADE == ITEM_GRENADE && GEVR_DROP_ITEM_TIMEDMINE == ITEM_TIMEDMINE &&
               GEVR_DROP_ITEM_PROXIMITYMINE == ITEM_PROXIMITYMINE && GEVR_DROP_ITEM_REMOTEMINE == ITEM_REMOTEMINE &&
               GEVR_DROP_ITEM_TRIGGER == ITEM_TRIGGER && GEVR_DROP_ITEM_TASER == ITEM_TASER &&
               GEVR_DROP_ITEM_TANKSHELLS == ITEM_TANKSHELLS && GEVR_DROP_ITEM_BOMBCASE == ITEM_BOMBCASE &&
               GEVR_DROP_ITEM_TOKEN == ITEM_TOKEN, "gevr_drop.h's item numbers are bondconstants.h's");
_Static_assert(GEVR_DROP_GUN_SWITCH_LOWER == GUN_ANIM_STATE_SWITCH_LOWER && GEVR_DROP_GUN_SWITCH_RAISE == GUN_ANIM_STATE_SWITCH_RAISE &&
               GUN_ANIM_STATE_SWITCH_SWAP == GUN_ANIM_STATE_SWITCH_LOWER + 1 && GUN_ANIM_STATE_SWITCH_HOLD == GUN_ANIM_STATE_SWITCH_LOWER + 2,
               "gevr_drop.h's switch states are bondconstants.h's");

extern s32 g_gevrStereo;
extern s32 g_GlobalTimer;
extern int gevrCoopDowned(int player);   /* net_coop.c */
extern int netPlayerIsSpectator(int slot);
extern s32 lvlGetControlsLockedFlag(void);
extern enum PROP getPropForHeldItem(ITEM_IDS item);
extern s32 get_ammo_type_for_weapon(ITEM_IDS weapon);
extern WeaponStats *get_ptr_item_statistics(ITEM_IDS item);
extern ObjectRecord *create_new_item_instance_of_model(PROP modelnum, s32 weaponid);
extern void gunInitProjectileFromPlayer(ObjectRecord *obj, coord3d *targetpos, Mtxf *orient, coord3d *velocity, Mtxf *spin);
extern void gunInitProjectileObject(ObjectRecord *obj, coord3d *pos, StandTile *stan, Mtxf *matrix, coord3d *velocity, Mtxf *spin, PropRecord *owner);
extern void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection);
extern void objFreePermanently(ObjectRecord *obj, s32 freeprop);
extern void gevrCoopGunPlace(ObjectRecord *obj, const f32 pos[3], const f32 rot[9]);
extern StandTile *stanFindAtPoint(coord3d *pos, StandTile *hint);
extern void chrpropActivate(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
extern s32 bondinvDowngradeDualWeapon(ITEM_IDS item);
extern bool bondinvHasDualWeapon(ITEM_IDS right, ITEM_IDS left);
extern void bondinvRemoveWeaponAndPairs(ITEM_IDS item);
extern s32 gevrReloadTakeDroppedRounds(s32 hand, s32 item);
extern void gevrReloadClearDropped(s32 hand, s32 item);
extern int netIsActive(void);
extern int netIsHost(void);
extern int netGetLocalSlot(void);
extern int netSlotIsLocalHuman(int slot);
extern int gevrNativePauseOpen(void);
extern s32 get_max_ammo_for_type(s32 ammotype);
extern s32 check_cur_player_ammo_amount_in_inventory(s32 ammotype);
extern void propExecuteTickOperation(PropRecord *prop, TICKOP op);

/* Bridge into port/src/net/net_coop.c (wire serialization for NET_MSG_PLAYER_DROP) */
extern void gevrCoopSendPlayerDropReq(s32 slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3]);
extern void gevrCoopSendPlayerDropSpawn(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3]);
extern void gevrCoopSendPlayerDropRest(u16 drop_id, const f32 pos[3], const f32 rot[9]);
extern void gevrCoopSendPlayerDropTakeReq(s32 slot, u16 drop_id);
extern void gevrCoopSendPlayerDropTaken(u16 drop_id, u8 taker_slot);
extern void gevrCoopSendPlayerDropLies(s32 to, u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 rot[9]);
extern void gevrCoopSendPlayerDropLeft(s32 to, u16 drop_id);

typedef struct {
    u8 active;
    u8 taken;
    u8 rested_sent;
    u8 claim_pending;
    u8 rest_known;      /* a client: the host's rest place arrived (pos, rot) */
    u8 settled;         /* a client: the copy lies at the host's place */
    u8 gliding;         /* a client: still, sliding to the host's place */
    u8 left_reach;      /* the dropper has been out of its reach once since the cooldown (the host's call) */
    u8 dropper_slot;
    u8 item;
    s16 prop_id;
    u16 drop_id;
    u16 ammo_count;
    u64 cooldown_until_us;
    u64 claim_sent_us;
    WeaponObjRecord *wep;
    WeaponObjRecord *was_wep;
    s32 freed_timer;
    s32 glided_at;      /* g_GlobalTimer when the slide began */
    f32 pos[3];
    f32 rot[9];
    f32 from[3];
    f32 from_rot[9];
} GevrPlayerDrop;

static GevrPlayerDrop s_drops[GEVR_PLAYER_DROPS_MAX];
static u16 s_next_drop_id = 1;
static s32 s_applying_grant = 0;

void gevrPlayerDropReset(void)
{
    memset(s_drops, 0, sizeof(s_drops));
    s_next_drop_id = 1;
    s_applying_grant = 0;
}

static u16 gevrAllocDropId(void)
{
    u16 id = s_next_drop_id++;
    if (s_next_drop_id == 0) s_next_drop_id = 1;
    if (id == 0) id = s_next_drop_id++;
    return id;
}

static GevrPlayerDrop *gevrDropFindById(u16 drop_id)
{
    s32 i;
    if (drop_id == 0) return NULL;
    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        if (s_drops[i].active && s_drops[i].drop_id == drop_id)
        {
            return &s_drops[i];
        }
    }
    return NULL;
}

static GevrPlayerDrop *gevrDropFindByObj(ObjectRecord *obj)
{
    s32 i;
    if (obj == NULL) return NULL;
    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        if (!s_drops[i].active) continue;
        if ((ObjectRecord *)s_drops[i].wep == obj) return &s_drops[i];
        if ((ObjectRecord *)s_drops[i].was_wep == obj && s_drops[i].freed_timer == g_GlobalTimer)
            return &s_drops[i];
    }
    return NULL;
}

static GevrPlayerDrop *gevrDropAllocSlot(void)
{
    s32 i;
    s32 best = 0;
    u64 oldest = ~0ULL;

    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        if (!s_drops[i].active || s_drops[i].taken || s_drops[i].wep == NULL)
        {
            memset(&s_drops[i], 0, sizeof(s_drops[i]));
            return &s_drops[i];
        }
        if (s_drops[i].cooldown_until_us < oldest)
        {
            oldest = s_drops[i].cooldown_until_us;
            best = i;
        }
    }
    /* Evict oldest live drop cleanly if all 32 slots are occupied */
    if (s_drops[best].wep != NULL)
    {
        WeaponObjRecord *old = s_drops[best].wep;
        s_drops[best].wep = NULL;
        if (old->prop != NULL && old->prop->obj == (ObjectRecord *)old)
        {
            objFreePermanently((ObjectRecord *)old, 1);
        }
    }
    memset(&s_drops[best], 0, sizeof(s_drops[best]));
    return &s_drops[best];
}

static void gevrDropMakeOrientFromVel(const f32 vel[3], Mtxf *orient, Mtxf *spin)
{
    coord3d rot;
    f32 yaw = 0.0f;

    matrix_4x4_set_identity(orient);
    if (vel[0] * vel[0] + vel[2] * vel[2] > 1e-4f)
    {
        yaw = atan2f(vel[0], vel[2]);
    }
    rot.x = 0.0f;
    rot.y = yaw;
    rot.z = 0.0f;
    matrix_4x4_set_rotation_around_xyz(&rot, orient);

    /* Gentle tumble while tossed */
    rot.x = 0.04f;
    rot.y = 0.03f;
    rot.z = 0.02f;
    matrix_4x4_set_rotation_around_xyz(&rot, spin);
}

static GevrPlayerDrop *gevrDropSpawnProp(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo_count,
                                         const f32 pos[3], const f32 vel[3], s32 from_player_slot)
{
    WeaponObjRecord *wep;
    Mtxf orient, spin;
    coord3d targetpos, launchvel;
    GevrPlayerDrop *d;
    s32 prev;
    s32 use_player = -1;

    if (!gevrDropItemAllowed(item, prop_id)) return NULL;
    wep = (WeaponObjRecord *)create_new_item_instance_of_model((PROP)prop_id, item);
    if (wep == NULL || wep->prop == NULL) return NULL;

    /* Ensure inert collectible (never a live grenade or armed mine) */
    wep->timer = -1;
    wep->runtime_bitflags &= ~0x00000004u;
    wep->flags &= ~(u32)PROPFLAG_UNCOLLECTABLE;
    if (ammo_count == 0) wep->flags |= PROPFLAG_NO_AMMO;
    else wep->flags &= ~(u32)PROPFLAG_NO_AMMO;

    gevrDropMakeOrientFromVel(vel, &orient, &spin);
    targetpos.x = pos[0];
    targetpos.y = pos[1];
    targetpos.z = pos[2];
    launchvel.x = vel[0];
    launchvel.y = vel[1];
    launchvel.z = vel[2];

    if (from_player_slot >= 0 && from_player_slot < MAX_PLAYER_COUNT && g_playerPointers[from_player_slot] != NULL &&
        g_playerPointers[from_player_slot]->prop != NULL)
    {
        use_player = from_player_slot;
    }
    else if (dropper_slot < MAX_PLAYER_COUNT && g_playerPointers[dropper_slot] != NULL &&
             g_playerPointers[dropper_slot]->prop != NULL)
    {
        use_player = (s32)dropper_slot;
    }

    if (use_player >= 0)
    {
        prev = get_cur_playernum();
        set_cur_player(use_player);
        gunInitProjectileFromPlayer((ObjectRecord *)wep, &targetpos, &orient, &launchvel, &spin);
        set_cur_player(prev);
    }
    else
    {
        StandTile *tile = NULL;
        if (g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL)
        {
            tile = g_CurrentPlayer->prop->stan;
        }
        gunInitProjectileObject((ObjectRecord *)wep, &targetpos, tile, &orient, &launchvel, &spin, NULL);
    }

    if ((wep->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && wep->projectile != NULL)
    {
        /* Allow teammates to pick up immediately while dropper waits for 1.5s cooldown */
        wep->projectile->unk90 = 1;
        wep->projectile->ownerprop = NULL;
    }

    d = gevrDropFindById(drop_id);
    if (d == NULL) d = gevrDropAllocSlot();
    else if (d->wep != NULL && d->wep != wep)
    {
        WeaponObjRecord *old = d->wep;
        d->wep = NULL;
        if (old->prop != NULL && old->prop->obj == (ObjectRecord *)old)
            objFreePermanently((ObjectRecord *)old, 1);
    }

    d->active = 1;
    d->taken = 0;
    d->rested_sent = 0;
    d->claim_pending = 0;
    d->dropper_slot = dropper_slot;
    d->item = item;
    d->prop_id = prop_id;
    d->drop_id = drop_id;
    d->ammo_count = ammo_count;
    d->cooldown_until_us = sysGetMicroseconds() + GEVR_DROP_COOLDOWN_US;
    d->left_reach = 0;
    d->claim_sent_us = 0;
    d->wep = wep;
    d->was_wep = NULL;
    d->freed_timer = 0;
    d->pos[0] = wep->prop->pos.x;
    d->pos[1] = wep->prop->pos.y;
    d->pos[2] = wep->prop->pos.z;
    for (s32 r = 0; r < 3; r++)
        for (s32 c = 0; c < 3; c++)
            d->rot[r * 3 + c] = wep->mtx.m[r][c];
    return d;
}

/* A weapon switch under way in this hand: the request queued for its next tick (gun.c
 * gunRequestHandWeaponChange sets weapon_current_animation, gunfire.c starts it from idle)
 * or the lowering, swap, hold and raise. Not weapon_animation_trigger: every request sets
 * it and the game never clears it after the switch (gunfire.c reads it only mid-swap; only
 * an equip, currentPlayerEquipWeaponWrapper, resets it), so it says "a switch was asked for
 * once": a hand that had switched (a cycle, the wheel, a pickup, the drop's own switch)
 * could never drop again (#409). */
static s32 gevrHandSwitching(const struct hand *h)
{
    return gevrDropHandSwitching(h->weapon_current_animation, h->weapon_action_state);
}

/* down, or watching: a spectator's hands show the gun of whoever they follow, not one to drop */
static s32 gevrDropPlayerIdle(const struct player *pl)
{
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        if (g_playerPointers[i] == pl) return gevrCoopDowned(i) || netPlayerIsSpectator(i) || gevrSlotSpectating(i);
    }
    return 0;
}

s32 gevrCanDropWeapon(struct player *pl, s32 hand)
{
    s32 item;
    s32 prop_id;

    if (!gevrDropWeaponEnabled()) return 0;
    if (pl == NULL || pl->bonddead || pl->mpmenuon || lvlGetControlsLockedFlag()) return 0;
    /* not paused: the watch up (co-op's watch pause menu) or the native panel */
    if (pl->watch_animation_state != 0 || gevrNativePauseOpen()) return 0;
    /* not down, waiting for a teammate, nor watching, nor in the level's opening, before anyone plays (#443) */
    if (gevrDropPlayerIdle(pl)) return 0;
    if (g_CameraMode == CAMERAMODE_INTRO || g_CameraMode == CAMERAMODE_FADESWIRL || g_CameraMode == CAMERAMODE_SWIRL) return 0;
    /* in the tank the hand holds ITEM_TANKSHELLS, which gevrDropItemAllowed refuses */
    if (hand != GUNRIGHT && hand != GUNLEFT) return 0;
    if (gevrHandSwitching(&pl->hands[hand])) return 0;

    item = pl->hands[hand].weaponnum;
    prop_id = (s32)getPropForHeldItem((ITEM_IDS)item);
    return gevrDropItemAllowed(item, prop_id);
}

s32 gevrCanDropLocalWeapon(void)
{
    s32 slot;
    if (!gevrDropWeaponEnabled()) return 0;
    slot = netIsActive() ? netGetLocalSlot() : 0;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return 0;
    return gevrCanDropWeapon(g_playerPointers[slot], GUNRIGHT);
}

static ITEM_IDS gevrPickNextWeaponAfterDrop(ITEM_IDS dropped)
{
    s32 nextRight = (s32)dropped;
    s32 nextLeft = ITEM_UNARMED;

    bondinvCycleForward(&nextRight, &nextLeft, FALSE);
    if (nextRight != (s32)dropped && nextRight >= ITEM_UNARMED && nextRight < ITEM_BOMBCASE)
    {
        return (ITEM_IDS)nextRight;
    }
    if (bondinvHasInvItem(ITEM_FIST) || g_CurrentPlayer->equipallguns)
    {
        return ITEM_FIST;
    }
    return ITEM_UNARMED;
}

s32 gevrDropActiveWeapon(s32 playernum, s32 hand)
{
    struct player *pl;
    s32 prev;
    ITEM_IDS item;
    s32 prop_id;
    s32 has_dual_same;
    int drop_hand = hand;
    int downgrade_only = 0;
    s32 mag_rounds;
    s32 mag_before;
    s32 ammo_type;
    s32 mag_size;
    s32 reserve;
    WeaponStats *stats;
    GevrDropAmmoResult ammo_res;
    f32 pos[3], vel[3];
    f32 fx, fz;
    PropRecord *pprop;
    char hudmsg[64];

    if (!gevrDropWeaponEnabled()) return 0;
    if (playernum < 0 || playernum >= MAX_PLAYER_COUNT) return 0;
    /* this machine's own players only: a teammate's copy here has no say over its inventory */
    if (netIsActive() && !netSlotIsLocalHuman(playernum)) return 0;
    pl = g_playerPointers[playernum];
    if (!gevrCanDropWeapon(pl, hand)) return 0;

    prev = get_cur_playernum();
    set_cur_player(playernum);

    item = (ITEM_IDS)g_CurrentPlayer->hands[hand].weaponnum;
    prop_id = (s32)getPropForHeldItem(item);
    if (!gevrDropItemAllowed((int)item, (int)prop_id))
    {
        set_cur_player(prev);
        return 0;
    }

    has_dual_same = bondinvHasDualWeapon(item, item) ||
        (g_CurrentPlayer->hands[GUNRIGHT].weaponnum == item && g_CurrentPlayer->hands[GUNLEFT].weaponnum == item);
    gevrDropDualPlan(has_dual_same, hand, g_gevrStereo != 0, &drop_hand, &downgrade_only);
    if (g_CurrentPlayer->hands[drop_hand].weaponnum != item)
    {
        drop_hand = hand;
    }

    /* Pull any VR manual-reload racked/stowed rounds cleanly before computing transfer */
    mag_before = g_CurrentPlayer->hands[drop_hand].weapon_ammo_in_magazine;
    mag_rounds = gevrReloadTakeDroppedRounds(drop_hand, item);
    stats = get_ptr_item_statistics(item);
    ammo_type = get_ammo_type_for_weapon(item);
    mag_size = stats != NULL ? (s32)stats->MagSize : 0;
    reserve = ammo_type > 0 ? g_CurrentPlayer->ammoheldarr[ammo_type] : 0;

    ammo_res = gevrDropComputeAmmo((int)item, (int)ammo_type, (int)mag_size, (int)mag_rounds, (int)reserve);

    g_CurrentPlayer->hands[drop_hand].weapon_ammo_in_magazine = ammo_res.new_mag;
    if (ammo_type > 0)
    {
        g_CurrentPlayer->ammoheldarr[ammo_type] = ammo_res.new_reserve;
    }
    if (!ammo_res.keep_inventory_item)
    {
        gevrReloadClearDropped(drop_hand, item);
    }

    /* Compute gentle forward + slight upward toss in front of player */
    pprop = getCurrentPlayerProp();
    fx = g_CurrentPlayer->field_488.theta_transform.x;
    fz = g_CurrentPlayer->field_488.theta_transform.z;
    if (fx * fx + fz * fz < 1e-4f)
    {
        fx = 0.0f;
        fz = 1.0f;
    }
    if (pprop != NULL)
    {
        pos[0] = pprop->pos.x + fx * 42.0f;
        pos[1] = pprop->pos.y - 18.0f;
        pos[2] = pprop->pos.z + fz * 42.0f;
    }
    else
    {
        pos[0] = pos[1] = pos[2] = 0.0f;
    }
    vel[0] = fx * 6.5f;
    vel[1] = 3.2f;
    vel[2] = fz * 6.5f;

    /* Update inventory & switch dropped hand cleanly */
    if (!ammo_res.keep_inventory_item)
    {
        if (downgrade_only)
        {
            bondinvDowngradeDualWeapon(item);
            if (drop_hand == GUNLEFT)
            {
                gunRequestHandWeaponChange(GUNLEFT, ITEM_UNARMED, 1);
            }
            else
            {
                gunRequestHandWeaponChange(GUNRIGHT, ITEM_UNARMED, 1);
            }
        }
        else
        {
            bondinvRemoveWeaponAndPairs(item);
            if (drop_hand == GUNLEFT)
            {
                gunRequestHandWeaponChange(GUNLEFT, ITEM_UNARMED, 1);
            }
            else
            {
                ITEM_IDS next = gevrPickNextWeaponAfterDrop(item);
                gunRequestHandWeaponChange(GUNRIGHT, next, 1);
                if (!g_gevrStereo && g_CurrentPlayer->hands[GUNLEFT].weaponnum != ITEM_UNARMED)
                {
                    gunRequestHandWeaponChange(GUNLEFT, ITEM_UNARMED, 1);
                }
            }
        }
    }

    snprintf(hudmsg, sizeof(hudmsg), "Dropped %s\n", netItemName(item));
    HUDMESSAGEBOTTOM(hudmsg);
    sysLogPrintf(LOG_NOTE, "drop: player %d dropped %s (item %d, hand %d, %d rounds: magazine %d -> %d, pool %d -> %d, dual_down %d)",
                 playernum, netItemName(item), (int)item, drop_hand, ammo_res.drop_ammo, mag_before, ammo_res.new_mag,
                 reserve, ammo_type > 0 ? g_CurrentPlayer->ammoheldarr[ammo_type] : 0, downgrade_only);

    if (netIsHost())
    {
        u16 drop_id = gevrAllocDropId();
        GevrPlayerDrop *d = gevrDropSpawnProp(drop_id, (u8)playernum, (u8)item, (s16)prop_id,
                                              (u16)(ammo_res.drop_ammo > 0xFFFF ? 0xFFFF : ammo_res.drop_ammo),
                                              pos, vel, playernum);
        if (d != NULL)
        {
            sysLogPrintf(LOG_NOTE, "drop: drop %d of player %d (item %d, %d rounds) spawned at %.1f %.1f %.1f", drop_id,
                         playernum, (int)item, (int)d->ammo_count, d->pos[0], d->pos[1], d->pos[2]);
            gevrCoopSendPlayerDropSpawn(drop_id, (u8)playernum, (u8)item, (s16)prop_id, d->ammo_count, d->pos, vel);
        }
    }
    else
    {
        gevrCoopSendPlayerDropReq(playernum, (u8)item, (s16)prop_id,
                                  (u16)(ammo_res.drop_ammo > 0xFFFF ? 0xFFFF : ammo_res.drop_ammo),
                                  pos, vel);
    }

    set_cur_player(prev);
    return 1;
}

s32 gevrPlayerDropGetAmmo(WeaponObjRecord *wep, s32 *ammo_out)
{
    GevrPlayerDrop *d = gevrDropFindByObj((ObjectRecord *)wep);
    if (d == NULL) return 0;
    if (ammo_out != NULL) *ammo_out = (s32)d->ammo_count;
    return 1;
}

s32 gevrPlayerDropBlockedForPlayer(PropRecord *prop, s32 playernum)
{
    GevrPlayerDrop *d;
    if (prop == NULL || prop->obj == NULL) return 0;
    d = gevrDropFindByObj(prop->obj);
    if (d == NULL) return 0;
    if (d->taken) return 1;
    if (d->claim_pending) return 1;
    return gevrDropSelfPickupBlocked((int)d->dropper_slot, (int)playernum, sysGetMicroseconds(), d->cooldown_until_us,
                                     d->left_reach);
}

s32 gevrPlayerDropIsTracked(ObjectRecord *obj)
{
    return gevrDropFindByObj(obj) != NULL ? 1 : 0;
}

void gevrPlayerDropObjectFreed(ObjectRecord *obj)
{
    s32 i;
    if (obj == NULL) return;
    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        if (s_drops[i].active && (ObjectRecord *)s_drops[i].wep == obj)
        {
            s_drops[i].was_wep = s_drops[i].wep;
            s_drops[i].freed_timer = g_GlobalTimer;
            s_drops[i].wep = NULL;
        }
    }
}

/* Called from propobj.c objTickPlayer when a player is about to pick up prop.
 * Returns 1 if client deferred pickup to host (atomic claim in flight); 0 to proceed locally. */
s32 gevrPlayerDropHandleClientPickup(PropRecord *prop, s32 playernum)
{
    GevrPlayerDrop *d;

    if (s_applying_grant || prop == NULL || prop->obj == NULL) return 0;
    d = gevrDropFindByObj(prop->obj);
    if (d == NULL) return 0;
    if (netIsHost()) return 0;   /* host resolves pickup immediately */
    if (!d->claim_pending)
    {
        d->claim_pending = 1;
        d->claim_sent_us = sysGetMicroseconds();
        gevrCoopSendPlayerDropTakeReq(playernum, d->drop_id);
    }
    return 1;
}

/* Called from net_core.c netSendObjectPickup after propPickupByPlayer runs.
 * Returns 1 if obj was a tracked player-dropped weapon (handled here). */
s32 gevrPlayerDropOnTakenLocal(ObjectRecord *obj, s32 playernum)
{
    GevrPlayerDrop *d = gevrDropFindByObj(obj);
    if (d == NULL) return 0;
    if (!d->taken)
    {
        d->taken = 1;
        d->wep = d->was_wep = NULL;
        if (netIsHost())
        {
            gevrCoopSendPlayerDropTaken(d->drop_id, (u8)playernum);
            sysLogPrintf(LOG_NOTE, "drop: drop %d taken here by player %d (%d rounds)", d->drop_id, playernum, (int)d->ammo_count);
        }
    }
    return 1;
}

/* A client, each tick: a copy that has come to rest slides to where the host's lies
 * (never jumps), as net_coop.c's guard guns do after NET_COOP_GUN_REST. */
static void gevrDropClientGlide(GevrPlayerDrop *d)
{
    f32 pos[3], rot[9], t;
    s32 k;

    if (!d->rest_known || d->settled || d->wep == NULL || d->wep->prop == NULL) return;
    if ((d->wep->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->wep->projectile != NULL) return;   /* still flying */
    if (!d->gliding)
    {
        const PropRecord *prop = d->wep->prop;
        d->from[0] = prop->pos.x;
        d->from[1] = prop->pos.y;
        d->from[2] = prop->pos.z;
        for (s32 r = 0; r < 3; r++)
            for (s32 c = 0; c < 3; c++)
                d->from_rot[r * 3 + c] = d->wep->mtx.m[r][c];
        d->glided_at = g_GlobalTimer;
        d->gliding = 1;
    }
    t = (f32)(g_GlobalTimer - d->glided_at) / GEVR_DROP_GLIDE_TICKS;
    if (t >= 1.0f)
    {
        gevrCoopGunPlace((ObjectRecord *)d->wep, d->pos, d->rot);
        d->gliding = 0;
        sysLogPrintf(LOG_NOTE, "drop: drop %d: this copy now lies at %.1f %.1f %.1f", d->drop_id,
                     d->wep->prop->pos.x, d->wep->prop->pos.y, d->wep->prop->pos.z);
        d->settled = 1;
        return;
    }
    if (t < 0.0f) t = 0.0f;
    t = t * t * (3.0f - 2.0f * t);   /* eased */
    for (k = 0; k < 3; k++) pos[k] = d->from[k] + (d->pos[k] - d->from[k]) * t;
    for (k = 0; k < 9; k++) rot[k] = d->from_rot[k] + (d->rot[k] - d->from_rot[k]) * t;
    gevrCoopGunPlace((ObjectRecord *)d->wep, pos, rot);
}

void gevrPlayerDropTick(void)
{
    u64 now = sysGetMicroseconds();
    s32 i;

    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        GevrPlayerDrop *d = &s_drops[i];
        if (!d->active || d->taken) continue;

        if (netIsHost())
        {
            if (d->wep == NULL && d->freed_timer != g_GlobalTimer)
            {
                /* the host's copy went without a pickup (the weapon pool needed its slot, a
                 * blast): it goes from every screen too, nobody's (0xFF) */
                d->taken = 1;
                d->was_wep = NULL;
                sysLogPrintf(LOG_NOTE, "drop: drop %d freed on the host without a pickup, removed everywhere", d->drop_id);
                gevrCoopSendPlayerDropTaken(d->drop_id, 0xFF);
                continue;
            }
            if (!d->rested_sent && d->wep != NULL && d->wep->prop != NULL &&
                !(d->wep->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE))
            {
                d->pos[0] = d->wep->prop->pos.x;
                d->pos[1] = d->wep->prop->pos.y;
                d->pos[2] = d->wep->prop->pos.z;
                for (s32 r = 0; r < 3; r++)
                    for (s32 c = 0; c < 3; c++)
                        d->rot[r * 3 + c] = d->wep->mtx.m[r][c];
                d->rested_sent = 1;
                sysLogPrintf(LOG_NOTE, "drop: drop %d rests at %.1f %.1f %.1f", d->drop_id, d->pos[0], d->pos[1], d->pos[2]);
                gevrCoopSendPlayerDropRest(d->drop_id, d->pos, d->rot);
            }
            if (!d->left_reach && d->wep != NULL && d->wep->prop != NULL)
            {
                /* the dropper's own drop is theirs again once they have walked out of its reach
                 * (where the host sees them): every screen hears it, so all agree */
                const struct player *pl = d->dropper_slot < MAX_PLAYER_COUNT ? g_playerPointers[d->dropper_slot] : NULL;
                const PropRecord *pp = pl != NULL ? pl->prop : NULL;
                const ObjectRecord *obj = (const ObjectRecord *)d->wep;
                f32 dx = 0.0f, dy = 0.0f, dz = 0.0f;
                if (pp != NULL)
                {
                    dx = obj->runtime_pos.x - pp->pos.x;
                    dy = obj->runtime_pos.y - pp->pos.y;
                    dz = obj->runtime_pos.z - pp->pos.z;
                }
                if (gevrDropLeftReachStep(0, d->rested_sent, pp != NULL, now, d->cooldown_until_us, dx, dy, dz))
                {
                    d->left_reach = 1;
                    sysLogPrintf(LOG_NOTE, "drop: drop %d: player %d left its reach (%.0f away), theirs to take again",
                                 d->drop_id, (int)d->dropper_slot, sqrtf(dx * dx + dz * dz));
                    gevrCoopSendPlayerDropLeft(-1, d->drop_id);
                }
            }
        }
        else
        {
            if (d->claim_pending && now - d->claim_sent_us > GEVR_DROP_CLAIM_RETRY_US)
            {
                d->claim_pending = 0;
            }
            gevrDropClientGlide(d);
        }
    }
}

void gevrPlayerDropSendRoster(s32 to)
{
    s32 i;
    if (!netIsHost()) return;
    for (i = 0; i < GEVR_PLAYER_DROPS_MAX; i++)
    {
        const GevrPlayerDrop *d = &s_drops[i];
        if (!d->active || d->taken || d->wep == NULL || d->wep->prop == NULL) continue;
        {
            f32 pos[3], rot[9];
            pos[0] = d->wep->prop->pos.x;
            pos[1] = d->wep->prop->pos.y;
            pos[2] = d->wep->prop->pos.z;
            for (s32 r = 0; r < 3; r++)
                for (s32 c = 0; c < 3; c++)
                    rot[r * 3 + c] = d->wep->mtx.m[r][c];
            gevrCoopSendPlayerDropLies(to, d->drop_id, d->dropper_slot, d->item, d->prop_id, d->ammo_count, pos, rot);
            if (d->left_reach) gevrCoopSendPlayerDropLeft(to, d->drop_id);
        }
    }
}

/* Network event handlers invoked by port/src/net/net_coop.c */
void gevrPlayerDropOnNetReq(s32 slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3])
{
    u16 drop_id;
    GevrPlayerDrop *d;

    if (!netIsHost() || !gevrDropWeaponEnabled()) return;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    if (netPlayerIsSpectator(slot))   /* an older version's: it holds nothing of its own */
    {
        sysLogPrintf(LOG_NOTE, "drop: player %d is watching: nothing to drop", slot);
        return;
    }
    if (!gevrDropItemAllowed((int)item, (int)prop_id)) return;
    if ((s32)getPropForHeldItem((ITEM_IDS)item) != (s32)prop_id) return;
    {
        /* the dropper's own count (owner-authoritative), but never more than its ammo type holds */
        s32 ammo_type = get_ammo_type_for_weapon((ITEM_IDS)item);
        s32 cap = ammo_type > 0 ? get_max_ammo_for_type(ammo_type) : 0;
        if (cap < 1) cap = 1;
        if (ammo_type <= 0) ammo = 0;
        else if ((s32)ammo > cap) ammo = (u16)cap;
    }

    drop_id = gevrAllocDropId();
    d = gevrDropSpawnProp(drop_id, (u8)slot, item, prop_id, ammo, pos, vel, slot);
    if (d != NULL)
    {
        sysLogPrintf(LOG_NOTE, "drop: drop %d of player %d (item %d, %d rounds) spawned at %.1f %.1f %.1f", drop_id,
                     slot, (int)item, (int)ammo, d->pos[0], d->pos[1], d->pos[2]);
        gevrCoopSendPlayerDropSpawn(drop_id, (u8)slot, item, prop_id, ammo, d->pos, vel);
    }
}

void gevrPlayerDropOnNetSpawn(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3])
{
    if (netIsHost()) return;
    if (drop_id == 0 || !gevrDropItemAllowed((int)item, (int)prop_id)) return;
    if (gevrDropSpawnProp(drop_id, dropper_slot, item, prop_id, ammo, pos, vel, -1) != NULL)
        sysLogPrintf(LOG_NOTE, "drop: drop %d of player %d (item %d, %d rounds) spawned here, as on the host",
                     drop_id, dropper_slot, (int)item, (int)ammo);
}

void gevrPlayerDropOnNetRest(u16 drop_id, const f32 pos[3], const f32 rot[9])
{
    GevrPlayerDrop *d;
    if (netIsHost()) return;
    d = gevrDropFindById(drop_id);
    if (d == NULL || d->taken || d->wep == NULL || d->wep->prop == NULL) return;
    memcpy(d->pos, pos, sizeof(d->pos));
    memcpy(d->rot, rot, sizeof(d->rot));
    /* once this copy is still it slides there (gevrDropClientGlide), never jumps */
    d->rest_known = 1;
    d->settled = 0;
    d->gliding = 0;
}

void gevrPlayerDropOnNetLies(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 rot[9])
{
    WeaponObjRecord *wep;
    GevrPlayerDrop *d;

    if (netIsHost() || drop_id == 0 || !gevrDropItemAllowed((int)item, (int)prop_id)) return;
    d = gevrDropFindById(drop_id);
    if (d != NULL && d->taken) return;
    if (d != NULL && d->wep != NULL && d->wep->prop != NULL)
    {
        /* already here: it slides to the host's place */
        memcpy(d->pos, pos, sizeof(d->pos));
        memcpy(d->rot, rot, sizeof(d->rot));
        d->rest_known = 1;
        d->settled = 0;
        d->gliding = 0;
        return;
    }

    wep = (WeaponObjRecord *)create_new_item_instance_of_model((PROP)prop_id, item);
    if (wep == NULL || wep->prop == NULL) return;
    wep->timer = -1;
    wep->runtime_bitflags &= ~0x00000004u;
    wep->flags &= ~(u32)PROPFLAG_UNCOLLECTABLE;
    if (ammo == 0) wep->flags |= PROPFLAG_NO_AMMO;
    else wep->flags &= ~(u32)PROPFLAG_NO_AMMO;
    chrpropActivate(wep->prop);
    chrpropEnable(wep->prop);
    gevrCoopGunPlace((ObjectRecord *)wep, pos, rot);

    d = gevrDropAllocSlot();
    d->active = 1;
    d->taken = 0;
    d->dropper_slot = dropper_slot;
    d->item = item;
    d->prop_id = prop_id;
    d->drop_id = drop_id;
    d->ammo_count = ammo;
    d->cooldown_until_us = 0; /* already resting on floor for late joiner */
    d->left_reach = 0;        /* the host's NET_PLAYER_DROP_LEFT follows if its dropper has left it */
    d->rest_known = 1;
    d->settled = 1;
    d->wep = wep;
    memcpy(d->pos, pos, sizeof(d->pos));
    memcpy(d->rot, rot, sizeof(d->rot));
}

void gevrPlayerDropOnNetTakeReq(s32 slot, u16 drop_id)
{
    GevrPlayerDrop *d;

    if (!netIsHost() || slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    d = gevrDropFindById(drop_id);
    if (d == NULL || d->taken)
    {
        /* Already taken: tell clients to despawn if any stale copy lingers */
        if (d != NULL) gevrCoopSendPlayerDropTaken(drop_id, 0xFF);
        return;
    }
    if (gevrDropSelfPickupBlocked((int)d->dropper_slot, slot, sysGetMicroseconds(), d->cooldown_until_us, d->left_reach))
    {
        sysLogPrintf(LOG_NOTE, "drop: drop %d refused to player %d: its dropper has not walked away from it yet", drop_id, slot);
        return;
    }

    d->taken = 1;
    if (d->wep != NULL)
    {
        WeaponObjRecord *old = d->wep;
        d->wep = NULL;
        if (old->prop != NULL && old->prop->obj == (ObjectRecord *)old)
        {
            objFreePermanently((ObjectRecord *)old, 1);
        }
    }
    sysLogPrintf(LOG_NOTE, "drop: drop %d given to player %d", drop_id, slot);
    gevrCoopSendPlayerDropTaken(drop_id, (u8)slot);
}

/* a client: the host saw this drop's dropper leave its reach; walking back over it takes it */
void gevrPlayerDropOnNetLeft(u16 drop_id)
{
    GevrPlayerDrop *d;

    if (netIsHost()) return;
    d = gevrDropFindById(drop_id);
    if (d == NULL || d->taken || d->left_reach) return;
    d->left_reach = 1;
    d->cooldown_until_us = 0;   /* the host counted the cooldown before it said so */
    sysLogPrintf(LOG_NOTE, "drop: drop %d: player %d left its reach, as on the host", drop_id, (int)d->dropper_slot);
}

void gevrPlayerDropOnNetTaken(u16 drop_id, u8 taker_slot)
{
    GevrPlayerDrop *d;

    if (netIsHost()) return;
    d = gevrDropFindById(drop_id);
    if (d == NULL || d->taken) return;

    if (d->wep != NULL && d->wep->prop != NULL && d->wep->prop->obj == (ObjectRecord *)d->wep)
    {
        PropRecord *prop = d->wep->prop;
        if (taker_slot < MAX_PLAYER_COUNT && netSlotIsLocalHuman((int)taker_slot))
        {
            /* the host gave it to this machine's player: the gun and exactly its rounds
             * (propobj.c ammo_collected_from_weapon asks gevrPlayerDropGetAmmo), and the
             * copy goes from the floor here as the pickup's tick operation says */
            s32 prev = get_cur_playernum();
            s32 type = get_ammo_type_for_weapon((ITEM_IDS)d->item), before, after;
            TICKOP op;
            set_cur_player((s32)taker_slot);
            before = type > 0 ? check_cur_player_ammo_amount_in_inventory(type) : 0;
            s_applying_grant = 1;
            op = propPickupByPlayer(prop, TRUE);
            s_applying_grant = 0;
            after = type > 0 ? check_cur_player_ammo_amount_in_inventory(type) : 0;
            d->taken = 1;
            d->wep = NULL;
            if (op != TICKOP_NONE)
                propExecuteTickOperation(prop, op);   /* as propsTickPlayer does after a pickup */
            else if (op == TICKOP_NONE && prop->obj != NULL)
                objFreePermanently(prop->obj, 1);   /* refused here after all: never left lying for a second pickup */
            set_cur_player(prev);
            sysLogPrintf(LOG_NOTE, "drop: drop %d granted to player %d (%d rounds), pool %d -> %d", drop_id, taker_slot,
                         (int)d->ammo_count, before, after);
        }
        else
        {
            d->taken = 1;
            d->wep = NULL;
            objFreePermanently((ObjectRecord *)prop->obj, 1);
            sysLogPrintf(LOG_NOTE, "drop: drop %d taken by player %d: this copy goes", drop_id, taker_slot);
        }
    }
    d->taken = 1;
    d->claim_pending = 0;
    d->wep = d->was_wep = NULL;
}
