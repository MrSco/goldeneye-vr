/* port/src/gevr_house_tiles.c: the scanned home's floor as linked triangles (docs/house-mixed-reality.md) */
#include "gevr_house_tiles.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

static float triArea(const GevrHouseTri *t)
{
    return 0.5f * ((t->p[1][0] - t->p[0][0]) * (t->p[2][2] - t->p[0][2]) - (t->p[1][2] - t->p[0][2]) * (t->p[2][0] - t->p[0][0]));
}

/* every triangle turns the same way; every link is mutual and on a shared edge */
static void checkWellFormed(const GevrHouseTiles *t)
{
    int i, j;
    for (i = 0; i < t->count; i++) {
        CHECK(triArea(&t->tris[i]) > 0.0f);
        for (j = 0; j < 3; j++) {
            const int n = t->tris[i].link[j];
            const float *a = t->tris[i].p[j], *b = t->tris[i].p[(j + 1) % 3];
            int m, back = 0;
            if (n < 0) continue;
            CHECK(n != i && n < t->count);
            for (m = 0; m < 3; m++) {
                const float *c = t->tris[n].p[m], *d = t->tris[n].p[(m + 1) % 3];
                if (t->tris[n].link[m] == i && c[0] == b[0] && c[2] == b[2] && d[0] == a[0] && d[2] == a[2]) back = 1;
            }
            CHECK(back);
        }
    }
}

/* every doorway and stub joins a room triangle (its ends are in the outline): its strip of
 * triangles (a quad, or cut where a stair's grid crosses it) */
static void checkWaysJoin(const GevrHouseTiles *t)
{
    int i;
    for (i = 0; i < t->count; i++) {
        int j, m, joined = 0;
        if (t->tris[i].kind == GEVR_TRI_ROOM) continue;
        for (m = 0; m < t->count && !joined; m++) {
            if (t->tris[m].kind != t->tris[i].kind || t->tris[m].opening != t->tris[i].opening) continue;
            for (j = 0; j < 3; j++) {
                const int n = t->tris[m].link[j];
                if (n >= 0 && t->tris[n].kind == GEVR_TRI_ROOM) joined = 1;
            }
        }
        if (!joined) fprintf(stderr, "  triangle %d (opening %d) joins no room\n", i, t->tris[i].opening);
        CHECK(joined);
    }
}

static float roomArea(const GevrHouseTiles *t, int room)
{
    float a = 0.0f;
    int i;
    for (i = 0; i < t->count; i++) if (t->tris[i].room == room && t->tris[i].kind == GEVR_TRI_ROOM) a += triArea(&t->tris[i]);
    return a;
}

static void test_ground_floor(void)
{
    GevrHouse h;
    GevrHouseTiles t;
    unsigned char *seen;
    int living, kitchen, i, stubs = 0, doorways = 0;
    build(&h, 1);
    CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0);
    checkWellFormed(&t);
    checkWaysJoin(&t);
    CHECK(fabsf(roomArea(&t, 0) - 20.0f) < 0.01f);
    CHECK(fabsf(roomArea(&t, 1) - 2.88f * 4.0f) < 0.01f);
    living = gevrHouseTileAt(&t, 2.5f, 1.0f);
    kitchen = gevrHouseTileAt(&t, 6.5f, 2.0f);
    CHECK(living >= 0 && t.tris[living].room == 0);
    CHECK(kitchen >= 0 && t.tris[kitchen].room == 1);
    seen = (unsigned char *)calloc((size_t)t.count, 1);
    CHECK(gevrHouseTilesReach(&t, living, seen) == t.count);     /* one house: all of it reached */
    CHECK(seen[kitchen]);
    for (i = 0; i < t.count; i++) {
        if (t.tris[i].kind == GEVR_TRI_DOORWAY) doorways++;
        if (t.tris[i].kind == GEVR_TRI_STUB) { stubs++; CHECK(t.tris[i].opening == 3); }
    }
    CHECK(doorways == 2 && stubs == 2);
    CHECK(gevrHouseTileAt(&t, 5.06f, 1.95f) >= 0);                /* the doorway, in the wall */
    CHECK(gevrHouseTileAt(&t, 5.06f, 0.6f) < 0);                  /* the wall beside it */
    CHECK(gevrHouseTileAt(&t, 1.45f, -0.4f) >= 0);                /* out of the outside door */
    CHECK(gevrHouseTileAt(&t, 6.6f, 4.3f) < 0);                   /* nothing out of the window */
    CHECK(gevrHouseTileAt(&t, 1.5f, 3.4f) >= 0);                  /* the couch stands on the floor (a prop) */
    for (i = 0; i < t.count; i++) CHECK(t.tris[i].p[0][1] == 0.0f && t.tris[i].p[2][1] == 0.0f);
    /* walks: through the door, not the wall or the window; out of the front door */
    CHECK(gevrHouseTilesWalk(&t, living, 2.5f, 1.0f, 6.5f, 2.0f) == kitchen);
    CHECK(gevrHouseTilesWalk(&t, living, 2.5f, 1.0f, 6.5f, 0.5f) < 0);
    CHECK(gevrHouseTilesWalk(&t, kitchen, 6.5f, 2.0f, 6.6f, 4.3f) < 0);
    i = gevrHouseTilesWalk(&t, living, 2.5f, 1.0f, 1.45f, -0.4f);
    CHECK(i >= 0 && t.tris[i].kind == GEVR_TRI_STUB);
    CHECK(gevrHouseTilesWalk(&t, living, 2.5f, 1.0f, 3.0f, -0.4f) < 0);
    CHECK(gevrHouseTilesWalk(&t, living, 2.5f, 1.0f, 2.5f, 1.0f) == living);
    free(seen);
    gevrHouseTilesFree(&t);
    gevrHouseFree(&h);
}

static void test_no_door(void)
{
    GevrHouse h;
    GevrHouseTiles t;
    unsigned char *seen;
    build(&h, 0);
    CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0);
    checkWellFormed(&t);
    seen = (unsigned char *)calloc((size_t)t.count, 1);
    gevrHouseTilesReach(&t, gevrHouseTileAt(&t, 2.5f, 1.0f), seen);
    CHECK(!seen[gevrHouseTileAt(&t, 6.5f, 2.0f)]);
    free(seen);
    gevrHouseTilesFree(&t);
    gevrHouseFree(&h);
}

/* an L-shaped room (reflex corner) and a door on a corner */
static void test_shapes(void)
{
    static const float ell[] = { 0, 0, 4, 0, 4, 2, 2, 2, 2, 4, 0, 4 };
    GevrHouse h;
    GevrHouseTiles t;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, ell, 6);
    gevrHouseAddOpening(&h, 0, GEVR_HOUSE_DOOR, 3.1f, 0, 4.0f, 0, 0, 2);   /* ends at the corner */
    CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0);
    checkWellFormed(&t);
    CHECK(fabsf(roomArea(&t, 0) - 12.0f) < 0.01f);
    CHECK(gevrHouseTileAt(&t, 3.0f, 3.0f) < 0);                   /* the L's missing corner */
    CHECK(gevrHouseTileAt(&t, 3.5f, -0.3f) >= 0);                 /* out of the door */
    CHECK(gevrHouseTilesReach(&t, 0, NULL) == t.count);
    gevrHouseTilesFree(&t);
    gevrHouseFree(&h);
}

/* several doors along one long wall: ear clipping leaves no vertex in a straight edge, so
 * each door's ends must still get into the room's triangles */
static void test_doors_in_a_row(void)
{
    static const float hall[] = { 0, 0, 10, 0, 10, 2, 0, 2 };
    GevrHouse h;
    GevrHouseTiles t;
    int i, d;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, hall, 4);
    for (d = 0; d < 4; d++)
        gevrHouseAddOpening(&h, 0, GEVR_HOUSE_DOOR, 1.0f + 2.3f * (float)d, 2.0f, 1.9f + 2.3f * (float)d, 2.0f, 0, 2);
    gevrHouseAddOpening(&h, 0, GEVR_HOUSE_DOOR, 9.95f, 0.6f, 9.95f, 1.4f, 0, 2);   /* a little off the end wall */
    CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0);
    checkWellFormed(&t);
    checkWaysJoin(&t);
    CHECK(fabsf(roomArea(&t, 0) - 20.0f) < 0.01f);
    for (d = 0; d < 4; d++) CHECK(gevrHouseTileAt(&t, 1.45f + 2.3f * (float)d, 2.3f) >= 0);
    CHECK(gevrHouseTileAt(&t, 10.3f, 1.0f) >= 0);
    CHECK(gevrHouseTilesReach(&t, 0, NULL) == t.count);
    for (i = 0, d = 0; i < t.count; i++) d += t.tris[i].kind == GEVR_TRI_STUB;
    CHECK(d == 10);
    gevrHouseTilesFree(&t);
    gevrHouseFree(&h);
}

/* a door out and, 5 cm along the same 6 m wall, the doorway to the next room (owner 2026-12-08:
 * the overlap test's margin was 1% of the wall, 6 cm here, so the doorway was dropped and the
 * rooms never joined; Horde's guards had no walk to him). The door out comes first, as in his scan. */
static void test_doors_side_by_side(void)
{
    static const float a[] = { 0, 0, 6, 0, 6, 2, 0, 2 }, b[] = { 0, 2.05f, 3.95f, 2.05f, 3.95f, 4, 0, 4 };
    GevrHouse h;
    GevrHouseTiles t;
    unsigned char *seen;
    int i, doorways = 0, stubs = 0, inA, inB;
    gevrHouseInit(&h);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, a, 4);
    gevrHouseAddRoom(&h, 0.0f, 2.5f, b, 4);
    gevrHouseAddOpening(&h, 0, GEVR_HOUSE_DOOR, 3.97f, 2.0f, 5.26f, 2.0f, 0, 2);    /* out, past room B's end */
    gevrHouseAddOpening(&h, 0, GEVR_HOUSE_DOOR, 3.04f, 2.0f, 3.92f, 2.0f, 0, 2);    /* to room B: 5 cm before it */
    gevrHouseAddOpening(&h, 1, GEVR_HOUSE_DOOR, 3.90f, 2.05f, 3.04f, 2.05f, 0, 2);  /* ...and its other side */
    CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0);
    checkWellFormed(&t);
    checkWaysJoin(&t);
    for (i = 0; i < t.count; i++) {
        if (t.tris[i].kind == GEVR_TRI_DOORWAY) doorways++;
        if (t.tris[i].kind == GEVR_TRI_STUB) stubs++;
    }
    CHECK(doorways > 0);   /* the doorway is built */
    CHECK(stubs > 0);      /* and the door out beside it */
    inA = gevrHouseTileAt(&t, 1.0f, 1.0f);
    inB = gevrHouseTileAt(&t, 1.0f, 3.0f);
    CHECK(inA >= 0 && inB >= 0);
    seen = (unsigned char *)calloc((size_t)t.count, 1);
    if (inA >= 0 && inB >= 0) {
        gevrHouseTilesReach(&t, inA, seen);
        CHECK(seen[inB]);  /* the rooms join */
    }
    CHECK(fabsf(roomArea(&t, 0) - 12.0f) < 0.01f);
    free(seen);
    gevrHouseTilesFree(&t);
    gevrHouseFree(&h);
}

static void test_private_house(const char *path)
{
    GevrHouse h;
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int nl, l;
    gevrHouseInit(&h);
    if (gevrHouseLoad(&h, path) != 0) { fprintf(stderr, "FAIL could not read %s\n", path); s_failed++; return; }
    nl = gevrHouseFloorLevels(&h, levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < nl; l++) {
        GevrHouseTiles t;
        unsigned char *seen;
        int i, parts = 0, stubs = 0, doorways = 0;
        if (gevrHouseTilesBuild(&t, &h, levels[l]) != 0) { fprintf(stderr, "FAIL floor %.2f\n", levels[l]); s_failed++; continue; }
        checkWellFormed(&t);
        checkWaysJoin(&t);
        seen = (unsigned char *)calloc((size_t)t.count, 1);
        for (i = 0; i < t.count; i++) {
            if (t.tris[i].kind == GEVR_TRI_DOORWAY) doorways++;
            if (t.tris[i].kind == GEVR_TRI_STUB) stubs++;
        }
        {
            unsigned char *all = (unsigned char *)calloc((size_t)t.count, 1);
            for (i = 0; i < t.count; i++) {
                int k;
                if (all[i]) continue;
                parts++;
                gevrHouseTilesReach(&t, i, seen);
                for (k = 0; k < t.count; k++) all[k] |= seen[k];
            }
            free(all);
        }
        printf("  floor %.2f m: %d triangles, %d doorway and %d stub triangles, %d separate parts\n",
               levels[l], t.count, doorways, stubs, parts);
        free(seen);
        gevrHouseTilesFree(&t);
    }
    gevrHouseFree(&h);
}

int main(int argc, char **argv)
{
    test_ground_floor();
    test_no_door();
    test_shapes();
    test_doors_in_a_row();
    test_doors_side_by_side();
    if (argc > 1) test_private_house(argv[1]);
    if (s_failed) {
        fprintf(stderr, "house tiles: %d checks failed\n", s_failed);
        return 1;
    }
    printf("house tiles: all checks passed\n");
    return 0;
}
