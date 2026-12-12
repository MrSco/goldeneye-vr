/* Endless waves on any gameplay map, using the game's ordinary armed guard AI. */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <bondaicommands.h>
#include <math.h>
#include <string.h>
#include "chr.h"
#include "chraction.h"
#include "chrobjdata.h"
#include "deb_loadallmodels.h"
#include "loadobjectmodel.h"
#include "objecthandler.h"
#include "player.h"
#include "bondinv.h"
#include "gun.h"
#include "bondview.h"
#include "bondhead.h"
#include "stan.h"
#include "net_game.h"
#include "net_coop.h"
#include "net_horde.h"
#include "system.h"
#include "gevr_ally.h"
#include "gevr_arena.h"
#include "gevr_bot.h"
#include "gevr_house_setup.h"
#include "gevr_house_level.h"
#include "gevr_house_stations.h"
#include "propobj.h"
#include "lv.h"

extern s32 netGetLocalSlot(void);
extern int netMpPlayerCount(int fallback);
extern s32 chrGetNumFree(void);
extern void chrStopFiring(ChrRecord *chr);
extern void triggered_on_shot_hit(ChrRecord *chr,coord3d *impact,f32 angle,s32 part,ITEM_IDS item);
extern waypoint *chrlvStanPathRelated(coord3d *pos, StandTile *stan);
extern s32 netIsHost(void);
extern unsigned netGetRandomSeed(void);
extern AIRecord *ailistFindById(s32 id);
extern void gevrHudmsgBottomLive(char *mess);
extern f32 getinstsize(Model *model);   /* model.c: its radius, scaled */
extern Gfx *gevrDrawWorldLabel(Gfx *gdl, const char *text, const f32 at[3], f32 range, u32 panel, s32 *laid);
extern ObjectRecord *gevrCreateItemInstanceIn(WeaponObjRecord *obj, PROP modelnum, s32 weaponid);
extern void setupUpdateObjectRoomPosition(ObjectRecord *obj);
extern void chrpropActivate(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
extern void chrpropDisable(PropRecord *prop);
extern void modelSetScale(Model *model, f32 scale);
extern void matrix_4x4_set_position_and_rotation_around_y(f32 *position, f32 angle, Mtxf *matrix);
extern void matrix_scalar_multiply(f32 scalar, f32 *matrix);
extern PropRecord *chrSpawnAtCoord(s32 body,s32 head,coord3d *pos,StandTile *stan,f32 angle,AIRecord *ai,s32 flags);
extern s32 check_cur_player_ammo_amount_in_inventory(AMMOTYPE ammotype);
extern void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection);
extern void doorUpdateBbox(DoorRecord *door);
extern void doorActivatePortal(DoorRecord *door);
extern void door7F053B10(DoorRecord *door);
extern void netSendHostDoorState(ObjectRecord *door, s32 state);
extern bool doorIsPadlockFree(DoorRecord *door);
extern unsigned netHordeStartWave(void);

#define HORDE_INTERACT_RANGE_LEVEL 220.0f
/* a house's rooms are small and its stations near each other (step 6): the player's own reach */
#define HORDE_INTERACT_RANGE (s_house?100.0f:HORDE_INTERACT_RANGE_LEVEL)
/* a station's pad at least this far from a door's, past the reach of B at the door */
#define HORDE_STATION_DOOR_CLEAR 320.0f

typedef struct {
    s32 item, ammo;
    const char *name;
} HordeWeaponDef;

static const HordeWeaponDef s_box_pool[HORDE_BOX_POOL_SIZE] = {
    { ITEM_RUGER,          AMMO_MAGNUM, "COUGAR MAGNUM" },
    { ITEM_UZI,            AMMO_9MM, "ZMG 9MM" },
    { ITEM_SPECTRE,        AMMO_9MM, "PHANTOM" },
    { ITEM_FNP90,          AMMO_9MM, "RC-P90" },
    { ITEM_AUTOSHOT,       AMMO_SHOTGUN, "AUTO SHOTGUN" },
    { ITEM_SNIPERRIFLE,    AMMO_RIFLE, "SNIPER RIFLE" },
    { ITEM_SILVERWPPK,     AMMO_9MM, "SILVER PP7" },
    { ITEM_GOLDWPPK,       AMMO_9MM, "GOLD PP7" },
    { ITEM_LASER,          AMMO_NONE, "MOONRAKER LASER" },
    { ITEM_GOLDENGUN,      AMMO_GGUN, "GOLDEN GUN" },
    { ITEM_GRENADELAUNCH,  AMMO_GRENADEROUND, "GRENADE LAUNCHER" },
    { ITEM_ROCKETLAUNCH,   AMMO_ROCKETS, "ROCKET LAUNCHER" },
};

static const HordeWeaponDef s_wall_items[HORDE_WALL_COUNT] = {
    { ITEM_SKORPION, AMMO_9MM_2, "KLOBB" },
    { ITEM_SHOTGUN,  AMMO_SHOTGUN, "SHOTGUN" },
    { ITEM_AK47,     AMMO_RIFLE, "KF7 SOVIET" },
    { ITEM_MP5K,     AMMO_9MM, "D5K DEUTSCHE" },
    { ITEM_M16,      AMMO_RIFLE, "AR33 ASSAULT RIFLE" },
    { ITEM_TOKEN,    AMMO_NONE, "BODY ARMOR" },
    { ITEM_GRENADE, AMMO_GRENADE, "2 GRENADES" },
    { ITEM_PROXIMITYMINE, AMMO_PROXMINE, "2 PROXIMITY MINES" },
};

/* Bodies by enemy kind (user, 2026-10-17): Janus marines in armour, Janus
 * special forces, the story characters as bosses, Oddjob for the swarm. */
static const s32 s_boss_bodies[]={BODY_Jaws,BODY_Xenia,BODY_Oddjob,BODY_Trevelyan_Janus,BODY_Ourumov};
#define HORDE_SWARM_SCALE 0.6f
/* The Moonraker Laser's pool in Horde (user: "Laser shouldn't have unlimited
 * ammo"): a magazine gun on the watch laser's otherwise unused ammo type. */
#define HORDE_LASER_AMMO AMMO_WATCH_LASER
#define HORDE_LASER_MAG 20
#define HORDE_LASER_CRATE 15

static HordeState s_state;
static unsigned s_id[HORDE_GUARD_SLOTS];
static uint8_t s_boss[HORDE_GUARD_SLOTS];
static HordeHold s_purchase_hold[4][3]; /* per player: B/Y together, left grip, right grip */
#define HORDE_TOUCH_TICKS 180
static s32 s_touch_st[4]={-1,-1,-1,-1};   /* hordeTouchStation */
static s32 s_touch_ticks[4];
static uint32_t s_applied_explosives[4][2], s_applied_max_ammo[4], s_applied_power;
static ObjectRecord *s_power_marker[HORDE_POWER_DROPS];
static uint32_t s_power_marker_id[HORDE_POWER_DROPS];
static s32 s_counted[HORDE_GUARD_SLOTS], s_dead_ticks[HORDE_GUARD_SLOTS], s_dropped[HORDE_GUARD_SLOTS];
static s32 s_last_attacker[HORDE_GUARD_SLOTS], s_last_hitpart[HORDE_GUARD_SLOTS];
static coord3d s_last_pos[HORDE_GUARD_SLOTS];
static s32 s_stall_ticks[HORDE_GUARD_SLOTS], s_door_ticks[HORDE_GUARD_SLOTS];
/* in the house, the room of Bond's each guard last reached (a log line once a room) */
static s32 s_room[HORDE_GUARD_SLOTS];
/* the host's play clock (ticks of 1/60 s, as the guards move: a slow frame counts at most 15), and
 * the room each player is in, for the house's room logs: a test reads the guards' walk in the
 * game's time, not the computer's (test_house_rooms, beside a busy suite) */
static u32 s_play_ticks;
static s32 s_player_room[4]={-1,-1,-1,-1};
/* the house's off-stage way round: ticks stranded out of sight, and the next route check;
 * ticks standing unseen with a way to Bond */
static s32 s_offstage[HORDE_GUARD_SLOTS], s_route_check[HORDE_GUARD_SLOTS], s_idle[HORDE_GUARD_SLOTS];
/* the room of Bond's a guard was last logged fighting him from outside (hordeRecoverGuard) */
static s32 s_fought[HORDE_GUARD_SLOTS];
#define HORDE_HOUSE_IDLE_TICKS 120   /* 2 s */
static s32 s_pads[128], s_pad_count, s_body;
/* where guards come in: the pads above, or in "Your House" its doors out of the scan
 * (gevr_house_setup.c gevrHouseHordePads); s_house: this run is in the house */
static s32 s_spawn[128], s_spawn_count, s_house;
/* the house's fallback when every way in is blocked (a guard standing in its only door):
 * the floor pads just inside them */
static s32 s_spawn_in[128], s_spawn_in_count;
/* docs/house-mixed-reality.md (owner, 2026-12-03): eight guards in the house at once */
#define HORDE_HOUSE_ALIVE 8u
static s32 s_box_pads[HORDE_BOX_SPOTS], s_wall_pads[HORDE_WALL_COUNT];
static uint32_t s_applied_grant[4];
static unsigned s_shown_phase, s_shown_wave, s_shown_secs;
static uint32_t s_applied_ammo[4], s_ammo_marker_id[HORDE_AMMO_DROPS];
static ObjectRecord *s_ammo_marker[HORDE_AMMO_DROPS];
static s32 s_pickup_ticks[4];
static f32 s_speed[HORDE_GUARD_SLOTS];   /* a guard's run-speed factor (host) */
static s32 s_doors_opened;
static s32 s_start_pad, s_spawn_failures;
/* why the last spawn try found no pad: near a player, in a player's sight, no route to one */
static s32 s_why_near, s_why_seen, s_why_cut, s_why_refused, s_why_free;
static s32 s_setup_refresh;   /* ticks to the setup break's line shown again */
static void hordeOpenDoors(void);
static void hordeFinalizePads(void);
#define HORDE_HELD_DOORS 96
static DoorRecord *s_held_doors[HORDE_HELD_DOORS];
static s32 s_held_count, s_hold_ticks;
/* The laser's own stats, restored outside Horde (it gets a finite pool there). */
static s32 s_laser_saved, s_laser_ammo, s_laser_mag;
/* each local player's station prompt, drawn over the station (gevrHordeDrawPrompt), where
 * it stands, and which station it is (for the log) */
#define HORDE_PROMPT_LEN 160
static char s_prompt[4][HORDE_PROMPT_LEN];
static f32 s_prompt_at[4][3];
static s32 s_prompt_station[4];
/* The stations in the world, so players can find them: an uncollectable
 * model on each pad, placed on every headset (the pads come from the setup,
 * the box's spot from the snapshot). The box is an ammo crate that follows
 * its relocations; each wall buy is its gun, larger and turning; armour a vest. */
static ObjectRecord *s_box_marker, *s_wall_marker[HORDE_WALL_COUNT];
/* every marker's own record, outside the game's 30 weapon slots (propobj.c
 * gevrCreateItemInstanceIn): box, wall buys, ammo drops, power drops */
static WeaponObjRecord s_marker_rec[1+HORDE_WALL_COUNT+HORDE_AMMO_DROPS+HORDE_POWER_DROPS];
static s32 s_markers_placed, s_marker_spot;
static u32 s_marker_revision;   /* the house's stations as the markers were last placed */
static s32 s_carry[2];          /* the house (step 6): the station pad + 1 each hand carries */
static f32 s_marker_yaw;
static const s32 s_wall_models[HORDE_WALL_COUNT] = {
    PROP_CHRSKORPION, PROP_CHRSHOTGUN, PROP_CHRKALASH, PROP_CHRMP5K, PROP_CHRM16, PROP_BODYARMOUR, PROP_CHRGRENADE, PROP_CHRPROXIMITYMINE };
static struct {
    SetupIntroSpawn spawn;
    struct SetupIntroItem item;
    struct SetupIntroAmmo ammo;
    SetupIntroEmpty end;
} s_intro;

const HordeState *gevrHordeState(void) { return &s_state; }
/* the wave, and whether it is being fought (gevr_house_setup.c opens its breaches) */
u32 gevrHordeWaveNow(s32 *active)
{
    *active=netHordeActive() && s_state.phase==HORDE_WAVE;
    return s_state.wave;
}

/* give_cur_player_ammo sets the pool; Horde's grants add to it, as the
 * game's own pickups do (propobj.c). */
static void hordeGiveAmmo(s32 ammo, s32 amount)
{
    if (ammo<=AMMO_NONE || ammo>=AMMOTYPE_MAX || amount<=0) return;
    give_cur_player_ammo(ammo,check_cur_player_ammo_amount_in_inventory(ammo)+amount);
}

static const char *hordeGunName(unsigned item)
{
    if (item==ITEM_WPPK) return "PP7";
    for (unsigned i=0;i<HORDE_BOX_POOL_SIZE;i++) if ((unsigned)s_box_pool[i].item==item) return s_box_pool[i].name;
    for (unsigned i=0;i<5;i++) if ((unsigned)s_wall_items[i].item==item) return s_wall_items[i].name;
    return "GUN";
}

/* The gun a new one would replace: the one in hand if it is one of the two. */
static unsigned hordeReplaceChoice(s32 me)
{
    if (me<0 || me>=4 || !s_state.guns[me][HORDE_GUN_SLOTS-1]) return 0;
    s32 prev=get_cur_playernum();set_cur_player(me);
    unsigned held=(unsigned)getCurrentPlayerWeaponId(GUNRIGHT);
    set_cur_player(prev);
    return hordeGunOwned(&s_state,(unsigned)me,held)?held:s_state.guns[me][0];
}
extern int gevrNetSlotIsLocalHuman(int slot);
static s32 hordeActingLocalSlot(void)
{
    s32 cur = get_cur_playernum();
    if (cur >= 0 && cur < 4 && gevrNetSlotIsLocalHuman(cur)) return cur;
    return netGetLocalSlot();
}
void gevrHordeText(char *text,unsigned size)
{
    s32 me=hordeActingLocalSlot();
    /* the setup break: the host's own seat has START WAVE, everyone else waits for it */
    if (netHordeActive() && hordeInSetup(&s_state)) {
        hordeSetupStatus(&s_state,netIsHost() && me==netGetLocalSlot(),gevrLocalViewCount()>=3,text,size);
        return;
    }
    hordePlayerStatus(&s_state,(me>=0 && me<4)?(unsigned)me:0,text,size);
}
/* START WAVE (net_core.c netHordeHostStart; a dedicated server's net_horde.c) */
int gevrHordeStartRun(unsigned ticks)
{
    if (!netHordeActive() || !netIsHost() || !hordeStartRun(&s_state,ticks)) return 0;
    netHordeSend(-1);
    return 1;
}
/* The host's new first wave, before anything has started (net_core.c gevrNetConfigSet) */
int gevrHordeSetStartWave(unsigned wave)
{
    if (!netHordeActive() || !netIsHost() || !hordeSetStartWave(&s_state,wave)) return 0;
    s_shown_wave=~0u;   /* the setup line names the wave */
    netHordeSend(-1);
    return 1;
}
int gevrHordeDefeated(void) { return netHordeActive() && s_state.phase==HORDE_DEFEAT; }
unsigned gevrHordeGuardId(const ChrRecord *chr)
{
    if (!netHordeActive() || !chr || !g_ChrSlots || chr<g_ChrSlots || chr>=g_ChrSlots+g_NumChrSlots) return 0;
    s32 slot=chr-g_ChrSlots;
    return slot<HORDE_GUARD_SLOTS?s_id[slot]:0;
}
int gevrHordeRadarGuards(float (*xz)[2], float *feet, int max)
{
    int n=0;
    if (!netHordeActive() || !g_ChrSlots || !xz) return 0;
    for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS && n<max;i++) {
        ChrRecord *chr=&g_ChrSlots[i];
        if (!s_id[i] || !chr->model || !chr->prop || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD) continue;
        xz[n][0]=chr->prop->pos.f[0];xz[n][1]=chr->prop->pos.f[2];
        if (feet) feet[n]=chr->ground;
        n++;
    }
    return n;
}
void gevrHordeSetGuardId(ChrRecord *chr,unsigned id)
{
    if (!netHordeActive() || !chr || !g_ChrSlots || chr<g_ChrSlots || chr>=g_ChrSlots+g_NumChrSlots) return;
    /* Companion generation is networked but never belongs to a wave. */
    if (id == GEVR_ALLY_HORDE_ID) id = 0;
    s32 slot=chr-g_ChrSlots;
    if (slot<HORDE_GUARD_SLOTS) {
        s_boss[slot]=0;
        s_id[slot]=id;s_counted[slot]=0;s_dropped[slot]=0;s_dead_ticks[slot]=0;s_stall_ticks[slot]=0;s_door_ticks[slot]=0;s_room[slot]=-1;s_fought[slot]=-1;
        s_offstage[slot]=0;s_route_check[slot]=0;s_idle[slot]=0;
        s_last_attacker[slot]=-1;s_last_hitpart[slot]=0;
        if (chr->prop) s_last_pos[slot]=chr->prop->pos;
    }
}

static void hordeStationPads(void)
{
    /* Distribute Mystery Box relocation spots and Wall Buy stations across
     * non-spawn pads so rooms around the arena host distinct stations. A
     * station by a door took the B/grip meant for the door (user, 2026-10-17:
     * Archives' body armour in front of a door, the KF7 over the
     * interrogation room's), so pads near any door are left to the guards. */
    coord3d doors[64];
    /* the house (step 6): on its clear walls and table tops, where a player moved them */
    if (s_house && gevrHouseHordeStations(s_start_pad,s_box_pads,(s32)HORDE_BOX_SPOTS,s_wall_pads,(s32)HORDE_WALL_COUNT))
        return;
    s32 ndoors=0, pads=0;
    if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[pads].plink) pads++;
    for (PropDefHeaderRecord *p=g_CurrentSetup.propDefs;p && p->type!=PROPDEF_END && ndoors<64;
         p=(PropDefHeaderRecord *)((u32 *)p+sizepropdef(p))) {
        s32 pad=p->type==PROPDEF_DOOR?((ObjectRecord *)p)->pad:-1;
        if (pad<0) continue;
        if (isNotBoundPad(pad)) { if (pad<pads) doors[ndoors++]=g_CurrentSetup.pads[pad].pos; }
        else if (g_CurrentSetup.boundpads) {
            s32 bound=0;while (g_CurrentSetup.boundpads[bound].plink) bound++;
            if (getBoundPadNum(pad)<bound) doors[ndoors++]=g_CurrentSetup.boundpads[getBoundPadNum(pad)].pos;
        }
    }
    s32 open[128], nopen=0;
    for (s32 i=0;i<s_pad_count;i++) {
        if (s_pads[i]==s_start_pad) continue;
        coord3d *at=&g_CurrentSetup.pads[s_pads[i]].pos;
        s32 clear=TRUE;
        for (s32 d=0;d<ndoors && clear;d++) {
            f32 dx=at->x-doors[d].x, dy=at->y-doors[d].y, dz=at->z-doors[d].z;
            if (dx*dx+dz*dz<HORDE_STATION_DOOR_CLEAR*HORDE_STATION_DOOR_CLEAR && dy*dy<250.0f*250.0f) clear=FALSE;
        }
        if (clear) open[nopen++]=s_pads[i];
    }
    if (!nopen) {   /* tiny arenas can share stations, but only on reachable pads */
        nopen=0;
        for (s32 i=0;i<s_pad_count;i++) if (s_pads[i]!=s_start_pad) open[nopen++]=s_pads[i];
        if (!nopen) open[nopen++]=s_start_pad;
    }
    s32 pool=nopen>0?nopen:1;
    for (unsigned b=0;b<HORDE_BOX_SPOTS;b++)
        s_box_pads[b]=nopen?open[(b*pool)/HORDE_BOX_SPOTS]:0;
    for (unsigned w=0;w<HORDE_WALL_COUNT;w++) {
        s32 idx=((w+1)*pool)/(HORDE_WALL_COUNT+1);
        if (nopen>1 && open[idx%pool]==s_box_pads[0]) idx++;
        s_wall_pads[w]=nopen?open[idx%pool]:0;
    }
}

/* Record the ROM's existing guard pads before suppressing mission entities.
 * The most common guard body avoids spawning Archives' story characters. */
void gevrHordePrepareSetup(void)
{
    s_pad_count=s_spawn_count=s_spawn_in_count=s_house=0; s_body=BODY_Russian_Soldier;
    if (!netHordeActive()) return;
    s32 pads=0, bodies[128]={0}, most=0;
    if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[pads].plink) pads++;
    for (PropDefHeaderRecord *p=g_CurrentSetup.propDefs;p && p->type!=PROPDEF_END;
         p=(PropDefHeaderRecord *)((u32 *)p+sizepropdef(p))) {
        if (p->type==PROPDEF_GUARD) {
            GuardRecord *guard=(GuardRecord *)p;
            if (guard->BodyID<128 && ++bodies[guard->BodyID]>most) {
                s_body=guard->BodyID; most=bodies[s_body];
            }
        }
    }
    s_house=gevrHouseSetupPadCount()>0;
    if (s_house) {
        /* the scanned home: its floor pads, the most open first, are the start and the
         * stations; guards come in at its doors */
        s_pad_count=gevrHouseHordePads(s_pads,128,s_spawn,128,&s_spawn_count,s_spawn_in,128,&s_spawn_in_count);
        sysLogPrintf(LOG_NOTE,"horde: in the house, %d floor pads, %d spawn pads (%d inside them), Bond starts on pad %d",
            s_pad_count,s_spawn_count,s_spawn_in_count,s_pad_count?s_pads[0]:-1);
    } else {
        s_pad_count=gevrArenaPads(s_pads,128);
        memcpy(s_spawn,s_pads,sizeof(s_pads[0])*(size_t)s_pad_count);s_spawn_count=s_pad_count;
    }
    /* Preserve the setup's starting pad, but none of its inventory/cameras. */
    s32 start=s_pad_count?s_pads[0]:0;
    const unsigned sizes[INTROTYPE_MAX]={sizeof(SetupIntroSpawn),sizeof(struct SetupIntroItem),
        sizeof(struct SetupIntroAmmo),sizeof(struct SetupIntroSwirl),sizeof(struct SetupIntroAnim),
        sizeof(struct SetupIntroCuff),sizeof(SetupIntroCamera),sizeof(struct SetupIntroWatch),
        sizeof(struct SetupIntroCredits),sizeof(SetupIntroEmpty)};
    SetupIntroEmpty *intro=(SetupIntroEmpty *)g_CurrentSetup.intro;
    for (s32 i=0;!s_house && intro && i<128 && intro->type>=0 && intro->type<INTROTYPE_END;i++) {
        if (intro->type==INTROTYPE_SPAWN) {
            s32 index=((SetupIntroSpawn *)intro)->index;
            if (index>=0 && index<pads && g_CurrentSetup.pads[index].stan) {start=index;break;}
        }
        intro=(SetupIntroEmpty *)((u8 *)intro+sizes[intro->type]);
    }
    s_start_pad=start;
    memset(&s_intro,0,sizeof(s_intro));
    s_intro.spawn.type=INTROTYPE_SPAWN;s_intro.spawn.index=start;
    s_intro.item.type=INTROTYPE_ITEM;s_intro.item.item_right=ITEM_WPPK;
    s_intro.ammo.type=INTROTYPE_AMMO;s_intro.ammo.ammo_type=AMMO_9MM;s_intro.ammo.ammo_amount=42;
    s_intro.end.type=INTROTYPE_END;
    g_CurrentSetup.intro=(void *)&s_intro;
    hordeStationPads();
}

s32 gevrHordeStartPad(void)
{
    return netHordeActive() && s_house ? s_start_pad : -1;
}

/*
 * A joiner in the host's house: the host's start, not its own. The host starts where its
 * headset stands; a joiner with none took the most open floor, and a PC that joined the
 * owner's house (2026-12-07) started alone in a room no walk joins to his: the guards went
 * there and the two never met. A late joiner's load has the host's start; one that loaded
 * with the round (the host packs it a second after its own load) takes it here, and in the
 * setup break a joiner not standing in by headset goes there.
 */
static void hordeHostStart(void)
{
    extern s32 gevrHouseLevelNetStart(void);
    extern void gevrTeleportPlace(const coord3d *pos, StandTile *stan);
    const s32 first=gevrHouseSetupFirstPad(), at=gevrHouseLevelNetStart();
    if (!s_house || netIsHost() || at<0 || at>=gevrHouseSetupPadCount() || first+at==s_start_pad) return;
    s32 was=s_start_pad, me=netGetLocalSlot();
    s_start_pad=first+at;
    s_intro.spawn.index=s_start_pad;
    f32 head[3];
    PadRecord *pad=&g_CurrentSetup.pads[s_start_pad];
    s32 moved=hordeInSetup(&s_state) && me>=0 && me<4 && g_playerPointers[me] && pad->stan
        && !gevrHouseHeadWorld(head);
    if (moved) {
        s32 prev=get_cur_playernum();
        set_cur_player(me);
        gevrTeleportPlace(&pad->pos,pad->stan);
        set_cur_player(prev);
    }
    sysLogPrintf(LOG_NOTE,"horde: the host's start, pad %d (was %d)%s",s_start_pad,was,
        moved?"; Bond goes there":"");
}

int gevrHordeSkipProp(int type)
{
    if (!netHordeActive()) return FALSE;
    if (type>=PROPDEF_OBJECTIVE_START && type<=PROPDEF_WATCH_MENU_OBJECTIVE_TEXT) return TRUE;
    switch (type) {
    case PROPDEF_GUARD:case PROPDEF_GUARD_ATTRIBUTE:case PROPDEF_KEY:case PROPDEF_HAT:
    case PROPDEF_COLLECTABLE:case PROPDEF_WATCH_MENU_OBJECTIVE_TEXT:case PROPDEF_CAMERAPOS:
    case PROPDEF_OBJECTIVE_START:case PROPDEF_OBJECTIVE_ENTER_ROOM:
    case PROPDEF_OBJECTIVE_DEPOSIT_OBJECT_IN_ROOM:case PROPDEF_OBJECTIVE_PHOTOGRAPH:
    case PROPDEF_CCTV:case PROPDEF_AUTOGUN:case PROPDEF_VEHICHLE:case PROPDEF_AIRCRAFT:
    case PROPDEF_LINK:case PROPDEF_SWITCH:case PROPDEF_SAFE_ITEM:
    case PROPDEF_RENAME:case PROPDEF_TAG:
    case PROPDEF_TANK:case PROPDEF_GAS_RELEASING:return TRUE;
    default:return FALSE;
    }
}

/* Horde's laser stats while in Horde, the game's own anywhere else. */
static void hordeLaserStats(s32 horde)
{
    WeaponStats *laser=get_ptr_item_statistics(ITEM_LASER);
    if (!laser) return;
    if (!s_laser_saved) {
        s_laser_saved=TRUE;s_laser_ammo=laser->AmmoType;s_laser_mag=laser->MagSize;
    }
    laser->AmmoType=horde?HORDE_LASER_AMMO:s_laser_ammo;
    laser->MagSize=horde?HORDE_LASER_MAG:s_laser_mag;
}

void gevrHordeStageLoaded(void)
{
    hordeLaserStats(netHordeActive());
    hordeInitAt(&s_state,netGetRandomSeed(),netHordeActive()?netHordeStartWave():1);
    for (unsigned p=0;p<4;p++) s_state.guns[p][0]=ITEM_WPPK;   /* the intro's PP7 */
    /* every fresh run waits in its setup break for the host (horde_rules.h hordeHoldSetup) */
    if (netHordeActive()) hordeHoldSetup(&s_state);
    memset(s_speed,0,sizeof(s_speed));memset(s_boss,0,sizeof(s_boss));
    memset(s_purchase_hold,0,sizeof(s_purchase_hold));
    memset(s_applied_explosives,0,sizeof(s_applied_explosives));
    memset(s_applied_max_ammo,0,sizeof(s_applied_max_ammo));s_applied_power=0;
    memset(s_power_marker,0,sizeof(s_power_marker));memset(s_power_marker_id,0,sizeof(s_power_marker_id));
    s_doors_opened=FALSE;s_held_count=0;s_hold_ticks=0;s_spawn_failures=0;
    memset(s_id,0,sizeof(s_id));memset(s_counted,0,sizeof(s_counted));
    memset(s_dead_ticks,0,sizeof(s_dead_ticks));
    memset(s_last_attacker,0xff,sizeof(s_last_attacker));   /* -1: no player hit it */
    memset(s_last_hitpart,0,sizeof(s_last_hitpart));
    memset(s_applied_grant,0,sizeof(s_applied_grant));
    memset(s_dropped,0,sizeof(s_dropped));memset(s_applied_ammo,0,sizeof(s_applied_ammo));
    memset(s_ammo_marker,0,sizeof(s_ammo_marker));memset(s_ammo_marker_id,0,sizeof(s_ammo_marker_id));
    memset(s_pickup_ticks,0,sizeof(s_pickup_ticks));
    s_shown_phase=~0u;s_shown_wave=~0u;s_shown_secs=~0u;
    memset(s_prompt,0,sizeof(s_prompt));memset(s_touch_ticks,0,sizeof(s_touch_ticks));
    s_box_marker=NULL;memset(s_wall_marker,0,sizeof(s_wall_marker));   /* the stage's objects went with it */
    s_markers_placed=FALSE;s_marker_spot=-1;s_marker_yaw=0.0f;s_carry[0]=s_carry[1]=0;
    if (netHordeActive()) {
        gevrBotNavForget();
        hordeOpenDoors();
        hordeFinalizePads();
        hordeStationPads();
    }
}
void gevrHordeApplyState(const HordeState *state)
{
    if (!netHordeActive() || (s32)(state->revision-s_state.revision)<0) return;
    s_state=*state;
}
void gevrHordeDefeat(void)
{
    if (!netHordeActive() || !netIsHost() || s_state.phase==HORDE_DEFEAT) return;
    s_state.phase=HORDE_DEFEAT;s_state.revision++;
    for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++) if(s_id[i] && g_ChrSlots[i].model)
        chrStopFiring(&g_ChrSlots[i]);
    gevrAllyStop(); /* defeat pauses action ticks; clear companion fire now */
    netHordeSend(-1);
}
void gevrHordeRevived(void)
{
    if (!netHordeActive() || !netIsHost() || s_state.phase==HORDE_DEFEAT) return;
    if (s_state.revives<UINT32_MAX) s_state.revives++;
    s_state.revision++;netHordeSend(-1);
}
void gevrHordeBecameHost(void)
{
    if (!netHordeActive()) return;
    unsigned expected=s_state.alive, next=s_state.next_id;
    s_state.alive=0;
    for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++) {
        ChrRecord *chr=&g_ChrSlots[i];
        s_counted[i]=!chr->model || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD;
        s_dropped[i]=s_counted[i];
        if (s_id[i] && !s_counted[i]) s_state.alive++;
        /* State may lag the last reliable spawn; never reuse an adopted ID. */
        if (s_id[i]>=s_state.next_id) s_state.next_id=s_id[i]+1;
    }
    /* A reliable spawn may arrive just before its director update. Account
     * for it once, and replace missing actors rather than skipping enemies. */
    unsigned extra=s_state.next_id>=next?s_state.next_id-next:0;
    if (extra>s_state.remaining) extra=s_state.remaining;
    s_state.remaining-=extra;
    if (expected+extra>s_state.alive) {
        unsigned missing=expected+extra-s_state.alive;
        s_state.remaining=s_state.remaining+missing>HORDE_MAX_QUOTA?HORDE_MAX_QUOTA:s_state.remaining+missing;
    }
    /* Another client may hold newer revisions from the old host than this one
     * did; jump past them so the snapshots are not dropped as stale. */
    s_state.revision+=0x10000;netHordeSend(-1);
}

void gevrHordeNotifyGuardHit(ChrRecord *chr, int attacker, int hitpart)
{
    if (!netHordeActive() || !netIsHost() || s_state.phase==HORDE_DEFEAT || !chr || !g_ChrSlots) return;
    s32 slot=chr-g_ChrSlots;
    if (slot<0 || slot>=g_NumChrSlots || slot>=HORDE_GUARD_SLOTS || !s_id[slot] || s_counted[slot]) return;
    /* Only a known player's hit pays; anything else credits nobody (not slot 0, the host). */
    unsigned who=(attacker>=0 && attacker<4)?(unsigned)attacker:4;
    s_last_attacker[slot]=who<4?(s32)who:-1;
    s_last_hitpart[slot]=hitpart;
    s32 lethal=(chr->maxdamage>0.0f && chr->damage>=chr->maxdamage)
        || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD;
    if (lethal) {
        s_counted[slot]=TRUE;
        hordeEnemyKilled(&s_state,TRUE,who,hitpart==HIT_HEAD);
        netHordeSend(-1);
    } else if (who<4) {
        hordeRewardHit(&s_state,who);
    }
}

int gevrHordeBossNoStun(const ChrRecord *chr)
{
    unsigned id=gevrHordeGuardId(chr);
    return id && s_boss[chr-g_ChrSlots] && chr->damage<chr->maxdamage;
}
int gevrHordeInstaKill(const ChrRecord *chr)
{
    return netIsHost() && s_state.instakill_ticks && gevrHordeGuardId(chr) && s_state.phase!=HORDE_DEFEAT;
}

/* A body (the player's prop, at eye height) up from a station's pad. The house's pads lie on
 * its floor (gevr_house_station.c stationPlacePad), so a player standing at one is ~167 up:
 * past the level's 150, no prompt, B or host check took a standing player there (headset
 * 2026-12-07, the owner's buying "kinda janky"; the test headset lay on a desk, 84 up).
 * There it counts from just below the floor to a tall player's eyes, never the floor above
 * or below. */
static s32 hordeBodyUp(f32 dy)
{
    return s_house?dy>=-30.0f && dy<=250.0f:dy>=-150.0f && dy<=150.0f;
}
static s32 hordeNearPadAt(const f32 pos[3], s32 pad_id, f32 radius)
{
    if (!g_CurrentSetup.pads || pad_id<0) return FALSE;
    coord3d *at=&g_CurrentSetup.pads[pad_id].pos;
    f32 dx=pos[0]-at->x, dy=pos[1]-at->y, dz=pos[2]-at->z;
    return dx*dx+dz*dz<=radius*radius && hordeBodyUp(dy);
}

static s32 hordeNearPad(s32 slot, s32 pad_id, f32 radius)
{
    if (slot<0 || slot>=4 || !g_playerPointers[slot] || !g_playerPointers[slot]->prop) return FALSE;
    if (gevrCoopDowned(slot)) return FALSE;
    return hordeNearPadAt(g_playerPointers[slot]->prop->pos.f,pad_id,radius);
}

/* Stations: 0 the box, 1..HORDE_WALL_COUNT the wall buys. The prompt, B, the grip and a
 * hold all take the nearest in reach (owner 2026-12-07, buying "kinda janky": the box came
 * first, so a wall buy beside it showed the box and a grip at the wall bought nothing).
 * A body is measured to the station's pad as before. A hand in the house is measured to
 * the thing it sees, the marker on its wall, table or floor: a wall's pad is on the floor
 * under it. */
#define HORDE_HAND_RANGE (s_house?50.0f:110.0f)
static s32 hordeStationPad(unsigned st)
{
    return st==0?s_box_pads[s_state.box_spot%HORDE_BOX_SPOTS]:st<=HORDE_WALL_COUNT?s_wall_pads[st-1]:-1;
}
static const char *hordeStationName(unsigned st)
{
    return st==0?"the box":st<=HORDE_WALL_COUNT?s_wall_items[st-1].name:"nothing";
}
/* across and up from station st; 1 when in reach */
static s32 hordeStationReach(const f32 *at, s32 hand, unsigned st, f32 *across, f32 *up)
{
    const s32 pad=hordeStationPad(st);
    *across=*up=-1.0f;
    if (pad<0 || !g_CurrentSetup.pads) return FALSE;
    const f32 *ref=g_CurrentSetup.pads[pad].pos.f;
    ObjectRecord *marker=st==0?s_box_marker:s_wall_marker[st-1];
    if (hand && s_house && marker && marker->prop) ref=marker->prop->pos.f;
    const f32 dx=at[0]-ref[0],dz=at[2]-ref[2];
    *across=sqrtf(dx*dx+dz*dz);*up=at[1]-ref[1];
    if (*across>(hand?HORDE_HAND_RANGE:HORDE_INTERACT_RANGE)) return FALSE;
    /* a hand in the house: at the thing, or just over a crate's top */
    if (hand && s_house && marker) return *up>=-50.0f && *up<=80.0f;
    return hand?*up>=-150.0f && *up<=150.0f:hordeBodyUp(*up);
}
/* the nearest station in reach, or -1; any: the nearest of all, for the log */
static s32 hordeNearestStation(const f32 *at, s32 hand, s32 any, f32 *across, f32 *up)
{
    s32 best=-1;
    f32 a,u,ba=0.0f,bu=0.0f;
    for (unsigned st=0;st<=HORDE_WALL_COUNT;st++) {
        const s32 in=hordeStationReach(at,hand,st,&a,&u);
        if (a<0.0f || !(in || any) || (best>=0 && a>=ba)) continue;
        best=(s32)st;ba=a;bu=u;
    }
    if (across) *across=ba;
    if (up) *up=bu;
    return best;
}

static void hordePower(unsigned kind, s32 collector)
{
    s_state.power_kind=kind;s_state.power_seq++;s_state.revision++;
    if (kind==HORDE_POWER_MAX_AMMO) s_state.max_ammo_seq++;
    else if (kind==HORDE_POWER_INSTAKILL) s_state.instakill_ticks=HORDE_INSTAKILL_TICKS;
    else if (kind==HORDE_POWER_NUKE) {
        coord3d impact={0};
        for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++) {
            ChrRecord *chr=&g_ChrSlots[i];
            if (!s_id[i] || !chr->model || !chr->prop || s_counted[i]
                || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD) continue;
            chr->damage=chr->maxdamage;
            gevrHordeNotifyGuardHit(chr,collector,HIT_CHEST);
            triggered_on_shot_hit(chr,&impact,0,HIT_CHEST,ITEM_GRENADE);
        }
    }
}

int gevrHordeHandleAction(int slot, unsigned action, unsigned item)
{
    if (!netHordeRunning() || !netIsHost() || slot<0 || slot>=4 || gevrCoopDowned(slot)) return 0;
    if (s_state.phase==HORDE_DEFEAT || netPlayerIsSpectator(slot) || !netLobbySlotConnected(slot)) return 0;
    if (action==HORDE_ACT_AMMO_PICKUP || action==HORDE_ACT_POWER_PICKUP) {
        PropRecord *player=g_playerPointers[slot]?g_playerPointers[slot]->prop:NULL;
        if (!player) return 0;
        unsigned power=action==HORDE_ACT_POWER_PICKUP;
        for (unsigned i=0;i<(power?HORDE_POWER_DROPS:HORDE_AMMO_DROPS);i++) {
            /* Both records start with id, lifetime and position. Copy to avoid aliasing. */
            HordeAmmoDrop entry;
            if (power) memcpy(&entry,&s_state.powers[i],sizeof(entry));
            else entry=s_state.ammo[i];
            HordeAmmoDrop *drop=&entry;
            if (!item || drop->id!=item) continue;
            f32 dx=player->pos.x-drop->pos[0],dy=player->pos.y-drop->pos[1],dz=player->pos.z-drop->pos[2];
            StandTile *tile=player->stan;
            coord3d probe={.x=drop->pos[0],.y=drop->pos[1]+16,.z=drop->pos[2]};
            f32 floor=probe.y;
            StandTile *drop_tile=stanFindTileBelowPos(&probe,NULL,&floor);
            /* walls, closed doors and another floor stop it; objects do not (headset 2026-12-07:
             * a crate 79 cm away "something between", the player in the house desk's solid box;
             * a level's crates and desks, and the stations' own markers, did the same) */
            const char *why=dx*dx+dz*dz>110.0f*110.0f?"too far across":dy<-30.0f || dy>220.0f?"too far up or down"
                :!tile?"the player on no floor":!drop_tile?"the crate on no floor"
                :!stanTestLineUnobstructed(&tile,player->pos.x,player->pos.z,drop->pos[0],drop->pos[2],
                    CDTYPE_DOORS|CDTYPE_PATHBLOCKER,40,40,0,1)?"a door or blocker between"
                :tile!=drop_tile?"the way there ends on another floor":NULL;
            if (why) {
                /* once a crate and a reason: the reach is asked four times a second */
                static uint32_t s_told_id;
                static const char *s_told_why;
                if (s_told_id!=drop->id || s_told_why!=why) {
                    s_told_id=drop->id;s_told_why=why;
                    sysLogPrintf(LOG_NOTE,"horde: %s %u for slot %d refused: %s (%.0f across, %.0f up; rooms %d and %d)",
                        power?"power":"crate",drop->id,slot,why,sqrtf(dx*dx+dz*dz),dy,
                        player->stan?(s32)player->stan->room:-1,drop_tile?(s32)drop_tile->room:-1);
                }
                return 0;
            }
            sysLogPrintf(LOG_NOTE,"horde: %s %u taken by slot %d (%.0f across, %.0f up)",power?"power":"crate",drop->id,slot,
                sqrtf(dx*dx+dz*dz),dy);
            if (power) {
                unsigned kind=s_state.powers[i].kind;
                s_state.powers[i].id=s_state.powers[i].ticks=0;
                hordePower(kind,slot);
            } else {
                s_state.ammo[i].id=s_state.ammo[i].ticks=0;
                s_state.ammo_grants[slot]++;s_state.revision++;
            }
            return 1;
        }
        return 0;
    }
    /* item: a wall's index in the low byte; the gun to give up in the next */
    unsigned replace=(item>>8)&255;
    item&=255;
    /* the body near the station: a prompt's reach and a quarter, or a grip's hand at arm's
     * length (in the house the hand's 50 cm and an arm's 100 pass the body's 125) */
    const f32 reach=HORDE_INTERACT_RANGE*1.25f>HORDE_HAND_RANGE+100.0f?HORDE_INTERACT_RANGE*1.25f:HORDE_HAND_RANGE+100.0f;
    if (action==HORDE_ACT_BOX || ((action==HORDE_ACT_WALL_BUY || action==HORDE_ACT_WALL_AMMO) && item<HORDE_WALL_COUNT)) {
        const unsigned st=action==HORDE_ACT_BOX?0:item+1;
        const s32 pad=hordeStationPad(st);
        if (!hordeNearPad(slot,pad,reach)) {
            f32 across=-1.0f,up=-1.0f;
            if (slot>=0 && slot<4 && g_playerPointers[slot] && g_playerPointers[slot]->prop)
                hordeStationReach(g_playerPointers[slot]->prop->pos.f,FALSE,st,&across,&up);
            sysLogPrintf(LOG_NOTE,"horde: %s for slot %d refused: %.0f across and %.0f up from its pad (host reach %.0f)%s",
                hordeStationName(st),slot,across,up,reach,gevrCoopDowned(slot)?", downed":"");
            return 0;
        }
    }
    if (action==HORDE_ACT_BOX) {
        return hordeUseBox(&s_state,(unsigned)slot,(unsigned)s_box_pool[s_state.box_weapon%HORDE_BOX_POOL_SIZE].item,replace)!=0;
    }
    if ((action==HORDE_ACT_WALL_BUY || action==HORDE_ACT_WALL_AMMO) && item<HORDE_WALL_COUNT) {
        if (item==5 && g_playerPointers[slot]->bondarmour>=1.0f) return 0;
        return hordeBuyWall(&s_state,(unsigned)slot,item,action==HORDE_ACT_WALL_AMMO,
            item<5?(unsigned)s_wall_items[item].item:0,replace);
    }
    return 0;
}

/* The station a player last used (B or a grip on it, bought or refused): its prompt shows a
 * while even where the body is nearest another station or none (a grip reaches a house's wall
 * station from beside another; a refusal said only on the prompt must be seen) */
static void hordeTouchStation(s32 me, s32 st)
{
    if (me<0 || me>=4 || st<0) return;
    s_touch_st[me]=st;s_touch_ticks[me]=HORDE_TOUCH_TICKS;
}

/* B: the player standing at a station. The grip: the hand reaching it, so a
 * grip meant for a holster, a pickup or a door beside one buys nothing. */
/* a station's answer: in the log; the player reads it on the station's own prompt, over the
 * station (owner 2026-12-10: not "pinned in my view") */
static void hordeSay(const char *msg)
{
    sysLogPrintf(LOG_NOTE,"horde: station says %s",msg);
}
/* Why station st will not sell to player me now, or NULL. One rule for the hold, the
 * prompt and the buy: a hold fills only when its buy would go through (owner 2026-12-09:
 * "it still lets me try to buy things i don't have points for... lets the percentage go
 * all the way up and then nothing buys"). */
static const char *hordeStationRefusal(s32 me, s32 st, char *buf, size_t n)
{
    if (st<0 || me<0 || me>=4 || !g_playerPointers[me]) return NULL;
    if (st==0) {
        if (s_state.box_state!=HORDE_BOX_IDLE || s_state.credits[me]>=HORDE_BOX_COST) return NULL;
        snprintf(buf,n,"NEED %u MORE PTS",(unsigned)(HORDE_BOX_COST-s_state.credits[me]));
        return buf;
    }
    const unsigned w=(unsigned)st-1;
    if (w>=HORDE_WALL_COUNT) return NULL;
    if (w==5 && g_playerPointers[me]->bondarmour>=1.0f) return "BODY ARMOR ALREADY FULL";
    if (w>=6) {
        s32 prev=get_cur_playernum();
        set_cur_player(me);
        const s32 full=check_cur_player_ammo_amount_in_inventory(s_wall_items[w].ammo)
                       >=get_max_ammo_for_type(s_wall_items[w].ammo);
        set_cur_player(prev);
        if (full) return "EXPLOSIVES ALREADY FULL";
    }
    if (w<5 && hordeGunOwned(&s_state,(unsigned)me,(unsigned)s_wall_items[w].item)) return "AMMO DROPS FROM ENEMIES";
    const uint32_t cost=hordeWallCost(w,FALSE);
    if (s_state.credits[me]>=cost) return NULL;
    snprintf(buf,n,"NEED %u MORE PTS",(unsigned)(cost-s_state.credits[me]));
    return buf;
}
static int hordeUseFor(s32 me, const f32 *hand)
{
    if (!netHordeRunning()) return 0;
    s32 prev=get_cur_playernum();
    if (me<0 || me>=4 || !g_playerPointers[me] || !g_playerPointers[me]->prop
        || netPlayerIsSpectator(me) || gevrCoopDowned(me)) return 0;
    const f32 *at=hand?hand:g_playerPointers[me]->prop->pos.f;
    const s32 st=hordeNearestStation(at,hand!=NULL,FALSE,NULL,NULL);
    if (st<0) return 0;
    hordeTouchStation(me,st);
    {
        char why[48];
        const char *no=hordeStationRefusal(me,st,why,sizeof(why));
        if (no) { set_cur_player(me);hordeSay(no);set_cur_player(prev);return 1; }
    }
    if (st==0) {
        if (s_state.box_state==HORDE_BOX_IDLE) {
            if (me==netGetLocalSlot()) netHordeRequestAction(HORDE_ACT_BOX,0);
            else netHordeRequestActionSlot(me,HORDE_ACT_BOX,0);
            return 1;
        }
        if (s_state.box_state==HORDE_BOX_READY && s_state.box_buyer==(unsigned)me) {
            unsigned item=hordeReplaceChoice(me)<<8;
            if (me==netGetLocalSlot()) netHordeRequestAction(HORDE_ACT_BOX,item);
            else netHordeRequestActionSlot(me,HORDE_ACT_BOX,item);
            return 1;
        }
        return 0;
    }
    {
        const unsigned w=(unsigned)st-1;
        unsigned item=w|(w<5?hordeReplaceChoice(me)<<8:0);
        if (me==netGetLocalSlot()) netHordeRequestAction(HORDE_ACT_WALL_BUY,item);
        else netHordeRequestActionSlot(me,HORDE_ACT_WALL_BUY,item);
        return 1;
    }
}

/* Include box spot, phase and weapon in the key: a roll/relocation cannot
 * turn one continuous hold into a second transaction. */
static unsigned hordeHoldTargetFor(s32 me, const f32 *hand)
{
    if (!netHordeRunning() || s_state.phase==HORDE_DEFEAT || me<0 || me>=4
        || !g_playerPointers[me] || !g_playerPointers[me]->prop || netPlayerIsSpectator(me)
        || gevrCoopDowned(me) || g_playerPointers[me]->bonddead
        || g_playerPointers[me]->watch_animation_state || g_playerPointers[me]->mpmenuon) return 0;
    const f32 *at=hand?hand:g_playerPointers[me]->prop->pos.f;
    const s32 st=hordeNearestStation(at,hand!=NULL,FALSE,NULL,NULL);
    char why[48];
    if (hordeStationRefusal(me,st,why,sizeof(why))) return 0; /* nothing to fill: the prompt says why */
    if (st==0) {
        if (s_state.box_state==HORDE_BOX_IDLE || (s_state.box_state==HORDE_BOX_READY && s_state.box_buyer==(unsigned)me))
            return 256+s_state.box_spot*64+s_state.box_state*16+s_state.box_weapon;
        return 0;
    }
    return st>0?(unsigned)st:0;
}
/* a press at a station that will not sell: what it said, for the log; 1 if there was one */
static int hordeLogRefusal(s32 me, const f32 *hand, const char *by)
{
    if (!netHordeRunning() || me<0 || me>=4 || !g_playerPointers[me] || !g_playerPointers[me]->prop) return 0;
    const s32 st=hordeNearestStation(hand?hand:g_playerPointers[me]->prop->pos.f,hand!=NULL,FALSE,NULL,NULL);
    char why[48];
    const char *no=hordeStationRefusal(me,st,why,sizeof(why));
    if (!no) return 0;
    hordeTouchStation(me,st);
    sysLogPrintf(LOG_NOTE,"horde: %s at %s buys nothing: %s (%u pts)",by,hordeStationName((unsigned)st),no,
        (unsigned)s_state.credits[me]);
    return 1;
}

/* The log of each buy hold (owner 2026-12-07: buying "kinda janky... not sure what it is"):
 * what it was on, the hand's reach from it when it pauses, goes on, is cancelled or buys */
static const char *hordeHoldName(unsigned target)
{
    return target>=256?"the box":target>=1 && target<=HORDE_WALL_COUNT?s_wall_items[target-1].name:"nothing";
}
static void hordeHoldReach(s32 me, unsigned target, const f32 *hand, f32 *across, f32 *up)
{
    const unsigned st=target>=256?0:target>=1 && target<=HORDE_WALL_COUNT?target:HORDE_WALL_COUNT+1;
    hordeStationReach(hand?hand:g_playerPointers[me]->prop->pos.f,hand!=NULL,st,across,up);
}
static void hordeHoldLog(s32 me, int channel, const HordeHold *was, const HordeHold *now, unsigned target, s32 bought,
                         const f32 *hand)
{
    static const char *const by[3]={"B","the off hand's grip","the gun hand's grip"};
    static s32 s_paused[4][3];
    const f32 range=hand?HORDE_HAND_RANGE:HORDE_INTERACT_RANGE;
    f32 across,up;
    if (!was->down && now->down) {
        s_paused[me][channel]=0;
        if (now->target) {
            hordeHoldReach(me,now->target,hand,&across,&up);
            sysLogPrintf(LOG_NOTE,"horde: hold on %s by %s, %.0f across and %.0f up from it (reach %.0f)",
                hordeHoldName(now->target),by[channel],across,up,range);
        } else if (hand) sysLogPrintf(LOG_NOTE,"horde: %s at no station (reach %.0f)",by[channel],range);
        return;
    }
    if (bought) {
        sysLogPrintf(LOG_NOTE,"horde: hold done on %s by %s",hordeHoldName(was->target),by[channel]);
        return;
    }
    if (was->target && !now->target) {
        sysLogPrintf(LOG_NOTE,"horde: hold on %s cancelled: %s moved to %s",hordeHoldName(was->target),by[channel],
            hordeHoldName(target));
        return;
    }
    if (now->target && !target && !s_paused[me][channel]) {
        s_paused[me][channel]=1;
        hordeHoldReach(me,now->target,hand,&across,&up);
        sysLogPrintf(LOG_NOTE,"horde: hold on %s paused at %u%%: %s %.0f across and %.0f up from it (reach %.0f)",
            hordeHoldName(now->target),now->ticks*100/HORDE_HOLD_TICKS,by[channel],across,up,range);
    } else if (now->target && target && s_paused[me][channel]) {
        s_paused[me][channel]=0;
        sysLogPrintf(LOG_NOTE,"horde: hold on %s goes on at %u%%",hordeHoldName(now->target),now->ticks*100/HORDE_HOLD_TICKS);
    }
}
/* The house's setup break (step 6): the grip takes a station's thing and carries it; let go,
 * it lands on the wall, table top or floor there (gevr_house_station.c). The host's, until
 * co-op shares where they stand. */
static int hordeHouseGrab(int ctrl, const f32 hand[3])
{
    if (!s_house || !hand || ctrl<0 || ctrl>1 || !hordeInSetup(&s_state) || !netIsHost()) return 0;
    s32 pads[1+HORDE_WALL_COUNT];
    pads[0]=s_box_pads[s_state.box_spot%HORDE_BOX_SPOTS];
    for (unsigned w=0;w<HORDE_WALL_COUNT;w++) pads[1+w]=s_wall_pads[w];
    for (unsigned i=0;i<1+HORDE_WALL_COUNT;i++) {
        if (s_carry[ctrl^1]==pads[i]+1 || !gevrHouseStationGrabbable(pads[i],hand)) continue;
        s_carry[ctrl]=pads[i]+1;
        gevrHouseStationCarry(pads[i],hand);
        return 1;
    }
    return 0;
}
static void hordeHouseCarryTick(void)
{
    extern void gevrHouseStationTestMove(void);
    const s32 setup=hordeInSetup(&s_state);
    for (int c=0;c<2;c++) if (s_carry[c] && !setup) {   /* the wave started: it lands where it is */
        gevrHouseStationLetGo(s_carry[c]-1);s_carry[c]=0;
    }
    if (setup && netIsHost()) gevrHouseStationTestMove();
}
void gevrHordeHoldInput(int channel, int pressed, int held, const float *hand, unsigned ticks)
{
    if (channel<0 || channel>=3) return;
    if (channel>=1 && s_carry[channel-1]) {
        s32 pad=s_carry[channel-1]-1;
        if (held && hand) gevrHouseStationCarry(pad,hand);
        else if (!held) { gevrHouseStationLetGo(pad);s_carry[channel-1]=0; }
        return;
    }
    s32 me=hordeActingLocalSlot();
    if (me<0 || me>=4) return;
    unsigned target=hordeHoldTargetFor(me,hand);
    HordeHold *h=&s_purchase_hold[me][channel];
    if (h->target && (s_state.phase==HORDE_DEFEAT || !g_playerPointers[me] || netPlayerIsSpectator(me) || gevrCoopDowned(me)
        || g_playerPointers[me]->bonddead || g_playerPointers[me]->watch_animation_state || g_playerPointers[me]->mpmenuon)) {
        /* only the reach pauses a hold: a menu, a down or a death still ends it */
        sysLogPrintf(LOG_NOTE,"horde: hold on %s cancelled: out of play",hordeHoldName(h->target));
        h->target=0;
    }
    if (pressed && !target && !channel) hordeLogRefusal(me,NULL,"B");
    const HordeHold was=*h;
    const s32 bought=hordeHoldTick(h,target,pressed,held,ticks);
    hordeHoldLog(me,channel,&was,h,target,bought,hand);
    if (bought) {
        hordeUseFor(me,hand);
        /* Two controls completing together still authorize only one buy. */
        for (unsigned i=0;i<3;i++) s_purchase_hold[me][i].target=0;
    }
}
int gevrHordeOnUse(void)
{
    if (!gevrNetSlotIsLocalHuman(get_cur_playernum())) return 0;
    gevrHordeHoldInput(0,1,1,NULL,0);
    return 0; /* a tap keeps the ordinary reload/activation path */
}
int gevrHordeOnGrip(int ctrl, const f32 hand[3])
{
    s32 me=netGetLocalSlot();
    if (hordeHouseGrab(ctrl,hand)) return 1;
    if (ctrl<0 || ctrl>1) return 0;
    if (!hordeHoldTargetFor(me,hand)) {
        /* a grip that buys nothing: where the hand was from the nearest station */
        f32 across,up;
        if (hordeLogRefusal(me,hand,ctrl?"the gun hand's grip":"the off hand's grip")) return 0;
        const s32 st=hand && netHordeRunning()?hordeNearestStation(hand,TRUE,TRUE,&across,&up):-1;
        if (st>=0 && across<HORDE_HAND_RANGE*4.0f)
            sysLogPrintf(LOG_NOTE,"horde: %s's grip at no station: %s %.0f across and %.0f up (reach %.0f)",
                ctrl?"the gun hand":"the off hand",hordeStationName((unsigned)st),across,up,HORDE_HAND_RANGE);
        return 0;
    }
    gevrHordeHoldInput(ctrl+1,1,1,hand,0);return 1;
}

static void hordeApplyLocalGrant(s32 me)
{
    if (me<0 || me>=4 || !g_playerPointers[me] || s_state.grant_seq[me]==s_applied_grant[me]) return;
    s_applied_grant[me]=s_state.grant_seq[me];
    s32 prev=get_cur_playernum();
    set_cur_player(me);
    char msg[80];
    uint8_t kind=s_state.grant_kind[me], idx=s_state.grant_item[me];
    if (kind==HORDE_GRANT_BOX_WEAPON || kind==HORDE_GRANT_WALL_WEAPON) {
        const HordeWeaponDef *def=kind==HORDE_GRANT_BOX_WEAPON?&s_box_pool[idx%HORDE_BOX_POOL_SIZE]
                                                             :&s_wall_items[idx%HORDE_WALL_COUNT];
        unsigned gone=s_state.grant_replace[me];
        s32 owned=bondinvHasInvItem(def->item);
        if (gone && gone!=(unsigned)def->item) {
            /* the third gun: the one given up leaves both hands and the inventory */
            InvItem *pair=bondinvGetDualWeapon(gone,gone);
            if (pair) bondinvRemoveItem(pair);
            bondinvRemoveItemByID(gone);
            if ((unsigned)getCurrentPlayerWeaponId(GUNLEFT)==gone) gunRequestHandWeaponChange(GUNLEFT,ITEM_UNARMED,1);
        }
        bondinvAddInvItem(def->item);
        WeaponStats *stats=get_ptr_item_statistics(def->item);
        if (!owned && stats && stats->AmmoType>AMMO_NONE && stats->MagSize>0)
            hordeGiveAmmo(stats->AmmoType,(s32)stats->MagSize*(def->item==ITEM_LASER?2:1));
        if (!owned) gunRequestHandWeaponChange(GUNRIGHT,def->item,1);
        if (gone && gone!=(unsigned)def->item)
            snprintf(msg,sizeof(msg),"%s: %s FOR %s",kind==HORDE_GRANT_BOX_WEAPON?"MYSTERY BOX":"PURCHASED",
                def->name,hordeGunName(gone));
        else snprintf(msg,sizeof(msg),kind==HORDE_GRANT_BOX_WEAPON?"MYSTERY BOX: %s":"PURCHASED %s",def->name);
        hudmsgTopShow(msg);
    } else if (kind==HORDE_GRANT_ARMOR) {
        g_playerPointers[me]->bondarmour=1.0f;
        if (g_playerPointers[me]->actual_armor<=0.0f) g_playerPointers[me]->actual_armor=1.0f;
        hudmsgTopShow("BODY ARMOR EQUIPPED");
    }
    set_cur_player(prev);
}

static void hordeApplySupplies(s32 me)
{
    if (me<0 || me>=4 || !g_playerPointers[me]) return;
    s32 prev=get_cur_playernum();set_cur_player(me);
    for (unsigned k=0;k<2;k++) {
        uint32_t count=s_state.explosives[me][k]-s_applied_explosives[me][k];
        s_applied_explosives[me][k]=s_state.explosives[me][k];
        if (!count) continue;
        bondinvAddInvItem(s_wall_items[6+k].item);
        hordeGiveAmmo(s_wall_items[6+k].ammo,2*(s32)(count>100?100:count));
        hudmsgTopShow(k?"PURCHASED PROXIMITY MINES":"PURCHASED GRENADES");
    }
    if (s_state.max_ammo_seq!=s_applied_max_ammo[me]) {
        s_applied_max_ammo[me]=s_state.max_ammo_seq;
        s32 filled[AMMOTYPE_MAX]={0};
        for (s32 item=ITEM_WPPK;item<ITEM_IDS_MAX;item++) if (bondinvHasInvItem(item)) {
            WeaponStats *stats=get_ptr_item_statistics(item);
            s32 ammo=stats?stats->AmmoType:AMMO_NONE;
            if (ammo>AMMO_NONE && ammo<AMMOTYPE_MAX && !filled[ammo]) {
                give_cur_player_ammo(ammo,get_max_ammo_for_type(ammo));filled[ammo]=1;
            }
        }
    }
    if (s_state.power_seq!=s_applied_power) {
        static char *messages[]={"NUKE!", "MAX AMMO!", "INSTA-KILL! 30 SECONDS"};
        s_applied_power=s_state.power_seq;
        if (s_state.power_kind!=HORDE_POWER_INSTAKILL || s_state.instakill_ticks)
            hudmsgTopShow(messages[s_state.power_kind%HORDE_POWER_COUNT]);
    }
    set_cur_player(prev);
}

static s32 hordeIsBossBody(s32 body);

/* a free crate slot, else the one nearest its end */
static HordeAmmoDrop *hordeAmmoSlot(void)
{
    unsigned best=0;
    for (unsigned i=0;i<HORDE_AMMO_DROPS;i++) {
        if (!s_state.ammo[i].id) {best=i;break;}
        if (s_state.ammo[i].ticks<s_state.ammo[best].ticks) best=i;
    }
    return &s_state.ammo[best];
}

/* Test hook (gevr_cheat.txt "crate<D>", bondview2.c): the host drops a crate D cm ahead of
 * the local player on the floor there, as a death does, so a test reaches one without luck
 * (one death in three drops one). Its id is above any guard's. 1 when dropped, 0 not Horde's
 * host or not running, -1 no floor there. */
s32 gevrHordeTestCrate(f32 dist)
{
    static uint32_t s_test_id=0xC0DE0000u;
    struct player *pl=g_CurrentPlayer;
    if (!netHordeRunning() || !netIsHost() || !pl || !pl->prop) return 0;
    /* ahead, else the first of the other seven ways with a floor and a clear walk from Bond's
     * (a wall or a ledge ahead of a start pad) */
    coord3d probe;
    f32 floor=0.0f;
    StandTile *tile=NULL;
    s32 way;
    for (way=0;way<8 && !tile;way++) {
        const f32 th=pl->vv_theta*(3.14159265f/180.0f)+(f32)way*(3.14159265f/4.0f);
        StandTile *from=pl->prop->stan;
        probe.x=pl->prop->pos.x+sinf(th)*dist;probe.y=pl->prop->pos.y;probe.z=pl->prop->pos.z-cosf(th)*dist;
        floor=probe.y;
        tile=stanFindTileBelowPos(&probe,NULL,&floor);
        if (tile && (!from || !stanTestLineUnobstructed(&from,pl->prop->pos.x,pl->prop->pos.z,probe.x,probe.z,
                CDTYPE_DOORS|CDTYPE_PATHBLOCKER,40,40,0,1) || from!=tile)) tile=NULL;
    }
    if (!tile) return -1;
    HordeAmmoDrop *drop=hordeAmmoSlot();
    drop->id=++s_test_id;drop->ticks=HORDE_AMMO_LIFETIME;
    drop->pos[0]=probe.x;drop->pos[1]=floor+8.0f;drop->pos[2]=probe.z;
    s_state.revision++;
    sysLogPrintf(LOG_NOTE,"horde: crate %u dropped at %.0f %.0f %.0f (room %d; the test's, %.0f away, %d deg from ahead)",
        drop->id,drop->pos[0],drop->pos[1],drop->pos[2],(s32)tile->room,dist,(way-1)*45);
    return 1;
}

/* One shared crate per genuine death. Old loot expires and slots are reused;
 * neither retained corpses nor repeated kill reports create more objects. */
static void hordeDropAmmo(s32 slot)
{
    ChrRecord *chr=&g_ChrSlots[slot];
    if (s_dropped[slot] || !chr->prop || !chr->model) return;
    s_dropped[slot]=TRUE;
    if (s_boss[slot] && chr->bodynum==BODY_Ourumov) {
        unsigned best=0;
        for (unsigned i=0;i<HORDE_POWER_DROPS;i++) {
            if (!s_state.powers[i].id) {best=i;break;}
            if (s_state.powers[i].ticks<s_state.powers[best].ticks) best=i;
        }
        HordePowerDrop *power=&s_state.powers[best];
        power->id=s_id[slot];power->ticks=HORDE_AMMO_LIFETIME;
        power->kind=hordeRandom(&s_state)%HORDE_POWER_COUNT;
        memcpy(power->pos,chr->prop->pos.f,sizeof(power->pos));power->pos[1]=chr->ground+8;
        s_state.revision++;
    }
    if (!hordeDropsAmmo((uint32_t)s_id[slot],hordeIsBossBody(chr->bodynum)
        && hordeWaveKind(s_state.wave)==HORDE_WAVE_BOSS)) return;
    HordeAmmoDrop *drop=hordeAmmoSlot();
    drop->id=s_id[slot];drop->ticks=HORDE_AMMO_LIFETIME;
    memcpy(drop->pos,chr->prop->pos.f,sizeof(drop->pos));
    drop->pos[1]=chr->ground+8.0f;
    s_state.revision++;
    sysLogPrintf(LOG_NOTE,"horde: crate %u dropped at %.0f %.0f %.0f (room %d)",drop->id,drop->pos[0],drop->pos[1],drop->pos[2],
        chr->prop->stan?(s32)chr->prop->stan->room:-1);
}

static void hordeApplyAmmo(s32 me)
{
    if (me<0 || me>=4 || !g_playerPointers[me]) return;
    uint32_t previous=s_applied_ammo[me];
    uint32_t count=s_state.ammo_grants[me]-previous;
    if (!count) return;
    s_applied_ammo[me]=s_state.ammo_grants[me];
    /* Owned weapons share their ammo pool. Each crate gives each owned pool
     * once: 48 pistol/SMG, 36 rifle, 12 shells, 9 magnum at wave 1, more as
     * the guards' health grows (hordeCrateRounds; one death in three drops
     * one, hordeDropsAmmo). Special rounds arrive once per two crates so
     * explosive multi-kills cannot refill one rocket/grenade for every enemy
     * in the blast. */
    s32 prev=get_cur_playernum();set_cur_player(me);
    s32 amounts[AMMOTYPE_MAX]={0};
    for (s32 item=ITEM_WPPK;item<ITEM_IDS_MAX;item++) if (bondinvHasInvItem(item)) {
        WeaponStats *stats=get_ptr_item_statistics(item);
        s32 ammo=stats?stats->AmmoType:AMMO_NONE;
        if (ammo<=AMMO_NONE || ammo>=AMMOTYPE_MAX) continue;
        s32 amount=(ammo==AMMO_9MM || ammo==AMMO_9MM_2)?48:ammo==AMMO_RIFLE?36:
            ammo==AMMO_SHOTGUN?12:ammo==AMMO_MAGNUM?9:item==ITEM_LASER?HORDE_LASER_CRATE:1;
        amounts[ammo]=amount>1?hordeCrateRounds(amount,s_state.wave):amount;
    }
    for (s32 ammo=1;ammo<AMMOTYPE_MAX;ammo++) if (amounts[ammo]) {
        uint32_t rounds=amounts[ammo]>1?count:s_state.ammo_grants[me]/2-previous/2;
        if (rounds) hordeGiveAmmo(ammo,amounts[ammo]*(s32)(rounds>1024?1024:rounds));
    }
    hudmsgTopShow("ENEMY AMMO COLLECTED");set_cur_player(prev);
}

static s32 hordeIsBossBody(s32 body)
{
    for (unsigned i=0;i<sizeof(s_boss_bodies)/sizeof(s_boss_bodies[0]);i++) if (s_boss_bodies[i]==body) return TRUE;
    return FALSE;
}

/* A spawned guard's kind from its body and the wave: the host decides the
 * body, every headset (net_coop.c coopMakeSpawn) derives the rest - the
 * swarm's small Oddjobs and each guard's run speed. */
void gevrHordeDecorateGuard(ChrRecord *chr, s32 body)
{
    if (!netHordeActive() || !chr || !g_ChrSlots || chr<g_ChrSlots || chr>=g_ChrSlots+g_NumChrSlots) return;
    s32 slot=chr-g_ChrSlots;
    unsigned wavekind=hordeWaveKind(s_state.wave);
    unsigned kind=wavekind==HORDE_WAVE_SWARM && body==BODY_Oddjob?HORDE_ENEMY_SWARM
        :wavekind==HORDE_WAVE_BOSS && hordeIsBossBody(body)?HORDE_ENEMY_BOSS:HORDE_ENEMY_GUARD;
    if (slot<HORDE_GUARD_SLOTS) {
        s_speed[slot]=(f32)hordeEnemySpeedPercent(s_state.wave,kind)*0.01f;
        s_boss[slot]=kind==HORDE_ENEMY_BOSS;
    }
    if (kind==HORDE_ENEMY_SWARM && chr->model) modelSetScale(chr->model,chr->model->scale*HORDE_SWARM_SCALE);
}

/* chraction.c: a Horde guard's run animation speed factor, 1 for anyone else. */
f32 gevrHordeGuardSpeed(const ChrRecord *chr)
{
    if (!netHordeActive() || !chr || !g_ChrSlots || chr<g_ChrSlots || chr>=g_ChrSlots+g_NumChrSlots) return 1.0f;
    s32 slot=chr-g_ChrSlots;
    return slot<HORDE_GUARD_SLOTS && s_id[slot] && s_speed[slot]>0.0f?s_speed[slot]:1.0f;
}

/* lv.c: guards' accuracy in Horde (user, 2026-10-17: "I should be getting hit
 * more often"). Agent's 0.6 made a wave of guards rarely land a shot. */
f32 gevrHordeAiAccuracy(f32 difficulty)
{
    if (!netHordeActive()) return difficulty;
    return (f32)hordeAiAccuracyPercent(s_state.wave)*0.01f;
}

int gevrHordeXeniaWeapon(ChrRecord *chr)
{
    if (!netIsHost() || !gevrHordeGuardId(chr) || !s_boss[chr-g_ChrSlots] || chr->bodynum!=BODY_Xenia
        || !chr->prop || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD) return 1;
    s32 target=gevrCoopGuardTarget(chr);
    if (target<0 || target>=4 || !g_playerPointers[target] || !g_playerPointers[target]->prop) return 1;
    PropRecord *held=chrGetEquippedWeaponProp(chr,GUNRIGHT);
    if (!held || !held->weapon) return 1;
    coord3d from=chr->prop->pos, to=g_playerPointers[target]->prop->pos;
    f32 dx=to.x-from.x,dz=to.z-from.z,dy=to.y-from.y,dist=sqrtf(dx*dx+dz*dz);
    f32 minimum=held->weapon->weaponnum==ITEM_GRENADELAUNCH?800.0f:1000.0f;
    s32 safe=dist>minimum && dy*dy<400.0f*400.0f;
    /* Check a wide corridor through the first 10m of the shot. A clear target
     * ray alone permits a grenade to clip the nearby doorway/wall. */
    if (safe) for (s32 side=-1;side<=1 && safe;side++) {
        f32 offset=side*100.0f, x=from.x-dz/dist*offset,z=from.z+dx/dist*offset;
        f32 reach=dist<1000.0f?dist:1000.0f;
        StandTile *tile=chr->prop->stan;
        safe=tile && stanTestLineUnobstructed(&tile,from.x,from.z,x,z,
            CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER,100,100,0,1);
        if (safe) safe=stanTestLineUnobstructed(&tile,x,z,x+dx/dist*reach,z+dz/dist*reach,
            CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER,100,100,0,1);
    }
    s32 want=safe?ITEM_GRENADELAUNCH:ITEM_M16;
    if (held->weapon->weaponnum==want) return 1;
    objFreePermanently(held->obj,TRUE);
    chrGiveWeapon(chr,safe?PROP_CHRGRENADELAUNCH:PROP_CHRM16,want,PROPFLAG_AIUNDROPPABLE);
    return 0; /* let the new held model acquire its matrices before firing */
}

int gevrHordeDoorHeldOpen(const DoorRecord *door)
{
    if (!netHordeActive()) return 0;
    for (s32 i=0;i<s_held_count;i++) if (s_held_doors[i]==door) return 1;
    return 0;
}

/* A door open at once, as the AI's DoorOpenInstant has it (chrai.c). */
static void hordeDoorOpenNow(DoorRecord *door)
{
    door->speed=0;
    door->openPosition=door->maxFrac;
    door->openedTime=g_GlobalTimer;
    door->openstate=DOORSTATE_STATIONARY;
    door->flags|=PROPFLAG_DOOR_KEEPOPEN;
    doorUpdateBbox(door);
    doorActivatePortal(door);
    door7F053B10(door);
}

/* Every door open and held open (user: guards got stuck on them). A door the
 * level never lets open (locked for good, padlocked, or a key lock no key or
 * script of the level opens: gevrArenaDoorKeyOpens) stays shut: it may
 * close off space the level has not built. Every headset does the same, so
 * nothing is sent: a door message starts a door moving (doorStartOpen),
 * which clears its keep-open flag, and it then shut itself on its timer
 * (user, 2026-10-18: Archives doors still opened and closed). No one can
 * work a held door (PROPFLAG_CANNOT_ACTIVATE, chrprop.c), and hordeHoldDoors
 * opens again any the game moves. */
static void hordeOpenDoors(void)
{
    s_doors_opened=TRUE;
    s_held_count=0;
    for (PropDefHeaderRecord *p=g_CurrentSetup.propDefs;p && p->type!=PROPDEF_END;
         p=(PropDefHeaderRecord *)((u32 *)p+sizepropdef(p))) {
        if (p->type!=PROPDEF_DOOR) continue;
        DoorRecord *door=(DoorRecord *)p;
        if (!door->prop || (door->flags & PROPFLAG_CANNOT_ACTIVATE) || !doorIsPadlockFree(door)
            || door->keyflags || door->maxFrac<=0.0f) continue;
        hordeDoorOpenNow(door);
        door->flags|=PROPFLAG_CANNOT_ACTIVATE;
        if (s_held_count<HORDE_HELD_DOORS) s_held_doors[s_held_count++]=door;
    }
    sysLogPrintf(LOG_NOTE,"horde: %d doors held open",s_held_count);
}

/* Filter using native guard paths AND live floor collision, so locked-off
 * campaign rooms and disconnected MP floors cannot hold shops or wave spawns.
 * This runs once during stage load, before late-join world snapshots arrive. */
static void hordeFinalizePads(void)
{
    if (!g_CurrentSetup.pads) return;
    PadRecord *start=&g_CurrentSetup.pads[s_start_pad];
    waypoint *from=chrlvStanPathRelated(&start->pos,start->stan);
    for (s32 list=0;list<3;list++) {
        /* The house's ways in stay, every one: rooms the scan joins only through space it
         * never read (an unscanned hallway) are walks of their own, and a player walks
         * between them. A way in not on the start's walk takes guards when a player is on
         * its walk (hordeSpawnFrom asks each spawn for a way to a player). Owner 2026-12-07:
         * "enemies only come from the room I started". */
        if (s_house && list) continue;
        s32 *pads=list==2?s_spawn_in:list?s_spawn:s_pads;
        s32 *n=list==2?&s_spawn_in_count:list?&s_spawn_count:&s_pad_count, count=0;
        for (s32 i=0;i<*n;i++) {
            PadRecord *pad=&g_CurrentSetup.pads[pads[i]];
            waypoint *to=chrlvStanPathRelated(&pad->pos,pad->stan), *route[MAX_CHRWAYPOINTS];
            if (from && to && (from==to || waypointFindRoute(from,to,route,MAX_CHRWAYPOINTS)>=2)
                && gevrBotNavCanReach(start->stan,&start->pos,pad->stan,&pad->pos))
                pads[count++]=pads[i];
        }
        *n=count;
    }
    sysLogPrintf(LOG_NOTE,"horde: %d reachable station pads, %d spawn pads (%d inside them)",
        s_pad_count,s_spawn_count,s_spawn_in_count);
}

static void hordeHoldDoors(s32 ticks)
{
    if ((s_hold_ticks-=ticks)>0) return;
    s_hold_ticks=15;
    s32 moved=0;
    for (s32 i=0;i<s_held_count;i++) {
        DoorRecord *door=s_held_doors[i];
        if (door->openstate==DOORSTATE_STATIONARY && door->openPosition>=door->maxFrac
            && (door->flags & PROPFLAG_DOOR_KEEPOPEN)) continue;
        hordeDoorOpenNow(door);
        moved++;
    }
    if (moved) sysLogPrintf(LOG_NOTE,"horde: %d held doors opened again",moved);
}

/*
 * The house: each way in's guards this wave, so the next comes in by the least used one
 * (owner 2026-12-06: "they all also seemed to spawn from the same place in front of me").
 * A just-blown breach has none yet, so it is among the first.
 */
static s32 s_pad_use_pad[128], s_pad_use_count[128], s_pad_uses;
static unsigned s_pad_use_wave=~0u;
/* the ways in used less than the one a guard comes in by, each ruled out first (in sight, too
 * near, shut, cut off or taken): the spawn's log says how many (test_house_horde.py) */
static s32 s_pad_passed;
static s32 hordePadUses(s32 pad)
{
    if (s_pad_use_wave!=s_state.wave) { s_pad_use_wave=s_state.wave; s_pad_uses=0; }
    for (s32 i=0;i<s_pad_uses;i++) if (s_pad_use_pad[i]==pad) return s_pad_use_count[i];
    return 0;
}
static void hordePadUsed(s32 pad)
{
    hordePadUses(pad);   /* a new wave starts the counts over */
    for (s32 i=0;i<s_pad_uses;i++) if (s_pad_use_pad[i]==pad) { s_pad_use_count[i]++; return; }
    if (s_pad_uses<128) { s_pad_use_pad[s_pad_uses]=pad; s_pad_use_count[s_pad_uses++]=1; }
}

static s32 hordeSpawnFrom(const s32 *spawn,s32 count);
static s32 hordeSpawnAt(s32 at);
static s32 hordeHouseLastResort(PropRecord *bond,s32 boss,f32 *nearest);
static s32 hordeSpawn(void)
{
    s_why_free=chrGetNumFree();
    if ((!s_spawn_count && !(s_house && s_pad_count)) || s_why_free<4 || !s_state.next_id) return FALSE;
    s_why_near=s_why_seen=s_why_cut=s_why_refused=0;
    if ((s_spawn_count && hordeSpawnFrom(s_spawn,s_spawn_count))
        || (s_spawn_in_count && hordeSpawnFrom(s_spawn_in,s_spawn_in_count))) return TRUE;
    /* the house, 5 s with no way in passing: the player's walk's farthest spot from every
     * player (horde_rules.h hordeLastResortPick; owner 2026-12-08: no guard all wave, every
     * way into his rooms within 2.5 m of where he stood) */
    if (s_house && s_spawn_failures>=10) {
        const s32 boss=hordeEnemyKind(s_state.wave,s_state.next_id,hordeWaveSpawned(&s_state),
            s_state.players?s_state.players:1)==HORDE_ENEMY_BOSS;
        f32 nearest=0.0f;
        const s32 at=hordeHouseLastResort(NULL,boss,&nearest);
        if (at>=0) {
            const s32 got=hordeSpawnAt(at);
            if (got>0) {
                sysLogPrintf(LOG_NOTE,"horde: no way in passes: the last resort, pad %d, %.1f m from the nearest player",
                    at,nearest*0.01f);
                return TRUE;
            }
            if (!got) s_why_refused++;
        }
    }
    return FALSE;
}

static s32 hordeSpawnFrom(const s32 *spawn,s32 count)
{
    unsigned first=hordeRandom(&s_state)%count;
    /* the house: a boss comes in by a door or a blown breach, not a window */
    const s32 boss_next=hordeEnemyKind(s_state.wave,s_state.next_id,hordeWaveSpawned(&s_state),
        s_state.players?s_state.players:1)==HORDE_ENEMY_BOSS;
    /* The pads in turn from a random one. In the house, in a shuffled order instead: from a
     * random start, a pad after a run of ruled-out ones (in sight, too near) won nearly every
     * time, so a just-blown breach could see no guard all wave. Its own generator: Horde's
     * stays as every machine has it. */
    s32 order[128], uses[128];
    if (count>128) count=128;
    for (s32 n=0;n<count;n++) order[n]=spawn[(first+n)%count];
    if (s_house) {
        static u32 s_shuffle=0x9E3779B9u;
        for (s32 n=count-1;n>0;n--) {
            s_shuffle^=s_shuffle<<13; s_shuffle^=s_shuffle>>17; s_shuffle^=s_shuffle<<5;
            const s32 k=(s32)(s_shuffle%(u32)(n+1)), t=order[n];
            order[n]=order[k]; order[k]=t;
        }
        /* then the least used this wave first (stable: the shuffle orders the ties). The
         * level's pads round a house standing in it are the ways in of its doors that join
         * the level, so they share one count: two ways in for each such door, so most guards
         * walk in from the level (owner, 2026-12-08: "they spawn in the level and then come
         * through from the level") and every window and breach still has its turns
         * (test_house_horde: with each level pad a way of its own, 16 of 16 came out of the
         * level and the window had none) */
        const s32 house_first=gevrHouseSetupFirstPad(), doors_out=gevrHouseLevelDoorsJoined();
        s32 level_uses=0;
        if (doors_out>0) {
            hordePadUses(-1);   /* a new wave starts the counts over */
            for (s32 i=0;i<s_pad_uses;i++) if (s_pad_use_pad[i]<house_first) level_uses+=s_pad_use_count[i];
        }
        for (s32 n=0;n<count;n++)
            uses[n]=doors_out>0 && order[n]<house_first?level_uses/(2*doors_out):hordePadUses(order[n]);
        for (s32 n=1;n<count;n++) {
            const s32 t=order[n], u=uses[n];
            s32 k=n;
            for (;k>0 && uses[k-1]>u;k--) { order[k]=order[k-1]; uses[k]=uses[k-1]; }
            order[k]=t; uses[k]=u;
        }
    }
    for (s32 n=0;n<count;n++) {
        PadRecord *pad=&g_CurrentSetup.pads[order[n]];
        s32 safe=TRUE, reachable=FALSE;
        /* the house's breaches stay walls until the wave blows them open */
        if (s_house && gevrHouseSpawnPadShut(order[n])) continue;
        if (s_house && boss_next && gevrHouseWindowPad(order[n])) continue;
        waypoint *from=chrlvStanPathRelated(&pad->pos,pad->stan);
        for (s32 p=0;p<4 && safe;p++) if(netLobbySlotConnected(p) && !netPlayerIsSpectator(p)
            && g_playerPointers[p] && g_playerPointers[p]->prop && !gevrCoopDowned(p)) {
            coord3d *pos=&g_playerPointers[p]->prop->pos;
            f32 dx=pos->x-pad->pos.x,dy=pos->y-pad->pos.y,dz=pos->z-pad->pos.z;
            /* Leave space around every player, including on adjacent floors; a house's
             * rooms are a few metres across, so its doors only keep him out of reach */
            const f32 clear=s_house?250.0f:900.0f;
            if (dx*dx+dz*dz<clear*clear && dy*dy<300.0f*300.0f) { safe=FALSE; s_why_near++; }
            StandTile *tile=g_playerPointers[p]->prop->stan;
            /* Open arenas (Runway/Cradle) may have no hidden pad at all.
             * After five seconds of blocked attempts allow a visible spawn,
             * still outside the hard player exclusion radius and on a route. */
            if (s_spawn_failures<10 && tile && dy*dy<150.0f*150.0f && stanTestLineUnobstructed(&tile,pos->x,pos->z,pad->pos.x,pad->pos.z,
                CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER|CDTYPE_AIOPAQUE,140,140,0,1) && tile==pad->stan) { safe=FALSE; s_why_seen++; }
            /* Route searches are the expensive part: skip them once the pad is ruled out or proven. */
            if (!safe || reachable) continue;
            waypoint *to=chrlvStanPathRelated(pos,g_playerPointers[p]->prop->stan);
            waypoint *route[MAX_CHRWAYPOINTS];
            if (from && to && (from==to || waypointFindRoute(from,to,route,MAX_CHRWAYPOINTS)>=2)) reachable=TRUE;
        }
        if (safe && !reachable) s_why_cut++;
        if (!safe || !reachable) continue;
        s_pad_passed=0;
        if (s_house)
            for (s32 k=0;k<n;k++) if (uses[k]<uses[n]) s_pad_passed++;
        const s32 got=hordeSpawnAt(order[n]);
        if (got<0) return FALSE;
        if (got>0) return TRUE;
        s_why_refused++;
    }
    return FALSE;
}

/* a guard of this wave on this pad: 1 spawned, 0 refused (the pad is taken), -1 none can be */
static s32 hordeSpawnAt(s32 at)
{
    PadRecord *pad=&g_CurrentSetup.pads[at];
    AIRecord *ai=ailistFindById(GAILIST_GEVR_HORDE_CHASE);
    if (!ai) return -1;
    unsigned players=s_state.players?s_state.players:1;
    unsigned kind=hordeEnemyKind(s_state.wave,s_state.next_id,hordeWaveSpawned(&s_state),players);
    s32 body=kind==HORDE_ENEMY_ARMORED?BODY_Janus_Marine:kind==HORDE_ENEMY_JANUS?BODY_Janus_Special_Forces
        :kind==HORDE_ENEMY_SWARM?BODY_Oddjob
        :kind==HORDE_ENEMY_BOSS?s_boss_bodies[s_state.next_id%(sizeof(s_boss_bodies)/sizeof(s_boss_bodies[0]))]
        :s_body;
    /* the house's rooms are all drawn (bg.c), so the game's own off-screen test
     * sees through its walls: there, the line of sight above is the test (0x10) */
    PropRecord *prop=chrSpawnAtCoord(body,-1,&pad->pos,pad->stan,
        atan2f(pad->look.x,pad->look.z),ai,s_house?0x10:0);
    if (!prop || !prop->chr) return 0;
    ChrRecord *chr=prop->chr;
    /* Horde has no script character references. Keep a bounded unique
     * script ID while the full run/generation identity travels separately. */
    chr->chrnum=1000+(chr-g_ChrSlots);
    static const s32 tier_weapons[6]={ITEM_TT33,ITEM_SKORPION,ITEM_MP5K,ITEM_AK47,ITEM_M16,ITEM_FNP90};
    static const s32 tier_models[6]={PROP_CHRTT33,PROP_CHRSKORPION,PROP_CHRMP5K,PROP_CHRKALASH,PROP_CHRM16,PROP_CHRFNP90};
    unsigned tier=hordeEnemyWeaponTier(s_state.wave,s_state.next_id);
    if (kind==HORDE_ENEMY_ARMORED || kind==HORDE_ENEMY_JANUS) tier=tier<5?tier+1:5;
    if (kind==HORDE_ENEMY_BOSS) tier=4+(s_state.next_id&1);   /* AR33 / RC-P90 */
    if (kind==HORDE_ENEMY_SWARM) tier=0;                      /* a pistol each */
    s32 weapon=tier_weapons[tier%6], model=tier_models[tier%6];
    if (kind==HORDE_ENEMY_BOSS && body==BODY_Xenia) {weapon=ITEM_GRENADELAUNCH;model=PROP_CHRGRENADELAUNCH;}
    /* Ammo crates are separate from guns; keep wave weapons out of the economy. */
    if (!chrGiveWeapon(chr,model,weapon,PROPFLAG_AIUNDROPPABLE)) {
        chr->hidden|=CHRHIDDEN_REMOVE;return -1;
    }
    f32 base_dmg=chr->maxdamage>0.0f?chr->maxdamage:4.0f;
    chr->maxdamage=base_dmg*((f32)hordeEnemyHealthPercent(s_state.wave)*0.01f)
        *((f32)hordeEnemyKindHealthPercent(kind,players)*0.01f);
    chr->alertness=255;chr->grenadeprob=0;chr->aireturnlist=GAILIST_GEVR_HORDE_CHASE;
    gevrHordeSetGuardId(chr,s_state.next_id++);
    gevrHordeDecorateGuard(chr,body);
    if (!s_state.next_id || s_state.next_id==GEVR_ALLY_HORDE_ID) s_state.next_id=1;
    gevrCoopChrSpawned(chr,ai,0); /* announce only the fully configured guard */
    if (s_house) { gevrHouseGuardCameIn(at); hordePadUsed(at); }
    /* alive counts him once hordeSpawned runs */
    sysLogPrintf(LOG_NOTE,"horde: wave %u guard at pad %d (room %d), %u alive%s; %d less used ruled out",
        s_state.wave,at,pad->stan?(s32)pad->stan->room:-1,s_state.alive+1,
        kind==HORDE_ENEMY_BOSS?", a boss":"",s_pad_passed);
    s_pad_passed=0;
    return 1;
}

/* a way over the pads from one spot to another (Horde's spawn test, as GoldenEye's chase finds it) */
static s32 hordeRouteBetween(coord3d *from_pos,StandTile *from_stan,coord3d *to_pos,StandTile *to_stan)
{
    waypoint *from=chrlvStanPathRelated(from_pos,from_stan), *to=chrlvStanPathRelated(to_pos,to_stan);
    waypoint *route[MAX_CHRWAYPOINTS];
    return from && to && (from==to || waypointFindRoute(from,to,route,MAX_CHRWAYPOINTS)>=2);
}

/* a player on this floor sees the spot: a clear line from where he stands that ends on its tile */
static s32 hordeHouseSeen(coord3d *pos,StandTile *stan)
{
    for (s32 p=0;p<4;p++) if (netLobbySlotConnected(p) && !netPlayerIsSpectator(p)
        && !gevrCoopDowned(p) && g_playerPointers[p] && g_playerPointers[p]->prop) {
        PropRecord *them=g_playerPointers[p]->prop;
        StandTile *tile=them->stan;
        f32 dy=them->pos.y-pos->y;
        if (dy*dy>=250.0f*250.0f) continue;   /* another floor */
        if (tile && stanTestLineUnobstructed(&tile,them->pos.x,them->pos.z,pos->x,pos->z,
                CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER|CDTYPE_AIOPAQUE,140,140,0,1) && tile==stan) return TRUE;
    }
    return FALSE;
}

/* a player on this floor stands within reach cm of the spot */
static s32 hordeHouseNear(coord3d *pos,f32 reach)
{
    for (s32 p=0;p<4;p++) if (netLobbySlotConnected(p) && !netPlayerIsSpectator(p)
        && !gevrCoopDowned(p) && g_playerPointers[p] && g_playerPointers[p]->prop) {
        PropRecord *them=g_playerPointers[p]->prop;
        f32 dx=them->pos.x-pos->x,dy=them->pos.y-pos->y,dz=them->pos.z-pos->z;
        if (dy*dy<250.0f*250.0f && dx*dx+dz*dz<reach*reach) return TRUE;
    }
    return FALSE;
}

/*
 * The house's last resort (horde_rules.h hordeLastResortPick): of every way in and floor pad
 * of the house, open and on a walk to a player (to bond only, when given), the one farthest
 * from every player, none seeing it first, past arm's reach. Its pad, -1 none; nearest: its cm
 * to the nearest player.
 */
static s32 hordeHouseLastResort(PropRecord *bond,s32 boss,f32 *nearest)
{
    static f32 cm[384];
    static u8 seen[384];
    static s32 pads[384];
    s32 n=0;
    for (s32 list=0;list<3;list++) {
        const s32 *from=list==0?s_spawn:list==1?s_spawn_in:s_pads;
        const s32 count=list==0?s_spawn_count:list==1?s_spawn_in_count:s_pad_count;
        for (s32 i=0;i<count && n<384;i++) {
            const s32 at=from[i];
            s32 dup=FALSE, reach=FALSE;
            for (s32 k=0;k<n && !dup;k++) dup=pads[k]==at;
            if (dup) continue;
            PadRecord *pad=&g_CurrentSetup.pads[at];
            f32 closest=-1.0f;
            pads[n]=at;cm[n]=-1.0f;seen[n]=0;
            if (pad->stan && !gevrHouseSpawnPadShut(at) && !(boss && gevrHouseWindowPad(at))) {
                for (s32 p=0;p<4;p++) if (netLobbySlotConnected(p) && !netPlayerIsSpectator(p)
                    && !gevrCoopDowned(p) && g_playerPointers[p] && g_playerPointers[p]->prop) {
                    PropRecord *them=g_playerPointers[p]->prop;
                    f32 dx=them->pos.x-pad->pos.x,dy=them->pos.y-pad->pos.y,dz=them->pos.z-pad->pos.z;
                    f32 d=sqrtf(dx*dx+dy*dy+dz*dz);
                    if (closest<0.0f || d<closest) closest=d;
                    if (!reach && them->stan && (!bond || them==bond))
                        reach=hordeRouteBetween(&pad->pos,pad->stan,&them->pos,them->stan);
                }
                if (reach) {cm[n]=closest;seen[n]=(u8)hordeHouseSeen(&pad->pos,pad->stan);}
            }
            n++;
        }
    }
    const s32 k=hordeLastResortPick(cm,seen,n);
    if (k<0) return -1;
    if (nearest) *nearest=cm[k];
    return pads[k];
}

/*
 * Your House: rooms the scan joins only through space it never read (the owner's upstairs
 * hallway is no Space Setup room; any house's doors to the outside) are separate walks, and
 * GoldenEye's pads join nothing across them. A guard whose walk does not reach the player he
 * chases could only stand ("no go!") and wait for him to come back (owner 2026-12-07:
 * "If I go into another room, they kind of just stand still and wait until I come back").
 * Out of every player's sight he goes round off stage, as GoldenEye moves the guards nobody
 * sees (docs/house-mixed-reality.md, "Unscanned space between rooms"): after his straight
 * way's time at a run he comes in by the way in nearest him that reaches the player and that
 * no player sees, and chases from there (horde_rules.h hordeOffstagePick).
 */
extern void sub_GAME_7F03D058(PropRecord *prop, bool unset);   /* chrai.h */
extern void setsubroty(Model *model, f32 angle);               /* model.h */
extern void setsuboffset(Model *objinst, coord3d *offset);

/* a guard put on a pad, facing its way, as the AI's teleport to a pad (chrai.c
 * AI_TRYTeleportingChrToPad); FALSE if he does not fit there (another guard on it) */
static s32 hordePlaceAtPad(ChrRecord *chr,s32 at)
{
    PadRecord *pad=&g_CurrentSetup.pads[at];
    const f32 facing=atan2f(pad->look.x,pad->look.z);
    coord3d pos=pad->pos;
    StandTile *stan=pad->stan;
    s32 moved=FALSE;
    sub_GAME_7F03D058(chr->prop,FALSE);
    if (chrAdjustPosForSpawn(&pos,&stan,facing,TRUE) && stan) {
        chr->prop->pos=pos;
        chr->prop->stan=stan;
        chr->chrflags|=CHRFLAG_INIT;
        setsubroty(chr->model,facing);
        setsuboffset(chr->model,&pos);
        chrDetectRooms(chr);
        moved=TRUE;
    }
    sub_GAME_7F03D058(chr->prop,TRUE);
    return moved;
}

static void hordeHouseOffstage(s32 slot,s32 ticks)
{
    ChrRecord *chr=&g_ChrSlots[slot];
    if ((s_route_check[slot]-=ticks)>0) return;
    const s32 elapsed=30-s_route_check[slot];
    s_route_check[slot]=30;   /* twice a second */
    s32 target=gevrCoopGuardTarget(chr);
    PropRecord *bond=target>=0 && target<4 && g_playerPointers[target]?g_playerPointers[target]->prop:NULL;
    if (!bond || !bond->stan || !chr->prop->stan) { s_offstage[slot]=s_idle[slot]=0; return; }
    if (hordeRouteBetween(&chr->prop->pos,chr->prop->stan,&bond->pos,bond->stan)) {
        /* On his walk, he runs to Bond. The chase list (chraidata.c m_XblaRunToBondPersistent)
         * keeps running only past 15 m; nearer, a guard who has lost sight of Bond runs a
         * second and waits up to 10 s, and the stall check (hordeRecoverGuard) takes that
         * second's metre as moving. A house is all nearer than 15 m, so a guard in the next
         * room stood and waited, ten seconds at a time. Standing unseen for 2 s, he is sent
         * after Bond again. */
        s_offstage[slot]=0;
        if ((chr->actiontype==ACT_STAND || chr->actiontype==ACT_KNEEL)
            && !hordeHouseSeen(&chr->prop->pos,chr->prop->stan)) s_idle[slot]+=elapsed;
        else s_idle[slot]=0;
        if (s_idle[slot]>=HORDE_HOUSE_IDLE_TICKS) {
            s_idle[slot]=0;
            chrlvMergeKneelToStand(chr,16.0f);
            chr->ailist=ailistFindById(GAILIST_GEVR_HORDE_CHASE);chr->aioffset=0;
        }
        return;
    }
    s_idle[slot]=0;
    /* seen, he stays where he is (he goes once nobody sees him) */
    if (hordeHouseSeen(&chr->prop->pos,chr->prop->stan)) return;
    s_offstage[slot]+=elapsed;
    f32 cm[256];
    u8 seen[256];
    s32 way[256], n=0;
    for (s32 list=0;list<2;list++) {
        const s32 *pads=list?s_spawn_in:s_spawn;
        const s32 count=list?s_spawn_in_count:s_spawn_count;
        for (s32 i=0;i<count && n<256;i++) {
            PadRecord *pad=&g_CurrentSetup.pads[pads[i]];
            f32 dx=pad->pos.x-chr->prop->pos.x,dy=pad->pos.y-chr->prop->pos.y,dz=pad->pos.z-chr->prop->pos.z;
            cm[n]=-1.0f;
            seen[n]=0;
            way[n]=pads[i];
            /* a way in as a spawn's: open, by a door if he is a boss, not beside a player, on
             * the player's walk, and out of sight if one is */
            if (pad->stan && !gevrHouseSpawnPadShut(pads[i]) && !(s_boss[slot] && gevrHouseWindowPad(pads[i]))
                && !hordeHouseNear(&pad->pos,250.0f)
                && hordeRouteBetween(&pad->pos,pad->stan,&bond->pos,bond->stan)) {
                cm[n]=sqrtf(dx*dx+dy*dy+dz*dz);   /* a floor apart is a stair's way */
                seen[n]=(u8)hordeHouseSeen(&pad->pos,pad->stan);
            }
            n++;
        }
    }
    s32 k=hordeOffstagePick(cm,seen,n);
    /* every way in reaching Bond is beside a player, or his walk has none open (a room whose
     * only way in is a breach still shut): the walk's last resort (hordeHouseLastResort) */
    if (k<0 && n<256) {
        const s32 at=hordeHouseLastResort(bond,s_boss[slot],NULL);
        if (at>=0) {
            PadRecord *pad=&g_CurrentSetup.pads[at];
            f32 dx=pad->pos.x-chr->prop->pos.x,dy=pad->pos.y-chr->prop->pos.y,dz=pad->pos.z-chr->prop->pos.z;
            cm[n]=sqrtf(dx*dx+dy*dy+dz*dz);
            seen[n]=(u8)hordeHouseSeen(&pad->pos,pad->stan);
            way[n]=at;
            k=n++;
        }
    }
    if (k<0 || s_offstage[slot]<hordeOffstageTicks(cm[k])) return;
    const s32 room=chr->prop->stan->room;
    /* the way in first chosen, or the next when guards crowd it (one shooting from a
     * doorway holds it: docs/house-mixed-reality.md "The only door gets blocked") */
    for (;k>=0;cm[k]=-1.0f,k=hordeOffstagePick(cm,seen,n)) if (hordePlaceAtPad(chr,way[k])) break;
    if (k<0) return;   /* every way in is crowded: again in half a second */
    coord3d pos=chr->prop->pos;
    StandTile *stan=chr->prop->stan;
    /* a fresh chase from the way in, through the game's own stand (hordeRecoverGuard) */
    chrlvMergeKneelToStand(chr,16.0f);
    chr->ailist=ailistFindById(GAILIST_GEVR_HORDE_CHASE);chr->aioffset=0;
    s_offstage[slot]=0;s_stall_ticks[slot]=0;s_last_pos[slot]=pos;
    gevrHouseGuardCameIn(way[k]);   /* a window's glass breaks as he climbs in */
    sysLogPrintf(LOG_NOTE,"horde: guard %u goes round off stage from room %d: in at pad %d (room %d), %.1f m off, to Bond in room %d",
        s_id[slot],room,way[k],(s32)stan->room,cm[k]*0.01f,(s32)bond->stan->room);
}

/*
 * GoldenEye carries a guard nobody sees along his way by magic (chraction.c chrlvTickGoPos,
 * WAYMODE_MAGIC: off screen, the rooms between him and his next pad not drawn), so off screen
 * none snags. The house's rooms are always drawn, so it never does there, and a guard who caught
 * a door's jamb stood beside it: three in four a round, 6 s at a time, a few at the same spot by
 * the living room's door to the kitchen (test_house_rooms, 2026-12-11; the owner's "they kind of
 * just stand still"). Stood unseen for 6 s, he is put on the next pad of his way to Bond, as the
 * magic would have carried him, if no player sees it: the pad after the one nearest him, else that
 * one, a metre away at least. TRUE if he moved.
 */
static s32 hordeHouseMagicStep(ChrRecord *chr)
{
    const s32 target=gevrCoopGuardTarget(chr);
    PropRecord *bond=target>=0 && target<4 && g_playerPointers[target]?g_playerPointers[target]->prop:NULL;
    if (!bond || !bond->stan || !chr->prop->stan) return FALSE;
    waypoint *from=chrlvStanPathRelated(&chr->prop->pos,chr->prop->stan), *to=chrlvStanPathRelated(&bond->pos,bond->stan);
    waypoint *route[MAX_CHRWAYPOINTS];
    const s32 n=from && to && from!=to?waypointFindRoute(from,to,route,MAX_CHRWAYPOINTS):0;
    for (s32 i=n>=2?1:0;i>=0 && i<n;i--) {
        PadRecord *pad=&g_CurrentSetup.pads[route[i]->padID];
        const f32 x=pad->pos.x-chr->prop->pos.x,z=pad->pos.z-chr->prop->pos.z;
        if (!pad->stan || x*x+z*z<100.0f*100.0f || hordeHouseSeen(&pad->pos,pad->stan)) continue;
        if (hordePlaceAtPad(chr,route[i]->padID)) {
            sysLogPrintf(LOG_NOTE,"horde: guard stood unseen: on to pad %d (room %d) of his way to Bond in room %d",
                route[i]->padID,(s32)chr->prop->stan->room,(s32)bond->stan->room);
            return TRUE;
        }
    }
    return FALSE;
}

/* a clear line from the guard to Bond, on one floor, ending on his tile (hordeRecoverGuard's sight test) */
static s32 hordeLineToBond(ChrRecord *chr,PropRecord *bond)
{
    StandTile *tile=chr->prop->stan;
    const f32 height=bond->pos.y-chr->prop->pos.y;
    return tile && height*height<150.0f*150.0f
        && stanTestLineUnobstructed(&tile,chr->prop->pos.x,chr->prop->pos.z,bond->pos.x,bond->pos.z,
            CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER|CDTYPE_AIOPAQUE,140,140,0,1) && tile==bond->stan;
}

static void hordeRecoverGuard(s32 slot,s32 ticks)
{
    ChrRecord *chr=&g_ChrSlots[slot];
    coord3d *pos=&chr->prop->pos, *last=&s_last_pos[slot];
    f32 dx=pos->x-last->x,dy=pos->y-last->y,dz=pos->z-last->z;
    /* in the house, a guard reaching the room Bond is in, once a room (the evidence that
     * guards follow him from room to room: test_house_rooms, the owner's headset logs) */
    if (s_house && chr->prop->stan) {
        s32 target=gevrCoopGuardTarget(chr);
        PropRecord *bond=target>=0 && target<4 && g_playerPointers[target]?g_playerPointers[target]->prop:NULL;
        if (bond && bond->stan && bond->stan->room==chr->prop->stan->room && (s32)bond->stan->room!=s_room[slot]) {
            s_room[slot]=bond->stan->room;
            sysLogPrintf(LOG_NOTE,"horde: guard %u reaches Bond's room %d at %.1f s",s_id[slot],s_room[slot],s_play_ticks/60.0f);
        }
        /* or he fights Bond from outside it, seeing him (GoldenEye's attack from a doorway: the
         * guards round the house to the kitchen's door out shot in through it, 4 to 5 m off, and
         * a test waiting for every one to step in failed by chance, 2026-12-11) */
        else if (bond && bond->stan && bond->stan->room!=chr->prop->stan->room && (s32)bond->stan->room!=s_fought[slot]
            && (s32)bond->stan->room!=s_room[slot]
            && (chr->actiontype==ACT_ATTACK || chr->actiontype==ACT_ATTACKWALK || chr->actiontype==ACT_ATTACKROLL)
            && hordeLineToBond(chr,bond)) {
            const f32 x=bond->pos.x-pos->x,z=bond->pos.z-pos->z;
            s_fought[slot]=bond->stan->room;
            sysLogPrintf(LOG_NOTE,"horde: guard %u fights Bond in room %d from room %d, %.1f m off, at %.1f s",
                s_id[slot],s_fought[slot],(s32)chr->prop->stan->room,sqrtf(x*x+z*z)*0.01f,s_play_ticks/60.0f);
        }
    }
    if ((s_door_ticks[slot]-=ticks)<=0) {
        s_door_ticks[slot]=60;
        s32 target=gevrCoopGuardTarget(chr);
        if (target>=0 && target<4 && g_playerPointers[target] && g_playerPointers[target]->prop) {
            coord3d *to=&g_playerPointers[target]->prop->pos;
            PropRecord *block=sub_GAME_7F0B1410(chr->prop->stan,pos->x,pos->z,to->x,to->z,CDTYPE_DOORS);
            if (block && block->type==PROP_TYPE_DOOR && block->door) {
                f32 x=block->pos.x-pos->x,y=block->pos.y-pos->y,z=block->pos.z-pos->z;
                if (x*x+z*z<220.0f*220.0f && y*y<200.0f*200.0f
                    && block->door->openstate!=DOORSTATE_OPENING && block->door->openPosition<block->door->frac) {
                    doorsChooseSwingDirection(chr->prop,block->door);
                    doorActivate(block->door,DOORSTATE_OPENING);
                }
            }
        }
    }
    if (dx*dx+dy*dy+dz*dz>100.0f*100.0f) {s_stall_ticks[slot]=0;*last=*pos;return;}
    if ((s_stall_ticks[slot]+=ticks)<6*60) return;
    for (s32 p=0;p<4;p++) if (netLobbySlotConnected(p) && !netPlayerIsSpectator(p)
        && !gevrCoopDowned(p) && g_playerPointers[p] && g_playerPointers[p]->prop) {
        PropRecord *target=g_playerPointers[p]->prop;
        StandTile *tile=chr->prop->stan;
        f32 height=target->pos.y-pos->y;
        if (tile && height*height<150.0f*150.0f
            && stanTestLineUnobstructed(&tile,pos->x,pos->z,target->pos.x,target->pos.z,
                CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER|CDTYPE_AIOPAQUE,140,140,0,1)
            && tile==target->stan) {s_stall_ticks[slot]=0;return;}
    }
    /* A guard fighting from cover stays. An unseen, immobile guard gets a
     * fresh path attempt, then a replacement under the same wave quota.
     * The stand goes through the game's own chrStand: the action union still
     * holds the last action (a stuck run's act_runpos puts its y, z and
     * neardist where act_stand reads face type, face id and reaim), and a
     * bare ACT_STAND had chrlvTickStand look up a float as a pad
     * (reports#49, SIGSEGV in chrlvGetChrOrPresetLocation). */
    if (s_stall_ticks[slot]<18*60) {
        if (s_stall_ticks[slot]-ticks<6*60) {
            sysLogPrintf(LOG_NOTE,"horde: guard %u stands unseen 6 s at %.0f %.0f %.0f (room %d): a fresh chase",
                s_id[slot],pos->x,pos->y,pos->z,chr->prop->stan?(s32)chr->prop->stan->room:-1);
            if (s_house && hordeHouseMagicStep(chr)) {s_stall_ticks[slot]=0;s_last_pos[slot]=*pos;}
            chrlvMergeKneelToStand(chr,16.0f);
            chr->ailist=ailistFindById(GAILIST_GEVR_HORDE_CHASE);chr->aioffset=0;
        }
    } else {
        sysLogPrintf(LOG_NOTE,"horde: guard %u stands unseen 18 s at %.0f %.0f %.0f (room %d): replaced",
            s_id[slot],pos->x,pos->y,pos->z,chr->prop->stan?(s32)chr->prop->stan->room:-1);
        chr->hidden|=CHRHIDDEN_REMOVE;
    }
}

/*
 * The station the player stands at: its prompt, drawn over the station in the world
 * (gevrHordeDrawPrompt), not on the bottom line (owner 2026-12-10: "the messages in horde for
 * buying weapons and boxes should appear over the weapon and appear when you approach it
 * instead of being pinned in my view and the messages get cut off too when i don't have
 * enough points it just says NEED at the end of the line"). One line per part, the thing and
 * its price first, what B or the grip does (or why not) last, so nothing runs off an edge;
 * the break's countdown stays on the bottom line. 1 while a prompt shows.
 */
static s32 hordeUpdateStationPrompt(s32 me, s32 ticks)
{
    if (me<0 || me>=4 || !g_playerPointers[me] || netPlayerIsSpectator(me) || gevrCoopDowned(me)) {
        if (me>=0 && me<4) s_prompt[me][0]=0;
        return FALSE;
    }
    char prompt[HORDE_PROMPT_LEN];
    prompt[0]=0;
    s32 st=g_playerPointers[me]->prop?hordeNearestStation(g_playerPointers[me]->prop->pos.f,FALSE,FALSE,NULL,NULL):-1;
    {
        /* the station in use over the body's: a hold's, else the last one B or a grip used */
        s32 used=-1;
        for (unsigned i=0;i<3 && used<0;i++) {
            const unsigned t=s_purchase_hold[me][i].target;
            if (t) used=t>=256?0:(s32)t;
        }
        if (used<0 && s_touch_ticks[me]>0) used=s_touch_st[me];
        if (s_touch_ticks[me]>0) s_touch_ticks[me]-=ticks>0?ticks:1;
        if (used>=0 && used<=HORDE_WALL_COUNT) st=used;
    }
    {
        /* where the prompt comes and goes, and how far the body was */
        static s32 s_prompt_st[4]={-2,-2,-2,-2};
        if (st!=s_prompt_st[me] && g_playerPointers[me]->prop) {
            f32 across,up;
            const unsigned of=(unsigned)(st>=0?st:s_prompt_st[me]>=0?s_prompt_st[me]:0);
            hordeStationReach(g_playerPointers[me]->prop->pos.f,FALSE,of,&across,&up);
            if (st>=0) sysLogPrintf(LOG_NOTE,"horde: slot %d at %s, %.0f across and %.0f up from its pad",me,hordeStationName(of),across,up);
            else if (s_prompt_st[me]>=0) sysLogPrintf(LOG_NOTE,"horde: slot %d leaves %s, %.0f across and %.0f up",me,hordeStationName(of),across,up);
            s_prompt_st[me]=st;
        }
    }
    if (st==0) {
        const char *wname=s_box_pool[s_state.box_weapon%HORDE_BOX_POOL_SIZE].name;
        if (s_state.box_state==HORDE_BOX_IDLE)
            snprintf(prompt,sizeof(prompt),"MYSTERY BOX\n[950 PTS] (%u PTS)\nHOLD B/GRIP 1.5s",s_state.credits[me]);
        else if (s_state.box_state==HORDE_BOX_ROLLING)
            snprintf(prompt,sizeof(prompt),"MYSTERY BOX ROLLING\n%s...",wname);
        else if (s_state.box_state==HORDE_BOX_READY) {
            unsigned item=(unsigned)s_box_pool[s_state.box_weapon%HORDE_BOX_POOL_SIZE].item;
            unsigned gone=hordeGunOwned(&s_state,(unsigned)me,item)?0:hordeReplaceChoice(me);
            if (s_state.box_buyer!=(unsigned)me)
                snprintf(prompt,sizeof(prompt),"MYSTERY BOX\n%s (%us)",wname,(s_state.box_timer+59)/60);
            else if (gone)
                snprintf(prompt,sizeof(prompt),"TAKE %s (%us)\nFOR %s\nHOLD B/GRIP 1.5s",wname,(s_state.box_timer+59)/60,
                    hordeGunName(gone));
            else snprintf(prompt,sizeof(prompt),"TAKE %s (%us)\nHOLD B/GRIP 1.5s",wname,(s_state.box_timer+59)/60);
        }
        else
            snprintf(prompt,sizeof(prompt),"TEDDY BEAR! BOX MOVING\n950 PTS REFUNDED");
    } else if (st>0) {
        {
            const unsigned w=(unsigned)st-1;
            s32 owned=w<5 && hordeGunOwned(&s_state,(unsigned)me,(unsigned)s_wall_items[w].item);
            unsigned gone=w<5 && !owned?hordeReplaceChoice(me):0;
            if (owned) snprintf(prompt,sizeof(prompt),"%s OWNED\nAMMO DROPS FROM ENEMIES",s_wall_items[w].name);
            else if (gone) snprintf(prompt,sizeof(prompt),"WALL BUY: %s\nFOR %s\n[%u PTS] (%u PTS)\nHOLD B/GRIP 1.5s",
                s_wall_items[w].name,hordeGunName(gone),hordeWallCost(w,FALSE),s_state.credits[me]);
            else snprintf(prompt,sizeof(prompt),"WALL BUY: %s\n[%u PTS] (%u PTS)\nHOLD B/GRIP 1.5s",
                s_wall_items[w].name,hordeWallCost(w,FALSE),s_state.credits[me]);
        }
    }
    if (!prompt[0]) {
        s_prompt[me][0]=0;
        return FALSE;
    }
    {
        /* the hold hint becomes the reason when the station will not sell (the hold won't fill);
         * in the house's setup the grip moves the station instead */
        char why[48];
        const char *no=hordeStationRefusal(me,st,why,sizeof(why));
        const int moves=s_house && hordeInSetup(&s_state) && netIsHost();
        char *hold=strstr(prompt,"\nHOLD B/GRIP 1.5s");
        if (hold && (no || moves))
            snprintf(hold,sizeof(prompt)-(size_t)(hold-prompt),"\n%s%s",no?no:"HOLD B",moves?"; GRIP MOVES IT":"");
    }
    for (unsigned i=0;i<3;i++) if (s_purchase_hold[me][i].target && s_purchase_hold[me][i].ticks) {
        /* the thing's line stays: what the hold buys */
        char *rest=strchr(prompt,'\n');
        if (rest) snprintf(rest,sizeof(prompt)-(size_t)(rest-prompt),"\nHOLD TO BUY: %u%%",
            s_purchase_hold[me][i].ticks*100/HORDE_HOLD_TICKS);
        break;
    }
    {
        /* over the station as it is seen (its marker, turning or hung on the house's wall),
         * just clear of its top (its model's box: the markers turn about the vertical only;
         * its radius when it has none, which put the prompt over a long gun's head height);
         * the pad when it has no marker */
        ObjectRecord *marker=st==0?s_box_marker:s_wall_marker[st-1];
        const s32 pad=hordeStationPad((unsigned)st);
        if (marker && marker->prop && marker->model) {
            ModelRoData_BoundingBoxRecord *box=marker->model->obj?chrobjGetBboxFromObjectRecord(marker):NULL;
            memcpy(s_prompt_at[me],marker->prop->pos.f,sizeof(s_prompt_at[me]));
            s_prompt_at[me][1]+=(box?box->Bounds.ymax*marker->model->scale:getinstsize(marker->model))+12.0f;
        } else if (pad>=0 && g_CurrentSetup.pads) {
            memcpy(s_prompt_at[me],g_CurrentSetup.pads[pad].pos.f,sizeof(s_prompt_at[me]));
            s_prompt_at[me][1]+=120.0f;
        } else memcpy(s_prompt_at[me],g_playerPointers[me]->prop->pos.f,sizeof(s_prompt_at[me]));
    }
    snprintf(s_prompt[me],sizeof(s_prompt[me]),"%s",prompt);
    s_prompt_station[me]=st;
    return TRUE;
}

/* The prompt (as drawn) and where, for the player slot; 0 when there is none */
int gevrHordePrompt(int slot, char *text, unsigned size, float at[3])
{
    if (slot<0 || slot>=4 || !netHordeRunning() || !s_prompt[slot][0]) return 0;
    if (text && size) snprintf(text,size,"%s",s_prompt[slot]);
    if (at) memcpy(at,s_prompt_at[slot],sizeof(s_prompt_at[slot]));
    return 1;
}

/*
 * The viewer's station prompt, in the world over the station (lv.c, after the name tags, in
 * the world pass of each view: a split screen's players each see their own, a headset's two
 * eyes the one place). Logged when it changes: where, and the letters drawn of the text's.
 */
Gfx *gevrHordeDrawPrompt(Gfx *gdl)
{
    static char s_logged[4][HORDE_PROMPT_LEN];
    const s32 me=get_cur_playernum();
    s32 laid[2]={0,0};
    if (me<0 || me>=4 || !netHordeRunning() || !gevrNetSlotIsLocalHuman(me) || !s_prompt[me][0]) return gdl;
    gdl=gevrDrawWorldLabel(gdl,s_prompt[me],s_prompt_at[me],HORDE_INTERACT_RANGE*3.0f,0x101820C0,laid);
    if (laid[0] && strcmp(s_logged[me],s_prompt[me])) {
        char flat[HORDE_PROMPT_LEN];
        s32 letters=0;
        const s32 st=s_prompt_station[me];
        ObjectRecord *marker=st==0?s_box_marker:st>0 && st<=HORDE_WALL_COUNT?s_wall_marker[st-1]:NULL;
        const f32 *seen=marker && marker->prop?marker->prop->pos.f:s_prompt_at[me];
        unsigned i;
        for (i=0;s_prompt[me][i] && i<sizeof(flat)-1;i++) {
            flat[i]=s_prompt[me][i]=='\n'?'|':s_prompt[me][i];
            letters+=s_prompt[me][i]>0x20 && s_prompt[me][i]<0x7f;
        }
        flat[i]=0;
        snprintf(s_logged[me],sizeof(s_logged[me]),"%s",s_prompt[me]);
        sysLogPrintf(LOG_NOTE,"horde: slot %d prompt over %s at %.0f %.0f %.0f (shown at %.0f %.0f %.0f), %d lines, %d of %d letters: %s",
            me,hordeStationName((unsigned)(st>=0?st:0)),s_prompt_at[me][0],s_prompt_at[me][1],s_prompt_at[me][2],
            seen[0],seen[1],seen[2],laid[1],laid[0],letters,flat);
    }
    return gdl;
}

/* An uncollectable model standing on a station's pad, in its own record rec */
/*
 * A marker's size over its item's own: on a level the wall guns are 2.5x (and the other
 * buys 1.5x) to read across a room; in Your House, 1:1 with the room, every one is its
 * item's own size (owner 2026-12-06: "the weapon pickups are huge in the game/myhouse
 * world"), the ammo crates as small as on a level.
 */
static f32 hordeMarkerSize(f32 level)
{
    return s_house && level > 1.0f ? 1.0f : level;
}

static ObjectRecord *hordeMarkerCreate(unsigned rec, s32 model, s32 item, f32 scale)
{
    ObjectRecord *obj=rec<sizeof(s_marker_rec)/sizeof(s_marker_rec[0])
        ?gevrCreateItemInstanceIn(&s_marker_rec[rec],model,item):NULL;
    if (!obj || !obj->prop || !obj->model) return NULL;
    obj->flags|=PROPFLAG_UNCOLLECTABLE|PROPFLAG_INVINCIBLE;
    scale=hordeMarkerSize(scale);
    if (scale!=1.0f) modelSetScale(obj->model,obj->model->scale*scale);
    return obj;
}

static void hordeMarkerPlace(ObjectRecord *obj, s32 pad_id, f32 lift, f32 yaw, s32 rooms)
{
    if (!obj || !obj->prop || !obj->model || !g_CurrentSetup.pads || pad_id<0) return;
    PadRecord *pad=&g_CurrentSetup.pads[pad_id];
    coord3d pos=obj->prop->pos;   /* turning in place: where it stands already */
    f32 shown[3], face=0.0f;
    s32 kind=-1;
    if (rooms && s_house && gevrHouseStationWorld(pad_id,shown,&face,&kind)) {
        /* the house (step 6): hung on its wall, on its table top or floor; the box stands on
         * the floor below a wall spot; in a hand while carried (kind -1) */
        pos.x=shown[0];pos.y=shown[1];pos.z=shown[2];
        /* lying on the table or the floor, a few cm up as a real thing put down (a level's
         * pad floats it 60 cm, to be seen across the room) */
        if (obj==s_box_marker) { if (kind==GEVR_STATION_WALL) pos.y=pad->pos.y; }
        else if (kind==GEVR_STATION_TABLE) pos.y+=lift>0.0f?2.0f:0.0f;
        else if (kind==GEVR_STATION_FLOOR) pos.y+=lift>0.0f?5.0f:0.0f;
        /* still, its face to the room: a gun hangs along its wall (turned a quarter from
         * the wall's facing), as on a real rack */
        yaw=face+(kind==GEVR_STATION_WALL && obj!=s_box_marker?1.5707964f:0.0f);
    } else if (rooms) {
        coord3d probe=pad->pos;
        f32 floor=pad->pos.y;
        pos=pad->pos;
        if (stanFindTileBelowPos(&probe,NULL,&floor)) pos.y=floor;
        pos.y+=lift;
    }
    matrix_4x4_set_position_and_rotation_around_y(pos.f,yaw,&obj->mtx);
    matrix_scalar_multiply(obj->model->scale,obj->mtx.m[0]);
    obj->runtime_pos=pos;
    obj->prop->pos=pos;
    if (rooms) {
        if (pad->stan) obj->prop->stan=pad->stan;
        setupUpdateObjectRoomPosition(obj);
    }
}

/* where each station is (pad, and its marker as seen): the test recipes warp to a pad and
 * reach for the marker (memory gevr-self-test-headset) */
static void hordeLogStations(void)
{
    for (unsigned st=0;st<=HORDE_WALL_COUNT;st++) {
        const s32 pad=hordeStationPad(st);
        ObjectRecord *marker=st==0?s_box_marker:s_wall_marker[st-1];
        if (pad<0) continue;
        const coord3d *at=&g_CurrentSetup.pads[pad].pos;
        const f32 *seen=marker && marker->prop?marker->prop->pos.f:at->f;
        sysLogPrintf(LOG_NOTE,"horde: station %u, %s: pad %d at %.0f %.0f %.0f, shown at %.0f %.0f %.0f",
            st,hordeStationName(st),pad,at->x,at->y,at->z,seen[0],seen[1],seen[2]);
    }
}
static void hordeUpdateMarkers(s32 ticks)
{
    static s32 s_tell;
    if (!s_pad_count || !g_CurrentSetup.pads) return;
    if (!s_markers_placed) {
        s_tell=TRUE;
        s_markers_placed=TRUE;s_marker_revision=gevrHouseStationRevision();
        s_box_marker=hordeMarkerCreate(0,PROP_AMMO_CRATE5,ITEM_UNARMED,1.0f);
        for (unsigned w=0;w<HORDE_WALL_COUNT;w++)
            s_wall_marker[w]=hordeMarkerCreate(1+w,s_wall_models[w],s_wall_items[w].item,w<5?2.5f:1.5f);
        for (unsigned w=0;w<HORDE_WALL_COUNT;w++) if (s_wall_marker[w]) {
            hordeMarkerPlace(s_wall_marker[w],s_wall_pads[w],60.0f,0.0f,TRUE);
            chrpropActivate(s_wall_marker[w]->prop);chrpropEnable(s_wall_marker[w]->prop);
        }
        if (s_box_marker) {
            chrpropActivate(s_box_marker->prop);chrpropEnable(s_box_marker->prop);
        }
        sysLogPrintf(LOG_NOTE,"horde: station markers placed (box %s, %u wall buys, guns x%.1f, buys x%.1f)",
            s_box_marker?"yes":"no",HORDE_WALL_COUNT,(double)hordeMarkerSize(2.5f),(double)hordeMarkerSize(1.5f));
    }
    if (s_house) {
        hordeHouseCarryTick();
        if (s_marker_revision!=gevrHouseStationRevision()) {
            s_marker_revision=gevrHouseStationRevision();
            for (unsigned w=0;w<HORDE_WALL_COUNT;w++) if (s_wall_marker[w])
                hordeMarkerPlace(s_wall_marker[w],s_wall_pads[w],60.0f,w<5?s_marker_yaw:0.0f,TRUE);
            s_marker_spot=-1;   /* the box too, below */
            s_tell=TRUE;
            if (!s_carry[0] && !s_carry[1])
                sysLogPrintf(LOG_NOTE,"horde: station markers placed again (the house's stations moved)");
        }
    }
    if (s_box_marker && s_marker_spot!=(s32)s_state.box_spot) {
        s_marker_spot=s_state.box_spot;
        hordeMarkerPlace(s_box_marker,s_box_pads[s_marker_spot%HORDE_BOX_SPOTS],0.0f,0.0f,TRUE);
        s_tell=TRUE;
    }
    if (s_tell && !s_carry[0] && !s_carry[1]) { s_tell=FALSE;hordeLogStations(); }
    /* the wall guns turn slowly where they stand, to catch the eye; in the house they
     * hang still on its walls (hordeMarkerPlace) */
    s_marker_yaw+=0.02f*(f32)(ticks>0?ticks:0);
    if (s_marker_yaw>6.2831855f) s_marker_yaw-=6.2831855f;
    if (!s_house) for (unsigned w=0;w<5;w++) if (s_wall_marker[w])
        hordeMarkerPlace(s_wall_marker[w],s_wall_pads[w],60.0f,s_marker_yaw,FALSE);
}

static void hordeUpdateAmmo(s32 ticks)
{
    for (s32 sl=0;sl<4;sl++) if (s_pickup_ticks[sl]>0) s_pickup_ticks[sl]-=ticks;
    for (unsigned n=0;n<HORDE_AMMO_DROPS+HORDE_POWER_DROPS;n++) {
        unsigned power=n>=HORDE_AMMO_DROPS, i=power?n-HORDE_AMMO_DROPS:n;
        HordeAmmoDrop entry;
        if (power) memcpy(&entry,&s_state.powers[i],sizeof(entry));else entry=s_state.ammo[i];
        HordeAmmoDrop *drop=&entry;
        ObjectRecord **marker=power?&s_power_marker[i]:&s_ammo_marker[i];
        uint32_t *marker_id=power?&s_power_marker_id[i]:&s_ammo_marker_id[i];
        ObjectRecord *obj=*marker;
        if (obj && !obj->prop) {   /* freed under us all the same: make it again */
            obj=*marker=NULL;(*marker_id)=0;
        }
        if (!drop->id) {
            if (obj && (*marker_id)) chrpropDisable(obj->prop);
            (*marker_id)=0;continue;
        }
        if (!obj) {
            obj=*marker=hordeMarkerCreate(1+HORDE_WALL_COUNT+n,power?PROP_CHRBRIEFCASE:PROP_AMMO_CRATE5,ITEM_UNARMED,power?1.5f:0.6f);
            /* walked over, not into: without its collision the host's reach
             * line (gevrHordeHandleAction) no longer stops at the crate */
            if (obj) {obj->flags&=~PROPFLAG_00000100;chrpropActivate(obj->prop);}
        }
        if (obj && (*marker_id)!=drop->id) {
            memcpy(obj->prop->pos.f,drop->pos,sizeof(drop->pos));obj->runtime_pos=obj->prop->pos;
            matrix_4x4_set_position_and_rotation_around_y(drop->pos,0,&obj->mtx);
            matrix_scalar_multiply(obj->model->scale,obj->mtx.m[0]);
            coord3d probe=obj->prop->pos;f32 floor=probe.y;
            obj->prop->stan=stanFindTileBelowPos(&probe,NULL,&floor);
            setupUpdateObjectRoomPosition(obj);chrpropEnable(obj->prop);
            (*marker_id)=drop->id;
        }
        if (s_state.phase==HORDE_DEFEAT) continue;
        for (s32 me=0;me<4;me++) {
            if (!gevrNetSlotIsLocalHuman(me) || s_pickup_ticks[me]>0 || !g_playerPointers[me]
                || !g_playerPointers[me]->prop || netPlayerIsSpectator(me) || gevrCoopDowned(me)) continue;
            coord3d *at=&g_playerPointers[me]->prop->pos;
            f32 dx=at->x-drop->pos[0],dy=at->y-drop->pos[1],dz=at->z-drop->pos[2];
            if (dx*dx+dz*dz<=90.0f*90.0f && dy>=-20.0f && dy<=210.0f) {
                static uint32_t s_asked[HORDE_AMMO_DROPS+HORDE_POWER_DROPS];
                s_pickup_ticks[me]=15;
                if (s_asked[n]!=drop->id) {
                    s_asked[n]=drop->id;
                    sysLogPrintf(LOG_NOTE,"horde: %s %u reached by slot %d (%.0f across, %.0f up)",power?"power":"crate",
                        drop->id,me,sqrtf(dx*dx+dz*dz),dy);
                }
                if (me==netGetLocalSlot()) netHordeRequestAction(power?HORDE_ACT_POWER_PICKUP:HORDE_ACT_AMMO_PICKUP,drop->id);
                else netHordeRequestActionSlot(me,power?HORDE_ACT_POWER_PICKUP:HORDE_ACT_AMMO_PICKUP,drop->id);
                break;
            } else if (dx*dx+dz*dz<=90.0f*90.0f) {
                /* over it, but not at its height: never asked for */
                static uint32_t s_above[HORDE_AMMO_DROPS+HORDE_POWER_DROPS];
                if (s_above[n]!=drop->id) {
                    s_above[n]=drop->id;
                    sysLogPrintf(LOG_NOTE,"horde: %s %u under slot %d but %.0f up (-20 to 210)",power?"power":"crate",
                        drop->id,me,dy);
                }
            }
        }
    }
}

void gevrHordeTick(int ticks)
{
    if (!netHordeRunning() || ticks<=0 || s_state.phase==HORDE_DEFEAT) {
        for (unsigned p=0;p<4;p++) for (unsigned i=0;i<3;i++) {s_purchase_hold[p][i].target=0;s_purchase_hold[p][i].ticks=0;}
        if (!netHordeRunning()) return;
    }
    hordeHostStart();
    if (!s_doors_opened) hordeOpenDoors();
    hordeHoldDoors(ticks);
    if (ticks<0) ticks=0;
    if (ticks>15) ticks=15;
    if (netIsHost() && ticks>0 && s_state.phase!=HORDE_DEFEAT) {
        unsigned revision=s_state.revision;
        if (s_house && (s_play_ticks+(u32)ticks)/600>s_play_ticks/600) {
            sysLogPrintf(LOG_NOTE,"horde: house clock %.1f s",(s_play_ticks+(u32)ticks)/60.0f);
            /* where each living guard is, every 10 s: a guard who never comes shows what he does */
            for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++) if (s_id[i]) {
                ChrRecord *chr=&g_ChrSlots[i];
                const s32 target=gevrCoopGuardTarget(chr);
                PropRecord *bond=target>=0 && target<4 && g_playerPointers[target]?g_playerPointers[target]->prop:NULL;
                if (!chr->model || !chr->prop || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD || !bond) continue;
                const f32 x=bond->pos.x-chr->prop->pos.x,z=bond->pos.z-chr->prop->pos.z;
                sysLogPrintf(LOG_NOTE,"horde: guard %u at %.0f %.0f %.0f (room %d), action %d, %.1f m from Bond, idle %d stall %d",
                    s_id[i],chr->prop->pos.x,chr->prop->pos.y,chr->prop->pos.z,chr->prop->stan?(s32)chr->prop->stan->room:-1,
                    (s32)chr->actiontype,sqrtf(x*x+z*z)*0.01f,s_idle[i],s_stall_ticks[i]);
            }
        }
        s_play_ticks+=(u32)ticks;
        if (s_house) for (s32 p=0;p<4;p++) {
            PropRecord *bond=g_playerPointers[p]?g_playerPointers[p]->prop:NULL;
            const s32 room=bond && bond->stan?(s32)bond->stan->room:-1;
            if (room>=0 && room!=s_player_room[p])
                sysLogPrintf(LOG_NOTE,"horde: player %d in room %d at %.1f s",p,room,s_play_ticks/60.0f);
            s_player_room[p]=room;
        }
        for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++) if (s_id[i]) {
            ChrRecord *chr=&g_ChrSlots[i];
            s32 dead=!chr->model || chr->actiontype==ACT_DIE || chr->actiontype==ACT_DEAD;
            if (dead && !s_counted[i]) {
                s_counted[i]=TRUE;
                hordeEnemyKilled(&s_state,chr->model!=NULL,(unsigned)s_last_attacker[i],s_last_hitpart[i]==HIT_HEAD);
            }
            if (!dead && chr->prop) hordeRecoverGuard(i,ticks);
            if (!dead && chr->prop && s_house && !(chr->hidden & CHRHIDDEN_REMOVE)) hordeHouseOffstage(i,ticks);
            if (dead && chr->model) {
                hordeDropAmmo(i);
                s_dead_ticks[i]+=ticks;
                if (s_dead_ticks[i]>5*60) chr->hidden|=CHRHIDDEN_REMOVE;
            }
            if (!chr->model) s_id[i]=0;
        }
        for (unsigned i=0;i<HORDE_AMMO_DROPS;i++) if (s_state.ammo[i].id) {
            if (s_state.ammo[i].ticks<=(unsigned)ticks) {
                s_state.ammo[i].id=0;s_state.ammo[i].ticks=0;s_state.revision++;
            } else s_state.ammo[i].ticks-=ticks;
        }
        for (unsigned i=0;i<HORDE_POWER_DROPS;i++) if (s_state.powers[i].id) {
            if (s_state.powers[i].ticks<=(unsigned)ticks) {
                s_state.powers[i].id=s_state.powers[i].ticks=0;s_state.revision++;
            } else s_state.powers[i].ticks-=ticks;
        }
        s32 changed=hordeAdvance(&s_state,ticks,netMpPlayerCount(1));
        if (changed && s_state.phase==HORDE_INTERMISSION) netHordeAdmitPlayers();
        if (s_state.phase!=HORDE_WAVE) s_spawn_failures=0;
        /* a house holds 8 at once (alive is checked here, not counted as a failed spawn) */
        if (hordeCanSpawn(&s_state) && !(s_house && s_state.alive>=HORDE_HOUSE_ALIVE)) {
            if (hordeSpawn()) {
                hordeSpawned(&s_state);
                if (s_spawn_failures<10) s_spawn_failures=0;
            } else {
                if (s_spawn_failures==9)
                    sysLogPrintf(LOG_NOTE,"horde: no spawn pad for 5 s: of %d, %d near a player, %d in sight, %d with no route, %d refused (%d guard slots free)",
                        s_spawn_count,s_why_near,s_why_seen,s_why_cut,s_why_refused,s_why_free);
                /* and where the wave's guards stand, then: a crowd at the only door shows here */
                if (s_spawn_failures==9)
                    for (s32 i=0;i<g_NumChrSlots && i<HORDE_GUARD_SLOTS;i++)
                        if (s_id[i] && g_ChrSlots[i].prop && g_ChrSlots[i].model)
                            sysLogPrintf(LOG_NOTE,"horde:   guard %u at %.0f %.0f %.0f (room %d), action %d",s_id[i],
                                g_ChrSlots[i].prop->pos.x,g_ChrSlots[i].prop->pos.y,g_ChrSlots[i].prop->pos.z,
                                g_ChrSlots[i].prop->stan?(s32)g_ChrSlots[i].prop->stan->room:-1,(s32)g_ChrSlots[i].actiontype);
                if (s_spawn_failures<10) s_spawn_failures++;
                s_state.spawn_timer=30;
            }
        }
        if (revision!=s_state.revision) netHordeSend(-1);
    }
    for (s32 me=0;me<4;me++) if (gevrNetSlotIsLocalHuman(me)) {
        hordeApplyLocalGrant(me);
        hordeApplyAmmo(me);
        hordeApplySupplies(me);
    }
    hordeUpdateAmmo(ticks);
    /* Announce each wave and the defeat once, and keep a break's countdown
     * on screen while it runs; the pause menu keeps the running stats. */
    s32 setup=hordeInSetup(&s_state);
    s32 counting=!setup && (s_state.phase==HORDE_PREPARE || s_state.phase==HORDE_INTERMISSION);
    unsigned secs=counting?(s_state.timer+59)/60:0;
    /* The setup break has no clock to move its line: shown again each second
     * (it is live, and who reads START WAVE changes with a host migration). */
    if (setup) {
        s_setup_refresh-=ticks;
        if (s_setup_refresh<=0) { s_setup_refresh=60; s_shown_secs=~0u; }
        counting=TRUE;secs=0;
    }
    hordeUpdateMarkers(ticks);
    /* A station's prompt goes over the station; the bottom line keeps the countdown. */
    for (s32 me=0;me<4;me++) if (gevrNetSlotIsLocalHuman(me)) hordeUpdateStationPrompt(me,ticks);
    if (s_shown_phase!=s_state.phase || s_shown_wave!=s_state.wave || (counting && s_shown_secs!=secs)) {
        s32 prev=get_cur_playernum();
        for (s32 me=0;me<4;me++) {
            if (!gevrNetSlotIsLocalHuman(me) || !g_playerPointers[me]) continue;
            char text[100];
            set_cur_player(me);
            gevrHordeText(text,sizeof(text));
            if (counting) gevrHudmsgBottomLive(text); else hudmsgBottomShow(text);
        }
        set_cur_player(prev);
        s_shown_phase=s_state.phase;s_shown_wave=s_state.wave;s_shown_secs=secs;
    }
}
