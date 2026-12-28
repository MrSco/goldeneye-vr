/* Compile the actual emitter and registry, with authored geometry and a
 * stub decoder. The runner supplies empty local marker files. */
#include "../src/gevr_bean.c"
#include "../src/gevr_beanmag.c"
#include "../src/gevr_static_mesh_build.inc.h"
int gevrRomIsVariant(void) { return 0; } /* GoldenEye: no hack campaign */
int gevrRomCampaign(void) { return GEVR_CAMPAIGN_GE; }
const struct gevrRomLayout *gevrRomPackLayout(void) { return 0; }   /* no "rom" mod pack */
f32 D_80032310[2] = {65536.0f, 65536.0f}; /* matrixmath.c: the fixed-point scale (beanAnchorAsDrawn) */
#include "../src/gevr_mirror.c"
#include <assert.h>

void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }

void gfx_static_mesh_release(GevrStaticMesh *mesh) { (void)mesh; }
ModelSkeleton skeleton_cctv, skeleton_eyelid_door, skeleton_iris_door, skeleton_door, skeleton_prop_weapon;
int VrBeanModels = 1;
int VrGexGuns;
uintptr_t osVirtualToPhysical(void *addr) { return (uintptr_t)addr; }
Vtx *dynAllocateVertices(s32 n) { return calloc(n, sizeof(Vtx)); }
void *dynAllocate(s32 n) { return calloc(1, n); }
static int loads;
int gevrBeanLoad(const char *source, int parts, struct gevrBeanMesh **out)
{
    (void)source; (void)parts; loads++;
    struct gevrBeanMesh *m = calloc(1, sizeof(*m));
    m->ntris = 1; m->tris = calloc(1, sizeof(*m->tris));
    m->tris[0].p[3] = 10; m->tris[0].p[7] = 10;
    m->tris[0].tex = -1; m->tris[0].alpha = 255;
    memset(m->tris[0].rgba, 255, 12);
    *out = m;
    return 1;
}
void gevrBeanMeshFree(struct gevrBeanMesh *m) { free(m->tris); free(m); }
void gevrBeanTexReset(void) {}
/* the decoded pictures (gevr_bean_tex.c): a monitor's screen painted on its case */
int gevrBeanTexture(const void *addr, const uint8_t **rgba, int *w, int *h) { (void)addr; (void)rgba; (void)w; (void)h; return 0; }
/* GoldenEye's water on Bean's pictures (gevr_bean_tex.c): none here */
int gevrBeanTextureIsWater(const void *addr) { (void)addr; return 0; }
void gevrBeanWaterAdvance(float delta) { (void)delta; }
/* the folder repaint (gevr_bean_folder.c, gevr_bean_tex.c) is tested on its own */
void gevrBeanRepaintForget(void) {}
void gevrBeanRepaintForgetOwner(int owner) { (void)owner; }
int gevrBeanFolderRepaint(struct ModelFileHeader *h, const struct gevrCaff *c) { (void)h; (void)c; return 0; }
int gevrCaffOpen(struct gevrCaff *c, const uint8_t *d, uint32_t len) { (void)c; (void)d; (void)len; return 0; }
void gevrCaffClose(struct gevrCaff *c) { (void)c; }
void gevrBeanFontReset(void) {}
void gevrBeanWorldReset(void) {}
void *gevrBeanWorldRoom(void *g, int r, int *replaced) { (void)r; *replaced = 0; return g; }
/* gevr_bean_world.c: no level in this fixture */
int gevrBeanWorldRoomHidden(int room) { (void)room; return 0; }
int gevrBeanWorldHidesProp(const float pos[3], const unsigned char *rooms, int nrooms, int camRoom) { (void)pos; (void)rooms; (void)nrooms; (void)camRoom; return 0; }
int gevrBeanWorldRoomWantsWater(int room) { (void)room; return 0; }
float gevrBeanWorldReach(void) { return 0.0f; }
int gevrBeanRoomFog(float line[2], uint8_t rgb[3]) { (void)line; (void)rgb; return 0; }
float bgGetLevelVisibilityScale(void) { return 1.0f; }
void *gevrBeanWorldSky(void *g, int *drew) { *drew = 0; return g; }
int gevrBeanWorldAuthoredView(void) { return 0; }
/* Oddjob's hat (PR #196): off, so the knife draws as Bean's */
int gevrHatOwnsNode(const void *node) { (void)node; return 0; }
int gevrHatNodeGdl(struct ModelNode *node, struct Model *model, void **gdl) { (void)node; (void)model; (void)gdl; return 0; }
/* a player's photos on an N64 head (gevr_photohead.c): none here */
void *gevrPhotoHeadGdl(void *node, void *model, void *current, int secondary) { (void)node; (void)model; (void)secondary; return current; }
void *gevrPhotoHeadOverlay(void *model, const void *key, const float (*corner)[3], const void *like, const unsigned char *moves,
                           int ntris, const struct GevrPhotoHeadPose *pose)
{ (void)model; (void)key; (void)corner; (void)like; (void)moves; (void)ntris; (void)pose; return 0; }
void gevrPhotoHeadForget(const void *key) { (void)key; }
/* GoldenEye's own guns' magazines (gevr_n64mag.c): none here, every list as the model has it */
void *gevrN64MagGdl(void *node, void *current, int secondary) { (void)node; (void)secondary; return current; }

#include "gevr_bean_pose_test.inc.h"
#include "gevr_bean_plane_test.inc.h"
#include <gevr_bean_hit_test.inc.h>
#include <gevr_bean_material_paths_test.inc.h>

#include "gevr_bean_room_material_test.inc.h"
#include "gevr_bean_surface_test.inc.h"

/* A cut body's palette is measured from its anchor as the GPU gets it: in
 * fixed point, at the level's scale (beanAnchorAsDrawn; Dam's 0.2 here). A
 * bone 30000 model units off (a limb thrown far from its pelvis) lands where
 * it is; measured from the float anchor it missed by the rounding times the
 * distance, a miss that changed with the camera (user, 2026-11-28: thrown
 * limbs shook on the headset). */
static void anchorAsDrawnChecks(void)
{
    const float level = 0.2f;
    const float c = cosf(0.7f) * 0.1f, s = sinf(0.7f) * 0.1f;
    const float a[4][4] = {{c, 0.013f, -s, 0}, {-0.0071f, 0.1f, 0.0093f, 0}, {s, -0.011f, c, 0}, {67.61f, 143.53f, -473.71f, 1}};
    const float u[3] = {30000.0f, -2000.0f, 15000.0f};
    float bone[3], drawn[4][4], gpu[4][4];
    for (int k = 0; k < 3; k++) bone[k] = a[3][k] + u[0] * a[0][k] + u[1] * a[1][k] + u[2] * a[2][k];
    D_80032310[0] = 65536.0f * level;
    /* what the GPU loads: matrix_4x4_f32_to_s32's words (gfx_pc.cpp gfx_sp_matrix reads them over 65536) */
    for (int n = 0; n < 16; n++)
        (&gpu[0][0])[n] = (float)(s32)((&a[0][0])[n] * ((n & 1) ? D_80032310[(n >> 1) & 1] : D_80032310[0])) / 65536.0f;
    beanAnchorAsDrawn(a, drawn);
    float worst[2] = {0, 0};
    for (int way = 0; way < 2; way++) {
        const float (*from)[4] = way ? (const float (*)[4])drawn : a;
        float linear[9], inverse[9], r[3];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) linear[i * 3 + j] = from[j][i];
        assert(beanInverse3(linear, inverse));
        for (int k = 0; k < 3; k++) {
            float o[3];
            for (int j = 0; j < 3; j++) o[j] = bone[j] - from[3][j];
            r[k] = inverse[k * 3] * o[0] + inverse[k * 3 + 1] * o[1] + inverse[k * 3 + 2] * o[2];
        }
        for (int k = 0; k < 3; k++) {
            const float shown = gpu[3][k] + r[0] * gpu[0][k] + r[1] * gpu[1][k] + r[2] * gpu[2][k];
            worst[way] = fmaxf(worst[way], fabsf(shown / level - bone[k]));   /* in the level's own units */
        }
    }
    D_80032310[0] = 65536.0f;
    assert(worst[0] > 0.25f);    /* the float anchor's palette, on the anchor the GPU has */
    assert(worst[1] < 0.02f);    /* the drawn anchor's */
}

int main(void)
{
    anchorAsDrawnChecks();
    surfaceChecks();
    rigidSupportChecks();
    struct gevrBeanMesh mesh = {0};
    uint16_t pixels[256] = {0};
    mesh.ntex = 1; mesh.standin[0] = pixels; mesh.texW[0] = 128; mesh.texH[0] = 64;
    struct gevrEmitVert verts[3] = {0};
    for (int i = 0; i < 3; i++) { verts[i].tex = 0; verts[i].alpha = 255; verts[i].rgba[3] = 128; }
    verts[0].uv[0] = 2; verts[1].uv[0] = 3; verts[2].uv[0] = 2;
    verts[0].uv[1] = 0; verts[1].uv[1] = 0; verts[2].uv[1] = 1;
    void *gdl = NULL, *raw = NULL;
    /* A room list keeps its own state and vertex alpha. */
    mesh.roomMaterial = 1;
    assert(gevrBeanEmitList(&mesh, verts, 3, 0, 0, 1, 1, &gdl, &raw));
    Gfx *commands = gdl;
    assert((commands[1].words.w0 >> 24) == (G_SETOTHERMODE_H & 0xff));
    assert(commands[1].words.w1 == G_CYC_2CYCLE);
    for (Gfx *g = gdl; (g->words.w0 >> 24) != (G_ENDDL & 255); g++) assert((g->words.w0 >> 24) != G_GEVR_NODE_STATE);
    Vtx *v = raw;
    assert(v[0].v.tc[0] == 0 && v[1].v.tc[0] == 128 * 32);
    assert(v[2].v.tc[1] == -64 * 32 && v[0].v.cn[3] == 128);
    free(gdl); free(raw);
    mesh.roomMaterial = 0;
    /* A model list (DAB xblaMeshApplyNodeMode): SAVE first, an APPLY with the
     * node's combiner per opaque batch, END last; tile 1 the same picture for
     * the nodes' G_CC_TRILERP; shade alpha 1 outside translucent materials. */
    assert(gevrBeanEmitList(&mesh, verts, 3, 0, 0, 1, 1, &gdl, &raw));
    commands = gdl;
    assert(commands[0].words.w0 == (((uintptr_t)G_GEVR_NODE_STATE << 24) | GEVR_NODE_SAVE));
    assert((commands[2].words.w0 >> 24) == (G_SETOTHERMODE_H & 0xff) && commands[2].words.w1 == G_CYC_2CYCLE);
    {
        int applies = 0, tile1 = 0, c = 0;
        for (; (commands[c].words.w0 >> 24) != (G_ENDDL & 255); c++) {
            const unsigned op = commands[c].words.w0 >> 24;
            if (op == G_GEVR_NODE_STATE && (commands[c].words.w0 & 0xff) == GEVR_NODE_APPLY) {
                assert((commands[c].words.w0 & ~0xff000000u) == (GEVR_NODE_APPLY | GEVR_NODE_COMBINE));
                assert(commands[c].words.w1 == commands[c - 2].words.w1);   /* the list's own mode */
                applies++;
            }
            if (op == (G_SETTILE & 255) && ((commands[c].words.w1 >> 24) & 7) == G_TX_RENDERTILE + 1) tile1++;
        }
        assert(applies == 1 && tile1 == 1);
        assert(commands[c - 1].words.w0 == (((uintptr_t)G_GEVR_NODE_STATE << 24) | GEVR_NODE_END));
    }
    v = raw;
    assert(v[0].v.cn[3] == 255);
    free(gdl); free(raw);
    /* A rigid lit head must retain its authored colour too, even without
     * fitted skin influences. The final clear prevents tinting native draws. */
    mesh.watchArm = 1;
    for(int i=0;i<3;i++) { verts[i].rgba[0]=32; verts[i].rgba[1]=200; verts[i].rgba[2]=48; verts[i].n[2]=1; }
    assert(gevrBeanEmitList(&mesh, verts, 3, 1, 0, 1, 1, &gdl, &raw));
    int tintLoads=0, tintClears=0;
    for(Gfx *g=gdl; (g->words.w0>>24)!=(G_ENDDL&255); g++) if((g->words.w0>>24)==G_GEVR_VERTEX_TINT) {
      if(!g->words.w1) {tintClears++; continue;}
      const GevrVertexTint *t=(const void*)g->words.w1;
      for(int i=0;i<3;i++) assert(!memcmp(t[i].rgba,verts[i].rgba,4));
      tintLoads++;
    }
    assert(tintLoads==1 && tintClears==1 && ((Vtx*)raw)[0].n.n[2]==127);
    free(gdl); free(raw);
    /* A seam keeps its span, including negative V. */
    verts[0].uv[0] = 0.9f; verts[1].uv[0] = 1.1f;
    assert(gevrBeanEmitList(&mesh, verts, 3, 0, 0, 1, 1, &gdl, &raw));
    v = raw;
    assert(v[1].v.tc[0] > v[0].v.tc[0]);
    free(gdl); free(raw);
    /* A long repeating face uses smaller logical units, without saturation. */
    verts[0].uv[0] = 0; verts[1].uv[0] = 100;
    assert(gevrBeanEmitList(&mesh, verts, 3, 0, 0, 1, 1, &gdl, &raw));
    v = raw;
    assert(v[1].v.tc[0] == 100 * 8 * 32);
    free(gdl); free(raw);

    /* Normal maps must be emitted for soft glass and alpha-tested visors too.
     * Their combiner preserves diffuse alpha while reflecting only RGB. */
    for(int cut=0;cut<=1;cut++) {
        for(int i=0;i<3;i++){verts[i].reflection=mesh.standin[0];verts[i].alpha=127;
            verts[i].cut=cut;verts[i].reflectionDiffuse=1;}
        assert(gevrBeanEmitList(&mesh,verts,3,0,0,0,1,&gdl,&raw));
        Gfx *commands=gdl;int reflection=0;
        for(int c=0;(commands[c].words.w0>>24)!=(G_ENDDL&255);c++)
            if((commands[c].words.w0>>24)==G_GEVR_NORMAL_TEX1 && commands[c].words.w1) {
                reflection++;assert(commands[c].words.w0&1);
            }
        assert(reflection==1);
        free(gdl);free(raw);
    }
    for(int i=0;i<3;i++){verts[i].reflectionDiffuse=2;verts[i].reflectionColour=0x43434343u;
        verts[i].reflectionAlphaBase=255;verts[i].cut=0;}
    assert(gevrBeanEmitList(&mesh,verts,3,0,0,0,1,&gdl,&raw));
    int prim=0,env=0;
    for(Gfx *g=gdl;(g->words.w0>>24)!=(G_ENDDL&255);g++) {
        if((g->words.w0>>24)==G_SETPRIMCOLOR){prim++;assert(g->words.w1==0x43434343u);}
        if((g->words.w0>>24)==G_SETENVCOLOR){env++;assert(g->words.w1==255);}
        if((g->words.w0>>24)==G_GEVR_NORMAL_TEX1 && g->words.w1)assert(!(g->words.w0&1));
    }
    assert(prim==1 && env==1);free(gdl);free(raw);
    for(int i=0;i<3;i++){verts[i].reflectionColour=0;verts[i].reflectionAlphaBase=0;}
    for(int i=0;i<3;i++){verts[i].reflection=NULL;verts[i].reflectionDiffuse=0;verts[i].cut=0;verts[i].alpha=255;}
    Vertex host[3] = {0}; host[1].coord.x = 10; host[2].coord.y = 10;
    union ModelRoData ro = {0};
    ro.DisplayList.Vertices = host; ro.DisplayList.numVertices = 3; ro.DisplayList.ModelType = 3;
    ModelNode node = {0}; node.Opcode = MODELNODE_OPCODE_DL; node.Data = &ro;
    ModelFileHeader header = {0}; header.RootNode = &node;
    gevrBeanInit(); gevrBeanSetEnabled(0);
    gevrBeanModelApply(&header, "Gak47Z");
    assert(loads == 1 && !ro.DisplayList.Primary && ro.DisplayList.ModelType == 3);
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) == NULL);
    assert(gevrBeanShownModelType(&node, ro.DisplayList.ModelType) == 3);
    gevrBeanSetEnabled(1);
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) != NULL);
    assert(gevrBeanShownModelType(&node, ro.DisplayList.ModelType) == 0);
    /* Reloading an unsupported model at the same header/node must clear ours. */
    gevrBeanModelApply(&header, "NoBeanReplacementZ");
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) == NULL);
    assert(gevrBeanShownModelType(&node, ro.DisplayList.ModelType) == 3);
    gevrBeanModelApply(&header, "Gak47Z");
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) != NULL);
    gevrBeanForgetModelStorage(&node, sizeof(node)); /* A different header reuses intro storage. */
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) == NULL);
    gevrBeanModelApply(&header, "Gak47Z");
    gevrBeanForgetModel(&header); /* The GE-X load path also forgets. */
    assert(gevrBeanShownGdl(&node, ro.DisplayList.Primary) == NULL);
    /* Both static and skinned replacements honour GE-X's temporary hide. */
    Gfx *nativeList = (void *)(uintptr_t)0x05000010;
    ro.DisplayList.Primary = nativeList;
    gevrBeanForgetModel(&header);
    gevrBeanModelApply(&header, "Gak47Z");
    Model model = {0}; model.obj = &header;
    assert(gevrBeanShownGdl(&node, nativeList) != nativeList);
    assert(gevrBeanShownGdl(&node, NULL) == NULL);
    assert(gevrBeanRenderGdl(&node, NULL, &model) == NULL);
    assert(gevrBeanRenderGdl(&node, nativeList, &model) != NULL);
    swapOf(&node)->watchArm = 1;
    VrGexGuns = 1;
    assert(gevrBeanShownGdl(&node, nativeList) == nativeList);
    assert(gevrBeanShownModelType(&node, 3) == 3);
    assert(gevrBeanRenderGdl(&node, nativeList, &model) == nativeList);
    VrGexGuns = 0;
    assert(gevrBeanShownGdl(&node, nativeList) != nativeList);
    /* Native GoldenEye keeps both root nodes that DAB's converter folds
     * together. The duplicate pelvis must not steal the torso's BACK slot. */
    union ModelRoData rigData[4] = {0};
    ModelNode rigNodes[4] = {0};
    struct beanGrp rigGroups[4] = {0};
    for (int i = 0; i < 4; i++) {
        rigNodes[i].Data = &rigData[i];
        rigNodes[i].Opcode = i ? MODELNODE_OPCODE_GROUP : MODELNODE_OPCODE_HEADER;
        rigGroups[i].node = &rigNodes[i];
    }
    rigData[0].Header.MatrixIndex = 4; rigData[1].Group.MatrixIDs[0] = 5;
    rigGroups[1].joint = 1;
    rigData[2].Group.MatrixIDs[0] = 1; rigGroups[2].o[1] = 62;
    rigData[3].Group.MatrixIDs[0] = 0; rigGroups[3].o[1] = 534;
    classifyGroups(rigGroups, 4);
    assert(rigGroups[0].sk == GEVR_BEAN_SK_BASE && rigGroups[1].sk == GEVR_BEAN_SK_BASE);
    assert(rigGroups[2].sk == GEVR_BEAN_SK_BACK && rigGroups[3].sk == GEVR_BEAN_SK_NECK);
    /* The production float emitter and mesh dedup retain large coordinates
     * and sub-unit separation. Material sorting retains all source corners. */
    mesh.worldVertices=1; mesh.roomMaterial=1; mesh.spatialSort=1;
    struct gevrEmitVert floating[6]={0};
    for (int i=0;i<6;i++) {
        floating[i].tex=0; floating[i].alpha=255;
        floating[i].p[0]=50000.25f+(i%3);
        floating[i].p[1]=i<3 ? 0.125f : 0.25f;
        floating[i].p[2]=-(i%3)*0.375f;
        memset(floating[i].rgba,255,4);
    }
    void *floatList=NULL,*floatVerts=NULL;
    assert(gevrBeanEmitList(&mesh,floating,6,0,0,0,1,&floatList,&floatVerts));
    GevrStaticMesh *floatMesh=gevrStaticMeshBuild(floatList);
    assert(floatMesh && floatMesh->worldVertices && floatMesh->numIndices==6);
    const GevrWorldVertex *fv=floatMesh->vertices;
    for (int i=0;i<6;i++) {
        const GevrWorldVertex *corner=&fv[floatMesh->indices[i]];
        assert(corner->p[0]>=50000.25f && corner->p[0]<=50002.25f);
        assert(corner->p[1]==0.125f || corner->p[1]==0.25f);
    }
    assert(floatMesh->runs[0].lo[1]==0.125f && floatMesh->runs[0].hi[1]==0.25f);
    gevrStaticMeshFree(floatMesh); free(floatList); free(floatVerts);
    mesh.worldVertices=0; mesh.roomMaterial=0; mesh.spatialSort=0;
    roomMaterialChecks();
    materialPathChecks();
    hitChecks();
    poseChecks();
    planeChecks();
    /* Level reset drops wounds before their instance records leave the pool. */
    Model wounded = {0};
    s_wounds[0].model = &wounded;
    s_wounds[0].serial = s_woundUse = 1;
    /* A new level may reuse a skin address with fewer/different triangles.
     * The old cut border must not supply indices into the replacement skin. */
    struct beanSkinVert resetVerts[6] = {0};
    for (int i = 0; i < 6; i++) {
        resetVerts[i].weight[0] = 255;
        resetVerts[i].p[0][0] = (float)i;
    }
    struct beanSkin resetSkin = {.verts = resetVerts, .nverts = 6};
    int resetPieces[2] = {0, 0}, resetOthers[2] = {-1, 1};
    const struct beanCapCache *beforeReset = beanCapLoops(&resetSkin, 4, resetPieces, resetOthers);
    assert(beforeReset && beforeReset->nloops == 1);
    assert(beforeReset->edges[0][0] >= 3);
    gevrBeanReset();
    /* Simulate allocator address reuse deterministically, without depending
     * on malloc returning the same address on the host platform. */
    resetSkin.weld = NULL;
    resetSkin.nverts = 3;
    const struct beanCapCache *afterReset = beanCapLoops(&resetSkin, 4, resetPieces, resetOthers);
    assert(afterReset && afterReset->nloops == 0);
    /* Without a reset too: an entry is for the skin at its own size. */
    resetSkin.weld = NULL;
    resetSkin.nverts = 6;
    const struct beanCapCache *grown = beanCapLoops(&resetSkin, 4, resetPieces, resetOthers);
    assert(grown && grown->nloops == 1 && grown->edges[0][0] >= 3);
    resetSkin.weld = NULL;
    resetSkin.nverts = 3;
    const struct beanCapCache *shrunk = beanCapLoops(&resetSkin, 4, resetPieces, resetOthers);
    assert(shrunk && shrunk != grown && shrunk->nloops == 0);
    gevrBeanReset();
    assert(!s_wounds[0].model && !s_wounds[0].serial && !s_woundUse);
    puts("Bean UV, vertex alpha and same-level toggle checks passed");
    return 0;
}
/* no Community Edition overlay in these fixtures (gevr_bean_ce.c) */
const char *gevrBeanCeRoot(void) { return 0; }
/* gevr_bean_ahead.c's thread, none here: every file is read where it is wanted (test_background_files.py has it) */
void gevrBeanAheadFile(char (*places)[192], int n, int keep) { (void)places; (void)n; (void)keep; }
void gevrBeanAheadForget(void) { }
int gevrBeanAheadReady(const char *place) { (void)place; return 1; }
void gevrBeanImagesLate(void) { }
void gevrBeanImagesForgetLate(void) { }
/* gevr_bean_logic.c's readers, from the disk */
int gevrBeanFileThere(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != NULL; }
