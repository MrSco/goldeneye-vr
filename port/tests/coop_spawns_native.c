#include "net_core.h"
#include "net_coop.h"
#include "game/gevr_ally.h"
#include "net_ally.h"
#include "net_horde.h"
#include "net_protocol.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/model.h"
#include "game/stan.h"
#include "aicommands2.h"
#include "system.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* INSERT_TYPES */
#define SLOTS 96
#define GUARDS 40
typedef struct {
    ChrRecord slots[SLOTS];
    PropRecord props[SLOTS];
    Model models[SLOTS];
    coord3d positions[SLOTS];
    f32 yaw[SLOTS];
    u8 guns[SLOTS][2];
    u32 generation[SLOTS];
    CoopSent sent[COOP_MAX_SLOTS];
    CoopPuppet puppet[COOP_MAX_SLOTS];
    s16 local_of[COOP_MAX_SLOTS], host_of[COOP_MAX_SLOTS];
    bool spawned[COOP_MAX_SLOTS];
    s32 spawn_flags[COOP_MAX_SLOTS];
    struct { bool valid; } ai[COOP_MAX_SLOTS];
    CoopSpawn pending[COOP_PENDING_SPAWNS];
    int pending_count, allocations;
    bool await_remap;
    ChrRecord *ally;
    GevrAllyState ally_state;
    u64 last_send;
    u32 sequence;
} World;
static World worlds[4], *world;
#define s_sent (world->sent)
#define s_puppet (world->puppet)
#define s_local_of (world->local_of)
#define s_host_of (world->host_of)
#define s_spawned (world->spawned)
#define s_spawn_flags (world->spawn_flags)
#define s_ai (world->ai)
#define s_pending_spawn (world->pending)
#define s_pending_spawns (world->pending_count)
#define s_await_remap (world->await_remap)
#define s_last_send_us (world->last_send)
#define s_state_seq (world->sequence)
#define COOP_LOG(...) ((void)0)

ChrRecord *g_ChrSlots, *g_ActiveChrs;
s32 g_NumChrSlots=SLOTS, g_ActiveChrsCount, g_GlobalTimer, g_ClockTimer;
struct player *g_CurrentPlayer;
int VrFastReinforcements;
static bool host_fast;
static bool horde;
static u64 now=1000000;
static ModelAnimation animation;
static StandTile tile;
static struct { u8 data[1100]; u32 size; int reliable; } packets[1024];
static int packet_count;
void sysLogPrintf(int level,const char *format,...) {}

bool netIsActive(void) { return true; }
bool netIsHost(void) { return world==&worlds[0]; }
int netCoopActive(void) { return 1; }
int netHordeActive(void) { return horde; }
unsigned gevrHordeGuardId(const ChrRecord *chr) { return chr ? world->generation[chr-g_ChrSlots] : 0; }
uint64_t gevrHordeGuardToken(const ChrRecord *chr) {
    unsigned id=horde?(gevrAllyIs((ChrRecord *)chr)?GEVR_ALLY_HORDE_ID:gevrHordeGuardId(chr)):0;
    return id ? ((uint64_t)7<<32)|id : 0;
}
int gevrHordeTokenCurrent(uint64_t token) { return (token>>32)==7 && (u32)token; }
void gevrHordeSetGuardId(ChrRecord *chr,unsigned id) { world->generation[chr-g_ChrSlots]=id==GEVR_ALLY_HORDE_ID?0:id; }
void gevrHordeDecorateGuard(ChrRecord *chr,s32 body) {(void)chr;(void)body;}
int gevrCoopHostGuards(void) { return netIsHost(); }
int gevrCoopFastReinforcements(void) { return host_fast; }
int netGetLocalSlot(void) { return (int)(world-worlds); }
s32 getPlayerCount(void) { return 4; }
/* none of the Diorama's copies here (gevr_toys.c) */
#define GEVR_TOY_SLOTS 0
s32 gevrToyThinks(void) { return FALSE; }
s32 gevrBodyRetireForAi(ChrRecord *chr) { return FALSE; } /* online corpses use ordinary cleanup */
void gevrModGuardSpawned(ChrRecord *chr) { (void)chr; } /* gevr_modgame.c: a mod's guard_spawned */
u64 sysGetMicroseconds(void) { return now; }
void netAllyHostTick(void) {}
void gevrPlayerDropTick(void) {}   /* gevr_weapondrop.c: Drop weapon's host tick (#409) */
void netAllySend(int slot) {}
s32 gevrAllyIs(ChrRecord *chr) { return chr && chr==world->ally && chr->model && chr->chrnum==world->ally_state.identity; }
void gevrAllyGetState(GevrAllyState *state) { *state=world->ally_state; }
void gevrAllyApplyState(const GevrAllyState *state) { assert(gevrAllyStateValid(state)); world->ally_state=*state; }
void gevrAllyAttach(ChrRecord *chr, u32 flags) {
    if (!(flags & GEVR_ALLY_SPAWN_FLAG)) return;
    world->ally=chr; chr->maxdamage=40.0f*world->ally_state.health*.01f;
    if(world->ally_state.invincible)chr->chrflags|=CHRFLAG_INVINCIBLE;
}
static void coopHostMission(u64 t) {}
static void coopHostDropIn(u64 t) {}
static void coopCinemaHostTick(u64 t) {}
static void coopHostPokes(void) {}   /* Mario Characters' pokes: not in this test */
static void coopHostClock(u64 t) {}
static void coopBehindLockTick(void) {}
static void coopHeldDoorTick(void) {}
static void coopHostGuardShots(void) {}
static void coopGunHostTick(void) {}

static void select_world(int index) { world=&worlds[index];g_ChrSlots=world->slots; }
static int model_slot(Model *model) { return (int)(model-world->models); }
static ChrRecord *make_chr(int slot,int id)
{
    ChrRecord *chr=&world->slots[slot];memset(chr,0,sizeof(*chr));
    world->generation[slot]=0;
    chr->chrnum=id;chr->model=&world->models[slot];chr->prop=&world->props[slot];
    chr->prop->chr=chr;chr->prop->type=PROP_TYPE_CHR;chr->prop->stan=&tile;
    chr->bodynum=1;chr->headnum=2;chr->fadealpha=255;chr->maxdamage=100;
    chr->actiontype=ACT_STAND;chr->model->anim=&animation;chr->model->speed=1;
    return chr;
}
static void reset_world(int index,int parent_slot)
{
    select_world(index);memset(world,0,sizeof(*world));
    world->ally_state=(GevrAllyState){0,0,1,100,100,0,0,-1};
    for(int i=0;i<COOP_MAX_SLOTS;i++)s_local_of[i]=s_host_of[i]=-1;
    ChrRecord *parent=make_chr(parent_slot,5);parent->chrflags=CHRFLAG_CLONE;
    s_local_of[0]=parent_slot;s_host_of[parent_slot]=0;
}
s32 chrGetNumFree(void) { int n=0;for(int i=0;i<SLOTS;i++)if(!g_ChrSlots[i].model)n++;return n; }
PropRecord *chrAllocate(Model *header,coord3d *pos,f32 angle,StandTile *stan,AIRecord *list)
{
    for(int i=0;i<SLOTS;i++)if(!g_ChrSlots[i].model) {
        ChrRecord *chr=make_chr(i,5000+i);chr->prop->pos=*pos;world->positions[i]=*pos;
        world->yaw[i]=angle;chr->ailist=list;world->allocations++;return chr->prop;
    }
    assert(!"allocator called with no free slot");return NULL;
}
Model *retrieve_header_for_body_and_head(s32 body,s32 head,u32 flags) { return &world->models[0]; }
StandTile *stanFindTileBelowPos(coord3d *pos,u8 *rooms,f32 *height) { *height=0;return &tile; }
void chrpropActivateThisFrame(PropRecord *prop) {}
void chrpropEnable(PropRecord *prop) {}
void chrStopFiring(ChrRecord *chr) {}
void chrlvMergeKneelToStand(ChrRecord *chr,f32 merge) {}
void chrDetectRooms(ChrRecord *chr) {}
void chrUpdateAnim(ChrRecord *chr,s32 ticks) {}
void modelTickAnim(Model *model,s32 ticks,s32 update) {}
void modelSetAnimation(Model *model,ModelAnimation *anim,s32 flip,f32 frame,f32 speed,f32 merge) {
    model->anim=anim;model->gunhand=flip;model->animframe1=frame;model->speed=speed;
}
void modelSetAnimSpeed(Model *model,f32 speed,f32 merge) { model->speed=speed; }
void getsuboffset(Model *model,coord3d *pos) { *pos=world->positions[model_slot(model)]; }
void setsuboffset(Model *model,coord3d *pos) { world->positions[model_slot(model)]=*pos; }
f32 getsubroty(Model *model) { return world->yaw[model_slot(model)]; }
void setsubroty(Model *model,f32 angle) { world->yaw[model_slot(model)]=angle; }
void subcalcpos(Model *model) {}
s32 walkTilesBetweenPoints_NoCallback(StandTile **stan,f32 x,f32 z,f32 nx,f32 nz) { return TRUE; }
/* the guards' sounds on a guest (chraction.c): gunshots asked for, and falls */
static int shots_asked, falls_heard;
static u8 sound_rate;   /* the held gun's: 0 a shot at a time, else an automatic's */
void sub_GAME_7F02BFE4(ChrRecord *chr,s32 hand,s32 firing) {
    if (!firing || (sound_rate && (chr->hidden & CHRHIDDEN_FIRE_TRACER))) return;   /* as the game's: once a flag */
    chr->hidden |= CHRHIDDEN_FIRE_TRACER;
    shots_asked++;
}
u8 bondwalkItemGetSoundTriggerRate(ITEM_IDS item) { return sound_rate; }
void gevrPuppetDied(ChrRecord *chr) { falls_heard++; }
void gevrBodyThuds(ChrRecord *chr) {}
void chrSetFiring(ChrRecord *chr,s32 hand,s32 firing) {}
static u16 coopAnimId(const ModelAnimation *anim) { return anim ? 1 : NET_CHR_NO_ANIM; }
static ModelAnimation *coopAnimById(u16 id) { return id==1 ? &animation : NULL; }
static u8 coopWeaponOf(ChrRecord *chr,s32 hand) { return world->guns[chr-g_ChrSlots][hand]; }
static void coopSyncHand(ChrRecord *chr,s32 hand,u8 item,bool dying) { world->guns[chr-g_ChrSlots][hand]=item; }
/* the guns are only numbers here, but guard_beams' puppets hold them: a tracer leaves a gun */
static bool guns_held;
static PropRecord held_gun;
PropRecord *chrGetEquippedWeaponProp(ChrRecord *chr,GUNHAND hand) {
    return guns_held && world->guns[chr-g_ChrSlots][hand] ? &held_gun : NULL;
}
f32 chrlvGetSubrotySideback(ChrRecord *chr) { return 0.0f; }
/* gunfire.c: the beams the puppets made, one each */
static struct { ChrRecord *chr; int hand; ITEM_IDS item; coord3d from, to; } beams_made[64];
static int beams_count;
void CapBeamLengthAndDecideIfRendered(BeamRecord *beam,ITEM_IDS item,coord3d *from,coord3d *to) {
    assert(beams_count<64);
    for(int i=0;i<SLOTS;i++)for(int hand=0;hand<2;hand++)if(beam==&g_ChrSlots[i].beams[hand]) {
        beams_made[beams_count].chr=&g_ChrSlots[i];beams_made[beams_count].hand=hand;
        beams_made[beams_count].item=item;beams_made[beams_count].from=*from;beams_made[beams_count++].to=*to;
        return;
    }
    assert(!"a beam that is no body's");
}
PropRecord *chrGiveWeapon(ChrRecord *chr,s32 model,ITEM_IDS item,s32 flags) { return NULL; }
void propweaponSetDual(WeaponObjRecord *left,WeaponObjRecord *right) {}
PropRecord *hatCreateForChr(ChrRecord *chr,s32 model,u32 flags) { return NULL; }
AIRecord *ailistFindById(s32 id) { return NULL; }
s32 chraiGetAIListID(AIRecord *list,s32 *global) { return -1; }
static s32 chraiGoToLabel(void *list,s32 offset,u8 label) { return 1000+label; }
static void coopWriteSpawn(struct netbuf *,ChrRecord *,s32,AIRecord *,s32);
void netCoopBroadcast(const unsigned char *data,unsigned int size,int reliable) {
    assert(netIsHost() && packet_count<1024 && size<=1100);
    memcpy(packets[packet_count].data,data,size);packets[packet_count].size=size;
    packets[packet_count++].reliable=reliable;
}

/* INSERT_LOOKUPS */
/* INSERT_NETWORK */

PropRecord *chrSpawnAtChr(ChrRecord *self,s32 body,s32 head,s32 id,AIRecord *list,s32 flags)
{
    assert(netIsHost());
    if(chrGetNumFree()<3)return NULL;
    PropRecord *prop=chrAllocate(NULL,&self->prop->pos,0,&tile,list);
    gevrCoopChrSpawned(prop->chr,list,flags);return prop;
}
static s32 run_ai(ChrRecord *ChrEntityp,void *AiListp)
{
    s32 Offset=0;switch(*(u8 *)AiListp) {
        /* INSERT_AI_EXISTENCE */
        /* INSERT_AI_CLONE */
    }return Offset;
}
static bool gone(ChrRecord *parent) {
    AiIFChrDoesNotExistRecord ai={.cmd=AI_IFChrDoesNotExist,.CHR_NUM=(u8)CHR_CLONE,.GOTOLABEL=7};
    return run_ai(parent,&ai)==1007;
}
static void spawn(ChrRecord *parent) {
    AiTRYCloningChrRecord ai={.cmd=AI_TRYCloningChr,.CHR_NUM=(u8)CHR_SELF,.AI_LIST_ID=0,.GOTOLABEL=7};
    assert(run_ai(parent,&ai)==1007);
}
static void receive_all(int client)
{
    select_world(client);
    for(int i=0;i<packet_count;i++) {
        struct netbuf b;netbufStartReadData(&b,packets[i].data,packets[i].size);
        assert(netbufReadU32(&b)==GEVR_NET_MAGIC && netbufReadU16(&b)==GEVR_NET_VERSION);
        u8 type=netbufReadU8(&b);assert(netbufReadU8(&b)==0);
        if(type==NET_MSG_CHR_SPAWN) { assert(packets[i].reliable);coopReceiveSpawn(&b); }
        else { assert(type==NET_MSG_CHR_STATE && !packets[i].reliable);coopReceiveStates(&b); }
        assert(!b.error);
    }
}
static void compare(int client)
{
    select_world(client);assert(world->allocations==GUARDS);
    for(int h=1;h<=GUARDS;h++) {
        ChrRecord *chr=coopLocalChr(h), *original=&worlds[0].slots[h];assert(chr && chr->model);
        assert(chr->chrnum==original->chrnum && netCoopHostSlotOf(chr-g_ChrSlots)==h);
        netCoopPuppetTick(chr,1);
        assert(chr->prop->pos.x==original->prop->pos.x && chr->prop->pos.z==original->prop->pos.z);
        assert(chr->fadealpha==original->fadealpha && chr->damage==original->damage);
        assert(chr->model->anim==original->model->anim && chr->model->animframe1==original->model->animframe1);
        assert(world->guns[chr-g_ChrSlots][0]==worlds[0].guns[h][0]);
    }
}
static void horde_generations(void)
{
    reset_world(0,0);reset_world(1,0);horde=true;
    select_world(0);packet_count=0;
    ChrRecord *first=make_chr(1,5001);gevrHordeSetGuardId(first,1);
    gevrCoopChrSpawned(first,NULL,0);now+=2000000;netCoopHostTick();
    receive_all(1);
    int oldstate=-1;
    for(int i=0;i<packet_count;i++)if(packets[i].data[6]==NET_MSG_CHR_STATE)oldstate=i;
    assert(oldstate>=0);
    u8 stale[1100];u32 stale_size=packets[oldstate].size;
    memcpy(stale,packets[oldstate].data,stale_size);
    select_world(0);packet_count=0;
    ChrRecord *second=make_chr(1,5002);gevrHordeSetGuardId(second,2);
    gevrCoopChrSpawned(second,NULL,0);now+=2000000;netCoopHostTick();
    receive_all(1);
    ChrRecord *replacement=coopLocalChr(1);
    assert(replacement && gevrHordeGuardId(replacement)==2 && replacement->chrnum==5002);
    struct netbuf b;netbufStartReadData(&b,stale,stale_size);b.rp=8;
    coopReceiveStates(&b);
    assert(!b.error && s_puppet[1].st.generation==(((u64)7<<32)|2));
    /* Repeated reliable roster records preserve the replacement identity. */
    int allocations=world->allocations;receive_all(1);
    assert(world->allocations==allocations && gevrHordeGuardId(coopLocalChr(1))==2);
    /* Removal cancels a new generation queued behind an older local body. */
    for(int i=0;i<SLOTS;i++)if(!g_ChrSlots[i].model)make_chr(i,20000+i);
    select_world(0);packet_count=0;
    second=make_chr(1,5003);gevrHordeSetGuardId(second,3);gevrCoopChrSpawned(second,NULL,0);
    receive_all(1);assert(s_pending_spawns==1);
    u8 removed[16];struct netbuf out={.data=removed,.size=sizeof(removed)};
    netbufStartWrite(&out);netbufWriteU16(&out,1);netbufWriteU64(&out,((u64)7<<32)|3);netbufWriteU8(&out,0);
    netbufStartReadData(&b,removed,out.wp);coopReceiveRemove(&b);
    assert(!b.error && s_pending_spawns==0 && gevrHordeGuardId(coopLocalChr(1))==2);
    horde=false;
    puts("PASS: Horde slot reuse rejects delayed states, duplicate roster spawns and removed pending generations");
}
static void companion_packets(void)
{
    for(int mode=0;mode<2;mode++) {
        horde=mode;
        for(int c=0;c<4;c++)reset_world(c,c*3);
        select_world(0);packet_count=0;
        ChrRecord *ally=make_chr(1,6001);ally->bodynum=BODY_Natalya_Jungle_Fatigues;
        ally->headnum=HEAD_Natalya_Jungle_Fatigues;
        world->ally=ally;world->ally_state=(GevrAllyState){1,7,2,250,200,1,1,6001};
        gevrCoopChrSpawned(ally,NULL,GEVR_ALLY_SPAWN_FLAG|0x10);
        assert(packet_count==1 && packets[0].size==57 && packets[0].reliable);
        for(int c=1;c<4;c++) {
            receive_all(c);
            ChrRecord *copy=coopLocalChr(1);
            assert(copy && gevrAllyIs(copy) && copy->maxdamage==100 && (copy->chrflags&CHRFLAG_INVINCIBLE));
            assert(world->ally_state.damage==200 && world->ally_state.weapon==7 && world->allocations==1);
            assert(gevrHordeGuardId(copy)==0); // companion never belongs to a wave
            receive_all(c);assert(world->allocations==1);
        }
        reset_world(3,9);receive_all(3);assert(gevrAllyIs(coopLocalChr(1)) && world->allocations==1);
    }
    horde=false;
    puts("PASS: campaign/Horde companion spawn packets include host settings atomically; three client slot maps, late join, duplicate roster and wave identity isolation");
}
/* a guard's shot on the host makes its tracer there (chraction.c, gevrCoopGuardBeam): its hit
 * goes out once with his next state, and each client's puppet makes the same tracer from its gun */
static void guard_beams(void)
{
    reset_world(0,0);reset_world(1,0);
    select_world(0);packet_count=0;
    for(int h=1;h<=24;h++) {
        ChrRecord *chr=make_chr(h,7000+h);chr->prop->pos=(coord3d){100.0f*h,0,500};world->guns[h][0]=ITEM_AK47;
        world->guns[h][1]=h==3?ITEM_AK47:0;gevrCoopChrSpawned(chr,NULL,0);
    }
    now+=2000000;netCoopHostTick();receive_all(1);
    select_world(1);guns_held=true;beams_count=0;
    for(int h=1;h<=24;h++)netCoopPuppetTick(coopLocalChr(h),1);
    assert(beams_count==0); /* no shot, no tracer */
    /* guard 2's right gun and guard 3's both: the host's next states carry each hit once */
    select_world(0);packet_count=0;
    coord3d hit2={-40,20,3000}, hit3r={50,60,-700}, hit3l={51,61,-701};
    gevrCoopGuardBeam(&g_ChrSlots[2],GUNRIGHT,&hit2);
    gevrCoopGuardBeam(&g_ChrSlots[3],GUNRIGHT,&hit3r);gevrCoopGuardBeam(&g_ChrSlots[3],GUNLEFT,&hit3l);
    now+=2000000;netCoopHostTick();assert(packet_count>=1);
    u8 sent[1100];u32 sent_size=packets[0].size;memcpy(sent,packets[0].data,sent_size);
    receive_all(1);
    select_world(1);beams_count=0;
    for(int h=1;h<=24;h++)netCoopPuppetTick(coopLocalChr(h),1);
    assert(beams_count==3);
    for(int i=0;i<3;i++) {
        ChrRecord *chr=beams_made[i].chr;
        int h=netCoopHostSlotOf(chr-g_ChrSlots);assert(h==2 || h==3);
        int left=beams_made[i].hand==GUNLEFT;assert(!left || h==3);
        coord3d want=h==2?hit2:left?hit3l:hit3r;
        assert(beams_made[i].item==ITEM_AK47 && !memcmp(&beams_made[i].to,&want,sizeof(want)));
        /* no gun on screen yet: 30 above him and 10 to that hand's side, as the host's */
        assert(beams_made[i].from.y==chr->prop->pos.y+30.0f);
        assert(beams_made[i].from.x==chr->prop->pos.x+(left?10.0f:-10.0f));
    }
    /* the next states, with no new shot: no tracer */
    select_world(0);packet_count=0;now+=2000000;netCoopHostTick();receive_all(1);
    select_world(1);beams_count=0;
    for(int h=1;h<=24;h++)netCoopPuppetTick(coopLocalChr(h),1);
    assert(beams_count==0);
    /* a packet cut short in a tracer's hit is not taken at all, not even its whole states */
    {
        u32 seq_before=s_puppet[1].seq;
        struct netbuf b;netbufStartReadData(&b,sent,sent_size-4);b.rp=8;
        coopReceiveStates(&b);assert(s_puppet[1].seq==seq_before);
    }
    /* every guard firing both guns at once: the packets stay in budget and every hit arrives */
    select_world(0);packet_count=0;
    for(int h=1;h<=24;h++) {
        world->guns[h][1]=ITEM_AK47;
        for(int hand=0;hand<2;hand++)gevrCoopGuardBeam(&g_ChrSlots[h],hand,&(coord3d){h,hand,9});
    }
    /* 24 states of 76 bytes: the old packet's budget (13 + 20 x 52) holds 13 of them */
    now+=2000000;netCoopHostTick();assert(packet_count==2);
    for(int i=0;i<packet_count;i++)assert(packets[i].size<=16+NET_CHR_STATES_PER_PACKET*NET_CHR_STATE_BYTES);
    receive_all(1);
    select_world(1);beams_count=0;
    for(int h=1;h<=24;h++)netCoopPuppetTick(coopLocalChr(h),1);
    assert(beams_count==48);
    for(int i=0;i<48;i++) {
        int h=netCoopHostSlotOf(beams_made[i].chr-g_ChrSlots);
        assert(beams_made[i].to.x==h && beams_made[i].to.y==beams_made[i].hand && beams_made[i].to.z==9);
    }
    guns_held=false;
    puts("PASS: guards' tracers: the host's hits go out once with their states, each client's puppet makes them from its gun; each once, cut packets and 48 at once");
}
/* what a guest hears of the host's guards (owner, 2026-12-23: only each one's first shot) */
static void guard_sounds(void)
{
    reset_world(0,0);reset_world(1,0);
    select_world(0);packet_count=0;
    ChrRecord *chr=make_chr(1,7001);chr->prop->pos=(coord3d){100,0,500};world->guns[1][0]=ITEM_AK47;
    gevrCoopChrSpawned(chr,NULL,0);
    now+=2000000;netCoopHostTick();receive_all(1);
    select_world(1);guns_held=true;shots_asked=falls_heard=0;
    netCoopPuppetTick(coopLocalChr(1),1);
    assert(shots_asked==0);
    for(int rate=0;rate<=4;rate+=4)for(int burst=1;burst<=3;burst++) {
        select_world(0);packet_count=0;chr->firecount[GUNRIGHT]++;
        now+=2000000;netCoopHostTick();receive_all(1);
        select_world(1);sound_rate=rate;shots_asked=0;
        for(int t=0;t<10;t++)netCoopPuppetTick(coopLocalChr(1),1);
        /* an automatic is asked for all through its fire, burst after burst; another gun once a shot */
        assert(shots_asked==(rate?10:1));
    }
    /* he stops, then falls: heard to fall once, not again as he goes from dying to dead */
    static const s32 ends[]={ACT_STAND,ACT_DIE,ACT_DIE,ACT_DEAD};
    for(int i=0;i<4;i++) {
        select_world(0);packet_count=0;chr->actiontype=ends[i];
        now+=2000000;netCoopHostTick();receive_all(1);
        select_world(1);shots_asked=0;
        netCoopPuppetTick(coopLocalChr(1),1);
        assert(shots_asked==0 && falls_heard==(i>0));
    }
    guns_held=false;
    puts("PASS: guards' sounds: an automatic is heard as long as it fires, burst after burst, another gun once a shot, and a fall once");
}
int main(void)
{
    reset_world(0,0);reset_world(1,0);reset_world(2,7);reset_world(3,3);
    select_world(1);for(int i=1;i<SLOTS;i++)make_chr(i,20000+i); /* old corpses still occupying slots */
    select_world(0);host_fast=false;ChrRecord *parent=&g_ChrSlots[0];spawn(parent);assert(!gone(parent));
    host_fast=true;
    for(int i=1;i<GUARDS;i++) { assert(gone(parent));spawn(parent); }
    assert(chrFindById(parent,(u8)CHR_CLONE)==&g_ChrSlots[GUARDS]);
    host_fast=false;assert(!gone(parent)); /* host's live Off choice stops further reinforcements */
    for(int c=1;c<4;c++)receive_all(c);
    select_world(1);assert(s_pending_spawns==GUARDS && world->allocations==0);
    for(int i=1;i<SLOTS;i++)g_ChrSlots[i].model=NULL;
    coopRetrySpawns();assert(s_pending_spawns==0 && world->allocations==GUARDS);
    select_world(0);packet_count=0;
    for(int h=1;h<=GUARDS;h++) {
        ChrRecord *chr=&g_ChrSlots[h];chr->prop->pos=(coord3d){1000+h*10,0,800+h*10};
        chr->model->animframe1=20+h;chr->fadealpha=200;chr->damage=25;world->guns[h][0]=ITEM_SNIPERRIFLE;
    }
    netCoopHostTick();assert(packet_count>=2); /* burst crosses the 24-state packet boundary */
    for(int c=1;c<4;c++) {receive_all(c);compare(c);}
    /* A late join starts with a different local layout and gets the final roster IDs. */
    reset_world(3,5);select_world(0);packet_count=0;
    for(int h=1;h<=GUARDS;h++)gevrCoopChrIdentityChanged(&g_ChrSlots[h]);
    now+=2000000;netCoopHostTick();receive_all(3);compare(3);
    receive_all(3);compare(3); /* repeated roster/identity records never duplicate guards */
    puts("PASS: 40 host AI reinforcements on three clients, final IDs, distinct slot maps, reliable spawns, deferred burst, state/animation/damage, late join and duplicate roster");
    horde_generations();
    companion_packets();
    guard_beams();
    guard_sounds();
    return 0;
}
