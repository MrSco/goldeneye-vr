/*
 * Native unit tests for Discussion #409 (Drop Weapon):
 *  - Droppable item filtering
 *  - Zero-duping ammo transfer (loaded mag, empty mag + reserve, 0/0, throwable/mine, ammo-less)
 *  - Dual-wield downgrade plan (flat & VR)
 *  - The dropper's own drop: 1.5 s, then out of its reach once (standing still never
 *    takes it back, walking away and back does) vs immediate teammate pickup
 *  - Contextual touch DROP visibility helper
 *  - NetMatchConfig drop_weapon rule helper
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "gevr_drop.h"
#include "net_rules.h"

static void check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        exit(1);
    }
}

int main(void)
{
    /* 1. Host rule helper: ON in Co-op (1) and Horde (2), OFF in Deathmatch (0) */
    check(!netDropWeaponRuleActive(0, 1), "Deathmatch ignores drop_weapon=1");
    check(!netDropWeaponRuleActive(0, 0), "Deathmatch drop_weapon=0");
    check(netDropWeaponRuleActive(1, 1), "Co-op drop_weapon=1 active");
    check(!netDropWeaponRuleActive(1, 0), "Co-op drop_weapon=0 inactive");
    check(netDropWeaponRuleActive(2, 1), "Horde drop_weapon=1 active");
    check(!netDropWeaponRuleActive(2, 0), "Horde drop_weapon=0 inactive");

    /* 2. Droppable item filter */
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_UNARMED, 10), "unarmed rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_FIST, 10), "fist rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_WATCHLASER, 10), "watch laser rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_TRIGGER, 10), "trigger rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_TASER, 10), "taser rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_TANKSHELLS, 10), "tank shells rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_BOMBCASE, 10), "bombcase rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_BOMBCASE + 5, 10), "mission gadgets >= bombcase rejected");
    check(!gevrDropItemAllowed(GEVR_DROP_ITEM_TOKEN, 10), "token rejected");
    check(!gevrDropItemAllowed(8 /* ITEM_AK47 */, -1), "missing world prop rejected");
    check(gevrDropItemAllowed(4 /* ITEM_WPPK */, 5), "PP7 droppable");
    check(gevrDropItemAllowed(8 /* ITEM_AK47 */, 12), "KF7 droppable");
    check(gevrDropItemAllowed(2 /* ITEM_KNIFE */, 3), "hunting knife droppable");
    check(gevrDropItemAllowed(GEVR_DROP_ITEM_THROWKNIFE, 4), "throwing knife droppable");
    check(gevrDropItemAllowed(GEVR_DROP_ITEM_GRENADE, 20), "grenade droppable");
    check(gevrDropItemAllowed(GEVR_DROP_ITEM_REMOTEMINE, 21), "remote mine droppable");

    /* 3. Zero-duping ammo calculation */
    {
        /* Loaded magazine: transfer exact rounds_in_mag, keep reserve intact */
        GevrDropAmmoResult r = gevrDropComputeAmmo(8 /* AK47 */, 3 /* RIFLE */, 30, 17, 60);
        check(r.drop_ammo == 17 && r.new_mag == 0 && r.new_reserve == 60 && !r.keep_inventory_item,
              "loaded mag transfers exact rounds_in_mag");
        check(r.drop_ammo + r.new_mag + r.new_reserve == 17 + 60, "loaded mag conservation");

        /* Empty magazine with ample reserve: transfer up to 1 clip from reserve */
        r = gevrDropComputeAmmo(8 /* AK47 */, 3 /* RIFLE */, 30, 0, 45);
        check(r.drop_ammo == 30 && r.new_mag == 0 && r.new_reserve == 15 && !r.keep_inventory_item,
              "empty mag takes 1 clip from reserve");
        check(r.drop_ammo + r.new_mag + r.new_reserve == 45, "empty mag full clip conservation");

        /* Empty magazine with partial reserve (< 1 clip): transfer exact remaining reserve */
        r = gevrDropComputeAmmo(8 /* AK47 */, 3 /* RIFLE */, 30, 0, 11);
        check(r.drop_ammo == 11 && r.new_mag == 0 && r.new_reserve == 0 && !r.keep_inventory_item,
              "empty mag with partial reserve transfers exact reserve");

        /* Empty magazine + 0 reserve: drops with 0 ammo (never conjures free ammo!) */
        r = gevrDropComputeAmmo(8 /* AK47 */, 3 /* RIFLE */, 30, 0, 0);
        check(r.drop_ammo == 0 && r.new_mag == 0 && r.new_reserve == 0 && !r.keep_inventory_item,
              "empty mag + 0 reserve drops with 0 ammo");

        /* Ammo-less weapon (hunting knife / laser) */
        r = gevrDropComputeAmmo(2 /* KNIFE */, 0, 0, 0, 0);
        check(r.drop_ammo == 0 && r.new_mag == 0 && r.new_reserve == 0 && !r.keep_inventory_item,
              "ammo-less weapon drops with 0 ammo");

        /* Throwable / mine stack: 3 grenades (1 in hand + 2 reserve) -> drops 1, keeps 2 (1+1) */
        r = gevrDropComputeAmmo(GEVR_DROP_ITEM_GRENADE, 10, 1, 1, 2);
        check(r.drop_ammo == 1 && r.new_mag == 1 && r.new_reserve == 1 && r.keep_inventory_item == 1,
              "grenade stack drops 1 and retains remaining 2");
        check(r.drop_ammo + r.new_mag + r.new_reserve == 3, "grenade stack conservation");

        /* Throwable / mine stack: mag 0, reserve 2 -> drops 1, keeps 1 (1+0) */
        r = gevrDropComputeAmmo(GEVR_DROP_ITEM_REMOTEMINE, 11, 0, 0, 2);
        check(r.drop_ammo == 1 && r.new_mag == 1 && r.new_reserve == 0 && r.keep_inventory_item == 1,
              "mine stack with empty hand deducts 1 from reserve and retains 1");

        /* Last grenade (1 in hand + 0 reserve) -> drops 1, removes from inventory */
        r = gevrDropComputeAmmo(GEVR_DROP_ITEM_GRENADE, 10, 1, 1, 0);
        check(r.drop_ammo == 1 && r.new_mag == 0 && r.new_reserve == 0 && r.keep_inventory_item == 0,
              "last grenade drops 1 and removes item from inventory");

        /* 0 grenades -> drops 0, removes from inventory */
        r = gevrDropComputeAmmo(GEVR_DROP_ITEM_GRENADE, 10, 1, 0, 0);
        check(r.drop_ammo == 0 && r.new_mag == 0 && r.new_reserve == 0 && r.keep_inventory_item == 0,
              "0 grenades drops 0");
    }

    /* 4. Dual-wield downgrade plan */
    {
        int dropHand = -1, downgradeOnly = -1;
        gevrDropDualPlan(1, 0 /* GUNRIGHT */, 0 /* flat */, &dropHand, &downgradeOnly);
        check(downgradeOnly == 1 && dropHand == 1 /* GUNLEFT */, "flat dual-wield drops left copy and downgrades");

        gevrDropDualPlan(1, 0 /* GUNRIGHT */, 1 /* VR */, &dropHand, &downgradeOnly);
        check(downgradeOnly == 1 && dropHand == 0 /* GUNRIGHT */, "VR dual-wield drops requested right hand");

        gevrDropDualPlan(1, 1 /* GUNLEFT */, 1 /* VR */, &dropHand, &downgradeOnly);
        check(downgradeOnly == 1 && dropHand == 1 /* GUNLEFT */, "VR dual-wield drops requested left hand");

        gevrDropDualPlan(0, 0 /* GUNRIGHT */, 0 /* flat */, &dropHand, &downgradeOnly);
        check(downgradeOnly == 0 && dropHand == 0 /* GUNRIGHT */, "single weapon removes item completely");
    }

    /* 5. The dropper's own drop: the cooldown, then out of reach once */
    {
        const uint64_t t0 = 10000000ULL;
        const uint64_t until = t0 + GEVR_DROP_COOLDOWN_US;
        check(gevrDropSelfPickupBlocked(0, 0, t0, until, 0) == 1, "dropper blocked at 0ms");
        check(gevrDropSelfPickupBlocked(0, 0, t0 + 750000ULL, until, 0) == 1, "dropper blocked at 750ms");
        check(gevrDropSelfPickupBlocked(0, 0, until - 1ULL, until, 1) == 1, "dropper blocked at 1499.999ms, even out of reach");
        check(gevrDropSelfPickupBlocked(0, 0, until, until, 0) == 1, "dropper still blocked after 1500ms until it walks away");
        check(gevrDropSelfPickupBlocked(0, 0, until, until, 1) == 0, "dropper allowed after 1500ms once it walked away");
        check(gevrDropSelfPickupBlocked(0, 1, t0, until, 0) == 0, "teammate picks up immediately at 0ms");
        check(gevrDropSelfPickupBlocked(2, 3, t0 + 1000ULL, until, 0) == 0, "other teammate picks up immediately");

        /* the reach: propobj.c objTickPlayer's walk-over pickup, 100 across and 200 up or down */
        check(gevrDropInReach(100.0f, 0.0f, 0.0f) && gevrDropInReach(60.0f, -200.0f, 80.0f), "in reach at its edge");
        check(!gevrDropInReach(100.5f, 0.0f, 0.0f) && !gevrDropInReach(0.0f, 200.5f, 0.0f) && !gevrDropInReach(71.0f, 0.0f, 71.0f),
              "out of reach past it");
    }

    /* 5b. The host's tick, played over time (60 ticks a second): where the dropper stands */
    {
        const uint64_t t0 = 50000000ULL, tick = 16667ULL;
        const uint64_t until = t0 + GEVR_DROP_COOLDOWN_US;
        int left = 0, took = 0, blockedAll = 1;
        uint64_t now;

        /* standing still 30 units off it for 5 s: never theirs again */
        for (now = t0; now < t0 + 5000000ULL; now += tick)
        {
            left = gevrDropLeftReachStep(left, 1, 1, now, until, 30.0f, -10.0f, 0.0f);
            blockedAll &= gevrDropSelfPickupBlocked(1, 1, now, until, left);
        }
        check(!left && blockedAll, "standing still for 5 s never takes the drop back");

        /* a teammate standing there takes it at once */
        check(gevrDropSelfPickupBlocked(1, 2, t0, until, 0) == 0, "a teammate takes it at once");

        /* walking out to 160 and back to 20 after the cooldown: taken on the way back */
        left = 0;
        for (int i = 0; i < 300; i++)
        {
            float d = i < 120 ? 20.0f : i < 180 ? 20.0f + (i - 120) * 2.5f : 170.0f - (i - 180) * 2.5f;
            if (d < 20.0f) d = 20.0f;
            now = t0 + (uint64_t)i * tick;
            left = gevrDropLeftReachStep(left, 1, 1, now, until, d, 0.0f, 0.0f);
            if (!took && d <= 100.0f && !gevrDropSelfPickupBlocked(1, 1, now, until, left)) took = i;
        }
        check(left && took > 180, "walking away and back takes it, on the way back");

        /* out and back inside the cooldown does not count; nor does the gun flying off before it rests */
        left = 0;
        for (now = t0; now < until; now += tick)
            left = gevrDropLeftReachStep(left, 1, 1, now, until, now < t0 + 700000ULL ? 300.0f : 20.0f, 0.0f, 0.0f);
        check(!left, "out of reach only during the cooldown does not count");
        check(!gevrDropLeftReachStep(0, 0, 1, until + 1ULL, until, 400.0f, 0.0f, 0.0f), "a gun still flying does not count");
        check(!gevrDropLeftReachStep(0, 1, 0, until + 1ULL, until, 400.0f, 0.0f, 0.0f), "no dropper in the match, no leaving");
        check(gevrDropLeftReachStep(1, 1, 1, until + 1ULL, until, 0.0f, 0.0f, 0.0f), "once left, it stays left");
    }

    /* 6. Contextual touch DROP visibility helper */
    check(gevrTouchDropVisible(0, 1, 1) == 1, "visible in gameplay when rule ON and droppable weapon held");
    check(gevrTouchDropVisible(1, 1, 1) == 0, "hidden in menus");
    check(gevrTouchDropVisible(0, 0, 1) == 0, "hidden when Drop Weapon rule is OFF");
    check(gevrTouchDropVisible(0, 1, 0) == 0, "hidden when holding unarmed/gadget");
    check(gevrTouchDropVisible(1, 0, 0) == 0, "hidden when all off");

    /* 7. The drop waits for a weapon switch under way, and only that (owner 2026-12-20: never
     * the hand's switch flag, which the game leaves set after a switch) */
    check(gevrDropHandSwitching(GEVR_DROP_GUN_SWITCH_LOWER, 0), "a queued switch: wait");
    for (int st = GEVR_DROP_GUN_SWITCH_LOWER; st <= GEVR_DROP_GUN_SWITCH_RAISE; st++)
        check(gevrDropHandSwitching(0, st), "lowering, swapping, holding, raising: wait");
    check(!gevrDropHandSwitching(0, 0), "idle after a switch: drop");
    check(!gevrDropHandSwitching(0, 1) && !gevrDropHandSwitching(0, 4), "firing, recoil: drop");

    printf("PASS: weapon drop rules, zero-duping ammo, dual-wield downgrade, the dropper's walk-away rule & touch visibility\n");
    return 0;
}
