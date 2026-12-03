/* The scanned home's pads and guard paths in the level's setup (docs/house-mixed-reality.md,
 * step 2). Its collision tiles went into the stan while it loaded (gevr_house_level.c);
 * here its pads (gevr_house_pads.c) are appended to the setup's, each waypoint in a group of
 * its own as gevr_arena.c arenaBuildGuardPaths does, so the game's router runs unchanged.
 * Runs after the setup's pads are resolved, before props and the path tables load. */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <bondaicommands.h>
#include <memp.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#include "chrai.h"
#include "bondview.h"
#include "system.h"

static s32 s_firstPad = -1, s_firstWay = -1, s_count;
static struct {
    s32 armed, from, to, ticks, next, sent, done, lastRoom, offHouse;
    ChrRecord *chr;
} s_walk;

static void *houseAlloc(size_t size)
{
    void *p = mempAllocBytesInBank((u32)((size + 15) & ~(size_t)15), MEMPOOL_STAGE);
    memset(p, 0, size);
    return p;
}

void gevrHouseSetupLevel(void)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    PadRecord *pads;
    waypoint *ways;
    waygroup *groups;
    s32 *lists, *members;
    s32 oldPads = 0, oldWays = 0, oldGroups = 0, n, i, k, at = 0;
    s_firstPad = s_firstWay = -1;
    s_count = 0;
    memset(&s_walk, 0, sizeof(s_walk));
    if (!hp || !pl || hp->count <= 0) return;
    n = hp->count;
    if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[oldPads].plink) oldPads++;
    if (g_CurrentSetup.pathwaypoints) while (g_CurrentSetup.pathwaypoints[oldWays].padID >= 0) oldWays++;
    if (g_CurrentSetup.waypointgroups) while (g_CurrentSetup.waypointgroups[oldGroups].neighbours) oldGroups++;
    /* pads from 10000 are the engine's bound-pad encoding */
    if (oldPads + n >= 9000) {
        sysLogPrintf(LOG_WARNING, "house: %d pads after the level's %d pass the pad ids; no house pads", n, oldPads);
        return;
    }
    pads = houseAlloc((size_t)(oldPads + n + 1) * sizeof(*pads));
    ways = houseAlloc((size_t)(oldWays + n + 1) * sizeof(*ways));
    groups = houseAlloc((size_t)(oldGroups + n + 1) * sizeof(*groups));
    lists = houseAlloc((size_t)(2 * (hp->linkCount + n)) * sizeof(*lists));
    members = houseAlloc((size_t)(2 * n) * sizeof(*members));
    if (oldPads) memcpy(pads, g_CurrentSetup.pads, (size_t)oldPads * sizeof(*pads));
    if (oldWays) memcpy(ways, g_CurrentSetup.pathwaypoints, (size_t)oldWays * sizeof(*ways));
    if (oldGroups) memcpy(groups, g_CurrentSetup.waypointgroups, (size_t)oldGroups * sizeof(*groups));

    for (i = 0; i < n; i++) {
        const GevrHousePad *h = &hp->pads[i];
        const float house[3] = { h->x, h->y, h->z };
        float world[3];
        PadRecord *pad = &pads[oldPads + i];
        waypoint *way = &ways[oldWays + i];
        waygroup *group = &groups[oldGroups + i];
        gevrHouseToWorld(pl, house, world);
        pad->pos.x = world[0]; pad->pos.y = world[1]; pad->pos.z = world[2];
        pad->up.y = 1.0f;
        pad->look.z = 1.0f;
        pad->plink = "house";
        pad->stan = (StandTile *)gevrHouseLevelTile(h->floor, h->tri);
        way->padID = oldPads + i;
        way->groupNum = oldGroups + i;
        way->neighbours = &lists[at];
        for (k = 0; k < h->count; k++) lists[at++] = oldWays + hp->links[h->first + k];
        lists[at++] = -1;
        group->neighbours = &lists[at];
        for (k = 0; k < h->count; k++) lists[at++] = oldGroups + hp->links[h->first + k];
        lists[at++] = -1;
        group->waypoints = &members[2 * i];
        members[2 * i] = oldWays + i;
        members[2 * i + 1] = -1;
    }
    ways[oldWays + n].padID = -1;
    groups[oldGroups + n].neighbours = NULL;
    g_CurrentSetup.pads = pads;
    g_CurrentSetup.pathwaypoints = ways;
    g_CurrentSetup.waypointgroups = groups;
    /* the ROM's optional names do not cover the appended pads and groups */
    g_CurrentSetup.padnames = NULL;
    g_CurrentSetup.boundpadnames = NULL;
    s_firstPad = oldPads;
    s_firstWay = oldWays;
    s_count = n;
    sysLogPrintf(LOG_NOTE, "house: %d pads (from %d) and %d links in the setup, %d level waypoints kept",
                 n, oldPads, hp->linkCount / 2, oldWays);
}

/* Test hook (PC build, port/tests/test_house_walk.py): GEVR_HOUSE_WALK="<from> <to>" (house
 * pad indices) spawns an idle guard on the first and sends him to the second with the game's
 * own chrGoToPad, logging the tiles and house rooms he crosses and whether he gets there. */
extern PropRecord *chrSpawnAtCoord(s32 body, s32 head, coord3d *pos, StandTile *stan, f32 angle, AIRecord *ai, s32 flags);
extern bool chrGoToPad(ChrRecord *self, s32 padid, SPEED speed);


static f32 padDist2(const GevrHousePad *a, const GevrHousePad *b)
{
    const f32 dx = a->x - b->x, dz = a->z - b->z;
    return dx * dx + dz * dz;
}

void gevrHouseTestTick(s32 ticks)
{
    static s32 envRead, from = -1, to = -1;
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    ChrRecord *chr;
    PadRecord *target;
    f32 dx, dz;
    s32 room;
    if (!envRead) {
        const char *e = getenv("GEVR_HOUSE_WALK");
        envRead = 1;
        if (!e || sscanf(e, "%d %d", &from, &to) != 2) from = to = -1;
        if (e && strcmp(e, "auto") == 0) from = -2;
    }
    if (from == -2 && s_count > 0) {
        /* "auto": the farthest apart pads in different rooms of one floor that link up */
        const GevrHousePads *hp = gevrHouseLevelPads();
        s32 *depth = malloc(sizeof(s32) * (size_t)hp->count), *queue = malloc(sizeof(s32) * (size_t)hp->count);
        s32 head = 0, tail = 0, i, k;
        from = to = -1;
        for (i = 0; i < hp->count; i++) {
            s32 a;
            for (a = 0; a < hp->count; a++) depth[a] = -1;
            depth[i] = 0;
            head = tail = 0;
            queue[tail++] = i;
            while (head < tail) {
                const s32 at = queue[head++];
                const GevrHousePad *p = &hp->pads[at];
                for (k = 0; k < p->count; k++) {
                    const s32 n = hp->links[p->first + k];
                    if (depth[n] < 0) { depth[n] = depth[at] + 1; queue[tail++] = n; }
                }
            }
            for (a = 0; a < hp->count; a++)
                if (depth[a] > 0 && hp->pads[a].room != hp->pads[i].room && hp->pads[a].floor == hp->pads[i].floor
                    && (to < 0 || padDist2(&hp->pads[a], &hp->pads[i]) > padDist2(&hp->pads[to], &hp->pads[from]))) {
                    from = i;
                    to = a;
                }
        }
        sysLogPrintf(LOG_NOTE, "house walk: auto picks house pad %d (room %d) to %d (room %d), %.1f m apart",
                     from, from >= 0 ? hp->pads[from].room : -1, to, to >= 0 ? hp->pads[to].room : -1,
                     to >= 0 ? sqrtf(padDist2(&hp->pads[to], &hp->pads[from])) : 0.0f);
        free(depth);
        free(queue);
        if (to < 0) from = to = -1;
        if (to >= 0) {
            /* where Bond can watch: the floor pad of that floor farthest off the walk, facing its
             * middle, as a gevr_warp.txt "at" line (Bond in a doorway blocks the guard) */
            const coord3d *a = &g_CurrentSetup.pads[s_firstPad + from].pos, *b = &g_CurrentSetup.pads[s_firstPad + to].pos;
            const f32 mx = 0.5f * (a->x + b->x), mz = 0.5f * (a->z + b->z);
            const f32 ux = b->x - a->x, uz = b->z - a->z, len2 = ux * ux + uz * uz;
            s32 watch = -1;
            f32 best = -1.0f;
            for (i = 0; i < hp->count; i++) {
                const coord3d *p = &g_CurrentSetup.pads[s_firstPad + i].pos;
                f32 t, px, pz, off;
                if (hp->pads[i].kind != GEVR_PAD_FLOOR || hp->pads[i].floor != hp->pads[from].floor) continue;
                t = len2 > 0.0f ? ((p->x - a->x) * ux + (p->z - a->z) * uz) / len2 : 0.0f;
                t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
                px = a->x + t * ux - p->x;
                pz = a->z + t * uz - p->z;
                off = px * px + pz * pz;
                if (off > best) { best = off; watch = i; }
            }
            if (watch >= 0) {
                const coord3d *p = &g_CurrentSetup.pads[s_firstPad + watch].pos;
                sysLogPrintf(LOG_NOTE, "house walk: watch at %.0f %.0f %.0f %.0f", p->x, p->y, p->z,
                             atan2f(-(mx - p->x), mz - p->z) * (180.0f / M_PI_F));
            }
        }
    }
    if (from < 0 || s_count <= 0 || !pl || from >= s_count || to >= s_count || s_walk.done) return;
    s_walk.ticks += ticks;
    if (!s_walk.chr) {
        PadRecord *pad = &g_CurrentSetup.pads[s_firstPad + from];
        AIRecord *ai = ailistFindById(GAILIST_DEAD_AI);
        PropRecord *prop;
        /* Bond in play (not the intro's cameras), then a moment */
        if (g_CameraMode != CAMERAMODE_FP) { s_walk.ticks = 0; return; }
        if (s_walk.ticks < 120) return;
        /* 0x10: the house rooms draw, so the pad may be on screen */
        prop = ai ? chrSpawnAtCoord(BODY_Russian_Soldier, -1, &pad->pos, pad->stan, 0.0f, ai, 0x10) : NULL;
        if (!prop || !prop->chr) {
            sysLogPrintf(LOG_WARNING, "house walk: no guard spawned on house pad %d", from);
            s_walk.done = 1;
            return;
        }
        s_walk.chr = prop->chr;
        s_walk.lastRoom = -1;
        s_walk.next = s_walk.ticks + 30;
        sysLogPrintf(LOG_NOTE, "house walk: guard on house pad %d (pad %d) at %.0f %.0f %.0f, to house pad %d",
                     from, s_firstPad + from, pad->pos.x, pad->pos.y, pad->pos.z, to);
        return;
    }
    chr = s_walk.chr;
    if (!chr->prop) {
        sysLogPrintf(LOG_WARNING, "house walk: the guard is gone");
        s_walk.done = 1;
        return;
    }
    if (!s_walk.sent && s_walk.ticks >= s_walk.next) {
        s_walk.sent = chrGoToPad(chr, s_firstPad + to, SPEED_RUN) ? 1 : 0;
        sysLogPrintf(LOG_NOTE, "house walk: chrGoToPad(%d) %s, action %d", s_firstPad + to,
                     s_walk.sent ? "took it" : "refused", chr->actiontype);
        if (!s_walk.sent) { s_walk.done = 1; return; }
    }
    room = chr->prop->stan ? chr->prop->stan->room : -1;
    if (room != s_walk.lastRoom) {
        sysLogPrintf(LOG_NOTE, "house walk: room %d (house room %d) at %.0f %.0f %.0f, tick %d", room,
                     room - pl->firstRoom, chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z, s_walk.ticks);
        if (room < pl->firstRoom) s_walk.offHouse++;
        s_walk.lastRoom = room;
    }
    target = &g_CurrentSetup.pads[s_firstPad + to];
    dx = chr->prop->pos.x - target->pos.x;
    dz = chr->prop->pos.z - target->pos.z;
    if (s_walk.sent && s_walk.ticks >= s_walk.next) {
        s_walk.next = s_walk.ticks + 30;
        sysLogPrintf(LOG_NOTE, "house walk: at %.0f %.0f %.0f (ground %.0f), %.0f cm to go, action %d", chr->prop->pos.x,
                     chr->prop->pos.y, chr->prop->pos.z, chr->ground, sqrtf(dx * dx + dz * dz), chr->actiontype);
    }
    if (s_walk.sent && dx * dx + dz * dz < 60.0f * 60.0f) {
        sysLogPrintf(LOG_NOTE, "house walk: arrived at house pad %d at tick %d, %d steps off the house",
                     to, s_walk.ticks, s_walk.offHouse);
        s_walk.done = 1;
    } else if (s_walk.ticks > 120 + 60 * 60) {
        sysLogPrintf(LOG_WARNING, "house walk: not there after 60 s: %.0f %.0f %.0f, %.0f cm short, action %d",
                     chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z, sqrtf(dx * dx + dz * dz), chr->actiontype);
        s_walk.done = 1;
    }
}

s32 gevrHouseSetupFirstPad(void) { return s_firstPad; }
s32 gevrHouseSetupPadCount(void) { return s_count; }
s32 gevrHouseSetupFirstWaypoint(void) { return s_firstWay; }
