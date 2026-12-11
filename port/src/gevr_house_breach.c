/* Where the guards blow their way in: gevr_house_breach.h. */
#include "gevr_house_breach.h"

#include <math.h>
#include <stdlib.h>

/* an opening lies on a wall when both its ends are this close to the wall's line (metres) */
#define BREACH_ON_WALL 0.10f

typedef struct BreachSite {
    int   wall, room;
    float t;          /* the middle, metres along the wall from (x0, z0) */
    float x, z;       /* that middle */
    int   taken;
} BreachSite;

/* the floor a point at floorY stands in, on any room of that floor */
static int breachInside(const GevrHouse *h, float floorY, float x, float z)
{
    int r;
    for (r = 0; r < h->roomCount; r++)
        if (fabsf(h->rooms[r].floorY - floorY) < 0.5f && gevrHousePointInRoom(h, r, x, z)) return 1;
    return 0;
}

/* a room's floor and another height on one floor (as breachInside's rooms) */
static int breachSameFloor(const GevrHouse *h, int room, float floorY)
{
    return fabsf(h->rooms[room].floorY - floorY) < 0.5f;
}

int gevrHouseBreachesForWave(unsigned wave, int count)
{
    /* the first wave blows one already: the owner's first run saw guards "appear out of
     * nowhere... i don't see any cracks in the walls making holes for them" (2026-12-06) */
    const unsigned n = wave == 0 ? 0 : wave / 2 + wave / 10 > 0 ? wave / 2 + wave / 10 : 1;
    if (count <= 0) return 0;
    return n > (unsigned)count ? count : (int)n;
}

void gevrHouseOpeningFrame(const GevrHouse *h, int opening, float mid[3], float out[2])
{
    const GevrHouseOpening *o = &h->openings[opening];
    const float ex = o->x1 - o->x0, ez = o->z1 - o->z0;
    const float len = sqrtf(ex * ex + ez * ez);
    float nx = len > 1e-6f ? -ez / len : 0.0f, nz = len > 1e-6f ? ex / len : 1.0f;
    mid[0] = 0.5f * (o->x0 + o->x1);
    mid[1] = o->room >= 0 && o->room < h->roomCount ? h->rooms[o->room].floorY : o->y0;
    mid[2] = 0.5f * (o->z0 + o->z1);
    if (o->room >= 0 && o->room < h->roomCount && gevrHousePointInRoom(h, o->room, mid[0] + nx * 0.1f, mid[2] + nz * 0.1f)) {
        nx = -nx;
        nz = -nz;
    }
    out[0] = nx;
    out[1] = nz;
}

int gevrHouseOpeningOutside(const GevrHouse *h, int opening)
{
    const GevrHouseOpening *o;
    float mid[3], out[2], len, d;
    int k;
    if (!h || opening < 0 || opening >= h->openingCount) return 0;
    o = &h->openings[opening];
    if (o->room < 0 || o->room >= h->roomCount) return 0;
    len = sqrtf((o->x1 - o->x0) * (o->x1 - o->x0) + (o->z1 - o->z0) * (o->z1 - o->z0));
    if (len < 1e-3f) return 0;
    gevrHouseOpeningFrame(h, opening, mid, out);
    for (d = 0.3f; d <= GEVR_HOUSE_BREACH_BEHIND + 1e-3f; d += 0.4f)
        for (k = -1; k <= 1; k++) {
            const float t = k * 0.4f;
            const float x = mid[0] + out[0] * d + (o->x1 - o->x0) / len * t * len * 0.5f;
            const float z = mid[2] + out[1] * d + (o->z1 - o->z0) / len * t * len * 0.5f;
            if (breachInside(h, mid[1], x, z)) return 0;
        }
    return 1;
}

int gevrHouseWindowEntrance(const GevrHouse *h, int opening)
{
    const GevrHouseOpening *o;
    float len;
    if (!h || opening < 0 || opening >= h->openingCount) return 0;
    o = &h->openings[opening];
    if (o->kind != GEVR_HOUSE_WINDOW || o->room < 0 || o->room >= h->roomCount) return 0;
    len = sqrtf((o->x1 - o->x0) * (o->x1 - o->x0) + (o->z1 - o->z0) * (o->z1 - o->z0));
    if (len < GEVR_HOUSE_WINDOW_WIDTH || o->y0 > h->rooms[o->room].floorY + GEVR_HOUSE_WINDOW_SILL) return 0;
    return gevrHouseOpeningOutside(h, opening);
}

static int cmpFloat2(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

int gevrHouseWallFree(const GevrHouse *h, int wi, float frame, float front, float (*spans)[2], int max, float out[2])
{
    const GevrHouseWall *w;
    float floorY, ux, uz, nx, nz, cx, cz, dx, dz, len;
    float block[2 * (GEVR_HOUSE_MAX_OPENINGS + GEVR_HOUSE_MAX_BOXES + 2)];
    int n = 0, i, k, count = 0;
    if (!h || wi < 0 || wi >= h->wallCount) return 0;
    w = &h->walls[wi];
    dx = w->x1 - w->x0;
    dz = w->z1 - w->z0;
    len = sqrtf(dx * dx + dz * dz);
    if (w->invisible || w->room < 0 || w->room >= h->roomCount || len < 2 * frame + 1e-3f) return 0;
    floorY = h->rooms[w->room].floorY;
    if (w->y0 > floorY + 0.15f || w->y1 < floorY + 1.9f) return 0;   /* not a wall standing on this floor */
    ux = dx / len; uz = dz / len;
    nx = -uz; nz = ux;
    cx = w->x0 + 0.5f * dx; cz = w->z0 + 0.5f * dz;
    if (gevrHousePointInRoom(h, w->room, cx + nx * 0.1f, cz + nz * 0.1f)) { nx = -nx; nz = -nz; }   /* n: out */
    if (out) { out[0] = nx; out[1] = nz; }
    /* the ends: a corner, and the next wall's thickness */
    block[n++] = -1e9f; block[n++] = frame;
    block[n++] = len - frame; block[n++] = 1e9f;
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        const float ax = o->x0 - w->x0, az = o->z0 - w->z0, bx = o->x1 - w->x0, bz = o->z1 - w->z0;
        float ta = ax * ux + az * uz, tb = bx * ux + bz * uz;
        if (fabsf(ax * uz - az * ux) > BREACH_ON_WALL || fabsf(bx * uz - bz * ux) > BREACH_ON_WALL) continue;
        if (o->y1 < floorY + 0.1f || o->y0 > w->y1) continue;   /* another floor's, on the same line */
        if (ta > tb) { const float s = ta; ta = tb; tb = s; }
        block[n++] = ta - frame;
        block[n++] = tb + frame;
    }
    /* furniture in front of it, on this floor (a rug does not count) */
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        const float c = cosf(b->yaw), s = sinf(b->yaw);
        float tmin = 1e9f, tmax = -1e9f, dmin = 1e9f, dmax = -1e9f;
        if (b->y1 - b->y0 < 0.05f || b->y0 > floorY + 2.0f || b->y1 < floorY + 0.05f) continue;
        for (k = 0; k < 4; k++) {
            const float lx = (k & 1) ? b->hx : -b->hx, lz = (k & 2) ? b->hz : -b->hz;
            const float px = b->cx + lx * c - lz * s - w->x0, pz = b->cz + lx * s + lz * c - w->z0;
            const float t = px * ux + pz * uz, din = -(px * nx + pz * nz);   /* metres in front, into the room */
            if (t < tmin) tmin = t;
            if (t > tmax) tmax = t;
            if (din < dmin) dmin = din;
            if (din > dmax) dmax = din;
        }
        if (dmin >= front || dmax < -0.3f) continue;
        block[n++] = tmin - 0.2f;
        block[n++] = tmax + 0.2f;
    }
    /* the free stretches between the blocks, sorted by their starts */
    {
        float sorted[GEVR_HOUSE_MAX_OPENINGS + GEVR_HOUSE_MAX_BOXES + 2][2];
        const int m = n / 2;
        float reach;
        for (i = 0; i < m; i++) { sorted[i][0] = block[2 * i]; sorted[i][1] = block[2 * i + 1]; }
        qsort(sorted, (size_t)m, sizeof(sorted[0]), cmpFloat2);
        reach = sorted[0][1];
        for (i = 1; i < m; i++) {
            if (sorted[i][0] > reach + 1e-4f && count < max) {
                spans[count][0] = reach;
                spans[count][1] = sorted[i][0];
                count++;
            }
            if (sorted[i][1] > reach) reach = sorted[i][1];
        }
    }
    return count;
}

/* the widest stretch of a wall clear of its openings, its ends and the furniture against it,
 * when it is an outside wall at its room's floor: 1 and the stretch's middle, or 0 */
static int breachOnWall(const GevrHouse *h, int wi, float *mid)
{
    const GevrHouseWall *w = &h->walls[wi];
    const float dx = w->x1 - w->x0, dz = w->z1 - w->z0;
    const float len = sqrtf(dx * dx + dz * dz);
    float spans[GEVR_HOUSE_MAX_OPENINGS + GEVR_HOUSE_MAX_BOXES + 2][2], out[2];
    float ux, uz, floorY, best = 0.0f, at = 0.0f, d;
    int n, i, k, found = 0;
    if (len < GEVR_HOUSE_BREACH_WIDTH + 2 * GEVR_HOUSE_BREACH_FRAME) return 0;
    n = gevrHouseWallFree(h, wi, GEVR_HOUSE_BREACH_FRAME, GEVR_HOUSE_BREACH_FRONT, spans,
                          (int)(sizeof(spans) / sizeof(spans[0])), out);
    for (i = 0; i < n; i++) {
        const float gap = spans[i][1] - spans[i][0];
        if (gap >= GEVR_HOUSE_BREACH_WIDTH && gap > best) {
            best = gap;
            at = spans[i][0] + 0.5f * gap;
            found = 1;
        }
    }
    if (!found) return 0;
    ux = dx / len; uz = dz / len;
    floorY = h->rooms[w->room].floorY;
    /* an outside wall: nothing scanned behind it, along the breach's width and the stub's depth */
    for (d = 0.3f; d <= GEVR_HOUSE_BREACH_BEHIND + 1e-3f; d += 0.4f) {
        for (k = -1; k <= 1; k++) {
            const float t = at + k * 0.5f * GEVR_HOUSE_BREACH_WIDTH;
            if (breachInside(h, floorY, w->x0 + ux * t + out[0] * d, w->z0 + uz * t + out[1] * d)) return 0;
        }
    }
    *mid = at;
    return 1;
}

int gevrHouseBreachSites(GevrHouse *h, int max)
{
    BreachSite sites[GEVR_HOUSE_MAX_WALLS];
    int count = 0, added = 0, i, j;
    float doors[GEVR_HOUSE_MAX_OPENINGS][3];   /* x, z and its room's floor */
    int doorCount = 0;
    unsigned char wayIn[GEVR_HOUSE_MAX_ROOMS] = { 0 };
    if (!h || max <= 0) return 0;
    for (i = 0; i < h->wallCount && count < GEVR_HOUSE_MAX_WALLS; i++) {
        float t;
        const GevrHouseWall *w = &h->walls[i];
        if (!breachOnWall(h, i, &t)) continue;
        {
            const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len = sqrtf(dx * dx + dz * dz);
            sites[count].wall = i;
            sites[count].room = w->room;
            sites[count].t = t;
            sites[count].x = w->x0 + dx / len * t;
            sites[count].z = w->z0 + dz / len * t;
            sites[count].taken = 0;
            count++;
        }
    }
    /* the ways in there are: doors and gaps (not windows), and the rooms they serve */
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        if (o->kind == GEVR_HOUSE_WINDOW) continue;
        doors[doorCount][0] = 0.5f * (o->x0 + o->x1);
        doors[doorCount][1] = 0.5f * (o->z0 + o->z1);
        doors[doorCount][2] = o->room >= 0 && o->room < h->roomCount ? h->rooms[o->room].floorY : o->y0;
        doorCount++;
        if (o->room >= 0 && o->room < GEVR_HOUSE_MAX_ROOMS) wayIn[o->room] = 1;
    }
    while (added < max) {
        int best = -1;
        float bestScore = -1.0f;
        for (i = 0; i < count; i++) {
            BreachSite *s = &sites[i];
            float nearest = 20.0f, score;
            int clash = 0;
            if (s->taken) continue;
            /* apart on its own floor: a site or a door on another floor lies over or under it
             * in plan, not beside it (owner's scan 2026-12-08: the basement's two left the
             * ground floor's none, and no breach was where he played) */
            for (j = 0; j < count; j++) {
                float dx, dz, dd;
                if (!sites[j].taken || !breachSameFloor(h, s->room, h->rooms[sites[j].room].floorY)) continue;
                dx = s->x - sites[j].x;
                dz = s->z - sites[j].z;
                dd = sqrtf(dx * dx + dz * dz);
                /* apart, and one a wall */
                if (dd < GEVR_HOUSE_BREACH_SPACING || sites[j].wall == s->wall) clash = 1;
                if (dd < nearest) nearest = dd;
            }
            if (clash) continue;
            for (j = 0; j < doorCount; j++) {
                const float dx = s->x - doors[j][0], dz = s->z - doors[j][1];
                const float dd = sqrtf(dx * dx + dz * dz);
                if (breachSameFloor(h, s->room, doors[j][2]) && dd < nearest) nearest = dd;
            }
            /* a room with no way in first, then the floor the headset stands on (the scan's
             * y = 0, the floor-level space): the first waves' breaches are where the player is,
             * not a floor below (owner's scan 2026-12-08: the basement's came first) */
            score = nearest + (s->room >= 0 && s->room < GEVR_HOUSE_MAX_ROOMS && !wayIn[s->room] ? 1000.0f : 0.0f)
                  + (breachSameFloor(h, s->room, 0.0f) ? 500.0f : 0.0f);
            if (score > bestScore) { bestScore = score; best = i; }
        }
        if (best < 0) break;
        {
            BreachSite *s = &sites[best];
            const GevrHouseWall *w = &h->walls[s->wall];
            const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len = sqrtf(dx * dx + dz * dz);
            const float ux = dx / len, uz = dz / len, half = 0.5f * GEVR_HOUSE_BREACH_WIDTH;
            const float floorY = h->rooms[s->room].floorY;
            float top = floorY + GEVR_HOUSE_BREACH_HEIGHT;
            if (top > w->y1 - 0.1f) top = w->y1 - 0.1f;
            if (gevrHouseAddOpening(h, s->room, GEVR_HOUSE_BREACH, s->x - ux * half, s->z - uz * half,
                                    s->x + ux * half, s->z + uz * half, floorY, top) < 0) break;
            s->taken = 1;
            if (s->room >= 0 && s->room < GEVR_HOUSE_MAX_ROOMS) wayIn[s->room] = 1;
            added++;
        }
    }
    return added;
}
