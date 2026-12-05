/* The stairs warning's drops: gevr_house_drop.h. */
#include "gevr_house_drop.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CELL     GEVR_HOUSE_HEIGHT_CELL
#define LEVELS   GEVR_HOUSE_HEIGHT_LEVELS
#define MERGE    0.04f    /* surfaces this close over a cell are one */
#define UPWARD   0.85f    /* a face this near level (its normal's y) is something to stand on */
#define DROP_REAL_CELLS 50   /* a low patch this big (0.5 m2) is a real drop, the scan's holes smaller */
#define DROP_TINY_CELLS 10   /* ...and one this small (0.1 m2) a hole wherever it is */
#define DROP_ROOM_DEEP  0.60f  /* deeper than this over a room's own floor: a hole in the scan */
#define DROP_FURNITURE  1.20f  /* a top up to this far over the feet is furniture */
#define DROP_WALL_NEAR  0.15f  /* a drop this near a wall is its thickness or a door's threshold */

void gevrHouseHeightsFree(GevrHouseHeights *hf)
{
    if (!hf) return;
    free(hf->level);
    free(hf->roomFloor);
    memset(hf, 0, sizeof(*hf));
}

static float *cellLevels(const GevrHouseHeights *hf, int i, int j)
{
    return &hf->level[((size_t)j * (size_t)hf->nx + (size_t)i) * LEVELS];
}

/* a surface at y over cell (i, j): merged with one as high, else kept in order (the lowest
 * goes when the cell is full: the floors far under it matter least) */
static void cellAdd(GevrHouseHeights *hf, int i, int j, float y)
{
    float *l = cellLevels(hf, i, j);
    int k, n = 0;
    for (k = 0; k < LEVELS && !isnan(l[k]); k++) {
        if (fabsf(l[k] - y) < MERGE) {
            if (y > l[k]) l[k] = y;
            return;
        }
        n++;
    }
    if (n == LEVELS) {
        if (y < l[0]) return;
        for (k = 1; k < LEVELS; k++) l[k - 1] = l[k];
        n--;
    }
    for (k = n; k > 0 && l[k - 1] > y; k--) l[k] = l[k - 1];
    l[k] = y;
}

int gevrHouseHeightsBuild(GevrHouseHeights *hf, const GevrHouse *h)
{
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    size_t cells, c;
    int r, k, t;
    memset(hf, 0, sizeof(*hf));
    if (!h || !h->meshVerts || h->meshIdxCount < 3 || h->roomCount <= 0) return -1;
    for (r = 0; r < h->roomCount; r++)
        for (k = 0; k < h->rooms[r].polyCount; k++) {
            const float x = h->rooms[r].poly[k][0], z = h->rooms[r].poly[k][1];
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (z < z0) z0 = z;
            if (z > z1) z1 = z;
        }
    x0 -= 0.5f; z0 -= 0.5f; x1 += 0.5f; z1 += 0.5f;
    hf->x0 = x0;
    hf->z0 = z0;
    hf->nx = (int)ceilf((x1 - x0) / CELL);
    hf->nz = (int)ceilf((z1 - z0) / CELL);
    if (hf->nx <= 0 || hf->nz <= 0 || (size_t)hf->nx * (size_t)hf->nz > 4000000u) return -1;
    cells = (size_t)hf->nx * (size_t)hf->nz;
    hf->level = (float *)malloc(cells * LEVELS * sizeof(float));
    hf->roomFloor = (float *)malloc(cells * GEVR_HOUSE_DROP_ROOMS * sizeof(float));
    if (!hf->level || !hf->roomFloor) { gevrHouseHeightsFree(hf); return -1; }
    for (c = 0; c < cells * LEVELS; c++) hf->level[c] = NAN;
    for (c = 0; c < cells * GEVR_HOUSE_DROP_ROOMS; c++) hf->roomFloor[c] = NAN;
    /* the upward faces, at each cell middle they cover (and a small one at its own middle) */
    for (t = 0; t + 2 < h->meshIdxCount; t += 3) {
        const unsigned ia = h->meshIdx[t], ib = h->meshIdx[t + 1], ic = h->meshIdx[t + 2];
        const float *a, *b, *p;
        float ux, uy, uz, vx, vy, vz, nx, ny, nz, len, bx0, bx1, bz0, bz1, den;
        int i0, i1, j0, j1, i, j, hit = 0;
        if (ia >= (unsigned)h->meshVertCount || ib >= (unsigned)h->meshVertCount || ic >= (unsigned)h->meshVertCount) continue;
        a = &h->meshVerts[3 * ia]; b = &h->meshVerts[3 * ib]; p = &h->meshVerts[3 * ic];
        ux = b[0] - a[0]; uy = b[1] - a[1]; uz = b[2] - a[2];
        vx = p[0] - a[0]; vy = p[1] - a[1]; vz = p[2] - a[2];
        nx = uy * vz - uz * vy; ny = uz * vx - ux * vz; nz = ux * vy - uy * vx;
        len = sqrtf(nx * nx + ny * ny + nz * nz);
        if (len < 1e-9f || ny / len < UPWARD) continue;
        bx0 = fminf(a[0], fminf(b[0], p[0])); bx1 = fmaxf(a[0], fmaxf(b[0], p[0]));
        bz0 = fminf(a[2], fminf(b[2], p[2])); bz1 = fmaxf(a[2], fmaxf(b[2], p[2]));
        i0 = (int)floorf((bx0 - x0) / CELL - 0.5f); i1 = (int)ceilf((bx1 - x0) / CELL - 0.5f);
        j0 = (int)floorf((bz0 - z0) / CELL - 0.5f); j1 = (int)ceilf((bz1 - z0) / CELL - 0.5f);
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 >= hf->nx) i1 = hf->nx - 1;
        if (j1 >= hf->nz) j1 = hf->nz - 1;
        den = ux * vz - uz * vx;   /* the xz area, twice */
        if (fabsf(den) < 1e-12f) continue;
        for (j = j0; j <= j1; j++)
            for (i = i0; i <= i1; i++) {
                const float cx = x0 + ((float)i + 0.5f) * CELL - a[0], cz = z0 + ((float)j + 0.5f) * CELL - a[2];
                const float s = (cx * vz - cz * vx) / den, q = (ux * cz - uz * cx) / den;
                if (s < -1e-4f || q < -1e-4f || s + q > 1.0f + 1e-4f) continue;
                cellAdd(hf, i, j, a[1] + s * uy + q * vy);
                hit = 1;
            }
        if (!hit) {
            const float cx = (a[0] + b[0] + p[0]) / 3.0f, cz = (a[2] + b[2] + p[2]) / 3.0f;
            i = (int)((cx - x0) / CELL);
            j = (int)((cz - z0) / CELL);
            if (i >= 0 && j >= 0 && i < hf->nx && j < hf->nz) cellAdd(hf, i, j, (a[1] + b[1] + p[1]) / 3.0f);
        }
    }
    /* the scanned rooms' floors over each cell */
    for (c = 0; c < cells; c++) {
        const float x = x0 + ((float)(c % (size_t)hf->nx) + 0.5f) * CELL, z = z0 + ((float)(c / (size_t)hf->nx) + 0.5f) * CELL;
        float *f = &hf->roomFloor[c * GEVR_HOUSE_DROP_ROOMS];
        int n = 0;
        for (r = 0; r < h->roomCount && n < GEVR_HOUSE_DROP_ROOMS; r++)
            if (gevrHousePointInRoom(h, r, x, z)) f[n++] = h->rooms[r].floorY;
    }
    return 0;
}

void gevrHouseHeightsAddDense(GevrHouseHeights *hf, const GevrHouse *h)
{
    int t;
    if (!hf || !hf->level || !h || !h->meshVerts) return;
    for (t = 0; t + 2 < h->meshIdxCount; t += 3) {
        const unsigned ia = h->meshIdx[t], ib = h->meshIdx[t + 1], ic = h->meshIdx[t + 2];
        const float *a, *b, *p;
        float ux, uy, uz, vx, vy, vz, ny, len, edge;
        int m, u, v;
        if (ia >= (unsigned)h->meshVertCount || ib >= (unsigned)h->meshVertCount || ic >= (unsigned)h->meshVertCount) continue;
        a = &h->meshVerts[3 * ia]; b = &h->meshVerts[3 * ib]; p = &h->meshVerts[3 * ic];
        ux = b[0] - a[0]; uy = b[1] - a[1]; uz = b[2] - a[2];
        vx = p[0] - a[0]; vy = p[1] - a[1]; vz = p[2] - a[2];
        ny = uz * vx - ux * vz;
        len = sqrtf((uy * vz - uz * vy) * (uy * vz - uz * vy) + ny * ny + (ux * vy - uy * vx) * (ux * vy - uy * vx));
        if (len < 1e-9f || ny / len < UPWARD) continue;
        /* points over it 4 cm apart at most: every cell it reaches gets its height */
        edge = fmaxf(sqrtf(ux * ux + uz * uz), fmaxf(sqrtf(vx * vx + vz * vz),
                     sqrtf((p[0] - b[0]) * (p[0] - b[0]) + (p[2] - b[2]) * (p[2] - b[2]))));
        m = (int)(edge / 0.04f) + 1;
        if (m > 400) m = 400;
        for (u = 0; u <= m; u++)
            for (v = 0; v <= m - u; v++) {
                const float s = (float)u / (float)m, q = (float)v / (float)m;
                const float x = a[0] + s * ux + q * vx, z = a[2] + s * uz + q * vz;
                const int i = (int)floorf((x - hf->x0) / CELL), j = (int)floorf((z - hf->z0) / CELL);
                if (i >= 0 && j >= 0 && i < hf->nx && j < hf->nz) cellAdd(hf, i, j, a[1] + s * uy + q * vy);
            }
    }
}

static int cellOf(const GevrHouseHeights *hf, float x, float z, int *i, int *j)
{
    if (!hf || !hf->level) return 0;
    *i = (int)floorf((x - hf->x0) / CELL);
    *j = (int)floorf((z - hf->z0) / CELL);
    return *i >= 0 && *j >= 0 && *i < hf->nx && *j < hf->nz;
}

/* the highest surface over cell (i, j) at most top: NAN when none */
static float cellBelow(const GevrHouseHeights *hf, int i, int j, float top)
{
    const float *l = cellLevels(hf, i, j);
    float best = NAN;
    int k;
    for (k = 0; k < LEVELS && !isnan(l[k]); k++)
        if (l[k] <= top) best = l[k];
    return best;
}

float gevrHouseHeightsBelow(const GevrHouseHeights *hf, float x, float y, float z, float up)
{
    int i, j;
    if (!cellOf(hf, x, z, &i, &j)) return NAN;
    return cellBelow(hf, i, j, y + up);
}

float gevrHouseHeightsFeet(const GevrHouseHeights *hf, const float head[3])
{
    /* the cells around the head: the most common floor among them, so one stray face (a hole,
     * a shoe) under the head does not move the feet */
    float seen[25];
    int counts[25], n = 0, di, dj, i0, j0, k, best = -1;
    if (!head || !cellOf(hf, head[0], head[2], &i0, &j0)) return NAN;
    for (dj = -2; dj <= 2; dj++)
        for (di = -2; di <= 2; di++) {
            const int i = i0 + di, j = j0 + dj;
            float y;
            if (i < 0 || j < 0 || i >= hf->nx || j >= hf->nz) continue;
            y = cellBelow(hf, i, j, head[1] - 1.0f);
            if (isnan(y)) continue;
            for (k = 0; k < n && fabsf(seen[k] - y) >= MERGE; k++) {}
            if (k == n) { seen[n] = y; counts[n] = 0; n++; }
            counts[k]++;
        }
    for (k = 0; k < n; k++)
        if (best < 0 || counts[k] > counts[best] || (counts[k] == counts[best] && seen[k] > seen[best])) best = k;
    return best < 0 ? NAN : seen[best];
}

/* the cells of the low patch from (i, j) (each lower than top - step, a surface under it): how
 * many, counting at most limit */
static int lowPatch(const GevrHouseHeights *hf, int i, int j, float feetY, int limit)
{
    static const int step[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    int queue[256][2], seenI[256], seenJ[256], head = 0, tail = 0, seen = 0, k, s;
    if (limit > 256) limit = 256;
    queue[tail][0] = i; queue[tail][1] = j; tail++;
    seenI[seen] = i; seenJ[seen] = j; seen++;
    while (head < tail && seen < limit) {
        const int ci = queue[head][0], cj = queue[head][1];
        head++;
        for (s = 0; s < 4 && seen < limit; s++) {
            const int ni = ci + step[s][0], nj = cj + step[s][1];
            float y;
            int dup = 0;
            if (ni < 0 || nj < 0 || ni >= hf->nx || nj >= hf->nz) continue;
            y = cellBelow(hf, ni, nj, feetY + GEVR_HOUSE_DROP_UP);
            if (isnan(y) || y > feetY - GEVR_HOUSE_DROP_STEP) continue;
            for (k = 0; k < seen && !dup; k++) dup = seenI[k] == ni && seenJ[k] == nj;
            if (dup) continue;
            seenI[seen] = ni; seenJ[seen] = nj; seen++;
            queue[tail][0] = ni; queue[tail][1] = nj; tail++;
        }
    }
    return seen;
}

/* a scanned wall standing at the feet's height between (ax, az) and (bx, bz) */
static int wallBetween(const GevrHouse *h, float ax, float az, float bx, float bz, float feetY)
{
    int w;
    for (w = 0; h && w < h->wallCount; w++) {
        const GevrHouseWall *wl = &h->walls[w];
        const float ex = wl->x1 - wl->x0, ez = wl->z1 - wl->z0, dx = bx - ax, dz = bz - az;
        const float den = dx * ez - dz * ex;
        float t, u;
        if (wl->invisible || wl->y0 > feetY + 0.3f || wl->y1 < feetY + 0.5f || fabsf(den) < 1e-9f) continue;
        t = ((wl->x0 - ax) * ez - (wl->z0 - az) * ex) / den;   /* along a -> b */
        u = ((wl->x0 - ax) * dz - (wl->z0 - az) * dx) / den;   /* along the wall */
        if (t >= 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f) return 1;
    }
    return 0;
}

/* (x, z) within near of a scanned wall standing at the feet's height (inside a wall's thickness
 * or a door's threshold the scan sees no floor, only the storey below) */
static int wallNear(const GevrHouse *h, float x, float z, float feetY, float near)
{
    int w;
    for (w = 0; h && w < h->wallCount; w++) {
        const GevrHouseWall *wl = &h->walls[w];
        const float ex = wl->x1 - wl->x0, ez = wl->z1 - wl->z0, len2 = ex * ex + ez * ez;
        float t, dx, dz;
        if (wl->invisible || wl->y0 > feetY + 0.3f || wl->y1 < feetY + 0.5f || len2 < 1e-9f) continue;
        t = ((x - wl->x0) * ex + (z - wl->z0) * ez) / len2;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        dx = wl->x0 + ex * t - x;
        dz = wl->z0 + ez * t - z;
        if (dx * dx + dz * dz < near * near) return 1;
    }
    return 0;
}

/* a scanned room's floor at y covers cell (i, j) */
static int roomFloorAt(const GevrHouseHeights *hf, int i, int j, float y)
{
    const float *f = &hf->roomFloor[((size_t)j * (size_t)hf->nx + (size_t)i) * GEVR_HOUSE_DROP_ROOMS];
    int k;
    for (k = 0; k < GEVR_HOUSE_DROP_ROOMS && !isnan(f[k]); k++)
        if (fabsf(f[k] - y) < 0.25f) return 1;
    return 0;
}

int gevrHouseDropEdges(const GevrHouseHeights *hf, const GevrHouse *h, float x, float feetY, float z,
                       float radius, float *seg, float *depth, int max)
{
    static const int step[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    int ic, jc, reach, di, dj, s, n = 0;
    if (!hf || !hf->level || isnan(feetY) || max <= 0 || !cellOf(hf, x, z, &ic, &jc)) return 0;
    reach = (int)ceilf(radius / CELL);
    for (dj = -reach; dj <= reach; dj++)
        for (di = -reach; di <= reach; di++) {
            const int i = ic + di, j = jc + dj;
            const float cx = hf->x0 + ((float)i + 0.5f) * CELL, cz = hf->z0 + ((float)j + 0.5f) * CELL;
            float here;
            if (i < 0 || j < 0 || i >= hf->nx || j >= hf->nz) continue;
            if ((cx - x) * (cx - x) + (cz - z) * (cz - z) > radius * radius) continue;
            here = cellBelow(hf, i, j, feetY + GEVR_HOUSE_DROP_SAME);
            if (isnan(here) || fabsf(here - feetY) > GEVR_HOUSE_DROP_SAME) continue;   /* not this floor */
            for (s = 0; s < 4 && n < max; s++) {
                const int ni = i + step[s][0], nj = j + step[s][1];
                float next;
                if (ni < 0 || nj < 0 || ni >= hf->nx || nj >= hf->nz) continue;
                /* the floor there, a step up counting (the next tread of a stair going up) */
                next = cellBelow(hf, ni, nj, feetY + GEVR_HOUSE_DROP_UP);
                /* nothing scanned there (a hole, a wall's foot): no warning from a guess */
                if (isnan(next) || next > feetY - GEVR_HOUSE_DROP_STEP) continue;
                /* furniture there (a top up to 1.2 m over the feet): the floor under it is hidden
                 * from the scan, and nobody walks into it unseen */
                if (!isnan(cellBelow(hf, ni, nj, feetY + DROP_FURNITURE))
                    && cellBelow(hf, ni, nj, feetY + DROP_FURNITURE) > feetY + GEVR_HOUSE_DROP_UP) continue;
                /* a hole the scan left in a floor: over a room's floor at the feet's height, a
                 * small low patch or one a storey deep (a stair's first step is not); tiny
                 * anywhere. A stairwell or a sunken room is bigger and nearer. */
                {
                    const int patch = lowPatch(hf, ni, nj, feetY, DROP_REAL_CELLS);
                    if (patch < DROP_TINY_CELLS) continue;
                    if (roomFloorAt(hf, ni, nj, feetY) && (patch < DROP_REAL_CELLS || feetY - next > DROP_ROOM_DEEP)) continue;
                }
                /* a wall between them, or between the feet and this floor (the scan's floor runs a
                 * little past a wall): the floor beyond it is another room's */
                if (wallBetween(h, cx, cz, cx + CELL * (float)step[s][0], cz + CELL * (float)step[s][1], feetY)
                    || wallBetween(h, x, z, cx, cz, feetY)
                    || wallNear(h, cx + CELL * (float)step[s][0], cz + CELL * (float)step[s][1], feetY, DROP_WALL_NEAR)) continue;
                {
                    /* the side between the two cells, at the feet */
                    const float mx = cx + 0.5f * CELL * (float)step[s][0], mz = cz + 0.5f * CELL * (float)step[s][1];
                    const float ax = step[s][0] ? 0.0f : 0.5f * CELL, az = step[s][0] ? 0.5f * CELL : 0.0f;
                    float *o = &seg[6 * n];
                    o[0] = mx - ax; o[1] = feetY; o[2] = mz - az;
                    o[3] = mx + ax; o[4] = feetY; o[5] = mz + az;
                    if (depth) depth[n] = feetY - next;
                    n++;
                }
            }
        }
    return n;
}
