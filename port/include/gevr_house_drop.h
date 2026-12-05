/*
 * The stairs warning (docs/house-mixed-reality.md, safety, step 6): where the real floor drops
 * away ahead of the player's feet, from the scan's mesh.
 *
 * The mesh's upward faces are put on a grid of cells, each keeping the heights of the surfaces
 * over it (a floor, a stair tread, a table top, the floor below an open stairwell). Standing on
 * one, an edge is where the next cell's highest surface up to a step above the feet lies more
 * than a step below them. Not where the scan only misses the floor: behind a scanned wall or
 * within 15 cm of one (its thickness, a door's threshold), under furniture (a top up to 1.2 m
 * over the feet: under a table or a bed the scan sees no floor, only the storey below), and not
 * a hole in a floor's mesh: over a room's floor at the feet's height, a low patch under 0.5 m2
 * or one more than 0.6 m deep; under 0.1 m2 anywhere.
 * The top of a stair going down, a stairwell's or landing's open side and a sunken room's edge
 * show; the furniture does not (its tops are above the feet).
 *
 * Without a mesh there are no heights, and no warning. House metres. Platform-neutral, so the
 * native tests check it.
 */
#ifndef GEVR_HOUSE_DROP_H
#define GEVR_HOUSE_DROP_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_HEIGHT_CELL   0.10f   /* metres */
#define GEVR_HOUSE_HEIGHT_LEVELS 6       /* surfaces kept over a cell */
#define GEVR_HOUSE_DROP_STEP     0.15f   /* lower than this is a drop */
#define GEVR_HOUSE_DROP_SAME     0.08f   /* a surface this near the feet is the floor they stand on */
#define GEVR_HOUSE_DROP_UP       0.35f   /* a surface this far above the feet is a step up, no drop */
#define GEVR_HOUSE_DROP_ROOMS    4       /* room floors kept over a cell */

typedef struct GevrHouseHeights {
    float x0, z0;           /* the grid's corner */
    int   nx, nz;
    float *level;           /* nx * nz * GEVR_HOUSE_HEIGHT_LEVELS, each cell's ascending; NAN unused */
    float *roomFloor;       /* nx * nz * GEVR_HOUSE_DROP_ROOMS: the scanned rooms' floors over it; NAN */
} GevrHouseHeights;

/* from the house's mesh: 0, or -1 (no mesh, out of memory) */
int  gevrHouseHeightsBuild(GevrHouseHeights *hf, const GevrHouse *h);
void gevrHouseHeightsFree(GevrHouseHeights *hf);
/* more of the mesh's surfaces: every cell an upward face reaches any part of (not only its
 * middle), for a walk over a broken-up scan (gevr_house_stairs.h) */
void gevrHouseHeightsAddDense(GevrHouseHeights *hf, const GevrHouse *h);
/* the highest surface over (x, z) at most up above y: its height, or NAN */
float gevrHouseHeightsBelow(const GevrHouseHeights *hf, float x, float y, float z, float up);
/* where the feet are under a head at (x, y, z): the highest surface at least 1 m below it; NAN */
float gevrHouseHeightsFeet(const GevrHouseHeights *hf, const float head[3]);
/* The drop edges within radius of the feet (x, feetY, z), the house h's walls between: each a
 * segment of a cell's side, at the feet's height, (x0 y z0 x1 y z1) in seg[6 * i], and how far
 * down it drops in depth[i] when given. How many (at most max). */
int  gevrHouseDropEdges(const GevrHouseHeights *hf, const GevrHouse *h, float x, float feetY, float z,
                        float radius, float *seg, float *depth, int max);

#ifdef __cplusplus
}
#endif

#endif
