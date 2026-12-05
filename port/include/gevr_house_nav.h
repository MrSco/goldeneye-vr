/*
 * Where a guard can stand and walk in the scanned home (docs/house-mixed-reality.md).
 *
 * One floor of the house as a grid of square cells: a cell is walkable when it is
 * inside a room on that floor (or in a doorway between two) and not under
 * furniture, and two neighbouring cells link when no wall stands between their
 * centres, except where a door or an open gap is. Windows never link.
 *
 * A stair found in the mesh (gevr_house.h's GevrHouseStair) belongs to one floor per cell
 * (gevrHouseStairLeaves): its cells stand at their treads' heights, step to each other by a
 * tread and onto a floor at either end; furniture and walls are tested at the height a guard
 * walks there.
 *
 * GoldenEye's collision tiles and pads for the house are made from this grid.
 */
#ifndef GEVR_HOUSE_NAV_H
#define GEVR_HOUSE_NAV_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_NAV_MAX_CELLS  65536

/* a cell's flags */
enum {
    GEVR_NAV_WALK  = 1,   /* a guard can stand here */
    GEVR_NAV_LINKX = 2,   /* walks to the +x neighbour */
    GEVR_NAV_LINKZ = 4,   /* walks to the +z neighbour */
    GEVR_NAV_DOOR  = 8    /* in a doorway (between rooms, or into one) */
};

typedef struct GevrNavGrid {
    float cell;           /* metres per side */
    float minX, minZ;     /* the corner of cell (0, 0) */
    int   nx, nz;
    float floorY;         /* this floor's height */
    unsigned char *flags; /* nx * nz, row by row (index = iz * nx + ix) */
    signed char   *room;  /* the room each cell is in, -1 none (a doorway between two) */
} GevrNavGrid;

/* the grid of the floor at floorY (rooms within 0.5 m of it): 0, or -1 (no room on
 * that floor, too big, out of memory) and an empty grid */
int  gevrNavBuild(GevrNavGrid *g, const GevrHouse *h, float floorY, float cell);
void gevrNavFree(GevrNavGrid *g);

/* the cell at a point, or -1 outside the grid */
int  gevrNavCellAt(const GevrNavGrid *g, float x, float z);
void gevrNavCellCentre(const GevrNavGrid *g, int cell, float *x, float *z);
int  gevrNavWalkable(const GevrNavGrid *g, int cell);
/* a and b are side by side and linked */
int  gevrNavLinked(const GevrNavGrid *g, int a, int b);
/* the walkable cells reachable from cell (a breadth-first walk): their count, and
 * each one's distance in steps in dist (nx * nz ints, -1 unreachable) when given */
int  gevrNavReach(const GevrNavGrid *g, int cell, int *dist);
int  gevrNavWalkableCount(const GevrNavGrid *g);

/* the furniture a guard can't walk through at (x, z) on the floor at floorY, each box grown
 * by grow (rugs walked over, shelves walked under): its box, or -1 */
int  gevrNavFurnitureAt(const GevrHouse *h, float floorY, float x, float z, float grow);

/* Opening oi as a walkway on the floor at floorY: 1 two rooms' frames of one door joined
 * (q[0..1] this frame, q[2..3] the other's, *other its opening), 2 a frame with nothing
 * scanned behind it (q reaching 0.6 m out of its room, *other -1), 3 a stairwell's door up at
 * a landing joined to a frame on the landing's floor (as 1; the other frame then says 0), 0
 * not a walkway (a window, a hatch, another floor). other may be NULL. */
int  gevrHouseDoorway(const GevrHouse *h, int oi, float floorY, float q[4][2], int *other);
/* the height a guard walks through opening oi at: a stair's just inside it, else its room's floor */
float gevrHouseDoorWalkY(const GevrHouse *h, int oi);

#ifdef __cplusplus
}
#endif

#endif
