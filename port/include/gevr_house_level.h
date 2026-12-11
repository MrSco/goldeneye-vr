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
#include "gevr_house_pack.h"
#include "gevr_house_spot.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the house for the stage loads to come (copied), or NULL for none */
void gevrHouseLevelChoose(const GevrHouse *h);
/* a house is chosen (the next load adds it) */
int  gevrHouseLevelChosen(void);
/* Online (step 8): the house a host plays its rounds in, packed for its peers: a u32 (LE)
 * length, that many bytes of gevr_house_pack.h's pack, then its stations as text (the wall
 * buys and box where they stand, gevrHouseStationsText). The size, 0 none, -1 too big; and
 * a client's, as it arrived (NULL: none). A client plays "Your House" rounds in the host's
 * house, never its own scan, with the stations where the host put them. */
#define GEVR_HOUSE_STATIONS_TEXT 4096
#define GEVR_HOUSE_NET_MAX (4 + GEVR_HOUSE_PACK_MAX + GEVR_HOUSE_STATIONS_TEXT)
int  gevrHouseLevelPackSource(unsigned char *out, int max);
void gevrHouseLevelSetNet(const unsigned char *pack, int size);
/* net_core.c: this machine took the match over (1: it hosts on in the old host's house, as the
 * peers have it), or Your House went off (0: its own scan from now) */
void gevrHouseLevelKeepNet(int keep);
/* "Your House" is the host's house here: a client's, or the old host's kept by a host that took
 * the match over (never this machine's own scan, nor its saved stations) */
int  gevrHouseLevelUsingNet(void);
/* then the host's stations text (NUL-ended), or NULL (not in the host's house, none came) */
const char *gevrHouseLevelNetStations(void);
/* a host that took the match over moved a station: kept with the old host's house */
void gevrHouseLevelSetNetStations(const char *text);
/* ... and the house pad Horde's round starts on there, the host's (its "start" line), or -1.
 * The host picks it from where its headset stands; a joiner's own pick (the most open floor)
 * put a PC in a room of its own, owner 2026-12-07. */
int  gevrHouseLevelNetStart(void);
/* gevr_house_station.c: the stations as text for house h (where they stand this round, else
 * where a player put them in it before), its length (0 none); and a client's, applied live
 * once the host's change */
int  gevrHouseStationsText(const GevrHouse *h, char *out, int max);
void gevrHouseStationsNetChanged(void);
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
void  gevrHouseLevelToPlay(const float house[3], float play[3]);
float gevrHouseLevelYawFromPlay(void);
/* The Diorama's figures (step 7): the room the headset scanned, in a solo level played in
 * the Diorama, at GEVR_HOUSE_FIGURE_CM world cm per real metre (a 180 cm guard stands 30 cm
 * tall on the real floor). A guard or Bond plucked off the table goes into it and plays on
 * with the game's own AI and gunfire. */
#define GEVR_HOUSE_FIGURE_CM 600.0f
int   gevrHouseLevelFigures(void);
/* the house's rays and the bodies' walls are wanted: a house round's from its load, the
 * figures' room's from a figure's first landing in it (gevrHouseLevelUse: 1 the first time) */
int   gevrHouseLevelUsed(void);
int   gevrHouseLevelUse(void);
/* room is one of the house's (stan room ids; no BG, no portals) */
int  gevrHouseLevelIsRoom(int room);
const GevrHouse *gevrHouseLevelHouse(void);
/* the mesh's heights for the stairs warning (gevr_house_drop.h), made when first asked; NULL with
 * no mesh */
struct GevrHouseHeights;
const struct GevrHouseHeights *gevrHouseLevelHeights(void);
const GevrHouseStanPlace *gevrHouseLevelPlace(void);
/* where the house stands in the level, seen out of it (gevr_house_spot.h): NULL with none */
const GevrHouseSpot *gevrHouseLevelSpot(void);
int  gevrHouseLevelFloors(void);
const GevrHouseTiles *gevrHouseLevelFloor(int floor);
/* that floor's height (house metres) */
float gevrHouseLevelFloorY(int floor);
/* a house round's floors in world cm, lowest first (at most max): 0 outside one */
int   gevrHouseRoundFloorsWorld(float *y, int max);
/* triangle tri of floor's tiles in the loaded stan, or NULL */
void *gevrHouseLevelTile(int floor, int tri);
/* a tile out of a door of the house (a stub: a door out, a breach), the level's side, where
 * guards come in from; a player's own move may not step onto it (owner, 2026-12-08: "the PC
 * player that joined as a client can go through the windows and doors out into the level, and
 * we shouldn't let that happen"; the headset's player has the real walls) */
int  gevrHouseLevelTileIsStub(const void *tile);
const GevrHousePads *gevrHouseLevelPads(void);

/* Step 10 part 3 (gevr_house_cut.h): the house's tiles stand at its spot in the level, the
 * level's floor under it is cut away, and its doors out on the lowest floor join the level's
 * floor outside them. 0 when the house stands beside the level (no spot, the Diorama's figures,
 * or a cut that did not fit). */
int  gevrHouseLevelInLevel(void);
/* world cm (x, y, z) over the house's cells, inside its height band: the level that stood there
 * is gone (its floor; its pads and things are put out of the way at the setup) */
int  gevrHouseLevelCutInside(float x, float y, float z);
/* door out `opening` joins the level's floor (its stub ends on it, linked both ways) */
int  gevrHouseLevelDoorJoined(int opening);
/* how many doors out join the level's floor (0 when the house stands beside the level) */
int  gevrHouseLevelDoorsJoined(void);
/* a level tile (a stan tile in memory) that was cut: a pad named for it finds its first piece,
 * which may not be the one it stands on */
int  gevrHouseLevelTileWasCut(const void *tile);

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
