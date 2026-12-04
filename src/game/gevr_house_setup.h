#ifndef GEVR_HOUSE_SETUP_H
#define GEVR_HOUSE_SETUP_H
#include <ultra64.h>

/* prop.c, after the setup's pads are resolved (and gevrArenaPrepareSetup), before props
 * and the path tables load: the house's pads and guard paths join the setup's, when the
 * house went into this level (gevr_house_level.h) */
void gevrHouseSetupLevel(void);
/* the house's pads: the first pad id, how many (house pad i is pad first + i, its waypoint
 * gevrHouseSetupFirstWaypoint() + i); -1 and 0 with no house */
s32 gevrHouseSetupFirstPad(void);
s32 gevrHouseSetupPadCount(void);
s32 gevrHouseSetupFirstWaypoint(void);
/* Horde in the house (gevr_horde.c): its floor pads as setup pad ids, the most open
 * first (the players' start; stations go on the rest), and the pads guards come in at
 * (the doors out of the scan; with none, the doorways between its rooms), and the floor
 * pads linked to those (the fallback when a guard stands in the only door). The floor
 * pad count; 0 with no house. */
s32 gevrHouseHordePads(s32 *floorPads, s32 maxFloor, s32 *spawnPads, s32 maxSpawn, s32 *spawnCount,
                       s32 *insidePads, s32 maxInside, s32 *insideCount);
/* bondview2.c, Bond is the head: the headset's spot in the house, world cm; 0 when this
 * is no Your House round or the head is unknown */
s32 gevrHouseHeadWorld(f32 out[3]);
/* lv.c, every game tick: the GEVR_HOUSE_WALK test (a guard sent across the house) */
void gevrHouseTestTick(s32 ticks);

#endif
