/*
 * The scanned home's floor as linked triangles: see port/include/gevr_house_tiles.h.
 */
#include "gevr_house_tiles.h"
#include "gevr_house_nav.h"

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
 * they make a real triangle) */
static int tilesEarClip(GevrHouseTiles *t, const TilesPt *pts, int n, float y, int room)
{
    int idx[TILES_MAXV];
    int i, guard = 0;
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
        if (tilesPush(t, &pts[idx[(best + n - 1) % n]], &pts[idx[best]], &pts[idx[(best + 1) % n]], y, y, y,
                      room, GEVR_TRI_ROOM, -1) < 0) return -1;
        memmove(&idx[best], &idx[best + 1], sizeof(int) * (size_t)(n - best - 1));
        n--;
    }
    if (n == 3 && tilesPush(t, &pts[idx[0]], &pts[idx[1]], &pts[idx[2]], y, y, y, room, GEVR_TRI_ROOM, -1) < 0) return -1;
    return 0;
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

int gevrHouseTilesBuild(GevrHouseTiles *t, const GevrHouse *h, float floorY)
{
    static TilesInsert ins[2 * GEVR_HOUSE_MAX_OPENINGS];
    struct { TilesPt a0, a1, b0, b1; float ya, yb; int roomA, opening, stub; } ways[GEVR_HOUSE_MAX_OPENINGS];
    int nIns = 0, nWays = 0, r, i, j, any = 0;
    memset(t, 0, sizeof(*t));

    /* the doorways: each pair once, each stub; their ends put into the rooms' outlines */
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        float q[4][2];
        int other = -1, kind, ra, rb;
        TilesInsert a0, a1, b0, b1;
        if (o->room < 0 || fabsf(h->rooms[o->room].floorY - floorY) >= TILES_SAME_FLOOR) continue;
        kind = gevrHouseDoorway(h, i, floorY, q, &other);
        if (kind == 0 || (kind == 1 && other < i)) continue;
        ra = o->room;
        if (!tilesSnap(h, ra, o->x0, o->z0, &a0) || !tilesSnap(h, ra, o->x1, o->z1, &a1) || a0.edge != a1.edge
            || fabsf(a0.t - a1.t) < 0.02f) continue;   /* a frame not on its room's outline */
        if (kind == 1) {
            const GevrHouseOpening *p = &h->openings[other];
            rb = p->room;
            if (rb < 0) continue;
            /* q[2] is the partner of q[1], q[3] of q[0] */
            if (!tilesSnap(h, rb, q[3][0], q[3][1], &b0) || !tilesSnap(h, rb, q[2][0], q[2][1], &b1)
                || b0.edge != b1.edge || fabsf(b0.t - b1.t) < 0.02f) continue;
            (void)p;
        }
        /* no overlap with a doorway already in that edge */
        {
            int clash = 0;
            const float lo = a0.t < a1.t ? a0.t : a1.t, hi = a0.t < a1.t ? a1.t : a0.t;
            for (j = 0; j < nIns && !clash; j++)
                if (ins[j].room == ra && ins[j].edge == a0.edge && ins[j].t > lo - 0.01f && ins[j].t < hi + 0.01f) clash = 1;
            if (clash) continue;
        }
        if (nIns + 4 > 2 * GEVR_HOUSE_MAX_OPENINGS) break;
        ins[nIns++] = a0;
        ins[nIns++] = a1;
        ways[nWays].a0 = a0.p;
        ways[nWays].a1 = a1.p;
        ways[nWays].ya = h->rooms[ra].floorY;
        ways[nWays].roomA = ra;
        ways[nWays].opening = i;
        if (kind == 1) {
            ins[nIns++] = b0;
            ins[nIns++] = b1;
            ways[nWays].b0 = b0.p;
            ways[nWays].b1 = b1.p;
            ways[nWays].yb = h->rooms[b0.room].floorY;
            ways[nWays].stub = 0;
        } else {
            /* out of the room: the far side of the stub, square off the snapped frame */
            const float ex = a1.p.x - a0.p.x, ez = a1.p.z - a0.p.z, len = sqrtf(ex * ex + ez * ez);
            float nx = -ez / len, nz = ex / len;
            const float mx = 0.5f * (a0.p.x + a1.p.x), mz = 0.5f * (a0.p.z + a1.p.z);
            if (gevrHousePointInRoom(h, ra, mx + nx * 0.05f, mz + nz * 0.05f)) { nx = -nx; nz = -nz; }
            ways[nWays].b0.x = a0.p.x + nx * 0.6f; ways[nWays].b0.z = a0.p.z + nz * 0.6f;
            ways[nWays].b1.x = a1.p.x + nx * 0.6f; ways[nWays].b1.z = a1.p.z + nz * 0.6f;
            ways[nWays].yb = ways[nWays].ya;
            ways[nWays].stub = 1;
        }
        nWays++;
    }

    /* each room: its outline, counter-clockwise, triangulated; then the doorways' ends are
     * put in by splitting the triangle whose edge each lies on (ear clipping drops points
     * on a straight edge) */
    for (r = 0; r < h->roomCount; r++) {
        const GevrHouseRoom *rm = &h->rooms[r];
        TilesPt pts[TILES_MAXV];
        int n = 0, e;
        float area = 0.0f;
        if (rm->polyCount < 3 || fabsf(rm->floorY - floorY) >= TILES_SAME_FLOOR) continue;
        any = 1;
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
        if (tilesSplitAt(t, ins[i].room, &ins[i].p) < 0) { gevrHouseTilesFree(t); return -1; }
    }

    /* the doorways and stubs: two triangles each */
    for (i = 0; i < nWays; i++) {
        const int kind = ways[i].stub ? GEVR_TRI_STUB : GEVR_TRI_DOORWAY;
        if (tilesPush(t, &ways[i].a0, &ways[i].a1, &ways[i].b1, ways[i].ya, ways[i].ya, ways[i].yb,
                      ways[i].roomA, kind, ways[i].opening) < 0
            || tilesPush(t, &ways[i].a0, &ways[i].b1, &ways[i].b0, ways[i].ya, ways[i].yb, ways[i].yb,
                         ways[i].roomA, kind, ways[i].opening) < 0) { gevrHouseTilesFree(t); return -1; }
    }

    /* links: an edge a -> b meets the one triangle with b -> a */
    for (i = 0; i < t->count; i++) {
        for (j = 0; j < 3; j++) {
            const float *a = t->tris[i].p[j], *b = t->tris[i].p[(j + 1) % 3];
            int k, m;
            if (t->tris[i].link[j] >= 0) continue;
            for (k = i + 1; k < t->count && t->tris[i].link[j] < 0; k++) {
                for (m = 0; m < 3; m++) {
                    const float *c = t->tris[k].p[m], *d = t->tris[k].p[(m + 1) % 3];
                    if (t->tris[k].link[m] < 0 && c[0] == b[0] && c[2] == b[2] && d[0] == a[0] && d[2] == a[2]) {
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
