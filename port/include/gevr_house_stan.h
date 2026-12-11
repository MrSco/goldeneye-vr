/*
 * The scanned home as GoldenEye collision tiles (stan), added to the theme level's own
 * stan while it loads (docs/house-mixed-reality.md, step 2).
 *
 * The level keeps every tile it has (its doors, glass and breach slices stay valid);
 * the house's triangles (gevr_house_tiles.h) go in after them, before the end marker,
 * in a spare corner of the level's coordinates and under room ids the level does not
 * use. Works on the host layout gevrConvertStan leaves (gevr_stage.c): an 8-byte
 * header (id, room, shade, point count) then 8-byte points (x, y, z, link), 16-bit
 * fields native, links in 8-byte steps from 128 bytes before the first tile.
 *
 * World units are centimetres; a stan unit is a world centimetre times the level's
 * scale. A house point (metres, the headset's room space) is at
 * origin + 100 * point in the world: the axes are the same, the head mapping turns it.
 */
#ifndef GEVR_HOUSE_STAN_H
#define GEVR_HOUSE_STAN_H

#include <stddef.h>
#include <stdint.h>

#include "gevr_house.h"
#include "gevr_house_tiles.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_STAN_ROOM_LIMIT 139   /* GoldenEye's room tables (firststaninroom) */

/* what a converted stan holds */
typedef struct GevrStanInfo {
    size_t  first;       /* offset of the first tile */
    size_t  end;         /* offset of the end marker (a zero word) */
    int     tiles;
    int     maxRoom;     /* -1 no tiles */
    int16_t min[3], max[3];
} GevrStanInfo;

/* where the house goes */
typedef struct GevrHouseStanPlace {
    float origin[3];     /* world cm of the house's (0, 0, 0) */
    float levelScale;    /* stan units per world cm */
    int   firstRoom;     /* the GoldenEye room id of house room 0 */
    int   rooms;         /* ids firstRoom .. firstRoom + rooms - 1; house rooms past them share the last */
    float cm;            /* world cm per house metre: 100 life size; the Diorama's figures (step 7)
                            stand 30 cm tall, so their house is 6x (gevrHouseStanPlanScaled) */
} GevrHouseStanPlace;

/* 0, or -1 (not a converted stan) */
int  gevrStanInfo(const uint8_t *data, size_t size, GevrStanInfo *info);

/* A spare corner and free room ids for house h beside the level (bgRooms: the level's
 * BG room count, g_MaxNumRooms): 0, or -1 (no room id or no space left). */
int  gevrHouseStanPlan(const GevrHouse *h, const GevrStanInfo *info, float levelScale, int bgRooms,
                       GevrHouseStanPlace *place);
/* the same at cm world cm per house metre (gevrHouseStanPlan: 100) */
int  gevrHouseStanPlanScaled(const GevrHouse *h, const GevrStanInfo *info, float levelScale, int bgRooms,
                             float cm, GevrHouseStanPlace *place);
/* a place's world cm per house metre (100 for one made before the field) */
float gevrHousePlaceCm(const GevrHouseStanPlace *place);

/* the GoldenEye room id of house room r */
int  gevrHouseStanRoom(const GevrHouseStanPlace *place, int r);
/* house metres <-> world cm */
void gevrHouseToWorld(const GevrHouseStanPlace *place, const float house[3], float world[3]);
void gevrHouseFromWorld(const GevrHouseStanPlace *place, const float world[3], float house[3]);

/* Adds the floors' triangles to the converted stan in data (size bytes used, capacity
 * free): the new size, or 0 (too big, out of range; data is then unchanged). Writes
 * each added tile's offset from data to tileOffsets (floor by floor, triangle by
 * triangle) when given. */
size_t gevrHouseStanAppend(uint8_t *data, size_t size, size_t capacity,
                           const GevrHouseTiles *floors, int floorCount,
                           const GevrHouseStanPlace *place, size_t *tileOffsets);

#ifdef __cplusplus
}
#endif

#endif
