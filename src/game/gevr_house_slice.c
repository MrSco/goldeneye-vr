/*
 * A slice of the run's level behind each breach blown in the real house
 * (docs/house-mixed-reality.md, step 5; owner decision 11: "breaches show a real slice of the
 * run's GoldenEye level, a corridor, world-locked").
 *
 * The level's own doorways are its portals: the opening between two BG rooms. A breach takes
 * one of them, the portal's bottom middle set on the hole's bottom middle and the far room's
 * side turned out of the house, so through the hole the player looks through that doorway
 * into the room beyond it, as Bond would in the level. The room (and its neighbours that lie
 * wholly past the doorway, so none reaches into the real house) is drawn with that turn and
 * move in its matrix: the level's own display lists, textures and lights.
 *
 * Depth alone does not keep a slice to its hole. The see-through surfaces drawn first
 * (gevr_house_setup.c) are cut open at every opening (doors, windows, gaps, the other breaches)
 * and nothing past the scanned walls has depth, so a slice's rooms, which reach sideways for
 * whole rooms of the level, showed through any window or door looking out where they lie
 * (owner, 2026-12-07: Streets' buildings in a double window, a panel in a doorway). Each
 * breach's hole marks the stencil first (VR_HOUSE_PORTAL_MARK: its quad, depth-tested against
 * the surfaces and furniture, drawing nothing), its rooms draw only where that mark is
 * (VR_HOUSE_PORTAL_TEST, gfx_opengl.cpp gevr_portal_*), and the hole is unmarked again for the
 * next breach. Each eye rasterises the quad itself, so the cut is right in both.
 *
 * Every way out of the scan shows the level the same way: a door out of the scanned rooms and
 * a window guards climb in by, as a blown breach. Before, they showed the real house over
 * passthrough, and the clear colour (a flat green) where the house is drawn plain (owner
 * 2026-12-08, the PC joiner of a house Horde round: "green blank for doors and windows
 * instead of the level map ... where the enemies come from"; and the Quest's view "should see
 * the game map level through the doors and windows and cracks/holes"). Interior doorways
 * between scanned rooms are not ways out: they show the house.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <math.h>
#include <string.h>
#include "bg.h"
#include "player.h"
#include "bondview.h"
#include "fr.h"
#include "bgfog.h"
#include "dyn.h"
#include "matrixmath.h"
#include "system.h"
#include "gevr_house_level.h"
#include "gevr_house_breach.h"
#include "gevr_house_stan.h"
#include "gevr_house_pads.h"
#include "gevr_bean.h"
#include "gevr_house_setup.h"

extern f32 get_room_data_float2(void);
extern void bgLoadRoomModelData(s32 room);
extern int vr_mr_house_holes(void);

#define SLICE_ROOMS 4                 /* the doorway's room and its neighbours past it */
#define SLICE_MAX (GEVR_HOUSE_BREACH_MAX + 16)   /* the breaches, and the doors and windows out */
/* port/vr/vr_openxr.h VR_HOUSE_PORTAL_*: the hole marks the stencil, the slice draws only
 * there, the hole is unmarked, plain draws again */
#define SLICE_PORTAL_OFF   0x566B0000
#define SLICE_PORTAL_MARK  0x566B0001
#define SLICE_PORTAL_TEST  0x566B0002
#define SLICE_PORTAL_CLEAR 0x566B0003
/* how far the hole's quad reaches past the cut on every side (metres): over the real wall,
 * whose depth stands in front of the slice there, so no crack shows along the cut's edge */
#define SLICE_HOLE_MARGIN 0.02f

typedef struct HouseSlice {
    s32 opening;                      /* the house's opening it shows through */
    s32 breach;                       /* its breach's number, or -1: a door or window out */
    s32 portal;                       /* -1: none found for it */
    s32 rooms[SLICE_ROOMS], roomCount;
    f32 c, s;                         /* the turn about +Y (rows: x -> (c, 0, s), z -> (-s, 0, c)) */
    f32 move[3];                      /* world cm after the turn */
} HouseSlice;

static HouseSlice s_slices[SLICE_MAX];
static s32 s_sliceCount;

/* a doorway of the level: its corners (world cm), the way into `room`, its width, height and
 * bottom middle */
typedef struct SliceDoor {
    s32 portal, room;
    f32 n[3];                         /* horizontal, into room */
    f32 bottom[3];
    f32 width, height, depth;         /* depth: how far room reaches past it */
} SliceDoor;

/* how far a BG room's bounds reach along n past the plane through p (world cm): its least and
 * most */
static void sliceRoomReach(s32 room, const f32 p[3], const f32 n[3], f32 *lo, f32 *hi)
{
    const f32 sc = get_room_data_float2();
    const s_room_info *ri = &g_BgRoomInfo[room];
    s32 k;
    *lo = 1e30f;
    *hi = -1e30f;
    for (k = 0; k < 8; k++) {
        const f32 x = ((k & 1) ? ri->maxbounds.x : ri->minbounds.x) * sc;
        const f32 y = ((k & 2) ? ri->maxbounds.y : ri->minbounds.y) * sc;
        const f32 z = ((k & 4) ? ri->maxbounds.z : ri->minbounds.z) * sc;
        const f32 d = (x - p[0]) * n[0] + (y - p[1]) * n[1] + (z - p[2]) * n[2];
        if (d < *lo) *lo = d;
        if (d > *hi) *hi = d;
    }
}

/* portal i as a doorway into one of its rooms (the one reaching farther past it): 1, or 0 when
 * it is no upright doorway a guard walks through */
static s32 sliceDoor(s32 i, SliceDoor *d)
{
    const bg_portal_entry *pe = g_BgPortals[i].offset_portal;
    const coord3d *pt = &pe->point;
    const f32 sc = get_room_data_float2();
    f32 e1[3], e2[3], n[3], len, u[2], umin = 1e30f, umax = -1e30f, ymin = 1e30f, ymax = -1e30f;
    f32 lo1, hi1, lo2, hi2;
    s32 k, r1 = g_BgPortals[i].connectedRoom1, r2 = g_BgPortals[i].connectedRoom2;
    if (!pe || pe->numPoints < 3 || r1 <= 0 || r2 <= 0 || r1 >= g_MaxNumRooms || r2 >= g_MaxNumRooms) return 0;
    for (k = 0; k < 3; k++) {
        e1[k] = (pt[0].f[k] - pt[1].f[k]) * sc;
        e2[k] = (pt[2].f[k] - pt[1].f[k]) * sc;
    }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (len < 1e-3f) return 0;
    n[0] /= len; n[1] /= len; n[2] /= len;
    if (fabsf(n[1]) > 0.05f) return 0;                     /* a floor or ceiling hatch */
    len = sqrtf(n[0] * n[0] + n[2] * n[2]);
    n[0] /= len; n[1] = 0.0f; n[2] /= len;
    u[0] = -n[2]; u[1] = n[0];
    for (k = 0; k < pe->numPoints; k++) {
        const f32 x = pt[k].f[0] * sc, y = pt[k].f[1] * sc, z = pt[k].f[2] * sc;
        const f32 a = x * u[0] + z * u[1];
        if (a < umin) umin = a;
        if (a > umax) umax = a;
        if (y < ymin) ymin = y;
        if (y > ymax) ymax = y;
    }
    d->portal = i;
    d->width = umax - umin;
    d->height = ymax - ymin;
    {
        /* the bottom middle: the middle along u, on the portal's plane */
        const f32 mid = 0.5f * (umin + umax);
        const f32 off = pt[0].f[0] * sc * n[0] + pt[0].f[2] * sc * n[2];   /* the plane's offset along n */
        d->bottom[0] = u[0] * mid + n[0] * off;
        d->bottom[1] = ymin;
        d->bottom[2] = u[1] * mid + n[2] * off;
    }
    sliceRoomReach(r1, d->bottom, n, &lo1, &hi1);
    sliceRoomReach(r2, d->bottom, n, &lo2, &hi2);
    /* the room lying on n's side (its bounds' middle the farther along n) is the one beyond;
     * of the two ways through, the one into the deeper room */
    {
        const s32 r1Ahead = lo1 + hi1 > lo2 + hi2;
        const f32 aheadDepth = r1Ahead ? hi1 : hi2, behindDepth = r1Ahead ? -lo2 : -lo1;
        if (aheadDepth >= behindDepth) {
            d->room = r1Ahead ? r1 : r2;
            d->depth = aheadDepth;
        } else {
            d->room = r1Ahead ? r2 : r1;
            d->depth = behindDepth;
            n[0] = -n[0];
            n[2] = -n[2];
        }
    }
    memcpy(d->n, n, sizeof(n));
    return d->width >= 80.0f && d->width <= 400.0f && d->height >= 180.0f && d->height <= 600.0f && d->depth >= 300.0f;
}

/* the doorway's room and its neighbours (through its other portals) that lie wholly past it */
static void sliceRooms(const SliceDoor *d, HouseSlice *sl)
{
    s32 i, k;
    sl->rooms[0] = d->room;
    sl->roomCount = 1;
    for (i = 0; g_BgPortals[i].offset_portal != NULL && sl->roomCount < SLICE_ROOMS; i++) {
        s32 other;
        f32 lo, hi;
        if (i == d->portal) continue;
        if (g_BgPortals[i].connectedRoom1 == d->room) other = g_BgPortals[i].connectedRoom2;
        else if (g_BgPortals[i].connectedRoom2 == d->room) other = g_BgPortals[i].connectedRoom1;
        else continue;
        if (other <= 0 || other >= g_MaxNumRooms) continue;
        for (k = 0; k < sl->roomCount && sl->rooms[k] != other; k++) {}
        if (k < sl->roomCount) continue;
        sliceRoomReach(other, d->bottom, d->n, &lo, &hi);
        if (lo < -40.0f) continue;   /* it would reach back into the real house */
        sl->rooms[sl->roomCount++] = other;
    }
}

/* the openings a slice shows through: the breaches (their number in breach[]), then the doors
 * and windows out of the scan (on an outside wall, or an entrance pad's) (-1) */
static s32 sliceWays(const GevrHouse *h, s32 *opening, s32 *breach, s32 max)
{
    const GevrHousePads *pads = gevrHouseLevelPads();
    s32 n = 0, b, i, k;
    for (b = 0; b < gevrHouseLevelBreachCount() && n < max; b++) {
        opening[n] = gevrHouseLevelBreachOpening(b);
        breach[n++] = b;
    }
    for (i = 0; i < h->openingCount && n < max; i++) {
        s32 out;
        if (h->openings[i].kind == GEVR_HOUSE_BREACH) continue;
        out = gevrHouseOpeningOutside(h, i);
        for (k = 0; pads && k < pads->count && !out; k++)
            out = pads->pads[k].kind == GEVR_PAD_ENTRANCE && pads->pads[k].opening == i;
        if (!out) continue;
        opening[n] = i;
        breach[n++] = -1;
    }
    return n;
}

void gevrHouseSliceSetup(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    SliceDoor doors[64];
    s32 ways[SLICE_MAX], breach[SLICE_MAX];
    s32 n = 0, i, w, wayCount;
    s_sliceCount = 0;
    if (!h || !g_BgPortals) return;
    wayCount = sliceWays(h, ways, breach, SLICE_MAX);
    if (wayCount <= 0) return;
    for (i = 0; g_BgPortals[i].offset_portal != NULL && n < 64; i++) {
        SliceDoor d;
        f32 lo, hi;
        if (!sliceDoor(i, &d)) continue;
        sliceRoomReach(d.room, d.bottom, d.n, &lo, &hi);
        if (lo < -40.0f) continue;   /* the room reaches back past its own doorway (more than a frame) */
        doors[n++] = d;
    }
    /* the deepest doorways first; way w takes door w (round again when there are fewer) */
    for (i = 1; i < n; i++) {
        SliceDoor t = doors[i];
        s32 j = i - 1;
        while (j >= 0 && doors[j].depth < t.depth) { doors[j + 1] = doors[j]; j--; }
        doors[j + 1] = t;
    }
    for (w = 0; w < wayCount; w++) {
        HouseSlice *sl = &s_slices[w];
        const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
        float mid[3], out[2], world[3];
        f32 a;
        sl->opening = ways[w];
        sl->breach = breach[w];
        sl->portal = -1;
        s_sliceCount = w + 1;
        if (n <= 0 || !pl || ways[w] < 0 || ways[w] >= h->openingCount) continue;
        {
            const SliceDoor *d = &doors[w % n];
            gevrHouseOpeningFrame(h, ways[w], mid, out);
            gevrHouseToWorld(pl, mid, world);
            /* turn d->n onto out: the angle from x toward z */
            a = atan2f(out[1], out[0]) - atan2f(d->n[2], d->n[0]);
            sl->c = cosf(a);
            sl->s = sinf(a);
            /* world = R bottom' + move puts the doorway's bottom middle on the hole's */
            sl->move[0] = world[0] - (d->bottom[0] * sl->c - d->bottom[2] * sl->s);
            sl->move[1] = world[1] - d->bottom[1];
            sl->move[2] = world[2] - (d->bottom[0] * sl->s + d->bottom[2] * sl->c);
            sl->portal = d->portal;
            sliceRooms(d, sl);
            if (breach[w] >= 0)
                sysLogPrintf(LOG_NOTE, "house: breach %d shows the level through portal %d into room %d (%d rooms, %.0f cm wide, %.0f deep)",
                             breach[w], d->portal, d->room, sl->roomCount, d->width, d->depth);
            else
                sysLogPrintf(LOG_NOTE, "house: %s %d out shows the level through portal %d into room %d (%d rooms)",
                             h->openings[ways[w]].kind == GEVR_HOUSE_WINDOW ? "window" : "door", ways[w], d->portal, d->room, sl->roomCount);
        }
    }
    if (n <= 0) sysLogPrintf(LOG_NOTE, "house: the level has no doorway for the breaches to show");
}

/* A breach's hole (its opening) as a quad on its wall (breaches lie on their wall's line,
 * gevr_house_breach.c), a little wider all round, after `tag` (MARK or CLEAR). Through the
 * rooms' projection, as they are drawn. gdl unchanged when there is none. */
static Gfx *sliceHole(Gfx *gdl, s32 opening, u32 tag)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouseOpening *o;
    float corner[3][3], world[3][3];
    f32 ex, ez, len;
    Mtxf mf;
    Mtx *m;
    Vtx *v;
    s32 i, j;
    if (!h || !pl || opening < 0 || opening >= h->openingCount) return gdl;
    o = &h->openings[opening];
    ex = o->x1 - o->x0;
    ez = o->z1 - o->z0;
    len = sqrtf(ex * ex + ez * ez);
    if (len < 0.01f || o->y1 <= o->y0) return gdl;
    ex /= len;
    ez /= len;
    /* its corners at the bottom left, bottom right and top left (house metres) */
    for (i = 0; i < 3; i++) {
        const f32 t = i == 1 ? len + SLICE_HOLE_MARGIN : -SLICE_HOLE_MARGIN;
        corner[i][0] = o->x0 + ex * t;
        corner[i][1] = i == 2 ? o->y1 + SLICE_HOLE_MARGIN : o->y0 - SLICE_HOLE_MARGIN;
        corner[i][2] = o->z0 + ez * t;
        gevrHouseToWorld(pl, corner[i], world[i]);
    }
    /* vertex (u, v, 0) -> world: bottom left + u along the bottom + v up the side, less Bond's
     * model position (as the rooms' matrices) */
    matrix_4x4_set_identity(&mf);
    for (j = 0; j < 3; j++) {
        mf.m[0][j] = world[1][j] - world[0][j];
        mf.m[1][j] = world[2][j] - world[0][j];
        mf.m[3][j] = world[0][j] - g_CurrentPlayer->current_model_pos.f[j];
    }
    for (i = 0; i < 4; i++)
        for (j = 0; j < 3; j++)
            if (!isfinite(mf.m[i][j]) || fabsf(mf.m[i][j]) > 32000.0f) return gdl;
    m = dynAllocateMatrix();
    v = dynAllocateVertices(4);
    if (!m || !v) return gdl;
    matrix_4x4_f32_to_s32(mf.m, (s32 (*)[4])m);
    memset(v, 0, sizeof(Vtx) * 4);
    for (i = 0; i < 4; i++) {
        v[i].v.ob[0] = (i == 1 || i == 2) ? 1 : 0;
        v[i].v.ob[1] = i >= 2 ? 1 : 0;
        v[i].v.cn[0] = v[i].v.cn[1] = v[i].v.cn[2] = v[i].v.cn[3] = 0xff;
    }
    /* fast3d keeps the modes this changes at the tag and gives them back at the next one
     * (gfx_pc.cpp gevr_portal_keep): the rooms' lists set only part of theirs. No gSPTexture:
     * its scale is the rooms' too, and the combiner below reads no texture. */
    gDPNoOpTag(gdl++, tag);
    gDPPipeSync(gdl++);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetPrimColor(gdl++, 0, 0, 0xff, 0xff, 0xff, 0xff);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gSPVertex(gdl++, osVirtualToPhysical(v), 4, 0);
    gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    gDPPipeSync(gdl++);
    return gdl;
}

Gfx *gevrHouseSliceDraw(Gfx *gdl)
{
    const f32 sc = get_room_data_float2();
    s32 b, k;
    s32 drawn = 0, full = 0;
    /* the doors and windows out and the open breaches, over passthrough (holes) or drawn
     * plain (the Diorama's figures' house is never drawn: neither) */
    if (!vr_mr_house_holes() && !gevrHouseDrawnPlain()) return gdl;
    for (b = 0; b < s_sliceCount; b++)
        if (s_slices[b].portal >= 0 && (s_slices[b].breach < 0 || s_slices[b].breach < gevrHouseLevelBreachesOpen())) break;
    if (b >= s_sliceCount) return gdl;
    /* the rooms' own projection and fog (bg.c sub_GAME_7F0B3C8C draws its rooms with them;
     * props use another projection) */
    gSPMatrix(gdl++, osVirtualToPhysical((void *)get_BONDdata_field_10E0()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gdl = fogSetRenderFogColor(gdl, 0);
    for (b = 0; b < s_sliceCount && !full; b++) {
        const HouseSlice *sl = &s_slices[b];
        const s32 opening = sl->opening;
        Gfx *marked;
        if (sl->portal < 0) continue;
        if (sl->breach >= 0 && sl->breach >= gevrHouseLevelBreachesOpen()) continue;   /* still shut */
        /* its hole marked: no hole, no slice */
        marked = sliceHole(gdl, opening, SLICE_PORTAL_MARK);
        if (marked == gdl) continue;
        gdl = marked;
        gDPNoOpTag(gdl++, SLICE_PORTAL_TEST);
        for (k = 0; k < sl->roomCount; k++) {
            const s32 room = sl->rooms[k];
            const coord3d *rp = &ptr_bgdata_room_fileposition_list[room].pos;
            Mtxf mf;
            Mtx *m;
            f32 p[3];
            s32 i, j, ok = 1;
            int replaced = 0;
            if (g_BgRoomInfo[room].model_bin_loaded == 0) bgLoadRoomModelData(room);
            if (g_BgRoomInfo[room].model_bin_loaded == 0) continue;
            /* vertex v (room units) -> world: R (sc v + sc pos) + move, less Bond's model position
             * (as setupRoomTransformationMatrix's rooms are) */
            matrix_4x4_set_identity(&mf);
            mf.m[0][0] = sl->c * sc; mf.m[0][2] = sl->s * sc;
            mf.m[1][1] = sc;
            mf.m[2][0] = -sl->s * sc; mf.m[2][2] = sl->c * sc;
            p[0] = rp->f[0] * sc; p[1] = rp->f[1] * sc; p[2] = rp->f[2] * sc;
            mf.m[3][0] = p[0] * sl->c - p[2] * sl->s + sl->move[0] - g_CurrentPlayer->current_model_pos.f[0];
            mf.m[3][1] = p[1] + sl->move[1] - g_CurrentPlayer->current_model_pos.f[1];
            mf.m[3][2] = p[0] * sl->s + p[2] * sl->c + sl->move[2] - g_CurrentPlayer->current_model_pos.f[2];
            for (i = 0; i < 4; i++)
                for (j = 0; j < 3; j++)
                    if (!isfinite(mf.m[i][j]) || fabsf(mf.m[i][j]) > 32000.0f) ok = 0;
            if (!ok) continue;
            m = dynAllocateMatrix();
            if (!m) { full = 1; break; }
            matrix_4x4_f32_to_s32(mf.m, (s32 (*)[4])m);
            gSPMatrix(gdl++, m, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
            gdl = (Gfx *)gevrBeanRoomAppend(gdl, room, &replaced);
            if (!replaced) {
                gSPSegment(gdl++, SPSEGMENT_BG_VTX, OS_K0_TO_PHYSICAL(g_BgRoomInfo[room].vertices));
                gSPDisplayList(gdl++, OS_K0_TO_PHYSICAL(g_BgRoomInfo[room].ptr_expanded_mapping_info));
            }
            g_BgRoomInfo[room].model_bin_loaded = 1;   /* drawn: not aged out */
            drawn++;
        }
        /* the hole unmarked for the next breach; with no room left for its quad, no more
         * slices this frame (the frame's depth clear unmarks it) */
        {
            Gfx *cleared = sliceHole(gdl, opening, SLICE_PORTAL_CLEAR);
            if (cleared == gdl) full = 1;
            gdl = cleared;
        }
        gDPNoOpTag(gdl++, SLICE_PORTAL_OFF);
    }
    /* back to what bgLevelRender left for the props */
    gdl = fogRenderClearFogMode(gdl);
    gSPMatrix(gdl++, g_viProjectionMatrix, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    return bondviewGfxPlayerField5cMatrix(gdl);
}
