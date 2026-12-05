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
/* gevr_horde.c, a guard spawned at a house pad: a window's breaks as he climbs in */
void gevrHouseGuardCameIn(s32 pad);
/* the pad inside a window guards climb in by (bosses come in by doors and breaches) */
s32 gevrHouseWindowPad(s32 pad);
/* a spawn pad on a breach not yet blown open: no guard comes in by it */
s32 gevrHouseSpawnPadShut(s32 pad);
/* lv.c, every game tick: the wave's breaches blown open (gevr_house_breach.h), and the
 * GEVR_HOUSE_WALK test (a guard sent across the house) */
void gevrHouseTestTick(s32 ticks);

/* Marks on the real house (gevr_house_decal.h), in a Your House round's level. The nearest
 * scanned surface (wall, floor, ceiling, furniture, mesh) along from + t dir within reach
 * (world units; dir any length): 1 with its point, its normal turned toward from, and the
 * GoldenEye room it is in (-1 outside the rooms) when room is given; 0 with none. */
s32 gevrHouseSurfaceHit(const f32 from[3], const f32 dir[3], f32 reach, f32 hit[3], f32 normal[3], s32 *room);
/* a mark at pos (world units) on the surface with normal: half sides w, h (world units),
 * GEVR_HOUSE_MARK_IMPACT with an impact picture (explosion.c g_ImpactTypes) or _SCORCH */
void gevrHouseMarkAt(const f32 pos[3], const f32 normal[3], f32 w, f32 h, s32 kind, s32 type, const u8 rgba[4]);
s32 gevrHouseMarkCount(void);
/* explosion.c explosionScorchTick: a blast's scorch on the house's floor under pos; 0 if none */
s32 gevrHouseScorch(const struct coord3d *pos, f32 size);
/* gevr_house_slice.c: the level's doorways the breaches show (at the setup), and the rooms
 * past them drawn behind each breach blown open (lv.c, after bgLevelRender) */
void gevrHouseSliceSetup(void);
Gfx *gevrHouseSliceDraw(Gfx *gdl);
/* lv.c, before the level: the see-through surfaces (clear, depth written) */
Gfx *gevrHouseOccludeDepth(Gfx *gdl);
/* lv.c, after the world: the marks on the house */
Gfx *gevrHouseOccludeDraw(Gfx *gdl);

#endif
