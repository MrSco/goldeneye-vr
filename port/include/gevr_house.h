/*
 * The player's home as the headset scanned it (docs/house-mixed-reality.md).
 *
 * One platform-neutral description of every room: its floor outline and
 * height, its ceiling, wall faces, door and window frames, and furniture
 * boxes, plus the scanned mesh where there is one. All in play space metres
 * (+Y up, the headset's floor-level reference space).
 *
 * Filled by a platform's reader (Quest: vr_openxr.cpp's scene pass, from
 * Space Setup), saved as text one item per line (files/gevr_house.txt), and
 * read back by the PC tests and the hidden PC build, which have no headset.
 * The house's GoldenEye collision tiles and pads are built from this.
 */
#ifndef GEVR_HOUSE_H
#define GEVR_HOUSE_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_VERSION      1
#define GEVR_HOUSE_MAX_ROOMS    16
#define GEVR_HOUSE_MAX_POLY     64     /* floor outline corners per room */
#define GEVR_HOUSE_MAX_WALLS    256
#define GEVR_HOUSE_MAX_OPENINGS 128
/* How far an entrance (a door to nowhere scanned, a breach) reaches out of its room, metres,
 * walkable (gevr_house_nav.c) and floored (gevr_house_tiles.c): a guard comes in from its far
 * end (gevr_house_pads.c), past the door or the breach, and walks in through it, never
 * appearing in the doorway itself (owner 2026-12-06: "the enemies just seem to appear out
 * of nowhere") */
#define GEVR_HOUSE_STUB_DEPTH 2.0f
#define GEVR_HOUSE_STUB_PAD_IN 0.4f   /* the entrance pad, this far in from the stub's end */
#define GEVR_HOUSE_MAX_BOXES    256
#define GEVR_HOUSE_LABEL        24
#define GEVR_HOUSE_MAX_STAIRS   4
#define GEVR_HOUSE_STAIR_CELL   0.30f  /* a stair's grid (cells on multiples of it from 0, 0) */
#define GEVR_HOUSE_STAIR_CELLS  1024   /* the most cells one stair's grid has */

/* kinds of opening in a wall */
enum {
    GEVR_HOUSE_DOOR   = 0,   /* DOOR_FRAME: people (and guards) walk through */
    GEVR_HOUSE_WINDOW = 1,   /* WINDOW_FRAME: shots and window entrances only */
    GEVR_HOUSE_GAP    = 2,   /* OPENING: an open doorway with no frame */
    GEVR_HOUSE_BREACH = 3    /* not scanned: where guards blow a way in (gevr_house_breach.h) */
};

typedef struct GevrHouseRoom {
    float floorY;            /* the floor's height */
    float ceilY;             /* the ceiling's height; floorY + 2.4 when unknown */
    int   polyCount;         /* corners of the floor outline, in order */
    float poly[GEVR_HOUSE_MAX_POLY][2];   /* (x, z) */
} GevrHouseRoom;

/* a vertical face from (x0, z0) to (x1, z1), between y0 and y1 */
typedef struct GevrHouseWall {
    int   room;
    float x0, z0, x1, z1, y0, y1;
    int   invisible;         /* INVISIBLE_WALL_FACE: an open side between rooms */
} GevrHouseWall;

typedef struct GevrHouseOpening {
    int   room;
    int   kind;              /* GEVR_HOUSE_DOOR, _WINDOW, _GAP or _BREACH */
    float x0, z0, x1, z1, y0, y1;
    int   closed;            /* a breach not yet blown open: the wall still stands there */
} GevrHouseOpening;

/* furniture: a box turned by yaw about +Y, half sizes hx (along its x) and hz */
typedef struct GevrHouseBox {
    int   room;
    char  label[GEVR_HOUSE_LABEL];   /* Space Setup's: DESK, COUCH, TABLE, OTHER... */
    float cx, cz, yaw, hx, hz, y0, y1;
} GevrHouseBox;

/* A stair between two floors (Space Setup has no stairs: gevr_house_stairs.h finds them in the
 * mesh): where a guard walks above the lower floor, its treads, landings and a landing at the
 * upper floor's height that only the lower floor's room covers. A grid of cells
 * GEVR_HOUSE_STAIR_CELL wide, its corner (x0, z0) on a multiple of it: y[j * nx + i] is the
 * walk's height over cell (i, j), NAN where the lower floor's own floor is (or nothing). The
 * rooms of the lower floor take these heights under the stair (gevr_house_tiles.h). */
#define GEVR_HOUSE_STAIR_STEP   0.25f   /* the highest step a guard takes (and the finder's walk) */
#define GEVR_HOUSE_STAIR_JOIN   0.60f   /* a stair cell and its own floor this near in height meet */
typedef struct GevrHouseStair {
    float lo, hi;            /* the floors it joins */
    float x0, z0;
    int   nx, nz;
    float y[GEVR_HOUSE_STAIR_CELLS];
} GevrHouseStair;

typedef struct GevrHouse {
    int roomCount, wallCount, openingCount, boxCount, stairCount;
    GevrHouseRoom    rooms[GEVR_HOUSE_MAX_ROOMS];
    GevrHouseWall    walls[GEVR_HOUSE_MAX_WALLS];
    GevrHouseOpening openings[GEVR_HOUSE_MAX_OPENINGS];
    GevrHouseBox     boxes[GEVR_HOUSE_MAX_BOXES];
    GevrHouseStair   stairs[GEVR_HOUSE_MAX_STAIRS];
    /* the scanned mesh (all rooms'), play space; owned (malloc), NULL when none */
    float    *meshVerts;     /* xyz per vertex */
    unsigned *meshIdx;       /* three per triangle */
    int       meshVertCount, meshIdxCount;
} GevrHouse;

/* building one; the adds return the new item's index, or -1 when full or invalid */
void gevrHouseInit(GevrHouse *h);          /* an empty house (no mesh) */
void gevrHouseFree(GevrHouse *h);          /* empties it, freeing the mesh */
int  gevrHouseAddRoom(GevrHouse *h, float floorY, float ceilY, const float *xz, int corners);
int  gevrHouseAddWall(GevrHouse *h, int room, float x0, float z0, float x1, float z1,
                      float y0, float y1, int invisible);
int  gevrHouseAddOpening(GevrHouse *h, int room, int kind, float x0, float z0, float x1,
                         float z1, float y0, float y1);
int  gevrHouseAddBox(GevrHouse *h, int room, const char *label, float cx, float cz, float yaw,
                     float hx, float hz, float y0, float y1);
/* the play area as a one-room house, a square of half `half` m about the origin on the floor
 * (the Diorama's figures' room when there is no scan): 0, or -1 */
#define GEVR_HOUSE_PLAY_AREA_HALF 2.0f
int  gevrHousePlayArea(GevrHouse *h, float half);
/* a stair (heights nx * nz, NAN none; x0, z0 snapped to the grid): its index, or -1 */
int  gevrHouseAddStair(GevrHouse *h, float lo, float hi, float x0, float z0, int nx, int nz, const float *y);
/* the stair walk's height over (x, z) on the floor at floorY (a stair's lo within 0.5 m), its
 * cell's: NAN where no stair is */
float gevrHouseStairY(const GevrHouse *h, float floorY, float x, float z);
/* the grid cell's height of stair s (NAN outside it or none) */
float gevrHouseStairCell(const GevrHouse *h, int s, int i, int j);
/* Where a stair is, the floor at floorY has no floor at (x, z) (1): the hole a stair comes up
 * through on its upper floor (not over its foot, a step off the lower floor), or on its lower
 * floor the top of the stair (a step below the upper floor at most) that an upper room covers,
 * which is the upper floor's. Else 0. */
int  gevrHouseStairLeaves(const GevrHouse *h, float floorY, float x, float z);
/* adds a mesh's triangles (another room's mesh appends): 0, or -1 out of memory */
int  gevrHouseAddMesh(GevrHouse *h, const float *xyz, int verts, const unsigned *idx, int indices);
/* a deep copy (the mesh too): 0, or -1 out of memory (dst then empty) */
int  gevrHouseCopy(GevrHouse *dst, const GevrHouse *src);
/* Square with the axes. Everything built from a house walks grids on the x and z axes (the
 * stair finder's 10 and 30 cm cells, the nav grid, the floor tiles), and a scan comes in the
 * play space's axes, at whatever angle the house stands to them: a stair at 30 degrees to them
 * is a ragged band of cells two wide that a walk a cell at a time could not climb, and it came
 * out joined or not by that angle alone (owner 2026-12-08: one stair, 4 joins between the floors
 * on one launch, 1 on the next, none in the 14:24 scan). So the house is turned to have its
 * walls on the axes first, and the turn goes in its frame (gevrHouseSetLiveTurned).
 * gevrHouseSquareYaw: the turn (degrees, -45..45, gevrHouseFrameApply's sense) that puts the
 * bulk of the walls and floor outlines on the axes. gevrHouseTurn: every point p of the house
 * to R(deg) p, its boxes' yaw with them; its stairs are dropped (a grid does not turn): find
 * them again from the mesh. gevrHouseSquare: turns h by its square yaw when that is more than
 * GEVR_HOUSE_SQUARE_DEG and h can lose its stairs (it has none, or a mesh to find them in);
 * the turn made, 0 when none. */
#define GEVR_HOUSE_SQUARE_DEG 0.5f
float gevrHouseSquareYaw(const GevrHouse *h);
void  gevrHouseTurn(GevrHouse *h, float deg);
float gevrHouseSquare(GevrHouse *h);

/* the text form: 0, or -1 (a read failure leaves h empty) */
int  gevrHouseWrite(const GevrHouse *h, FILE *f);
int  gevrHouseRead(GevrHouse *h, FILE *f);
int  gevrHouseSave(const GevrHouse *h, const char *path);
int  gevrHouseLoad(GevrHouse *h, const char *path);

/* questions about it */
int   gevrHouseRoomAt(const GevrHouse *h, float x, float y, float z);   /* room, or -1 */
int   gevrHousePointInRoom(const GevrHouse *h, int room, float x, float z);
float gevrHouseRoomArea(const GevrHouse *h, int room);
/* a house a round can play in: a room with a floor outline a guard can stand on (a scan whose
 * floors failed to load has rooms but no outlines) */
#define GEVR_HOUSE_MIN_FLOOR 0.5f   /* m2 */
int   gevrHouseUsable(const GevrHouse *h);
/* the distinct floor heights (rooms within 0.5 m share one), lowest first */
int   gevrHouseFloorLevels(const GevrHouse *h, float *levels, int max);
/* one line for the log: rooms, floors, walls, doors, windows, furniture, mesh */
void  gevrHouseDescribe(const GevrHouse *h, char *out, int size);

/* the headset's current scan: filled by the platform reader, revision bumped each time */
const GevrHouse *gevrHouseLive(void);
unsigned gevrHouseLiveRevision(void);
void gevrHouseSetLive(const GevrHouse *h);  /* copies it */
/* ask the platform reader to read the room (house mode, the dump switch) */
void gevrHouseRequestScan(void);
int  gevrHouseScanRequested(void);
/* Options > Mixed reality's Scan the house again: the platform runs its room setup (Quest's
 * Space Setup) and reads the rooms again after it. The reader says whether it can. */
void gevrHouseRequestRescan(int on);         /* 0 takes back one not yet taken */
int  gevrHouseRescanPending(void);
int  gevrHouseTakeRescan(void);              /* the reader's: 1 once per request */
void gevrHouseSetRescanSupported(int on);
int  gevrHouseRescanSupported(void);

/* The play space moves under the scan: a recentre or a Guardian change puts its origin
 * somewhere else (OpenXR's reference-space-change event). A frame maps a point in the play
 * space of its time to the first play space's: out = (x, y, z) + R(yaw) in, yaw in degrees
 * about +Y in OpenXR's sense (a turn from -Z toward -X). Play space and house metres share
 * OpenXR's axes. */
typedef struct GevrHouseFrame { float yaw, x, y, z; } GevrHouseFrame;
void gevrHouseFrameApply(const GevrHouseFrame *f, const float in[3], float out[3]);
void gevrHouseFrameUnapply(const GevrHouseFrame *f, const float in[3], float out[3]);
void gevrHouseFrameThen(GevrHouseFrame *f, const GevrHouseFrame *step);   /* f = f, after step */
/* the platform: the new origin's pose in the old space (the event's poseInPreviousSpace) */
void gevrHousePlaySpaceMoved(float yawDeg, float x, float y, float z);
/* One recenter changes LOCAL and LOCAL_FLOOR together, and the runtime sends an event for
 * each: the house takes a change once. own: the event is the play space's own type; at: its
 * change time; ownAt: the times of the play space's own events, queued or already taken. 1 the
 * house takes this event's move (an own event always; another space's only when no own one
 * came for the same change, its height then dropped: LOCAL's is the head's). */
int gevrHouseMoveTaken(int own, long long at, const long long *ownAt, int n);
/* The scan's own anchors (Quest's scene spaces) never move with the play space, so they say
 * where it went whatever the runtime's event says or whether one came (owner 2026-12-07: a
 * recenter still threw the house off the room with the events taken once). ref: the play
 * frame when the anchor read refPos / refYaw (play metres; refYaw the yaw of a level
 * direction fixed to the anchor, gevrHouseYawOf); now it reads nowPos / nowYaw; out: the
 * play frame now. */
float gevrHouseYawOf(float dx, float dz);
void  gevrHouseFrameFromAnchor(const GevrHouseFrame *ref, const float refPos[3], float refYaw,
                               const float nowPos[3], float nowYaw, GevrHouseFrame *out);
/* a move worth taking: tracking's own small corrections of an anchor are left alone */
#define GEVR_HOUSE_FRAME_M   0.03f
#define GEVR_HOUSE_FRAME_DEG 1.0f
int   gevrHouseFrameDiffers(const GevrHouseFrame *a, const GevrHouseFrame *b);
void  gevrHouseSetPlayFrame(const GevrHouseFrame *f);
const GevrHouseFrame *gevrHousePlayFrame(void);   /* the play space's now */
const GevrHouseFrame *gevrHouseLiveFrame(void);   /* the play space's when the live scan came */
/* gevrHouseSetLive for a scan turned by gevrHouseTurn(turnDeg) after it was read: its frame is
 * the play space's then, turned the same, so the house still sits on the room */
void  gevrHouseSetLiveTurned(const GevrHouse *h, float turnDeg);
/* a point in the play space now, in the metres of a scan taken in `scan`'s play space;
 * and how far that scan's axes are turned from the play space's now (degrees) */
void  gevrHousePlayToScan(const GevrHouseFrame *scan, const float play[3], float house[3]);
void  gevrHouseScanToPlay(const GevrHouseFrame *scan, const float house[3], float play[3]);
float gevrHousePlayToScanYaw(const GevrHouseFrame *scan);

#ifdef __cplusplus
}
#endif

#endif
