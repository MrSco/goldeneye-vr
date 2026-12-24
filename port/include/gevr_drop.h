/*
 * Pure weapon-drop rules, zero-duping ammo math, the dropper's self-pickup rule
 * and contextual touch visibility (Discussion #409).
 *
 * No N64/engine headers: compiled directly by both src/game/gevr_weapondrop.c
 * and native unit tests in port/tests/.
 */
#ifndef GEVR_DROP_H
#define GEVR_DROP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Item IDs mirrored from src/bondconstants.h for standalone native tests */
enum {
    GEVR_DROP_ITEM_UNARMED = 0,
    GEVR_DROP_ITEM_FIST = 1,
    GEVR_DROP_ITEM_THROWKNIFE = 3,
    GEVR_DROP_ITEM_WATCHLASER = 23,
    GEVR_DROP_ITEM_GRENADE = 26,
    GEVR_DROP_ITEM_TIMEDMINE = 27,
    GEVR_DROP_ITEM_PROXIMITYMINE = 28,
    GEVR_DROP_ITEM_REMOTEMINE = 29,
    GEVR_DROP_ITEM_TRIGGER = 30,
    GEVR_DROP_ITEM_TASER = 31,
    GEVR_DROP_ITEM_TANKSHELLS = 32,
    GEVR_DROP_ITEM_BOMBCASE = 33,
    GEVR_DROP_ITEM_TOKEN = 88
};

/* 1.5 seconds self-pickup cooldown for the dropper (teammates pick up immediately). */
#define GEVR_DROP_COOLDOWN_US    1500000ULL
#define GEVR_DROP_COOLDOWN_TICKS 90

/* A walk-over pickup's reach (propobj.c objTickPlayer, no magnet): 100 units across, 200 up or down. */
#define GEVR_DROP_REACH_XZ       100.0f
#define GEVR_DROP_REACH_Y        200.0f

/* VR controller chord hold duration: Grip + B (right) / Grip + Y (left) = 0.45 s. */
#define GEVR_DROP_VR_CHORD_MS    450u

static inline int gevrDropItemIsConsumableStack(int item)
{
    return item == GEVR_DROP_ITEM_THROWKNIFE
        || item == GEVR_DROP_ITEM_GRENADE
        || item == GEVR_DROP_ITEM_TIMEDMINE
        || item == GEVR_DROP_ITEM_PROXIMITYMINE
        || item == GEVR_DROP_ITEM_REMOTEMINE;
}

/* Whether an item with model prop_id (from getPropForHeldItem) may be dropped.
 * Rejects unarmed, fist, watch laser, trigger, taser, tank shells, mission gadgets
 * (>= ITEM_BOMBCASE), ITEM_TOKEN, and items without a world prop model. */
static inline int gevrDropItemAllowed(int item, int prop_id)
{
    if (prop_id < 0) return 0;
    if (item <= GEVR_DROP_ITEM_UNARMED || item >= GEVR_DROP_ITEM_BOMBCASE) return 0;
    if (item == GEVR_DROP_ITEM_FIST
        || item == GEVR_DROP_ITEM_WATCHLASER
        || item == GEVR_DROP_ITEM_TRIGGER
        || item == GEVR_DROP_ITEM_TASER
        || item == GEVR_DROP_ITEM_TANKSHELLS
        || item == GEVR_DROP_ITEM_TOKEN) {
        return 0;
    }
    return 1;
}

typedef struct {
    int drop_ammo;           /* exact rounds/units placed into the dropped prop */
    int new_mag;             /* rounds left in the dropper's hand magazine */
    int new_reserve;         /* rounds left in the dropper's ammoheldarr[ammo_type] */
    int keep_inventory_item; /* 1 for throwable/mine stacks when units remain; 0 for guns */
} GevrDropAmmoResult;

/*
 * Zero-duping ammo transfer calculation.
 * Invariant: drop_ammo + new_mag + new_reserve == max(0, rounds_in_mag) + max(0, reserve_ammo)
 * whenever ammo_type > 0. Never conjures free ammo.
 */
static inline GevrDropAmmoResult gevrDropComputeAmmo(int item, int ammo_type, int mag_size,
                                                     int rounds_in_mag, int reserve_ammo)
{
    GevrDropAmmoResult r;
    if (rounds_in_mag < 0) rounds_in_mag = 0;
    if (reserve_ammo < 0) reserve_ammo = 0;

    r.drop_ammo = 0;
    r.new_mag = 0;
    r.new_reserve = reserve_ammo;
    r.keep_inventory_item = 0;

    if (ammo_type <= 0) {
        return r;
    }

    if (gevrDropItemIsConsumableStack(item)) {
        int total = rounds_in_mag + reserve_ammo;
        if (total > 0) {
            r.drop_ammo = 1;
            int remain = total - 1;
            if (remain > 0) {
                r.new_mag = 1;
                r.new_reserve = remain - 1;
                r.keep_inventory_item = 1;
            } else {
                r.new_mag = 0;
                r.new_reserve = 0;
                r.keep_inventory_item = 0;
            }
        }
        return r;
    }

    if (mag_size > 0 && rounds_in_mag > 0) {
        r.drop_ammo = rounds_in_mag;
        r.new_mag = 0;
        r.new_reserve = reserve_ammo;
    } else {
        int want = mag_size > 0 ? mag_size : 1;
        int take = reserve_ammo < want ? reserve_ammo : want;
        r.drop_ammo = take;
        r.new_mag = 0;
        r.new_reserve = reserve_ammo - take;
    }
    return r;
}

/* Is a player dx, dy, dz from a lying gun (gun minus player) within a walk-over pickup's reach? */
static inline int gevrDropInReach(float dx, float dy, float dz)
{
    return dx * dx + dz * dz <= GEVR_DROP_REACH_XZ * GEVR_DROP_REACH_XZ
        && dy >= -GEVR_DROP_REACH_Y && dy <= GEVR_DROP_REACH_Y;
}

/* The dropper's own drop: refused until the 1.5 s cooldown has passed AND the dropper has
 * since been out of its reach once (left_reach, the host's call). Standing still after a
 * drop never takes it back; walking away and back does. Teammates (picker_slot !=
 * dropper_slot) are never blocked. */
static inline int gevrDropSelfPickupBlocked(int dropper_slot, int picker_slot,
                                            uint64_t now_us, uint64_t cooldown_until_us, int left_reach)
{
    if (dropper_slot < 0 || picker_slot < 0) return 0;
    if (dropper_slot != picker_slot) return 0;
    if (now_us < cooldown_until_us) return 1;
    return left_reach ? 0 : 1;
}

/* The host, each tick, for a drop whose dropper has not yet left it: has the dropper now?
 * Counted only once the gun lies still (at_rest) and the cooldown has passed, with the
 * dropper in the match (dropper_here); dx, dy, dz = gun minus dropper. Once 1, stays 1. */
static inline int gevrDropLeftReachStep(int left_reach, int at_rest, int dropper_here, uint64_t now_us,
                                        uint64_t cooldown_until_us, float dx, float dy, float dz)
{
    if (left_reach) return 1;
    if (!at_rest || !dropper_here || now_us < cooldown_until_us) return 0;
    return gevrDropInReach(dx, dy, dz) ? 0 : 1;
}

/* A hand's weapon switch states, mirrored from bondconstants.h GUN_ANIMATION_STATE_IDS
 * (gevr_weapondrop.c asserts they match). */
enum {
    GEVR_DROP_GUN_SWITCH_LOWER = 5,
    GEVR_DROP_GUN_SWITCH_RAISE = 8
};

/* Is a weapon switch under way in a hand: queued (current_animation, the hand's next state)
 * or lowering, swapping, holding or raising (action_state)? The drop waits for it. Never
 * the hand's weapon_animation_trigger, which the game leaves set after a switch (#409). */
static inline int gevrDropHandSwitching(int current_animation, int action_state)
{
    return current_animation == GEVR_DROP_GUN_SWITCH_LOWER
        || (action_state >= GEVR_DROP_GUN_SWITCH_LOWER && action_state <= GEVR_DROP_GUN_SWITCH_RAISE);
}

/* Contextual touch DROP button visibility: shown ONLY during gameplay when Drop Weapon
 * is enabled for the active mode and the local player holds a droppable weapon. */
static inline int gevrTouchDropVisible(int in_menu, int drop_enabled, int can_drop_held)
{
    return (!in_menu && drop_enabled && can_drop_held) ? 1 : 0;
}

/* Dual-wield downgrade plan:
 * - If holding a dual pair of the same weapon: downgrade dual -> single (drop only one copy).
 *   On flat screens, drop GUNLEFT (1) so GUNRIGHT (0) stays seamlessly armed.
 *   In VR, drop the requested hand (0 or 1), keeping the other hand's copy. */
static inline void gevrDropDualPlan(int has_dual_same, int hand, int is_vr,
                                    int *drop_hand_out, int *downgrade_only_out)
{
    if (has_dual_same) {
        if (downgrade_only_out) *downgrade_only_out = 1;
        if (drop_hand_out) *drop_hand_out = is_vr ? (hand ? 1 : 0) : 1;
    } else {
        if (downgrade_only_out) *downgrade_only_out = 0;
        if (drop_hand_out) *drop_hand_out = hand ? 1 : 0;
    }
}

#ifdef __cplusplus
}
#endif

#endif /* GEVR_DROP_H */
