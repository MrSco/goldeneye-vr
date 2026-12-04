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
 *    a guard's feet on the floor are not cut;
 *  - furniture: each box's top and sides (not a flat one, a rug);
 *  - the scanned mesh where there is one, without its floor-facing triangles at a
 *    floor's height (the room floors stand in for those).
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

/* Writes up to maxTris triangles (nine floats each: three corners' x, y, z) to tris and
 * returns how many the house has; tris may be NULL to count them. */
int gevrHouseOccluders(const GevrHouse *h, float *tris, int maxTris);

#ifdef __cplusplus
}
#endif

#endif
