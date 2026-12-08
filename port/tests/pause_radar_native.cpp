#include "gevr_pause_menu.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "gevr_radar_floor.h"
using f32=float;
#define MAX_PLAYER_COUNT 8
#define M_PI_F 3.14159265358979323846f
#define NET_RADAR_BRIGHT_RANGE 4000.f
#define CHEAT_NO_RADAR_MP 1
enum MPSCENARIOS {SCENARIO_NORMAL,SCENARIO_2v2,SCENARIO_3v1,SCENARIO_2v1,SCENARIO_TLD,SCENARIO_MWTGG};
struct Prop {struct {float f[3];} pos;};
struct player {Prop* prop;int bonddead,mpmenuon;float vv_theta,eyeheight;};
static Prop props[8];
static player players[8];
static player* g_playerPointers[8];
static struct {int have_token_or_goldengun;} g_playerPlayerData[8];
static int localSlot=7,count=8,spectator=-1;
static bool connected=true,noRadar=false,occupied[8],active[8];
static MPSCENARIOS scenario=SCENARIO_NORMAL;
int netGetLocalSlot(){return localSlot;}
int netSpectatorTarget(){return spectator;}
bool netIsActive(){return connected;}
bool netSlotOccupied(int i){return occupied[i];}
bool netIsRemotePlayerActive(int i){return active[i];}
int gevrNetOwnsSlot(int i){return i==localSlot;}   /* the local player, or the host's bot (net_core.c netSlotOwned) */
int getPlayerCount(){return count;}
static int seats=8;
int gevrSlotInRound(int i){return !connected && i<seats;}   /* offline: a couch match's seated players (net_core.c) */
int cheatIsActive(int){return noRadar;}
MPSCENARIOS get_scenario(){return scenario;}
/* Horde's standing wave guards (gevr_horde.c gevrHordeRadarGuards): none outside Horde */
#define GEVR_RADAR_ENEMIES 48
static int guards=0;static float guardXz[64][2],guardFeet[64];
int gevrHordeRadarGuards(float (*xz)[2],float *feet,int max){int n=guards<max?guards:max;for(int i=0;i<n;i++){xz[i][0]=guardXz[i][0];xz[i][1]=guardXz[i][1];if(feet)feet[i]=guardFeet[i];}return n;}
/* radar.c gevrRadarFeet: the ground under each player (field_70 here, the sync's
 * gevrNetRemoteGround for another machine's), none by default */
static float ground[8];
static f32 gevrRadarFeet(player *p){return gevrRadarFeetOf(p->prop->pos.f[1],p->eyeheight,ground[p-players]);}
/* INSERT_PAUSE_RADAR */
static void check(bool ok,const char* message){if(!ok){fprintf(stderr,"FAIL: %s\n",message);exit(1);}}
static bool near(float a,float b){return fabsf(a-b)<.001f;}
int main(){
    for(int i=0;i<8;i++)ground[i]=-3.4e38f;
    for(int i=0;i<8;i++){g_playerPointers[i]=&players[i];players[i].prop=&props[i];occupied[i]=active[i]=true;}
    players[7].mpmenuon=1;props[0].pos.f[2]=2000;
    GevrPauseRadarView radar{};gevrPauseLocalRadar(&radar);
    check(radar.visible && radar.count==8,"all eight radar slots remain live while pause is open");
    check(near(radar.blips[1].x,0) && near(radar.blips[1].y,-.5f),"forward opponent is above local center at half radar range");
    props[0].pos.f[0]=2000;props[0].pos.f[2]=0;gevrPauseLocalRadar(&radar);
    check(near(radar.blips[1].x,-.5f) && near(radar.blips[1].y,0),"moving remote position updates on the next menu frame");
    players[7].vv_theta=90;gevrPauseLocalRadar(&radar);
    check(near(radar.blips[1].x,0) && near(radar.blips[1].y,.5f),"radar rotates with local heading");
    props[0].pos.f[0]=8000;gevrPauseLocalRadar(&radar);
    check(near(std::hypot(radar.blips[1].x,radar.blips[1].y),1) && radar.blips[1].a==96,"distant opponent clamps to rim and dims");
    scenario=SCENARIO_2v2;g_playerPlayerData[7].have_token_or_goldengun=1;g_playerPlayerData[0].have_token_or_goldengun=1;
    gevrPauseLocalRadar(&radar);
    check(radar.blips[0].r==136 && radar.blips[0].b==255,"local team color matches gameplay radar");
    check(radar.blips[1].r==40 && radar.blips[1].b==255 && radar.blips[1].a==176,"far blue team/token colors match gameplay radar");
    check(radar.blips[2].r==255 && radar.blips[2].g==0 && radar.blips[2].a==160,"red team/token colors match gameplay radar");
    occupied[0]=false;active[1]=false;players[2].bonddead=1;players[3].prop=nullptr;spectator=4;g_playerPointers[5]=nullptr;
    gevrPauseLocalRadar(&radar);check(radar.count==2,"absent, inactive, dead, missing-prop and spectator-target players are hidden");
    noRadar=true;gevrPauseLocalRadar(&radar);check(!radar.visible && !radar.count,"no-radar rule is respected");noRadar=false;
    players[7].bonddead=1;gevrPauseLocalRadar(&radar);check(!radar.visible,"dead local player cannot gain radar information");players[7].bonddead=0;
    connected=false;gevrPauseLocalRadar(&radar);check(!radar.visible,"disconnected menu has no stale radar");connected=true;
    localSlot=-1;gevrPauseLocalRadar(&radar);check(!radar.visible,"invalid local slot is safe");
    localSlot=3;count=4;players[3].prop=&props[3];gevrPauseLocalRadar(&radar);
    check(radar.visible && radar.count==1,"co-op local slot three reads its own live center");
    /* Horde (owner 2026-12-07): the guards are the opponents, red; past the bright range clamped and dim */
    guards=2;guardXz[0][0]=props[3].pos.f[0];guardXz[0][1]=props[3].pos.f[2]+2000;guardXz[1][0]=props[3].pos.f[0]+9000;guardXz[1][1]=props[3].pos.f[2];
    players[3].vv_theta=0;gevrPauseLocalRadar(&radar);
    check(radar.count==3,"each standing Horde guard is a blip");
    check(radar.blips[1].r==255 && radar.blips[1].g==0 && radar.blips[1].b==0 && radar.blips[1].a==160 && near(std::hypot(radar.blips[1].x,radar.blips[1].y),.5f),"a guard in range is a bright red blip at its distance");
    check(radar.blips[2].a==96 && near(std::hypot(radar.blips[2].x,radar.blips[2].y),1),"a far guard clamps to the rim and dims");
    guards=60;for(int i=0;i<60;i++){guardXz[i%64][0]=0;guardXz[i%64][1]=0;}gevrPauseLocalRadar(&radar);
    check(radar.count<=(int)(sizeof(radar.blips)/sizeof(radar.blips[0])),"a crowd of guards never overruns the blips");
    guards=0;
    /* GoldenEye's own split screen, offline (gevrPlayerRadar(slot, 0)): the Apple Watch's radar is
     * player 1's, every other player of the match on it; no session, so none of its filters */
    connected=false;scenario=SCENARIO_NORMAL;count=3;spectator=1;
    for(int i=0;i<8;i++){g_playerPointers[i]=&players[i];players[i]=player{&props[i],0,0,0};props[i]=Prop{};
        occupied[i]=active[i]=false;g_playerPlayerData[i].have_token_or_goldengun=0;}
    props[1].pos.f[2]=2000;props[2].pos.f[0]=8000;
    gevrPauseLocalRadar(&radar);check(!radar.visible && !radar.count,"offline, the pause screens' radar stays off");
    gevrPlayerRadar(0,0,&radar);
    check(radar.visible && radar.count==3,"offline split screen: player 1 at the centre and both others, no session filters");
    check(near(radar.blips[0].x,0) && near(radar.blips[0].y,0),"offline: player 1 at the centre");
    check(near(radar.blips[1].x,0) && near(radar.blips[1].y,-.5f),"offline: player 2 ahead at half range");
    check(near(std::hypot(radar.blips[2].x,radar.blips[2].y),1) && radar.blips[2].a==96,"offline: a far player clamps to the rim");
    players[1].bonddead=1;gevrPlayerRadar(0,0,&radar);check(radar.count==2,"offline: a dead player is hidden");players[1].bonddead=0;
    noRadar=true;gevrPlayerRadar(0,0,&radar);check(!radar.visible,"offline: the no-radar rule is respected");noRadar=false;
    players[0].bonddead=1;gevrPlayerRadar(0,0,&radar);check(!radar.visible,"offline: dead, player 1 has no radar");players[0].bonddead=0;
    gevrPlayerRadar(8,0,&radar);check(!radar.visible,"offline: an invalid slot is safe");
    count=4;seats=2;props[3].pos.f[0]=100;gevrPlayerRadar(0,0,&radar);
    check(radar.visible && radar.count==2,"offline: a couch match of two loads four players; the empty seats are not on it");
    /* the floor carets (owner 2026-12-07): feet to feet, a floor is more than 2 m; the props stand at the eye */
    for(int i=0;i<4;i++){players[i].eyeheight=150;props[i].pos.f[1]=150;}
    seats=4;props[1].pos.f[1]=150+300;props[2].pos.f[1]=150-300;props[3].pos.f[1]=150+120;
    gevrPlayerRadar(0,0,&radar);
    check(radar.count==4 && radar.blips[0].floor==0,"floors: the centre is level");
    check(radar.blips[1].floor==1,"floors: a player 3 m up is a floor above");
    check(radar.blips[2].floor==-1,"floors: a player 3 m down is a floor below");
    check(radar.blips[3].floor==0,"floors: 1.2 m up (a stair, a crouch) is level");
    players[1].eyeheight=40;props[1].pos.f[1]=210+40;gevrPlayerRadar(0,0,&radar);
    check(radar.blips[1].floor==1,"floors: their feet, not their eye (a crouch on a floor 2.1 m up)");
    props[0].pos.f[1]=150+300;props[1].pos.f[1]=150+300;players[1].eyeheight=150;gevrPlayerRadar(0,0,&radar);
    check(radar.blips[1].floor==0 && radar.blips[2].floor==-1,"floors: from upstairs, the one up there is level, the basement two down");
    props[0].pos.f[1]=150;
    /* a VR Bond's eye is the headset: a head held 40 over its floor (eyeheight 167) is still on
     * that floor, seen from a landing 1.5 m up (the 2026-12-07 headset round: -83 for a head at 84) */
    players[0].eyeheight=167;props[0].pos.f[1]=150+167;ground[0]=150;
    players[1].eyeheight=167;props[1].pos.f[1]=2+40;ground[1]=2;gevrPlayerRadar(0,0,&radar);
    check(radar.blips[1].floor==0,"floors: a VR head held low stands on its ground, not under it");
    ground[1]=-3.4e38f;gevrPlayerRadar(0,0,&radar);
    check(radar.blips[1].floor==-1,"floors: with no ground known, the eye less the eye height");
    for(int i=0;i<4;i++){players[i].eyeheight=150;ground[i]=-3.4e38f;}props[0].pos.f[1]=150;props[1].pos.f[1]=150+300;
    connected=true;localSlot=0;count=4;for(int i=0;i<4;i++){occupied[i]=active[i]=true;}spectator=-1;
    guards=2;guardXz[0][0]=0;guardXz[0][1]=500;guardFeet[0]=-330;guardXz[1][0]=500;guardXz[1][1]=0;guardFeet[1]=10;
    gevrPauseLocalRadar(&radar);
    check(radar.blips[radar.count-2].floor==-1 && radar.blips[radar.count-1].floor==0,"floors: a Horde guard in the basement is a floor below, one beside us level");
    guards=0;
    puts("PASS: live pause radar movement, heading, range, colors, eight slots, co-op, Horde guards, visibility rules, the offline split screen and the floor carets");
}
