/*
 * Native tests for dynamic lights (issue #386), the game's side
 * (src/game/gevr_dlights.c): which held items give off light when they
 * fire. #404: the detonator (ITEM_TRIGGER) fires through the guns' path
 * and glowed on the watch like a muzzle.
 */
#include <ultra64.h>
#include <bondconstants.h>
#include <stdio.h>
#include "gevr_dlight.h"
#include "gevr_dlights.h"

int VrDynamicLights = 0;

/* gevr_romlayout.c: a hack's item behaves as another (one row, set by the test) */
static int s_asFrom = -1, s_asTo = -1;
int gevrItemAs(int item)
{
    return item == s_asFrom ? s_asTo : item;
}

static int s_failed;
static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) s_failed = 1;
}

/* whether firing item lights the room (the whole path, mode On) */
static int lights(int item)
{
    gevrDlightReset();
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightGunFlash(GEVR_DL_KEY_PLAYER(0, 0), 0.0f, 0.0f, 0.0f, 3, item);
    return gevrDlightActiveCount() != 0;
}

int main(void)
{
    static const int guns[] = {
        ITEM_WPPK, ITEM_WPPKSIL, ITEM_TT33, ITEM_SKORPION, ITEM_AK47, ITEM_UZI, ITEM_MP5K, ITEM_MP5KSIL,
        ITEM_SPECTRE, ITEM_M16, ITEM_FNP90, ITEM_SHOTGUN, ITEM_AUTOSHOT, ITEM_SNIPERRIFLE, ITEM_RUGER,
        ITEM_GOLDENGUN, ITEM_SILVERWPPK, ITEM_GOLDWPPK, ITEM_LASER, ITEM_WATCHLASER, ITEM_GRENADELAUNCH,
        ITEM_ROCKETLAUNCH, ITEM_TANKSHELLS, ITEM_FLAREPISTOL,
    };
    int item, i, unlit = 1;

    check(!lights(ITEM_TRIGGER), "#404: the detonator gives no light");
    check(gevrDlightGunKind(ITEM_TRIGGER) < 0, "#404: the detonator has no light kind");

    for (i = 0; i < (int)(sizeof(guns) / sizeof(guns[0])); i++) {
        if (!lights(guns[i])) {
            printf("  item %d gave no light\n", guns[i]);
            check(0, "every gun lights");
        }
    }
    /* every item that is not a gun: knives, mines, grenades, the taser, gadgets, keys */
    for (item = ITEM_UNARMED; item < ITEM_IDS_MAX; item++) {
        int gun = 0;
        for (i = 0; i < (int)(sizeof(guns) / sizeof(guns[0])); i++) gun |= guns[i] == item;
        if (!gun && lights(item)) {
            printf("  item %d lit\n", item);
            unlit = 0;
        }
    }
    check(unlit, "nothing but a gun lights");
    check(!lights(ITEM_IDS_MAX + 5), "an item id past the list gives no light");

    check(gevrDlightGunKind(ITEM_WATCHLASER) == GEVR_DL_KIND_LASER, "the watch laser glows as a laser");
    check(gevrDlightGunKind(ITEM_MP5KSIL) == GEVR_DL_KIND_MUZZLE_SOFT, "a silenced gun's flash is soft");

    /* a hack's plain gun on the taser's file lights as that gun; a gun put on the
     * watch laser's file is a muzzle, not the laser's glow */
    s_asFrom = ITEM_TASER;
    s_asTo = ITEM_WPPK;
    check(lights(ITEM_TASER), "a hack's pistol on the taser's file lights");
    s_asFrom = ITEM_WATCHLASER;
    check(gevrDlightGunKind(ITEM_WATCHLASER) == GEVR_DL_KIND_MUZZLE, "a hack's pistol on the watch laser's file is a muzzle");
    s_asFrom = s_asTo = -1;

    gevrDlightSetMode(GEVR_DL_MODE_EXPLOSIONS);
    gevrDlightReset();
    gevrDlightGunFlash(GEVR_DL_KEY_PLAYER(0, 0), 0.0f, 0.0f, 0.0f, 3, ITEM_AK47);
    check(gevrDlightActiveCount() == 0, "Explosions only: a gun gives no light");

    if (s_failed) {
        printf("FAILED\n");
        return 1;
    }
    printf("all passed\n");
    return 0;
}
