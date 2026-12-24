/*
 * The scanned home as see-through surfaces (docs/house-mixed-reality.md, step 4).
 *
 * Over passthrough the real walls, floors, ceilings and furniture are what the
 * player sees, so a guard behind one must not show. These are the triangles that
 * stand in for them: drawn last in a house round, each one clears the eye to clear
 * (passthrough) wherever it is nearer than what the game drew, so the part of a
 * guard behind a real wall, under a real floor or behind the couch disappears.
 *
 *  - walls: each scanned face, with its doors, windows and open doorways cut out;
 *  - floors a little under the floor and ceilings a little over the ceiling, so
 *    a guard's feet on the floor are not cut; open where a stair comes up through
 *    them, as the walk tiles are, and the stair's walk itself (its tiles);
 *  - furniture: each box's top and sides (not a flat one, a rug);
 *  - the thickness the scan has no face in: between two rooms' wall faces back to back (its
 *    top, ends and each opening's sides, head and threshold) and between a ceiling and the
 *    floor over it (along that floor's edge and its stairwell's sides);
 *  - the scanned mesh where there is one, without what lies on a scanned wall, floor
 *    or ceiling (the surfaces above stand in for it), merged down to a frame's budget.
 *
 * House metres, as the model's. Platform-neutral, so the native tests check them.
 */
#ifndef GEVR_HOUSE_OCCLUDE_H
#define GEVR_HOUSE_OCCLUDE_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

/* how far under a floor and over a ceiling their surfaces go (metres) */
#define GEVR_HOUSE_OCCLUDE_FLOOR_DROP 0.03f
/* a box lower than this is flat (a rug) and hides nothing (metres) */
#define GEVR_HOUSE_OCCLUDE_FLAT_BOX   0.05f

/* the finest grid the mesh is merged on (metres) */
#define GEVR_HOUSE_OCCLUDE_CELL       0.05f

/* The walls, floors, ceilings and furniture (not the mesh): writes up to maxTris triangles
 * (nine floats each: three corners' x, y, z) to tris and returns how many the house has;
 * tris may be NULL to count them. */
int gevrHouseOccluders(const GevrHouse *h, float *tris, int maxTris);
/* the same with the floors that far under the scanned ones and the ceilings over (0: on them,
 * as a body lies and a mark sits; the see-through ones keep a guard's feet whole) */
int gevrHouseOccludersAt(const GevrHouse *h, float drop, float *tris, int maxTris);

typedef struct GevrHouseOccludeStats {
    int   surfaces;      /* walls, floors, ceilings and furniture */
    int   meshIn;        /* the mesh's triangles */
    int   meshCovered;   /* ... lying on a scanned wall, floor or ceiling: left out */
    int   meshStair;     /* ... a stair's treads and risers: left out, its walk stands in */
    int   meshKept;      /* the rest, merged on the grid */
    float cell;          /* that grid (metres); 0 with no mesh */
} GevrHouseOccludeStats;

/* Every see-through triangle, malloc'd (the caller frees), *count of them: the surfaces, then
 * the mesh without what lies on them, its vertices merged on the finest grid from
 * GEVR_HOUSE_OCCLUDE_CELL up that keeps the total within budget. The mesh is what a scan of
 * a full room holds (a Quest 3 room mesh: 150 000 triangles), far more than a frame can draw.
 * With the surfaces alone at the budget, the mesh is left out. NULL when there is nothing. */
float *gevrHouseOccludersMake(const GevrHouse *h, int budget, int *count, GevrHouseOccludeStats *stats);
float *gevrHouseOccludersMakeAt(const GevrHouse *h, float drop, int budget, int *count, GevrHouseOccludeStats *stats);

#ifdef __cplusplus
}
#endif

#endif
