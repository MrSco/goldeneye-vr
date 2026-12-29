#ifndef GEVR_VIEWROOM_H
#define GEVR_VIEWROOM_H
/*
 * Rooms nothing leads out of (#448).
 *
 * What the game draws starts at the room Bond stands in: that room, what shows through its
 * portals, and what the level's own list of commands adds for it. A room without a portal
 * that the list never names as a place to look from draws itself and nothing else. Retail
 * never let Bond stand in one. The boat does: Dam's island is room 81, listed as seen from
 * the lake and the dam, with no line for looking back, so from there the water, the
 * mountains and the dam were gone, and stayed gone across the lake until there was floor of
 * the level's under him again.
 *
 * Such a room is looked out of as if from the room that sees it, and drawn as well.
 */

typedef struct GevrViewPortal {
    int a, b;                       /* the rooms on either side */
} GevrViewPortal;

typedef struct GevrViewBox {
    float min[3], max[3];
} GevrViewBox;

#define GEVR_VIEW_OWN 0             /* it has a way out: the game's own walk */
#define GEVR_VIEW_ALL (-1)          /* no room sees it either: every room on screen, as on a level without portals */

/* the level's list, as loaded (u8 type, u8 length in commands, s32 argument); NULL for a level without one */
int gevrViewScriptNames(const void *script, int room);              /* some command asks "is he in this room" */
int gevrViewScriptShows(const void *script, int from, int room);    /* from there, with no portal to look through, the list adds room */

/* GEVR_VIEW_OWN, GEVR_VIEW_ALL, or the room to look out of. boxes are indexed by room, 1..rooms-1 */
int gevrViewRoomFor(int room, const GevrViewPortal *portals, int numPortals, const void *script,
                    const GevrViewBox *boxes, int rooms);

#endif
