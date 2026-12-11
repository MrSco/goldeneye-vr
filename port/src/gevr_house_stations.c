/* Where Horde's wall buys and box stand in the scanned home: gevr_house_stations.h. */
#include "gevr_house_stations.h"
#include "gevr_house_breach.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TABLE_STAND 0.45f   /* the player's spot out from a table's edge (metres) */
#define SPOT_APART  1.20f   /* two stations at least this far apart while there are spots enough */
#define SPOT_CLOSE  0.60f   /* ...and this far when there are too few */
#define FLOOR_STEP  1.50f   /* the open floor's spots, this far apart... */
#define FLOOR_CLEAR 0.80f   /* ...and this far from the walls, the furniture and the ways in (metres) */

/* the point (x, z) lies in box b's footprint, grown by margin */
static int inBox(const GevrHouseBox *b, float x, float z, float margin)
{
    const float c = cosf(b->yaw), s = sinf(b->yaw), dx = x - b->cx, dz = z - b->cz;
    const float lx = dx * c + dz * s, lz = -dx * s + dz * c;
    return fabsf(lx) <= b->hx + margin && fabsf(lz) <= b->hz + margin;
}

/* furniture standing on the floor at floorY (not a rug, not a shelf up a wall) covers (x, z) */
static int furnitureAt(const GevrHouse *h, float floorY, float x, float z, float margin)
{
    int i;
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        if (b->y1 - b->y0 < 0.05f || b->y0 > floorY + 0.5f || b->y1 < floorY + 0.05f) continue;
        if (inBox(b, x, z, margin)) return 1;
    }
    return 0;
}

/* (x, z) on room's floor is open: in the room, FLOOR_CLEAR from its outline, its doors and
 * its furniture */
static int floorClear(const GevrHouse *h, int room, float x, float z)
{
    const GevrHouseRoom *r = &h->rooms[room];
    int i, j;
    if (!gevrHousePointInRoom(h, room, x, z) || furnitureAt(h, r->floorY, x, z, FLOOR_CLEAR - 0.3f)) return 0;
    for (i = 0, j = r->polyCount - 1; i < r->polyCount; j = i++) {
        const float ax = r->poly[j][0], az = r->poly[j][1], ex = r->poly[i][0] - ax, ez = r->poly[i][1] - az;
        const float len2 = ex * ex + ez * ez;
        float t = len2 > 1e-9f ? ((x - ax) * ex + (z - az) * ez) / len2 : 0.0f, dx, dz;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        dx = ax + ex * t - x;
        dz = az + ez * t - z;
        if (dx * dx + dz * dz < FLOOR_CLEAR * FLOOR_CLEAR) return 0;
    }
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        const float dx = 0.5f * (o->x0 + o->x1) - x, dz = 0.5f * (o->z0 + o->z1) - z;
        if (o->kind == GEVR_HOUSE_WINDOW || fabsf(o->y0 - r->floorY) > 0.5f) continue;
        if (dx * dx + dz * dz < (FLOOR_CLEAR + 0.4f) * (FLOOR_CLEAR + 0.4f)) return 0;
    }
    return 1;
}

static void roomMiddle(const GevrHouse *h, int room, float *x, float *z)
{
    const GevrHouseRoom *r = &h->rooms[room];
    int i;
    *x = *z = 0.0f;
    for (i = 0; i < r->polyCount; i++) { *x += r->poly[i][0]; *z += r->poly[i][1]; }
    if (r->polyCount > 0) { *x /= (float)r->polyCount; *z /= (float)r->polyCount; }
}

/* a table's top a player can reach: furniture standing on its room's floor, the top at table
 * height, big enough to put a thing on (not a couch or a bed) */
static int tableTop(const GevrHouse *h, const GevrHouseBox *b)
{
    static const char *const no[] = { "COUCH", "BED", "SCREEN", "LAMP", "PLANT", "WALL_ART" };
    float floorY, top;
    unsigned i;
    if (b->room < 0 || b->room >= h->roomCount) return 0;
    for (i = 0; i < sizeof(no) / sizeof(no[0]); i++)
        if (!strcmp(b->label, no[i])) return 0;
    floorY = h->rooms[b->room].floorY;
    top = b->y1 - floorY;
    return b->y0 <= floorY + 0.15f && top >= GEVR_HOUSE_STATION_TABLE_LO && top <= GEVR_HOUSE_STATION_TABLE_HI
        && b->hx >= 0.2f && b->hz >= 0.2f;
}

/* the side of a table a player stands at: in its room, clear of the furniture, the nearest the
 * room's middle; 0 when every side is closed off */
static int tableStand(const GevrHouse *h, const GevrHouseBox *b, GevrHouseStation *s)
{
    const float c = cosf(b->yaw), sn = sinf(b->yaw), floorY = h->rooms[b->room].floorY;
    float mx, mz, best = 1e30f;
    int k, found = 0;
    roomMiddle(h, b->room, &mx, &mz);
    for (k = 0; k < 4; k++) {
        const float lx = k == 0 ? b->hx + TABLE_STAND : k == 1 ? -(b->hx + TABLE_STAND) : 0.0f;
        const float lz = k == 2 ? b->hz + TABLE_STAND : k == 3 ? -(b->hz + TABLE_STAND) : 0.0f;
        const float x = b->cx + lx * c - lz * sn, z = b->cz + lx * sn + lz * c;
        const float d = (x - mx) * (x - mx) + (z - mz) * (z - mz);
        if (!gevrHousePointInRoom(h, b->room, x, z) || furnitureAt(h, floorY, x, z, 0.1f) || d >= best) continue;
        best = d;
        s->sx = x;
        s->sz = z;
        found = 1;
    }
    if (found) {
        const float dx = s->sx - b->cx, dz = s->sz - b->cz, len = sqrtf(dx * dx + dz * dz);
        s->nx = len > 1e-6f ? dx / len : 0.0f;
        s->nz = len > 1e-6f ? dz / len : 1.0f;
    }
    return found;
}

/* a spot on wall wi, t metres along it; 0 when the player's spot in front of it is no floor */
static int wallSpot(const GevrHouse *h, int wi, float t, const float out[2], float y, GevrHouseStation *s)
{
    const GevrHouseWall *w = &h->walls[wi];
    const GevrHouseRoom *r = &h->rooms[w->room];
    const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len = sqrtf(dx * dx + dz * dz);
    const float px = w->x0 + dx / len * t, pz = w->z0 + dz / len * t;
    float top = (w->y1 < r->ceilY ? w->y1 : r->ceilY) - 0.3f;
    s->kind = GEVR_STATION_WALL;
    s->room = w->room;
    s->nx = -out[0];
    s->nz = -out[1];
    s->x = px + s->nx * GEVR_HOUSE_STATION_OFF;
    s->z = pz + s->nz * GEVR_HOUSE_STATION_OFF;
    if (y > top) y = top;
    if (y < r->floorY + 0.8f) y = r->floorY + 0.8f;
    s->y = y;
    s->sx = px + s->nx * GEVR_HOUSE_STATION_STAND;
    s->sz = pz + s->nz * GEVR_HOUSE_STATION_STAND;
    return gevrHousePointInRoom(h, w->room, s->sx, s->sz) && !furnitureAt(h, r->floorY, s->sx, s->sz, 0.1f);
}

int gevrHouseStationSpots(const GevrHouse *h, GevrHouseStation *out, int max)
{
    float spans[GEVR_HOUSE_MAX_OPENINGS + GEVR_HOUSE_MAX_BOXES + 2][2], dir[2];
    int count = 0, wi, i, j;
    if (!h || !out || max <= 0) return 0;
    /* walls: each clear stretch, one spot every 2 m of it */
    for (wi = 0; wi < h->wallCount && count < max; wi++) {
        const int n = gevrHouseWallFree(h, wi, 0.3f, 0.6f, spans, (int)(sizeof(spans) / sizeof(spans[0])), dir);
        for (i = 0; i < n && count < max; i++) {
            const float width = spans[i][1] - spans[i][0];
            int k = (int)(width / 2.0f);
            if (width < GEVR_HOUSE_STATION_SPAN) continue;
            if (k < 1) k = 1;
            for (j = 0; j < k && count < max; j++) {
                const float t = spans[i][0] + width * ((float)j + 0.5f) / (float)k;
                const int room = h->walls[wi].room;
                if (wallSpot(h, wi, t, dir, h->rooms[room].floorY + GEVR_HOUSE_STATION_HEIGHT, &out[count])) count++;
            }
        }
    }
    /* table tops: the middle of each */
    for (i = 0; i < h->boxCount && count < max; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        GevrHouseStation *s = &out[count];
        if (!tableTop(h, b)) continue;
        s->kind = GEVR_STATION_TABLE;
        s->room = b->room;
        s->x = b->cx;
        s->y = b->y1;
        s->z = b->cz;
        if (tableStand(h, b, s)) count++;
    }
    /* the open floor, the last choice: a grid 1.5 m apart, clear of the walls, the furniture
     * and the ways in */
    for (i = 0; i < h->roomCount && count < max; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f, x, z, mx, mz;
        int k;
        for (k = 0; k < r->polyCount; k++) {
            if (r->poly[k][0] < x0) x0 = r->poly[k][0];
            if (r->poly[k][0] > x1) x1 = r->poly[k][0];
            if (r->poly[k][1] < z0) z0 = r->poly[k][1];
            if (r->poly[k][1] > z1) z1 = r->poly[k][1];
        }
        roomMiddle(h, i, &mx, &mz);
        for (z = z0 + FLOOR_CLEAR; z <= z1 - FLOOR_CLEAR + 1e-3f && count < max; z += FLOOR_STEP)
            for (x = x0 + FLOOR_CLEAR; x <= x1 - FLOOR_CLEAR + 1e-3f && count < max; x += FLOOR_STEP) {
                GevrHouseStation *st = &out[count];
                float dx, dz, len;
                if (!floorClear(h, i, x, z)) continue;
                dx = mx - x;
                dz = mz - z;
                len = sqrtf(dx * dx + dz * dz);
                st->kind = GEVR_STATION_FLOOR;
                st->room = i;
                st->x = st->sx = x;
                st->y = r->floorY;
                st->z = st->sz = z;
                st->nx = len > 0.1f ? dx / len : 0.0f;
                st->nz = len > 0.1f ? dz / len : 1.0f;
                count++;
            }
    }
    return count;
}

int gevrHouseStationsPick(const GevrHouseStation *spots, int count, unsigned roomMask,
                          int *box, int boxCount, int *wall, int wallCount)
{
    int taken[GEVR_HOUSE_STATION_SPOTS], ntaken = 0, i, role;
    unsigned char used[GEVR_HOUSE_STATION_SPOTS] = { 0 };
    unsigned roomsUsed = 0;
    if (!spots || count <= 0) return 0;
    if (count > GEVR_HOUSE_STATION_SPOTS) count = GEVR_HOUSE_STATION_SPOTS;
    for (role = 0; role < boxCount + wallCount; role++) {
        const int forBox = role < boxCount;
        /* the box (a crate) on a table, else the floor; a wall buy on a wall, else a table */
        static const float rankBox[3] = { 0.0f, 20000.0f, 10000.0f }, rankWall[3] = { 20000.0f, 10000.0f, 0.0f };
        const float *rank = forBox ? rankBox : rankWall;
        int best = -1, pass;
        /* far apart; when there are too few spots that far, closer ones */
        for (pass = 0; pass < 2 && best < 0; pass++) {
            const float apart = pass ? SPOT_CLOSE : SPOT_APART;
            float bestScore = -1.0f;
            for (i = 0; i < count; i++) {
                const GevrHouseStation *s = &spots[i];
                float nearest = 50.0f, score;
                int j;
                if (used[i] || s->room < 0 || s->room >= 32 || !(roomMask & (1u << s->room))) continue;
                for (j = 0; j < ntaken; j++) {
                    const GevrHouseStation *t = &spots[taken[j]];
                    const float dx = s->x - t->x, dy = s->y - t->y, dz = s->z - t->z;
                    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
                    if (d < nearest) nearest = d;
                }
                if (nearest < apart) continue;
                score = nearest + rank[s->kind >= 0 && s->kind <= 2 ? s->kind : 2]
                      + (roomsUsed & (1u << s->room) ? 0.0f : 1000.0f);
                if (score > bestScore) { bestScore = score; best = i; }
            }
        }
        if (best < 0) {
            /* too few spots: share the ones taken, in turn */
            if (!ntaken) return 0;
            best = taken[role % ntaken];
        } else {
            used[best] = 1;
            taken[ntaken++] = best;
            roomsUsed |= 1u << spots[best].room;
        }
        if (forBox) box[role] = best;
        else wall[role - boxCount] = best;
    }
    return ntaken;
}

int gevrHouseStationDrop(const GevrHouse *h, const float p[3], GevrHouseStation *out)
{
    float spans[GEVR_HOUSE_MAX_OPENINGS + GEVR_HOUSE_MAX_BOXES + 2][2], dir[2];
    float floorY, bestD = GEVR_HOUSE_STATION_REACH, bestT = 0.0f, bestOut[2] = { 0.0f, 0.0f };
    int room, i, best = -1;
    if (!h || !p || !out) return 0;
    room = gevrHouseRoomAt(h, p[0], p[1] - 0.3f, p[2]);
    if (room < 0) room = gevrHouseRoomAt(h, p[0], p[1], p[2]);
    if (room < 0) return 0;
    floorY = h->rooms[room].floorY;
    /* a table top under the hand (a little above it counts: the thing sits on it) */
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        const float top = b->y1 - floorY;
        if (b->y0 > floorY + 0.15f || b->y1 - b->y0 < 0.05f || top < 0.3f || top > 1.5f) continue;
        if (b->y1 < p[1] - 0.6f || b->y1 > p[1] + 0.15f || !inBox(b, p[0], p[2], 0.05f)) continue;
        out->kind = GEVR_STATION_TABLE;
        out->room = b->room >= 0 ? b->room : room;
        out->x = p[0];
        out->y = b->y1;
        out->z = p[2];
        if (out->room < 0 || out->room >= h->roomCount || !tableStand(h, b, out)) {
            out->room = room;
            out->sx = p[0];
            out->sz = p[2];
            out->nx = 0.0f;
            out->nz = 1.0f;
        }
        return 1;
    }
    /* a wall within reach, on a clear stretch of it (not a door or a window) */
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len = sqrtf(dx * dx + dz * dz);
        float t, d, ox, oz;
        int n, k, onFree = 0;
        if (w->invisible || w->room < 0 || w->room >= h->roomCount || len < 0.5f) continue;
        if (fabsf(h->rooms[w->room].floorY - floorY) > 0.5f) continue;
        t = ((p[0] - w->x0) * dx + (p[2] - w->z0) * dz) / len;
        if (t < 0.2f || t > len - 0.2f) continue;
        ox = p[0] - (w->x0 + dx / len * t);
        oz = p[2] - (w->z0 + dz / len * t);
        d = sqrtf(ox * ox + oz * oz);
        if (d >= bestD) continue;
        n = gevrHouseWallFree(h, i, 0.1f, 0.0f, spans, (int)(sizeof(spans) / sizeof(spans[0])), dir);
        for (k = 0; k < n; k++) onFree |= t >= spans[k][0] && t <= spans[k][1];
        if (!onFree || ox * dir[0] + oz * dir[1] > 0.0f) continue;   /* the room's side of it */
        bestD = d;
        best = i;
        bestT = t;
        bestOut[0] = dir[0];
        bestOut[1] = dir[1];
    }
    if (best >= 0 && wallSpot(h, best, bestT, bestOut, p[1], out)) return 1;
    /* the floor below the hand */
    {
        float mx, mz, dx, dz, len;
        roomMiddle(h, room, &mx, &mz);
        dx = mx - p[0];
        dz = mz - p[2];
        len = sqrtf(dx * dx + dz * dz);
        out->kind = GEVR_STATION_FLOOR;
        out->room = room;
        out->x = out->sx = p[0];
        out->y = floorY;
        out->z = out->sz = p[2];
        out->nx = len > 1e-6f ? dx / len : 0.0f;
        out->nz = len > 1e-6f ? dz / len : 1.0f;
    }
    return 1;
}

static unsigned fnvInt(unsigned hash, int v)
{
    int i;
    for (i = 0; i < 4; i++) {
        hash ^= (unsigned)(v >> (8 * i)) & 255u;
        hash *= 16777619u;
    }
    return hash;
}

static int cm(float metres) { return (int)floorf(metres * 100.0f + 0.5f); }

unsigned gevrHouseSignature(const GevrHouse *h)
{
    unsigned hash = 2166136261u;
    int i, k;
    if (!h) return 0;
    hash = fnvInt(hash, h->roomCount);
    for (i = 0; i < h->roomCount; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        hash = fnvInt(fnvInt(fnvInt(hash, cm(r->floorY)), cm(r->ceilY)), r->polyCount);
        for (k = 0; k < r->polyCount; k++) hash = fnvInt(fnvInt(hash, cm(r->poly[k][0])), cm(r->poly[k][1]));
    }
    hash = fnvInt(hash, h->wallCount);
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        hash = fnvInt(fnvInt(fnvInt(fnvInt(hash, cm(w->x0)), cm(w->z0)), cm(w->x1)), cm(w->z1));
    }
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        if (o->kind == GEVR_HOUSE_BREACH) continue;   /* the round adds those */
        hash = fnvInt(fnvInt(fnvInt(fnvInt(fnvInt(hash, o->kind), cm(o->x0)), cm(o->z0)), cm(o->x1)), cm(o->z1));
    }
    return hash;
}

void gevrHouseStationFormat(const GevrHouseStation *s, char *out, int size)
{
    snprintf(out, (size_t)size, "%d %d %.3f %.3f %.3f %.3f %.3f %.4f %.4f",
             s->kind, s->room, s->x, s->y, s->z, s->sx, s->sz, s->nx, s->nz);
}

int gevrHouseStationParse(const char *line, GevrHouseStation *s)
{
    GevrHouseStation t;
    if (!line || sscanf(line, "%d %d %f %f %f %f %f %f %f", &t.kind, &t.room, &t.x, &t.y, &t.z,
                        &t.sx, &t.sz, &t.nx, &t.nz) != 9) return 0;
    if (t.kind < GEVR_STATION_WALL || t.kind > GEVR_STATION_FLOOR || t.room < 0 || t.room >= GEVR_HOUSE_MAX_ROOMS) return 0;
    if (!isfinite(t.x) || !isfinite(t.y) || !isfinite(t.z) || !isfinite(t.sx) || !isfinite(t.sz)
        || fabsf(t.x) > 1000.0f || fabsf(t.y) > 1000.0f || fabsf(t.z) > 1000.0f) return 0;
    *s = t;
    return 1;
}
