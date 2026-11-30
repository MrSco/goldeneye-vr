/* Native tests for dynamic lights (issue #386): port/src/gevr_dlight.c */
#include "gevr_dlight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int VrDynamicLights = 0;

static int s_failed;
static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) s_failed = 1;
}

static const float ORIGIN[3] = { 0.0f, 0.0f, 0.0f };

/* advance in 60 Hz frames */
static void run(float seconds)
{
    int n = (int)(seconds * 60.0f + 0.5f), i;
    for (i = 0; i < n; i++) gevrDlightTick(1.0f / 60.0f);
}

static void test_modes(void)
{
    const float pos[3] = { 10.0f, 0.0f, 0.0f };
    const float col[3] = { 1.0f, 0.5f, 0.2f };
    gevrDlightReset();
    gevrDlightSetMode(GEVR_DL_MODE_OFF);
    gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 1, pos, 3);
    gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 2, pos, 3, 500.0f, 1.0f, col);
    check(gevrDlightActiveCount() == 0, "Off: nothing gives off light");

    gevrDlightSetMode(GEVR_DL_MODE_EXPLOSIONS);
    gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 1, pos, 3);
    gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 2, pos, 3, 500.0f, 1.0f, col);
    check(gevrDlightActiveCount() == 1, "Explosions: a blast lights, gunfire does not");

    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 1, pos, 3);
    check(gevrDlightActiveCount() == 2, "On: gunfire lights too");

    gevrDlightSetMode(GEVR_DL_MODE_EXPLOSIONS);
    run(0.02f);
    check(gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 1) == 0.0f, "switching to Explosions drops the gun's light at once");
    gevrDlightSetMode(GEVR_DL_MODE_OFF);
    check(gevrDlightActiveCount() == 0, "switching Off clears every light");
}

static void test_single_shot(void)
{
    const float pos[3] = { 0.0f, 0.0f, -100.0f };
    const GevrDlightStyle *st = gevrDlightStyle(GEVR_DL_KIND_MUZZLE);
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 7, pos, 1);
    run(st->holdSec * 0.9f);
    check(gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 7) == 1.0f, "a shot holds full brightness for its hold");
    run(0.05f);
    {
        float g = gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 7);
        check(g > 0.0f && g < 1.0f, "then fades smoothly, not cut");
    }
    run(0.6f);
    check(gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 7) == 0.0f && gevrDlightActiveCount() == 0,
          "and goes out within well under a second");
}

/* An automatic's flash model blinks every other frame: the light must not strobe */
static void test_automatic_no_strobe(void)
{
    const float pos[3] = { 0.0f, 0.0f, -100.0f };
    const GevrDlightStyle *st = gevrDlightStyle(GEVR_DL_KIND_MUZZLE);
    float lo = 1.0f, hi = 0.0f;
    int f;
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    for (f = 0; f < 120; f++) {
        if ((f & 3) == 0) gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 9, pos, 1);   /* 15 rounds a second */
        gevrDlightTick(1.0f / 60.0f);
        if (f >= 10) {
            float g = gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 9);
            if (g < lo) lo = g;
            if (g > hi) hi = g;
        }
    }
    check(lo >= st->sustainFloor - 1e-4f, "sustained fire never dips below the floor between rounds");
    check(hi - lo <= 1.0f - st->sustainFloor + 1e-4f, "so the ripple is at most peak minus floor");

    /* every other frame (the flash model's own blink) */
    gevrDlightReset();
    lo = 1.0f;
    for (f = 0; f < 120; f++) {
        if ((f & 1) == 0) gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 9, pos, 1);
        gevrDlightTick(1.0f / 60.0f);
        if (f >= 4) {
            float g = gevrDlightEmitterGain(GEVR_DL_KIND_MUZZLE, 9);
            if (g < lo) lo = g;
        }
    }
    check(lo >= 0.99f, "a flash shown every other frame reads as a steady light");
}

static void test_laser_steady(void)
{
    const float pos[3] = { 0.0f, 0.0f, -50.0f };
    float lo = 1.0f;
    int f;
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    for (f = 0; f < 120; f++) {
        if (f % 5 == 0) gevrDlightFlash(GEVR_DL_KIND_LASER, 3, pos, 1);   /* the beam's pulses */
        gevrDlightTick(1.0f / 60.0f);
        {
            float g = gevrDlightEmitterGain(GEVR_DL_KIND_LASER, 3);
            if (g < lo) lo = g;
        }
    }
    check(lo >= 0.99f, "the watch laser glows steadily while it fires (no strobe)");
}

static void test_explosion_steady(void)
{
    const float pos[3] = { 0.0f, 0.0f, -300.0f };
    const float col[3] = { 1.0f, 0.6f, 0.2f };
    gevrDlightSetMode(GEVR_DL_MODE_EXPLOSIONS);
    gevrDlightReset();
    gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 4, pos, 2, 600.0f, 0.9f, col);
    gevrDlightTick(1.0f / 60.0f);
    check(fabsf(gevrDlightEmitterGain(GEVR_DL_KIND_EXPLOSION, 4) - 0.9f) < 1e-6f, "a burning blast keeps the gain it is given");
    gevrDlightTick(1.0f / 60.0f);
    {
        float g = gevrDlightEmitterGain(GEVR_DL_KIND_EXPLOSION, 4);
        check(g > 0.0f && g < 0.9f, "not refreshed, it fades rather than cutting out");
    }
    run(1.0f);
    check(gevrDlightActiveCount() == 0, "and is gone soon after");
}

static void test_collect(void)
{
    const float col[3] = { 1.0f, 1.0f, 1.0f };
    GevrDlightSource out[GEVR_DL_MAX_VIEW_LIGHTS];
    int i, n;
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    for (i = 0; i < 20; i++) {
        float pos[3] = { (float)(i * 400), 0.0f, 0.0f };   /* farther and farther away */
        gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 100 + i, pos, 1);
    }
    {
        float far[3] = { 9000.0f, 0.0f, 0.0f };
        gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 50, far, 1, 1400.0f, 1.1f, col);
    }
    n = gevrDlightCollect(out, GEVR_DL_MAX_VIEW_LIGHTS, ORIGIN);
    check(n == GEVR_DL_MAX_VIEW_LIGHTS, "the view takes at most eight lights");
    for (i = 1; i < n; i++) {
        if (out[i].weight > out[i - 1].weight) break;
    }
    check(i == n, "brightest and nearest first");
    check(out[0].pos[0] == 0.0f, "the nearest gun leads");
    {
        int again = gevrDlightCollect(out, GEVR_DL_MAX_VIEW_LIGHTS, ORIGIN), same = again == n;
        GevrDlightSource second[GEVR_DL_MAX_VIEW_LIGHTS];
        gevrDlightCollect(second, GEVR_DL_MAX_VIEW_LIGHTS, ORIGIN);
        for (i = 0; i < again; i++) same &= out[i].pos[0] == second[i].pos[0];
        check(same, "the same lights the same way each time (no flicker between equals)");
    }
    {
        const GevrDlightStyle *st = gevrDlightStyle(GEVR_DL_KIND_MUZZLE);
        check(fabsf(out[0].color[1] - st->color[1] * st->peak) < 1e-5f, "colour carries the envelope's gain");
    }
}

static void test_pool_full(void)
{
    const float near[3] = { 0.0f, 0.0f, 0.0f };
    const float col[3] = { 1.0f, 1.0f, 1.0f };
    int i;
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    for (i = 0; i < GEVR_DL_MAX_EMITTERS + 20; i++) gevrDlightFlash(GEVR_DL_KIND_SPARK, 0x9000u + i, near, 1);
    check(gevrDlightActiveCount() == GEVR_DL_MAX_EMITTERS, "the pool holds its size under a hail of sparks");
    gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 77, near, 1, 600.0f, 1.0f, col);
    check(gevrDlightEmitterGain(GEVR_DL_KIND_EXPLOSION, 77) > 0.0f, "a blast still gets a slot from a full pool");
}

static void test_sets(void)
{
    GevrDlightSet set = { 0 };
    const GevrDlightSet *got;
    int id, first, i;
    set.count = 3;
    set.headP[0] = 1.2f;
    set.headP[1] = 1.6f;
    id = gevrDlightPushSet(&set);
    got = gevrDlightGetSet(id);
    check(got != NULL && got->count == 3 && got->gen != 0, "a staged set comes back with a fresh generation");
    first = id;
    {
        const uint32_t gen = got->gen;
        for (i = 0; i < GEVR_DL_SET_RING; i++) gevrDlightPushSet(&set);
        got = gevrDlightGetSet(first);
        check(got->gen != gen, "a reused slot tells the renderer by its generation (old replays draw unlit)");
    }
    set.count = 99;
    got = gevrDlightGetSet(gevrDlightPushSet(&set));
    check(got->count == GEVR_DL_MAX_VIEW_LIGHTS, "a set never claims more than eight lights");
    check(gevrDlightGetSet(-1) == NULL && gevrDlightGetSet(GEVR_DL_SET_RING) == NULL, "no set for a bad id");
}

static void test_nan(void)
{
    float bad[3] = { 0.0f, NAN, 0.0f };
    gevrDlightSetMode(GEVR_DL_MODE_ALL);
    gevrDlightReset();
    gevrDlightFlash(GEVR_DL_KIND_MUZZLE, 1, bad, 1);
    check(gevrDlightActiveCount() == 0, "a muzzle not computed this frame (NaN) lights nothing");
}

int main(void)
{
    test_modes();
    test_single_shot();
    test_automatic_no_strobe();
    test_laser_steady();
    test_explosion_steady();
    test_collect();
    test_pool_full();
    test_sets();
    test_nan();
    if (s_failed) {
        printf("dlight_native: FAILED\n");
        return 1;
    }
    printf("dlight_native: all passed\n");
    return 0;
}
