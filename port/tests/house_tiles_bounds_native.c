/* port/src/gevr_house_tiles.c: a floor outline of any shape fails cleanly (review 2026-12-10,
 * finding 3). A house comes from a scan or from the host (NET_MSG_HOUSE). A stair grid's cell
 * piece is clipped from a room's outline (tilesClip, into static buffers of TILES_GRIDV + 16
 * points) and ear-clipped (tilesEarClipY, idx[TILES_MAXV] on the stack); neither checked its
 * room. Built with -fstack-protector-all (test_house.py), so a stack overrun stops the run.
 * The static functions are reached by including the file. */
#include "../src/gevr_house_tiles.c"

#include <math.h>
#include <stdio.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

/* a comb across x = 0: n points, every edge crossing the line, so the part at x >= 0 has a
 * point more for each crossing: half as many points again as there are teeth */
static void clipCapacity(void)
{
    enum { N = 40, MAX = 48, ROOM = 64 };
    TilesPt in[N], out[ROOM];
    int i, m;
    for (i = 0; i < N; i++) {
        in[i].x = (i & 1) ? 1.0f : -1.0f;
        in[i].z = (float)i * 0.1f;
    }
    for (i = 0; i < ROOM; i++) { out[i].x = 1234.0f; out[i].z = 5678.0f; }
    /* with room for all of it, it fits: N/2 inside, N crossings */
    m = tilesClip(in, N, out, ROOM, 0, 0.0f, 1);
    CHECK(m == N / 2 + N);
    for (i = 0; i < ROOM; i++) { out[i].x = 1234.0f; out[i].z = 5678.0f; }
    /* with room for MAX: refused, and nothing written past MAX */
    m = tilesClip(in, N, out, MAX, 0, 0.0f, 1);
    CHECK(m == -1);
    for (i = MAX; i < ROOM; i++) CHECK(out[i].x == 1234.0f && out[i].z == 5678.0f);
}

/* a round outline of more points than idx[] holds: left out, counted, nothing written */
static void earClipCapacity(void)
{
    enum { N = TILES_MAXV + 40 };
    static TilesPt pts[N];
    static float ys[N];
    GevrHouseTiles t;
    int i;
    memset(&t, 0, sizeof(t));
    for (i = 0; i < N; i++) {
        const float a = 6.2831853f * (float)i / (float)N;
        pts[i].x = 2.0f * cosf(a);
        pts[i].z = 2.0f * sinf(a);
        ys[i] = 0.0f;
    }
    CHECK(tilesEarClipY(&t, pts, ys, N, 0.0f, 0) == 0);
    CHECK(t.dropped == 1);
    CHECK(t.count == 0);
    /* TILES_MAXV points still go in whole: n - 2 triangles */
    memset(&t, 0, sizeof(t));
    for (i = 0; i < TILES_MAXV; i++) {
        const float a = 6.2831853f * (float)i / (float)TILES_MAXV;
        pts[i].x = 2.0f * cosf(a);
        pts[i].z = 2.0f * sinf(a);
    }
    CHECK(tilesEarClipY(&t, pts, ys, TILES_MAXV, 0.0f, 0) == 0);
    CHECK(t.dropped == 0);
    CHECK(t.count == TILES_MAXV - 2);
    gevrHouseTilesFree(&t);
}

/* a room more cells wide than the nav grid takes, a stair in it (finding 5: a host's room of a
 * kilometre looped every peer's floor tiles for minutes): the floor is refused, nothing kept;
 * one just under it is still cut on the grid */
static void roomTooBig(void)
{
    const float y[4] = { 0.2f, 0.4f, 0.6f, 0.8f };
    float side;
    for (side = 76.0f; side <= 80.0f; side += 4.0f) {
        const float xz[8] = { 0.0f, 0.0f, side, 0.0f, side, side, 0.0f, side };
        GevrHouse h;
        GevrHouseTiles t;
        gevrHouseInit(&h);
        CHECK(gevrHouseAddRoom(&h, 0.0f, 2.5f, xz, 4) == 0);
        CHECK(gevrHouseAddStair(&h, 0.0f, 3.0f, 1.2f, 1.2f, 2, 2, y) == 0);
        if (side < 78.0f) {
            CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == 0 && t.count > 0);
            gevrHouseTilesFree(&t);
        } else {
            CHECK(gevrHouseTilesBuild(&t, &h, 0.0f) == -1 && t.count == 0 && t.tris == NULL);
        }
        gevrHouseFree(&h);
    }
}

int main(void)
{
    clipCapacity();
    earClipCapacity();
    roomTooBig();
    if (s_failed) {
        fprintf(stderr, "house_tiles_bounds_native: %d failed\n", s_failed);
        return 1;
    }
    printf("house_tiles_bounds_native: an outline too big to clip or ear-clip, or a room too big to grid, is left out\n");
    return 0;
}
