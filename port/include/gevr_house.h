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
#define GEVR_HOUSE_MAX_BOXES    256
#define GEVR_HOUSE_LABEL        24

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

typedef struct GevrHouse {
    int roomCount, wallCount, openingCount, boxCount;
    GevrHouseRoom    rooms[GEVR_HOUSE_MAX_ROOMS];
    GevrHouseWall    walls[GEVR_HOUSE_MAX_WALLS];
    GevrHouseOpening openings[GEVR_HOUSE_MAX_OPENINGS];
    GevrHouseBox     boxes[GEVR_HOUSE_MAX_BOXES];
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
/* adds a mesh's triangles (another room's mesh appends): 0, or -1 out of memory */
int  gevrHouseAddMesh(GevrHouse *h, const float *xyz, int verts, const unsigned *idx, int indices);
/* a deep copy (the mesh too): 0, or -1 out of memory (dst then empty) */
int  gevrHouseCopy(GevrHouse *dst, const GevrHouse *src);

/* the text form: 0, or -1 (a read failure leaves h empty) */
int  gevrHouseWrite(const GevrHouse *h, FILE *f);
int  gevrHouseRead(GevrHouse *h, FILE *f);
int  gevrHouseSave(const GevrHouse *h, const char *path);
int  gevrHouseLoad(GevrHouse *h, const char *path);

/* questions about it */
int   gevrHouseRoomAt(const GevrHouse *h, float x, float y, float z);   /* room, or -1 */
int   gevrHousePointInRoom(const GevrHouse *h, int room, float x, float z);
float gevrHouseRoomArea(const GevrHouse *h, int room);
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
const GevrHouseFrame *gevrHousePlayFrame(void);   /* the play space's now */
const GevrHouseFrame *gevrHouseLiveFrame(void);   /* the play space's when the live scan came */
/* a point in the play space now, in the metres of a scan taken in `scan`'s play space;
 * and how far that scan's axes are turned from the play space's now (degrees) */
void  gevrHousePlayToScan(const GevrHouseFrame *scan, const float play[3], float house[3]);
void  gevrHouseScanToPlay(const GevrHouseFrame *scan, const float house[3], float play[3]);
float gevrHousePlayToScanYaw(const GevrHouseFrame *scan);

#ifdef __cplusplus
}
#endif

#endif
