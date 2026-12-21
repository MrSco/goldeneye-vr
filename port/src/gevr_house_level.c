/*
 * The house in the level being loaded: see port/include/gevr_house_level.h.
 */
#include "gevr_house_level.h"
#include "gevr_house_breach.h"
#include "gevr_house_cut.h"
#include "gevr_house_drop.h"
#include "gevr_house_pack.h"
#include "gevr_house_stairs.h"
#include "gevr_stage.h"
#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GevrHouse s_chosen;
static int s_isChosen;
static GevrHouseFrame s_chosenFrame;   /* the play space it was scanned in (gevr_house.h) */
static int s_figures;                  /* the Diorama's figures' room, GEVR_HOUSE_FIGURE_CM */

/* this load's */
static float s_levelScale;
static int s_bgRooms = -1;
static int s_loaded;
/* the house's rays and the bodies' walls are wanted: from the load in a house round, from a
 * figure's first landing in the Diorama's figures' room (review R7, 2026-12-05) */
static int s_used;
static GevrHouseStanPlace s_place;
static GevrHouseTiles s_floors[GEVR_HOUSE_MAX_ROOMS];
static float s_levels[GEVR_HOUSE_MAX_ROOMS];
static int s_floorCount;
static size_t *s_tileOffsets;
static uint8_t *s_stan;
static GevrHousePads s_pads;
static GevrHouseSpot s_spot;   /* where it stands in the level, seen out of it */
static GevrHouseCut s_cut;     /* the level's floor cut under it, its doors joined (step 10 part 3) */
/* the breaches (gevr_house_breach.h): openings s_breachFirst.. of s_chosen, s_breachOpen open */
static int s_breachFirst, s_breachCount, s_breachOpen;
static unsigned s_breachRevision;
static GevrHouseHeights s_heights;   /* the stairs warning's (gevr_house_drop.h), made when first asked */
static int s_heightsTried;

void gevrHouseLevelChoose(const GevrHouse *h)
{
    gevrHouseFree(&s_chosen);
    s_isChosen = 0;
    if (h && h->roomCount > 0 && gevrHouseCopy(&s_chosen, h) == 0) s_isChosen = 1;
}

int gevrHouseLevelChosen(void) { return s_isChosen; }

/* The Diorama's figures' room goes in at every solo load where the Diorama can be turned on,
 * mostly to sit unused: it keeps what a live switch needs then (the rooms, walls, doors,
 * furniture and stairs: its tiles, pads and stan), not the scan's mesh (a Quest room mesh,
 * 150 000 triangles, copied at every load). The see-through surfaces and the stairs warning of a
 * house round use it; here only blood sprays did, and they now land on the walls, floors,
 * ceilings and furniture as the shots do (review R7, 2026-12-05) */
static void houseChooseBare(const GevrHouse *h)
{
    GevrHouse *bare = h ? (GevrHouse *)malloc(sizeof(GevrHouse)) : NULL;
    if (!bare) {
        gevrHouseLevelChoose(h);
        return;
    }
    memcpy(bare, h, sizeof(GevrHouse));
    bare->meshVerts = NULL;
    bare->meshIdx = NULL;
    bare->meshVertCount = bare->meshIdxCount = 0;
    gevrHouseLevelChoose(bare);
    free(bare);
    sysLogPrintf(LOG_NOTE, "house: the figures' room keeps no scan mesh (%d triangles left out)", h->meshIdxCount / 3);
}

static void levelForget(void)
{
    int f;
    for (f = 0; f < s_floorCount; f++) gevrHouseTilesFree(&s_floors[f]);
    s_floorCount = 0;
    free(s_tileOffsets);
    s_tileOffsets = NULL;
    gevrHousePadsFree(&s_pads);
    memset(&s_spot, 0, sizeof(s_spot));
    gevrHouseCutFree(&s_cut);
    s_stan = NULL;
    s_loaded = 0;
    s_used = 0;
    s_breachOpen = 0;
    s_breachRevision++;
    gevrHouseHeightsFree(&s_heights);
    s_heightsTried = 0;
}

/* --house <file>: the PC build's scan (tests, flat play); read once */
static GevrHouse s_file;
static int s_hasFile;
static float s_fileTurn;   /* degrees gevrHouseSquare turned it: its frame turns back with it */

static void houseArgs(void)
{
    static int argsRead;
    const char *path;
    if (argsRead) return;
    argsRead = 1;
    path = sysArgGetString("--house");
    if (!path) return;
    gevrHouseInit(&s_file);
    if (gevrHouseLoad(&s_file, path) == 0 && s_file.roomCount > 0) {
        char line[256];
        int s;
        const float squared = gevrHouseSquare(&s_file);   /* as the headset's reader does */
        if (squared != 0.0f) {
            sysLogPrintf(LOG_NOTE, "house: turned %.1f deg to square with the axes", squared);
            s_fileTurn = squared;
        }
        gevrHouseFindStairs(&s_file);   /* a scan saved before stairs were found: its mesh's */
        for (s = 0; s < s_file.stairCount; s++)
            sysLogPrintf(LOG_NOTE, "house: stair %d from %.2f m up to %.2f m, %d x %d cells at %.2f %.2f", s,
                         s_file.stairs[s].lo, s_file.stairs[s].hi, s_file.stairs[s].nx, s_file.stairs[s].nz,
                         s_file.stairs[s].x0, s_file.stairs[s].z0);
        gevrHouseDescribe(&s_file, line, sizeof(line));
        s_hasFile = 1;
        sysLogPrintf(LOG_NOTE, "house: --house %s: %s", path, line);
    } else {
        gevrHouseFree(&s_file);
        sysLogPrintf(LOG_WARNING, "house: could not read %s", path);
    }
}

/* online: the host's house (step 8), as it arrived, and its stations */
static GevrHouse s_net;
static int s_hasNet;
static unsigned char s_netPack[GEVR_HOUSE_PACK_MAX];   /* the house's bytes, to see a change */
static int s_netPackSize;
static char s_netStations[GEVR_HOUSE_STATIONS_TEXT];
/* this machine took the match over (a host migration) in the old host's house: it hosts on in it */
static int s_netKept;
extern int netHouseFromHost(void);   /* net_core.c: a client in a match (the host's house is the one) */

void gevrHouseLevelSetNet(const unsigned char *pack, int size)
{
    char line[256];
    int houseSize, textSize;
    if (!pack || size <= 0) {
        s_hasNet = 0;
        s_netKept = 0;
        s_netPackSize = 0;
        s_netStations[0] = 0;
        gevrHouseFree(&s_net);
        sysLogPrintf(LOG_NOTE, "house: the host's house let go");
        return;
    }
    houseSize = size >= 4 ? (int)(pack[0] | (pack[1] << 8) | (pack[2] << 16) | ((unsigned)pack[3] << 24)) : -1;
    textSize = size - 4 - houseSize;
    if (houseSize <= 0 || houseSize > GEVR_HOUSE_PACK_MAX || textSize < 0 || textSize >= GEVR_HOUSE_STATIONS_TEXT) {
        sysLogPrintf(LOG_WARNING, "house: the host's house did not read (%d bytes)", size);
        return;
    }
    memcpy(s_netStations, pack + 4 + houseSize, (size_t)textSize);
    s_netStations[textSize] = 0;
    /* the same house, its stations moved: the house stays as it is (a round may be in it) */
    if (s_hasNet && houseSize == s_netPackSize && memcmp(s_netPack, pack + 4, (size_t)houseSize) == 0) {
        sysLogPrintf(LOG_NOTE, "house: the host's stations arrived (%d bytes)", textSize);
        gevrHouseStationsNetChanged();
        return;
    }
    s_hasNet = 0;
    s_netPackSize = 0;
    if (gevrHouseUnpack(&s_net, pack + 4, houseSize) != 0 || s_net.roomCount <= 0) {
        sysLogPrintf(LOG_WARNING, "house: the host's house did not read (%d bytes)", size);
        return;
    }
    memcpy(s_netPack, pack + 4, (size_t)houseSize);
    s_netPackSize = houseSize;
    s_hasNet = 1;
    gevrHouseDescribe(&s_net, line, sizeof(line));
    sysLogPrintf(LOG_NOTE, "house: the host's house arrived (%d bytes): %s", size, line);
    gevrHouseStationsNetChanged();
}

int gevrHouseLevelUsingNet(void)
{
    return netHouseFromHost() || (s_netKept && s_hasNet);
}

const char *gevrHouseLevelNetStations(void)
{
    return gevrHouseLevelUsingNet() && s_hasNet && s_netStations[0] ? s_netStations : NULL;
}

/* a host that took the match over keeps where its stations stand now with the old host's house,
 * as it would its own scan's in the save folder: a retry, a restart and a joiner have them */
void gevrHouseLevelSetNetStations(const char *text)
{
    if (s_netKept && s_hasNet && text) snprintf(s_netStations, sizeof(s_netStations), "%s", text);
}

int gevrHouseLevelNetStart(void)
{
    const char *at = gevrHouseLevelNetStations();
    int pad;
    while (at && *at) {
        if (sscanf(at, "start %d", &pad) == 1 && pad >= 0) return pad;
        at = strchr(at, '\n');
        if (at) at++;
    }
    return -1;
}

static const GevrHouse *houseSourceOwn(void);

/* the scan "Your House" plays in: a client's, the host's (a host that took the match over, the
 * old host's still); else --house's, else the headset's own */
static const GevrHouse *houseSource(void)
{
    if (gevrHouseLevelUsingNet()) return s_hasNet && gevrHouseUsable(&s_net) ? &s_net : NULL;
    return houseSourceOwn();
}

/* The host that took a Your House match over plays on in the house the match started in, as
 * every peer has it: packed for those who come back or join, and loaded at a restart (review
 * 2026-12-10: it packed its own scan, so a PC or browser host sent the peers no house, and a
 * headset host its own rooms, mid-match). Until Your House is turned off, or the session ends
 * (gevrHouseLevelSetNet(NULL)); turned on again, it is this machine's own scan. */
void gevrHouseLevelKeepNet(int keep)
{
    char line[256];
    if (keep && s_hasNet && !s_netKept) {
        s_netKept = 1;
        gevrHouseDescribe(&s_net, line, sizeof(line));
        sysLogPrintf(LOG_NOTE, "house: hosting on in the old host's house: %s", line);
    } else if (!keep && s_netKept) {
        s_netKept = 0;
        sysLogPrintf(LOG_NOTE, "house: the old host's house goes with Your House off");
    }
}

int gevrHouseLevelPackSource(unsigned char *out, int max)
{
    const GevrHouse *h = houseSource();
    int n, text;
    if (!h) return 0;
    if (max < 4) return -1;
    n = gevrHousePack(h, out + 4, max - 4);
    if (n <= 0) return n;
    out[0] = (unsigned char)n; out[1] = (unsigned char)(n >> 8);
    out[2] = (unsigned char)(n >> 16); out[3] = (unsigned char)(n >> 24);
    text = max - 4 - n > GEVR_HOUSE_STATIONS_TEXT - 1 ? GEVR_HOUSE_STATIONS_TEXT - 1 : max - 4 - n;
    text = text > 0 ? gevrHouseStationsText(h, (char *)out + 4 + n, text + 1) : 0;
    return 4 + n + text;
}

/* this machine's own scan (--house's, revision 0, or the headset's), to play and host in: one a
 * round can play in (gevrHouseUsable) and within the pack's reach. Past it every peer refuses the
 * house as it arrives (gevrHouseUnpack), so the host played in a house its clients did not have
 * (review 2026-12-10): refused here by the same check, and said once a scan */
static int houseOwnUsable(const GevrHouse *h, unsigned revision)
{
    static const GevrHouse *s_said;
    static unsigned s_saidRevision;
    if (!gevrHouseUsable(h)) return 0;
    if (gevrHouseInReach(h)) return 1;
    if (s_said != h || s_saidRevision != revision) {
        s_said = h;
        s_saidRevision = revision;
        sysLogPrintf(LOG_WARNING, "house: %s reaches past %.0f m from the play space: refused, as a peer refuses such a house",
                     h == &s_file ? "--house's scan" : "the headset's scan", (double)GEVR_HOUSE_PACK_REACH);
    }
    return 0;
}

static const GevrHouse *houseSourceOwn(void)
{
    houseArgs();
    /* a scan with no floor a guard can stand on is no house (review, 2026-12-05: its rooms alone
     * turned YOUR HOUSE on, and the round loaded with no tiles) */
    if (s_hasFile) return houseOwnUsable(&s_file, 0) ? &s_file : NULL;
    if (gevrHouseLive()->roomCount > 0)
        return houseOwnUsable(gevrHouseLive(), gevrHouseLiveRevision()) ? gevrHouseLive() : NULL;
    /* none yet: ask the headset for its rooms (vr_openxr.cpp's scene pass, a few seconds;
     * the YOUR HOUSE row shows once they arrive). Elsewhere the request does nothing. */
    gevrHouseRequestScan();
    return NULL;
}

int gevrHouseLevelAvailable(void) { return houseSource() != NULL; }

extern int netRoundHouse(void);   /* net_core.c: a Horde round in the house */
extern int netHordeActive(void);
extern int netIsActive(void);
extern int vr_mr_diorama_chosen(void);   /* vr_mr.cpp: solo's Diorama (set while the stage loads) */
extern int vr_mr_diorama_reachable(void);   /* vr_mr.cpp: one can be switched to mid-mission */
extern int getPlayerCount(void);         /* player.c */

/* the Diorama's figures' room goes in as a stage loads wherever the Diorama can be turned on,
 * not only where it is on already: the stan has no room to grow mid-mission (it is converted in
 * place in the stage's pool, and its tiles are pointed at by every prop, pad and chr), so a
 * Diorama switched on later finds it ready (owner, 2026-12-05: plucking mid-mission worked in
 * 0.5.34). Nothing of it draws or runs until a figure lands in it. Online too, in a headset
 * (owner, 2026-12-21: "turn the house on online since its just for the player in diorama's
 * view"): co-op, Horde, a spectator; this machine's alone, without the pads and furniture a
 * solo house has (gevr_house_setup.c), so nothing of it differs from the others' games. Never
 * split screen (no Diorama there). GEVR_HOUSE_FIGURES: the PC rig's, which has no Diorama
 * ("live": as a headset with the Diorama off at the load) */
extern int gevrVrReady(void);            /* vr_openxr.cpp: a headset session */
extern int gevrLocalViewCount(void);     /* split screen's views */
extern int gevrNetConfigPve(void);       /* online co-op or Horde */
extern int gevrLocalWatches(void);       /* this machine's player watches */
static int houseFiguresWanted(void)
{
    const char *e = getenv("GEVR_HOUSE_FIGURES");
    if (gevrLocalViewCount() > 1) return 0;
    if (netIsActive()) {
        if (!gevrNetConfigPve() && !gevrLocalWatches()) return 0;
        return gevrVrReady() || (e && strcmp(e, "live") != 0);
    }
    if (getPlayerCount() > 1) return 0;
    if (e && strcmp(e, "live") != 0) return 1;
    return vr_mr_diorama_chosen() || vr_mr_diorama_reachable();
}

void gevrHouseLevelPrepare(float levelScale, int bgRooms)
{
    const GevrHouse *want = NULL;
    houseArgs();
    s_figures = 0;
    /* a "Your House" Horde round; outside Horde, --house puts every stage in it (tests) */
    if (netRoundHouse()) {
        want = houseSource();
        if (!want) sysLogPrintf(LOG_WARNING, "house: a Your House round, but no scan; the level plays as it is");
    } else if (houseFiguresWanted()) {
        /* the Diorama, solo: the room its figures are plucked into (step 7; GEVR_HOUSE_FIGURES:
         * the PC rig's, which has no Diorama) */
        want = houseSourceOwn();
        if (!want) {
            /* no scan (Space Setup never run): the play area is the room, so a plucked guard
             * still lands as his own level chr (the owner: the game's AI everywhere, none of
             * the room's own) */
            static GevrHouse s_playArea;
            if (s_playArea.roomCount > 0 || gevrHousePlayArea(&s_playArea, GEVR_HOUSE_PLAY_AREA_HALF) == 0) {
                want = &s_playArea;
                sysLogPrintf(LOG_NOTE, "house: no scan; the figures' room is the play area (%.1f m square)",
                             2.0f * GEVR_HOUSE_PLAY_AREA_HALF);
            }
        }
        s_figures = want != NULL;
    } else if (s_hasFile && !netHordeActive()) {
        want = houseOwnUsable(&s_file, 0) ? &s_file : NULL;   /* as houseSourceOwn */
    }
    if (want) {
        char line[256];
        gevrHouseDescribe(want, line, sizeof(line));
        sysLogPrintf(LOG_NOTE, "house: chosen%s: %s", s_figures ? " for the Diorama's figures" : "", line);
    }
    if (s_figures) houseChooseBare(want);
    else gevrHouseLevelChoose(want);
    /* the headset's scan keeps the play space it was read in; a file is taken as now's */
    s_chosenFrame = want == gevrHouseLive() ? *gevrHouseLiveFrame() : *gevrHousePlayFrame();
    if (s_hasFile && want == &s_file) s_chosenFrame.yaw -= s_fileTurn;   /* as gevrHouseSetLiveTurned */
    levelForget();
    s_levelScale = levelScale;
    s_bgRooms = bgRooms;
}

int gevrHouseBgRoomCount(const uint8_t *bg)
{
    const struct gevrBgRoom *rooms;
    uint32_t at;
    int n = 0, i;
    memcpy(&at, bg + 4, 4);
    rooms = (const struct gevrBgRoom *)(const void *)(bg + (at & 0xFFFFFF));
    for (i = 1; rooms[i].primary != NULL; i++) n++;
    return n;
}

/* where the house stands in the level (step 10): its ways out are the breaches and the doors and
 * windows out (on an outside wall, or an entrance pad's), as gevr_house_slice.c shows them */
static void houseSpot(const uint8_t *data, const GevrStanInfo *info)
{
    GevrHouseSpotWay ways[GEVR_HOUSE_SPOT_WAYS];
    int n = 0, i, k;
    for (i = 0; i < s_chosen.openingCount && n < GEVR_HOUSE_SPOT_WAYS; i++) {
        int out = s_chosen.openings[i].kind == GEVR_HOUSE_BREACH || gevrHouseOpeningOutside(&s_chosen, i);
        for (k = 0; k < s_pads.count && !out; k++)
            out = s_pads.pads[k].kind == GEVR_PAD_ENTRANCE && s_pads.pads[k].opening == i;
        if (!out) continue;
        gevrHouseOpeningFrame(&s_chosen, i, ways[n].mid, ways[n].out);
        n++;
    }
    if (s_figures) return;   /* the Diorama's figures' room is never seen out of */
    if (gevrHouseSpotFind(data, info, s_levelScale, &s_chosen, s_floors, s_levels, s_floorCount, s_place.cm, ways, n,
                          &s_spot) != 0 || !s_spot.found) {
        memset(&s_spot, 0, sizeof(s_spot));
        sysLogPrintf(LOG_NOTE, "house: no spot in the level to stand in; its ways out show nothing");
        return;
    }
    sysLogPrintf(LOG_NOTE, "house: stands in the level at %.0f %.0f %.0f cm (ground %d, score %d, %s, %d ways out, %d rooms)",
                 s_spot.origin[0], s_spot.origin[1], s_spot.origin[2], s_spot.ground, s_spot.score,
                 s_spot.strict ? "open" : "the least bad", n, s_spot.roomCount);
}

/* the cut's doors (gevr_house_cut.h): a joined door's entrance pad goes to its stub's middle,
 * between the door and the level, on the stub as it is now */
static void houseDoorsJoined(void)
{
    int d, k;
    sysLogPrintf(LOG_NOTE, "house: in the level, its floor cut out of the level's: %d of %d tiles cut into %d pieces, %d took points, %d x %d cells; %d of %d doors out join it, %d linked (Horde: the level's pads round it share their uses, two ways in a door)",
                 s_cut.cutTiles, s_cut.levelTiles, s_cut.pieces, s_cut.grown, s_cut.nx, s_cut.nz, s_cut.doorCount,
                 s_cut.doorsOut, gevrHouseLevelDoorsJoined());
    for (d = 0; d < s_cut.doorCount; d++) {
        const GevrHouseCutDoor *door = &s_cut.doors[d];
        for (k = 0; k < s_pads.count; k++) {
            GevrHousePad *pad = &s_pads.pads[k];
            int tri;
            if (pad->kind != GEVR_PAD_ENTRANCE || pad->opening != door->opening || pad->floor != door->floor) continue;
            tri = gevrHouseTileAt(&s_floors[door->floor], door->pad[0], door->pad[2]);
            if (tri < 0) break;
            pad->x = door->pad[0];
            pad->z = door->pad[2];
            pad->tri = tri;
            pad->y = gevrHouseTileY(&s_floors[door->floor], tri, pad->x, pad->z);
            break;
        }
        sysLogPrintf(LOG_NOTE, "house: door %d out %s the level's floor (its stub ends at %d %d .. %d %d)", door->opening,
                     door->linked ? "joins" : "finds no tile of", door->s0[0], door->s0[2], door->s1[0], door->s1[2]);
    }
}

size_t gevrHouseLevelStan(uint8_t *data, size_t size, size_t capacity)
{
    GevrStanInfo info;
    size_t grown;
    int f, total = 0;
    if (!s_isChosen || s_bgRooms < 0 || s_levelScale <= 0.0f) return size;
    levelForget();
    if (gevrStanInfo(data, size, &info) != 0) {
        sysLogPrintf(LOG_WARNING, "house: the level's stan is not one we know; no house");
        return size;
    }
    if (gevrHouseStanPlanScaled(&s_chosen, &info, s_levelScale, s_bgRooms, s_figures ? GEVR_HOUSE_FIGURE_CM : 100.0f,
                                &s_place) != 0) {
        sysLogPrintf(LOG_WARNING, "house: no room ids or space left beside this level (rooms %d, stan max %d); no house",
                     s_bgRooms, info.maxRoom);
        return size;
    }
    /* a Your House round: where the guards blow their way in (GEVR_HOUSE_BREACHES: the PC tests
     * outside Horde); added once to this load's copy, all closed */
    s_breachFirst = s_chosen.openingCount;
    s_breachCount = 0;
    for (f = 0; f < s_chosen.openingCount; f++)
        if (s_chosen.openings[f].kind == GEVR_HOUSE_BREACH) { s_breachFirst = f; break; }
    if (s_breachFirst < s_chosen.openingCount) {
        s_breachCount = s_chosen.openingCount - s_breachFirst;
        for (f = s_breachFirst; f < s_chosen.openingCount; f++) s_chosen.openings[f].closed = 1;
    } else if (netRoundHouse() || getenv("GEVR_HOUSE_BREACHES")) {
        s_breachCount = gevrHouseBreachSites(&s_chosen, GEVR_HOUSE_BREACH_MAX);
    }
    for (f = s_breachFirst; f < s_breachFirst + s_breachCount; f++) {
        const GevrHouseOpening *o = &s_chosen.openings[f];
        sysLogPrintf(LOG_NOTE, "house: breach %d (opening %d) in room %d at %.2f %.2f, %.2f m high",
                     f - s_breachFirst, f, o->room, 0.5f * (o->x0 + o->x1), 0.5f * (o->z0 + o->z1), o->y1 - o->y0);
    }
    s_floorCount = gevrHouseFloorLevels(&s_chosen, s_levels, GEVR_HOUSE_MAX_ROOMS);
    for (f = 0; f < s_floorCount; f++) {
        if (gevrHouseTilesBuild(&s_floors[f], &s_chosen, s_levels[f]) != 0) memset(&s_floors[f], 0, sizeof(s_floors[f]));
        if (s_floors[f].dropped)
            sysLogPrintf(LOG_WARNING, "house: floor %d: %d pieces of floor left out (too many points)", f, s_floors[f].dropped);
        total += s_floors[f].count;
    }
    /* up and down the stairs: the floors joined where they meet (gevr_house_tiles.h) */
    if (s_chosen.stairCount > 0)
        sysLogPrintf(LOG_NOTE, "house: %d stairs, %d joins between floors", s_chosen.stairCount,
                     gevrHouseTilesCrossLink(s_floors, s_floorCount));
    /* no floor tiles, or no pad on them: no house (the level as it is), before the stan grows */
    if (total == 0 || gevrHousePadsBuild(&s_pads, &s_chosen, s_floors, s_levels, s_floorCount) != 0 || s_pads.count == 0) {
        sysLogPrintf(LOG_WARNING, "house: no floor a guard can stand on (%d tiles, %d pads); no house", total, s_pads.count);
        levelForget();
        return size;
    }
    houseSpot(data, &info);
    s_tileOffsets = (size_t *)malloc(sizeof(size_t) * (size_t)(total + 1));
    if (!s_tileOffsets) { levelForget(); return size; }
    grown = 0;
    if (s_spot.found) {
        /* step 10 part 3: at its spot, the level's floor cut under it, its doors out joined */
        float beside[3];
        memcpy(beside, s_place.origin, sizeof(beside));
        memcpy(s_place.origin, s_spot.origin, sizeof(s_place.origin));
        grown = gevrHouseCutBuild(data, size, capacity, &s_chosen, s_floors, s_floorCount, &s_place, s_spot.ground,
                                  s_tileOffsets, &s_cut);
        if (grown) {
            houseDoorsJoined();
        } else {
            sysLogPrintf(LOG_WARNING, "house: the level's floor could not be cut under it; it stands beside the level");
            memcpy(s_place.origin, beside, sizeof(beside));
            gevrHouseCutFree(&s_cut);
        }
    }
    if (!grown) grown = gevrHouseStanAppend(data, size, capacity, s_floors, s_floorCount, &s_place, s_tileOffsets);
    if (!grown) {
        sysLogPrintf(LOG_WARNING, "house: %d tiles did not fit the level's stan (%u of %u bytes used); no house",
                     total, (unsigned)size, (unsigned)capacity);
        levelForget();
        return size;
    }
    s_stan = data;
    s_loaded = 1;
    s_used = !s_figures;
    sysLogPrintf(LOG_NOTE, "house: %d tiles on %d floors added to the stan at %.0f %.0f %.0f cm, rooms %d..%d, scale %.4f; %d pads, %d links",
                 total, s_floorCount, s_place.origin[0], s_place.origin[1], s_place.origin[2], s_place.firstRoom,
                 s_place.firstRoom + s_place.rooms - 1, s_levelScale, s_pads.count, s_pads.linkCount / 2);
    return grown;
}

int gevrHouseRoomTableSize(int levelRooms)
{
    const int house = s_loaded ? s_place.firstRoom + s_place.rooms : 0;
    return house > levelRooms ? house : levelRooms;
}

int gevrHouseLevelLoaded(void) { return s_loaded; }
void gevrHouseLevelFromPlay(const float play[3], float house[3]) { gevrHousePlayToScan(&s_chosenFrame, play, house); }
void gevrHouseLevelToPlay(const float house[3], float play[3]) { gevrHouseScanToPlay(&s_chosenFrame, house, play); }
int gevrHouseLevelFigures(void) { return s_loaded && s_figures; }
int gevrHouseLevelUsed(void) { return s_loaded && s_used; }
int gevrHouseLevelUse(void)
{
    if (!s_loaded || s_used) return 0;
    s_used = 1;
    return 1;
}
float gevrHouseLevelYawFromPlay(void) { return gevrHousePlayToScanYaw(&s_chosenFrame); }
int gevrHouseRoundLive(void) { return s_loaded && netRoundHouse(); }
int gevrHouseLevelIsRoom(int room)
{
    return s_loaded && room >= s_place.firstRoom && room < s_place.firstRoom + s_place.rooms;
}
const GevrHouse *gevrHouseLevelHouse(void) { return s_loaded ? &s_chosen : NULL; }

const GevrHouseHeights *gevrHouseLevelHeights(void)
{
    if (!s_loaded) return NULL;
    if (!s_heightsTried) {
        s_heightsTried = 1;
        if (gevrHouseHeightsBuild(&s_heights, &s_chosen) == 0)
            sysLogPrintf(LOG_NOTE, "house: the mesh's heights for the stairs warning, %d x %d cells", s_heights.nx, s_heights.nz);
        else
            sysLogPrintf(LOG_NOTE, "house: no mesh, no stairs warning");
    }
    return s_heights.level ? &s_heights : NULL;
}

int gevrHouseLevelBreachCount(void) { return s_loaded ? s_breachCount : 0; }
int gevrHouseLevelBreachesOpen(void) { return s_loaded ? s_breachOpen : 0; }
int gevrHouseLevelBreachOpening(int i)
{
    return s_loaded && i >= 0 && i < s_breachCount ? s_breachFirst + i : -1;
}
int gevrHouseLevelBreachOpenTo(int n)
{
    int opened = -1;
    if (!s_loaded) return -1;
    if (n > s_breachCount) n = s_breachCount;
    while (s_breachOpen < n) {
        opened = s_breachFirst + s_breachOpen++;
        s_chosen.openings[opened].closed = 0;
        s_breachRevision++;
    }
    return opened;
}
int gevrHouseLevelOpeningClosed(int opening)
{
    return s_loaded && opening >= 0 && opening < s_chosen.openingCount && s_chosen.openings[opening].closed;
}
unsigned gevrHouseLevelBreachRevision(void) { return s_breachRevision; }
const GevrHouseStanPlace *gevrHouseLevelPlace(void) { return s_loaded ? &s_place : NULL; }
const GevrHouseSpot *gevrHouseLevelSpot(void) { return s_loaded && s_spot.found ? &s_spot : NULL; }
int gevrHouseLevelFloors(void) { return s_loaded ? s_floorCount : 0; }
const GevrHouseTiles *gevrHouseLevelFloor(int floor)
{
    return s_loaded && floor >= 0 && floor < s_floorCount ? &s_floors[floor] : NULL;
}
const GevrHousePads *gevrHouseLevelPads(void) { return s_loaded ? &s_pads : NULL; }
float gevrHouseLevelFloorY(int floor) { return s_loaded && floor >= 0 && floor < s_floorCount ? s_levels[floor] : 0.0f; }
/* a house round's floors in world cm, lowest first: a spectator's Diorama knows them before anyone
 * stands on them (gevr_spectator.c; owner 2026-12-09: the house "just says it's one floor, even
 * though there's two floors") */
int gevrHouseRoundFloorsWorld(float *y, int max)
{
    int f, n = 0;
    if (!gevrHouseRoundLive()) return 0;
    for (f = 0; f < s_floorCount && n < max; f++) {
        const float h[3] = { 0.0f, s_levels[f], 0.0f };
        float w[3];
        gevrHouseToWorld(&s_place, h, w);
        y[n++] = w[1];
    }
    return n;
}

void *gevrHouseLevelTile(int floor, int tri)
{
    int f, base = 0;
    if (!s_loaded || floor < 0 || floor >= s_floorCount || tri < 0 || tri >= s_floors[floor].count) return NULL;
    for (f = 0; f < floor; f++) base += s_floors[f].count;
    return s_stan + s_tileOffsets[base + tri];
}

int gevrHouseLevelInLevel(void) { return s_loaded && s_cut.done; }
int gevrHouseLevelCutInside(float x, float y, float z)
{
    return s_loaded && gevrHouseCutInside(&s_cut, s_levelScale, x, y, z);
}
int gevrHouseLevelTileWasCut(const void *tile)
{
    const uint8_t *t = (const uint8_t *)tile;
    uint16_t hi;
    if (!s_loaded || !s_cut.done || !t) return 0;
    memcpy(&hi, t, 2);
    return gevrHouseCutWasCut(&s_cut, ((uint32_t)hi << 8) | t[2]);
}
int gevrHouseLevelDoorsJoined(void)
{
    int d, n = 0;
    for (d = 0; s_loaded && d < s_cut.doorCount; d++) n += s_cut.doors[d].linked != 0;
    return n;
}
int gevrHouseLevelDoorJoined(int opening)
{
    int d;
    for (d = 0; s_loaded && d < s_cut.doorCount; d++)
        if (s_cut.doors[d].opening == opening) return s_cut.doors[d].linked;
    return 0;
}

int gevrHouseLevelTileIsStub(const void *tile)
{
    int f, i, base = 0;
    if (!s_loaded || !s_stan || !s_tileOffsets || !tile) return 0;
    for (f = 0; f < s_floorCount; f++) {
        for (i = 0; i < s_floors[f].count; i++)
            if (s_floors[f].tris[i].kind == GEVR_TRI_STUB && (const uint8_t *)tile == s_stan + s_tileOffsets[base + i]) return 1;
        base += s_floors[f].count;
    }
    return 0;
}
