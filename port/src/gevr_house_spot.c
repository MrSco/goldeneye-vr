/*
 * Where the house stands in the level: see port/include/gevr_house_spot.h.
 */
#include "gevr_house_spot.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SPOT_CELL_CM   100     /* the grid's cell */
#define SPOT_GRID_MAX  (384 * 384)
#define SPOT_LAYERS    4       /* floors one over another in a cell */
#define SPOT_FLAT_CM   40      /* the level's floor under the house within this of its ground */
#define SPOT_HEAD_CM   50      /* clear over the house's highest ceiling */
#define SPOT_RING      3       /* cells round the footprint whose open floor counts */
#define SPOT_WAY_M     4       /* metres out of a way out whose open floor counts (each 3 times) */
#define SPOT_BAD       40      /* the least bad spot's cost of a footprint cell that is not open */

typedef struct SpotGrid {
    int x0, z0, nx, nz, cell;
    int16_t *y;        /* [cell][layer] */
    uint8_t *room;     /* [cell][layer] */
    uint8_t *n;        /* layers in the cell */
    int16_t *wlo, *whi;   /* the heights of the walls (tile edges with nothing past them) in the cell */
} SpotGrid;

/* a cell of the footprint, or of what round it counts, as offsets from the footprint's grid */
typedef struct SpotCell { int i, j, weight; } SpotCell;

static uint16_t get16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

/* whole stan units from house metres (k stan units a metre); no fused multiply-add, so every
 * build rounds alike */
static int spotUnits(float metres, float k)
{
    float t = metres * k;
    t = floorf(t + 0.5f);
    return (int)t;
}

static int64_t cross(int ax, int az, int bx, int bz, int px, int pz)
{
    return (int64_t)(bx - ax) * (pz - az) - (int64_t)(bz - az) * (px - ax);
}

/* (px, pz) in the triangle (either winding, edges in): 1, its height in *y */
static int spotInside(const int t[3][3], int px, int pz, int *y)
{
    const int64_t area = cross(t[0][0], t[0][2], t[1][0], t[1][2], t[2][0], t[2][2]);
    const int64_t w0 = cross(t[1][0], t[1][2], t[2][0], t[2][2], px, pz);
    const int64_t w1 = cross(t[2][0], t[2][2], t[0][0], t[0][2], px, pz);
    const int64_t w2 = cross(t[0][0], t[0][2], t[1][0], t[1][2], px, pz);
    if (area == 0) return 0;
    if (area > 0 ? (w0 < 0 || w1 < 0 || w2 < 0) : (w0 > 0 || w1 > 0 || w2 > 0)) return 0;
    if (y) *y = (int)((w0 * t[0][1] + w1 * t[1][1] + w2 * t[2][1]) / area);
    return 1;
}

static void spotLayer(SpotGrid *g, int c, int y, int room, int flat)
{
    int l;
    for (l = 0; l < g->n[c]; l++)
        if (abs(g->y[c * SPOT_LAYERS + l] - y) <= flat / 2) return;
    if (g->n[c] >= SPOT_LAYERS) return;
    g->y[c * SPOT_LAYERS + g->n[c]] = (int16_t)y;
    g->room[c * SPOT_LAYERS + g->n[c]] = (uint8_t)room;
    g->n[c]++;
}

static void spotTri(SpotGrid *g, const int t[3][3], int room, int flat)
{
    int lo[2] = { t[0][0], t[0][2] }, hi[2] = { t[0][0], t[0][2] }, k, i, j;
    for (k = 1; k < 3; k++) {
        if (t[k][0] < lo[0]) lo[0] = t[k][0];
        if (t[k][0] > hi[0]) hi[0] = t[k][0];
        if (t[k][2] < lo[1]) lo[1] = t[k][2];
        if (t[k][2] > hi[1]) hi[1] = t[k][2];
    }
    for (j = (lo[1] - g->z0) / g->cell; j <= (hi[1] - g->z0) / g->cell && j < g->nz; j++)
        for (i = (lo[0] - g->x0) / g->cell; i <= (hi[0] - g->x0) / g->cell && i < g->nx; i++) {
            int y;
            if (i < 0 || j < 0) continue;
            if (spotInside(t, g->x0 + i * g->cell + g->cell / 2, g->z0 + j * g->cell + g->cell / 2, &y))
                spotLayer(g, j * g->nx + i, y, room, flat);
        }
}

static void spotWall(SpotGrid *g, const int a[3], const int b[3])
{
    const int dx = b[0] - a[0], dz = b[2] - a[2];
    const int steps = (abs(dx) > abs(dz) ? abs(dx) : abs(dz)) / (g->cell / 4 > 0 ? g->cell / 4 : 1) + 1;
    int s;
    for (s = 0; s <= steps; s++) {
        const int x = a[0] + (int)((int64_t)dx * s / steps), z = a[2] + (int)((int64_t)dz * s / steps);
        const int y = a[1] + (int)((int64_t)(b[1] - a[1]) * s / steps);
        const int i = (x - g->x0) / g->cell, j = (z - g->z0) / g->cell;
        int c;
        if (x < g->x0 || z < g->z0 || i >= g->nx || j >= g->nz) continue;
        c = j * g->nx + i;
        if (y < g->wlo[c]) g->wlo[c] = (int16_t)y;
        if (y > g->whi[c]) g->whi[c] = (int16_t)y;
    }
}

/* the level's floors and walls on the grid */
static int spotGridBuild(SpotGrid *g, const uint8_t *data, const GevrStanInfo *info, float levelScale)
{
    size_t at = info->first;
    int c, flat;
    memset(g, 0, sizeof(*g));
    g->cell = spotUnits((float)SPOT_CELL_CM / 100.0f, 100.0f * levelScale);
    if (g->cell < 8) g->cell = 8;
    g->x0 = info->min[0];
    g->z0 = info->min[2];
    for (;;) {
        g->nx = (info->max[0] - info->min[0]) / g->cell + 1;
        g->nz = (info->max[2] - info->min[2]) / g->cell + 1;
        if ((int64_t)g->nx * g->nz <= SPOT_GRID_MAX) break;
        g->cell += g->cell / 2;
    }
    c = g->nx * g->nz;
    g->y = (int16_t *)malloc(sizeof(int16_t) * SPOT_LAYERS * (size_t)c);
    g->room = (uint8_t *)malloc((size_t)SPOT_LAYERS * (size_t)c);
    g->n = (uint8_t *)calloc((size_t)c, 1);
    g->wlo = (int16_t *)malloc(sizeof(int16_t) * (size_t)c);
    g->whi = (int16_t *)malloc(sizeof(int16_t) * (size_t)c);
    if (!g->y || !g->room || !g->n || !g->wlo || !g->whi) return -1;
    while (c-- > 0) { g->wlo[c] = INT16_MAX; g->whi[c] = INT16_MIN; }
    flat = spotUnits((float)SPOT_FLAT_CM / 100.0f, 100.0f * levelScale);
    while (at + 8 <= info->end) {
        uint32_t word;
        int points, k, p[10][3];
        memcpy(&word, data + at, 4);
        if (word == 0) break;
        points = (get16(data + at + 6) >> 12) & 0xF;
        if (points > 10) break;
        for (k = 0; k < points; k++) {
            p[k][0] = (int16_t)get16(data + at + 8 + 8 * k);
            p[k][1] = (int16_t)get16(data + at + 8 + 8 * k + 2);
            p[k][2] = (int16_t)get16(data + at + 8 + 8 * k + 4);
        }
        /* a tile is a convex polygon: a fan of triangles; its edge k (point k to k + 1) a wall
         * when it links to no tile */
        for (k = 1; k + 1 < points; k++) {
            int t[3][3];
            memcpy(t[0], p[0], sizeof(t[0]));
            memcpy(t[1], p[k], sizeof(t[1]));
            memcpy(t[2], p[k + 1], sizeof(t[2]));
            spotTri(g, (const int (*)[3])t, data[at + 3], flat);
        }
        for (k = 0; k < points && points >= 3; k++)
            if (get16(data + at + 8 + 8 * k + 6) == 0) spotWall(g, p[k], p[(k + 1) % points]);
        at += 8 + 8 * (size_t)(points < 3 ? 3 : points);
    }
    return 0;
}

static void spotGridFree(SpotGrid *g)
{
    free(g->y); free(g->room); free(g->n); free(g->wlo); free(g->whi);
    memset(g, 0, sizeof(*g));
}

/* level cell (i, j) open at ground y (its floor there, no wall and no floor above within
 * head): its layer, else -1 */
static int spotOpen(const SpotGrid *g, int i, int j, int ground, int flat, int head)
{
    int c, l, at = -1;
    if (i < 0 || j < 0 || i >= g->nx || j >= g->nz) return -1;
    c = j * g->nx + i;
    if (g->wlo[c] <= g->whi[c] && g->whi[c] >= ground - flat && g->wlo[c] <= ground + head) return -1;
    for (l = 0; l < g->n[c]; l++) {
        const int y = g->y[c * SPOT_LAYERS + l];
        if (abs(y - ground) <= flat) { if (at < 0) at = l; }
        else if (y > ground && y <= ground + head) return -1;
    }
    return at;
}

/* the footprint: every floor's triangles (stubs too) on a grid of g's cells, a cell in it when
 * any of five points of it (its middle, and halfway to its corners) is under one */
static int spotFootprint(const SpotGrid *g, const GevrHouseTiles *floors, int floorCount, float k,
                         int *fx0, int *fz0, SpotCell **cells, int *count)
{
    int lo[2] = { INT32_MAX, INT32_MAX }, hi[2] = { INT32_MIN, INT32_MIN };
    int f, t, v, fnx, fnz, i, j, n = 0, cap = 64;
    *cells = NULL;
    *count = 0;
    for (f = 0; f < floorCount; f++)
        for (t = 0; t < floors[f].count; t++)
            for (v = 0; v < 3; v++) {
                const int x = spotUnits(floors[f].tris[t].p[v][0], k), z = spotUnits(floors[f].tris[t].p[v][2], k);
                if (x < lo[0]) lo[0] = x;
                if (x > hi[0]) hi[0] = x;
                if (z < lo[1]) lo[1] = z;
                if (z > hi[1]) hi[1] = z;
            }
    if (lo[0] > hi[0]) return 0;
    *fx0 = lo[0];
    *fz0 = lo[1];
    fnx = (hi[0] - lo[0]) / g->cell + 1;
    fnz = (hi[1] - lo[1]) / g->cell + 1;
    *cells = (SpotCell *)malloc(sizeof(SpotCell) * (size_t)cap);
    if (!*cells) return -1;
    for (j = 0; j < fnz; j++)
        for (i = 0; i < fnx; i++) {
            const int cx = lo[0] + i * g->cell + g->cell / 2, cz = lo[1] + j * g->cell + g->cell / 2;
            static const int sx[5] = { 0, -1, 1, -1, 1 }, sz[5] = { 0, -1, -1, 1, 1 };
            int in = 0, s;
            for (s = 0; s < 5 && !in; s++)
                for (f = 0; f < floorCount && !in; f++)
                    for (t = 0; t < floors[f].count && !in; t++) {
                        int tri[3][3];
                        for (v = 0; v < 3; v++) {
                            tri[v][0] = spotUnits(floors[f].tris[t].p[v][0], k);
                            tri[v][1] = 0;
                            tri[v][2] = spotUnits(floors[f].tris[t].p[v][2], k);
                        }
                        in = spotInside((const int (*)[3])tri, cx + sx[s] * (g->cell / 4), cz + sz[s] * (g->cell / 4), NULL);
                    }
            if (!in) continue;
            if (n == cap) {
                SpotCell *more = (SpotCell *)realloc(*cells, sizeof(SpotCell) * (size_t)(cap *= 2));
                if (!more) { free(*cells); *cells = NULL; return -1; }
                *cells = more;
            }
            (*cells)[n].i = i;
            (*cells)[n].j = j;
            (*cells)[n].weight = 0;
            n++;
        }
    *count = n;
    return 0;
}

static int spotHas(const SpotCell *cells, int n, int i, int j)
{
    int k;
    for (k = 0; k < n; k++)
        if (cells[k].i == i && cells[k].j == j) return 1;
    return 0;
}

/* what counts round the footprint: the ring of cells next to it (1 each), and the cells out of
 * each way out (3 each) */
static SpotCell *spotAround(const SpotCell *fp, int fpCount, int fx0, int fz0, int cell, float k,
                            const GevrHouseSpotWay *ways, int wayCount, int *count)
{
    int cap = 256, n = 0, a, di, dj, w, d;
    SpotCell *out = (SpotCell *)malloc(sizeof(SpotCell) * (size_t)cap);
    *count = 0;
    if (!out) return NULL;
#define SPOT_ADD(I, J, W) do { \
        if (!spotHas(fp, fpCount, (I), (J)) && !spotHas(out, n, (I), (J))) { \
            if (n == cap) { SpotCell *more = (SpotCell *)realloc(out, sizeof(SpotCell) * (size_t)(cap *= 2)); \
                            if (!more) { free(out); return NULL; } out = more; } \
            out[n].i = (I); out[n].j = (J); out[n].weight = (W); n++; } } while (0)
    for (w = 0; w < wayCount; w++)
        for (d = 1; d <= SPOT_WAY_M; d++) {
            const int x = spotUnits(ways[w].mid[0] + ways[w].out[0] * (float)d, k);
            const int z = spotUnits(ways[w].mid[2] + ways[w].out[1] * (float)d, k);
            const int i = x >= fx0 ? (x - fx0) / cell : -((fx0 - x + cell - 1) / cell);
            const int j = z >= fz0 ? (z - fz0) / cell : -((fz0 - z + cell - 1) / cell);
            SPOT_ADD(i, j, 3);
        }
    for (a = 0; a < fpCount; a++)
        for (dj = -SPOT_RING; dj <= SPOT_RING; dj++)
            for (di = -SPOT_RING; di <= SPOT_RING; di++)
                SPOT_ADD(fp[a].i + di, fp[a].j + dj, 1);
#undef SPOT_ADD
    *count = n;
    return out;
}

int gevrHouseSpotFind(const uint8_t *data, const GevrStanInfo *info, float levelScale,
                      const GevrHouse *h, const GevrHouseTiles *floors, const float *levels, int floorCount,
                      float cm, const GevrHouseSpotWay *ways, int wayCount, GevrHouseSpot *spot)
{
    SpotGrid g;
    SpotCell *fp = NULL, *around = NULL;
    const float k = cm * levelScale;   /* stan units a house metre */
    int fpCount = 0, aroundCount = 0, fx0 = 0, fz0 = 0, flat, head, base, r, pass;
    int best = INT32_MIN, bestA = 0, bestB = 0, bestG = 0, bestBad = 0;
    int64_t bestFar = 0;
    float top = levels && floorCount > 0 ? levels[0] + 2.4f : 2.4f;
    memset(spot, 0, sizeof(*spot));
    if (!data || !info || !h || !floors || floorCount <= 0 || !levels || levelScale <= 0.0f || cm <= 0.0f) return 0;
    for (r = 0; r < h->roomCount; r++)
        if (h->rooms[r].ceilY > top) top = h->rooms[r].ceilY;
    if (spotGridBuild(&g, data, info, levelScale) != 0) { spotGridFree(&g); return -1; }
    if (spotFootprint(&g, floors, floorCount, k, &fx0, &fz0, &fp, &fpCount) != 0) { spotGridFree(&g); return -1; }
    if (fpCount == 0) { spotGridFree(&g); free(fp); return 0; }
    /* a cell of open floor all round it too: no wall of the level flush with the house's, across
     * its windows */
    {
        const int n = fpCount;
        int a, di, dj;
        for (a = 0; a < n; a++)
            for (dj = -1; dj <= 1; dj++)
                for (di = -1; di <= 1; di++) {
                    SpotCell *more;
                    if (spotHas(fp, fpCount, fp[a].i + di, fp[a].j + dj)) continue;
                    more = (SpotCell *)realloc(fp, sizeof(SpotCell) * (size_t)(fpCount + 1));
                    if (!more) { spotGridFree(&g); free(fp); return -1; }
                    fp = more;
                    fp[fpCount].i = fp[a].i + di;
                    fp[fpCount].j = fp[a].j + dj;
                    fp[fpCount].weight = 0;
                    fpCount++;
                }
    }
    around = spotAround(fp, fpCount, fx0, fz0, g.cell, k, ways, wayCount > GEVR_HOUSE_SPOT_WAYS ? GEVR_HOUSE_SPOT_WAYS : wayCount,
                        &aroundCount);
    if (!around) { spotGridFree(&g); free(fp); return -1; }
    flat = spotUnits((float)SPOT_FLAT_CM / 100.0f, 100.0f * levelScale);
    head = spotUnits(top - levels[0], k) + spotUnits((float)SPOT_HEAD_CM / 100.0f, 100.0f * levelScale);
    base = spotUnits(levels[0], k);
    /* every place the footprint's first cell can stand, on each floor of the level there: the
     * best of those whose footprint is all open (strict); with none, the least bad */
    for (pass = 0; pass < 2 && best == INT32_MIN; pass++) {
        int a, b, c, l;
        for (b = -fp[0].j; b + fp[0].j < g.nz; b++)
            for (a = -fp[0].i; a + fp[0].i < g.nx; a++) {
                const int c0 = (b + fp[0].j) * g.nx + (a + fp[0].i);
                for (l = 0; l < g.n[c0]; l++) {
                    const int ground = g.y[c0 * SPOT_LAYERS + l];
                    int bad = 0, score = 0;
                    int64_t far;
                    for (c = 0; c < fpCount; c++)
                        if (spotOpen(&g, a + fp[c].i, b + fp[c].j, ground, flat, head) < 0) {
                            bad++;
                            if (pass == 0) break;
                        }
                    if (pass == 0 && bad) continue;
                    for (c = 0; c < aroundCount; c++)
                        if (spotOpen(&g, a + around[c].i, b + around[c].j, ground, flat, head) >= 0) score += around[c].weight;
                    score -= bad * SPOT_BAD;
                    /* even: the nearer the level's middle */
                    far = (int64_t)(2 * a + 2 * fp[0].i - g.nx) * (2 * a + 2 * fp[0].i - g.nx)
                        + (int64_t)(2 * b + 2 * fp[0].j - g.nz) * (2 * b + 2 * fp[0].j - g.nz);
                    if (score > best || (score == best && far < bestFar)) {
                        best = score;
                        bestFar = far;
                        bestA = a;
                        bestB = b;
                        bestG = ground;
                        bestBad = bad;
                    }
                }
            }
        if (best != INT32_MIN) spot->strict = pass == 0;
    }
    if (best != INT32_MIN) {
        /* the house's (0, 0, 0) in stan units: footprint cell (i, j) on level cell (a + i, b + j),
         * its lowest floor on the ground */
        const int tx = g.x0 + bestA * g.cell - fx0, tz = g.z0 + bestB * g.cell - fz0;
        int c, l, n;
        spot->found = 1;
        spot->score = best;
        spot->ground = bestG;
        spot->cell = g.cell;
        spot->origin[0] = (float)tx / levelScale;
        spot->origin[1] = (float)(bestG - base) / levelScale;
        spot->origin[2] = (float)tz / levelScale;
        (void)bestBad;
        /* the level's rooms there: under it first, then round it */
        for (n = 0; n < 2; n++) {
            const SpotCell *cells = n ? around : fp;
            const int count = n ? aroundCount : fpCount;
            for (c = 0; c < count && spot->roomCount < GEVR_HOUSE_SPOT_ROOMS; c++) {
                const int i = bestA + cells[c].i, j = bestB + cells[c].j;
                int cc, m;
                if (i < 0 || j < 0 || i >= g.nx || j >= g.nz) continue;
                cc = j * g.nx + i;
                for (l = 0; l < g.n[cc]; l++) {
                    const int room = g.room[cc * SPOT_LAYERS + l];
                    if (abs(g.y[cc * SPOT_LAYERS + l] - bestG) > flat) continue;
                    for (m = 0; m < spot->roomCount && spot->rooms[m] != room; m++) {}
                    if (m == spot->roomCount && spot->roomCount < GEVR_HOUSE_SPOT_ROOMS) spot->rooms[spot->roomCount++] = room;
                }
            }
        }
    }
    spotGridFree(&g);
    free(fp);
    free(around);
    return 0;
}
