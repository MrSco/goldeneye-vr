/* port/src/gevr_house_spot.c: where the house stands in a level, found in the level's own
 * collision tiles (docs/house-mixed-reality.md, step 10). Built by test_house.py. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gevr_stage.h"
#include "gevr_house_spot.h"

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

/* a raw (ROM, big-endian) stan of the tiles given: each a polygon of points (x, y, z), room,
 * no links (every edge a wall); converted as the game converts it */
typedef struct RawTile { int room, n; int p[6][3]; } RawTile;

static size_t rawStan(unsigned char *buf, size_t capacity, const RawTile *tiles, int count, float mul)
{
    unsigned char *p = buf;
    int t, k, j;
    memset(buf, 0, capacity);
    p[7] = 12;   /* the tiles at 12 */
    p += 12;
    for (t = 0; t < count; t++) {
        const unsigned flags = (unsigned)tiles[t].n << 12;
        p[0] = 0x00; p[1] = (unsigned char)(t >> 8); p[2] = (unsigned char)t; p[3] = (unsigned char)tiles[t].room;
        p[4] = 0x0F; p[5] = 0xFF; p[6] = (unsigned char)(flags >> 8); p[7] = (unsigned char)flags;
        for (k = 0; k < tiles[t].n; k++)
            for (j = 0; j < 3; j++) {
                const short v = (short)floorf((float)tiles[t].p[k][j] * mul + 0.5f);
                p[8 + 8 * k + 2 * j] = (unsigned char)((unsigned short)v >> 8);
                p[8 + 8 * k + 2 * j + 1] = (unsigned char)v;
            }
        p += 8 + 8 * tiles[t].n;
    }
    p += 8;   /* the end marker (and a word past it, as a ROM stan has) */
    return gevrConvertStan(buf, (size_t)(p - buf), capacity);
}

typedef struct Built {
    GevrHouse h;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int floorCount;
} Built;

static void buildHouse(Built *b)
{
    int l;
    memset(b, 0, sizeof(*b));
    build(&b->h, 1);
    b->floorCount = gevrHouseFloorLevels(&b->h, b->levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < b->floorCount; l++) CHECK(gevrHouseTilesBuild(&b->floors[l], &b->h, b->levels[l]) == 0);
}

/* the fixture's ways out: the front door (z 0, out -z) and the kitchen window (z 4, out +z) */
static const GevrHouseSpotWay s_ways[2] = { { { 1.45f, 0.0f, 0.0f }, { 0.0f, -1.0f } },
                                            { { 6.75f, 0.9f, 4.0f }, { 0.0f, 1.0f } } };

static int find(const Built *b, const RawTile *tiles, int count, float scale, GevrHouseSpot *spot)
{
    static unsigned char buf[1 << 16];
    GevrStanInfo info;
    const size_t size = rawStan(buf, sizeof(buf), tiles, count, scale);
    CHECK(size > 0);
    CHECK(gevrStanInfo(buf, size, &info) == 0);
    return gevrHouseSpotFind(buf, &info, scale, &b->h, b->floors, b->levels, b->floorCount, 100.0f, s_ways, 2, spot);
}

/* every corner of the house's floors (its stub out of the front door too), in world cm,
 * inside x0..x1, z0..z1 */
static int inside(const Built *b, const GevrHouseSpot *spot, float x0, float x1, float z0, float z1)
{
    int f, t, v, stub = 0;
    for (f = 0; f < b->floorCount; f++)
        for (t = 0; t < b->floors[f].count; t++) {
            stub |= b->floors[f].tris[t].kind == GEVR_TRI_STUB;
            for (v = 0; v < 3; v++) {
                const float x = spot->origin[0] + 100.0f * b->floors[f].tris[t].p[v][0];
                const float z = spot->origin[2] + 100.0f * b->floors[f].tris[t].p[v][2];
                if (x < x0 || x > x1 || z < z0 || z > z1) {
                    fprintf(stderr, "  corner %.0f %.0f outside %.0f..%.0f, %.0f..%.0f\n", x, z, x0, x1, z0, z1);
                    return 0;
                }
            }
        }
    CHECK(stub);   /* the front door's stub is part of the footprint */
    return 1;
}

static int hasRoom(const GevrHouseSpot *spot, int room)
{
    int k;
    for (k = 0; k < spot->roomCount; k++)
        if (spot->rooms[k] == room) return 1;
    return 0;
}

int main(void)
{
    static Built b;
    GevrHouseSpot spot, again;
    /* a small room (A, 9 m square), a big open floor (B, 30 m) with a floor over its west half
     * (C, 3.5 m up: inside the house's height), and a slope (D, 2 m a 10 m) */
    static const RawTile level[] = {
        { 1, 4, { { 0, 0, 0 }, { 0, 0, 900 }, { 900, 0, 900 }, { 900, 0, 0 } } },
        { 2, 4, { { 2000, 0, 0 }, { 2000, 0, 3000 }, { 5000, 0, 3000 }, { 5000, 0, 0 } } },
        { 3, 4, { { 2000, 350, 0 }, { 2000, 350, 3000 }, { 3500, 350, 3000 }, { 3500, 350, 0 } } },
        { 4, 4, { { 6000, 0, 0 }, { 6000, 0, 3000 }, { 9000, 600, 3000 }, { 9000, 600, 0 } } },
    };
    static const RawTile slope[] = {
        { 4, 4, { { 6000, 0, 0 }, { 6000, 0, 3000 }, { 9000, 600, 3000 }, { 9000, 600, 0 } } },
    };
    static const RawTile overhang[] = {
        /* B with the floor over it reaching all of it, 4 m up: no open spot anywhere */
        { 2, 4, { { 2000, 0, 0 }, { 2000, 0, 3000 }, { 5000, 0, 3000 }, { 5000, 0, 0 } } },
        { 3, 4, { { 2000, 400, 0 }, { 2000, 400, 3000 }, { 5000, 400, 3000 }, { 5000, 400, 0 } } },
        /* a floor high over it (8 m: over the house's 5.3 m and its headroom) does not count */
        { 5, 4, { { 0, 800, 0 }, { 0, 800, 900 }, { 900, 800, 900 }, { 900, 800, 0 } } },
        { 6, 4, { { 0, 0, 0 }, { 0, 0, 900 }, { 900, 0, 900 }, { 900, 0, 0 } } },
    };
    buildHouse(&b);
    CHECK(b.floorCount == 2);

    /* the open spot: on B, off C's shadow and its edge (a wall at C's height), off B's own edge */
    CHECK(find(&b, level, 4, 1.0f, &spot) == 0);
    printf("spot: found %d strict %d at %.0f %.0f %.0f, ground %d, score %d, %d rooms\n", spot.found, spot.strict,
           spot.origin[0], spot.origin[1], spot.origin[2], spot.ground, spot.score, spot.roomCount);
    CHECK(spot.found && spot.strict);
    CHECK(inside(&b, &spot, 3500.0f, 5000.0f, 0.0f, 3000.0f));
    CHECK(spot.ground == 0 && fabsf(spot.origin[1]) < 0.5f);   /* the lowest floor on the ground */
    CHECK(hasRoom(&spot, 2) && !hasRoom(&spot, 3) && !hasRoom(&spot, 4) && !hasRoom(&spot, 1));
    /* the same level, the same spot (every machine finds the one the host does) */
    CHECK(find(&b, level, 4, 1.0f, &again) == 0);
    CHECK(memcmp(&spot, &again, sizeof(spot)) == 0);
    /* a scan whose lowest floor is 1 m up its own space (a headset's floor not at 0): that floor
     * on the ground all the same */
    {
        static Built raised;
        int l, r;
        raised = b;
        for (l = 0; l < raised.floorCount; l++) raised.levels[l] += 1.0f;
        for (r = 0; r < raised.h.roomCount; r++) { raised.h.rooms[r].floorY += 1.0f; raised.h.rooms[r].ceilY += 1.0f; }
        CHECK(find(&raised, level, 4, 1.0f, &again) == 0);
        printf("raised: found %d at %.0f %.0f %.0f\n", again.found, again.origin[0], again.origin[1], again.origin[2]);
        CHECK(again.found && again.ground == 0 && fabsf(again.origin[1] + 100.0f) < 0.5f);
    }
    /* at another level scale (stan units 0.5 a world cm): the same place in world cm */
    CHECK(find(&b, level, 4, 0.5f, &again) == 0);
    printf("spot at scale 0.5: %.0f %.0f %.0f\n", again.origin[0], again.origin[1], again.origin[2]);
    CHECK(again.found && again.strict);
    CHECK(inside(&b, &again, 3500.0f, 5000.0f, 0.0f, 3000.0f));

    /* only a slope: no flat spot; the least bad one still stands somewhere on it */
    CHECK(find(&b, slope, 1, 1.0f, &spot) == 0);
    printf("slope: found %d strict %d at %.0f %.0f %.0f\n", spot.found, spot.strict, spot.origin[0], spot.origin[1], spot.origin[2]);
    CHECK(spot.found && !spot.strict);

    /* a floor 4 m over the open one: no spot under it (the small room under a high floor is too
     * small for the house, 9 m less its walls); the house stands on the upper floor instead */
    CHECK(find(&b, overhang, 4, 1.0f, &spot) == 0);
    printf("overhang: found %d strict %d at %.0f %.0f %.0f\n", spot.found, spot.strict, spot.origin[0], spot.origin[1], spot.origin[2]);
    CHECK(spot.found && spot.strict && spot.ground == 400 && fabsf(spot.origin[1] - 400.0f) < 0.5f);
    CHECK(hasRoom(&spot, 3) && !hasRoom(&spot, 2));
    /* the upper floor cut to a strip (x 20..24 m): the open floor past it, the house's 5.3 m
     * clear of the strip's edge */
    {
        RawTile cut[4];
        memcpy(cut, overhang, sizeof(cut));
        cut[1].p[2][0] = cut[1].p[3][0] = 2400;
        CHECK(find(&b, cut, 4, 1.0f, &spot) == 0);
        printf("cut overhang: found %d strict %d at %.0f %.0f %.0f\n", spot.found, spot.strict, spot.origin[0], spot.origin[1], spot.origin[2]);
        CHECK(spot.found && spot.strict && spot.ground == 0);
        CHECK(inside(&b, &spot, 2500.0f, 5000.0f, 0.0f, 3000.0f));
    }

    /* two rooms side by side, a wall between them (their shared edge links to nothing): the
     * house stands in one, not across the wall */
    {
        static const RawTile walled[] = {
            { 7, 4, { { 0, 0, 0 }, { 0, 0, 1100 }, { 1100, 0, 1100 }, { 1100, 0, 0 } } },
            { 8, 4, { { 1100, 0, 0 }, { 1100, 0, 1100 }, { 2200, 0, 1100 }, { 2200, 0, 0 } } },
        };
        CHECK(find(&b, walled, 2, 1.0f, &spot) == 0);
        printf("walled: found %d strict %d at %.0f %.0f %.0f\n", spot.found, spot.strict, spot.origin[0], spot.origin[1], spot.origin[2]);
        CHECK(spot.found && spot.strict);
        CHECK(inside(&b, &spot, 0.0f, 1100.0f, 0.0f, 1100.0f) || inside(&b, &spot, 1100.0f, 2200.0f, 0.0f, 1100.0f));
    }
    /* no open spot: the least bad is the flat room a little too small for the house, not the
     * slope (every cell of it off the ground) */
    {
        static const RawTile tight[] = {
            { 4, 4, { { 6000, 0, 0 }, { 6000, 0, 3000 }, { 9000, 600, 3000 }, { 9000, 600, 0 } } },
            { 9, 4, { { 0, 0, 0 }, { 0, 0, 700 }, { 900, 0, 700 }, { 900, 0, 0 } } },
        };
        CHECK(find(&b, tight, 2, 1.0f, &spot) == 0);
        printf("tight: found %d strict %d at %.0f %.0f %.0f\n", spot.found, spot.strict, spot.origin[0], spot.origin[1], spot.origin[2]);
        CHECK(spot.found && !spot.strict && spot.ground == 0 && hasRoom(&spot, 9) && spot.origin[0] < 2000.0f);
    }

    /* nothing to stand on */
    {
        GevrStanInfo info;
        memset(&info, 0, sizeof(info));
        CHECK(gevrHouseSpotFind(NULL, &info, 1.0f, &b.h, b.floors, b.levels, b.floorCount, 100.0f, s_ways, 2, &spot) == 0);
        CHECK(!spot.found);
    }
    if (s_failed) {
        fprintf(stderr, "%d checks failed\n", s_failed);
        return 1;
    }
    printf("house_spot_native: all passed\n");
    return 0;
}
