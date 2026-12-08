/*
 * Stairs in the scanned home (docs/house-mixed-reality.md, step 6): Space Setup has no stairs
 * label, so they come from the scan's mesh.
 *
 * The mesh's upward faces on a 10 cm grid (gevr_house_drop.h); a walk starts on every upper
 * floor's surface inside a room and goes down from surface to surface a step at a time (25 cm
 * at most), stopping on the lower floor. The surfaces it reaches between the two floors are a
 * stair's treads and landings; a handrail, a table or the floor seen under the flight are not
 * reached (more than a step from any tread). A stair is kept when it is big enough to walk
 * (0.3 m2) and joins both floors. Its walk heights go on the house's stair grid
 * (GevrHouseStair, GEVR_HOUSE_STAIR_CELL cells), with any landing at the upper floor's height
 * that only a lower room covers (a stairwell room whose floor is the lower one's); a tread
 * under such a landing wins (it is the floor above a flight that runs under it). The mesh stops
 * at a room's ceiling, so a stair can lose its top steps in the floor's thickness: when no walk
 * gets down a step at a time, the finder bridges that gap (SLAB_MAX in the .c) and stretches
 * the stair's walk to meet the upper floor.
 *
 * Platform-neutral: the Quest reader runs it after the scene pass, the PC build on --house's
 * scan; the house carries the result (its text form and pack), so a peer without the mesh
 * builds the same tiles.
 */
#ifndef GEVR_HOUSE_STAIRS_H
#define GEVR_HOUSE_STAIRS_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_STAIR_ISLAND 4       /* stair cells fewer than this together are a crumb */

/* the stairs in h's mesh, added to h (none when it has some already, or no mesh): how many */
int gevrHouseFindStairs(GevrHouse *h);

#ifdef __cplusplus
}
#endif

#endif
