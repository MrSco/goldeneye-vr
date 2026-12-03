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
/* lv.c, every game tick: the GEVR_HOUSE_WALK test (a guard sent across the house) */
void gevrHouseTestTick(s32 ticks);

#endif
