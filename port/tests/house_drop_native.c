/* port/src/gevr_house_drop.c: the stairs warning's drops (docs/house-mixed-reality.md, step 6),
 * on the test house (house_fixture.inc.h) given a scanned mesh: the bedroom's floor upstairs
 * with a stairwell open in it and a stair of 13 treads (20 cm each) down to the living room, a
 * table in the living room, and a hole in the bedroom floor's mesh (a missed patch). */
#include "gevr_house_drop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

#include "house_stair_mesh.inc.h"

static int near(const float *seg, int n, float x0, float z0, float x1, float z1)
{
    int i, count = 0;
    for (i = 0; i < n; i++) {
        const float mx = 0.5f * (seg[6 * i] + seg[6 * i + 3]), mz = 0.5f * (seg[6 * i + 2] + seg[6 * i + 5]);
        count += mx >= x0 && mx <= x1 && mz >= z0 && mz <= z1;
    }
    return count;
}

int main(void)
{
    GevrHouse h;
    GevrHouseHeights hf;
    float seg[6 * 512], depth[512];
    int n, i;
    build(&h, 1);
    CHECK(gevrHouseHeightsBuild(&hf, &h) == -1);   /* no mesh: no heights, no warning */
    CHECK(addStairMesh(&h) == 0);
    CHECK(gevrHouseHeightsBuild(&hf, &h) == 0);
    /* the feet: upstairs by the stair's top; downstairs under the bedroom; by the table */
    {
        const float up[3] = { 4.0f, 4.5f, 0.3f }, down[3] = { 2.5f, 1.6f, 2.5f }, table[3] = { 1.5f, 1.6f, 1.5f };
        CHECK(fabsf(gevrHouseHeightsFeet(&hf, up) - 2.8f) < 0.01f);
        CHECK(fabsf(gevrHouseHeightsFeet(&hf, down)) < 0.01f);
        CHECK(fabsf(gevrHouseHeightsFeet(&hf, table)) < 0.01f);
    }
    /* at the top: the stair's first step down and the stairwell's open sides show */
    n = gevrHouseDropEdges(&hf, &h, 4.0f, 2.8f, 0.3f, 1.0f, seg, depth, 512);
    printf("house_drop_native: %d edges at the top of the stair\n", n);
    CHECK(n >= 10);
    CHECK(near(seg, n, 3.55f, 0.65f, 4.45f, 0.75f) >= 9);   /* the top step, all along */
    for (i = 0; i < n; i++) {
        CHECK(fabsf(seg[6 * i + 1] - 2.8f) < 1e-4f && depth[i] > 0.15f);
        if (near(seg + 6 * i, 1, 3.55f, 0.65f, 4.45f, 0.75f)) CHECK(fabsf(depth[i] - 0.2f) < 0.02f);
    }
    CHECK(near(seg, n, 3.45f, 0.7f, 3.55f, 1.3f) >= 3);   /* the open side */
    /* not the hole in the scan over the bedroom's own floor */
    n = gevrHouseDropEdges(&hf, &h, 1.15f, 2.8f, 1.15f, 1.0f, seg, NULL, 512);
    CHECK(near(seg, n, 0.9f, 0.9f, 1.4f, 1.4f) == 0);
    /* downstairs: neither the table nor the stair's foot nor under it */
    CHECK(gevrHouseDropEdges(&hf, &h, 1.5f, 0.0f, 2.5f, 1.5f, seg, NULL, 512) == 0);
    CHECK(gevrHouseDropEdges(&hf, &h, 4.0f, 0.0f, 3.6f, 0.6f, seg, NULL, 512) == 0);
    CHECK(gevrHouseDropEdges(&hf, &h, 4.0f, 0.0f, 1.5f, 0.6f, seg, NULL, 512) == 0);
    /* halfway up, standing on tread 7 (z 1.9..2.1): the next tread down shows, all along (its
     * 20 cm), the one up does not; and the stair's open sides, the living room far below */
    n = gevrHouseDropEdges(&hf, &h, 4.0f, 1.4f, 2.0f, 0.6f, seg, depth, 512);
    CHECK(near(seg, n, 3.55f, 2.05f, 4.45f, 2.15f) >= 9);
    CHECK(near(seg, n, 3.55f, 1.85f, 4.45f, 1.95f) == 0);
    for (i = 0; i < n; i++)
        if (near(seg + 6 * i, 1, 3.55f, 2.05f, 4.45f, 2.15f)) CHECK(fabsf(depth[i] - 0.2f) < 0.02f);
    CHECK(near(seg, n, 3.45f, 1.85f, 3.55f, 2.15f) >= 1);
    /* a wall there (the stair's side walled in, x 3.5): the side is no drop */
    gevrHouseAddWall(&h, 0, 3.5f, 0.7f, 3.5f, 3.3f, 0.0f, 2.8f, 0);
    n = gevrHouseDropEdges(&hf, &h, 4.0f, 1.4f, 2.0f, 0.6f, seg, depth, 512);
    CHECK(near(seg, n, 3.45f, 1.85f, 3.55f, 2.15f) == 0 && near(seg, n, 3.55f, 2.05f, 4.45f, 2.15f) >= 7);
    /* off the grid */
    CHECK(gevrHouseDropEdges(&hf, &h, 50.0f, 0.0f, 50.0f, 1.0f, seg, NULL, 512) == 0);
    CHECK(isnan(gevrHouseHeightsBelow(&hf, 50.0f, 0.0f, 50.0f, 0.1f)));
    gevrHouseHeightsFree(&hf);
    gevrHouseFree(&h);
    if (s_failed) return 1;
    printf("house_drop_native: ok\n");
    return 0;
}
