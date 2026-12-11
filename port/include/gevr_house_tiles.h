/*
 * The scanned home's floor as triangles that know their neighbours
 * (docs/house-mixed-reality.md): GoldenEye's collision tiles (stan) for the house
 * are written from these.
 *
 * Each room's outline is triangulated; each doorway (two rooms' frames of one door)
 * is a quad of two triangles joining the rooms' outlines edge to edge, and a door
 * into unscanned space a stub reaching out of its room. Every triangle edge either
 * links to the one triangle across it or is a wall. Triangles wind counter-clockwise
 * seen from above with +x right and +z up (the stan writer turns them as it needs).
 *
 * Stairs (gevr_house.h GevrHouseStair): every room a stair's grid overlaps is cut on that
 * grid, cell by cell, so a stair's cells and the floors round them meet edge to edge. On the
 * lower floor the cells under a stair take its walk's heights; a corner where a stair cell
 * meets a floor (its own or another floor's, GEVR_HOUSE_STAIR_JOIN apart at most) takes that
 * floor's height, so the stair joins it exactly. Edges join only where their heights meet:
 * a stair's open side over the floor below is a wall. A stairwell's door up at a landing is
 * a doorway to the frame on the landing's floor (gevrHouseDoorway kind 3). Where a stair or
 * such a doorway meets another floor's triangles, gevrHouseTilesCrossLink joins the floors.
 */
#ifndef GEVR_HOUSE_TILES_H
#define GEVR_HOUSE_TILES_H

#include "gevr_house.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GEVR_TRI_ROOM = 0,     /* part of a room's floor */
    GEVR_TRI_DOORWAY = 1,  /* between two rooms, through a door */
    GEVR_TRI_STUB = 2      /* out of a door into unscanned space (an entrance) */
};

typedef struct GevrHouseTri {
    float p[3][3];        /* x, y, z */
    int   link[3];        /* the triangle across edge i -> i+1, -1 a wall (or another floor's) */
    int   xfloor[3], xlink[3];   /* across edge i on another floor: floors[xfloor].tris[xlink], else -1 */
    int   room;           /* the house room it belongs to */
    int   kind;           /* GEVR_TRI_* */
    int   opening;        /* a doorway's or stub's opening, else -1 */
} GevrHouseTri;

typedef struct GevrHouseTiles {
    GevrHouseTri *tris;
    int count, capacity;
    int dropped;          /* pieces of floor left out: too many points to cut or clip (a bad outline) */
} GevrHouseTiles;

/* the floor at floorY (rooms within 0.5 m of it): 0, or -1 (nothing there, out of memory) */
int  gevrHouseTilesBuild(GevrHouseTiles *t, const GevrHouse *h, float floorY);
void gevrHouseTilesFree(GevrHouseTiles *t);
/* the floors' edges that meet another floor's (a stair's foot or top, a landing's doorway):
 * their xfloor/xlink set both ways. How many joins. */
int  gevrHouseTilesCrossLink(GevrHouseTiles *floors, int floorCount);
/* the triangle under (x, z), or -1 */
int  gevrHouseTileAt(const GevrHouseTiles *t, float x, float z);
/* the height of triangle tri's plane over (x, z) */
float gevrHouseTileY(const GevrHouseTiles *t, int tri, float x, float z);
/* The walk from (ax, az) in triangle from to (bx, bz) across links, as GoldenEye's tile
 * walk goes: the triangle it ends in, or -1 (a wall in the way). */
int  gevrHouseTilesWalk(const GevrHouseTiles *t, int from, float ax, float az, float bx, float bz);
/* the same over all the floors, across their joins (gevrHouseTilesCrossLink): from triangle
 * `from` of floors[*floor]; the triangle reached, its floor in *floor, or -1 */
int  gevrHouseTilesWalkFloors(const GevrHouseTiles *floors, int floorCount, int *floor, int from,
                              float ax, float az, float bx, float bz);
/* the triangles reachable from one across links (count), marks in seen[count] when given */
int  gevrHouseTilesReach(const GevrHouseTiles *t, int from, unsigned char *seen);

#ifdef __cplusplus
}
#endif

#endif
