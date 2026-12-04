/* The scanned home as see-through surfaces (port/src/gevr_house_occlude.c): what hides a
 * guard over passthrough and what must not (a door, a window, the floor under his feet) */
#include "gevr_house_occlude.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "house_fixture.inc.h"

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

int main(void)
{
    test_walls_and_openings();
    test_floors_and_ceilings();
    test_concave_floor();
    test_boxes();
    test_mesh();
    test_mesh_budget();
    test_short_buffer();
    free(s_tris);
    if (s_failed) return 1;
    printf("house_occlude_native: ok\n");
    return 0;
}
