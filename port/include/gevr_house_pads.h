/*
 * Where guards stand and walk between in the scanned home: GoldenEye's pads and
 * waypoint links for the house (docs/house-mixed-reality.md, step 2).
 *
 * A pad in each doorway (between two rooms) and each door out to unscanned space (an
 * entrance), then pads on the open floor about a stride apart, the most open spots first,
 * never under furniture. Two pads on one floor link when a guard fits along the line
 * between them: clear on the walkable grid (gevr_house_nav.h) and walkable on the floor
 * triangles (gevr_house_tiles.h) along the line and a body's width to each side.
 *
 * A pad on a stair stands at the tread's height (gevrHouseTileY). Pads on two floors link
 * when that walk crosses from one floor's triangles to the other's where a stair joins them
 * (gevrHouseTilesWalkFloors), both ways.
 */
#ifndef GEVR_HOUSE_PADS_H
#define GEVR_HOUSE_PADS_H

#include "gevr_house.h"
#include "gevr_house_tiles.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GEVR_PAD_FLOOR = 0,     /* on a room's floor */
    GEVR_PAD_DOOR = 1,      /* in a doorway between two rooms */
    GEVR_PAD_ENTRANCE = 2   /* in a door out to unscanned space */
};

typedef struct GevrHousePad {
    float x, y, z;          /* house metres */
    int   floor;            /* which of the floors given */
    int   tri;              /* that floor's triangle under it */
    int   room;             /* the house room */
    int   kind;             /* GEVR_PAD_* */
    int   opening;          /* a door or entrance pad's opening, else -1 */
    int   first, count;     /* its links: links[first .. first + count - 1] */
} GevrHousePad;

typedef struct GevrHousePads {
    GevrHousePad *pads;
    int count;
    int *links;             /* pad indices; each link is listed at both ends */
    int linkCount;
} GevrHousePads;

/* the pads of the floors (each floors[i] built at floorY[i]): 0, or -1 (out of memory) */
int  gevrHousePadsBuild(GevrHousePads *p, const GevrHouse *h, const GevrHouseTiles *floors,
                        const float *floorY, int floorCount);
void gevrHousePadsFree(GevrHousePads *p);
/* a and b link */
int  gevrHousePadsLinked(const GevrHousePads *p, int a, int b);

#ifdef __cplusplus
}
#endif

#endif
