/*
 * The house in the level being loaded (docs/house-mixed-reality.md, step 2): chosen
 * before a stage loads, its collision tiles added while the stan loads, its floor
 * triangles and pads kept for the setup step and the game.
 *
 * Load order: bg.c
 * gevrHouseLevelPrepare (the level's scale and BG room count, before its stan; it chooses
 * the house: a "Your House" Horde round's, or --house's outside Horde) -> ob.c
 * gevrHouseLevelStan (after gevrConvertStan, while the bank is free) -> the setup step
 * reads the pads (gevrHouseLevelPads) and tiles (gevrHouseLevelTile).
 */
#ifndef GEVR_HOUSE_LEVEL_H
#define GEVR_HOUSE_LEVEL_H

#include <stddef.h>
#include <stdint.h>

#include "gevr_house.h"
#include "gevr_house_pads.h"
#include "gevr_house_stan.h"
#include "gevr_house_tiles.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the house for the stage loads to come (copied), or NULL for none */
void gevrHouseLevelChoose(const GevrHouse *h);
/* a house is chosen (the next load adds it) */
int  gevrHouseLevelChosen(void);
/* a scan to play "Your House" in: --house's, or the headset's own (gevrHouseLive) */
int  gevrHouseLevelAvailable(void);

/* bg.c, before the level's stan loads: its scale and BG room count (g_MaxNumRooms) */
void gevrHouseLevelPrepare(float levelScale, int bgRooms);
/* the converted BG's room count, as bg.c counts g_MaxNumRooms (rooms from 1 with a
 * display list), for a BG gevrConvertBg has converted */
int  gevrHouseBgRoomCount(const uint8_t *bg);

/* ob.c, after gevrConvertStan: adds the house's tiles to the level's stan in data
 * (size bytes used, capacity free). The new size; size when no house is chosen, or
 * it could not be added (then the level loads without the house, said in the log). */
size_t gevrHouseLevelStan(uint8_t *data, size_t size, size_t capacity);

/* the room count per-room tables need: the level's own (g_MaxNumRooms), or up to the
 * house's room ids when the house is in this level */
int  gevrHouseRoomTableSize(int levelRooms);

/* the house went into this level's stan */
int  gevrHouseLevelLoaded(void);
/* a Your House round with the house in the level: played over passthrough (vr_mr.cpp) */
int  gevrHouseRoundLive(void);
/* a point in the play space now, in this level's house metres, and how far the house's
 * axes are turned from the play space's (degrees): they part after a recentre */
void  gevrHouseLevelFromPlay(const float play[3], float house[3]);
float gevrHouseLevelYawFromPlay(void);
/* room is one of the house's (stan room ids; no BG, no portals) */
int  gevrHouseLevelIsRoom(int room);
const GevrHouse *gevrHouseLevelHouse(void);
/* the mesh's heights for the stairs warning (gevr_house_drop.h), made when first asked; NULL with
 * no mesh */
struct GevrHouseHeights;
const struct GevrHouseHeights *gevrHouseLevelHeights(void);
const GevrHouseStanPlace *gevrHouseLevelPlace(void);
int  gevrHouseLevelFloors(void);
const GevrHouseTiles *gevrHouseLevelFloor(int floor);
/* that floor's height (house metres) */
float gevrHouseLevelFloorY(int floor);
/* triangle tri of floor's tiles in the loaded stan, or NULL */
void *gevrHouseLevelTile(int floor, int tri);
const GevrHousePads *gevrHouseLevelPads(void);

/* The breaches (gevr_house_breach.h): a Your House round's, all closed at the load. They
 * open in their order, the same on every machine: gevrHouseLevelBreachOpenTo(n) opens up to
 * the first n (the last one it opened, or -1 when none was closed). The revision changes
 * whenever one opens (and at each load): the see-through surfaces are built again. */
int  gevrHouseLevelBreachCount(void);
int  gevrHouseLevelBreachesOpen(void);
int  gevrHouseLevelBreachOpening(int i);    /* breach i's opening in the house, or -1 */
int  gevrHouseLevelBreachOpenTo(int n);
int  gevrHouseLevelOpeningClosed(int opening);
unsigned gevrHouseLevelBreachRevision(void);

#ifdef __cplusplus
}
#endif

#endif
