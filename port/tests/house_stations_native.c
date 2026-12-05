/* port/src/gevr_house_stations.c: where Horde's wall buys and box stand in the scanned home
 * (docs/house-mixed-reality.md, step 6), on the test house (house_fixture.inc.h) with its
 * breaches and a kitchen table: on clear walls and table tops, spread over the rooms, and
 * where one lands when a player puts it down somewhere else. */
#include "gevr_house_breach.h"
#include "gevr_house_stations.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

static void buildWithTable(GevrHouse *h)
{
    build(h, 1);
    gevrHouseBreachSites(h, GEVR_HOUSE_BREACH_MAX);
    gevrHouseAddBox(h, 1, "TABLE", 6.5f, 2.0f, 0.3f, 0.6f, 0.4f, 0.0f, 0.75f);
}

/* the distance from (x, z) to the nearest visible wall of the room, along the floor */
static float wallDist(const GevrHouse *h, int room, float x, float z)
{
    float best = 1e9f;
    int i;
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        const float dx = w->x1 - w->x0, dz = w->z1 - w->z0, len2 = dx * dx + dz * dz;
        float t, px, pz, d;
        if (w->room != room || w->invisible) continue;
        t = ((x - w->x0) * dx + (z - w->z0) * dz) / len2;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        px = w->x0 + dx * t - x;
        pz = w->z0 + dz * t - z;
        d = sqrtf(px * px + pz * pz);
        if (d < best) best = d;
    }
    return best;
}

static float dist3(const GevrHouseStation *a, const GevrHouseStation *b)
{
    const float dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

int main(void)
{
    GevrHouse h;
    GevrHouseStation spots[GEVR_HOUSE_STATION_SPOTS], s;
    int n, i, j, tables = 0, walls = 0, floors = 0, box[4], wall[8], used;
    unsigned rooms = 0;
    buildWithTable(&h);
    n = gevrHouseStationSpots(&h, spots, GEVR_HOUSE_STATION_SPOTS);
    printf("house_stations_native: %d spots\n", n);
    CHECK(n >= 8);
    for (i = 0; i < n; i++) {
        const GevrHouseStation *p = &spots[i];
        const float floorY = h.rooms[p->room].floorY;
        printf("  spot %d: %s in room %d at %.2f %.2f %.2f, stand %.2f %.2f\n", i,
               p->kind == GEVR_STATION_WALL ? "wall" : p->kind == GEVR_STATION_TABLE ? "table" : "floor",
               p->room, p->x, p->y, p->z, p->sx, p->sz);
        CHECK(gevrHousePointInRoom(&h, p->room, p->sx, p->sz));
        CHECK(fabsf(p->nx * p->nx + p->nz * p->nz - 1.0f) < 1e-3f);
        rooms |= 1u << p->room;
        if (p->kind == GEVR_STATION_WALL) {
            walls++;
            CHECK(fabsf(p->y - (floorY + GEVR_HOUSE_STATION_HEIGHT)) < 1e-3f);
            CHECK(fabsf(wallDist(&h, p->room, p->x, p->z) - GEVR_HOUSE_STATION_OFF) < 0.02f);
            CHECK(wallDist(&h, p->room, p->sx, p->sz) > 0.5f);   /* a corner's other wall is nearer */
            /* clear of every door, window and breach on its floor */
            for (j = 0; j < h.openingCount; j++) {
                const GevrHouseOpening *o = &h.openings[j];
                const float ex = o->x1 - o->x0, ez = o->z1 - o->z0, len = sqrtf(ex * ex + ez * ez);
                const float t = ((p->x - o->x0) * ex + (p->z - o->z0) * ez) / len;
                const float off = fabsf((p->x - o->x0) * ez - (p->z - o->z0) * ex) / len;
                if (fabsf(h.rooms[o->room].floorY - floorY) > 0.5f || off > GEVR_HOUSE_STATION_OFF + 0.1f) continue;
                CHECK(t < -0.3f + 1e-3f || t > len + 0.3f - 1e-3f);
            }
            /* not behind the couch (room 0, against z 4, x 0.5..2.5) nor under the shelf (room 1,
             * against x 8, z 1.2..2.8) */
            CHECK(!(p->room == 0 && p->z > 3.5f && p->x > 0.3f && p->x < 2.7f));
            CHECK(!(p->room == 1 && p->x > 7.5f && p->z > 1.0f && p->z < 3.0f));
        } else if (p->kind == GEVR_STATION_FLOOR) {
            /* the open floor: clear of the walls and the furniture, its own spot to stand on */
            floors++;
            CHECK(fabsf(p->y - floorY) < 1e-3f && p->sx == p->x && p->sz == p->z);
            CHECK(wallDist(&h, p->room, p->x, p->z) >= 0.8f - 1e-3f);
            CHECK(!(p->room == 0 && fabsf(p->x - 1.5f) < 1.0f + 0.5f && fabsf(p->z - 3.4f) < 0.45f + 0.5f));
        } else {
            CHECK(p->kind == GEVR_STATION_TABLE);
            tables++;
            /* the kitchen table's top, not the couch, the bed or the rug */
            CHECK(p->room == 1 && fabsf(p->x - 6.5f) < 1e-3f && fabsf(p->z - 2.0f) < 1e-3f && fabsf(p->y - 0.75f) < 1e-3f);
            CHECK(sqrtf((p->sx - 6.5f) * (p->sx - 6.5f) + (p->sz - 2.0f) * (p->sz - 2.0f)) > 0.8f);
        }
    }
    CHECK(tables == 1 && walls >= 6 && floors >= 4);
    /* in that order: walls, tables, floor */
    for (i = 1; i < n; i++) CHECK(spots[i].kind >= spots[i - 1].kind);
    CHECK(rooms == 7u);   /* every room has one: upstairs too */
    /* the same house, the same spots */
    {
        GevrHouse again;
        GevrHouseStation more[GEVR_HOUSE_STATION_SPOTS];
        buildWithTable(&again);
        CHECK(gevrHouseStationSpots(&again, more, GEVR_HOUSE_STATION_SPOTS) == n);
        CHECK(!memcmp(more, spots, sizeof(spots[0]) * (size_t)n));
        gevrHouseFree(&again);
    }
    /* spread: the box on the table first, then the floor; the wall buys on walls; every
     * station its own spot, apart */
    used = gevrHouseStationsPick(spots, n, ~0u, box, 4, wall, 8);
    printf("house_stations_native: %d spots used\n", used);
    CHECK(used == 12);
    CHECK(spots[box[0]].kind == GEVR_STATION_TABLE);
    for (i = 1; i < 4; i++) CHECK(spots[box[i]].kind == GEVR_STATION_FLOOR);
    /* the wall buys on walls while there are walls apart enough, then the floor */
    for (i = 0, j = 0; i < 8; i++) j += spots[wall[i]].kind == GEVR_STATION_WALL;
    CHECK(j >= 6);
    for (i = 1; i < 8; i++) CHECK(spots[wall[i]].kind >= spots[wall[i - 1]].kind);
    for (i = 0; i < 12; i++) {
        const int a = i < 4 ? box[i] : wall[i - 4];
        CHECK(a >= 0 && a < n);
        for (j = 0; j < i; j++) {
            const int b = j < 4 ? box[j] : wall[j - 4];
            if (a != b) CHECK(dist3(&spots[a], &spots[b]) >= 1.2f - 1e-3f);
            if (used >= 12) CHECK(a != b);
        }
    }
    /* only the rooms asked for: not upstairs (no stairs reach it yet) */
    CHECK(gevrHouseStationsPick(spots, n, 3u, box, 4, wall, 8) > 0);
    for (i = 0; i < 4; i++) CHECK(spots[box[i]].room != 2);
    for (i = 0; i < 8; i++) CHECK(spots[wall[i]].room != 2);
    CHECK(gevrHouseStationsPick(spots, n, 0u, box, 4, wall, 8) == 0);
    /* putting one down: on the table under the hand, */
    {
        const float p[3] = { 6.6f, 0.9f, 1.9f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_TABLE && fabsf(s.y - 0.75f) < 1e-3f);
        CHECK(fabsf(s.x - 6.6f) < 1e-3f && gevrHousePointInRoom(&h, 1, s.sx, s.sz));
    }
    /* on the kitchen's far wall within reach, at the hand's height, */
    {
        const float p[3] = { 7.75f, 1.4f, 0.8f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_WALL && s.room == 1);
        CHECK(fabsf(s.x - (8.0f - GEVR_HOUSE_STATION_OFF)) < 1e-3f && fabsf(s.z - 0.8f) < 1e-3f && fabsf(s.y - 1.4f) < 1e-3f);
        CHECK(s.nx < -0.99f && fabsf(s.sx - (8.0f - GEVR_HOUSE_STATION_STAND)) < 1e-3f);
    }
    /* not on a breach, shut or not (the kitchen's, x 6.01..7.11 along z 0): the floor */
    {
        const float p[3] = { 6.5f, 1.4f, 0.25f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_FLOOR && s.room == 1);
    }
    /* never on a window: the floor under it instead, */
    {
        const float p[3] = { 6.8f, 1.4f, 3.8f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_FLOOR && fabsf(s.y) < 1e-3f);
    }
    /* the floor in the open, the rug no table, */
    {
        const float p[3] = { 3.5f, 1.0f, 2.0f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_FLOOR && s.room == 0 && fabsf(s.y) < 1e-3f);
    }
    /* the upstairs wall, on its floor, */
    {
        const float p[3] = { 4.0f, 3.9f, 0.3f };
        CHECK(gevrHouseStationDrop(&h, p, &s) && s.kind == GEVR_STATION_WALL && s.room == 2 && fabsf(s.y - 3.9f) < 1e-3f);
    }
    /* and nowhere outside the house */
    {
        const float p[3] = { 20.0f, 1.0f, 20.0f };
        CHECK(!gevrHouseStationDrop(&h, p, &s));
    }
    /* moved stations are kept for their scan: the same signature for the same house, its
     * breaches aside; another for a moved wall */
    {
        GevrHouse other;
        build(&other, 1);
        CHECK(gevrHouseSignature(&other) == gevrHouseSignature(&h));
        other.walls[0].x1 += 0.2f;
        CHECK(gevrHouseSignature(&other) != gevrHouseSignature(&h));
        gevrHouseFree(&other);
    }
    /* the text form */
    {
        char line[160];
        GevrHouseStation back;
        gevrHouseStationFormat(&spots[box[0]], line, sizeof(line));
        CHECK(gevrHouseStationParse(line, &back));
        CHECK(back.kind == spots[box[0]].kind && back.room == spots[box[0]].room && fabsf(back.x - spots[box[0]].x) < 1e-3f);
        CHECK(!gevrHouseStationParse("garbage", &back) && !gevrHouseStationParse("7 0 0 0 0 0 0 0 1", &back));
        CHECK(!gevrHouseStationParse("0 0 nan 0 0 0 0 0 1", &back));
    }
    gevrHouseFree(&h);
    if (s_failed) return 1;
    printf("house_stations_native: ok\n");
    return 0;
}
