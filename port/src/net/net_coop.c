/*
 * Online co-op (#94): the host runs the guards; every other headset shows them
 * as puppets of the host's.
 *
 * Each headset loads the same mission from the same seed, so the setup's
 * guards stand in the same g_ChrSlots on every headset at load, and a guard
 * is named by its slot on the host. Ten times a second the host sends each
 * guard that changed (NetChrState: where it stands and faces, its animation
 * and frame, its aim, its guns, its fire, its fade and its hurt), and every
 * guard once a second. A client runs no guard AI and no background lists
 * (chr.c chrTick, chrprop.c chrpropTick): each guard plays the host's
 * animation through the game's own animation and ground code, and is
 * corrected toward the host's position. A spawn and a removal travel
 * reliably; a spawned guard takes whatever slot is free here, so a client
 * keeps a map from the host's slots to its own.
 *
 * The host's guards act on every player, not only its own: each guard's AI
 * and fire run as a target player (set_cur_player), the nearest living one,
 * or for ten seconds whoever shot it. A guard's damage to another player's
 * copy goes to that player's headset (NET_MSG_COOP_DAMAGE). A player's shot,
 * blow or throw that hits a guard on a client goes to the host as a report
 * (NET_MSG_COOP_HIT), which applies it as the game does its own; a client
 * never hurts a guard itself, and the host does not hurt one with another
 * player's copy, whose owner reports.
 */
#include "net_core.h"   /* first, as in net_core.c: <stdbool.h> before the game's headers */
#include "net_coop.h"
#include "net_ally.h"
#include "game/gevr_ally.h"
#include "net_horde.h"
#include "net_protocol.h"
#include "net_voice.h"
#include "net/netbuf.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "game/chr.h"
#include "game/gevr_blood.h"
#include "game/initanitable.h"
#include "game/model.h"
#include "game/objecthandler.h"
#include "game/player.h"
#include "game/stan.h"
#include "music.h"   /* g_musicSfxBufferPtr: a guard's rocket copy's launch (coopReceiveShot) */
#include "snd.h"
#include "aicommands2.h"
#include "game/gevr_footsteps.h"   /* Mario Characters' pokes (NET_MSG_COOP_POKES) */
#include "gevr_romlayout.h"

#define COOP_LOG(...) sysLogPrintf(LOG_NOTE, "coop: " __VA_ARGS__)

#define COOP_MAX_SLOTS 512
#define COOP_SEND_INTERVAL_US 100000ull     /* ten state packets a second */
#define COOP_REFRESH_US 1000000ull          /* every guard at least once a second */

extern s32 g_GlobalTimer;
extern enum PROP getPropForHeldItem(ITEM_IDS item);
extern void chrUpdateAnim(ChrRecord *chr, s32 tickamount);
extern void chrStopFiring(ChrRecord *self);
extern void chrSetFiring(ChrRecord *self, s32 hand, s32 firing);
extern void sub_GAME_7F02BFE4(ChrRecord *self, s32 hand, s32 firing);   /* a guard's gun sound */
extern u8 bondwalkItemGetSoundTriggerRate(ITEM_IDS item);               /* gun.c: ticks between them, 0 a shot at a time */
/* chraction.c: a guard's cry, and his body's thuds as it falls, where his own code does not run */
extern void gevrPuppetCry(ChrRecord *self, s32 part);
extern void gevrPuppetDied(ChrRecord *self);
extern void gevrBodyThuds(ChrRecord *self);
extern void CapBeamLengthAndDecideIfRendered(BeamRecord *beam, ITEM_IDS item, coord3d *from, coord3d *to);   /* gunfire.c */
extern f32 chrlvGetSubrotySideback(ChrRecord *self);
extern void chrpropActivateThisFrame(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
extern AIRecord *ailistFindById(s32 ID);
extern s32 chraiitemsize(u8 *list, s32 offset);
extern void ai(PropDefHeaderRecord *entity, PROP_TYPE type);
extern void record_damage_kills(f32 damage_amount, f32 vectorx, f32 vectorz, s32 playerid, s32 affects_armor);
/* The game's bool is s32 (bondtypes.h); this file, after <stdbool.h>, would
 * see a one-byte one, so these are declared here as the game defines them. */
extern s32 chraiGetAIListID(AIRecord *AIList, s32 *isGlobalAIList);
extern s32 gevrHandleShotAt(ChrRecord *self, s32 hitpart, coord3d *vector, s32 weaponid, s32 isPlayer, const coord3d *offset);
extern void objFreePermanently(ObjectRecord *obj, s32 freeprop);
extern void propobjSetDropped(PropRecord *prop, DROPTYPE droptype);
extern Model *retrieve_header_for_body_and_head(s32 body, s32 head, u32 bitflags);
extern void chrlvMergeKneelToStand(ChrRecord *self, f32 mergetime);
extern bool netSlotOccupied(int slot);
extern s32 chrGetNumFree(void);
extern bool netSlotIsSpectator(int slot);
extern ObjectRecord *create_new_item_instance_of_model(PROP modelnum, s32 weaponid);   /* propobj.c */
extern void gunInitProjectileObject(ObjectRecord *obj, coord3d *pos, StandTile *stan, Mtxf *matrix, coord3d *velocity,
                                    Mtxf *arg5, PropRecord *owner);                    /* gun.c */
extern s32 getPlayerCount(void);
extern int bondinvAddInvItem(int item);
extern ObjectRecord *objFindByTagId(s32 TagID);
extern u32 *ptr_last_tag_entry_type16;
extern PropRecord *chrpropGetActiveTail(void);
extern void chrpropDelist(PropRecord *prop);
extern void chrpropReparent(PropRecord *child, PropRecord *host);
extern void projectileFree(struct Projectile *projectile);

extern void gevrPlayerDropReset(void);
extern void gevrPlayerDropTick(void);
extern void gevrPlayerDropSendRoster(s32 to);
extern void gevrPlayerDropOnNetReq(s32 slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3]);
extern void gevrPlayerDropOnNetSpawn(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3]);
extern void gevrPlayerDropOnNetRest(u16 drop_id, const f32 pos[3], const f32 rot[9]);
extern void gevrPlayerDropOnNetLies(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 rot[9]);
extern void gevrPlayerDropOnNetTakeReq(s32 slot, u16 drop_id);
extern void gevrPlayerDropOnNetTaken(u16 drop_id, u8 taker_slot);
extern void gevrPlayerDropOnNetLeft(u16 drop_id);

static void coopHostMission(u64 now);
static void coopMissionReset(void);
static void coopHostClock(u64 now);
static void coopClockReset(void);
static void coopScriptReset(void);
static void coopBehindLockTick(void);
static void coopBehindLockReset(void);
static void coopHeldDoorTick(void);
static void coopHeldDoorReset(void);
static void coopSendScriptSnapshot(int slot);
static void coopGadgetReset(void);
static void coopPressReset(void);
static bool s_downed[4];                  /* revive: each player down, not dead (every machine's view) */
static int s_host_sees_me_down[4] = { -1, -1, -1, -1 }; /* per local seat: host's last word, -1 none */
static u64 s_down_sent_us[4];
static void coopReviveReset(void);
static void coopAnnounceDowned(int slot, bool down);
static void coopDropInReset(void);
static void coopRecordSetup(void);
static void coopHostDropIn(u64 now);
struct netbuf;
static void coopHeader(struct netbuf *b, u8 type);
static void coopHeaderSlot(struct netbuf *b, u8 type, int slot);
static void coopGunReset(void);
static void coopEquipReset(void);
static void coopItemsReset(void);                                        /* keys and mission items (#446), below */
static void coopItemsTick(void);
static void coopItemsSendRoster(int to);
static int coopItemTaken(s32 index);
static void coopItemTakenBefore(s32 index, u8 type);
static void coopGunHostTick(void);
static void coopGunClientTick(void);
static void coopSendEvent(u8 kind, s32 a, s32 b2, int nargs);
static void coopSendEventFor(int slot, u8 kind, s32 a, s32 b2, int nargs);
static void coopWriteSpawn(struct netbuf *buf, ChrRecord *chr, s32 slot, AIRecord *ailist, s32 spawnflags);
static bool coopTeammateUp(int i);
static void coopHostGuardShots(void);
static void coopHostPokes(void);
static void coopSendPokes(int slot, int all);

/* Drop-in and a host change (below, "Drop-in, drop-out and a host change") */
#define COOP_BACKGROUND_MAX 64
typedef struct {
    u64 generation;
    s16 ailist;            /* its AI list's id, -1 none */
    u16 aioffset;
    s16 aireturnlist;
    u8 morale, alertness, flags2, random;
    s32 timer60;
    s16 padpreset1, chrpreset1, chrseeshot, chrseedie;
    u32 chrflags;
    u16 hidden;
    s8 sleep;
    bool valid;
} CoopAi;

static bool s_setup[COOP_MAX_SLOTS];
static bool s_setup_recorded;
static bool s_spawned[COOP_MAX_SLOTS];
static s32 s_spawn_flags[COOP_MAX_SLOTS];
static CoopAi s_ai[COOP_MAX_SLOTS];          /* a client: the host's guards' AI, by the host's slot */
static CoopAi s_ai_bg[COOP_BACKGROUND_MAX];  /* and its background lists (g_ActiveChrs) */
static u64 s_ai_sent_us;
static u64 s_stage_loaded_us;
static u64 s_roster_at_us[4];
static u8 s_roster_left[4];
static bool s_roster_remap[4];
static bool s_roster_join[4];               /* a fresh joiner's first roster: start it beside a teammate */
static bool s_remap_valid;                  /* the host took over: its remap is the guards' names for anyone */
static u64 s_await_since_us;
static bool s_await_remap;                   /* a client between hosts: the new host's slots are not yet known */
static u16 s_remap_old[COOP_MAX_SLOTS], s_remap_new[COOP_MAX_SLOTS];   /* the new host: old host's slot -> its own */
static int s_remap_count;

/* ---- The animation's identity ---- */

static u16 coopAnimId(const ModelAnimation *anim)
{
    uintptr_t base = (uintptr_t)ptr_animation_table->data;
    if (!anim || (uintptr_t)anim < base || (uintptr_t)anim - base >= NET_CHR_NO_ANIM) return NET_CHR_NO_ANIM;
    return (u16)((uintptr_t)anim - base);
}

/* Only one of the game's own chr animations (animation_table_ptrs1, relocated, ends at 0) */
static ModelAnimation *coopAnimById(u16 id)
{
    uintptr_t want;
    if (id == NET_CHR_NO_ANIM) return NULL;
    want = (uintptr_t)ptr_animation_table->data + id;
    for (s32 i = 0; animation_table_ptrs1[i] != 0; i++)
        if (animation_table_ptrs1[i] == want) return (ModelAnimation *)want;
    return NULL;
}

static s32 coopSlotOf(const ChrRecord *chr)
{
    if (!g_ChrSlots || chr < g_ChrSlots || chr >= g_ChrSlots + g_NumChrSlots) return -1;
    return (s32)(chr - g_ChrSlots);
}

static int coopChrLive(const ChrRecord *chr)
{
    return chr && chr->model && chr->chrnum >= 0 && chr->prop && chr->prop->type == PROP_TYPE_CHR;
}

static u8 coopWeaponOf(ChrRecord *chr, s32 hand)
{
    PropRecord *prop = chrGetEquippedWeaponProp(chr, hand);
    return prop && prop->weapon && prop->weapon->weaponnum > 0 && prop->weapon->weaponnum < ITEM_IDS_MAX ?
        (u8)prop->weapon->weaponnum : 0;
}

/* ---- Host: the guards' state ---- */

typedef struct {
    NetChrState st;
    u64 sent_us;
    u8 firecount[2];
    bool sent;
} CoopSent;
static CoopSent s_sent[COOP_MAX_SLOTS];
/* the tracer each guard's last shot made (gevrCoopGuardBeam), to go with his next state */
static struct { coord3d hit; bool fresh; } s_beam[COOP_MAX_SLOTS][2];
static u64 s_last_send_us;
static u32 s_state_seq;

static void coopCollect(ChrRecord *chr, s32 slot, NetChrState *st, CoopSent *prev)
{
    Model *model = chr->model;
    memset(st, 0, sizeof(*st));
    st->slot = (u16)slot;
    st->generation = gevrHordeGuardToken(chr);
    st->actiontype = (u8)chr->actiontype;
    st->pos = chr->prop->pos;
    st->ground = chr->ground;
    {
        f32 yaw = getsubroty(model);
        while (yaw < 0.0f) yaw += M_TAU_F;
        while (yaw >= M_TAU_F) yaw -= M_TAU_F;
        st->yaw = (u16)(yaw * (65536.0f / M_TAU_F));
    }
    st->anim = coopAnimId(model->anim);
    st->frame = model->animframe1;
    st->speed = model->speed;
    st->aim[0] = (s16)(chr->aimendlshoulder * 10000.0f);
    st->aim[1] = (s16)(chr->aimendrshoulder * 10000.0f);
    st->aim[2] = (s16)(chr->aimendback * 10000.0f);
    st->aim[3] = (s16)(chr->aimendsideback * 10000.0f);
    st->weapon[0] = coopWeaponOf(chr, GUNRIGHT);
    st->weapon[1] = coopWeaponOf(chr, GUNLEFT);
    st->fade = chr->fadealpha;
    {
        f32 hurt = chr->maxdamage > 0.0f ? chr->damage / chr->maxdamage : 0.0f;
        st->damage = hurt <= 0.0f ? 0 : hurt >= 1.0f ? 100 : (u8)(hurt * 100.0f);
    }
    if (chr->chrflags & CHRFLAG_HIDDEN) st->flags |= NET_CHR_HIDDEN;
    if (chr->chrflags & CHRFLAG_IGNORE_ANIM_TRANSLATION) st->flags |= NET_CHR_NO_TRANSLATE;
    if (chr->chrflags & CHRFLAG_INVINCIBLE) st->flags |= NET_CHR_INVINCIBLE;
    if (model->gunhand) st->flags |= NET_CHR_FLIP;
    /* fired since the last packet: the puppet shows it fire until the next one */
    if (chr->firecount[GUNRIGHT] != prev->firecount[GUNRIGHT]) st->flags |= NET_CHR_FIRE_RIGHT;
    if (chr->firecount[GUNLEFT] != prev->firecount[GUNLEFT]) st->flags |= NET_CHR_FIRE_LEFT;
    /* a tracer his fire made since: where the shot went, for the clients' own (netCoopPuppetTick) */
    for (int hand = 0; hand < 2; hand++) {
        if (!s_beam[slot][hand].fresh) continue;
        st->flags |= hand == GUNRIGHT ? NET_CHR_BEAM_RIGHT : NET_CHR_BEAM_LEFT;
        st->beam[hand] = s_beam[slot][hand].hit;
    }
}

/* A visible change since the last packet, or one due a refresh */
static int coopChanged(const NetChrState *a, const NetChrState *b)
{
    f32 dx = a->pos.x - b->pos.x, dy = a->pos.y - b->pos.y, dz = a->pos.z - b->pos.z;
    s32 dyaw = (s32)a->yaw - (s32)b->yaw;
    if (dyaw < 0) dyaw = -dyaw;
    if (dyaw > 32768) dyaw = 65536 - dyaw;
    return (a->flags & (NET_CHR_BEAM_RIGHT | NET_CHR_BEAM_LEFT)) || a->flags != b->flags || a->actiontype != b->actiontype || a->anim != b->anim ||
        dx * dx + dy * dy + dz * dz > 1.0f || dyaw > 100 || fabsf(a->frame - b->frame) > 0.5f ||
        a->speed != b->speed || memcmp(a->aim, b->aim, sizeof(a->aim)) || a->weapon[0] != b->weapon[0] ||
        a->weapon[1] != b->weapon[1] || a->fade != b->fade || a->damage != b->damage;
}

/* ---- The host's scripted cutscenes, on every headset ---- */

/*
 * A level's scripts (chrai.c) run on the host only: a cutscene's camera
 * (CameraSwitch, CameraOrbitPad, CameraLookAtBondFromPad), its fades and its
 * "Bond has no control" would play on the host alone. While one runs, the
 * host sends twenty times a second the camera it sees (eye and target), the
 * pad that places it among the rooms, and its screen's fade; a change of
 * state goes reliably. The other headsets watch it (bondview2.c
 * gevrCoopCinemaTick): their player stands, their screen fades with the
 * host's, and their camera is the host's. Bond is the host's player, whom
 * they see there; the other players' copies stay out of the shot.
 */
#define COOP_CINEMA_SEND_US 50000ull
#define COOP_CINEMA_STALE_US 2000000ull

typedef struct {
    u8 flags;                   /* NET_COOP_CINEMA_*: 0 none */
    f32 pos[3], pos2[3];        /* the camera's eye and target */
    s16 pad;                    /* the pad that places the camera, -1 none */
    u8 rgb[3];                  /* the host's screen fade */
    f32 frac;
} CoopCinema;

static CoopCinema s_cinema_sent, s_cinema_seen;
static u64 s_cinema_sent_us, s_cinema_seen_us;

static void coopCinemaHostTick(u64 now)
{
    CoopCinema c;
    s32 pad = -1;
    u8 raw[16 + 40];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    bool changed;

    memset(&c, 0, sizeof(c));
    c.flags = (u8)gevrCoopCinemaCollect(c.pos, c.pos2, &pad, c.rgb, &c.frac);
    c.pad = (s16)(pad >= -1 && pad < 0x7FFF ? pad : -1);
    if (!c.flags && !s_cinema_sent.flags) return;
    changed = c.flags != s_cinema_sent.flags || c.pad != s_cinema_sent.pad;
    if (!changed && now - s_cinema_sent_us < COOP_CINEMA_SEND_US) return;
    coopHeader(&buf, NET_MSG_COOP_CINEMA);
    netbufWriteU8(&buf, c.flags);
    for (int i = 0; i < 3; i++) netbufWriteF32(&buf, c.pos[i]);
    for (int i = 0; i < 3; i++) netbufWriteF32(&buf, c.pos2[i]);
    netbufWriteU16(&buf, (u16)c.pad);
    for (int i = 0; i < 3; i++) netbufWriteU8(&buf, c.rgb[i]);
    netbufWriteF32(&buf, c.frac);
    if (buf.error) return;
    netCoopBroadcast(raw, buf.wp, changed);
    if (changed) COOP_LOG("cutscene %s (camera %s, pad %d)", c.flags ? "on" : "off",
                          (c.flags & NET_COOP_CINEMA_CAMERA) ? "the host's" : "own", c.pad);
    s_cinema_sent = c;
    s_cinema_sent_us = now;
}

static void coopReceiveCinema(struct netbuf *b)
{
    CoopCinema c;
    memset(&c, 0, sizeof(c));
    c.flags = netbufReadU8(b);
    for (int i = 0; i < 3; i++) c.pos[i] = netbufReadF32(b);
    for (int i = 0; i < 3; i++) c.pos2[i] = netbufReadF32(b);
    c.pad = (s16)netbufReadU16(b);
    for (int i = 0; i < 3; i++) c.rgb[i] = netbufReadU8(b);
    c.frac = netbufReadF32(b);
    if (b->error || netbufReadLeft(b) || (c.flags & ~NET_COOP_CINEMA_MASK) || c.pad < -1) return;
    for (int i = 0; i < 3; i++)
        if (!isfinite(c.pos[i]) || !isfinite(c.pos2[i])) return;
    if (!isfinite(c.frac) || c.frac < 0.0f || c.frac > 1.0f) return;
    if (c.flags != s_cinema_seen.flags)
        COOP_LOG("the host's cutscene %s (camera %s, pad %d)", c.flags ? "on" : "off",
                 (c.flags & NET_COOP_CINEMA_CAMERA) ? "the host's" : "own", c.pad);
    s_cinema_seen = c;
    s_cinema_seen_us = sysGetMicroseconds();
}

/* bondview2.c, a teammate's headset: the host's cutscene now, 0 none (or the host gone quiet) */
int netCoopCinemaState(float *pos, float *pos2, int *pad, unsigned char *rgb, float *frac)
{
    if (!gevrCoopPuppets() || !s_cinema_seen.flags || sysGetMicroseconds() - s_cinema_seen_us > COOP_CINEMA_STALE_US)
        return 0;
    for (int i = 0; i < 3; i++) {
        pos[i] = s_cinema_seen.pos[i];
        pos2[i] = s_cinema_seen.pos2[i];
        rgb[i] = s_cinema_seen.rgb[i];
    }
    *pad = s_cinema_seen.pad;
    *frac = s_cinema_seen.frac;
    return s_cinema_seen.flags;
}

static void coopCinemaReset(void)
{
    gevrCoopCinemaReset();
    memset(&s_cinema_sent, 0, sizeof(s_cinema_sent));
    memset(&s_cinema_seen, 0, sizeof(s_cinema_seen));
    s_cinema_sent_us = s_cinema_seen_us = 0;
}

void netCoopHostTick(void)
{
    u8 raw[16 + NET_CHR_STATES_PER_PACKET * NET_CHR_STATE_BYTES];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    u64 now = sysGetMicroseconds();
    int count = 0;

    if (!netCoopActive() || !netIsHost()) return;
    coopHostGuardShots();
    coopGunHostTick();
    gevrPlayerDropTick();
    netAllyHostTick();
    coopHostMission(now);
    coopHostClock(now);
    coopBehindLockTick();
    coopHeldDoorTick();
    coopHostDropIn(now);
    coopCinemaHostTick(now);
    coopHostPokes();
    if (!g_ChrSlots || now - s_last_send_us < COOP_SEND_INTERVAL_US) return;
    s_last_send_us = now;
    s_state_seq++;
    for (s32 slot = 0; slot < g_NumChrSlots && slot < COOP_MAX_SLOTS; slot++) {
        ChrRecord *chr = &g_ChrSlots[slot];
        CoopSent *prev = &s_sent[slot];
        NetChrState st;
        if (!coopChrLive(chr)) continue;
        coopCollect(chr, slot, &st, prev);
        if (prev->sent && !coopChanged(&st, &prev->st) && now - prev->sent_us < COOP_REFRESH_US) continue;
        if (!count) {
            netbufStartWrite(&buf);
            netbufWriteU32(&buf, GEVR_NET_MAGIC);
            netbufWriteU16(&buf, GEVR_NET_VERSION);
            netbufWriteU8(&buf, NET_MSG_CHR_STATE);
            netbufWriteU8(&buf, (uint8_t)netGetLocalSlot());
            netbufWriteU32(&buf, s_state_seq);
            netbufWriteU8(&buf, 0);   /* the count, filled in below */
        }
        netbufWriteChrState(&buf, &st);
        prev->st = st;
        prev->sent = true;
        prev->sent_us = now;
        prev->firecount[GUNRIGHT] = chr->firecount[GUNRIGHT];
        prev->firecount[GUNLEFT] = chr->firecount[GUNLEFT];
        s_beam[slot][GUNRIGHT].fresh = s_beam[slot][GUNLEFT].fresh = false;   /* each tracer once */
        /* a full packet, or no room for one more state with both tracers (the same budget
         * as before them: twenty plain states) */
        if (++count == NET_CHR_STATES_PER_PACKET || buf.size - buf.wp < NET_CHR_STATE_MAX_BYTES) {
            raw[12] = (u8)count;
            netCoopBroadcast(buf.data, buf.wp, false);
            count = 0;
        }
    }
    if (count) {
        raw[12] = (u8)count;
        netCoopBroadcast(buf.data, buf.wp, false);
    }
}

/* chraction.c chrSpawnAtCoord on the host: a guard its AI spawned */
void gevrCoopChrSpawned(ChrRecord *chr, AIRecord *ailist, s32 spawnflags)
{
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    s32 slot = coopSlotOf(chr);

    if (!netCoopActive() || slot < 0 || slot >= COOP_MAX_SLOTS) return;
    if ((u32)spawnflags & GEVR_ALLY_SPAWN_FLAG) {
        if (!gevrAllyIs(chr)) return; /* constructor has not finished */
    } else if (netHordeActive() && !gevrHordeGuardId(chr)) return; /* caller has not finished setup */
    s_spawned[slot] = true;   /* not the setup's: a joiner's roster has it */
    s_spawn_flags[slot] = spawnflags;
    if (!netIsHost() || !chr->prop || !chr->model) return;
    coopWriteSpawn(&buf, chr, slot, ailist, spawnflags);
    s_sent[slot].sent = false;
    s_beam[slot][GUNRIGHT].fresh = s_beam[slot][GUNLEFT].fresh = false;
    netCoopBroadcast(buf.data, buf.wp, true);
    if ((u32)spawnflags & GEVR_ALLY_SPAWN_FLAG) netAllySend(-1);
    COOP_LOG("spawn tx: slot %d chrnum %d body %d head %d", slot, chr->chrnum, chr->bodynum, chr->headnum);
}

/* A clone's final script ID, or the previous clone's reassigned ID. Reuse
 * the reliable spawn record: an existing puppet updates its ID without
 * allocating another guard. Late-join rosters already use these final IDs. */
void gevrCoopChrIdentityChanged(ChrRecord *chr)
{
    s32 slot = coopSlotOf(chr);
    if (!netCoopActive() || !netIsHost() || slot < 0 || slot >= COOP_MAX_SLOTS || !s_spawned[slot]) return;
    gevrCoopChrSpawned(chr, chr->ailist, s_spawn_flags[slot]);
}

/* chr.c chrTick on the host: a guard about to be freed (CHRHIDDEN_REMOVE) */
void gevrCoopChrRemoved(ChrRecord *chr)
{
    u8 raw[24];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    s32 slot = coopSlotOf(chr);

    if (slot >= 0 && slot < COOP_MAX_SLOTS) s_spawned[slot] = false;
    if (!netCoopActive() || !netIsHost() || slot < 0) return;
    if (slot < COOP_MAX_SLOTS) s_sent[slot].sent = false;
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_CHR_REMOVE);
    netbufWriteU8(&buf, (uint8_t)netGetLocalSlot());
    netbufWriteU16(&buf, (u16)slot);
    netbufWriteU64(&buf, gevrHordeGuardToken(chr));
    netbufWriteU8(&buf, 0);   /* not a roster's */
    netCoopBroadcast(buf.data, buf.wp, true);
}

/* ---- Host: whom each guard acts on ---- */

typedef struct { s8 player; s32 until60; } CoopTarget;
static CoopTarget s_target[COOP_MAX_SLOTS];
void *g_gevrCoopGuardViewToWorld;

/* Remote copies do not render damage flashes, so their initial timer can
 * remain zero forever. Their owner applies the normal hit immunity. */
int gevrCoopGuardDamageBlocked(void)
{
    if (g_gevrCoopGuardTick && netCoopActive() && netIsHost()
        && !netSlotIsLocalHuman(get_cur_playernum())) return FALSE;
    return bondviewGetIfCurrentPlayerDamageShowTime();
}

s32 g_gevrCoopGuardTick = FALSE;   /* the host is running a guard's AI or fire as its target */

extern int netSlotChoosingSeen(int slot);   /* net_core.c: a joiner choosing their character, on any machine */

static int coopPlayerTargetable(int i)
{
    struct player *pl = i >= 0 && i < 4 ? g_playerPointers[i] : NULL;
    /* a joiner still choosing their character is frozen and unhurt: not a target */
    return pl && pl->prop && !pl->bonddead && netSlotOccupied(i) && !netSlotIsSpectator(i) && !gevrCoopDowned(i)
        && !netSlotChoosingSeen(i);
}

s32 gevrCoopGuardTarget(ChrRecord *chr)
{
    s32 slot = coopSlotOf(chr);
    s32 best = netGetLocalSlot();
    f32 bestd = 3.4e38f;
    CoopTarget *t;

    if (slot < 0 || slot >= COOP_MAX_SLOTS || !chr->prop) return best;
    t = &s_target[slot];
    if (coopPlayerTargetable(t->player) && g_GlobalTimer < t->until60) return t->player;
    for (int i = 0; i < 4; i++) {
        if (!coopPlayerTargetable(i)) continue;
        coord3d *p = &g_playerPointers[i]->prop->pos;
        f32 dx = p->x - chr->prop->pos.x, dy = p->y - chr->prop->pos.y, dz = p->z - chr->prop->pos.z;
        f32 d = dx * dx + dy * dy * 4.0f + dz * dz;   /* another floor counts as farther */
        if (d < bestd) {
            bestd = d;
            best = i;
        }
    }
    t->player = (s8)best;
    t->until60 = g_GlobalTimer + 60;   /* reconsidered each second */
    return best;
}

/* The host: player shot (or struck) this guard: it turns on them for ten seconds */
void gevrCoopGuardProvoked(ChrRecord *chr, s32 player)
{
    s32 slot = coopSlotOf(chr);
    if (!netCoopActive() || !netIsHost() || slot < 0 || slot >= COOP_MAX_SLOTS || player < 0 || player >= 4) return;
    s_target[slot].player = (s8)player;
    s_target[slot].until60 = g_GlobalTimer + 600;
}

/*
 * The host's guards' grenades and rockets (chraction.c, as one is thrown or
 * launched). The game gives such an object player 0's owner bits; online
 * that would make the host's guard's blast player 0's, dropped on the host
 * when player 0 is someone else and kept from hurting teammates when it is
 * the host. explosion.c explosionCreate asks gevrCoopGuardExplosive.
 */
#define COOP_GUARD_EXPLOSIVES 32
static ObjectRecord *s_guard_explosive[COOP_GUARD_EXPLOSIVES];
static u8 s_guard_explosive_sent[COOP_GUARD_EXPLOSIVES];   /* its flight went to the clients (coopHostGuardShots) */
static u32 s_guard_explosive_next;

void gevrCoopGuardLaunched(ObjectRecord *obj)
{
    if (!obj || !netCoopActive() || !netIsHost()) return;
    for (int i = 0; i < COOP_GUARD_EXPLOSIVES; i++)
        if (s_guard_explosive[i] == obj) return;
    u32 at = s_guard_explosive_next++ % COOP_GUARD_EXPLOSIVES;
    s_guard_explosive[at] = obj;
    s_guard_explosive_sent[at] = 0;
}

/* the guards' tracers, logged now and then for the play tests (test_coop_guard_tracers_play.py) */
static void coopLogBeam(ChrRecord *chr, int hand, const char *where)
{
    static u32 s_logged[64][2];
    BeamRecord *beam = &chr->beams[hand];
    if ((s_logged[chr->chrnum & 63][hand]++ % 30) != 0) return;
    sysLogPrintf(LOG_NOTE, "tracer: guard %d hand %d's shot%s (item %d) makes its beam, %.0f long, %s", chr->chrnum, hand,
                 where, beam->item_id, beam->unk1c, beam->unk00 >= 0 ? "drawn" : "skipped by the game's chance");
}

/*
 * chraction.c chrlvFireWeaponRelated, on the host: a guard's shot made its tracer
 * (CapBeamLengthAndDecideIfRendered) to hit. A client runs no guard's fire: its
 * puppet showed the flash and the sound and never a tracer (owner 2026-12-20,
 * "enemy tracers" online). The hit goes with the guard's next state (coopCollect,
 * at most one a hand a packet, ten a second), and the client makes the tracer
 * itself, from its puppet's gun (netCoopPuppetTick), as the cartridge makes it.
 */
void gevrCoopGuardBeam(ChrRecord *chr, int hand, const coord3d *hit)
{
    s32 slot = coopSlotOf(chr);
    if (!chr || !hit || hand < 0 || hand > 1 || !netCoopActive() || !netIsHost()) return;
    coopLogBeam(chr, hand, "");
    if (slot < 0 || slot >= COOP_MAX_SLOTS) return;
    s_beam[slot][hand].hit = *hit;
    s_beam[slot][hand].fresh = true;
}

/*
 * Anything blown up while the host runs a guard (chr.c, set_cur_player to
 * its target): its fire hitting a drum, its script destroying an object.
 * The target's slot would make it that player's blast, dropped on the host
 * (explosion.c) when the target is another headset's.
 */
s32 gevrCoopGuardBlastNow(void)
{
    return g_gevrCoopGuardTick && netCoopActive() && netIsHost();
}

/* One of them is going off: TRUE once (it is forgotten) */
s32 gevrCoopGuardExplosive(ObjectRecord *obj)
{
    if (!obj || !netCoopActive() || !netIsHost()) return FALSE;
    for (int i = 0; i < COOP_GUARD_EXPLOSIVES; i++) {
        if (s_guard_explosive[i] == obj) {
            s_guard_explosive[i] = NULL;
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * Protocol 26 (docs/force-pull.md "Guards' grenades online"): the guards'
 * grenades, rockets and launcher rounds fly on the clients too. Before, they
 * existed only on the host and a client saw just the blast. The host sends
 * each once it is airborne (a thrown grenade gets its flight on the guard's
 * next tick, objDrop); a client flies a copy that never goes off by itself
 * (explosion.c asks gevrCoopGuardCopy): the host's blast arrives instead and
 * takes the copy away (gevrCoopGuardCopyBlast). A player who catches one
 * (gevr_forcepull.c) makes it theirs on every headset: it is forgotten here
 * (gevrCoopGuardForget) and its blast is the catcher's.
 */
#define COOP_SHOT_BYTES 130   /* model 2, item 1, droptype 1, guard 2, fuse 4, flags 4, three points 36, two floats 8, two 3x3 72 */
#define COOP_GUARD_COPIES 32
static ObjectRecord *s_guard_copy[COOP_GUARD_COPIES];
static u32 s_guard_copy_next;

static int coopLiveObject(ObjectRecord *obj)
{
    return obj && obj->prop && obj->prop->obj == obj && !(obj->runtime_bitflags & RUNTIMEBITFLAG_REMOVE);
}

static void coopWriteMtx3(struct netbuf *b, const Mtxf *m, f32 scale)
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) netbufWriteF32(b, m->m[r][c] / scale);
}

static int coopReadMtx3(struct netbuf *b, Mtxf *m)
{
    int ok = 1;
    matrix_4x4_set_identity(m);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            m->m[r][c] = netbufReadF32(b);
            ok = ok && isfinite(m->m[r][c]) && fabsf(m->m[r][c]) < 100.0f;
        }
    return ok;
}

/* The host, each poll: the guards' explosives that took flight since */
static void coopHostGuardShots(void)
{
    for (int i = 0; i < COOP_GUARD_EXPLOSIVES; i++) {
        ObjectRecord *obj = s_guard_explosive[i];
        if (!obj || s_guard_explosive_sent[i]) continue;
        if (!coopLiveObject(obj)) continue;
        if (!(obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) || !obj->projectile || obj->prop->parent) continue;
        Projectile *pr = obj->projectile;
        f32 scale = obj->model && obj->model->scale > 1e-6f ? obj->model->scale : 1.0f;
        PropRecord *owner = pr->ownerprop;
        s32 guard = owner && owner->type == PROP_TYPE_CHR && owner->chr ? netCoopHostSlotOf(coopSlotOf(owner->chr)) : -1;
        u8 raw[16 + COOP_SHOT_BYTES];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        s_guard_explosive_sent[i] = 1;
        coopHeader(&buf, NET_MSG_COOP_SHOT);
        netbufWriteU16(&buf, (u16)obj->obj);
        netbufWriteU8(&buf, (u8)((WeaponObjRecord *)obj)->weaponnum);
        netbufWriteU8(&buf, (u8)pr->droptype);
        netbufWriteU16(&buf, guard >= 0 ? (u16)guard : 0xFFFF);
        netbufWriteU32(&buf, (uint32_t)((WeaponObjRecord *)obj)->timer);
        netbufWriteU32(&buf, pr->flags);
        netbufWriteCoord(&buf, &obj->prop->pos);
        netbufWriteCoord(&buf, &pr->speed);
        netbufWriteCoord(&buf, &pr->unk10);
        netbufWriteF32(&buf, pr->unkB0);
        netbufWriteF32(&buf, pr->unkB4);
        coopWriteMtx3(&buf, &obj->mtx, scale);
        coopWriteMtx3(&buf, &pr->mtx, 1.0f);
        if (buf.error) continue;
        netCoopBroadcast(buf.data, buf.wp, true);
    }
}

/* A client: the host's guard's explosive, flying here as a copy */
static void coopReceiveShot(struct netbuf *b)
{
    u16 model = netbufReadU16(b);
    u8 item = netbufReadU8(b);
    u8 droptype = netbufReadU8(b);
    u16 guard = netbufReadU16(b);
    s32 timer = (s32)netbufReadU32(b);
    u32 flags = netbufReadU32(b);
    coord3d pos, speed, accel;
    netbufReadCoord(b, &pos);
    netbufReadCoord(b, &speed);
    netbufReadCoord(b, &accel);
    f32 b0 = netbufReadF32(b), b4 = netbufReadF32(b);
    Mtxf orient, spin;
    int ok = coopReadMtx3(b, &orient);
    ok = coopReadMtx3(b, &spin) && ok;
    if (b->error || netbufReadLeft(b) != 0 || !ok || item >= ITEM_IDS_MAX || model >= PROP_MAX) return;
    const coord3d *v[3] = { &pos, &speed, &accel };
    for (int i = 0; i < 3; i++)
        if (!isfinite(v[i]->x) || !isfinite(v[i]->y) || !isfinite(v[i]->z) || fabsf(v[i]->x) > 1.0e6f
            || fabsf(v[i]->y) > 1.0e6f || fabsf(v[i]->z) > 1.0e6f) return;
    if (!isfinite(b0) || !isfinite(b4)) return;

    struct player *me = g_playerPointers[netGetLocalSlot() >= 0 ? netGetLocalSlot() : 0];
    StandTile *stan = stanFindTileBelowPos(&pos, NULL, NULL);
    if (!stan && me && me->prop) stan = me->prop->stan;
    if (!stan) return;
    WeaponObjRecord *w = (WeaponObjRecord *)create_new_item_instance_of_model((PROP)model, item);
    if (!w) return;
    ChrRecord *by = guard != 0xFFFF ? netCoopGuardOfHostSlot(guard) : NULL;
    w->timer = timer;
    gunInitProjectileObject((ObjectRecord *)w, &pos, stan, &orient, &speed, &spin, by ? by->prop : NULL);
    if ((w->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && w->projectile) {
        Projectile *pr = w->projectile;
        pr->flags = flags;
        pr->unk10 = accel;
        pr->unkB0 = b0;
        pr->unkB4 = b4;
        pr->droptype = (DROPTYPE)droptype;
        if (model == PROP_CHRROCKET && pr->sounds[0] == NULL)
            sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, ROCKET_LAUNCH_SFX, (ALSoundState *)&pr->sounds[0]);   /* as chraction.c */
    }
    s_guard_copy[s_guard_copy_next++ % COOP_GUARD_COPIES] = (ObjectRecord *)w;
}

/* explosion.c explosionCreate: a client's copy of a guard's explosive goes off by itself: no */
int gevrCoopGuardCopy(struct ObjectRecord *obj)
{
    if (!obj || netIsHost()) return FALSE;
    for (int i = 0; i < COOP_GUARD_COPIES; i++) {
        if (s_guard_copy[i] == obj) {
            s_guard_copy[i] = NULL;   /* it is removed with its fuse or impact (propobj.c) */
            return TRUE;
        }
    }
    return FALSE;
}

/* explosion.c gevrNetExplosionReceive, the host's world blast: the copy nearest it goes */
void gevrCoopGuardCopyBlast(const struct coord3d *pos)
{
    int best = -1;
    f32 bestd = 300.0f * 300.0f;
    if (!pos || netIsHost()) return;
    for (int i = 0; i < COOP_GUARD_COPIES; i++) {
        ObjectRecord *obj = s_guard_copy[i];
        if (!obj) continue;
        if (!coopLiveObject(obj)) { s_guard_copy[i] = NULL; continue; }
        f32 dx = obj->prop->pos.x - pos->x, dy = obj->prop->pos.y - pos->y, dz = obj->prop->pos.z - pos->z;
        f32 d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestd) { bestd = d2; best = i; }
    }
    if (best >= 0) {
        ObjectRecord *obj = s_guard_copy[best];
        s_guard_copy[best] = NULL;
        objFreePermanently(obj, TRUE);
    }
}

/* gevr_forcepull.c: a player caught it: no guard's any more, here or on the host */
void gevrCoopGuardForget(struct ObjectRecord *obj)
{
    if (!obj) return;
    for (int i = 0; i < COOP_GUARD_EXPLOSIVES; i++)
        if (s_guard_explosive[i] == obj) s_guard_explosive[i] = NULL;
    for (int i = 0; i < COOP_GUARD_COPIES; i++)
        if (s_guard_copy[i] == obj) s_guard_copy[i] = NULL;
}

/* ---- Damage between guards and players ---- */

static void coopSendGuardDamage(s32 target, f32 damage, f32 vx, f32 vz)
{
    u8 raw[32];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_COOP_DAMAGE);
    netbufWriteU8(&buf, (uint8_t)netGetLocalSlot());
    netbufWriteU8(&buf, (u8)target);
    netbufWriteF32(&buf, damage);
    netbufWriteF32(&buf, vx);
    netbufWriteF32(&buf, vz);
    netCoopBroadcast(buf.data, buf.wp, true);
}

/*
 * bondview2.c record_damage_kills, at its top: the host's guard hurting
 * another player's copy. The copy's life is its owner's (net_player_sync.c),
 * so the damage goes to the owner, who takes it as the game would.
 */
s32 gevrCoopForwardGuardDamage(f32 damage, f32 vx, f32 vz)
{
    s32 cur = get_cur_playernum();
    if (!g_gevrCoopGuardTick || !netCoopActive() || !netIsHost() || netSlotIsLocalHuman(cur)) return FALSE;
    if (cur >= 0 && cur < 4 && netSlotOccupied(cur) && isfinite(damage) && damage > 0.0f)
        coopSendGuardDamage(cur, damage, vx, vz);
    return TRUE;
}

/* The entry point relative to the hit joint, in world axes. One byte per
 * axis also bounds what a peer can displace from the guard. */
static void coopWriteWoundOffset(struct netbuf *b, const coord3d *offset)
{
    for (int i = 0; i < 3; i++)
        netbufWriteU8(b, 128 + (int)roundf(fmaxf(-127, fminf(127, offset->f[i]))));
}

static coord3d coopReadWoundOffset(struct netbuf *b)
{
    coord3d v;
    for (int i = 0; i < 3; i++) v.f[i] = (int)netbufReadU8(b) - 128;
    return v;
}

/*
 * chraction.c handles_shot_actors, for a guard hit by a player: nonzero when
 * the hit is not this machine's to apply. On a client any local human's hit
 * goes to the host as a report (2: the shooter's own machine); any other
 * player's is their own machine's (1). On the host another player's copy
 * hurts no guard: its owner reports.
 */
s32 gevrCoopGuardHitElsewhere(ChrRecord *chr, s32 hitpart, coord3d *vector, s32 weaponid, const coord3d *offset)
{
    extern s32 g_gevrCoopApplyingHit;
    s32 shooter = get_cur_playernum();
    s32 slot = coopSlotOf(chr);
    if (!netCoopActive() || slot < 0) return FALSE;
    if (netIsHost()) return !netSlotIsLocalHuman(shooter) && !g_gevrCoopApplyingHit;
    if (s_await_remap) return 1;   /* this headset's slots are not the new host's yet */
    if (netSlotIsLocalHuman(shooter) && vector) {
        u8 raw[40];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        netbufStartWrite(&buf);
        netbufWriteU32(&buf, GEVR_NET_MAGIC);
        netbufWriteU16(&buf, GEVR_NET_VERSION);
        netbufWriteU8(&buf, NET_MSG_COOP_HIT);
        netbufWriteU8(&buf, (uint8_t)shooter);
        netbufWriteU16(&buf, (u16)netCoopHostSlotOf(slot));
        netbufWriteU64(&buf, gevrHordeGuardToken(chr));
        netbufWriteU8(&buf, (u8)hitpart);
        netbufWriteU8(&buf, (u8)weaponid);
        netbufWriteCoord(&buf, vector);
        coopWriteWoundOffset(&buf, offset);
        netCoopBroadcast(buf.data, buf.wp, true);
        return 2;
    }
    return 1;
}

/* chraction.c chrlvExplosionDamage: a client's explosions hurt no guard (the host's copy of each does) */
s32 gevrCoopPuppets(void)
{
    return netCoopActive() && !netIsHost();
}

/* chr.c chrTick: the host runs the guards */
s32 gevrCoopHostGuards(void)
{
    return netCoopActive() && netIsHost();
}

s32 g_gevrCoopApplyingHit = FALSE;

/* The host: a client's report that its player hit a guard */
static void coopApplyHit(int shooter, struct netbuf *b)
{
    u16 slot = netbufReadU16(b);
    u64 generation = netbufReadU64(b);
    u8 hitpart = netbufReadU8(b);
    u8 weapon = netbufReadU8(b);
    coord3d vector;
    netbufReadCoord(b, &vector);
    coord3d offset = coopReadWoundOffset(b);
    if (b->error || netbufReadLeft(b) || shooter < 0 || shooter >= 4 || !g_playerPointers[shooter] ||
        slot >= g_NumChrSlots || weapon >= ITEM_IDS_MAX || !isfinite(vector.x) || !isfinite(vector.y) || !isfinite(vector.z)) return;
    ChrRecord *chr = &g_ChrSlots[slot];
    if (!coopChrLive(chr) || generation != gevrHordeGuardToken(chr)) return;
    s32 prev = get_cur_playernum();
    set_cur_player(shooter);
    g_gevrCoopApplyingHit = TRUE;
    gevrHandleShotAt(chr, hitpart, &vector, weapon, TRUE, &offset);
    g_gevrCoopApplyingHit = FALSE;
    set_cur_player(prev);
    gevrCoopGuardProvoked(chr, shooter);
}

/* A client: a guard's damage to this headset's player */
static void coopApplyDamage(struct netbuf *b)
{
    u8 target = netbufReadU8(b);
    f32 damage = netbufReadF32(b);
    f32 vx = netbufReadF32(b), vz = netbufReadF32(b);
    if (b->error || netbufReadLeft(b) || !netSlotIsLocalHuman(target) || !g_playerPointers[target] ||
        !isfinite(damage) || damage <= 0.0f || damage > 100.0f || !isfinite(vx) || !isfinite(vz)) return;
    s32 prev = get_cur_playernum();
    set_cur_player(target);
    record_damage_kills(damage, vx, vz, -1, 1);
    set_cur_player(prev);
}

/* ---- Clients: the puppets ---- */

typedef struct {
    NetChrState st;
    u32 seq;
    bool valid;
    bool fresh;          /* not applied yet */
} CoopPuppet;
static CoopPuppet s_puppet[COOP_MAX_SLOTS];   /* by the host's slot */
static s16 s_local_of[COOP_MAX_SLOTS];        /* host slot -> this headset's slot, -1 none */
static s16 s_host_of[COOP_MAX_SLOTS];         /* and back */

int netCoopHostSlotOf(int localslot)
{
    return localslot >= 0 && localslot < COOP_MAX_SLOTS ? s_host_of[localslot] : -1;
}

void netCoopStageLoaded(void)
{
    netAllyReset();
    memset(s_puppet, 0, sizeof(s_puppet));
    memset(s_sent, 0, sizeof(s_sent));
    memset(s_beam, 0, sizeof(s_beam));
    memset(s_target, 0, sizeof(s_target));
    for (int i = 0; i < COOP_MAX_SLOTS; i++) {
        /* the setup's guards: the same slots on every headset */
        s_local_of[i] = (s16)i;
        s_host_of[i] = (s16)i;
        s_target[i].player = -1;
    }
    memset(s_guard_explosive, 0, sizeof(s_guard_explosive));
    memset(s_guard_explosive_sent, 0, sizeof(s_guard_explosive_sent));
    memset(s_guard_copy, 0, sizeof(s_guard_copy));
    coopMissionReset();
    coopClockReset();
    coopScriptReset();
    coopBehindLockReset();
    coopHeldDoorReset();
    coopReviveReset();
    coopDropInReset();
    coopCinemaReset();
    coopGadgetReset();
    coopPressReset();
    coopGunReset();
    gevrPlayerDropReset();
    coopEquipReset();
    coopItemsReset();
    gevrHordeStageLoaded();
    s_last_send_us = 0;
    g_gevrCoopGuardTick = FALSE;
    g_gevrCoopApplyingHit = FALSE;
}

static ChrRecord *coopLocalChr(int hostslot)
{
    if (hostslot < 0 || hostslot >= COOP_MAX_SLOTS || !g_ChrSlots) return NULL;
    int local = s_local_of[hostslot];
    return local >= 0 && local < g_NumChrSlots ? &g_ChrSlots[local] : NULL;
}

/* gevr_forcepull.c, pull and disarm online: a guard's slot as the host
 * numbers it (the same on every headset), and back to this headset's guard */
int netCoopGuardHostSlot(struct ChrRecord *chr)
{
    if (!netCoopActive() || s_await_remap) return -1;
    return netCoopHostSlotOf(coopSlotOf(chr));
}

struct ChrRecord *netCoopGuardOfHostSlot(int hostslot)
{
    ChrRecord *chr;
    if (!netCoopActive() || s_await_remap) return NULL;
    chr = coopLocalChr(hostslot);
    return coopChrLive(chr) ? chr : NULL;
}

/* Only accepted hits, including a client's report after the host applied it.
 * A dedicated host or a host with Blood off still informs the other views. */
void gevrCoopGuardWound(ChrRecord *chr, int part, const coord3d *dir, const coord3d *offset)
{
    int fatal = chr->damage >= chr->maxdamage;
    unsigned seed = (unsigned)g_GlobalTimer * 1664525u + (unsigned)chr->chrnum;
    if (gevrCoopHostGuards()) {
        int slot = coopSlotOf(chr);
        if (slot < 0) return;
        u8 raw[40];
        struct netbuf b = { .data = raw, .size = sizeof(raw) };
        coopHeader(&b, NET_MSG_COOP_WOUND);
        netbufWriteU16(&b, slot);
        netbufWriteU64(&b, gevrHordeGuardToken(chr));
        netbufWriteU8(&b, part);
        netbufWriteU8(&b, fatal);
        netbufWriteCoord(&b, dir);
        coopWriteWoundOffset(&b, offset);
        netbufWriteU32(&b, seed);
        netCoopBroadcast(b.data, b.wp, true);
    }
    gevrBloodWound(chr, part, fatal, dir, offset, seed);
}

static void coopReceiveWound(struct netbuf *b)
{
    int slot = netbufReadU16(b);
    u64 generation = netbufReadU64(b);
    int part = netbufReadU8(b);
    int fatal = netbufReadU8(b);
    coord3d dir;
    netbufReadCoord(b, &dir);
    coord3d offset = coopReadWoundOffset(b);
    unsigned seed = netbufReadU32(b);
    if (b->error || netbufReadLeft(b) || fatal > 1) return;
    ChrRecord *chr = netCoopGuardOfHostSlot(slot);
    if (chr && generation == gevrHordeGuardToken(chr)) {
        gevrPuppetCry(chr, part);   /* whoever shot him: this player's own shot has cried already */
        gevrBloodWound(chr, part, fatal, &dir, &offset, seed);
    }
}

static void coopReceiveStates(struct netbuf *b)
{
    u32 seq = netbufReadU32(b);
    u8 count = netbufReadU8(b);
    if (s_await_remap) return;   /* the new host's slots, not yet known */
    NetChrState all[NET_CHR_STATES_PER_PACKET];
    /* each state 52 bytes, and 12 for each tracer it carries (protocol 36): all read, or none taken */
    if (b->error || count == 0 || count > NET_CHR_STATES_PER_PACKET || netbufReadLeft(b) < count * NET_CHR_STATE_BYTES ||
        netbufReadLeft(b) > count * NET_CHR_STATE_MAX_BYTES) return;
    for (int i = 0; i < count; i++)
        if (!netbufReadChrState(b, &all[i])) return;
    if (netbufReadLeft(b) != 0) return;
    for (int i = 0; i < count; i++) {
        NetChrState st = all[i];
        if (st.slot >= COOP_MAX_SLOTS) continue;
        if (netHordeActive() && (!gevrHordeTokenCurrent(st.generation)
            || st.generation != gevrHordeGuardToken(coopLocalChr(st.slot)))) continue;
        CoopPuppet *p = &s_puppet[st.slot];
        if (p->valid && (int32_t)(seq - p->seq) < 0) continue;   /* an older packet */
        p->st = st;
        p->seq = seq;
        p->valid = true;
        p->fresh = true;
    }
}

/* A guard the host has, to make here (NET_MSG_CHR_SPAWN) */
typedef struct {
    u16 hostslot;
    s16 chrnum;
    u64 generation;
    s8 body, head;
    u32 flags;
    s32 listid;
    coord3d pos;
    f32 angle;
    u64 until_us;          /* waiting for a free slot until then */
} CoopSpawn;
/* One pending record per host slot: a reinforcement burst must not lose
 * guards merely because this client's old bodies haven't freed slots yet. */
#define COOP_PENDING_SPAWNS COOP_MAX_SLOTS
static CoopSpawn s_pending_spawn[COOP_PENDING_SPAWNS];
static int s_pending_spawns;

/*
 * The tile under a host's spot, as this client's stan has it. GoldenEye's search takes only
 * floors at or under the spot, and a guard set on a house floor stands on it exactly, a
 * rounding under its tile (owner, 2026-12-08: his PC made 1 of his Quest's first 9 guards,
 * "spawn rx: ... could not be made here", so it drew none and its radar showed none while
 * they shot it). Looked for at the spot, then a step above it, then a metre (the puppets'
 * move below): the nearest floor over the lowest lift wins.
 */
static StandTile *coopTileUnder(const coord3d *pos, f32 *y)
{
    static const f32 lift[3] = { 0.0f, 30.0f, 100.0f };
    for (int i = 0; i < 3; i++) {
        coord3d probe = *pos;
        probe.y += lift[i];
        StandTile *tile = stanFindTileBelowPos(&probe, NULL, y);
        if (tile) return tile;
    }
    return NULL;
}

/* why the last spawn could not be made here, for its log line */
static const char *s_make_why = "";

/* 1 made (or here already), 0 no free slot yet, -1 cannot be made here (s_make_why) */
static int coopMakeSpawn(const CoopSpawn *sp)
{
    u16 hostslot = sp->hostslot;
    ChrRecord *existing = coopLocalChr(hostslot);
    if (existing && coopChrLive(existing) && !(existing->hidden & CHRHIDDEN_REMOVE) &&
        existing->bodynum == sp->body && existing->headnum == sp->head
        && gevrHordeGuardToken(existing) == sp->generation) {
        existing->chrnum = sp->chrnum;   /* already here: the setup's, or made before */
        gevrAllyAttach(existing, sp->flags);
        return 1;
    }
    /* chrAllocate takes the first free slot unchecked (chr.c): none, no call.
     * A roster's removals free theirs at the guards' next chrTick. */
    /* Horde reuses slots; a stale guard there gives way. Campaign co-op keeps its behaviour. */
    if (netHordeActive() && existing && coopChrLive(existing)) existing->hidden |= CHRHIDDEN_REMOVE;
    if (chrGetNumFree() < 1) return 0;
    coord3d at = sp->pos, pos = sp->pos;
    f32 y;
    StandTile *stan = coopTileUnder(&at, &y);
    if (!stan) { s_make_why = "no floor under it"; return -1; }
    Model *header = retrieve_header_for_body_and_head(sp->body, sp->head, sp->flags);
    AIRecord *ailist = sp->listid >= 0 ? ailistFindById(sp->listid) : NULL;
    PropRecord *prop = header ? chrAllocate(header, &pos, sp->angle, stan, ailist) : NULL;
    if (!prop || !prop->chr) { s_make_why = header ? "no guard allocated" : "no model"; return -1; }
    chrpropActivateThisFrame(prop);
    chrpropEnable(prop);
    prop->chr->headnum = sp->head;
    prop->chr->bodynum = sp->body;
    prop->chr->chrnum = sp->chrnum;
    gevrHordeSetGuardId(prop->chr, (u32)sp->generation);
    gevrHordeDecorateGuard(prop->chr, sp->body);
    gevrAllyAttach(prop->chr, sp->flags);
    s32 local = coopSlotOf(prop->chr);
    if (local >= 0 && local < COOP_MAX_SLOTS) {
        s_spawned[local] = true;
        s_spawn_flags[local] = (s32)sp->flags;
    }
    if (s_local_of[hostslot] >= 0 && s_local_of[hostslot] < COOP_MAX_SLOTS && s_host_of[s_local_of[hostslot]] == hostslot)
        s_host_of[s_local_of[hostslot]] = -1;
    s_local_of[hostslot] = (s16)local;
    if (local >= 0 && local < COOP_MAX_SLOTS) {
        if (s_host_of[local] >= 0 && s_host_of[local] < COOP_MAX_SLOTS && s_local_of[s_host_of[local]] == local &&
            s_host_of[local] != hostslot)
            s_local_of[s_host_of[local]] = -1;
        s_host_of[local] = (s16)hostslot;
    }
    /* a new guard: nothing of the slot's last one (a late dying state, its AI) */
    memset(&s_puppet[hostslot], 0, sizeof(s_puppet[hostslot]));
    s_ai[hostslot].valid = false;
    COOP_LOG("spawn rx: host slot %d is slot %d here (chrnum %d)", hostslot, local, sp->chrnum);
    return 1;
}

static void coopForgetPendingSpawn(u16 hostslot)
{
    for (int i = 0; i < s_pending_spawns; i++) {
        if (s_pending_spawn[i].hostslot != hostslot) continue;
        s_pending_spawn[i--] = s_pending_spawn[--s_pending_spawns];
    }
}

/* A client, each frame: spawns waiting for a slot */
static void coopRetrySpawns(void)
{
    u64 now = sysGetMicroseconds();
    for (int i = 0; i < s_pending_spawns; i++) {
        int made = coopMakeSpawn(&s_pending_spawn[i]);
        if (made == 0 && now < s_pending_spawn[i].until_us) continue;
        if (made <= 0)
            COOP_LOG("spawn rx: host slot %d body %d head %d: could not be made here (%s at %.0f %.0f %.0f)",
                     s_pending_spawn[i].hostslot, s_pending_spawn[i].body, s_pending_spawn[i].head,
                     made < 0 ? s_make_why : "no free slot in 10 s", s_pending_spawn[i].pos.x, s_pending_spawn[i].pos.y,
                     s_pending_spawn[i].pos.z);
        s_pending_spawn[i--] = s_pending_spawn[--s_pending_spawns];
    }
}

static void coopReceiveSpawn(struct netbuf *b)
{
    CoopSpawn sp;
    sp.hostslot = netbufReadU16(b);
    sp.chrnum = netbufReadS16(b);
    sp.generation = netbufReadU64(b);
    sp.body = netbufReadS8(b);
    sp.head = netbufReadS8(b);
    sp.flags = netbufReadU32(b);
    sp.listid = netbufReadS32(b);
    netbufReadCoord(b, &sp.pos);
    sp.angle = netbufReadF32(b);
    GevrAllyState ally;
    bool is_ally = (sp.flags & GEVR_ALLY_SPAWN_FLAG) != 0;
    if (is_ally && (!netAllyReadState(b, &ally) || !ally.spawned || ally.identity != sp.chrnum
        || sp.body != BODY_Natalya_Jungle_Fatigues || sp.head != HEAD_Natalya_Jungle_Fatigues)) return;
    if (s_await_remap) return;   /* its roster, after the remap, has it */
    if (b->error || netbufReadLeft(b) || sp.hostslot >= COOP_MAX_SLOTS || !isfinite(sp.pos.x) || !isfinite(sp.pos.y) ||
        !isfinite(sp.pos.z) || !isfinite(sp.angle) || !g_ChrSlots) return;
    if (netHordeActive() && !gevrHordeTokenCurrent(sp.generation)) return;
    if (is_ally) gevrAllyApplyState(&ally);
    coopForgetPendingSpawn(sp.hostslot);
    int made = coopMakeSpawn(&sp);
    if (made == 0 && s_pending_spawns < COOP_PENDING_SPAWNS) {
        sp.until_us = sysGetMicroseconds() + 10000000ull;
        s_pending_spawn[s_pending_spawns++] = sp;
    } else if (made <= 0) {
        COOP_LOG("spawn rx: host slot %d body %d head %d: could not be made here (%s at %.0f %.0f %.0f)", sp.hostslot,
                 sp.body, sp.head, s_make_why, sp.pos.x, sp.pos.y, sp.pos.z);
    }
}

/*
 * A guard the host freed. A roster's (roster 1) names a setup guard gone
 * on the host: only while this headset's slot still holds that setup guard,
 * so a second roster, or one after a remap, takes no guard it has made since.
 */
static void coopReceiveRemove(struct netbuf *b)
{
    u16 hostslot = netbufReadU16(b);
    u64 generation = netbufReadU64(b);
    u8 roster = netbufReadU8(b);
    if (s_await_remap || b->error || netbufReadLeft(b) || hostslot >= COOP_MAX_SLOTS || roster > 1) return;
    s32 local = s_local_of[hostslot];
    if (roster && (local < 0 || local >= COOP_MAX_SLOTS || local != hostslot || s_spawned[local])) return;
    ChrRecord *chr = coopLocalChr(hostslot);
    if (netHordeActive()) {
        if (!gevrHordeTokenCurrent(generation)) return;
        /* A removed guard may still be waiting for a free client slot.
         * Cancel only that generation, preserving a newer queued spawn. */
        for (int i=0;i<s_pending_spawns;i++) if (s_pending_spawn[i].hostslot==hostslot
            && s_pending_spawn[i].generation==generation) {
            s_pending_spawn[i--]=s_pending_spawn[--s_pending_spawns];
        }
        if (chr && generation!=gevrHordeGuardToken(chr)) return;
    } else coopForgetPendingSpawn(hostslot);
    if (chr && coopChrLive(chr)) chr->hidden |= CHRHIDDEN_REMOVE;   /* freed at its next chrTick */
    s_puppet[hostslot].valid = false;
    s_ai[hostslot].valid = false;
    /* the host may fill its slot again before then: a spawn there is a new guard */
    s_local_of[hostslot] = -1;
    if (local >= 0 && local < COOP_MAX_SLOTS && s_host_of[local] == hostslot) s_host_of[local] = -1;
}

static s32 coopHeldHand(const ChrRecord *chr, const PropRecord *prop);   /* below */
static int coopItemType(int type);                                       /* below */
extern int netSetupObjectIndex(ObjectRecord *obj);   /* net_core.c: the setup's index, -1 a pool's */

/*
 * propobj.c objDrop, a guard's falling gun (#374). Each machine drops its own copy
 * (a pickup for each player, #114) and threw it at random: up to 3.3 units a frame
 * along each axis, so the copies came to rest metres apart and the players could
 * not agree where a gun lay. The seed for that throw, the same on every machine:
 * the guard's slot as the host numbers it, the gun and the hand. Where a copy
 * starts (the hand, or the guard's feet when off screen) is still its machine's own.
 * 0: the game's own random throw (solo, Horde, a guard this machine cannot name yet,
 * a guard's grenade or its hat, which have their own paths).
 */
s32 gevrCoopGuardDropSeed(ChrRecord *chr, PropRecord *gun, s32 droptype, u64 *seed)
{
    s32 slot = netCoopGuardHostSlot(chr);
    s32 hand = coopHeldHand(chr, gun);
    u64 h;

    s32 index;

    if (netHordeActive() || droptype == DROPTYPE_THROWGRENADE || droptype == DROPTYPE_HAT || !gun || !gun->obj) return 0;
    if (slot >= 0 && hand >= 0 && gun->type == PROP_TYPE_WEAPON && gun->weapon)
        h = ((u64)(u32)(slot + 1) << 32) | ((u64)(u8)gun->weapon->weaponnum << 1) | (hand == GUNLEFT ? 1u : 0u);
    else if (netCoopActive() && coopItemType(gun->obj->type) && (index = netSetupObjectIndex(gun->obj)) >= 0)
        h = 0x4B45590000000000ULL | (u64)(u32)index;   /* a key or another item the guard carried */
    else
        return 0;
    /* mixed (splitmix64's finalizer): the game's generator keeps a seed's low 33 bits */
    h ^= h >> 30; h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27; h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    *seed = h ? h : 1;
    return 1;
}

/*
 * A guard's dropped gun is one gun for the party (#374), as Perfect Dark's co-op has
 * it: one object, the first player to touch it takes it, ammo and all (PD has no
 * sharing of ammo). Every machine still drops its own copy (its guards die there),
 * so each copy is named by the guard's slot as the host numbers it and the hand.
 * The host's copy decides how it flies and where it lies, as a guard's grenade's does
 * (NET_MSG_COOP_SHOT): when it drops the host sends its throw, where it starts, how
 * fast and how it spins (NET_COOP_GUN_FLY), and each client's copy flies from that,
 * through the same physics, the same way. When it comes to rest the host sends its
 * place (NET_COOP_GUN_REST) and each client's copy, once still, slides the rest of
 * the way there, never jumps. A shot that knocks it is the host's to make (#377): the
 * shooter tells the host (NET_COOP_GUN_SHOT), the host knocks its copy and sends that
 * flight as it sent the throw (NET_COOP_GUN_KNOCKED), and it rests and slides as after
 * the drop. A pickup anywhere takes the other copies
 * (NET_COOP_GUN_TAKEN). Only guns: keys, documents and gadgets a guard carries keep
 * their own paths (a setup pickup; gevrCoopSharedGadget).
 */
extern void gevrCoopGunPlace(ObjectRecord *obj, const f32 pos[3], const f32 rot[9]);   /* propobj.c */
extern void gevrCoopGunFly(ObjectRecord *obj, const f32 pos[3], const f32 orient[9], const f32 speed[3],
                           const f32 accel[3], const f32 spin[9], u32 flags, f32 b0, f32 b4);   /* propobj.c */
extern s32 gevrCoopGunKick(ObjectRecord *obj, const f32 dir[3]);   /* propobj.c */
extern ObjectRecord *setupGetPtrToCommandByIndex(s32 index);        /* loadobjectmodel.c */
extern void objDetach(PropRecord *prop);                            /* propobj.c */
extern void chrpropActivate(PropRecord *prop);                      /* chrprop.c */

#define COOP_GUNS 48
#define COOP_GUN_REST 1     /* the host's place is known (pos, rot) */
#define COOP_GUN_TAKEN 2    /* someone took it: this machine's copy goes as soon as it exists */
#define COOP_GUN_SENT 4     /* the host sent its place */
#define COOP_GUN_FLY 8      /* the host's throw is known (fly) */
#define COOP_GUN_FLOWN 16   /* this copy's flight began from the host's throw, or too late to */
#define COOP_GUN_GLIDE 32   /* still, sliding to the host's place */
#define COOP_GUN_SETTLED 64 /* lying at the host's place */
#define COOP_GUN_GUN 0      /* kind: a guard's gun, by its host slot and hand */
#define COOP_GUN_ITEM 1     /* kind: a setup object a guard carried (a key, a keycard), by its setup index */
#define COOP_GUN_FLY_LATE 6      /* ticks: a copy flying longer keeps its own flight */
#define COOP_GUN_GLIDE_TICKS 18  /* the slide to the host's place: 0.3 s */
typedef struct {
    f32 pos[3], orient[9], speed[3], accel[3], spin[9], b0, b4;
    u32 flags;
} CoopGunThrow;
typedef struct {
    ObjectRecord *obj;    /* this machine's copy, NULL before its guard dropped it */
    ObjectRecord *was;    /* the copy freed here last, and when: a pickup frees it before it is told */
    s32 freed;
    s16 slot;             /* a gun: the guard's host slot; an item: its setup index; -1 free */
    u8 kind, hand, flags, item;   /* an item: hand and item are its setup type */
    s32 at;               /* g_GlobalTimer when the last word about it came */
    s32 dropped;          /* g_GlobalTimer when this machine's copy dropped */
    s32 glided;           /* g_GlobalTimer when its slide began */
    f32 pos[3], rot[9];   /* the host's place */
    f32 from[3], from_rot[9];
    CoopGunThrow fly;
} CoopGun;
static CoopGun s_guns[COOP_GUNS];

static void coopGunLetGoReset(void);
static void coopGunReset(void)
{
    coopGunLetGoReset();
    memset(s_guns, 0, sizeof(s_guns));
    for (int i = 0; i < COOP_GUNS; i++) s_guns[i].slot = -1;
}

/* the hand a guard holds this in, -1 neither (an item it carries, a hat) */
static s32 coopHeldHand(const ChrRecord *chr, const PropRecord *prop)
{
    if (!chr || !prop) return -1;
    if (prop == chr->weapons_held[GUNRIGHT]) return GUNRIGHT;
    if (prop == chr->weapons_held[GUNLEFT]) return GUNLEFT;
    return -1;
}

/* a gun a guard's drop shares: a firearm or a knife, not a mission's item or a mine */
static int coopSharedDropItem(s32 item)
{
    if (item < ITEM_KNIFE || item > ITEM_TASER) return 0;
    switch (item) {
        case ITEM_GOLDENGUN:   /* Egypt's: the special item path (NET_OBJECT_SPECIAL_TAKEN) */
        case ITEM_WATCHLASER:
        case ITEM_TIMEDMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_REMOTEMINE:
        case ITEM_TRIGGER:
            return 0;
        default:
            return !gevrCoopSharedGadget(item);
    }
}

/* this machine's copy is still the gun on the floor, not a slot the pool gave to another */
static int coopGunLive(const CoopGun *g)
{
    const ObjectRecord *obj = g->obj;
    if (!obj || !obj->prop || obj->prop->obj != obj || obj->prop->parent != NULL) return 0;
    if (g->kind == COOP_GUN_ITEM) return obj->type == g->item;
    return obj->prop->type == PROP_TYPE_WEAPON && ((const WeaponObjRecord *)obj)->weaponnum == g->item;
}

static CoopGun *coopGunFind(int kind, int slot, int hand)
{
    for (int i = 0; i < COOP_GUNS; i++)
        if (s_guns[i].slot == slot && s_guns[i].kind == kind && s_guns[i].hand == hand) return &s_guns[i];
    return NULL;
}

/* a setup object a guard may carry and drop, or a shot may knock: objIsCollectable's types */
static int coopItemType(int type)
{
    switch (type) {
        case PROPDEF_KEY: case PROPDEF_MAGAZINE: case PROPDEF_COLLECTABLE:
        case PROPDEF_HAT: case PROPDEF_AMMO: case PROPDEF_ARMOUR:
            return 1;
        default:
            return 0;
    }
}

/* an item's copy here is its setup object, the same one on every machine, once it lies
 * in the world (not on its guard) */
static int coopGunBind(CoopGun *g)
{
    ObjectRecord *obj;

    if (coopGunLive(g)) return 1;
    if (g->kind != COOP_GUN_ITEM || !(obj = setupGetPtrToCommandByIndex(g->slot)) || obj->type != g->item) return 0;
    g->obj = obj;
    if (coopGunLive(g)) return 1;
    g->obj = NULL;
    return 0;
}

static CoopGun *coopGunOfObj(const ObjectRecord *obj)
{
    for (int i = 0; obj && i < COOP_GUNS; i++)
        if (s_guns[i].slot >= 0 && s_guns[i].obj == obj && coopGunLive(&s_guns[i])) return &s_guns[i];
    return NULL;
}

static CoopGun *coopGunMake(int kind, int slot, int hand)
{
    CoopGun *g = coopGunFind(kind, slot, hand);
    int best = 4;
    if (g) return g;
    /* a free record, else one with nothing to say, else one whose copy is gone here, the
     * oldest word first; a gun still lying here keeps its record (gevrCoopKeepsWeapon) */
    for (int i = 0; i < COOP_GUNS; i++) {
        CoopGun *c = &s_guns[i];
        int rank = c->slot < 0 ? 0 : coopGunLive(c) ? 3 : !c->flags ? 1 : 2;
        if (rank < best || (rank == best && rank && c->at < g->at)) { best = rank; g = c; }
    }
    memset(g, 0, sizeof(*g));
    g->kind = (u8)kind;
    g->slot = (s16)slot;
    g->hand = (u8)hand;
    if (kind == COOP_GUN_ITEM) g->item = (u8)hand;
    return g;
}

static int coopGunFlying(const CoopGun *g)
{
    return (g->obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && g->obj->projectile;
}

/* this copy begins its flight from the host's throw, if it has only just begun its own */
static void coopGunStartFlight(CoopGun *g)
{
    const CoopGunThrow *t = &g->fly;

    if (netIsHost() || !(g->flags & COOP_GUN_FLY) || (g->flags & COOP_GUN_FLOWN) || !coopGunLive(g)) return;
    g->flags |= COOP_GUN_FLOWN;
    if (!coopGunFlying(g) || g_GlobalTimer - g->dropped > COOP_GUN_FLY_LATE) return;
    gevrCoopGunFly(g->obj, t->pos, t->orient, t->speed, t->accel, t->spin, t->flags, t->b0, t->b4);
    COOP_LOG("guard %d's gun (hand %d) flies from the host's throw at %.0f %.0f %.0f", g->slot, g->hand,
             t->pos[0], t->pos[1], t->pos[2]);
}

/* this machine's copy goes away if someone took it, and flies as the host's does */
static void coopGunSettle(CoopGun *g)
{
    if (!coopGunLive(g)) return;
    if (g->flags & COOP_GUN_TAKEN) {
        COOP_LOG("guard %d's gun (hand %d) was taken: this copy goes", g->slot, g->hand);
        objFreePermanently(g->obj, TRUE);
        g->obj = g->was = NULL;   /* the record stays, taken: a player who joins later is told */
        return;
    }
    coopGunStartFlight(g);
}

/*
 * A client: a living guard's hand emptied on the host (#377). It dropped the gun (it
 * surrendered, was hit, a script said so) or put it away, and only the host knows which:
 * a drop's throw (NET_COOP_GUN_FLY) follows it. The gun stays in the hand that long,
 * and goes if no throw comes; the throw drops it (coopGunDropHeld).
 */
#define COOP_GUN_LETGO 8
#define COOP_GUN_LETGO_TICKS 30   /* 0.5 s */
static struct { ObjectRecord *obj; ChrRecord *chr; s32 at; u8 hand; } s_gun_letgo[COOP_GUN_LETGO];

static void coopGunLetGoReset(void)
{
    memset(s_gun_letgo, 0, sizeof(s_gun_letgo));
}

static void coopGunLetGoForget(const ObjectRecord *obj)
{
    for (int i = 0; obj && i < COOP_GUN_LETGO; i++)
        if (s_gun_letgo[i].obj == obj) s_gun_letgo[i].obj = NULL;
}

/* coopSyncHand: 1 when this hand's gun waits for the host's word */
static int coopGunLetGo(ChrRecord *chr, s32 hand)
{
    PropRecord *gun = chr->weapons_held[hand];
    int free = -1;

    if (netHordeActive() || netIsHost() || netCoopGuardHostSlot(chr) < 0 || !gun || !gun->obj ||
        (gun->obj->flags & PROPFLAG_AIUNDROPPABLE) || gun->type != PROP_TYPE_WEAPON || !gun->weapon || !coopSharedDropItem(gun->weapon->weaponnum)) return 0;
    for (int i = 0; i < COOP_GUN_LETGO; i++) {
        if (s_gun_letgo[i].obj == gun->obj) return 1;
        if (!s_gun_letgo[i].obj && free < 0) free = i;
    }
    if (free < 0) return 0;
    s_gun_letgo[free].obj = gun->obj;
    s_gun_letgo[free].chr = chr;
    s_gun_letgo[free].hand = (u8)hand;
    s_gun_letgo[free].at = g_GlobalTimer;
    return 1;
}

/* a client, each tick: a gun no throw came for was put away on the host */
static void coopGunLetGoTick(void)
{
    for (int i = 0; i < COOP_GUN_LETGO; i++) {
        ObjectRecord *obj = s_gun_letgo[i].obj;
        ChrRecord *chr = s_gun_letgo[i].chr;
        if (!obj) continue;
        if (!obj->prop || !chr->prop || chr->weapons_held[s_gun_letgo[i].hand] != obj->prop) {
            s_gun_letgo[i].obj = NULL;   /* dropped, or gone some other way */
            continue;
        }
        if (g_GlobalTimer - s_gun_letgo[i].at <= COOP_GUN_LETGO_TICKS) continue;
        s_gun_letgo[i].obj = NULL;
        objFreePermanently(obj, 1);
    }
}

/* a client: the host's guard let go of this gun, and this machine's guard still holds
 * its copy: it drops now (chrTick's objDrop; the copy flies from the host's throw) */
static void coopGunDropHeld(const CoopGun *g)
{
    ChrRecord *chr;
    PropRecord *gun;

    if (g->kind == COOP_GUN_ITEM) {
        /* #379: a key or another item the guard carried (chrDropItems on the host only):
         * this machine's guard still has it, out of sight and out of reach */
        ObjectRecord *obj = setupGetPtrToCommandByIndex(g->slot);
        PropRecord *prop = obj && obj->type == g->item ? obj->prop : NULL;
        if (!prop || prop->obj != obj || !prop->parent || prop->parent->type != PROP_TYPE_CHR || !prop->parent->chr ||
            (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) return;
        COOP_LOG("a guard lets go of setup object %d, as on the host", g->slot);
        propobjSetDropped(prop, DROPTYPE_DEFAULT);
        prop->parent->chr->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
        return;
    }
    chr = netCoopGuardOfHostSlot(g->slot);
    gun = chr ? chr->weapons_held[g->hand] : NULL;
    if (!gun || !gun->obj || gun->type != PROP_TYPE_WEAPON || !gun->weapon ||
        !coopSharedDropItem(gun->weapon->weaponnum) || (gun->obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) return;
    COOP_LOG("guard %d lets go of item %d (hand %d), as on the host", g->slot, gun->weapon->weaponnum, g->hand);
    coopGunLetGoForget(gun->obj);
    propobjSetDropped(gun, DROPTYPE_DEFAULT);
    chr->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
}

/* to: the one player it goes to (the host, reliably), -1 everyone */
static void coopSendGunTo(int to, int slot, u8 op, const CoopGun *g, const f32 *dir)
{
    u8 raw[176];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };

    coopHeaderSlot(&buf, NET_MSG_COOP_GUN, slot);
    netbufWriteU8(&buf, (u8)(op | (g->kind == COOP_GUN_ITEM ? NET_COOP_GUN_ITEM : 0)));
    netbufWriteS16(&buf, g->slot);
    netbufWriteU8(&buf, g->hand);
    if (op == NET_COOP_GUN_REST || op == NET_COOP_GUN_LIES) {
        for (int i = 0; i < 3; i++) netbufWriteF32(&buf, g->pos[i]);
        for (int i = 0; i < 9; i++) netbufWriteF32(&buf, g->rot[i]);
        if (op == NET_COOP_GUN_LIES) netbufWriteU8(&buf, g->item);
    } else if (op == NET_COOP_GUN_SHOT) {
        for (int i = 0; i < 3; i++) netbufWriteF32(&buf, dir[i]);
    } else if (op == NET_COOP_GUN_FLY || op == NET_COOP_GUN_KNOCKED) {
        const CoopGunThrow *t = &g->fly;
        for (int i = 0; i < 3; i++) netbufWriteF32(&buf, t->pos[i]);
        for (int i = 0; i < 9; i++) netbufWriteF32(&buf, t->orient[i]);
        for (int i = 0; i < 3; i++) netbufWriteF32(&buf, t->speed[i]);
        for (int i = 0; i < 3; i++) netbufWriteF32(&buf, t->accel[i]);
        for (int i = 0; i < 9; i++) netbufWriteF32(&buf, t->spin[i]);
        netbufWriteU32(&buf, t->flags);
        netbufWriteF32(&buf, t->b0);
        netbufWriteF32(&buf, t->b4);
    }
    if (to >= 0) netCoopSendTo(to, buf.data, buf.wp);
    else netCoopBroadcast(buf.data, buf.wp, true);
}

static void coopSendGun(int slot, u8 op, const CoopGun *g, const f32 *dir)
{
    coopSendGunTo(-1, slot, op, g, dir);
}

/*
 * The host, in a player's roster (#377): that player loaded the mission after some
 * guns had dropped or been taken (a late join, a rejoin). It is told where each one
 * lies (NET_COOP_GUN_LIES: REST and the item, so a copy can be made where its guard is
 * gone there) and which were taken (NET_COOP_GUN_TAKEN), before the guards it removes.
 */
static void coopGunSendRoster(int to)
{
    for (int i = 0; i < COOP_GUNS; i++) {
        const CoopGun *g = &s_guns[i];
        if (g->slot < 0 || (g->kind == COOP_GUN_ITEM && coopItemTaken(g->slot))) continue;
        if (g->kind == COOP_GUN_GUN && (g->flags & COOP_GUN_TAKEN))
            coopSendGunTo(to, netGetLocalSlot(), NET_COOP_GUN_TAKEN, g, NULL);
        else if ((g->flags & COOP_GUN_SENT) && coopGunLive(g))
            coopSendGunTo(to, netGetLocalSlot(), NET_COOP_GUN_LIES, g, NULL);
    }
}

/* a player who joined late: its own copy, once it is in the world, lies where the
 * host's does. A guard here still holding it lets go of it there; a gun whose guard
 * is gone here is made, as a dropped gun of that item */
static void coopGunPutDown(CoopGun *g)
{
    PropRecord *prop = NULL;
    ObjectRecord *obj;

    if (g->kind == COOP_GUN_ITEM) {
        obj = setupGetPtrToCommandByIndex(g->slot);
        if (obj && obj->type == g->item && obj->prop && obj->prop->obj == obj && obj->prop->parent &&
            obj->prop->parent->type == PROP_TYPE_CHR) prop = obj->prop;
    } else {
        ChrRecord *chr = netCoopGuardOfHostSlot(g->slot);
        PropRecord *held = chr ? chr->weapons_held[g->hand] : NULL;
        if (held && held->obj && held->type == PROP_TYPE_WEAPON && held->weapon && held->weapon->weaponnum == g->item)
            prop = held;
    }
    if (prop) {
        coopGunLetGoForget(prop->obj);
        objDetach(prop);
    } else if (g->kind == COOP_GUN_GUN) {
        s32 model = (s32)getPropForHeldItem((ITEM_IDS)g->item);
        WeaponObjRecord *w = model >= 0 ? (WeaponObjRecord *)create_new_item_instance_of_model((PROP)model, g->item) : NULL;
        prop = w ? w->prop : NULL;
    }
    if (!prop || !prop->obj) return;
    chrpropActivate(prop);
    chrpropEnable(prop);
    g->obj = prop->obj;
    g->dropped = g_GlobalTimer;
    gevrCoopGunPlace(g->obj, g->pos, g->rot);
    g->flags |= COOP_GUN_SETTLED | COOP_GUN_FLOWN;
    COOP_LOG("%s %d: this copy lies where the host's does, %.0f %.0f %.0f", g->kind == COOP_GUN_ITEM ? "setup object" : "guard",
             g->slot, g->pos[0], g->pos[1], g->pos[2]);
}

/* propobj.c objDrop, every drop type, while the guard still holds it: this guard let
 * go of this gun (its copy here, thrown from the shared seed), as it died, surrendered,
 * was hit or a script told it to (#377). A guard's grenade and its hat have their own paths */
void gevrCoopGuardDropped(ChrRecord *chr, PropRecord *gun, s32 droptype)
{
    s32 slot = netCoopGuardHostSlot(chr);
    s32 hand = coopHeldHand(chr, gun);
    s32 index;
    CoopGun *g;

    if (netHordeActive() || droptype == DROPTYPE_THROWGRENADE || droptype == DROPTYPE_HAT || !gun || !gun->obj) return;
    if (slot >= 0 && hand >= 0 && gun->type == PROP_TYPE_WEAPON && gun->weapon && coopSharedDropItem(gun->weapon->weaponnum)) {
        coopGunLetGoForget(gun->obj);
        COOP_LOG("guard %d dropped item %d (hand %d)", slot, gun->weapon->weaponnum, hand);
        g = coopGunMake(COOP_GUN_GUN, slot, hand);
        g->item = (u8)gun->weapon->weaponnum;
    } else if (netCoopActive() && coopItemType(gun->obj->type) && (index = netSetupObjectIndex(gun->obj)) >= 0) {
        /* #379: a key, a keycard, a document it carried: a setup object, the same one on
         * every machine, so named by its index; taking it stays the setup pickup's path */
        COOP_LOG("a guard dropped setup object %d (type %d)", index, gun->obj->type);
        g = coopGunMake(COOP_GUN_ITEM, index, gun->obj->type);
    } else return;
    /* the word was about an earlier guard in this slot (spawned guards reuse them):
     * a teammate's copy drops within moments of the host's, never seconds */
    if (!g->obj && g->flags && g_GlobalTimer - g->at > 5 * 60) g->flags = 0;
    g->obj = gun->obj;
    g->dropped = g_GlobalTimer;
}

/* the host: its copy's flight as it begins, what every other copy flies from */
static void coopGunTakeThrow(CoopGun *g)
{
    ObjectRecord *obj = g->obj;
    Projectile *p = obj->projectile;

    g->fly.pos[0] = obj->prop->pos.x;
    g->fly.pos[1] = obj->prop->pos.y;
    g->fly.pos[2] = obj->prop->pos.z;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            g->fly.orient[r * 3 + c] = obj->mtx.m[r][c];
            g->fly.spin[r * 3 + c] = p->mtx.m[r][c];
        }
    for (int i = 0; i < 3; i++) {
        g->fly.speed[i] = p->speed.f[i];
        g->fly.accel[i] = p->unk10.f[i];
    }
    g->fly.flags = p->flags;
    g->fly.b0 = p->unkB0;
    g->fly.b4 = p->unkB4;
    g->flags |= COOP_GUN_FLY;
}

/* propobj.c objDrop, once the copy is in the world and thrown: the host tells its
 * throw; a client takes what the others already said about it */
void gevrCoopGuardGunPlaced(PropRecord *gun)
{
    CoopGun *g = gun ? coopGunOfObj(gun->obj) : NULL;

    if (!g) return;
    if (!netIsHost()) {
        coopGunSettle(g);
        return;
    }
    if (!coopGunFlying(g)) return;
    coopGunTakeThrow(g);
    coopSendGun(netGetLocalSlot(), NET_COOP_GUN_FLY, g, NULL);
}

/* the host: a shot knocked its copy (its own player's, or a teammate's word). Every
 * copy flies that knock from where the host's was; it rests and slides as after the
 * drop, so the place it rests at is said again */
static void coopGunKnock(CoopGun *g, const f32 dir[3])
{
    if (!coopGunLive(g) || !gevrCoopGunKick(g->obj, dir)) return;
    coopGunTakeThrow(g);
    g->flags &= (u8)~(COOP_GUN_REST | COOP_GUN_SENT);
    COOP_LOG("guard %d's gun (hand %d) knocked by a shot at %.0f %.0f %.0f", g->slot, g->hand,
             g->fly.pos[0], g->fly.pos[1], g->fly.pos[2]);
    coopSendGun(netGetLocalSlot(), NET_COOP_GUN_KNOCKED, g, NULL);
}

/* propobj.c objBounce: a shot by player shooter knocks obj (dir: the shot's, in the
 * world). 1 when it is a guard's gun the party shares or a setup pickup on the floor
 * (a gun, armour, a magazine, a key: #377, by its setup index), and the shot is dealt
 * with here: the host knocks it for everyone; a client's own shot asks the host to, its
 * copy flying when the host's word comes; a teammate's shot played on this screen
 * does nothing, its shooter's machine asks */
int gevrCoopGuardGunShot(ObjectRecord *obj, const f32 dir[3], s32 shooter)
{
    CoopGun *g;
    s32 index;

    if (!netCoopActive() || !obj) return 0;
    if (!(g = coopGunOfObj(obj))) {
        if (netHordeActive() || !coopItemType(obj->type) || !obj->prop || obj->prop->obj != obj || obj->prop->parent ||
            (obj->runtime_bitflags & RUNTIMEBITFLAG_EMBEDDED) || (index = netSetupObjectIndex(obj)) < 0) return 0;
        if (!netSlotIsLocalHuman(shooter)) return 1;
        g = coopGunMake(COOP_GUN_ITEM, index, obj->type);
        g->obj = obj;
    }
    if (!netSlotIsLocalHuman(shooter)) return 1;
    if (netIsHost()) coopGunKnock(g, dir);
    else coopSendGun(shooter, NET_COOP_GUN_SHOT, g, dir);
    return 1;
}

/* propobj.c, a thrown object's flight ended: the host's copy of a guard's gun lies here */
void gevrCoopGuardGunRested(ObjectRecord *obj)
{
    CoopGun *g;

    if (!netCoopActive() || !netIsHost() || !(g = coopGunOfObj(obj)) || (g->flags & COOP_GUN_SENT) ||
        (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) return;
    g->pos[0] = obj->prop->pos.x;
    g->pos[1] = obj->prop->pos.y;
    g->pos[2] = obj->prop->pos.z;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) g->rot[r * 3 + c] = obj->mtx.m[r][c];
    g->flags |= COOP_GUN_REST | COOP_GUN_SENT;
    COOP_LOG("guard %d's gun (hand %d) rests at %.0f %.0f %.0f", g->slot, g->hand, g->pos[0], g->pos[1], g->pos[2]);
    coopSendGun(netGetLocalSlot(), NET_COOP_GUN_REST, g, NULL);
}

/* the host, each tick: a gun whose flight ended by any path (a ledge, a slide, an
 * object under it) lies still now */
static void coopGunHostTick(void)
{
    for (int i = 0; i < COOP_GUNS; i++) {
        CoopGun *g = &s_guns[i];
        if (g->slot >= 0 && !(g->flags & COOP_GUN_SENT) && coopGunLive(g) &&
            !(g->obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE))
            gevrCoopGuardGunRested(g->obj);
    }
}

/* a client, each tick: a copy that has come to rest slides to where the host's lies */
static void coopGunClientTick(void)
{
    coopGunLetGoTick();
    for (int i = 0; i < COOP_GUNS; i++) {
        CoopGun *g = &s_guns[i];
        f32 pos[3], rot[9], d = 0, t;

        if (g->slot < 0 || !(g->flags & COOP_GUN_REST) || (g->flags & COOP_GUN_SETTLED) || !coopGunLive(g) ||
            coopGunFlying(g)) continue;
        if (!(g->flags & COOP_GUN_GLIDE)) {
            const PropRecord *prop = g->obj->prop;
            g->from[0] = prop->pos.x; g->from[1] = prop->pos.y; g->from[2] = prop->pos.z;
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) g->from_rot[r * 3 + c] = g->obj->mtx.m[r][c];
            for (int k = 0; k < 3; k++) d += (g->pos[k] - g->from[k]) * (g->pos[k] - g->from[k]);
            g->glided = g_GlobalTimer;
            g->flags |= COOP_GUN_GLIDE;
            COOP_LOG("guard %d's gun (hand %d) lies %.1f from the host's, sliding there", g->slot, g->hand, sqrtf(d));
        }
        t = (f32)(g_GlobalTimer - g->glided) / COOP_GUN_GLIDE_TICKS;
        if (t >= 1.0f) {
            gevrCoopGunPlace(g->obj, g->pos, g->rot);
            g->flags = (u8)((g->flags & ~COOP_GUN_GLIDE) | COOP_GUN_SETTLED);
            COOP_LOG("guard %d's gun (hand %d): this copy now lies at %.0f %.0f %.0f", g->slot, g->hand,
                     g->obj->prop->pos.x, g->obj->prop->pos.y, g->obj->prop->pos.z);
            continue;
        }
        t = t * t * (3.0f - 2.0f * t);   /* eased */
        for (int k = 0; k < 3; k++) pos[k] = g->from[k] + (g->pos[k] - g->from[k]) * t;
        for (int k = 0; k < 9; k++) rot[k] = g->from_rot[k] + (g->rot[k] - g->from_rot[k]) * t;
        gevrCoopGunPlace(g->obj, pos, rot);
    }
}

/* net_core.c netSendObjectPickup: this machine's player took obj; 1 when it was a guard's gun */
int gevrCoopGuardGunTaken(ObjectRecord *obj, s32 playernum)
{
    CoopGun *g;
    CoopGun copy;
    int i;

    if (!netCoopActive() || !obj) return 0;
    /* by the object alone: the pickup has already freed it (propPickupByPlayer) */
    for (g = NULL, i = 0; i < COOP_GUNS && !g; i++)
        if (s_guns[i].slot >= 0 && s_guns[i].kind == COOP_GUN_GUN && (s_guns[i].obj == obj || (s_guns[i].was == obj && s_guns[i].freed == g_GlobalTimer)))
            g = &s_guns[i];
    if (!g) return 0;
    copy = *g;
    g->obj = g->was = NULL;
    g->flags |= COOP_GUN_TAKEN;   /* taken here: any word that follows is about a gone gun */
    g->at = g_GlobalTimer;
    COOP_LOG("player %d took guard %d's gun (hand %d)", playernum, copy.slot, copy.hand);
    coopSendGun(playernum, NET_COOP_GUN_TAKEN, &copy, NULL);
    return 1;
}

/* propobj.c objFree: this machine's copy of something is gone (a pickup, a pool that
 * needed its slot, a level's end). Its record no longer names it: a slot the pool gives
 * to another gun of the same kind is not this guard's (#377) */
void gevrCoopObjectFreed(ObjectRecord *obj)
{
    coopGunLetGoForget(obj);
    for (int i = 0; obj && i < COOP_GUNS; i++)
        if (s_guns[i].slot >= 0 && s_guns[i].obj == obj) {
            s_guns[i].was = obj;
            s_guns[i].freed = g_GlobalTimer;
            s_guns[i].obj = NULL;
        }
}

/* propobj.c weaponCreate: a full pool frees a gun lying on the floor, and each machine's
 * pool is its own (teammates' guns in hand, guards armed here, spawns), so each freed a
 * different one (#377). A gun the party shares is freed only when nothing else is.
 * (setupFindObjForReuse frees no setup pickup for a gun: its PROP_TYPE_SMOKE test is
 * PROPDEF_COLLECTABLE's number, so a pickup the setup placed is never a gun's spare.) */
s32 gevrCoopKeepsWeapon(ObjectRecord *obj)
{
    return netCoopActive() && coopGunOfObj(obj) != NULL;
}

/* propobj.c weaponCreate, its last resort: this shared gun's slot is needed here. It goes
 * from every screen, as when it is taken (NET_COOP_GUN_TAKEN, in this machine's name) */
void gevrCoopWeaponEvicted(ObjectRecord *obj)
{
    CoopGun *g = netCoopActive() ? coopGunOfObj(obj) : NULL;
    CoopGun copy;

    if (!g || g->kind != COOP_GUN_GUN) return;
    copy = *g;
    g->obj = g->was = NULL;
    g->flags |= COOP_GUN_TAKEN;
    g->at = g_GlobalTimer;
    COOP_LOG("guard %d's gun (hand %d): its slot is needed here, it goes from every screen", copy.slot, copy.hand);
    coopSendGun(netGetLocalSlot(), NET_COOP_GUN_TAKEN, &copy, NULL);
}

/*
 * propobj.c objTickPlayer, on any co-op machine (#380: "walk over a gun several times
 * and the client won't pick it up"): the check that turned down a gun the party shares
 * or a setup gun within 1.5 m of this machine's player, at most every 1.5 s a gun. A
 * play test's log then names it: reach, the floor tile the walk ends on, full ammo...
 */
#define COOP_PICKUP_LOG_NEAR 150.0f
#define COOP_PICKUP_LOG_TICKS 90
void gevrCoopPickupRefused(PropRecord *prop, const char *why, StandTile *walked)
{
    static const ObjectRecord *s_said[4];
    static s32 s_said_at[4];
    static u8 s_said_next;
    struct player *pl;
    ObjectRecord *obj = prop ? prop->obj : NULL;
    CoopGun *g;
    s32 me = get_cur_playernum(), index = -1;
    f32 dx, dy, dz;

    if (!netCoopActive() || !obj || !netSlotIsLocalHuman(me) || me < 0 || me >= 4 || !(pl = g_playerPointers[me]) || !pl->prop)
        return;
    dx = obj->runtime_pos.x - pl->prop->pos.x;
    dy = obj->runtime_pos.y - pl->prop->pos.y;
    dz = obj->runtime_pos.z - pl->prop->pos.z;
    if (dx * dx + dz * dz > COOP_PICKUP_LOG_NEAR * COOP_PICKUP_LOG_NEAR || prop->type != PROP_TYPE_WEAPON) return;
    for (int i = 0; i < 4; i++)
        if (s_said[i] == obj && g_GlobalTimer - s_said_at[i] < COOP_PICKUP_LOG_TICKS) return;
    g = coopGunOfObj(obj);
    if (!g && (index = netSetupObjectIndex(obj)) < 0) return;
    s_said[s_said_next] = obj;
    s_said_at[s_said_next] = g_GlobalTimer;
    s_said_next = (u8)((s_said_next + 1) % 4);
    COOP_LOG("player %d does not pick up item %d (%s %d%s): %s; %.0f across, %.0f up; tiles: the player's %p (room %d), "
             "the gun's %p (room %d), the walk's %p", me, ((WeaponObjRecord *)obj)->weaponnum,
             g ? "guard" : "setup object", g ? g->slot : index,
             g ? ((g->flags & COOP_GUN_GLIDE) ? ", sliding" : (g->flags & COOP_GUN_SETTLED) ? ", settled" : "") : "",
             why, sqrtf(dx * dx + dz * dz), dy, (void *)pl->prop->stan, pl->prop->stan ? (s32)pl->prop->stan->room : -1,
             (void *)prop->stan, prop->stan ? (s32)prop->stan->room : -1, (void *)walked);
}

static int coopGunFinite(const f32 *v, int n)
{
    for (int i = 0; i < n; i++)
        if (!isfinite(v[i]) || fabsf(v[i]) > 1.0e6f) return 0;
    return 1;
}

static void coopReceiveGun(int slot, int from_host, struct netbuf *b)
{
    u8 op = netbufReadU8(b);
    s16 guard = netbufReadS16(b);
    u8 hand = netbufReadU8(b);
    const int kind = (op & NET_COOP_GUN_ITEM) ? COOP_GUN_ITEM : COOP_GUN_GUN;
    f32 pos[3] = {0}, rot[9] = {0}, dir[3] = {0};
    u8 item = 0;
    CoopGunThrow fly;
    CoopGun *g;

    memset(&fly, 0, sizeof(fly));
    op &= (u8)~NET_COOP_GUN_ITEM;
    if (op == NET_COOP_GUN_REST || op == NET_COOP_GUN_LIES) {
        for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
        for (int i = 0; i < 9; i++) rot[i] = netbufReadF32(b);
        if (op == NET_COOP_GUN_LIES) item = netbufReadU8(b);
    } else if (op == NET_COOP_GUN_SHOT) {
        for (int i = 0; i < 3; i++) dir[i] = netbufReadF32(b);
    } else if (op == NET_COOP_GUN_FLY || op == NET_COOP_GUN_KNOCKED) {
        for (int i = 0; i < 3; i++) fly.pos[i] = netbufReadF32(b);
        for (int i = 0; i < 9; i++) fly.orient[i] = netbufReadF32(b);
        for (int i = 0; i < 3; i++) fly.speed[i] = netbufReadF32(b);
        for (int i = 0; i < 3; i++) fly.accel[i] = netbufReadF32(b);
        for (int i = 0; i < 9; i++) fly.spin[i] = netbufReadF32(b);
        fly.flags = netbufReadU32(b);
        fly.b0 = netbufReadF32(b);
        fly.b4 = netbufReadF32(b);
    }
    if (b->error || netbufReadLeft(b) || guard < 0) return;
    if (kind == COOP_GUN_ITEM && op == NET_COOP_GUN_TAKEN) {
        if (from_host && !netIsHost()) coopItemTakenBefore(guard, hand);
        return;
    }
    if (kind == COOP_GUN_GUN ? (guard >= COOP_MAX_SLOTS || hand > 1) : !coopItemType(hand)) return;
    if (op == NET_COOP_GUN_SHOT) {
        f32 len;
        /* a teammate shot its copy: the host's is knocked, and the knock goes to everyone */
        if (from_host || !netIsHost() || !coopGunFinite(dir, 3)) return;
        len = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
        if (len < .5f || len > 1.5f) return;
        g = coopGunFind(kind, guard, hand);
        if (!g && kind == COOP_GUN_ITEM) g = coopGunMake(kind, guard, hand);   /* a pickup no word has named yet */
        if (g && !(g->flags & COOP_GUN_TAKEN) && coopGunBind(g)) coopGunKnock(g, dir);
        return;
    }
    if (op == NET_COOP_GUN_LIES) {
        /* this machine joined late: where a gun or an item lies on the host */
        if (!from_host || netIsHost() || !coopGunFinite(pos, 3) || !coopGunFinite(rot, 9)) return;
        if (kind == COOP_GUN_ITEM ? item != hand : (item >= ITEM_IDS_MAX || !coopSharedDropItem(item))) return;
        g = coopGunMake(kind, guard, hand);
        if (g->flags & COOP_GUN_TAKEN) return;
        if (kind == COOP_GUN_GUN && g->obj && !coopGunLive(g)) g->obj = NULL;
        g->item = item;
        g->at = g_GlobalTimer;
        memcpy(g->pos, pos, sizeof(pos));
        memcpy(g->rot, rot, sizeof(rot));
        g->flags = (u8)((g->flags & ~(COOP_GUN_GLIDE | COOP_GUN_SETTLED)) | COOP_GUN_REST);
        if (!coopGunBind(g)) coopGunPutDown(g);   /* else its copy slides there, as after a REST */
        return;
    }
    if (op == NET_COOP_GUN_REST || op == NET_COOP_GUN_FLY || op == NET_COOP_GUN_KNOCKED) {
        const int thrown = op != NET_COOP_GUN_REST;
        if (!from_host || netIsHost()) return;
        if (op == NET_COOP_GUN_REST && (!coopGunFinite(pos, 3) || !coopGunFinite(rot, 9))) return;
        if (thrown && !coopGunFinite(&fly.pos[0], 27)) return;   /* pos .. spin */
        if (thrown && (!isfinite(fly.b0) || !isfinite(fly.b4))) return;
        g = coopGunMake(kind, guard, hand);
        if (g->flags & COOP_GUN_TAKEN) return;
        g->at = g_GlobalTimer;
        coopGunBind(g);   /* an item: its setup object, if it lies in the world here */
        if (op == NET_COOP_GUN_KNOCKED) {
            /* a new flight from where the host's lay or flew: the place said before is
             * gone; this copy flies now, or from its drop if it has not dropped yet */
            g->fly = fly;
            g->flags = (u8)((g->flags & ~(COOP_GUN_REST | COOP_GUN_GLIDE | COOP_GUN_SETTLED | COOP_GUN_FLOWN)) |
                            COOP_GUN_FLY);
            if (coopGunLive(g) && gevrCoopGunKick(g->obj, NULL)) {
                g->flags |= COOP_GUN_FLOWN;
                gevrCoopGunFly(g->obj, fly.pos, fly.orient, fly.speed, fly.accel, fly.spin, fly.flags, fly.b0, fly.b4);
                COOP_LOG("guard %d's gun (hand %d) knocked on the host: flies from %.0f %.0f %.0f", guard, hand,
                         fly.pos[0], fly.pos[1], fly.pos[2]);
            }
            return;
        }
        if (op == NET_COOP_GUN_FLY) {
            g->fly = fly;
            g->flags |= COOP_GUN_FLY;
            if (!coopGunLive(g)) coopGunDropHeld(g);   /* a living guard's drop: the copy is still in its hand */
            coopGunStartFlight(g);
            return;
        }
        memcpy(g->pos, pos, sizeof(pos));
        memcpy(g->rot, rot, sizeof(rot));
        g->flags |= COOP_GUN_REST;
        COOP_LOG("guard %d's gun (hand %d) rests at %.0f %.0f %.0f on the host", guard, hand, pos[0], pos[1], pos[2]);
    } else if (op == NET_COOP_GUN_TAKEN) {
        if (netSlotIsLocalHuman(slot)) return;   /* our own pickup, back from the host */
        if (netIsHost()) {
            /* a teammate's pickup: gone here too, and the word goes on to the others */
            CoopGun relay;
            memset(&relay, 0, sizeof(relay));
            relay.slot = guard;
            relay.hand = hand;
            coopSendGun(slot, NET_COOP_GUN_TAKEN, &relay, NULL);
        }
        g = coopGunMake(COOP_GUN_GUN, guard, hand);
        g->flags |= COOP_GUN_TAKEN;
        g->at = g_GlobalTimer;
        coopGunSettle(g);
    }
}

static void coopSyncHand(ChrRecord *chr, s32 hand, u8 want, bool dying)
{
    u8 have = coopWeaponOf(chr, hand);
    if (have == want) return;
    if (!want) {
        /* gone on the host: dropped as the guard fell, or put away */
        if (dying && !netHordeActive()) {
            /* chrTick's objDrop needs a projectile before it can detach the gun (#114). */
            propobjSetDropped(chr->weapons_held[hand], DROPTYPE_DEFAULT);
            chr->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
        }
        else if (coopGunLetGo(chr, hand)) {}   /* dropped or put away: the host's throw says which */
        else if (chr->weapons_held[hand] && chr->weapons_held[hand]->obj) objFreePermanently(chr->weapons_held[hand]->obj, 1);
        return;
    }
    if (chr->weapons_held[hand] && chr->weapons_held[hand]->obj) objFreePermanently(chr->weapons_held[hand]->obj, 1);
    s32 model = (s32)getPropForHeldItem((ITEM_IDS)want);
    if (model >= 0) chrGiveWeapon(chr, model, (ITEM_IDS)want, (hand == GUNLEFT ? PROPFLAG_WEAPON_LEFTHANDED : 0) | (netHordeActive() ? PROPFLAG_AIUNDROPPABLE : 0));
}

/*
 * A list gives a guard a setup object (AI_ChrEquipObject). Only the host runs the
 * lists: Facility's Dr. Doak takes the door decoder as he spawns (chr_equip_object
 * on himself), and a teammate's decoder stayed on the floor where the setup put
 * it, a different world on that screen. The host names the object by its setup
 * index and the guard by its host slot, body and head (as its spawn did); each
 * other copy of that guard takes its copy of the object, through the same code
 * (chrai.c chraiEquipObject). A guard not made here yet (its spawn waits for a
 * slot) takes it when it is. A joiner's roster says it again for each such object
 * its guard still holds. What comes after has its own words: the guard's drop and
 * death drop (gevrCoopGuardDropped), the list's Bond collecting it
 * (netSendHostObjectPickup), a script moving or destroying it (NET_MSG_COOP_SCRIPT).
 */
#define COOP_EQUIPS 16
#define COOP_EQUIP_WAIT_US 10000000ull
typedef struct { s16 index; u8 type; s16 guard; s8 body, head; u64 until_us; } CoopEquip;
static CoopEquip s_equip_wait[COOP_EQUIPS];   /* a client: guards not made here yet */
static int s_equip_waits;
static s16 s_equipped[COOP_EQUIPS];           /* every machine: what lists gave guards, for a roster */
static int s_equipped_count;

static void coopEquipReset(void)
{
    s_equip_waits = 0;
    s_equipped_count = 0;
}

static void coopEquipRemember(s16 index)
{
    for (int i = 0; i < s_equipped_count; i++)
        if (s_equipped[i] == index) return;
    if (s_equipped_count == COOP_EQUIPS) {
        memmove(&s_equipped[0], &s_equipped[1], (COOP_EQUIPS - 1) * sizeof(s_equipped[0]));
        s_equipped_count--;
    }
    s_equipped[s_equipped_count++] = index;
}

static void coopWriteEquip(struct netbuf *b, s16 index, u8 type, s16 guard, const ChrRecord *chr)
{
    coopHeaderSlot(b, NET_MSG_COOP_GUN, netGetLocalSlot());
    netbufWriteU8(b, (u8)(NET_COOP_GUN_EQUIP | NET_COOP_GUN_ITEM));
    netbufWriteS16(b, index);
    netbufWriteU8(b, type);
    netbufWriteS16(b, guard);
    netbufWriteS8(b, (s8)chr->bodynum);
    netbufWriteS8(b, (s8)chr->headnum);
}

/* chrai.c AI_ChrEquipObject on the host, after the guard took it */
void gevrCoopChrEquippedObject(ObjectRecord *obj, ChrRecord *chr)
{
    u8 raw[32];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    s32 index, guard;

    if (!netCoopActive() || !netIsHost() || !obj || !coopChrLive(chr)) return;
    index = netSetupObjectIndex(obj);
    guard = netCoopGuardHostSlot(chr);
    if (index < 0 || guard < 0) return;
    coopEquipRemember((s16)index);
    coopWriteEquip(&b, (s16)index, (u8)obj->type, (s16)guard, chr);
    netCoopBroadcast(b.data, b.wp, true);
    COOP_LOG("a list gave setup object %d (type %d) to guard %d (chrnum %d)", index, obj->type, guard, chr->chrnum);
}

/* 1 done (or nothing left to do), 0 its guard is not here yet */
static int coopEquipApply(const CoopEquip *e)
{
    ObjectRecord *obj = setupGetPtrToCommandByIndex(e->index);
    ChrRecord *chr = netCoopGuardOfHostSlot(e->guard);

    if (!obj || obj->type != e->type || !obj->prop) return 1;   /* gone here (taken, destroyed) */
    if (obj->prop->parent && obj->prop->parent->type == PROP_TYPE_VIEWER) {
        /* a player here took it first (the pickup hangs it on the player: TICKOP_GIVETOPLAYER); the
         * host frees its guard's copy when that pickup reaches it, so pulling it back here would take it
         * out of the player's inventory */
        COOP_LOG("setup object %d: a player here holds it, not guard %d", e->index, e->guard);
        return 1;
    }
    if (!chr || chr->bodynum != e->body || chr->headnum != e->head || (chr->hidden & CHRHIDDEN_REMOVE)) return 0;
    if (obj->prop->parent != chr->prop) {
        if (obj->type == PROPDEF_COLLECTABLE && !(obj->flags & PROPFLAG_CONCEAL_GUN)) {
            /* a gun in its hand: the copy the guard's state made here (coopSyncHand) gives way */
            PropRecord *held = chr->weapons_held[(obj->flags & PROPFLAG_WEAPON_LEFTHANDED) ? GUNLEFT : GUNRIGHT];
            if (held && held->obj && held->obj != obj && held->type == PROP_TYPE_WEAPON && held->weapon &&
                held->weapon->weaponnum == ((WeaponObjRecord *)obj)->weaponnum)
                objFreePermanently(held->obj, 1);
        }
        chraiEquipObject(obj, chr);
    }
    coopEquipRemember(e->index);
    COOP_LOG("guard %d (chrnum %d) holds setup object %d, as on the host", e->guard, chr->chrnum, e->index);
    return 1;
}

static void coopReceiveEquip(struct netbuf *b)
{
    CoopEquip e;
    u8 op = netbufReadU8(b);

    e.index = netbufReadS16(b);
    e.type = netbufReadU8(b);
    e.guard = netbufReadS16(b);
    e.body = netbufReadS8(b);
    e.head = netbufReadS8(b);
    if (b->error || netbufReadLeft(b) || op != (NET_COOP_GUN_EQUIP | NET_COOP_GUN_ITEM) || e.index < 0 ||
        e.guard < 0 || e.guard >= COOP_MAX_SLOTS || !g_CurrentSetup.propDefs) return;
    for (int i = 0; i < s_equip_waits; i++)
        if (s_equip_wait[i].index == e.index) s_equip_wait[i--] = s_equip_wait[--s_equip_waits];
    if (coopEquipApply(&e)) return;
    if (s_equip_waits == COOP_EQUIPS) s_equip_wait[0] = s_equip_wait[--s_equip_waits];
    e.until_us = sysGetMicroseconds() + COOP_EQUIP_WAIT_US;
    s_equip_wait[s_equip_waits++] = e;
    COOP_LOG("setup object %d waits for guard %d to be made here", e.index, e.guard);
}

/* a client, each frame: objects waiting for their guard */
static void coopRetryEquips(void)
{
    u64 now = sysGetMicroseconds();
    for (int i = 0; i < s_equip_waits; i++) {
        if (!coopEquipApply(&s_equip_wait[i]) && now < s_equip_wait[i].until_us) continue;
        if (now >= s_equip_wait[i].until_us)
            COOP_LOG("setup object %d: guard %d was not made here in 10 s", s_equip_wait[i].index, s_equip_wait[i].guard);
        s_equip_wait[i--] = s_equip_wait[--s_equip_waits];
    }
}

/*
 * net_core.c: a player collected this setup object, here (netSendObjectPickup) or on
 * another screen (NET_OBJECT_PICKUP; the list's Bond on the host's, AI_BondCollectObject).
 * The host sends a list's equip and its pickups in its own order on one reliable channel,
 * so an equip still waiting here for its guard came before the pickup there: it is void.
 * Run late, it would pull the collected object back into the guard's hands (and his
 * death would drop a second one).
 */
void gevrCoopObjectCollected(ObjectRecord *obj)
{
    s32 index = s_equip_waits && obj ? netSetupObjectIndex(obj) : -1;
    if (index < 0) return;
    for (int i = 0; i < s_equip_waits; i++) {
        if (s_equip_wait[i].index != index) continue;
        COOP_LOG("setup object %d was collected: guard %d does not take it here", index, s_equip_wait[i].guard);
        s_equip_wait[i--] = s_equip_wait[--s_equip_waits];
    }
}

/* the host, in a player's roster, after its spawns: what lists gave guards that still hold it */
static void coopEquipSendRoster(int to)
{
    u8 raw[32];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };

    for (int i = 0; i < s_equipped_count; i++) {
        ObjectRecord *obj = setupGetPtrToCommandByIndex(s_equipped[i]);
        PropRecord *parent = obj && obj->prop ? obj->prop->parent : NULL;
        ChrRecord *chr = parent && parent->type == PROP_TYPE_CHR ? parent->chr : NULL;
        s32 guard = coopChrLive(chr) ? netCoopGuardHostSlot(chr) : -1;
        if (guard < 0) continue;
        coopWriteEquip(&b, s_equipped[i], (u8)obj->type, (s16)guard, chr);
        netCoopSendTo(to, b.data, b.wp);
    }
}

/*
 * A client: the tracer the host's guard's shot made (gevrCoopGuardBeam), from
 * this puppet's gun to where the shot went, with the cartridge's own rules for
 * its length and its chance to show (chraction.c chrlvFireWeaponRelated, the
 * host's: from the gun's muzzle as its view last placed it, chr.c
 * gevrChrNoteGunAim, else 30 above the guard and 10 to that hand's side).
 */
static void coopPuppetBeam(ChrRecord *chr, s32 hand, u8 item, coord3d *hit)
{
    PropRecord *gun = chrGetEquippedWeaponProp(chr, hand);
    coord3d from;

    if (!gun || item == 0 || !chr->prop) return;
    if (chr->gevraimgun[hand] == gun) {
        from = chr->gevraimgunpos[hand];
    } else {
        f32 subroty = chrlvGetSubrotySideback(chr);
        from = chr->prop->pos;
        from.y += 30.0f;
        from.x += (hand == GUNLEFT ? cosf(subroty) : -cosf(subroty)) * 10.0f;
        from.z += (hand == GUNLEFT ? -sinf(subroty) : sinf(subroty)) * 10.0f;
    }
    CapBeamLengthAndDecideIfRendered(&chr->beams[hand], (ITEM_IDS)item, &from, hit);
    coopLogBeam(chr, hand, " on the host");
}

/*
 * chr.c chrTick, on a client, for a guard: in place of its AI, animation
 * and fire. The host's latest state for it: its animation, frame and speed,
 * its facing and aim, its guns and its fire, then the game's own animation
 * step, which walks it on the floor, corrected toward where the host has it.
 */
void netCoopPuppetTick(ChrRecord *chr, s32 tickamount)
{
    s32 local = coopSlotOf(chr);
    s32 hostslot = netCoopHostSlotOf(local);
    CoopPuppet *p = hostslot >= 0 && hostslot < COOP_MAX_SLOTS ? &s_puppet[hostslot] : NULL;
    Model *model = chr->model;

    if (!model) return;
    if (chr->actiontype == ACT_INIT) {
        /* the AI's first tick for a new guard, without the AI (chraction.c chrlvActionTick) */
        chr->chrflags |= CHRFLAG_INIT;
        chrlvMergeKneelToStand(chr, 0.0f);
        chr->sleep = 0;
    }
    if (!p || !p->valid) return;   /* nothing from the host yet: it stands */

    NetChrState *st = &p->st;
    bool dying = st->actiontype == ACT_DIE || st->actiontype == ACT_DEAD;
    const bool arrived = p->fresh;
    bool fell = false;
    if (p->fresh) {
        ModelAnimation *anim = coopAnimById(st->anim);
        s32 flip = (st->flags & NET_CHR_FLIP) != 0;
        p->fresh = false;
        if (st->flags & NET_CHR_HIDDEN) chr->chrflags |= CHRFLAG_HIDDEN;
        else chr->chrflags &= ~CHRFLAG_HIDDEN;
        if (st->flags & NET_CHR_INVINCIBLE) chr->chrflags |= CHRFLAG_INVINCIBLE;
        else chr->chrflags &= ~CHRFLAG_INVINCIBLE;
        if (st->flags & NET_CHR_NO_TRANSLATE) chr->chrflags |= CHRFLAG_IGNORE_ANIM_TRANSLATION;
        else chr->chrflags &= ~CHRFLAG_IGNORE_ANIM_TRANSLATION;
        chr->fadealpha = st->fade;
        chr->damage = chr->maxdamage * (st->damage / 100.0f);
        if (dying && chr->actiontype != st->actiontype) {
            /* down on the host: the puppet's own action holds nothing that would move it */
            memset(&chr->act_die, 0, sizeof(chr->act_die));
            chr->actiontype = st->actiontype;
            fell = st->actiontype == ACT_DIE;
            chrStopFiring(chr);
        } else if (!dying && (chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD)) {
            chr->actiontype = ACT_STAND;   /* up on the host (a late dying state for a slot used again) */
        }
        if (anim && (model->anim != anim || model->gunhand != flip)) {
            modelSetAnimation(model, anim, flip, st->frame, st->speed, dying ? 0.0f : 8.0f);
        } else if (anim) {
            f32 diff = model->animframe1 - st->frame;
            if (anim->unk07 & 1) {
                /* a looping animation: the shorter way round */
                f32 n = anim->unk04 > 0 ? (f32)anim->unk04 : 1.0f;
                while (diff > n / 2) diff -= n;
                while (diff < -n / 2) diff += n;
            }
            if (fabsf(diff) > 6.0f) modelSetAnimation(model, anim, flip, st->frame, st->speed, 0.0f);
            else if (model->speed != st->speed) modelSetAnimSpeed(model, st->speed, 4.0f);
        }
        if (fell) gevrPuppetDied(chr);   /* by the fall he is playing now */
        {
            f32 yaw = st->yaw * (M_TAU_F / 65536.0f);
            setsubroty(model, yaw);
        }
        chr->aimendlshoulder = st->aim[0] / 10000.0f;
        chr->aimendrshoulder = st->aim[1] / 10000.0f;
        chr->aimendback = st->aim[2] / 10000.0f;
        chr->aimendsideback = st->aim[3] / 10000.0f;
        chr->aimendcount = 6;   /* chrUpdateAimProperties blends to it until the next packet */
        coopSyncHand(chr, GUNRIGHT, st->weapon[0], dying);
        coopSyncHand(chr, GUNLEFT, st->weapon[1], dying);
        for (s32 hand = 0; hand < 2 && !dying; hand++)
            if (st->flags & (hand == GUNRIGHT ? NET_CHR_BEAM_RIGHT : NET_CHR_BEAM_LEFT))
                coopPuppetBeam(chr, hand, st->weapon[hand], &st->beam[hand]);
    }

    if (chr->actiontype == ACT_DIE) gevrBodyThuds(chr);

    /*
     * The host's fire: the flash and the gun's sound while it lasts (its tracers above). The
     * sound as the host's own guard makes it (chraction.c chrlvTriggerFireWeapon and
     * chrlvFireWeaponRelated): asked for on every tick of an automatic's fire, which sounds at
     * its own rate, and once for each state that says he fired with a gun that has none. The
     * flag that he has sounded this tick is let go first, as there: kept, it let a guard be
     * heard once in his life (owner, 2026-12-23: a Quest guest "could not hear any of the gun
     * fire from the enemies"; measured on two PCs: 605 shots on the host, 2 on the guest).
     */
    chr->hidden &= ~CHRHIDDEN_FIRE_TRACER;
    for (s32 hand = 0; hand < 2; hand++) {
        bool firing = !dying && (st->flags & (hand == GUNRIGHT ? NET_CHR_FIRE_RIGHT : NET_CHR_FIRE_LEFT)) != 0;
        if (!chrGetEquippedWeaponProp(chr, hand)) continue;   /* the sound reads the hand's gun: none, no call */
        if (firing && (arrived || bondwalkItemGetSoundTriggerRate(coopWeaponOf(chr, hand)) > 0))
            sub_GAME_7F02BFE4(chr, hand, TRUE);
        chrSetFiring(chr, hand, firing && (g_GlobalTimer & 2) != 0);
    }

    if (!model->anim) return;
    {
        coord3d cur;
        if (chr->chrflags & CHRFLAG_IGNORE_ANIM_TRANSLATION) modelTickAnim(model, tickamount, 0);
        else chrUpdateAnim(chr, tickamount);
        getsuboffset(model, &cur);
        f32 dx = st->pos.x - cur.x, dy = st->pos.y - cur.y, dz = st->pos.z - cur.z;
        f32 d2 = dx * dx + dz * dz;
        if (d2 > 0.25f || dy * dy > 400.0f) {
            coord3d next = cur;
            StandTile *tile = chr->prop->stan;
            bool snap = d2 > 200.0f * 200.0f || dy * dy > 150.0f * 150.0f;
            f32 k = snap ? 1.0f : 0.25f;
            next.x += dx * k;
            next.z += dz * k;
            if (snap) next.y = st->pos.y;
            if (!tile || !walkTilesBetweenPoints_NoCallback(&tile, cur.x, cur.z, next.x, next.z) || !tile) {
                f32 y;
                coord3d probe = next;
                probe.y += 100.0f;
                tile = stanFindTileBelowPos(&probe, NULL, &y);
            }
            if (tile) chr->prop->stan = tile;
            if (snap) chr->ground = st->ground;
            setsuboffset(model, &next);
            subcalcpos(model);
            getsuboffset(model, &chr->prop->pos);
            chrDetectRooms(chr);
        }
    }
}

/* ---- The mission: the host's, shown everywhere ---- */

extern s32 objectiveregisters1;   /* chr.c: the stage flags */
extern void hudmsgBottomShow(char *mess);
extern void hudmsgTopShow(char *mess);
extern void gevrHudTopShowFor(const char *mess, s32 player);   /* bondview2.c: in that player's view alone */
extern u8 *langGet(s32 slotID);
extern void objectivestatusCheckRoomEntered(s32 roomid);
extern void objectivestatusCheckDeposit(s32 weaponnum, s32 roomid);
extern s32 alarmIsActive(void);   /* propobj.c; bool there is s32 */
extern void alarmActivate(void);
extern void alarmDeactivate(void);
#define COOP_MISSION_ALARM 1

#define COOP_OBJECTIVES 10
#define COOP_MISSION_CHECK_US 250000ull      /* the host looks for a change four times a second */
#define COOP_MISSION_REFRESH_US 2000000ull   /* and sends it all every two seconds (a joiner, a lost packet) */

static u8 s_host_status[COOP_OBJECTIVES];    /* a teammate's headset: the host's objectives */
static s32 s_held[4][NET_COOP_HELD_MAX];     /* the host: the objective items each teammate holds */
static u8 s_held_count[4];
static u8 s_sent_status[COOP_OBJECTIVES];
static u8 s_sent_status_count;
static s32 s_sent_flags;
static u8 s_sent_mission_bits;   /* COOP_MISSION_* */
static u8 s_sent_downed;         /* the downed players, a bit each */
static u64 s_mission_check_us, s_mission_sent_us;
static s32 s_sent_held[4][NET_COOP_HELD_MAX];   /* per local slot: what it last reported */
static u8 s_sent_held_count[4];
static u64 s_held_check_us, s_held_sent_us[4];

int gevrCoopHostObjectiveStatus(int objective)
{
    return objective >= 0 && objective < COOP_OBJECTIVES ? s_host_status[objective] : 0;
}

int gevrCoopTeammateHolds(int tag)
{
    if (!netCoopActive() || !netIsHost()) return FALSE;
    /* Background AI can run as the nearest teammate. Always include every local
     * human player's real inventory on the host, even when that is not the script's context. */
    s32 prev = get_cur_playernum();
    ObjectRecord *obj = objFindByTagId(tag);
    int held = FALSE;
    for (int i = 0; i < 4 && !held; i++) {
        if (!netSlotIsLocalHuman(i) || !g_playerPointers[i]) continue;
        set_cur_player(i);
        if (obj && obj->prop && bondinvHasPropInInv(obj->prop)) held = TRUE;
    }
    set_cur_player(prev);
    if (held) return TRUE;
    for (int i = 0; i < 4; i++) {
        if (netSlotIsLocalHuman(i) || !netSlotOccupied(i)) continue;
        for (int k = 0; k < s_held_count[i]; k++)
            if (s_held[i][k] == tag) return TRUE;
    }
    return FALSE;
}

static void coopMissionReset(void)
{
    memset(s_host_status, 0, sizeof(s_host_status));
    memset(s_held, 0, sizeof(s_held));
    memset(s_held_count, 0, sizeof(s_held_count));
    s_sent_status_count = 0;
    s_sent_flags = 0;
    s_sent_mission_bits = 0;
    s_sent_downed = 0;
    s_mission_check_us = s_mission_sent_us = 0;
    memset(s_sent_held_count, 0, sizeof(s_sent_held_count));
    s_held_check_us = 0;
    memset(s_held_sent_us, 0, sizeof(s_held_sent_us));
}

static void coopHeaderSlot(struct netbuf *b, u8 type, int slot)
{
    netbufStartWrite(b);
    netbufWriteU32(b, GEVR_NET_MAGIC);
    netbufWriteU16(b, GEVR_NET_VERSION);
    netbufWriteU8(b, type);
    netbufWriteU8(b, (uint8_t)slot);
}

static void coopHeader(struct netbuf *b, u8 type)
{
    netbufStartWrite(b);
    netbufWriteU32(b, GEVR_NET_MAGIC);
    netbufWriteU16(b, GEVR_NET_VERSION);
    netbufWriteU8(b, type);
    netbufWriteU8(b, (uint8_t)netGetLocalSlot());
}

/* The host, from netCoopHostTick: the stage flags and the objectives, when they change */
static void coopHostMission(u64 now)
{
    u8 statuses[COOP_OBJECTIVES];
    s32 count;
    u8 bits, downed = 0;
    u8 raw[32];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };

    if (now - s_mission_check_us < COOP_MISSION_CHECK_US) return;
    s_mission_check_us = now;
    count = gevrCoopObjectiveSnapshot(statuses, COOP_OBJECTIVES, netGetLocalSlot());
    if (count < 0) count = 0;
    bits = alarmIsActive() ? COOP_MISSION_ALARM : 0;
    for (int i = 0; i < 4; i++) if (s_downed[i]) downed |= (u8)(1 << i);
    if (count == s_sent_status_count && !memcmp(statuses, s_sent_status, (size_t)count) &&
        objectiveregisters1 == s_sent_flags && bits == s_sent_mission_bits && downed == s_sent_downed &&
        now - s_mission_sent_us < COOP_MISSION_REFRESH_US) return;
    coopHeader(&buf, NET_MSG_COOP_MISSION);
    netbufWriteS32(&buf, objectiveregisters1);
    netbufWriteU8(&buf, bits);
    netbufWriteU8(&buf, downed);
    netbufWriteU8(&buf, (u8)count);
    for (s32 i = 0; i < count; i++) netbufWriteU8(&buf, statuses[i]);
    netCoopBroadcast(buf.data, buf.wp, true);
    memcpy(s_sent_status, statuses, (size_t)count);
    s_sent_status_count = (u8)count;
    s_sent_flags = objectiveregisters1;
    s_sent_mission_bits = bits;
    s_sent_downed = downed;
    s_mission_sent_us = now;
}

static void coopReceiveMission(struct netbuf *b)
{
    s32 flags = netbufReadS32(b);
    u8 bits = netbufReadU8(b);
    u8 downed = netbufReadU8(b);
    u8 count = netbufReadU8(b);
    u8 statuses[COOP_OBJECTIVES];
    if (b->error || count > COOP_OBJECTIVES || netbufReadLeft(b) != count) return;
    for (int i = 0; i < count; i++) {
        statuses[i] = netbufReadU8(b);
        if (statuses[i] > 2) return;   /* OBJECTIVESTATUS_INCOMPLETE .. FAILED */
    }
    objectiveregisters1 = flags;
    /* the host's alarm: on or off here as there */
    if ((bits & COOP_MISSION_ALARM) && !alarmIsActive()) alarmActivate();
    else if (!(bits & COOP_MISSION_ALARM) && alarmIsActive()) alarmDeactivate();
    /* the others' down or up (this machine's own local players are its own to say) */
    for (int i = 0; i < 4; i++) {
        bool down = (downed & (1 << i)) != 0;
        if (netSlotIsLocalHuman(i)) { s_host_sees_me_down[i] = down; continue; }
        if (down == s_downed[i]) continue;
        /* a downed player who went to watch: down no more, without a BACK UP (netCoopReviveTick) */
        if (!down && netSlotIsSpectator(i)) { s_downed[i] = false; continue; }
        s_downed[i] = down;
        coopAnnounceDowned(i, down);
    }
    memset(s_host_status, 0, sizeof(s_host_status));
    memcpy(s_host_status, statuses, count);
}

/* ---- Shared effects from the mission's scripts (#216) ---- */

/* Only context-free effects are replayed. Branches, spawning, guard AI,
 * player inventory/control and vehicle AI remain with their existing owners.
 * The wire names an instruction in our own loaded mission, never bytecode
 * supplied by another headset. */
static int coopScriptAllowed(u8 op)
{
    switch (op) {
        case AI_DestroyObject:
        case AI_MoveObject:
        case AI_SetObjectFlags:
        case AI_UnsetObjectFlags:
        case AI_SetObjectFlags2:
        case AI_UnsetObjectFlags2:
        case AI_TvChangeScreenBank:
        case AI_SwitchSky:
        case AI_ObjectRocketLaunch:
        case AI_SfxPlay:
        case AI_SfxStopChannel:
        case AI_SfxSetChannelVolume:
        case AI_SfxFadeChannelVolume:
        case AI_SfxEmitFromObject:
        case AI_SfxEmitFromPad:
        case AI_MusicPlaySlot:
        case AI_MusicStopSlot:
            return 1;
        default: return 0;
    }
}

static int coopScriptPersistent(u8 op)
{
    return coopScriptAllowed(op) && op != AI_SfxPlay && op != AI_SfxStopChannel &&
        op != AI_SfxSetChannelVolume && op != AI_SfxFadeChannelVolume && op != AI_SfxEmitFromObject &&
        op != AI_SfxEmitFromPad && op != AI_MusicPlaySlot && op != AI_MusicStopSlot;
}

#define COOP_SCRIPT_HISTORY_MAX 512
typedef struct { u16 list, offset; } CoopScriptRef;
static CoopScriptRef s_script_history[COOP_SCRIPT_HISTORY_MAX];
static int s_script_count;

static void coopScriptReset(void) { s_script_count = 0; }

static void coopRememberScript(u16 list, u16 offset)
{
    int at;
    for (at = 0; at < s_script_count; at++)
        if (s_script_history[at].list == list && s_script_history[at].offset == offset) break;
    /* Keep the last execution of each idempotent instruction, in order.
     * A rejoining player reconstructs flags, moves, monitors and destruction. */
    if (at == s_script_count && s_script_count < COOP_SCRIPT_HISTORY_MAX) s_script_count++;
    else if (at == COOP_SCRIPT_HISTORY_MAX) {
        at = 0;
        COOP_LOG("script snapshot history full; discarding the oldest effect");
    }
    memmove(&s_script_history[at], &s_script_history[at + 1],
        (size_t)(s_script_count - at - 1) * sizeof(s_script_history[0]));
    s_script_history[s_script_count - 1] = (CoopScriptRef){list, offset};
}

static void coopWriteScript(struct netbuf *b, u16 list, u16 offset)
{
    coopHeader(b, NET_MSG_COOP_SCRIPT);
    netbufWriteU8(b, netGetActiveMatchConfig()->stage);
    netbufWriteU32(b, netGetWorldEpoch());
    netbufWriteU16(b, list);
    netbufWriteU16(b, offset);
}

void gevrCoopScriptEffect(AIRecord *list, int offset)
{
    u8 raw[24];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!gevrCoopHostGuards() || !list || offset < 0 || offset > 65535 ||
        !coopScriptAllowed(list[offset].cmd) || !g_CurrentSetup.ailists) return;
    for (int i = 0; g_CurrentSetup.ailists[i].ailist; i++) {
        AIListRecord *entry = &g_CurrentSetup.ailists[i];
        if (entry->ailist != list || entry->ID < 0 || entry->ID > 65535) continue;
        coopWriteScript(&b, (u16)entry->ID, (u16)offset);
        netCoopBroadcast(b.data, b.wp, true);
        if (coopScriptPersistent(list[offset].cmd)) coopRememberScript((u16)entry->ID, (u16)offset);
        return;
    }
}

static AIRecord *coopScriptInstruction(u16 id, u16 offset)
{
    if (!g_CurrentSetup.ailists) return NULL;
    for (int i = 0; g_CurrentSetup.ailists[i].ailist; i++) {
        AIRecord *list = g_CurrentSetup.ailists[i].ailist;
        if (g_CurrentSetup.ailists[i].ID != id) continue;
        for (int at = 0; at <= offset;) {
            if (at == offset) return coopScriptAllowed(list[at].cmd) ? list + at : NULL;
            if (list[at].cmd == AI_EndList) return NULL;
            int size = chraiitemsize((u8 *)list, at);
            if (size < 1 || size > offset - at) return NULL;
            at += size;
        }
    }
    return NULL;
}

static void coopReceiveScript(struct netbuf *b)
{
    u8 stage = netbufReadU8(b);
    u32 epoch = netbufReadU32(b);
    u16 list = netbufReadU16(b), offset = netbufReadU16(b);
    if (b->error || netbufReadLeft(b) || stage != netGetActiveMatchConfig()->stage || epoch != netGetWorldEpoch()) return;
    AIRecord *command = coopScriptInstruction(list, offset);
    if (!command) return;
    int size = chraiitemsize((u8 *)command, 0);
    u8 effect[8] = {0};
    ChrRecord scratch = {0};
    if (size < 1 || size >= (int)sizeof(effect)) return;
    memcpy(effect, command, (size_t)size);
    effect[size] = AI_EndList;
    scratch.ailist = (AIRecord *)effect;
    /* Run exactly one existing effect handler, with no branch or actor AI.
     * It cannot change a real character's instruction pointer. */
    ai((PropDefHeaderRecord *)&scratch, PROP_TYPE_CHR);
    if (coopScriptPersistent(command->cmd)) coopRememberScript(list, offset);
}

/* ---- Mario Characters' level scripts (gevr_footsteps.c) ----
 *
 * Its pokes write the hack's memory: gun and character files (Play as,
 * random heads), scales (Tiny and Mushroom Mode), the mission folder (page
 * 2), fog, music and its own variables. The host runs the scripts and sends
 * the bytes they wrote; each teammate copies them in and its tables follow.
 * A message: stage, world epoch, the objectives' flags and difficulties
 * (AI 0x36 shows and hides them), then ranges (u32 vram, u16 length, bytes).
 * The ranges are applied whatever the stage, since the hack's memory lasts
 * the session; the objectives only in the same stage and epoch.
 */
#define COOP_POKE_RANGES 64
#define COOP_POKE_BYTES 3072   /* a message's bytes, split below that */

static s16 s_poke_flags[OBJECTIVES_MAX];
static s8 s_poke_difficulty[OBJECTIVES_MAX];
static int s_poke_state_sent;

static void coopPokeHeader(struct netbuf *b, const s16 *flags, const s8 *difficulty)
{
    coopHeader(b, NET_MSG_COOP_POKES);
    netbufWriteU8(b, netGetActiveMatchConfig()->stage);
    netbufWriteU32(b, netGetWorldEpoch());
    for (int i = 0; i < OBJECTIVES_MAX; i++) {
        netbufWriteU16(b, (u16)flags[i]);
        netbufWriteU8(b, (u8)difficulty[i]);
    }
}

/* Ranges as one or more messages to a slot (or everyone, slot -1). */
static void coopSendRanges(int slot, const u32 *start, const u32 *len, int count, const s16 *flags, const s8 *difficulty)
{
    static u8 raw[64 + COOP_POKE_BYTES + 6 * COOP_POKE_RANGES];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    int ranges = 0, bytes = 0, sentAny = 0;
    size_t countAt = 0;

    for (int i = 0; i <= count; i++) {
        u32 at = i < count ? start[i] : 0, left = i < count ? len[i] : 0;
        do {
            const u32 piece = left > COOP_POKE_BYTES ? COOP_POKE_BYTES : left;
            const u8 *src = piece ? gevrRomWindowBytes(at, piece) : NULL;
            /* flush a full message, and the last one (also with no ranges, for the objectives) */
            if (ranges && (i == count || ranges == COOP_POKE_RANGES || bytes + (int)piece > COOP_POKE_BYTES)) {
                b.data[countAt] = (u8)ranges;
                if (slot < 0) netCoopBroadcast(b.data, b.wp, 1); else netCoopSendTo(slot, b.data, b.wp);
                ranges = bytes = 0;
                sentAny = 1;
            }
            if (i == count) break;
            if (!ranges) {
                coopPokeHeader(&b, flags, difficulty);
                countAt = b.wp;
                netbufWriteU8(&b, 0);   /* the range count, filled in at the flush */
            }
            if (src) {
                netbufWriteU32(&b, at);
                netbufWriteU16(&b, (u16)piece);
                for (u32 k = 0; k < piece; k++) netbufWriteU8(&b, src[k]);
                ranges++;
                bytes += (int)piece;
            }
            at += piece;
            left -= piece;
        } while (left);
    }
    if (!sentAny) {
        /* only the objectives changed */
        coopPokeHeader(&b, flags, difficulty);
        netbufWriteU8(&b, 0);
        if (slot < 0) netCoopBroadcast(b.data, b.wp, 1); else netCoopSendTo(slot, b.data, b.wp);
    }
}

/* A joiner (with the roster): every range written since the campaign was bound. */
static void coopSendPokes(int slot, int all)
{
    static u32 start[2048], len[2048];
    s16 flags[OBJECTIVES_MAX];
    s8 difficulty[OBJECTIVES_MAX];
    int count;

    if (!all || !gevrRomFootsteps()) return;
    gevrFootstepsObjectiveState(flags, difficulty);
    count = gevrFootstepsTouchedWrites(start, len, 2048);
    coopSendRanges(slot, start, len, count, flags, difficulty);
    COOP_LOG("pokes to slot %d: %d ranges", slot, count);
}

/* The host, every tick: what its scripts wrote since, and the objectives when they change. */
static void coopHostPokes(void)
{
    static u32 start[256], len[256];
    s16 flags[OBJECTIVES_MAX];
    s8 difficulty[OBJECTIVES_MAX];
    int count;

    if (!gevrRomFootsteps()) return;
    gevrFootstepsObjectiveState(flags, difficulty);
    count = gevrFootstepsTakeWrites(start, len, 256);
    if (count < 0) {
        /* writes from before the party, more than the log keeps: everything written */
        coopSendPokes(-1, 1);
        COOP_LOG("pokes: the written set to everyone (the log was full)");
        count = 0;
    }
    if (!count && s_poke_state_sent && !memcmp(flags, s_poke_flags, sizeof(flags)) &&
        !memcmp(difficulty, s_poke_difficulty, sizeof(difficulty))) return;
    coopSendRanges(-1, start, len, count, flags, difficulty);
    {
        static int sends;
        if (++sends <= 30 || sends % 100 == 0)
            COOP_LOG("pokes sent #%d: %d ranges, written %08x", sends, count, gevrFootstepsWrittenHash(0, 0xffffffffu));
    }
    memcpy(s_poke_flags, flags, sizeof(flags));
    memcpy(s_poke_difficulty, difficulty, sizeof(difficulty));
    s_poke_state_sent = 1;
}

static void coopReceivePokes(struct netbuf *b)
{
    s16 flags[OBJECTIVES_MAX];
    s8 difficulty[OBJECTIVES_MAX];
    u8 stage = netbufReadU8(b);
    u32 epoch = netbufReadU32(b);
    int count;

    for (int i = 0; i < OBJECTIVES_MAX; i++) {
        flags[i] = (s16)netbufReadU16(b);
        difficulty[i] = (s8)netbufReadU8(b);
    }
    count = netbufReadU8(b);
    if (b->error || !gevrRomFootsteps()) return;
    for (int i = 0; i < count; i++) {
        u32 at = netbufReadU32(b);
        u16 n = netbufReadU16(b);
        if (b->error || n > COOP_POKE_BYTES || netbufReadLeft(b) < n) return;
        gevrFootstepsApplyWrite(at, b->data + b->rp, n);
        b->rp += n;
    }
    if (stage == netGetActiveMatchConfig()->stage && epoch == netGetWorldEpoch())
        gevrFootstepsSetObjectiveState(flags, difficulty);
    {
        static int applied;
        if (++applied <= 30 || applied % 100 == 0)
            COOP_LOG("pokes applied #%d: %d ranges, written %08x", applied, count, gevrFootstepsWrittenHash(0, 0xffffffffu));
    }
}

/* ---- Mario Characters' player-only cheat lists on a teammate's headset ----
 *
 * The host runs them for its own player (and sends none of their writes);
 * every other headset runs the same lists here, each tick, for its own
 * player and its own Cheat Options (gevr_footsteps.c gevrFootstepsPlayerList),
 * each on a stand-in actor that only keeps its place in the list. A list
 * that switches its own list (its end) stops.
 */
#define COOP_PLAYER_LISTS 32

static struct {
    AIRecord *list;
    ChrRecord chr;
} s_player_lists[COOP_PLAYER_LISTS];
static int s_player_list_count = -1;   /* -1: not found yet this stage */
static void *s_player_lists_setup;

void netCoopRunPlayerLists(void)
{
    if (!gevrRomFootsteps() || !gevrCoopPuppets() || !g_CurrentSetup.ailists) {
        s_player_list_count = -1;
        return;
    }
    if (s_player_list_count < 0 || s_player_lists_setup != (void *)g_CurrentSetup.ailists) {
        s_player_list_count = 0;
        s_player_lists_setup = (void *)g_CurrentSetup.ailists;
        for (int i = 0; g_CurrentSetup.ailists[i].ailist && s_player_list_count < COOP_PLAYER_LISTS; i++) {
            AIRecord *list = g_CurrentSetup.ailists[i].ailist;
            if (!gevrFootstepsPlayerList((const u8 *)list)) continue;
            memset(&s_player_lists[s_player_list_count], 0, sizeof(s_player_lists[0]));
            s_player_lists[s_player_list_count].list = list;
            s_player_lists[s_player_list_count].chr.ailist = list;
            s_player_list_count++;
        }
        COOP_LOG("this player's own cheat lists: %d", s_player_list_count);
    }
    gevrFootstepsRunningLocal(1);
    for (int i = 0; i < s_player_list_count; i++) {
        ChrRecord *chr = &s_player_lists[i].chr;
        if (chr->ailist != s_player_lists[i].list) continue;   /* ended */
        ai((PropDefHeaderRecord *)chr, PROP_TYPE_CHR);
    }
    gevrFootstepsRunningLocal(0);
}

static void coopSendScriptSnapshot(int slot)
{
    for (int i = 0; i < s_script_count; i++) {
        u8 raw[24];
        struct netbuf b = { .data = raw, .size = sizeof(raw) };
        coopWriteScript(&b, s_script_history[i].list, s_script_history[i].offset);
        netCoopSendTo(slot, b.data, b.wp);
    }
}

/* ---- Mission countdown, gas and the scripted blasts (#216) ---- */

extern s32 clock_drawn_flag, clock_enable;
extern f32 clock_time;
extern s32 g_SurroundBondWithExplosionsFlag, g_SurroundBondWithExplosionsTicks;
extern f32 toxic_gas_sound_timer, gasTimeToFullOpacity;
extern s32 activate_gas_sound_timer;
extern u32 gasDoesDamageFlag;
extern coord3d gasLeakSource;
/* The mission's show/hide, plastique and cinema bits. Pause/watch/damage
 * visibility belongs to this headset and must survive the host's updates. */
#define COOP_CLOCK_HIDE_MASK (1 | 2 | 16)
#define COOP_CLOCK_MAX_TICKS (65535 * 60)
static u64 s_clock_check_us, s_clock_sent_us;
static f32 s_clock_time_sent;
static u8 s_clock_hide_sent, s_clock_running_sent, s_clock_blasts_sent;

static void coopClockReset(void)
{
    s_clock_check_us = s_clock_sent_us = 0;
    s_clock_time_sent = 0.0f;
    s_clock_hide_sent = s_clock_running_sent = s_clock_blasts_sent = 0;
}

static void coopHostClock(u64 now)
{
    u8 hide = clock_drawn_flag & COOP_CLOCK_HIDE_MASK;
    u8 running = clock_enable != 0, blasts = g_SurroundBondWithExplosionsFlag != 0;
    s32 delay = blasts && g_SurroundBondWithExplosionsTicks > g_GlobalTimer ?
        g_SurroundBondWithExplosionsTicks - g_GlobalTimer : 0;
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    if (now - s_clock_check_us < COOP_MISSION_CHECK_US) return;
    s_clock_check_us = now;
    if (s_clock_sent_us && hide == s_clock_hide_sent && running == s_clock_running_sent &&
        blasts == s_clock_blasts_sent && clock_time == s_clock_time_sent && !blasts &&
        !activate_gas_sound_timer && toxic_gas_sound_timer <= 0.0f &&
        now - s_clock_sent_us < COOP_MISSION_REFRESH_US) return;
    coopHeader(&buf, NET_MSG_COOP_CLOCK);
    netbufWriteU8(&buf, netGetActiveMatchConfig()->stage);
    netbufWriteU32(&buf, netGetWorldEpoch());
    netbufWriteF32(&buf, clock_time);
    netbufWriteU8(&buf, hide);
    netbufWriteU8(&buf, running);
    netbufWriteU8(&buf, blasts);
    netbufWriteS32(&buf, delay);
    netbufWriteF32(&buf, toxic_gas_sound_timer);
    netbufWriteF32(&buf, gasTimeToFullOpacity);
    netbufWriteCoord(&buf, &gasLeakSource);
    netbufWriteU8(&buf, activate_gas_sound_timer != 0);
    netbufWriteU8(&buf, gasDoesDamageFlag != 0);
    netCoopBroadcast(buf.data, buf.wp, true);
    s_clock_time_sent = clock_time;
    s_clock_hide_sent = hide;
    s_clock_running_sent = running;
    s_clock_blasts_sent = blasts;
    s_clock_sent_us = now;
}

static void coopReceiveClock(struct netbuf *b)
{
    u8 stage = netbufReadU8(b);
    u32 epoch = netbufReadU32(b);
    f32 time = netbufReadF32(b);
    u8 hide = netbufReadU8(b), running = netbufReadU8(b), blasts = netbufReadU8(b);
    s32 delay = netbufReadS32(b);
    f32 gas = netbufReadF32(b), gasfull = netbufReadF32(b);
    coord3d source;
    netbufReadCoord(b, &source);
    u8 gasactive = netbufReadU8(b), gasdamage = netbufReadU8(b);
    if (b->error || netbufReadLeft(b) || stage != netGetActiveMatchConfig()->stage ||
        epoch != netGetWorldEpoch() || !isfinite(time) || fabsf(time) > COOP_CLOCK_MAX_TICKS ||
        (hide & ~COOP_CLOCK_HIDE_MASK) || running > 1 || blasts > 1 || delay < 0 || delay > COOP_CLOCK_MAX_TICKS ||
        !isfinite(gas) || !isfinite(gasfull) || gas < 0.0f || gasfull < 0.0f || gasfull > COOP_CLOCK_MAX_TICKS ||
        gas > gasfull || (gasactive && gasfull <= 0.0f) || gasactive > 1 || gasdamage > 1 ||
        !isfinite(source.x) || !isfinite(source.y) || !isfinite(source.z)) return;
    clock_time = time;
    clock_enable = running;
    clock_drawn_flag = (clock_drawn_flag & ~COOP_CLOCK_HIDE_MASK) | hide;
    /* Clients retain the sequence for a host change, but only the host
     * creates its explosions (bondviewPlayerTickExplode). */
    g_SurroundBondWithExplosionsFlag = blasts;
    g_SurroundBondWithExplosionsTicks = g_GlobalTimer + delay;
    toxic_gas_sound_timer = gas;
    gasTimeToFullOpacity = gasfull;
    gasLeakSource = source;
    activate_gas_sound_timer = gasactive;
    gasDoesDamageFlag = gasdamage;
}

/*
 * Mission gadgets the whole party can carry (issues #128/#129). Guns stay
 * per headset. Keys and mission items are shared by their setup object
 * (gevrCoopItemTaken).
 */
int gevrCoopSharedGadget(s32 item)
{
    switch (item) {
        case ITEM_BOMBCASE:
        case ITEM_PLASTIQUE:
        case ITEM_FLAREPISTOL:
        case ITEM_PITONGUN:
        case ITEM_BUNGEE:
        case ITEM_DOORDECODER:
        case ITEM_BOMBDEFUSER:
        case ITEM_CAMERA:
        case ITEM_LOCKEXPLODER:
        case ITEM_DOOREXPLODER:
        case ITEM_BRIEFCASE:
        case ITEM_WEAPONCASE:
        case ITEM_SAFECRACKERCASE:
        case ITEM_KEYANALYSERCASE:
        case ITEM_BUG:
        case ITEM_MICROCAMERA:
        case ITEM_BUGDETECTOR:
        case ITEM_EXPLOSIVEFLOPPY:
        case ITEM_POLARIZEDGLASSES:
        case ITEM_DARKGLASSES:
        case ITEM_CREDITCARD:
        case ITEM_GASKEYRING:
        case ITEM_DATATHIEF:
        case ITEM_WATCHIDENTIFIER:
        case ITEM_WATCHCOMMUNICATOR:
        case ITEM_WATCHGEIGERCOUNTER:
        case ITEM_WATCHMAGNETREPEL:
        case ITEM_WATCHMAGNETATTRACT:
        case ITEM_DATTAPE:
            return TRUE;
        default:
            return FALSE;
    }
}

/* The nearest living teammate, for a background list that has no guard slot. */
s32 gevrCoopNearestPlayer(const coord3d *pos)
{
    s32 best = netGetLocalSlot();
    f32 bestd = 3.4e38f;

    if (best < 0) best = 0;
    if (!pos) return best;
    for (int i = 0; i < 4; i++) {
        coord3d *p;
        f32 dx, dy, dz, d;
        if (!coopPlayerTargetable(i) || !g_playerPointers[i]->prop) continue;
        p = &g_playerPointers[i]->prop->pos;
        dx = p->x - pos->x;
        dy = p->y - pos->y;
        dz = p->z - pos->z;
        d = dx * dx + dy * dy * 4.0f + dz * dz;
        if (d < bestd) {
            bestd = d;
            best = i;
        }
    }
    return best;
}

/*
 * A background list's test of "Bond" asks the whole party (#356, #357).
 * A background list has no guard and no position, so its "Bond" was
 * whoever happened to be the current player when the lists ran: Egypt's
 * floor pattern counted one player's steps and ignored the others. Each
 * test now tries the list's own player first, then every other player who
 * can be targeted. "Bond is in this room / near this pad / holding this /
 * below this height" passes when anyone is, and that player stays the
 * list's Bond for the rest of the run: its later tests ask only that player
 * (Cradle: "in the shaft room" then "below this height" is one player, not
 * one in the room and another fallen elsewhere). chrlvAllChrTick puts the
 * current player back after the run. "Bond is far from this pad" passes only when
 * everyone is: the lists use it to wait until nobody can see a spawn or
 * hear a sound. Guard lists keep their target (gevrCoopGuardTarget).
 */
static int s_party_prev = -1;   /* the player the test started with */
static int s_party_all;
static int s_party_pinned;      /* this run's Bond is settled: later tests ask only them */

static int coopBackgroundList(const ChrRecord *self)
{
    return gevrCoopHostGuards() && self && g_ActiveChrs && self >= g_ActiveChrs &&
           self < g_ActiveChrs + g_ActiveChrsCount;
}

/* chrai.c ai(): a list's run starts */
void gevrCoopPartyRunStart(void)
{
    s_party_pinned = FALSE;
}

int gevrCoopPartyTestBegin(const ChrRecord *self, int all)
{
    s_party_prev = -1;
    /* A story character's lists wait for Bond too (Control's Natalya, #428): the
     * closest player can be behind a wall while a teammate is in sight, so the
     * whole party is asked, as for a background list. Enemy guards keep their
     * selected target. */
    extern s32 gevrStoryCharacter(const ChrRecord *chr);
    extern s32 gevrToyThinks(void);
    if (gevrToyThinks()) return 1;   /* a Diorama's copy (gevr_toys.c): his "Bond" is the one he fights */
    if (s_party_pinned || !self || !gevrCoopHostGuards()) return 1;
    if (!coopBackgroundList(self) && !gevrStoryCharacter(self)) return 1;
    s_party_prev = get_cur_playernum();
    s_party_all = all;
    return 1 + 4;
}

int gevrCoopPartyTestTry(int k)
{
    if (k == 0) return 1;   /* the list's own player, as solo */
    k--;
    /* the tests read the player's tile (its room); a player not yet on one is skipped */
    if (s_party_prev < 0 || k == s_party_prev || !coopPlayerTargetable(k) || !g_playerPointers[k]->prop->stan) return 0;
    set_cur_player(k);
    return 1;
}

/* After one try: whether the test is settled (stop trying). */
int gevrCoopPartyTestSettled(int passed)
{
    if (s_party_prev < 0) return 1;
    return s_party_all ? !passed : passed;
}

void gevrCoopPartyTestEnd(int passed)
{
    if (s_party_prev < 0) return;
    if (s_party_all || !passed) set_cur_player(s_party_prev);
    else s_party_pinned = TRUE;   /* whoever passed is Bond for the rest of the run */
    s_party_prev = -1;
}

/*
 * A locked door a host list opens (#379, Facility: Dr. Doak's decoder on door 102,
 * lock 0x08). Solo, Bond walks through before it shuts itself (900 frames) and
 * stays locked; a teammate arriving later found it shut and locked, with nothing
 * that could open it. The list's door still opens when the script says; it stays
 * open while any standing player is still on the side its opener stood (the gadget's
 * user, else the list's Bond), and then shuts itself as solo, still locked. Every
 * machine holds it (NET_OBJECT_DOOR_HOLD), since each runs its own door's timer.
 */
#define COOP_HELD_DOORS 8
#define COOP_HELD_DOOR_REACH 400.0f   /* 4 m: the list's player is at the door */
typedef struct { DoorRecord *door; s8 side; } CoopHeldDoor;
static CoopHeldDoor s_held_door[COOP_HELD_DOORS];
extern s32 posIsInFrontOfDoor(PropRecord *prop, DoorRecord *door);   /* propobj.c (the game's bool is s32) */

/* no standing player is on the side the door was opened from */
static int coopPartyPastDoor(DoorRecord *door, int side)
{
    for (int i = 0; i < 4; i++)
        if (coopPlayerTargetable(i) && (posIsInFrontOfDoor(g_playerPointers[i]->prop, door) ? 1 : 0) == side) return 0;
    return 1;
}

static int coopListGadgetUser(const void *list, const ObjectRecord *obj);   /* below */

/* chrai.c AI_DoorOpen, the host: a list opened this door, for the run's player */
void gevrCoopHoldScriptDoor(AIRecord *list, DoorRecord *door)
{
    /* the gadget's user: Facility's list opens the door 180 ticks after it takes the
     * decoder's use, so not only in that tick; else the list's Bond, if at the door */
    s32 opener = coopListGadgetUser(list, (ObjectRecord *)door);
    s32 used = opener >= 0;
    s32 side, free = -1;

    if (!used) opener = get_cur_playernum();
    if (!gevrCoopHostGuards() || !door || !door->prop || !door->keyflags || (door->flags & PROPFLAG_DOOR_KEEPOPEN) ||
        !coopPlayerTargetable(opener)) return;
    if (!used)
    {   /* opened for a player at it (a press, a room), not for guards across the level */
        f32 dx = g_playerPointers[opener]->prop->pos.x - door->prop->pos.x;
        f32 dz = g_playerPointers[opener]->prop->pos.z - door->prop->pos.z;
        if (dx * dx + dz * dz > COOP_HELD_DOOR_REACH * COOP_HELD_DOOR_REACH) return;
    }
    side = posIsInFrontOfDoor(g_playerPointers[opener]->prop, door) ? 1 : 0;
    if (coopPartyPastDoor(door, side)) return;
    for (int i = 0; i < COOP_HELD_DOORS; i++) {
        if (s_held_door[i].door == door) return;
        if (!s_held_door[i].door && free < 0) free = i;
    }
    if (free < 0) return;   /* full: shuts itself as solo */
    s_held_door[free].door = door;
    s_held_door[free].side = (s8)side;
    door->flags |= PROPFLAG_DOOR_KEEPOPEN;
    netSendHostDoorHold((ObjectRecord *)door, 1);
    COOP_LOG("locked door %p opened by a list for player %d: held open until the party is through", (void *)door, opener);
}

static void coopHeldDoorTick(void)
{
    for (int i = 0; i < COOP_HELD_DOORS; i++) {
        DoorRecord *door = s_held_door[i].door;
        if (!door || !coopPartyPastDoor(door, s_held_door[i].side)) continue;
        door->flags &= ~PROPFLAG_DOOR_KEEPOPEN;   /* its own timer shuts it now, still locked */
        netSendHostDoorHold((ObjectRecord *)door, 0);
        COOP_LOG("locked door %p: the party is through, it shuts", (void *)door);
        s_held_door[i].door = NULL;
    }
}

static void coopHeldDoorReset(void)
{
    memset(s_held_door, 0, sizeof(s_held_door));
}

/* A door a list shuts behind "Bond" (#246). Solo, the script tests Bond's
 * room and then closes and locks the door he came through (Control's door
 * after Natalya opens it). A co-op list's Bond is whoever got there first,
 * so the lock shut the rest of the party out. The door still closes when
 * the script says; its lock waits until every standing player is in that
 * room. A teammate who never comes (down, gone quiet) leaves it unlocked
 * rather than stopping the list, whose later steps open other doors. */
#define COOP_BEHIND_LOCKS 8
typedef struct { ObjectRecord *door; s16 room; u8 bits; } CoopBehindLock;
static CoopBehindLock s_behind[COOP_BEHIND_LOCKS];
static AIRecord *s_bond_room_list;
static int s_bond_room = -1;

void gevrCoopBondRoomPassed(AIRecord *list, int room)
{
    s_bond_room_list = list;
    s_bond_room = room;
}

static int coopPartyInRoom(int room)
{
    for (int i = 0; i < 4; i++) {
        if (!coopPlayerTargetable(i)) continue;
        if (!g_playerPointers[i]->prop->stan || g_playerPointers[i]->prop->stan->room != room) return 0;
    }
    return 1;
}

int gevrCoopDeferBehindLock(AIRecord *list, ObjectRecord *door, u8 bits)
{
    if (!gevrCoopHostGuards() || !list || list != s_bond_room_list || s_bond_room < 0 || !door ||
        coopPartyInRoom(s_bond_room)) return 0;
    for (int i = 0; i < COOP_BEHIND_LOCKS; i++) {
        if (s_behind[i].door && s_behind[i].door != door) continue;
        s_behind[i].door = door;
        s_behind[i].room = (s16)s_bond_room;
        s_behind[i].bits |= bits;
        COOP_LOG("door %p shut behind the first player: locks once the party is in room %d", (void *)door, s_bond_room);
        return 1;
    }
    return 0;   /* full: lock as solo */
}

static void coopBehindLockTick(void)
{
    for (int i = 0; i < COOP_BEHIND_LOCKS; i++) {
        CoopBehindLock *b = &s_behind[i];
        DoorRecord *door = (DoorRecord *)b->door;
        if (!door || !coopPartyInRoom(b->room)) continue;
        /* a teammate may have opened it on the way through: shut it as the script did */
        extern void doorActivate(DoorRecord *door, DOORSTATE State);   /* propobj.c */
        if (door->openPosition > 0 || door->openstate != DOORSTATE_STATIONARY) doorActivate(door, DOORSTATE_CLOSING);
        door->keyflags |= b->bits;
        netSendHostDoorLock(b->door);
        COOP_LOG("door %p locked: the party is in room %d", (void *)b->door, b->room);
        memset(b, 0, sizeof(*b));
    }
}

static void coopBehindLockReset(void)
{
    memset(s_behind, 0, sizeof(s_behind));
    s_bond_room_list = NULL;
    s_bond_room = -1;
}

static void coopGrantLocal(s32 item)
{
    s32 prev;
    s32 i;

    /* Slots are not always packed at the front: a leaver can leave a hole,
     * and getPlayerCount() would then stop before a later occupied slot. */
    if (item <= ITEM_UNARMED || item >= ITEM_IDS_MAX) return;
    prev = get_cur_playernum();
    for (i = 0; i < 4; i++) {
        if (!g_playerPointers[i] || !netSlotOccupied(i) || netSlotIsSpectator(i)) continue;
        set_cur_player(i);
        bondinvAddInvItem(item);
    }
    set_cur_player(prev);
}

/*
 * Keys and mission items are the party's (#446; owner, 2026-12-27): when anyone takes one,
 * every player has it. A key each for Bunker II's safe, the one lock that takes two, left it
 * locked for both, and a player who left took theirs along. A pickup already names its setup
 * object to every machine (NET_OBJECT_PICKUP), so each gives it to its own players; who comes
 * into the mission later has them from coopItemsTick (a new life starts with an empty
 * inventory) and, on a machine that joins, from the roster (NET_COOP_GUN_TAKEN with ITEM).
 * No mission asks for one of these to be given up again. Guns stay with whoever took them.
 */
#define COOP_ITEMS 96
#define COOP_ITEMS_CHECK_TICKS 30
extern void gevrItemOfTheParty(PropRecord *prop, s32 showstring);   /* propobj.c */
static s16 s_items[COOP_ITEMS];   /* their setup indexes, in the order taken */
static s32 s_item_count;
static s32 s_items_checked;

static void coopItemsReset(void)
{
    s_item_count = 0;
    s_items_checked = 0;
}

static int coopItemTaken(s32 index)
{
    for (int i = 0; i < s_item_count; i++)
        if (s_items[i] == index) return 1;
    return 0;
}

/* this machine's own players; the others' machines see to theirs */
static void coopItemGive(ObjectRecord *obj, s32 say)
{
    s32 prev = get_cur_playernum();

    if (!obj || !obj->prop) return;
    for (int i = 0; i < 4; i++) {
        if (!g_playerPointers[i] || !netSlotIsLocalHuman(i) || netSlotIsSpectator(i)) continue;
        set_cur_player(i);
        gevrItemOfTheParty(obj->prop, say);
    }
    set_cur_player(prev);
}

static void coopItemShare(ObjectRecord *obj, s32 say)
{
    s32 index;

    if (!netCoopActive() || !obj || !obj->prop || (obj->type != PROPDEF_KEY && obj->type != PROPDEF_PROP)) return;
    index = netSetupObjectIndex(obj);
    if (index < 0 || coopItemTaken(index)) return;
    if (s_item_count >= COOP_ITEMS) {
        sysLogPrintf(LOG_ERROR, "coop: more than %d keys and items taken", COOP_ITEMS);
        return;
    }
    s_items[s_item_count++] = (s16)index;
    COOP_LOG("setup object %d (type %d) was taken: every player has it", index, obj->type);
    coopItemGive(obj, say);
}

void gevrCoopItemTaken(ObjectRecord *obj, int tickop)
{
    if (tickop == TICKOP_GIVETOPLAYER) coopItemShare(obj, TRUE);
}

/* every machine, twice a second: a player back from a new life, or in from watching, has them too */
static void coopItemsTick(void)
{
    if (s_items_checked && (u32)(g_GlobalTimer - s_items_checked) < COOP_ITEMS_CHECK_TICKS) return;
    s_items_checked = g_GlobalTimer;
    for (int i = 0; i < s_item_count; i++) coopItemGive(setupGetPtrToCommandByIndex(s_items[i]), FALSE);
}

/* the host, in a player's roster, before the guards it removes (one may carry a taken key there) */
static void coopItemsSendRoster(int to)
{
    for (int i = 0; i < s_item_count; i++) {
        const ObjectRecord *obj = setupGetPtrToCommandByIndex(s_items[i]);
        CoopGun g;

        if (!obj) continue;
        memset(&g, 0, sizeof(g));
        g.kind = COOP_GUN_ITEM;
        g.slot = s_items[i];
        g.hand = obj->type;
        coopSendGunTo(to, netGetLocalSlot(), NET_COOP_GUN_TAKEN, &g, NULL);
    }
}

/* a player who joined late: this was taken before. Out of the world, and theirs too, without a line for each */
static void coopItemTakenBefore(s32 index, u8 type)
{
    ObjectRecord *obj = setupGetPtrToCommandByIndex(index);

    if (!obj || obj->type != type || !obj->prop || coopItemTaken(index)) return;
    /* on a guard here, or still in the crate that held it: breaking that must not drop a second one */
    if (obj->prop->parent && (obj->prop->parent->type == PROP_TYPE_CHR || obj->prop->parent->type == PROP_TYPE_OBJ)) {
        objDetach(obj->prop);   /* first: the other clears the links a crate's other things hang on */
        propExecuteTickOperation(obj->prop, TICKOP_DISABLE);
    } else if (obj->prop->flags & PROPFLAG_ENABLED) {
        propExecuteTickOperation(obj->prop, TICKOP_DISABLE);
    }
    coopItemShare(obj, FALSE);
}

static void coopBroadcastGrant(s32 item)
{
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };

    coopHeader(&buf, NET_MSG_COOP_GRANT);
    netbufWriteS32(&buf, item);
    netCoopBroadcast(buf.data, buf.wp, true);
}

void gevrCoopGrantItem(s32 item)
{
    if (!netCoopActive() || !gevrCoopSharedGadget(item)) return;
    coopGrantLocal(item);
    if (netIsHost()) coopBroadcastGrant(item);
    else coopSendEvent(NET_COOP_EVENT_GRANT, item, 0, 1);
}

static s32 coopTagOf(ObjectRecord *obj)
{
    TagObjectRecord *tag = (TagObjectRecord *)ptr_last_tag_entry_type16;

    while (tag) {
        if (tag->TaggedObject == obj) return tag->ID;
        tag = tag->NextTag;
    }
    return -1;
}

/*
 * Who used a gadget on what (the host, #241). Frigate's bomb lists ask "did
 * Bond use a gadget on the bomb?" and at once "is Bond holding the defuser?";
 * a no to the second destroys the bomb. A background list runs as the
 * nearest player (chrlvAllChrTick), who need not be the one who used it, so
 * the second question goes to the user's hands.
 */
#define COOP_GADGET_USES 8
static s32 s_gadget_tag[COOP_GADGET_USES];
static s8 s_gadget_by[COOP_GADGET_USES];    /* the user's slot + 1, 0 free */
static u8 s_gadget_next;
static s8 s_gadget_user = -1;               /* the use a list just took */
static const void *s_gadget_list;
static s32 s_gadget_tick;
static s8 s_gadget_took_by = -1;            /* the last use a list took: by whom, on what, when */
static const void *s_gadget_took_list;
static const ObjectRecord *s_gadget_took_obj;
static s32 s_gadget_took_at;

static void coopRememberGadgetUser(s32 tag, int slot)
{
    int at = s_gadget_next;

    for (int i = 0; i < COOP_GADGET_USES; i++)
        if (s_gadget_by[i] && s_gadget_tag[i] == tag) at = i;
    if (at == s_gadget_next) s_gadget_next = (u8)((s_gadget_next + 1) % COOP_GADGET_USES);
    s_gadget_tag[at] = tag;
    s_gadget_by[at] = (s8)(slot + 1);
}

static void coopGadgetReset(void)
{
    memset(s_gadget_by, 0, sizeof(s_gadget_by));
    s_gadget_next = 0;
    s_gadget_user = -1;
    s_gadget_list = NULL;
    s_gadget_took_by = -1;
    s_gadget_took_list = NULL;
    s_gadget_took_obj = NULL;
}

void gevrCoopReportGadgetUse(ObjectRecord *obj)
{
    s32 tag;
    s32 me = get_cur_playernum();

    if (!obj || !netCoopActive() || !netSlotIsLocalHuman(me)) return;
    tag = coopTagOf(obj);
    if (tag < 0) return;
    COOP_LOG("player %d uses a gadget on tagged object %d%s", me, tag, netIsHost() ? "" : ": the host is told");
    if (netIsHost()) coopRememberGadgetUser(tag, me);
    else if (gevrCoopPuppets()) coopSendEventFor(me, NET_COOP_EVENT_GADGET, tag, 0, 1);
}

static void coopApplyGadgetUse(int slot, s32 tag)
{
    ObjectRecord *obj = objFindByTagId(tag);

    if (!obj) return;
    COOP_LOG("player %d used a gadget on tagged object %d", slot, tag);
    obj->state |= PROPSTATE_ACTIVATED;
    coopRememberGadgetUser(tag, slot);
}

/* chrai.c, AI_IFBondUsedGadgetOnObject: this list took the use of obj */
void gevrCoopGadgetTaken(ObjectRecord *obj, const void *list)
{
    s32 tag;

    s_gadget_user = -1;
    if (!obj || !netCoopActive() || !netIsHost()) return;
    tag = coopTagOf(obj);
    for (int i = 0; i < COOP_GADGET_USES; i++) {
        if (!s_gadget_by[i] || s_gadget_tag[i] != tag) continue;
        s_gadget_user = (s8)(s_gadget_by[i] - 1);
        s_gadget_by[i] = 0;
        break;
    }
    s_gadget_list = list;
    s_gadget_tick = g_GlobalTimer;
    if (s_gadget_user >= 0) {
        s_gadget_took_list = list;
        s_gadget_took_obj = obj;
        s_gadget_took_by = s_gadget_user;
        s_gadget_took_at = g_GlobalTimer;
    }
}

/* net_coop.c gevrCoopHoldScriptDoor: who used a gadget on obj for this list, -1 none;
 * what a list does after the use (a door it opens, seconds on) is that player's, once */
#define COOP_GADGET_FOLLOWUP_TICKS (30 * 60)
static int coopListGadgetUser(const void *list, const ObjectRecord *obj)
{
    int by = s_gadget_took_by;
    if (by < 0 || list != s_gadget_took_list || obj != s_gadget_took_obj ||
        g_GlobalTimer - s_gadget_took_at > COOP_GADGET_FOLLOWUP_TICKS || !g_playerPointers[by]) return -1;
    s_gadget_took_by = -1;
    return by;
}

/* chrai.c, AI_IFBondHasItemEquipped: whose hands, -1 the list's own player.
 * Only the list that took the use, and only in the same tick. */
int gevrCoopGadgetUser(const void *list)
{
    if (s_gadget_user < 0 || list != s_gadget_list || g_GlobalTimer != s_gadget_tick ||
        !netCoopActive() || !g_playerPointers[s_gadget_user]) return -1;
    return s_gadget_user;
}

/*
 * A teammate's press of a console or switch (#357). Scripts ask "was this
 * object activated?" (Aztec's launch mainframe and exhaust bay switch, Dam,
 * Facility, Caverns), and only the host runs them, so a client's press set
 * the flag on its own headset alone. The client reports the object's tag;
 * the host sets the flag and remembers who pressed it, and the list that
 * takes the press treats that player as Bond for the rest of its run.
 */
#define COOP_PRESSES 8
static s32 s_press_tag[COOP_PRESSES];
static s8 s_press_by[COOP_PRESSES];   /* the presser's slot + 1, 0 free */
static u8 s_press_next;

static void coopRememberPress(s32 tag, int slot)
{
    int at = s_press_next;

    for (int i = 0; i < COOP_PRESSES; i++)
        if (s_press_by[i] && s_press_tag[i] == tag) at = i;
    if (at == s_press_next) s_press_next = (u8)((s_press_next + 1) % COOP_PRESSES);
    s_press_tag[at] = tag;
    s_press_by[at] = (s8)(slot + 1);
}

static void coopPressReset(void)
{
    memset(s_press_by, 0, sizeof(s_press_by));
    s_press_next = 0;
}

/* chrprop.c: this headset's player pressed obj (propobjInteract ran) */
void gevrCoopReportActivate(ObjectRecord *obj)
{
    s32 tag;
    s32 me = get_cur_playernum();

    if (!obj || !netCoopActive() || !netSlotIsLocalHuman(me)) return;
    tag = coopTagOf(obj);
    if (tag < 0) return;   /* untagged: no script can ask about it */
    if (netIsHost()) coopRememberPress(tag, me);
    else if (gevrCoopPuppets()) coopSendEventFor(me, NET_COOP_EVENT_ACTIVATE, tag, 0, 1);
}

static void coopApplyActivate(int slot, s32 tag)
{
    ObjectRecord *obj = objFindByTagId(tag);

    if (!obj || !obj->prop) return;
    obj->runtime_bitflags |= RUNTIMEBITFLAG_ACTIVATED;
    coopRememberPress(tag, slot);
    COOP_LOG("slot %d pressed tagged object %d", slot, tag);
}

/* chrai.c, AI_IFObjectWasActivated took the press: a background list's
 * Bond becomes whoever pressed it (puts nothing back: chrlvAllChrTick does). */
void gevrCoopPressTaken(const ChrRecord *self, ObjectRecord *obj)
{
    s32 tag;

    if (!gevrCoopHostGuards()) return;
    tag = coopTagOf(obj);
    for (int i = 0; i < COOP_PRESSES; i++) {
        int by;
        if (!s_press_by[i] || s_press_tag[i] != tag) continue;
        by = s_press_by[i] - 1;
        s_press_by[i] = 0;   /* taken, by whichever list: never a later press's presser */
        /* the presser as gevrCoopPartyTestTry takes a player: still in, up, and
         * on a tile (the list's room tests read it); else the list keeps its Bond */
        if (coopBackgroundList(self) && coopPlayerTargetable(by) && g_playerPointers[by]->prop->stan) {
            set_cur_player(by);
            s_party_pinned = TRUE;
        }
        break;
    }
}

/*
 * Thrown mines, the bug, the camera, plastique and the bomb case. A mission
 * list can ask "has this landed?" (IFKeyDropped walks weapon props) or
 * "is it stuck to this object?" (IFItemIsAttachedToObject). Surface 2's
 * helicopter list does both, and the first settled remote mine that is not
 * on the helicopter fails that objective (#130).
 */
int gevrCoopThrownMissionItem(int item)
{
    switch (item) {
        case ITEM_REMOTEMINE:
        case ITEM_TIMEDMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_BOMBCASE:
        case ITEM_BUG:
        case ITEM_MICROCAMERA:
        case ITEM_PLASTIQUE:
            return 1;
        default:
            return 0;
    }
}

/* The host's copy of another player's mine must not settle on its own. */
int gevrCoopDeferRemoteMineSettle(struct WeaponObjRecord *wep)
{
    if (!wep || wep->type != PROPDEF_COLLECTABLE || !netCoopActive() || !netIsHost()) return 0;
    if (!gevrCoopThrownMissionItem(wep->weaponnum)) return 0;
    return !netSlotIsLocalHuman(RUNTIME_OWNER(wep->runtime_bitflags));
}

void gevrCoopReportMineSettled(struct WeaponObjRecord *wep, struct PropRecord *onto)
{
    s32 tag = -1;
    s32 me = get_cur_playernum();

    if (!wep || !gevrCoopPuppets() || !netSlotIsLocalHuman(me)) return;
    if (!gevrCoopThrownMissionItem(wep->weaponnum)) return;
    if (onto && (onto->type == PROP_TYPE_OBJ || onto->type == PROP_TYPE_DOOR || onto->type == PROP_TYPE_WEAPON) && onto->obj)
    {
        tag = coopTagOf(onto->obj);
    }
    coopSendEventFor(me, NET_COOP_EVENT_MINE, wep->weaponnum, tag, 2);
}

/* The host: the thrower's mine stuck to this tagged object, or landed (tag < 0). */
static void coopApplyMineSettled(s32 slot, s32 item, s32 tag)
{
    PropRecord *prop;
    WeaponObjRecord *wep = NULL;

    if (!gevrCoopThrownMissionItem(item) || slot < 0 || slot >= 4) return;
    for (prop = chrpropGetActiveTail(); prop; prop = prop->prev) {
        WeaponObjRecord *cand;

        if (prop->type != PROP_TYPE_WEAPON || !prop->weapon) continue;
        cand = prop->weapon;
        if (cand->weaponnum != item || RUNTIME_OWNER(cand->runtime_bitflags) != slot) continue;
        wep = cand;
        if (cand->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) break;
    }
    if (!wep || !wep->prop) return;
    if (tag >= 0) {
        ObjectRecord *obj = objFindByTagId(tag);

        if (obj && obj->prop && obj->prop != wep->prop) {
            chrpropDelist(wep->prop);
            chrpropReparent(wep->prop, obj->prop);
        }
    }
    if (wep->projectile) {
        projectileFree(wep->projectile);
        wep->projectile = NULL;
    }
    wep->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
}

static void coopReceiveGrant(struct netbuf *b)
{
    s32 item = netbufReadS32(b);

    if (b->error || netbufReadLeft(b) || !gevrCoopSharedGadget(item)) return;
    coopGrantLocal(item);
}

static void coopSendEventFor(int slot, u8 kind, s32 a, s32 b2, int nargs)
{
    u8 raw[24];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    if (!gevrCoopPuppets() || slot < 0 || slot >= 4) return;
    coopHeaderSlot(&buf, NET_MSG_COOP_EVENT, slot);
    netbufWriteU8(&buf, kind);
    if (nargs > 0) netbufWriteS32(&buf, a);
    if (nargs > 1) netbufWriteS32(&buf, b2);
    netCoopBroadcast(buf.data, buf.wp, true);
}

static void coopSendEvent(u8 kind, s32 a, s32 b2, int nargs)
{
    coopSendEventFor(netGetLocalSlot(), kind, a, b2, nargs);
}

/*
 * The mission's last scene (#379). Its list sets stop_time_flag on the host
 * (AI_TriggerFadeAndExitLevelOnButtonPress) and a press there fades the screen out
 * and ends the stage (bondview2.c); a teammate's machine runs no lists, so its press
 * did nothing and the scene could not be left. A teammate's press, while it follows
 * the host's scene, asks the host, which runs the fade-out on its own player as its
 * own press does; the stage's end then reaches everyone as the host's does.
 */
void gevrCoopOutroSkipPress(int following, unsigned short pressed)
{
    int me = get_cur_playernum();
    if (!following || !gevrCoopPuppets() || !netSlotIsLocalHuman(me) ||
        !(pressed & (CONT_A | B_BUTTON | Z_TRIG | START_BUTTON | CONT_R | CONT_L))) return;
    COOP_LOG("player %d presses to end the host's scene", me);
    coopSendEventFor(me, NET_COOP_EVENT_SKIP, 0, 0, 0);
}

/* the host: a teammate's press at the mission's last scene */
static void coopApplyOutroSkip(int slot)
{
    extern s32 stop_time_flag;               /* bondview.c */
    extern void bondviewOutroFadeOut(void);  /* bondview2.c */
    s32 prev = get_cur_playernum();
    s32 me = netGetLocalSlot();

    if (!stop_time_flag || me < 0 || me >= 4 || !g_playerPointers[me]) {
        COOP_LOG("player %d asks to end the scene: no scene ends on a press now", slot);
        return;
    }
    COOP_LOG("player %d ends the scene: the screen fades out", slot);
    set_cur_player(me);
    bondviewOutroFadeOut();
    set_cur_player(prev);
}

/* objective_status.c and gunfire.c, on a teammate's machine: any local human player's */
void gevrCoopReportRoom(int room) { int me = get_cur_playernum(); if (netSlotIsLocalHuman(me)) coopSendEventFor(me, NET_COOP_EVENT_ROOM, room, 0, 1); }
void gevrCoopReportDeposit(int item, int room) { int me = get_cur_playernum(); coopSendEventFor(netSlotIsLocalHuman(me) ? me : netGetLocalSlot(), NET_COOP_EVENT_DEPOSIT, item, room, 2); }
void gevrCoopReportPhoto(int tag) { int me = get_cur_playernum(); if (netSlotIsLocalHuman(me)) coopSendEventFor(me, NET_COOP_EVENT_PHOTO, tag, 0, 1); }
void gevrCoopReportAlarm(int on) { int me = get_cur_playernum(); if (netSlotIsLocalHuman(me)) coopSendEventFor(me, NET_COOP_EVENT_ALARM, on ? 1 : 0, 0, 1); }
void gevrCoopReportKeyCopy(void) { int me = get_cur_playernum(); if (netSlotIsLocalHuman(me)) coopSendEventFor(me, NET_COOP_EVENT_KEYCOPY, 0, 0, 0); }

/* netPoll, a teammate's headset: the objective items its player holds, when that changes */
void netCoopClientTick(void)
{
    s32 tags[NET_COOP_HELD_MAX];
    s32 n;
    u64 now = sysGetMicroseconds();
    u8 raw[16 + NET_COOP_HELD_MAX * 4];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };

    coopGunClientTick();
    gevrPlayerDropTick();


    if (!gevrCoopPuppets() || now - s_held_check_us < COOP_MISSION_CHECK_US * 2) return;
    s_held_check_us = now;
    for (int me = 0; me < 4; me++) {
        if (!netSlotIsLocalHuman(me)) continue;
        /* the host has this local player down or up wrongly (a lost event, a rejoin): say again */
        if (s_host_sees_me_down[me] >= 0 && s_host_sees_me_down[me] != (int)s_downed[me] && !netSlotIsSpectator(me) &&
            now - s_down_sent_us[me] > 1000000ull) {
            s_down_sent_us[me] = now;
            coopSendEventFor(me, NET_COOP_EVENT_DOWNED, s_downed[me] ? 1 : 0, 0, 1);
        }
        n = gevrCoopHeldObjectiveTags(tags, NET_COOP_HELD_MAX, me);
        if (n < 0) n = 0;
        if (n == s_sent_held_count[me] && !memcmp(tags, s_sent_held[me], (size_t)n * sizeof(s32)) &&
            now - s_held_sent_us[me] < COOP_MISSION_REFRESH_US * 2) continue;
        coopHeaderSlot(&buf, NET_MSG_COOP_EVENT, me);
        netbufWriteU8(&buf, NET_COOP_EVENT_HELD);
        netbufWriteU8(&buf, (u8)n);
        for (s32 i = 0; i < n; i++) netbufWriteS32(&buf, tags[i]);
        netCoopBroadcast(buf.data, buf.wp, true);
        memcpy(s_sent_held[me], tags, (size_t)n * sizeof(s32));
        s_sent_held_count[me] = (u8)n;
        s_held_sent_us[me] = now;
    }
}

/*
 * The tank (Runway, Streets): only its driver's headset moves it, so the
 * others saw it parked where it started. bondview2.c sends the driver's
 * TankRecord pose 20 times a second (unreliable) and once more, reliably,
 * when the driver gets out; the host keeps its copy and relays to the
 * others (net_core.c), and each headset poses its tank the same way.
 */
#define COOP_TANK_SEND_US 50000ull
static u64 s_tank_sent_us;

void netCoopSendTank(int driven, const float pos[3], float yaw, float turretyaw, float turretpitch, int firing)
{
    u8 raw[16 + NET_COOP_TANK_BYTES];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    u64 now = sysGetMicroseconds();
    int slot = get_cur_playernum();
    if (!netSlotIsLocalHuman(slot)) slot = netGetLocalSlot();

    if (!netCoopActive() || slot < 0 || netSlotIsSpectator(slot) || !pos) return;
    if (driven && now - s_tank_sent_us < COOP_TANK_SEND_US) return;
    s_tank_sent_us = now;
    coopHeaderSlot(&buf, NET_MSG_COOP_TANK, slot);
    netbufWriteU8(&buf, (u8)((driven ? NET_COOP_TANK_DRIVEN : 0) | (firing ? NET_COOP_TANK_FIRING : 0)));
    for (int i = 0; i < 3; i++) netbufWriteF32(&buf, pos[i]);
    netbufWriteF32(&buf, yaw);
    netbufWriteF32(&buf, turretyaw);
    netbufWriteF32(&buf, turretpitch);
    netCoopBroadcast(buf.data, buf.wp, !driven);
    if (!driven) COOP_LOG("tank tx: parked at %.0f,%.0f,%.0f yaw %.2f", pos[0], pos[1], pos[2], yaw);
}

static void coopReceiveTank(int slot, struct netbuf *b)
{
    u8 flags = netbufReadU8(b);
    float pos[3], yaw, turretyaw, turretpitch;

    for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
    yaw = netbufReadF32(b);
    turretyaw = netbufReadF32(b);
    turretpitch = netbufReadF32(b);
    if (b->error || netbufReadLeft(b) || slot < 0 || slot >= GEVR_MAX_PLAYERS || netSlotIsLocalHuman(slot)) return;
    for (int i = 0; i < 3; i++) if (!isfinite(pos[i]) || fabsf(pos[i]) > 1.0e6f) return;
    if (!isfinite(yaw) || !isfinite(turretyaw) || !isfinite(turretpitch) ||
        fabsf(yaw) > 100.0f || fabsf(turretyaw) > 100.0f || fabsf(turretpitch) > 100.0f) return;
    gevrCoopApplyTank(slot, (flags & NET_COOP_TANK_DRIVEN) != 0, pos, yaw, turretyaw, turretpitch,
                      (flags & NET_COOP_TANK_FIRING) != 0);
    if (!(flags & NET_COOP_TANK_DRIVEN)) COOP_LOG("tank rx: slot %d parked it at %.0f,%.0f,%.0f", slot, pos[0], pos[1], pos[2]);
}

/* The host: a teammate's event */
static void coopReceiveEvent(int slot, struct netbuf *b)
{
    u8 kind = netbufReadU8(b);
    struct player *pl = slot >= 0 && slot < 4 ? g_playerPointers[slot] : NULL;
    if (b->error || !pl || netSlotIsLocalHuman(slot)) return;
    switch (kind) {
        case NET_COOP_EVENT_ROOM: {
            s32 room = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) objectivestatusCheckRoomEntered(room);
            break;
        }
        case NET_COOP_EVENT_DEPOSIT: {
            s32 item = netbufReadS32(b), room = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b) && item > 0 && item < ITEM_IDS_MAX) objectivestatusCheckDeposit(item, room);
            break;
        }
        case NET_COOP_EVENT_PHOTO: {
            s32 tag = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) gevrCoopApplyPhoto(tag);
            break;
        }
        case NET_COOP_EVENT_ALARM: {
            /* a teammate's alarm switch: the host's alarm, sent to all with the mission */
            s32 on = netbufReadS32(b);
            if (b->error || netbufReadLeft(b)) break;
            if (on && !alarmIsActive()) alarmActivate();
            else if (!on && alarmIsActive()) alarmDeactivate();
            s_mission_check_us = 0;
            break;
        }
        case NET_COOP_EVENT_KEYCOPY:
            if (!netbufReadLeft(b)) pl->copiedgoldeneye = TRUE;
            break;
        case NET_COOP_EVENT_DOWNED: {
            s32 down = netbufReadS32(b);
            if (b->error || netbufReadLeft(b) || (down != 0 && down != 1) || s_downed[slot] == (down != 0)) break;
            if (down && netSlotIsSpectator(slot)) break;   /* it watches now: out of the fight (netCoopReviveTick) */
            s_downed[slot] = down != 0;
            s_mission_check_us = 0;   /* to the others at once */
            coopAnnounceDowned(slot, down != 0);
            break;
        }
        case NET_COOP_EVENT_HELD: {
            u8 n = netbufReadU8(b);
            s32 tags[NET_COOP_HELD_MAX];
            if (b->error || n > NET_COOP_HELD_MAX || netbufReadLeft(b) != n * 4u) break;
            for (int i = 0; i < n; i++) tags[i] = netbufReadS32(b);
            if (b->error) break;
            memcpy(s_held[slot], tags, n * sizeof(s32));
            s_held_count[slot] = n;
            break;
        }
        case NET_COOP_EVENT_GRANT: {
            s32 item = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) gevrCoopGrantItem(item);
            break;
        }
        case NET_COOP_EVENT_GADGET: {
            s32 tag = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) coopApplyGadgetUse(slot, tag);
            break;
        }
        case NET_COOP_EVENT_ACTIVATE: {
            s32 tag = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) coopApplyActivate(slot, tag);
            break;
        }
        case NET_COOP_EVENT_MINE: {
            s32 item = netbufReadS32(b);
            s32 tag = netbufReadS32(b);
            if (!b->error && !netbufReadLeft(b)) coopApplyMineSettled(slot, item, tag);
            break;
        }
        case NET_COOP_EVENT_SKIP:
            if (!b->error && !netbufReadLeft(b)) coopApplyOutroSkip(slot);
            break;
        default:
            break;
    }
    COOP_LOG("event rx: slot %d kind %d", slot, kind);
}

/* ---- Revive (#94): down, not dead, until a teammate stands beside you ---- */

#define COOP_REVIVE_RANGE 160.0f            /* a teammate this close (and on the same floor) */
#define COOP_REVIVE_US 3000000ull           /* for three seconds */
#define COOP_DOWNED_HEALTH 0.001f           /* alive: nothing that reads health or bonddead takes it for dead */
#define COOP_REVIVED_HEALTH 0.5f

static u32 s_down_told[4];                  /* per local player down: times told again so */
static u64 s_revive_since_us[4];            /* per local player down: a teammate beside it since */
static bool s_left_down[4];                 /* went to watch in a wave, down or up: back only at its end */
static bool s_fighting[4];                  /* last tick: a player in the run, not watching */
static bool s_reviving_shown[4][4];         /* [local_slot][downed_slot]: said so */
static bool s_all_down_ended;               /* the host: the mission failed for it */
static bool s_wave_fought;                  /* the host: a player has fought in this wave */

static void coopReviveReset(void)
{
    memset(s_downed, 0, sizeof(s_downed));
    memset(s_left_down, 0, sizeof(s_left_down));
    memset(s_fighting, 0, sizeof(s_fighting));
    memset(s_reviving_shown, 0, sizeof(s_reviving_shown));
    for (int i = 0; i < 4; i++) {
        s_host_sees_me_down[i] = -1;
        s_down_sent_us[i] = 0;
        s_revive_since_us[i] = 0;
    }
    s_all_down_ended = false;
    s_wave_fought = false;
}

s32 gevrCoopDowned(s32 player)
{
    return player >= 0 && player < 4 && s_downed[player] && netCoopActive();
}

/* went to watch while down, this wave (netCoopReviveTick): its READY waits for the wave's end */
int netCoopLeftDown(int slot)
{
    return slot >= 0 && slot < 4 && s_left_down[slot] && netCoopActive();
}

int gevrCoopLocalDowned(void)
{
    int cur = get_cur_playernum();
    return netSlotIsLocalHuman(cur) && gevrCoopDowned(cur);
}

static void coopShowSlot(int me, int top, const char *text)
{
    s32 prev = get_cur_playernum();
    if (me < 0 || me >= 4 || !g_playerPointers[me]) return;
    set_cur_player(me);
    if (top) gevrHudTopShowFor(text, me);
    else hudmsgBottomShow((char *)text);
    set_cur_player(prev);
}

static void coopShowLocal(int top, const char *text)
{
    for (int i = 0; i < 4; i++) {
        if (!netSlotIsLocalHuman(i) || !g_playerPointers[i]) continue;
        if (top) { hudmsgTopShow((char *)text); break; }   /* once, over every view */
        coopShowSlot(i, 0, text);
    }
}

/* #393: a player leaving the match, said on this machine's screens (net_core.c netAnnounceSlotLeft) */
void netShowLocalNotice(const char *text)
{
    coopShowLocal(0, text);
}

static void coopAnnounceDowned(int slot, bool down)
{
    if (!down && netIsHost()) gevrHordeRevived();
    char msg[64];
    const char *name = netGetSlotName(slot);
    snprintf(msg, sizeof(msg), down ? "%s IS DOWN" : "%s IS BACK UP", name && name[0] ? name : "A TEAMMATE");
    coopShowLocal(0, msg);
    COOP_LOG("slot %d %s", slot, down ? "down" : "up");
}

/* A local player on this machine is down or up: the host's mission packet tells the others */
static void coopSetLocalDownedFor(int me, bool down)
{
    if (me < 0 || me >= 4 || s_downed[me] == down) return;
    s_downed[me] = down;
    s_down_told[me] = 0;
    s_revive_since_us[me] = 0;
    if (netIsHost()) s_mission_check_us = 0;
    else {
        coopSendEventFor(me, NET_COOP_EVENT_DOWNED, down ? 1 : 0, 0, 1);
        s_down_sent_us[me] = sysGetMicroseconds();
    }
    COOP_LOG("local slot %d is %s", me, down ? "down" : "up");
}

void netCoopSlotLeft(int slot)
{
    if (slot < 0 || slot >= 4) return;
    s_downed[slot] = false;
    s_left_down[slot] = false;
    s_fighting[slot] = false;
    s_held_count[slot] = 0;
    s_host_sees_me_down[slot] = -1;
    s_revive_since_us[slot] = 0;
    s_mission_check_us = 0;
}

#define COOP_DOWN_TEXT "YOU ARE DOWN\nA TEAMMATE BESIDE YOU REVIVES YOU"

static bool coopTeammateUp(int i)
{
    struct player *pl = i >= 0 && i < 4 ? g_playerPointers[i] : NULL;
    return pl && pl->prop && !pl->bonddead && netSlotOccupied(i) && !netSlotIsSpectator(i) && !s_downed[i];
}

static bool coopAnyTeammateUp(int me)
{
    for (int i = 0; i < 4; i++)
        if (i != me && coopTeammateUp(i)) return true;
    return false;
}

/* bondview2.c record_damage_kills: a local player's health ran out */
int gevrCoopGoDown(void)
{
    struct player *pl = g_CurrentPlayer;
    s32 me = get_cur_playernum();
    if (!netCoopActive() || !netSlotIsLocalHuman(me) || !pl) return FALSE;
    pl->bondhealth = COOP_DOWNED_HEALTH;
    if (!gevrCoopDowned(me)) {
        const bool others = coopAnyTeammateUp(me);   /* who could come to revive */
        coopSetLocalDownedFor(me, true);
        coopShowSlot(me, 1, "YOU ARE DOWN");
        /* alone (solo Horde, or the last one up): no one comes; the run ends and its pause
         * window opens (mpmenu.c gevrMpOptionsHordeAutoTick) */
        if (others) coopShowSlot(me, 0, COOP_DOWN_TEXT);
    }
    return TRUE;
}

static bool coopBeside(struct player *a, struct player *b)
{
    f32 dx, dy, dz;
    if (!a || !b || !a->prop || !b->prop) return false;
    dx = a->prop->pos.x - b->prop->pos.x;
    dy = a->prop->pos.y - b->prop->pos.y;
    dz = a->prop->pos.z - b->prop->pos.z;
    if (netHordeActive()) {
        StandTile *tile=a->prop->stan;
        if (!tile || dy*dy>80.0f*80.0f) return false;
        if (!stanTestLineUnobstructed(&tile,a->prop->pos.x,a->prop->pos.z,b->prop->pos.x,b->prop->pos.z,
            CDTYPE_OBJS|CDTYPE_DOORS|CDTYPE_PATHBLOCKER|CDTYPE_AIOPAQUE,80,80,0,1) || tile!=b->prop->stan) return false;
    }
    return dx * dx + dz * dz < COOP_REVIVE_RANGE * COOP_REVIVE_RANGE && dy * dy < 150.0f * 150.0f;
}

/*
 * Each frame (netPoll). Down: a teammate who is up and beside this player
 * for three seconds brings it back on half health. Up: standing beside a
 * downed teammate says so (their headset keeps the time). The host: when
 * every player in the mission is down, the mission has failed.
 */
void netCoopReviveTick(void)
{
    u64 now = sysGetMicroseconds();

    if (!netCoopActive() || gevrHordeDefeated()) return;
    coopRecordSetup();
    coopItemsTick();
    /*
     * A player who watches is out of the fight, down or not (owner, 2026-12-08: "if the
     * player goes down. They don't have to wait to get brought back up or for the round to
     * end, to become a spectator"; net_core.c netHordeMaySwitch). Its down ends here on
     * every machine without a word (no BACK UP, no revive counted), so the run's "every
     * player is down" counts only those fighting; its own machine gives it a revive's
     * health, for when its READY brings it back beside a teammate (it left at 0.1%).
     *
     * Not a way round a revive (owner, 2026-12-08: "We gotta be careful that you can't
     * exploit it by leaving as a spectator and then rejoining. If you're down"): one that
     * left down is back only once the wave is over (net_core.c netHordeHeldOut, the host's
     * rule); with no wave on, the hold ends. Nor a way out of a tight spot (owner,
     * 2026-12-09: a player still up came back at once, beside a teammate): one that went to
     * watch up in a wave waits for its end too.
     */
    const bool wave = netHordeActive() && gevrHordeState()->phase == HORDE_WAVE;
    if (!wave) memset(s_left_down, 0, sizeof(s_left_down));
    for (int i = 0; i < 4; i++) {
        /* (a remote watcher is no occupied slot to the host: its flag alone, after a fight) */
        if (wave && s_fighting[i] && netSlotIsSpectator(i) && !s_left_down[i]) {
            s_left_down[i] = true;
            COOP_LOG("slot %d watches mid-wave: it plays again at the wave's end", i);
        }
        s_fighting[i] = netSlotOccupied(i) && !netSlotIsSpectator(i);
        if (!s_downed[i] || !netSlotIsSpectator(i)) continue;
        s_downed[i] = false;
        s_left_down[i] = netHordeActive() && gevrHordeState()->phase == HORDE_WAVE;
        s_revive_since_us[i] = 0;
        if (netSlotIsLocalHuman(i) && g_playerPointers[i]) g_playerPointers[i]->bondhealth = COOP_REVIVED_HEALTH;
        if (netIsHost()) s_mission_check_us = 0;
        COOP_LOG("slot %d watches: down no more%s", i, s_left_down[i] ? " (it plays again at the wave's end)" : "");
    }
    if (gevrCoopPuppets()) {
        coopRetrySpawns();
        coopRetryEquips();
        if (s_await_remap && now - s_await_since_us > 15000000ull) {
            /* no remap came (the new host never took over this mission?): its slots as ours */
            s_await_remap = false;
            COOP_LOG("no remap from the new host in 15 s: taking its guard slots as this headset's");
        }
    }
    for (int me = 0; me < 4; me++) {
        if (!netSlotIsLocalHuman(me)) continue;
        struct player *pl = g_playerPointers[me];
        if (!pl || !pl->prop) continue;
        if (s_downed[me]) {
            int by = -1;
            pl->bondhealth = COOP_DOWNED_HEALTH;
            for (int i = 0; i < 4 && by < 0; i++)
                if (i != me && coopTeammateUp(i) && !netSlotChoosingSeen(i) && coopBeside(pl, g_playerPointers[i])) by = i;
            if (by < 0) {
                s_revive_since_us[me] = 0;
                /* no gun answers him until then: said for as long as it lasts, under whatever else
                 * is said (owner, 2026-12-23: told once, he took the trigger and its sound for broken) */
                if (pl->bondmesscnt < 0 && coopAnyTeammateUp(me)) {
                    coopShowSlot(me, 0, COOP_DOWN_TEXT);
                    if (s_down_told[me]++ == 0) COOP_LOG("local slot %d is told again it is down", me);
                }
            } else if (!s_revive_since_us[me]) {
                char msg[64];
                const char *name = netGetSlotName(by);
                s_revive_since_us[me] = now;
                snprintf(msg, sizeof(msg), "%s IS REVIVING YOU", name && name[0] ? name : "A TEAMMATE");
                coopShowSlot(me, 0, msg);
            } else if (now - s_revive_since_us[me] >= COOP_REVIVE_US) {
                pl->bondhealth = COOP_REVIVED_HEALTH;
                coopSetLocalDownedFor(me, false);
                gevrHordeRevived();
                coopShowSlot(me, 1, "REVIVED");
            }
        } else {
            for (int i = 0; i < 4; i++) {
                bool beside = i != me && s_downed[i] && netSlotOccupied(i) && coopBeside(pl, g_playerPointers[i]);
                if (beside && !s_reviving_shown[me][i]) {
                    char msg[64];
                    const char *name = netGetSlotName(i);
                    snprintf(msg, sizeof(msg), "REVIVING %s: STAY CLOSE", name && name[0] ? name : "A TEAMMATE");
                    coopShowSlot(me, 0, msg);
                }
                s_reviving_shown[me][i] = beside;
            }
        }
    }
    if (netIsHost() && !s_all_down_ended) {
        int playing = 0, down = 0;
        for (int i = 0; i < 4; i++) {
            if (!netSlotOccupied(i) || netSlotIsSpectator(i) || !g_playerPointers[i] || !g_playerPointers[i]->prop) continue;
            playing++;
            if (s_downed[i]) down++;
        }
        if (playing > 0 && down == playing) {
            s_all_down_ended = true;
            COOP_LOG("every player is down: the mission has failed");
            netCoopMissionEnded(NET_COOP_RESULT_ALL_DOWN);
        } else if (wave && playing == 0 && s_wave_fought) {
            /*
             * Nobody left fighting a wave: every player watches (the last one standing went to
             * watch, or the rest were down and watched). The run is lost, as when every player
             * is down (owner, 2026-12-09: the Quest host watched mid-wave alone, "now there's
             * nobody playing the game, but the game is still going on... the next wave never
             * starts"; the owner's pick: "Nobody fighting = run lost").
             */
            s_all_down_ended = true;
            COOP_LOG("nobody is left fighting the wave: the run is lost");
            netCoopMissionEnded(NET_COOP_RESULT_ALL_DOWN);
        }
        s_wave_fought = wave && (s_wave_fought || playing > 0);
    }
}

/* ---- Drop-in, drop-out and a host change ---- */

/*
 * Every headset knows which guard slots its mission's setup filled
 * (s_setup, at the first tick) and which hold a spawned guard (s_spawned:
 * the host's own spawns, or a client's from the host's NET_MSG_CHR_SPAWN).
 * A player joining a mission under way loads it fresh, with the setup's
 * guards; the host sends it a roster, only to it: the setup guards gone
 * here, and the guards spawned since. After a host change the new host's
 * slots are not the old host's: a returning player first gets the remap.
 */
#define COOP_AI_INTERVAL_US 2000000ull       /* the guards' AI state, every two seconds */
#define COOP_AI_RECORD_BYTES 40
#define COOP_AI_PER_PACKET 32
#define COOP_ROSTER_DELAY_US 1500000ull      /* after its STAGE_READY: it has ticked by then */
#define COOP_PLACE_AFTER_US 15000000ull      /* a mission older than this: a joiner starts beside a teammate */


static void coopDropInReset(void)
{
    memset(s_setup, 0, sizeof(s_setup));
    memset(s_spawned, 0, sizeof(s_spawned));
    memset(s_spawn_flags, 0, sizeof(s_spawn_flags));
    memset(s_ai, 0, sizeof(s_ai));
    memset(s_ai_bg, 0, sizeof(s_ai_bg));
    memset(s_roster_left, 0, sizeof(s_roster_left));
    s_setup_recorded = false;
    s_ai_sent_us = 0;
    s_stage_loaded_us = sysGetMicroseconds();
    s_await_remap = false;
    s_remap_valid = false;
    s_remap_count = 0;
    s_pending_spawns = 0;
}

/* The first tick after a load: the setup's guards */
static void coopRecordSetup(void)
{
    if (s_setup_recorded || !g_ChrSlots) return;
    s_setup_recorded = true;
    for (s32 slot = 0; slot < g_NumChrSlots && slot < COOP_MAX_SLOTS; slot++)
        s_setup[slot] = coopChrLive(&g_ChrSlots[slot]) && !s_spawned[slot];
}

static void coopWriteSpawn(struct netbuf *buf, ChrRecord *chr, s32 slot, AIRecord *ailist, s32 spawnflags)
{
    s32 global = FALSE;
    s32 listid = ailist ? chraiGetAIListID(ailist, &global) : -1;
    coopHeader(buf, NET_MSG_CHR_SPAWN);
    netbufWriteU16(buf, (u16)slot);
    netbufWriteS16(buf, chr->chrnum);
    netbufWriteU64(buf, gevrHordeGuardToken(chr));
    netbufWriteS8(buf, chr->bodynum);
    netbufWriteS8(buf, chr->headnum);
    netbufWriteU32(buf, (u32)spawnflags);
    netbufWriteS32(buf, listid);
    netbufWriteCoord(buf, &chr->prop->pos);
    netbufWriteF32(buf, getsubroty(chr->model));
    if ((u32)spawnflags & GEVR_ALLY_SPAWN_FLAG) {
        GevrAllyState ally;
        gevrAllyGetState(&ally);
        netAllyWriteState(buf, &ally);
    }
}

static void coopWriteRemove(struct netbuf *buf, s32 slot)
{
    coopHeader(buf, NET_MSG_CHR_REMOVE);
    netbufWriteU16(buf, (u16)slot);
    netbufWriteU64(buf, 0);
    netbufWriteU8(buf, 1);    /* a roster's: a setup guard gone on the host */
}

static int coopBesideWhom(int joiner);   /* below */

/* The host: a player loaded the mission (fresh, or back after a host change) */
void netCoopPlayerJoined(int slot, int returning)
{
    if (!netCoopActive() || !netIsHost() || slot < 0 || slot >= 4 || slot == netGetLocalSlot()) return;
    if (netSlotIsLocalHuman(slot)) {
        extern s32 gevrCoopPlaceBeside(s32 target);
        int beside = coopBesideWhom(slot);
        if (beside >= 0 && g_playerPointers[slot]) {
            s32 prev = get_cur_playernum();
            set_cur_player(slot);
            if (gevrCoopPlaceBeside(beside)) COOP_LOG("local guest slot %d joined beside slot %d", slot, beside);
            set_cur_player(prev);
        }
        return;
    }
    s_roster_at_us[slot] = sysGetMicroseconds() + COOP_ROSTER_DELAY_US;
    s_roster_left[slot] = 2;   /* and once more, a few seconds on */
    s_roster_remap[slot] = s_remap_valid;   /* returning or not: one that came back late is not "returning" */
    s_roster_join[slot] = !returning;
    for (int i = 0; i < COOP_MAX_SLOTS; i++) s_sent[i].sent = false;   /* every guard's state, at once */
    s_mission_check_us = s_mission_sent_us = 0;
    coopClockReset();
    s_ai_sent_us = 0;
    COOP_LOG("slot %d %s: roster in %.1f s", slot, returning ? "is back" : "joined", COOP_ROSTER_DELAY_US / 1000000.0);
}

static int coopBesideWhom(int joiner)
{
    s32 me = netGetLocalSlot();
    if (me >= 0 && me < 4 && me != joiner && coopTeammateUp(me)) return me;
    for (int i = 0; i < 4; i++)
        if (i != joiner && coopTeammateUp(i)) return i;
    return -1;
}

static void coopSendRoster(int slot)
{
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    int removes = 0, spawns = 0;

    coopGunSendRoster(slot);
    coopItemsSendRoster(slot);
    gevrPlayerDropSendRoster(slot);
    coopSendScriptSnapshot(slot);
    coopSendPokes(slot, 1);

    if (s_roster_remap[slot]) {
        u8 big[16 + COOP_MAX_SLOTS * 4];
        struct netbuf rb = { .data = big, .size = sizeof(big) };
        coopHeader(&rb, NET_MSG_CHR_REMAP);
        netbufWriteU16(&rb, (u16)s_remap_count);
        for (int i = 0; i < s_remap_count; i++) {
            netbufWriteU16(&rb, s_remap_old[i]);
            netbufWriteU16(&rb, s_remap_new[i]);
        }
        if (!rb.error) netCoopSendTo(slot, rb.data, rb.wp);
    }
    for (s32 s = 0; g_ChrSlots && s < g_NumChrSlots && s < COOP_MAX_SLOTS; s++) {
        ChrRecord *chr = &g_ChrSlots[s];
        bool live = coopChrLive(chr) && !(chr->hidden & CHRHIDDEN_REMOVE);
        if (s_setup[s] && (!live || s_spawned[s])) {
            coopWriteRemove(&buf, s);
            netCoopSendTo(slot, buf.data, buf.wp);
            removes++;
        }
        if (live && s_spawned[s]) {
            coopWriteSpawn(&buf, chr, s, chr->ailist, s_spawn_flags[s]);
            if (!buf.error) netCoopSendTo(slot, buf.data, buf.wp);
            spawns++;
        }
    }
    coopEquipSendRoster(slot);
    if (s_roster_join[slot] && !netSlotIsSpectator(slot) && sysGetMicroseconds() - s_stage_loaded_us > COOP_PLACE_AFTER_US) {
        int beside = coopBesideWhom(slot);
        if (beside >= 0) {
            coopHeader(&buf, NET_MSG_COOP_JOIN);
            netbufWriteU8(&buf, (u8)slot);
            netbufWriteU8(&buf, (u8)beside);
            netCoopSendTo(slot, buf.data, buf.wp);
        }
    }
    netAllySend(slot);
    COOP_LOG("roster to slot %d: %d gone, %d spawned%s", slot, removes, spawns, s_roster_remap[slot] ? ", with the remap" : "");
}

/* The host, from netCoopHostTick: rosters due, and the AI state */
static void coopHostDropIn(u64 now)
{
    for (int i = 0; i < 4; i++) {
        if (!s_roster_left[i] || now < s_roster_at_us[i]) continue;
        if (!netSlotOccupied(i)) {
            s_roster_left[i] = 0;
            continue;
        }
        coopSendRoster(i);
        s_roster_left[i]--;
        s_roster_at_us[i] = now + 3500000ull;
        s_roster_remap[i] = false;   /* the second time, the maps are right */
        s_roster_join[i] = false;    /* and it has moved since */
    }
    if (now - s_ai_sent_us < COOP_AI_INTERVAL_US) return;
    s_ai_sent_us = now;
    {
        u8 raw[16 + COOP_AI_PER_PACKET * COOP_AI_RECORD_BYTES];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        int count = 0;
        s32 total = (g_ChrSlots ? (g_NumChrSlots < COOP_MAX_SLOTS ? g_NumChrSlots : COOP_MAX_SLOTS) : 0);
        s32 bg = g_ActiveChrs ? (g_ActiveChrsCount < COOP_BACKGROUND_MAX ? g_ActiveChrsCount : COOP_BACKGROUND_MAX) : 0;
        for (s32 n = 0; n < total + bg; n++) {
            ChrRecord *chr = n < total ? &g_ChrSlots[n] : &g_ActiveChrs[n - total];
            u16 id = n < total ? (u16)n : (u16)(0x8000 | (n - total));
            s32 global = FALSE;
            if (n < total && !coopChrLive(chr)) continue;
            if (!count) {
                coopHeader(&buf, NET_MSG_CHR_AI);
                netbufWriteU8(&buf, 0);   /* the count, filled in below */
            }
            netbufWriteU16(&buf, id);
            netbufWriteU64(&buf, gevrHordeGuardToken(chr));
            netbufWriteS16(&buf, chr->ailist ? (s16)chraiGetAIListID(chr->ailist, &global) : -1);
            netbufWriteU16(&buf, chr->aioffset);
            netbufWriteS16(&buf, chr->aireturnlist);
            netbufWriteU8(&buf, chr->morale);
            netbufWriteU8(&buf, chr->alertness);
            netbufWriteU8(&buf, chr->flags2);
            netbufWriteU8(&buf, chr->random);
            netbufWriteS32(&buf, chr->timer60);
            netbufWriteS16(&buf, chr->padpreset1);
            netbufWriteS16(&buf, chr->chrpreset1);
            netbufWriteS16(&buf, chr->chrseeshot);
            netbufWriteS16(&buf, chr->chrseedie);
            netbufWriteU32(&buf, (u32)chr->chrflags);
            netbufWriteU16(&buf, chr->hidden);
            netbufWriteS8(&buf, chr->sleep);
            netbufWriteU8(&buf, 0);
            if (++count == COOP_AI_PER_PACKET) {
                raw[8] = (u8)count;
                netCoopBroadcast(buf.data, buf.wp, false);
                count = 0;
            }
        }
        if (count) {
            raw[8] = (u8)count;
            netCoopBroadcast(buf.data, buf.wp, false);
        }
    }
}

static void coopReceiveAi(struct netbuf *b)
{
    u8 count = netbufReadU8(b);
    if (b->error || count == 0 || count > COOP_AI_PER_PACKET || netbufReadLeft(b) != count * (u32)COOP_AI_RECORD_BYTES) return;
    for (int i = 0; i < count; i++) {
        CoopAi a;
        u16 id = netbufReadU16(b);
        a.generation = netbufReadU64(b);
        a.ailist = netbufReadS16(b);
        a.aioffset = netbufReadU16(b);
        a.aireturnlist = netbufReadS16(b);
        a.morale = netbufReadU8(b);
        a.alertness = netbufReadU8(b);
        a.flags2 = netbufReadU8(b);
        a.random = netbufReadU8(b);
        a.timer60 = netbufReadS32(b);
        a.padpreset1 = netbufReadS16(b);
        a.chrpreset1 = netbufReadS16(b);
        a.chrseeshot = netbufReadS16(b);
        a.chrseedie = netbufReadS16(b);
        a.chrflags = netbufReadU32(b);
        a.hidden = netbufReadU16(b);
        a.sleep = netbufReadS8(b);
        (void)netbufReadU8(b);
        a.valid = true;
        if (b->error) return;
        if (id & 0x8000) {
            if ((id & 0x7FFF) < COOP_BACKGROUND_MAX) s_ai_bg[id & 0x7FFF] = a;
        } else if (id < COOP_MAX_SLOTS) {
            s_ai[id] = a;
        }
    }
}

static void coopApplyAi(ChrRecord *chr, const CoopAi *a)
{
    if (netHordeActive() && a->generation != gevrHordeGuardToken(chr)) return;
    AIRecord *list = a->ailist >= 0 ? ailistFindById(a->ailist) : NULL;
    if (list) {
        chr->ailist = list;
        chr->aioffset = a->aioffset;
    }
    chr->aireturnlist = a->aireturnlist;
    chr->morale = a->morale;
    chr->alertness = a->alertness;
    chr->flags2 = a->flags2;
    chr->random = a->random;
    chr->timer60 = a->timer60;
    chr->padpreset1 = a->padpreset1;
    chr->chrpreset1 = a->chrpreset1;
    chr->chrseeshot = a->chrseeshot;
    chr->chrseedie = a->chrseedie;
    chr->chrflags = (CHRFLAG)a->chrflags;
    chr->hidden = (u16)((chr->hidden & ~CHRHIDDEN_TIMER_ACTIVE) | (a->hidden & CHRHIDDEN_TIMER_ACTIVE));
    chr->sleep = 0;   /* its AI runs at the next tick */
}

/* A client on its way back to the same host (net_core.c netReturnToHost): its guards stand
 * where they are, with the names they have, until the host's roster comes */
void netCoopHostSilent(void)
{
    if (!netCoopActive()) return;
    s_pending_spawns = 0;
    for (int i = 0; i < COOP_MAX_SLOTS; i++) s_puppet[i].valid = false;
}

/* A client whose host left (net_core.c netHostLost): elected, or rejoining another */
void netCoopHostLost(int oldhost, int elected)
{
    if (!netCoopActive()) return;
    netCoopSlotLeft(oldhost);
    if (!elected) {
        s_await_remap = true;   /* the new host's slots, from its remap */
        s_await_since_us = sysGetMicroseconds();
    }
    s_pending_spawns = 0;       /* the old host's slots */
    for (int i = 0; i < COOP_MAX_SLOTS; i++) s_puppet[i].valid = false;
    COOP_LOG("the host (slot %d) left: %s", oldhost, elected ? "taking the mission over" : "waiting for the new host");
}

/*
 * net_core.c netHostTakeOver: this headset runs the mission now. Its guards
 * were the old host's puppets; each takes up the old host's AI where the
 * last AI state (at most two seconds old) left it, its background lists
 * too, and plays on from where it stands. Its slots are the guards' names
 * from now on: the remap for the others, who knew the old host's.
 */
void netCoopBecameHost(void)
{
    int applied = 0, bgapplied = 0;
    if (!netCoopActive() || !g_ChrSlots) return;
    s_remap_count = 0;
    for (int h = 0; h < COOP_MAX_SLOTS; h++) {
        int local = s_local_of[h];
        if (local < 0 || local >= g_NumChrSlots) continue;
        ChrRecord *chr = &g_ChrSlots[local];
        if (!coopChrLive(chr)) continue;
        s_remap_old[s_remap_count] = (u16)h;
        s_remap_new[s_remap_count] = (u16)local;
        s_remap_count++;
        if (s_ai[h].valid) {
            coopApplyAi(chr, &s_ai[h]);
            applied++;
        }
        if (chr->actiontype == ACT_DIE) {
            /* mid-fall on the old host: down for good here */
            memset(&chr->act_dead, 0, sizeof(chr->act_dead));
            chr->actiontype = ACT_DEAD;
        }
        chrStopFiring(chr);
        chr->sleep = 0;
    }
    for (int i = 0; g_ActiveChrs && i < g_ActiveChrsCount && i < COOP_BACKGROUND_MAX; i++) {
        if (s_ai_bg[i].valid) {
            coopApplyAi(&g_ActiveChrs[i], &s_ai_bg[i]);
            bgapplied++;
        }
    }
    for (int i = 0; i < COOP_MAX_SLOTS; i++) {
        s_sent[i].sent = false;
        s_target[i].player = -1;
        s_target[i].until60 = 0;
    }
    gevrAllyBecameHost();
    s_mission_check_us = s_mission_sent_us = 0;
    coopClockReset();
    s_ai_sent_us = 0;
    s_await_remap = false;
    s_remap_valid = true;
    COOP_LOG("now the host: %d guards and %d background lists take up their AI; %d guards in the remap",
             applied, bgapplied, s_remap_count);
}

/* A client back with the new host: its slots for the old host's */
static void coopReceiveRemap(struct netbuf *b)
{
    u16 n = netbufReadU16(b);
    static s16 local_of[COOP_MAX_SLOTS], host_of[COOP_MAX_SLOTS];
    if (b->error || n > COOP_MAX_SLOTS || netbufReadLeft(b) != n * 4u) return;
    if (!s_await_remap) return;   /* a fresh joiner: its setup's slots are the new host's already */
    for (int i = 0; i < COOP_MAX_SLOTS; i++) local_of[i] = host_of[i] = -1;
    for (int i = 0; i < n; i++) {
        u16 oldh = netbufReadU16(b), newh = netbufReadU16(b);
        if (oldh >= COOP_MAX_SLOTS || newh >= COOP_MAX_SLOTS) continue;
        int local = s_local_of[oldh];
        if (local < 0 || local >= COOP_MAX_SLOTS) continue;
        local_of[newh] = (s16)local;
        host_of[local] = (s16)newh;
    }
    if (b->error) return;
    memcpy(s_local_of, local_of, sizeof(s_local_of));
    memcpy(s_host_of, host_of, sizeof(s_host_of));
    memset(s_puppet, 0, sizeof(s_puppet));
    s_await_remap = false;
    COOP_LOG("remap from the new host: %d guards", n);
}

/* A joiner: the host's word to start beside a teammate */
static void coopReceiveJoin(struct netbuf *b)
{
    extern s32 gevrCoopPlaceBeside(s32 target);
    u8 joiner = netbufReadU8(b), beside = netbufReadU8(b);
    s32 prev;
    if (b->error || netbufReadLeft(b) || !netSlotIsLocalHuman(joiner) || beside >= 4 || beside == joiner) return;
    prev = get_cur_playernum();
    set_cur_player(joiner);
    if (gevrCoopPlaceBeside(beside)) COOP_LOG("joined beside slot %d", beside);
    set_cur_player(prev);
}

static void coopShowText(int top, int textid)
{
    s32 prev = get_cur_playernum();
    char *text = (char *)langGet(textid);
    extern s32 langIsNone(const u8 *text);
    if (langIsNone((const u8 *)text)) return;   /* NULL, or a hack's stand-in (language.c) */
    for (int i = 0; i < 4; i++) {
        if (!netSlotIsLocalHuman(i) || !g_playerPointers[i]) continue;
        set_cur_player(i);
        if (top) { hudmsgTopShow(text); break; } /* top bar is shared across screen */
        hudmsgBottomShow(text);
    }
    set_cur_player(prev);
}

/* chrai.c AI_TextPrintBottom / AI_TextPrintTop on the host: shown to the
 * player the script ran as; every other machine is sent it, and local
 * viewports see it too when the script ran as another. */
void gevrCoopAiText(int top, int textid)
{
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost() || textid < 0 || textid > 0xFFFF) return;
    coopHeader(&buf, NET_MSG_COOP_TEXT);
    netbufWriteU8(&buf, top ? 1 : 0);
    netbufWriteU16(&buf, (u16)textid);
    netCoopBroadcast(buf.data, buf.wp, true);
    if (!netSlotIsLocalHuman(get_cur_playernum()) || netLocalSlotCount() > 1) coopShowText(top, textid);
}

static void coopReceiveText(struct netbuf *b)
{
    u8 top = netbufReadU8(b);
    u16 textid = netbufReadU16(b);
    if (b->error || netbufReadLeft(b) || top > 1) return;
    coopShowText(top, textid);
}

/*
 * Co-op & Horde player-dropped weapons (#409, next protocol): wire format for
 * NET_MSG_PLAYER_DROP, routed to src/game/gevr_weapondrop.c.
 */
void gevrCoopSendPlayerDropReq(s32 slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3])
{
    u8 raw[64];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive()) return;
    coopHeaderSlot(&b, NET_MSG_PLAYER_DROP, slot);
    netbufWriteU8(&b, NET_PLAYER_DROP_REQ);
    netbufWriteU8(&b, item);
    netbufWriteS16(&b, prop_id);
    netbufWriteU16(&b, ammo);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, pos[i]);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, vel[i]);
    if (!b.error) netCoopBroadcast(b.data, b.wp, true);
}

void gevrCoopSendPlayerDropSpawn(u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 vel[3])
{
    u8 raw[64];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost()) return;
    coopHeader(&b, NET_MSG_PLAYER_DROP);
    netbufWriteU8(&b, NET_PLAYER_DROP_SPAWN);
    netbufWriteU16(&b, drop_id);
    netbufWriteU8(&b, dropper_slot);
    netbufWriteU8(&b, item);
    netbufWriteS16(&b, prop_id);
    netbufWriteU16(&b, ammo);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, pos[i]);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, vel[i]);
    if (!b.error) netCoopBroadcast(b.data, b.wp, true);
}

void gevrCoopSendPlayerDropRest(u16 drop_id, const f32 pos[3], const f32 rot[9])
{
    u8 raw[96];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost()) return;
    coopHeader(&b, NET_MSG_PLAYER_DROP);
    netbufWriteU8(&b, NET_PLAYER_DROP_REST);
    netbufWriteU16(&b, drop_id);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, pos[i]);
    for (int i = 0; i < 9; i++) netbufWriteF32(&b, rot[i]);
    if (!b.error) netCoopBroadcast(b.data, b.wp, true);
}

void gevrCoopSendPlayerDropTakeReq(s32 slot, u16 drop_id)
{
    u8 raw[32];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive()) return;
    coopHeaderSlot(&b, NET_MSG_PLAYER_DROP, slot);
    netbufWriteU8(&b, NET_PLAYER_DROP_TAKE_REQ);
    netbufWriteU16(&b, drop_id);
    if (!b.error) netCoopBroadcast(b.data, b.wp, true);
}

void gevrCoopSendPlayerDropTaken(u16 drop_id, u8 taker_slot)
{
    u8 raw[32];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost()) return;
    coopHeader(&b, NET_MSG_PLAYER_DROP);
    netbufWriteU8(&b, NET_PLAYER_DROP_TAKEN);
    netbufWriteU16(&b, drop_id);
    netbufWriteU8(&b, taker_slot);
    if (!b.error) netCoopBroadcast(b.data, b.wp, true);
}

void gevrCoopSendPlayerDropLies(s32 to, u16 drop_id, u8 dropper_slot, u8 item, s16 prop_id, u16 ammo, const f32 pos[3], const f32 rot[9])
{
    u8 raw[96];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost() || to < 0) return;
    coopHeader(&b, NET_MSG_PLAYER_DROP);
    netbufWriteU8(&b, NET_PLAYER_DROP_LIES);
    netbufWriteU16(&b, drop_id);
    netbufWriteU8(&b, dropper_slot);
    netbufWriteU8(&b, item);
    netbufWriteS16(&b, prop_id);
    netbufWriteU16(&b, ammo);
    for (int i = 0; i < 3; i++) netbufWriteF32(&b, pos[i]);
    for (int i = 0; i < 9; i++) netbufWriteF32(&b, rot[i]);
    if (!b.error) netCoopSendTo(to, b.data, b.wp);
}

/* the dropper has walked out of drop_id's reach (where the host saw it): to everyone, or to a joiner */
void gevrCoopSendPlayerDropLeft(s32 to, u16 drop_id)
{
    u8 raw[16];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    if (!netCoopActive() || !netIsHost()) return;
    coopHeader(&b, NET_MSG_PLAYER_DROP);
    netbufWriteU8(&b, NET_PLAYER_DROP_LEFT);
    netbufWriteU16(&b, drop_id);
    if (b.error) return;
    if (to < 0) netCoopBroadcast(b.data, b.wp, true);
    else netCoopSendTo(to, b.data, b.wp);
}

static void coopReceivePlayerDrop(int slot, int from_host, struct netbuf *b)
{
    u8 op = netbufReadU8(b);
    if (b->error) return;
    if (op == NET_PLAYER_DROP_REQ) {
        u8 item = netbufReadU8(b);
        s16 prop_id = netbufReadS16(b);
        u16 ammo = netbufReadU16(b);
        f32 pos[3], vel[3];
        for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
        for (int i = 0; i < 3; i++) vel[i] = netbufReadF32(b);
        if (b->error || netbufReadLeft(b) || from_host || !netIsHost()) return;
        if (!coopGunFinite(pos, 3) || !coopGunFinite(vel, 3)) return;
        gevrPlayerDropOnNetReq(slot, item, prop_id, ammo, pos, vel);
    } else if (op == NET_PLAYER_DROP_SPAWN) {
        u16 drop_id = netbufReadU16(b);
        u8 dropper_slot = netbufReadU8(b);
        u8 item = netbufReadU8(b);
        s16 prop_id = netbufReadS16(b);
        u16 ammo = netbufReadU16(b);
        f32 pos[3], vel[3];
        for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
        for (int i = 0; i < 3; i++) vel[i] = netbufReadF32(b);
        if (b->error || netbufReadLeft(b) || !from_host || netIsHost()) return;
        if (!coopGunFinite(pos, 3) || !coopGunFinite(vel, 3)) return;
        gevrPlayerDropOnNetSpawn(drop_id, dropper_slot, item, prop_id, ammo, pos, vel);
    } else if (op == NET_PLAYER_DROP_REST) {
        u16 drop_id = netbufReadU16(b);
        f32 pos[3], rot[9];
        for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
        for (int i = 0; i < 9; i++) rot[i] = netbufReadF32(b);
        if (b->error || netbufReadLeft(b) || !from_host || netIsHost()) return;
        if (!coopGunFinite(pos, 3) || !coopGunFinite(rot, 9)) return;
        gevrPlayerDropOnNetRest(drop_id, pos, rot);
    } else if (op == NET_PLAYER_DROP_TAKE_REQ) {
        u16 drop_id = netbufReadU16(b);
        if (b->error || netbufReadLeft(b) || from_host || !netIsHost()) return;
        gevrPlayerDropOnNetTakeReq(slot, drop_id);
    } else if (op == NET_PLAYER_DROP_TAKEN) {
        u16 drop_id = netbufReadU16(b);
        u8 taker_slot = netbufReadU8(b);
        if (b->error || netbufReadLeft(b) || !from_host || netIsHost()) return;
        gevrPlayerDropOnNetTaken(drop_id, taker_slot);
    } else if (op == NET_PLAYER_DROP_LIES) {
        u16 drop_id = netbufReadU16(b);
        u8 dropper_slot = netbufReadU8(b);
        u8 item = netbufReadU8(b);
        s16 prop_id = netbufReadS16(b);
        u16 ammo = netbufReadU16(b);
        f32 pos[3], rot[9];
        for (int i = 0; i < 3; i++) pos[i] = netbufReadF32(b);
        for (int i = 0; i < 9; i++) rot[i] = netbufReadF32(b);
        if (b->error || netbufReadLeft(b) || !from_host || netIsHost()) return;
        if (!coopGunFinite(pos, 3) || !coopGunFinite(rot, 9)) return;
        gevrPlayerDropOnNetLies(drop_id, dropper_slot, item, prop_id, ammo, pos, rot);
    } else if (op == NET_PLAYER_DROP_LEFT) {
        u16 drop_id = netbufReadU16(b);
        if (b->error || netbufReadLeft(b) || !from_host || netIsHost()) return;
        gevrPlayerDropOnNetLeft(drop_id);
    }
}

/* net_core.c netHandlePacket: the co-op messages */
void netCoopReceive(int type, int slot, int from_host, struct netbuf *b)
{
    if (!netCoopActive() || !netPlayersWereTicked()) return;
    switch (type) {
        case NET_MSG_COOP_ALLY: if (from_host && !netIsHost()) netAllyReceive(b); break;
        case NET_MSG_COOP_MISSION: if (from_host && !netIsHost()) coopReceiveMission(b); break;
        case NET_MSG_COOP_CLOCK: if (from_host && !netIsHost()) coopReceiveClock(b); break;
        case NET_MSG_COOP_SCRIPT: if (from_host && !netIsHost()) coopReceiveScript(b); break;
        case NET_MSG_COOP_POKES: if (from_host && !netIsHost()) coopReceivePokes(b); break;
        case NET_MSG_COOP_SHOT: if (from_host && !netIsHost()) coopReceiveShot(b); break;
        case NET_MSG_COOP_TEXT: if (from_host && !netIsHost()) coopReceiveText(b); break;
        case NET_MSG_COOP_GRANT: if (from_host && !netIsHost()) coopReceiveGrant(b); break;
        case NET_MSG_COOP_EVENT: if (netIsHost()) coopReceiveEvent(slot, b); break;
        case NET_MSG_CHR_AI: if (from_host && !netIsHost()) coopReceiveAi(b); break;
        case NET_MSG_CHR_REMAP: if (from_host && !netIsHost()) coopReceiveRemap(b); break;
        case NET_MSG_COOP_JOIN: if (from_host && !netIsHost()) coopReceiveJoin(b); break;
        case NET_MSG_COOP_CINEMA: if (from_host && !netIsHost()) coopReceiveCinema(b); break;
        case NET_MSG_CHR_STATE: if (from_host && !netIsHost()) coopReceiveStates(b); break;
        case NET_MSG_CHR_SPAWN: if (from_host && !netIsHost()) coopReceiveSpawn(b); break;
        case NET_MSG_CHR_REMOVE: if (from_host && !netIsHost()) coopReceiveRemove(b); break;
        case NET_MSG_COOP_DAMAGE: if (from_host && !netIsHost()) coopApplyDamage(b); break;
        case NET_MSG_COOP_HIT: if (netIsHost()) coopApplyHit(slot, b); break;
        case NET_MSG_COOP_WOUND: if (from_host && !netIsHost()) coopReceiveWound(b); break;
        case NET_MSG_COOP_TANK: coopReceiveTank(slot, b); break;
        case NET_MSG_COOP_GUN:
            /* a list's guard took a setup object (the host's word only); else a gun's or an item's drop */
            if (b->rp < b->size && b->data[b->rp] == (NET_COOP_GUN_EQUIP | NET_COOP_GUN_ITEM)) {
                if (from_host && !netIsHost()) coopReceiveEquip(b);
            } else coopReceiveGun(slot, from_host, b);
            break;
        case NET_MSG_PLAYER_DROP:
            coopReceivePlayerDrop(slot, from_host, b);
            break;
        default: break;
    }
}
