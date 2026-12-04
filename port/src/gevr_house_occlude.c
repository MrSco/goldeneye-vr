/* The scanned home as see-through surfaces: see gevr_house_occlude.h */
#include "gevr_house_occlude.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* an opening belongs to a wall when both its ends lie this close to the wall's line (metres) */
#define OCCLUDE_ON_WALL 0.15f

typedef struct {
    float *tris;
    int max, count;
} Out;

static void emit(Out *o, const float a[3], const float b[3], const float c[3])
{
    if (o->tris && o->count < o->max) {
        float *t = o->tris + (size_t)o->count * 9;
        memcpy(t, a, sizeof(float) * 3);
        memcpy(t + 3, b, sizeof(float) * 3);
        memcpy(t + 6, c, sizeof(float) * 3);
    }
    o->count++;
}

static void emitQuad(Out *o, const float a[3], const float b[3], const float c[3], const float d[3])
{
    emit(o, a, b, c);
    emit(o, a, c, d);
}

static int cmpFloat(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

/* sorted, without repeats closer than a millimetre: the count */
static int uniqueSorted(float *v, int n)
{
    int i, m = 0;
    qsort(v, (size_t)n, sizeof(float), cmpFloat);
    for (i = 0; i < n; i++)
        if (m == 0 || v[i] - v[m - 1] > 0.001f) v[m++] = v[i];
    return m;
}

/* A wall face as cells between its openings' edges, without the cells inside an opening. It
 * reaches down to the floor's surface and up to the ceiling's, which sit a little past the
 * scanned floor and ceiling: no seam between them for a guard to show through. */
static void wallSurfaces(const GevrHouse *h, const GevrHouseWall *scanned, Out *o)
{
    GevrHouseWall grown = *scanned;
    const GevrHouseWall *w = &grown;
    const float dx = w->x1 - w->x0, dz = w->z1 - w->z0;
    const float len = sqrtf(dx * dx + dz * dz);
    float ux, uz, ts[2 + 2 * GEVR_HOUSE_MAX_OPENINGS], ys[2 + 2 * GEVR_HOUSE_MAX_OPENINGS];
    float cut[GEVR_HOUSE_MAX_OPENINGS][4];   /* t0, t1, y0, y1 */
    int cuts = 0, nt = 0, ny = 0, i, j, k;
    if (len < 0.01f || w->y1 <= w->y0) return;
    grown.y0 -= GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
    grown.y1 += GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
    ux = dx / len; uz = dz / len;
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *op = &h->openings[i];
        const float ax = op->x0 - w->x0, az = op->z0 - w->z0, bx = op->x1 - w->x0, bz = op->z1 - w->z0;
        float ta = ax * ux + az * uz, tb = bx * ux + bz * uz, ya = op->y0, yb = op->y1;
        if (op->closed) continue;   /* a breach not yet blown: the real wall still stands */
        if (fabsf(ax * uz - az * ux) > OCCLUDE_ON_WALL || fabsf(bx * uz - bz * ux) > OCCLUDE_ON_WALL) continue;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; }
        if (ta < 0.0f) ta = 0.0f;
        if (tb > len) tb = len;
        if (ya < w->y0) ya = w->y0;
        if (yb > w->y1) yb = w->y1;
        if (tb - ta < 0.01f || yb - ya < 0.01f) continue;
        cut[cuts][0] = ta; cut[cuts][1] = tb; cut[cuts][2] = ya; cut[cuts][3] = yb;
        ts[nt++] = ta; ts[nt++] = tb;
        ys[ny++] = ya; ys[ny++] = yb;
        cuts++;
    }
    ts[nt++] = 0.0f; ts[nt++] = len;
    ys[ny++] = w->y0; ys[ny++] = w->y1;
    nt = uniqueSorted(ts, nt);
    ny = uniqueSorted(ys, ny);
    for (i = 0; i + 1 < nt; i++) {
        for (j = 0; j + 1 < ny; j++) {
            const float tm = 0.5f * (ts[i] + ts[i + 1]), ym = 0.5f * (ys[j] + ys[j + 1]);
            int open = 0;
            for (k = 0; k < cuts && !open; k++)
                open = tm > cut[k][0] && tm < cut[k][1] && ym > cut[k][2] && ym < cut[k][3];
            if (!open) {
                const float a[3] = { w->x0 + ux * ts[i],     ys[j],     w->z0 + uz * ts[i] };
                const float b[3] = { w->x0 + ux * ts[i + 1], ys[j],     w->z0 + uz * ts[i + 1] };
                const float c[3] = { w->x0 + ux * ts[i + 1], ys[j + 1], w->z0 + uz * ts[i + 1] };
                const float d[3] = { w->x0 + ux * ts[i],     ys[j + 1], w->z0 + uz * ts[i] };
                emitQuad(o, a, b, c, d);
            }
        }
    }
}

static float cross2(const float a[2], const float b[2], const float c[2])
{
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
}

static int inTri2(const float p[2], const float a[2], const float b[2], const float c[2])
{
    const float d0 = cross2(a, b, p), d1 = cross2(b, c, p), d2 = cross2(c, a, p);
    return (d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f) || (d0 <= 0.0f && d1 <= 0.0f && d2 <= 0.0f);
}

/* a room's floor outline at height y, by ear clipping (an L-shaped room is not convex) */
static void outlineSurface(const GevrHouseRoom *r, float y, Out *o)
{
    int idx[GEVR_HOUSE_MAX_POLY], n = r->polyCount, i, guard = 0;
    float area = 0.0f;
    if (n < 3 || n > GEVR_HOUSE_MAX_POLY) return;
    for (i = 0; i < n; i++) {
        const float *a = r->poly[i], *b = r->poly[(i + 1) % n];
        area += a[0] * b[1] - b[0] * a[1];
        idx[i] = i;
    }
    if (fabsf(area) < 1e-4f) return;
    while (n > 3 && guard++ < 4 * GEVR_HOUSE_MAX_POLY * GEVR_HOUSE_MAX_POLY) {
        int clipped = 0;
        for (i = 0; i < n && !clipped; i++) {
            const float *a = r->poly[idx[(i + n - 1) % n]], *b = r->poly[idx[i]], *c = r->poly[idx[(i + 1) % n]];
            const float turn = cross2(a, b, c);
            int k, ear = (area > 0.0f) ? turn > 1e-7f : turn < -1e-7f;
            for (k = 0; k < n && ear; k++) {
                const float *p = r->poly[idx[k]];
                if (k == i || k == (i + n - 1) % n || k == (i + 1) % n) continue;
                if ((p[0] == a[0] && p[1] == a[1]) || (p[0] == b[0] && p[1] == b[1]) || (p[0] == c[0] && p[1] == c[1])) continue;
                if (inTri2(p, a, b, c)) ear = 0;
            }
            if (ear) {
                const float pa[3] = { a[0], y, a[1] }, pb[3] = { b[0], y, b[1] }, pc[3] = { c[0], y, c[1] };
                emit(o, pa, pb, pc);
                memmove(&idx[i], &idx[i + 1], sizeof(int) * (size_t)(n - i - 1));
                n--;
                clipped = 1;
            }
        }
        if (!clipped) {
            /* a self-touching outline left no clean ear: drop its flattest corner and go on */
            int flat = 0;
            float best = 1e30f;
            for (i = 0; i < n; i++) {
                const float t = fabsf(cross2(r->poly[idx[(i + n - 1) % n]], r->poly[idx[i]], r->poly[idx[(i + 1) % n]]));
                if (t < best) { best = t; flat = i; }
            }
            memmove(&idx[flat], &idx[flat + 1], sizeof(int) * (size_t)(n - flat - 1));
            n--;
        }
    }
    if (n == 3) {
        const float *a = r->poly[idx[0]], *b = r->poly[idx[1]], *c = r->poly[idx[2]];
        if (fabsf(cross2(a, b, c)) > 1e-7f) {
            const float pa[3] = { a[0], y, a[1] }, pb[3] = { b[0], y, b[1] }, pc[3] = { c[0], y, c[1] };
            emit(o, pa, pb, pc);
        }
    }
}

/* a furniture box's top and four sides (its bottom stands on the floor) */
static void boxSurfaces(const GevrHouseBox *b, Out *o)
{
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    float corner[4][2];
    int i;
    if (b->y1 - b->y0 < GEVR_HOUSE_OCCLUDE_FLAT_BOX || b->hx <= 0.0f || b->hz <= 0.0f) return;
    for (i = 0; i < 4; i++) {
        const float lx = (i == 0 || i == 3) ? -b->hx : b->hx;
        const float lz = (i < 2) ? -b->hz : b->hz;
        /* the box's own x is (cos yaw, sin yaw) in x, z and its z (-sin yaw, cos yaw), as the
         * Quest reader measures them (vr_openxr.cpp) and gevr_house_nav.c's navInBox reads them */
        corner[i][0] = b->cx + lx * c - lz * s;
        corner[i][1] = b->cz + lx * s + lz * c;
    }
    {
        const float t0[3] = { corner[0][0], b->y1, corner[0][1] }, t1[3] = { corner[1][0], b->y1, corner[1][1] };
        const float t2[3] = { corner[2][0], b->y1, corner[2][1] }, t3[3] = { corner[3][0], b->y1, corner[3][1] };
        emitQuad(o, t0, t1, t2, t3);
    }
    for (i = 0; i < 4; i++) {
        const float *p = corner[i], *q = corner[(i + 1) % 4];
        const float a[3] = { p[0], b->y0, p[1] }, bb[3] = { q[0], b->y0, q[1] };
        const float cc[3] = { q[0], b->y1, q[1] }, d[3] = { p[0], b->y1, p[1] };
        emitQuad(o, a, bb, cc, d);
    }
}

/* a mesh point on a surface the scan already has: within OCCLUDE_ON_PLANE of a wall face, or
 * of a room's floor or ceiling inside its outline */
#define OCCLUDE_ON_PLANE 0.06f

static int inOutline(const GevrHouseRoom *r, float x, float z)
{
    int i, j, in = 0;
    for (i = 0, j = r->polyCount - 1; i < r->polyCount; j = i++) {
        const float *a = r->poly[i], *b = r->poly[j];
        if ((a[1] > z) != (b[1] > z) && x < (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
    }
    return in;
}

static int onScannedSurface(const GevrHouse *h, const float *p)
{
    int i;
    for (i = 0; i < h->roomCount; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        if ((fabsf(p[1] - r->floorY) < OCCLUDE_ON_PLANE || fabsf(p[1] - r->ceilY) < OCCLUDE_ON_PLANE)
            && inOutline(r, p[0], p[2]))
            return 1;
    }
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len2 = dx * dx + dz * dz;
        float t, ex, ez;
        if (w->invisible || len2 < 1e-6f) continue;
        if (p[1] < w->y0 - OCCLUDE_ON_PLANE || p[1] > w->y1 + OCCLUDE_ON_PLANE) continue;
        t = ((p[0] - w->x0) * dx + (p[2] - w->z0) * dz) / len2;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        ex = w->x0 + t * dx - p[0];
        ez = w->z0 + t * dz - p[2];
        if (ex * ex + ez * ez < OCCLUDE_ON_PLANE * OCCLUDE_ON_PLANE) return 1;
    }
    return 0;
}

/* the walls, floors, ceilings and furniture */
int gevrHouseOccluders(const GevrHouse *h, float *tris, int maxTris)
{
    Out o;
    int i;
    o.tris = tris;
    o.max = tris ? maxTris : 0;
    o.count = 0;
    if (!h) return 0;
    for (i = 0; i < h->wallCount; i++)
        if (!h->walls[i].invisible) wallSurfaces(h, &h->walls[i], &o);
    for (i = 0; i < h->roomCount; i++) {
        outlineSurface(&h->rooms[i], h->rooms[i].floorY - GEVR_HOUSE_OCCLUDE_FLOOR_DROP, &o);
        outlineSurface(&h->rooms[i], h->rooms[i].ceilY + GEVR_HOUSE_OCCLUDE_FLOOR_DROP, &o);
    }
    for (i = 0; i < h->boxCount; i++) boxSurfaces(&h->boxes[i], &o);
    return o.count;
}

/* Vertex clustering: each mesh vertex a kept triangle uses goes to its grid cell, the cell's
 * vertices become their average, and a triangle whose corners share a cell, or repeat another,
 * goes. Writes up to max triangles to out (when given) and returns how many there are. */
typedef struct {
    int64_t *keys;     /* cell keys, -1 empty */
    int *cluster;      /* the cell's cluster */
    unsigned size;     /* a power of two */
} CellMap;

static unsigned hash64(uint64_t k)
{
    k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ULL; k ^= k >> 33;
    return (unsigned)k;
}

static int64_t cellKey(const float *p, float cell)
{
    const int64_t x = (int64_t)floorf(p[0] / cell) + (1 << 20), y = (int64_t)floorf(p[1] / cell) + (1 << 20);
    const int64_t z = (int64_t)floorf(p[2] / cell) + (1 << 20);
    return (x << 42) | (y << 21) | z;
}

static int clusterMesh(const GevrHouse *h, const unsigned char *keep, float cell, float *out, int max)
{
    const int nv = h->meshVertCount, ntri = h->meshIdxCount / 3;
    int *vcluster = malloc(sizeof(int) * (size_t)(nv > 0 ? nv : 1));
    float *sum = NULL;
    int *cnt = NULL, clusters = 0, count = 0, i, k;
    CellMap cells;
    int64_t *seen = NULL;
    unsigned seenSize = 1;
    cells.size = 1;
    while (cells.size < (unsigned)nv * 2u + 16u) cells.size <<= 1;
    while (seenSize < (unsigned)ntri * 2u + 16u) seenSize <<= 1;
    cells.keys = malloc(sizeof(int64_t) * cells.size);
    cells.cluster = malloc(sizeof(int) * cells.size);
    seen = malloc(sizeof(int64_t) * seenSize);
    sum = calloc((size_t)(nv > 0 ? nv : 1) * 3, sizeof(float));
    cnt = calloc((size_t)(nv > 0 ? nv : 1), sizeof(int));
    if (!vcluster || !cells.keys || !cells.cluster || !seen || !sum || !cnt) {
        count = -1;
        goto done;
    }
    memset(cells.keys, 0xff, sizeof(int64_t) * cells.size);
    memset(seen, 0xff, sizeof(int64_t) * seenSize);
    for (i = 0; i < nv; i++) vcluster[i] = -1;
    for (i = 0; i < ntri; i++) {
        if (!keep[i]) continue;
        for (k = 0; k < 3; k++) {
            const unsigned v = h->meshIdx[i * 3 + k];
            const float *p = h->meshVerts + (size_t)v * 3;
            int64_t key;
            unsigned slot;
            if (vcluster[v] >= 0) continue;
            key = cellKey(p, cell);
            slot = hash64((uint64_t)key) & (cells.size - 1);
            while (cells.keys[slot] != -1 && cells.keys[slot] != key) slot = (slot + 1) & (cells.size - 1);
            if (cells.keys[slot] == -1) { cells.keys[slot] = key; cells.cluster[slot] = clusters++; }
            vcluster[v] = cells.cluster[slot];
            sum[vcluster[v] * 3 + 0] += p[0];
            sum[vcluster[v] * 3 + 1] += p[1];
            sum[vcluster[v] * 3 + 2] += p[2];
            cnt[vcluster[v]]++;
        }
    }
    for (i = 0; i < ntri; i++) {
        int c[3], t;
        int64_t key;
        unsigned slot;
        if (!keep[i]) continue;
        for (k = 0; k < 3; k++) c[k] = vcluster[h->meshIdx[i * 3 + k]];
        if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2]) continue;
        /* the same three cells either way round are one triangle */
        if (c[0] > c[1]) { t = c[0]; c[0] = c[1]; c[1] = t; }
        if (c[1] > c[2]) { t = c[1]; c[1] = c[2]; c[2] = t; }
        if (c[0] > c[1]) { t = c[0]; c[0] = c[1]; c[1] = t; }
        key = ((int64_t)c[0] << 42) | ((int64_t)c[1] << 21) | (int64_t)c[2];
        slot = hash64((uint64_t)key) & (seenSize - 1);
        while (seen[slot] != -1 && seen[slot] != key) slot = (slot + 1) & (seenSize - 1);
        if (seen[slot] == key) continue;
        seen[slot] = key;
        if (out && count < max) {
            for (k = 0; k < 3; k++) {
                const int cl = c[k];
                out[count * 9 + k * 3 + 0] = sum[cl * 3 + 0] / (float)cnt[cl];
                out[count * 9 + k * 3 + 1] = sum[cl * 3 + 1] / (float)cnt[cl];
                out[count * 9 + k * 3 + 2] = sum[cl * 3 + 2] / (float)cnt[cl];
            }
        }
        count++;
    }
done:
    free(vcluster);
    free(cells.keys);
    free(cells.cluster);
    free(seen);
    free(sum);
    free(cnt);
    return count;
}

float *gevrHouseOccludersMake(const GevrHouse *h, int budget, int *count, GevrHouseOccludeStats *stats)
{
    GevrHouseOccludeStats st;
    unsigned char *keep = NULL;
    float *tris;
    int surfaces, meshRoom = 0, mesh = 0, i;
    memset(&st, 0, sizeof(st));
    *count = 0;
    if (stats) *stats = st;
    if (!h) return NULL;
    surfaces = gevrHouseOccluders(h, NULL, 0);
    st.surfaces = surfaces;
    if (h->meshVerts && h->meshIdx && h->meshIdxCount >= 3 && budget > surfaces) {
        const int ntri = h->meshIdxCount / 3;
        st.meshIn = ntri;
        keep = malloc((size_t)ntri);
        if (keep) {
            for (i = 0; i < ntri; i++) {
                const unsigned ia = h->meshIdx[i * 3], ib = h->meshIdx[i * 3 + 1], ic = h->meshIdx[i * 3 + 2];
                keep[i] = 0;
                if (ia >= (unsigned)h->meshVertCount || ib >= (unsigned)h->meshVertCount || ic >= (unsigned)h->meshVertCount)
                    continue;
                if (onScannedSurface(h, h->meshVerts + (size_t)ia * 3) && onScannedSurface(h, h->meshVerts + (size_t)ib * 3)
                    && onScannedSurface(h, h->meshVerts + (size_t)ic * 3)) {
                    st.meshCovered++;
                    continue;
                }
                keep[i] = 1;
            }
            /* the finest grid from 5 cm up that fits */
            meshRoom = budget - surfaces;
            for (st.cell = GEVR_HOUSE_OCCLUDE_CELL; st.cell < 4.0f; st.cell *= 1.25f) {
                mesh = clusterMesh(h, keep, st.cell, NULL, 0);
                if (mesh < 0) { mesh = 0; break; }
                if (mesh <= meshRoom) break;
            }
            if (mesh > meshRoom) mesh = meshRoom;
        }
    }
    tris = malloc(sizeof(float) * 9 * (size_t)(surfaces + mesh > 0 ? surfaces + mesh : 1));
    if (!tris) { free(keep); return NULL; }
    gevrHouseOccluders(h, tris, surfaces);
    if (mesh > 0) {
        st.meshKept = clusterMesh(h, keep, st.cell, tris + (size_t)surfaces * 9, mesh);
        if (st.meshKept > mesh) st.meshKept = mesh;
        if (st.meshKept < 0) st.meshKept = 0;
    }
    free(keep);
    *count = surfaces + st.meshKept;
    if (stats) *stats = st;
    return tris;
}
