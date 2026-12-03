/*
 * Where a guard can stand and walk in the scanned home: see port/include/gevr_house_nav.h
 * and docs/house-mixed-reality.md.
 */
#include "gevr_house_nav.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NAV_SAME_FLOOR   0.5f    /* rooms whose floors are this close are one floor */
#define NAV_BODY         0.15f   /* furniture grows by this: a guard's body keeps off it */
#define NAV_LOW          0.25f   /* furniture no taller than this is walked over (a rug, a mat) */
#define NAV_HIGH         1.60f   /* furniture starting this high is walked under (a shelf, a TV) */
#define NAV_PAIR_GAP     0.60f   /* two rooms' door frames this far apart are one doorway */
#define NAV_OUTSIDE      0.60f   /* a door to nowhere scanned: walkable this far out of it */

void gevrNavFree(GevrNavGrid *g)
{
    free(g->flags);
    free(g->room);
    memset(g, 0, sizeof(*g));
}

static int navOnFloor(const GevrHouse *h, int room, float floorY)
{
    return room >= 0 && room < h->roomCount && h->rooms[room].polyCount >= 3
        && fabsf(h->rooms[room].floorY - floorY) < NAV_SAME_FLOOR;
}

/* the opening's room is on this floor, or (no room known) it starts near this floor */
static int navOpeningOnFloor(const GevrHouse *h, const GevrHouseOpening *o, float floorY)
{
    if (o->room >= 0) return navOnFloor(h, o->room, floorY);
    return fabsf(o->y0 - floorY) < NAV_SAME_FLOOR;
}

/* point (px, pz) inside the convex quad a b c d (either winding) */
static int navInQuad(const float q[4][2], float px, float pz)
{
    int i, pos = 0, neg = 0;
    for (i = 0; i < 4; i++) {
        const float *a = q[i], *b = q[(i + 1) & 3];
        const float c = (b[0] - a[0]) * (pz - a[1]) - (b[1] - a[1]) * (px - a[0]);
        if (c > 1e-6f) pos++;
        else if (c < -1e-6f) neg++;
    }
    return !(pos && neg);
}

static int navInBox(const GevrHouseBox *b, float px, float pz, float grow)
{
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    const float dx = px - b->cx, dz = pz - b->cz;
    const float lx = dx * c + dz * s, lz = -dx * s + dz * c;
    return fabsf(lx) <= b->hx + grow && fabsf(lz) <= b->hz + grow;
}

/* segments p1-p2 and p3-p4 cross: 1 and the crossing at *t along p1-p2 */
static int navCross(float x1, float z1, float x2, float z2, float x3, float z3, float x4, float z4, float *t)
{
    const float d = (x2 - x1) * (z4 - z3) - (z2 - z1) * (x4 - x3);
    float ta, tb;
    if (fabsf(d) < 1e-9f) return 0;
    ta = ((x3 - x1) * (z4 - z3) - (z3 - z1) * (x4 - x3)) / d;
    tb = ((x3 - x1) * (z2 - z1) - (z3 - z1) * (x2 - x1)) / d;
    if (ta < 0.0f || ta > 1.0f || tb < 0.0f || tb > 1.0f) return 0;
    if (t) *t = ta;
    return 1;
}

static float navSegDist(float px, float pz, float ax, float az, float bx, float bz)
{
    const float ex = bx - ax, ez = bz - az, l2 = ex * ex + ez * ez;
    float t = l2 > 1e-9f ? ((px - ax) * ex + (pz - az) * ez) / l2 : 0.0f;
    float dx, dz;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    dx = ax + t * ex - px;
    dz = az + t * ez - pz;
    return sqrtf(dx * dx + dz * dz);
}

/* (gevr_house_nav.h) */
int gevrHouseDoorway(const GevrHouse *h, int oi, float floorY, float q[4][2], int *other)
{
    const GevrHouseOpening *o = &h->openings[oi];
    const float ex = o->x1 - o->x0, ez = o->z1 - o->z0;
    const float len = sqrtf(ex * ex + ez * ez);
    float nx, nz;
    int j, best = -1;
    float bestGap = NAV_PAIR_GAP;
    if (o->kind == GEVR_HOUSE_WINDOW || len < 0.3f || !navOpeningOnFloor(h, o, floorY)) return 0;
    if (o->y0 > floorY + 0.3f) return 0;   /* a hatch up the wall, not a door */
    nx = -ez / len;
    nz = ex / len;
    if (other) *other = -1;
    /* the other side's frame: parallel, facing, overlapping along the door */
    for (j = 0; j < h->openingCount; j++) {
        const GevrHouseOpening *p = &h->openings[j];
        float px, pz, gap, along0, along1, dot;
        if (j == oi || p->kind == GEVR_HOUSE_WINDOW || p->room == o->room || !navOpeningOnFloor(h, p, floorY)) continue;
        px = 0.5f * (p->x0 + p->x1);
        pz = 0.5f * (p->z0 + p->z1);
        gap = fabsf((px - o->x0) * nx + (pz - o->z0) * nz);
        dot = fabsf(((p->x1 - p->x0) * ex + (p->z1 - p->z0) * ez)
                    / (len * (sqrtf((p->x1 - p->x0) * (p->x1 - p->x0) + (p->z1 - p->z0) * (p->z1 - p->z0)) + 1e-6f)));
        along0 = ((p->x0 - o->x0) * ex + (p->z0 - o->z0) * ez) / len;
        along1 = ((p->x1 - o->x0) * ex + (p->z1 - o->z0) * ez) / len;
        if (dot < 0.9f || gap >= bestGap) continue;
        if ((along0 < 0.0f && along1 < 0.0f) || (along0 > len && along1 > len)) continue;
        best = j;
        bestGap = gap;
    }
    if (best >= 0) {
        const GevrHouseOpening *p = &h->openings[best];
        /* the pair's ends in the same order along the door */
        const int same = ((p->x1 - p->x0) * ex + (p->z1 - p->z0) * ez) > 0.0f;
        q[0][0] = o->x0; q[0][1] = o->z0;
        q[1][0] = o->x1; q[1][1] = o->z1;
        q[2][0] = same ? p->x1 : p->x0; q[2][1] = same ? p->z1 : p->z0;
        q[3][0] = same ? p->x0 : p->x1; q[3][1] = same ? p->z0 : p->z1;
        if (other) *other = best;
        return 1;
    }
    {
        /* out of its room: away from the room's inside */
        const float mx = 0.5f * (o->x0 + o->x1), mz = 0.5f * (o->z0 + o->z1);
        float sgn = 1.0f;
        if (o->room >= 0 && gevrHousePointInRoom(h, o->room, mx + nx * 0.1f, mz + nz * 0.1f)) sgn = -1.0f;
        q[0][0] = o->x0 - sgn * nx * 0.1f; q[0][1] = o->z0 - sgn * nz * 0.1f;
        q[1][0] = o->x1 - sgn * nx * 0.1f; q[1][1] = o->z1 - sgn * nz * 0.1f;
        q[2][0] = o->x1 + sgn * nx * NAV_OUTSIDE; q[2][1] = o->z1 + sgn * nz * NAV_OUTSIDE;
        q[3][0] = o->x0 + sgn * nx * NAV_OUTSIDE; q[3][1] = o->z0 + sgn * nz * NAV_OUTSIDE;
        return 2;
    }
}

/* the step between two cell centres goes through a wall (not where a door or gap is) */
static int navWallBetween(const GevrHouse *h, float floorY, float ax, float az, float bx, float bz)
{
    int i, k;
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        float t, cx, cz;
        int open = 0;
        if (w->invisible) continue;
        if (w->y1 < floorY + 0.3f || w->y0 > floorY + 1.0f) continue;   /* not a wall at this floor */
        if (!navCross(ax, az, bx, bz, w->x0, w->z0, w->x1, w->z1, &t)) continue;
        cx = ax + t * (bx - ax);
        cz = az + t * (bz - az);
        for (k = 0; k < h->openingCount && !open; k++) {
            const GevrHouseOpening *o = &h->openings[k];
            if (o->kind == GEVR_HOUSE_WINDOW || o->y0 > floorY + 0.3f) continue;
            if (navSegDist(cx, cz, o->x0, o->z0, o->x1, o->z1) < 0.12f) open = 1;
        }
        if (!open) return 1;
    }
    return 0;
}

int gevrNavFurnitureAt(const GevrHouse *h, float floorY, float x, float z, float grow)
{
    int i;
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        if (b->y1 < floorY + NAV_LOW || b->y0 > floorY + NAV_HIGH) continue;
        if (b->room >= 0 && !navOnFloor(h, b->room, floorY)) continue;
        if (navInBox(b, x, z, grow)) return i;
    }
    return -1;
}

int gevrNavBuild(GevrNavGrid *g, const GevrHouse *h, float floorY, float cell)
{
    float minX = 1e9f, minZ = 1e9f, maxX = -1e9f, maxZ = -1e9f;
    float quads[GEVR_HOUSE_MAX_OPENINGS][4][2];
    int quadKind[GEVR_HOUSE_MAX_OPENINGS];
    int r, i, k, ix, iz, any = 0;
    memset(g, 0, sizeof(*g));
    if (cell < 0.05f) return -1;
    for (r = 0; r < h->roomCount; r++) {
        if (!navOnFloor(h, r, floorY)) continue;
        for (k = 0; k < h->rooms[r].polyCount; k++) {
            const float x = h->rooms[r].poly[k][0], z = h->rooms[r].poly[k][1];
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (z < minZ) minZ = z;
            if (z > maxZ) maxZ = z;
        }
        any = 1;
    }
    if (!any) return -1;
    for (i = 0; i < h->openingCount; i++) {
        quadKind[i] = gevrHouseDoorway(h, i, floorY, quads[i], NULL);
        for (k = 0; quadKind[i] && k < 4; k++) {
            if (quads[i][k][0] < minX) minX = quads[i][k][0];
            if (quads[i][k][0] > maxX) maxX = quads[i][k][0];
            if (quads[i][k][1] < minZ) minZ = quads[i][k][1];
            if (quads[i][k][1] > maxZ) maxZ = quads[i][k][1];
        }
    }
    g->cell = cell;
    g->minX = minX - cell;
    g->minZ = minZ - cell;
    g->nx = (int)ceilf((maxX - minX) / cell) + 2;
    g->nz = (int)ceilf((maxZ - minZ) / cell) + 2;
    g->floorY = floorY;
    if ((long)g->nx * g->nz > GEVR_NAV_MAX_CELLS) { memset(g, 0, sizeof(*g)); return -1; }
    g->flags = (unsigned char *)calloc((size_t)g->nx * g->nz, 1);
    g->room = (signed char *)malloc((size_t)g->nx * g->nz);
    if (!g->flags || !g->room) { gevrNavFree(g); return -1; }
    memset(g->room, -1, (size_t)g->nx * g->nz);

    /* where a guard can stand */
    for (iz = 0; iz < g->nz; iz++) for (ix = 0; ix < g->nx; ix++) {
        const int c = iz * g->nx + ix;
        float x, z;
        int inRoom = -1, door = 0, blocked = 0;
        gevrNavCellCentre(g, c, &x, &z);
        for (r = 0; r < h->roomCount && inRoom < 0; r++)
            if (navOnFloor(h, r, floorY) && gevrHousePointInRoom(h, r, x, z)) inRoom = r;
        for (i = 0; i < h->openingCount && !door; i++)
            if (quadKind[i] && navInQuad((const float (*)[2])quads[i], x, z)) door = 1;
        if (inRoom < 0 && !door) continue;
        blocked = gevrNavFurnitureAt(h, floorY, x, z, NAV_BODY) >= 0;
        if (blocked) continue;
        g->flags[c] = GEVR_NAV_WALK | (door ? GEVR_NAV_DOOR : 0);
        g->room[c] = (signed char)inRoom;
    }
    /* which neighbours a guard walks to */
    for (iz = 0; iz < g->nz; iz++) for (ix = 0; ix < g->nx; ix++) {
        const int c = iz * g->nx + ix;
        float ax, az, bx, bz;
        if (!(g->flags[c] & GEVR_NAV_WALK)) continue;
        gevrNavCellCentre(g, c, &ax, &az);
        if (ix + 1 < g->nx && (g->flags[c + 1] & GEVR_NAV_WALK)) {
            gevrNavCellCentre(g, c + 1, &bx, &bz);
            if (!navWallBetween(h, floorY, ax, az, bx, bz)) g->flags[c] |= GEVR_NAV_LINKX;
        }
        if (iz + 1 < g->nz && (g->flags[c + g->nx] & GEVR_NAV_WALK)) {
            gevrNavCellCentre(g, c + g->nx, &bx, &bz);
            if (!navWallBetween(h, floorY, ax, az, bx, bz)) g->flags[c] |= GEVR_NAV_LINKZ;
        }
    }
    return 0;
}

int gevrNavCellAt(const GevrNavGrid *g, float x, float z)
{
    const int ix = (int)floorf((x - g->minX) / g->cell), iz = (int)floorf((z - g->minZ) / g->cell);
    if (!g->flags || ix < 0 || iz < 0 || ix >= g->nx || iz >= g->nz) return -1;
    return iz * g->nx + ix;
}

void gevrNavCellCentre(const GevrNavGrid *g, int cell, float *x, float *z)
{
    *x = g->minX + ((float)(cell % g->nx) + 0.5f) * g->cell;
    *z = g->minZ + ((float)(cell / g->nx) + 0.5f) * g->cell;
}

int gevrNavWalkable(const GevrNavGrid *g, int cell)
{
    return g->flags && cell >= 0 && cell < g->nx * g->nz && (g->flags[cell] & GEVR_NAV_WALK);
}

int gevrNavLinked(const GevrNavGrid *g, int a, int b)
{
    if (!gevrNavWalkable(g, a) || !gevrNavWalkable(g, b)) return 0;
    if (a > b) { const int t = a; a = b; b = t; }
    if (b == a + 1 && (a % g->nx) + 1 < g->nx) return (g->flags[a] & GEVR_NAV_LINKX) != 0;
    if (b == a + g->nx) return (g->flags[a] & GEVR_NAV_LINKZ) != 0;
    return 0;
}

int gevrNavReach(const GevrNavGrid *g, int cell, int *dist)
{
    const int n = g->nx * g->nz;
    int *queue, *d = dist, head = 0, tail = 0, count = 0, i;
    if (!gevrNavWalkable(g, cell)) {
        if (dist) for (i = 0; i < n; i++) dist[i] = -1;
        return 0;
    }
    queue = (int *)malloc(sizeof(int) * (size_t)n);
    if (!d) d = (int *)malloc(sizeof(int) * (size_t)n);
    if (!queue || !d) { free(queue); if (d != dist) free(d); return -1; }
    for (i = 0; i < n; i++) d[i] = -1;
    d[cell] = 0;
    queue[tail++] = cell;
    while (head < tail) {
        const int c = queue[head++];
        const int nb[4] = { c - 1, c + 1, c - g->nx, c + g->nx };
        count++;
        for (i = 0; i < 4; i++) {
            if (nb[i] < 0 || nb[i] >= n || d[nb[i]] >= 0 || !gevrNavLinked(g, c, nb[i])) continue;
            d[nb[i]] = d[c] + 1;
            queue[tail++] = nb[i];
        }
    }
    free(queue);
    if (d != dist) free(d);
    return count;
}

int gevrNavWalkableCount(const GevrNavGrid *g)
{
    int i, n = 0;
    for (i = 0; g->flags && i < g->nx * g->nz; i++) if (g->flags[i] & GEVR_NAV_WALK) n++;
    return n;
}
