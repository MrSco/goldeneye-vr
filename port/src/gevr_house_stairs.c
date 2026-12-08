/* Stairs from the scan's mesh: gevr_house_stairs.h. */
#include "gevr_house_stairs.h"
#include "gevr_house_drop.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LEVELS     GEVR_HOUSE_HEIGHT_LEVELS
#define HCELL      GEVR_HOUSE_HEIGHT_CELL
#define SCELL      GEVR_HOUSE_STAIR_CELL
#define STEP       GEVR_HOUSE_STAIR_STEP
#define AT_HI      0.10f    /* a surface this near the upper floor is on it */
#define AT_LO      0.12f    /* ...and this near the lower one, on that */
#define MIN_CELLS  30       /* 0.3 m2 of treads: a stair, not a crumb of scan */
#define MIN_RISE   1.20f    /* floors closer than this are not a storey apart */
#define MAX_RISE   6.00f
#define SUB_KEEP   3        /* a stair cell needs this many of its 10 cm cells on the stair */
/* The scan's mesh stops at a room's ceiling: between a lower room's ceiling and the floor
 * above it (the floor's own thickness) it has nothing, so a stair loses its top steps there
 * (the owner's stair to the first floor, 2026-12-07: treads up to 0.7 m under the floor above, nothing
 * between). When the walk finds no way down a step at a time, and the lower rooms' ceiling is
 * within SLAB_MAX of the upper floor, it walks again and steps from that floor straight down
 * to a tread at the lower rooms' ceiling (a step under it at most), over a lower room, that
 * the climb from the lower floor reaches a step at a time (not a duct or beam under the
 * ceiling); the stair's walk is then stretched from the lower floor up to the upper one
 * (gevrHouseFindStairs), so each step rises a little more and its top meets that floor. */
#define SLAB_MAX   1.00f

typedef struct StairsWalk {
    const GevrHouseHeights *hf;
    unsigned char *seen;    /* per (cell, level) */
    unsigned char *climb;   /* per (cell, level): the climb from the lower floor reaches it */
    int *queue;
} StairsWalk;

static float lvl(const GevrHouseHeights *hf, int c, int k) { return hf->level[(size_t)c * LEVELS + (size_t)k]; }

/* a room covers the cell, at a floor near y (any room when y is NAN) */
static int covered(const GevrHouseHeights *hf, int c, float y)
{
    int k;
    for (k = 0; k < GEVR_HOUSE_DROP_ROOMS; k++) {
        const float f = hf->roomFloor[(size_t)c * GEVR_HOUSE_DROP_ROOMS + (size_t)k];
        if (f != f) continue;
        if (y != y || fabsf(f - y) < 0.5f) return 1;
    }
    return 0;
}

/* The climb from the lower floor (lo) up a step at a time, to at most `top`: in w->climb. */
static void stairsClimb(StairsWalk *w, float lo, float top)
{
    const GevrHouseHeights *hf = w->hf;
    const int n = hf->nx * hf->nz;
    int head = 0, tail = 0, c, k;
    memset(w->climb, 0, (size_t)n * LEVELS);
    for (c = 0; c < n; c++) {
        if (!covered(hf, c, lo)) continue;
        for (k = 0; k < LEVELS; k++) {
            const float y = lvl(hf, c, k);
            if (y == y && fabsf(y - lo) < AT_LO) {
                w->climb[(size_t)c * LEVELS + (size_t)k] = 1;
                w->queue[tail++] = c * LEVELS + k;
            }
        }
    }
    while (head < tail) {
        const int node = w->queue[head++], cell = node / LEVELS, i = cell % hf->nx, j = cell / hf->nx;
        const float y = lvl(hf, cell, node % LEVELS);
        static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
        int d;
        for (d = 0; d < 4; d++) {
            const int ni = i + dx[d], nj = j + dz[d], nc = nj * hf->nx + ni;
            if (ni < 0 || nj < 0 || ni >= hf->nx || nj >= hf->nz || !covered(hf, nc, NAN)) continue;
            for (k = 0; k < LEVELS; k++) {
                const float ny = lvl(hf, nc, k);
                const size_t s = (size_t)nc * LEVELS + (size_t)k;
                if (ny != ny || w->climb[s] || fabsf(ny - y) > STEP || ny < lo - AT_LO || ny > top) continue;
                w->climb[s] = 1;
                w->queue[tail++] = nc * LEVELS + k;
            }
        }
    }
}

/* One pair of floors: the walk down from the upper one. In mark[c]: 1 a tread or landing
 * between them, 2 a landing at the upper floor's height in a lower room only, 3 the lower
 * floor reached; height[c] the surface's height. slab: the lower rooms' ceiling when the scan
 * has a gap under the upper floor (SLAB_MAX), else NAN. The cells reached on the lower floor:
 * how many. */
static int stairsWalk(StairsWalk *w, float lo, float hi, float slab, unsigned char *mark, float *height)
{
    const GevrHouseHeights *hf = w->hf;
    const int n = hf->nx * hf->nz;
    int head = 0, tail = 0, c, k, reachedLo = 0;
    memset(w->seen, 0, (size_t)n * LEVELS);
    memset(mark, 0, (size_t)n);
    for (c = 0; c < n; c++) {
        if (!covered(hf, c, NAN)) continue;
        for (k = 0; k < LEVELS; k++) {
            const float y = lvl(hf, c, k);
            if (y == y && fabsf(y - hi) < AT_HI) {
                w->seen[(size_t)c * LEVELS + (size_t)k] = 1;
                w->queue[tail++] = c * LEVELS + k;
            }
        }
    }
    while (head < tail) {
        const int node = w->queue[head++], cell = node / LEVELS, i = cell % hf->nx, j = cell / hf->nx;
        const float y = lvl(hf, cell, node % LEVELS);
        static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
        int d;
        if (fabsf(y - lo) < AT_LO) {
            /* the floor under a tread (the bottom step's cells: the floor's scan or room runs
             * under it, reached from the step below) is not the lower floor's: the tread keeps
             * it (owner 2026-12-08: the bottom row of the stair to the first floor went to the floor, the
             * stair began 0.6 m up and its pads never met the floor's) */
            if (mark[cell] != 3 && mark[cell] != 1) { mark[cell] = 3; height[cell] = y; reachedLo++; }
            continue;   /* the lower floor: the walk ends there */
        }
        if (y < hi - AT_HI) {
            /* the surface the walk comes to first over a cell (fewest steps from the top): the
             * treads, not a ledge or rail reached the long way round. A tread wins over a
             * "landing" at the upper floor's height: that is the floor above the flight, where a
             * stair runs under it (the owner's stair to the first floor, 2026-12-07: mixed into the
             * stair's cells, it broke the walk into pieces 0.7 m apart) */
            if (mark[cell] != 1) { mark[cell] = 1; height[cell] = y; }
        } else if (!mark[cell] && covered(hf, cell, lo) && !covered(hf, cell, hi)) {
            mark[cell] = 2;
            height[cell] = y;
        }
        for (d = 0; d < 4; d++) {
            const int ni = i + dx[d], nj = j + dz[d], nc = nj * hf->nx + ni;
            if (ni < 0 || nj < 0 || ni >= hf->nx || nj >= hf->nz || !covered(hf, nc, NAN)) continue;
            for (k = 0; k < LEVELS; k++) {
                const float ny = lvl(hf, nc, k);
                const size_t s = (size_t)nc * LEVELS + (size_t)k;
                if (ny != ny || w->seen[s] || ny < lo - AT_LO || ny > hi + AT_HI) continue;
                if (fabsf(ny - y) > STEP
                    && !(slab == slab && y > hi - AT_HI && ny >= slab - STEP && ny <= slab + AT_HI && covered(hf, nc, lo)
                         && w->climb[s]))
                    continue;
                w->seen[s] = 1;
                w->queue[tail++] = nc * LEVELS + k;
            }
        }
    }
    return reachedLo;
}

/* the treads joined to cell `from` (8 ways round), and the landings joined to them: comp[c] = id;
 * whether the lower floor is beside them: *touchesLo */
static int stairsComponent(const GevrHouseHeights *hf, const unsigned char *mark, int *comp, int id, int from,
                           int *queue, int *touchesLo)
{
    int head = 0, tail = 0, count = 0;
    comp[from] = id;
    queue[tail++] = from;
    *touchesLo = 0;
    while (head < tail) {
        const int c = queue[head++], i = c % hf->nx, j = c / hf->nx;
        int di, dj;
        if (mark[c] == 1) count++;
        for (dj = -1; dj <= 1; dj++)
            for (di = -1; di <= 1; di++) {
                const int ni = i + di, nj = j + dj, nc = nj * hf->nx + ni;
                if ((!di && !dj) || ni < 0 || nj < 0 || ni >= hf->nx || nj >= hf->nz) continue;
                if (mark[nc] == 3) *touchesLo = 1;
                if ((mark[nc] != 1 && mark[nc] != 2) || comp[nc] >= 0) continue;
                comp[nc] = id;
                queue[tail++] = nc;
            }
    }
    return count;
}

/* a stair cell joined to fewer than GEVR_HOUSE_STAIR_ISLAND others a step apart is a crumb (a
 * ledge, a rail post): gone */
static void stairsKeepWalks(float *y, int nx, int nz)
{
    int group[GEVR_HOUSE_STAIR_CELLS], queue[GEVR_HOUSE_STAIR_CELLS], c, n = nx * nz;
    for (c = 0; c < n; c++) group[c] = -1;
    for (c = 0; c < n; c++) {
        int head = 0, tail = 0, k;
        if (y[c] != y[c] || group[c] >= 0) continue;
        group[c] = c;
        queue[tail++] = c;
        while (head < tail) {
            const int cur = queue[head++], i = cur % nx, j = cur / nx;
            const int nb[4] = { i > 0 ? cur - 1 : -1, i + 1 < nx ? cur + 1 : -1, j > 0 ? cur - nx : -1, j + 1 < nz ? cur + nx : -1 };
            for (k = 0; k < 4; k++) {
                if (nb[k] < 0 || group[nb[k]] >= 0 || y[nb[k]] != y[nb[k]] || fabsf(y[nb[k]] - y[cur]) > 1.5f * STEP) continue;
                group[nb[k]] = c;
                queue[tail++] = nb[k];
            }
        }
        if (tail < GEVR_HOUSE_STAIR_ISLAND)
            for (k = 0; k < tail; k++) y[queue[k]] = NAN;
    }
}

/* A hole in the flight (a cell whose 10 cm cells were too few on the stair: the scan's gap under
 * the floor above at the top, a tread the mesh missed) between treads on both sides of it, along
 * x or z: the walk's height there, interpolated from them. Unfilled, the floor above keeps its
 * floor over the hole and the next tread is a cliff under its edge (owner 2026-12-08: two cells
 * at the top of the stair to the first floor, 0.8 m under the floor's edge, and the floors no longer
 * joined). Holes up to FILL_RUN cells, between treads at most FILL_RISE per cell apart (not the
 * gap between two flights of a turning stair, a storey's part apart). */
#define FILL_RUN  2
#define FILL_RISE (1.6f * STEP)
static void stairsFillHoles(float *y, int nx, int nz)
{
    float out[GEVR_HOUSE_STAIR_CELLS];
    int c, n = nx * nz, axis, run;
    memcpy(out, y, sizeof(float) * (size_t)n);
    for (c = 0; c < n; c++) {
        const int i = c % nx, j = c / nx;
        float sum = 0.0f;
        int got = 0;
        if (y[c] == y[c]) continue;
        for (axis = 0; axis < 2; axis++) {
            /* the tread before and after along this axis, within FILL_RUN cells of holes */
            int before = -1, after = -1, db = 0, da = 0;
            for (run = 1; run <= FILL_RUN && before < 0; run++) {
                const int bi = axis ? i : i - run, bj = axis ? j - run : j;
                if (bi < 0 || bj < 0) break;
                if (y[bj * nx + bi] == y[bj * nx + bi]) { before = bj * nx + bi; db = run; }
            }
            for (run = 1; run <= FILL_RUN && after < 0; run++) {
                const int ai = axis ? i : i + run, aj = axis ? j + run : j;
                if (ai >= nx || aj >= nz) break;
                if (y[aj * nx + ai] == y[aj * nx + ai]) { after = aj * nx + ai; da = run; }
            }
            if (before < 0 || after < 0 || db + da - 1 > FILL_RUN) continue;
            if (fabsf(y[after] - y[before]) > FILL_RISE * (float)(db + da)) continue;
            sum += y[before] + (y[after] - y[before]) * (float)db / (float)(db + da);
            got++;
        }
        if (got) out[c] = sum / (float)got;
    }
    memcpy(y, out, sizeof(float) * (size_t)n);
}

int gevrHouseFindStairs(GevrHouse *h)
{
    GevrHouseHeights hf;
    StairsWalk w;
    float levels[GEVR_HOUSE_MAX_ROOMS];
    unsigned char *mark;
    float *height;
    int *comp, *queue, n, a, b, found = 0, floors;
    if (!h || h->stairCount > 0 || gevrHouseHeightsBuild(&hf, h) != 0) return 0;
    gevrHouseHeightsAddDense(&hf, h);
    n = hf.nx * hf.nz;
    floors = gevrHouseFloorLevels(h, levels, GEVR_HOUSE_MAX_ROOMS);
    w.hf = &hf;
    w.seen = (unsigned char *)malloc((size_t)n * LEVELS);
    w.climb = (unsigned char *)malloc((size_t)n * LEVELS);
    w.queue = (int *)malloc(sizeof(int) * (size_t)n * LEVELS);
    mark = (unsigned char *)malloc((size_t)n);
    height = (float *)malloc(sizeof(float) * (size_t)n);
    comp = (int *)malloc(sizeof(int) * (size_t)n);
    queue = (int *)malloc(sizeof(int) * (size_t)n);
    if (!w.seen || !w.climb || !w.queue || !mark || !height || !comp || !queue) goto done;
    for (a = 0; a < floors; a++)
        for (b = a + 1; b < floors; b++) {
            const float lo = levels[a], hi = levels[b];
            float slab = NAN;
            int c, id = 0, r;
            if (hi - lo < MIN_RISE || hi - lo > MAX_RISE) continue;
            for (r = 0; r < h->roomCount; r++) {
                const GevrHouseRoom *room = &h->rooms[r];
                if (room->polyCount >= 3 && fabsf(room->floorY - lo) < 0.5f && !(room->ceilY <= slab)) slab = room->ceilY;
            }
            if (!(hi - slab > STEP && hi - slab <= SLAB_MAX)) slab = NAN;
            if (stairsWalk(&w, lo, hi, NAN, mark, height) == 0) {
                if (slab != slab) continue;
                stairsClimb(&w, lo, slab + AT_HI);
                if (stairsWalk(&w, lo, hi, slab, mark, height) == 0) continue;
            }
            for (c = 0; c < n; c++) comp[c] = -1;
            for (c = 0; c < n && h->stairCount < GEVR_HOUSE_MAX_STAIRS; c++) {
                int touchesLo, treads, k, i0 = hf.nx, i1 = -1, j0 = hf.nz, j1 = -1, nx, nz, si, sj;
                float sx0, sz0, y[GEVR_HOUSE_STAIR_CELLS];
                if (mark[c] != 1 || comp[c] >= 0) continue;
                treads = stairsComponent(&hf, mark, comp, id, c, queue, &touchesLo);
                id++;
                if (treads < MIN_CELLS || !touchesLo) continue;
                for (k = 0; k < n; k++)
                    if (comp[k] == id - 1) {
                        const int i = k % hf.nx, j = k / hf.nx;
                        if (i < i0) i0 = i;
                        if (i > i1) i1 = i;
                        if (j < j0) j0 = j;
                        if (j > j1) j1 = j;
                    }
                /* on the stair grid: a cell is the mean of its 10 cm cells on the stair */
                sx0 = floorf((hf.x0 + (float)i0 * HCELL) / SCELL) * SCELL;
                sz0 = floorf((hf.z0 + (float)j0 * HCELL) / SCELL) * SCELL;
                nx = (int)ceilf((hf.x0 + (float)(i1 + 1) * HCELL - sx0) / SCELL);
                nz = (int)ceilf((hf.z0 + (float)(j1 + 1) * HCELL - sz0) / SCELL);
                if (nx <= 0 || nz <= 0 || nx * nz > GEVR_HOUSE_STAIR_CELLS) continue;
                for (sj = 0; sj < nz; sj++)
                    for (si = 0; si < nx; si++) {
                        float sum = 0.0f;
                        int got = 0, i, j;
                        for (j = j0; j <= j1; j++)
                            for (i = i0; i <= i1; i++) {
                                const int k2 = j * hf.nx + i;
                                const float cx = hf.x0 + ((float)i + 0.5f) * HCELL, cz = hf.z0 + ((float)j + 0.5f) * HCELL;
                                if (comp[k2] != id - 1) continue;
                                if ((int)floorf((cx - sx0) / SCELL) != si || (int)floorf((cz - sz0) / SCELL) != sj) continue;
                                sum += height[k2];
                                got++;
                            }
                        y[sj * nx + si] = got >= SUB_KEEP ? sum / (float)got : NAN;
                    }
                stairsKeepWalks(y, nx, nz);
                stairsFillHoles(y, nx, nz);
                {
                    /* the top steps the scan's gap hid (SLAB_MAX): the walk stretched from the
                     * lower floor to meet the upper one */
                    float top = lo;
                    for (k = 0; k < nx * nz; k++)
                        if (y[k] == y[k] && y[k] > top) top = y[k];
                    if (hi - top > STEP && top - lo > STEP)
                        for (k = 0; k < nx * nz; k++)
                            if (y[k] == y[k] && y[k] > lo) y[k] = lo + (y[k] - lo) * (hi - lo) / (top - lo);
                }
                if (gevrHouseAddStair(h, lo, hi, sx0, sz0, nx, nz, y) >= 0) found++;
            }
        }
done:
    free(w.seen); free(w.climb); free(w.queue); free(mark); free(height); free(comp); free(queue);
    gevrHouseHeightsFree(&hf);
    return found;
}
