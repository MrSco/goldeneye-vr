/*
 * The house in a few bytes, for the match connection (docs/house-mixed-reality.md, step 8):
 * the host's scan goes to every joiner and spectator, so they load the round in the same
 * house (its tiles, pads, breaches and stations come from it the same way on every machine).
 *
 * Rooms, walls, openings (not breaches: every machine adds those itself) and furniture, as
 * little-endian floats; no mesh (it is the host headset's own: the occlusion and the stairs
 * warning). Platform-neutral, so the native tests check it.
 */
#ifndef GEVR_HOUSE_PACK_H
#define GEVR_HOUSE_PACK_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the most a pack can take (every room, wall, opening and box full) */
#define GEVR_HOUSE_PACK_MAX (8 + GEVR_HOUSE_MAX_ROOMS * (9 + GEVR_HOUSE_MAX_POLY * 8) + \
                             GEVR_HOUSE_MAX_WALLS * 26 + GEVR_HOUSE_MAX_OPENINGS * 28 + \
                             GEVR_HOUSE_MAX_BOXES * (30 + GEVR_HOUSE_LABEL) + \
                             1 + GEVR_HOUSE_MAX_STAIRS * (20 + GEVR_HOUSE_STAIR_CELLS * 2))

/* no value of a host's house is farther than this from its play space's origin (metres): a
 * house past it is refused as it arrives, and every machine's grids over it stay small (review
 * 2026-12-10: a 1 km room and a stair kept each peer's floor tiles looping). The owner's scans
 * reach 12 m. */
#define GEVR_HOUSE_PACK_REACH 100.0f

/* its bytes in out[max]: how many, or -1 (too small, or a value past the reach) */
int gevrHousePack(const GevrHouse *h, unsigned char *out, int max);
/* 1: every value it would pack is within the reach, as each peer reads it (gevrHouseUnpack's own
 * check); 0: no peer would take it, so this machine does not play or host in it either */
int gevrHouseInReach(const GevrHouse *h);
/* back into h (emptied first, no mesh): 0, or -1 (not a pack; h then empty) */
int gevrHouseUnpack(GevrHouse *h, const unsigned char *data, int size);

#ifdef __cplusplus
}
#endif

#endif
