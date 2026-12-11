/*
 * Where Horde's wall buys and mystery box stand in the scanned home
 * (docs/house-mixed-reality.md, step 6): on clear walls and on table tops, spread over the
 * rooms, and where one lands when a player carries it somewhere else during the setup break.
 *
 * A spot is on a wall (a stretch clear of doors, windows and breaches, nothing standing in
 * front of it), on a table top (furniture standing on the floor, its top at table height), or
 * on the open floor (the last choice, and where a player puts one down in the open). The
 * thing shows at (x, y, z); a player stands at (sx, sz) on the floor in front of it to use it.
 *
 * House metres, as the model's. Platform-neutral, so the native tests check it.
 */
#ifndef GEVR_HOUSE_STATIONS_H
#define GEVR_HOUSE_STATIONS_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GEVR_STATION_WALL = 0,
    GEVR_STATION_TABLE = 1,
    GEVR_STATION_FLOOR = 2
};

#define GEVR_HOUSE_STATION_SPOTS   64
#define GEVR_HOUSE_STATION_HEIGHT  1.25f   /* a wall buy's middle over its floor (metres) */
#define GEVR_HOUSE_STATION_OFF     0.30f   /* how far out from the wall it hangs */
#define GEVR_HOUSE_STATION_STAND   0.70f   /* the player's spot out from the wall or table edge */
#define GEVR_HOUSE_STATION_SPAN    0.70f   /* the clear stretch of wall one needs */
#define GEVR_HOUSE_STATION_TABLE_LO 0.55f  /* a table top's height over its floor, from... */
#define GEVR_HOUSE_STATION_TABLE_HI 1.15f  /* ...to */

typedef struct GevrHouseStation {
    int   kind;          /* GEVR_STATION_* */
    int   room;
    float x, y, z;       /* where it shows: on the wall, on the table top, on the floor */
    float sx, sz;        /* where a player stands to use it, on the floor */
    float nx, nz;        /* the way it faces: into the room (unit) */
} GevrHouseStation;

/* Every spot in the house, walls', tables' then the open floor's, in a fixed order: how many. */
int gevrHouseStationSpots(const GevrHouse *h, GevrHouseStation *out, int max);

/* Spreads the box's spots and the wall buys over the spots in rooms (bit r of roomMask is
 * room r): the box (a crate) on a table, else the floor; a wall buy on a wall, else a table,
 * else the floor; each next spot the farthest from those taken (a room with none yet first).
 * Fills box[boxCount] then wall[wallCount] with spot indices, using a spot twice only when
 * there are too few: how many distinct spots it used (0: none). */
int gevrHouseStationsPick(const GevrHouseStation *spots, int count, unsigned roomMask,
                          int *box, int boxCount, int *wall, int wallCount);

/* Where a thing let go at p lands (step 6, moving them): on the top of the table under it, on
 * the wall within reach of it, else on the floor below it. 1 and the spot, or 0 when p is
 * outside every room (it goes back where it was). */
#define GEVR_HOUSE_STATION_REACH 0.45f   /* a wall this near the hand takes it (metres) */
int gevrHouseStationDrop(const GevrHouse *h, const float p[3], GevrHouseStation *out);

/* A number for the house's shape (rooms, walls, openings): stations a player moved are kept
 * for the scan they were moved in. */
unsigned gevrHouseSignature(const GevrHouse *h);

/* The text form of a spot, one line, and back (1, or 0 when the line is not one). */
void gevrHouseStationFormat(const GevrHouseStation *s, char *out, int size);
int  gevrHouseStationParse(const char *line, GevrHouseStation *s);

#ifdef __cplusplus
}
#endif

#endif
