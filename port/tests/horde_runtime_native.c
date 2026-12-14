/* Run the real Horde adapter against synthetic Archives pads and actors. */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <bondaicommands.h>
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/bondhead.h"
#include "game/bondinv.h"
#include "game/gun.h"
#include "game/objecthandler.h"
#include "game/loadobjectmodel.h"
#include "game/stan.h"
#include "net_horde.h"
#include "game/gevr_ally.h"
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include "gevr_bot.h"
#include "gevr_arena.h"

struct stagesetup g_CurrentSetup;
/* The arena adapter is linked too; these campaign fixtures already have paths. */
struct { s32 stanfile; StandTile *ptr_firstroom; } *stan_prefix;
StandTile *standTileStart;
u8 list_of_tilesizes[16];
void getTileMidPoint(StandTile *t,coord3d *p) {(void)t;*p=(coord3d){0};}
f32 level_scale = 1.0f;   /* stan.c: setup units are world units here */
f32 stanGetPositionYValue(StandTile *t,f32 x,f32 z) {(void)t;(void)x;(void)z;return 0;}
ObjectRecord *setupGetPtrToCommandByIndex(s32 index) {(void)index;return NULL;}
void getTileEdgePoints(StandTile *t,s32 e,coord3d *a,coord3d *b) {(void)t;(void)e;*a=*b=(coord3d){0};}
void *mempAllocBytesInBank(u32 size,u8 bank) {(void)bank;return calloc(1,size);}
void sysFatalError(const char *fmt,...) {(void)fmt;abort();}
s32 gevrMpRules(void) {return 0;}
int netRoundFullMap(void) {return 0;}
void gevrBotNavForget(void) {}
/* gevr_house_setup.c: no house in these runs (port/tests/test_house_horde.py plays one) */
s32 gevrHouseSetupPadCount(void) {return 0;}
s32 gevrHouseHordePads(s32 *floorPads,s32 maxFloor,s32 *spawnPads,s32 maxSpawn,s32 *spawnCount,
                       s32 *insidePads,s32 maxInside,s32 *insideCount)
{(void)floorPads;(void)maxFloor;(void)spawnPads;(void)maxSpawn;(void)insidePads;(void)maxInside;*spawnCount=*insideCount=0;return 0;}
void gevrHouseGuardCameIn(s32 pad) {(void)pad;}
s32 gevrHouseWindowPad(s32 pad) {(void)pad;return 0;}
s32 gevrHouseSpawnPadShut(s32 pad) {(void)pad;return 0;}
/* the house's off-stage way round (gevr_horde.c hordeHouseOffstage): house rounds only */
void sub_GAME_7F03D058(PropRecord *p,bool unset) {(void)p;(void)unset;assert(0);}
bool chrAdjustPosForSpawn(coord3d *pos,StandTile **stan,f32 facing,bool b) {(void)pos;(void)stan;(void)facing;(void)b;assert(0);return 0;}
void setsubroty(Model *m,f32 angle) {(void)m;(void)angle;assert(0);}
void setsuboffset(Model *m,coord3d *pos) {(void)m;(void)pos;assert(0);}
void chrDetectRooms(ChrRecord *chr) {(void)chr;assert(0);}
/* the house's stations (gevr_house_station.c, step 6): no house here */
s32 gevrHouseHordeStations(s32 startPad,s32 *box,s32 boxCount,s32 *wall,s32 wallCount)
{(void)startPad;(void)box;(void)boxCount;(void)wall;(void)wallCount;return 0;}
s32 gevrHouseStationWorld(s32 pad,f32 out[3],f32 *yaw,s32 *kind) {(void)pad;(void)out;(void)yaw;(void)kind;return 0;}
u32 gevrHouseStationRevision(void) {return 0;}
s32 gevrHouseStationGrabbable(s32 pad,const f32 hand[3]) {(void)pad;(void)hand;return 0;}
void gevrHouseStationCarry(s32 pad,const f32 hand[3]) {(void)pad;(void)hand;}
void gevrHouseStationLetGo(s32 pad) {(void)pad;}
void gevrHouseStationTestMove(void) {}
/* a joiner takes the host's house start (gevr_horde.c hordeHostStart): no house, so no start */
s32 gevrHouseSetupFirstPad(void) {return 0;}
int gevrHouseLevelNetStart(void) {return -1;}
int gevrHouseLevelDoorsJoined(void) {return 0;}
s32 gevrHouseHeadWorld(f32 out[3]) {(void)out;return 0;}
int gevrHouseLevelIsRoom(int room) {(void)room;return 0;}
s32 gevrHouseJoinedEntries(s32 room,s32 *pads,s32 capacity) {(void)room;(void)pads;(void)capacity;return 0;}
void gevrTeleportPlace(const coord3d *pos,StandTile *stan) {(void)pos;(void)stan;assert(0);}
static f32 unreachable_x=-1;
s32 gevrBotNavCanReach(StandTile *a,const coord3d *from,StandTile *b,const coord3d *to)
{(void)a;(void)from;(void)b;return to->x!=unreachable_x;}

static ChrRecord actors[HORDE_GUARD_SLOTS];
ChrRecord *g_ChrSlots=actors;
s32 g_NumChrSlots=HORDE_GUARD_SLOTS;
static Model models[HORDE_GUARD_SLOTS];
static PropRecord held_props[HORDE_GUARD_SLOTS];
static WeaponObjRecord held_weapons[HORDE_GUARD_SLOTS];
PropRecord *chrGetEquippedWeaponProp(ChrRecord *chr,GUNHAND hand) {return chr->weapons_held[hand];}
void objFreePermanently(ObjectRecord *obj,bool freeprop) {
    (void)freeprop;
    for (int i=0;i<HORDE_GUARD_SLOTS;i++) if ((ObjectRecord *)&held_weapons[i]==obj) actors[i].weapons_held[GUNRIGHT]=NULL;
}
void triggered_on_shot_hit(ChrRecord *chr,coord3d *v,f32 angle,s32 part,ITEM_IDS item) {
    (void)v;(void)angle;(void)part;(void)item;assert(chr->damage>=chr->maxdamage);chr->actiontype=ACT_DIE;
}
static PropRecord props[HORDE_GUARD_SLOTS],player_prop;
static struct player local;
struct player *g_playerPointers[MAX_PLAYER_COUNT],*g_CurrentPlayer=&local;
static StandTile tile;
static int path_clear, door_opens, ammo_full;
static int supply_amount[AMMOTYPE_MAX];
static DoorRecord test_door;static PropRecord door_prop;
static int door_blocking;
static int announced, supplies, armed, host=1,free_override=-1, allyStops;
void gevrAllyStop(void) { allyStops++; }
int netHordeActive(void) {return 1;}
int netHordeRunning(void) {return 1;}
s32 netIsHost(void) {return host;}
s32 netGetLocalSlot(void) {return 0;}
int gevrNetSlotIsLocalHuman(int slot) {return slot==0;}
void netHordeRequestActionSlot(int slot,unsigned action,unsigned item) {(void)slot;netHordeRequestAction(action,item);}
unsigned netGetRandomSeed(void) {return 123;}
int netMpPlayerCount(int fallback) {return 1;}
int netLobbySlotConnected(int slot) {return slot==0;}
int gevrLocalViewCount(void) {return 1;}
int netPlayerIsSpectator(int slot) {return 0;}
/* gevr_arena.c gevrArenaTick (campaign Deathmatch only, never reached here) */
s32 bossGetStageNum(void) {return -1;}
s32 getPlayerCount(void) {return 1;}
int netIsActive(void) {return 1;}
void record_damage_kills(f32 d,f32 x,f32 z,s32 p,s32 a) {(void)d;(void)x;(void)z;(void)p;(void)a;assert(0);}
int gevrCoopDowned(int slot) {return 0;}
s32 get_cur_playernum(void) {return 0;}
void set_cur_player(s32 slot) {assert(slot==0);}
static int owned_items[ITEM_IDS_MAX];
int bondinvHasInvItem(ITEM_IDS item) {return item>0 && item<ITEM_IDS_MAX && owned_items[item];}
int bondinvAddInvItem(ITEM_IDS item) {if(item>0 && item<ITEM_IDS_MAX)owned_items[item]=1;return 1;}
s32 currentPlayerGetAmmoCount(AMMOTYPE ammo) {(void)ammo;return ammo_full?999:0;}
s32 get_max_ammo_for_type(s32 ammo) {(void)ammo;return 999;}
void give_cur_player_ammo(s32 ammo,s32 count) {assert(ammo>0 && ammo<AMMOTYPE_MAX && count>0);supplies++;supply_amount[ammo]+=count;}
void hudmsgTopShow(char *text) {(void)text;}
static int shown,live_shown;
void hudmsgBottomShow(char *text) {(void)text;shown++;}
static char live_text[128];
void gevrHudmsgBottomLive(char *text) {snprintf(live_text,sizeof(live_text),"%s",text);live_shown++;}
/* a station's prompt, drawn over the station (gunfire.c gevrDrawWorldLabel): what and where */
static char label_text[200];static f32 label_at[3];static int labels;
f32 getinstsize(Model *m) {return 30.0f*m->scale;}   /* the markers here have no model file: no box */
struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *o) {(void)o;assert(0);return NULL;}
Gfx *gevrDrawWorldLabel(Gfx *gdl,const char *text,const f32 at[3],f32 range,u32 panel,s32 *laid)
{(void)range;(void)panel;snprintf(label_text,sizeof(label_text),"%s",text);memcpy(label_at,at,sizeof(label_at));labels++;
 if(laid){laid[0]=(s32)strlen(text);laid[1]=1;}return gdl;}
int gevrHordePrompt(int slot,char *text,unsigned size,float at[3]);
Gfx *gevrHordeDrawPrompt(Gfx *gdl);
/* station markers: uncollectable objects, counted and placed */
static ObjectRecord markers[128];static PropRecord marker_props[128];static Model marker_models[128];
static int marker_count, marker_rooms;
ObjectRecord *gevrCreateItemInstanceIn(WeaponObjRecord *rec,PROP model,s32 item) {
    assert(rec);(void)model;(void)item;assert(marker_count<128);
    ObjectRecord *o=&markers[marker_count];memset(o,0,sizeof(*o));
    o->prop=&marker_props[marker_count];o->model=&marker_models[marker_count];o->model->scale=1;
    marker_count++;return o;
}
void setupUpdateObjectRoomPosition(ObjectRecord *obj) {(void)obj;marker_rooms++;}
static int marker_activations[128];
void chrpropActivate(PropRecord *p) {int i=p-marker_props;assert(i>=0 && i<128);assert(!marker_activations[i]++);}
void chrpropEnable(PropRecord *p) {(void)p;}
void chrpropDisable(PropRecord *p) {assert(p);}
WeaponStats *get_ptr_item_statistics(ITEM_IDS item) {
    static WeaponStats stats;stats.AmmoType=AMMO_9MM;stats.MagSize=7;
    if(item==ITEM_SKORPION){stats.AmmoType=AMMO_9MM_2;stats.MagSize=20;}
    if(item==ITEM_AK47){stats.AmmoType=AMMO_RIFLE;stats.MagSize=30;}
    if(item==ITEM_SHOTGUN){stats.AmmoType=AMMO_SHOTGUN;stats.MagSize=5;}
    if(item==ITEM_RUGER){stats.AmmoType=AMMO_MAGNUM;stats.MagSize=6;}
    if(item==ITEM_ROCKETLAUNCH){stats.AmmoType=AMMO_ROCKETS;stats.MagSize=1;}
    if(item==ITEM_GRENADE){stats.AmmoType=AMMO_GRENADE;stats.MagSize=1;}
    if(item==ITEM_PROXIMITYMINE){stats.AmmoType=AMMO_PROXMINE;stats.MagSize=1;}
    return &stats;
}
int gevrCoopGuardTarget(ChrRecord *chr) {(void)chr;return 0;}
PropRecord *sub_GAME_7F0B1410(StandTile *t,f32 x,f32 z,f32 xx,f32 zz,s32 mask)
{(void)t;(void)x;(void)z;(void)xx;(void)zz;(void)mask;return door_blocking?&door_prop:NULL;}
void doorsChooseSwingDirection(PropRecord *p,DoorRecord *d) {(void)p;(void)d;}
void doorActivate(DoorRecord *d,DOORSTATE state) {assert(state==DOORSTATE_OPENING);d->openstate=state;door_opens++;}
void modelSetScale(Model *m,f32 s) {m->scale=s;}
void matrix_4x4_set_position_and_rotation_around_y(f32 *pos,f32 a,Mtxf *m) {(void)a;memset(m,0,sizeof(*m));m->m[3][0]=pos[0];m->m[3][1]=pos[1];m->m[3][2]=pos[2];}
void matrix_scalar_multiply(f32 s,f32 *m) {(void)s;(void)m;}
StandTile *stanFindTileBelowPos(coord3d *pos,u8 *rooms,f32 *y) {(void)rooms;*y=pos->y;return &tile;}
void sysLogPrintf(s32 level,const char *fmt,...) {(void)level;(void)fmt;}
void netHordeSend(int slot) {(void)slot;}
void netHordeAdmitPlayers(void) {}
/* 2026-10-17: held-open doors, the two-gun list, additive ammo, the start wave */
s32 g_GlobalTimer;
unsigned netHordeStartWave(void) {return 1;}
bool doorIsPadlockFree(DoorRecord *d) {(void)d;return 1;}
void doorUpdateBbox(DoorRecord *d) {(void)d;}
void doorActivatePortal(DoorRecord *d) {(void)d;}
void door7F053B10(DoorRecord *d) {(void)d;}
void netSendHostDoorState(ObjectRecord *d,s32 state) {(void)d;(void)state;}
s32 check_cur_player_ammo_amount_in_inventory(AMMOTYPE ammo) {(void)ammo;return 0;}
InvItem *bondinvGetDualWeapon(ITEM_IDS right,ITEM_IDS left) {(void)right;(void)left;return NULL;}
void bondinvRemoveItem(InvItem *item) {(void)item;}
void bondinvRemoveItemByID(ITEM_IDS item) {if(item>0 && item<ITEM_IDS_MAX)owned_items[item]=0;}
ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand) {(void)hand;return ITEM_WPPK;}
void gunRequestHandWeaponChange(enum GUNHAND hand,s32 next,s32 dir) {(void)hand;(void)next;(void)dir;}
void netHordeRequestAction(unsigned action,unsigned item) {gevrHordeHandleAction(0,action,item);}
void chrStopFiring(ChrRecord *chr) {(void)chr;}
/* chraction.c's stand: every act_stand field set, as the engine does */
static int stands;
void chrlvMergeKneelToStand(ChrRecord *chr,f32 mergetime) {
    (void)mergetime;stands++;chr->actiontype=ACT_STAND;
    chr->act_stand.prestand=chr->act_stand.face_entitytype=chr->act_stand.face_entityid=0;
    chr->act_stand.reaim=chr->act_stand.checkfacingwall=0;chr->act_stand.turning=2;
}
AIRecord *ailistFindById(s32 id) {(void)id;static AIRecord list;return &list;}
s32 sizepropdef(PropDefHeaderRecord *p) {assert(p->type==PROPDEF_GUARD);return sizeof(GuardRecord)/4;}
s32 chrGetNumFree(void) {
    if(free_override>=0)return free_override;
    int n=0;for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(!actors[i].model)n++;return n;
}
waypoint *chrlvStanPathRelated(coord3d *p,StandTile *t) {(void)p;(void)t;return (waypoint *)1;}
s32 waypointFindRoute(waypoint *a,waypoint *b,waypoint **route,s32 length) {(void)a;(void)b;(void)route;(void)length;return 2;}
s32 stanTestLineUnobstructed(StandTile **stan,f32 x,f32 z,f32 nx,f32 nz,int mask,f32 ymin,f32 ymax,f32 a,f32 b) {(void)stan;(void)x;(void)z;(void)nx;(void)nz;(void)mask;(void)ymin;(void)ymax;(void)a;(void)b;return path_clear;}
PropRecord *chrGiveWeapon(ChrRecord *chr,s32 model,ITEM_IDS item,s32 flags) {
    (void)model;assert(flags&PROPFLAG_AIUNDROPPABLE);armed++;
    int i=chr-actors;held_props[i].weapon=&held_weapons[i];held_weapons[i].weaponnum=item;
    chr->weapons_held[GUNRIGHT]=&held_props[i];return &held_props[i];
}
PropRecord *chrSpawnAtCoord(s32 body,s32 head,coord3d *pos,StandTile *stan,f32 angle,AIRecord *ai,s32 flags) {
    (void)head;(void)angle;(void)ai;(void)flags;
    for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(!actors[i].model) {
        assert(pos->x>900); /* the player is at the near pad */
        ChrRecord *chr=&actors[i];memset(chr,0,sizeof(*chr));
        chr->model=&models[i];chr->prop=&props[i];chr->prop->chr=chr;chr->prop->pos=*pos;chr->prop->stan=stan;
        chr->actiontype=ACT_STAND;chr->bodynum=body;chr->headnum=1;return chr->prop;
    }
    return NULL;
}
void gevrCoopChrSpawned(ChrRecord *chr,AIRecord *ai,s32 flags) {
    (void)ai;(void)flags;assert(gevrHordeGuardId(chr) && armed>announced);announced++;
}
int main(void)
{
    PadRecord pads[4]={0};for(int i=0;i<3;i++){pads[i].plink="pad";pads[i].stan=&tile;pads[i].pos.x=i*2000;}
    struct {GuardRecord guards[3];PropDefHeaderRecord end;} setup={0};
    for(int i=0;i<3;i++){setup.guards[i].type=PROPDEF_GUARD;setup.guards[i].PadID=i;setup.guards[i].BodyID=1;}
    setup.end.type=PROPDEF_END;
    SetupIntroSpawn original[2]={{INTROTYPE_SPAWN,0,0},{INTROTYPE_END,0,0}};
    g_CurrentSetup.propDefs=(void *)&setup;g_CurrentSetup.pads=pads;g_CurrentSetup.intro=(void *)original;
    gevrHordePrepareSetup();
    assert(gevrHordeSkipProp(PROPDEF_GUARD) && gevrHordeSkipProp(PROPDEF_OBJECTIVE_START));
    assert(!gevrHordeSkipProp(PROPDEF_DOOR));
    assert(((SetupIntroSpawn *)g_CurrentSetup.intro)->index==0);
    local.prop=&player_prop;player_prop.stan=&tile;g_playerPointers[0]=&local;
    gevrHordeStageLoaded();
    assert(gevrHordeState()->credits[0]==HORDE_START_CREDITS);
    /* The setup break (owner, 2026-11-24): the first wave waits for the host.
     * Half a minute on, nothing has spawned and the run's clock has not moved;
     * the line saying who starts it stays up (shown again each second). */
    assert(hordeInSetup(gevrHordeState()));
    for(int i=0;i<120;i++)gevrHordeTick(15);
    assert(!announced && gevrHordeState()->phase==HORDE_PREPARE && !gevrHordeState()->remaining);
    assert(gevrHordeState()->timer==HORDE_BREAK_TICKS && !gevrHordeState()->elapsed && live_shown>=25 && !shown);
    char line[100];gevrHordeText(line,sizeof(line));assert(strstr(line,"START WAVE 1"));
    host=0;gevrHordeText(line,sizeof(line));assert(strstr(line,"WAITING FOR HOST"));
    assert(!gevrHordeStartRun(HORDE_START_TICKS) && !gevrHordeSetStartWave(3));   /* a client cannot */
    /* A host migration in the break: the new host keeps it, and START WAVE is its own */
    HordeState held=*gevrHordeState();held.revision+=5;gevrHordeApplyState(&held);
    host=1;gevrHordeBecameHost();
    assert(hordeInSetup(gevrHordeState()) && gevrHordeState()->revision>=held.revision+0x10000);
    gevrHordeText(line,sizeof(line));assert(strstr(line,"START WAVE 1"));
    /* the host's new first wave, before the start: its points with it, and back */
    assert(gevrHordeSetStartWave(4) && gevrHordeState()->credits[0]==hordeStartCredits(4));
    gevrHordeText(line,sizeof(line));assert(strstr(line,"START WAVE 4"));
    assert(gevrHordeSetStartWave(1) && gevrHordeState()->credits[0]==HORDE_START_CREDITS && !gevrHordeState()->wave);
    assert(gevrHordeStartRun(HORDE_BREAK_TICKS) && !hordeInSetup(gevrHordeState()));
    assert(!gevrHordeStartRun(HORDE_BREAK_TICKS) && !gevrHordeSetStartWave(2));   /* once */
    live_shown=0;
    for(int i=0;i<60;i++)gevrHordeTick(15);
    assert(announced==1 && supplies==0 && gevrHordeState()->remaining==5);
    /* the preparation countdown updates each second; the wave is announced once */
    assert(live_shown>=2 && shown==1);
    /* the box and six wall buys stand in the world and cannot be picked up */
    assert(marker_count==1+HORDE_WALL_COUNT);
    for(unsigned i=0;i<1+HORDE_WALL_COUNT;i++) assert(markers[i].flags&PROPFLAG_UNCOLLECTABLE);
    int rooms=marker_rooms;gevrHordeTick(1);assert(marker_rooms==rooms); /* turning only, no room churn */
    unsigned remaining=gevrHordeState()->remaining;
    free_override=0;for(int i=0;i<20;i++)gevrHordeTick(15);
    assert(announced==1 && gevrHordeState()->remaining==remaining);free_override=-1;
    for(int i=0;i<40;i++)gevrHordeTick(15);
    assert(announced==6 && gevrHordeState()->alive==6);
    HordeState lagged=*gevrHordeState();
    lagged.revision++;lagged.alive--;lagged.remaining++;lagged.next_id--;
    gevrHordeApplyState(&lagged);gevrHordeBecameHost();
    assert(gevrHordeState()->alive==6 && !gevrHordeState()->remaining && gevrHordeState()->next_id==7);
    /* Non-lethal hit awards +10 pts; lethal headshot awards +100 pts once. */
    actors[0].damage=1.0f;gevrHordeNotifyGuardHit(&actors[0],0,HIT_CHEST);
    assert(gevrHordeState()->credits[0]==HORDE_START_CREDITS+HORDE_HIT_CREDITS);
    actors[0].damage=10.0f;gevrHordeNotifyGuardHit(&actors[0],0,HIT_HEAD);
    actors[0].actiontype=ACT_DIE;gevrHordeTick(1);gevrHordeTick(1);
    assert(gevrHordeState()->kills==1 && gevrHordeState()->alive==5);
    assert(gevrHordeState()->credits[0]==HORDE_START_CREDITS+HORDE_HIT_CREDITS+HORDE_HEADSHOT_CREDITS);
    /* One crate per dropping death (this guard's id is one of the one in
     * three, hordeDropsAmmo), once for repeated lethal notifications.
     * Despawns give none. Pickup is shared, proximity checked and idempotent. */
    HordeState loot=*gevrHordeState();
    assert(loot.ammo[0].id==gevrHordeGuardId(&actors[0]));
    assert(loot.ammo[0].ticks>0 && !loot.ammo[1].id);
    assert(!gevrHordeHandleAction(0,HORDE_ACT_AMMO_PICKUP,loot.ammo[0].id));
    player_prop.pos=(coord3d){.x=loot.ammo[0].pos[0],.y=loot.ammo[0].pos[1]+160,.z=loot.ammo[0].pos[2]};
    assert(!gevrHordeHandleAction(0,HORDE_ACT_AMMO_PICKUP,loot.ammo[0].id)); /* closed door */
    path_clear=1;
    assert(gevrHordeHandleAction(0,HORDE_ACT_AMMO_PICKUP,loot.ammo[0].id));
    assert(!gevrHordeHandleAction(0,HORDE_ACT_AMMO_PICKUP,loot.ammo[0].id));
    assert(gevrHordeState()->ammo_grants[0]==1);
    owned_items[ITEM_WPPK]=1;
    player_prop.pos=(coord3d){0};path_clear=0;
    gevrHordeTick(1);assert(supplies==1);
    gevrHordeTick(1);assert(supplies==1 && supply_amount[AMMO_9MM]==hordeCrateRounds(48,gevrHordeState()->wave)
                            && supply_amount[AMMO_9MM]>=48); /* snapshot grant applied once: a crate's rounds on this wave */
    /* Horde requests nearby route-blocking doors without re-triggering one
     * already opening, and never opens a distant door. */
    door_prop.type=PROP_TYPE_DOOR;door_prop.door=&test_door;
    door_prop.pos=actors[1].prop->pos;test_door.frac=1;test_door.openPosition=0;
    door_blocking=1;
    for(int i=0;i<61;i++)gevrHordeTick(1);
    assert(door_opens>=1);int opened=door_opens;
    for(int i=0;i<61;i++)gevrHordeTick(1);
    assert(door_opens==opened);door_blocking=0;
    /* Walk to pad 2 (Wall Buy) and buy Klobb (500 pts), then walk to pad 1 (Mystery Box). */
    player_prop.pos.x=4000;
    {   /* too poor: the hold never fills and the prompt says how many points are missing
         * (owner 2026-12-09: the percentage went all the way up, then nothing bought) */
        HordeState had=*gevrHordeState(),poor=had;poor.revision++;poor.credits[0]=120;
        gevrHordeApplyState(&poor);
        gevrHordeOnUse();
        for(int i=0;i<200;i++){gevrHordeHoldInput(0,0,1,NULL,1);gevrHordeTick(1);
            char said[200];assert(gevrHordePrompt(0,said,sizeof(said),NULL) && !strstr(said,"HOLD TO BUY"));}
        /* over the Klobb, not on the bottom line (owner 2026-12-10: "pinned in my view", and cut
         * off at "NEED"): the whole reason on a line of its own, drawn above the marker */
        {   char said[200];float at[3];Gfx dl[4];
            assert(gevrHordeState()->grant_seq[0]==0 && gevrHordePrompt(0,said,sizeof(said),at));
            assert(strstr(said,"\nNEED 380 MORE PTS") && strstr(said,"WALL BUY: KLOBB\n") && !strstr(live_text,"NEED"));
            for(char *l=said;l;l=strchr(l,'\n')?strchr(l,'\n')+1:NULL){const char *e=strchr(l,'\n');
                assert((e?e-l:(long)strlen(l))<=24);}   /* no line long enough to run off a view */
            const ObjectRecord *klobb=&markers[1];   /* the box's marker first, then the wall buys */
            assert(at[0]==klobb->prop->pos.x && at[2]==klobb->prop->pos.z && at[1]>klobb->prop->pos.y+30.0f*klobb->model->scale);
            labels=0;assert(gevrHordeDrawPrompt(dl)==dl && labels==1 && !strcmp(label_text,said)
                            && !memcmp(label_at,at,sizeof(at)));}
        gevrHordeHoldInput(0,0,0,NULL,0);
        had.revision=gevrHordeState()->revision+1;gevrHordeApplyState(&had);
        gevrHordeTick(1);
        {char said[200];assert(gevrHordePrompt(0,said,sizeof(said),NULL) && strstr(said,"HOLD B/GRIP 1.5s") && !strstr(said,"NEED"));}
    }
    gevrHordeOnUse();assert(gevrHordeState()->grant_seq[0]==0); /* tap reloads, buys nothing */
    gevrHordeHoldInput(0,0,0,NULL,0);
    gevrHordeOnUse();
    for(int i=0;i<89;i++) gevrHordeHoldInput(0,0,1,NULL,1);
    assert(gevrHordeState()->grant_seq[0]==0);
    gevrHordeHoldInput(0,0,1,NULL,1);assert(gevrHordeState()->grant_seq[0]==1);
    for(int i=0;i<180;i++)gevrHordeHoldInput(0,0,1,NULL,1);
    assert(gevrHordeState()->grant_seq[0]==1);gevrHordeHoldInput(0,0,0,NULL,0);
    gevrHordeTick(1);assert(owned_items[ITEM_SKORPION]);
    /* An unexplained despawn is replaced, never rewarded as a kill. */
    player_prop.pos.x=0;
    actors[1].model=NULL;gevrHordeTick(15);
    assert(gevrHordeState()->kills==1);
    for(int i=0;i<20;i++)gevrHordeTick(15);
    assert(announced==7 && gevrHordeState()->alive==5);
    for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(actors[i].model)actors[i].actiontype=ACT_DEAD;
    gevrHordeTick(1);assert(gevrHordeState()->phase==HORDE_INTERMISSION && gevrHordeState()->completed==1);
    assert(supplies==2); /* enemy pickup plus one magazine on buying a new weapon; no wave refill */
    int ammo_before=supplies;
    for(int i=0;i<30;i++)gevrHordeTick(1);
    assert(supplies==ammo_before); /* no intermission resupply */
    /* Mystery Box roll and claim at pad 1 once player has >= 950 pts. */
    HordeState rich=*gevrHordeState();rich.revision++;rich.credits[0]=2000;
    gevrHordeApplyState(&rich);
    player_prop.pos.x=2000;
    gevrHordeOnUse();for(int i=0;i<6;i++) gevrHordeHoldInput(0,0,1,NULL,15);
    assert(gevrHordeState()->box_state==HORDE_BOX_ROLLING);
    gevrHordeHoldInput(0,0,0,NULL,0);
    for(int i=0;i<12;i++)gevrHordeTick(15);
    assert(gevrHordeState()->box_state==HORDE_BOX_READY);
    gevrHordeOnUse();for(int i=0;i<6;i++) gevrHordeHoldInput(0,0,1,NULL,15);
    assert(gevrHordeState()->box_state==HORDE_BOX_IDLE);gevrHordeHoldInput(0,0,0,NULL,0);
    gevrHordeTick(1);assert(gevrHordeState()->grant_seq[0]==2);
    player_prop.pos.x=0;
    gevrHordeDefeat();HordeState ended=*gevrHordeState();gevrHordeTick(15);
    assert(!memcmp(&ended,gevrHordeState(),sizeof(ended)));
    /* Synthetic 45-minute run: repeated deaths/replacement must recycle the
     * same actor storage and keep every live wave under its concurrent cap. */
    int previous_markers=marker_count;
    memset(actors,0,sizeof(actors));gevrHordeStageLoaded();
    assert(hordeInSetup(gevrHordeState()) && gevrHordeStartRun(HORDE_START_TICKS));   /* the host's START WAVE */
    for(int frame=0;frame<45*60*4;frame++) {
        gevrHordeTick(15);
        assert(gevrHordeState()->alive<=hordeCapacity(1));
        for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(actors[i].model) {
            if(actors[i].hidden&CHRHIDDEN_REMOVE)actors[i].model=NULL;
            else if(frame%3==0 && actors[i].actiontype!=ACT_DEAD) {
                /* every other death is the player's (paid), the rest no one's (not paid) */
                if(i%2==0) gevrHordeNotifyGuardHit(&actors[i],0,HIT_PELVIS);
                actors[i].actiontype=ACT_DEAD;
            }
        }
    }
    assert(gevrHordeState()->completed>30 && gevrHordeState()->kills>1000 && gevrHordeState()->credits[0]>20000
        && gevrHordeState()->credits[0]<(HORDE_START_CREDITS+gevrHordeState()->kills*HORDE_KILL_CREDITS));
    assert(marker_count-previous_markers<=1+HORDE_WALL_COUNT+HORDE_AMMO_DROPS+HORDE_POWER_DROPS); /* fixed object pool over 45 minutes */
    for(unsigned i=0;i<HORDE_AMMO_DROPS;i++) assert(gevrHordeState()->ammo[i].ticks<=HORDE_AMMO_LIFETIME);
    /* A friendly companion has a network identity but no wave identity. It
     * cannot increase quotas/kills, keep a wave alive or survive all-down defeat. */
    memset(actors,0,sizeof(actors));gevrHordeStageLoaded();gevrHordeStartRun(HORDE_BREAK_TICKS);
    actors[63].model=&models[63];actors[63].prop=&props[63];actors[63].actiontype=ACT_STAND;
    gevrHordeSetGuardId(&actors[63],GEVR_ALLY_HORDE_ID);
    assert(!gevrHordeGuardId(&actors[63]));
    gevrHordeBecameHost();assert(gevrHordeState()->alive==0 && gevrHordeState()->next_id==1);
    actors[63].actiontype=ACT_DEAD;gevrHordeTick(15);
    assert(!gevrHordeState()->kills && !gevrHordeState()->alive);
    actors[63].actiontype=ACT_STAND;gevrHordeDefeat();assert(gevrHordeDefeated() && allyStops==2);
    /* Owned ammo pools grant once even with multiple guns sharing them.
     * Explosive ammo arrives once per two shared crates, not per kill. */
    owned_items[ITEM_WPPK]=owned_items[ITEM_TT33]=owned_items[ITEM_AK47]=owned_items[ITEM_SHOTGUN]=1;
    owned_items[ITEM_RUGER]=owned_items[ITEM_ROCKETLAUNCH]=1;
    int before_ammo[AMMOTYPE_MAX];memcpy(before_ammo,supply_amount,sizeof(before_ammo));
    HordeState ammo_state=*gevrHordeState();ammo_state.revision++;ammo_state.ammo_grants[0]=4;
    ammo_state.wave=5;   /* the crates' rounds grow with the wave's guard health */
    gevrHordeApplyState(&ammo_state);gevrHordeTick(1);
    {   /* four crates on this wave (hordeCrateRounds; 48/36/12/9 a crate on wave 1) */
        const uint32_t wave=gevrHordeState()->wave;
        assert(supply_amount[AMMO_9MM]-before_ammo[AMMO_9MM]==4*hordeCrateRounds(48,wave));
        assert(supply_amount[AMMO_RIFLE]-before_ammo[AMMO_RIFLE]==4*hordeCrateRounds(36,wave));
        assert(supply_amount[AMMO_SHOTGUN]-before_ammo[AMMO_SHOTGUN]==4*hordeCrateRounds(12,wave));
        assert(supply_amount[AMMO_MAGNUM]-before_ammo[AMMO_MAGNUM]==4*hordeCrateRounds(9,wave));
        assert(wave==5 && supply_amount[AMMO_9MM]-before_ammo[AMMO_9MM]==4*77);
    }
    assert(supply_amount[AMMO_ROCKETS]-before_ammo[AMMO_ROCKETS]==2);
    /* Full players leave crates for teammates. */
    ammo_state=*gevrHordeState();ammo_state.revision++;ammo_state.phase=HORDE_PREPARE;
    ammo_state.ammo[0]=(HordeAmmoDrop){99999,100,{player_prop.pos.x,0,player_prop.pos.z}};
    gevrHordeApplyState(&ammo_state);ammo_full=1;path_clear=1;
    gevrHordeTick(1);assert(!gevrHordeState()->ammo[0].id);   /* taken at full ammo too */
    ammo_full=0;
    /* A marker freed under Horde (the game's weapon-slot recycler did, reports
     * a8d242cd and 42ed2cf1): never touched again, and made anew for a drop. */
    ammo_state=*gevrHordeState();ammo_state.revision++;ammo_state.phase=HORDE_PREPARE;
    ammo_state.ammo[0]=(HordeAmmoDrop){99998,100,{player_prop.pos.x+5000,0,player_prop.pos.z}};
    gevrHordeApplyState(&ammo_state);gevrHordeTick(1);
    for(int i=0;i<marker_count;i++)markers[i].prop=NULL;
    ammo_state=*gevrHordeState();ammo_state.revision++;ammo_state.ammo[0].id=0;
    gevrHordeApplyState(&ammo_state);gevrHordeTick(1);
    int freed_markers=marker_count;
    ammo_state=*gevrHordeState();ammo_state.revision++;
    ammo_state.ammo[0]=(HordeAmmoDrop){99997,100,{player_prop.pos.x+5000,0,player_prop.pos.z}};
    gevrHordeApplyState(&ammo_state);gevrHordeTick(1);
    assert(marker_count==freed_markers+1);
    ammo_state=*gevrHordeState();ammo_state.revision++;ammo_state.ammo[0].id=0;
    gevrHordeApplyState(&ammo_state);gevrHordeTick(1);
    /* A multiplayer-only setup has no guards: navigation pads still seed
     * waves and stations. A disconnected pad cannot hold either. */
    struct {PropDefHeaderRecord end;} empty={{.type=PROPDEF_END}};
    waypoint ways[4]={0};s32 neighbours[]={-1};
    for(int i=0;i<3;i++){ways[i].padID=i;ways[i].neighbours=neighbours;}ways[3].padID=-1;
    g_CurrentSetup.propDefs=(void *)&empty;g_CurrentSetup.pathwaypoints=ways;
    g_CurrentSetup.intro=(void *)original;unreachable_x=4000;
    memset(actors,0,sizeof(actors));memset(&player_prop.pos,0,sizeof(player_prop.pos));
    int first_marker=marker_count, before_spawn=announced;path_clear=0;
    gevrHordePrepareSetup();gevrHordeStageLoaded();gevrHordeStartRun(HORDE_BREAK_TICKS);
    for(int i=0;i<80;i++)gevrHordeTick(15);
    assert(announced>before_spawn);
    for(int i=first_marker;i<marker_count;i++)assert(markers[i].prop->pos.x!=4000);
    for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(actors[i].model) {
        assert(actors[i].prop->pos.x==2000 && actors[i].bodynum==BODY_Russian_Soldier);
    }
    /* Open maps cannot wait forever for cover that does not exist. The
     * first attempts stay hidden; eventual visible spawns keep the distance rule. */
    memset(actors,0,sizeof(actors));gevrHordeStageLoaded();gevrHordeStartRun(HORDE_BREAK_TICKS);path_clear=1;
    before_spawn=announced;
    for(int i=0;i<60+16;i++)gevrHordeTick(15);
    assert(announced==before_spawn);
    for(int i=0;i<16;i++)gevrHordeTick(15);
    assert(announced>before_spawn);
    for(int i=0;i<HORDE_GUARD_SLOTS;i++)if(actors[i].model)assert(actors[i].prop->pos.x==2000);
    for(int type=PROPDEF_OBJECTIVE_START;type<=PROPDEF_WATCH_MENU_OBJECTIVE_TEXT;type++)assert(gevrHordeSkipProp(type));
    assert(!gevrHordeSkipProp(PROPDEF_LOCK_DOOR) && gevrHordeSkipProp(PROPDEF_SAFE_ITEM)); /* padlocked doors stay shut */
    /* Feedback regressions use distinct station pads, as on a full map. */
    marker_count=0;memset(marker_activations,0,sizeof(marker_activations));
    memset(actors,0,sizeof(actors));memset(owned_items,0,sizeof(owned_items));
    PadRecord shops[13]={0};
    struct {GuardRecord guards[12];PropDefHeaderRecord end;} shop_setup={0};
    for (int i=0;i<12;i++) {
        shops[i].plink="shop";shops[i].stan=&tile;shops[i].pos.x=i*2000;
        shop_setup.guards[i].type=PROPDEF_GUARD;shop_setup.guards[i].PadID=i;shop_setup.guards[i].BodyID=1;
    }
    shop_setup.end.type=PROPDEF_END;g_CurrentSetup.propDefs=(void *)&shop_setup;
    g_CurrentSetup.pads=shops;g_CurrentSetup.intro=(void *)original;g_CurrentSetup.pathwaypoints=NULL;
    unreachable_x=-1;player_prop.pos=(coord3d){0};gevrHordePrepareSetup();gevrHordeStageLoaded();gevrHordeStartRun(HORDE_BREAK_TICKS);gevrHordeTick(1);
    HordeState feedback=*gevrHordeState();feedback.revision++;feedback.credits[0]=20000;feedback.guns[0][1]=ITEM_M16;
    gevrHordeApplyState(&feedback);uint8_t before_guns[2];memcpy(before_guns,feedback.guns[0],2);
    player_prop.pos=markers[1+6].prop->pos;
    assert(gevrHordeHandleAction(0,HORDE_ACT_WALL_BUY,6));
    assert(gevrHordeHandleAction(0,HORDE_ACT_WALL_BUY,6));
    player_prop.pos=markers[1+7].prop->pos;assert(gevrHordeHandleAction(0,HORDE_ACT_WALL_BUY,7));
    int grenades=supply_amount[AMMO_GRENADE],mines=supply_amount[AMMO_PROXMINE];
    gevrHordeTick(1);assert(supply_amount[AMMO_GRENADE]==grenades+4 && supply_amount[AMMO_PROXMINE]==mines+2);
    assert(owned_items[ITEM_GRENADE] && owned_items[ITEM_PROXIMITYMINE]);
    assert(!memcmp(before_guns,gevrHordeState()->guns[0],2));
    gevrHordeTick(1);assert(supply_amount[AMMO_GRENADE]==grenades+4); /* coalesced/repeated snapshots */
    /* Gripping a station needs 90 ticks too; walking away cancels until release. */
    player_prop.pos=markers[1].prop->pos;f32 hand[3];memcpy(hand,player_prop.pos.f,sizeof(hand));
    unsigned grants=gevrHordeState()->grant_seq[0];assert(gevrHordeOnGrip(0,hand));
    for(int i=0;i<89;i++)gevrHordeHoldInput(1,0,1,hand,1);
    assert(gevrHordeState()->grant_seq[0]==grants);gevrHordeHoldInput(1,0,1,hand,1);
    assert(gevrHordeState()->grant_seq[0]==grants+1);gevrHordeHoldInput(1,0,0,NULL,0);
    /* the Klobb is owned now: a grip there starts no hold (it said so only after filling) */
    assert(!gevrHordeOnGrip(1,hand));
    memcpy(hand,markers[2].prop->pos.f,sizeof(hand));   /* the shotgun, not owned */
    assert(gevrHordeOnGrip(1,hand));hand[0]+=1000;gevrHordeHoldInput(2,0,1,hand,15);hand[0]-=1000;
    for(int i=0;i<10;i++)gevrHordeHoldInput(2,0,1,hand,15);
    assert(gevrHordeState()->grant_seq[0]==grants+1);gevrHordeHoldInput(2,0,0,NULL,0);
    /* full body armor: no hold either */
    player_prop.pos=markers[1+5].prop->pos;memcpy(hand,player_prop.pos.f,sizeof(hand));
    {f32 armour=g_playerPointers[0]->bondarmour;g_playerPointers[0]->bondarmour=1.0f;
     assert(!gevrHordeOnGrip(0,hand));g_playerPointers[0]->bondarmour=0.5f;
     assert(gevrHordeOnGrip(0,hand));gevrHordeHoldInput(1,0,0,NULL,0);g_playerPointers[0]->bondarmour=armour;}
    /* a grip refused at a station the body is not at (code review 2026-12-10: the refusal is
     * said only on the prompt, and the prompt went by the body): the body between stations,
     * out of every one's reach, the hand on the armour; the prompt is the armour's, with why,
     * over it; it goes again a while later */
    {f32 armour=g_playerPointers[0]->bondarmour;g_playerPointers[0]->bondarmour=1.0f;
     memcpy(hand,markers[1+5].prop->pos.f,sizeof(hand));
     player_prop.pos=markers[1+5].prop->pos;player_prop.pos.x+=1000.0f;
     for(int i=0;i<20;i++)gevrHordeTick(15);   /* the last grip's station shown out */
     assert(!gevrHordePrompt(0,NULL,0,NULL));
     assert(!gevrHordeOnGrip(0,hand));gevrHordeTick(1);
     char said[200];float at[3];
     assert(gevrHordePrompt(0,said,sizeof(said),at) && strstr(said,"BODY ARMOR ALREADY FULL"));
     assert(at[0]==markers[1+5].prop->pos.x && at[2]==markers[1+5].prop->pos.z);
     for(int i=0;i<20;i++)gevrHordeTick(15);
     assert(!gevrHordePrompt(0,NULL,0,NULL));
     g_playerPointers[0]->bondarmour=armour;player_prop.pos=markers[1+5].prop->pos;}
    /* Spawn identity distinguishes bosses from swarm Oddjobs. */
    feedback=*gevrHordeState();feedback.revision++;feedback.wave=20;feedback.phase=HORDE_WAVE;
    feedback.alive=3;feedback.remaining=0;gevrHordeApplyState(&feedback);
    coord3d far={.x=5000};ChrRecord *our=chrSpawnAtCoord(BODY_Ourumov,-1,&far,&tile,0,NULL,0)->chr;
    our->maxdamage=10;gevrHordeSetGuardId(our,100);gevrHordeDecorateGuard(our,BODY_Ourumov);
    assert(gevrHordeBossNoStun(our));our->damage=10;assert(!gevrHordeBossNoStun(our));our->damage=0;
    far.x=6000;ChrRecord *xenia=chrSpawnAtCoord(BODY_Xenia,-1,&far,&tile,0,NULL,0)->chr;
    xenia->maxdamage=10;gevrHordeSetGuardId(xenia,101);gevrHordeDecorateGuard(xenia,BODY_Xenia);
    chrGiveWeapon(xenia,PROP_CHRGRENADELAUNCH,ITEM_GRENADELAUNCH,PROPFLAG_AIUNDROPPABLE);
    player_prop.pos=(coord3d){.x=0};path_clear=1;assert(gevrHordeXeniaWeapon(xenia));
    assert(xenia->weapons_held[GUNRIGHT]->weapon->weaponnum==ITEM_GRENADELAUNCH);
    player_prop.pos.x=5500;assert(!gevrHordeXeniaWeapon(xenia));
    assert(xenia->weapons_held[GUNRIGHT]->weapon->weaponnum==ITEM_M16);
    player_prop.pos.x=0;path_clear=0;assert(gevrHordeXeniaWeapon(xenia));
    assert(xenia->weapons_held[GUNRIGHT]->weapon->weaponnum==ITEM_M16);
    path_clear=1;assert(!gevrHordeXeniaWeapon(xenia));
    assert(xenia->weapons_held[GUNRIGHT]->weapon->weaponnum==ITEM_GRENADELAUNCH);
    /* Death drops exactly one briefcase, with authoritative pickup validation. */
    our->damage=10;our->actiontype=ACT_DEAD;gevrHordeTick(1);gevrHordeTick(1);
    assert(gevrHordeState()->powers[0].id==100 && !gevrHordeState()->powers[1].id);
    assert(!gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,100));
    player_prop.pos=(coord3d){.x=5000,.y=160};path_clear=0;
    assert(!gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,100));path_clear=1;
    /* Exercise each classic effect without depending on the random roll. */
    feedback=*gevrHordeState();feedback.revision++;feedback.powers[0].kind=HORDE_POWER_INSTAKILL;
    gevrHordeApplyState(&feedback);assert(gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,100));
    assert(!gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,100));
    assert(gevrHordeState()->instakill_ticks==HORDE_INSTAKILL_TICKS && gevrHordeInstaKill(xenia));
    host=0;assert(!gevrHordeInstaKill(xenia));host=1;
    feedback=*gevrHordeState();feedback.revision++;
    feedback.powers[0]=(HordePowerDrop){102,100,{5000,8,0},HORDE_POWER_MAX_AMMO};gevrHordeApplyState(&feedback);
    assert(gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,102));
    unsigned max_seq=gevrHordeState()->max_ammo_seq;assert(max_seq==1);
    int before_max=supply_amount[AMMO_GRENADE];gevrHordeTick(1);
    assert(supply_amount[AMMO_GRENADE]==before_max+999);gevrHordeTick(1);assert(supply_amount[AMMO_GRENADE]==before_max+999);
    feedback=*gevrHordeState();feedback.revision++;
    feedback.powers[0]=(HordePowerDrop){103,100,{5000,8,0},HORDE_POWER_NUKE};gevrHordeApplyState(&feedback);
    unsigned kills_before=gevrHordeState()->kills;
    assert(gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,103));
    assert(xenia->actiontype==ACT_DIE && gevrHordeState()->kills==kills_before+1);
    assert(!gevrHordeHandleAction(0,HORDE_ACT_POWER_PICKUP,103));
    feedback=*gevrHordeState();feedback.revision++;feedback.wave=5;gevrHordeApplyState(&feedback);
    far.x=8000;ChrRecord *odd=chrSpawnAtCoord(BODY_Oddjob,-1,&far,&tile,0,NULL,0)->chr;
    odd->maxdamage=10;gevrHordeSetGuardId(odd,104);gevrHordeDecorateGuard(odd,BODY_Oddjob);
    assert(!gevrHordeBossNoStun(odd));
    /* 2026-11-28 (reports#49): an unseen guard stuck mid-run gets a real
     * stand. Its act_runpos (y 85.7, z -2012.05, neardist 30) overlays
     * act_stand's face type, face id and reaim; a bare ACT_STAND left them
     * there and chrlvTickStand looked up pad 0xc4fb8183 (SIGSEGV). */
    odd->actiontype=ACT_RUNPOS;odd->act_runpos.pos=(coord3d){.x=620,.y=85.7f,.z=-2012.05f};
    odd->act_runpos.neardist=30;path_clear=0;stands=0;
    for(int i=0;i<25;i++)gevrHordeTick(15);   /* past the 6 s stall */
    assert(stands>=1 && odd->actiontype==ACT_STAND && !odd->act_stand.prestand);
    assert(!odd->act_stand.face_entitytype && !odd->act_stand.face_entityid && !odd->act_stand.reaim);
    puts("PASS: a stalled guard's fresh path attempt starts a full stand, not the old action's fields");
    puts("PASS: explosive counters and gun limit, grip holds, boss stun classification, Xenia fallback, Ourumov death and all three powers");
    puts("PASS: production Horde setup, safe pads, armed spawn publication, hit/headshot points, Mystery Box, Wall Buys, slot pressure, takeover reconciliation, death idempotency, despawn replacement, bounded shared ammo drops, doorway recovery, defeat and the companion kept out of wave accounting");
    puts("PASS: 45 simulated minutes of wave progression with bounded/recycled actors");
}
/* chrai.c's record walker (gevr_arena.c's script unlocks; Horde fixtures hold no lists) */
s32 chraiitemsize(u8 *AIList, s32 offset) { (void)AIList; (void)offset; return 1; }
