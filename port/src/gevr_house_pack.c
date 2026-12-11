/*
 * The house in a few bytes: see port/include/gevr_house_pack.h.
 *
 *   "GEVH" u8 version u8 rooms u16 walls u16 openings u16 boxes   (12 bytes; counts as written)
 *   rooms:    f32 floorY, f32 ceilY, u8 corners, corners x (f32 x, f32 z)
 *   walls:    u8 room, f32 x0 z0 x1 z1 y0 y1, u8 invisible
 *   openings: u8 room, u8 kind, f32 x0 z0 x1 z1 y0 y1, u8 closed
 *   boxes:    u8 room, u8 label length, the label, f32 cx cz yaw hx hz y0 y1
 *   u8 stairs, each: f32 lo hi x0 z0, u16 nx nz, nx * nz s16 heights in mm (-32768 none)
 * A room index is a byte (GEVR_HOUSE_MAX_ROOMS is 16), -1 written as 255.
 */
#include "gevr_house_pack.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#define PACK_VERSION 1

typedef struct Out { unsigned char *p; int n, max, bad; } Out;
typedef struct In { const unsigned char *p; int n, size, bad; } In;

/* a value a house can have: a number, within GEVR_HOUSE_PACK_REACH of the play space's origin.
 * The one check, as a host packs its house and as each peer reads it */
static int packReaches(float f) { return fabsf(f) <= GEVR_HOUSE_PACK_REACH; }

static void putU8(Out *o, unsigned v)
{
    if (o->n + 1 > o->max) { o->bad = 1; return; }
    if (o->p) o->p[o->n] = (unsigned char)v;   /* none: only counted (gevrHouseInReach) */
    o->n++;
}

static void putU16(Out *o, unsigned v) { putU8(o, v & 0xff); putU8(o, (v >> 8) & 0xff); }

static void putF32(Out *o, float f)
{
    unsigned u;
    if (!packReaches(f)) o->bad = 1;   /* no peer would read it */
    memcpy(&u, &f, 4);
    putU8(o, u & 0xff); putU8(o, (u >> 8) & 0xff); putU8(o, (u >> 16) & 0xff); putU8(o, u >> 24);
}

static void putRoom(Out *o, int room) { putU8(o, room < 0 || room > 254 ? 255u : (unsigned)room); }

static unsigned getU8(In *in)
{
    if (in->n + 1 > in->size) { in->bad = 1; return 0; }
    return in->p[in->n++];
}

static unsigned getU16(In *in) { const unsigned lo = getU8(in); return lo | (getU8(in) << 8); }

static float getF32(In *in)
{
    unsigned u = getU8(in);
    float f;
    u |= getU8(in) << 8;
    u |= getU8(in) << 16;
    u |= (unsigned)getU8(in) << 24;
    memcpy(&f, &u, 4);
    if (!packReaches(f)) in->bad = 1;   /* not a number, or past any house */
    return f;
}

static int getRoom(In *in) { const unsigned r = getU8(in); return r == 255 ? -1 : (int)r; }

int gevrHousePack(const GevrHouse *h, unsigned char *out, int max)
{
    Out o = { out, 0, max, 0 };
    int i, k, openings = 0;
    for (i = 0; i < h->openingCount; i++) openings += h->openings[i].kind != GEVR_HOUSE_BREACH;
    putU8(&o, 'G'); putU8(&o, 'E'); putU8(&o, 'V'); putU8(&o, 'H');
    putU8(&o, PACK_VERSION);
    putU8(&o, (unsigned)h->roomCount);
    putU16(&o, (unsigned)h->wallCount);
    putU16(&o, (unsigned)openings);
    putU16(&o, (unsigned)h->boxCount);
    for (i = 0; i < h->roomCount; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        putF32(&o, r->floorY);
        putF32(&o, r->ceilY);
        putU8(&o, (unsigned)r->polyCount);
        for (k = 0; k < r->polyCount; k++) { putF32(&o, r->poly[k][0]); putF32(&o, r->poly[k][1]); }
    }
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        putRoom(&o, w->room);
        putF32(&o, w->x0); putF32(&o, w->z0); putF32(&o, w->x1); putF32(&o, w->z1);
        putF32(&o, w->y0); putF32(&o, w->y1);
        putU8(&o, w->invisible ? 1u : 0u);
    }
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *op = &h->openings[i];
        if (op->kind == GEVR_HOUSE_BREACH) continue;
        putRoom(&o, op->room);
        putU8(&o, (unsigned)op->kind);
        putF32(&o, op->x0); putF32(&o, op->z0); putF32(&o, op->x1); putF32(&o, op->z1);
        putF32(&o, op->y0); putF32(&o, op->y1);
        putU8(&o, op->closed ? 1u : 0u);
    }
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        const int len = (int)strnlen(b->label, GEVR_HOUSE_LABEL - 1);
        putRoom(&o, b->room);
        putU8(&o, (unsigned)len);
        for (k = 0; k < len; k++) putU8(&o, (unsigned char)b->label[k]);
        putF32(&o, b->cx); putF32(&o, b->cz); putF32(&o, b->yaw); putF32(&o, b->hx); putF32(&o, b->hz);
        putF32(&o, b->y0); putF32(&o, b->y1);
    }
    putU8(&o, (unsigned)h->stairCount);
    for (i = 0; i < h->stairCount; i++) {
        const GevrHouseStair *s = &h->stairs[i];
        putF32(&o, s->lo); putF32(&o, s->hi); putF32(&o, s->x0); putF32(&o, s->z0);
        putU16(&o, (unsigned)s->nx); putU16(&o, (unsigned)s->nz);
        for (k = 0; k < s->nx * s->nz; k++) {
            const float v = s->y[k];
            const long mm = v == v ? lroundf(v * 1000.0f) : -32768L;
            putU16(&o, (unsigned)(mm < -32767L ? -32768L : (mm > 32767L ? 32767L : mm)) & 0xffffu);
        }
    }
    return o.bad ? -1 : o.n;
}

int gevrHouseInReach(const GevrHouse *h)
{
    return gevrHousePack(h, NULL, INT_MAX) >= 0;
}

int gevrHouseUnpack(GevrHouse *h, const unsigned char *data, int size)
{
    In in = { data, 0, size, 0 };
    unsigned rooms, walls, openings, boxes, i;
    gevrHouseFree(h);
    gevrHouseInit(h);
    if (size < 12 || memcmp(data, "GEVH", 4) != 0 || data[4] != PACK_VERSION) return -1;
    in.n = 5;
    rooms = getU8(&in);
    walls = getU16(&in);
    openings = getU16(&in);
    boxes = getU16(&in);
    if (rooms > GEVR_HOUSE_MAX_ROOMS || walls > GEVR_HOUSE_MAX_WALLS || openings > GEVR_HOUSE_MAX_OPENINGS ||
        boxes > GEVR_HOUSE_MAX_BOXES)
        return -1;
    for (i = 0; i < rooms && !in.bad; i++) {
        float xz[GEVR_HOUSE_MAX_POLY * 2];
        const float floorY = getF32(&in), ceilY = getF32(&in);
        const unsigned corners = getU8(&in);
        unsigned k;
        if (corners > GEVR_HOUSE_MAX_POLY) { in.bad = 1; break; }
        for (k = 0; k < corners; k++) { xz[2 * k] = getF32(&in); xz[2 * k + 1] = getF32(&in); }
        if (in.bad || gevrHouseAddRoom(h, floorY, ceilY, xz, (int)corners) < 0) in.bad = 1;
    }
    for (i = 0; i < walls && !in.bad; i++) {
        const int room = getRoom(&in);
        const float x0 = getF32(&in), z0 = getF32(&in), x1 = getF32(&in), z1 = getF32(&in);
        const float y0 = getF32(&in), y1 = getF32(&in);
        const int invisible = (int)getU8(&in);
        if (!in.bad && gevrHouseAddWall(h, room, x0, z0, x1, z1, y0, y1, invisible) < 0) in.bad = 1;
    }
    for (i = 0; i < openings && !in.bad; i++) {
        const int room = getRoom(&in), kind = (int)getU8(&in);
        const float x0 = getF32(&in), z0 = getF32(&in), x1 = getF32(&in), z1 = getF32(&in);
        const float y0 = getF32(&in), y1 = getF32(&in);
        const int closed = (int)getU8(&in), at = in.bad ? -1 : gevrHouseAddOpening(h, room, kind, x0, z0, x1, z1, y0, y1);
        if (at < 0) in.bad = 1;
        else h->openings[at].closed = closed;
    }
    for (i = 0; i < boxes && !in.bad; i++) {
        char label[GEVR_HOUSE_LABEL];
        const int room = getRoom(&in);
        const unsigned len = getU8(&in);
        unsigned k;
        if (len >= GEVR_HOUSE_LABEL) { in.bad = 1; break; }
        for (k = 0; k < len; k++) label[k] = (char)getU8(&in);
        label[len] = 0;
        {
            const float cx = getF32(&in), cz = getF32(&in), yaw = getF32(&in), hx = getF32(&in), hz = getF32(&in);
            const float y0 = getF32(&in), y1 = getF32(&in);
            if (!in.bad && gevrHouseAddBox(h, room, label, cx, cz, yaw, hx, hz, y0, y1) < 0) in.bad = 1;
        }
    }
    {
        const unsigned stairs = getU8(&in);
        if (stairs > GEVR_HOUSE_MAX_STAIRS) in.bad = 1;
        for (i = 0; i < stairs && !in.bad; i++) {
            static float y[GEVR_HOUSE_STAIR_CELLS];
            const float lo = getF32(&in), hi = getF32(&in), x0 = getF32(&in), z0 = getF32(&in);
            const unsigned nx = getU16(&in), nz = getU16(&in);
            unsigned k;
            if (nx * nz > GEVR_HOUSE_STAIR_CELLS) { in.bad = 1; break; }
            for (k = 0; k < nx * nz; k++) {
                const int mm = (int)(short)getU16(&in);
                y[k] = mm == -32768 ? NAN : (float)mm / 1000.0f;
            }
            if (!in.bad && gevrHouseAddStair(h, lo, hi, x0, z0, (int)nx, (int)nz, y) < 0) in.bad = 1;
        }
    }
    if (in.bad || in.n != size) {
        gevrHouseFree(h);
        gevrHouseInit(h);
        return -1;
    }
    return 0;
}
