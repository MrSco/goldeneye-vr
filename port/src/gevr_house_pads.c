/*
 * Where guards stand and walk between in the scanned home: see port/include/gevr_house_pads.h.
 */
#include "gevr_house_pads.h"
#include "gevr_house_nav.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PADS_CELL     0.25f   /* the walkable grid's cell */
#define PADS_SPACING  1.20f   /* floor pads at least this far apart */
#define PADS_REACH    2.60f   /* the longest link */
#define PADS_BODY     0.12f   /* the side lines of a link: a guard's half width */
#define PADS_CLEAR    2       /* a floor pad is at least this many cells from a wall or furniture */
#define PADS_CHAIN_TRIES 4    /* a cut-off group's pads its way along the tiles starts from, in turn */
#define PADS_JOIN_ROUNDS 32   /* groups joined (or given up on) at most */
#define PADS_CHAIN_BODY  0.0f /* ...its links' side lines: the middle only (the flight's joined tiles can be a cell wide) */

void gevrHousePadsFree(GevrHousePads *p)
{
    free(p->pads);
    free(p->links);
    memset(p, 0, sizeof(*p));
}

int gevrHousePadsLinked(const GevrHousePads *p, int a, int b)
{
    int i;
    if (a < 0 || a >= p->count) return 0;
    for (i = 0; i < p->pads[a].count; i++) if (p->links[p->pads[a].first + i] == b) return 1;
    return 0;
}

static int padsPush(GevrHousePads *p, int *cap, const GevrHousePad *pad)
{
    if (p->count == *cap) {
        const int n = *cap ? *cap * 2 : 64;
        GevrHousePad *m = (GevrHousePad *)realloc(p->pads, sizeof(*m) * (size_t)n);
        if (!m) return -1;
        p->pads = m;
        *cap = n;
    }
    p->pads[p->count++] = *pad;
    return 0;
}

/* each walkable cell's distance in cells to a wall, furniture or the grid's edge */
static int *padsClearance(const GevrNavGrid *g)
{
    const int n = g->nx * g->nz;
    int *dist = (int *)malloc(sizeof(int) * (size_t)n), *queue = (int *)malloc(sizeof(int) * (size_t)n);
    int head = 0, tail = 0, c, k;
    static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
    if (!dist || !queue) { free(dist); free(queue); return NULL; }
    for (c = 0; c < n; c++) {
        const int ix = c % g->nx, iz = c / g->nx;
        dist[c] = -1;
        if (!gevrNavWalkable(g, c)) { dist[c] = 0; continue; }
        for (k = 0; k < 4; k++) {
            const int x = ix + dx[k], z = iz + dz[k];
            if (x < 0 || z < 0 || x >= g->nx || z >= g->nz || !gevrNavLinked(g, c, z * g->nx + x)) { dist[c] = 1; break; }
        }
        if (dist[c] == 1) queue[tail++] = c;
    }
    while (head < tail) {
        const int cur = queue[head++], ix = cur % g->nx, iz = cur / g->nx;
        for (k = 0; k < 4; k++) {
            const int x = ix + dx[k], z = iz + dz[k], m = z * g->nx + x;
            if (x < 0 || z < 0 || x >= g->nx || z >= g->nz || dist[m] >= 0) continue;
            if (!gevrNavLinked(g, cur, m)) continue;
            dist[m] = dist[cur] + 1;
            queue[tail++] = m;
        }
    }
    free(queue);
    return dist;
}

/* the grid lets a guard walk the line a -> b cell to cell */
static int padsGridLine(const GevrNavGrid *g, float ax, float az, float bx, float bz)
{
    const float len = sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
    const int steps = (int)(len / (g->cell * 0.3f)) + 1;
    int prev = gevrNavCellAt(g, ax, az), i;
    if (prev < 0 || !gevrNavWalkable(g, prev)) return 0;
    for (i = 1; i <= steps; i++) {
        const float t = (float)i / (float)steps;
        const int c = gevrNavCellAt(g, ax + t * (bx - ax), az + t * (bz - az));
        int px, pz, cx, cz;
        if (c == prev) continue;
        if (c < 0 || !gevrNavWalkable(g, c)) return 0;
        px = prev % g->nx; pz = prev / g->nx; cx = c % g->nx; cz = c / g->nx;
        if (abs(px - cx) + abs(pz - cz) == 1) {
            if (!gevrNavLinked(g, prev, c)) return 0;
        } else if (abs(px - cx) == 1 && abs(pz - cz) == 1) {
            const int n1 = pz * g->nx + cx, n2 = cz * g->nx + px;   /* round either corner */
            if (!(gevrNavLinked(g, prev, n1) && gevrNavLinked(g, n1, c))
                && !(gevrNavLinked(g, prev, n2) && gevrNavLinked(g, n2, c))) return 0;
        } else {
            return 0;
        }
        prev = c;
    }
    return 1;
}

/* (x, z) on triangle tri (its edges too) */
static int padsInTri(const GevrHouseTri *tri, float x, float z)
{
    int j;
    for (j = 0; j < 3; j++) {
        const float *p = tri->p[j], *q = tri->p[(j + 1) % 3];
        if ((q[0] - p[0]) * (z - p[2]) - (q[2] - p[2]) * (x - p[0]) < -1e-6f) return 0;
    }
    return 1;
}

/* The triangle under (x, z) a pad on triangle ref walks from: ref, else one of ref's room (or
 * doorway) where rooms scanned over each other overlap, else any (gevrHouseTileAt's). */
static int padsTileFrom(const GevrHouseTiles *t, int ref, float x, float z)
{
    int i, any = -1;
    if (ref < 0 || ref >= t->count) return gevrHouseTileAt(t, x, z);
    if (padsInTri(&t->tris[ref], x, z)) return ref;
    for (i = 0; i < t->count; i++) {
        const GevrHouseTri *c = &t->tris[i];
        if (!padsInTri(c, x, z)) continue;
        if (c->room == t->tris[ref].room && c->kind == t->tris[ref].kind && c->opening == t->tris[ref].opening) return i;
        if (any < 0) any = i;
    }
    return any;
}

/* the floor's triangles carry a guard's body along a -> b (a on triangle ref): the line and
 * one each side */
static int padsTileLine(const GevrHouseTiles *t, int ref, float ax, float az, float bx, float bz)
{
    const float dx = bx - ax, dz = bz - az, len = sqrtf(dx * dx + dz * dz);
    const float nx = len > 1e-4f ? -dz / len : 0.0f, nz = len > 1e-4f ? dx / len : 0.0f;
    int s;
    for (s = -1; s <= 1; s++) {
        const float ox = nx * PADS_BODY * (float)s, oz = nz * PADS_BODY * (float)s;
        const int from = padsTileFrom(t, ref, ax + ox, az + oz);
        if (from < 0 || gevrHouseTilesWalk(t, from, ax + ox, az + oz, bx + ox, bz + oz) < 0) return 0;
    }
    return 1;
}

typedef struct PadsEdges { int (*e)[2]; int count, cap; } PadsEdges;

static int padsEdge(PadsEdges *e, int a, int b)
{
    if (e->count == e->cap) {
        const int n = e->cap ? e->cap * 2 : 128;
        int (*m)[2] = (int (*)[2])realloc(e->e, sizeof(*m) * (size_t)n);
        if (!m) return -1;
        e->e = m;
        e->cap = n;
    }
    e->e[e->count][0] = a;
    e->e[e->count][1] = b;
    e->count++;
    return 0;
}

/* a guard walks a <-> b: in reach, clear on the grid, on the floor's triangles (strict:
 * with his body's width each side; else the line alone, for a squeeze past furniture) */
static int padsLinkable(const GevrNavGrid *g, const GevrHouseTiles *t, const GevrHousePad *a,
                        const GevrHousePad *b, int strict)
{
    const float dx = b->x - a->x, dz = b->z - a->z;
    if (dx * dx + dz * dz > PADS_REACH * PADS_REACH) return 0;
    if (!padsGridLine(g, a->x, a->z, b->x, b->z) || !padsGridLine(g, b->x, b->z, a->x, a->z)) return 0;
    if (strict) return padsTileLine(t, a->tri, a->x, a->z, b->x, b->z) && padsTileLine(t, b->tri, b->x, b->z, a->x, a->z);
    {
        const int fa = padsTileFrom(t, a->tri, a->x, a->z), fb = padsTileFrom(t, b->tri, b->x, b->z);
        return fa >= 0 && fb >= 0 && gevrHouseTilesWalk(t, fa, a->x, a->z, b->x, b->z) >= 0
            && gevrHouseTilesWalk(t, fb, b->x, b->z, a->x, a->z) >= 0;
    }
}

static int padsRoot(int *parent, int i)
{
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
}

/* Where the grid joins two groups of pads the links don't (a squeeze between furniture and
 * a wall, too tight for a pad of its own), pads go along the grid's shortest way between
 * them. */
static int padsRepair(GevrHousePads *p, int *cap, const GevrNavGrid *g, const GevrHouseTiles *t,
                      int start, PadsEdges *e)
{
    const int n = g->nx * g->nz;
    int *gridComp = (int *)malloc(sizeof(int) * (size_t)n), *queue = (int *)malloc(sizeof(int) * (size_t)n);
    int *from = (int *)malloc(sizeof(int) * (size_t)n), *padAt = (int *)malloc(sizeof(int) * (size_t)n);
    int *failed = NULL, nFailed = 0, rounds, c, rc = 0;
    static const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
    if (!gridComp || !queue || !from || !padAt) { rc = -1; goto done; }

    /* the grid's separate walks */
    for (c = 0; c < n; c++) gridComp[c] = -1;
    for (c = 0; c < n; c++) {
        int head = 0, tail = 0;
        if (gridComp[c] >= 0 || !gevrNavWalkable(g, c)) continue;
        gridComp[c] = c;
        queue[tail++] = c;
        while (head < tail) {
            const int cur = queue[head++], ix = cur % g->nx, iz = cur / g->nx;
            int k;
            for (k = 0; k < 4; k++) {
                const int x = ix + dx[k], z = iz + dz[k], m = z * g->nx + x;
                if (x < 0 || z < 0 || x >= g->nx || z >= g->nz || gridComp[m] >= 0 || !gevrNavLinked(g, cur, m)) continue;
                gridComp[m] = c;
                queue[tail++] = m;
            }
        }
    }

    for (rounds = 0; rounds < 256; rounds++) {
        const int np = p->count - start;
        int *parent = (int *)malloc(sizeof(int) * (size_t)(np + 1)), i, src = -1, dst = -1, head = 0, tail = 0, hit = -1;
        if (!parent) { rc = -1; goto done; }
        for (i = 0; i < np; i++) parent[i] = i;
        for (i = 0; i < e->count; i++) parent[padsRoot(parent, e->e[i][0])] = padsRoot(parent, e->e[i][1]);
        for (c = 0; c < n; c++) padAt[c] = -1;
        for (i = 0; i < np; i++) {
            const int cell = gevrNavCellAt(g, p->pads[start + i].x, p->pads[start + i].z);
            if (cell >= 0 && gridComp[cell] >= 0) padAt[cell] = i;
        }
        /* two pad groups on one grid walk, not given up on */
        for (i = 0; i < np && src < 0; i++) {
            const int ci = gevrNavCellAt(g, p->pads[start + i].x, p->pads[start + i].z);
            int j, f, skip;
            if (ci < 0 || gridComp[ci] < 0) continue;
            for (j = 0; j < np; j++) {
                const int cj = gevrNavCellAt(g, p->pads[start + j].x, p->pads[start + j].z);
                if (cj < 0 || gridComp[cj] != gridComp[ci] || padsRoot(parent, i) == padsRoot(parent, j)) continue;
                for (f = 0, skip = 0; f < nFailed; f++)
                    if (failed[f] == padsRoot(parent, i)) skip = 1;
                if (!skip) { src = padsRoot(parent, i); dst = j; }
                break;
            }
        }
        if (src < 0) { free(parent); break; }

        /* the grid's shortest way from any pad of src's group to a pad of another group */
        for (c = 0; c < n; c++) from[c] = -2;
        for (i = 0; i < np; i++) {
            const int cell = gevrNavCellAt(g, p->pads[start + i].x, p->pads[start + i].z);
            if (padsRoot(parent, i) != src || cell < 0 || from[cell] != -2) continue;
            from[cell] = -1;
            queue[tail++] = cell;
        }
        while (head < tail && hit < 0) {
            const int cur = queue[head++], ix = cur % g->nx, iz = cur / g->nx;
            int k;
            for (k = 0; k < 4 && hit < 0; k++) {
                const int x = ix + dx[k], z = iz + dz[k], m = z * g->nx + x;
                if (x < 0 || z < 0 || x >= g->nx || z >= g->nz || from[m] != -2 || !gevrNavLinked(g, cur, m)) continue;
                from[m] = cur;
                queue[tail++] = m;
                if (padAt[m] >= 0 && padsRoot(parent, padAt[m]) != src) hit = m;
            }
        }
        (void)dst;
        if (hit < 0) {
            int *f = (int *)realloc(failed, sizeof(int) * (size_t)(nFailed + 1));
            free(parent);
            if (!f) { rc = -1; goto done; }
            failed = f;
            failed[nFailed++] = src;
            continue;
        }
        {
            /* the way, source first */
            int len = 0, k, cur, prevPad, ok = 1;
            for (cur = hit; cur >= 0; cur = from[cur]) queue[len++] = cur;
            for (k = 0; k < len / 2; k++) { const int s = queue[k]; queue[k] = queue[len - 1 - k]; queue[len - 1 - k] = s; }
            prevPad = padAt[queue[0]];
            k = 0;
            while (ok) {
                const int target = padAt[hit];
                int m, best = -1, strict;
                if (padsLinkable(g, t, &p->pads[start + prevPad], &p->pads[start + target], 1)
                    || padsLinkable(g, t, &p->pads[start + prevPad], &p->pads[start + target], 0)) {
                    if (padsEdge(e, prevPad, target) < 0) { free(parent); rc = -1; goto done; }
                    break;
                }
                /* the furthest cell on the way a link reaches: a new pad there */
                for (strict = 1; strict >= 0 && best < 0; strict--)
                    for (m = len - 2; m > k && best < 0; m--) {
                        GevrHousePad pad;
                        memset(&pad, 0, sizeof(pad));
                        gevrNavCellCentre(g, queue[m], &pad.x, &pad.z);
                        pad.tri = gevrHouseTileAt(t, pad.x, pad.z);
                        if (pad.tri < 0) continue;
                        if (padsLinkable(g, t, &p->pads[start + prevPad], &pad, strict)) best = m;
                    }
                if (best < 0) { ok = 0; break; }
                {
                    GevrHousePad pad = p->pads[start + prevPad];
                    gevrNavCellCentre(g, queue[best], &pad.x, &pad.z);
                    pad.tri = gevrHouseTileAt(t, pad.x, pad.z);
                    pad.y = gevrHouseTileY(t, pad.tri, pad.x, pad.z);
                    pad.room = t->tris[pad.tri].room;
                    pad.kind = GEVR_PAD_FLOOR;
                    pad.opening = -1;
                    if (padsPush(p, cap, &pad) < 0 || padsEdge(e, prevPad, p->count - 1 - start) < 0) {
                        free(parent); rc = -1; goto done;
                    }
                    prevPad = p->count - 1 - start;
                    k = best;
                }
            }
            if (!ok) {
                int *f = (int *)realloc(failed, sizeof(int) * (size_t)(nFailed + 1));
                if (!f) { free(parent); rc = -1; goto done; }
                failed = f;
                failed[nFailed++] = src;
            }
        }
        free(parent);
    }
done:
    free(gridComp); free(queue); free(from); free(padAt); free(failed);
    return rc;
}

/* a door or entrance no link reaches (furniture in the way) leads nowhere: gone */
static int padsDropDeadDoors(GevrHousePads *p, int start, PadsEdges *e)
{
    const int np = p->count - start;
    int *degree = (int *)calloc((size_t)np + 1, sizeof(int)), *map = (int *)malloc(sizeof(int) * ((size_t)np + 1));
    int i, kept = 0;
    if (!degree || !map) { free(degree); free(map); return -1; }
    for (i = 0; i < e->count; i++) { degree[e->e[i][0]]++; degree[e->e[i][1]]++; }
    for (i = 0; i < np; i++) {
        if (p->pads[start + i].kind != GEVR_PAD_FLOOR && degree[i] == 0) { map[i] = -1; continue; }
        map[i] = kept;
        p->pads[start + kept++] = p->pads[start + i];
    }
    p->count = start + kept;
    for (i = 0; i < e->count; i++) {   /* a dead pad has no edges, so every edge keeps both ends */
        e->e[i][0] = map[e->e[i][0]];
        e->e[i][1] = map[e->e[i][1]];
    }
    free(degree);
    free(map);
    return 0;
}

/* all the floors' edges into each pad's list of links (each link at both ends) */
static int padsFlatten(GevrHousePads *p, const PadsEdges *e)
{
    int *links = (int *)realloc(p->links, sizeof(int) * (size_t)(2 * e->count + 1)), i, k;
    if (!links) return -1;
    p->links = links;
    p->linkCount = 0;
    for (i = 0; i < p->count; i++) {
        GevrHousePad *a = &p->pads[i];
        a->first = p->linkCount;
        a->count = 0;
        for (k = 0; k < e->count; k++) {
            int other = -1;
            if (e->e[k][0] == i) other = e->e[k][1];
            else if (e->e[k][1] == i) other = e->e[k][0];
            if (other >= 0 && !gevrHousePadsLinked(p, i, other)) { p->links[p->linkCount++] = other; a->count++; }
        }
    }
    return 0;
}

/* the floors' tiles carry a guard's body from pad a to pad b across a floor's join */
static int padsCrossLine(const GevrHouseTiles *floors, int floorCount, const GevrHousePad *a, const GevrHousePad *b,
                         float body)
{
    const float dx = b->x - a->x, dz = b->z - a->z, len = sqrtf(dx * dx + dz * dz);
    const float nx = len > 1e-4f ? -dz / len : 0.0f, nz = len > 1e-4f ? dx / len : 0.0f;
    int s;
    for (s = -1; s <= 1; s++) {
        const float ox = nx * body * (float)s, oz = nz * body * (float)s;
        int f = a->floor;
        const int from = padsTileFrom(&floors[f], a->tri, a->x + ox, a->z + oz);
        if (from < 0 || gevrHouseTilesWalkFloors(floors, floorCount, &f, from, a->x + ox, a->z + oz, b->x + ox, b->z + oz) < 0
            || f != b->floor) return 0;
    }
    return 1;
}

/* each pad's group: the pads the links in e join it to (a union-find's root) */
static void padsGroups(const GevrHousePads *p, const PadsEdges *e, int *group)
{
    int i;
    for (i = 0; i < p->count; i++) group[i] = i;
    for (i = 0; i < e->count; i++) group[padsRoot(group, e->e[i][0])] = padsRoot(group, e->e[i][1]);
    for (i = 0; i < p->count; i++) group[i] = padsRoot(group, i);
}

/* a pad (its floor's FLOOR kind) at the middle of triangle tri of floor f */
static GevrHousePad padsAtTri(const GevrHouseTiles *floors, int f, int tri)
{
    const GevrHouseTri *c = &floors[f].tris[tri];
    GevrHousePad pad;
    memset(&pad, 0, sizeof(pad));
    pad.x = (c->p[0][0] + c->p[1][0] + c->p[2][0]) / 3.0f;
    pad.z = (c->p[0][2] + c->p[1][2] + c->p[2][2]) / 3.0f;
    pad.y = gevrHouseTileY(&floors[f], tri, pad.x, pad.z);
    pad.floor = f;
    pad.tri = tri;
    pad.room = c->room;
    pad.kind = GEVR_PAD_FLOOR;
    pad.opening = -1;
    return pad;
}

/* Two groups of pads the links don't join, though the tiles do: a stair whose straight links
 * clip a corner where two of its cells are more than a step apart (owner 2026-12-08, the 14:24
 * scan), or one floor cut in pieces where no straight link fits (the basement in 7 parts the
 * same morning). A way along the tiles from pad `from` to the nearest pad of group `want` (the
 * fewest triangles, across the floors' joins, not through a doorway's stub), pads on it where
 * a straight link stops reaching (each link checked across the floors' tiles, its middle
 * line: the joined tiles of a flight can be a cell wide). 1 joined, 0 not, -1 out of memory.
 * Joined or not, the pads it put in on the way stay (linked to `from`'s group): the caller's
 * group[] grows for them (padsJoinTry). */
static int padsChain(GevrHousePads *p, int *cap, const GevrHouseTiles *floors, int floorCount, int from,
                     const int *group, int want, PadsEdges *all)
{
    int base[GEVR_HOUSE_MAX_ROOMS + 1], total = 0, f, i, head = 0, tail = 0, found = -1, target = -1, len = 0;
    int *parent, *queue, *padAt, *path, cur, ok = 0, k, last;
    for (f = 0; f < floorCount; f++) { base[f] = total; total += floors[f].count; }
    base[floorCount] = total;
    if (from < 0 || p->pads[from].tri < 0 || total == 0) return 0;
    parent = (int *)malloc(sizeof(int) * (size_t)total);
    queue = (int *)malloc(sizeof(int) * (size_t)total);
    padAt = (int *)malloc(sizeof(int) * (size_t)total);
    path = (int *)malloc(sizeof(int) * (size_t)total);
    if (!parent || !queue || !padAt || !path) { free(parent); free(queue); free(padAt); free(path); return -1; }
    for (i = 0; i < total; i++) { parent[i] = -2; padAt[i] = -1; }
    for (i = 0; i < p->count; i++) {
        const GevrHousePad *t = &p->pads[i];
        if (group[i] == want && t->floor >= 0 && t->floor < floorCount && t->tri >= 0 && t->tri < floors[t->floor].count
            && padAt[base[t->floor] + t->tri] < 0)
            padAt[base[t->floor] + t->tri] = i;
    }
    {
        const int s = base[p->pads[from].floor] + p->pads[from].tri;
        parent[s] = -1;
        queue[tail++] = s;
    }
    while (head < tail && found < 0) {
        const int g = queue[head++];
        int ff = 0, j;
        while (g >= base[ff + 1]) ff++;
        if (padAt[g] >= 0) { found = g; target = padAt[g]; break; }
        for (j = 0; j < 3; j++) {
            const GevrHouseTri *c = &floors[ff].tris[g - base[ff]];
            const int nf = c->link[j] >= 0 ? ff : c->xfloor[j], nt = c->link[j] >= 0 ? c->link[j] : c->xlink[j];
            int ng;
            if (nt < 0 || nf < 0 || nf >= floorCount || nt >= floors[nf].count) continue;
            if (floors[nf].tris[nt].kind != GEVR_TRI_ROOM) continue;   /* no way through a doorway's stub */
            ng = base[nf] + nt;
            if (parent[ng] != -2) continue;
            parent[ng] = g;
            queue[tail++] = ng;
        }
    }
    if (found >= 0) {
        for (i = found; i >= 0; i = parent[i]) path[len++] = i;   /* target .. start */
        /* string-pulled from the start: a pad where the straight link stops reaching */
        cur = from;
        last = -1;
        for (k = len - 2; k >= 0; k--) {
            int ff = 0, reach;
            GevrHousePad at;
            const int g = path[k];
            while (g >= base[ff + 1]) ff++;
            at = k == 0 ? p->pads[target] : padsAtTri(floors, ff, g - base[ff]);
            reach = padsCrossLine(floors, floorCount, &p->pads[cur], &at, PADS_CHAIN_BODY)
                    && padsCrossLine(floors, floorCount, &at, &p->pads[cur], PADS_CHAIN_BODY);
            if (reach && k > 0) { last = k; continue; }
            if (reach) {   /* the target in reach */
                if (padsEdge(all, cur, target) < 0) { ok = -1; break; }
                ok = 1;
                break;
            }
            if (last < 0) break;   /* not even the next triangle's middle */
            {
                int lf = 0;
                GevrHousePad mid;
                while (path[last] >= base[lf + 1]) lf++;
                mid = padsAtTri(floors, lf, path[last] - base[lf]);
                if (padsPush(p, cap, &mid) < 0 || padsEdge(all, cur, p->count - 1) < 0) { ok = -1; break; }
                cur = p->count - 1;
            }
            k = last;   /* again from the new pad: the loop's k-- takes the next triangle */
            last = -1;
        }
    }
    free(parent); free(queue); free(padAt); free(path);
    return ok;
}

/* Group g joined to group `main` along the tiles: padsChain from each of its n pads near[] in
 * turn until one joins. A chain puts pads in on its way even when it does not join; *group
 * (*groupN entries) grows for them, each in g (they are linked to it), before the next try reads
 * it and the next round's padsGroups writes it (review 2026-12-10: it grew only after a join, so
 * a failed chain's pads were read and written past its end). padsChain's result, -1 out of
 * memory. */
static int padsJoinTry(GevrHousePads *p, int *cap, const GevrHouseTiles *floors, int floorCount, const int *near,
                       int n, int **group, int *groupN, int g, int main, PadsEdges *all)
{
    int r = 0, tries, i;
    for (tries = 0; tries < n && r == 0; tries++) {
        r = padsChain(p, cap, floors, floorCount, near[tries], *group, main, all);
        if (r >= 0 && p->count > *groupN) {
            int *more = (int *)realloc(*group, sizeof(int) * (size_t)(p->count + 1));
            if (!more) return -1;
            *group = more;
            for (i = *groupN; i < p->count; i++) more[i] = g;
            *groupN = p->count;
        }
    }
    return r;
}

static int padsFloor(GevrHousePads *p, int *cap, const GevrHouse *h, const GevrHouseTiles *t,
                     float floorY, int floor, PadsEdges *all)
{
    GevrNavGrid g;
    int *clear, *order, n, i, j, c, start = p->count;
    if (gevrNavBuild(&g, h, floorY, PADS_CELL) != 0) return 0;   /* nothing walkable here */
    n = g.nx * g.nz;
    clear = padsClearance(&g);
    order = (int *)malloc(sizeof(int) * (size_t)n);
    if (!clear || !order) { free(clear); free(order); gevrNavFree(&g); return -1; }

    /* a pad in each doorway and entrance: the middle of its strip (two triangles, more where a
     * stair's grid cuts it), on one of its triangles */
    for (i = 0; i < t->count; i++) {
        const GevrHouseTri *tri = &t->tris[i];
        GevrHousePad pad;
        float sx = 0.0f, sz = 0.0f;
        int k, m, seen = 0, dup;
        if (tri->kind == GEVR_TRI_ROOM) continue;
        for (j = start; j < p->count && !seen; j++) seen = p->pads[j].opening == tri->opening;
        if (seen) continue;
        /* the strip's points, each once */
        {
            float pts[64][2];
            int np = 0;
            for (m = 0; m < t->count; m++) {
                if (t->tris[m].opening != tri->opening || t->tris[m].kind != tri->kind) continue;
                for (k = 0; k < 3; k++) {
                    int q;
                    for (q = 0, dup = 0; q < np; q++)
                        if (pts[q][0] == t->tris[m].p[k][0] && pts[q][1] == t->tris[m].p[k][2]) dup = 1;
                    if (!dup && np < 64) { pts[np][0] = t->tris[m].p[k][0]; pts[np][1] = t->tris[m].p[k][2]; np++; }
                }
            }
            for (k = 0; k < np; k++) { sx += pts[k][0]; sz += pts[k][1]; }
            sx /= (float)np;
            sz /= (float)np;
        }
        if (tri->kind == GEVR_TRI_STUB && tri->opening >= 0 && tri->opening < h->openingCount) {
            /* an entrance: at the stub's far end, out of the room past its door or breach, so a
             * guard comes in through the opening (gevr_house_tiles.c GEVR_HOUSE_STUB_DEPTH) */
            const GevrHouseOpening *o = &h->openings[tri->opening];
            const float ex = o->x1 - o->x0, ez = o->z1 - o->z0, len = sqrtf(ex * ex + ez * ez);
            if (len > 1e-4f) {
                const float mx = 0.5f * (o->x0 + o->x1), mz = 0.5f * (o->z0 + o->z1);
                const float out = GEVR_HOUSE_STUB_DEPTH - GEVR_HOUSE_STUB_PAD_IN;
                float nx = -ez / len, nz = ex / len;
                if (o->room >= 0 && gevrHousePointInRoom(h, o->room, mx + nx * 0.05f, mz + nz * 0.05f)) { nx = -nx; nz = -nz; }
                sx = mx + nx * out;
                sz = mz + nz * out;
            }
        }
        memset(&pad, 0, sizeof(pad));
        pad.tri = -1;
        for (m = 0; m < t->count && pad.tri < 0; m++)
            if (t->tris[m].opening == tri->opening && t->tris[m].kind == tri->kind && padsInTri(&t->tris[m], sx, sz)) pad.tri = m;
        if (pad.tri < 0) {
            /* a bent strip: its middle triangle's middle */
            pad.tri = i;
            sx = (tri->p[0][0] + tri->p[1][0] + tri->p[2][0]) / 3.0f;
            sz = (tri->p[0][2] + tri->p[1][2] + tri->p[2][2]) / 3.0f;
        }
        pad.x = sx; pad.z = sz;
        pad.y = gevrHouseTileY(t, pad.tri, sx, sz);
        /* a door blocked by furniture (at the door's own height: a landing's door is over the
         * floor below's things) */
        if (gevrNavFurnitureAt(h, fabsf(pad.y - floorY) < 0.5f ? floorY : pad.y, sx, sz, 0.0f) >= 0) continue;
        pad.floor = floor;
        pad.room = t->tris[pad.tri].room;
        pad.kind = tri->kind == GEVR_TRI_DOORWAY ? GEVR_PAD_DOOR : GEVR_PAD_ENTRANCE;
        pad.opening = tri->opening;
        if (padsPush(p, cap, &pad) < 0) { free(clear); free(order); gevrNavFree(&g); return -1; }
    }

    /* floor pads: the most open cells first, a stride from every pad so far */
    for (c = 0, j = 0; c < n; c++) if (clear[c] >= PADS_CLEAR) order[j++] = c;
    {
        const int m = j;
        int a, b;
        /* insertion by clearance, most first (stable: the grid's order breaks ties) */
        for (a = 1; a < m; a++) {
            const int v = order[a];
            for (b = a - 1; b >= 0 && clear[order[b]] < clear[v]; b--) order[b + 1] = order[b];
            order[b + 1] = v;
        }
        for (a = 0; a < m; a++) {
            GevrHousePad pad;
            float x, z;
            int near = 0;
            gevrNavCellCentre(&g, order[a], &x, &z);
            for (b = start; b < p->count && !near; b++) {
                const float ddx = p->pads[b].x - x, ddz = p->pads[b].z - z;
                near = ddx * ddx + ddz * ddz < PADS_SPACING * PADS_SPACING;
            }
            if (near) continue;
            memset(&pad, 0, sizeof(pad));
            pad.x = x; pad.z = z;
            pad.tri = gevrHouseTileAt(t, x, z);
            if (pad.tri < 0 || t->tris[pad.tri].kind != GEVR_TRI_ROOM) continue;
            pad.y = gevrHouseTileY(t, pad.tri, x, z);
            pad.floor = floor;
            pad.room = t->tris[pad.tri].room;
            pad.kind = GEVR_PAD_FLOOR;
            pad.opening = -1;
            if (padsPush(p, cap, &pad) < 0) { free(clear); free(order); gevrNavFree(&g); return -1; }
        }
    }
    /* a stair's ends, after the floor pads (those on the flight lead a guard up the treads:
     * laid first, these pushed them off and left a long link from beside the foot to the
     * top that a straight walk took on the floor under the upper room, test_house_stairs):
     * its foot, and both sides of its top: the cell the upper floor has
     * (gevrHouseStairLeaves: as high as its floor, under an upper room) on the upper floor, the
     * highest tread beside it on the lower one (of equal ones, the one most inside the stair,
     * not an edge cell half under the floor beside it). A narrow stair has no open cell for a
     * floor pad, and without a pad at each side of its top, no link crosses between the floors
     * (the owner's basement stair, 2026-12-07) */
    for (i = 0; i < h->stairCount; i++) {
        const GevrHouseStair *st = &h->stairs[i];
        const int lower = fabsf(st->lo - floorY) < 0.5f, upper = fabsf(st->hi - floorY) < 0.5f;
        const float cut = st->hi - GEVR_HOUSE_STAIR_STEP;
        int pick[2] = { -1, -1 }, top = -1, tread = -1, inside = -1, k, q;
        if (!lower && !upper) continue;
        for (k = 0; k < st->nx * st->nz; k++) {
            const int ki = k % st->nx, kj = k / st->nx;
            const int nb[4] = { ki > 0 ? k - 1 : -1, ki + 1 < st->nx ? k + 1 : -1, kj > 0 ? k - st->nx : -1,
                                kj + 1 < st->nz ? k + st->nx : -1 };
            const float y = st->y[k];
            int d, r, up = 0;
            if (y != y) continue;
            if (y < cut) {
                if (pick[1] < 0 || y < st->y[pick[1]]) pick[1] = k;   /* the foot */
                continue;
            }
            for (r = 0; r < h->roomCount && !up; r++)
                up = fabsf(h->rooms[r].floorY - st->hi) < 0.5f
                     && gevrHousePointInRoom(h, r, st->x0 + ((float)ki + 0.5f) * GEVR_HOUSE_STAIR_CELL,
                                             st->z0 + ((float)kj + 0.5f) * GEVR_HOUSE_STAIR_CELL);
            if (!up) continue;
            for (d = 0; d < 4; d++) {
                const int t2 = nb[d];
                int around = 0, di, dj;
                if (t2 < 0 || st->y[t2] != st->y[t2] || st->y[t2] >= cut) continue;
                for (dj = -1; dj <= 1; dj++)
                    for (di = -1; di <= 1; di++) {
                        const int ai = t2 % st->nx + di, aj = t2 / st->nx + dj;
                        around += (di || dj) && ai >= 0 && aj >= 0 && ai < st->nx && aj < st->nz
                                  && st->y[aj * st->nx + ai] == st->y[aj * st->nx + ai];
                    }
                if (tread < 0 || st->y[t2] > st->y[tread] + 0.02f
                    || (st->y[t2] > st->y[tread] - 0.02f && around > inside)) { tread = t2; top = k; inside = around; }
            }
        }
        if (upper) { pick[0] = top; pick[1] = -1; }
        else pick[0] = tread;
        for (q = 0; q < 2; q++) {
            GevrHousePad pad;
            float x, z;
            int near = 0;
            if (pick[q] < 0) continue;
            x = st->x0 + ((float)(pick[q] % st->nx) + 0.5f) * GEVR_HOUSE_STAIR_CELL;
            z = st->z0 + ((float)(pick[q] / st->nx) + 0.5f) * GEVR_HOUSE_STAIR_CELL;
            for (j = start; j < p->count && !near; j++) {
                const float ddx = p->pads[j].x - x, ddz = p->pads[j].z - z;
                near = ddx * ddx + ddz * ddz < 0.5f * 0.5f;
            }
            if (near) continue;
            memset(&pad, 0, sizeof(pad));
            pad.x = x; pad.z = z;
            pad.tri = gevrHouseTileAt(t, x, z);
            if (pad.tri < 0 || t->tris[pad.tri].kind != GEVR_TRI_ROOM) continue;
            pad.y = gevrHouseTileY(t, pad.tri, x, z);
            if (gevrNavFurnitureAt(h, pad.y, x, z, 0.0f) >= 0) continue;   /* in furniture at its own height */
            pad.floor = floor;
            pad.room = t->tris[pad.tri].room;
            pad.kind = GEVR_PAD_FLOOR;
            pad.opening = -1;
            if (padsPush(p, cap, &pad) < 0) { free(clear); free(order); gevrNavFree(&g); return -1; }
        }
    }

    free(clear);
    free(order);

    /* links between every two pads a guard walks between */
    {
        PadsEdges e = { NULL, 0, 0 };
        const int np = p->count - start;
        for (i = 0; i < np; i++)
            for (j = i + 1; j < np; j++)
                if (padsLinkable(&g, t, &p->pads[start + i], &p->pads[start + j], 1) && padsEdge(&e, i, j) < 0) {
                    free(e.e); gevrNavFree(&g); return -1;
                }
        if (padsRepair(p, cap, &g, t, start, &e) < 0) { free(e.e); gevrNavFree(&g); return -1; }
        if (padsDropDeadDoors(p, start, &e) < 0) { free(e.e); gevrNavFree(&g); return -1; }
        for (i = 0; i < e.count; i++)
            if (padsEdge(all, start + e.e[i][0], start + e.e[i][1]) < 0) { free(e.e); gevrNavFree(&g); return -1; }
        free(e.e);
    }
    gevrNavFree(&g);
    return 0;
}

int gevrHousePadsBuild(GevrHousePads *p, const GevrHouse *h, const GevrHouseTiles *floors,
                       const float *floorY, int floorCount)
{
    PadsEdges all = { NULL, 0, 0 };
    int cap = 0, f, i, j;
    memset(p, 0, sizeof(*p));
    for (f = 0; f < floorCount; f++)
        if (padsFloor(p, &cap, h, &floors[f], floorY[f], f, &all) < 0) { free(all.e); gevrHousePadsFree(p); return -1; }
    /* up and down: pads on two floors a short walk apart over the floors' join (a stair's top, a
     * landing's doorway); not under or over each other (the walk stays on one floor there) */
    for (i = 0; i < p->count && h->stairCount > 0; i++)
        for (j = i + 1; j < p->count; j++) {
            const GevrHousePad *a = &p->pads[i], *b = &p->pads[j];
            const float dx = b->x - a->x, dz = b->z - a->z;
            if (a->floor == b->floor || dx * dx + dz * dz > PADS_REACH * PADS_REACH) continue;
            if (!padsCrossLine(floors, floorCount, a, b, PADS_BODY) || !padsCrossLine(floors, floorCount, b, a, PADS_BODY)) continue;
            if (padsEdge(&all, i, j) < 0) { free(all.e); gevrHousePadsFree(p); return -1; }
        }
    /* every group of pads the tiles reach from the biggest one: joined to it along them
     * (padsChain), from its PADS_CHAIN_TRIES pads nearest the biggest group's in turn */
    {
        int *group = (int *)malloc(sizeof(int) * (size_t)(p->count + 1)), groupN = p->count;
        unsigned char *failed = (unsigned char *)calloc((size_t)p->count + 1, 1);
        const int own = p->count;   /* the floors' own pads: padsChain's go after them */
        int round, r = 0;
        if (!group || !failed) { free(group); free(failed); free(all.e); gevrHousePadsFree(p); return -1; }
        for (round = 0; round < PADS_JOIN_ROUNDS && r >= 0; round++) {
            int main = -1, mainN = 0, g = -1, gN = 0, near[PADS_CHAIN_TRIES], n = 0, m;
            float nearD[PADS_CHAIN_TRIES];
            padsGroups(p, &all, group);
            for (i = 0; i < own; i++) {
                int c = 0;
                if (group[i] != i) continue;
                for (j = 0; j < own; j++) c += group[j] == i;
                if (c > mainN) { main = i; mainN = c; }
            }
            /* the biggest other group not tried yet */
            for (i = 0; i < own; i++) {
                int c = 0;
                if (group[i] != i || i == main || failed[i]) continue;
                for (j = 0; j < own; j++) c += group[j] == i;
                if (c > gN) { g = i; gN = c; }
            }
            if (main < 0 || g < 0) break;
            for (i = 0; i < own; i++) {
                float d = 1e30f;
                if (group[i] != g || p->pads[i].tri < 0) continue;
                for (j = 0; j < own; j++) {
                    const float dx = p->pads[j].x - p->pads[i].x, dy = p->pads[j].y - p->pads[i].y, dz = p->pads[j].z - p->pads[i].z;
                    if (group[j] == main && dx * dx + dy * dy + dz * dz < d) d = dx * dx + dy * dy + dz * dz;
                }
                if (n == PADS_CHAIN_TRIES && d >= nearD[n - 1]) continue;
                m = n < PADS_CHAIN_TRIES ? n++ : n - 1;
                while (m > 0 && nearD[m - 1] > d) { near[m] = near[m - 1]; nearD[m] = nearD[m - 1]; m--; }
                near[m] = i;
                nearD[m] = d;
            }
            r = padsJoinTry(p, &cap, floors, floorCount, near, n, &group, &groupN, g, main, &all);
            if (r == 0) {
                for (i = 0; i < own; i++) if (group[i] == g) failed[i] = 1;
                failed[g] = 1;
            }
        }
        free(group);
        free(failed);
        if (r < 0) { free(all.e); gevrHousePadsFree(p); return -1; }
    }
    if (padsFlatten(p, &all) < 0) { free(all.e); gevrHousePadsFree(p); return -1; }
    free(all.e);
    return 0;
}
