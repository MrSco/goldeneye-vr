/* port/src/gevr_house_cut.c: the house's tiles in the level at its spot, the level's floor cut
 * under it, its door out joined to the floor outside (docs/house-mixed-reality.md, step 10
 * part 3). Built by test_house.py. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_stage.h"
#include "gevr_house_cut.h"
#include "gevr_house_spot.h"

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

/* ---- a level: a 30 m square of 5 m quads, each linked to the next (clockwise from above, as
 * GoldenEye's), and a room away from it; a raw (ROM, big-endian) stan, converted ---- */

static int LV_N = 6, LV_Q = 500;   /* quads a side, cm a quad: 30 m */
static int LV_TRI;                 /* 1: each quad two triangles (Facility's floor is small triangles) */

static void put16be(unsigned char *p, int v) { p[0] = (unsigned char)((unsigned)v >> 8); p[1] = (unsigned char)v; }

/* the far room's tile: the last */
static int farTile(void) { return LV_N * LV_N * (LV_TRI ? 2 : 1); }
static int tileBytes(int t) { return t < farTile() && LV_TRI ? 32 : 40; }
static int tileOffset(int t) { return LV_TRI ? 32 * (t < farTile() ? t : farTile()) : 40 * t; }

static size_t levelStan(unsigned char *buf, size_t capacity, float scale)
{
    /* quad (i, j) is tile j * LV_N + i; as triangles, its west-north one 2 (j * LV_N + i) and its
     * east-south one next; the far room's last */
    const int tiles = farTile() + 1;
    int t, k;
    memset(buf, 0, capacity);
    buf[7] = 12;
    for (t = 0; t < tiles; t++) {
        unsigned char *p = buf + 12 + tileOffset(t);
        int x0, z0, room, n = 4, link[4] = { -1, -1, -1, -1 };
        int pt[4][2];
        if (t < farTile()) {
            const int q = LV_TRI ? t / 2 : t, i = q % LV_N, j = q / LV_N, half = LV_TRI ? t % 2 : -1;
            x0 = i * LV_Q; z0 = j * LV_Q; room = 2 + (i >= LV_N / 2);   /* two rooms of the floor */
            if (half < 0) {
                /* clockwise from above: up the west side, along the north, down the east, along the south */
                if (i > 0) link[0] = t - 1;
                if (j < LV_N - 1) link[1] = t + LV_N;
                if (i < LV_N - 1) link[2] = t + 1;
                if (j > 0) link[3] = t - LV_N;
                pt[0][0] = x0; pt[0][1] = z0;
                pt[1][0] = x0; pt[1][1] = z0 + LV_Q;
                pt[2][0] = x0 + LV_Q; pt[2][1] = z0 + LV_Q;
                pt[3][0] = x0 + LV_Q; pt[3][1] = z0;
            } else if (half == 0) {
                /* west, north, the diagonal back: west to the quad before's east-south one, north
                 * to the next row's east-south one (its south edge) */
                n = 3;
                if (i > 0) link[0] = 2 * (q - 1) + 1;
                if (j < LV_N - 1) link[1] = 2 * (q + LV_N) + 1;
                link[2] = t + 1;
                pt[0][0] = x0; pt[0][1] = z0;
                pt[1][0] = x0; pt[1][1] = z0 + LV_Q;
                pt[2][0] = x0 + LV_Q; pt[2][1] = z0 + LV_Q;
            } else {
                /* the diagonal, east, south */
                n = 3;
                link[0] = t - 1;
                if (i < LV_N - 1) link[1] = 2 * (q + 1);
                if (j > 0) link[2] = 2 * (q - LV_N);
                pt[0][0] = x0; pt[0][1] = z0;
                pt[1][0] = x0 + LV_Q; pt[1][1] = z0 + LV_Q;
                pt[2][0] = x0 + LV_Q; pt[2][1] = z0;
            }
        } else {
            x0 = 5000; z0 = 0; room = 4;
            pt[0][0] = x0; pt[0][1] = z0;
            pt[1][0] = x0; pt[1][1] = z0 + LV_Q;
            pt[2][0] = x0 + LV_Q; pt[2][1] = z0 + LV_Q;
            pt[3][0] = x0 + LV_Q; pt[3][1] = z0;
        }
        p[0] = (unsigned char)(t >> 16); p[1] = (unsigned char)(t >> 8); p[2] = (unsigned char)(t + 1); p[3] = (unsigned char)room;
        p[4] = 0x0F; p[5] = 0xFF;
        put16be(p + 6, (n << 12) | (0 << 8) | (1 << 4) | 2);
        for (k = 0; k < n; k++) {
            put16be(p + 8 + 8 * k, (int)floorf((float)pt[k][0] * scale + 0.5f));
            put16be(p + 8 + 8 * k + 2, 0);
            put16be(p + 8 + 8 * k + 4, (int)floorf((float)pt[k][1] * scale + 0.5f));
            put16be(p + 8 + 8 * k + 6, link[k] >= 0 ? (tileOffset(link[k]) + 0x80) / 8 : 0);
        }
    }
    return gevrConvertStan(buf, 12 + (size_t)tileOffset(tiles - 1) + (size_t)tileBytes(tiles - 1) + 8, capacity);
}

/* ---- the written stan read back ---- */

typedef struct Tile { size_t at; int n, room; unsigned id; int x[10], y[10], z[10]; int link[10]; } Tile;

static int readTiles(const unsigned char *data, size_t size, Tile *out, int max)
{
    GevrStanInfo info;
    size_t at;
    int n = 0, k, i;
    if (gevrStanInfo(data, size, &info) != 0) return -1;
    for (at = info.first; at < info.end && n < max; n++) {
        unsigned short v;
        Tile *t = &out[n];
        memcpy(&v, data + at + 6, 2);
        t->at = at;
        t->n = (v >> 12) & 0xF;
        t->room = data[at + 3];
        memcpy(&v, data + at, 2);
        t->id = ((unsigned)v << 8) | data[at + 2];
        for (k = 0; k < t->n; k++) {
            short s;
            memcpy(&s, data + at + 8 + 8 * k, 2); t->x[k] = s;
            memcpy(&s, data + at + 8 + 8 * k + 2, 2); t->y[k] = s;
            memcpy(&s, data + at + 8 + 8 * k + 4, 2); t->z[k] = s;
            memcpy(&v, data + at + 8 + 8 * k + 6, 2); t->link[k] = v;
        }
        at += 8 + 8 * (size_t)(t->n < 3 ? 3 : t->n);
    }
    /* links as tile indices */
    for (i = 0; i < n; i++)
        for (k = 0; k < out[i].n; k++) {
            const int l = out[i].link[k];
            int m;
            out[i].link[k] = -1;
            if (!l) continue;
            for (m = 0; m < n; m++)
                if (out[m].at == info.first - 0x80 + 8 * (size_t)l) { out[i].link[k] = m; break; }
            if (m == n) out[i].link[k] = -2;   /* a link to no tile */
        }
    return n;
}

static double tileArea(const Tile *t)
{
    double a = 0.0;
    int k;
    for (k = 0; k < t->n; k++) a += (double)t->x[k] * t->z[(k + 1) % t->n] - (double)t->x[(k + 1) % t->n] * t->z[k];
    return 0.5 * a;
}

static int tileHas(const Tile *t, double x, double z)
{
    const double a = tileArea(t);
    int k;
    if (t->n < 3 || a == 0.0) return 0;
    for (k = 0; k < t->n; k++) {
        const double c = (double)(t->x[(k + 1) % t->n] - t->x[k]) * (z - t->z[k]) - (double)(t->z[(k + 1) % t->n] - t->z[k]) * (x - t->x[k]);
        if (a > 0 ? c < -1e-9 : c > 1e-9) return 0;
    }
    return 1;
}

/* GoldenEye's walk, as stan.c's: from (ax, az) in tile `from` to (bx, bz), across the edge the
 * line leaves by and its link: the tile it ends in, or -1 (a wall) */
static int walk(const Tile *tiles, int n, int from, double ax, double az, double bx, double bz)
{
    int at = from, steps;
    for (steps = 0; steps < 4 * n; steps++) {
        const Tile *t = &tiles[at];
        const double a = tileArea(t);
        int k, exit = -1;
        double best = -1.0;
        if (tileHas(t, bx, bz)) return at;
        /* the edge the line crosses going out, farthest along the line */
        for (k = 0; k < t->n; k++) {
            const double px = t->x[k], pz = t->z[k], qx = t->x[(k + 1) % t->n], qz = t->z[(k + 1) % t->n];
            const double ex = qx - px, ez = qz - pz;
            const double sa = ex * (az - pz) - ez * (ax - px), sb = ex * (bz - pz) - ez * (bx - px);
            double den, u, v;
            /* b outside this edge */
            if (a > 0 ? sb >= 0 : sb <= 0) continue;
            den = (bx - ax) * ez - (bz - az) * ex;
            if (den == 0.0) continue;
            u = ((px - ax) * ez - (pz - az) * ex) / den;     /* along a -> b */
            v = ((px - ax) * (bz - az) - (pz - az) * (bx - ax)) / den;   /* along the edge */
            (void)sa;
            if (v < -1e-6 || v > 1 + 1e-6) continue;
            if (u > best) { best = u; exit = k; }
        }
        if (exit < 0 || t->link[exit] < 0) return -1;
        at = t->link[exit];
    }
    return -1;
}

static int tileAt(const Tile *tiles, int n, double x, double z, int house, int firstRoom)
{
    int i, best = -1;
    for (i = 0; i < n; i++) {
        const int isHouse = tiles[i].room >= firstRoom;
        if (isHouse != house || tileArea(&tiles[i]) == 0.0) continue;
        if (tileHas(&tiles[i], x, z)) { best = i; break; }
    }
    return best;
}

typedef struct Built {
    GevrHouse h;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int floorCount;
} Built;

static void buildHouse(Built *b)
{
    int l;
    memset(b, 0, sizeof(*b));
    build(&b->h, 1);
    b->floorCount = gevrHouseFloorLevels(&b->h, b->levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < b->floorCount; l++) CHECK(gevrHouseTilesBuild(&b->floors[l], &b->h, b->levels[l]) == 0);
}

static void freeHouse(Built *b)
{
    int l;
    for (l = 0; l < b->floorCount; l++) gevrHouseTilesFree(&b->floors[l]);
}

static const GevrHouseSpotWay s_ways[2] = { { { 1.45f, 0.0f, 0.0f }, { 0.0f, -1.0f } },
                                            { { 6.75f, 0.9f, 4.0f }, { 0.0f, 1.0f } } };

/* the fixture house cut into the level at scale; the written stan in buf */
static size_t cutLevel(unsigned char *buf, size_t capacity, float scale, Built *b, GevrHouseStanPlace *pl,
                       GevrHouseCut *cut, size_t *offsets, int *levelTilesBefore)
{
    GevrStanInfo info;
    GevrHouseSpot spot;
    size_t size = levelStan(buf, capacity, scale), out;
    CHECK(size > 0);
    CHECK(gevrStanInfo(buf, size, &info) == 0);
    *levelTilesBefore = info.tiles;
    buildHouse(b);
    CHECK(gevrHouseSpotFind(buf, &info, scale, &b->h, b->floors, b->levels, b->floorCount, 100.0f, s_ways, 2, &spot) == 0);
    CHECK(spot.found && spot.strict);
    CHECK(gevrHouseStanPlan(&b->h, &info, scale, 4, pl) == 0);
    memcpy(pl->origin, spot.origin, sizeof(pl->origin));
    out = gevrHouseCutBuild(buf, size, capacity, &b->h, b->floors, b->floorCount, pl, spot.ground, offsets, cut);
    printf("scale %.4f: spot %.0f %.0f %.0f, ground %d; %u -> %u bytes; %d level tiles, %d cut into %d pieces, %d took points; %d doors\n",
           scale, spot.origin[0], spot.origin[1], spot.origin[2], spot.ground, (unsigned)size, (unsigned)out, cut->levelTiles,
           cut->cutTiles, cut->pieces, cut->grown, cut->doorCount);
    return out;
}

static void checkScale(float scale)
{
    static unsigned char buf[1 << 19], again[1 << 19];
    static Tile tiles[16384];
    static Built b, b2;
    GevrHouseStanPlace pl, pl2;
    GevrHouseCut cut, cut2;
    size_t offsets[512], offsets2[512];
    int before, before2, n, i, k, f, houseTiles = 0, levelTiles = 0, bad = 0, ghosts = 0, split = 0;
    double levelArea = 0.0, keptArea;
    const size_t size = cutLevel(buf, sizeof(buf), scale, &b, &pl, &cut, offsets, &before);
    CHECK(size > 0 && cut.done);
    if (!size) { freeHouse(&b); return; }
    n = readTiles(buf, size, tiles, 16384);
    CHECK(n > 0);

    /* the same level and house, the same bytes (every machine cuts alike; the prefix holds the
     * buffer's own address) */
    CHECK(cutLevel(again, sizeof(again), scale, &b2, &pl2, &cut2, offsets2, &before2) == size);
    CHECK(memcmp(buf + sizeof(struct gevrStanPrefix), again + sizeof(struct gevrStanPrefix), size - sizeof(struct gevrStanPrefix)) == 0);
    for (i = (int)sizeof(struct gevrStanPrefix); i < (int)size; i++) if (buf[i] != again[i]) { fprintf(stderr, "  first difference at %d of %u\n", i, (unsigned)size); break; }
    gevrHouseCutFree(&cut2);
    freeHouse(&b2);

    /* every link reaches a tile that links back, over the same edge the other way */
    for (i = 0; i < n; i++) {
        for (k = 0; k < tiles[i].n; k++) {
            const int t = tiles[i].link[k];
            int m, back = 0;
            if (t == -1) continue;
            if (t < 0) { bad++; continue; }
            for (m = 0; m < tiles[t].n; m++)
                if (tiles[t].link[m] == i && tiles[t].x[m] == tiles[i].x[(k + 1) % tiles[i].n] && tiles[t].z[m] == tiles[i].z[(k + 1) % tiles[i].n]
                    && tiles[t].x[(m + 1) % tiles[t].n] == tiles[i].x[k] && tiles[t].z[(m + 1) % tiles[t].n] == tiles[i].z[k]) back = 1;
            if (!back) {
                if (bad < 5) fprintf(stderr, "  tile %d edge %d -> %d does not link back over its edge\n", i, k, t);
                bad++;
            }
        }
        if (tiles[i].room >= pl.firstRoom) { houseTiles++; split += tiles[i].n > 3; }
        else {
            levelTiles++;
            if (tileArea(&tiles[i]) == 0.0) ghosts++;
            else levelArea += fabs(tileArea(&tiles[i]));
        }
    }
    CHECK(bad == 0);
    {
        int want = 0;
        for (f = 0; f < b.floorCount; f++) want += b.floors[f].count;
        CHECK(houseTiles == want);
        /* on the triangles, the stub's far edge meets several pieces: its tile has their points */
        if (LV_TRI) CHECK(split == 1);
        else CHECK(split == 0);
    }
    /* nothing of the level's floor stands in the house's cells; what is gone is just those cells
     * (the level's floor reaches past the grid all round) */
    {
        int blocked = 0, c;
        for (c = 0; c < cut.nx * cut.nz; c++) blocked += cut.blocked[c] != 0;
        for (i = 0; i < n; i++) {
            double sx = 0, sz = 0;
            if (tiles[i].room >= pl.firstRoom || tileArea(&tiles[i]) == 0.0) continue;
            for (k = 0; k < tiles[i].n; k++) { sx += tiles[i].x[k]; sz += tiles[i].z[k]; }
            sx /= tiles[i].n; sz /= tiles[i].n;
            CHECK(!gevrHouseCutInside(&cut, scale, (float)(sx / scale), 0.0f, (float)(sz / scale)));
        }
        keptArea = (double)LV_N * LV_Q * scale * LV_N * LV_Q * scale + (double)LV_Q * scale * LV_Q * scale
                 - (double)blocked * cut.cell * cut.cell;
        if (LV_Q < 300) CHECK(ghosts > 0);
        printf("  %d level tiles (%d gone wholly), %d house; %d cells the house's; level area %.0f, %.0f expected\n",
               levelTiles, ghosts, houseTiles, blocked, levelArea, keptArea);
        /* the 5 m quads are not on the cell grid at every scale: their edges' points are rounded */
        CHECK(fabs(levelArea - keptArea) <= 0.002 * keptArea);
        CHECK(blocked > 0);
    }
    /* the tiles not near the house are as they were: the far room keeps its name and points */
    {
        int found = 0;
        for (i = 0; i < n; i++) if (tiles[i].room == 4 && tiles[i].n == 4 && tiles[i].id == (unsigned)(farTile() + 1)) found = 1;
        CHECK(found);
    }
    /* every name once */
    for (i = 0; i < n; i++)
        for (k = i + 1; k < n; k++)
            if (tiles[i].id == tiles[k].id) { CHECK(tiles[i].id != tiles[k].id); i = n; break; }

    /* the front door joins the level; a guard walks from the level in through it to the living
     * room, and back out; through a wall, no way */
    CHECK(cut.doorCount == 1);
    if (cut.doorCount == 1) {
        const GevrHouseCutDoor *d = &cut.doors[0];
        const double k1 = 100.0 * scale;
        const double ox = pl.origin[0] * scale, oz = pl.origin[2] * scale;
        /* outside the door (house 1.45, -3), in the living room straight in from it (house
         * 1.45, 2), outside the south wall (house 4, -3) */
        const double outX = ox + 1.45 * k1, outZ = oz - 3.0 * k1;
        const double inX = ox + 1.45 * k1, inZ = oz + 2.0 * k1;
        const double wallX = ox + 4.0 * k1, wallZ = oz - 3.0 * k1;
        const int lOut = tileAt(tiles, n, outX, outZ, 0, pl.firstRoom), hIn = tileAt(tiles, n, inX, inZ, 1, pl.firstRoom);
        const int lWall = tileAt(tiles, n, wallX, wallZ, 0, pl.firstRoom);
        int got;
        CHECK(d->linked);
        CHECK(d->pad[2] < 0.0f && d->pad[2] > -1.6f && fabsf(d->pad[0] - 1.45f) < 0.3f);
        printf("  the door's stub ends at %d %d .. %d %d; its pad at %.2f %.2f\n", d->s0[0], d->s0[2], d->s1[0], d->s1[2], d->pad[0], d->pad[2]);
        CHECK(lOut >= 0 && hIn >= 0 && lWall >= 0);
        if (lOut >= 0 && hIn >= 0 && lWall >= 0) {
            got = walk(tiles, n, lOut, outX, outZ, inX, inZ);
            CHECK(got >= 0 && tiles[got].room >= pl.firstRoom);
            got = walk(tiles, n, hIn, inX, inZ, outX, outZ);
            CHECK(got >= 0 && tiles[got].room < pl.firstRoom);
            CHECK(walk(tiles, n, lWall, wallX, wallZ, inX, inZ) == -1);
            /* from the entrance pad out to the level's floor well off to either side (Archives,
             * 2026-12-09: from the stub's middle every such walk ran into the stub's side) */
            {
                const double px = ox + d->pad[0] * k1, pz = oz + d->pad[2] * k1;
                const int hPad = tileAt(tiles, n, px, pz, 1, pl.firstRoom);
                int side;
                CHECK(hPad >= 0);
                for (side = -1; hPad >= 0 && side <= 1; side += 2) {
                    got = walk(tiles, n, hPad, px, pz, px + side * 4.0 * k1, pz - 2.0 * k1);
                    CHECK(got >= 0 && tiles[got].room < pl.firstRoom);
                }
            }
            /* round the house on the level's floor: from the front to behind the kitchen */
            got = walk(tiles, n, lOut, outX, outZ, ox - 3.0 * k1, outZ);
            CHECK(got >= 0);
            if (got >= 0) CHECK(walk(tiles, n, got, ox - 3.0 * k1, outZ, ox - 3.0 * k1, oz + 7.0 * k1) >= 0);
        }
        /* the house's own tiles where gevrHouseStanAppend put them, by offset */
        for (i = 0; i < houseTiles && i < 512; i++) CHECK(offsets[i] > 0 && offsets[i] < size);
    }
    gevrHouseCutFree(&cut);
    freeHouse(&b);
}

int main(void)
{
    /* GoldenEye's scales: 1 (a test's), Facility's, Statue's (coarse: 9 cm a unit) */
    checkScale(1.0f);
    checkScale(1.2065f);
    checkScale(0.4757f);
    /* 2 m quads: some wholly under the house (a point of each stays, for its name) */
    LV_N = 15;
    LV_Q = 200;
    checkScale(1.2065f);
    /* 70 cm triangles, smaller than a cell: no level tile has the whole side of the cell out of
     * the door (Facility's floor, 2026-12-09: no door joined), the door ends on a piece's edge */
    LV_N = 43;
    LV_Q = 70;
    LV_TRI = 1;
    checkScale(1.2065f);
    checkScale(1.0f);
    if (s_failed) { fprintf(stderr, "%d checks failed\n", s_failed); return 1; }
    printf("house cut: ok\n");
    return 0;
}
