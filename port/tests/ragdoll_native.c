/* Real adapter, mesh surgery, room ingestion and Jolt; synthetic game data only. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include "gevr_ragdoll_internal.h"
#include "bg.h"
#include "stan.h"
#include "model.h"
#include "gevr_bean.h"
#include "propobj.h"
#include "matrixmath.h"
#include "chrai.h"
#include "cheat.h"
#include "gevr_ragdoll.c"

/* the pose capture it takes from chr.c/model.c: none here */
void chrHandleJointPositioned(enum CHR_RENDER_PART bodypart, Mtxf *matrix) { (void)bodypart; (void)matrix; }
void (*g_ModelJointPositionedFunc)(enum CHR_RENDER_PART, Mtxf *);
ChrRecord *g_CurModelChr;
ModelRenderData D_8002CC6C;
void getsuboffset(Model *objinst, coord3d *offset) { (void)objinst; offset->x = offset->y = offset->z = 0; }
void setsuboffset(Model *objinst, coord3d *offset) { (void)objinst; (void)offset; }
f32 getsubroty(Model *objinst) { (void)objinst; return 0; }
void setsubroty(Model *model, f32 angle) { (void)model; (void)angle; }

/* the figures' get-up is the game's own animation (gevr_ragdoll_rise.c): test_figure_copies_play.py plays it */
int rdRisers(void) { return 0; }
void rdRisersReset(void) {}
Gfx *rdRisersDraw(Gfx *gdl, const Mtxf *view, int *drawn) { (void)view; (void)drawn; return gdl; }
int gevrRagdollRiserFade(unsigned serial, float solid) { (void)serial; (void)solid; return 0; }
int gevrRagdollRiserRemove(unsigned serial) { (void)serial; return 0; }
/* no scanned home here (gevr_ragdoll_house.c), no Diorama */
void rdHouseReset(void) {}
void rdHouseUpdate(void) {}
int rdHouseRoomWalled(int room) { (void)room; return 0; }
void rdHouseRooms(const unsigned char *include, unsigned char *nearby) { (void)include; (void)nearby; }
int rdHouseFigureRoom(int room) { (void)room; return 0; }
static int figuresLive;
int rdHouseFiguresLive(void) { return figuresLive; }
void rdHouseRestLog(unsigned serial, const float world[3], const char *how) { (void)serial; (void)world; (void)how; }
void rdHousePathLog(unsigned serial, float age, const float world[3]) { (void)serial; (void)age; (void)world; }
int rdHouseTestThrow(float v[3]) { (void)v; return 0; }
int vr_mr_active(void) { return 0; }

int VrRagdolls, VrDismemberment, VrBodiesStay, VrDismemberChance=40;
static int hordeOn;
int netHordeActive(void) { return hordeOn; }
static int packHeadChance, packHeadBursts;
int gevrModBloodEnabled(void) { return packHeadChance > 0; }
int gevrModBloodFirearm(int item) { return item == ITEM_WPPK; }
int gevrModBloodHeadChance(int body) { return body == BODY_Russian_Soldier ? packHeadChance : 0; }
void gevrModBloodHeadBurst(int room, const float point[3], const float direction[3])
{
    (void)room;
    assert(isfinite(point[0]) && isfinite(point[1]) && isfinite(point[2]));
    assert(direction[2] == 1.0f);
    ++packHeadBursts;
}
float VrDismemberDamage=2.0f; /* CE's defaults: the cut-rule checks are CE's */
s32 lvlGetCurrentStageToLoad(void) { return LEVELID_DAM; }
static float weaponDamage=1;
f32 gunItemGetDestructionAmount(ITEM_IDS item) { (void)item; return weaponDamage; }
f32 bondwalkItemGetForceOfImpact(ITEM_IDS item) { (void)item; return 1; }
static int roomsShown=1;
u8 getROOMID_isRendered(int room) { (void)room; return roomsShown; }
bool camIsPosInScreen(coord3d *pos,f32 margin) { (void)pos;(void)margin; return 1; }
s32 fogPositionIsVisibleThroughFog(coord3d *pos,f32 range) { (void)pos;(void)range; return 1; }
f32 getinstsize(Model *model) { (void)model; return 100; }
s32 g_GlobalTimer,g_gevrExtraPass;
uint32_t g_gevrInterpDrawView;   /* lv.c: the view drawn (gevr_interp.h gevrInterpFirstShow) */
stagesetup g_CurrentSetup;
static PropRecord *activeProps;
PropRecord *chrpropGetActiveTail(void) { return activeProps; }
ModelSkeleton skeleton_guard;
ModelRenderData D_8002CCBC;
static struct player players[8];
struct player *g_playerPointers[8];
static int playerCount=1;
s32 getPlayerCount(void) { return playerCount; }
static int mpRules;
s32 gevrMpRules(void) { return mpRules; }
s32 getPlayerPointerIndex(PropRecord *prop) { return prop->chr->chrnum; }
static Mtxf view,world;
Mtxf *currentPlayerGetViewToWorldMtxf(void) { return &world; }
Mtxf *camGetWorldToScreenMtxf(void) { return &view; }
static int drawn;
void subdraw(ModelRenderData *data,Model *model) {
    assert(model->datas && model->obj);
    for(int j=0;j<model->obj->numMatrices;j++)
        for(int k=0;k<16;k++)assert(isfinite(((float *)&model->render_pos[j].pos)[k]));
    drawn++;
}
static void *frameMemory[4096]; static int nframe;
void *dynAllocate(s32 bytes) { assert(nframe<4096); return frameMemory[nframe++]=calloc(1,bytes); }
static void frameFree(void) { while(nframe)free(frameMemory[--nframe]); }
void bondviewTransformManyPosToViewMatrix(RenderPosView *p,s32 n) { memset(p,0,(size_t)n*sizeof(*p)); }
Gfx *bgScissorCurrentPlayerViewDefault(Gfx *g) { return g; }
void sysLogPrintf(s32 level,const char *fmt,...) { (void)level; (void)fmt; }
void gevrBeanForgetWounds(Model *model) { (void)model; }
void gevrBeanCopyWounds(const Model *from, Model *to, size_t bytes) { (void)from; (void)to; (void)bytes; }
void gevrBeanSetCuts(const GevrBeanCuts *cuts) { (void)cuts; }
void gevrBeanAnchorAsDrawn(const float (*in)[4], float out[4][4]) { memcpy(out,in,16*sizeof(float)); }
static int dkMode,paintball;
bool cheatIsActive(CHEAT_ID cheat) { return (cheat==CHEAT_DK_MODE && dkMode) || (cheat==CHEAT_PAINTBALL && paintball); }
static int beanDraws;
u64 g_randomSeed=12345;
static int stains; static ModelNode *stainedNode; static s32 stainedPart;
void chrCreateBloodStain(Model *model,s32 part,ModelNode *node,coord3d *pos)
{ (void)model;(void)pos; stains++; stainedNode=node; stainedPart=part; g_randomSeed=99; }
f32 getjointsize(Model *model,ModelNode *node) { (void)model;(void)node; return 10; }
int gevrBeanDrawsModel(const void *header) { (void)header; return beanDraws; }
rgba_u8 gevrFloorShade(const rgba_u8 *shade, const void *header) { rgba_u8 none={0}; (void)header; return beanDraws ? none : *shade; }
void subcalcmatrices(ModelRenderData *pose,Model *model) { (void)pose; (void)model; assert(!"fixture must supply a pose"); }
void sub_GAME_7F073FC8(s32 alpha) { (void)alpha; }
/* gevrRagdollRender fogs a body as bgfog.c fogs a prop: no fog in these scenes */
s32 gevrFogDepthColor(f32 zDepth, rgba_f32 *color) { (void)zDepth; (void)color; return 2; }
/* and fades it by distance as chrRenderProp does: fully visible in these scenes */
f32 chrobjFogVisRangeRelated(PropRecord *prop, f32 size) { (void)prop; (void)size; return 1.0f; }
void lerp_rgba_s32_with_rgba_f32(rgba_s32 *dest, s32 enable, rgba_f32 *src) { (void)dest; (void)enable; (void)src; }
void modelApplyDistanceRelations(Model *m,ModelNode *n) { (void)m;(void)n; }
void modelApplyToggleRelations(Model *m,ModelNode *n) { (void)m;(void)n; }
void modelApplyReorderRelations(Model *m,ModelNode *n) { (void)m;(void)n; }
/* PRODUCTION_LOOKUPS */

StandTile *firststaninroom[139];
s32 getTileRoom(StandTile *tile) { return tile->room; }
float inv_level_scale=1;
s_room_info g_BgRoomInfo[MAXROOMCOUNT];
s32 g_MaxNumRooms=3;
static bg_room_data roomData[MAXROOMCOUNT];
bg_room_data *ptr_bgdata_room_fileposition_list=roomData;
bg_portal_data_entry *g_BgPortals;
float get_room_data_float1(void) { return 0.2f; }
void bgFindRoomsAlongSegment(coord3d *a,coord3d *b,u8 *initial,u8 *final,s32 *crossed,s32 *count,s32 cap)
{ (void)a;(void)b;(void)cap; memcpy(final,initial,8);crossed[0]=initial[0];*count=1; }
static void *floorStorage[2];
static void floors(void) {
    for(int room=1;room<=2;room++) {
        StandTile *tile=floorStorage[room-1]=calloc(1,8+4*8+8);
        tile->idhi=1;tile->room=room;tile->tail.half=0x4000;
        const int xz[4][2]={{-5000,-5000},{5000,-5000},{5000,5000},{-5000,5000}};
        for(int i=0;i<4;i++){tile->points[i].x=xz[i][0];tile->points[i].z=xz[i][1];tile->points[i].y=room==1?0:50;}
        firststaninroom[room]=tile;
    }
}

static void collisionChecks(void) {
    float from[3]={0,200,0},to[3]={0,-200,0},hit[3];
    assert(pdphysRaycast(from,to,hit,NULL,NULL));assert(fabsf(hit[1])<0.1f); /* excludes unrelated floor at 50 */
    assert(pdphysRaycastAnyRoom(from,to,hit,NULL,NULL));assert(fabsf(hit[1]-50)<0.1f);
    static Vtx vertices[12];static Gfx commands[10];
    const int xyz[8][3]={{40,0,-40},{40,40,-40},{40,40,40},{40,0,40},
        {-1000,6,-1000},{1000,6,-1000},{1000,6,1000},{-1000,6,1000}};
    for(int i=0;i<8;i++)for(int k=0;k<3;k++)vertices[i].v.ob[k]=xyz[i][k];
    /* A raised ledge no native floor covers (a cliff top) */
    const int ledge[4][3]={{300,400,300},{400,400,300},{400,400,400},{300,400,400}};
    for(int i=0;i<4;i++)for(int k=0;k<3;k++)vertices[8+i].v.ob[k]=ledge[i][k];
    Gfx *g=commands;gSPVertex(g++, (void *)0x04000000u,8,0);
    gSP1Triangle(g++,0,1,2,0);gSP1Triangle(g++,0,2,3,0);
    gSP1Triangle(g++,4,6,5,0);gSP1Triangle(g++,4,7,6,0);
    gSPDisplayList(g++,(void *)0x0e000000u); /* a called list: stepped over */
    gSPVertex(g++,(void *)(0x04000000u+8*sizeof(Vtx)),4,0);
    gSP1Triangle(g++,0,2,1,0);gSP1Triangle(g++,0,3,2,0);gSPEndDisplayList(g++);
    roomData[1].pos.x=10; /* room transform and 0.2 scale put the wall at x=250 */
    g_BgRoomInfo[1].vertices=vertices;g_BgRoomInfo[1].usize_point_index_binary=sizeof(vertices);
    g_BgRoomInfo[1].ptr_expanded_mapping_info=commands;g_BgRoomInfo[1].usize_primary_DL_binary=sizeof(commands);
    g_BgRoomInfo[1].model_bin_loaded=1;rdWorldUpdate();
    from[0]=100;from[1]=100;to[0]=400;to[1]=100;
    assert(pdphysRaycast(from,to,hit,NULL,NULL));assert(fabsf(hit[0]-250)<0.1f);
    float down[3]={100,200,100},below[3]={100,-200,100};
    assert(pdphysRaycast(down,below,hit,NULL,NULL));assert(fabsf(hit[1])<0.1f); /* native floor kept, render floor left out */
    float cliff[3]={(350+10)/0.2f,2500,350/0.2f},under[3]={(350+10)/0.2f,1000,350/0.2f};
    assert(pdphysRaycastAnyRoom(cliff,under,hit,NULL,NULL));assert(fabsf(hit[1]-2000)<0.1f); /* uncovered ground collides */
    g_BgRoomInfo[1].vertices=NULL;g_BgRoomInfo[1].model_bin_loaded=0;
    assert(pdphysRaycast(from,to,hit,NULL,NULL));assert(fabsf(hit[0]-250)<0.1f); /* copied, not borrowed */
}

static ModelNode headerNode,groups[15],dlNodes[15],headNode,thighBox;
static union ModelRoData headerRo,groupRo[15],dlRo[15],headRo,thighBoxRo;
static ModelFileHeader modelHeader,headHeader;
static Gfx lists[15][4]; static Vertex vertices[15][3];
static RenderPosView sourceMatrices[16];
static Model sourceModel; static PropRecord sourceProp; static ChrRecord sourceChr;
/* GoldenEye's guard joints 1-15 are CE's human parts 0-14 */
static const int parent[15]={-1,0,1,1,1,3,4,5,6,0,0,9,10,11,12};
static const float positions[15][3]={{0,100,0},{0,108,0},{0,150,0},{-20,145,0},{20,145,0},
 {-22,118,0},{22,118,0},{-24,92,0},{24,92,0},{-10,95,0},{10,95,0},
 {-10,55,0},{10,55,0},{-10,14,0},{10,14,0}};

static Mtxf identity(void) { Mtxf m={0};for(int i=0;i<4;i++)m.m[i][i]=1;return m; }
static void append(ModelNode *p,ModelNode *c) {
    c->Parent=p;
    ModelNode **last=&p->Child;while(*last)last=&(*last)->Next;*last=c;
}
static void sourceInit(void)
{
    memset(&sourceModel,0,sizeof(sourceModel));
    memset(&sourceChr,0,sizeof(sourceChr));
    memset(&sourceProp,0,sizeof(sourceProp));
    memset(&headerNode,0,sizeof(headerNode)); memset(groups,0,sizeof(groups)); memset(dlNodes,0,sizeof(dlNodes));
    sourceModel.obj=&modelHeader; sourceModel.datas=calloc(512,4); sourceModel.rwdatalen=512;
    sourceModel.scale=1; sourceModel.render_pos=sourceMatrices;
    modelHeader.RootNode=&headerNode; modelHeader.Skeleton=&skeleton_guard; modelHeader.numMatrices=16;
    headerNode.Opcode=MODELNODE_OPCODE_HEADER; headerNode.Data=&headerRo;
    headerRo.Header.RwDataIndex=0;headerRo.Header.MatrixIndex=0;
    sourceChr.prop=&sourceProp; sourceChr.model=&sourceModel; sourceChr.chrnum=0; sourceChr.shadecol.word=0xffffffff;
    sourceProp.chr=&sourceChr; sourceProp.type=PROP_TYPE_CHR; sourceProp.pos.y=100;
    memset(sourceProp.rooms,255,sizeof(sourceProp.rooms));sourceProp.rooms[0]=1;
    sourceMatrices[0].pos=identity();
    for(int i=0;i<15;i++) {
        groups[i].Opcode=MODELNODE_OPCODE_GROUP;groups[i].Data=&groupRo[i];
        groupRo[i].Group.JointID=i+1;
        for(int j=0;j<3;j++)groupRo[i].Group.MatrixIDs[j]=i+1;
        append(parent[i]<0?&headerNode:&groups[parent[i]],&groups[i]);
        dlNodes[i].Opcode=MODELNODE_OPCODE_DLCOLLISION;dlNodes[i].Data=&dlRo[i];append(&groups[i],&dlNodes[i]);
        sourceMatrices[i+1].pos=identity();memcpy(sourceMatrices[i+1].pos.m[3],positions[i],3*sizeof(float));
        dlRo[i].DisplayListCollisions.RwDataIndex=80+i*4;
        dlRo[i].DisplayListCollisions.numVertices=3;
        dlRo[i].DisplayListCollisions.Vertices=vertices[i];
        dlRo[i].DisplayListCollisions.Primary=lists[i];
        ModelRwData_DisplayList_CollisionRecord *rw=&modelGetNodeRwData(&sourceModel,&dlNodes[i])->DisplayListCollisions;
        rw->Vertices=vertices[i];rw->gdl=lists[i];
        memset(vertices[i],0,sizeof(vertices[i]));vertices[i][1].coord.x=3;vertices[i][2].coord.y=3;
        Gfx *g=lists[i];
        gSPMatrix(g++, (void *)(uintptr_t)(0x03000000u+(i+1)*sizeof(Mtx)), G_MTX_MODELVIEW|G_MTX_LOAD);
        gSPVertex(g++, (void *)0x04000000u, 3, 0);
        gSP1Triangle(g++,0,1,2,0);gSPEndDisplayList(g++);
    }
    /* The left thigh's hit box (HIT_LEFT_THIGH) */
    memset(&thighBox,0,sizeof(thighBox));thighBox.Opcode=MODELNODE_OPCODE_BBOX;thighBox.Data=&thighBoxRo;
    thighBoxRo.BoundingBox.ModelNumber=3;append(&groups[9],&thighBox);
    /* Attached head runtime data points inside the original model allocation. */
    memset(&headNode,0,sizeof(headNode));headNode.Opcode=MODELNODE_OPCODE_HEAD;headNode.Data=&headRo;
    headRo.HeadPlaceholder.RwDataIndex=64;append(&groups[2],&headNode);
    ModelRwData_HeadPlaceholderRecord *head=&modelGetNodeRwData(&sourceModel,&headNode)->HeadPlaceholder;
    headHeader.RootNode=NULL;headHeader.numRecords=4;head->ModelFileHeader=&headHeader;head->RwDatas=sourceModel.datas+400;
}
static int countBodies(void) { int n=0;for(int i=0;i<RD_BODIES;i++)n+=s_bodies[i].used;return n; }
static RdBody *newest(void) { RdBody *b=NULL;for(int i=0;i<RD_BODIES;i++)if(s_bodies[i].used && (!b || b->serial<s_bodies[i].serial))b=&s_bodies[i];return b; }
static void capture(int viewer)
{
    static int sequence;
    int x=(sequence%8)*250,z=(sequence/8%8)*250;sequence++;
    for(int i=0;i<15;i++) { sourceMatrices[i+1].pos=identity();memcpy(sourceMatrices[i+1].pos.m[3],positions[i],3*sizeof(float));sourceMatrices[i+1].pos.m[3][0]+=x;sourceMatrices[i+1].pos.m[3][2]+=z; }
    sourceProp.pos.x=x;sourceProp.pos.z=z;
    sourceChr.actiontype=ACT_STAND;players[0].bonddead=0;
    sourceProp.type=viewer?PROP_TYPE_VIEWER:PROP_TYPE_CHR;
    gevrRagdollNeedsPose(&sourceChr);
    sourceChr.actiontype=viewer?ACT_BONDMULTI:ACT_DIE;players[0].bonddead=viewer;
    gevrRagdollCapture(&sourceChr);
    assert(gevrRagdollSuppress(&sourceChr));
}

/* The Diorama's figures (gevrRagdollFigureMake): this ragdoll, Ragdolls on or off. Held by the
 * collar he hangs under it; let go he falls and lies on the floor, and stays there: he never
 * fades, and deaths never take his slot */
static void figureChecks(void)
{
    float feet[3],head[3],up[3],yaw;int still,deaths=0;
    VrRagdolls=0;VrBodiesStay=0;playerCount=1;
    gevrRagdollReset();
    for(int i=0;i<15;i++) { sourceMatrices[i+1].pos=identity();memcpy(sourceMatrices[i+1].pos.m[3],positions[i],3*sizeof(float)); }
    sourceProp.pos.x=sourceProp.pos.z=0;sourceChr.actiontype=ACT_STAND;sourceProp.type=PROP_TYPE_CHR;
    const unsigned s=gevrRagdollFigureMake(&sourceChr,1,6.0f);
    assert(s && pdphysIsReady() && countBodies()==1);
    assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
    assert(feet[1]<30 && head[1]>140 && up[1]>0.95f);   /* made as he stood */
    const float collar[3]={0,400,0};
    for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
    assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
    printf("figure held: feet %.0f %.0f %.0f head %.0f %.0f %.0f up %.2f\n",feet[0],feet[1],feet[2],head[0],head[1],head[2],up[1]);
    assert(fabsf(head[0])<30 && fabsf(head[2])<30 && head[1]>380 && head[1]<460);   /* the head at the collar */
    assert(feet[1]<300 && feet[1]>200 && up[1]>0.8f);   /* hanging under it */
    gevrRagdollFigureLetGo(s,600);
    for(int t=0;t<300;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
    assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
    printf("figure dropped: feet %.0f head %.0f up %.2f still %d\n",feet[1],head[1],up[1],still);
    assert(head[1]<90 && feet[1]>-5);   /* down on the floor */
    for(int t=0;t<900;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
    assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && countBodies()==1);   /* no fade at 5.5 s */
    {
        /* what he lands on besides the level: a palm's box 150 up, then the table's level (a
         * mesh) 100 up; each taken away, he falls on to the floor (owner, 2026-12-21: "the map
         * itself should provide a surface for the ragdoll toy models to fall and be placed onto") */
        const int room=1;
        const float half[3]={60,5,60},boxAt[3]={0,145,0},rot[4]={0,0,0,1};
        assert(gevrRagdollFigureBox(0,boxAt,rot,half,&room,1,0));
        for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
        gevrRagdollFigureLetGo(s,600);
        for(int t=0;t<300;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        float low;
        fprintf(stderr,"figure on the palm's box: feet %.0f %.0f %.0f head %.0f %.0f %.0f\n",feet[0],feet[1],feet[2],head[0],head[1],head[2]);
        /* a palm is narrower than he is tall: he lies across it, his head on its top (150) */
        assert(head[1]>150 && head[1]<190 && fabsf(head[0])<60 && fabsf(head[2])<60);
        assert(gevrRagdollFigureBox(0,NULL,NULL,NULL,NULL,0,0));
        for(int t=0;t<300;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && fmaxf(feet[1],head[1])<90);   /* the box gone: on the floor */
        /* the table's level: the level's own collision (room 2's floor, 50 up), shown half size
         * with that floor at 100 in his room ("All of its surfaces, all of its geometry should
         * interact with the rag dolls, just like their level does") */
        const float levelAt[3]={0,50,0},rot0[4]={0,0,0,1};
        float houseAt[3]={0,100,0},clip[10]={0,0, 1,0, 0,1, 1000, 0,300,300};   /* vr_mr_diorama_solid's */
        /* lifted first, then the view: what the table shows blocks him from below too */
        #define DROP_ON() do { \
            gevrRagdollFigureLevel(NULL,NULL,NULL,0,NULL,0,NULL,0); \
            for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); } \
            for(int t=0;t<10;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); } \
            gevrRagdollFigureLetGo(s,600); \
            for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); } \
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still)); \
            low=fminf(feet[1],head[1]); } while(0)
        float scale=0.5f;
        DROP_ON();
        fprintf(stderr,"figure on the table's level: feet %.0f %.0f %.0f head %.0f %.0f %.0f\n",feet[0],feet[1],feet[2],head[0],head[1],head[2]);
        assert(low>92 && low<135);   /* on room 2's floor, at 100 */
        {   /* Bond walks: the table shows another level spot, the same map; the floor stays put */
            float walkAt[3]={levelAt[0],levelAt[1]+100,levelAt[2]},walkTo[3]={houseAt[0],houseAt[1]+100*scale,houseAt[2]};
            for(int t=0;t<120;t++) { assert(gevrRagdollFigureLevel(walkAt,walkTo,rot0,scale,&room,1,clip,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
            low=fminf(feet[1],head[1]);
            fprintf(stderr,"figure as Bond walks: feet %.0f head %.0f\n",feet[1],head[1]);
            assert(low>92 && low<135);
        }
        for(int t=1;t<=60;t++) {   /* the table lifted 30 under him: he rides up with it */
            houseAt[1]=100+t*0.5f;
            assert(gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1);
        }
        for(int t=0;t<120;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        low=fminf(feet[1],head[1]);
        fprintf(stderr,"figure on the lifted level: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(low>122 && low<165);
        /* made anew smaller and lower (the table resized): he wakes and falls on to it, at 60 */
        scale=0.4f;houseAt[1]=60;
        for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        low=fminf(feet[1],head[1]);
        fprintf(stderr,"figure on the resized level: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(low>52 && low<95);
        /* a door or object of the level near him: its double on the table, 40 over the floor */
        const int room2=2;
        const float propHalf[3]={500,20,500},propAt[3]={0,150,0},propRot[4]={0,0,0,1};
        const int prop=pdphysPropCreateBox(propHalf);
        assert(prop>=0);pdphysPropMoveRot(prop,propAt,propRot,0);pdphysPropSetRooms(prop,&room2,1);pdphysPropSetOnTable(prop,1);
        scale=0.5f;houseAt[1]=100;
        DROP_ON();
        fprintf(stderr,"figure on the level's object: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(low>(100+0.5f*120)-8 && low<(100+0.5f*120)+45);   /* its top: 170 in the level, 160 here */
        pdphysPropDestroy(prop);   /* the object goes (a crate shot away): he wakes and falls to the floor */
        for(int t=0;t<60;t++) { g_GlobalTimer++;gevrRagdollTick(1); }   /* its double went with it, the view not yet told */
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        fprintf(stderr,"figure as the object went: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(fminf(feet[1],head[1])<135);
        for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        low=fminf(feet[1],head[1]);
        fprintf(stderr,"figure after the object went: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(low>92 && low<135);
        /* only where the table shows the level: its circle elsewhere, he falls past it */
        clip[0]=4000;
        DROP_ON();
        assert(fmaxf(feet[1],head[1])<90);
        clip[0]=0;
        /* the dollhouse cut under room 2's floor (50): not drawn, so not solid; he falls past it */
        clip[9]=40;
        DROP_ON();
        assert(fmaxf(feet[1],head[1])<90);
        clip[9]=300;
        /* another room's view: not his */
        const int otherRoom=2;
        for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
        gevrRagdollFigureLetGo(s,600);
        for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&otherRoom,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && fmaxf(feet[1],head[1])<60);
        /* the level shown lower than the room's own floor (a couch, a desk, the floor in the way
         * of it): he goes on down to the level */
        houseAt[1]=-60;
        DROP_ON();
        fprintf(stderr,"figure on the level under the room's floor: feet %.0f head %.0f\n",feet[1],head[1]);
        assert(low>-68 && fmaxf(feet[1],head[1])<20);
        /* outside its square the room's floor is there as ever */
        clip[0]=4000;
        DROP_ON();
        assert(low>-8);
        clip[0]=0;houseAt[1]=100;
        {
            /* held down in the level's floor as he is picked up: through it, whole, not hung up on
             * it (owner: "they stretch and are stuck to the map before the pluck out"); clear of
             * it he is solid; let go still in it, he is put on it, not left under it */
            const float into[3]={0,200,0};   /* his feet near 40, the floor at 100 */
            float at[3];
            gevrRagdollFigureLevel(NULL,NULL,NULL,0,NULL,0,NULL,0);
            for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,into,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
            gevrRagdollFigureLetGo(s,600);   /* and picked up there, the level round him */
            for(int t=0;t<90;t++) {
                assert(gevrRagdollFigureHold(s,into,NULL,1.0f/60));gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);
                g_GlobalTimer++;gevrRagdollTick(1);
            }
            RdBody *b=rdFigure(s);
            assert(pdphysRagdollIsGhost(b->handle));
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
            fprintf(stderr,"figure held in the level: feet %.0f head %.0f up %.2f\n",feet[1],head[1],up[1]);
            assert(up[1]>0.8f && feet[1]<70 && feet[1]>0 && head[1]-feet[1]>120);
            float straight=head[1]-feet[1];
            for(int t=0;t<60;t++) {   /* pulled out: as long as he was all the way */
                const float out[3]={0,200+t*4.0f,0};
                assert(gevrRagdollFigureHold(s,out,NULL,1.0f/60));gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);
                g_GlobalTimer++;gevrRagdollTick(1);
                pdphysRagdollGetPartPos(b->handle,b->body[1],at);
                assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
                assert(fabsf(at[1]-(out[1]-b->collardrop))<15 && fabsf(head[1]-feet[1]-straight)<25);   /* with the hand, unstretched */
            }
            for(int t=0;t<30;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            assert(!pdphysRagdollIsGhost(b->handle));
            gevrRagdollFigureLevel(NULL,NULL,NULL,0,NULL,0,NULL,0);
            for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,into,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
            gevrRagdollFigureLetGo(s,600);
            for(int t=0;t<30;t++) { assert(gevrRagdollFigureHold(s,into,NULL,1.0f/60));gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            gevrRagdollFigureLetGo(s,600);
            for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
            fprintf(stderr,"figure let go in the level: feet %.0f head %.0f\n",feet[1],head[1]);
            assert(fminf(feet[1],head[1])>90);
            /* a toy thirty centimetres tall falls as one: half a real metre (300 here) in 0.32 s,
             * not a giant's 0.78 s (owner: "the gravity and physics is way to floaty") */
            const float high[3]={0,700,0};
            for(int t=0;t<120;t++) { assert(gevrRagdollFigureHold(s,high,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
            gevrRagdollFigureLetGo(s,600);
            pdphysRagdollGetPartPos(b->handle,b->body[1],at);
            const float from=at[1];
            for(int t=0;t<19;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
            pdphysRagdollGetPartPos(b->handle,b->body[1],at);
            fprintf(stderr,"figure falling 0.32 s: %.0f units\n",from-at[1]);
            assert(from-at[1]>250 && from-at[1]<340);
        }
        /* Bond walks up a slope, a stair: the map sinks under a toy lying on it, too slowly to wake
         * him, and he was left lying in the air over it, up to 100 (17 cm of the room; owner,
         * 2026-12-21: "they rest on an invisible level floor above where the level map floor is").
         * He goes with it at any speed; sideways and turned too; and when it jumps */
        houseAt[1]=200;
        for(float sink=0.05f;sink<4;sink*=3) {
            houseAt[0]=houseAt[2]=0;houseAt[1]=200;DROP_ON();
            const float over=low-200,x0=feet[0];
            assert(over>-5 && over<35 && still);
            while(houseAt[1]>110) { houseAt[1]-=sink;houseAt[0]+=sink;gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            for(int t=0;t<120;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
            fprintf(stderr,"figure as the map sinks %.2f a tick: %.0f over it before, %.0f after\n",sink,over,fminf(feet[1],head[1])-houseAt[1]);
            assert(fabsf(fminf(feet[1],head[1])-houseAt[1]-over)<6);
            if(sink<0.4f)assert(fabsf(feet[0]-x0-houseAt[0])<8);   /* and stays on his spot of it */
        }
        {
            houseAt[0]=0;houseAt[1]=200;DROP_ON();
            const float over=low-200;
            houseAt[1]=350;   /* Bond taken elsewhere: all at once, up past him */
            for(int t=0;t<120;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
            fprintf(stderr,"figure as the map jumps: %.0f over it, was %.0f\n",fminf(feet[1],head[1])-350,over);
            assert(fabsf(fminf(feet[1],head[1])-350-over)<8);
            clip[0]=4000;     /* his spot of it no longer shown: he falls */
            for(int t=0;t<300;t++) { gevrRagdollFigureLevel(levelAt,houseAt,rot0,scale,&room,1,clip,1.0f/60);g_GlobalTimer++;gevrRagdollTick(1); }
            assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && fmaxf(feet[1],head[1])<90);
            clip[0]=0;houseAt[1]=100;
        }
        /* taken away under him: he falls */
        DROP_ON();
        assert(low>92);
        assert(gevrRagdollFigureLevel(NULL,NULL,NULL,0,NULL,0,NULL,0));
        for(int t=0;t<300;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && fmaxf(feet[1],head[1])<60);
        #undef DROP_ON
    }
    {
        /* the wrist twisted a quarter about the line he hangs on: he turns to it, still hanging
         * (owner: "they should follow my wrist twist") */
        for(int t=0;t<300;t++) { assert(gevrRagdollFigureHold(s,collar,NULL,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }   /* hung up again */
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        const float y0=yaw;
        float to=y0+1.5707963f,err;
        for(int t=0;t<180;t++) { assert(gevrRagdollFigureHold(s,collar,&to,1.0f/60));g_GlobalTimer++;gevrRagdollTick(1); }
        assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still));
        err=fmodf(yaw-to+31.415927f,6.2831853f); if(err>3.1415927f)err-=6.2831853f;
        fprintf(stderr,"figure twisted: yaw %.2f -> %.2f (to %.2f, off %.2f) up %.2f head %.0f\n",y0,yaw,to,err,up[1],head[1]);
        assert(fabsf(err)<0.25f && up[1]>0.8f && head[1]>380);
    }
    /* deaths with Ragdolls on fill every other slot, never his */
    VrRagdolls=1;VrBodiesStay=RD_BODIES;
    for(int i=0;i<RD_BODIES+4;i++)capture(0);
    for(int i=0;i<RD_BODIES;i++)deaths+=s_bodies[i].used && !s_bodies[i].figure;
    assert(gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && deaths==RD_BODIES-1);
    gevrRagdollFigureRemove(s);
    assert(!gevrRagdollFigurePose(s,feet,head,&yaw,up,&still) && countBodies()==RD_BODIES-1);
    gevrRagdollReset();assert(countBodies()==0);
    {
        /* Ragdolls off, the last figure put back: the world waits while another may be plucked
         * (the figures' house there, the Diorama on), not every room's mesh made again on each
         * pluck; with the Diorama off it goes, as before */
        VrRagdolls=0;figuresLive=1;
        const unsigned f=gevrRagdollFigureMake(&sourceChr,1,6.0f);
        assert(f && pdphysIsReady());
        gevrRagdollFigureRemove(f);
        for(int t=0;t<3;t++) { g_GlobalTimer++;gevrRagdollTick(1); }
        assert(pdphysIsReady() && countBodies()==0);
        /* a guard's body lying there as Ragdolls go off: his own body is drawn again, so the
         * ragdoll goes, whether a figure is out or not; the figure's stays */
        for(int out=0;out<2;out++) {
            VrRagdolls=1;capture(0);
            assert(countBodies()==1 && gevrRagdollSuppress(&sourceChr));
            const unsigned toy=out?gevrRagdollFigureMake(&sourceChr,1,6.0f):0;
            assert(countBodies()==1+out);
            VrRagdolls=0;g_GlobalTimer++;gevrRagdollTick(1);
            assert(countBodies()==out && pdphysIsReady());
            VrRagdolls=1;
            assert(!gevrRagdollSuppress(&sourceChr));   /* on again: nobody hidden with no body */
            VrRagdolls=0;
            if(toy)gevrRagdollFigureRemove(toy);
        }
        figuresLive=0;
        g_GlobalTimer++;gevrRagdollTick(1);
        assert(!pdphysIsReady());
        VrRagdolls=1;   /* as the checks after expect */
    }
}

static void capture_nocheck(void)
{
    sourceChr.actiontype=ACT_STAND;gevrRagdollNeedsPose(&sourceChr);
    sourceChr.actiontype=ACT_DIE;gevrRagdollCapture(&sourceChr);
}

static void packHeadBurstChecks(void)
{
    VrRagdolls = VrDismemberment = 1;
    sourceProp.type = PROP_TYPE_CHR;
    sourceChr.bodynum = BODY_Russian_Soldier;
    const float direction[3] = {0, 0, 1};
    packHeadChance = 100;
    sourceChr.actiontype = ACT_STAND;
    gevrRagdollNeedsPose(&sourceChr);
    sourceChr.actiontype = ACT_DIE;
    gevrRagdollNoteShotDeath(&sourceChr, HIT_HEAD, direction, ITEM_WPPK);
    gevrRagdollCapture(&sourceChr);
    RdBody *body = newest();
    assert(body && body->body[2] >= 0 && (body->cuts & (1u << body->body[2])));
    assert(gevrRagdollHidesHead(&body->model) && packHeadBursts == 1);
    gevrRagdollCapture(&sourceChr);
    assert(packHeadBursts == 1);

    capture(0);  /* a reused actor without a fatal head hit */
    assert(!gevrRagdollHidesHead(&newest()->model) && packHeadBursts == 1);
    sourceChr.chrflags |= CHRFLAG_COUNT_DEATH_AS_CIVILIAN;
    sourceChr.actiontype = ACT_STAND;
    gevrRagdollNeedsPose(&sourceChr);
    sourceChr.actiontype = ACT_DIE;
    gevrRagdollNoteShotDeath(&sourceChr, HIT_HEAD, direction, ITEM_WPPK);
    gevrRagdollCapture(&sourceChr);
    assert(!gevrRagdollHidesHead(&newest()->model) && packHeadBursts == 1);
    sourceChr.chrflags &= ~CHRFLAG_COUNT_DEATH_AS_CIVILIAN;
    packHeadChance = 0;
    gevrRagdollReset();
}

/* The CE tuning: skeleton table, shapes, hinges, cut rules, culling, layout check */
static void portChecks(void)
{
    VrRagdolls=1;VrBodiesStay=48;VrDismemberment=1;playerCount=1;
    capture(0);
    RdBody *b=newest();
    assert(b->count==11);
    for(int part=0;part<RD_SKEL;part++)
        assert((b->body[part]>=0)==(g_RdSkelHuman.hasbody[part]!=0));
    assert(b->owner[8]==b->body[5] && b->owner[9]==b->body[6]);   /* hands ride the forearms */
    assert(b->owner[14]==b->body[11] && b->owner[15]==b->body[12]); /* feet ride the shins */
    assert(fabsf(b->torso-42)<0.01f);
    pdphysRagdollPart parts[RD_PARTS];const float zero[3]={0};
    rdBuildParts(b,parts,zero);
    const float sc=42/RD_MASS_REFTORSO;
    assert(fabsf(parts[b->body[9]].mass-11.4f*sc*sc*sc)<1e-3f);
    assert(parts[b->body[0]].joint==PDPHYS_JOINT_NONE && parts[b->body[0]].parent==-1);
    for(int j=5;j<=12;j++) if(j==5 || j==6 || j==11 || j==12) assert(parts[b->body[j]].joint==PDPHYS_JOINT_HINGE);
    assert(parts[b->body[3]].joint==PDPHYS_JOINT_SWINGTWIST && parts[b->body[9]].joint==PDPHYS_JOINT_SWINGTWIST);
    assert(parts[b->body[2]].shape==PDPHYS_SHAPE_SPHERE && fabsf(parts[b->body[2]].radius-42*0.26f)<1e-3f);
    assert(parts[b->body[11]].footradius>0 && parts[b->body[11]].footb[1]<parts[b->body[11]].foota[1]+1);
    /* A knee whose Y runs across the leg (PD's animated frames): CE's hinge
     * about local Y, bending one way only, ~140 degrees */
    Mtxf knee=b->skelInitial[11];
    memset(knee.m,0,sizeof(float)*12);knee.m[0][1]=-1;knee.m[1][0]=1;knee.m[2][2]=1;
    b->skelInitial[11]=knee;rdBuildParts(b,parts,zero);
    pdphysRagdollPart *shin=&parts[b->body[11]];
    assert(shin->joint==PDPHYS_JOINT_HINGE && shin->axis[0]==1 && shin->axis[1]==0);
    assert(fabsf(shin->limits[0]+0.05f)<1e-4f && fabsf(shin->limits[1]-2.45f)<1e-4f);
    /* Weapon damage: KF7-class shots never cut, magnum-class about 40% */
    int cuts=0;weaponDamage=1;
    for(int i=0;i<200;i++)cuts+=rdCutForHit(b,b->body[9],ITEM_AK47)>=0;
    assert(!cuts);
    weaponDamage=2;
    for(int i=0;i<1000;i++)cuts+=rdCutForHit(b,b->body[9],ITEM_RUGER)>=0;
    assert(cuts>300 && cuts<500);
    for(int i=0;i<200;i++){assert(rdCutForHit(b,b->body[9],ITEM_FIST)<0);assert(rdCutForHit(b,b->body[9],ITEM_SHOTGUN)<0);}
    for(int i=0;i<200;i++)assert(rdCutForHit(b,b->body[1],ITEM_RUGER)<0); /* the chest needs a split-the-waist hit */
    weaponDamage=100;cuts=0;
    for(int i=0;i<200;i++){int c=rdCutForHit(b,b->body[1],ITEM_GOLDENGUN);assert(c<0 || c==b->body[1]);cuts+=c>=0;}
    assert(cuts>0);
    VrDismemberment=0;for(int i=0;i<200;i++)assert(rdCutForHit(b,b->body[9],ITEM_GOLDENGUN)<0);VrDismemberment=1;
    weaponDamage=1;
    /* Shotgun volleys: all on one leg cuts at the hip nearest the body, two limbs never */
    const int leg[3]={11,9,11},limbs[3]={11,9,5},torso[2]={9,1};
    cuts=0;for(int i=0;i<500;i++){int c=rdVolleyCut(b,leg,3);assert(c<0 || c==b->body[9]);cuts+=c>=0;}
    assert(cuts>100 && cuts<300);
    for(int i=0;i<200;i++){assert(rdVolleyCut(b,limbs,3)<0);assert(rdVolleyCut(b,torso,2)<0);}
    /* Hitparts map through the model's BBOX nodes, hands to forearms */
    b->hitskel[9]=7;assert(rdSkelForHit(b,9)==5); /* HIT_LEFT_HAND */
    /* Cut limits: no hands or feet bodies, never the pelvis */
    assert(!rdCut(b,b->body[0]));
    /* Drawn only while one of its rooms is drawn */
    unsigned serialBefore=newest()->serial;
    Gfx *g=calloc(16384,sizeof(Gfx));
    roomsShown=0;gevrRagdollTick(0);drawn=0;gevrRagdollRender(g);assert(drawn==0);frameFree();
    roomsShown=1;drawn=0;gevrRagdollRender(g);assert(drawn>=1);frameFree();free(g);
    /* CE's blasts: a guard killed by one is thrown up and away; bodies
     * already down within reach lose up to two joints to it */
    sourceChr.actiontype=ACT_STAND;gevrRagdollNeedsPose(&sourceChr);
    coord3d centre={{0}};centre.x=sourceProp.pos.x+60;centre.y=60;centre.z=sourceProp.pos.z;
    gevrRagdollExplosionChr(&sourceChr,&centre,280,1);
    sourceChr.actiontype=ACT_DIE;gevrRagdollCapture(&sourceChr);
    RdBody *thrown=newest();
    assert(gevrRagdollSuppress(&sourceChr) && thrown->serial>serialBefore);
    float before[3],after[3];pdphysRagdollGetPartPos(thrown->handle,thrown->root,before);
    for(int i=0;i<6;i++){g_GlobalTimer++;gevrRagdollTick(1);}
    pdphysRagdollGetPartPos(thrown->handle,thrown->root,after);
    assert(after[1]>before[1]+5 && after[0]<before[0]); /* up, and away from the centre */
    int blastcuts=0;
    for(int n=0;n<20;n++) {
        capture(0);RdBody *body=newest();
        coord3d at;memcpy(at.f,body->joints[body->body[1]].m[3],sizeof(at.f));
        gevrRagdollBlast(&at,280,1);
        int pieces=0;for(int i=0;i<body->count;i++)pieces+=(body->cuts>>i)&1;
        assert(pieces<=2);
        for(int i=0;i<body->count;i++)if(body->cuts&(1u<<i))assert(g_RdSkelHuman.cutradius[body->skel[i]]>0);
        blastcuts+=pieces;
    }
    assert(blastcuts>0);
    VrDismemberment=0;capture(0);{RdBody *body=newest();coord3d at;memcpy(at.f,body->joints[0].m[3],sizeof(at.f));
        gevrRagdollBlast(&at,280,1);assert(!body->cuts);}VrDismemberment=1;
    /* CE's mesh caps: a shoulder stitched to the chest by a shared rim gets a
     * cap on each side that follows the rim, not a disc */
    capture(0);{
        RdBody *body=newest();
        static const int ring[8][2]={{0,6},{4,4},{6,0},{4,-4},{0,-6},{-4,-4},{-6,0},{-4,4}};
        const int owners[2]={2,4};const float centres[2][3]={{-15,140,0},{-25,140,0}};
        for(int side=0;side<2;side++) {
            RdMesh *m=NULL;
            for(int i=0;i<body->nmeshes;i++)if(body->meshes[i].owner==owners[side])m=&body->meshes[i];
            assert(m);
            const float *origin=body->bind[owners[side]].m[3];
            Vertex *v=rdAlloc(body,9*sizeof(Vertex));Gfx *g=rdAlloc(body,10*sizeof(Gfx)),*g0=rdAlloc(body,10*sizeof(Gfx));
            for(int k=0;k<3;k++)v[0].coord.AsArray[k]=(s16)(centres[side][k]-origin[k]);
            for(int i=0;i<8;i++){const float w[3]={-20,145.0f+ring[i][0],(float)ring[i][1]};
                for(int k=0;k<3;k++)v[1+i].coord.AsArray[k]=(s16)(w[k]-origin[k]);}
            Gfx *c=g;gSPVertex(c++,(void *)0x04000000u,9,0);
            for(int i=0;i<8;i++)gSP1Triangle(c++,0,1+i,1+(i+1)%8,0);
            gSPEndDisplayList(c++);
            memcpy(g0,g,10*sizeof(Gfx));
            Vertex *orig=rdAlloc(body,9*sizeof(Vertex));memcpy(orig,v,9*sizeof(Vertex));
            m->commands=g;m->originalCommands=g0;m->ncommands=10;m->original=orig;m->rw->Vertices=v;m->nvertices=9;
        }
        assert(rdCut(body,body->body[3]));
        assert(body->ncaps==2 && body->ndiscs==0);
        for(int i=0;i<2;i++)assert(body->caps[i].numedges==8);
        Gfx *gl=calloc(16384,sizeof(Gfx));drawn=0;gevrRagdollRender(gl);assert(drawn>=1);frameFree();free(gl);
        assert(rdCut(body,body->body[9]) && body->ncaps>=4);
        const int n64caps=body->ncaps,n64discs=body->ndiscs;
        assert(n64discs<n64caps && !body->capsbean);
        /* Bean draws its own skin: CE's discs, both sides of each cut */
        beanDraws=1;rdBuildCaps(body);beanDraws=0;
        assert(body->ndiscs==4 && body->ncaps==4 && body->capsbean);
        /* Cut under Bean, then drawn under the N64 art (a live art-set switch): its own caps
         * again at the draw, not Bean's bare discs (owner's headset test, 2026-12-21) */
        gl=calloc(16384,sizeof(Gfx));gevrRagdollRender(gl);frameFree();free(gl);
        assert(body->ncaps==n64caps && body->ndiscs==n64discs && !body->capsbean);
        /* and back under Bean: the discs its rims cover */
        beanDraws=1;gl=calloc(16384,sizeof(Gfx));gevrRagdollRender(gl);frameFree();free(gl);beanDraws=0;
        assert(body->ndiscs==4 && body->ncaps==4 && body->capsbean);
        /* Bean's rims: closed only within CE's reach of their cut, 1.6 cut
         * radii from the joint on that side - not a cuff down the arm */
        const int cut=body->body[3],m=body->primary[cut];
        const float reach=g_RdSkelHuman.cutradius[body->skel[cut]]*body->torso*1.6f;
        Mtxf w,inv;rdMul(&body->offset[m],&body->joints[body->owner[m]],&w);assert(rdInverse(&w,&inv));
        for(int test=0;test<3;test++) {
            const int far=test==1,childside=test<2;
            s16 (*rim)[2][3]=rdAlloc(body,8*sizeof(*rim));
            for(int e=0;e<8;e++)for(int s=0;s<2;s++) {
                float p[3];memcpy(p,body->joints[cut].m[3],sizeof(p));
                p[0]+=far?reach*2:0;p[1]+=4*cosf((e+s)*0.785398f);p[2]+=4*sinf((e+s)*0.785398f);
                rdTransform(&inv,p,1);
                for(int k=0;k<3;k++)rim[e][s][k]=(s16)roundf(p[k]);
            }
            const int piece=cut+1,other=rdPiece(body,body->parent[cut]);
            body->nbean=0;
            gevrRagdollBeanCap(&body->model,m,(const s16 (*)[2][3])rim,8,childside?piece:other,childside?other:piece);
            assert(body->nbean==!far);
            /* near, it is fanned from the cut's joint */
            if(!far)assert(body->bean[0].cut==cut && body->bean[0].hashub);
            /* An arc along a piece no cut joins to this one (the thigh's: a
             * coat's skirt goes with it) is closed wherever it is, and fanned
             * from this piece's own cut, the way to the other - not from its
             * own middle, which left a ring round an open middle */
            body->nbean=0;
            gevrRagdollBeanCap(&body->model,m,(const s16 (*)[2][3])rim,8,piece,body->body[9]+1);
            assert(body->nbean==1 && body->bean[0].cut==cut && body->bean[0].hashub);
        }
        /* One opening of two cuts (the coat's bottom with both thighs off):
         * its rim's two halves, each fanned from its own joint, meet at two
         * points, and a triangle from each across the joints closes the
         * diamond left between them. None when the two fan from one joint. */
        {
            static const s16 left[2][2][3]={{{0,0,10},{-10,0,0}},{{-10,0,0},{0,0,-10}}};
            static const s16 right[2][2][3]={{{1,0,10},{10,0,0}},{{10,0,0},{0,1,-10}}};   /* the shared points a unit off */
            body->nbean=2;
            body->bean[0].matrix=body->bean[1].matrix=m; body->bean[0].piece=body->bean[1].piece=0;
            body->bean[0].hashub=body->bean[1].hashub=1;
            body->bean[0].rim=left; body->bean[0].nedges=2; body->bean[1].rim=right; body->bean[1].nedges=2;
            body->bean[0].hub[0]=-4; body->bean[0].hub[1]=body->bean[0].hub[2]=0;
            body->bean[1].hub[0]=4; body->bean[1].hub[1]=body->bean[1].hub[2]=0;
            s16 points[8][3];
            assert(rdBeanBridges(body,0,1,points,8)==2);
            assert(points[0][2]==10 && points[1][2]==-10);
            body->bean[1].hub[0]=-4;
            assert(rdBeanBridges(body,0,1,points,8)==0);
            body->bean[1].hub[0]=4; body->bean[1].piece=3;
            assert(rdBeanBridges(body,0,1,points,8)==0);   /* another piece's rim */
        }
        body->nbean=0;
    }
    /* A shot body bleeds where it was hit: the hit box of that part, the
     * game's random sequence put back; the paint survives a later cut */
    capture(0);{
        RdBody *body=newest();
        assert(body->hitskel[3]==9 && body->nbbox==1);
        float hit[3],dir[3]={1,0,0};
        memcpy(hit,body->joints[body->body[9]].m[3],sizeof(hit));
        stains=0;g_randomSeed=12345;
        rdStain(body,body->body[3],hit,dir);assert(!stains); /* no box on the arm */
        rdStain(body,body->body[9],hit,dir);
        assert(stains==1 && stainedNode==&thighBox && stainedPart==3 && g_randomSeed==12345);
        body->meshes[0].rw->Vertices[0].a=77;
        assert(rdCut(body,body->body[3]));
        assert(body->meshes[0].rw->Vertices[0].a==77);
    }
    /* Another rig layout keeps its death animation */
    groupRo[5].Group.JointID=0;
    unsigned serial=newest()->serial;
    (void)serialBefore;
    capture_nocheck();
    assert(newest()->serial==serial && !gevrRagdollSuppress(&sourceChr));
    groupRo[5].Group.JointID=6;
    gevrRagdollReset();
    puts("PASS: CE human skeleton (11 bodies, hands/feet riding), masses, hinges, damage/chance/shotgun/blast cut rules, blast throws, room culling, layout fallback");
}

#include "ragdoll_movers_test.inc.h"

/* A cut piece comes to rest and sleeps (rdPiecesRest): on this flat floor a
 * lone forearm or head kept a steady 6 units/s roll for good. A push still
 * moves it. */
static void cutPiecesRest(void)
{
    static const int skel[2]={6,2};   /* a forearm, the head */
    const int dismember=VrDismemberment,players=playerCount;
    VrRagdolls=1;VrBodiesStay=RD_BODIES;VrDismemberment=1;playerCount=1;
    for(int n=0;n<2;n++) {
        capture(0);
        RdBody *b=newest();
        const int piece=b->body[skel[n]];
        float a[3],c[3];
        assert(rdCut(b,piece));
        if (skel[n]==2) {
            /* Moving just the severed head cannot drag the jet off the torso. */
            coord3d before, after;
            int room = 0;
            unsigned serial = gevrRagdollWound(&sourceChr,0,HIT_HEAD,&before,&room);
            assert(serial==b->serial);
            b->joints[piece].m[3][0] += 500;
            assert(gevrRagdollWound(NULL,serial,HIT_HEAD,&after,&room)==serial);
            assert(!memcmp(before.f,after.f,sizeof(before.f)));
            b->joints[piece].m[3][0] -= 500;
        }
        for(int t=0;t<60*15;t++){g_GlobalTimer++;gevrRagdollTick(1);}
        pdphysRagdollGetPartPos(b->handle,piece,a);
        for(int t=0;t<60*5;t++){g_GlobalTimer++;gevrRagdollTick(1);}
        pdphysRagdollGetPartPos(b->handle,piece,c);
        assert(pdphysRagdollIsAsleep(b->handle));
        assert(fabsf(a[0]-c[0])+fabsf(a[1]-c[1])+fabsf(a[2]-c[2])<0.01f);
        /* Rocking in place by a little more than the rest stray, every tick
         * (a cut forearm in a headset log: 10 units/s, 2.5 units off), the
         * piece still goes to sleep: within RD_SHAKE_REACH for RD_SHAKE_TIME */
        const float wake[3]={0,0,0};
        pdphysRagdollAddVelocity(b->handle,piece,wake);
        assert(!pdphysRagdollIsAsleep(b->handle));
        float base[3];
        memcpy(base,b->joints[piece].m[3],sizeof(base));
        int ticks=0;
        for(;ticks<90 && !pdphysRagdollIsAsleep(b->handle);ticks++) {
            b->joints[piece].m[3][0]=base[0]+((ticks/2)%2 ? -2.5f : 2.5f);
            rdRest(b,1.0f/60,0);
        }
        memcpy(b->joints[piece].m[3],base,sizeof(base));
        assert(pdphysRagdollIsAsleep(b->handle) && ticks<90);
        /* Moving on steadily (a roll, a slide) it stays awake: no step turns
         * back. It starts out of RD_SHAKE_REACH, or the rocking it slept from
         * puts it straight back to sleep. */
        pdphysRagdollAddVelocity(b->handle,piece,wake);
        b->awake=0;
        for(ticks=0;ticks<90;ticks++) {
            b->joints[piece].m[3][0]=base[0]+20.0f+ticks*1.0f;
            rdRest(b,1.0f/60,0);
        }
        assert(!pdphysRagdollIsAsleep(b->handle));
        /* Shaking wider than RD_SHAKE_REACH, every step turned back (a limb a
         * grenade launcher threw, on the headset), soon after it fell: asleep
         * within a window or two (RD_JITTER_*), long before RD_SHAKE_LATE */
        b->awake=0;
        for(ticks=0;ticks<90 && !pdphysRagdollIsAsleep(b->handle);ticks++) {
            b->joints[piece].m[3][0]=base[0]+(ticks%2 ? -15.0f : 15.0f);
            rdRest(b,1.0f/60,0);
        }
        memcpy(b->joints[piece].m[3],base,sizeof(base));
        assert(pdphysRagdollIsAsleep(b->handle) && ticks<=62);
        const float push[3]={0,0,300};
        pdphysRagdollAddVelocity(b->handle,piece,push);
        for(int t=0;t<10;t++){g_GlobalTimer++;gevrRagdollTick(1);}
        pdphysRagdollGetPartPos(b->handle,piece,a);
        assert(fabsf(a[2]-c[2])>1.0f);
        gevrRagdollReset();
    }
    VrDismemberment=dismember;playerCount=players;
}

/* DK Mode: the head's sphere 4x and the arms' capsules 2.5x, as chr.c draws them */
static void dkModeSizes(void)
{
    float normal[RD_SKEL],dk[RD_SKEL];
    VrRagdolls=1;VrBodiesStay=RD_BODIES;
    for(int pass=0;pass<2;pass++) {
        dkMode=pass;
        capture(0);
        RdBody *b=newest();
        assert(b->dk==pass);
        for(int j=0;j<RD_SKEL;j++)(pass?dk:normal)[j]=b->body[j]>=0 ? b->radius[b->body[j]] : 0;
        gevrRagdollReset();
    }
    dkMode=0;
    assert(fabsf(dk[2]-normal[2]*4)<1e-3f && fabsf(dk[3]-normal[3]*2.5f)<1e-3f && fabsf(dk[6]-normal[6]*2.5f)<1e-3f);
    assert(dk[1]==normal[1] && dk[9]==normal[9]);   /* chest, thigh as they were */
}

/* Multiplayer: a body lying still turns solid (CE Resting Bodies Turn Solid):
 * shots no longer push it or cut it, and it moves again when let go */
static void mpBodiesTurnSolid(void)
{
    const int dismember=VrDismemberment;
    VrRagdolls=1;VrBodiesStay=RD_BODIES;VrDismemberment=1;mpRules=1;
    capture(0);
    RdBody *b=newest();
    for(int t=0;t<60*10 && !b->solid;t++){g_GlobalTimer++;gevrRagdollTick(1);}
    assert(b->solid && pdphysRagdollIsAsleep(b->handle));
    float a[3],c[3];
    pdphysRagdollGetPartPos(b->handle,b->root,a);
    const float push[3]={0,0,300};
    pdphysRagdollAddVelocity(b->handle,-1,push);
    for(int t=0;t<30;t++){g_GlobalTimer++;gevrRagdollTick(1);}
    pdphysRagdollGetPartPos(b->handle,b->root,c);
    assert(fabsf(a[2]-c[2])<0.01f && !rdCut(b,b->body[3]));
    rdUnsolid(b,"the test");
    assert(!b->solid);
    pdphysRagdollAddVelocity(b->handle,-1,push);
    for(int t=0;t<10;t++){g_GlobalTimer++;gevrRagdollTick(1);}
    pdphysRagdollGetPartPos(b->handle,b->root,c);
    assert(fabsf(a[2]-c[2])>1.0f);
    gevrRagdollReset();
    /* solo bodies never turn solid */
    mpRules=0;capture(0);b=newest();
    for(int t=0;t<60*10;t++){g_GlobalTimer++;gevrRagdollTick(1);}
    assert(!b->solid);
    gevrRagdollReset();
    VrDismemberment=dismember;
}

/* Paintball Mode: each cut a paint colour, never black; blood without it */
static void paintballCuts(void)
{
    const int dismember=VrDismemberment;
    VrRagdolls=1;VrBodiesStay=RD_BODIES;VrDismemberment=1;
    capture(0);
    RdBody *b=newest();
    assert(rdCut(b,b->body[3]) && b->cutpaint[b->body[3]]==0);
    paintball=1;
    for(int n=0;n<24;n++) {
        const u32 c=rdPaintColour();
        assert((c&0xff)==0xff && (c&0xffffff00u));
        for(int k=1;k<4;k++){const u32 x=(c>>(k*8))&255;assert(x==0 || x==255);}
    }
    assert(rdCut(b,b->body[4]) && b->cutpaint[b->body[4]]!=0);
    paintball=0;
    gevrRagdollReset();
    VrDismemberment=dismember;
}

int main(void)
{
    view=world=identity();for(int i=0;i<8;i++)g_playerPointers[i]=&players[i];
    sourceInit();floors();
    packHeadBurstChecks();
    movingCollisionChecks();
    guardLiftChecks();
    portChecks();VrDismemberment=VrRagdolls=0;fflush(stdout);
    assert(!gevrRagdollNeedsPose(&sourceChr));assert(!pdphysIsReady());
    VrRagdolls=1;VrBodiesStay=RD_BODIES;
    cutPiecesRest();
    dkModeSizes();
    paintballCuts();
    mpBodiesTurnSolid();
    for(int mode=1;mode<=8;mode*=2) {
        playerCount=mode;
        for(int i=0;i<RD_BODIES+2;i++) { capture(mode>1);assert(countBodies()==(i<RD_BODIES?i+1:RD_BODIES)); }
        for(int tick=0;tick<120;tick++) { g_GlobalTimer++;gevrRagdollTick(1); }
        for(int i=0;i<RD_BODIES;i++)for(int part=0;part<s_bodies[i].count;part++) {
            float p[3];pdphysRagdollGetPartPos(s_bodies[i].handle,part,p);
            assert(isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) && p[1]>-2 && p[1]<300);
        }
        RdBody *b=newest();unsigned serial=b->serial;
        gevrRagdollCapture(&sourceChr);assert(newest()->serial==serial); /* extra view cannot duplicate a death */
        ModelRwData_HeadPlaceholderRecord *h=&modelGetNodeRwData(&b->model,&headNode)->HeadPlaceholder;
        assert(h->RwDatas==b->model.datas+400 && h->RwDatas!=sourceModel.datas+400);
        assert(b->meshes[0].rw->Vertices!=vertices[0]);
        float age=b->age;Mtxf pose=b->joints[0];
        for(int i=0;i<10;i++)gevrRagdollTick(0);
        assert(b->age==age && !memcmp(&b->joints[0],&pose,sizeof(pose)));
        gevrRagdollForgetChr(&sourceChr); /* network actor slot freed/reused */
        assert(countBodies()==RD_BODIES);
        VrBodiesStay=12;gevrRagdollTick(1);assert(countBodies()==12);
        VrBodiesStay=48;for(int i=0;i<20;i++)capture(mode>1);assert(countBodies()==RD_BODIES); /* an old 48: the cap */
        VrBodiesStay=RD_BODIES;
        gevrRagdollReset();assert(countBodies()==0 && !pdphysIsReady());
    }
    /* Horde keeps a dozen whatever Bodies stay says */
    playerCount=1;hordeOn=1;
    for(int i=0;i<20;i++) { capture(0);assert(countBodies()==(i<RD_HORDE_BODIES?i+1:RD_HORDE_BODIES)); }
    hordeOn=0;gevrRagdollReset();assert(countBodies()==0);
    figureChecks();
    playerCount=1;capture(0);
    RdBody *b=newest();
    collisionChecks();
    float rest,ms;int steps;
    assert(pdphysSelfTest(&rest,&steps,&ms));assert(rest>19 && rest<22);
    assert(!gevrRagdollModelCut(&b->model));
    assert(!rdCut(b,0)); /* pelvis stays joined */
    /* Make a shoulder's triangle reference its parent's matrix, as a native seam does. */
    RdMesh *mesh=&b->meshes[3];
    mesh->originalCommands[0].words.w1=0x03000000u+2*sizeof(Mtx);
    assert(rdCut(b,3));assert(!rdCut(b,3));
    assert((mesh->commands[0].words.w1&0xffffff)==4*sizeof(Mtx));
    float p[3]={3,4,5},normal[3]={0,1,0};
    assert(gevrRagdollRemap(&b->model,4,2,p,normal)==4);
    float expected[3]={3,4,5};rdTransform(&b->bind[2],expected,1);
    rdTransform(&b->bind[4],p,1);
    for(int k=0;k<3;k++)assert(fabsf(p[k]-expected[k])<1e-4f);
    Gfx *g=calloc(16384,sizeof(Gfx));drawn=0;
    gevrRagdollRender(g);assert(drawn==1);frameFree();
    view.m[3][0]=200;gevrRagdollRender(g);frameFree();free(g);view=identity();
    /* A moving door touching a body (propobj.c sub_GAME_7F0448A8) fades it in half a
     * second; the others stay. Its parts are read in world units, once. */
    capture(0);
    {
        RdBody *d=newest();
        const int doorBody=(int)(d-s_bodies), kept=countBodies();
        coord3d parts[GEVR_RAGDOLL_PARTS_MAX];
        assert(d!=b && gevrRagdollBodies()==RD_BODIES);
        const int n=gevrRagdollBodyParts(doorBody,parts,GEVR_RAGDOLL_PARTS_MAX);
        assert(n==d->count && n>0);
        for(int i=0;i<n;i++)assert(parts[i].f[0]==d->joints[i].m[3][0] && parts[i].f[1]==d->joints[i].m[3][1]);
        /* a leg cut off is not the body a door fades: only the biggest piece's parts */
        assert(d->body[9]>=0 && rdCut(d,d->body[9]));
        assert(gevrRagdollBodyParts(doorBody,parts,GEVR_RAGDOLL_PARTS_MAX)==n-2);
        gevrRagdollDoorFade(doorBody);
        assert(!gevrRagdollBodyParts(doorBody,parts,GEVR_RAGDOLL_PARTS_MAX));
        for(int i=0;i<15;i++){g_GlobalTimer++;gevrRagdollTick(1);}
        assert(d->used && d->alpha>0 && d->alpha<255);
        for(int i=0;i<30;i++){g_GlobalTimer++;gevrRagdollTick(1);}
        assert(!d->used && countBodies()==kept-1 && b->used);
        VrRagdolls=0;assert(!gevrRagdollBodies());VrRagdolls=1;
    }
    VrBodiesStay=0;
    for(int i=0;i<340;i++){g_GlobalTimer++;gevrRagdollTick(1);}
    assert(!countBodies());
    capture(0);VrRagdolls=0;gevrRagdollTick(1);
    assert(!pdphysIsReady() && !gevrRagdollSuppress(&sourceChr));
    for(int i=0;i<3;i++)gevrRagdollTick(0);
    assert(!s_garbage);free(sourceModel.datas);for(int i=0;i<2;i++)free(floorStorage[i]);frameFree();
    puts("PASS: real Jolt; 1/2/4/8-player deaths; 12/24 bodies (an old 48 capped); pause, duplicate views, actor reuse, private heads/vertices, cuts, affine remap, draw, fade and teardown");
    return 0;
}
