/* The scanned home as see-through surfaces (port/src/gevr_house_occlude.c): what hides a
 * guard over passthrough and what must not (a door, a window, the floor under his feet) */
#include "gevr_house_occlude.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "gevr_house_stairs.h"
#include "gevr_house_tiles.h"
#include "house_fixture.inc.h"
#include "house_stair_mesh.inc.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_failed = 1; } } while (0)

static float *s_tris;
static int s_count;

static GevrHouseOccludeStats s_stats;

/* everything, the mesh too, within budget */
static void takeWithin(const GevrHouse *h, int budget)
{
    free(s_tris);
    s_tris = gevrHouseOccludersMake(h, budget, &s_count, &s_stats);
    CHECK(s_count <= budget || s_stats.meshKept == 0);
    CHECK(s_count == s_stats.surfaces + s_stats.meshKept);
}

static void take(const GevrHouse *h)
{
    takeWithin(h, 1 << 20);
    CHECK(s_count == gevrHouseOccluders(h, NULL, 0) + s_stats.meshKept);
}

/* p lies on one of the triangles (within a millimetre of its plane, inside its edges) */
static int covered(float x, float y, float z)
{
    int i;
    for (i = 0; i < s_count; i++) {
        const float *a = s_tris + i * 9, *b = a + 3, *c = a + 6;
        const float e0[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const float e1[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float p[3] = { x - a[0], y - a[1], z - a[2] };
        const float n[3] = { e0[1] * e1[2] - e0[2] * e1[1], e0[2] * e1[0] - e0[0] * e1[2], e0[0] * e1[1] - e0[1] * e1[0] };
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        float d00, d01, d11, d20, d21, den, v, w;
        if (len < 1e-9f || fabsf((p[0] * n[0] + p[1] * n[1] + p[2] * n[2]) / len) > 0.001f) continue;
        d00 = e0[0] * e0[0] + e0[1] * e0[1] + e0[2] * e0[2];
        d01 = e0[0] * e1[0] + e0[1] * e1[1] + e0[2] * e1[2];
        d11 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
        d20 = p[0] * e0[0] + p[1] * e0[1] + p[2] * e0[2];
        d21 = p[0] * e1[0] + p[1] * e1[1] + p[2] * e1[2];
        den = d00 * d11 - d01 * d01;
        if (fabsf(den) < 1e-12f) continue;
        v = (d11 * d20 - d01 * d21) / den;
        w = (d00 * d21 - d01 * d20) / den;
        if (v >= -1e-4f && w >= -1e-4f && v + w <= 1.0001f) return 1;
    }
    return 0;
}

/* the walls hide, their doors and windows do not */
static void test_walls_and_openings(void)
{
    GevrHouse h;
    build(&h, 1);
    take(&h);
    CHECK(s_count > 0);
    /* the living room's wall to the kitchen and the door through it (z 1.5..2.4, up to 2 m) */
    CHECK(covered(5.0f, 1.0f, 0.5f));
    CHECK(!covered(5.0f, 1.0f, 1.95f));
    CHECK(covered(5.0f, 2.2f, 1.95f));              /* over the door */
    /* down to the floor's surface and up to the ceiling's: no seam between them */
    CHECK(covered(5.0f, -GEVR_HOUSE_OCCLUDE_FLOOR_DROP * 0.5f, 0.5f));
    CHECK(covered(5.0f, 2.5f + GEVR_HOUSE_OCCLUDE_FLOOR_DROP * 0.5f, 0.5f));
    /* the kitchen's side of it, drawn the other way */
    CHECK(covered(5.12f, 1.0f, 3.0f));
    CHECK(!covered(5.12f, 1.0f, 1.95f));
    /* the kitchen window (x 6..7.5, 0.9..2.1 m): open, the wall under and over it not */
    CHECK(!covered(6.75f, 1.5f, 4.0f));
    CHECK(covered(6.75f, 0.5f, 4.0f));
    CHECK(covered(6.75f, 2.3f, 4.0f));
    CHECK(covered(5.5f, 1.5f, 4.0f));               /* beside it */
    /* the front door out of the house */
    CHECK(!covered(1.45f, 1.0f, 0.0f));
    CHECK(covered(3.0f, 1.0f, 0.0f));
    gevrHouseFree(&h);

    /* without the inner door, the wall between the rooms is whole */
    build(&h, 0);
    take(&h);
    CHECK(covered(5.0f, 1.0f, 1.95f));
    gevrHouseFree(&h);
}

/* floors a little under the floor (a guard's feet are not cut), ceilings a little over */
static void test_floors_and_ceilings(void)
{
    GevrHouse h;
    const float d = GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
    build(&h, 1);
    take(&h);
    CHECK(covered(2.5f, -d, 2.0f));
    CHECK(!covered(2.5f, 0.0f, 2.0f));
    CHECK(covered(2.5f, 2.5f + d, 2.0f));
    CHECK(covered(6.5f, -d, 1.0f));                 /* the kitchen */
    CHECK(covered(2.5f, 2.8f - d, 1.0f));           /* the bedroom upstairs hides the living room */
    CHECK(!covered(9.0f, -d, 2.0f));                /* outside */
    gevrHouseFree(&h);
}

static float floorArea(float y)
{
    float sum = 0.0f;
    int i;
    for (i = 0; i < s_count; i++) {
        const float *a = s_tris + i * 9, *b = a + 3, *c = a + 6;
        if (fabsf(a[1] - y) > 1e-4f || fabsf(b[1] - y) > 1e-4f || fabsf(c[1] - y) > 1e-4f) continue;
        sum += 0.5f * fabsf((b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]));
    }
    return sum;
}

/* an L-shaped room (not convex), either way round: its floor is all there and no more */
static void test_concave_floor(void)
{
    static const float ccw[] = { 0, 0, 4, 0, 4, 1, 1, 1, 1, 3, 0, 3 };
    float cw[12];
    int i, way;
    for (i = 0; i < 6; i++) { cw[i * 2] = ccw[(5 - i) * 2]; cw[i * 2 + 1] = ccw[(5 - i) * 2 + 1]; }
    for (way = 0; way < 2; way++) {
        GevrHouse h;
        gevrHouseInit(&h);
        gevrHouseAddRoom(&h, 0.0f, 2.5f, way ? cw : ccw, 6);
        take(&h);
        CHECK(fabsf(floorArea(-GEVR_HOUSE_OCCLUDE_FLOOR_DROP) - 6.0f) < 1e-3f);
        CHECK(covered(0.5f, -GEVR_HOUSE_OCCLUDE_FLOOR_DROP, 2.5f));
        CHECK(covered(3.5f, -GEVR_HOUSE_OCCLUDE_FLOOR_DROP, 0.5f));
        CHECK(!covered(2.5f, -GEVR_HOUSE_OCCLUDE_FLOOR_DROP, 2.0f));   /* the notch */
        gevrHouseFree(&h);
    }
}

/* furniture hides from its top and sides; a rug hides nothing */
static void test_boxes(void)
{
    GevrHouse h;
    build(&h, 1);
    take(&h);
    /* the couch: 1.5, 3.4, half 1.0 by 0.45, 0.85 m tall */
    CHECK(covered(1.5f, 0.85f, 3.4f));
    CHECK(covered(2.5f, 0.4f, 3.4f));
    CHECK(covered(1.5f, 0.4f, 2.95f));
    CHECK(!covered(1.5f, 0.0f, 3.4f));               /* no bottom */
    /* the rug (2 cm) */
    CHECK(!covered(3.5f, 0.02f, 2.0f));
    gevrHouseFree(&h);

    /* turned 30 degrees: its x runs (cos, sin) in x, z, as the Quest reader measures it */
    {
        const float yaw = 0.5235988f, c = cosf(yaw), s = sinf(yaw);
        const float lx = 0.9f, lz = 0.25f;           /* inside half sizes 1.0 by 0.3 */
        static const float room[] = { 0, 0, 4, 0, 4, 4, 0, 4 };
        gevrHouseInit(&h);
        gevrHouseAddRoom(&h, 0.0f, 2.5f, room, 4);
        CHECK(gevrHouseAddBox(&h, 0, "DESK", 2.0f, 2.0f, yaw, 1.0f, 0.3f, 0.0f, 0.75f) == 0);
        take(&h);
        CHECK(covered(2.0f + lx * c - lz * s, 0.75f, 2.0f + lx * s + lz * c));
        CHECK(!covered(2.0f + lx * c + lz * s, 0.75f, 2.0f - lx * s + lz * c));   /* turned the other way: outside */
        gevrHouseFree(&h);
    }
}

/* the mesh: everything but what lies on a scanned floor, wall or ceiling */
static void test_mesh(void)
{
    static const float v[] = {
        0, 0, 0,   1, 0, 0,   0, 0, 1,          /* floor at the room's floor */
        0, 0, 0,   1, 0, 0,   0, 1, 0,          /* a wall */
        0, 0.7f, 0, 1, 0.7f, 0, 0, 0.7f, 1,     /* a tabletop */
    };
    static const unsigned idx[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    static const float room[] = { -1, -1, 2, -1, 2, 2, -1, 2 };
    GevrHouse h;
    int bare;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, room, 4);
    take(&h);
    bare = s_count;
    CHECK(gevrHouseAddMesh(&h, v, 9, idx, 9) == 0);
    take(&h);
    CHECK(s_count == bare + 2);
    CHECK(s_stats.meshIn == 3 && s_stats.meshCovered == 1 && s_stats.meshKept == 2);
    CHECK(covered(0.2f, 0.3f, 0.0f));
    CHECK(covered(0.2f, 0.7f, 0.2f));
    CHECK(!covered(0.2f, 0.0f, 0.2f));
    gevrHouseFree(&h);
}

/* a sheet of n by m quads, two triangles each, in the plane x = at, y and z from 0 */
static void addSheet(GevrHouse *h, float at, float width, float height, int n, int m)
{
    float *v = malloc(sizeof(float) * 3 * (size_t)((n + 1) * (m + 1)));
    unsigned *idx = malloc(sizeof(unsigned) * 6 * (size_t)(n * m));
    int i, j, k = 0;
    for (j = 0; j <= m; j++)
        for (i = 0; i <= n; i++) {
            float *p = v + 3 * (j * (n + 1) + i);
            p[0] = at; p[1] = height * (float)j / (float)m; p[2] = width * (float)i / (float)n;
        }
    for (j = 0; j < m; j++)
        for (i = 0; i < n; i++) {
            const unsigned a = (unsigned)(j * (n + 1) + i), b = a + 1, c = a + (unsigned)(n + 1), d = c + 1;
            idx[k++] = a; idx[k++] = b; idx[k++] = d;
            idx[k++] = a; idx[k++] = d; idx[k++] = c;
        }
    CHECK(gevrHouseAddMesh(h, v, (n + 1) * (m + 1), idx, k) == 0);
    free(v);
    free(idx);
}

/* A full room's mesh is far more than a frame draws: merged down to the budget, it still hides
 * what it hid; the part of it lying on a scanned wall goes first */
static void test_mesh_budget(void)
{
    static const float room[] = { 0, 0, 4, 0, 4, 4, 0, 4 };
    GevrHouse h;
    int surfaces;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, room, 4);
    gevrHouseAddWall(&h, 0, 0, 0, 0, 4, 0, 2.5f, 0);   /* the wall along x = 0 */
    surfaces = gevrHouseOccluders(&h, NULL, 0);
    /* a bookcase-like sheet in the room, 2 m by 2 m, 1 cm triangles: 80 000 of them */
    addSheet(&h, 1.5f, 2.0f, 2.0f, 200, 200);
    takeWithin(&h, surfaces + 500);
    CHECK(s_stats.meshIn == 80000);
    CHECK(s_stats.meshKept > 50 && s_count <= surfaces + 500);
    CHECK(s_stats.cell > GEVR_HOUSE_OCCLUDE_CELL);
    CHECK(covered(1.5f, 1.0f, 1.0f));               /* still there in its middle */
    CHECK(covered(1.5f, 0.4f, 0.3f));
    gevrHouseFree(&h);

    /* the same sheet on the scanned wall: all of it left out, the wall stands in */
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, room, 4);
    gevrHouseAddWall(&h, 0, 0, 0, 0, 4, 0, 2.5f, 0);
    addSheet(&h, 0.02f, 2.0f, 2.0f, 20, 20);
    take(&h);
    CHECK(s_stats.meshIn == 800 && s_stats.meshCovered == 800 && s_stats.meshKept == 0);
    gevrHouseFree(&h);

    /* a budget the surfaces fill: the mesh is left out, the surfaces all kept */
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, room, 4);
    addSheet(&h, 1.5f, 2.0f, 2.0f, 4, 4);
    takeWithin(&h, 2);
    CHECK(s_stats.meshKept == 0 && s_count == gevrHouseOccluders(&h, NULL, 0));
    gevrHouseFree(&h);
}

/* a short buffer gets what fits, and the count is still the whole */
static void test_short_buffer(void)
{
    GevrHouse h;
    float few[9 * 3];
    int all;
    build(&h, 1);
    all = gevrHouseOccluders(&h, NULL, 0);
    CHECK(gevrHouseOccluders(&h, few, 3) == all);
    CHECK(gevrHouseOccluders(NULL, NULL, 0) == 0);
    gevrHouseFree(&h);
}

/* the nearest of the triangles along a ray from o along d (a unit): its distance, or -1 */
static float rayHit(const float o[3], const float d[3])
{
    float best = -1.0f;
    int i;
    for (i = 0; i < s_count; i++) {
        const float *a = s_tris + i * 9, *b = a + 3, *c = a + 6;
        const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float p[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
        const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
        float s[3], q[3], u, v, t;
        if (fabsf(det) < 1e-9f) continue;
        s[0] = o[0] - a[0]; s[1] = o[1] - a[1]; s[2] = o[2] - a[2];
        u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det;
        if (u < 0.0f || u > 1.0f) continue;
        q[0] = s[1] * e1[2] - s[2] * e1[1]; q[1] = s[2] * e1[0] - s[0] * e1[2]; q[2] = s[0] * e1[1] - s[1] * e1[0];
        v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        t = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) / det;
        if (t > 1e-5f && (best < 0.0f || t < best)) best = t;
    }
    return best;
}

/* how high a ray straight down (dir -1) or up (+1) from (x, y, z) stops, or NAN */
static float hitY(float x, float y, float z, float dir)
{
    const float o[3] = { x, y, z }, d[3] = { 0.0f, dir, 0.0f };
    const float t = rayHit(o, d);
    return t < 0.0f ? NAN : y + dir * t;
}

/* the walk tiles' height at (x, z): the floor at floorY's, NAN off them */
static float walkY(const GevrHouse *h, float floorY, float x, float z)
{
    GevrHouseTiles t;
    float y = NAN;
    if (gevrHouseTilesBuild(&t, h, floorY) == 0) {
        const int tri = gevrHouseTileAt(&t, x, z);
        if (tri >= 0) y = gevrHouseTileY(&t, tri, x, z);
    }
    gevrHouseTilesFree(&t);
    return y;
}

/* Review R4, 2026-12-05: the surfaces a dead guard's body collides with and a shot stops on
 * (gevr_ragdoll_house.c, gevrHouseShotHit) are the walk tiles' house: open where the tiles
 * are, the stairwell in the bedroom's floor and in the living room's ceiling under it, with the
 * stair's walk the guards stand on. The rooms' whole outlines closed the stairwell (a body pushed
 * off the landing fell onto an unseen slab, a shot down it stopped there) and had no stair (a
 * body on it fell through to the floor). The stair is the one the game finds in the test mesh. */
static void test_stairwell(void)
{
    GevrHouse h;
    int pass;
    build(&h, 1);
    CHECK(addStairMesh(&h) == 0);
    CHECK(gevrHouseFindStairs(&h) == 1);
    /* see-through (a little off the floors) and as a body and a shot meet them (on them) */
    for (pass = 0; pass < 2; pass++) {
        const float d = pass ? 0.0f : GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
        float walk;
        free(s_tris);
        s_count = gevrHouseOccludersAt(&h, d, NULL, 0);
        s_tris = malloc(sizeof(float) * 9 * (size_t)s_count);
        CHECK(s_tris && gevrHouseOccludersAt(&h, d, s_tris, s_count) == s_count);
        CHECK(pass || s_count == gevrHouseOccluders(&h, NULL, 0));
        /* the stairwell (x 3.3..4.8, z 0.9..3.0 on the stair's grid): straight down from over
         * the bedroom's floor onto the stair's walk there, not the bedroom's floor (2.8) */
        walk = walkY(&h, 0.0f, 4.0f, 2.0f);
        CHECK(walk > 1.0f && walk < 2.0f);
        CHECK(fabsf(hitY(4.0f, 4.0f, 2.0f, -1.0f) - (walk - d)) < 1e-3f);
        walk = walkY(&h, 0.0f, 3.4f, 0.95f);   /* by the landing's edge: down to the stair a step under it */
        CHECK(walk > 2.0f && walk < 2.8f - 0.1f);
        CHECK(fabsf(hitY(3.4f, 4.0f, 0.95f, -1.0f) - (walk - d)) < 1e-3f);
        /* and up from the stair through the living room's ceiling (2.5) and the bedroom's floor
         * to the bedroom's ceiling */
        CHECK(fabsf(hitY(4.0f, walkY(&h, 0.0f, 4.0f, 2.0f) + 0.3f, 2.0f, 1.0f) - (5.3f + d)) < 1e-3f);
        CHECK(fabsf(hitY(4.0f, 2.45f, 1.5f, 1.0f) - (5.3f + d)) < 1e-3f);
        /* the floors and ceilings beside it whole */
        CHECK(fabsf(hitY(1.0f, 4.0f, 3.5f, -1.0f) - (2.8f - d)) < 1e-3f);     /* the bedroom's (the bed is x 1.5..3.5, z 1..3) */
        CHECK(fabsf(hitY(3.2f, 4.0f, 0.95f, -1.0f) - (2.8f - d)) < 1e-3f);    /* to the stairwell's edge */
        CHECK(fabsf(hitY(4.0f, 4.0f, 0.75f, -1.0f) - (2.8f - d)) < 1e-3f);    /* the top step, the bedroom's */
        CHECK(fabsf(hitY(2.0f, 1.0f, 2.0f, 1.0f) - (2.5f + d)) < 1e-3f);      /* the living room's ceiling */
        CHECK(fabsf(hitY(4.0f, 1.0f, 3.6f, 1.0f) - (2.5f + d)) < 1e-3f);      /* ... in front of the stair */
        CHECK(fabsf(hitY(4.0f, 0.5f, 3.6f, -1.0f) + d) < 1e-3f);               /* the living room's floor */
        /* under the stair, the floor runs on: a body off its open side lands on it */
        CHECK(fabsf(hitY(4.0f, walkY(&h, 0.0f, 4.0f, 2.0f) - 0.05f, 2.0f, -1.0f) + d) < 1e-3f);
        /* a shot along the floor at the stair's foot stops on its walk */
        {
            const float o[3] = { 4.0f, 0.3f, 3.9f }, dz[3] = { 0.0f, 0.0f, -1.0f };
            const float t = rayHit(o, dz);
            CHECK(t > 0.5f && t < 1.5f);
        }
        /* the bedroom's floor is open where its walk is, no more (gevrHouseStairLeaves: not over
         * the stair's foot, z 3.3..3.6, which the bodies fell through till 2026-12-20, and the living
         * room's ceiling under it whole), over every cell of the stair's grid */
        {
            const GevrHouseStair *st = &h.stairs[0];
            int i, j, open = 0;
            for (j = 0; j < st->nz; j++)
                for (i = 0; i < st->nx; i++) {
                    const float x = st->x0 + ((float)i + 0.5f) * GEVR_HOUSE_STAIR_CELL;
                    const float z = st->z0 + ((float)j + 0.5f) * GEVR_HOUSE_STAIR_CELL;
                    const int leaves = gevrHouseStairLeaves(&h, 2.8f, x, z);
                    const float y = hitY(x, 3.2f, z, -1.0f);   /* under the bed's top (x 1.5..3.5, 3.3 m) */
                    open += leaves;
                    CHECK(leaves ? y < 2.8f - d - 0.1f : fabsf(y - (2.8f - d)) < 1e-3f);
                }
            CHECK(open == 40);   /* the flight: 8 rows of 5 */
            CHECK(fabsf(hitY(4.0f, 4.0f, 3.45f, -1.0f) - (2.8f - d)) < 1e-3f);
            CHECK(fabsf(hitY(4.0f, 1.0f, 3.45f, 1.0f) - (2.5f + d)) < 1e-3f);
        }
    }
    gevrHouseFree(&h);
}

/* the scanned treads are left out of the see-through mesh: the walk stands in for them, and a
 * guard on it is not cut at the legs by the steps in front of him (owner 2026-12-07) */
static void test_stair_treads(void)
{
    GevrHouse h;
    GevrHouseOccludeStats st;
    float *tris;
    int count = 0, i;
    build(&h, 1);
    CHECK(addStairMesh(&h) == 0);
    CHECK(gevrHouseFindStairs(&h) == 1);
    tris = gevrHouseOccludersMakeAt(&h, GEVR_HOUSE_OCCLUDE_FLOOR_DROP, 20000, &count, &st);
    CHECK(tris != NULL);
    CHECK(st.meshStair == 26);   /* the 13 treads' 26 triangles */
    for (i = st.surfaces; tris && i < count; i++) {
        const float *t = tris + (size_t)i * 9;
        const float x = (t[0] + t[3] + t[6]) / 3.0f, y = (t[1] + t[4] + t[7]) / 3.0f, z = (t[2] + t[5] + t[8]) / 3.0f;
        CHECK(!(x > 3.6f && x < 4.4f && z > 0.9f && z < 3.1f && y > 0.1f && y < 2.7f));   /* no tread kept */
    }
    free(tris);
    gevrHouseFree(&h);
}

/* the distance along a ray from (x, y, z) along (dx, 0, dz) to the nearest surface, or -1 */
static float alongFrom(float x, float y, float z, float dx, float dz)
{
    const float o[3] = { x, y, z }, d[3] = { dx, 0.0f, dz };
    return rayHit(o, d);
}

/* 2026-12-20 (test_house_figure_stairwell): a wall's and a floor's thickness are closed, as the
 * real ones are. A dead guard's body thrown down the figures' house's stairwell and through the
 * door to the kitchen dropped through the 12 cm between the two rooms' wall faces beside the door
 * frame (nothing under a doorway's threshold, nothing over the walls' top, nothing across the
 * door's sides) and out of the house; another lay in the bedroom's floor, in from the stairwell's
 * side between the living room's ceiling (2.5) and the bedroom's floor (2.8). The class: every
 * gap the scan leaves between a face and the face behind it, for the bodies and the shots. */
static void test_thickness(void)
{
    GevrHouse h;
    int pass;
    build(&h, 1);
    CHECK(addStairMesh(&h) == 0);
    CHECK(gevrHouseFindStairs(&h) == 1);
    for (pass = 0; pass < 2; pass++) {
        const float d = pass ? 0.0f : GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
        free(s_tris);
        s_count = gevrHouseOccludersAt(&h, d, NULL, 0);
        s_tris = malloc(sizeof(float) * 9 * (size_t)s_count);
        CHECK(s_tris && gevrHouseOccludersAt(&h, d, s_tris, s_count) == s_count);
        /* between the living room's wall (x 5) and the kitchen's (x 5.12): its top, the walls' */
        CHECK(fabsf(hitY(5.06f, 4.0f, 0.8f, -1.0f) - (2.5f + d)) < 1e-3f);
        /* the door through both (z 1.5..2.4, up to 2 m): its threshold the floors' surface, its
         * head 2 m, and its sides: along the wall's thickness out of the doorway, the frame */
        CHECK(fabsf(hitY(5.06f, 1.0f, 1.95f, -1.0f) + d) < 1e-3f);
        CHECK(fabsf(hitY(5.06f, 1.0f, 1.95f, 1.0f) - 2.0f) < 1e-3f);
        CHECK(fabsf(alongFrom(5.06f, 1.0f, 1.95f, 0.0f, -1.0f) - 0.45f) < 1e-3f);
        CHECK(fabsf(alongFrom(5.06f, 1.0f, 1.95f, 0.0f, 1.0f) - 0.45f) < 1e-3f);
        /* and through it nothing: from the living room to the kitchen's far wall (x 8) */
        CHECK(fabsf(alongFrom(4.5f, 1.0f, 1.95f, 1.0f, 0.0f) - 3.5f) < 1e-3f);
        /* the thickness's ends, at the house's front and back (z 0 and 4) */
        CHECK(fabsf(alongFrom(5.06f, 1.0f, 0.8f, 0.0f, -1.0f) - 0.8f) < 1e-3f);
        CHECK(fabsf(alongFrom(5.06f, 1.0f, 3.0f, 0.0f, 1.0f) - 1.0f) < 1e-3f);
        /* the bedroom's floor over the living room: its edge over the kitchen's ceiling (x 5),
         * from that ceiling up to the floor */
        CHECK(fabsf(alongFrom(5.5f, 2.65f, 2.0f, -1.0f, 0.0f) - 0.5f) < 1e-3f);
        CHECK(covered(2.0f, 2.65f, 0.0f) && covered(2.0f, 2.65f, 4.0f) && covered(0.0f, 2.65f, 2.0f));
        /* the stairwell's sides and its end over the stair's foot in it (x 3.3..4.8, z 0.9..3.3) */
        CHECK(fabsf(alongFrom(4.0f, 2.65f, 2.0f, 1.0f, 0.0f) - 0.8f) < 1e-3f);
        CHECK(fabsf(alongFrom(4.0f, 2.65f, 2.0f, -1.0f, 0.0f) - 0.7f) < 1e-3f);
        CHECK(fabsf(alongFrom(4.0f, 2.65f, 2.0f, 0.0f, 1.0f) - 1.3f) < 1e-3f);
        CHECK(fabsf(alongFrom(3.45f, 2.65f, 2.0f, 0.0f, 1.0f) - 1.3f) < 1e-3f);
        /* but not across the stair's top, where its walk comes up onto the bedroom's floor */
        CHECK(!covered(4.0f, 2.65f, 0.9f) && !covered(3.45f, 2.6f, 0.9f));
        /* nor under it, in the living room: the ceiling's hole and the floor's are one */
        CHECK(fabsf(hitY(4.0f, 2.0f, 2.0f, 1.0f) - (5.3f + d)) < 1e-3f);
    }
    gevrHouseFree(&h);

    /* one narrow room's two faces (a hall 0.5 m wide) are no wall's thickness: nothing between */
    {
        static const float hall[] = { 0, 0, 0.5f, 0, 0.5f, 3, 0, 3 };
        gevrHouseInit(&h);
        gevrHouseAddRoom(&h, 0.0f, 2.5f, hall, 4);
        gevrHouseAddWall(&h, 0, 0, 0, 0, 3, 0, 2.5f, 0);
        gevrHouseAddWall(&h, 0, 0.5f, 3, 0.5f, 0, 0, 2.5f, 0);
        take(&h);
        CHECK(alongFrom(0.25f, 1.0f, 1.5f, 0.0f, 1.0f) < 0.0f);
        CHECK(alongFrom(0.25f, 1.0f, 1.5f, 0.0f, -1.0f) < 0.0f);
        gevrHouseFree(&h);
    }
}

/* 2026-12-21 (review of the 0.6.6 batch): a stair whose top comes up at an upper room's outline,
 * not through a stairwell in it. The outline's edge over the room under it gets the floor's
 * thickness (slabs), but not across the stair's top: the stairwell's sides keep that way open,
 * and so does the outline. A landing over the living room's front (z 0..0.7) only; the test
 * house's stair (x 3.5..4.5) climbs to it from z 3.3, its top tread (2.6) at z 0.7..0.9. */
static void test_stair_at_outline(void)
{
    static const float living[] = { 0, 0, 5, 0, 5, 4, 0, 4 };
    static const float landing[] = { 0, 0, 5, 0, 5, 0.7f, 0, 0.7f };
    GevrHouse h;
    int k;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, living, 4);
    gevrHouseAddRoom(&h, 2.8f, 5.3f, landing, 4);
    s_meshNv = s_meshNi = 0;
    meshRect(0, 0, 5, 4, 0.0f);
    meshRect(0, 0, 5, 0.7f, 2.8f);
    for (k = 1; k <= 13; k++)
        meshRect(3.5f, 3.3f - 0.2f * (float)k, 4.5f, 3.5f - 0.2f * (float)k, 0.2f * (float)k);
    CHECK(gevrHouseAddMesh(&h, s_meshV, s_meshNv, s_meshI, s_meshNi) == 0);
    CHECK(gevrHouseFindStairs(&h) == 1);
    free(s_tris);
    s_count = gevrHouseOccludersAt(&h, 0.0f, NULL, 0);
    s_tris = malloc(sizeof(float) * 9 * (size_t)(s_count ? s_count : 1));
    CHECK(s_tris && gevrHouseOccludersAt(&h, 0.0f, s_tris, s_count) == s_count);
    /* the landing's edge over the living room, from its ceiling (2.5) up to the floor (2.8) */
    CHECK(covered(1.0f, 2.65f, 0.7f) && covered(2.5f, 2.65f, 0.7f));
    /* but none across the stair's top, where its walk comes up onto the landing */
    CHECK(!covered(3.75f, 2.65f, 0.7f) && !covered(4.25f, 2.65f, 0.7f));
    gevrHouseFree(&h);
}

int main(void)
{
    test_walls_and_openings();
    test_floors_and_ceilings();
    test_concave_floor();
    test_boxes();
    test_mesh();
    test_mesh_budget();
    test_short_buffer();
    test_stairwell();
    test_stair_treads();
    test_thickness();
    test_stair_at_outline();
    free(s_tris);
    if (s_failed) return 1;
    printf("house_occlude_native: ok\n");
    return 0;
}
