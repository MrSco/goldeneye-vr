/*
 * The scanned home's floor as linked triangles: see port/include/gevr_house_tiles.h.
 */
#include "gevr_house_tiles.h"
#include "gevr_house_nav.h"
#include "gevr_house_stairs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TILES_SAME_FLOOR 0.5f
#define TILES_SNAP       0.15f    /* a frame this close to its room's outline sits on it */
#define TILES_MAXV       (GEVR_HOUSE_MAX_POLY + 2 * GEVR_HOUSE_MAX_OPENINGS)

typedef struct TilesPt { float x, z; } TilesPt;

/* a point put into a room's outline: on edge e, at t along it */
typedef struct TilesInsert { int room, edge; float t; TilesPt p; } TilesInsert;

void gevrHouseTilesFree(GevrHouseTiles *t)
{
    free(t->tris);
    memset(t, 0, sizeof(*t));
}

static int tilesPush(GevrHouseTiles *t, const TilesPt *a, const TilesPt *b, const TilesPt *c,
                     float ya, float yb, float yc, int room, int kind, int opening)
{
    GevrHouseTri *tri;
    const float cross = (b->x - a->x) * (c->z - a->z) - (b->z - a->z) * (c->x - a->x);
    if (fabsf(cross) < 1e-6f) return 0;   /* no area: nothing to stand on */
    if (t->count == t->capacity) {
        const int cap = t->capacity ? t->capacity * 2 : 128;
        GevrHouseTri *n = (GevrHouseTri *)realloc(t->tris, sizeof(*n) * (size_t)cap);
        if (!n) return -1;
        t->tris = n;
        t->capacity = cap;
    }
    tri = &t->tris[t->count++];
    if (cross < 0.0f) {   /* counter-clockwise */
        const TilesPt *s = b; const float sy = yb;
        b = c; yb = yc;
        c = s; yc = sy;
    }
    tri->p[0][0] = a->x; tri->p[0][1] = ya; tri->p[0][2] = a->z;
    tri->p[1][0] = b->x; tri->p[1][1] = yb; tri->p[1][2] = b->z;
    tri->p[2][0] = c->x; tri->p[2][1] = yc; tri->p[2][2] = c->z;
    tri->link[0] = tri->link[1] = tri->link[2] = -1;
    tri->xfloor[0] = tri->xfloor[1] = tri->xfloor[2] = -1;
    tri->xlink[0] = tri->xlink[1] = tri->xlink[2] = -1;
    tri->room = room;
    tri->kind = kind;
    tri->opening = opening;
    return 0;
}

static float tilesCross(const TilesPt *a, const TilesPt *b, const TilesPt *c)
{
    return (b->x - a->x) * (c->z - a->z) - (b->z - a->z) * (c->x - a->x);
}

/* p inside triangle a b c (counter-clockwise) or on its edges, and not one of its corners:
 * a vertex on the ear's diagonal (an L's inner corner) must stop that ear */
static int tilesInside(const TilesPt *a, const TilesPt *b, const TilesPt *c, const TilesPt *p)
{
    const TilesPt *corner[3] = { a, b, c };
    int i;
    for (i = 0; i < 3; i++)
        if (fabsf(corner[i]->x - p->x) < 1e-5f && fabsf(corner[i]->z - p->z) < 1e-5f) return 0;
    return tilesCross(a, b, p) >= -1e-7f && tilesCross(b, c, p) >= -1e-7f && tilesCross(c, a, p) >= -1e-7f;
}

/* ear clipping of a counter-clockwise outline (vertices on a straight edge are kept until
 * they make a real triangle); each point's height ys[i], or y for all when ys is NULL. An
 * outline of more than TILES_MAXV points is left out (t->dropped): a stair grid's cell piece
 * can have more than a room's outline (review 2026-12-10: idx[] overran the stack) */
static int tilesEarClipY(GevrHouseTiles *t, const TilesPt *pts, const float *ys, int n, float y, int room)
{
    int idx[TILES_MAXV];
    int i, guard = 0;
    if (n > TILES_MAXV) { t->dropped++; return 0; }
    for (i = 0; i < n; i++) idx[i] = i;
    while (n > 3 && guard++ < 10000) {
        int best = -1;
        float bestCross = 0.0f;
        for (i = 0; i < n; i++) {
            const TilesPt *a = &pts[idx[(i + n - 1) % n]], *b = &pts[idx[i]], *c = &pts[idx[(i + 1) % n]];
            const float cr = tilesCross(a, b, c);
            int k, ear = 1;
            if (cr <= 1e-6f) continue;
            for (k = 0; k < n && ear; k++) {
                const TilesPt *p = &pts[idx[k]];
                if (k == i || k == (i + n - 1) % n || k == (i + 1) % n) continue;
                if (tilesInside(a, b, c, p)) ear = 0;
            }
            /* the roundest ear first: fewer slivers */
            if (ear && (best < 0 || cr > bestCross)) { best = i; bestCross = cr; }
        }
        if (best < 0) {
            /* no ear (a bad outline): take away a straight-edge vertex and go on */
            for (i = 0; i < n; i++) {
                const TilesPt *a = &pts[idx[(i + n - 1) % n]], *b = &pts[idx[i]], *c = &pts[idx[(i + 1) % n]];
                if (fabsf(tilesCross(a, b, c)) <= 1e-6f) { best = i; break; }
            }
            if (best < 0) return 0;   /* give up on the rest of this room */
            memmove(&idx[best], &idx[best + 1], sizeof(int) * (size_t)(n - best - 1));
            n--;
            continue;
        }
        {
            const int ia = idx[(best + n - 1) % n], ib = idx[best], ic = idx[(best + 1) % n];
            if (tilesPush(t, &pts[ia], &pts[ib], &pts[ic], ys ? ys[ia] : y, ys ? ys[ib] : y, ys ? ys[ic] : y,
                          room, GEVR_TRI_ROOM, -1) < 0) return -1;
        }
        memmove(&idx[best], &idx[best + 1], sizeof(int) * (size_t)(n - best - 1));
        n--;
    }
    if (n == 3 && tilesPush(t, &pts[idx[0]], &pts[idx[1]], &pts[idx[2]], ys ? ys[idx[0]] : y, ys ? ys[idx[1]] : y,
                            ys ? ys[idx[2]] : y, room, GEVR_TRI_ROOM, -1) < 0) return -1;
    return 0;
}

static int tilesEarClip(GevrHouseTiles *t, const TilesPt *pts, int n, float y, int room)
{
    return tilesEarClipY(t, pts, NULL, n, y, room);
}

/* p on room r's outline: its edge and how far along, the point itself snapped on; 0 when
 * the outline is further than TILES_SNAP */
static int tilesSnap(const GevrHouse *h, int r, float x, float z, TilesInsert *out)
{
    const GevrHouseRoom *rm = &h->rooms[r];
    float bestD = TILES_SNAP;
    int e, found = 0;
    for (e = 0; e < rm->polyCount; e++) {
        const float ax = rm->poly[e][0], az = rm->poly[e][1];
        const float bx = rm->poly[(e + 1) % rm->polyCount][0], bz = rm->poly[(e + 1) % rm->polyCount][1];
        const float ex = bx - ax, ez = bz - az, l2 = ex * ex + ez * ez;
        float tt, px, pz, d;
        if (l2 < 1e-6f) continue;
        tt = ((x - ax) * ex + (z - az) * ez) / l2;
        if (tt < 0.0f) tt = 0.0f;
        if (tt > 1.0f) tt = 1.0f;
        /* at a corner: the corner itself, so the doorway meets the outline exactly */
        px = tt <= 0.001f ? ax : (tt >= 0.999f ? bx : ax + tt * ex);
        pz = tt <= 0.001f ? az : (tt >= 0.999f ? bz : az + tt * ez);
        d = sqrtf((px - x) * (px - x) + (pz - z) * (pz - z));
        if (d < bestD) {
            bestD = d;
            out->room = r;
            out->edge = e;
            out->t = tt;
            out->p.x = px;
            out->p.z = pz;
            found = 1;
        }
    }
    return found;
}

/* p lies on an edge of one of room r's triangles: that triangle becomes two, meeting at p */
static int tilesSplitAt(GevrHouseTiles *t, int r, const TilesPt *p)
{
    int i, j;
    for (i = 0; i < t->count; i++) {
        if (t->tris[i].room != r || t->tris[i].kind != GEVR_TRI_ROOM) continue;
        for (j = 0; j < 3; j++) {
            const float *a = t->tris[i].p[j], *b = t->tris[i].p[(j + 1) % 3], *c = t->tris[i].p[(j + 2) % 3];
            const float ex = b[0] - a[0], ez = b[2] - a[2], l2 = ex * ex + ez * ez;
            float tt, dx, dz;
            TilesPt pa, pb, pc;
            float ya, yb, yc;
            if (l2 < 1e-8f) continue;
            tt = ((p->x - a[0]) * ex + (p->z - a[2]) * ez) / l2;
            if (tt <= 1e-4f || tt >= 1.0f - 1e-4f) continue;
            dx = a[0] + tt * ex - p->x;
            dz = a[2] + tt * ez - p->z;
            if (dx * dx + dz * dz > 1e-6f) continue;
            pa.x = a[0]; pa.z = a[2]; ya = a[1];
            pb.x = b[0]; pb.z = b[2]; yb = b[1];
            pc.x = c[0]; pc.z = c[2]; yc = c[1];
            /* (a, p, c) in place of this one, (p, b, c) added */
            if (tilesPush(t, p, &pb, &pc, ya + tt * (yb - ya), yb, yc, r, GEVR_TRI_ROOM, -1) < 0) return -1;
            {
                GevrHouseTri *tri = &t->tris[i];
                tri->p[0][0] = pa.x; tri->p[0][1] = ya;                   tri->p[0][2] = pa.z;
                tri->p[1][0] = p->x; tri->p[1][1] = ya + tt * (yb - ya);  tri->p[1][2] = p->z;
                tri->p[2][0] = pc.x; tri->p[2][1] = yc;                   tri->p[2][2] = pc.z;
            }
            return 0;
        }
    }
    return 0;   /* not on any (a frame off its room's outline): no doorway joins there */
}

/* ---- stairs: rooms cut on the stair grid ------------------------------------------- */
#define TILES_G          GEVR_HOUSE_STAIR_CELL
#define TILES_GRIDV      2048                        /* a gridded outline's points at most */
#define TILES_STAIR_JOIN (2.0f * GEVR_HOUSE_STAIR_STEP)   /* two stair cells this near: one walk */
#define TILES_LINK_Y     0.05f    /* an edge's ends this near in height: one floor goes on */
#define TILES_XLINK_Y    0.15f    /* ...and across floors (a stair's top, a landing's doorway) */

static float tilesLine(int k) { return (float)k * TILES_G; }
static int tilesCellOf(float v) { return (int)floorf(v / TILES_G); }

/* room r's outline reaches a stair's grid: the room is cut on it */
static int tilesGridded(const GevrHouse *h, int r)
{
    const GevrHouseRoom *rm = &h->rooms[r];
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    int k, s;
    if (h->stairCount == 0 || rm->polyCount < 3) return 0;
    for (k = 0; k < rm->polyCount; k++) {
        x0 = fminf(x0, rm->poly[k][0]); x1 = fmaxf(x1, rm->poly[k][0]);
        z0 = fminf(z0, rm->poly[k][1]); z1 = fmaxf(z1, rm->poly[k][1]);
    }
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        const float sx1 = st->x0 + (float)st->nx * TILES_G, sz1 = st->z0 + (float)st->nz * TILES_G;
        if (x1 >= st->x0 - TILES_G && x0 <= sx1 + TILES_G && z1 >= st->z0 - TILES_G && z0 <= sz1 + TILES_G) return 1;
    }
    return 0;
}

/* the stair walk over grid cell (gi, gj) on the floor at floorY: NAN none */
static float tilesStairCell(const GevrHouse *h, float floorY, int gi, int gj)
{
    int s;
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        float v;
        if (fabsf(st->lo - floorY) >= TILES_SAME_FLOOR) continue;
        v = gevrHouseStairCell(h, s, gi - (int)lroundf(st->x0 / TILES_G), gj - (int)lroundf(st->z0 / TILES_G));
        if (v == v) return v;
    }
    return NAN;
}

typedef struct TilesMember { float y; int flat, other; } TilesMember;

static int tilesRoot(int *g, int i)
{
    while (g[i] != i) i = g[i] = g[g[i]];
    return i;
}

/* The height at corner (gi + cx, gj + cz) of a piece of a room (floor roomY) in cell (gi, gj).
 * The four cells round the corner each bring their surface: the stair's walk, else this
 * floor; and every other floor whose rooms cover it. Surfaces join a step apart (a stair's
 * two cells TILES_STAIR_JOIN; a stair and this floor GEVR_HOUSE_STAIR_JOIN, the scan's first
 * tread often high; a stair and another floor GEVR_HOUSE_STAIR_STEP, the top step); the piece's
 * cell's group is the corner's height: a floor's in it, else the stair cells' mean. The same for
 * every cell of one group, so pieces that join meet exactly. */
static float tilesCorner(const GevrHouse *h, float roomY, int gi, int gj, int cx, int cz)
{
    TilesMember m[4 * (1 + GEVR_HOUSE_MAX_ROOMS)];
    int group[4 * (1 + GEVR_HOUSE_MAX_ROOMS)];
    int n = 0, own = -1, di, dj, a, b, any = 0, flat = -1;
    float sum = 0.0f;
    int count = 0;
    for (dj = -1; dj <= 0; dj++)
        for (di = -1; di <= 0; di++) {
            const float v = tilesStairCell(h, roomY, gi + cx + di, gj + cz + dj);
            if (v == v) any = 1;
        }
    if (!any) return roomY;   /* no stair at this corner: the room's own floor */
    for (dj = -1; dj <= 0; dj++)
        for (di = -1; di <= 0; di++) {
            const int ci = gi + cx + di, cj = gj + cz + dj;
            const float v = tilesStairCell(h, roomY, ci, cj);
            const float mx = tilesLine(ci) + 0.5f * TILES_G, mz = tilesLine(cj) + 0.5f * TILES_G;
            int r;
            if (ci == gi && cj == gj) own = n;
            m[n].y = v == v ? v : roomY;
            m[n].flat = v != v;
            m[n].other = 0;
            n++;
            /* the other floors over or under it */
            for (r = 0; r < h->roomCount; r++) {
                int k, dup = 0;
                if (fabsf(h->rooms[r].floorY - roomY) < TILES_SAME_FLOOR || !gevrHousePointInRoom(h, r, mx, mz)) continue;
                for (k = 0; k < n && !dup; k++) dup = m[k].flat && fabsf(m[k].y - h->rooms[r].floorY) < TILES_SAME_FLOOR;
                if (dup) continue;
                m[n].y = h->rooms[r].floorY;
                m[n].flat = 1;
                m[n].other = 1;
                n++;
            }
        }
    for (a = 0; a < n; a++) group[a] = a;
    for (a = 0; a < n; a++)
        for (b = a + 1; b < n; b++) {
            const float dy = fabsf(m[a].y - m[b].y);
            const int join = m[a].flat && m[b].flat ? dy < 1e-4f
                           : m[a].other || m[b].other ? dy <= GEVR_HOUSE_STAIR_STEP
                           : m[a].flat || m[b].flat ? dy <= GEVR_HOUSE_STAIR_JOIN : dy <= TILES_STAIR_JOIN;
            if (join) group[tilesRoot(group, a)] = tilesRoot(group, b);
        }
    for (a = 0; a < n; a++) {
        if (tilesRoot(group, a) != tilesRoot(group, own)) continue;
        if (m[a].flat) {
            if (flat < 0 || fabsf(m[a].y - m[own].y) < fabsf(m[flat].y - m[own].y)) flat = a;
        } else {
            sum += m[a].y;
            count++;
        }
    }
    if (flat >= 0) return m[flat].y;
    return count ? sum / (float)count : m[own].y;
}

/* a piece's height at (x, z) in cell (gi, gj): its corners' */
static float tilesCellY(const GevrHouse *h, float roomY, int gi, int gj, float x, float z)
{
    const float c00 = tilesCorner(h, roomY, gi, gj, 0, 0), c10 = tilesCorner(h, roomY, gi, gj, 1, 0);
    const float c01 = tilesCorner(h, roomY, gi, gj, 0, 1), c11 = tilesCorner(h, roomY, gi, gj, 1, 1);
    float u = (x - tilesLine(gi)) / TILES_G, v = (z - tilesLine(gj)) / TILES_G;
    u = fminf(1.0f, fmaxf(0.0f, u));
    v = fminf(1.0f, fmaxf(0.0f, v));
    if (c00 == c10 && c00 == c01 && c00 == c11) return c00;
    return (c00 * (1.0f - u) + c10 * u) * (1.0f - v) + (c01 * (1.0f - u) + c11 * u) * v;
}

/* the height of room r's floor at p, a point of segment p..q on it (the segment's cell) */
static float tilesRoomY(const GevrHouse *h, int r, int gridded, const TilesPt *p, const TilesPt *q)
{
    const float roomY = h->rooms[r].floorY;
    if (!gridded) return roomY;
    return tilesCellY(h, roomY, tilesCellOf(0.5f * (p->x + q->x)), tilesCellOf(0.5f * (p->z + q->z)), p->x, p->z);
}

/* where edge p -> q crosses the grid's lines, in order along it (t, 0..1 open): how many */
static int tilesEdgeCuts(float px, float pz, float qx, float qz, TilesPt *out, float *ts, int max)
{
    int n = 0, k, i;
    const float minx = fminf(px, qx), maxx = fmaxf(px, qx), minz = fminf(pz, qz), maxz = fmaxf(pz, qz);
    char vert[256];
    if (max > 256) max = 256;
    for (k = (int)ceilf(minx / TILES_G); n < max && tilesLine(k) < maxx; k++) {
        const float X = tilesLine(k), t = (X - px) / (qx - px);
        if (X <= minx || t <= 1e-6f || t >= 1.0f - 1e-6f) continue;
        out[n].x = X; out[n].z = pz + t * (qz - pz); ts[n] = t; vert[n] = 1; n++;
    }
    for (k = (int)ceilf(minz / TILES_G); n < max && tilesLine(k) < maxz; k++) {
        const float Z = tilesLine(k), t = (Z - pz) / (qz - pz);
        if (Z <= minz || t <= 1e-6f || t >= 1.0f - 1e-6f) continue;
        out[n].x = px + t * (qx - px); out[n].z = Z; ts[n] = t; vert[n] = 0; n++;
    }
    /* in order; a cut through a grid corner (both lines at once) is that corner */
    for (i = 1; i < n; i++) {
        const TilesPt pv = out[i];
        const float tv = ts[i];
        const char vv = vert[i];
        int j = i - 1;
        while (j >= 0 && ts[j] > tv) { out[j + 1] = out[j]; ts[j + 1] = ts[j]; vert[j + 1] = vert[j]; j--; }
        out[j + 1] = pv; ts[j + 1] = tv; vert[j + 1] = vv;
    }
    for (i = 1, k = 1; i < n; i++) {
        if (k > 0 && ts[i] - ts[k - 1] < 1e-5f) {
            if (vert[i] != vert[k - 1]) {
                if (vert[i]) out[k - 1].x = out[i].x;
                else out[k - 1].z = out[i].z;
            }
            continue;
        }
        out[k] = out[i]; ts[k] = ts[i]; vert[k] = vert[i]; k++;
    }
    return n ? k : 0;
}

/* room r's outline with its doorways' ends and the grid's cuts in it, counter-clockwise */
static int tilesGridOutline(const GevrHouse *h, int r, const TilesInsert *ins, int nIns, TilesPt *out, int max)
{
    const GevrHouseRoom *rm = &h->rooms[r];
    int e, n = 0, i;
    float area = 0.0f;
    for (e = 0; e < rm->polyCount; e++) {
        const float px = rm->poly[e][0], pz = rm->poly[e][1];
        const float qx = rm->poly[(e + 1) % rm->polyCount][0], qz = rm->poly[(e + 1) % rm->polyCount][1];
        TilesPt pts[256 + 2 * GEVR_HOUSE_MAX_OPENINGS];
        float ts[256 + 2 * GEVR_HOUSE_MAX_OPENINGS];
        int m = tilesEdgeCuts(px, pz, qx, qz, pts, ts, 256), k, j;
        /* the doorways' ends on this edge: put in order among the cuts (an end beats a cut) */
        for (k = 0; k < nIns; k++) {
            if (ins[k].room != r || ins[k].edge != e || ins[k].t <= 0.001f || ins[k].t >= 0.999f) continue;
            for (j = 0; j < m && ts[j] < ins[k].t - 1e-5f; j++) {}
            if (j < m && fabsf(ts[j] - ins[k].t) <= 1e-5f) { pts[j] = ins[k].p; ts[j] = ins[k].t; continue; }
            if (m >= (int)(sizeof(pts) / sizeof(pts[0]))) break;   /* no room: the rest left out */
            memmove(&pts[j + 1], &pts[j], sizeof(TilesPt) * (size_t)(m - j));
            memmove(&ts[j + 1], &ts[j], sizeof(float) * (size_t)(m - j));
            pts[j] = ins[k].p;
            ts[j] = ins[k].t;
            m++;
        }
        if (n < max) { out[n].x = px; out[n].z = pz; n++; }
        for (k = 0; k < m && n < max; k++) out[n++] = pts[k];
    }
    /* no repeats */
    for (i = 0, e = 0; i < n; i++)
        if (e == 0 || out[i].x != out[e - 1].x || out[i].z != out[e - 1].z) out[e++] = out[i];
    n = e;
    if (n > 1 && out[0].x == out[n - 1].x && out[0].z == out[n - 1].z) n--;
    for (i = 0; i < n; i++) area += out[i].x * out[(i + 1) % n].z - out[(i + 1) % n].x * out[i].z;
    if (area < 0.0f)
        for (i = 0; i < n / 2; i++) { const TilesPt s = out[i]; out[i] = out[n - 1 - i]; out[n - 1 - i] = s; }
    return n;
}

/* one side of a clip window (axis 0 x, 1 z; keep >= v when ge) into out[max]: how many
 * points, or -1 when they do not fit (an outline crossing the line many times gives up to
 * half as many again: review 2026-12-10, the static buffers overran) */
static int tilesClip(const TilesPt *in, int n, TilesPt *out, int max, int axis, float v, int ge)
{
    int i, m = 0;
    for (i = 0; i < n; i++) {
        const TilesPt *a = &in[i], *b = &in[(i + 1) % n];
        const float av = axis ? a->z : a->x, bv = axis ? b->z : b->x;
        const int ain = ge ? av >= v : av <= v, bin = ge ? bv >= v : bv <= v;
        if (m + 2 > max) return -1;
        if (ain) out[m++] = *a;
        if (ain != bin && av != v && bv != v) {
            const float t = (v - av) / (bv - av);
            if (axis) { out[m].x = a->x + t * (b->x - a->x); out[m].z = v; }
            else      { out[m].x = v; out[m].z = a->z + t * (b->z - a->z); }
            m++;
        }
    }
    return m;
}

/* room r cut on the stair grid, each cell's piece triangulated at its heights */
static int tilesGridRoom(GevrHouseTiles *t, const GevrHouse *h, int r, const TilesInsert *ins, int nIns)
{
    static TilesPt outline[TILES_GRIDV], a[TILES_GRIDV + 16], b[TILES_GRIDV + 16];
    static float ys[TILES_GRIDV + 16];
    const float roomY = h->rooms[r].floorY;
    const int n = tilesGridOutline(h, r, ins, nIns, outline, TILES_GRIDV);
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    int i, gi, gj;
    if (n < 3) return 0;
    for (i = 0; i < n; i++) {
        x0 = fminf(x0, outline[i].x); x1 = fmaxf(x1, outline[i].x);
        z0 = fminf(z0, outline[i].z); z1 = fmaxf(z1, outline[i].z);
    }
    /* no more cells than the nav grid takes over a whole floor (a room past it has no walk
     * anyway): a scan's or a host's room of a kilometre looped every peer here for minutes
     * (review 2026-12-10). Refused in floats, before any cell is an int. */
    if (!((x1 - x0) / TILES_G * ((z1 - z0) / TILES_G) <= (float)GEVR_NAV_MAX_CELLS)) return -1;
    for (gj = tilesCellOf(z0); tilesLine(gj) < z1; gj++)
        for (gi = tilesCellOf(x0); tilesLine(gi) < x1; gi++) {
            const int max = TILES_GRIDV + 16;
            int m = n, k, e;
            float area = 0.0f, cx = 0.0f, cz = 0.0f;
            memcpy(a, outline, sizeof(TilesPt) * (size_t)n);
            m = tilesClip(a, m, b, max, 0, tilesLine(gi), 1);
            if (m >= 0) m = tilesClip(b, m, a, max, 0, tilesLine(gi + 1), 0);
            if (m >= 0) m = tilesClip(a, m, b, max, 1, tilesLine(gj), 1);
            if (m >= 0) m = tilesClip(b, m, a, max, 1, tilesLine(gj + 1), 0);
            if (m < 0) { t->dropped++; continue; }   /* too many points: this cell's piece left out */
            for (k = 0, e = 0; k < m; k++)
                if (e == 0 || a[k].x != a[e - 1].x || a[k].z != a[e - 1].z) a[e++] = a[k];
            m = e;
            if (m > 1 && a[0].x == a[m - 1].x && a[0].z == a[m - 1].z) m--;
            if (m < 3) continue;
            for (k = 0; k < m; k++) area += a[k].x * a[(k + 1) % m].z - a[(k + 1) % m].x * a[k].z;
            if (area < 1e-6f) continue;
            for (k = 0; k < m; k++) { cx += a[k].x / (float)m; cz += a[k].z / (float)m; }
            if (gevrHouseStairLeaves(h, roomY, cx, cz)) continue;   /* the stair's hole, or its top the floor above has */
            for (k = 0; k < m; k++) ys[k] = tilesCellY(h, roomY, gi, gj, a[k].x, a[k].z);
            if (tilesEarClipY(t, a, ys, m, roomY, r) < 0) return -1;
        }
    return 0;
}

/* the floor just inside room r behind a frame s0..s1 on its outline is left out (a stair's hole) */
static int tilesBehindHole(const GevrHouse *h, int r, const TilesInsert *s0, const TilesInsert *s1)
{
    const float ex = s1->p.x - s0->p.x, ez = s1->p.z - s0->p.z, len = sqrtf(ex * ex + ez * ez);
    const float mx = 0.5f * (s0->p.x + s1->p.x), mz = 0.5f * (s0->p.z + s1->p.z);
    float nx, nz, x, z;
    if (len < 1e-4f) return 0;
    nx = -ez / len;
    nz = ex / len;
    if (!gevrHousePointInRoom(h, r, mx + nx * 0.05f, mz + nz * 0.05f)) { nx = -nx; nz = -nz; }
    x = mx + nx * 0.1f;
    z = mz + nz * 0.1f;
    return gevrHouseStairLeaves(h, h->rooms[r].floorY, x, z);
}

/* a doorway's side on its room's outline from s0 to s1: the ends and, in a gridded room, the
 * grid's cuts between (as in the room's outline); each point's place 0..1 along */
static int tilesSide(const GevrHouse *h, const TilesInsert *s0, const TilesInsert *s1, int gridded,
                     TilesPt *out, float *along, int max)
{
    int n = 0;
    out[n] = s0->p; along[n] = 0.0f; n++;
    if (gridded && s0->room >= 0) {
        const GevrHouseRoom *rm = &h->rooms[s0->room];
        const int e = s0->edge;
        TilesPt cuts[256];
        float ts[256];
        const float lo = fminf(s0->t, s1->t), hi = fmaxf(s0->t, s1->t);
        const int m = tilesEdgeCuts(rm->poly[e][0], rm->poly[e][1], rm->poly[(e + 1) % rm->polyCount][0],
                                    rm->poly[(e + 1) % rm->polyCount][1], cuts, ts, 256);
        int k;
        for (k = 0; k < m && n < max - 1; k++) {
            const int kk = s1->t >= s0->t ? k : m - 1 - k;
            if (ts[kk] <= lo + 1e-5f || ts[kk] >= hi - 1e-5f) continue;
            out[n] = cuts[kk];
            along[n] = (ts[kk] - s0->t) / (s1->t - s0->t);
            n++;
        }
    }
    out[n] = s1->p; along[n] = 1.0f; n++;
    return n;
}

int gevrHouseTilesBuild(GevrHouseTiles *t, const GevrHouse *h, float floorY)
{
    static TilesInsert ins[4 * GEVR_HOUSE_MAX_OPENINGS];
    static struct { TilesInsert a0, a1, b0, b1; int roomA, roomB, opening, stub; } ways[GEVR_HOUSE_MAX_OPENINGS];
    int gridded[GEVR_HOUSE_MAX_ROOMS];
    int nIns = 0, nWays = 0, r, i, j, any = 0;
    memset(t, 0, sizeof(*t));
    for (r = 0; r < h->roomCount; r++) gridded[r] = tilesGridded(h, r);

    /* the doorways: each pair once, each stub; their ends put into the rooms' outlines. A
     * landing's doorway to another floor puts only its own end in here; that floor puts in
     * the far end (below). */
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        float q[4][2];
        int other = -1, kind, ra, rb = -1;
        TilesInsert a0, a1, b0, b1;
        if (o->room < 0 || fabsf(h->rooms[o->room].floorY - floorY) >= TILES_SAME_FLOOR) continue;
        kind = gevrHouseDoorway(h, i, floorY, q, &other);
        if (kind == 0 || (kind == 1 && other < i)) continue;
        ra = o->room;
        if (!tilesSnap(h, ra, o->x0, o->z0, &a0) || !tilesSnap(h, ra, o->x1, o->z1, &a1) || a0.edge != a1.edge
            || fabsf(a0.t - a1.t) < 0.02f) continue;   /* a frame not on its room's outline */
        if (gridded[ra] && tilesBehindHole(h, ra, &a0, &a1)) continue;
        if (kind == 1 || kind == 3) {
            rb = h->openings[other].room;
            if (rb < 0) continue;
            /* q[2] is the partner of q[1], q[3] of q[0] */
            if (!tilesSnap(h, rb, q[3][0], q[3][1], &b0) || !tilesSnap(h, rb, q[2][0], q[2][1], &b1)
                || b0.edge != b1.edge || fabsf(b0.t - b1.t) < 0.02f) continue;
        }
        /* no overlap with a doorway already in that edge: their spans (ins holds each way's ends
         * in pairs), a centimetre apart at least. The margin was 1% of the edge: on the owner's
         * 6 m wall (2026-12-08) a door to the next room 5.5 cm from a door out was dropped, and
         * the two rooms never joined. */
        {
            const GevrHouseRoom *rm = &h->rooms[ra];
            const int e1 = (a0.edge + 1) % rm->polyCount;
            const float ex = rm->poly[e1][0] - rm->poly[a0.edge][0], ez = rm->poly[e1][1] - rm->poly[a0.edge][1];
            const float elen = sqrtf(ex * ex + ez * ez), margin = elen > 1e-4f ? 0.01f / elen : 0.01f;
            const float lo = fminf(a0.t, a1.t), hi = fmaxf(a0.t, a1.t);
            int clash = 0;
            for (j = 0; j + 1 < nIns && !clash; j += 2)
                if (ins[j].room == ra && ins[j].edge == a0.edge
                    && fminf(ins[j].t, ins[j + 1].t) < hi + margin && fmaxf(ins[j].t, ins[j + 1].t) > lo - margin) clash = 1;
            if (clash) continue;
        }
        if (nIns + 4 > 4 * GEVR_HOUSE_MAX_OPENINGS) break;
        ins[nIns++] = a0;
        ins[nIns++] = a1;
        ways[nWays].a0 = a0;
        ways[nWays].a1 = a1;
        ways[nWays].roomA = ra;
        ways[nWays].roomB = rb;
        ways[nWays].opening = i;
        ways[nWays].stub = kind == 2;
        if (kind == 1) {
            ins[nIns++] = b0;
            ins[nIns++] = b1;
        }
        if (kind == 1 || kind == 3) {
            ways[nWays].b0 = b0;
            ways[nWays].b1 = b1;
        } else {
            /* out of the room: the far side of the stub, square off the snapped frame */
            const float ex = a1.p.x - a0.p.x, ez = a1.p.z - a0.p.z, len = sqrtf(ex * ex + ez * ez);
            float nx = -ez / len, nz = ex / len;
            const float mx = 0.5f * (a0.p.x + a1.p.x), mz = 0.5f * (a0.p.z + a1.p.z);
            if (gevrHousePointInRoom(h, ra, mx + nx * 0.05f, mz + nz * 0.05f)) { nx = -nx; nz = -nz; }
            memset(&ways[nWays].b0, 0, sizeof(TilesInsert));
            memset(&ways[nWays].b1, 0, sizeof(TilesInsert));
            ways[nWays].b0.room = ways[nWays].b1.room = -1;
            ways[nWays].b0.p.x = a0.p.x + nx * GEVR_HOUSE_STUB_DEPTH; ways[nWays].b0.p.z = a0.p.z + nz * GEVR_HOUSE_STUB_DEPTH;
            ways[nWays].b1.p.x = a1.p.x + nx * GEVR_HOUSE_STUB_DEPTH; ways[nWays].b1.p.z = a1.p.z + nz * GEVR_HOUSE_STUB_DEPTH;
        }
        nWays++;
    }
    /* another floor's landing doorways ending in a room here: their far ends into its outline */
    for (i = 0; i < h->openingCount && h->stairCount > 0; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        float q[4][2];
        int other = -1, rb;
        TilesInsert b0, b1;
        if (o->room < 0 || fabsf(h->rooms[o->room].floorY - floorY) < TILES_SAME_FLOOR) continue;
        if (gevrHouseDoorway(h, i, h->rooms[o->room].floorY, q, &other) != 3) continue;
        rb = h->openings[other].room;
        if (rb < 0 || fabsf(h->rooms[rb].floorY - floorY) >= TILES_SAME_FLOOR) continue;
        if (!tilesSnap(h, rb, q[3][0], q[3][1], &b0) || !tilesSnap(h, rb, q[2][0], q[2][1], &b1)
            || b0.edge != b1.edge || fabsf(b0.t - b1.t) < 0.02f || nIns + 2 > 4 * GEVR_HOUSE_MAX_OPENINGS) continue;
        ins[nIns++] = b0;
        ins[nIns++] = b1;
    }

    /* each room: its outline, counter-clockwise, triangulated; then the doorways' ends are
     * put in by splitting the triangle whose edge each lies on (ear clipping drops points
     * on a straight edge). A room a stair reaches: cut on the stair grid instead. */
    for (r = 0; r < h->roomCount; r++) {
        const GevrHouseRoom *rm = &h->rooms[r];
        TilesPt pts[TILES_MAXV];
        int n = 0, e;
        float area = 0.0f;
        if (rm->polyCount < 3 || fabsf(rm->floorY - floorY) >= TILES_SAME_FLOOR) continue;
        any = 1;
        if (gridded[r]) {
            if (tilesGridRoom(t, h, r, ins, nIns) < 0) { gevrHouseTilesFree(t); return -1; }
            continue;
        }
        for (e = 0; e < rm->polyCount; e++) {
            TilesPt v;
            v.x = rm->poly[e][0];
            v.z = rm->poly[e][1];
            if (n == 0 || fabsf(pts[n - 1].x - v.x) > 0.005f || fabsf(pts[n - 1].z - v.z) > 0.005f) pts[n++] = v;
        }
        if (n > 1 && fabsf(pts[0].x - pts[n - 1].x) < 0.005f && fabsf(pts[0].z - pts[n - 1].z) < 0.005f) n--;
        for (i = 0; i < n; i++) area += pts[i].x * pts[(i + 1) % n].z - pts[(i + 1) % n].x * pts[i].z;
        if (area < 0.0f) {
            for (i = 0; i < n / 2; i++) { const TilesPt s = pts[i]; pts[i] = pts[n - 1 - i]; pts[n - 1 - i] = s; }
        }
        if (n >= 3 && tilesEarClip(t, pts, n, rm->floorY, r) < 0) { gevrHouseTilesFree(t); return -1; }
    }
    if (!any) return -1;
    for (i = 0; i < nIns; i++) {
        if (ins[i].t <= 0.001f || ins[i].t >= 0.999f) continue;   /* a corner: already a vertex */
        if (fabsf(h->rooms[ins[i].room].floorY - floorY) >= TILES_SAME_FLOOR || gridded[ins[i].room]) continue;
        if (tilesSplitAt(t, ins[i].room, &ins[i].p) < 0) { gevrHouseTilesFree(t); return -1; }
    }

    /* the doorways and stubs: a strip between the two sides (each cut where its room is) */
    for (i = 0; i < nWays; i++) {
        const int kind = ways[i].stub ? GEVR_TRI_STUB : GEVR_TRI_DOORWAY;
        const int ra = ways[i].roomA, rb = ways[i].roomB;
        TilesPt A[260], B[260];
        float sA[260], sB[260], yA[260], yB[260];
        const int nA = tilesSide(h, &ways[i].a0, &ways[i].a1, gridded[ra], A, sA, 260);
        const int nB = rb >= 0 ? tilesSide(h, &ways[i].b0, &ways[i].b1, gridded[rb], B, sB, 260) : 2;
        int ia = 0, ib = 0, k;
        float yMean = 0.0f;
        for (k = 0; k < nA; k++) {
            yA[k] = tilesRoomY(h, ra, gridded[ra], &A[k], k + 1 < nA ? &A[k + 1] : &A[k - 1]);
            yMean += yA[k] / (float)nA;
        }
        if (rb < 0) {
            B[0] = ways[i].b0.p; B[1] = ways[i].b1.p;
            sB[0] = 0.0f; sB[1] = 1.0f;
            yB[0] = yB[1] = yMean;
        } else {
            for (k = 0; k < nB; k++) yB[k] = tilesRoomY(h, rb, gridded[rb], &B[k], k + 1 < nB ? &B[k + 1] : &B[k - 1]);
        }
        while (ia < nA - 1 || ib < nB - 1) {
            int rc;
            if (ib == nB - 1 || (ia < nA - 1 && sA[ia + 1] <= sB[ib + 1])) {
                rc = tilesPush(t, &A[ia], &A[ia + 1], &B[ib], yA[ia], yA[ia + 1], yB[ib], ra, kind, ways[i].opening);
                ia++;
            } else {
                rc = tilesPush(t, &A[ia], &B[ib + 1], &B[ib], yA[ia], yB[ib + 1], yB[ib], ra, kind, ways[i].opening);
                ib++;
            }
            if (rc < 0) { gevrHouseTilesFree(t); return -1; }
        }
    }

    /* links: an edge a -> b meets the one triangle with b -> a, at the same heights (a stair's
     * open side over the floor below meets nothing) */
    for (i = 0; i < t->count; i++) {
        for (j = 0; j < 3; j++) {
            const float *a = t->tris[i].p[j], *b = t->tris[i].p[(j + 1) % 3];
            int k, m;
            if (t->tris[i].link[j] >= 0) continue;
            for (k = i + 1; k < t->count && t->tris[i].link[j] < 0; k++) {
                for (m = 0; m < 3; m++) {
                    const float *c = t->tris[k].p[m], *d = t->tris[k].p[(m + 1) % 3];
                    if (t->tris[k].link[m] < 0 && c[0] == b[0] && c[2] == b[2] && d[0] == a[0] && d[2] == a[2]
                        && fabsf(c[1] - b[1]) <= TILES_LINK_Y && fabsf(d[1] - a[1]) <= TILES_LINK_Y) {
                        t->tris[i].link[j] = k;
                        t->tris[k].link[m] = i;
                        break;
                    }
                }
            }
        }
    }
    return 0;
}

int gevrHouseTilesCrossLink(GevrHouseTiles *floors, int floorCount)
{
    int f, g, i, j, k, m, joins = 0;
    for (f = 0; f < floorCount; f++)
        for (i = 0; i < floors[f].count; i++)
            for (j = 0; j < 3; j++) {
                GevrHouseTri *ti = &floors[f].tris[i];
                const float *a = ti->p[j], *b = ti->p[(j + 1) % 3];
                if (ti->link[j] >= 0 || ti->xfloor[j] >= 0) continue;
                for (g = f + 1; g < floorCount && ti->xfloor[j] < 0; g++)
                    for (k = 0; k < floors[g].count && ti->xfloor[j] < 0; k++) {
                        GevrHouseTri *tk = &floors[g].tris[k];
                        for (m = 0; m < 3; m++) {
                            const float *c = tk->p[m], *d = tk->p[(m + 1) % 3];
                            if (tk->link[m] >= 0 || tk->xfloor[m] >= 0) continue;
                            if (c[0] == b[0] && c[2] == b[2] && d[0] == a[0] && d[2] == a[2]
                                && fabsf(c[1] - b[1]) <= TILES_XLINK_Y && fabsf(d[1] - a[1]) <= TILES_XLINK_Y) {
                                ti->xfloor[j] = g; ti->xlink[j] = k;
                                tk->xfloor[m] = f; tk->xlink[m] = i;
                                joins++;
                                break;
                            }
                        }
                    }
            }
    return joins;
}

float gevrHouseTileY(const GevrHouseTiles *t, int tri, float x, float z)
{
    const float (*p)[3];
    float den, u, v;
    if (tri < 0 || tri >= t->count) return 0.0f;
    p = t->tris[tri].p;
    den = (p[1][0] - p[0][0]) * (p[2][2] - p[0][2]) - (p[2][0] - p[0][0]) * (p[1][2] - p[0][2]);
    if (fabsf(den) < 1e-12f) return p[0][1];
    u = ((x - p[0][0]) * (p[2][2] - p[0][2]) - (p[2][0] - p[0][0]) * (z - p[0][2])) / den;
    v = ((p[1][0] - p[0][0]) * (z - p[0][2]) - (x - p[0][0]) * (p[1][2] - p[0][2])) / den;
    return p[0][1] + u * (p[1][1] - p[0][1]) + v * (p[2][1] - p[0][1]);
}

int gevrHouseTileAt(const GevrHouseTiles *t, float x, float z)
{
    int i;
    for (i = 0; i < t->count; i++) {
        const float (*p)[3] = t->tris[i].p;
        const float c0 = (p[1][0] - p[0][0]) * (z - p[0][2]) - (p[1][2] - p[0][2]) * (x - p[0][0]);
        const float c1 = (p[2][0] - p[1][0]) * (z - p[1][2]) - (p[2][2] - p[1][2]) * (x - p[1][0]);
        const float c2 = (p[0][0] - p[2][0]) * (z - p[2][2]) - (p[0][2] - p[2][2]) * (x - p[2][0]);
        if (c0 >= 0.0f && c1 >= 0.0f && c2 >= 0.0f) return i;
    }
    return -1;
}

static int tilesHas(const GevrHouseTri *t, float x, float z, float eps)
{
    int j;
    for (j = 0; j < 3; j++) {
        const float *a = t->p[j], *b = t->p[(j + 1) % 3];
        if ((b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]) < -eps) return 0;
    }
    return 1;
}

int gevrHouseTilesWalk(const GevrHouseTiles *t, int from, float ax, float az, float bx, float bz)
{
    const float dx = bx - ax, dz = bz - az;
    int cur = from, prev = -1, steps;
    if (from < 0 || from >= t->count) return -1;
    for (steps = 0; steps < t->count + 8; steps++) {
        const GevrHouseTri *tri = &t->tris[cur];
        int j, next = -2;
        float bestT = -1.0f;
        if (tilesHas(tri, bx, bz, 1e-6f)) return cur;
        /* the edge the line leaves through: b outside it, the line crossing it furthest on */
        for (j = 0; j < 3; j++) {
            const float *p = tri->p[j], *q = tri->p[(j + 1) % 3];
            const float ex = q[0] - p[0], ez = q[2] - p[2];
            const float den = dx * ez - dz * ex;
            float tt, s;
            if (ex * (bz - p[2]) - ez * (bx - p[0]) >= 0.0f) continue;   /* b inside this edge */
            if (tri->link[j] >= 0 && tri->link[j] == prev) continue;
            if (fabsf(den) < 1e-12f) continue;
            tt = ((p[0] - ax) * ez - (p[2] - az) * ex) / den;            /* along a -> b */
            s = ((p[0] - ax) * dz - (p[2] - az) * dx) / den;             /* along the edge */
            if (s < -1e-4f || s > 1.0f + 1e-4f) continue;
            if (tt > bestT || (tt == bestT && tri->link[j] >= 0)) { bestT = tt; next = tri->link[j]; }
        }
        if (next == -2 || next < 0) return -1;
        prev = cur;
        cur = next;
    }
    return -1;
}

int gevrHouseTilesWalkFloors(const GevrHouseTiles *floors, int floorCount, int *floor, int from,
                             float ax, float az, float bx, float bz)
{
    const float dx = bx - ax, dz = bz - az;
    int f = *floor, cur = from, prevF = -1, prev = -1, steps, total = 0;
    for (steps = 0; steps < floorCount; steps++) total += floors[steps].count;
    if (f < 0 || f >= floorCount || from < 0 || from >= floors[f].count) return -1;
    for (steps = 0; steps < total + 8; steps++) {
        const GevrHouseTri *tri = &floors[f].tris[cur];
        int j, next = -2, nextF = f;
        float bestT = -1.0f;
        if (tilesHas(tri, bx, bz, 1e-6f)) { *floor = f; return cur; }
        for (j = 0; j < 3; j++) {
            const float *p = tri->p[j], *q = tri->p[(j + 1) % 3];
            const float ex = q[0] - p[0], ez = q[2] - p[2];
            const float den = dx * ez - dz * ex;
            const int nf = tri->link[j] >= 0 ? f : tri->xfloor[j], nt = tri->link[j] >= 0 ? tri->link[j] : tri->xlink[j];
            float tt, s;
            if (ex * (bz - p[2]) - ez * (bx - p[0]) >= 0.0f) continue;
            if (nt >= 0 && nt == prev && nf == prevF) continue;
            if (fabsf(den) < 1e-12f) continue;
            tt = ((p[0] - ax) * ez - (p[2] - az) * ex) / den;
            s = ((p[0] - ax) * dz - (p[2] - az) * dx) / den;
            if (s < -1e-4f || s > 1.0f + 1e-4f) continue;
            if (tt > bestT || (tt == bestT && nt >= 0)) { bestT = tt; next = nt; nextF = nf; }
        }
        if (next < 0 || nextF < 0 || nextF >= floorCount) return -1;
        prev = cur;
        prevF = f;
        cur = next;
        f = nextF;
    }
    return -1;
}

int gevrHouseTilesReach(const GevrHouseTiles *t, int from, unsigned char *seen)
{
    int *stack, top = 0, count = 0, i;
    unsigned char *s = seen;
    if (from < 0 || from >= t->count) return 0;
    stack = (int *)malloc(sizeof(int) * (size_t)t->count);
    if (!s) s = (unsigned char *)calloc((size_t)t->count, 1);
    else memset(s, 0, (size_t)t->count);
    if (!stack || !s) { free(stack); if (s != seen) free(s); return -1; }
    s[from] = 1;
    stack[top++] = from;
    while (top) {
        const int c = stack[--top];
        count++;
        for (i = 0; i < 3; i++) {
            const int n = t->tris[c].link[i];
            if (n >= 0 && !s[n]) { s[n] = 1; stack[top++] = n; }
        }
    }
    free(stack);
    if (s != seen) free(s);
    return count;
}
