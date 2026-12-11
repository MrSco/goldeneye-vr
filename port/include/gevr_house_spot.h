/*
 * Where the house stands in the level (docs/house-mixed-reality.md, step 10 part 1).
 *
 * The house's tiles sit beside the level (gevr_house_stan.c), but what is seen out of its
 * windows, doors and breaches is the level around one spot of it, the same through every
 * opening (owner, 2026-12-08: "it doesn't look like you place the house space inside of a
 * level; it looks like the windows and doors are drawing their own views"). The spot is
 * found in the level's own collision tiles: the house's footprint (every floor's tiles,
 * the stubs out of its doors with them) over one open, flat floor, no wall of the level
 * and no floor above it inside the house's height, its lowest floor on that ground. Of
 * those, the one with the most open floor round it and outside its ways out.
 *
 * All in whole stan units on a grid, so every machine that loads the same level and house
 * finds the same spot (a client draws what the host does, with nothing sent).
 */
#ifndef GEVR_HOUSE_SPOT_H
#define GEVR_HOUSE_SPOT_H
#include <stddef.h>
#include <stdint.h>
#include "gevr_house.h"
#include "gevr_house_stan.h"
#include "gevr_house_tiles.h"
#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_SPOT_ROOMS 32   /* the level rooms under and round it */
#define GEVR_HOUSE_SPOT_WAYS  32

/* a way out of the house (a door or window out, a breach): its bottom middle and the way out
 * (house metres, a horizontal unit vector) */
typedef struct GevrHouseSpotWay {
    float mid[3];
    float out[2];
} GevrHouseSpotWay;

typedef struct GevrHouseSpot {
    int   found;       /* 0: no spot (the view falls back to none) */
    int   strict;      /* 1: every cell of the footprint open and flat; 0: the least bad */
    float origin[3];   /* world cm: where the house's (0, 0, 0) stands in the level */
    int   ground;      /* stan units: the level floor its lowest floor stands on */
    int   score;
    int   cell;        /* the grid's cell (stan units) */
    int   rooms[GEVR_HOUSE_SPOT_ROOMS], roomCount;   /* the level's rooms under it and round it */
} GevrHouseSpot;

/* The spot for the house's floors (floorCount floors at levels[], house metres; cm world cm
 * per house metre) in the converted stan data (info: gevrStanInfo of it before the house's
 * tiles went in), with its ways out. 0 (spot->found tells), or -1 (no memory). */
int gevrHouseSpotFind(const uint8_t *data, const GevrStanInfo *info, float levelScale,
                      const GevrHouse *h, const GevrHouseTiles *floors, const float *levels, int floorCount,
                      float cm, const GevrHouseSpotWay *ways, int wayCount, GevrHouseSpot *spot);

#ifdef __cplusplus
}
#endif
#endif
