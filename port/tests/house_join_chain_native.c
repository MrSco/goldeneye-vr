/* src/game/gevr_house_setup.c houseJoinChain: a joined door's way to the level's paths along
 * GoldenEye's tiles, as written (put in by test_house_join_chain.py). A way of all
 * HOUSE_JOIN_TILES tiles has a point in each and the goal's pad after them: pt[] and ptTile[]
 * were one short (review 2026-12-10, finding 12). The buffers it allocates carry a guard band,
 * checked as they are freed. */
#include <ultra64.h>
#include <bondtypes.h>
#include "game/stan.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#define LOG_NOTE 1
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }

/* the guarded heap: each block's GUARD bytes after it must still be 0xA5 when it is freed */
#define GUARD 64
static int s_overrun;
static void *guardMalloc(size_t n)
{
    unsigned char *p = (unsigned char *)malloc(sizeof(size_t) + n + GUARD);
    if (!p) return NULL;
    memcpy(p, &n, sizeof(size_t));
    memset(p + sizeof(size_t) + n, 0xA5, GUARD);
    return p + sizeof(size_t);
}
static void guardFree(void *q)
{
    unsigned char *p = (unsigned char *)q;
    size_t n, k;
    if (!p) return;
    p -= sizeof(size_t);
    memcpy(&n, p, sizeof(size_t));
    for (k = 0; k < GUARD; k++)
        if (p[sizeof(size_t) + n + k] != 0xA5) { s_overrun++; break; }
    free(p);
}

/* the level: a corridor of tiles 10 units long in x, tile i linked to i + 1 by its edge 0 and to
 * i - 1 by its edge 1; GoldenEye's tile links are (offset from standTileStart) >> 3 */
#define TILES 2048
#define TILE_BYTES 32   /* 8 + 8 * 3 points */
StandTile *standTileStart;
f32 inv_level_scale = 1.0f;
static unsigned char s_stan[0x80 + TILES * TILE_BYTES];

static StandTile *tileAt(int i) { return (StandTile *)(s_stan + 0x80 + (size_t)i * TILE_BYTES); }

void getTileMidPoint(StandTile *tile, coord3d *out)
{
    const int i = (int)(((unsigned char *)tile - s_stan - 0x80) / TILE_BYTES);
    out->x = 10.0f * (float)i + 5.0f;
    out->y = 0.0f;
    out->z = 5.0f;
}
f32 stanGetPositionYValue(StandTile *tile, f32 p_x, f32 p_z) { (void)tile; (void)p_x; (void)p_z; return 0.0f; }
/* the corridor is straight: every walk gets there */
s32 walkTilesBetweenPoints_NoCallback(StandTile **tileStack, f32 start_x, f32 start_z, f32 dest_x, f32 dest_z)
{
    int i = (int)floorf(dest_x / 10.0f);
    (void)start_x; (void)start_z; (void)dest_z;
    if (i < 0) i = 0;
    if (i >= TILES) i = TILES - 1;
    *tileStack = tileAt(i);
    return 1;
}

#define malloc guardMalloc
#define free guardFree

/* INSERT_JOIN */

#undef malloc
#undef free

static void corridor(int tiles)
{
    int i;
    memset(s_stan, 0, sizeof(s_stan));
    standTileStart = (StandTile *)s_stan;
    for (i = 0; i < tiles; i++) {
        StandTile *t = tileAt(i);
        t->room = 5;
        t->tail.half = (s16)(3 << 12);
        t->points[0].x = (s16)(10 * (i + 1)); t->points[0].z = 0;
        t->points[1].x = (s16)(10 * (i + 1)); t->points[1].z = 10;
        t->points[2].x = (s16)(10 * i);       t->points[2].z = 5;
        if (i + 1 < tiles) t->points[0].link = (u16)((0x80 + (i + 1) * TILE_BYTES) >> 3);
        if (i > 0) t->points[1].link = (u16)((0x80 + (i - 1) * TILE_BYTES) >> 3);
    }
}

/* the door's waypoint 0 on the corridor's first tile, the level's waypoint 1 on tile `goal` */
static s32 join(int tiles, int goal, s32 *adj, s32 *deg)
{
    PadRecord pads[2 + HOUSE_JOIN_CHAIN];
    waypoint ways[2 + HOUSE_JOIN_CHAIN];
    u8 gone[2] = { 0, 0 };
    s32 wayCount = 2, padCount = 2;
    corridor(tiles);
    memset(pads, 0, sizeof(pads));
    memset(ways, 0, sizeof(ways));
    pads[0].pos.x = 5.0f; pads[0].pos.z = 5.0f; pads[0].stan = tileAt(0);
    pads[1].pos.x = 10.0f * (float)goal + 5.0f; pads[1].pos.z = 5.0f; pads[1].stan = tileAt(goal);
    ways[0].padID = 0;
    ways[1].padID = 1;
    memset(deg, 0, sizeof(s32) * (2 + HOUSE_JOIN_CHAIN));
    return houseJoinChain(pads, ways, gone, adj, deg, 2, &wayCount, &padCount, 0, 1, 2, NULL, 0);
}

int main(void)
{
    static s32 adj[(2 + HOUSE_JOIN_CHAIN) * HOUSE_ADJ_MAX];
    s32 deg[2 + HOUSE_JOIN_CHAIN];
    /* a short way: joined straight, door waypoint to the level's */
    s_overrun = 0;
    CHECK(join(16, 15, adj, deg) == 1);
    CHECK(deg[0] == 1 && adj[0] == 1 && deg[1] == 1 && adj[HOUSE_ADJ_MAX] == 0);
    CHECK(s_overrun == 0);
    /* the longest way it searches: all HOUSE_JOIN_TILES tiles, the goal on the last */
    s_overrun = 0;
    CHECK(join(TILES, TILES - 1, adj, deg) == 1);
    CHECK(deg[0] == 1 && adj[0] == 1);
    CHECK(s_overrun == 0);
    if (s_overrun) fprintf(stderr, "  %d of its buffers written past their end\n", s_overrun);
    if (s_failed) {
        fprintf(stderr, "house_join_chain_native: %d failed\n", s_failed);
        return 1;
    }
    printf("house_join_chain_native: a way of all %d tiles fits its buffers\n", TILES);
    return 0;
}
