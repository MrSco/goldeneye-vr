#ifndef GEVR_HOUSE_SETUP_H
#define GEVR_HOUSE_SETUP_H
#include <ultra64.h>

/* prop.c, after the setup's pads are resolved (and gevrArenaPrepareSetup), before props
 * and the path tables load: the house's pads and guard paths join the setup's, when the
 * house went into this level (gevr_house_level.h) */
void gevrHouseSetupLevel(void);
/* online the figures' room keeps its paths and furniture to itself (gevr_house_setup.c): made
 * after the level's own objects; and in place of the level's setup while one of the Diorama's
 * copies ticks (gevr_toys.c), on or off */
void gevrHouseOwnFurniture(s32 stage);
void gevrHouseOwnSetup(s32 on);
/* the house's pads: the first pad id, how many (house pad i is pad first + i, its waypoint
 * gevrHouseSetupFirstWaypoint() + i); -1 and 0 with no house */
s32 gevrHouseSetupFirstPad(void);
s32 gevrHouseSetupPadCount(void);
s32 gevrHouseSetupFirstWaypoint(void);
/* Horde's stations (wall buys and the box's spots) in the house, step 6: GEVR_HOUSE_STATION_PADS
 * pads after the house's, no waypoints; station k's pad id, or -1 */
#define GEVR_HOUSE_STATION_PADS 16
s32 gevrHouseSetupStationPad(s32 k);
/* gevr_house_station.c. Places Horde's stations on the walls and table tops of the rooms the
 * start pad's walk reaches (or where the player moved them for this scan): box[] then wall[]
 * get their pads. 0 with no house or no spot, and Horde places them its own way. */
s32 gevrHouseHordeStations(s32 startPad, s32 *box, s32 boxCount, s32 *wall, s32 wallCount);
/* where a station pad's thing shows (world units), the way it faces (yaw, radians) and its
 * GEVR_STATION_* kind; 0 when the pad is no house station. While carried: the hand. */
s32 gevrHouseStationWorld(s32 pad, f32 out[3], f32 *yaw, s32 *kind);
/* bumped whenever a station moves (Horde places its markers again) */
u32 gevrHouseStationRevision(void);
/* moving one in the setup break: a hand (world units) close enough to grab its thing;
 * carried along; let go where gevrHouseStationDrop puts it (kept for this scan). */
s32 gevrHouseStationGrabbable(s32 pad, const f32 hand[3]);
void gevrHouseStationCarry(s32 pad, const f32 hand[3]);
void gevrHouseStationLetGo(s32 pad);
/* Horde in the house (gevr_horde.c): its floor pads as setup pad ids, the most open
 * first (the players' start; stations go on the rest), and the pads guards come in at
 * (the doors out of the scan; with none, the doorways between its rooms), and the floor
 * pads linked to those (the fallback when a guard stands in the only door). The floor
 * pad count; 0 with no house. */
s32 gevrHouseHordePads(s32 *floorPads, s32 maxFloor, s32 *spawnPads, s32 maxSpawn, s32 *spawnCount,
                       s32 *insidePads, s32 maxInside, s32 *insideCount);
/* gevr_horde.c: the pad this Horde round in the house started on (the players' start; the
 * host's goes to its joiners with its stations), -1 with none */
s32 gevrHordeStartPad(void);
/* bondview2.c, Bond is the head: the headset's spot in the house, world cm; 0 when this
 * is no Your House round or the head is unknown */
s32 gevrHouseHeadWorld(f32 out[3]);
/* gevr_horde.c, a guard spawned at a house pad: a window's breaks as he climbs in */
void gevrHouseGuardCameIn(s32 pad);
/* the pad inside a window guards climb in by (bosses come in by doors and breaches) */
s32 gevrHouseWindowPad(s32 pad);
s32 gevrHouseJoinedEntries(s32 room, s32 *pads, s32 capacity);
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
/* ... a shot's: the surfaces every machine has, not the host's mesh alone */
s32 gevrHouseShotHit(const f32 from[3], const f32 dir[3], f32 reach, f32 hit[3], f32 normal[3], s32 *room);
/* propobj.c: a thrown or launched thing's step from -> to (world units) meets those surfaces
 * (the house has no BG triangles for handles_projectile_motion's test): 1 with the point and
 * the normal toward from; a hit on a floor is on the real floor */
s32 gevrHouseThrowHit(const f32 from[3], const f32 to[3], f32 hit[3], f32 normal[3]);
/* where a thrown thing stuck or settled (how: "stuck to the house", ...), logged in a house round */
void gevrHouseThrownLog(s32 item, const f32 pos[3], const f32 normal[3], const char *how);
/* the Diorama's figures' house is first used (a figure lands in it): its surfaces and the
 * bodies' walls are made then, not at every load where it sits unused */
void gevrHouseFiguresUse(void);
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
/* with the house in the level (step 10 part 3): the level's rooms round it, whose guards and
 * things draw where they stand (bg.c), seen through its ways out; none beside the level */
s32 gevrHouseSliceRoomCount(void);
s32 gevrHouseSliceRoom(s32 k);
/* the house drawn plain this frame (no passthrough behind it: houseDrawSolid), so every way
 * out of it shows the level (gevr_house_slice.c) */
s32 gevrHouseDrawnPlain(void);
/* lv.c, before the level: the see-through surfaces (clear, depth written) */
Gfx *gevrHouseOccludeDepth(Gfx *gdl);
/* lv.c, after the world: the marks on the house */
Gfx *gevrHouseOccludeDraw(Gfx *gdl);

#endif
