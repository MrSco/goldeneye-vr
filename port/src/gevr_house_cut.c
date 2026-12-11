/*
 * The house stands in the level, the level's floor cut under it: see
 * port/include/gevr_house_cut.h.
 */
#include "gevr_house_cut.h"
#include "gevr_house_breach.h"
#include "gevr_stage.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CUT_MAXV      64        /* a piece's points while it is made (a tile next to the cut takes many) */
#define CUT_TILE_MAXV 10        /* a written tile's (list_of_tilesizes) */
#define CUT_LIMIT     32000     /* stan units inside s16 */
#define CUT_FLAT_CM   40        /* the level's floor under the house within this of its ground (gevr_house_spot.c) */
#define CUT_HEAD_CM   50        /* over the house's highest ceiling */
#define CUT_DOOR_CM   60        /* a door out's way onto the level's floor, at least this wide */
#define CUT_PAD_BACK_M 0.15f    /* a joined door's entrance pad stands this far short of the stub's far edge */
#define CUT_SHADE     0x0FFF
#define CUT_ID_HOUSE  0x7F      /* gevr_house_stan.c STAN_ID_HOUSE */

/* what an edge (point k to k + 1) lies on */
enum { ON_EDGE = 0,    /* the source tile's edge orig[k] */
       ON_LINE = 1,    /* a grid line, inside the source tile */
       ON_CHORD = 2,   /* a split of a piece too big to write, inside the source tile */
       ON_HOUSE = 3 }; /* a house triangle's edge (its link set from the house's) */

typedef struct CutPt { int x, y, z; } CutPt;

typedef struct CutPoly {
    int n;
    CutPt p[CUT_MAXV];
    signed char on[CUT_MAXV];
    signed char orig[CUT_MAXV];
    int link[CUT_MAXV];      /* the poly across, -1 a wall */
    int src;                 /* the level tile it came from, -1 the house's */
    int house;               /* the house's triangle (over all floors), else -1 */
    uint32_t id;
    uint8_t room;
    uint16_t mid, tail;
    int keepTail;            /* the source's own points: its tail as it was */
} CutPoly;

typedef struct CutSrc {
    size_t at;
    int n;
    CutPt p[CUT_TILE_MAXV];
    int target[CUT_TILE_MAXV];   /* the level tile across each edge, -1 none */
    uint32_t id;
    uint8_t room;
    uint16_t mid, tail;
    int affected;                /* cut on the grid */
    int first, count;            /* its polys */
    int lo[2], hi[2];            /* x, z */
} CutSrc;

typedef struct CutGrid {
    int x0, z0, cell, nx, nz;
    uint8_t *blocked;
} CutGrid;

typedef struct CutList {
    CutPoly *p;
    int n, cap;
} CutList;

static uint16_t get16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }

static int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int64_t floorDiv64(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* a / b to the nearest, halves away from zero (b != 0) */
static int64_t roundDiv(int64_t a, int64_t b)
{
    if (b < 0) { a = -a; b = -b; }
    return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}

static int stanUnits(float metres, float k)
{
    float t = metres * k;
    t = floorf(t + 0.5f);
    return (int)t;
}

/* house metres -> stan units, as gevr_house_stan.c stanUnit rounds; a step a statement, so no
 * build fuses a multiply and an add and every machine rounds alike */
static int houseUnit(const GevrHouseStanPlace *pl, int axis, float metres)
{
    float u = gevrHousePlaceCm(pl) * metres;
    u = pl->origin[axis] + u;
    u = u * pl->levelScale;
    u = floorf(u + 0.5f);
    return (int)u;
}

static float houseMetres(const GevrHouseStanPlace *pl, int axis, int units)
{
    return ((float)units / pl->levelScale - pl->origin[axis]) / gevrHousePlaceCm(pl);
}

static int ptLess(CutPt a, CutPt b)
{
    if (a.x != b.x) return a.x < b.x;
    if (a.z != b.z) return a.z < b.z;
    return a.y < b.y;
}

static int ptSame(CutPt a, CutPt b) { return a.x == b.x && a.z == b.z && a.y == b.y; }

static int coord(CutPt p, int axis) { return axis == 0 ? p.x : p.z; }

/* where segment p-q (either way round: every tile on it gets the same point) has coordinate
 * axis (0 x, 2 z) == v, strictly between its ends */
static CutPt cutCross(CutPt p, CutPt q, int axis, int v)
{
    CutPt r;
    int64_t num, den;
    if (ptLess(q, p)) { const CutPt t = p; p = q; q = t; }
    num = (int64_t)v - coord(p, axis);
    den = (int64_t)coord(q, axis) - coord(p, axis);
    if (axis == 0) {
        r.x = v;
        r.z = p.z + (int)roundDiv(num * (q.z - p.z), den);
    } else {
        r.z = v;
        r.x = p.x + (int)roundDiv(num * (q.x - p.x), den);
    }
    r.y = p.y + (int)roundDiv(num * (q.y - p.y), den);
    return r;
}

/* the source tile's floor height over (x, z): the plane of its triple */
static int srcY(const CutSrc *s, int x, int z)
{
    const int a = (s->tail >> 8) & 0xF, b = (s->tail >> 4) & 0xF, c = s->tail & 0xF;
    const CutPt A = s->p[a < s->n ? a : 0], B = s->p[b < s->n ? b : 0], C = s->p[c < s->n ? c : 0];
    const int64_t ux = B.x - A.x, uy = B.y - A.y, uz = B.z - A.z;
    const int64_t vx = C.x - A.x, vy = C.y - A.y, vz = C.z - A.z;
    const int64_t nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    if (ny == 0) return A.y;
    return A.y - (int)roundDiv(nx * (x - A.x) + nz * (z - A.z), ny);
}

static int64_t polyArea2(const CutPt *p, int n)
{
    int64_t a = 0;
    int k;
    for (k = 0; k < n; k++) a += (int64_t)p[k].x * p[(k + 1) % n].z - (int64_t)p[(k + 1) % n].x * p[k].z;
    return a;
}

/* ---- the grid ---- */

static int gridCell(const CutGrid *g, int i, int j)
{
    return i >= 0 && j >= 0 && i < g->nx && j < g->nz && g->blocked[j * g->nx + i];
}

/* triangle t (plan) within `margin` of the rectangle [x0, x1] x [z0, z1]: the rectangle grown by
 * the margin and the triangle overlap (separating axes: the rectangle's, then the triangle's) */
static int triNearRect(const CutPt t[3], int x0, int z0, int x1, int z1, int margin)
{
    int lo[2] = { t[0].x, t[0].z }, hi[2] = { t[0].x, t[0].z }, k;
    const int64_t area = polyArea2(t, 3);
    x0 -= margin; z0 -= margin; x1 += margin; z1 += margin;
    for (k = 1; k < 3; k++) {
        if (t[k].x < lo[0]) lo[0] = t[k].x;
        if (t[k].x > hi[0]) hi[0] = t[k].x;
        if (t[k].z < lo[1]) lo[1] = t[k].z;
        if (t[k].z > hi[1]) hi[1] = t[k].z;
    }
    if (hi[0] < x0 || lo[0] > x1 || hi[1] < z0 || lo[1] > z1) return 0;
    if (area == 0) return 1;
    for (k = 0; k < 3; k++) {
        const CutPt a = t[k], b = t[(k + 1) % 3];
        const int cx[4] = { x0, x1, x1, x0 }, cz[4] = { z0, z0, z1, z1 };
        int c, out = 1;
        for (c = 0; c < 4 && out; c++) {
            const int64_t s = (int64_t)(b.x - a.x) * (cz[c] - a.z) - (int64_t)(b.z - a.z) * (cx[c] - a.x);
            if (area > 0 ? s >= 0 : s <= 0) out = 0;
        }
        if (out) return 0;
    }
    return 1;
}

static void gridBlockTri(CutGrid *g, const CutPt t[3], int margin)
{
    int lo[2] = { t[0].x, t[0].z }, hi[2] = { t[0].x, t[0].z }, k, i, j;
    for (k = 1; k < 3; k++) {
        if (t[k].x < lo[0]) lo[0] = t[k].x;
        if (t[k].x > hi[0]) hi[0] = t[k].x;
        if (t[k].z < lo[1]) lo[1] = t[k].z;
        if (t[k].z > hi[1]) hi[1] = t[k].z;
    }
    for (j = floorDiv(lo[1] - margin - g->z0, g->cell); j <= floorDiv(hi[1] + margin - g->z0, g->cell); j++)
        for (i = floorDiv(lo[0] - margin - g->x0, g->cell); i <= floorDiv(hi[0] + margin - g->x0, g->cell); i++) {
            const int x0 = g->x0 + i * g->cell, z0 = g->z0 + j * g->cell;
            if (i < 0 || j < 0 || i >= g->nx || j >= g->nz) continue;
            if (triNearRect(t, x0, z0, x0 + g->cell, z0 + g->cell, margin)) g->blocked[j * g->nx + i] = 1;
        }
}

/* ---- polygons ---- */

static CutPoly *listPush(CutList *l)
{
    if (l->n == l->cap) {
        const int cap = l->cap ? 2 * l->cap : 1024;
        CutPoly *more = (CutPoly *)realloc(l->p, sizeof(CutPoly) * (size_t)cap);
        if (!more) return NULL;
        l->p = more;
        l->cap = cap;
    }
    memset(&l->p[l->n], 0, sizeof(CutPoly));
    l->p[l->n].house = -1;
    return &l->p[l->n++];
}

/* the source tile's point where its edge (on, orig) has coordinate axis == v, or a grid corner */
static CutPt polyCross(const CutSrc *s, const CutPoly *in, int k, int axis, int v)
{
    const CutPt a = in->p[k], b = in->p[(k + 1) % in->n];
    CutPt r;
    if (in->on[k] == ON_EDGE) {
        const int e = in->orig[k];
        return cutCross(s->p[e], s->p[(e + 1) % s->n], axis, v);
    }
    /* along a grid line of the other axis: the corner, its height the tile's plane */
    if (axis == 0) { r.x = v; r.z = a.z == b.z ? a.z : cutCross(a, b, 0, v).z; }
    else           { r.z = v; r.x = a.x == b.x ? a.x : cutCross(a, b, 2, v).x; }
    r.y = srcY(s, r.x, r.z);
    return r;
}

/* past CUT_MAXV points, n stays CUT_MAXV + 1: too many (the caller refuses it) */
static void polyAdd(CutPoly *o, CutPt p, int on, int orig)
{
    if (o->n > CUT_MAXV) return;
    if (o->n > 0 && o->p[o->n - 1].x == p.x && o->p[o->n - 1].z == p.z) {
        /* the same point again: the edge out of it is the later one */
        o->on[o->n - 1] = (signed char)on;
        o->orig[o->n - 1] = (signed char)orig;
        return;
    }
    if (o->n >= CUT_MAXV) { o->n = CUT_MAXV + 1; return; }
    o->p[o->n] = p;
    o->on[o->n] = (signed char)on;
    o->orig[o->n] = (signed char)orig;
    o->n++;
}

/* in's part on one side of coordinate axis == v (side -1 below, +1 above), into out: its edges
 * keep what they lie on; the new one lies on the line */
static void polyHalf(const CutSrc *s, const CutPoly *in, int axis, int v, int side, CutPoly *out)
{
    int k;
    *out = *in;
    out->n = 0;
    for (k = 0; k < in->n; k++) {
        const CutPt a = in->p[k], b = in->p[(k + 1) % in->n];
        const int sa = (coord(a, axis) > v) - (coord(a, axis) < v), sb = (coord(b, axis) > v) - (coord(b, axis) < v);
        const int ina = sa * side >= 0, outb = sb * side < 0;
        /* a point on the line with the next one past it: along the line from it */
        if (ina) polyAdd(out, a, sa == 0 && outb ? ON_LINE : in->on[k], in->orig[k]);
        if (sa * sb < 0) polyAdd(out, polyCross(s, in, k, axis, v), ina ? ON_LINE : in->on[k], in->orig[k]);
    }
    if (out->n > 1 && out->n <= CUT_MAXV && out->p[0].x == out->p[out->n - 1].x && out->p[0].z == out->p[out->n - 1].z)
        out->n--;
}

/* the poly in list l at index at, cut on every grid line of the axis through it; the pieces at
 * the list's end (at replaced) */
static int polyCutAxis(const CutSrc *s, CutList *l, int at, const CutGrid *g, int axis)
{
    const int lines = axis == 0 ? g->nx : g->nz, base = axis == 0 ? g->x0 : g->z0;
    int i;
    for (i = 0; i <= lines; i++) {
        const int v = base + i * g->cell;
        int lo = INT32_MAX, hi = INT32_MIN, k;
        CutPoly a, b, *p;
        for (k = 0; k < l->p[at].n; k++) {
            const int c = coord(l->p[at].p[k], axis);
            if (c < lo) lo = c;
            if (c > hi) hi = c;
        }
        if (!(lo < v && v < hi)) continue;
        polyHalf(s, &l->p[at], axis, v, -1, &a);
        polyHalf(s, &l->p[at], axis, v, +1, &b);
        if (a.n > CUT_MAXV || b.n > CUT_MAXV) return -1;
        if (a.n >= 3) {
            l->p[at] = a;
            if (b.n >= 3) {
                if (!(p = listPush(l))) return -1;
                *p = b;
                at = l->n - 1;   /* go on cutting the upper part; the lower is past every later line */
            }
        } else if (b.n >= 3) {
            l->p[at] = b;
        }
    }
    return 0;
}

/* ---- the level's tiles ---- */

static int readSources(const uint8_t *data, const GevrStanInfo *info, CutSrc **out, int *count)
{
    CutSrc *s = (CutSrc *)calloc((size_t)(info->tiles > 0 ? info->tiles : 1), sizeof(CutSrc));
    size_t at = info->first;
    int n = 0, i, k;
    *out = s;
    *count = 0;
    if (!s) return -1;
    while (at + 8 <= info->end && n < info->tiles) {
        uint32_t word;
        int points;
        memcpy(&word, data + at, 4);
        if (word == 0) break;
        points = (get16(data + at + 6) >> 12) & 0xF;
        if (points > CUT_TILE_MAXV) return -1;
        s[n].at = at;
        s[n].n = points;
        s[n].id = ((uint32_t)get16(data + at) << 8) | data[at + 2];
        s[n].room = data[at + 3];
        s[n].mid = get16(data + at + 4);
        s[n].tail = get16(data + at + 6);
        s[n].lo[0] = s[n].lo[1] = INT32_MAX;
        s[n].hi[0] = s[n].hi[1] = INT32_MIN;
        for (k = 0; k < points; k++) {
            s[n].p[k].x = (int16_t)get16(data + at + 8 + 8 * k);
            s[n].p[k].y = (int16_t)get16(data + at + 8 + 8 * k + 2);
            s[n].p[k].z = (int16_t)get16(data + at + 8 + 8 * k + 4);
            s[n].target[k] = (int)get16(data + at + 8 + 8 * k + 6);   /* the link, made an index below */
            if (s[n].p[k].x < s[n].lo[0]) s[n].lo[0] = s[n].p[k].x;
            if (s[n].p[k].x > s[n].hi[0]) s[n].hi[0] = s[n].p[k].x;
            if (s[n].p[k].z < s[n].lo[1]) s[n].lo[1] = s[n].p[k].z;
            if (s[n].p[k].z > s[n].hi[1]) s[n].hi[1] = s[n].p[k].z;
        }
        at += 8 + 8 * (size_t)(points < 3 ? 3 : points);
        n++;
    }
    /* links: 8-byte steps from 128 bytes before the first tile -> the tile there */
    for (i = 0; i < n; i++)
        for (k = 0; k < s[i].n; k++) {
            const int l = s[i].target[k];
            size_t want;
            int lo = 0, hi = n - 1, found = -1;
            s[i].target[k] = -1;
            if (l == 0) continue;
            want = info->first - 0x80 + 8 * (size_t)l;
            while (lo <= hi) {
                const int m = (lo + hi) / 2;
                if (s[m].at == want) { found = m; break; }
                if (s[m].at < want) lo = m + 1; else hi = m - 1;
            }
            s[i].target[k] = found;
        }
    *count = n;
    return 0;
}

/* (x, z) in source tile s, its edges included */
/* source tile s and the rectangle overlap (more than a touch) */
static int srcInRect(const CutSrc *s, int x0, int z0, int x1, int z1)
{
    const int64_t area = polyArea2(s->p, s->n);
    int k;
    if (s->hi[0] <= x0 || s->lo[0] >= x1 || s->hi[1] <= z0 || s->lo[1] >= z1) return 0;
    if (area == 0) return 0;
    for (k = 0; k < s->n; k++) {
        const CutPt a = s->p[k], b = s->p[(k + 1) % s->n];
        const int cx[4] = { x0, x1, x1, x0 }, cz[4] = { z0, z0, z1, z1 };
        int c, out = 1;
        for (c = 0; c < 4 && out; c++) {
            const int64_t d = (int64_t)(b.x - a.x) * (cz[c] - a.z) - (int64_t)(b.z - a.z) * (cx[c] - a.x);
            if (area > 0 ? d > 0 : d < 0) out = 0;
        }
        if (out) return 0;
    }
    return 1;
}

/* the grid's crossings of segment p-q, strictly between its ends, in order from p */
static int edgeCrossings(const CutGrid *g, CutPt p, CutPt q, CutPt *out, int max)
{
    int n = 0, axis, i, a, b;
    for (axis = 0; axis <= 2; axis += 2) {
        const int lines = axis == 0 ? g->nx : g->nz, base = axis == 0 ? g->x0 : g->z0;
        const int lo = coord(p, axis) < coord(q, axis) ? coord(p, axis) : coord(q, axis);
        const int hi = coord(p, axis) < coord(q, axis) ? coord(q, axis) : coord(p, axis);
        for (i = 0; i <= lines; i++) {
            const int v = base + i * g->cell;
            if (lo < v && v < hi) {
                if (n >= max) return -1;
                out[n++] = cutCross(p, q, axis, v);
            }
        }
    }
    /* by distance along p -> q; the same point once, and never an end */
    for (a = 1; a < n; a++) {
        const CutPt t = out[a];
        const int64_t dt = (int64_t)(t.x - p.x) * (q.x - p.x) + (int64_t)(t.z - p.z) * (q.z - p.z);
        for (b = a - 1; b >= 0; b--) {
            const int64_t db = (int64_t)(out[b].x - p.x) * (q.x - p.x) + (int64_t)(out[b].z - p.z) * (q.z - p.z);
            if (db <= dt) break;
            out[b + 1] = out[b];
        }
        out[b + 1] = t;
    }
    for (a = 0, b = 0; a < n; a++) {
        if ((out[a].x == p.x && out[a].z == p.z) || (out[a].x == q.x && out[a].z == q.z)) continue;
        if (b > 0 && out[b - 1].x == out[a].x && out[b - 1].z == out[a].z) continue;
        out[b++] = out[a];
    }
    return b;
}

/* level tile src[i], not cut, beside a cut one: its points with the cut's put into the edges
 * they share, into grown. 1 some put in, 0 none, -1 more than a piece holds (CUT_MAXV: review
 * 2026-12-10, an edge that filled it let the next point be written past it) */
static int cutGrow(const CutSrc *src, int i, const CutGrid *g, CutPoly *grown)
{
    int k, any = 0;
    grown->n = 0;
    for (k = 0; k < src[i].n; k++) {
        CutPt xs[CUT_MAXV];
        int nx2 = 0, m;
        const int t = src[i].target[k];
        if (grown->n >= CUT_MAXV) return -1;
        grown->p[grown->n] = src[i].p[k];
        grown->on[grown->n] = ON_EDGE;
        grown->orig[grown->n] = (signed char)k;
        grown->n++;
        if (t >= 0 && src[t].affected) nx2 = edgeCrossings(g, src[i].p[k], src[i].p[(k + 1) % src[i].n], xs, CUT_MAXV);
        if (nx2 < 0) return -1;
        for (m = 0; m < nx2; m++) {
            if (grown->n >= CUT_MAXV) return -1;
            grown->p[grown->n] = xs[m];
            grown->on[grown->n] = ON_EDGE;
            grown->orig[grown->n] = (signed char)k;
            grown->n++;
            any = 1;
        }
    }
    return any;
}

/* ---- links ---- */

/* point (scaled by sc) inside poly p (its edges, from inside, by its winding) */
static int polyHasScaled(const CutPoly *p, int64_t px, int64_t pz, int64_t sc)
{
    const int64_t area = polyArea2(p->p, p->n);
    int k;
    if (p->n < 3 || area == 0) return 0;
    for (k = 0; k < p->n; k++) {
        const CutPt a = p->p[k], b = p->p[(k + 1) % p->n];
        const int64_t c = (int64_t)(b.x - a.x) * (pz - (int64_t)a.z * sc) - (int64_t)(b.z - a.z) * (px - (int64_t)a.x * sc);
        if (area > 0 ? c < 0 : c > 0) return 0;
    }
    return 1;
}

/* the poly among cands[0..n) just across edge k of poly from (not from itself), or -1 */
static int linkAcross(const CutList *l, int from, int k, const int *cands, int n)
{
    const CutPoly *p = &l->p[from];
    const CutPt a = p->p[k], b = p->p[(k + 1) % p->n];
    const int64_t area = polyArea2(p->p, p->n);
    const int64_t dx = b.x - a.x, dz = b.z - a.z, d = (dx < 0 ? -dx : dx) + (dz < 0 ? -dz : dz);
    /* a quarter, one, then four units across the edge's middle: mid - sign(area) (-dz, dx) e / d,
     * scaled by 8 d */
    static const int64_t step[3] = { 2, 8, 32 };
    int s, c;
    if (d == 0 || area == 0) return -1;
    for (s = 0; s < 3; s++) {
        const int64_t sg = area > 0 ? -1 : 1;
        const int64_t px = 4 * d * ((int64_t)a.x + b.x) + sg * step[s] * -dz;
        const int64_t pz = 4 * d * ((int64_t)a.z + b.z) + sg * step[s] * dx;
        for (c = 0; c < n; c++)
            if (cands[c] != from && polyHasScaled(&l->p[cands[c]], px, pz, 8 * d)) return cands[c];
    }
    return -1;
}

/* the triple of a written tile: the largest triangle of its points, in their order */
static uint16_t polyTail(const CutPoly *p)
{
    int a, b, c, best[3] = { 0, 1, 2 };
    int64_t most = -1;
    for (a = 0; a < p->n; a++)
        for (b = a + 1; b < p->n; b++)
            for (c = b + 1; c < p->n; c++) {
                const CutPt t[3] = { p->p[a], p->p[b], p->p[c] };
                int64_t s = polyArea2(t, 3);
                if (s < 0) s = -s;
                if (s > most) { most = s; best[0] = a; best[1] = b; best[2] = c; }
            }
    return (uint16_t)((p->n << 12) | (best[0] << 8) | (best[1] << 4) | best[2]);
}

/* ---- the doors that join the level ---- */

typedef struct CutDoorWork {
    int opening, floor;
    int tris[8], triCount;
    float b[2][3];          /* the stub's far points, house metres */
    CutPt a[2];             /* the door's frame ends (the stub's near points), stan units */
    CutPt s[2];             /* the side of the cell out it ends on, s[k] for b[k] */
    CutPt part[CUT_TILE_MAXV - 1];   /* that side from s[0] to s[1], cut where the level's pieces meet it */
    int partCount;
    int far, tri;           /* the house's tile with the stub's far edge (its poly), its triangle */
    int cell[2];            /* that cell (i, j) */
    int ok;
} CutDoorWork;

/* the pieces of level tile s, cut on the grid as the level's tiles are below, into l (emptied
 * first); -1 out of memory */
static int cutTileAlone(const CutSrc *s, const CutGrid *g, CutList *l)
{
    CutPoly *p;
    int at, k;
    l->n = 0;
    if (!(p = listPush(l))) return -1;
    p->n = s->n;
    for (k = 0; k < s->n; k++) {
        p->p[k] = s->p[k];
        p->on[k] = ON_EDGE;
        p->orig[k] = (signed char)k;
    }
    if (polyCutAxis(s, l, 0, g, 0) != 0) return -1;
    for (at = l->n - 1; at >= 0; at--)
        if (polyCutAxis(s, l, at, g, 2) != 0) return -1;
    return 0;
}

/* the cell a piece lies in, by its middle rounded down (as the cut drops the house's) */
static void pieceCell(const CutGrid *g, const CutPoly *q, int *ci, int *cj)
{
    int64_t sx = 0, sz = 0;
    int v;
    for (v = 0; v < q->n; v++) { sx += q->p[v].x; sz += q->p[v].z; }
    *ci = (int)floorDiv64(sx - (int64_t)g->x0 * q->n, (int64_t)g->cell * q->n);
    *cj = (int)floorDiv64(sz - (int64_t)g->z0 * q->n, (int64_t)g->cell * q->n);
}

static int partCmp(const void *a, const void *b)
{
    const CutPt *p = (const CutPt *)a, *q = (const CutPt *)b;
    return ptLess(*p, *q) ? -1 : ptLess(*q, *p) ? 1 : 0;
}

static int partHas(const CutDoorWork *w, CutPt p)
{
    int k;
    for (k = 0; k < w->partCount; k++)
        if (w->part[k].x == p.x && w->part[k].z == p.z) return 1;
    return 0;
}

/*
 * A door's side of the cell out, on the grid line axis (0 x, 2 z) == v from a to b of the other
 * axis: the level's floor along it at the ground, as the pieces in the cell out (ci, cj) have it
 * once the level's tiles are cut. Its points (the side's ends and where pieces meet along it)
 * into w->part, in order along the side; how long the floor along it is, or -1 (out of memory,
 * or too many points for one tile). Facility's floor is small triangles: no one tile has the
 * whole side, so the stub's far edge is cut where they meet, each part linked to its piece.
 */
static int sideParts(const CutSrc *src, int nsrc, const CutGrid *g, int axis, int v, int a, int b, int ci, int cj,
                     int ground, int flat, CutDoorWork *w)
{
    CutList l = { NULL, 0, 0 };
    CutPt pts[64];
    const int other = axis == 0 ? 2 : 0, lo = axis == 0 ? 0 : 1, olo = axis == 0 ? 1 : 0;
    int t, at, k, n = 0, len = 0, i, j;
    for (t = 0; t < nsrc; t++) {
        const CutSrc *s = &src[t];
        if (s->n < 3 || s->lo[lo] > v || s->hi[lo] < v || s->hi[olo] <= a || s->lo[olo] >= b) continue;
        if (cutTileAlone(s, g, &l) != 0) { free(l.p); return -1; }
        for (at = 0; at < l.n; at++) {
            const CutPoly *q = &l.p[at];
            int pi, pj;
            pieceCell(g, q, &pi, &pj);
            if (pi != ci || pj != cj) continue;
            for (k = 0; k < q->n; k++) {
                CutPt c0 = q->p[k], c1 = q->p[(k + 1) % q->n];
                if (coord(c0, axis) != v || coord(c1, axis) != v) continue;
                if (coord(c0, other) < a || coord(c1, other) < a || coord(c0, other) > b || coord(c1, other) > b) continue;
                if (abs((c0.y + c1.y) / 2 - ground) > flat) continue;
                if (n + 2 > (int)(sizeof(pts) / sizeof(pts[0]))) { free(l.p); return -1; }
                pts[n++] = c0;
                pts[n++] = c1;
                len += abs(coord(c1, other) - coord(c0, other));
            }
        }
    }
    free(l.p);
    /* the side's own ends, at the floor's height there when a piece ends there */
    for (i = 0; i < 2; i++) {
        CutPt e;
        int have = 0;
        e.y = ground;
        if (axis == 0) { e.x = v; e.z = i ? b : a; } else { e.z = v; e.x = i ? b : a; }
        for (j = 0; j < n; j++) have |= pts[j].x == e.x && pts[j].z == e.z;
        if (!have) {
            if (n >= (int)(sizeof(pts) / sizeof(pts[0]))) return -1;
            pts[n++] = e;
        }
    }
    /* in order along the side, each place once */
    qsort(pts, (size_t)n, sizeof(pts[0]), partCmp);
    for (i = 0, j = 0; i < n; i++)
        if (j == 0 || pts[j - 1].x != pts[i].x || pts[j - 1].z != pts[i].z) pts[j++] = pts[i];
    if (j > CUT_TILE_MAXV - 1) return -1;
    memcpy(w->part, pts, sizeof(pts[0]) * (size_t)j);
    w->partCount = j;
    return len;
}

static int houseTriIndex(const GevrHouseTiles *floors, int floor, int tri)
{
    int f, base = 0;
    for (f = 0; f < floor; f++) base += floors[f].count;
    return base + tri;
}

/* the stub's door out of the lowest floor: its triangles and far points */
static int doorStub(const GevrHouse *h, const GevrHouseTiles *floors, int floor, int opening, CutDoorWork *d)
{
    const GevrHouseTiles *t = &floors[floor];
    float mid[3], out[2], far = -1e30f;
    int i, v, nb = 0;
    memset(d, 0, sizeof(*d));
    d->opening = opening;
    d->floor = floor;
    gevrHouseOpeningFrame(h, opening, mid, out);
    for (i = 0; i < t->count; i++) {
        const GevrHouseTri *tri = &t->tris[i];
        if (tri->kind != GEVR_TRI_STUB || tri->opening != opening) continue;
        if (d->triCount < 8) d->tris[d->triCount++] = i;
        for (v = 0; v < 3; v++) {
            const float o = (tri->p[v][0] - mid[0]) * out[0] + (tri->p[v][2] - mid[2]) * out[1];
            if (o > far) far = o;
        }
    }
    if (d->triCount == 0 || far < 0.5f * GEVR_HOUSE_STUB_DEPTH) return 0;
    for (i = 0; i < d->triCount; i++) {
        const GevrHouseTri *tri = &t->tris[d->tris[i]];
        for (v = 0; v < 3; v++) {
            const float o = (tri->p[v][0] - mid[0]) * out[0] + (tri->p[v][2] - mid[2]) * out[1];
            int k, dup = 0;
            if (o < far - 0.05f) continue;
            for (k = 0; k < nb; k++) dup |= d->b[k][0] == tri->p[v][0] && d->b[k][2] == tri->p[v][2];
            if (dup) continue;
            if (nb == 2) return 0;
            memcpy(d->b[nb++], tri->p[v], sizeof(d->b[0]));
        }
    }
    return nb == 2;
}

static void cutFill(GevrHouseCut *cut, const CutGrid *g)
{
    cut->x0 = g->x0; cut->z0 = g->z0; cut->cell = g->cell; cut->nx = g->nx; cut->nz = g->nz;
}

void gevrHouseCutFree(GevrHouseCut *cut)
{
    free(cut->blocked);
    free(cut->cutIds);
    memset(cut, 0, sizeof(*cut));
}

int gevrHouseCutInside(const GevrHouseCut *cut, float levelScale, float x, float y, float z)
{
    float u[3];
    int i, j;
    if (!cut || !cut->done || !cut->blocked || cut->cell <= 0) return 0;
    u[0] = x * levelScale; u[1] = y * levelScale; u[2] = z * levelScale;
    if (u[1] < (float)cut->ground - CUT_FLAT_CM * levelScale || u[1] > (float)cut->top) return 0;
    i = (int)floorf((u[0] - (float)cut->x0) / (float)cut->cell);
    j = (int)floorf((u[2] - (float)cut->z0) / (float)cut->cell);
    return i >= 0 && j >= 0 && i < cut->nx && j < cut->nz && cut->blocked[j * cut->nx + i];
}

/* ---- the whole ---- */

typedef struct HouseOrder { int g, room, seq; } HouseOrder;

static int houseOrderCmp(const void *a, const void *b)
{
    const HouseOrder *x = (const HouseOrder *)a, *y = (const HouseOrder *)b;
    if (x->room != y->room) return x->room < y->room ? -1 : 1;
    return x->seq < y->seq ? -1 : (x->seq > y->seq);
}

static int idTaken(const uint32_t *ids, int n, uint32_t id)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2;
        if (ids[m] == id) return 1;
        if (ids[m] < id) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

static int idCmp(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

size_t gevrHouseCutBuild(uint8_t *data, size_t size, size_t capacity, const GevrHouse *h,
                         GevrHouseTiles *floors, int floorCount, const GevrHouseStanPlace *pl,
                         int ground, size_t *tileOffsets, GevrHouseCut *cut)
{
    GevrStanInfo info;
    CutSrc *src = NULL;
    CutGrid g;
    CutList l = { NULL, 0, 0 };
    CutPt *housePts = NULL;           /* [house triangle][3], stan units */
    int *houseFloor = NULL, *houseTri = NULL, *housePoly = NULL, *srcPolys = NULL;
    uint32_t *ids = NULL;
    HouseOrder *order = NULL;
    size_t *offsets = NULL;
    uint8_t *tiles = NULL;
    CutDoorWork doors[GEVR_HOUSE_CUT_DOORS];
    int nsrc = 0, houseCount = 0, f, i, k, j, nd = 0, flat, margin, lowFloor = 0, doorWidth;
    int lo[2] = { INT32_MAX, INT32_MAX }, hi[2] = { INT32_MIN, INT32_MIN };
    float lowY = 1e30f, topY = -1e30f;
    size_t total = 0, result = 0, tail;
    const float k1 = gevrHousePlaceCm(pl) * pl->levelScale;   /* stan units a house metre */

    memset(cut, 0, sizeof(*cut));
    memset(&g, 0, sizeof(g));
    if (gevrStanInfo(data, size, &info) != 0 || floorCount <= 0 || pl->levelScale <= 0.0f) return 0;
    flat = stanUnits((float)CUT_FLAT_CM / 100.0f, 100.0f * pl->levelScale);
    doorWidth = stanUnits((float)CUT_DOOR_CM / 100.0f, 100.0f * pl->levelScale);

    /* the house's triangles in stan units */
    for (f = 0; f < floorCount; f++) houseCount += floors[f].count;
    if (houseCount <= 0) return 0;
    housePts = (CutPt *)malloc(sizeof(CutPt) * 3 * (size_t)houseCount);
    houseFloor = (int *)malloc(sizeof(int) * (size_t)houseCount);
    houseTri = (int *)malloc(sizeof(int) * (size_t)houseCount);
    housePoly = (int *)malloc(sizeof(int) * (size_t)houseCount);
    if (!housePts || !houseFloor || !houseTri || !housePoly) goto done;
    for (f = 0, j = 0; f < floorCount; f++)
        for (i = 0; i < floors[f].count; i++, j++) {
            houseFloor[j] = f;
            houseTri[j] = i;
            for (k = 0; k < 3; k++) {
                const float *p = floors[f].tris[i].p[k];
                CutPt *q = &housePts[3 * j + k];
                q->x = houseUnit(pl, 0, p[0]);
                q->y = houseUnit(pl, 1, p[1]);
                q->z = houseUnit(pl, 2, p[2]);
                if (q->x < -CUT_LIMIT || q->x > CUT_LIMIT || q->z < -CUT_LIMIT || q->z > CUT_LIMIT
                    || q->y < -CUT_LIMIT || q->y > CUT_LIMIT) goto done;
                if (q->x < lo[0]) lo[0] = q->x;
                if (q->x > hi[0]) hi[0] = q->x;
                if (q->z < lo[1]) lo[1] = q->z;
                if (q->z > hi[1]) hi[1] = q->z;
                if (p[1] < lowY) { lowY = p[1]; lowFloor = f; }
                if (p[1] > topY) topY = p[1];
            }
        }
    for (i = 0; i < h->roomCount; i++)
        if (h->rooms[i].ceilY > topY) topY = h->rooms[i].ceilY;

    /* the grid: 1 m cells on whole multiples of the cell, the house's and one more round */
    g.cell = stanUnits((float)GEVR_HOUSE_CUT_CELL_CM / 100.0f, 100.0f * pl->levelScale);
    if (g.cell < 8) g.cell = 8;
    margin = stanUnits((float)GEVR_HOUSE_CUT_MARGIN_CM / 100.0f, 100.0f * pl->levelScale);
    g.x0 = (floorDiv(lo[0] - margin, g.cell) - 1) * g.cell;
    g.z0 = (floorDiv(lo[1] - margin, g.cell) - 1) * g.cell;
    g.nx = floorDiv(hi[0] + margin, g.cell) + 2 - g.x0 / g.cell;
    g.nz = floorDiv(hi[1] + margin, g.cell) + 2 - g.z0 / g.cell;
    if (g.nx <= 0 || g.nz <= 0 || (int64_t)g.nx * g.nz > 512 * 512) goto done;
    g.blocked = (uint8_t *)calloc((size_t)g.nx * (size_t)g.nz, 1);
    if (!g.blocked) goto done;
    cut->ground = ground;
    cut->top = ground + stanUnits(topY - lowY, k1) + stanUnits((float)CUT_HEAD_CM / 100.0f, 100.0f * pl->levelScale);

    /* the doors out of the lowest floor that may join the level: theirs aside, the house's cells */
    for (i = 0; i < h->openingCount && nd < GEVR_HOUSE_CUT_DOORS; i++)
        if (h->openings[i].kind == GEVR_HOUSE_DOOR && doorStub(h, floors, lowFloor, i, &doors[nd])) nd++;
    for (j = 0; j < houseCount; j++) {
        const GevrHouseTri *t = &floors[houseFloor[j]].tris[houseTri[j]];
        int skip = 0, d;
        for (d = 0; d < nd && !skip; d++)
            skip = t->kind == GEVR_TRI_STUB && t->opening == doors[d].opening && houseFloor[j] == doors[d].floor;
        if (!skip) gridBlockTri(&g, &housePts[3 * j], margin);
    }

    if (readSources(data, &info, &src, &nsrc) != 0) goto done;

    /* each door: out of its middle to the first cell that is not the house's; the side between
     * them is where the stub ends, on level floor at the ground */
    for (;;) {
        int changed = 0, d;
        for (d = 0; d < nd; d++) {
            CutDoorWork *w = &doors[d];
            float mid[3], out[2];
            int mx, mz, dx, dz, step, s, pi = -1, pj = -1, side = -1, sv = 0, sa = 0, sb = 0;
            if (w->ok < 0) continue;
            gevrHouseOpeningFrame(h, w->opening, mid, out);
            mx = houseUnit(pl, 0, mid[0]);
            mz = houseUnit(pl, 2, mid[2]);
            dx = (int)floorf(out[0] * 4096.0f + 0.5f);
            dz = (int)floorf(out[1] * 4096.0f + 0.5f);
            step = g.cell / 8 > 0 ? g.cell / 8 : 1;
            w->ok = 0;
            for (s = 0; s * step <= 4 * g.cell; s++) {
                const int qx = mx + (int)(((int64_t)dx * s * step) / 4096), qz = mz + (int)(((int64_t)dz * s * step) / 4096);
                const int ci = floorDiv(qx - g.x0, g.cell), cj = floorDiv(qz - g.z0, g.cell);
                if (ci < 0 || cj < 0 || ci >= g.nx || cj >= g.nz) break;
                if (gridCell(&g, ci, cj)) { pi = ci; pj = cj; continue; }
                if (pi < 0) continue;   /* not yet in the house's cells: the frame's edge */
                /* (pi, pj) the house's, (ci, cj) not: the side between them */
                if (ci != pi && cj == pj)                         { side = 0; sv = g.x0 + (ci > pi ? ci : pi) * g.cell; sa = g.z0 + cj * g.cell; }
                else if (cj != pj && ci == pi)                    { side = 2; sv = g.z0 + (cj > pj ? cj : pj) * g.cell; sa = g.x0 + ci * g.cell; }
                else if (gridCell(&g, pi, cj))                    { side = 0; sv = g.x0 + (ci > pi ? ci : pi) * g.cell; sa = g.z0 + cj * g.cell; }
                else if (gridCell(&g, ci, pj))                    { side = 2; sv = g.z0 + (cj > pj ? cj : pj) * g.cell; sa = g.x0 + ci * g.cell; }
                sb = sa + g.cell;
                w->cell[0] = ci;
                w->cell[1] = cj;
                break;
            }
            if (side < 0) { w->ok = -1; changed = 1; continue; }
            {
                CutPt e0, e1;
                int found, other;
                /* level floor along it at the ground, at least a door's way wide in all */
                const int len = sideParts(src, nsrc, &g, side, sv, sa, sb, w->cell[0], w->cell[1], ground, flat, w);
                found = len >= doorWidth;
                for (other = 0; other < d && found; other++)
                    if (doors[other].ok > 0 && doors[other].cell[0] == w->cell[0] && doors[other].cell[1] == w->cell[1]) found = 0;
                if (!found) { w->ok = -1; changed = 1; continue; }
                e0 = w->part[0];
                e1 = w->part[w->partCount - 1];
                /* b[0] to the side's end nearer it */
                {
                    const int bx = houseUnit(pl, 0, w->b[0][0]), bz = houseUnit(pl, 2, w->b[0][2]);
                    const int64_t d0 = (int64_t)(e0.x - bx) * (e0.x - bx) + (int64_t)(e0.z - bz) * (e0.z - bz);
                    const int64_t d1 = (int64_t)(e1.x - bx) * (e1.x - bx) + (int64_t)(e1.z - bz) * (e1.z - bz);
                    w->s[0] = d0 <= d1 ? e0 : e1;
                    w->s[1] = d0 <= d1 ? e1 : e0;
                    if (d0 > d1)   /* part[] from s[0] to s[1] */
                        for (k = 0; k < w->partCount / 2; k++) {
                            const CutPt sw = w->part[k];
                            w->part[k] = w->part[w->partCount - 1 - k];
                            w->part[w->partCount - 1 - k] = sw;
                        }
                }
                w->ok = 1;
            }
        }
        /* a door that joins nothing keeps its stub: the cells under it are the house's, and a
         * door whose cell out that takes is looked at again */
        for (d = 0; d < nd; d++) {
            if (doors[d].ok >= 0 || doors[d].ok == -2) continue;
            for (k = 0; k < doors[d].triCount; k++) {
                const int jj = houseTriIndex(floors, doors[d].floor, doors[d].tris[k]);
                gridBlockTri(&g, &housePts[3 * jj], margin);
            }
            doors[d].ok = -2;
            changed = 1;
        }
        for (d = 0; d < nd; d++)
            if (doors[d].ok > 0 && gridCell(&g, doors[d].cell[0], doors[d].cell[1])) { doors[d].ok = 0; changed = 1; }
        if (!changed) break;
    }

    /* each joining door's stub ends on its side: its far points moved there (stan units and
     * house metres) */
    for (i = 0; i < nd; i++) {
        CutDoorWork *w = &doors[i];
        if (w->ok <= 0) continue;
        for (k = 0; k < w->triCount; k++) {
            const int jj = houseTriIndex(floors, w->floor, w->tris[k]);
            GevrHouseTri *t = &floors[w->floor].tris[w->tris[k]];
            int v, b;
            for (v = 0; v < 3; v++)
                for (b = 0; b < 2; b++)
                    if (t->p[v][0] == w->b[b][0] && t->p[v][2] == w->b[b][2]) {
                        housePts[3 * jj + v] = w->s[b];
                        t->p[v][0] = houseMetres(pl, 0, w->s[b].x);
                        t->p[v][1] = houseMetres(pl, 1, w->s[b].y);
                        t->p[v][2] = houseMetres(pl, 2, w->s[b].z);
                    }
        }
    }

    /* the level's tiles: those in the band reaching the grid's box are cut on it */
    srcPolys = (int *)malloc(sizeof(int) * (size_t)(nsrc + 1));
    if (!srcPolys) goto done;
    {
        const int bx0 = g.x0, bz0 = g.z0, bx1 = g.x0 + g.nx * g.cell, bz1 = g.z0 + g.nz * g.cell;
        const int bandLo = ground - flat, bandHi = cut->top;
        for (i = 0; i < nsrc; i++) {
            int ylo = INT32_MAX, yhi = INT32_MIN;
            for (k = 0; k < src[i].n; k++) {
                if (src[i].p[k].y < ylo) ylo = src[i].p[k].y;
                if (src[i].p[k].y > yhi) yhi = src[i].p[k].y;
            }
            src[i].affected = src[i].n >= 3 && yhi >= bandLo && ylo <= bandHi && srcInRect(&src[i], bx0, bz0, bx1, bz1);
        }
    }
    for (i = 0; i < nsrc; i++) {
        CutPoly *p;
        const int first = l.n;
        src[i].first = first;
        if (!(p = listPush(&l))) goto done;
        p->src = i;
        p->n = src[i].n;
        for (k = 0; k < src[i].n; k++) {
            p->p[k] = src[i].p[k];
            p->on[k] = ON_EDGE;
            p->orig[k] = (signed char)k;
        }
        p->room = src[i].room;
        p->mid = src[i].mid;
        p->keepTail = 1;
        if (src[i].affected) {
            int at;
            cut->cutTiles++;
            p->keepTail = 0;
            if (polyCutAxis(&src[i], &l, first, &g, 0) != 0) goto done;
            for (at = l.n - 1; at >= first; at--)
                if (polyCutAxis(&src[i], &l, at, &g, 2) != 0) goto done;
            /* the pieces in the house's cells go (by their middle) */
            for (at = first, k = first; at < l.n; at++) {
                const CutPoly *q = &l.p[at];
                int64_t sx = 0, sz = 0;
                int v, ci, cj;
                for (v = 0; v < q->n; v++) { sx += q->p[v].x; sz += q->p[v].z; }
                /* its middle, rounded down: a piece lies in one cell */
                ci = (int)floorDiv64(sx - (int64_t)g.x0 * q->n, (int64_t)g.cell * q->n);
                cj = (int)floorDiv64(sz - (int64_t)g.z0 * q->n, (int64_t)g.cell * q->n);
                if (gridCell(&g, ci, cj)) continue;
                if (k != at) l.p[k] = l.p[at];
                k++;
            }
            l.n = k;
            cut->pieces += l.n - first;
        } else {
            /* next to a cut tile: the cut's points into the edges they share */
            CutPoly grown = *p;
            const int any = cutGrow(src, i, &g, &grown);
            if (any < 0) goto done;
            if (any) {
                /* the triple stays the tile's own points */
                int tri[3], c;
                for (c = 0; c < 3; c++) {
                    const int want = (src[i].tail >> (8 - 4 * c)) & 0xF;
                    int m;
                    tri[c] = 0;
                    for (m = 0; m < grown.n; m++)
                        if (ptSame(grown.p[m], src[i].p[want < src[i].n ? want : 0])) { tri[c] = m; break; }
                }
                grown.tail = (uint16_t)((tri[0] << 8) | (tri[1] << 4) | tri[2]);
                grown.keepTail = 2;
                *p = grown;
                cut->grown++;
            }
        }
        /* too many points to write: split off fans of ten */
        for (;;) {
            int at, done2 = 1;
            for (at = first; at < l.n; at++) {
                CutPoly *q = &l.p[at], *r;
                CutPoly rest;
                if (q->n <= CUT_TILE_MAXV) continue;
                rest = *q;
                rest.n = 0;
                rest.keepTail = 0;
                polyAdd(&rest, q->p[0], ON_CHORD, 0);
                for (k = CUT_TILE_MAXV - 1; k < q->n; k++) polyAdd(&rest, q->p[k], q->on[k], q->orig[k]);
                q->n = CUT_TILE_MAXV;
                q->on[CUT_TILE_MAXV - 1] = ON_CHORD;
                q->keepTail = 0;
                if (!(r = listPush(&l))) goto done;
                *r = rest;
                done2 = 0;
                break;
            }
            if (done2) break;
        }
        /* a tile wholly under the house: a point of it stays, so its name still finds a tile
         * (a pad's, gevrHouseCutPadTile) that nothing walks onto */
        if (l.n == first) {
            if (!(p = listPush(&l))) goto done;
            p->src = i;
            p->n = 3;
            p->p[0] = p->p[1] = p->p[2] = src[i].p[0];
            p->on[0] = p->on[1] = p->on[2] = ON_CHORD;
            p->room = src[i].room;
            p->mid = src[i].mid;
        }
        src[i].count = l.n - first;
    }
    cut->levelTiles = nsrc;

    /* the house's triangles after the level's, a run per room as gevrHouseStanAppend writes them */
    order = (HouseOrder *)malloc(sizeof(HouseOrder) * (size_t)houseCount);
    if (!order) goto done;
    for (j = 0; j < houseCount; j++) {
        order[j].g = j;
        order[j].room = gevrHouseStanRoom(pl, floors[houseFloor[j]].tris[houseTri[j]].room);
        order[j].seq = j;
    }
    qsort(order, (size_t)houseCount, sizeof(*order), houseOrderCmp);
    {
        const int houseFirst = l.n;
        for (j = 0; j < houseCount; j++) {
            const int gi = order[j].g;
            static const int pick[3] = { 0, 2, 1 };   /* gevr_house_stan.c: clockwise, edge k is the triangle's 2 - k */
            CutPoly *p = listPush(&l);
            if (!p) goto done;
            p->src = -1;
            p->house = gi;
            p->n = 3;
            for (k = 0; k < 3; k++) {
                p->p[k] = housePts[3 * gi + pick[k]];
                p->on[k] = ON_HOUSE;
                p->orig[k] = (signed char)(2 - k);
            }
            p->room = (uint8_t)order[j].room;
            p->mid = CUT_SHADE;
            p->id = ((uint32_t)CUT_ID_HOUSE << 16) | (uint32_t)j;
            housePoly[gi] = houseFirst + j;
        }
    }

    /* each joining door's stub tile with the far edge: that edge cut where the level's pieces
     * meet it (part[]), the new edges the house's far edge still (no house link) */
    for (i = 0; i < nd; i++) {
        CutDoorWork *w = &doors[i];
        w->far = -1;
        if (w->ok <= 0) continue;
        for (k = 0; k < w->triCount && w->far < 0; k++) {
            const int pi = housePoly[houseTriIndex(floors, w->floor, w->tris[k])];
            CutPoly *q = &l.p[pi];
            int kk;
            for (kk = 0; kk < 3; kk++) {
                const CutPt a = q->p[kk], b = q->p[(kk + 1) % 3];
                const int fwd = ptSame(a, w->s[0]) && ptSame(b, w->s[1]), back = ptSame(a, w->s[1]) && ptSame(b, w->s[0]);
                CutPoly r;
                int m, c;
                if (!fwd && !back) continue;
                r = *q;
                r.n = 0;
                for (m = 0; m <= kk; m++) { r.p[r.n] = q->p[m]; r.on[r.n] = q->on[m]; r.orig[r.n] = q->orig[m]; r.n++; }
                for (c = 1; c < w->partCount - 1; c++) {
                    r.p[r.n] = w->part[fwd ? c : w->partCount - 1 - c];
                    r.on[r.n] = q->on[kk];
                    r.orig[r.n] = q->orig[kk];
                    r.n++;
                }
                for (m = kk + 1; m < 3; m++) { r.p[r.n] = q->p[m]; r.on[r.n] = q->on[m]; r.orig[r.n] = q->orig[m]; r.n++; }
                *q = r;
                w->far = pi;
                w->tri = w->tris[k];
                break;
            }
        }
    }

    /* links */
    for (i = 0; i < nsrc; i++) srcPolys[i] = src[i].first;
    {
        int *cands = (int *)malloc(sizeof(int) * (size_t)l.n);
        if (!cands) goto done;
        for (i = 0; i < l.n; i++) {
            CutPoly *p = &l.p[i];
            for (k = 0; k < p->n; k++) {
                int t = -1, nc = 0, c;
                p->link[k] = -1;
                if (p->house >= 0) {
                    const GevrHouseTri *tri = &floors[houseFloor[p->house]].tris[houseTri[p->house]];
                    const int e = p->orig[k];
                    const int base = houseTriIndex(floors, houseFloor[p->house], 0);
                    if (tri->link[e] >= 0) p->link[k] = housePoly[base + tri->link[e]];
                    else if (tri->xfloor[e] >= 0 && tri->xfloor[e] < floorCount)
                        p->link[k] = housePoly[houseTriIndex(floors, tri->xfloor[e], tri->xlink[e])];
                    continue;
                }
                if (p->on[k] == ON_LINE || p->on[k] == ON_CHORD) t = p->src;
                else if (p->on[k] == ON_EDGE) t = src[p->src].target[(int)p->orig[k]];
                if (t < 0) continue;
                /* a tile written as it was: the one across, as the level had it */
                if (src[t].count == 1 && t != p->src && !src[t].affected) { p->link[k] = src[t].first; continue; }
                for (c = 0; c < src[t].count; c++) cands[nc++] = src[t].first + c;
                p->link[k] = linkAcross(&l, i, k, cands, nc);
            }
        }
        free(cands);
    }

    /* the doors: the level's piece with the stub's far edge, linked both ways */
    cut->doorsOut = nd;
    for (i = 0; i < nd; i++) {
        CutDoorWork *w = &doors[i];
        GevrHouseCutDoor *o;
        int p, found = -1, kk;
        if (w->ok <= 0 || cut->doorCount >= GEVR_HOUSE_CUT_DOORS) continue;
        o = &cut->doors[cut->doorCount++];
        o->opening = w->opening;
        o->floor = w->floor;
        o->tri = w->far >= 0 ? w->tri : w->tris[0];
        /* each part of the far edge to the level's piece with that edge the other way, both ways */
        for (k = 0; w->far >= 0 && k < l.p[w->far].n; k++) {
            const CutPoly *q = &l.p[w->far];
            const CutPt a = q->p[k], b = q->p[(k + 1) % q->n];
            if (!partHas(w, a) || !partHas(w, b)) continue;
            for (p = 0, kk = -1; p < l.n && kk < 0; p++) {
                const CutPoly *r = &l.p[p];
                int m;
                if (r->src < 0) continue;
                for (m = 0; m < r->n; m++) {
                    const CutPt c = r->p[m], e = r->p[(m + 1) % r->n];
                    if (c.x == b.x && c.z == b.z && e.x == a.x && e.z == a.z) { kk = m; break; }
                }
            }
            if (kk < 0) continue;
            p--;
            l.p[p].link[kk] = w->far;
            l.p[w->far].link[k] = p;
            if (found < 0) found = p;
        }
        memcpy(o->s0, (int16_t[3]){ (int16_t)w->s[0].x, (int16_t)w->s[0].y, (int16_t)w->s[0].z }, sizeof(o->s0));
        memcpy(o->s1, (int16_t[3]){ (int16_t)w->s[1].x, (int16_t)w->s[1].y, (int16_t)w->s[1].z }, sizeof(o->s1));
        /* the entrance pad: on the stub just short of its far edge, so a walk from it out to the
         * level's paths leaves by that edge at any angle (from the stub's middle, a walk to a
         * waypoint off to the side ran into the stub's side: Archives' door joined none) */
        {
            const float ex = 0.5f * (houseMetres(pl, 0, w->s[0].x) + houseMetres(pl, 0, w->s[1].x));
            const float ez = 0.5f * (houseMetres(pl, 2, w->s[0].z) + houseMetres(pl, 2, w->s[1].z));
            const float ey = 0.5f * (houseMetres(pl, 1, w->s[0].y) + houseMetres(pl, 1, w->s[1].y));
            float mid[3], out[2], dx, dz, len, back, t;
            gevrHouseOpeningFrame(h, w->opening, mid, out);
            dx = mid[0] - ex;
            dz = mid[2] - ez;
            len = sqrtf(dx * dx + dz * dz);
            back = 0.25f * len;
            if (back > CUT_PAD_BACK_M) back = CUT_PAD_BACK_M;
            t = len > 0.0f ? back / len : 0.0f;
            o->pad[0] = ex + t * dx;
            o->pad[1] = ey + t * (mid[1] - ey);
            o->pad[2] = ez + t * dz;
        }
        if (found < 0) continue;
        o->linked = 1;
        o->levelTile = (size_t)found;   /* an index until the offsets are known: the first piece joined */
    }

    /* names: a cut tile's first piece keeps the tile's, the others new ones */
    ids = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)(nsrc + 1));
    if (!ids) goto done;
    for (i = 0; i < nsrc; i++) ids[i] = src[i].id;
    qsort(ids, (size_t)nsrc, sizeof(uint32_t), idCmp);
    {
        uint32_t next = GEVR_HOUSE_CUT_PIECE_ID;
        for (i = 0; i < nsrc; i++)
            for (k = 0; k < src[i].count; k++) {
                CutPoly *p = &l.p[src[i].first + k];
                if (k == 0) { p->id = src[i].id; continue; }
                while (idTaken(ids, nsrc, next)) next++;
                p->id = next++;
            }
        if (next > GEVR_HOUSE_CUT_PIECE_ID + 0xFFFF) goto done;
    }

    /* where each goes, and that every link reaches */
    offsets = (size_t *)malloc(sizeof(size_t) * (size_t)(l.n + 1));
    if (!offsets) goto done;
    for (i = 0, total = 0; i < l.n; i++) {
        offsets[i] = info.first + total;
        total += 8 + 8 * (size_t)(l.p[i].n < 3 ? 3 : l.p[i].n);
    }
    tail = size - info.end;
    if (info.first + total + tail > capacity) goto done;
    if ((total + 0x80) / 8 > 0xFFFF) goto done;
    tiles = (uint8_t *)calloc(total ? total : 1, 1);
    if (!tiles) goto done;
    for (i = 0; i < l.n; i++) {
        const CutPoly *p = &l.p[i];
        uint8_t *d = tiles + (offsets[i] - info.first);
        uint16_t tl;
        if (p->src >= 0 && p->keepTail == 1) tl = src[p->src].tail;
        else if (p->keepTail == 2) tl = (uint16_t)((p->n << 12) | (p->tail & 0x0FFF));
        else tl = polyTail(p);
        put16(d + 0, (uint16_t)(p->id >> 8));
        d[2] = (uint8_t)(p->id & 0xFF);
        d[3] = p->room;
        put16(d + 4, p->mid);
        put16(d + 6, tl);
        for (k = 0; k < p->n; k++) {
            uint16_t lk = 0;
            if (p->link[k] >= 0) lk = (uint16_t)((offsets[p->link[k]] - info.first + 0x80) >> 3);
            put16(d + 8 + 8 * k + 0, (uint16_t)(int16_t)p->p[k].x);
            put16(d + 8 + 8 * k + 2, (uint16_t)(int16_t)p->p[k].y);
            put16(d + 8 + 8 * k + 4, (uint16_t)(int16_t)p->p[k].z);
            put16(d + 8 + 8 * k + 6, lk);
        }
    }
    memmove(data + info.first + total, data + info.end, tail);
    memcpy(data + info.first, tiles, total);
    if (tileOffsets)
        for (j = 0; j < houseCount; j++) tileOffsets[j] = offsets[housePoly[j]];
    for (i = 0; i < cut->doorCount; i++)
        if (cut->doors[i].linked) cut->doors[i].levelTile = offsets[cut->doors[i].levelTile];
    cut->cutIds = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)(cut->cutTiles + 1));
    if (cut->cutIds) {
        for (i = 0; i < nsrc; i++)
            if (src[i].affected) cut->cutIds[cut->cutIdCount++] = src[i].id;
        qsort(cut->cutIds, (size_t)cut->cutIdCount, sizeof(uint32_t), idCmp);
    }
    cut->blocked = g.blocked;
    g.blocked = NULL;
    cutFill(cut, &g);
    cut->done = 1;
    result = info.first + total + tail;

done:
    if (!cut->done) {
        cut->doorCount = 0;
        cutFill(cut, &g);
    }
    free(g.blocked);
    free(src); free(l.p); free(housePts); free(houseFloor); free(houseTri); free(housePoly);
    free(srcPolys); free(ids); free(order); free(offsets); free(tiles);
    return result;
}

int gevrHouseCutWasCut(const GevrHouseCut *cut, uint32_t id)
{
    return cut && cut->cutIds && idTaken(cut->cutIds, cut->cutIdCount, id);
}
