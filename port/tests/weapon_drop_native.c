/*
 * Native unit tests for Discussion #409 (Drop Weapon):
 *  - Droppable item filtering
 *  - Zero-duping ammo transfer (loaded mag, empty mag + reserve, 0/0, throwable/mine, ammo-less)
 *  - Dual-wield downgrade plan (flat & VR)
 *  - 1.5s self-pickup cooldown vs immediate teammate pickup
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

    /* 5. 1.5s self-pickup cooldown logic */
    {
        const uint64_t t0 = 10000000ULL;
        const uint64_t until = t0 + GEVR_DROP_COOLDOWN_US;
        check(gevrDropSelfPickupBlocked(0, 0, t0, until) == 1, "dropper blocked at 0ms");
        check(gevrDropSelfPickupBlocked(0, 0, t0 + 750000ULL, until) == 1, "dropper blocked at 750ms");
        check(gevrDropSelfPickupBlocked(0, 0, until - 1ULL, until) == 1, "dropper blocked at 1499.999ms");
        check(gevrDropSelfPickupBlocked(0, 0, until, until) == 0, "dropper allowed at 1500ms");
        check(gevrDropSelfPickupBlocked(0, 0, until + 100000ULL, until) == 0, "dropper allowed after 1500ms");
        check(gevrDropSelfPickupBlocked(0, 1, t0, until) == 0, "teammate picks up immediately at 0ms");
        check(gevrDropSelfPickupBlocked(2, 3, t0 + 1000ULL, until) == 0, "other teammate picks up immediately");
    }

    /* 6. Contextual touch DROP visibility helper */
    check(gevrTouchDropVisible(0, 1, 1) == 1, "visible in gameplay when rule ON and droppable weapon held");
    check(gevrTouchDropVisible(1, 1, 1) == 0, "hidden in menus");
    check(gevrTouchDropVisible(0, 0, 1) == 0, "hidden when Drop Weapon rule is OFF");
    check(gevrTouchDropVisible(0, 1, 0) == 0, "hidden when holding unarmed/gadget");
    check(gevrTouchDropVisible(1, 0, 0) == 0, "hidden when all off");

    printf("PASS: weapon drop rules, zero-duping ammo, dual-wield downgrade, 1.5s cooldown & touch visibility\n");
    return 0;
}
