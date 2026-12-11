/*
 * Where the guards blow their way into the scanned home (docs/house-mixed-reality.md,
 * step 5): breaches on its outside walls.
 *
 * A breach is an opening of kind GEVR_HOUSE_BREACH added to the house before its level is
 * built, so the floor tiles, pads and walk treat it as they treat a door out of the scan (a
 * stub reaching out of the room, an entrance pad on it). It starts closed: the see-through
 * surfaces keep the real wall there, and no guard comes in by it, until the round blows it
 * open (gevr_house_setup.c).
 *
 * A site is a stretch of an outside wall (nothing scanned behind it for a stub's depth)
 * clear of its doors and windows and of the furniture standing against it, a breach wide.
 * The sites are spread: a room with no way in at all comes first, then each next site is the
 * one farthest from the doors and the sites chosen before it. The order is the order the
 * round opens them in, the same on every machine for the same scan.
 *
 * House metres, as the model's. Platform-neutral, so the native tests check it.
 */
#ifndef GEVR_HOUSE_BREACH_H
#define GEVR_HOUSE_BREACH_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_BREACH_WIDTH   1.10f   /* metres along the wall */
#define GEVR_HOUSE_BREACH_HEIGHT  2.00f   /* from the floor; less under a low ceiling */
#define GEVR_HOUSE_BREACH_MAX     6
/* clear of a door or window's frame, of the wall's ends (a corner), and how far in front of
 * the wall furniture blocks one (metres) */
#define GEVR_HOUSE_BREACH_FRAME   0.40f
#define GEVR_HOUSE_BREACH_FRONT   1.00f
/* nothing scanned this far behind the wall: the stub the guards come in along (metres) */
#define GEVR_HOUSE_BREACH_BEHIND  1.50f
/* two breaches stand at least this far apart (metres) */
#define GEVR_HOUSE_BREACH_SPACING 2.50f

/* Adds up to max breaches (closed) to the house, in the order they open: how many. */
int gevrHouseBreachSites(GevrHouse *h, int max);

/* How many breaches stand open during a wave: one from the first, one more every second
 * wave from the fourth and one more for each boss wave (10, 20...), at most count. Only grows, so every
 * machine opens the same ones from the wave alone. */
int gevrHouseBreachesForWave(unsigned wave, int count);

/* Windows guards come in by (step 5): on an outside wall (nothing scanned within
 * GEVR_HOUSE_BREACH_BEHIND behind it), the sill low enough to climb, wide enough for a body. */
#define GEVR_HOUSE_WINDOW_SILL  1.30f   /* the sill at most this far over its floor (metres) */
#define GEVR_HOUSE_WINDOW_WIDTH 0.50f
int gevrHouseWindowEntrance(const GevrHouse *h, int opening);

/* An opening (door or window) on an outside wall: nothing scanned within
 * GEVR_HOUSE_BREACH_BEHIND behind it. The level shows through it (gevr_house_slice.c). */
int gevrHouseOpeningOutside(const GevrHouse *h, int opening);

/* The free stretches of a wall standing on its room's floor: clear of its ends and of its
 * openings (that floor's) by frame, and of the furniture standing within front of it, each
 * widened 0.2 m. spans: (start, end) in metres along the wall from (x0, z0), in order; out:
 * the unit normal out of its room (x, z). How many; 0 for an open side or another floor's. */
int gevrHouseWallFree(const GevrHouse *h, int wall, float frame, float front, float (*spans)[2], int max, float out[2]);

/* an opening's middle at its floor, and the way out of its room (unit, x and z) */
void gevrHouseOpeningFrame(const GevrHouse *h, int opening, float mid[3], float out[2]);

#ifdef __cplusplus
}
#endif

#endif
