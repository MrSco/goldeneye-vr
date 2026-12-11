/* Marks on the real house (port/src/gevr_house_decal.c): a shot along the fixture house meets
 * the wall it should, passes its door, meets the floor under it; the ring keeps the newest
 * marks; a mark lies flat on its surface, a wall's upright. */
#include "gevr_house_decal.h"
#include "gevr_house_occlude.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "house_fixture.inc.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_failed = 1; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static void test_rays(void)
{
    GevrHouse h;
    GevrHouseOccludeStats st;
    float *tris, t = 0.0f, n[3];
    int count = 0;
    build(&h, 1);
    tris = gevrHouseOccludersMake(&h, 1 << 20, &count, &st);
    CHECK(tris != NULL && count > 50);
    {
        /* the living room to the kitchen across the wall at x = 5 (its living room face) */
        const float o[3] = { 2.0f, 1.2f, 0.7f }, d[3] = { 1.0f, 0.0f, 0.0f };
        CHECK(gevrHouseRayTris(tris, count, o, d, 100.0f, &t, n));
        CHECK(NEAR(t, 3.0f, 0.02f));
        CHECK(NEAR(n[0], -1.0f, 1e-4f) && NEAR(n[1], 0.0f, 1e-4f) && NEAR(n[2], 0.0f, 1e-4f));
        /* not as far as the wall: nothing */
        CHECK(!gevrHouseRayTris(tris, count, o, d, 2.9f, &t, n));
        /* the same shot the other way meets the wall from the kitchen, its normal turned back */
        {
            const float o2[3] = { 6.5f, 1.2f, 0.7f }, d2[3] = { -1.0f, 0.0f, 0.0f };
            CHECK(gevrHouseRayTris(tris, count, o2, d2, 100.0f, &t, n));
            CHECK(t > 1.3f && t < 1.55f);
            CHECK(NEAR(n[0], 1.0f, 1e-4f));
        }
    }
    {
        /* through the door between them (z 1.5 .. 2.4): past the wall */
        const float o[3] = { 2.0f, 1.0f, 1.95f }, d[3] = { 1.0f, 0.0f, 0.0f };
        CHECK(gevrHouseRayTris(tris, count, o, d, 100.0f, &t, n));
        CHECK(t > 3.3f);
    }
    {
        /* down: the floor's surface, just under the floor; a ray's length counts in d's lengths */
        const float o[3] = { 2.0f, 1.2f, 0.7f }, d[3] = { 0.0f, -2.0f, 0.0f };
        CHECK(gevrHouseRayTris(tris, count, o, d, 100.0f, &t, n));
        CHECK(NEAR(t * 2.0f, 1.2f + GEVR_HOUSE_OCCLUDE_FLOOR_DROP, 0.005f));
        CHECK(NEAR(n[1], 1.0f, 1e-4f));
    }
    {
        /* nothing given, nothing hit */
        const float o[3] = { 0, 0, 0 }, d[3] = { 1, 0, 0 };
        CHECK(!gevrHouseRayTris(NULL, 0, o, d, 10.0f, &t, n));
        CHECK(!gevrHouseRayTris(tris, count, o, d, 0.0f, &t, n));
    }
    free(tris);
    gevrHouseFree(&h);
}

static void test_ring(void)
{
    static GevrHouseDecals ds;
    const float p[3] = { 1, 1, 1 }, wall[3] = { -2, 0, 0 }, zero[3] = { 0, 0, 0 };
    const unsigned char red[4] = { 200, 0, 0, 255 };
    int i, slot = -1;
    gevrHouseDecalsClear(&ds);
    CHECK(gevrHouseDecalCount(&ds) == 0);
    CHECK(gevrHouseDecalAdd(&ds, p, zero, 0.02f, 0.02f, 0, GEVR_HOUSE_MARK_IMPACT, 3, NULL) == -1);
    CHECK(gevrHouseDecalAdd(&ds, p, wall, 0.0f, 0.02f, 0, GEVR_HOUSE_MARK_IMPACT, 3, NULL) == -1);
    slot = gevrHouseDecalAdd(&ds, p, wall, 0.02f, 0.03f, 0, GEVR_HOUSE_MARK_IMPACT, 3, red);
    CHECK(slot == 0);
    CHECK(NEAR(ds.d[0].n[0], -1.0f, 1e-6f));            /* kept unit length */
    CHECK(ds.d[0].rgba[0] == 200 && ds.d[0].rgba[3] == 255);
    for (i = 1; i < GEVR_HOUSE_DECALS; i++) gevrHouseDecalAdd(&ds, p, wall, 0.02f, 0.02f, 0, GEVR_HOUSE_MARK_IMPACT, i, NULL);
    CHECK(gevrHouseDecalCount(&ds) == GEVR_HOUSE_DECALS);
    /* full: the oldest (slot 0, type 3) goes first, the rest stay */
    CHECK(gevrHouseDecalAdd(&ds, p, wall, 0.02f, 0.02f, 0, GEVR_HOUSE_MARK_SCORCH, 77, NULL) == 0);
    CHECK(ds.d[0].type == 77 && ds.d[0].kind == GEVR_HOUSE_MARK_SCORCH);
    CHECK(ds.d[1].type == 1);
    CHECK(gevrHouseDecalCount(&ds) == GEVR_HOUSE_DECALS);
    CHECK(ds.d[0].serial > ds.d[GEVR_HOUSE_DECALS - 1].serial);
    gevrHouseDecalsClear(&ds);
    CHECK(gevrHouseDecalCount(&ds) == 0);
}

static void test_corners(void)
{
    static GevrHouseDecals ds;
    float c[4][3];
    int k, i;
    const float p[3] = { 5.0f, 1.5f, 0.7f }, wall[3] = { -1, 0, 0 }, floorUp[3] = { 0, 1, 0 };
    gevrHouseDecalsClear(&ds);
    /* on a wall: upright (corner 1 over corner 0), level across, on the surface plus the lift */
    gevrHouseDecalAdd(&ds, p, wall, 0.04f, 0.03f, 0.0f, GEVR_HOUSE_MARK_IMPACT, 0, NULL);
    gevrHouseDecalCorners(&ds.d[0], 0.01f, c);
    for (i = 0; i < 4; i++) CHECK(NEAR(c[i][0], 4.99f, 1e-5f));
    CHECK(NEAR(c[1][1] - c[0][1], 0.06f, 1e-5f));
    CHECK(NEAR(c[0][1], c[3][1], 1e-6f) && NEAR(c[1][1], c[2][1], 1e-6f));
    CHECK(NEAR(fabsf(c[3][2] - c[0][2]), 0.08f, 1e-5f));
    for (k = 0; k < 3; k++) CHECK(NEAR((c[0][k] + c[2][k]) * 0.5f, p[k] + wall[k] * 0.01f, 1e-5f));
    /* on a floor: flat on it, its sides the size given, turned by its spin */
    gevrHouseDecalAdd(&ds, p, floorUp, 0.05f, 0.05f, 0.7f, GEVR_HOUSE_MARK_SCORCH, 0, NULL);
    gevrHouseDecalCorners(&ds.d[1], 0.0f, c);
    for (i = 0; i < 4; i++) CHECK(NEAR(c[i][1], 1.5f, 1e-6f));
    {
        const float sx = c[3][0] - c[0][0], sz = c[3][2] - c[0][2];
        CHECK(NEAR(sqrtf(sx * sx + sz * sz), 0.10f, 1e-5f));
        CHECK(NEAR(fabsf(atan2f(sz, sx)), 0.7f, 1e-4f));
    }
    /* a tilted surface (a sloped mesh triangle): the quad still lies in its plane */
    {
        const float tilt[3] = { 0.6f, 0.8f, 0.0f };
        gevrHouseDecalAdd(&ds, p, tilt, 0.05f, 0.02f, 0.3f, GEVR_HOUSE_MARK_IMPACT, 0, NULL);
        gevrHouseDecalCorners(&ds.d[2], 0.0f, c);
        for (i = 0; i < 4; i++) {
            const float dot = (c[i][0] - p[0]) * 0.6f + (c[i][1] - p[1]) * 0.8f + (c[i][2] - p[2]) * 0.0f;
            CHECK(NEAR(dot, 0.0f, 1e-5f));
        }
    }
}

int main(void)
{
    test_rays();
    test_ring();
    test_corners();
    if (s_failed) return 1;
    printf("house_decal_native: ok\n");
    return 0;
}
