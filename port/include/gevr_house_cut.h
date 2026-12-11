/*
 * The house stands in the level (docs/house-mixed-reality.md, step 10 part 3): its collision
 * tiles go where it is drawn, at its spot (gevr_house_spot.h), the level's floor under it is
 * taken out, and its doors out join the level's floor outside them, so the level's guards walk
 * in through them (owner, 2026-12-08: "they spawn in the level and then come through from the
 * level").
 *
 * The cut is made on a grid of 1 m cells in stan units. A cell is the house's when any of its
 * triangles (a door's stub that joins the level aside) comes within GEVR_HOUSE_CUT_MARGIN_CM of
 * it. Every level tile in the house's height band that reaches the grid's box (the house's
 * cells and one more round them) is cut on the grid's lines; its pieces in the house's cells
 * go, the others stay, linked to each other and to the tiles round them. Tiles next to a cut
 * one take the cut's points into their shared edges, so every edge meets one edge across it.
 *
 * A door out on the lowest floor joins the level: its stub (gevr_house_tiles.h) is reshaped to
 * end on the side of the first cell out of the house in front of it, and that side is linked
 * both ways to the level's piece across it. A door that finds no level floor there keeps its
 * stub as a dead end (guards come in on it as before).
 *
 * The level's tiles are written again in their order (each cut tile's pieces where it stood;
 * its first piece keeps its name, so a pad named for it finds a piece, gevrHouseCutPadTile
 * puts it right), then the house's, as gevrHouseStanAppend writes them. Every number is whole
 * stan units, so every machine cuts the same level and house alike.
 */
#ifndef GEVR_HOUSE_CUT_H
#define GEVR_HOUSE_CUT_H

#include <stddef.h>
#include <stdint.h>

#include "gevr_house.h"
#include "gevr_house_stan.h"
#include "gevr_house_tiles.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_CUT_CELL_CM   100   /* the grid's cell */
#define GEVR_HOUSE_CUT_MARGIN_CM 25    /* a cell this near the house's floor is the house's */
#define GEVR_HOUSE_CUT_DOORS     16
#define GEVR_HOUSE_CUT_PIECE_ID  0x7E0000u   /* the names of a cut tile's other pieces: 0x7Ennnn */

typedef struct GevrHouseCutDoor {
    int opening;
    int floor, tri;          /* the stub's triangle with the far edge (the house floors' numbering) */
    int16_t s0[3], s1[3];    /* that edge's ends, stan units */
    float pad[3];            /* where its entrance pad goes now, house metres: the stub's middle */
    int linked;              /* 1: joined to the level's floor */
    size_t levelTile;        /* the level's piece across it (offset in the stan), when linked */
} GevrHouseCutDoor;

typedef struct GevrHouseCut {
    int done;                /* 1: the house's tiles are in the level, the floor under it cut */
    int x0, z0, cell, nx, nz;      /* the grid (stan units) */
    uint8_t *blocked;        /* [nz][nx]: the house's cells */
    int ground, top;         /* the height band cut (stan units) */
    int levelTiles, cutTiles, pieces, grown;   /* the level's tiles before, those cut, their pieces kept, tiles that took points */
    int doorsOut;            /* the doors out of the lowest floor with a way out (stub) */
    int doorCount;           /* of those, the ones joined to the level's floor: doors[] */
    GevrHouseCutDoor doors[GEVR_HOUSE_CUT_DOORS];
    uint32_t *cutIds;        /* the names of the tiles cut, in order: a pad named for one finds its first piece */
    int cutIdCount;
} GevrHouseCut;

/*
 * The house's floors at place (its origin at the spot, stan ground `ground` under its lowest
 * floor) into the converted stan data (size bytes used, capacity free), the level's floor cut
 * under it. The house's stubs of the doors that join the level are reshaped in floors (house
 * metres) to match. The new size, or 0 (nothing changed: too big, out of range, no memory).
 * tileOffsets as gevrHouseStanAppend's. cut is filled in either way (free with
 * gevrHouseCutFree).
 */
size_t gevrHouseCutBuild(uint8_t *data, size_t size, size_t capacity, const GevrHouse *h,
                         GevrHouseTiles *floors, int floorCount, const GevrHouseStanPlace *place,
                         int ground, size_t *tileOffsets, GevrHouseCut *cut);
void   gevrHouseCutFree(GevrHouseCut *cut);

/* a tile named id (its first piece) was cut: a pad on it may stand on another piece */
int    gevrHouseCutWasCut(const GevrHouseCut *cut, uint32_t id);

/* world cm (x, y, z) over one of the house's cells, inside its height band: what of the level
 * stood there is gone (its pads, its props) */
int    gevrHouseCutInside(const GevrHouseCut *cut, float levelScale, float x, float y, float z);

#ifdef __cplusplus
}
#endif

#endif
