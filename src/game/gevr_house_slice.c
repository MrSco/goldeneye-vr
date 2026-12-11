/*
 * The level seen out of the house (docs/house-mixed-reality.md, steps 5 and 10; owner decision
 * 11: "breaches show a real slice of the run's GoldenEye level, world-locked").
 *
 * The house stands at one spot of the level (gevr_house_spot.h: open, flat floor, its lowest
 * floor on the ground) while its tiles lie beside it. Out of every way out of the scan (the
 * blown breaches, the doors out and the windows guards climb in by) the level's rooms round
 * that spot are drawn moved by one translation, the house's place less its spot, so each
 * opening shows its own side of one level round the house (owner, 2026-12-08: "it doesn't look
 * like you place the house space inside of a level; it looks like the windows and doors are
 * drawing their own views"). Before, each opening took a doorway of the level of its own,
 * turned to face out of it. Interior doorways between scanned rooms are not ways out: they
 * show the house.
 *
 * Depth alone does not keep the level to the openings. The see-through surfaces drawn first
 * (gevr_house_setup.c) are cut open at every opening and nothing past the scanned walls has
 * depth, so the rooms would show over passthrough round the house. Each open way out in view
 * marks the stencil (VR_HOUSE_PORTAL_MARK: its quad, depth-tested against the surfaces and
 * furniture, drawing nothing), the rooms draw once, only where it is marked
 * (VR_HOUSE_PORTAL_TEST, gfx_opengl.cpp gevr_portal_*), and the holes are unmarked again
 * (VR_HOUSE_PORTAL_CLEAR). Each eye rasterises the quads itself, so the cut is right in both.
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

#define SLICE_ROOMS 24                /* the level's rooms drawn round the house */
#define SLICE_DEPTH 2                 /* through how many of the level's doorways from those under it */
#define SLICE_MAX (GEVR_HOUSE_BREACH_MAX + 16)   /* the breaches, and the doors and windows out */
/* port/vr/vr_openxr.h VR_HOUSE_PORTAL_*: the holes mark the stencil, the level draws only
 * there, the holes are unmarked, plain draws again */
#define SLICE_PORTAL_OFF   0x566B0000
#define SLICE_PORTAL_MARK  0x566B0001
#define SLICE_PORTAL_TEST  0x566B0002
#define SLICE_PORTAL_CLEAR 0x566B0003
/* how far the hole's quad reaches past the cut on every side (metres): over the real wall,
 * whose depth stands in front of the level there, so no crack shows along the cut's edge */
#define SLICE_HOLE_MARGIN 0.02f

/* the ways out: the openings the level shows through, a breach's number (or -1) */
static s32 s_ways[SLICE_MAX], s_wayBreach[SLICE_MAX], s_wayCount;
/* the level's rooms round the house's spot, and the move from the level to the house */
static s32 s_rooms[SLICE_ROOMS], s_roomCount;
static f32 s_move[3];

/* the openings the level shows through: the breaches (their number in breach[]), then the doors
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

static void sliceAddRoom(s32 room)
{
    s32 k;
    if (room <= 0 || room >= g_MaxNumRooms || s_roomCount >= SLICE_ROOMS) return;
    for (k = 0; k < s_roomCount && s_rooms[k] != room; k++) {}
    if (k == s_roomCount) s_rooms[s_roomCount++] = room;
}

void gevrHouseSliceSetup(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseSpot *spot = gevrHouseLevelSpot();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    s32 i, k, depth, from, under;
    s_wayCount = 0;
    s_roomCount = 0;
    if (!h || !pl) return;
    s_wayCount = sliceWays(h, s_ways, s_wayBreach, SLICE_MAX);
    if (s_wayCount <= 0) return;
    if (!spot) {
        s_wayCount = 0;
        sysLogPrintf(LOG_NOTE, "house: the level has no spot for the house; its ways out show nothing");
        return;
    }
    /* the rooms under the house and round it, then those through their doorways */
    for (k = 0; k < spot->roomCount; k++) sliceAddRoom(spot->rooms[k]);
    under = s_roomCount;
    for (depth = 0, from = 0; depth < SLICE_DEPTH && g_BgPortals; depth++) {
        const s32 to = s_roomCount;
        for (i = 0; g_BgPortals[i].offset_portal != NULL && s_roomCount < SLICE_ROOMS; i++) {
            const s32 r1 = g_BgPortals[i].connectedRoom1, r2 = g_BgPortals[i].connectedRoom2;
            for (k = from; k < to; k++) {
                if (r1 == s_rooms[k]) sliceAddRoom(r2);
                else if (r2 == s_rooms[k]) sliceAddRoom(r1);
            }
        }
        from = to;
    }
    /* level point p is seen at p + move in the house's place */
    for (k = 0; k < 3; k++) s_move[k] = pl->origin[k] - spot->origin[k];
    sysLogPrintf(LOG_NOTE, "house: %d ways out show the level round its spot, rooms %d under it, %d drawn, moved %.0f %.0f %.0f",
                 s_wayCount, under, s_roomCount, s_move[0], s_move[1], s_move[2]);
    for (k = 0; k < s_wayCount; k++) {
        if (s_wayBreach[k] >= 0)
            sysLogPrintf(LOG_NOTE, "house: breach %d shows the level round the house", s_wayBreach[k]);
        else
            sysLogPrintf(LOG_NOTE, "house: %s %d out shows the level round the house",
                         h->openings[s_ways[k]].kind == GEVR_HOUSE_WINDOW ? "window" : "door", s_ways[k]);
    }
}

s32 gevrHouseSliceRoomCount(void)
{
    return s_wayCount > 0 && gevrHouseLevelInLevel() ? s_roomCount : 0;
}

s32 gevrHouseSliceRoom(s32 k)
{
    return k >= 0 && k < s_roomCount ? s_rooms[k] : 0;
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

/* the level's rooms round the house, moved to it (vertex v, room units -> world: sc v + sc pos
 * + move, less Bond's model position, as setupRoomTransformationMatrix's rooms are). NULL: no
 * room left for a matrix this frame. */
static Gfx *sliceRooms(Gfx *gdl)
{
    const f32 sc = get_room_data_float2();
    s32 k;
    for (k = 0; k < s_roomCount; k++) {
        const s32 room = s_rooms[k];
        const coord3d *rp = &ptr_bgdata_room_fileposition_list[room].pos;
        Mtxf mf;
        Mtx *m;
        s32 i, j, ok = 1;
        int replaced = 0;
        if (g_BgRoomInfo[room].model_bin_loaded == 0) bgLoadRoomModelData(room);
        if (g_BgRoomInfo[room].model_bin_loaded == 0) continue;
        matrix_4x4_set_identity(&mf);
        mf.m[0][0] = sc;
        mf.m[1][1] = sc;
        mf.m[2][2] = sc;
        for (j = 0; j < 3; j++) mf.m[3][j] = rp->f[j] * sc + s_move[j] - g_CurrentPlayer->current_model_pos.f[j];
        for (i = 0; i < 4; i++)
            for (j = 0; j < 3; j++)
                if (!isfinite(mf.m[i][j]) || fabsf(mf.m[i][j]) > 32000.0f) ok = 0;
        if (!ok) continue;
        m = dynAllocateMatrix();
        if (!m) return NULL;
        matrix_4x4_f32_to_s32(mf.m, (s32 (*)[4])m);
        gSPMatrix(gdl++, m, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
        gdl = (Gfx *)gevrBeanRoomAppend(gdl, room, &replaced);
        if (!replaced) {
            gSPSegment(gdl++, SPSEGMENT_BG_VTX, OS_K0_TO_PHYSICAL(g_BgRoomInfo[room].vertices));
            gSPDisplayList(gdl++, OS_K0_TO_PHYSICAL(g_BgRoomInfo[room].ptr_expanded_mapping_info));
        }
        g_BgRoomInfo[room].model_bin_loaded = 1;   /* drawn: not aged out */
    }
    return gdl;
}

/* hole `opening` maybe in view: within a wide cone round where the camera looks (80 degrees
 * either way, wider than either eye's view and the head's turn in a frame), by its half
 * diagonal and a little more */
#define SLICE_SEEN_COS 0.17f
static s32 sliceHoleSeen(s32 opening)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const Mtxf *cam = currentPlayerGetViewToWorldMtxf();
    const GevrHouseOpening *o;
    float mid[3], world[3];
    f32 ex, ey, ez, v[3], dist, ahead, reach;
    s32 j;
    if (!h || !pl || opening < 0 || opening >= h->openingCount) return 0;
    if (!cam) return 1;
    o = &h->openings[opening];
    mid[0] = 0.5f * (o->x0 + o->x1);
    mid[1] = 0.5f * (o->y0 + o->y1);
    mid[2] = 0.5f * (o->z0 + o->z1);
    gevrHouseToWorld(pl, mid, world);
    ex = o->x1 - o->x0;
    ey = o->y1 - o->y0;
    ez = o->z1 - o->z0;
    reach = 0.5f * gevrHousePlaceCm(pl) * sqrtf(ex * ex + ey * ey + ez * ez) + 50.0f;
    /* the camera at m[3] (world cm), looking down -m[2] */
    for (j = 0; j < 3; j++) v[j] = world[j] - cam->m[3][j];
    dist = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (dist <= reach) return 1;
    ahead = -(v[0] * cam->m[2][0] + v[1] * cam->m[2][1] + v[2] * cam->m[2][2]);
    return ahead >= dist * SLICE_SEEN_COS - reach;
}

Gfx *gevrHouseSliceDraw(Gfx *gdl)
{
    s32 marks[SLICE_MAX];
    s32 w, k, n = 0;
    Gfx *drawn;
    /* the doors and windows out and the open breaches, over passthrough (holes) or drawn
     * plain (the Diorama's figures' house is never drawn: neither) */
    if (!vr_mr_house_holes() && !gevrHouseDrawnPlain()) return gdl;
    if (s_wayCount <= 0 || s_roomCount <= 0) return gdl;
    /* the rooms' own projection and fog (bg.c sub_GAME_7F0B3C8C draws its rooms with them;
     * props use another projection) */
    gSPMatrix(gdl++, osVirtualToPhysical((void *)get_BONDdata_field_10E0()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gdl = fogSetRenderFogColor(gdl, 0);
    /* every open way out in view marked, each quad's modes given back after it (OFF), so the
     * next mark and the rooms start from the rooms' own */
    for (w = 0; w < s_wayCount; w++) {
        Gfx *marked;
        if (s_wayBreach[w] >= 0 && s_wayBreach[w] >= gevrHouseLevelBreachesOpen()) continue;   /* still shut */
        if (!sliceHoleSeen(s_ways[w])) continue;   /* out of view */
        marked = sliceHole(gdl, s_ways[w], SLICE_PORTAL_MARK);
        if (marked == gdl) continue;   /* no hole, nothing through it */
        gdl = marked;
        gDPNoOpTag(gdl++, SLICE_PORTAL_OFF);
        marks[n++] = s_ways[w];
    }
    /* the level's rooms once, moved the same through every hole: each shows its own side of
     * one level round the house; then the marks cleared (with no room left for a quad, the
     * frame's clear unmarks it) */
    if (n > 0) {
        gDPNoOpTag(gdl++, SLICE_PORTAL_TEST);
        drawn = sliceRooms(gdl);
        if (drawn) gdl = drawn;
        gDPNoOpTag(gdl++, SLICE_PORTAL_OFF);
        for (k = 0; k < n; k++) {
            Gfx *cleared = sliceHole(gdl, marks[k], SLICE_PORTAL_CLEAR);
            if (cleared == gdl) break;
            gdl = cleared;
            gDPNoOpTag(gdl++, SLICE_PORTAL_OFF);
        }
    }
    /* back to what bgLevelRender left for the props */
    gdl = fogRenderClearFogMode(gdl);
    gSPMatrix(gdl++, g_viProjectionMatrix, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    return bondviewGfxPlayerField5cMatrix(gdl);
}
