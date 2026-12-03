/* The scanned home's pads and guard paths in the level's setup (docs/house-mixed-reality.md,
 * step 2). Its collision tiles went into the stan while it loaded (gevr_house_level.c);
 * here its pads (gevr_house_pads.c) are appended to the setup's, each waypoint in a group of
 * its own as gevr_arena.c arenaBuildGuardPaths does, so the game's router runs unchanged.
 * Runs after the setup's pads are resolved, before props and the path tables load. */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <memp.h>
#include <string.h>
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#include "chrai.h"
#include "system.h"

static s32 s_firstPad = -1, s_firstWay = -1, s_count;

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

s32 gevrHouseSetupFirstPad(void) { return s_firstPad; }
s32 gevrHouseSetupPadCount(void) { return s_count; }
s32 gevrHouseSetupFirstWaypoint(void) { return s_firstWay; }
