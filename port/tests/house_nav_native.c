/* port/src/gevr_house_nav.c: where guards walk in the scanned home (docs/house-mixed-reality.md) */
#include "gevr_house_nav.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

static int at(const GevrNavGrid *g, float x, float z) { return gevrNavCellAt(g, x, z); }

static void test_ground_floor(void)
{
    GevrHouse h;
    GevrNavGrid g;
    int *dist;
    int living, kitchen;
    build(&h, 1);
    CHECK(gevrNavBuild(&g, &h, 0.0f, 0.25f) == 0);
    living = at(&g, 2.5f, 1.0f);
    kitchen = at(&g, 6.5f, 2.0f);
    CHECK(gevrNavWalkable(&g, living) && g.room[living] == 0);
    CHECK(gevrNavWalkable(&g, kitchen) && g.room[kitchen] == 1);
    dist = (int *)malloc(sizeof(int) * (size_t)(g.nx * g.nz));
    CHECK(gevrNavReach(&g, living, dist) > 100);
    CHECK(dist[kitchen] > 0);                                         /* through the door */
    /* beside the door, the wall: from one side of it to the other is the way round, by the door */
    CHECK(dist[at(&g, 5.3f, 0.6f)] - dist[at(&g, 4.8f, 0.6f)] > 4);
    CHECK(!gevrNavLinked(&g, at(&g, 4.9f, 0.6f), at(&g, 4.9f, 0.6f) + 1) || !gevrNavLinked(&g, at(&g, 4.9f, 0.6f) + 1, at(&g, 4.9f, 0.6f) + 2));
    CHECK(!gevrNavWalkable(&g, at(&g, 1.5f, 3.4f)));                 /* the couch */
    {
        /* no guard stands within his body's room of it; some cells just off it are kept clear */
        int c, band = 0;
        for (c = 0; c < g.nx * g.nz; c++) {
            float x, z;
            gevrNavCellCentre(&g, c, &x, &z);
            if (fabsf(x - 1.5f) <= 1.0f + 0.149f && fabsf(z - 3.4f) <= 0.45f + 0.149f) {
                CHECK(!gevrNavWalkable(&g, c));
                if (fabsf(x - 1.5f) > 1.0f || fabsf(z - 3.4f) > 0.45f) band++;
            }
        }
        CHECK(band > 0);
    }
    CHECK(gevrNavWalkable(&g, at(&g, 3.5f, 2.0f)));                  /* over the rug */
    CHECK(gevrNavWalkable(&g, at(&g, 7.6f, 2.0f)));                  /* under the shelf */
    CHECK(gevrNavWalkable(&g, at(&g, 2.5f, 2.0f)));                  /* the bed is upstairs */
    CHECK(!gevrNavWalkable(&g, at(&g, 6.6f, 4.3f)));                 /* nothing through the window */
    /* the door out of the house: a little way out of it, reachable; beside it, not */
    CHECK(gevrNavWalkable(&g, at(&g, 1.45f, -0.4f)));
    CHECK(dist[at(&g, 1.45f, -0.4f)] > 0);
    CHECK(!gevrNavWalkable(&g, at(&g, 3.0f, -0.4f)));
    free(dist);
    gevrNavFree(&g);
    gevrHouseFree(&h);
}

static void test_no_door(void)
{
    GevrHouse h;
    GevrNavGrid g;
    int *dist;
    build(&h, 0);
    CHECK(gevrNavBuild(&g, &h, 0.0f, 0.25f) == 0);
    dist = (int *)malloc(sizeof(int) * (size_t)(g.nx * g.nz));
    gevrNavReach(&g, at(&g, 2.5f, 1.0f), dist);
    CHECK(dist[at(&g, 6.5f, 2.0f)] < 0);                              /* the kitchen is shut off */
    free(dist);
    gevrNavFree(&g);
    gevrHouseFree(&h);
}

/* two rooms touching with no gap: the shared wall face blocks, an invisible one doesn't */
static void test_thin_walls(void)
{
    static const float a[] = { 0, 0, 3, 0, 3, 3, 0, 3 }, b[] = { 3, 0, 6, 0, 6, 3, 3, 3 };
    GevrHouse h;
    GevrNavGrid g;
    int *dist;
    int pass;
    for (pass = 0; pass < 2; pass++) {
        gevrHouseInit(&h);
        gevrHouseAddRoom(&h, 0, 2.5f, a, 4);
        gevrHouseAddRoom(&h, 0, 2.5f, b, 4);
        gevrHouseAddWall(&h, 0, 3, 0, 3, 3, 0, 2.5f, pass);
        CHECK(gevrNavBuild(&g, &h, 0.0f, 0.25f) == 0);
        dist = (int *)malloc(sizeof(int) * (size_t)(g.nx * g.nz));
        gevrNavReach(&g, at(&g, 1.5f, 1.5f), dist);
        CHECK(pass ? dist[at(&g, 4.5f, 1.5f)] > 0 : dist[at(&g, 4.5f, 1.5f)] < 0);
        free(dist);
        gevrNavFree(&g);
        gevrHouseFree(&h);
    }
}

static void test_upstairs(void)
{
    GevrHouse h;
    GevrNavGrid g;
    build(&h, 1);
    CHECK(gevrNavBuild(&g, &h, 2.8f, 0.25f) == 0);
    CHECK(!gevrNavWalkable(&g, at(&g, 2.5f, 2.0f)));                  /* the bed */
    CHECK(gevrNavWalkable(&g, at(&g, 0.5f, 0.5f)) && g.room[at(&g, 0.5f, 0.5f)] == 2);
    CHECK(at(&g, 6.5f, 2.0f) < 0 || !gevrNavWalkable(&g, at(&g, 6.5f, 2.0f)));   /* no kitchen up here */
    gevrNavFree(&g);   /* gevrNavBuild starts by clearing the grid: a built one is freed first */
    CHECK(gevrNavBuild(&g, &h, 9.0f, 0.25f) == -1);                   /* no floor there */
    gevrNavFree(&g);
    gevrHouseFree(&h);
}

/* the owner's scan (kept out of the repo), when given: every room on a floor is reached */
static void test_private_house(const char *path)
{
    GevrHouse h;
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int nl, l, r;
    gevrHouseInit(&h);
    if (gevrHouseLoad(&h, path) != 0) { fprintf(stderr, "FAIL could not read %s\n", path); s_failed++; return; }
    nl = gevrHouseFloorLevels(&h, levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < nl; l++) {
        GevrNavGrid g;
        int best = -1, bestCount = 0, c, *dist;
        if (gevrNavBuild(&g, &h, levels[l], 0.25f) != 0) { fprintf(stderr, "FAIL floor %.2f\n", levels[l]); s_failed++; continue; }
        dist = (int *)malloc(sizeof(int) * (size_t)(g.nx * g.nz));
        /* the biggest walkable area, and which rooms it reaches */
        for (c = 0; c < g.nx * g.nz; c++) {
            int n;
            if (!gevrNavWalkable(&g, c)) continue;
            n = gevrNavReach(&g, c, NULL);
            if (n > bestCount) { bestCount = n; best = c; }
        }
        gevrNavReach(&g, best, dist);
        printf("  floor %.2f m: %d walkable cells, %d in the largest area;", levels[l], gevrNavWalkableCount(&g), bestCount);
        for (r = 0; r < h.roomCount; r++) {
            int inRoom = 0, reached = 0;
            if (fabsf(h.rooms[r].floorY - levels[l]) >= 0.5f) continue;
            for (c = 0; c < g.nx * g.nz; c++) if (gevrNavWalkable(&g, c) && g.room[c] == r) { inRoom++; if (dist[c] >= 0) reached++; }
            printf(" room %d %d/%d", r, reached, inRoom);
        }
        printf("\n");
        free(dist);
        gevrNavFree(&g);
    }
    gevrHouseFree(&h);
}

/* a house of any size fails cleanly (it can come from the host): a grid of 65536 x 65536
 * cells (a 16 km room) is refused, its size not wrapped in 32 bits (review 2026-12-10) */
static void test_too_big(void)
{
    static const float side = 16383.5f;
    const float xz[8] = { 0.0f, 0.0f, side, 0.0f, side, side, 0.0f, side };
    GevrHouse h;
    GevrNavGrid g;
    gevrHouseInit(&h);
    CHECK(gevrHouseAddRoom(&h, 0.0f, 2.5f, xz, 4) == 0);
    CHECK(gevrNavBuild(&g, &h, 0.0f, 0.25f) == -1);
    CHECK(g.flags == NULL && g.room == NULL);
    gevrHouseFree(&h);
}

int main(int argc, char **argv)
{
    test_too_big();
    test_ground_floor();
    test_no_door();
    test_thin_walls();
    test_upstairs();
    if (argc > 1) test_private_house(argv[1]);
    if (s_failed) {
        fprintf(stderr, "house nav: %d checks failed\n", s_failed);
        return 1;
    }
    printf("house nav: all checks passed\n");
    return 0;
}
