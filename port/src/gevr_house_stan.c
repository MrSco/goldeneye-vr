/*
 * The scanned home as GoldenEye collision tiles: see port/include/gevr_house_stan.h.
 */
#include "gevr_house_stan.h"
#include "gevr_stage.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STAN_TILE_BYTES  32        /* a triangle: 8-byte header, three 8-byte points */
#define STAN_LIMIT       32000     /* inside s16, with a little to spare */
#define STAN_GAP_CM      2000.0f   /* between the level and the house */
#define STAN_SHADE       0x0FFF    /* full light (0 would draw guards dark) */
#define STAN_TRIANGLE    0x3012    /* three points; its triple is points 0, 1, 2 */
#define STAN_ID_HOUSE    0x7F      /* the house's tile names: 0x7Fnnnn (bit 23 is a walk mark) */

static uint16_t get16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void put16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }

int gevrStanInfo(const uint8_t *data, size_t size, GevrStanInfo *info)
{
    const struct gevrStanPrefix *prefix = (const struct gevrStanPrefix *)(const void *)data;
    const uint8_t *first;
    size_t at;
    int j;
    memset(info, 0, sizeof(*info));
    info->maxRoom = -1;
    for (j = 0; j < 3; j++) { info->min[j] = INT16_MAX; info->max[j] = INT16_MIN; }
    if (size < sizeof(*prefix)) return -1;
    first = (const uint8_t *)prefix->firstroom;
    if (first < data || first >= data + size) return -1;
    at = (size_t)(first - data);
    info->first = at;
    for (;;) {
        uint32_t word;
        int points, k;
        if (at + 8 > size) return -1;
        memcpy(&word, data + at, 4);
        if (word == 0) break;
        points = (get16(data + at + 6) >> 12) & 0xF;
        if (points > 10 || at + 8 + 8 * (size_t)(points < 3 ? 3 : points) > size) return -1;
        if (data[at + 3] > info->maxRoom) info->maxRoom = data[at + 3];
        for (k = 0; k < points; k++)
            for (j = 0; j < 3; j++) {
                const int16_t v = (int16_t)get16(data + at + 8 + 8 * k + 2 * j);
                if (v < info->min[j]) info->min[j] = v;
                if (v > info->max[j]) info->max[j] = v;
            }
        info->tiles++;
        at += 8 + 8 * (size_t)(points < 3 ? 3 : points);
    }
    info->end = at;
    if (!info->tiles) for (j = 0; j < 3; j++) info->min[j] = info->max[j] = 0;
    return 0;
}

int gevrHouseStanRoom(const GevrHouseStanPlace *place, int r)
{
    if (r < 0) r = 0;
    if (r >= place->rooms) r = place->rooms - 1;
    return place->firstRoom + r;
}

float gevrHousePlaceCm(const GevrHouseStanPlace *place)
{
    return place->cm > 0.0f ? place->cm : 100.0f;
}

void gevrHouseToWorld(const GevrHouseStanPlace *place, const float house[3], float world[3])
{
    const float cm = gevrHousePlaceCm(place);
    int j;
    for (j = 0; j < 3; j++) world[j] = place->origin[j] + cm * house[j];
}

void gevrHouseFromWorld(const GevrHouseStanPlace *place, const float world[3], float house[3])
{
    const float per = 1.0f / gevrHousePlaceCm(place);
    int j;
    for (j = 0; j < 3; j++) house[j] = (world[j] - place->origin[j]) * per;
}

int gevrHouseStanPlan(const GevrHouse *h, const GevrStanInfo *info, float levelScale, int bgRooms,
                      GevrHouseStanPlace *place)
{
    return gevrHouseStanPlanScaled(h, info, levelScale, bgRooms, 100.0f, place);
}

int gevrHouseStanPlanScaled(const GevrHouse *h, const GevrStanInfo *info, float levelScale, int bgRooms,
                            float cm, GevrHouseStanPlace *place)
{
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    int r, k, side;
    memset(place, 0, sizeof(*place));
    if (h->roomCount < 1 || levelScale <= 0.0f || cm <= 0.0f) return -1;
    place->levelScale = levelScale;
    place->cm = cm;
    place->firstRoom = info->maxRoom + 1 > bgRooms + 1 ? info->maxRoom + 1 : bgRooms + 1;
    place->rooms = GEVR_STAN_ROOM_LIMIT - place->firstRoom;
    if (place->rooms > h->roomCount) place->rooms = h->roomCount;
    if (place->rooms < 1) return -1;

    /* the house's footprint in stan units, a metre round it for the stubs */
    for (r = 0; r < h->roomCount; r++)
        for (k = 0; k < h->rooms[r].polyCount; k++) {
            if (h->rooms[r].poly[k][0] < lo[0]) lo[0] = h->rooms[r].poly[k][0];
            if (h->rooms[r].poly[k][0] > hi[0]) hi[0] = h->rooms[r].poly[k][0];
            if (h->rooms[r].poly[k][1] < lo[1]) lo[1] = h->rooms[r].poly[k][1];
            if (h->rooms[r].poly[k][1] > hi[1]) hi[1] = h->rooms[r].poly[k][1];
        }
    for (k = 0; k < 2; k++) { lo[k] = (lo[k] - 1.0f) * cm * levelScale; hi[k] = (hi[k] + 1.0f) * cm * levelScale; }

    /* beside the level: +x, -x, +z, -z, the first the house fits in */
    for (side = 0; side < 4; side++) {
        const int axis = side < 2 ? 0 : 2, other = side < 2 ? 2 : 0;
        const int ha = side < 2 ? 0 : 1, ho = side < 2 ? 1 : 0;
        const float gap = STAN_GAP_CM * levelScale;
        float o[3] = { 0, 0, 0 };
        if (side % 2 == 0) o[axis] = (float)info->max[axis] + gap - lo[ha];
        else               o[axis] = (float)info->min[axis] - gap - hi[ha];
        o[other] = 0.5f * ((float)info->min[other] + (float)info->max[other]) - 0.5f * (lo[ho] + hi[ho]);
        o[axis] = floorf(o[axis] + 0.5f);
        o[other] = floorf(o[other] + 0.5f);
        if (o[axis] + lo[ha] < -STAN_LIMIT || o[axis] + hi[ha] > STAN_LIMIT
            || o[other] + lo[ho] < -STAN_LIMIT || o[other] + hi[ho] > STAN_LIMIT) continue;
        for (k = 0; k < 3; k++) place->origin[k] = o[k] / levelScale;
        return 0;
    }
    return -1;
}

typedef struct StanOrder { int floor, tri, room, seq; } StanOrder;

static int stanOrderCmp(const void *a, const void *b)
{
    const StanOrder *x = (const StanOrder *)a, *y = (const StanOrder *)b;
    if (x->room != y->room) return x->room < y->room ? -1 : 1;
    return x->seq < y->seq ? -1 : (x->seq > y->seq);
}

static int stanUnit(const GevrHouseStanPlace *place, int axis, float metres, int16_t *out)
{
    const float u = floorf((place->origin[axis] + gevrHousePlaceCm(place) * metres) * place->levelScale + 0.5f);
    if (u < -STAN_LIMIT || u > STAN_LIMIT) return -1;
    *out = (int16_t)u;
    return 0;
}

size_t gevrHouseStanAppend(uint8_t *data, size_t size, size_t capacity,
                           const GevrHouseTiles *floors, int floorCount,
                           const GevrHouseStanPlace *place, size_t *tileOffsets)
{
    GevrStanInfo info;
    StanOrder *order;
    int *slotOf, *floorBase;
    uint8_t *tiles;
    int total = 0, f, i, n;
    size_t added, tail;
    if (gevrStanInfo(data, size, &info) != 0 || floorCount < 0 || place->rooms < 1) return 0;
    for (f = 0; f < floorCount; f++) total += floors[f].count;
    if (total == 0) return size;
    added = (size_t)total * STAN_TILE_BYTES;
    tail = size - info.end;   /* the end marker and anything after it */
    if (size + added > capacity) return 0;
    /* every link reaches: 16 bits of 8-byte steps from 128 bytes before the first tile */
    if ((info.end + added - info.first + 0x80) / 8 > 0xFFFF) return 0;
    if (total > 0xFFFF) return 0;

    order = (StanOrder *)malloc(sizeof(*order) * (size_t)total);
    slotOf = (int *)malloc(sizeof(int) * (size_t)total);
    floorBase = (int *)malloc(sizeof(int) * (size_t)(floorCount + 1));
    tiles = (uint8_t *)calloc((size_t)total, STAN_TILE_BYTES);
    if (!order || !slotOf || !floorBase || !tiles) { free(order); free(slotOf); free(floorBase); free(tiles); return 0; }

    /* one run of tiles per room id, as GoldenEye's room table needs */
    for (f = 0, n = 0; f < floorCount; f++) {
        floorBase[f] = n;
        for (i = 0; i < floors[f].count; i++, n++) {
            order[n].floor = f;
            order[n].tri = i;
            order[n].room = gevrHouseStanRoom(place, floors[f].tris[i].room);
            order[n].seq = n;
        }
    }
    floorBase[floorCount] = n;
    qsort(order, (size_t)total, sizeof(*order), stanOrderCmp);
    for (n = 0; n < total; n++) slotOf[order[n].seq] = n;

    for (n = 0; n < total; n++) {
        const GevrHouseTri *t = &floors[order[n].floor].tris[order[n].tri];
        uint8_t *d = tiles + (size_t)n * STAN_TILE_BYTES;
        /* clockwise seen from above (GoldenEye's inside is right of each edge): p0, p2, p1,
         * and edge k of the tile is edge 2 - k of the triangle */
        static const int pick[3] = { 0, 2, 1 };
        int k;
        put16(d + 0, (uint16_t)((STAN_ID_HOUSE << 8) | ((unsigned)n >> 8)));
        d[2] = (uint8_t)(n & 0xFF);
        d[3] = (uint8_t)order[n].room;
        put16(d + 4, STAN_SHADE);
        put16(d + 6, STAN_TRIANGLE);
        for (k = 0; k < 3; k++) {
            const float *p = t->p[pick[k]];
            /* across the edge: a triangle of this floor, else another floor's (a stair's foot
             * or top, a landing's doorway: gevrHouseTilesCrossLink) */
            const int link = t->link[2 - k] >= 0 ? floorBase[order[n].floor] + t->link[2 - k]
                           : t->xfloor[2 - k] >= 0 && t->xfloor[2 - k] < floorCount ? floorBase[t->xfloor[2 - k]] + t->xlink[2 - k]
                           : -1;
            int16_t x, y, z;
            uint16_t l = 0;
            if (stanUnit(place, 0, p[0], &x) || stanUnit(place, 1, p[1], &y) || stanUnit(place, 2, p[2], &z)) {
                free(order); free(slotOf); free(floorBase); free(tiles);
                return 0;
            }
            if (link >= 0) {
                const size_t at = info.end + (size_t)slotOf[link] * STAN_TILE_BYTES;
                l = (uint16_t)((at - info.first + 0x80) >> 3);
            }
            put16(d + 8 + 8 * k + 0, (uint16_t)x);
            put16(d + 8 + 8 * k + 2, (uint16_t)y);
            put16(d + 8 + 8 * k + 4, (uint16_t)z);
            put16(d + 8 + 8 * k + 6, l);
        }
    }

    memmove(data + info.end + added, data + info.end, tail);
    memcpy(data + info.end, tiles, added);
    if (tileOffsets)
        for (n = 0; n < total; n++) tileOffsets[n] = info.end + (size_t)slotOf[n] * STAN_TILE_BYTES;
    free(order); free(slotOf); free(floorBase); free(tiles);
    return size + added;
}
