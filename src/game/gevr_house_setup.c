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
#include "gevr_house_breach.h"
#include "gevr_house_drop.h"
#include "gevr_house_occlude.h"
#include "gevr_house_decal.h"
#include "gevr_static_mesh.h"
#include "gevr_house_setup.h"
#include "chrai.h"
#include "stan.h"
#include "bondview.h"
#include "system.h"
#include "dyn.h"
#include "matrixmath.h"
#include "explosion.h"
#include "image_bank.h"
#include "othermodemicrocode.h"
#include "random.h"
#include "glass.h"
#include "propobj.h"   /* sub_GAME_7F0A1DA0, the window's shatter: undeclared, its floats went as doubles */
#include "player.h"    /* get_cur_playernum */

static s32 s_firstPad = -1, s_firstWay = -1, s_count;
/* the level's things that stood where the house stands are gone (step 10 part 3): done once a load */
static s32 s_cutCleared;
/*
 * Online the figures' house is this machine's alone (gevr_house_level.c). Its pads, paths and
 * furniture are made as solo's, but in a setup of their own, never the level's: the level's pads,
 * paths and object numbers stay every other machine's. The copies that play in the room
 * (gevr_toys.c) tick with it in the level's place (owner, 2026-12-22: "it should just work just
 * like solo"; the furniture "shouldn't have been" off).
 */
static stagesetup s_ownSetup, s_levelSetup;
static s32 s_own, s_ownOn;
/* the furniture objects in the setup's prop stream, and whether they were logged */
static u8 *s_furniture;
static s32 s_furnitureCount, s_furnitureLogged;
static struct {
    s32 armed, from, to, ticks, next, sent, done, lastRoom, offHouse;
    ChrRecord *chr;
    s32 fromPad;    /* "in": the level pad he starts on, else -1 (house pad `from`) */
} s_walk;

#define HOUSE_LEVEL_SPAWN_DY 300.0f   /* world cm: a level pad guards come out of, at the house's ground within this */

/* The house in the level (step 10 part 3): the level pad of waypoint w when guards come out of
 * it, else NULL. A waypoint pad of the level's (not one gone under the house), in the rooms
 * round the house's spot, at its ground and outside the cut. */
static PadRecord *houseLevelWayIn(s32 w, const GevrHouseSpot *spot, f32 ground)
{
    const s32 p = g_CurrentSetup.pathwaypoints[w].padID;
    PadRecord *pad;
    s32 r;
    if (p < 0 || p >= s_firstPad) return NULL;   /* gone under the house (houseJoinLevel) */
    pad = &g_CurrentSetup.pads[p];
    if (!pad->stan || fabsf(pad->pos.y - ground) > HOUSE_LEVEL_SPAWN_DY) return NULL;
    if (gevrHouseLevelCutInside(pad->pos.x, pad->pos.y, pad->pos.z)) return NULL;
    for (r = 0; r < spot->roomCount; r++)
        if (pad->stan->room == spot->rooms[r]) return pad;
    return NULL;
}

/* the house's ground in world cm: its lowest floor where it stands */
static f32 houseGround(const GevrHouseStanPlace *pl)
{
    return pl ? pl->origin[1] + gevrHousePlaceCm(pl) * gevrHouseLevelFloorY(0) : 0.0f;
}

static void *houseAlloc(size_t size)
{
    void *p = mempAllocBytesInBank((u32)((size + 15) & ~(size_t)15), MEMPOOL_STAGE);
    memset(p, 0, size);
    return p;
}

/* The furniture as the level's own solid objects: each box a bound pad (its footprint and
 * height, turned with it) and a standard object scaled to fill it (PROPFLAG_00000020..80), with
 * collisions forced, so guards walk around it, and it stops sight and shots as high as it
 * stands: cover both ways. Appended after the setup's objects, so the script's object numbers
 * stay. In passthrough the real furniture is seen instead (step 4 stops drawing these). */
#define HOUSE_FURNITURE_MODEL PROP_CARD_BOX4_LG
extern s32 sizepropdef(PropDefHeaderRecord *pdef);   /* loadobjectmodel.c */
extern void gevrArenaPropsMoved(const void *from, void *to);   /* gevr_arena.c */
extern void gevrSetupObjectIntact(ObjectRecord *obj);          /* gevr_arena.c */

static void houseSetupFurniture(const GevrHouseStanPlace *pl)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const float cm = gevrHousePlaceCm(pl);
    PropDefHeaderRecord *def;
    BoundPadRecord *bpads;
    u8 *stream;
    size_t before, endBytes;
    s32 oldBound = 0, made = 0, skipped = 0, b, f;
    if (!h || h->boxCount <= 0 || !g_CurrentSetup.propDefs) return;
    for (def = g_CurrentSetup.propDefs; def->type != PROPDEF_END; def = (PropDefHeaderRecord *)((u32 *)def + sizepropdef(def)))
        ;
    before = (size_t)((u8 *)def - (u8 *)g_CurrentSetup.propDefs);
    if (s_own) before = 0;   /* the furniture alone: the level's objects are the level's */
    endBytes = (size_t)sizepropdef(def) * 4;
    {
        ObjectRecord probe;
        memset(&probe, 0, sizeof(probe));
        probe.type = PROPDEF_PROP;
        if ((size_t)sizepropdef((PropDefHeaderRecord *)&probe) * 4 != sizeof(ObjectRecord)) {
            sysLogPrintf(LOG_WARNING, "house: a standard object is not %u bytes here; no furniture", (unsigned)sizeof(ObjectRecord));
            return;
        }
    }
    if (g_CurrentSetup.boundpads) while (g_CurrentSetup.boundpads[oldBound].plink) oldBound++;
    if (10000 + oldBound + h->boxCount > 32000) return;
    bpads = houseAlloc((size_t)(oldBound + h->boxCount + 1) * sizeof(*bpads));
    stream = houseAlloc(before + (size_t)h->boxCount * sizeof(ObjectRecord) + endBytes);
    if (oldBound) memcpy(bpads, g_CurrentSetup.boundpads, (size_t)oldBound * sizeof(*bpads));
    memcpy(stream, g_CurrentSetup.propDefs, before);
    for (b = 0; b < h->boxCount; b++) {
        const GevrHouseBox *box = &h->boxes[b];
        const float c = cosf(box->yaw), s = sinf(box->yaw);
        const float foot[3] = { box->cx, box->y0, box->cz };
        float world[3], floorY;
        s32 best = -1, tri;
        BoundPadRecord *pad = &bpads[oldBound + made];
        ObjectRecord rec, *obj = &rec;   /* the stream is only word-aligned: built here, copied in */
        void *tile;
        if (box->room < 0 || box->room >= h->roomCount || box->y1 <= box->y0) continue;
        floorY = h->rooms[box->room].floorY;
        /* the game stands a pad's object on the floor: a box hung up high (a wall cabinet) is
         * walked under, and a flat one (a rug) is stepped over; neither is an obstacle */
        if (box->y0 - floorY > 0.5f || box->y1 - box->y0 < 0.2f) { skipped++; continue; }
        for (f = 0; f < gevrHouseLevelFloors(); f++)
            if (best < 0 || fabsf(gevrHouseLevelFloorY(f) - floorY) < fabsf(gevrHouseLevelFloorY(best) - floorY)) best = f;
        tri = best >= 0 ? gevrHouseTileAt(gevrHouseLevelFloor(best), box->cx, box->cz) : -1;
        tile = tri >= 0 ? gevrHouseLevelTile(best, tri) : NULL;
        if (!tile) continue;
        memset(&rec, 0, sizeof(rec));
        gevrHouseToWorld(pl, foot, world);
        pad->pos.x = world[0]; pad->pos.y = world[1]; pad->pos.z = world[2];
        pad->up.y = 1.0f;
        /* look: the box's own z; up x look is then its x (prop.c sub_GAME_7F001BD4) */
        pad->look.x = -s; pad->look.z = c;
        pad->plink = "housebox";
        pad->stan = (StandTile *)tile;
        pad->bbox.xmin = -box->hx * cm; pad->bbox.xmax = box->hx * cm;
        pad->bbox.ymin = 0.0f;          pad->bbox.ymax = (box->y1 - box->y0) * cm;
        pad->bbox.zmin = -box->hz * cm; pad->bbox.zmax = box->hz * cm;
        obj->extrascale = 0x100;
        obj->type = PROPDEF_PROP;
        obj->obj = HOUSE_FURNITURE_MODEL;
        obj->pad = (s16)(10000 + oldBound + made);
        /* each axis filled on its own (0x10 alone fits the smallest, uniformly) */
        obj->flags = PROPFLAG_00000020 | PROPFLAG_00000040 | PROPFLAG_00000080 | PROPFLAG_00000100 | PROPFLAG_INVINCIBLE
                   | PROPFLAG_UNCOLLECTABLE;
        obj->flags2 = PROPFLAG2_NOFALL;
        gevrSetupObjectIntact(obj);   /* health 1000, none taken (#404) */
        memcpy(stream + before + (size_t)made * sizeof(ObjectRecord), &rec, sizeof(rec));
        made++;
    }
    memcpy(stream + before + (size_t)made * sizeof(ObjectRecord), def, endBytes);
    s_furniture = stream + before;
    s_furnitureCount = made;
    s_furnitureLogged = 0;
    if (!s_own) gevrArenaPropsMoved(g_CurrentSetup.propDefs, stream);
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *)stream;
    g_CurrentSetup.boundpads = bpads;
    sysLogPrintf(LOG_NOTE, "house: %d of %d furniture boxes are solid objects (%d high or flat ones not; bound pads from %d)",
                 made, h->boxCount, skipped, oldBound);
}

/* The scanned home's see-through surfaces (gevr_house_occlude.h): its walls with their
 * doors and windows cut out, floors, ceilings, furniture and mesh as one display list in
 * world cm about the house's origin, built once a round. Drawn last in the world pass, each
 * one clears the eye to clear (passthrough) where it is nearer than what the game drew, so
 * a guard behind a real wall, under a real floor or behind the couch is cut where he is
 * hidden. The list is also a static mesh (gevr_static_mesh.h): its triangles go to the GPU
 * once and draw in runs culled by their bounds, so the room mesh's detail costs the CPU
 * nothing a frame. Malloc'd: it lives from one level's setup to the next. */
#define HOUSE_OCCLUDE_BUDGET 24000      /* 35 000 held 120 Hz on a Quest 3 at 93% GPU: room to spare */
#define HOUSE_OCCLUDE_TRIS_PER_LOAD 5
static Vtx *s_occVtx;
static Gfx *s_occDl;
static Gfx *s_occWrap;                  /* G_GEVR_MESH, then on into s_occDl */
static GevrStaticMesh *s_occMesh;
static s32 s_occTris;
/* the first of them: the walls, floors, ceilings and furniture, which every machine has (the
 * mesh is the host's headset's alone, never sent): what a shot stops on (gevrHouseShotHit) */
static s32 s_occShared;
/* how far the floors among them stand under the real ones (house metres): the see-through
 * floors' GEVR_HOUSE_OCCLUDE_FLOOR_DROP, none in the rays-only figures' house */
static float s_occFloorDrop;
/* the same triangles in house metres, for shots, sprays and blasts to land on */
static float *s_occRay;
/* the box they lie in (house metres, a little wider): a shot that never comes near the house
 * tests none of them, the figures' house standing far beside the level (review R7) */
static float s_occBox[6];
/* rays tested against them this load, and rays that passed their box by: the first of each is
 * logged (port/tests/test_house_figure_unused.py) */
static s32 s_occTested, s_occPassed;
extern int vr_mr_house_holes(void);   /* vr_mr.cpp: a house round over passthrough */

/* Marks on the real house (gevr_house_decal.h): bullet holes, blood, scorches. Each one's
 * corners are kept ready to draw, in eighths of a cm about the house's origin (a hole a few
 * cm across would lose its shape in whole cm, as explosion.c's did, #269): 40 m each way. */
#define HOUSE_DECAL_FINE 8.0f
static GevrHouseDecals s_decals;
static Vtx s_decalVtx[GEVR_HOUSE_DECALS][4];
extern s_impacttype g_ImpactTypes[];   /* explosion.c */

/* a list replaced by a breach blowing open: the frames already built (and the in-between
 * frames' replays) still draw it, so it goes a few ticks later */
typedef struct HouseOccOld { GevrStaticMesh *mesh; Gfx *wrap, *dl; Vtx *vtx; float *ray; Vtx *solidVtx; Gfx *solidDl; s32 ticks; } HouseOccOld;
static HouseOccOld s_occOld[4];

/* The house drawn plain where nothing shows the real one (step 8): a flat screen, a headset
 * without passthrough, a spectator, the browser. Its walls (less their doors, windows and
 * open breaches), floors and ceilings, shaded by which way each faces; the furniture is
 * already the level's boxes (gevrHouseHidesProp). One list: the walls and floors, then the
 * ceilings from s_solidCeil on, left off in the Diorama so its table view looks in. */
static Vtx *s_solidVtx;
static Gfx *s_solidDl;
static Gfx *s_solidCeil;
extern int vr_mr_diorama_active(void);   /* vr_mr.cpp */

static void houseOccOldFree(HouseOccOld *o)
{
    gevrStaticMeshFree(o->mesh);
    free(o->wrap);
    free(o->vtx);
    free(o->dl);
    free(o->ray);
    free(o->solidVtx);
    free(o->solidDl);
    memset(o, 0, sizeof(*o));
}

static void houseFreeOccluders(void)
{
    gevrStaticMeshFree(s_occMesh);   /* its GPU buffers go back first */
    free(s_occWrap);
    free(s_occVtx);
    free(s_occDl);
    free(s_occRay);
    free(s_solidVtx);
    free(s_solidDl);
    s_occMesh = NULL;
    s_occWrap = NULL;
    s_occVtx = NULL;
    s_occDl = NULL;
    s_occRay = NULL;
    s_occTris = 0;
    s_solidVtx = NULL;
    s_solidDl = s_solidCeil = NULL;
}

static s16 houseOccCm(float metres)
{
    const float cm = metres * 100.0f;
    return (s16)(cm > 32000.0f ? 32000.0f : cm < -32000.0f ? -32000.0f : cm);
}

/* a ceiling: level, at a room's ceiling over a point of that room */
static s32 houseSolidCeiling(const GevrHouse *h, const float *t)
{
    const float x = (t[0] + t[3] + t[6]) / 3.0f, y = (t[1] + t[4] + t[7]) / 3.0f, z = (t[2] + t[5] + t[8]) / 3.0f;
    s32 r;
    if (fabsf(t[1] - t[4]) > 0.01f || fabsf(t[1] - t[7]) > 0.01f) return 0;
    for (r = 0; r < h->roomCount; r++)
        if (fabsf(y - h->rooms[r].ceilY) < 0.15f && gevrHousePointInRoom(h, r, x, z)) return 1;
    return 0;
}

static void houseBuildSolid(const GevrHouse *h)
{
    GevrHouse *bare = malloc(sizeof(GevrHouse));
    float *tris = NULL;
    s32 n = 0, i, k, pass, out = 0, loads, ceilFrom = 0;
    Gfx *g;
    if (!bare) return;
    /* the walls, floors and ceilings alone: no furniture, no mesh */
    memcpy(bare, h, sizeof(GevrHouse));
    bare->boxCount = 0;
    bare->meshVerts = NULL;
    bare->meshIdx = NULL;
    bare->meshVertCount = bare->meshIdxCount = 0;
    n = gevrHouseOccluders(bare, NULL, 0);
    tris = n > 0 ? malloc((size_t)n * 9 * sizeof(float)) : NULL;
    if (tris) n = gevrHouseOccluders(bare, tris, n);
    loads = (n + HOUSE_OCCLUDE_TRIS_PER_LOAD - 1) / HOUSE_OCCLUDE_TRIS_PER_LOAD;
    s_solidVtx = tris ? calloc((size_t)n * 3, sizeof(Vtx)) : NULL;
    s_solidDl = tris ? calloc((size_t)(loads * (1 + HOUSE_OCCLUDE_TRIS_PER_LOAD) + 4), sizeof(Gfx)) : NULL;
    if (!s_solidVtx || !s_solidDl) {
        free(s_solidVtx);
        free(s_solidDl);
        s_solidVtx = NULL;
        s_solidDl = NULL;
        free(tris);
        free(bare);
        return;
    }
    /* the walls and floors first, the ceilings after (pass 1) */
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < n; i++) {
            const float *t = &tris[i * 9];
            const s32 ceiling = houseSolidCeiling(bare, t);
            float e1[3], e2[3], nx, ny, nz, len;
            u8 rgb[3];
            if (ceiling != pass) continue;
            for (k = 0; k < 3; k++) { e1[k] = t[3 + k] - t[k]; e2[k] = t[6 + k] - t[k]; }
            nx = e1[1] * e2[2] - e1[2] * e2[1];
            ny = e1[2] * e2[0] - e1[0] * e2[2];
            nz = e1[0] * e2[1] - e1[1] * e2[0];
            len = sqrtf(nx * nx + ny * ny + nz * nz);
            if (len > 0.0f) { nx /= len; ny /= len; nz /= len; }
            if (ceiling) {
                rgb[0] = 205; rgb[1] = 203; rgb[2] = 198;
            } else if (fabsf(ny) > 0.7f) {   /* a floor */
                rgb[0] = 112; rgb[1] = 106; rgb[2] = 100;
            } else {                         /* a wall: lit from one side, so its corners read */
                const float lit = 0.68f + 0.32f * fabsf(nx * 0.6f + nz * 0.8f);
                rgb[0] = (u8)(182.0f * lit); rgb[1] = (u8)(178.0f * lit); rgb[2] = (u8)(170.0f * lit);
            }
            for (k = 0; k < 3; k++) {
                Vtx *v = &s_solidVtx[out * 3 + k];
                v->v.ob[0] = houseOccCm(t[k * 3 + 0]);
                v->v.ob[1] = houseOccCm(t[k * 3 + 1]);
                v->v.ob[2] = houseOccCm(t[k * 3 + 2]);
                v->v.cn[0] = rgb[0]; v->v.cn[1] = rgb[1]; v->v.cn[2] = rgb[2]; v->v.cn[3] = 0xff;
            }
            out++;
        }
        if (pass == 0) ceilFrom = out;   /* where the ceilings start */
    }
    /* the list: runs of a few triangles, the walls and floors, then the ceilings */
    g = s_solidDl;
    for (pass = 0; pass < 2; pass++) {
        const s32 from = pass ? ceilFrom : 0, to = pass ? out : ceilFrom;
        if (pass) s_solidCeil = g;
        for (i = from; i < to; i += HOUSE_OCCLUDE_TRIS_PER_LOAD) {
            const s32 batch = to - i < HOUSE_OCCLUDE_TRIS_PER_LOAD ? to - i : HOUSE_OCCLUDE_TRIS_PER_LOAD;
            s32 t;
            gSPVertex(g++, osVirtualToPhysical(&s_solidVtx[i * 3]), batch * 3, 0);
            for (t = 0; t < batch; t++) gSP1Triangle(g++, t * 3, t * 3 + 1, t * 3 + 2, 0);
        }
        gSPEndDisplayList(g++);
    }
    sysLogPrintf(LOG_NOTE, "house: drawn plain where there is no passthrough: %d triangles (%d ceilings)", out, out - ceilFrom);
    free(tris);
    free(bare);
}

static void houseBuildOccluders(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    GevrHouseOccludeStats st;
    float *tris;
    s32 n = 0, i, v, loads;
    Gfx *g;
    /* The Diorama's figures' house: only the surfaces for shots, sprays and blasts to land on.
     * Its marks are drawn by the room pass (gevrHouseMarksDraw), and the house itself is never
     * drawn in the level, plain or see-through: it stands beside the level, six times life size. */
    const s32 raysOnly = !gevrHouseRoundLive() && !getenv("GEVR_HOUSE_HOLES");
    if (!h) return;
    if (!raysOnly) houseBuildSolid(h);
    /* the figures' house: its floors and ceilings on the real ones (see-through, they stand a
     * little off so a guard's feet are not cut, but here they only take marks, and a pool 3 cm
     * under the carpet showed sunk into it) */
    s_occFloorDrop = raysOnly ? 0.0f : GEVR_HOUSE_OCCLUDE_FLOOR_DROP;
    tris = gevrHouseOccludersMakeAt(h, s_occFloorDrop, HOUSE_OCCLUDE_BUDGET, &n, &st);
    if (!tris || n <= 0) {
        free(tris);
        return;
    }
    for (i = 0; i < 3; i++) {
        s_occBox[i] = 1e30f;
        s_occBox[3 + i] = -1e30f;
    }
    for (v = 0; v < n * 3; v++)
        for (i = 0; i < 3; i++) {
            if (tris[v * 3 + i] < s_occBox[i]) s_occBox[i] = tris[v * 3 + i];
            if (tris[v * 3 + i] > s_occBox[3 + i]) s_occBox[3 + i] = tris[v * 3 + i];
        }
    for (i = 0; i < 3; i++) {
        s_occBox[i] -= 0.05f;
        s_occBox[3 + i] += 0.05f;
    }
    if (raysOnly) {
        s_occRay = tris;
        s_occTris = n;
        s_occShared = st.surfaces < n ? st.surfaces : n;
        sysLogPrintf(LOG_NOTE, "house: %d surfaces for the figures' shots and marks (walls, floors, ceilings, furniture: %d)",
                     n, st.surfaces);
        return;
    }
    loads = (n + HOUSE_OCCLUDE_TRIS_PER_LOAD - 1) / HOUSE_OCCLUDE_TRIS_PER_LOAD;
    s_occVtx = calloc((size_t)n * 3, sizeof(Vtx));
    s_occDl = calloc((size_t)(loads * (1 + HOUSE_OCCLUDE_TRIS_PER_LOAD) + 1), sizeof(Gfx));
    if (!s_occVtx || !s_occDl) {
        free(tris);
        houseFreeOccluders();
        sysLogPrintf(LOG_WARNING, "house: no memory for the see-through surfaces");
        return;
    }
    for (v = 0; v < n * 3; v++) {
        s_occVtx[v].v.ob[0] = houseOccCm(tris[v * 3 + 0]);
        s_occVtx[v].v.ob[1] = houseOccCm(tris[v * 3 + 1]);
        s_occVtx[v].v.ob[2] = houseOccCm(tris[v * 3 + 2]);
        s_occVtx[v].v.cn[3] = 0xff;
    }
    s_occRay = tris;   /* kept for gevrHouseSurfaceHit; freed with the rest */
    g = s_occDl;
    for (i = 0; i < n; i += HOUSE_OCCLUDE_TRIS_PER_LOAD) {
        const s32 batch = n - i < HOUSE_OCCLUDE_TRIS_PER_LOAD ? n - i : HOUSE_OCCLUDE_TRIS_PER_LOAD;
        s32 t;
        gSPVertex(g++, osVirtualToPhysical(&s_occVtx[i * 3]), batch * 3, 0);
        for (t = 0; t < batch; t++) gSP1Triangle(g++, t * 3, t * 3 + 1, t * 3 + 2, 0);
    }
    gSPEndDisplayList(g++);
    s_occTris = n;
    s_occShared = st.surfaces < n ? st.surfaces : n;
    s_occMesh = gevrStaticMeshBuild(s_occDl);
    s_occWrap = s_occMesh ? malloc(2 * sizeof(Gfx)) : NULL;
    if (s_occWrap) {
        s_occMesh->keepWithoutBean = 1;
        s_occWrap[0].words.w0 = (uintptr_t)G_GEVR_MESH << 24;
        s_occWrap[0].words.w1 = (uintptr_t)s_occMesh;
        gSPBranchList(&s_occWrap[1], s_occDl);
    }
    sysLogPrintf(LOG_NOTE, "house: %d see-through triangles (walls less their doors and windows, floors, ceilings, furniture: %d)%s",
                 n, st.surfaces, s_occWrap ? ", a GPU mesh" : ", on the CPU");
    if (st.meshIn > 0)
        sysLogPrintf(LOG_NOTE, "house: the room mesh's %d triangles: %d on the scanned surfaces, the rest merged on a %.0f cm grid to %d",
                     st.meshIn, st.meshCovered, st.cell * 100.0f, st.meshKept);
}

/* the unit ray o + d t, 0 <= t <= reach (house metres), comes into the surfaces' box */
static s32 houseRayNearSurfaces(const float o[3], const float d[3], float reach)
{
    float t0 = 0.0f, t1 = reach;
    s32 k;
    for (k = 0; k < 3; k++) {
        if (fabsf(d[k]) < 1e-9f) {
            if (o[k] < s_occBox[k] || o[k] > s_occBox[3 + k]) return 0;
        } else {
            float a = (s_occBox[k] - o[k]) / d[k], b = (s_occBox[3 + k] - o[k]) / d[k];
            if (a > b) {
                const float s = a;
                a = b;
                b = s;
            }
            if (a > t0) t0 = a;
            if (b < t1) t1 = b;
            if (t0 > t1) return 0;
        }
    }
    return 1;
}

static s32 houseSurfaceHit(s32 tris, const f32 from[3], const f32 dir[3], f32 reach, f32 hit[3], f32 normal[3], s32 *room)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouse *h = gevrHouseLevelHouse();
    float o[3], d[3], t, p[3], len;
    s32 k;
    if (!s_occRay || tris <= 0 || !pl || !h || !(reach > 0.0f)) return 0;
    len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(len > 1e-6f)) return 0;
    gevrHouseFromWorld(pl, from, o);
    for (k = 0; k < 3; k++) d[k] = dir[k] / len;
    /* world cm to house metres (600 a metre in the figures' house): t comes back in metres
     * along the unit ray */
    if (!houseRayNearSurfaces(o, d, reach / gevrHousePlaceCm(pl))) {
        if (!s_occPassed++)
            sysLogPrintf(LOG_NOTE, "house: a ray first passes the house's surfaces by (from house %.2f %.2f %.2f)", o[0], o[1], o[2]);
        return 0;
    }
    if (!s_occTested++)
        sysLogPrintf(LOG_NOTE, "house: a ray first tests the house's surfaces (from house %.2f %.2f %.2f)", o[0], o[1], o[2]);
    if (!gevrHouseRayTris(s_occRay, tris, o, d, reach / gevrHousePlaceCm(pl), &t, normal)) return 0;
    for (k = 0; k < 3; k++) p[k] = o[k] + d[k] * t;
    gevrHouseToWorld(pl, p, hit);
    if (room) {
        /* the room the mark is in: just off the surface, toward where it came from */
        const s32 r = gevrHouseRoomAt(h, p[0] + normal[0] * 0.05f, p[1] + normal[1] * 0.05f, p[2] + normal[2] * 0.05f);
        *room = r >= 0 ? gevrHouseStanRoom(pl, r) : -1;
    }
    return 1;
}

s32 gevrHouseSurfaceHit(const f32 from[3], const f32 dir[3], f32 reach, f32 hit[3], f32 normal[3], s32 *room)
{
    return houseSurfaceHit(s_occTris, from, dir, reach, hit, normal, room);
}

/* A shot (chrprop.c): the surfaces every machine has, never the host's mesh alone (review,
 * 2026-12-05: a guard behind something only the mesh holds was cover on the host and none on
 * a peer, whose hit the host then took). The same in solo, so the rules are one. */
s32 gevrHouseShotHit(const f32 from[3], const f32 dir[3], f32 reach, f32 hit[3], f32 normal[3], s32 *room)
{
    return houseSurfaceHit(s_occShared, from, dir, reach, hit, normal, room);
}

/* A thrown thing's step (propobj.c handles_projectile_motion): the shots' surfaces, which every
 * machine has, so the thrower's and a peer's mine stick in one place. A hit on a see-through
 * floor (3 cm under the real one, GEVR_HOUSE_OCCLUDE_FLOOR_DROP) goes up onto the real floor, or
 * a mine would lie sunk in the carpet. */
/* the last throw test (gevrHouseThrowHit), house metres: logged with a thrown thing that
 * settled instead of sticking, so a test that sees one knows what the house was asked */
static struct { f32 from[3], to[3]; s32 hit, n; } s_lastThrow;

s32 gevrHouseThrowHit(const f32 from[3], const f32 to[3], f32 hit[3], f32 normal[3])
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouse *h = gevrHouseLevelHouse();
    const f32 dir[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
    const f32 len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    float p[3];
    s32 r;
    s_lastThrow.n++;
    s_lastThrow.hit = 0;
    if (pl) {
        gevrHouseFromWorld(pl, from, s_lastThrow.from);
        gevrHouseFromWorld(pl, to, s_lastThrow.to);
    }
    if (!(len > 0.0f) || !houseSurfaceHit(s_occShared, from, dir, len, hit, normal, NULL)) return 0;
    s_lastThrow.hit = 1;
    if (s_occFloorDrop > 0.0f && normal[1] > 0.7f && pl && h) {
        gevrHouseFromWorld(pl, hit, p);
        r = gevrHouseRoomAt(h, p[0], p[1] + s_occFloorDrop, p[2]);
        if (r >= 0 && fabsf(p[1] + s_occFloorDrop - h->rooms[r].floorY) < 0.01f) {
            p[1] = h->rooms[r].floorY;
            gevrHouseToWorld(pl, p, hit);
        }
    }
    return 1;
}

/* where a thrown thing came to rest in a house round, for the tests (test_house_throw.py) */
void gevrHouseThrownLog(s32 item, const f32 pos[3], const f32 normal[3], const char *how)
{
    static s32 logged;
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    float p[3];
    if (!pl || !gevrHouseLevelLoaded() || logged >= 64) return;
    logged++;
    gevrHouseFromWorld(pl, pos, p);
    sysLogPrintf(LOG_NOTE, "house: thrown item %d %s at %.0f %.0f %.0f (house %.2f %.2f %.2f) facing %.2f %.2f %.2f",
                 (int)item, how, pos[0], pos[1], pos[2], p[0], p[1], p[2],
                 normal ? normal[0] : 0.0f, normal ? normal[1] : 1.0f, normal ? normal[2] : 0.0f);
    if (strcmp(how, "settled") == 0)
        sysLogPrintf(LOG_NOTE, "house: thrown item %d settled; the house's last throw test (%d so far): "
                     "%.2f %.2f %.2f to %.2f %.2f %.2f, %s", (int)item, (int)s_lastThrow.n,
                     s_lastThrow.from[0], s_lastThrow.from[1], s_lastThrow.from[2],
                     s_lastThrow.to[0], s_lastThrow.to[1], s_lastThrow.to[2], s_lastThrow.hit ? "a hit" : "no hit");
}

void gevrHouseMarkAt(const f32 pos[3], const f32 normal[3], f32 w, f32 h, s32 kind, s32 type, const u8 rgba[4])
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    float p[3], c[4][3];
    s32 slot, j, k, tw, th;
    if (!pl || !s_occRay) return;
    if (kind == GEVR_HOUSE_MARK_IMPACT && (type < 0 || type >= IMPACT_TYPE_LEN)) return;
    gevrHouseFromWorld(pl, pos, p);
    slot = gevrHouseDecalAdd(&s_decals, p, normal, w / gevrHousePlaceCm(pl), h / gevrHousePlaceCm(pl), RANDOMFRAC() * M_TAU_F,
                             kind, type, rgba);
    if (slot < 0) return;
    /* a scorch is no decal (texSelect's mode 4 blends, it does not take the decal band):
     * GoldenEye lays its own half a unit above the floor (explosion.c), this one a cm off
     * its surface, or it fights the surface as the marks did */
    gevrHouseDecalCorners(&s_decals.d[slot], kind == GEVR_HOUSE_MARK_SCORCH ? 0.01f : 0.0f, c);
    if (kind == GEVR_HOUSE_MARK_IMPACT) {
        tw = impactimages[type].width << 5;
        th = impactimages[type].height << 5;
    } else {
        tw = genericimage->width << 5;
        th = genericimage->height << 5;
    }
    for (j = 0; j < 4; j++) {
        Vtx *v = &s_decalVtx[slot][j];
        memset(v, 0, sizeof(*v));
        for (k = 0; k < 3; k++) {
            const float at = c[j][k] * 100.0f * HOUSE_DECAL_FINE;
            if (!(fabsf(at) < 32000.0f)) {   /* too far from the house's origin: no mark */
                s_decals.d[slot].serial = 0;
                return;
            }
            v->v.ob[k] = (s16)lroundf(at);
        }
        v->v.tc[0] = (j >= 2) ? tw : 0;
        v->v.tc[1] = (j == 0 || j == 3) ? th : 0;
        v->v.cn[0] = s_decals.d[slot].rgba[0];
        v->v.cn[1] = s_decals.d[slot].rgba[1];
        v->v.cn[2] = s_decals.d[slot].rgba[2];
        v->v.cn[3] = s_decals.d[slot].rgba[3];
    }
    if (s_decals.serial <= 16)   /* the run's first few, for the tests */
        sysLogPrintf(LOG_NOTE, "house: mark %u (%s %d) at %.2f %.2f %.2f facing %.2f %.2f %.2f",
                     s_decals.serial, kind == GEVR_HOUSE_MARK_IMPACT ? "impact" : "scorch", (int)type,
                     p[0], p[1], p[2], s_decals.d[slot].n[0], s_decals.d[slot].n[1], s_decals.d[slot].n[2]);
}

/* A Your House round's Diorama stage in world cm (bg.c bgGetStageBoundsXZ): the house's floor
 * plan (its rooms are stan only, with no BG bounds of their own) and, when it stands in the level
 * (step 10), the level's pads round it that guards come out of, so the table shows them come in
 * (owner 2026-12-09: "should it frame it like it actual sits... in the map level geometry?").
 * A house beside the level is framed alone. */
s32 gevrHouseStageBoundsXZ(f32 *minX, f32 *maxX, f32 *minZ, f32 *maxZ)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseSpot *spot = gevrHouseLevelSpot();
    f32 lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    s32 r, k, ways = 0;
    if (!pl || !h) return 0;
    if (gevrHouseLevelInLevel() && spot && g_CurrentSetup.pathwaypoints)
        for (k = 0; k < s_firstWay; k++) {
            const PadRecord *pad = houseLevelWayIn(k, spot, houseGround(pl));
            if (!pad) continue;
            if (pad->pos.x < lo[0]) lo[0] = pad->pos.x;
            if (pad->pos.x > hi[0]) hi[0] = pad->pos.x;
            if (pad->pos.z < lo[1]) lo[1] = pad->pos.z;
            if (pad->pos.z > hi[1]) hi[1] = pad->pos.z;
            ways++;
        }
    for (r = 0; r < h->roomCount; r++)
        for (k = 0; k < h->rooms[r].polyCount; k++) {
            const float p[3] = { h->rooms[r].poly[k][0], h->rooms[r].floorY, h->rooms[r].poly[k][1] };
            float w[3];
            gevrHouseToWorld(pl, p, w);
            if (w[0] < lo[0]) lo[0] = w[0];
            if (w[0] > hi[0]) hi[0] = w[0];
            if (w[2] < lo[1]) lo[1] = w[2];
            if (w[2] > hi[1]) hi[1] = w[2];
        }
    if (!(hi[0] - lo[0] >= 100.0f) || !(hi[1] - lo[1] >= 100.0f)) return 0;
    {
        static s32 s_logged = -1;
        if (ways != s_logged)
            sysLogPrintf(LOG_NOTE, "house: the Diorama's stage, the house and %d of the level's pads round it", ways);
        s_logged = ways;
    }
    if (minX) *minX = lo[0];
    if (maxX) *maxX = hi[0];
    if (minZ) *minZ = lo[1];
    if (maxZ) *maxZ = hi[1];
    return 1;
}

s32 gevrHouseMarkCount(void)
{
    return gevrHouseDecalCount(&s_decals);
}

s32 gevrHouseScorch(const struct coord3d *pos, f32 size)
{
    /* a blast's scorch on the house floor (or furniture top) under it, as explosionScorchTick
     * lays one on the level's floor */
    static const u8 scorch[4] = { 0x10, 0x10, 0x10, 0xff };
    const f32 down[3] = { 0.0f, -1.0f, 0.0f };
    f32 from[3], hit[3], n[3];
    u8 rgba[4];
    if (!s_occRay) return 0;
    from[0] = pos->f[0];
    from[1] = pos->f[1] + 50.0f;
    from[2] = pos->f[2];
    if (!gevrHouseSurfaceHit(from, down, 300.0f, hit, n, NULL) || n[1] < 0.5f) return 0;
    if (size > 200.0f) size = 200.0f;
    size *= 0.8f + 0.2f * RANDOMFRAC();
    memcpy(rgba, scorch, sizeof(rgba));
    rgba[3] = (u8)(0xff - (randomGetNext() % 80U));
    gevrHouseMarkAt(hit, n, size, size, GEVR_HOUSE_MARK_SCORCH, 0, rgba);
    return 1;
}

/* the marks, after the see-through surfaces: on a real wall they draw over the cut guard
 * behind it, and a guard in front of one hides it (depth tested, not written) */
static Gfx *houseDrawDecals(Gfx *gdl, const Mtxf *house)
{
    Mtxf mf = *house;
    Mtx *mv;
    s32 i, j, lastKind = -1, lastType = -1;
    if (gevrHouseDecalCount(&s_decals) == 0) return gdl;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) mf.m[i][j] /= HOUSE_DECAL_FINE;
    mv = dynAllocateMatrix();
    if (!mv) return gdl;
    guMtxF2L(mf.m, mv);
    gDPPipeSync(gdl++);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_ZBUFFER);
    gDPSetColorDither(gdl++, G_CD_NOISE);
    /* the depth band GoldenEye's own bullet holes and blood take (explosion.c VR_IMPACT_DL):
     * a mark lies on its see-through surface exactly, and the plain decal offset left it
     * fighting that surface in the headset, in bands that moved with the head and cut it
     * at the edge of the view (owner 2026-12-08) */
    gDPNoOpTag(gdl++, 0x56610000);   /* VR_IMPACT_DL_BEGIN */
    for (i = 0; i < GEVR_HOUSE_DECALS; i++) {
        const GevrHouseDecal *d = &s_decals.d[i];
        if (!d->serial) continue;
        if (d->kind != lastKind || d->type != lastType) {
            if (d->kind == GEVR_HOUSE_MARK_IMPACT)
                texSelect(&gdl, &impactimages[d->type], g_ImpactTypes[d->type].unk1, g_ImpactTypes[d->type].unk2, 2U);
            else
                texSelect(&gdl, genericimage, 4, 1, 2);
            lastKind = d->kind;
            lastType = d->type;
        }
        gSPVertex(gdl++, osVirtualToPhysical(s_decalVtx[i]), 4, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    }
    gDPNoOpTag(gdl++, 0x56610001);   /* VR_IMPACT_DL_END */
    gDPSetColorDither(gdl++, G_CD_BAYER);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    return gdl;
}

/* The figures' house's marks, for the room pass (gevr_house_figures.c): through worldToView,
 * the house's world laid on the real floor. The marks are kept in house cm (houseDrawDecals'
 * vertices); the figures' house has gevrHousePlaceCm world cm to the metre. */
Gfx *gevrHouseMarksDraw(Gfx *gdl, const Mtxf *worldToView, s32 *drawn)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const f32 s = D_800364CC > 1e-6f ? D_800364CC : 1.0f;
    Mtxf toWorld, mf;
    s32 r, c, k;
    *drawn = gevrHouseDecalCount(&s_decals);
    if (!pl || *drawn == 0) return gdl;
    matrix_4x4_set_identity(&toWorld);
    for (k = 0; k < 3; k++) {
        toWorld.m[k][k] = gevrHousePlaceCm(pl) * 0.01f;
        toWorld.m[3][k] = pl->origin[k];
    }
    /* row vectors: house cm -> world -> view, in the fixed-point matrix's units as houseViewMatrix */
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++) {
            f32 sum = 0.0f;
            for (k = 0; k < 4; k++) sum += toWorld.m[r][k] * worldToView->m[k][c];
            mf.m[r][c] = c < 3 ? sum * s : sum;
        }
    return houseDrawDecals(gdl, &mf);
}

/* Drawn first, before the level: the modulate blend below writes clear over the empty eye,
 * and the depth they write keeps whatever stands behind a real wall or piece of furniture
 * from being drawn (or shaded) at all */
#define HOUSE_OCCLUDE_RM1 (Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | FORCE_BL | ZMODE_OPA | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA))
#define HOUSE_OCCLUDE_RM2 (Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | FORCE_BL | ZMODE_OPA | GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA))
#define HOUSE_G_EXTRAGEOMETRYMODE_EXT 0x71   /* fast3d's: clears bits 24..31, sets w1 */
#define HOUSE_G_MODULATE_EXT (1U << 30)       /* fast3d's blend: source times what is there */

/* vertex cm about the house's origin -> the view, in the units the teleport's marks use;
 * 0 when that does not fit a fixed-point matrix */
static s32 houseViewMatrix(const GevrHouseStanPlace *pl, Mtxf *mf)
{
    coord3d o, e[3];
    f32 s = D_800364CC > 1e-6f ? D_800364CC : 1.0f;
    s32 i, j;
    o.x = pl->origin[0]; o.y = pl->origin[1]; o.z = pl->origin[2];
    for (i = 0; i < 3; i++) {
        e[i] = o;
        if (i == 0) e[i].x += 1.0f; else if (i == 1) e[i].y += 1.0f; else e[i].z += 1.0f;
        mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &e[i]);
    }
    mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &o);
    matrix_4x4_set_identity(mf);
    for (i = 0; i < 3; i++) {
        mf->m[i][0] = (e[i].x - o.x) * s; mf->m[i][1] = (e[i].y - o.y) * s; mf->m[i][2] = (e[i].z - o.z) * s;
    }
    mf->m[3][0] = o.x * s; mf->m[3][1] = o.y * s; mf->m[3][2] = o.z * s;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 3; j++)
            if (!isfinite(mf->m[i][j]) || fabsf(mf->m[i][j]) > 32000.0f) return 0;
    return 1;
}

/* the house drawn plain (s_solidDl), opaque, before the level */
static Gfx *houseDrawSolid(Gfx *gdl, Mtxf *mf)
{
    Mtx *mv = dynAllocateMatrix();
    if (!mv) return gdl;
    guMtxF2L(mf->m, mv);
    gSPMatrix(gdl++, osVirtualToPhysical((void *) currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gSPDisplayList(gdl++, osVirtualToPhysical(s_solidDl));
    if (s_solidCeil && !vr_mr_diorama_active()) gSPDisplayList(gdl++, osVirtualToPhysical(s_solidCeil));
    gDPPipeSync(gdl++);
    return gdl;
}

s32 gevrHouseDrawnPlain(void)
{
    return !vr_mr_house_holes() && s_solidDl != NULL;
}

extern s32 gevrScopeOn;   /* bondview2.c: this frame's world is kept for the scopes, a bit a hand */

Gfx *gevrHouseOccludeDepth(Gfx *gdl)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    Mtxf mf;
    Mtx *mv;
    s32 scopeSkip = 0;
    if (!vr_mr_house_holes()) {
        if (s_solidDl && pl && houseViewMatrix(pl, &mf)) gdl = houseDrawSolid(gdl, &mf);
        return gdl;
    }
    if (!s_occDl || !pl || !houseViewMatrix(pl, &mf)) return gdl;
    /* A scope out (gevrScopeOn: a bit a hand): the eyes see the real room through the walls
     * drawn here, but a scope's image is its own, and there they were black (owner,
     * 2026-12-09: "the scopes on the gun... since it's pass-through, it's just all black").
     * So each scope takes the house drawn plain, as a screen without passthrough sees it
     * (VR_SCOPE_ONLY, vr_openxr.h), and not the see-through walls (VR_SCOPE_SKIP). */
    if (gevrScopeOn && s_solidDl) {
        s32 hand;
        for (hand = 0; hand < 2; hand++) {
            if (!(gevrScopeOn & (1 << hand))) continue;
            gDPNoOpTag(gdl++, hand == 0 ? 0x565E0000 : 0x565E0002); /* VR_SCOPE_ONLY_BEGIN, _L */
            gdl = houseDrawSolid(gdl, &mf);
            gDPNoOpTag(gdl++, 0x565E0001); /* VR_SCOPE_ONLY_END */
        }
        gDPNoOpTag(gdl++, 0x565E0003); /* VR_SCOPE_SKIP_BEGIN */
        scopeSkip = 1;
    }
    mv = dynAllocateMatrix();
    if (!mv) {
        if (scopeSkip) gDPNoOpTag(gdl++, 0x565E0004); /* VR_SCOPE_SKIP_END */
        return gdl;
    }
    guMtxF2L(mf.m, mv);
    gSPMatrix(gdl++, osVirtualToPhysical((void *) currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_SHADE);
    gSPSetGeometryMode(gdl++, G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, HOUSE_OCCLUDE_RM1, HOUSE_OCCLUDE_RM2);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetPrimColor(gdl++, 0, 0, 0, 0, 0, 0);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gdl->words.w0 = ((u32)HOUSE_G_EXTRAGEOMETRYMODE_EXT << 24) | 0xFFFFFFu;
    gdl->words.w1 = HOUSE_G_MODULATE_EXT;
    gdl++;
    gSPDisplayList(gdl++, osVirtualToPhysical(s_occWrap ? s_occWrap : s_occDl));
    gDPPipeSync(gdl++);
    gdl->words.w0 = ((u32)HOUSE_G_EXTRAGEOMETRYMODE_EXT << 24) | 0xFFFFFFu;
    gdl->words.w1 = 0;
    gdl++;
    gSPSetGeometryMode(gdl++, G_SHADE);
    if (scopeSkip) gDPNoOpTag(gdl++, 0x565E0004); /* VR_SCOPE_SKIP_END */
    return gdl;
}

static Gfx *houseDrawDrops(Gfx *gdl, const Mtxf *house);

Gfx *gevrHouseOccludeDraw(Gfx *gdl)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const s32 holes = vr_mr_house_holes();
    Mtxf mf;
    if (!pl || (!holes && !getenv("GEVR_HOUSE_DROP")) || !houseViewMatrix(pl, &mf)) return gdl;
    gSPMatrix(gdl++, osVirtualToPhysical((void *) currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    if (holes) gdl = houseDrawDecals(gdl, &mf);
    return houseDrawDrops(gdl, &mf);
}

/* chrprop.c: the furniture boxes stand in for the real furniture as solid objects; over
 * passthrough the real furniture is seen instead, so they are not drawn */
/* ---- windows (gevr_house_breach.h gevrHouseWindowEntrance): guards climb in ---- */
#define HOUSE_WINDOWS_MAX 16
typedef struct HouseWindow { s32 pad, opening, broken; } HouseWindow;
static HouseWindow s_windows[HOUSE_WINDOWS_MAX];
static s32 s_windowCount;

/* GoldenEye's own glass shatter (glass.c, as a shot glass prop breaks) over the real window */
static void houseWindowBreak(s32 opening)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouseOpening *o;
    float a[3], w[3];
    coord3d pos, xa, ya, za;
    f32 len;
    if (!h || !pl || opening < 0 || opening >= h->openingCount) return;
    o = &h->openings[opening];
    a[0] = o->x0; a[1] = o->y0; a[2] = o->z0;
    gevrHouseToWorld(pl, a, w);
    pos.x = w[0]; pos.y = w[1]; pos.z = w[2];
    len = sqrtf((o->x1 - o->x0) * (o->x1 - o->x0) + (o->z1 - o->z0) * (o->z1 - o->z0));
    xa.x = (o->x1 - o->x0) / len; xa.y = 0.0f; xa.z = (o->z1 - o->z0) / len;
    ya.x = 0.0f; ya.y = 1.0f; ya.z = 0.0f;
    za.x = -xa.z; za.y = 0.0f; za.z = xa.x;
    sub_GAME_7F0A1DA0((f32 *)&pos, (f32 *)&xa, (f32 *)&ya, (f32 *)&za, 0.0f, len * 100.0f, 0.0f, (o->y1 - o->y0) * 100.0f, -1.0f, 1.0f);
    sysLogPrintf(LOG_NOTE, "house: a guard breaks the window (opening %d) in room %d", opening, o->room);
}

s32 gevrHouseJoinedEntries(s32 room, s32 *pads, s32 capacity)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    const GevrHouseStanPlace *place = gevrHouseLevelPlace();
    s32 count = 0;
    if (!hp || !place || s_firstPad < 0) return 0;
    for (s32 idx = 0; idx < hp->count && idx < s_count && count < capacity; idx++) {
        const GevrHousePad *way = &hp->pads[idx];
        if (way->kind == GEVR_PAD_ENTRANCE && place->firstRoom + way->room == room
            && gevrHouseLevelDoorJoined(way->opening)) pads[count++] = s_firstPad + idx;
    }
    return count;
}

s32 gevrHouseWindowPad(s32 pad)
{
    s32 i;
    for (i = 0; i < s_windowCount; i++) if (s_windows[i].pad == pad) return 1;
    return 0;
}

void gevrHouseGuardCameIn(s32 pad)
{
    s32 i;
    for (i = 0; i < s_windowCount; i++) {
        if (s_windows[i].pad != pad) continue;
        if (!s_windows[i].broken) houseWindowBreak(s_windows[i].opening);
        s_windows[i].broken = 1;   /* broken for the run: the next come in quietly */
        return;
    }
}

/* ---- breaches (gevr_house_breach.h): the walls the guards blow their way through ---- */

static unsigned s_occBreachRevision;
/* the ticks each just-blown breach's blast still burns: its pad takes no guard till then (one
 * that came in on it died in the blast) */
static s16 s_blastTicks[GEVR_HOUSE_MAX_OPENINGS];
extern s_explosiontype g_ExplosionTypes[];

/* the see-through surfaces again, less the breaches blown open; the old list goes a few
 * ticks later */
/* The Diorama's figures' house is first used: a figure lands in it (gevr_house_figures.c). Its
 * surfaces for shots, sprays and blasts, and the bodies' walls (rdHouseUpdate), are made now. */
void gevrHouseFiguresUse(void)
{
    if (!gevrHouseLevelFigures() || !gevrHouseLevelUse()) return;
    sysLogPrintf(LOG_NOTE, "house: the figures' room is first used");
    houseBuildOccluders();
}

static void houseRebuildOccluders(void)
{
    s32 i, slot = 0;
    for (i = 0; i < 4; i++) if (!s_occOld[i].dl && !s_occOld[i].ray && !s_occOld[i].solidDl) { slot = i; break; }
    if (s_occOld[slot].dl || s_occOld[slot].ray || s_occOld[slot].solidDl) houseOccOldFree(&s_occOld[slot]);
    s_occOld[slot].mesh = s_occMesh;
    s_occOld[slot].wrap = s_occWrap;
    s_occOld[slot].dl = s_occDl;
    s_occOld[slot].vtx = s_occVtx;
    s_occOld[slot].ray = s_occRay;
    s_occOld[slot].solidVtx = s_solidVtx;
    s_occOld[slot].solidDl = s_solidDl;
    s_occOld[slot].ticks = 30;
    s_solidVtx = NULL;
    s_solidDl = s_solidCeil = NULL;
    s_occMesh = NULL;
    s_occWrap = NULL;
    s_occDl = NULL;
    s_occVtx = NULL;
    s_occRay = NULL;
    s_occTris = s_occShared = 0;
    houseBuildOccluders();
}

/* the entrance pad on an opening (house pad index), or -1 */
static s32 houseOpeningPad(s32 opening)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    s32 i;
    for (i = 0; hp && i < hp->count && i < s_count; i++)
        if (hp->pads[i].kind == GEVR_PAD_ENTRANCE && hp->pads[i].opening == opening) return i;
    return -1;
}

extern bool netIsHost(void);

/* a breach blown open: the blast outside the wall (the host's, which is sent to the others
 * as the world's blasts are), scorches either side of the hole */
static void houseBreachBlast(s32 opening)
{
    static const u8 scorch[4] = { 0x10, 0x10, 0x10, 0xe0 };
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const GevrHouseOpening *o;
    float mid[3], out[2], p[3], w[3];
    f32 n[3];
    s32 pad, side;
    if (!h || !pl || opening < 0 || opening >= h->openingCount) return;
    o = &h->openings[opening];
    gevrHouseOpeningFrame(h, opening, mid, out);
    pad = houseOpeningPad(opening);
    sysLogPrintf(LOG_NOTE, "house: breach (opening %d) blown open in room %d at %.2f %.2f", opening, o->room, mid[0], mid[2]);
    s_blastTicks[opening] = g_ExplosionTypes[EXPLOSION_MEDIUM2].duration;
    if (pad >= 0 && netIsHost()) {
        PadRecord *pr = &g_CurrentSetup.pads[s_firstPad + pad];
        coord3d pos;
        u8 rooms[2];
        p[0] = mid[0] + out[0] * 0.5f; p[1] = mid[1] + 1.0f; p[2] = mid[2] + out[1] * 0.5f;
        gevrHouseToWorld(pl, p, w);
        pos.x = w[0]; pos.y = w[1]; pos.z = w[2];
        rooms[0] = pr->stan ? (u8)pr->stan->room : 0;
        rooms[1] = 255;
        if (pr->stan) explosionCreate(NULL, &pos, pr->stan, EXPLOSION_MEDIUM2, 0, get_cur_playernum(), rooms, 0);
    }
    /* the scorch either side of the hole, on the room's face of the wall */
    n[0] = -out[0]; n[1] = 0.0f; n[2] = -out[1];
    for (side = -1; side <= 1; side += 2) {
        const float ex = o->x1 - o->x0, ez = o->z1 - o->z0, len = sqrtf(ex * ex + ez * ez);
        const float along = side * (0.5f * len + 0.25f);
        u8 rgba[4];
        p[0] = mid[0] + ex / len * along - out[0] * 0.01f;
        p[1] = mid[1] + 0.5f * (o->y1 - o->y0);
        p[2] = mid[2] + ez / len * along - out[1] * 0.01f;
        gevrHouseToWorld(pl, p, w);
        memcpy(rgba, scorch, sizeof(rgba));
        gevrHouseMarkAt(w, n, 45.0f, 0.55f * (o->y1 - o->y0) * 100.0f, GEVR_HOUSE_MARK_SCORCH, 0, rgba);
    }
}

extern u32 gevrHordeWaveNow(s32 *active);   /* gevr_horde.c: the wave, and whether it is being fought */

/* every tick: the wave's breaches blown open; the surfaces built again when one opens */
static void houseBreachTick(s32 ticks)
{
    const s32 count = gevrHouseLevelBreachCount();
    s32 i;
    for (i = 0; i < 4; i++)
        if ((s_occOld[i].dl || s_occOld[i].ray) && (s_occOld[i].ticks -= ticks) <= 0) houseOccOldFree(&s_occOld[i]);
    for (i = 0; i < count; i++) {
        const s32 opening = gevrHouseLevelBreachOpening(i);
        if (opening >= 0 && s_blastTicks[opening] > 0) s_blastTicks[opening] = (s16)(s_blastTicks[opening] > ticks ? s_blastTicks[opening] - ticks : 0);
    }
    if (count > 0 && (gevrHouseRoundLive() || getenv("GEVR_HOUSE_BREACHES"))) {
        s32 active = 0;
        const u32 wave = gevrHordeWaveNow(&active);
        /* GEVR_HOUSE_BREACHES=<n> (PC tests, outside Horde): the first n blown open once Bond
         * is in play */
        const s32 want = !gevrHouseRoundLive() ? (g_CameraMode == CAMERAMODE_FP ? atoi(getenv("GEVR_HOUSE_BREACHES")) : 0)
                       : active ? gevrHouseBreachesForWave(wave, count) : gevrHouseLevelBreachesOpen();
        if (want > gevrHouseLevelBreachesOpen()) {
            /* one a tick, each with its blast */
            const s32 opened = gevrHouseLevelBreachOpenTo(gevrHouseLevelBreachesOpen() + 1);
            if (opened >= 0) houseBreachBlast(opened);
        }
    }
    if (s_occBreachRevision != gevrHouseLevelBreachRevision()) {
        const s32 had = s_occDl != NULL || s_occRay != NULL;
        s_occBreachRevision = gevrHouseLevelBreachRevision();
        if (had) houseRebuildOccluders();
    }
}

s32 gevrHouseSpawnPadShut(s32 pad)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    const s32 i = pad - s_firstPad;
    if (!hp || s_firstPad < 0 || i < 0 || i >= s_count || i >= hp->count) return 0;
    return hp->pads[i].opening >= 0 && (gevrHouseLevelOpeningClosed(hp->pads[i].opening)
                                        || (hp->pads[i].opening < GEVR_HOUSE_MAX_OPENINGS && s_blastTicks[hp->pads[i].opening] > 0));
}

/* one of the furniture's stand-in boxes (houseSetupFurniture) */
s32 gevrHouseFurnitureProp(PropRecord *prop)
{
    const u8 *obj;
    if (!s_furniture || prop->type != PROP_TYPE_OBJ) return 0;
    obj = (const u8 *)prop->obj;
    return obj >= s_furniture && obj < s_furniture + (size_t)s_furnitureCount * sizeof(ObjectRecord);
}

s32 gevrHouseHidesProp(PropRecord *prop)
{
    return vr_mr_house_holes() && gevrHouseFurnitureProp(prop);
}

/* ---- step 10 part 3: the house in the level (gevr_house_cut.h) ---- */

extern void getTileMidPoint(StandTile *tile, coord3d *out);   /* stan.c */
#define HOUSE_JOIN_NEAR 2500.0f    /* world cm: a level waypoint a joined door's pad links to, at most this far (Facility's
                                    * nearest in front of the door, 14-16 m: those nearer are behind the house) */
#define HOUSE_JOIN_LINKS 2         /* the nearest that many */
#define HOUSE_ADJ_MAX 32

/* a level waypoint's way to another crosses the house's cells (its straight line, every half
 * metre): the house stands across it */
static s32 houseCrossesCut(const PadRecord *a, const PadRecord *b)
{
    const f32 dx = b->pos.x - a->pos.x, dy = b->pos.y - a->pos.y, dz = b->pos.z - a->pos.z;
    const s32 steps = (s32)(sqrtf(dx * dx + dz * dz) / 50.0f) + 1;
    s32 s;
    for (s = 0; s <= steps; s++) {
        const f32 t = (f32)s / (f32)steps;
        if (gevrHouseLevelCutInside(a->pos.x + dx * t, a->pos.y + dy * t, a->pos.z + dz * t)) return 1;
    }
    return 0;
}

static void houseAdj(s32 *adj, s32 *deg, s32 from, s32 to)
{
    s32 k;
    if (from == to) return;
    for (k = 0; k < deg[from]; k++) if (adj[from * HOUSE_ADJ_MAX + k] == to) return;
    if (deg[from] < HOUSE_ADJ_MAX) adj[from * HOUSE_ADJ_MAX + deg[from]++] = to;
}

#define HOUSE_JOIN_TILES 2048      /* the tiles a joined door's way to the level's paths searches */
#define HOUSE_JOIN_CHAIN 8         /* the pads on that way at most */
#define HOUSE_JOIN_CHAIN_PADS 64   /* and for all the doors */
extern f32 inv_level_scale;        /* stan.c: world cm a stan unit */

/* the tile across tile a's edge k, or NULL (as stan.c's stanFillSearch reads a link) */
static StandTile *houseTileAcross(StandTile *a, s32 k)
{
    const u16 link = a->points[k].link;
    return (link >> 4) ? (StandTile *)((u8 *)standTileStart + ((u32)link << 3)) : NULL;
}

/*
 * A joined door whose pad walks straight to no level waypoint (Archives, 2026-12-09: its
 * nearest were round corners): GoldenEye's tiles searched from the pad, out by the stub's far
 * edge and never back into the house, for the nearest tile a level waypoint's pad stands on, and
 * the way there pulled straight with the game's own walk: a pad and waypoint at each bend (after
 * the station pads, *padCount and *wayCount on), linked in a chain from the door's waypoint to
 * that one. With `part`, only a waypoint w with part[w] == wantPart is a goal (the far side of a
 * level path the house cut, houseRejoinLevel). The level waypoint reached, or -1 (nothing changed).
 */
static s32 houseJoinChain(PadRecord *pads, waypoint *ways, const u8 *gone, s32 *adj, s32 *deg, s32 oldWays,
                          s32 *wayCount, s32 *padCount, s32 entryWay, s32 room0, s32 room1, const s32 *part, s32 wantPart)
{
    PadRecord *entry = &pads[ways[entryWay].padID];
    StandTile **tiles = (StandTile **)malloc(sizeof(StandTile *) * HOUSE_JOIN_TILES);
    s32 *parent = (s32 *)malloc(sizeof(s32) * HOUSE_JOIN_TILES);
    s32 *path = (s32 *)malloc(sizeof(s32) * HOUSE_JOIN_TILES);
    /* a point in each tile of the way and the goal's pad after them: a way of all
     * HOUSE_JOIN_TILES tiles has one more (review 2026-12-10) */
    coord3d *pt = (coord3d *)malloc(sizeof(coord3d) * (HOUSE_JOIN_TILES + 1));
    StandTile **ptTile = (StandTile **)malloc(sizeof(StandTile *) * (HOUSE_JOIN_TILES + 1));
    s32 keep[HOUSE_JOIN_CHAIN + 1];
    s32 count = 1, head = 0, goal = -1, goalWay = -1, steps = 0, kept = 0, cur, prev = -1, k, w, j;
    f32 best = 1e30f;
    if (!tiles || !parent || !path || !pt || !ptTile || !entry->stan) goto out;
    tiles[0] = entry->stan;
    parent[0] = -1;
    while (head < count && goal < 0) {
        StandTile *a = tiles[head];
        const s32 pc = (a->tail.half >> 12) & 0xF;
        for (k = 0; k < pc; k++) {
            StandTile *b = houseTileAcross(a, k);
            s32 seen = 0;
            if (!b || (b->room >= room0 && b->room <= room1) || count >= HOUSE_JOIN_TILES) continue;
            for (j = 0; j < count && !seen; j++) seen = tiles[j] == b;
            if (seen) continue;
            tiles[count] = b;
            parent[count] = head;
            for (w = 0; w < oldWays; w++) {
                const PadRecord *wp = &pads[ways[w].padID];
                const f32 dx = wp->pos.x - entry->pos.x, dz = wp->pos.z - entry->pos.z;
                if (gone[w] || wp->stan != b || dx * dx + dz * dz >= best || (part && part[w] != wantPart)) continue;
                best = dx * dx + dz * dz;
                goal = count;
                goalWay = w;
            }
            count++;
        }
        head++;
    }
    if (goal < 0) goto out;
    /* the tiles from the door's to the goal's, and a point in each: the door's pad, then just
     * inside each tile past the middle of the edge into it, then the waypoint's pad */
    for (j = goal; j >= 0; j = parent[j]) path[steps++] = j;
    for (j = 0; j < steps / 2; j++) { const s32 t = path[j]; path[j] = path[steps - 1 - j]; path[steps - 1 - j] = t; }
    pt[0] = entry->pos;
    ptTile[0] = tiles[0];
    for (j = 1; j < steps; j++) {
        StandTile *a = tiles[path[j - 1]], *b = tiles[path[j]];
        const s32 pc = (a->tail.half >> 12) & 0xF;
        coord3d mid;
        getTileMidPoint(b, &mid);
        for (k = 0; k < pc && houseTileAcross(a, k) != b; k++) {}
        if (k == pc) goto out;
        {
            const StandTilePoint *p0 = &a->points[k], *p1 = &a->points[(k + 1) % pc];
            const f32 ex = 0.5f * ((f32)p0->x + (f32)p1->x) * inv_level_scale;
            const f32 ez = 0.5f * ((f32)p0->z + (f32)p1->z) * inv_level_scale;
            pt[j].x = ex + 0.05f * (mid.x - ex);
            pt[j].z = ez + 0.05f * (mid.z - ez);
            pt[j].y = stanGetPositionYValue(b, pt[j].x, pt[j].z);
            ptTile[j] = b;
        }
    }
    pt[steps] = pads[ways[goalWay].padID].pos;
    ptTile[steps] = tiles[goal];
    /* pulled straight: from each kept point, the farthest the game's walk reaches */
    for (cur = 0; cur < steps;) {
        s32 next = cur + 1;
        for (j = steps; j > cur + 1; j--) {
            StandTile *t = ptTile[cur];
            if (walkTilesBetweenPoints_NoCallback(&t, pt[cur].x, pt[cur].z, pt[j].x, pt[j].z) && t == ptTile[j]) { next = j; break; }
        }
        if (next < steps) {
            if (kept >= HOUSE_JOIN_CHAIN) goto out;
            keep[kept++] = next;
        }
        cur = next;
    }
    /* the chain: the door's waypoint, a pad and waypoint at each bend, the level's waypoint */
    prev = entryWay;
    for (j = 0; j < kept; j++) {
        PadRecord *pad = &pads[*padCount];
        waypoint *way = &ways[*wayCount];
        memset(pad, 0, sizeof(*pad));
        pad->pos = pt[keep[j]];
        pad->up.y = 1.0f;
        pad->look.z = 1.0f;
        pad->plink = "house way";
        pad->stan = ptTile[keep[j]];
        way->padID = *padCount;
        way->groupNum = ways[entryWay].groupNum;
        way->neighbours = NULL;
        way->dist = 0;
        houseAdj(adj, deg, prev, *wayCount);
        houseAdj(adj, deg, *wayCount, prev);
        prev = *wayCount;
        (*padCount)++;
        (*wayCount)++;
    }
    houseAdj(adj, deg, prev, goalWay);
    houseAdj(adj, deg, goalWay, prev);
    sysLogPrintf(LOG_NOTE, "house:   by %d tiles from waypoint %d to level waypoint %d (pad %d, room %d), %d pads on the way", steps,
                 entryWay, goalWay, ways[goalWay].padID, tiles[goal]->room, kept);
out:
    free(tiles); free(parent); free(path); free(pt); free(ptTile);
    return prev >= 0 ? goalWay : -1;
}

#define HOUSE_CUT_PAIRS 64   /* the level ways across the house it can join round it */

/* each waypoint's part of the paths (the waypoints its links reach), by the lowest waypoint in
 * it; gone ones -1. malloc'd, or NULL. */
static s32 *housePathParts(const waypoint *ways, const s32 *adj, const s32 *deg, const u8 *gone, s32 wayCount)
{
    s32 *part = (s32 *)malloc(sizeof(s32) * (size_t)wayCount);
    s32 *queue = (s32 *)malloc(sizeof(s32) * (size_t)wayCount);
    s32 w, k;
    (void)ways;
    if (!part || !queue) { free(part); free(queue); return NULL; }
    for (w = 0; w < wayCount; w++) part[w] = -1;
    for (w = 0; w < wayCount; w++) {
        s32 head = 0, tail = 0;
        if (gone[w] || part[w] >= 0) continue;
        part[w] = w;
        queue[tail++] = w;
        while (head < tail) {
            const s32 at = queue[head++];
            for (k = 0; k < deg[at]; k++) {
                const s32 to = adj[at * HOUSE_ADJ_MAX + k];
                if (!gone[to] && part[to] < 0) { part[to] = w; queue[tail++] = to; }
            }
        }
    }
    free(queue);
    return part;
}

/*
 * The house stands in the level: what of the level stood under it is gone, and the level's
 * guards walk in by its doors (owner, 2026-12-08: "they spawn in the level and then come
 * through from the level").
 *  - A level pad under the house goes: its waypoint leaves the paths (its pad: `gonePad`, which
 *    stands on no tile, so no tile finds it as its nearest).
 *  - A pad named for a cut tile finds that tile's first piece: it is put on the piece it
 *    stands on.
 *  - A level way whose straight line crosses the house goes (a guard would walk into its wall).
 *    If that leaves the level's paths in two, a way of pads round the house joins them again.
 *  - Each door that joins the level: its entrance pad (on the stub, between the door and the
 *    level) links both ways to the nearest level waypoints its tiles walk straight to.
 *  - A hall (waypoint group) the house splits: each part a hall of its own after the others
 *    (`groups` has room for oldWays more). GoldenEye's own path check (init_path_table_links)
 *    wants a hall's waypoints joined to each other, and loops for ever otherwise: Facility
 *    hung loading with the house in it (2026-12-09).
 * The groups are made again from the waypoints' links. The new group count.
 */
static s32 houseJoinLevel(PadRecord *pads, waypoint *ways, waygroup *groups, s32 oldPads, s32 oldWays,
                          s32 oldGroups, s32 n, s32 gonePad)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const s32 wayCap = oldWays + n + HOUSE_JOIN_CHAIN_PADS;
    s32 wayCount = oldWays + n, padCount = gonePad, chains = 0;
    s32 groupCount = oldGroups + n, halls = 0;
    u8 *gonePads = (u8 *)calloc((size_t)(oldPads > 0 ? oldPads : 1), 1);
    u8 *gone = (u8 *)calloc((size_t)wayCap, 1);
    s32 *adj = (s32 *)malloc(sizeof(s32) * HOUSE_ADJ_MAX * (size_t)wayCap);
    s32 *deg = (s32 *)calloc((size_t)wayCap, sizeof(s32));
    s32 *lists, *glists, *gdeg, *gmem;
    s32 i, k, w, g, at, padsGone = 0, padsMoved = 0, waysGone = 0, cutWays = 0, joins = 0, total;
    s32 cutA[HOUSE_CUT_PAIRS], cutB[HOUSE_CUT_PAIRS], cutCount = 0, rejoined = 0, apart = 0;
    if (!gonePads || !gone || !adj || !deg || !hp || !pl) goto done;

    /* the level's pads: under the house gone, on a cut tile put on their piece */
    for (i = 0; i < oldPads; i++) {
        PadRecord *pad = &pads[i];
        if (!pad->stan) continue;
        if (gevrHouseLevelCutInside(pad->pos.x, pad->pos.y, pad->pos.z)) { gonePads[i] = 1; padsGone++; continue; }
        if (gevrHouseLevelTileWasCut(pad->stan)) {
            StandTile *t = pad->stan;
            coord3d mid, up = pad->pos;
            getTileMidPoint(pad->stan, &mid);
            if (walkTilesBetweenPoints_NoCallback(&t, mid.x, mid.z, pad->pos.x, pad->pos.z) && t) {
                if (t != pad->stan) padsMoved++;
                pad->stan = t;
            } else {
                f32 y;
                up.y += 30.0f;
                t = stanFindTileBelowPos(&up, NULL, &y);
                if (t && t->room == pad->stan->room) { pad->stan = t; padsMoved++; }
            }
        }
    }
    for (w = 0; w < oldWays; w++)
        if (ways[w].padID >= 0 && ways[w].padID < oldPads && gonePads[ways[w].padID]) { gone[w] = 1; waysGone++; }

    /* the paths as they were, less the gone and those across the house */
    for (w = 0; w < wayCount; w++) {
        if (gone[w] || !ways[w].neighbours) continue;
        for (k = 0; ways[w].neighbours[k] >= 0; k++) {
            const s32 to = ways[w].neighbours[k];
            if (to < 0 || to >= wayCount || gone[to]) continue;
            if (w < oldWays && to < oldWays && houseCrossesCut(&pads[ways[w].padID], &pads[ways[to].padID])) {
                if (w < to && cutCount < HOUSE_CUT_PAIRS) { cutA[cutCount] = w; cutB[cutCount++] = to; }
                cutWays++;
                continue;
            }
            houseAdj(adj, deg, w, to);
        }
    }

    /* each joined door's entrance pad to the level's nearest waypoints it walks straight to */
    for (i = 0; i < hp->count && i < n; i++) {
        const GevrHousePad *h = &hp->pads[i];
        PadRecord *entry = &pads[oldPads + i];
        s32 best[HOUSE_JOIN_LINKS], m, got = 0;
        f32 bestD[HOUSE_JOIN_LINKS];
        if (h->kind != GEVR_PAD_ENTRANCE || !gevrHouseLevelDoorJoined(h->opening) || !entry->stan) continue;
        for (m = 0; m < HOUSE_JOIN_LINKS; m++) { best[m] = -1; bestD[m] = 1e30f; }
        for (w = 0; w < oldWays; w++) {
            PadRecord *to = &pads[ways[w].padID];
            StandTile *t = entry->stan;
            const f32 dx = to->pos.x - entry->pos.x, dy = to->pos.y - entry->pos.y, dz = to->pos.z - entry->pos.z;
            const f32 d = dx * dx + dz * dz;
            if (gone[w] || !to->stan || d > HOUSE_JOIN_NEAR * HOUSE_JOIN_NEAR || dy * dy > 250.0f * 250.0f || d >= bestD[HOUSE_JOIN_LINKS - 1]) continue;
            if (!walkTilesBetweenPoints_NoCallback(&t, entry->pos.x, entry->pos.z, to->pos.x, to->pos.z) || t != to->stan) continue;
            for (m = HOUSE_JOIN_LINKS - 1; m > 0 && bestD[m - 1] > d; m--) { best[m] = best[m - 1]; bestD[m] = bestD[m - 1]; }
            best[m] = w;
            bestD[m] = d;
        }
        for (m = 0; m < HOUSE_JOIN_LINKS; m++) {
            if (best[m] < 0) continue;
            houseAdj(adj, deg, oldWays + i, best[m]);
            houseAdj(adj, deg, best[m], oldWays + i);
            got++;
        }
        joins += got;
        if (!got && padCount + HOUSE_JOIN_CHAIN <= gonePad + HOUSE_JOIN_CHAIN_PADS
            && houseJoinChain(pads, ways, gone, adj, deg, oldWays, &wayCount, &padCount, oldWays + i, pl->firstRoom,
                              pl->firstRoom + pl->rooms - 1, NULL, 0) >= 0) {
            got = 1;
            joins++;
            chains++;
        }
        if (!got) {
            /* why not: the nearest three level waypoints at its height, where a walk to each ends */
            s32 near[3] = { -1, -1, -1 }, q;
            f32 nearD[3] = { 1e30f, 1e30f, 1e30f };
            for (w = 0; w < oldWays; w++) {
                const PadRecord *to = &pads[ways[w].padID];
                const f32 dx = to->pos.x - entry->pos.x, dy = to->pos.y - entry->pos.y, dz = to->pos.z - entry->pos.z;
                const f32 d = dx * dx + dz * dz;
                if (gone[w] || !to->stan || dy * dy > 250.0f * 250.0f || d >= nearD[2]) continue;
                for (q = 2; q > 0 && nearD[q - 1] > d; q--) { near[q] = near[q - 1]; nearD[q] = nearD[q - 1]; }
                near[q] = w;
                nearD[q] = d;
            }
            for (q = 0; q < 3 && near[q] >= 0; q++) {
                const PadRecord *to = &pads[ways[near[q]].padID];
                StandTile *t = entry->stan;
                const s32 ok = walkTilesBetweenPoints_NoCallback(&t, entry->pos.x, entry->pos.z, to->pos.x, to->pos.z);
                sysLogPrintf(LOG_NOTE, "house:   level waypoint %d (pad %d, room %d) %.1f m off: the walk %s in room %d", near[q],
                             ways[near[q]].padID, to->stan->room, sqrtf(nearD[q]) / 100.0f, ok ? "gets there, ends" : "stops",
                             t ? t->room : -1);
            }
        }
        sysLogPrintf(LOG_NOTE, "house: door %d out's pad %d joins %d level waypoints%s", h->opening, oldPads + i, got,
                     got ? "" : "; guards come in on it");
    }

    /* a level path the house cut that left the level's paths in two: a way of pads round the
     * house, over the level's tiles, from one end to the far part (Facility, 2026-12-09: eight of
     * its waypoints were left an island, reached only through a door into a room that led
     * nowhere else) */
    for (i = 0; i < cutCount; i++) {
        s32 *part = housePathParts(ways, adj, deg, gone, wayCount);
        s32 got = -1;
        if (!part) break;
        if (part[cutA[i]] != part[cutB[i]] && padCount + HOUSE_JOIN_CHAIN <= gonePad + HOUSE_JOIN_CHAIN_PADS) {
            got = houseJoinChain(pads, ways, gone, adj, deg, oldWays, &wayCount, &padCount, cutA[i], pl->firstRoom,
                                 pl->firstRoom + pl->rooms - 1, part, part[cutB[i]]);
            if (got < 0 && padCount + HOUSE_JOIN_CHAIN <= gonePad + HOUSE_JOIN_CHAIN_PADS)
                got = houseJoinChain(pads, ways, gone, adj, deg, oldWays, &wayCount, &padCount, cutB[i], pl->firstRoom,
                                     pl->firstRoom + pl->rooms - 1, part, part[cutA[i]]);
            if (got >= 0) rejoined++;
            else {
                apart++;
                sysLogPrintf(LOG_NOTE, "house:   the cut level way %d-%d leaves the paths in two; no way round the house", cutA[i], cutB[i]);
            }
        }
        free(part);
    }

    ways[wayCount].padID = -1;   /* the chains' waypoints in, the list's end after them */

    /* a hall split by the house: its parts after the first new halls (in waypoint order, the
     * same on every machine) */
    {
        s32 *queue = (s32 *)malloc(sizeof(s32) * (size_t)wayCount);
        u8 *seen = (u8 *)calloc((size_t)wayCount, 1), *claimed = (u8 *)calloc((size_t)(groupCount + oldWays), 1);
        if (!queue || !seen || !claimed) { free(queue); free(seen); free(claimed); goto done; }
        for (w = 0; w < wayCount; w++) {
            const s32 hall = ways[w].groupNum;
            s32 head = 0, tail = 0, into;
            if (gone[w] || seen[w] || hall < 0 || hall >= groupCount) continue;
            into = claimed[hall] ? groupCount++ : hall;
            if (into != hall) halls++;
            claimed[hall] = 1;
            seen[w] = 1;
            queue[tail++] = w;
            while (head < tail) {
                const s32 at = queue[head++];
                ways[at].groupNum = into;
                for (k = 0; k < deg[at]; k++) {
                    const s32 to = adj[at * HOUSE_ADJ_MAX + k];
                    if (!seen[to] && !gone[to] && ways[to].groupNum == hall) { seen[to] = 1; queue[tail++] = to; }
                }
            }
        }
        free(queue); free(seen); free(claimed);
    }

    /* the waypoints' lists made again */
    for (w = 0, total = 0; w < wayCount; w++) total += deg[w] + 1;
    lists = (s32 *)houseAlloc(sizeof(s32) * (size_t)total);
    for (w = 0, at = 0; w < wayCount; w++) {
        ways[w].neighbours = &lists[at];
        for (k = 0; k < deg[w]; k++) lists[at++] = adj[w * HOUSE_ADJ_MAX + k];
        lists[at++] = -1;
        if (gone[w]) ways[w].padID = padCount;   /* the pads' end: no tile */
    }
    /* and the groups': their waypoints (less the gone) and the groups those link to */
    gdeg = (s32 *)calloc((size_t)groupCount, sizeof(s32));
    gmem = (s32 *)calloc((size_t)groupCount, sizeof(s32));
    if (!gdeg || !gmem) { free(gdeg); free(gmem); goto done; }
    for (w = 0; w < wayCount; w++)
        if (!gone[w] && ways[w].groupNum >= 0 && ways[w].groupNum < groupCount) gmem[ways[w].groupNum]++;
    for (w = 0, total = 0; w < wayCount; w++) total += deg[w];
    glists = (s32 *)houseAlloc(sizeof(s32) * (size_t)(total + wayCount + 2 * groupCount));
    for (g = 0, at = 0; g < groupCount; g++) {
        s32 start;
        groups[g].waypoints = &glists[at];
        for (w = 0; w < wayCount; w++) if (!gone[w] && ways[w].groupNum == g) glists[at++] = w;
        glists[at++] = -1;
        groups[g].neighbours = &glists[at];
        start = at;
        for (w = 0; w < wayCount; w++) {
            if (gone[w] || ways[w].groupNum != g) continue;
            for (k = 0; k < deg[w]; k++) {
                const s32 og = ways[adj[w * HOUSE_ADJ_MAX + k]].groupNum;
                s32 q, dup = 0;
                if (og == g || og < 0 || og >= groupCount) continue;
                for (q = start; q < at; q++) dup |= glists[q] == og;
                if (!dup) glists[at++] = og;
            }
        }
        glists[at++] = -1;
        gdeg[g] = at - start - 1;
    }
    free(gdeg);
    free(gmem);
    groups[groupCount].neighbours = NULL;
    groups[groupCount].waypoints = NULL;
    sysLogPrintf(LOG_NOTE, "house: in the level: %d level pads under it gone (%d waypoints), %d put on their cut tile's piece, %d level ways across it cut (%d joined round it, %d not), %d links from its doors, %d halls split off, %d doors by a way of pads",
                 padsGone, waysGone, padsMoved, cutWays, rejoined, apart, joins, halls, chains);
done:
    free(gonePads); free(gone); free(adj); free(deg);
    return groupCount;
}

extern bool netIsActive(void);

void gevrHouseOwnSetup(s32 on)
{
    if (!s_own || on == s_ownOn) return;
    if (on) s_levelSetup = g_CurrentSetup;
    g_CurrentSetup = on ? s_ownSetup : s_levelSetup;
    s_ownOn = on;
}

void gevrHouseOwnFurniture(s32 stage)
{
    extern void domakedefaultobj(s32 stage, ObjectRecord *obj, s32 cmdindex);
    s32 i;
    if (!s_own || !s_furniture) return;
    gevrHouseOwnSetup(1);
    for (i = 0; i < s_furnitureCount; i++) domakedefaultobj(stage, (ObjectRecord *)s_furniture + i, 0);
    gevrHouseOwnSetup(0);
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
    s_furniture = NULL;
    s_furnitureCount = 0;
    houseFreeOccluders();
    for (n = 0; n < 4; n++) houseOccOldFree(&s_occOld[n]);
    gevrHouseDecalsClear(&s_decals);   /* a run's marks last until the level loads again */
    s_own = s_ownOn = 0;
    if (!hp || !pl || hp->count <= 0) return;
    s_own = netIsActive() && gevrHouseLevelFigures();
    s_levelSetup = g_CurrentSetup;
    n = hp->count;
    if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[oldPads].plink) oldPads++;
    if (g_CurrentSetup.pathwaypoints) while (g_CurrentSetup.pathwaypoints[oldWays].padID >= 0) oldWays++;
    if (g_CurrentSetup.waypointgroups) while (g_CurrentSetup.waypointgroups[oldGroups].neighbours) oldGroups++;
    /* pads from 10000 are the engine's bound-pad encoding */
    if (oldPads + n + GEVR_HOUSE_STATION_PADS + HOUSE_JOIN_CHAIN_PADS >= 9000) {
        sysLogPrintf(LOG_WARNING, "house: %d pads after the level's %d pass the pad ids; no house pads", n, oldPads);
        s_own = 0;
        return;
    }
    /* and after them, Horde's stations' (gevr_house_station.c places them) */
    /* in the level, room for the ways of pads from its doors to the level's paths (houseJoinChain) */
    pads = houseAlloc((size_t)(oldPads + n + GEVR_HOUSE_STATION_PADS + HOUSE_JOIN_CHAIN_PADS + 1) * sizeof(*pads));
    ways = houseAlloc((size_t)(oldWays + n + HOUSE_JOIN_CHAIN_PADS + 1) * sizeof(*ways));
    /* with room for the halls the house splits in the level (houseJoinLevel) */
    groups = houseAlloc((size_t)(oldGroups + n + (gevrHouseLevelInLevel() ? oldWays : 0) + 1) * sizeof(*groups));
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
    for (i = 0; i < GEVR_HOUSE_STATION_PADS; i++) {
        PadRecord *pad = &pads[oldPads + n + i];
        *pad = pads[oldPads];   /* on the first house pad until placed */
        pad->plink = "house station";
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
    /* the house in the level (step 10 part 3): its doors on the level's paths */
    if (gevrHouseLevelInLevel())
        houseJoinLevel(pads, ways, groups, oldPads, oldWays, oldGroups, n, oldPads + n + GEVR_HOUSE_STATION_PADS);
    s_cutCleared = 0;
    houseSetupFurniture(pl);
    if (s_own) {
        s_ownSetup = g_CurrentSetup;
        g_CurrentSetup = s_levelSetup;
        sysLogPrintf(LOG_NOTE, "house: online, the figures' room keeps its pads and furniture to itself");
    }
    for (i = 0; i < gevrHouseLevelBreachCount(); i++)
        sysLogPrintf(LOG_NOTE, "house: breach %d on pad %d", i, s_firstPad + houseOpeningPad(gevrHouseLevelBreachOpening(i)));
    /* the Diorama's figures' house: when a figure first lands in it (gevrHouseFiguresUse), not at
     * every solo load where it sits unused (review R7) */
    if (gevrHouseLevelUsed()) houseBuildOccluders();
    s_occTested = s_occPassed = 0;
    s_occBreachRevision = gevrHouseLevelBreachRevision();
    memset(s_blastTicks, 0, sizeof(s_blastTicks));
    gevrHouseSliceSetup();
}

/* Bond is the head (bondview2.c): where the headset is, in the house's world cm. The
 * scan and the head are both in the play space, and the house went in unrotated
 * (gevrHouseToWorld), so this is the head's own spot; only in a Your House round. */
extern int netRoundHouse(void);
extern int vr_mr_head_play(float out[3]);
/* the headset in a VR house round, in house metres; the flat build's
 * virtual Diorama head does not count. The game's own stereo test (bondview2.c
 * gevrStereoFrame's want), less the frame being in the level: Horde picks its pads during
 * the load, while the lobby is still on the screen. */
static s32 houseHeadPlay(float head[3])
{
    extern int VrPlayMode;                  /* vr_settings: 1 = stereo gameplay */
    extern int gevrVrReady(void);           /* vr_openxr.cpp */
    extern int gevrLocalViewCount(void);
    float play[3];
    if (!(VrPlayMode != 0 && gevrVrReady() && gevrLocalViewCount() == 1
          && netRoundHouse() && vr_mr_head_play(play))) return 0;
    gevrHouseLevelFromPlay(play, head);   /* the same after a recentre */
    return 1;
}

/* ---- the stairs warning (gevr_house_drop.h): a glow where the real floor drops away ahead ---- */
#define HOUSE_DROP_RADIUS 1.2f   /* edges this near the feet show (metres) */
#define HOUSE_DROP_MAX    192
#define HOUSE_DROP_WIDE   0.03f  /* the glow's half width either side of the edge (metres) */
extern int VrHouseStairs;        /* vr_settings: Options > Mixed reality > Stairs warning */
static s32 s_dropShown = -1;     /* the edge count last logged */
static u32 s_dropFrame;

/* the head the warning looks from, in house metres: the headset's in a VR house round; on the PC
 * GEVR_HOUSE_DROP="x y z" (house metres) for the tests */
static s32 houseDropHead(float head[3])
{
    const char *e = getenv("GEVR_HOUSE_DROP");
    if (e) return sscanf(e, "%f %f %f", &head[0], &head[1], &head[2]) == 3;
    return VrHouseStairs && houseHeadPlay(head);
}

/* After the world, with the marks: each edge within reach a strip lying on the real floor's
 * edge, amber, brightest nearest the feet and breathing slowly so it is seen without staring */
static Gfx *houseDrawDrops(Gfx *gdl, const Mtxf *house)
{
    static float seg[6 * HOUSE_DROP_MAX], depth[HOUSE_DROP_MAX];
    const GevrHouseHeights *hf = gevrHouseLevelHeights();
    Mtxf mf = *house;
    Mtx *mv;
    Vtx *v;
    float head[3], feet, pulse;
    s32 n, i, j, k;
    if (!hf || !houseDropHead(head)) return gdl;
    feet = gevrHouseHeightsFeet(hf, head);
    if (isnan(feet)) return gdl;
    n = gevrHouseDropEdges(hf, gevrHouseLevelHouse(), head[0], feet, head[2], HOUSE_DROP_RADIUS, seg, depth, HOUSE_DROP_MAX);
    if ((n > 0) != (s_dropShown > 0)) {
        sysLogPrintf(LOG_NOTE, "house: stairs warning: %d edges within %.1f m of the feet (%.2f %.2f %.2f)",
                     n, HOUSE_DROP_RADIUS, head[0], feet, head[2]);
        s_dropShown = n;
    }
    if (n <= 0) return gdl;
    v = dynAllocateVertices(4 * n);
    mv = dynAllocateMatrix();
    if (!v || !mv) return gdl;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) mf.m[i][j] /= HOUSE_DECAL_FINE;
    guMtxF2L(mf.m, mv);
    s_dropFrame++;
    pulse = 0.7f + 0.3f * sinf((f32)s_dropFrame * 0.08f);
    for (i = 0; i < n; i++) {
        const float *a = &seg[6 * i];
        const float dx = a[3] - a[0], dz = a[5] - a[2], len = sqrtf(dx * dx + dz * dz);
        const float px = len > 1e-6f ? -dz / len * HOUSE_DROP_WIDE : 0.0f, pz = len > 1e-6f ? dx / len * HOUSE_DROP_WIDE : 0.0f;
        const float mx = 0.5f * (a[0] + a[3]) - head[0], mz = 0.5f * (a[2] + a[5]) - head[2];
        float near = 1.0f - sqrtf(mx * mx + mz * mz) / HOUSE_DROP_RADIUS;
        const float c[4][3] = { { a[0] - px, a[1] + 0.01f, a[2] - pz }, { a[0] + px, a[1] + 0.01f, a[2] + pz },
                                { a[3] + px, a[4] + 0.01f, a[5] + pz }, { a[3] - px, a[4] + 0.01f, a[5] - pz } };
        if (near < 0.0f) near = 0.0f;
        for (j = 0; j < 4; j++) {
            Vtx *q = &v[4 * i + j];
            memset(q, 0, sizeof(*q));
            for (k = 0; k < 3; k++) {
                const float at = c[j][k] * 100.0f * HOUSE_DECAL_FINE;
                q->v.ob[k] = (s16)(fabsf(at) < 32000.0f ? lroundf(at) : 0);
            }
            q->v.cn[0] = 255;
            q->v.cn[1] = 176;
            q->v.cn[2] = 32;
            q->v.cn[3] = (u8)(255.0f * pulse * (0.55f + 0.45f * near));
        }
    }
    gDPPipeSync(gdl++);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    for (i = 0; i < n; i++) {
        gSPVertex(gdl++, osVirtualToPhysical(&v[4 * i]), 4, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    }
    gDPPipeSync(gdl++);
    return gdl;
}

s32 gevrHouseHeadWorld(f32 out[3])
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    float head[3];
    if (!pl || !houseHeadPlay(head)) return 0;
    gevrHouseToWorld(pl, head, out);
    return 1;
}

#define HOUSE_WALK_IN_FAR 2500.0f     /* world cm: GEVR_HOUSE_WALK=in starts at most this far from its target */

s32 gevrHouseHordePads(s32 *floorPads, s32 maxFloor, s32 *spawnPads, s32 maxSpawn, s32 *spawnCount,
                       s32 *insidePads, s32 maxInside, s32 *insideCount)
{
    const GevrHousePads *hp = gevrHouseLevelPads();
    s32 i, floors = 0, spawns = 0, inside = 0, kind;
    *spawnCount = *insideCount = 0;
    if (!hp || s_count <= 0) return 0;
    /* the floor pads, most open first (gevr_house_pads.c orders them so) */
    for (i = 0; i < hp->count && floors < maxFloor; i++)
        if (hp->pads[i].kind == GEVR_PAD_FLOOR) floorPads[floors++] = s_firstPad + i;
    /* guards come in from outside the scan: the doors out of it; a house with none
     * (every door inside) has its doorways between rooms, out of sight as Horde picks */
    for (kind = GEVR_PAD_ENTRANCE; kind >= GEVR_PAD_DOOR && !spawns; kind--)
        for (i = 0; i < hp->count && spawns < maxSpawn; i++)
            if (hp->pads[i].kind == kind) spawnPads[spawns++] = s_firstPad + i;
    /* and the windows (step 5): the floor pad just inside each one a guard can climb in by;
     * the glass breaks when one does (gevrHouseGuardCameIn) */
    s_windowCount = 0;
    {
        const GevrHouse *h = gevrHouseLevelHouse();
        s32 o;
        for (o = 0; h && o < h->openingCount && spawns < maxSpawn && s_windowCount < HOUSE_WINDOWS_MAX; o++) {
            float mid[3], out[2], in[2], bestD = 1.5f * 1.5f;
            s32 best = -1;
            if (!gevrHouseWindowEntrance(h, o)) continue;
            gevrHouseOpeningFrame(h, o, mid, out);
            in[0] = mid[0] - out[0] * 0.7f;
            in[1] = mid[2] - out[1] * 0.7f;
            for (i = 0; i < hp->count && i < s_count; i++) {
                const GevrHousePad *p = &hp->pads[i];
                const float dx = p->x - in[0], dz = p->z - in[1];
                if (p->kind != GEVR_PAD_FLOOR || fabsf(p->y - mid[1]) > 0.5f || dx * dx + dz * dz >= bestD) continue;
                bestD = dx * dx + dz * dz;
                best = i;
            }
            if (best < 0) continue;
            s_windows[s_windowCount].pad = s_firstPad + best;
            s_windows[s_windowCount].opening = o;
            s_windows[s_windowCount].broken = 0;
            s_windowCount++;
            spawnPads[spawns++] = s_firstPad + best;
            sysLogPrintf(LOG_NOTE, "house: window (opening %d) in room %d: guards climb in at pad %d", o, h->openings[o].room, s_firstPad + best);
        }
    }
    /* the start (the first floor pad): in the part of the house the most ways in reach (not
     * a room cut off upstairs with one), the pad there farthest from every way in, so the
     * guards walk in rather than crowd a door beside Bond; in VR he is where the player stands */
    if (floors > 1 && spawns > 0) {
        s32 best = 0, f, s, bestPart = -1, bestWays = -1;
        float bestNear = -1.0f;
        s32 *part = (s32 *)malloc(sizeof(s32) * (size_t)hp->count);
        s32 *queue = (s32 *)malloc(sizeof(s32) * (size_t)hp->count);
        if (part && queue) {
            s32 parts = 0, i2, head, tail;
            for (i2 = 0; i2 < hp->count; i2++) part[i2] = -1;
            for (i2 = 0; i2 < hp->count; i2++) {
                if (part[i2] >= 0) continue;
                head = tail = 0;
                queue[tail++] = i2;
                part[i2] = parts;
                while (head < tail) {
                    const GevrHousePad *at = &hp->pads[queue[head++]];
                    s32 l;
                    for (l = 0; l < at->count; l++) {
                        const s32 to = hp->links[at->first + l];
                        if (to >= 0 && to < hp->count && part[to] < 0) { part[to] = parts; queue[tail++] = to; }
                    }
                }
                parts++;
            }
            for (i2 = 0; i2 < parts; i2++) {
                s32 ways = 0;
                for (s = 0; s < spawns; s++) ways += part[spawnPads[s] - s_firstPad] == i2;
                if (ways > bestWays) { bestWays = ways; bestPart = i2; }
            }
        }
        for (f = 0; f < floors; f++) {
            const GevrHousePad *a = &hp->pads[floorPads[f] - s_firstPad];
            float nearest = 1e30f;
            if (bestPart >= 0 && part[floorPads[f] - s_firstPad] != bestPart) continue;
            for (s = 0; s < spawns; s++) {
                const GevrHousePad *b = &hp->pads[spawnPads[s] - s_firstPad];
                float dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
                float d = dx * dx + dy * dy + dz * dz;
                if (d < nearest) nearest = d;
            }
            if (nearest > bestNear) { bestNear = nearest; best = f; }
        }
        free(part);
        free(queue);
        s = floorPads[0]; floorPads[0] = floorPads[best]; floorPads[best] = s;
    }
    /* in VR Bond is where the player stands (bondview2.c gevrHouseHeadSeat): the start is
     * the floor pad under the headset, so Horde's reachable pads count from his real room */
    {
        extern int gevrHouseLevelNetStart(void);
        const s32 host = gevrHouseLevelNetStart();
        const char *room = getenv("GEVR_HOUSE_START_ROOM");   /* PC tests: a headset's pick */
        float head[3];
        s32 f, s;
        /* a joiner: the host's start (its headset's), never its own pick (gevr_horde.c
         * hordeHostStart takes one that comes after this load) */
        for (f = 0; host >= 0 && f < floors && floorPads[f] != s_firstPad + host; f++) {}
        if (host >= 0 && f < floors) {
            s = floorPads[0]; floorPads[0] = floorPads[f]; floorPads[f] = s;
            sysLogPrintf(LOG_NOTE, "house: the host's start is in house room %d; Horde counts from there",
                         hp->pads[floorPads[0] - s_firstPad].room);
        }
        else if (room && floors > 1) {
            for (f = 0; f < floors && hp->pads[floorPads[f] - s_firstPad].room != atoi(room); f++) {}
            if (f < floors) {
                s = floorPads[0]; floorPads[0] = floorPads[f]; floorPads[f] = s;
                sysLogPrintf(LOG_NOTE, "house: GEVR_HOUSE_START_ROOM: the start is in house room %d", atoi(room));
            }
        }
        else if (floors > 1 && houseHeadPlay(head)) {
            s32 best = 0;
            float bestD = 1e30f;
            for (f = 0; f < floors; f++) {
                const GevrHousePad *a = &hp->pads[floorPads[f] - s_firstPad];
                /* the floor below the head, not one upstairs from it: height counts 4x */
                float dx = a->x - head[0], dy = 4.0f * (head[1] - 1.0f - a->y), dz = a->z - head[2];
                float d = dx * dx + dy * dy + dz * dz;
                if (d < bestD) { bestD = d; best = f; }
            }
            s = floorPads[0]; floorPads[0] = floorPads[best]; floorPads[best] = s;
            sysLogPrintf(LOG_NOTE, "house: the headset stands in house room %d; Horde counts from there",
                         hp->pads[floorPads[0] - s_firstPad].room);
        }
    }
    if (floors > 0)
        sysLogPrintf(LOG_NOTE, "house: Horde's start, pad %d, is in house room %d", floorPads[0],
                     hp->pads[floorPads[0] - s_firstPad].room);
    /* just inside the ways in: the floor pads they link to, each once (in the level, not a door
     * that joins it: its guards walk in from the level) */
    for (i = 0; i < spawns; i++) {
        const GevrHousePad *way = &hp->pads[spawnPads[i] - s_firstPad];
        s32 l, k, to, dup;
        if (way->kind == GEVR_PAD_ENTRANCE && gevrHouseLevelDoorJoined(way->opening)) continue;
        for (l = 0; l < way->count && inside < maxInside; l++) {
            to = hp->links[way->first + l];
            if (to < 0 || to >= hp->count || hp->pads[to].kind != GEVR_PAD_FLOOR) continue;
            for (k = 0, dup = 0; k < inside; k++) dup |= insidePads[k] == s_firstPad + to;
            if (!dup) insidePads[inside++] = s_firstPad + to;
        }
    }
    /* each way in, once a load: which of them a player's walk reaches is the question when no
     * guard comes (owner 2026-12-08) */
    for (i = 0; i < spawns; i++) {
        const GevrHousePad *way = &hp->pads[spawnPads[i] - s_firstPad];
        sysLogPrintf(LOG_NOTE, "house: way in pad %d, %s, in room %d at %.2f %.2f %.2f", spawnPads[i],
                     way->kind == GEVR_PAD_ENTRANCE ? "a door out" : way->kind == GEVR_PAD_DOOR ? "a doorway" : "a window",
                     way->room, way->x, way->y, way->z);
    }
    /* The house in the level (step 10 part 3): the guards come out of the level round it and
     * walk in by the doors that join it (owner, 2026-12-08: "it'll be less jarring and appear out
     * of nowhere less if they spawn in the level and then come through from the level"). The
     * level's waypoint pads in the rooms round its spot, at its ground; Horde takes those out of
     * every player's sight and on a walk to him. The windows, the breaches and a door that joins
     * nothing keep their own. */
    if (gevrHouseLevelInLevel()) {
        const GevrHouseSpot *spot = gevrHouseLevelSpot();
        const f32 ground = houseGround(gevrHouseLevelPlace());
        s32 kept = 0, level = 0, w;
        for (i = 0; i < spawns; i++) {
            const GevrHousePad *way = &hp->pads[spawnPads[i] - s_firstPad];
            if (way->kind == GEVR_PAD_ENTRANCE && gevrHouseLevelDoorJoined(way->opening)) continue;
            spawnPads[kept++] = spawnPads[i];
        }
        spawns = kept;
        for (w = 0; spot && g_CurrentSetup.pathwaypoints && w < s_firstWay && spawns < maxSpawn; w++) {
            if (!houseLevelWayIn(w, spot, ground)) continue;
            spawnPads[spawns++] = g_CurrentSetup.pathwaypoints[w].padID;
            level++;
        }
        sysLogPrintf(LOG_NOTE, "house: in the level: %d of the level's pads round it are ways in, %d of its own", level, spawns - level);
    }
    *spawnCount = spawns;
    *insideCount = inside;
    return floors;
}

/* Test hook (PC build, port/tests/test_house_walk.py): GEVR_HOUSE_WALK="<from> <to>" (house
 * pad indices) spawns an idle guard on the first and sends him to the second with the game's
 * own chrGoToPad, logging the tiles and house rooms he crosses and whether he gets there.
 * "in" (the house in the level, test_house_walk_in.py): from the level's waypoint pad round the
 * house farthest from it that has a way over the pads to it, to the ground floor pad farthest
 * from the doors out that join the level. */
extern PropRecord *chrSpawnAtCoord(s32 body, s32 head, coord3d *pos, StandTile *stan, f32 angle, AIRecord *ai, s32 flags);
extern s32 waypointFindRoute(waypoint *from, waypoint *to, waypoint **arr, s32 arr_len);
extern bool chrGoToPad(ChrRecord *self, s32 padid, SPEED speed);
/* the house pad of the guard's k-th waypoint on his way, -1 none (-2 a level pad) */
static s32 houseWayPad(ChrRecord *chr, s32 k)
{
    const waypoint *w = chr->act_gopos.waypoints[k];
    if (!w) return -1;
    return w->padID >= s_firstPad && w->padID < s_firstPad + s_count ? w->padID - s_firstPad : -2;
}


/* GEVR_HOUSE_LINES="ax az bx bz height kind; ...": the game's own line test
 * (stanTestLineUnobstructed, as chrCanSeeBond runs it) along each, on the ground floor, in
 * house metres, height cm above the floor; kind "sight" tests what guards' sight tests, "tiles"
 * the tiles alone, "shot" what a shot stops on in the house (gevrHouseShotHit). Logs each as
 * clear or blocked, and whether it ends on the tile under b. */
static void houseTestLines(const GevrHouseStanPlace *pl)
{
    const char *e = getenv("GEVR_HOUSE_LINES");
    const GevrHouseTiles *floor0 = gevrHouseLevelFloor(0);
    s32 n = 0;
    while (e && *e && floor0) {
        float ax, az, bx, bz, height, a[3], b[3], wa[3], wb[3];
        char kind[16];
        s32 used = 0, ta, tb, clear;
        StandTile *tile, *end;
        if (sscanf(e, " %f %f %f %f %f %15s%n", &ax, &az, &bx, &bz, &height, kind, &used) < 6) break;
        e += used;
        if (*e == ';') e++;
        if (kind[strlen(kind) - 1] == ';') kind[strlen(kind) - 1] = 0;
        ta = gevrHouseTileAt(floor0, ax, az);
        tb = gevrHouseTileAt(floor0, bx, bz);
        a[0] = ax; a[1] = gevrHouseLevelFloorY(0); a[2] = az;
        b[0] = bx; b[1] = a[1]; b[2] = bz;
        gevrHouseToWorld(pl, a, wa);
        gevrHouseToWorld(pl, b, wb);
        tile = ta >= 0 ? (StandTile *)gevrHouseLevelTile(0, ta) : NULL;
        end = tb >= 0 ? (StandTile *)gevrHouseLevelTile(0, tb) : NULL;
        if (!tile || !end) {
            sysLogPrintf(LOG_WARNING, "house line %d: an end is off the floor", n++);
            continue;
        }
        if (strcmp(kind, "shot") == 0) {
            const f32 from[3] = { wa[0], wa[1] + height, wa[2] };
            const f32 dir[3] = { wb[0] - wa[0], 0.0f, wb[2] - wa[2] };
            f32 hp[3], hn[3];
            clear = !gevrHouseShotHit(from, dir, sqrtf(dir[0] * dir[0] + dir[2] * dir[2]), hp, hn, NULL);
            sysLogPrintf(LOG_NOTE, "house line %d (%s at %.0f cm): %s", n++, kind, height, clear ? "clear" : "blocked");
            continue;
        }
        clear = stanTestLineUnobstructed(&tile, wa[0], wa[2], wb[0], wb[2],
                                         strcmp(kind, "sight") == 0
                                             ? CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_AIOPAQUE : 0,
                                         height, height, 0.0f, 1.0f);
        sysLogPrintf(LOG_NOTE, "house line %d (%s at %.0f cm): %s%s", n++, kind, height, clear ? "clear" : "blocked",
                     clear && tile != end ? ", ends on another tile" : "");
    }
}

static f32 padDist2(const GevrHousePad *a, const GevrHousePad *b)
{
    const f32 dx = a->x - b->x, dz = a->z - b->z;
    return dx * dx + dz * dz;
}

/* Test hook (PC build, port/tests/test_house_holes.py): GEVR_HOUSE_STAND="<gx> <gz> <bx> <bz>"
 * (house metres, the ground floor) stands a guard still at gx, gz once Bond is in play, and logs
 * a gevr_warp.txt "at" line for Bond at bx, bz facing him: across a scanned wall the
 * see-through surfaces must cut him, through a door not */
static void houseTestStand(s32 ticks, const GevrHouseStanPlace *pl)
{
    static s32 done, waited;
    float g[2], b[2];
    const char *e = getenv("GEVR_HOUSE_STAND");
    AIRecord *ai;
    PropRecord *prop;
    float gh[3], gw[3], bh[3], bw[3];
    s32 tri;
    void *tile;
    if (done || !e || !pl || gevrHouseLevelFloors() <= 0) return;
    if (sscanf(e, "%f %f %f %f", &g[0], &g[1], &b[0], &b[1]) != 4) { done = 1; return; }
    if (g_CameraMode != CAMERAMODE_FP) { waited = 0; return; }
    waited += ticks;
    if (waited < 120) return;
    done = 1;
    gh[0] = g[0]; gh[1] = gevrHouseLevelFloorY(0); gh[2] = g[1];
    bh[0] = b[0]; bh[1] = gh[1]; bh[2] = b[1];
    gevrHouseToWorld(pl, gh, gw);
    gevrHouseToWorld(pl, bh, bw);
    tri = gevrHouseTileAt(gevrHouseLevelFloor(0), g[0], g[1]);
    tile = tri >= 0 ? gevrHouseLevelTile(0, tri) : NULL;
    ai = ailistFindById(GAILIST_DEAD_AI);
    {
        coord3d at;
        at.x = gw[0]; at.y = gw[1]; at.z = gw[2];
        /* facing Bond: the game's yaw turns +Z toward +X */
        prop = ai && tile ? chrSpawnAtCoord(BODY_Russian_Soldier, -1, &at, tile,
                                            atan2f(bw[0] - gw[0], bw[2] - gw[2]), ai, 0x10) : NULL;
    }
    if (!prop || !prop->chr) {
        sysLogPrintf(LOG_WARNING, "house stand: no guard at %.2f %.2f", g[0], g[1]);
        return;
    }
    sysLogPrintf(LOG_NOTE, "house stand: guard at %.0f %.0f %.0f", gw[0], gw[1], gw[2]);
    sysLogPrintf(LOG_NOTE, "house stand: watch at %.0f %.0f %.0f %.0f", bw[0], bw[1], bw[2],
                 atan2f(-(gw[0] - bw[0]), gw[2] - bw[2]) * (180.0f / M_PI_F));
}

/* The level's things where the house stands (step 10 part 3): its objects there (a crate, a
 * gun on the floor, a door) would stand in the scanned rooms; they go at the first tick, on
 * every machine alike (the cut is the same everywhere). */
static void houseClearCut(void)
{
    PropRecord *prop, *prev;
    s32 gone = 0;
    s_cutCleared = 1;
    if (!gevrHouseLevelInLevel()) return;
    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prev) {
        prev = prop->prev;
        if ((prop->type != PROP_TYPE_OBJ && prop->type != PROP_TYPE_DOOR && prop->type != PROP_TYPE_WEAPON) || !prop->obj) continue;
        if (gevrHouseLevelIsRoom(prop->rooms[0]) || gevrHouseFurnitureProp(prop)) continue;
        if (!gevrHouseLevelCutInside(prop->pos.x, prop->pos.y, prop->pos.z)) continue;
        objFreePermanently(prop->obj, TRUE);
        gone++;
    }
    sysLogPrintf(LOG_NOTE, "house: in the level: %d of the level's things where it stands are gone", gone);
}

void gevrHouseTestTick(s32 ticks)
{
    if (!s_cutCleared) houseClearCut();
    houseBreachTick(ticks);
    houseTestStand(ticks, gevrHouseLevelPlace());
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
        if (e && strcmp(e, "floors") == 0) from = -3;
        if (e && strcmp(e, "in") == 0) from = -4;
        s_walk.fromPad = -1;
    }
    if (from == -4 && s_count > 0) {
        /* "in": the target, the ground floor pad farthest from the joined doors' entrance pads;
         * the start, the level's waypoint pad round the house, at its ground and out of it,
         * farthest from the target with a way over the pads to it */
        const GevrHousePads *hp = gevrHouseLevelPads();
        const GevrHouseSpot *spot = gevrHouseLevelSpot();
        const f32 ground = houseGround(pl);
        waypoint *route[MAX_CHRWAYPOINTS];
        f32 best = -1.0f;
        s32 i, w, doors = 0;
        from = to = -1;
        for (i = 0; i < hp->count; i++) {
            const coord3d *p = &g_CurrentSetup.pads[s_firstPad + i].pos;
            f32 nearest = 1e30f;
            s32 d;
            if (hp->pads[i].kind != GEVR_PAD_FLOOR || hp->pads[i].floor != 0) continue;
            for (d = 0; d < hp->count; d++) {
                const coord3d *q = &g_CurrentSetup.pads[s_firstPad + d].pos;
                f32 dd;
                if (hp->pads[d].kind != GEVR_PAD_ENTRANCE || !gevrHouseLevelDoorJoined(hp->pads[d].opening)) continue;
                dd = (p->x - q->x) * (p->x - q->x) + (p->z - q->z) * (p->z - q->z);
                if (dd < nearest) nearest = dd;
            }
            if (nearest < 1e30f && nearest > best) { best = nearest; to = i; }
        }
        for (i = 0; i < hp->count; i++) doors += hp->pads[i].kind == GEVR_PAD_ENTRANCE && gevrHouseLevelDoorJoined(hp->pads[i].opening);
        best = -1.0f;
        for (w = 0; to >= 0 && spot && g_CurrentSetup.pathwaypoints && w < s_firstWay; w++) {
            const coord3d *t = &g_CurrentSetup.pads[s_firstPad + to].pos;
            const PadRecord *pad = houseLevelWayIn(w, spot, ground);
            f32 dd;
            if (!pad) continue;
            dd = (pad->pos.x - t->x) * (pad->pos.x - t->x) + (pad->pos.z - t->z) * (pad->pos.z - t->z);
            if (dd <= best || dd > HOUSE_WALK_IN_FAR * HOUSE_WALK_IN_FAR) continue;
            if (waypointFindRoute(&g_CurrentSetup.pathwaypoints[w], &g_CurrentSetup.pathwaypoints[s_firstWay + to], route,
                                  MAX_CHRWAYPOINTS) < 2) continue;
            best = dd;
            s_walk.fromPad = g_CurrentSetup.pathwaypoints[w].padID;
        }
        sysLogPrintf(LOG_NOTE, "house walk: in from level pad %d (room %d) to house pad %d (room %d), %.1f m apart, %d doors out join the level",
                     s_walk.fromPad, s_walk.fromPad >= 0 ? g_CurrentSetup.pads[s_walk.fromPad].stan->room : -1, to,
                     to >= 0 ? hp->pads[to].room : -1, best > 0.0f ? sqrtf(best) / 100.0f : 0.0f, doors);
        if (s_walk.fromPad >= 0 && to >= 0) from = to;   /* `from` only marks the walk armed */
        else from = to = -1;
    }
    if (from <= -2 && s_count > 0) {
        /* "auto": the farthest apart pads in different rooms of one floor that link up;
         * "floors": a ground floor pad and a pad upstairs the fewest links apart (up a stair),
         * the farthest apart of those */
        const GevrHousePads *hp = gevrHouseLevelPads();
        const s32 floors = from == -3;
        s32 bestDepth = 0;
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
            for (a = 0; a < hp->count; a++) {
                if (depth[a] <= 0 || hp->pads[a].room == hp->pads[i].room) continue;
                /* a walk in the house: not to or from a door out that joins the level (its pad
                 * is at the stub's far edge, on the level's doorstep), nor any pad on a door out's
                 * stub while the house stands in the level (2026-12-09: a pad on the front door's
                 * stub, the walk to it stepped onto the level's floor past the stub) */
                if ((hp->pads[a].kind == GEVR_PAD_ENTRANCE && gevrHouseLevelDoorJoined(hp->pads[a].opening))
                    || (hp->pads[i].kind == GEVR_PAD_ENTRANCE && gevrHouseLevelDoorJoined(hp->pads[i].opening))) continue;
                if (gevrHouseLevelInLevel()
                    && (gevrHouseLevelTileIsStub(gevrHouseLevelTile(hp->pads[a].floor, hp->pads[a].tri))
                        || gevrHouseLevelTileIsStub(gevrHouseLevelTile(hp->pads[i].floor, hp->pads[i].tri)))) continue;
                if (floors ? !(hp->pads[i].floor == 0 && hp->pads[a].floor > 0 && hp->pads[i].kind == GEVR_PAD_FLOOR
                               && hp->pads[i].y < gevrHouseLevelFloorY(0) + 0.05f)
                           : hp->pads[a].floor != hp->pads[i].floor) continue;
                if (to < 0 || (floors && depth[a] < bestDepth)
                    || ((!floors || depth[a] == bestDepth) && padDist2(&hp->pads[a], &hp->pads[i]) > padDist2(&hp->pads[to], &hp->pads[from]))) {
                    from = i;
                    to = a;
                    bestDepth = depth[a];
                }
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
    if (s_furniture && !s_furnitureLogged && getenv("GEVR_HOUSE_WALK")) {
        /* each furniture object as the game placed it: its spot and its axes' lengths */
        s32 o;
        s_furnitureLogged = 1;
        for (o = 0; o < s_furnitureCount; o++) {
            ObjectRecord rec;
            memcpy(&rec, s_furniture + (size_t)o * sizeof(ObjectRecord), sizeof(rec));
            if (!rec.prop || !rec.model) {
                sysLogPrintf(LOG_WARNING, "house furniture %d: not made", o);
                continue;
            }
            sysLogPrintf(LOG_NOTE, "house furniture %d: at %.0f %.0f %.0f, axes %.2f %.2f %.2f, model scale %.3f", o,
                         rec.prop->pos.x, rec.prop->pos.y, rec.prop->pos.z,
                         sqrtf(rec.mtx.m[0][0] * rec.mtx.m[0][0] + rec.mtx.m[0][1] * rec.mtx.m[0][1] + rec.mtx.m[0][2] * rec.mtx.m[0][2]),
                         sqrtf(rec.mtx.m[1][0] * rec.mtx.m[1][0] + rec.mtx.m[1][1] * rec.mtx.m[1][1] + rec.mtx.m[1][2] * rec.mtx.m[1][2]),
                         sqrtf(rec.mtx.m[2][0] * rec.mtx.m[2][0] + rec.mtx.m[2][1] * rec.mtx.m[2][1] + rec.mtx.m[2][2] * rec.mtx.m[2][2]),
                         rec.model->scale);
        }
        houseTestLines(pl);
    }
    if (from < 0 || s_count <= 0 || !pl || from >= s_count || to >= s_count || s_walk.done) return;
    s_walk.ticks += ticks;
    if (!s_walk.chr) {
        PadRecord *pad = &g_CurrentSetup.pads[s_walk.fromPad >= 0 ? s_walk.fromPad : s_firstPad + from];
        AIRecord *ai = ailistFindById(GAILIST_DEAD_AI);
        PropRecord *prop;
        /* Bond in play (not the intro's cameras), then a moment */
        if (g_CameraMode != CAMERAMODE_FP) { s_walk.ticks = 0; return; }
        if (s_walk.ticks < 120) return;
        /* 0x10: the house rooms draw, so the pad may be on screen */
        prop = ai ? chrSpawnAtCoord(BODY_Russian_Soldier, -1, &pad->pos, pad->stan, 0.0f, ai, 0x10) : NULL;
        if (!prop || !prop->chr) {
            sysLogPrintf(LOG_WARNING, "house walk: no guard spawned on %s pad %d", s_walk.fromPad >= 0 ? "level" : "house",
                         s_walk.fromPad >= 0 ? s_walk.fromPad : from);
            s_walk.done = 1;
            return;
        }
        s_walk.chr = prop->chr;
        s_walk.lastRoom = -1;
        s_walk.next = s_walk.ticks + 30;
        sysLogPrintf(LOG_NOTE, "house walk: guard on %s pad %d (pad %d) at %.0f %.0f %.0f, to house pad %d",
                     s_walk.fromPad >= 0 ? "level" : "house", s_walk.fromPad >= 0 ? s_walk.fromPad : from,
                     s_walk.fromPad >= 0 ? s_walk.fromPad : s_firstPad + from, pad->pos.x, pad->pos.y, pad->pos.z, to);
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
        sysLogPrintf(LOG_NOTE, "house walk: at %.0f %.0f %.0f (ground %.0f), %.0f cm to go, action %d, ways %d %d %d (at %d), mode %d",
                     chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z, chr->ground, sqrtf(dx * dx + dz * dz), chr->actiontype,
                     houseWayPad(chr, 0), houseWayPad(chr, 1), houseWayPad(chr, 2), chr->act_gopos.curindex,
                     chr->act_gopos.waydata.mode);
    }
    if (s_walk.sent && dx * dx + dz * dz < 60.0f * 60.0f) {
        sysLogPrintf(LOG_NOTE, "house walk: arrived at house pad %d at tick %d, %d steps off the house, at %.0f %.0f %.0f (ground %.0f, pad %.0f)",
                     to, s_walk.ticks, s_walk.offHouse, chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z, chr->ground,
                     target->pos.y);
        s_walk.done = 1;
    } else if (s_walk.ticks > 120 + 60 * 60) {
        sysLogPrintf(LOG_WARNING, "house walk: not there after 60 s: %.0f %.0f %.0f, %.0f cm short, action %d",
                     chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z, sqrtf(dx * dx + dz * dz), chr->actiontype);
        s_walk.done = 1;
    }
}

/* What a Your House round asks (gevr_horde.c, gevr_house_station.c). The figures' room online (s_own)
 * is no house of the round: its pads are in its own setup, past the end of the level's, and Horde
 * in a headset took them for its start and its stations and crashed (review, 2026-12-23). */
s32 gevrHouseSetupFirstPad(void) { return s_own ? -1 : s_firstPad; }
s32 gevrHouseSetupStationPad(s32 k)
{
    return !s_own && s_firstPad >= 0 && k >= 0 && k < GEVR_HOUSE_STATION_PADS ? s_firstPad + s_count + k : -1;
}
s32 gevrHouseSetupPadCount(void) { return s_own ? 0 : s_count; }
s32 gevrHouseSetupFirstWaypoint(void) { return s_own ? -1 : s_firstWay; }
