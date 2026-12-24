/* The scanned home as see-through surfaces: see gevr_house_occlude.h */
#include "gevr_house_occlude.h"
#include "gevr_house_tiles.h"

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
static void wallSurfaces(const GevrHouse *h, const GevrHouseWall *scanned, float drop, Out *o)
{
    GevrHouseWall grown = *scanned;
    const GevrHouseWall *w = &grown;
    const float dx = w->x1 - w->x0, dz = w->z1 - w->z0;
    const float len = sqrtf(dx * dx + dz * dz);
    float ux, uz, ts[2 + 2 * GEVR_HOUSE_MAX_OPENINGS], ys[2 + 2 * GEVR_HOUSE_MAX_OPENINGS];
    float cut[GEVR_HOUSE_MAX_OPENINGS][4];   /* t0, t1, y0, y1 */
    int cuts = 0, nt = 0, ny = 0, i, j, k;
    if (len < 0.01f || w->y1 <= w->y0) return;
    grown.y0 -= drop;
    grown.y1 += drop;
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

/* an outline's corners at most: a room's, cut to a rectangle (a stair's hole) */
#define OCCLUDE_POLY (2 * GEVR_HOUSE_MAX_POLY + 8)

/* a floor outline at height y, by ear clipping (an L-shaped room is not convex) */
static void polySurface(const float (*poly)[2], int n, float y, Out *o)
{
    int idx[OCCLUDE_POLY], i, guard = 0;
    float area = 0.0f;
    if (n < 3 || n > OCCLUDE_POLY) return;
    for (i = 0; i < n; i++) {
        const float *a = poly[i], *b = poly[(i + 1) % n];
        area += a[0] * b[1] - b[0] * a[1];
        idx[i] = i;
    }
    if (fabsf(area) < 1e-4f) return;
    while (n > 3 && guard++ < 4 * OCCLUDE_POLY * OCCLUDE_POLY) {
        int clipped = 0;
        for (i = 0; i < n && !clipped; i++) {
            const float *a = poly[idx[(i + n - 1) % n]], *b = poly[idx[i]], *c = poly[idx[(i + 1) % n]];
            const float turn = cross2(a, b, c);
            int k, ear = (area > 0.0f) ? turn > 1e-7f : turn < -1e-7f;
            for (k = 0; k < n && ear; k++) {
                const float *p = poly[idx[k]];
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
                const float t = fabsf(cross2(poly[idx[(i + n - 1) % n]], poly[idx[i]], poly[idx[(i + 1) % n]]));
                if (t < best) { best = t; flat = i; }
            }
            memmove(&idx[flat], &idx[flat + 1], sizeof(int) * (size_t)(n - flat - 1));
            n--;
        }
    }
    if (n == 3) {
        const float *a = poly[idx[0]], *b = poly[idx[1]], *c = poly[idx[2]];
        if (fabsf(cross2(a, b, c)) > 1e-7f) {
            const float pa[3] = { a[0], y, a[1] }, pb[3] = { b[0], y, b[1] }, pc[3] = { c[0], y, c[1] };
            emit(o, pa, pb, pc);
        }
    }
}

/* stair s's cell under (x, z): its height in *v, 0 where the stair has none */
static int stairCellAt(const GevrHouse *h, int s, float x, float z, float *v)
{
    const GevrHouseStair *st = &h->stairs[s];
    *v = gevrHouseStairCell(h, s, (int)floorf(x / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->x0 / GEVR_HOUSE_STAIR_CELL),
                            (int)floorf(z / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->z0 / GEVR_HOUSE_STAIR_CELL));
    return *v == *v;
}

/* The stairwell over (x, z): a stair's cells under its top step. The floor a stair comes up
 * to has a hole there (upper 1: the walk tiles' own, gevrHouseStairLeaves), and the floor it
 * starts on the same hole in its ceiling (upper 0). The floor under a stair stays whole: the
 * real one runs on under it. floorY is the room's floor. */
static int stairwell(const GevrHouse *h, float floorY, int upper, float x, float z)
{
    int s;
    float v;
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        if (fabsf((upper ? st->hi : st->lo) - floorY) >= 0.5f) continue;
        /* not over its foot, a tread a step off the lower floor: the floor above runs over it
         * (gevrHouseStairLeaves since 2026-12-08; here the bodies fell through it till 12-20) */
        if (stairCellAt(h, s, x, z, &v) && v < st->hi - GEVR_HOUSE_STAIR_STEP && v > st->lo + GEVR_HOUSE_STAIR_STEP) return 1;
    }
    return 0;
}

/* one side of a clip rectangle (axis 0 x, 1 z; keep >= v when ge) */
static int clipSide(const float (*in)[2], int n, float (*out)[2], int axis, float v, int ge)
{
    int i, m = 0;
    for (i = 0; i < n && m < OCCLUDE_POLY - 1; i++) {
        const float *a = in[i], *b = in[(i + 1) % n];
        const int ain = ge ? a[axis] >= v : a[axis] <= v, bin = ge ? b[axis] >= v : b[axis] <= v;
        if (ain) { out[m][0] = a[0]; out[m][1] = a[1]; m++; }
        if (ain != bin && a[axis] != v && b[axis] != v) {
            const float t = (v - a[axis]) / (b[axis] - a[axis]);
            out[m][axis] = v;
            out[m][1 - axis] = a[1 - axis] + t * (b[1 - axis] - a[1 - axis]);
            m++;
        }
    }
    return m;
}

/* room r's outline within x0..x1, z0..z1, at height y */
static void rectSurface(const GevrHouseRoom *r, float x0, float x1, float z0, float z1, float y, Out *o)
{
    float a[OCCLUDE_POLY][2], b[OCCLUDE_POLY][2];
    int n = clipSide((const float (*)[2])r->poly, r->polyCount, a, 0, x0, 1), k, m;
    n = clipSide((const float (*)[2])a, n, b, 0, x1, 0);
    n = clipSide((const float (*)[2])b, n, a, 1, z0, 1);
    n = clipSide((const float (*)[2])a, n, b, 1, z1, 0);
    for (k = 0, m = 0; k < n; k++)   /* without repeated corners */
        if (m == 0 || b[k][0] != b[m - 1][0] || b[k][1] != b[m - 1][1]) { b[m][0] = b[k][0]; b[m][1] = b[k][1]; m++; }
    if (m > 1 && b[0][0] == b[m - 1][0] && b[0][1] == b[m - 1][1]) m--;
    polySurface((const float (*)[2])b, m, y, o);
}

/* Room r's floor (upper 1) or ceiling (upper 0) at height y, less a stairwell through it: cut
 * in bands on the stairs' grid lines, each band's runs of cells outside the stairwell one
 * piece, so a room without a stair is its one outline as before. Review R4, 2026-12-05: the
 * whole outline closed the stairwell to the bodies and shots the walk tiles let through. */
static void roomSurface(const GevrHouse *h, const GevrHouseRoom *r, float y, int upper, Out *o)
{
    float zs[2 + GEVR_HOUSE_MAX_STAIRS * (GEVR_HOUSE_STAIR_CELLS + 1)], xs[2 + GEVR_HOUSE_MAX_STAIRS * (GEVR_HOUSE_STAIR_CELLS + 1)];
    float bx0 = 1e9f, bx1 = -1e9f, bz0 = 1e9f, bz1 = -1e9f;
    int nz = 0, s, k, j, any = 0;
    for (k = 0; k < r->polyCount; k++) {
        bx0 = fminf(bx0, r->poly[k][0]); bx1 = fmaxf(bx1, r->poly[k][0]);
        bz0 = fminf(bz0, r->poly[k][1]); bz1 = fmaxf(bz1, r->poly[k][1]);
    }
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        const float sz1 = st->z0 + (float)st->nz * GEVR_HOUSE_STAIR_CELL, sx1 = st->x0 + (float)st->nx * GEVR_HOUSE_STAIR_CELL;
        if (fabsf((upper ? st->hi : st->lo) - r->floorY) >= 0.5f || sx1 <= bx0 || st->x0 >= bx1 || sz1 <= bz0 || st->z0 >= bz1)
            continue;
        any = 1;
        for (j = 0; j <= st->nz; j++) {
            const float z = st->z0 + (float)j * GEVR_HOUSE_STAIR_CELL;
            if (z > bz0 && z < bz1) zs[nz++] = z;
        }
    }
    if (!any) {
        polySurface((const float (*)[2])r->poly, r->polyCount, y, o);
        return;
    }
    zs[nz++] = bz0;
    zs[nz++] = bz1;
    nz = uniqueSorted(zs, nz);
    for (k = 0; k + 1 < nz; k++) {
        const float za = zs[k], zb = zs[k + 1], cz = 0.5f * (za + zb);
        int nx = 0, i, from = -1;
        for (s = 0; s < h->stairCount; s++) {
            const GevrHouseStair *st = &h->stairs[s];
            const float sz1 = st->z0 + (float)st->nz * GEVR_HOUSE_STAIR_CELL;
            if (fabsf((upper ? st->hi : st->lo) - r->floorY) >= 0.5f || st->z0 >= zb || sz1 <= za) continue;
            for (j = 0; j <= st->nx; j++) {
                const float x = st->x0 + (float)j * GEVR_HOUSE_STAIR_CELL;
                if (x > bx0 && x < bx1) xs[nx++] = x;
            }
        }
        xs[nx++] = bx0;
        xs[nx++] = bx1;
        nx = uniqueSorted(xs, nx);
        for (i = 0; i < nx; i++) {
            const int open = i + 1 >= nx || stairwell(h, r->floorY, upper, 0.5f * (xs[i] + xs[i + 1]), cz);
            if (!open && from < 0) from = i;
            if (open && from >= 0) {
                rectSurface(r, xs[from], xs[i], za, zb, y, o);
                from = -1;
            }
        }
    }
}

/* A stair's walk: the walk tiles' own triangles over it (gevr_house_tiles.c), the ramp a guard
 * stands on up the treads, so a body dying on the stair lies on what he stood on (stepped treads
 * under a ramp held his feet inside them, and the body was thrown out of the stair) and a shot up
 * or down it stops there, on every machine (the scanned mesh is the host's alone). The tiles not
 * level with their floor; the rest is the rooms' floors. */
static void stairWalk(const GevrHouse *h, float drop, Out *o)
{
    float levels[GEVR_HOUSE_MAX_ROOMS];
    const int floors = gevrHouseFloorLevels(h, levels, GEVR_HOUSE_MAX_ROOMS);
    int f, i, k;
    for (f = 0; f < floors; f++) {
        GevrHouseTiles t;
        if (gevrHouseTilesBuild(&t, h, levels[f]) != 0) {
            gevrHouseTilesFree(&t);
            continue;
        }
        for (i = 0; i < t.count; i++) {
            const GevrHouseTri *tri = &t.tris[i];
            float p[3][3];
            int off = 0;
            if (tri->kind == GEVR_TRI_STUB) continue;   /* out of the house */
            for (k = 0; k < 3; k++) {
                off |= fabsf(tri->p[k][1] - levels[f]) > 0.01f;
                p[k][0] = tri->p[k][0];
                p[k][1] = tri->p[k][1] - drop;
                p[k][2] = tri->p[k][2];
            }
            if (off) emit(o, p[0], p[1], p[2]);
        }
        gevrHouseTilesFree(&t);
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

/* A mesh triangle on a stair's treads or risers: its middle over the stair's cells, from its
 * lower floor up to a riser over the walk there. The stair's walk (stairWalk) stands in for
 * them: a guard walks that ramp, which runs inside the steps, and the scanned treads in front of
 * his legs cut them out of the picture, the real stairs showing through him (owner 2026-12-07:
 * "an invisible armor pickup covering up an enemies legs", a guard at the foot of the stairs). */
#define OCCLUDE_TREAD_ABOVE 0.30f
static int onStairTread(const GevrHouse *h, const float *a, const float *b, const float *c)
{
    const float m[3] = { (a[0] + b[0] + c[0]) / 3.0f, (a[1] + b[1] + c[1]) / 3.0f, (a[2] + b[2] + c[2]) / 3.0f };
    int s;
    float v;
    for (s = 0; s < h->stairCount; s++) {
        int dx, dz;
        if (m[1] < h->stairs[s].lo - 0.10f) continue;
        /* its cell, or one beside it: the first tread stands a step over the floor, where the
         * stair's cells begin past it (the walk takes the floor there) */
        for (dz = -1; dz <= 1; dz++)
            for (dx = -1; dx <= 1; dx++)
                if (stairCellAt(h, s, m[0] + dx * GEVR_HOUSE_STAIR_CELL, m[2] + dz * GEVR_HOUSE_STAIR_CELL, &v)
                    && m[1] <= v + OCCLUDE_TREAD_ABOVE)
                    return 1;
    }
    return 0;
}

/* The thickness between two rooms' wall faces (gevr_house_nav.c pairs door frames this far apart
 * into one doorway) and between a room's ceiling and the floor over it. The scan has a face on
 * each side and nothing between, so a body fell into it (2026-12-20, the figures' house: thrown
 * down the stairwell and through the door to the kitchen, one dropped through the threshold
 * beside the door frame and out of the house; one lay inside the bedroom's floor, in from the
 * stairwell's side): closed as the real wall and floor are, each opening's sides, head and
 * threshold across a wall's thickness. */
#define OCCLUDE_WALL_GAP 0.60f   /* NAV_PAIR_GAP */
#define OCCLUDE_SLAB     1.00f   /* a ceiling at most this far under a floor is the floor's underside */

static void slotPoint(const float a0[2], const float u[2], const float n[2], float s, float off, float y, float p[3])
{
    p[0] = a0[0] + u[0] * s + n[0] * off;
    p[1] = y;
    p[2] = a0[1] + u[1] * s + n[1] * off;
}

/* the slot from s0 to s1 along u, 0..g across along n: a level quad at y */
static void slotLevel(const float a0[2], const float u[2], const float n[2], float s0, float s1, float g, float y, Out *o)
{
    float p[4][3];
    slotPoint(a0, u, n, s0, 0.0f, y, p[0]);
    slotPoint(a0, u, n, s1, 0.0f, y, p[1]);
    slotPoint(a0, u, n, s1, g, y, p[2]);
    slotPoint(a0, u, n, s0, g, y, p[3]);
    emitQuad(o, p[0], p[1], p[2], p[3]);
}

/* ...and across it at s, from y0 to y1 */
static void slotAcross(const float a0[2], const float u[2], const float n[2], float s, float g, float y0, float y1, Out *o)
{
    float p[4][3];
    if (y1 - y0 < 1e-3f) return;
    slotPoint(a0, u, n, s, 0.0f, y0, p[0]);
    slotPoint(a0, u, n, s, g, y0, p[1]);
    slotPoint(a0, u, n, s, g, y1, p[2]);
    slotPoint(a0, u, n, s, 0.0f, y1, p[3]);
    emitQuad(o, p[0], p[1], p[2], p[3]);
}

/* wall w's openings within s0..s1 of the slot (measured from a0 along u): each one's sides across
 * the slot, its head and its sill or threshold, the passage through the wall's thickness */
static void slotOpenings(const GevrHouse *h, const GevrHouseWall *w, const float a0[2], const float u[2], const float n[2],
                         float s0, float s1, float g, float ylo, float yhi, float drop, Out *o)
{
    const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len = sqrtf(dx * dx + dz * dz);
    const float wu[2] = { dx / len, dz / len };
    int i;
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *op = &h->openings[i];
        const float ax = op->x0 - w->x0, az = op->z0 - w->z0, bx = op->x1 - w->x0, bz = op->z1 - w->z0;
        float ta = (op->x0 - a0[0]) * u[0] + (op->z0 - a0[1]) * u[1], tb = (op->x1 - a0[0]) * u[0] + (op->z1 - a0[1]) * u[1];
        float ya = op->y0, yb = op->y1, bottom, top;
        if (op->closed) continue;   /* a breach not yet blown: the real wall still stands */
        if (op->room >= 0 && w->room >= 0 && op->room != w->room) continue;   /* the other face's, a wall's thickness off */
        if (fabsf(ax * wu[1] - az * wu[0]) > OCCLUDE_ON_WALL || fabsf(bx * wu[1] - bz * wu[0]) > OCCLUDE_ON_WALL) continue;
        if (ta > tb) { const float t = ta; ta = tb; tb = t; }
        if (ta < s0) ta = s0;
        if (tb > s1) tb = s1;
        if (ya < ylo) ya = ylo;
        if (yb > yhi) yb = yhi;
        if (tb - ta < 0.01f || yb - ya < 0.01f) continue;
        bottom = ya < ylo + 0.05f ? ylo - drop : ya;   /* a door's threshold is the floor's surface */
        top = yb > yhi - 0.05f ? yhi + drop : yb;
        slotLevel(a0, u, n, ta, tb, g, bottom, o);
        if (yb <= yhi - 0.05f) slotLevel(a0, u, n, ta, tb, g, top, o);
        slotAcross(a0, u, n, ta, g, bottom, top, o);
        slotAcross(a0, u, n, tb, g, bottom, top, o);
    }
}

/* Two rooms' wall faces back to back, a wall's thickness apart: the thickness's top and ends,
 * and the passages through it (slotOpenings). Not two faces of one narrow room facing each
 * other: the slot between them is in neither room. */
static void wallGaps(const GevrHouse *h, float drop, Out *o)
{
    int i, j;
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *a = &h->walls[i];
        const float dx = a->x1 - a->x0, dz = a->z1 - a->z0, len = sqrtf(dx * dx + dz * dz);
        float u[2], n[2];
        const float a0[2] = { a->x0, a->z0 };
        if (a->invisible || len < 0.05f) continue;
        u[0] = dx / len; u[1] = dz / len;
        for (j = i + 1; j < h->wallCount; j++) {
            const GevrHouseWall *b = &h->walls[j];
            const float bdx = b->x1 - b->x0, bdz = b->z1 - b->z0, blen = sqrtf(bdx * bdx + bdz * bdz);
            float g0, g1, g, s0, s1, tb0, tb1, ylo, yhi, mid[3];
            if (b->invisible || blen < 0.05f || b->room == a->room) continue;
            if (fabsf((bdx * u[0] + bdz * u[1]) / blen) < 0.99f) continue;   /* not parallel */
            n[0] = -u[1]; n[1] = u[0];
            g0 = (b->x0 - a->x0) * n[0] + (b->z0 - a->z0) * n[1];
            g1 = (b->x1 - a->x0) * n[0] + (b->z1 - a->z0) * n[1];
            g = 0.5f * (g0 + g1);
            if (fabsf(g0 - g1) > 0.05f || fabsf(g) < 0.01f || fabsf(g) > OCCLUDE_WALL_GAP) continue;
            if (g < 0.0f) { n[0] = -n[0]; n[1] = -n[1]; g = -g; }   /* n: from a to b */
            tb0 = (b->x0 - a->x0) * u[0] + (b->z0 - a->z0) * u[1];
            tb1 = (b->x1 - a->x0) * u[0] + (b->z1 - a->z0) * u[1];
            s0 = fmaxf(0.0f, fminf(tb0, tb1));
            s1 = fminf(len, fmaxf(tb0, tb1));
            ylo = fmaxf(a->y0, b->y0);
            yhi = fminf(a->y1, b->y1);
            if (s1 - s0 < 0.05f || yhi - ylo < 0.1f) continue;
            slotPoint(a0, u, n, 0.5f * (s0 + s1), 0.5f * g, 0.0f, mid);
            if ((a->room >= 0 && a->room < h->roomCount && inOutline(&h->rooms[a->room], mid[0], mid[2]))
                || (b->room >= 0 && b->room < h->roomCount && inOutline(&h->rooms[b->room], mid[0], mid[2])))
                continue;
            slotLevel(a0, u, n, s0, s1, g, yhi + drop, o);
            slotAcross(a0, u, n, s0, g, ylo - drop, yhi + drop, o);
            slotAcross(a0, u, n, s1, g, ylo - drop, yhi + drop, o);
            slotOpenings(h, a, a0, u, n, s0, s1, g, ylo, yhi, drop, o);
            slotOpenings(h, b, a0, u, n, s0, s1, g, ylo, yhi, drop, o);
        }
    }
}

/* the ceiling under (x, z) at most OCCLUDE_SLAB under the floor at floorY: its height, or NAN */
static float ceilingUnder(const GevrHouse *h, float floorY, float x, float z)
{
    float best = NAN;
    int i;
    for (i = 0; i < h->roomCount; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        if (r->ceilY >= floorY || floorY - r->ceilY > OCCLUDE_SLAB || !inOutline(r, x, z)) continue;
        if (!(best == best) || r->ceilY > best) best = r->ceilY;
    }
    return best;
}

/* the floor's edge from (x0, z0) to (x1, z1), floor up at floorY, its underside a ceiling under
 * it (on either side of the edge): a face from that ceiling up to the floor */
static void slabEdge(const GevrHouse *h, float floorY, float x0, float z0, float x1, float z1, float drop, Out *o)
{
    const float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
    const float mx = 0.5f * (x0 + x1), mz = 0.5f * (z0 + z1);
    float c, nx, nz;
    if (len < 0.01f) return;
    nx = -dz / len * 0.02f;
    nz = dx / len * 0.02f;
    c = ceilingUnder(h, floorY, mx + nx, mz + nz);
    if (!(c == c)) c = ceilingUnder(h, floorY, mx - nx, mz - nz);
    if (c == c && floorY - drop - (c + drop) > 1e-3f) {
        const float a[3] = { x0, c + drop, z0 }, b[3] = { x1, c + drop, z1 };
        const float d[3] = { x1, floorY - drop, z1 }, e[3] = { x0, floorY - drop, z0 };
        emitQuad(o, a, b, d, e);
    }
}

/* a stair up to floorY whose tread is a step or less under it at (x, z): its top comes up there.
 * Not its landing cells, at the floor's own height (the floor itself is there, a cell's width
 * either side of the outline's edge) */
static int stairTopAt(const GevrHouse *h, float floorY, float x, float z)
{
    int s;
    float v;
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        if (fabsf(st->hi - floorY) >= 0.5f) continue;
        if (stairCellAt(h, s, x, z, &v) && v == v && v >= st->hi - GEVR_HOUSE_STAIR_STEP && v < st->hi - 0.01f) return 1;
    }
    return 0;
}

/* an outline edge's piece of the floor over a room under it (slabEdge), but not where a stair's
 * top comes up to that floor across it: the stairwell's sides keep that way open too (slabs).
 * Near a stair the piece goes a stair cell at a time, each judged on its own. */
static void slabOutlineEdge(const GevrHouse *h, float floorY, float x0, float z0, float x1, float z1, float drop, Out *o)
{
    const float cell = GEVR_HOUSE_STAIR_CELL;
    const float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
    int s, near = 0, n, i;
    if (len < 0.01f) return;
    for (s = 0; s < h->stairCount && !near; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        const float sx1 = st->x0 + (float)st->nx * cell, sz1 = st->z0 + (float)st->nz * cell;
        if (fabsf(st->hi - floorY) >= 0.5f) continue;
        near = fminf(x0, x1) <= sx1 + cell && fmaxf(x0, x1) >= st->x0 - cell
            && fminf(z0, z1) <= sz1 + cell && fmaxf(z0, z1) >= st->z0 - cell;
    }
    if (!near) {
        slabEdge(h, floorY, x0, z0, x1, z1, drop, o);
        return;
    }
    n = (int)ceilf(len / cell);
    for (i = 0; i < n; i++) {
        const float t0 = (float)i / (float)n, t1 = (float)(i + 1) / (float)n, tm = 0.5f * (t0 + t1);
        const float mx = x0 + dx * tm, mz = z0 + dz * tm;
        const float nx = -dz / len * 0.5f * cell, nz = dx / len * 0.5f * cell;
        if (stairTopAt(h, floorY, mx + nx, mz + nz) || stairTopAt(h, floorY, mx - nx, mz - nz)) continue;
        slabEdge(h, floorY, x0 + dx * t0, z0 + dz * t0, x0 + dx * t1, z0 + dz * t1, drop, o);
    }
}

/* Each room's floor over a room under it: its outline's edges cut where the rooms under it end
 * (slabEdge), but where a stair's top comes up across one (slabOutlineEdge), and its stairwell's
 * sides but where the stair's walk comes up through them */
static void slabs(const GevrHouse *h, float drop, Out *o)
{
    int r, k, s, i;
    for (r = 0; r < h->roomCount; r++) {
        const GevrHouseRoom *up = &h->rooms[r];
        for (k = 0; k < up->polyCount; k++) {
            const float *a = up->poly[k], *b = up->poly[(k + 1) % up->polyCount];
            float ts[2 + GEVR_HOUSE_MAX_ROOMS * GEVR_HOUSE_MAX_POLY];
            int nt = 0, q, e;
            ts[nt++] = 0.0f;
            ts[nt++] = 1.0f;
            for (q = 0; q < h->roomCount; q++) {
                const GevrHouseRoom *lo = &h->rooms[q];
                if (lo->ceilY >= up->floorY || up->floorY - lo->ceilY > OCCLUDE_SLAB) continue;
                for (e = 0; e < lo->polyCount; e++) {
                    const float *c = lo->poly[e], *d = lo->poly[(e + 1) % lo->polyCount];
                    const float rx = b[0] - a[0], rz = b[1] - a[1], sx = d[0] - c[0], sz = d[1] - c[1];
                    const float den = rx * sz - rz * sx;
                    float t, v;
                    if (fabsf(den) < 1e-9f) continue;
                    t = ((c[0] - a[0]) * sz - (c[1] - a[1]) * sx) / den;
                    v = ((c[0] - a[0]) * rz - (c[1] - a[1]) * rx) / den;
                    if (t > 0.0f && t < 1.0f && v >= 0.0f && v <= 1.0f) ts[nt++] = t;
                }
            }
            nt = uniqueSorted(ts, nt);
            for (q = 0; q + 1 < nt; q++)
                slabOutlineEdge(h, up->floorY, a[0] + (b[0] - a[0]) * ts[q], a[1] + (b[1] - a[1]) * ts[q],
                         a[0] + (b[0] - a[0]) * ts[q + 1], a[1] + (b[1] - a[1]) * ts[q + 1], drop, o);
        }
        for (s = 0; s < h->stairCount; s++) {
            const GevrHouseStair *st = &h->stairs[s];
            const float cell = GEVR_HOUSE_STAIR_CELL;
            if (fabsf(st->hi - up->floorY) >= 0.5f) continue;
            for (i = 0; i < st->nx * st->nz; i++) {
                const int ci = i % st->nx, cj = i / st->nx;
                const float cx = st->x0 + ((float)ci + 0.5f) * cell, cz = st->z0 + ((float)cj + 0.5f) * cell;
                const float va = st->y[i];
                int side;
                if (!(va == va) || !stairwell(h, up->floorY, 1, cx, cz) || !inOutline(up, cx, cz)) continue;
                for (side = 0; side < 4; side++) {
                    const int ox = side == 0 ? 1 : side == 1 ? -1 : 0, oz = side == 2 ? 1 : side == 3 ? -1 : 0;
                    const float nx = cx + (float)ox * cell, nz = cz + (float)oz * cell;
                    float vb, ex0, ez0, ex1, ez1;
                    if (stairwell(h, up->floorY, 1, nx, nz) || !inOutline(up, nx, nz)) continue;
                    /* the walk comes up here: onto the stair's top step, or a step onto the floor */
                    if (stairCellAt(h, s, nx, nz, &vb) ? vb >= st->hi - GEVR_HOUSE_STAIR_STEP
                                                       : fabsf(up->floorY - va) <= GEVR_HOUSE_STAIR_STEP + 0.05f) continue;
                    ex0 = cx + 0.5f * cell * (float)(ox ? ox : -1);
                    ez0 = cz + 0.5f * cell * (float)(oz ? oz : -1);
                    ex1 = cx + 0.5f * cell * (float)(ox ? ox : 1);
                    ez1 = cz + 0.5f * cell * (float)(oz ? oz : 1);
                    slabEdge(h, up->floorY, ex0, ez0, ex1, ez1, drop, o);
                }
            }
        }
    }
}

/* the walls, floors, ceilings and furniture, the floors drop under the scanned ones and the
 * ceilings drop over */
int gevrHouseOccludersAt(const GevrHouse *h, float drop, float *tris, int maxTris)
{
    Out o;
    int i;
    o.tris = tris;
    o.max = tris ? maxTris : 0;
    o.count = 0;
    if (!h) return 0;
    for (i = 0; i < h->wallCount; i++)
        if (!h->walls[i].invisible) wallSurfaces(h, &h->walls[i], drop, &o);
    for (i = 0; i < h->roomCount; i++) {
        roomSurface(h, &h->rooms[i], h->rooms[i].floorY - drop, 1, &o);
        roomSurface(h, &h->rooms[i], h->rooms[i].ceilY + drop, 0, &o);
    }
    if (h->stairCount > 0) stairWalk(h, drop, &o);
    wallGaps(h, drop, &o);
    slabs(h, drop, &o);
    for (i = 0; i < h->boxCount; i++) boxSurfaces(&h->boxes[i], &o);
    return o.count;
}

int gevrHouseOccluders(const GevrHouse *h, float *tris, int maxTris)
{
    return gevrHouseOccludersAt(h, GEVR_HOUSE_OCCLUDE_FLOOR_DROP, tris, maxTris);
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

float *gevrHouseOccludersMakeAt(const GevrHouse *h, float drop, int budget, int *count, GevrHouseOccludeStats *stats)
{
    GevrHouseOccludeStats st;
    unsigned char *keep = NULL;
    float *tris;
    int surfaces, meshRoom = 0, mesh = 0, i;
    memset(&st, 0, sizeof(st));
    *count = 0;
    if (stats) *stats = st;
    if (!h) return NULL;
    surfaces = gevrHouseOccludersAt(h, drop, NULL, 0);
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
                if (onStairTread(h, h->meshVerts + (size_t)ia * 3, h->meshVerts + (size_t)ib * 3, h->meshVerts + (size_t)ic * 3)) {
                    st.meshStair++;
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
    gevrHouseOccludersAt(h, drop, tris, surfaces);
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

float *gevrHouseOccludersMake(const GevrHouse *h, int budget, int *count, GevrHouseOccludeStats *stats)
{
    return gevrHouseOccludersMakeAt(h, GEVR_HOUSE_OCCLUDE_FLOOR_DROP, budget, count, stats);
}
