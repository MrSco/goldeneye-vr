/* port/src/gevr_house_stan.c: the scanned home added to a level's collision tiles, read
 * back by GoldenEye's own stan code (src/game/stan.c, its functions put in by
 * test_house.py): the room tables, the tile under a point and the walk between two. */
#include <ultra64.h>
#include <bondtypes.h>
#include "game/stan.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_stage.h"
#include "gevr_house_stan.h"
#include "gevr_house_stairs.h"

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#define LOG_NOTE 1
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
struct StanPrefixRecord *stan_prefix;
StandTile *firststaninroom[139];
StanRoomBounds g_StanRoomBounds[139];
s32 dword_CODE_bss_8007B9DC;
f32 level_scale = 1.0f, inv_level_scale = 1.0f;
StandTile *standTileStart, *stanTileEnd, *stanSavedColl_tile;
s32 stanSavedColl_pointI;
static s32 gevrStanWalkReports;
/* gevr_house_level.c's: the house stands in the level (stanFindTileBelowPos's whole-tile test) */
static int s_inLevel;
int gevrHouseLevelInLevel(void) { return s_inLevel; }
static u32 gevrStanWalkLink;
static StandTile *gevrStanWalkLinked;
u8 list_of_tilesizes[] = { 0x20, 0x20, 0x20, 0x20, 0x28, 0x30, 0x38, 0x40, 0x48, 0x50, 0x58, 0x00 };

/* INSERT_STAN */

#include "house_fixture.inc.h"
#include "house_stair_mesh.inc.h"

/* a level of one square floor tile, x and z -2000..2000 stan units, room 1 */
static size_t levelStan(u8 *buf, size_t capacity)
{
    static const s16 corners[4][2] = { { -2000, -2000 }, { -2000, 2000 }, { 2000, 2000 }, { 2000, -2000 } };
    u8 *p = buf;
    size_t size;
    int k;
    memset(buf, 0, capacity);
    p[7] = 12;                                  /* the one room's tiles at 12 */
    p += 12;
    p[0] = 0x00; p[1] = 0x01; p[2] = 0x01; p[3] = 1;   /* id 0x000101, room 1 */
    p[4] = 0x0F; p[5] = 0xFF; p[6] = 0x41; p[7] = 0x20;
    for (k = 0; k < 4; k++) {
        u8 *q = p + 8 + 8 * k;
        q[0] = (u8)((u16)corners[k][0] >> 8); q[1] = (u8)corners[k][0];
        q[4] = (u8)((u16)corners[k][1] >> 8); q[5] = (u8)corners[k][1];
    }
    size = 12 + 40 + 32;                        /* the tile, then the end marker */
    return gevrConvertStan(buf, size, capacity);
}

/* GoldenEye's stan load: the tables stanLoadFile builds */
static void load(u8 *buf, float scale)
{
    StandTile *tile;
    stan_prefix = (struct StanPrefixRecord *)buf;
    standTileStart = (StandTile *)((u8 *)stan_prefix->ptr_firstroom - 0x80);
    for (tile = stan_prefix->ptr_firstroom; *(u32 *)tile; tile = (StandTile *)((u8 *)tile + list_of_tilesizes[(tile->tail.half >> 12) & 0xF])) {}
    stanTileEnd = tile;
    level_scale = scale;
    inv_level_scale = 1.0f / scale;
    stanBuildRoomData();
}

static StandTile *below(const GevrHouseStanPlace *pl, float x, float y, float z, float *ty)
{
    float h[3] = { x, y, z }, w[3];
    coord3d pos;
    gevrHouseToWorld(pl, h, w);
    pos.x = w[0]; pos.y = w[1]; pos.z = w[2];
    return stanFindTileBelowPos(&pos, NULL, ty);
}

/* GoldenEye's walk from the tile under a to b: 1 there (the tile it ends on in *end) */
static int walk(const GevrHouseStanPlace *pl, float ax, float az, float bx, float bz, float y, StandTile **end)
{
    float a[3] = { ax, y, az }, b[3] = { bx, y, bz }, wa[3], wb[3];
    StandTile *tile = below(pl, ax, y + 1.0f, az, NULL);
    int ok;
    if (!tile) return -1;
    gevrHouseToWorld(pl, a, wa);
    gevrHouseToWorld(pl, b, wb);
    ok = walkTilesBetweenPoints_NoCallback(&tile, wa[0], wa[2], wb[0], wb[2]);
    if (end) *end = tile;
    return ok;
}

/* the line a -> b passes within d of a triangle corner (a door jamb: rounding to stan
 * units, or a hair's breadth, decides whether it goes through) */
static int nearCorner(const GevrHouseTiles *t, float ax, float az, float bx, float bz, float d)
{
    const float dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
    int i, j;
    for (i = 0; i < t->count; i++)
        for (j = 0; j < 3; j++) {
            const float px = t->tris[i].p[j][0], pz = t->tris[i].p[j][2];
            float u = l2 > 0.0f ? ((px - ax) * dx + (pz - az) * dz) / l2 : 0.0f, ex, ez;
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            ex = ax + u * dx - px;
            ez = az + u * dz - pz;
            if (ex * ex + ez * ez < d * d) return 1;
        }
    return 0;
}

static size_t addHouse(u8 *buf, size_t size, size_t capacity, const GevrHouse *h, float scale, int bgRooms,
                       GevrHouseStanPlace *pl, GevrHouseTiles *floors, int *floorCount)
{
    GevrStanInfo info;
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int nl, l;
    CHECK(gevrStanInfo(buf, size, &info) == 0);
    if (gevrHouseStanPlan(h, &info, scale, bgRooms, pl) != 0) return 0;
    nl = gevrHouseFloorLevels(h, levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < nl; l++) CHECK(gevrHouseTilesBuild(&floors[l], h, levels[l]) == 0);
    gevrHouseTilesCrossLink(floors, nl);
    *floorCount = nl;
    return gevrHouseStanAppend(buf, size, capacity, floors, nl, pl, NULL);
}

static void freeFloors(GevrHouseTiles *floors, int n)
{
    int i;
    for (i = 0; i < n; i++) gevrHouseTilesFree(&floors[i]);
}

static void test_fixture(float scale)
{
    static u8 buf[1 << 16], before[1 << 16];
    GevrHouse h;
    GevrHouseStanPlace pl;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    GevrStanInfo info;
    StandTile *tile, *end;
    float y;
    int nf = 0, i, total = 0, runs = 0, last = -1;
    size_t size = levelStan(buf, sizeof(buf)), grown;
    CHECK(size > 0);
    build(&h, 1);
    memcpy(before, buf, sizeof(buf));
    grown = addHouse(buf, size, sizeof(buf), &h, scale, 3, &pl, floors, &nf);
    CHECK(grown > size);
    for (i = 0; i < nf; i++) total += floors[i].count;
    CHECK(grown == size + (size_t)total * 32);
    CHECK(pl.firstRoom == 4 && pl.rooms == 3);
    CHECK(gevrStanInfo(buf, grown, &info) == 0);
    CHECK(info.tiles == 1 + total && info.maxRoom == 6);
    load(buf, scale);

    /* one run of tiles per room, as the room table needs */
    for (tile = stan_prefix->ptr_firstroom; *(u32 *)tile; tile = (StandTile *)((u8 *)tile + list_of_tilesizes[(tile->tail.half >> 12) & 0xF]))
        if (tile->room != last) { runs++; last = tile->room; }
    CHECK(runs == 4);
    CHECK(dword_CODE_bss_8007B9DC == 7);
    for (i = 4; i < 7; i++) CHECK(firststaninroom[i] != NULL && firststaninroom[i]->room == i);

    /* the tile under a point: the right room, the floor's height */
    tile = below(&pl, 2.5f, 1.0f, 1.0f, &y);
    CHECK(tile && tile->room == 4);
    CHECK(fabsf(y - pl.origin[1]) <= 1.0f / scale);
    tile = below(&pl, 6.5f, 1.0f, 2.0f, NULL);
    CHECK(tile && tile->room == 5);
    tile = below(&pl, 2.5f, 3.5f, 1.0f, &y);                    /* upstairs */
    CHECK(tile && tile->room == 6);
    CHECK(fabsf(y - (pl.origin[1] + 280.0f)) <= 1.0f / scale);
    tile = below(&pl, 2.5f, 1.0f, 1.0f, NULL);                  /* under the bedroom: the living room */
    CHECK(tile && tile->room == 4);
    CHECK(below(&pl, 5.06f, 1.0f, 0.6f, NULL) == NULL);         /* in the wall */
    CHECK(below(&pl, 1.45f, 1.0f, -0.4f, NULL) != NULL);        /* out of the front door */
    {
        coord3d pos = { { 0.0f, 100.0f, 0.0f } };
        tile = stanFindTileBelowPos(&pos, NULL, NULL);          /* the level's own floor is still there */
        CHECK(tile && tile->room == 1);
    }

    /* GoldenEye's walk: through the door, not the wall; out the front door */
    CHECK(walk(&pl, 2.5f, 1.0f, 6.5f, 2.0f, 0.0f, &end) == 1 && end->room == 5);
    CHECK(walk(&pl, 2.5f, 0.5f, 6.5f, 0.5f, 0.0f, NULL) == 0);
    CHECK(walk(&pl, 1.45f, 1.0f, 1.45f, -0.4f, 0.0f, &end) == 1 && end->room == 4);
    CHECK(walk(&pl, 3.0f, 1.0f, 3.0f, -0.4f, 0.0f, NULL) == 0);
    CHECK(walk(&pl, 6.5f, 3.0f, 6.5f, 4.3f, 0.0f, NULL) == 0);  /* not out of the window */

    /* gevrHouseTilesWalk (what the waypoint links are checked with) agrees with
     * GoldenEye's walk, on a grid of starts and ends across the ground floor */
    {
        int pairs = 0, agree = 0, ax, az, bx, bz;
        for (ax = 0; ax < 9; ax++) for (az = 0; az < 5; az++) for (bx = 0; bx < 9; bx++) for (bz = 0; bz < 5; bz++) {
            const float x0 = 0.37f + 0.93f * (float)ax, z0 = -0.23f + 0.97f * (float)az;
            const float x1 = 0.41f + 0.91f * (float)bx, z1 = -0.31f + 0.99f * (float)bz;
            const int from = gevrHouseTileAt(&floors[0], x0, z0);
            int mine, theirs;
            if (from < 0 || nearCorner(&floors[0], x0, z0, x1, z1, 0.03f + 1.0f / (100.0f * scale))) continue;
            mine = gevrHouseTilesWalk(&floors[0], from, x0, z0, x1, z1) >= 0;
            theirs = walk(&pl, x0, z0, x1, z1, 0.0f, NULL) == 1;
            pairs++;
            if (mine == theirs) agree++;
            else fprintf(stderr, "  scale %.4f: %.2f %.2f -> %.2f %.2f: tiles %d, GoldenEye %d\n", scale, x0, z0, x1, z1, mine, theirs);
        }
        CHECK(pairs > 500 && agree == pairs);
    }

    /* too little room: nothing written */
    memcpy(buf, before, sizeof(buf));
    CHECK(gevrHouseStanAppend(buf, size, size + 64, floors, nf, &pl, NULL) == 0);
    CHECK(memcmp(buf, before, sizeof(buf)) == 0);
    freeFloors(floors, nf);
    gevrHouseFree(&h);
}

/* a level using nearly all room ids (Dam: 137): the house rooms share the last one */
static void test_room_ids(void)
{
    static u8 buf[1 << 16];
    GevrHouse h;
    GevrHouseStanPlace pl;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    GevrStanInfo info;
    StandTile *tile;
    int nf = 0;
    size_t size = levelStan(buf, sizeof(buf)), grown;
    build(&h, 1);
    grown = addHouse(buf, size, sizeof(buf), &h, 0.2336f, 137, &pl, floors, &nf);
    CHECK(grown > size && pl.firstRoom == 138 && pl.rooms == 1);
    load(buf, 0.2336f);
    tile = below(&pl, 6.5f, 1.0f, 2.0f, NULL);
    CHECK(tile && tile->room == 138);
    freeFloors(floors, nf);
    CHECK(gevrStanInfo(buf, grown, &info) == 0);
    CHECK(gevrHouseStanPlan(&h, &info, 0.2336f, 138, &pl) == -1);   /* no id left */
    gevrHouseFree(&h);
}

/* The Diorama's figures (step 7): the same house at 600 world cm a metre (a 30 cm figure is
 * a 180 cm guard): it still fits beside the level, its floors are where that puts them, and
 * GoldenEye walks a guard through its door */
static void test_figures(float scale)
{
    static u8 buf[1 << 16];
    GevrHouse h;
    GevrHouseStanPlace pl;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    GevrStanInfo info;
    StandTile *tile, *end = NULL;
    float levels[GEVR_HOUSE_MAX_ROOMS], y, back[3], w[3];
    const float spot[3] = { 2.5f, 0.0f, 1.0f };
    int nf, l;
    size_t size = levelStan(buf, sizeof(buf)), grown;
    build(&h, 1);
    CHECK(gevrStanInfo(buf, size, &info) == 0);
    CHECK(gevrHouseStanPlanScaled(&h, &info, scale, 3, 600.0f, &pl) == 0);
    CHECK(gevrHousePlaceCm(&pl) == 600.0f);
    gevrHouseToWorld(&pl, spot, w);
    CHECK(fabsf(w[0] - (pl.origin[0] + 1500.0f)) < 0.01f && fabsf(w[2] - (pl.origin[2] + 600.0f)) < 0.01f);
    gevrHouseFromWorld(&pl, w, back);
    CHECK(fabsf(back[0] - spot[0]) < 1e-4f && fabsf(back[2] - spot[2]) < 1e-4f);
    nf = gevrHouseFloorLevels(&h, levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < nf; l++) CHECK(gevrHouseTilesBuild(&floors[l], &h, levels[l]) == 0);
    grown = gevrHouseStanAppend(buf, size, sizeof(buf), floors, nf, &pl, NULL);
    CHECK(grown > size);
    load(buf, scale);
    tile = below(&pl, 2.5f, 1.0f, 1.0f, &y);
    CHECK(tile && tile->room == 4);
    CHECK(fabsf(y - pl.origin[1]) <= 1.0f / scale);
    tile = below(&pl, 2.5f, 3.5f, 1.0f, &y);                    /* upstairs: 2.8 m is 16.8 m */
    CHECK(tile && tile->room == 6);
    CHECK(fabsf(y - (pl.origin[1] + 1680.0f)) <= 1.0f / scale);
    CHECK(walk(&pl, 2.5f, 1.0f, 6.5f, 2.0f, 0.0f, &end) == 1 && end && end->room == 5);
    freeFloors(floors, nf);
    /* a figure house bigger than the level's stan units can hold is refused, not wrapped */
    CHECK(gevrHouseStanPlanScaled(&h, &info, scale, 3, 600.0f * 400.0f, &pl) == -1);
    gevrHouseFree(&h);
}

/* the height in house metres of the tile GoldenEye's walk from a ends on at b */
static float walkY(const GevrHouseStanPlace *pl, float ax, float az, float bx, float bz, float y, int *ok)
{
    StandTile *end = NULL;
    float b[3] = { bx, 0.0f, bz }, w[3];
    *ok = walk(pl, ax, az, bx, bz, y, &end) == 1 && end;
    if (!*ok) return NAN;
    gevrHouseToWorld(pl, b, w);
    return (stanGetPositionYValue(end, w[0], w[2]) - pl->origin[1]) / gevrHousePlaceCm(pl);
}

/* Stairs: the test house's stair (house_stair_mesh.inc.h) found in its mesh, the floors cut on
 * its grid and joined at its foot and top. GoldenEye walks a guard from the living room up the
 * treads to the bedroom and back down, the tiles' heights climbing with the treads; not off the
 * stair's open side, nor across the bedroom over the stairwell. */
static void test_stairs(float scale)
{
    static u8 buf[1 << 18];
    GevrHouse h;
    GevrHouseStanPlace pl;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    StandTile *end = NULL, *tile;
    int nf = 0, k, ok, climbed = 0;
    float y, prev = -1.0f;
    size_t size = levelStan(buf, sizeof(buf)), grown;
    build(&h, 1);
    CHECK(addStairMesh(&h) == 0);
    CHECK(gevrHouseFindStairs(&h) == 1);
    CHECK(h.stairCount == 1 && fabsf(h.stairs[0].lo) < 0.05f && fabsf(h.stairs[0].hi - 2.8f) < 0.05f);
    grown = addHouse(buf, size, sizeof(buf), &h, scale, 3, &pl, floors, &nf);
    CHECK(grown > size && nf == 2);
    load(buf, scale);
    /* up from the living room past the stair's foot to the bedroom past its top, and down */
    CHECK(walk(&pl, 4.0f, 3.8f, 4.0f, 0.3f, 0.0f, &end) == 1 && end && end->room == 6);
    CHECK(walk(&pl, 4.0f, 0.3f, 4.0f, 3.8f, 2.8f, &end) == 1 && end && end->room == 4);
    /* the way up: the tiles' height follows the treads (tread k, 0.2 k high, at z 3.3 - 0.2 k
     * to 3.5 - 0.2 k), never down */
    for (k = 0; k <= 32; k++) {
        const float z = 3.75f - 0.1f * (float)k, tread = z > 3.3f ? 0.0f : z < 0.7f ? 2.8f : 0.2f * ceilf((3.3f - z) / 0.2f);
        y = walkY(&pl, 4.0f, 3.8f, 4.0f, z, 0.0f, &ok);
        CHECK(ok);
        if (!ok) continue;
        if (fabsf(y - tread) > 0.45f) fprintf(stderr, "  scale %.4f: on the stair at z %.2f: tiles %.2f m, tread %.2f m\n", scale, z, y, tread);
        CHECK(fabsf(y - tread) <= 0.45f);
        CHECK(y >= prev - 0.02f);
        if (y > prev + 0.01f) climbed++;
        prev = y;
    }
    CHECK(climbed >= 8);
    /* halfway up (tread 7, 1.4 m): the open side is a wall, the living room 1.4 m below */
    CHECK(walk(&pl, 4.0f, 2.0f, 3.0f, 2.0f, 1.4f, NULL) == 0);
    CHECK(walk(&pl, 4.0f, 2.0f, 4.0f, 2.4f, 1.4f, &end) == 1 && end && end->room == 4);
    /* the bedroom round the stairwell: not across it */
    CHECK(walk(&pl, 3.0f, 2.0f, 4.8f, 2.0f, 2.8f, NULL) == 0);
    CHECK(walk(&pl, 3.0f, 0.3f, 4.8f, 0.3f, 2.8f, NULL) == 1);
    /* the living room beside the stair, under the bedroom, is still the living room */
    tile = below(&pl, 2.0f, 1.0f, 2.5f, &y);
    CHECK(tile && tile->room == 4 && fabsf(y - pl.origin[1]) <= 1.0f / scale);
    freeFloors(floors, nf);
    gevrHouseFree(&h);
}

/* a triangle of room r (a doorway or stub of it too) is under (x, z) */
static int under(const GevrHouseTiles *t, int r, float x, float z)
{
    int i;
    for (i = 0; i < t->count; i++) {
        const float (*p)[3] = t->tris[i].p;
        if (t->tris[i].room != r) continue;
        if ((p[1][0] - p[0][0]) * (z - p[0][2]) - (p[1][2] - p[0][2]) * (x - p[0][0]) >= 0.0f
            && (p[2][0] - p[1][0]) * (z - p[1][2]) - (p[2][2] - p[1][2]) * (x - p[1][0]) >= 0.0f
            && (p[0][0] - p[2][0]) * (z - p[2][2]) - (p[0][2] - p[2][2]) * (x - p[2][0]) >= 0.0f) return 1;
    }
    return 0;
}

/* ...on any floor (a stair's top: the floor above's room scanned over the stairwell's landing) */
static int underAny(const GevrHouseTiles *floors, int nf, int r, float x, float z)
{
    int f;
    for (f = 0; f < nf; f++) if (under(&floors[f], r, x, z)) return 1;
    return 0;
}

/* a real scan at a level's scale: the middle of each triangle finds its own room's floor,
 * or one of another room scanned over it a little higher (the owner's stairwell, and its
 * door's stub, run into the room beside it) */
static void test_private_house(const char *path, float scale)
{
    static u8 buf[1 << 18];
    GevrHouse h;
    GevrHouseStanPlace pl;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    int nf = 0, f, i, found = 0, tried = 0, flat = 0, overlap = 0;
    size_t size = levelStan(buf, sizeof(buf)), grown;
    gevrHouseInit(&h);
    if (gevrHouseLoad(&h, path) != 0) { fprintf(stderr, "FAIL could not read %s\n", path); s_failed++; return; }
    grown = addHouse(buf, size, sizeof(buf), &h, scale, 3, &pl, floors, &nf);
    CHECK(grown > size);
    load(buf, scale);
    for (f = 0; f < nf; f++)
        for (i = 0; i < floors[f].count; i++) {
            const GevrHouseTri *t = &floors[f].tris[i];
            const float cx = (t->p[0][0] + t->p[1][0] + t->p[2][0]) / 3.0f;
            const float cy = (t->p[0][1] + t->p[1][1] + t->p[2][1]) / 3.0f;
            const float cz = (t->p[0][2] + t->p[1][2] + t->p[2][2]) / 3.0f;
            const float area = 0.5f * ((t->p[1][0] - t->p[0][0]) * (t->p[2][2] - t->p[0][2]) - (t->p[1][2] - t->p[0][2]) * (t->p[2][0] - t->p[0][0]));
            StandTile *tile;
            float y = 0.0f;
            /* slivers: a stan unit can flatten them (under 8 square units, or 0.01 m2) */
            if (area < 0.01f || area * (100.0f * scale) * (100.0f * scale) < 8.0f) { flat++; continue; }
            tried++;
            tile = below(&pl, cx, cy + 1.0f, cz, &y);
            if (tile && tile->room == gevrHouseStanRoom(&pl, t->room)) found++;
            else if (tile && tile->room >= pl.firstRoom && underAny(floors, nf, tile->room - pl.firstRoom, cx, cz)
                     && y >= pl.origin[1] + 100.0f * cy - 1.0f / scale && y < pl.origin[1] + 100.0f * cy + 50.0f) {
                found++;
                overlap++;
            } else
                fprintf(stderr, "  scale %.4f: floor %d triangle %d (room %d) at %.2f %.2f: found room %d\n", scale, f, i,
                        t->room, cx, cz, tile ? tile->room - pl.firstRoom : -1);
        }
    printf("  scale %.4f: %d of %d triangles found (%d under another room scanned over it, %d slivers left out), house at %.0f %.0f cm\n",
           scale, found, tried, overlap, flat, pl.origin[0], pl.origin[2]);
    CHECK(found == tried);
    freeFloors(floors, nf);
    gevrHouseFree(&h);
}

/* a spot inside a tile of four points but outside its triple (the level's square: points 1, 2
 * and 0, the triangle missing the corner at +x -z). GoldenEye's own test finds no floor there;
 * with the house standing in the level the whole tile is tested, as the floor cut's pieces of up
 * to ten points need (a co-op joiner found no floor under a guard on one, 2026-12-09) */
static void test_corner(void)
{
    static u8 buf[1 << 16];
    coord3d pos;
    float y = -1.0f;
    StandTile *t;
    size_t size = levelStan(buf, sizeof(buf));
    CHECK(size > 0);
    load(buf, 1.0f);
    pos.x = 1500.0f; pos.y = 100.0f; pos.z = -1500.0f;
    s_inLevel = 0;
    CHECK(stanFindTileBelowPos(&pos, NULL, &y) == NULL);   /* GoldenEye's own: the triple alone */
    s_inLevel = 1;
    t = stanFindTileBelowPos(&pos, NULL, &y);
    CHECK(t != NULL && t->room == 1 && fabsf(y) < 1.0f);
    pos.x = 2500.0f;                                         /* off the tile still nothing */
    CHECK(stanFindTileBelowPos(&pos, NULL, &y) == NULL);
    pos.x = -1500.0f; pos.z = 1500.0f;                       /* in the triple: found either way */
    CHECK(stanFindTileBelowPos(&pos, NULL, &y) == t);
    s_inLevel = 0;
    CHECK(stanFindTileBelowPos(&pos, NULL, &y) == t);
}

int main(int argc, char **argv)
{
    test_corner();
    test_fixture(0.5393f);       /* Bunker */
    test_fixture(1.20648f);      /* Facility, the largest scale */
    test_fixture(0.089571431f);  /* Runway, the smallest: 11 cm a unit */
    test_room_ids();
    test_figures(0.5393f);       /* Bunker */
    test_figures(0.089571431f);  /* Runway */
    test_stairs(0.5393f);        /* Bunker */
    test_stairs(1.20648f);       /* Facility */
    test_stairs(0.089571431f);   /* Runway */
    if (argc > 1) {
        test_private_house(argv[1], 1.20648f);
        test_private_house(argv[1], 0.089571431f);
    }
    if (s_failed) {
        fprintf(stderr, "house stan: %d checks failed\n", s_failed);
        return 1;
    }
    printf("house stan: all checks passed\n");
    return 0;
}
