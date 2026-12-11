/*
 * Horde's wall buys and mystery box in the scanned home (docs/house-mixed-reality.md, step 6).
 *
 * gevr_house_stations.c finds the spots (clear walls, table tops) and spreads the stations
 * over the rooms the start's walk reaches; here each station gets its pad (reserved after the
 * house's pads by gevrHouseSetupLevel), with the pad where the thing shows and its floor tile
 * where the player stands. During the setup break a player can grab one and put it somewhere
 * else (gevr_horde.c's grip); where they put it is kept for that scan in the save folder, so
 * the next run in the same house has it there too.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gevr_house_level.h"
#include "gevr_house_stations.h"
#include "gevr_house_setup.h"
#include "chrai.h"
#include "stan.h"
#include "system.h"
#include "fs.h"

#define STATIONS_FILE "$S/gevr_house_stations.txt"
#define GRAB_REACH    45.0f   /* a hand this near a thing takes it (world cm) */

static GevrHouseStation s_station[GEVR_HOUSE_STATION_PADS];
static s32 s_stationCount;
static u8  s_carried[GEVR_HOUSE_STATION_PADS];
static f32 s_carryAt[GEVR_HOUSE_STATION_PADS][3];
static u32 s_revision;

static s32 stationOf(s32 pad)
{
    s32 k;
    for (k = 0; k < s_stationCount; k++)
        if (gevrHouseSetupStationPad(k) == pad) return k;
    return -1;
}

static const char *kindName(s32 kind)
{
    return kind == GEVR_STATION_WALL ? "wall" : kind == GEVR_STATION_TABLE ? "table" : "floor";
}

/* station k's pad: where its thing shows, on its room's floor, standing on the tile in front */
static void stationPlacePad(s32 k)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStation *s = &s_station[k];
    const s32 id = gevrHouseSetupStationPad(k);
    float floorY, house[3], world[3];
    StandTile *tile;
    coord3d probe;
    f32 y;
    PadRecord *pad;
    if (!pl || !h || id < 0 || !g_CurrentSetup.pads || s->room < 0 || s->room >= h->roomCount) return;
    pad = &g_CurrentSetup.pads[id];
    floorY = h->rooms[s->room].floorY;
    house[0] = s->x; house[1] = floorY; house[2] = s->z;
    gevrHouseToWorld(pl, house, world);
    pad->pos.x = world[0]; pad->pos.y = world[1]; pad->pos.z = world[2];
    /* the floor tile where the player stands to use it, else the one under the thing */
    house[0] = s->sx; house[1] = floorY + 0.5f; house[2] = s->sz;
    gevrHouseToWorld(pl, house, world);
    probe.x = world[0]; probe.y = world[1]; probe.z = world[2];
    tile = stanFindTileBelowPos(&probe, NULL, &y);
    if (!tile) {
        probe.x = pad->pos.x; probe.y = pad->pos.y + 50.0f; probe.z = pad->pos.z;
        tile = stanFindTileBelowPos(&probe, NULL, &y);
    }
    if (tile) pad->stan = tile;
}

/* the save file's text: "gevr-house-stations 1 <signature>", then "<k> <station>" a line;
 * role k's spot from it, for house h's stations 0..count-1 (who: "a player", "the host") */
static void stationsApply(const GevrHouse *h, s32 count, const char *text, const char *who)
{
    const char *at = text, *end;
    char line[200];
    unsigned sig = 0;
    s32 k, first = 1, moved;
    for (; at && *at; at = *end ? end + 1 : end) {
        size_t len;
        GevrHouseStation s;
        char *rest = NULL;
        end = strchr(at, '\n');
        if (!end) end = at + strlen(at);
        len = (size_t)(end - at) < sizeof(line) - 1 ? (size_t)(end - at) : sizeof(line) - 1;
        memcpy(line, at, len);
        line[len] = 0;
        if (first) {
            first = 0;
            if (sscanf(line, "gevr-house-stations 1 %u", &sig) != 1 || sig != gevrHouseSignature(h)) return;
            continue;
        }
        k = (s32)strtol(line, &rest, 10);
        if (rest == line || k < 0 || k >= count || !gevrHouseStationParse(rest, &s) || s.room >= h->roomCount) continue;
        /* the text's 2 decimals: the same spot is no move */
        moved = s.kind != s_station[k].kind || s.room != s_station[k].room || fabsf(s.x - s_station[k].x) > 0.006f
                || fabsf(s.y - s_station[k].y) > 0.006f || fabsf(s.z - s_station[k].z) > 0.006f;
        s_station[k] = s;
        if (moved)
            sysLogPrintf(LOG_NOTE, "house: station %d where %s put it: the %s in room %d at %.2f %.2f %.2f",
                         k, who, kindName(s.kind), s.room, s.x, s.y, s.z);
    }
}

/* the save file's text, NUL-ended, or 0 */
static s32 stationsRead(char *out, s32 max)
{
    FILE *f = fsFileOpenRead(STATIONS_FILE);
    size_t n;
    if (!f) return 0;
    n = fread(out, 1, (size_t)max - 1, f);
    fclose(f);
    out[n] = 0;
    return (s32)n;
}

/* the moved stations kept for this scan: role k's spot from the save folder */
static void stationsLoad(const GevrHouse *h, s32 count)
{
    static char text[GEVR_HOUSE_STATIONS_TEXT];
    if (stationsRead(text, sizeof(text)) > 0) stationsApply(h, count, text, "a player");
}

/* the stations as text, for house h (step 8: the host's go to its peers with its house) */
static s32 stationsFormat(const GevrHouse *h, char *out, s32 max)
{
    s32 n, k;
    n = snprintf(out, (size_t)max, "gevr-house-stations 1 %u\n", gevrHouseSignature(h));
    for (k = 0; k < s_stationCount && n > 0 && n < max; k++) {
        char line[160];
        gevrHouseStationFormat(&s_station[k], line, sizeof(line));
        n += snprintf(out + n, (size_t)(max - n), "%d %s\n", k, line);
    }
    return n > 0 && n < max ? n : 0;
}

/* this round's stations, where they stand now, plus the pad Horde started on (a joiner or
 * retry starts there too: gevrHouseLevelNetStart) */
static s32 stationsFormatLive(const GevrHouse *h, char *out, s32 max)
{
    s32 n = stationsFormat(h, out, max);
    const s32 start = gevrHordeStartPad() - gevrHouseSetupFirstPad();
    if (n > 0 && start >= 0 && start < gevrHouseSetupPadCount()) {
        const s32 more = snprintf(out + n, (size_t)(max - n), "start %d\n", start);
        if (more > 0 && n + more < max) n += more;
        else out[n] = 0;
    }
    return n;
}

int gevrHouseStationsText(const GevrHouse *h, char *out, int max)
{
    const GevrHouse *round = gevrHouseLevelHouse();
    unsigned sig = 0;
    if (!h || !out || max <= 1) return 0;
    out[0] = 0;
    /* this round's, where they stand now, and the pad Horde started it on (a joiner starts
     * there too: gevrHouseLevelNetStart) */
    if (s_stationCount > 0 && round && gevrHouseSignature(round) == gevrHouseSignature(h))
        return stationsFormatLive(h, out, max);
    /* the host's house, no round in it yet here (a migration before one loaded): the host's
     * stations, never this machine's saved ones */
    if (gevrHouseLevelUsingNet()) {
        const char *net = gevrHouseLevelNetStations();
        return net && (int)strlen(net) < max ? snprintf(out, (size_t)max, "%s", net) : 0;
    }
    /* else where a player put them in this house before */
    if (stationsRead(out, max) <= 0 || sscanf(out, "gevr-house-stations 1 %u", &sig) != 1 || sig != gevrHouseSignature(h)) {
        out[0] = 0;
        return 0;
    }
    return (int)strlen(out);
}

/* a client: the host's moved stations, applied live to this round's */
void gevrHouseStationsNetChanged(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const char *text = gevrHouseLevelNetStations();
    s32 k;
    if (!h || !text || s_stationCount <= 0) return;
    stationsApply(h, s_stationCount, text, "the host");
    for (k = 0; k < s_stationCount; k++) stationPlacePad(k);
    s_revision++;
}

static void stationsSave(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    static char text[GEVR_HOUSE_STATIONS_TEXT];
    FILE *f;
    s32 n;
    if (!h) return;
    /* the host's house (a host that took the match over, the old host's): the save folder keeps
     * this machine's own house's, never these (review 2026-12-10: a migrated host's move wrote
     * the old host's house over its own); kept with that house for a retry and the joiners */
    if (gevrHouseLevelUsingNet()) {
        if (stationsFormatLive(h, text, sizeof(text)) > 0) gevrHouseLevelSetNetStations(text);
        return;
    }
    n = stationsFormat(h, text, sizeof(text));
    f = n > 0 ? fsFileOpenWrite(STATIONS_FILE) : NULL;
    if (!f) {
        sysLogPrintf(LOG_WARNING, "house: could not keep the stations' spots (%s)", STATIONS_FILE);
        return;
    }
    fwrite(text, 1, (size_t)n, f);
    fclose(f);
}

s32 gevrHouseHordeStations(s32 startPad, s32 *box, s32 boxCount, s32 *wall, s32 wallCount)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHousePads *hp = gevrHouseLevelPads();
    const s32 first = gevrHouseSetupFirstPad(), count = gevrHouseSetupPadCount();
    static GevrHouseStation spots[GEVR_HOUSE_STATION_SPOTS];
    s32 pick[GEVR_HOUSE_STATION_PADS], *queue, *seen, n, k, used, head = 0, tail = 0;
    unsigned mask = 0;
    s_stationCount = 0;
    memset(s_carried, 0, sizeof(s_carried));
    s_revision++;
    if (!h || !hp || first < 0 || count <= 0 || boxCount + wallCount > GEVR_HOUSE_STATION_PADS
        || startPad < first || startPad >= first + count) return 0;
    /* the rooms the start's walk reaches */
    queue = (s32 *)malloc(sizeof(s32) * (size_t)hp->count);
    seen = (s32 *)calloc((size_t)hp->count, sizeof(s32));
    if (!queue || !seen) { free(queue); free(seen); return 0; }
    queue[tail++] = startPad - first;
    seen[startPad - first] = 1;
    while (head < tail) {
        const GevrHousePad *at = &hp->pads[queue[head++]];
        s32 l;
        if (at->room >= 0 && at->room < 32) mask |= 1u << at->room;
        for (l = 0; l < at->count; l++) {
            const s32 to = hp->links[at->first + l];
            if (to >= 0 && to < hp->count && !seen[to]) { seen[to] = 1; queue[tail++] = to; }
        }
    }
    free(queue);
    free(seen);
    n = gevrHouseStationSpots(h, spots, GEVR_HOUSE_STATION_SPOTS);
    used = gevrHouseStationsPick(spots, n, mask, pick, boxCount, pick + boxCount, wallCount);
    sysLogPrintf(LOG_NOTE, "house: %d station spots, %d in the rooms the start reaches (mask %x), %d used",
                 n, used ? used : 0, mask, used);
    if (!used) return 0;
    s_stationCount = boxCount + wallCount;
    for (k = 0; k < s_stationCount; k++) s_station[k] = spots[pick[k]];
    /* in the host's house (a client's, or a migrated host's) where the host has them; else where
     * a player put them here before */
    if (gevrHouseLevelUsingNet()) {
        const char *net = gevrHouseLevelNetStations();
        if (net) stationsApply(h, s_stationCount, net, "the host");
    } else {
        stationsLoad(h, s_stationCount);
    }
    for (k = 0; k < s_stationCount; k++) {
        const GevrHouseStation *s = &s_station[k];
        const s32 pad = gevrHouseSetupStationPad(k);
        stationPlacePad(k);
        if (k < boxCount) box[k] = pad;
        else wall[k - boxCount] = pad;
        sysLogPrintf(LOG_NOTE, "house: %s %d on the %s in room %d at %.2f %.2f %.2f (pad %d)",
                     k < boxCount ? "box spot" : "wall buy", k < boxCount ? k : k - boxCount,
                     kindName(s->kind), s->room, s->x, s->y, s->z, pad);
    }
    return 1;
}

s32 gevrHouseStationWorld(s32 pad, f32 out[3], f32 *yaw, s32 *kind)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const s32 k = stationOf(pad);
    const GevrHouseStation *s;
    if (k < 0 || !pl) return 0;
    s = &s_station[k];
    if (s_carried[k]) {
        out[0] = s_carryAt[k][0]; out[1] = s_carryAt[k][1]; out[2] = s_carryAt[k][2];
    } else {
        const float house[3] = { s->x, s->y, s->z };
        float world[3];
        gevrHouseToWorld(pl, house, world);
        out[0] = world[0]; out[1] = world[1]; out[2] = world[2];
    }
    if (yaw) *yaw = atan2f(s->nx, s->nz);
    if (kind) *kind = s_carried[k] ? -1 : s->kind;
    return 1;
}

u32 gevrHouseStationRevision(void) { return s_revision; }

s32 gevrHouseStationGrabbable(s32 pad, const f32 hand[3])
{
    f32 at[3], dx, dy, dz;
    if (!hand || !gevrHouseStationWorld(pad, at, NULL, NULL)) return 0;
    dx = hand[0] - at[0]; dy = hand[1] - at[1]; dz = hand[2] - at[2];
    return dx * dx + dy * dy + dz * dz <= GRAB_REACH * GRAB_REACH;
}

void gevrHouseStationCarry(s32 pad, const f32 hand[3])
{
    const s32 k = stationOf(pad);
    if (k < 0 || !hand) return;
    if (!s_carried[k]) sysLogPrintf(LOG_NOTE, "house: station %d picked up", k);
    s_carried[k] = 1;
    s_carryAt[k][0] = hand[0]; s_carryAt[k][1] = hand[1]; s_carryAt[k][2] = hand[2];
    s_revision++;
}

void gevrHouseStationLetGo(s32 pad)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouse *h = gevrHouseLevelHouse();
    const s32 k = stationOf(pad);
    GevrHouseStation s;
    float house[3];
    if (k < 0 || !s_carried[k]) return;
    s_carried[k] = 0;
    s_revision++;
    if (!pl || !h) return;
    gevrHouseFromWorld(pl, s_carryAt[k], house);
    if (!gevrHouseStationDrop(h, house, &s)) {
        sysLogPrintf(LOG_NOTE, "house: station %d let go outside the house; it goes back", k);
        return;
    }
    s_station[k] = s;
    stationPlacePad(k);
    stationsSave();
    sysLogPrintf(LOG_NOTE, "house: station %d put down on the %s in room %d at %.2f %.2f %.2f",
                 k, kindName(s.kind), s.room, s.x, s.y, s.z);
}

/* Test hook (PC build, port/tests/test_house_horde.py): GEVR_HOUSE_MOVE="<station> <x> <y> <z>"
 * (house metres) carries that station there in the setup break and lets it go, once, as a
 * hand would. */
void gevrHouseStationTestMove(void)
{
    static s32 done;
    const char *env = getenv("GEVR_HOUSE_MOVE");
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    float house[3], world[3];
    s32 k;
    if (done || !env || !pl || s_stationCount <= 0) return;
    if (sscanf(env, "%d %f %f %f", &k, &house[0], &house[1], &house[2]) != 4 || k < 0 || k >= s_stationCount) return;
    done = 1;
    gevrHouseToWorld(pl, house, world);
    gevrHouseStationCarry(gevrHouseSetupStationPad(k), world);
    gevrHouseStationLetGo(gevrHouseSetupStationPad(k));
}
