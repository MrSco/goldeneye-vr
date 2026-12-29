/* Production co-op grant, gadget-use and tank helpers, with the game's netbuf. */
#include "net_core.h"
#include "net/netbuf.h"
#include "aicommands2.h"
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define LOG_NOTE 0
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }

struct player {
    PropRecord *prop;
    s32 bonddead;
    s32 ammoheldarr[30];
    struct { s32 weaponnum, weapon_ammo_in_magazine; } hands[2];
    f32 colourscreenfrac, colourfadefracnew, colourfadetime60;   /* #379: the outro's fade */
    struct { StandTile *current_tile_ptr; coord3d collision_position; } field_488;
};
struct player *g_playerPointers[4];
u32 *ptr_last_tag_entry_type16;

static int cur_player;
static int local_slot;
static int is_host;
static int coop_active = 1;
static int net_active = 1;
static int puppets;
static int downed[4];
static int occupied[4];
static int spectator[4];
static int owned[4][ITEM_IDS_MAX];
static int adds;
static u8 last[64];
static unsigned last_len;
static int broadcasts;
static int last_reliable;
static PropRecord *collision_prop;
static int collision_calls;
static int tank_solid = 1;
static int goto_calls;
static s32 goto_offset;
static ObjectRecord *tagged;
static AIRecord *AiListp;
static s32 Offset;

s32 get_cur_playernum(void) { return cur_player; }
void set_cur_player(s32 playernum) { cur_player = playernum; }
int netGetLocalSlot(void) { return local_slot; }
static int couch_slot = -1;   /* a split screen's second player */
bool netSlotIsLocalHuman(int slot) { return slot == local_slot || slot == couch_slot; }
int gevrNetSlotIsLocalHuman(int slot) { return netSlotIsLocalHuman(slot); }
bool netIsHost(void) { return is_host; }
int netCoopActive(void) { return coop_active; }
bool netIsActive(void) { return net_active; }
int gevrCoopPuppets(void) { return puppets; }
int gevrCoopDowned(int player) { return player >= 0 && player < 4 && downed[player]; }
bool netSlotOccupied(int slot) { return slot >= 0 && slot < 4 && occupied[slot]; }
bool netSlotIsSpectator(int slot) { return slot >= 0 && slot < 4 && (spectator[slot] || (slot == local_slot && netLocalIsSpectator())); }
int netSlotChoosingSeen(int slot) { (void)slot; return 0; }
int bondinvAddInvItem(int item)
{
    assert(cur_player >= 0 && cur_player < 4);
    assert(item > ITEM_UNARMED && item < ITEM_IDS_MAX);
    if (owned[cur_player][item]) return FALSE;
    owned[cur_player][item] = TRUE;
    adds++;
    return TRUE;
}
void netCoopBroadcast(const unsigned char *data, unsigned int size, int reliable)
{
    assert(size <= sizeof(last));
    memcpy(last, data, size);
    last_len = size;
    broadcasts++;
    last_reliable = reliable;
}
ObjectRecord *objFindByTagId(s32 tag)
{
    return tagged && tag == 7 ? tagged : NULL;
}
s32 g_GlobalTimer;
static s32 held[4][2];   /* each player's hands, by GUNRIGHT/GUNLEFT */
ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand) { return (ITEM_IDS)held[cur_player][hand]; }
s32 chraiGoToLabel(AIRecord *list, s32 offset, u8 label)
{
    assert(list == AiListp);
    assert(offset == Offset);
    assert(label == 9);
    goto_calls++;
    return goto_offset;
}
static PropRecord *active_tail;
static int delist_calls;
static int reparent_calls;
static int projectile_frees;
PropRecord *chrpropGetActiveTail(void) { return active_tail; }
void chrpropDelist(PropRecord *prop) { delist_calls++; (void)prop; }
void chrpropReparent(PropRecord *child, PropRecord *host)
{
    reparent_calls++;
    child->parent = host;
    child->prev = host->child;
    if (host->child) host->child->next = child;
    child->next = NULL;
    host->child = child;
}
void projectileFree(struct Projectile *projectile) { projectile_frees++; (void)projectile; }
void sub_GAME_7F03D058(PropRecord *prop, bool enable)
{
    collision_calls++;
    collision_prop = prop;
    tank_solid = enable ? 1 : 0;
}

s32 g_PlayerIsInTank;
struct PropRecord *g_WorldTankProp;
struct PropRecord *g_PlayerTankProp;
f32 g_PlayerTankYOffset;
s32 g_BondCanEnterTank;

/* INSERT_NEAREST */

/* INSERT_GRANT */

#define COOP_LOG(...) ((void)0)

/* #446: setup objects 0..99, each player's held ones, the pickup line shown, the roster's messages */
#define LOG_ERROR 1
enum { COOP_GUN_ITEM = 1 };
typedef struct { s16 slot; u8 kind, hand; } CoopGun;
static ObjectRecord *setup_objects[100];
static int has[4][100], lines[4], roster_sent[8], roster_count, detached;
static int setup_index(const ObjectRecord *obj)
{
    for (int i = 0; i < 100; i++) if (obj && setup_objects[i] == obj) return i;
    return -1;
}
int netSetupObjectIndex(ObjectRecord *obj) { return setup_index(obj); }
ObjectRecord *setupGetPtrToCommandByIndex(s32 index) { return index >= 0 && index < 100 ? setup_objects[index] : NULL; }
bool bondinvHasPropInInv(PropRecord *prop) { return has[cur_player][setup_index(prop->obj)] > 0; }
int bondinvAddPropToInv(PropRecord *prop) { has[cur_player][setup_index(prop->obj)]++; return TRUE; }
u8 *bondinvGetActivatedTextObject(ObjectRecord *obj) { (void)obj; return (u8 *)"Picked up safe key 1.\n"; }
#undef HUDMESSAGEBOTTOM
#define HUDMESSAGEBOTTOM(text) ((void)(text), lines[cur_player]++)
#define langGet(id) ((char *)"")
#define getStringID(bank, id) 0
/* with their lists, as chrprop.c's (chrpropDelist, chrpropDetach): what clears a thing's links
 * before it is out of its parent leaves the parent with none of its other things */
static void itemDelist(PropRecord *p)
{
    if (p->prev) p->prev->next = p->next;
    if (p->next) p->next->prev = p->prev;
    p->prev = p->next = NULL;
}
static void itemDisable(PropRecord *p) { itemDelist(p); p->flags &= (u8)~PROPFLAG_ENABLED; }
static void itemDetach(PropRecord *p)
{
    if (p->parent && p->parent->child == p) p->parent->child = p->prev;
    itemDelist(p);
    p->parent = NULL;
    detached++;
}
#define propExecuteTickOperation(p, op) itemDisable(p)
#define objDetach(p) itemDetach(p)
static void coopSendGunTo(int to, int slot, u8 op, const CoopGun *g, const f32 *dir)
{
    (void)slot; (void)dir;
    assert(to == 2 && op == NET_COOP_GUN_TAKEN && g->kind == COOP_GUN_ITEM && g->hand == setup_objects[g->slot]->type);
    roster_sent[roster_count++] = g->slot;
}
/* INSERT_ITEMS */

/* INSERT_GADGET */

/* #356/#357: a background list (one of g_ActiveChrs) and a guard */
#define COOP_LOG(...) ((void)0)
static ChrRecord bg_chrs[2];
ChrRecord *g_ActiveChrs = bg_chrs;
s32 g_ActiveChrsCount = 2;
static ChrRecord a_guard;
bool chrCanSeeBond(ChrRecord *self) { (void)self; return cur_player == 2; }
static ChrRecord *ChrEntityp;
static int host_guards;
s32 gevrCoopHostGuards(void) { return host_guards; }
s32 g_StageNum = LEVELID_CONTROL;   /* gevrStoryCharacter: Janus is one outside the Cradle */
static s32 player_room[4];
static f32 player_dist[4];
bool check_if_actor_is_at_preset(ChrRecord *self, s32 padnum) { (void)self; return player_room[cur_player] == padnum; }
f32 chrGetDistanceFromBondToPad(ChrRecord *self, s32 padnum) { (void)self; (void)padnum; return player_dist[cur_player]; }
s32 gevrPresetRoom(ChrRecord *self, s32 padnum) { (void)self; return padnum; }
static s32 room_passed = -1;
void gevrCoopBondRoomPassed(AIRecord *list, int room) { (void)list; room_passed = room; }

static s32 toy_thinks;
s32 gevrToyThinks(void) { return toy_thinks; }
/* INSERT_PARTY */

/* INSERT_PRESS */

/* INSERT_MINE */

/* #379: the mission's last scene, ended by a press (bondview2.c), on this fixture's players */
s32 stop_time_flag;
#define g_CurrentPlayer (g_playerPointers[cur_player])
static int fade_done = 1, fade_calls, fade_player = -1;
static f32 fade_time, fade_to;
bool currentPlayerIsFadeComplete(void) { return fade_done; }
void currentPlayerSetFadeColour(s32 r, s32 g, s32 b, f32 frac) { (void)r; (void)g; (void)b; (void)frac; }
void currentPlayerSetFadeFrac(f32 maxfadetime, f32 frac) { fade_calls++; fade_player = cur_player; fade_time = maxfadetime; fade_to = frac; }
/* INSERT_OUTRO */
#undef g_CurrentPlayer

/* #379: a list's locked door (Facility's decoder door), its timer and its side */
static int door_moves, door_holds, door_last_hold = -1;
void doorActivate(DoorRecord *door, DOORSTATE state) { door_moves++; door->openstate = (s8)state; }   /* and netSendHostDoorState */
void netSendHostDoorHold(ObjectRecord *door, int hold) { (void)door; door_holds++; door_last_hold = hold; }
s32 posIsInFrontOfDoor(PropRecord *prop, DoorRecord *door) { (void)door; return prop->pos.x < 0.0f; }
/* INSERT_HELD_DOOR */
static void door_list_step(DoorRecord *door)   /* the host's door tick: its own timer (propobj.c objTick) */
{
    /* INSERT_AUTO_CLOSE */
}

/* INSERT_TANK */

/* The tank's pose on every headset: the game's helpers it calls */
#define COOP_LOG(...) ((void)0)
#ifndef M_TAU_F
#define M_TAU_F 6.2831855f
#endif
#define TANK_UNKD0_SCALE 0.83f
static u64 now_us = 5000000;
static int local_spectator;
static StandTile *walk_fail_from;
static StandTile *walk_dest;
static int room_updates;
static int collision_updates;
static StandTile walked_tile;
u64 sysGetMicroseconds(void) { return now_us; }
s32 get_ammo_type_for_weapon(ITEM_IDS weapon) { return weapon == ITEM_TANKSHELLS ? 28 : 0; }
bool netLocalIsSpectator(void) { return local_spectator; }
int gevrCoopActive(void) { return coop_active; }
void matrix_4x4_set_rotation_around_y(f32 angle, Mtxf *m)
{
    memset(m, 0, sizeof(*m));
    m->m[0][0] = cosf(angle); m->m[0][2] = -sinf(angle);
    m->m[1][1] = 1.0f;
    m->m[2][0] = sinf(angle); m->m[2][2] = cosf(angle);
    m->m[3][3] = 1.0f;
}
void matrix_scalar_multiply(f32 scalar, f32 *matrix) { for (int i = 0; i < 12; i++) matrix[i] *= scalar; }
void matrix_4x4_copy(Mtxf *src, Mtxf *dst) { *dst = *src; }
s32 walkTilesBetweenPoints_NoCallback(StandTile **tile, f32 sx, f32 sz, f32 dx, f32 dz)
{
    (void)sx; (void)sz; (void)dx; (void)dz;
    if (*tile == walk_fail_from) return 0;
    *tile = walk_dest ? walk_dest : &walked_tile;
    return 1;
}
f32 stanGetPositionYValue(StandTile *tile, f32 x, f32 z) { (void)tile; (void)x; (void)z; return 7.0f; }
f32 chrpropBBOXGetYmin(ModelRoData_BoundingBoxRecord *box) { (void)box; return -10.0f; }
void setupUpdateObjectRoomPosition(ObjectRecord *obj) { (void)obj; room_updates++; }
void chrobjCollisionRelated(ObjectRecord *obj) { (void)obj; collision_updates++; }

void gevrCoopApplyTank(s32 slot, s32 driven, const f32 pos[3], f32 yaw, f32 turretyaw, f32 turretpitch, s32 firing);
/* INSERT_TANK_SEND */

/* INSERT_TANK_SYNC */

static void host_event(int slot, struct netbuf *b)
{
    u8 kind = netbufReadU8(b);
    switch (kind) {
        /* INSERT_GRANT_CASE */
        /* INSERT_GADGET_CASE */
        /* INSERT_ACTIVATE_CASE */
        /* INSERT_SKIP_CASE */
        default:
            break;
    }
}

static void run_equipped_check(void)
{
    switch (AI_IFBondHasItemEquipped) {
        /* INSERT_EQUIPPED_CASE */
        default:
            assert(0);
            break;
    }
}

static struct netbuf open_last(void);
static struct netbuf written(u8 *raw, u32 cap);
static void rewind_written(struct netbuf *b);

/* one instruction in a run already under way (chrai.c ai() runs on) */
static void run_case_same_run(u8 cmd)
{
    switch (cmd) {
        /* INSERT_SIGHT_CASE */
        /* INSERT_IN_ROOM_CASE */
        /* INSERT_FAR_CASE */
        /* INSERT_ACTIVATED_CASE */
        default:
            assert(0);
            break;
    }
}

/* one instruction as the first of a list's run */
static void run_case(u8 cmd)
{
    gevrCoopPartyRunStart();
    run_case_same_run(cmd);
}

/* #356: Egypt's floor list asks "is Bond in the room / near this tile?"
 * #357: Aztec's consoles, pressed on a teammate's headset. */
static void test_party_and_presses(void)
{
    u8 raw[32];
    struct netbuf packet;
    static u8 room[] = { AI_IFBondInRoomWithPad, 0x00, 0x05, 9 };
    static u8 far[] = { AI_IFBondDistanceToPadGreaterThanDecimeter, 0x00, 0x0a, 0x00, 0x05, 9 };
    static u8 pressed[] = { AI_IFObjectWasActivated, 7, 9 };
    static u8 held_list[] = { AI_IFBondHasItemEquipped, ITEM_DATTAPE, 9 };
    ObjectRecord *obj = tagged;

    assert(obj && obj->prop);
    static StandTile tiles[4];
    for (int i = 0; i < 4; i++) occupied[i] = i < 3;
    for (int i = 0; i < 3; i++) { assert(g_playerPointers[i] && g_playerPointers[i]->prop); g_playerPointers[i]->prop->stan = &tiles[i]; }
    memset(downed, 0, sizeof(downed));
    memset(held, 0, sizeof(held));
    host_guards = 1;
    is_host = 1;
    puppets = 0;
    local_slot = 0;
    cur_player = 0;
    goto_offset = 50;

    /* Control #428: only the farther teammate is visible to Natalya. */
    static u8 sight[] = { AI_IFICouldSeeBond, 9 };
    ChrEntityp = &a_guard;
    AiListp = (AIRecord *)sight; Offset = 0;
    run_case(sight[0]);
    assert(Offset == sizeof(AiIFICouldSeeBondRecord) && cur_player == 0);
    a_guard.bodynum = BODY_Natalya_Jungle_Fatigues;
    downed[2] = 1; Offset = 0;
    run_case(sight[0]);
    assert(Offset == sizeof(AiIFICouldSeeBondRecord) && cur_player == 0);
    downed[2] = 0; Offset = 0;
    run_case(sight[0]);
    assert(Offset == 50 && cur_player == 2);
    cur_player = 0; player_room[2] = 5;
    AiListp = (AIRecord *)room; Offset = 0;
    run_case(room[0]);
    assert(Offset == 50 && cur_player == 2);
    /* and every story character, not only Natalya (#428): Boris, a scientist; an
     * ordinary guard keeps his one target */
    static const s32 story[] = { BODY_Boris, BODY_Scientist_2_Female, BODY_Valentin_ };
    for (int k = 0; k < 3; k++) {
        a_guard.bodynum = story[k]; cur_player = 0;
        AiListp = (AIRecord *)sight; Offset = 0;
        run_case(sight[0]);
        assert(Offset == 50 && cur_player == 2);
    }
    /* a Diorama's copy of him (gevr_toys.c): his "Bond" is the one he fights in the room, never one
     * of the party in the match (review, 2026-12-23: a test failed put the real player back) */
    toy_thinks = 1; cur_player = 0; Offset = 0;
    run_case(sight[0]);
    assert(Offset == sizeof(AiIFICouldSeeBondRecord) && cur_player == 0 && s_party_prev < 0);
    toy_thinks = 0;
    a_guard.bodynum = 0; cur_player = 0;

    /* the room: only player 2 is in it; a background list passes as player 2 */
    player_room[0] = 1; player_room[1] = 1; player_room[2] = 5;
    ChrEntityp = &bg_chrs[1];
    AiListp = (AIRecord *)room; Offset = 0; goto_calls = 0;
    run_case(room[0]);
    assert(goto_calls == 1 && Offset == 50 && cur_player == 2 && room_passed == 5);
    /* a guard's list keeps its target (player 0, not in the room) */
    cur_player = 0; ChrEntityp = &a_guard; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 1 && cur_player == 0);
    /* nobody in it: no pass, and the list's player is put back */
    player_room[2] = 1; ChrEntityp = &bg_chrs[0]; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 1 && cur_player == 0 && Offset == (s32)sizeof(AiIFBondInRoomWithPadRecord));
    /* a downed player does not count */
    player_room[1] = 5; downed[1] = 1; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 1 && cur_player == 0);
    downed[1] = 0;
    /* a player not yet standing on a tile (joining) is skipped, not read */
    {
        StandTile *keep = g_playerPointers[1]->prop->stan;
        g_playerPointers[1]->prop->stan = NULL; Offset = 0;
        run_case(room[0]);
        assert(goto_calls == 1 && cur_player == 0);
        g_playerPointers[1]->prop->stan = keep;
    }
    /* outside a co-op host's run: the current player only */
    host_guards = 0; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 1 && cur_player == 0);
    host_guards = 1;
    player_room[1] = 1;

    /* a run's Bond, once settled, is the only one its later tests ask (Cradle:
     * "in the shaft room" then "below this height" is one player) */
    player_room[2] = 5; ChrEntityp = &bg_chrs[0]; cur_player = 0; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 2 && cur_player == 2);
    player_room[2] = 1; player_room[1] = 5; Offset = 0;
    run_case_same_run(room[0]);
    assert(goto_calls == 2 && cur_player == 2);   /* player 1 in the room does not answer for 2 */
    cur_player = 0; Offset = 0;
    run_case(room[0]);
    assert(goto_calls == 3 && cur_player == 1);   /* the next run asks everyone again */
    player_room[1] = 1; cur_player = 0; goto_calls = 1;

    /* far from the pad (100 units): only once everyone is */
    AiListp = (AIRecord *)far;
    player_dist[0] = 500; player_dist[1] = 500; player_dist[2] = 50; Offset = 0;
    run_case(far[0]);
    assert(goto_calls == 1 && cur_player == 0);
    player_dist[2] = 900; Offset = 0;
    run_case(far[0]);
    assert(goto_calls == 2 && Offset == 50 && cur_player == 0);

    /* holding the DAT: anyone, with no gadget use to answer for */
    AiListp = (AIRecord *)held_list; g_GlobalTimer = 500;
    held[1][GUNLEFT] = ITEM_DATTAPE; Offset = 0;
    run_equipped_check();
    assert(goto_calls == 3 && cur_player == 1);
    cur_player = 0; held[1][GUNLEFT] = 0;

    /* a teammate's press: the client reports the tag, the host sets the
     * flag, and the list that takes it treats the presser as Bond */
    is_host = 0; puppets = 1; local_slot = 2; cur_player = 2; broadcasts = 0;
    gevrCoopReportActivate(obj);
    assert(broadcasts == 1);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
    assert(netbufReadU8(&packet) == 2);
    assert(netbufReadU8(&packet) == NET_COOP_EVENT_ACTIVATE);
    assert(netbufReadS32(&packet) == 7);
    /* a copy's press here, or a press outside co-op, sends nothing */
    cur_player = 1; gevrCoopReportActivate(obj); cur_player = 2;
    coop_active = 0; gevrCoopReportActivate(obj); coop_active = 1;
    assert(broadcasts == 1);

    is_host = 1; puppets = 0; local_slot = 0; cur_player = 0;
    obj->runtime_bitflags = 0;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_ACTIVATE);
    netbufWriteS32(&packet, 7);
    rewind_written(&packet);
    host_event(2, &packet);
    assert(obj->runtime_bitflags & RUNTIMEBITFLAG_ACTIVATED);
    AiListp = (AIRecord *)pressed; ChrEntityp = &bg_chrs[0]; Offset = 0;
    run_case(pressed[0]);
    assert(goto_calls == 4 && cur_player == 2 && !(obj->runtime_bitflags & RUNTIMEBITFLAG_ACTIVATED));
    /* the host's own press: remembered as the host's */
    cur_player = 0;
    gevrCoopReportActivate(obj);
    obj->runtime_bitflags |= RUNTIMEBITFLAG_ACTIVATED;
    cur_player = 1; Offset = 0;
    run_case(pressed[0]);
    assert(goto_calls == 5 && cur_player == 0);
    /* a presser downed, or off any tile, by the time the list takes it: the
     * press counts, the list keeps its own Bond (its room tests read the tile) */
    coopApplyActivate(2, 7);
    downed[2] = 1; cur_player = 0; Offset = 0;
    run_case(pressed[0]);
    assert(goto_calls == 6 && cur_player == 0);
    downed[2] = 0;
    {
        StandTile *keep = g_playerPointers[2]->prop->stan;
        coopApplyActivate(2, 7);
        g_playerPointers[2]->prop->stan = NULL; cur_player = 0; Offset = 0;
        run_case(pressed[0]);
        assert(goto_calls == 7 && cur_player == 0);
        g_playerPointers[2]->prop->stan = keep;
    }
    /* a guard list's press leaves its target alone; a stage load forgets */
    coopApplyActivate(2, 7);
    ChrEntityp = &a_guard; cur_player = 1; Offset = 0;
    run_case(pressed[0]);
    assert(goto_calls == 8 && cur_player == 1);
    coopApplyActivate(2, 7);
    coopPressReset();
    ChrEntityp = &bg_chrs[0]; Offset = 0;
    run_case(pressed[0]);
    assert(goto_calls == 9 && cur_player == 1);

    ChrEntityp = NULL;
    host_guards = 0;
    cur_player = 0;
    local_slot = 0;
    memset(held, 0, sizeof(held));
}

/*
 * #379: the mission's last scene could not be left on a teammate's machine: its list
 * set stop_time_flag on the host only, so only the host's press faded it out. A
 * teammate's press while it follows the host's scene now asks the host, which fades
 * out its own player as for its own press; the stage then ends everywhere.
 */
static void test_outro_skip(void)
{
    u8 raw[16];
    struct netbuf packet;

    /* a teammate (slot 2) following the host's scene presses B */
    is_host = 0; puppets = 1; local_slot = 2; cur_player = 2; broadcasts = 0;
    gevrCoopOutroSkipPress(1, B_BUTTON);
    assert(broadcasts == 1);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
    assert(netbufReadU8(&packet) == 2);
    assert(netbufReadU8(&packet) == NET_COOP_EVENT_SKIP);
    assert(!netbufReadLeft(&packet));
    /* not following, no new press, a stick or D-pad press, another seat's copy: nothing */
    gevrCoopOutroSkipPress(0, B_BUTTON);
    gevrCoopOutroSkipPress(1, 0);
    gevrCoopOutroSkipPress(1, U_JPAD | D_JPAD);
    cur_player = 1; gevrCoopOutroSkipPress(1, CONT_A); cur_player = 2;
    for (int i = 0; i < 6; i++) {   /* each of the solo skip's buttons */
        static const u16 buttons[6] = { CONT_A, B_BUTTON, Z_TRIG, START_BUTTON, CONT_R, CONT_L };
        gevrCoopOutroSkipPress(1, buttons[i]);
    }
    assert(broadcasts == 7);
    /* the host's own machine sends none (its own press is the solo one) */
    is_host = 1; puppets = 0; local_slot = 0; cur_player = 0; broadcasts = 0;
    gevrCoopOutroSkipPress(1, CONT_A);
    assert(broadcasts == 0);

    /* the host, its list waiting on a press: the teammate's ends the scene, on the host's player */
    stop_time_flag = 1; fade_done = 1; fade_calls = 0;
    g_playerPointers[0]->colourscreenfrac = 0.0f;
    cur_player = 3;   /* whichever player the host's tick was on */
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_SKIP);
    rewind_written(&packet);
    host_event(2, &packet);
    assert(stop_time_flag == 2 && fade_calls == 1 && fade_player == 0 && fade_time == 60.0f && fade_to == 1.0f);
    assert(cur_player == 3);
    /* a fade already under way: it is steered to black, as the solo press does */
    stop_time_flag = 1; fade_done = 0; fade_calls = 0;
    g_playerPointers[0]->colourfadefracnew = 0.0f; g_playerPointers[0]->colourfadetime60 = 20.0f;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_SKIP);
    rewind_written(&packet);
    host_event(2, &packet);
    assert(stop_time_flag == 2 && fade_calls == 1 && fade_time == 20.0f && fade_to == 1.0f);
    /* no scene waiting for a press: nothing; a word with a payload: refused */
    stop_time_flag = 0; fade_calls = 0; fade_done = 1;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_SKIP);
    rewind_written(&packet);
    host_event(2, &packet);
    assert(stop_time_flag == 0 && fade_calls == 0);
    stop_time_flag = 1;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_SKIP);
    netbufWriteS32(&packet, 5);
    rewind_written(&packet);
    host_event(2, &packet);
    assert(stop_time_flag == 1 && fade_calls == 0);
    stop_time_flag = 0; cur_player = 0; fade_done = 1;
}

static void run_gadget_check(void);
static void run_door_open(void)
{
    switch (AI_DoorOpen) {
        /* INSERT_DOOR_OPEN_CASE */
        default:
            assert(0);
            break;
    }
}

/*
 * #379, Facility: a client used Dr. Doak's decoder on the locked door (lock 0x08,
 * shuts itself after 900 frames). Its list opened it on the host and the door went
 * on every screen, then shut itself, still locked, before the teammate got there.
 * Now it stays open while any standing player is still on the decoder's side.
 */
static void test_script_door_hold(void)
{
    static DoorRecord door;
    static PropRecord doorprop;
    static u8 list[] = { AI_IFBondUsedGadgetOnObject, 7, 9, AI_DoorOpen, 7 };
    TagObjectRecord tag;
    u8 raw[16];
    struct netbuf packet;
    ObjectRecord *keep_tagged = tagged;
    u32 *keep_tags = ptr_last_tag_entry_type16;

    memset(&door, 0, sizeof(door)); memset(&doorprop, 0, sizeof(doorprop));
    door.type = PROPDEF_DOOR; door.prop = &doorprop; doorprop.type = PROP_TYPE_DOOR; doorprop.door = &door;
    door.keyflags = 0x08; door.autoCloseFrames = 900;
    tagged = (ObjectRecord *)&door;
    memset(&tag, 0, sizeof(tag)); tag.ID = 7; tag.TaggedObject = (ObjectRecord *)&door;
    ptr_last_tag_entry_type16 = (u32 *)&tag;
    for (int i = 0; i < 4; i++) { occupied[i] = i < 2; spectator[i] = 0; downed[i] = 0; g_playerPointers[i]->bonddead = 0; }
    g_playerPointers[0]->prop->pos.x = -530.0f;  /* the host's player, outside, 5 m off (the list's Bond) */
    g_playerPointers[1]->prop->pos.x = -10.0f;   /* the teammate with the decoder, at the door */

    /* the teammate uses the decoder: its machine tells the host */
    is_host = 0; puppets = 1; local_slot = 1; cur_player = 1; broadcasts = 0;
    gevrCoopReportGadgetUse((ObjectRecord *)&door);
    assert(broadcasts == 1);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT && netbufReadU8(&packet) == 1);
    assert(netbufReadU8(&packet) == NET_COOP_EVENT_GADGET && netbufReadS32(&packet) == 7);

    /* the host's list takes it (its Bond is player 0) and opens the door: one door message */
    is_host = 1; puppets = 0; local_slot = 0; cur_player = 0; host_guards = 1; g_GlobalTimer = 1000;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_GADGET);
    netbufWriteS32(&packet, 7);
    rewind_written(&packet);
    host_event(1, &packet);
    AiListp = (AIRecord *)list; Offset = 0; goto_offset = 3; goto_calls = 0; door_moves = door_holds = 0;
    run_gadget_check();
    assert(goto_calls == 1 && Offset == 3);
    /* Facility's list: the decoder's sounds and 180 ticks of its timer, then the door */
    g_GlobalTimer += 181;
    run_door_open();
    assert(Offset == 3 + (s32)sizeof(AiDoorOpenRecord));
    assert(door_moves == 1 && door.openstate == DOORSTATE_OPENING);
    assert(door_holds == 1 && door_last_hold == 1 && (door.flags & PROPFLAG_DOOR_KEEPOPEN));
    /* it opens; the teammate walks through; its 900 frames pass with the host's player outside */
    door.openstate = DOORSTATE_STATIONARY; door.openPosition = 1.0f; door.openedTime = g_GlobalTimer;
    g_playerPointers[1]->prop->pos.x = 30.0f;
    g_GlobalTimer += 901;
    coopHeldDoorTick(); door_list_step(&door);
    assert(door_moves == 1 && door.openstate == DOORSTATE_STATIONARY && door_holds == 1);
    /* the host's player through too: the door may shut, as solo, still locked */
    g_playerPointers[0]->prop->pos.x = 25.0f;
    coopHeldDoorTick();
    assert(door_holds == 2 && door_last_hold == 0 && !(door.flags & PROPFLAG_DOOR_KEEPOPEN));
    door_list_step(&door);
    assert(door_moves == 2 && door.openstate == DOORSTATE_CLOSING && door.keyflags == 0x08);
    coopHeldDoorTick();
    assert(door_holds == 2);

    /* a downed teammate left outside holds nothing up */
    door.flags = 0; door_holds = 0; downed[0] = 1;
    g_playerPointers[0]->prop->pos.x = -20.0f; g_playerPointers[1]->prop->pos.x = -10.0f;
    cur_player = 1; Offset = 3; g_GlobalTimer++;
    run_door_open();
    assert(door_holds == 1 && (door.flags & PROPFLAG_DOOR_KEEPOPEN));
    g_playerPointers[1]->prop->pos.x = 30.0f;
    coopHeldDoorTick();
    assert(door_holds == 2 && door_last_hold == 0 && !(door.flags & PROPFLAG_DOOR_KEEPOPEN));
    downed[0] = 0;
    /* an unlocked door, a list's Bond nowhere near it (a door for guards), a list outside a
     * co-op host's run: as solo */
    for (int pass = 1; pass < 4; pass++) {
        door.flags = 0; door.keyflags = pass == 1 ? 0 : 0x08; door_holds = 0;
        g_playerPointers[0]->prop->pos.x = -20.0f;
        g_playerPointers[1]->prop->pos.x = pass == 2 ? -900.0f : -10.0f;
        host_guards = pass != 3;
        cur_player = 1; Offset = 3; g_GlobalTimer++;
        run_door_open();
        assert(door_holds == 0 && !(door.flags & PROPFLAG_DOOR_KEEPOPEN));
    }
    downed[0] = 0; host_guards = 0; cur_player = 0; is_host = 1;
    coopHeldDoorReset();
    tagged = keep_tagged; ptr_last_tag_entry_type16 = keep_tags;
}

static void run_gadget_check(void)
{
    switch (AI_IFBondUsedGadgetOnObject) {
        /* INSERT_AI_CASE */
        default:
            assert(0);
            break;
    }
}

static struct netbuf open_last(void)
{
    struct netbuf b;
    netbufStartReadData(&b, last, last_len);
    assert(netbufReadU32(&b) == GEVR_NET_MAGIC);
    assert(netbufReadU16(&b) == GEVR_NET_VERSION);
    return b;
}

static struct netbuf written(u8 *raw, u32 cap)
{
    struct netbuf b = { .data = raw, .size = cap };
    netbufStartWrite(&b);
    return b;
}

static void rewind_written(struct netbuf *b)
{
    netbufStartReadData(b, b->data, b->wp);
}

static void reset_party(void)
{
    memset(owned, 0, sizeof(owned));
    adds = 0;
    broadcasts = 0;
    last_len = 0;
    cur_player = 3;
}

/* The driver's headset sends its tank; another headset poses the same tank there. */
static void tank_record(PropRecord *prop, TankRecord *tank, Model *model, ModelFileHeader *header,
                        ModelNode *switches, ModelNode *child, f32 x, f32 z)
{
    memset(prop, 0, sizeof(*prop));
    memset(tank, 0, sizeof(*tank));
    memset(model, 0, sizeof(*model));
    memset(header, 0, sizeof(*header));
    memset(switches, 0, sizeof(*switches));
    memset(child, 0, sizeof(*child));
    /* bondview2.c reads the bounding box as the decompiled driver code does */
    switches->Child = child;
    header->Switches = (ModelNode **)switches;
    model->obj = header;
    model->scale = 0.5f;
    tank->type = PROPDEF_TANK;
    tank->model = model;
    tank->prop = prop;
    prop->type = PROP_TYPE_OBJ;
    prop->obj = (ObjectRecord *)tank;
    prop->pos.x = x;
    prop->pos.z = z;
}

/* The last packet sent: this headset's tank pose, past the header */
static struct netbuf tank_packet(u8 *flags)
{
    struct netbuf b = open_last();
    assert(netbufReadU8(&b) == NET_MSG_COOP_TANK);
    assert(netbufReadU8(&b) == (u8)local_slot);
    assert(netbufReadLeft(&b) == NET_COOP_TANK_BYTES);
    *flags = netbufReadU8(&b);
    return b;
}

static void tank_pose(struct netbuf *w, u8 flags, f32 x, f32 y, f32 z, f32 yaw, f32 turretyaw, f32 turretpitch)
{
    netbufWriteU8(w, flags);
    netbufWriteF32(w, x); netbufWriteF32(w, y); netbufWriteF32(w, z);
    netbufWriteF32(w, yaw); netbufWriteF32(w, turretyaw); netbufWriteF32(w, turretpitch);
    rewind_written(w);
}

static void run_tank_sync(void)
{
    PropRecord prop, other, decoy;
    TankRecord tank, othertank, decoytank;
    Model model, othermodel, decoymodel;
    ModelFileHeader header, otherheader, decoyheader;
    ModelNode switches, child, oswitches, ochild, dswitches, dchild;
    struct player rider;
    StandTile start, ridertile;
    struct netbuf b;
    u8 raw[64];
    u8 flags;
    int before;

    gevrCoopTankReset();
    tank_record(&prop, &tank, &model, &header, &switches, &child, 100.0f, 200.0f);
    coop_active = 1;
    net_active = 1;
    local_slot = 1;
    cur_player = 1;
    is_host = 0;
    puppets = 1;
    local_spectator = 0;

    /* Driving: the pose goes out unreliably, at most 20 times a second. */
    g_PlayerIsInTank = 1;
    g_PlayerTankProp = &prop;
    prop.pos.x = 150.0f; prop.pos.y = 40.0f; prop.pos.z = 260.0f;
    tank.tank_orientation_angle = 1.25f;
    tank.turret_orientation_angle = 0.5f;
    tank.turret_vertical_angle = 0.125f;
    tank.is_firing_tank = 1;
    before = broadcasts;
    gevrCoopSendTank();
    assert(broadcasts == before + 1 && !last_reliable);
    b = tank_packet(&flags);
    assert(flags == (NET_COOP_TANK_DRIVEN | NET_COOP_TANK_FIRING));
    assert(netbufReadF32(&b) == 150.0f && netbufReadF32(&b) == 40.0f && netbufReadF32(&b) == 260.0f);
    assert(netbufReadF32(&b) == 1.25f && netbufReadF32(&b) == 0.5f && netbufReadF32(&b) == 0.125f);
    now_us += 10000;
    gevrCoopSendTank();
    assert(broadcasts == before + 1);
    now_us += 50000;
    gevrCoopSendTank();
    assert(broadcasts == before + 2);

    /* Another headset's player ticking here sends nothing. */
    cur_player = 2;
    now_us += 60000;
    gevrCoopSendTank();
    assert(broadcasts == before + 2);
    cur_player = 1;

    /* Out of the tank: one reliable last pose, even inside the 50 ms, then quiet. */
    g_PlayerIsInTank = 0;
    g_PlayerTankProp = NULL;
    now_us += 1000;
    gevrCoopSendTank();
    assert(broadcasts == before + 3 && last_reliable);
    b = tank_packet(&flags);
    assert(flags == 0);
    now_us += 100000;
    gevrCoopSendTank();
    assert(broadcasts == before + 3);

    /* Not co-op, or a spectator: nothing. */
    g_PlayerIsInTank = 1;
    g_PlayerTankProp = &prop;
    coop_active = 0;
    now_us += 100000;
    gevrCoopSendTank();
    coop_active = 1;
    gevrCoopTankReset();
    local_spectator = 1;
    now_us += 100000;
    gevrCoopSendTank();
    local_spectator = 0;
    assert(broadcasts == before + 3);

    /* Another headset: its own copy of the tank, parked at the start, and a far decoy. */
    gevrCoopTankReset();
    g_PlayerIsInTank = 0;
    g_PlayerTankProp = NULL;
    tank_record(&other, &othertank, &othermodel, &otherheader, &oswitches, &ochild, 100.0f, 200.0f);
    tank_record(&decoy, &decoytank, &decoymodel, &decoyheader, &dswitches, &dchild, 5000.0f, 5000.0f);
    decoy.prev = &other;
    active_tail = &decoy;
    other.stan = &start;
    g_PlayerIsInTank = 1;
    g_PlayerTankProp = &prop;
    now_us += 100000;
    gevrCoopSendTank();          /* the driver's packet, from slot 1 */
    g_PlayerIsInTank = 0;
    g_PlayerTankProp = NULL;
    local_slot = 0;
    room_updates = collision_updates = 0;
    b = open_last();
    assert(netbufReadU8(&b) == NET_MSG_COOP_TANK);
    assert(netbufReadU8(&b) == 1);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 150.0f && other.pos.y == 40.0f && other.pos.z == 260.0f);
    assert(othertank.runtime_pos.x == 150.0f && othertank.runtime_pos.z == 260.0f);
    assert(othertank.tank_orientation_angle == 1.25f);
    assert(othertank.turret_orientation_angle == 0.5f);
    assert(othertank.turret_vertical_angle == 0.125f);
    assert(othertank.is_firing_tank == 1);
    assert(fabsf(othertank.mtx.m[0][0] - cosf(M_TAU_F - 1.25f) * 0.5f) < 1e-5f);
    assert(fabsf(othertank.mtx.m[2][0] - sinf(M_TAU_F - 1.25f) * 0.5f) < 1e-5f);
    assert(other.stan == &walked_tile && othertank.stan_y == 7.0f);
    /* the ground it rides on, as the driver's MoveBond smooths it */
    assert(fabsf(othertank.unkD0 * (1.0f - TANK_UNKD0_SCALE) - (-10.0f * 0.5f) + 4.0f - 40.0f) < 1e-3f);
    assert(room_updates == 1 && collision_updates == 1);
    assert(decoy.pos.x == 5000.0f && decoytank.tank_orientation_angle == 0.0f);
    /* a teammate drives it: this headset's player cannot get in */
    assert(gevrCoopTankTaken(&other));
    assert(!gevrCoopTankTaken(&decoy));
    now_us += 2000000;
    assert(!gevrCoopTankTaken(&other));

    /* A walk that does not get there: walked from the rider's tile instead. */
    memset(&rider, 0, sizeof(rider));
    rider.field_488.current_tile_ptr = &start;
    g_playerPointers[1] = &rider;
    walk_fail_from = &walked_tile;
    walk_dest = &ridertile;
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, 160.0f, 40.0f, 270.0f, 1.25f, 0.5f, 0.125f);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 160.0f && other.stan == &ridertile);
    /* ... and if that fails too, the tank's own tile stands. */
    walk_fail_from = &ridertile;
    rider.field_488.current_tile_ptr = &ridertile;
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, 165.0f, 40.0f, 275.0f, 1.25f, 0.5f, 0.125f);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 165.0f && other.stan == &ridertile);
    walk_fail_from = NULL;
    walk_dest = NULL;
    g_playerPointers[1] = NULL;

    /* The parked pose frees it, and the gun flash goes out. */
    b = written(raw, sizeof(raw));
    tank_pose(&b, 0, 180.0f, 41.0f, 300.0f, 2.0f, 0.25f, 0.0f);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 180.0f && othertank.tank_orientation_angle == 2.0f);
    assert(othertank.is_firing_tank == 0);
    assert(!gevrCoopTankTaken(&other));

    /* Not a number, a short packet, or this headset's own slot: ignored. */
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, NAN, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 180.0f);
    b = written(raw, sizeof(raw));
    netbufWriteU8(&b, NET_COOP_TANK_DRIVEN);
    netbufWriteF32(&b, 1.0f);
    rewind_written(&b);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 180.0f);
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    coopReceiveTank(0, &b);
    assert(other.pos.x == 180.0f);

    /* This headset's player drives it: its own pose stands. */
    g_PlayerIsInTank = 1;
    g_PlayerTankProp = &other;
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    coopReceiveTank(1, &b);
    assert(other.pos.x == 180.0f);
    g_PlayerIsInTank = 0;
    g_PlayerTankProp = NULL;

    /* A new stage forgets the old tank. */
    gevrCoopTankReset();
    assert(!gevrCoopTankTaken(&other));

    /* Couch co-op (#443): slots 0 and 2 play here, slot 1 on another machine. Each has their
     * own ride, as set_cur_player changes the player, and the second drives as the first does. */
#define TURN(slot) do { gevrTankSwitchPlayer(slot); set_cur_player(slot); } while (0)
    couch_slot = 2;
    is_host = 1;
    cur_player = 0;
    g_BondCanEnterTank = 0;
    g_WorldTankProp = NULL;
    g_PlayerTankYOffset = 0.0f;
    TURN(2);
    assert(g_PlayerIsInTank == 0 && g_WorldTankProp == NULL && !gevrCoopTankTaken(&other));
    {
        GevrTankGuard guard;
        gevrCoopPushTank(&guard);
        assert(!guard.active);
        g_WorldTankProp = g_PlayerTankProp = &other;      /* they climbed on, and got in */
        g_PlayerTankYOffset = 30.0f;
        g_BondCanEnterTank = g_PlayerIsInTank = 1;
        gevrCoopPopTank(&guard);
    }
    now_us += 100000;
    before = broadcasts;
    gevrCoopSendTank();
    assert(broadcasts == before + 1 && !last_reliable);
    b = open_last();
    assert(netbufReadU8(&b) == NET_MSG_COOP_TANK && netbufReadU8(&b) == 2);
    TURN(0);                                              /* the first is on foot, and it is taken */
    assert(g_PlayerIsInTank == 0 && g_PlayerTankProp == NULL && g_PlayerTankYOffset == 0.0f);
    assert(gevrTankOtherRider() == 2 && gevrCoopTankTaken(&other) && !gevrFirstInTank());
    now_us += 100000;
    gevrCoopSendTank();                                   /* and says nothing of it: not "parked" */
    assert(broadcasts == before + 1);
    b = written(raw, sizeof(raw));
    tank_pose(&b, NET_COOP_TANK_DRIVEN, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    coopReceiveTank(1, &b);                               /* theirs is the pose, whoever's turn it is */
    assert(other.pos.x == 180.0f);
    TURN(1);                                              /* the other machine's player: none, and none left */
    assert(g_PlayerIsInTank == 0 && gevrTankOtherRider() == 2);
    g_WorldTankProp = &other;
    TURN(0);
    assert(g_WorldTankProp == NULL);
    TURN(1);
    assert(g_WorldTankProp == NULL);
    TURN(2);
    assert(g_PlayerIsInTank == 1 && g_PlayerTankProp == &other && g_PlayerTankYOffset == 30.0f && g_BondCanEnterTank == 1);
    assert(gevrTankOtherRider() < 0 && !gevrCoopTankTaken(&other));
    g_PlayerIsInTank = 0;                                 /* out: one last pose, then the first may drive */
    gevrCoopSendTank();
    assert(broadcasts == before + 2 && last_reliable);
    TURN(0);
    assert(!gevrCoopTankTaken(&other));
    g_PlayerIsInTank = 1;
    g_PlayerTankProp = &other;
    TURN(2);
    assert(gevrFirstInTank() && gevrCoopTankTaken(&other));
    TURN(0);
    gevrCoopTankReset();
    g_PlayerIsInTank = g_BondCanEnterTank = 0;
    g_WorldTankProp = g_PlayerTankProp = NULL;
    g_PlayerTankYOffset = 0.0f;
    couch_slot = -1;
    is_host = 0;
#undef TURN
    active_tail = NULL;
}

/* #446: a key each for Bunker II's safe locked both players out, and one who left took theirs along */
static void party_items(struct player *players, PropRecord *props)
{
    static ObjectRecord key1, key2, paper, gun;
    static PropRecord kp1, kp2, pp, gp, guard, crate;
    struct { ObjectRecord *obj; PropRecord *prop; int type, index; } all[] = {
        { &key1, &kp1, PROPDEF_KEY, 32 }, { &key2, &kp2, PROPDEF_KEY, 25 }, { &paper, &pp, PROPDEF_PROP, 63 },
        { &gun, &gp, PROPDEF_COLLECTABLE, 40 } };

    for (int i = 0; i < 4; i++) {
        all[i].obj->type = (u8)all[i].type;
        all[i].obj->prop = all[i].prop;
        all[i].prop->obj = all[i].obj;
        all[i].prop->flags = PROPFLAG_ENABLED;
        setup_objects[all[i].index] = all[i].obj;
        g_playerPointers[i] = &players[i];
        occupied[i] = 1;
        spectator[i] = 0;
    }
    local_slot = 0; couch_slot = 1; is_host = 1; coop_active = 1; cur_player = 1;
    g_GlobalTimer = 1000;
    coopItemsReset();

    /* the couch's player 2 takes a key: the pickup gave it to them already; player 1 has it too, with
     * its line, and nobody else's copy here (their machines give it to them) */
    has[1][32] = 1;
    gevrCoopItemTaken(&key1, TICKOP_GIVETOPLAYER);
    assert(has[0][32] == 1 && has[1][32] == 1 && !has[2][32] && !has[3][32]);
    assert(lines[0] == 1 && !lines[1] && cur_player == 1);
    /* a teammate's, over the net: both here have it, once, however often it is said */
    gevrCoopItemTaken(&key2, TICKOP_GIVETOPLAYER);
    gevrCoopItemTaken(&key2, TICKOP_GIVETOPLAYER);
    assert(has[0][25] == 1 && has[1][25] == 1 && lines[0] == 2 && lines[1] == 1);
    gevrCoopItemTaken(&paper, TICKOP_GIVETOPLAYER);   /* Aztec's launch protocol data */
    assert(has[0][63] == 1 && has[1][63] == 1);
    /* a gun, or a thing used up as it is taken, is not shared; nor is anything outside co-op */
    gevrCoopItemTaken(&gun, TICKOP_GIVETOPLAYER);
    assert(!has[0][40] && !has[1][40]);
    coopItemsReset();
    has[0][32] = has[1][32] = 0;
    gevrCoopItemTaken(&key1, TICKOP_FREE);
    coop_active = 0;
    gevrCoopItemTaken(&key1, TICKOP_GIVETOPLAYER);
    coop_active = 1;
    assert(!has[0][32] && !has[1][32] && s_item_count == 0);

    /* player 2 watches: nothing; back in play it has all of it within half a second, without a line */
    spectator[1] = 1;
    memset(has, 0, sizeof(has));
    memset(lines, 0, sizeof(lines));
    gevrCoopItemTaken(&key1, TICKOP_GIVETOPLAYER);
    gevrCoopItemTaken(&paper, TICKOP_GIVETOPLAYER);
    assert(has[0][32] == 1 && !has[1][32]);
    coopItemsTick();
    spectator[1] = 0;
    g_GlobalTimer += COOP_ITEMS_CHECK_TICKS - 1;
    coopItemsTick();
    assert(!has[1][32]);
    g_GlobalTimer += 1;
    coopItemsTick();
    assert(has[1][32] == 1 && has[1][63] == 1 && !lines[1] && has[0][32] == 1);
    /* a new life starts with an empty inventory */
    has[0][32] = has[0][63] = 0;
    g_GlobalTimer += COOP_ITEMS_CHECK_TICKS;
    coopItemsTick();
    assert(has[0][32] == 1 && has[0][63] == 1 && has[1][32] == 1);

    /* a player who joins: told of both, in the order taken; there, a guard still carries the key */
    coopItemsSendRoster(2);
    assert(roster_count == 2 && roster_sent[0] == 32 && roster_sent[1] == 63);
    coopItemsReset();
    memset(has, 0, sizeof(has));
    memset(lines, 0, sizeof(lines));
    is_host = 0;
    guard.type = PROP_TYPE_CHR;
    kp1.parent = &guard;
    kp1.flags = pp.flags = PROPFLAG_ENABLED;
    coopItemTakenBefore(32, PROPDEF_KEY);
    coopItemTakenBefore(63, PROPDEF_KEY);   /* not what this setup has there */
    coopItemTakenBefore(99, PROPDEF_KEY);
    assert(detached == 1 && !kp1.parent && !(kp1.flags & PROPFLAG_ENABLED) && has[0][32] == 1 && !has[0][63]);
    coopItemTakenBefore(63, PROPDEF_PROP);
    coopItemTakenBefore(63, PROPDEF_PROP);
    assert(!(pp.flags & PROPFLAG_ENABLED) && has[0][63] == 1 && detached == 1);
    assert(!lines[0]);   /* no pickup line for each thing taken before */
    /* still in its crate here (the host's was broken and emptied): out of it, or breaking this one drops another */
    coopItemsReset();
    memset(has, 0, sizeof(has));
    crate.type = PROP_TYPE_OBJ;
    kp1.parent = pp.parent = &crate;
    kp1.flags = 0;   /* as a thing in a crate is, and as the world's snapshot left it */
    crate.child = &kp1;   /* the last put in, the other under it */
    kp1.prev = &pp;
    pp.next = &kp1;
    coopItemTakenBefore(32, PROPDEF_KEY);
    assert(detached == 2 && !kp1.parent && has[0][32] == 1);
    assert(crate.child == &pp && !pp.next && pp.parent == &crate);   /* the other is in it still */
    crate.child = pp.parent = NULL;
    coopItemsReset();   /* the next mission's setup has other things at these places */
    memset(has, 0, sizeof(has));
    g_GlobalTimer += COOP_ITEMS_CHECK_TICKS;
    coopItemsTick();
    assert(!has[0][32]);

    couch_slot = -1; cur_player = 3;   /* a client still, as the caller has it */
    for (int i = 0; i < 4; i++) players[i].prop = &props[i];
    g_playerPointers[1] = NULL;
    occupied[1] = 0;
    spectator[3] = 1;
}

int main(void)
{
    struct player players[4];
    PropRecord props[4];
    PropRecord tank;
    coord3d query;
    struct netbuf packet;
    u8 raw[16];
    TagObjectRecord tag;
    ObjectRecord *obj;
    PropRecord *objprop;
    int before;

    memset(players, 0, sizeof(players));
    memset(props, 0, sizeof(props));
    memset(&tank, 0, sizeof(tank));
    for (int i = 0; i < 4; i++) {
        props[i].pos.x = (f32)(i * 100);
        players[i].prop = &props[i];
        g_playerPointers[i] = &players[i];
        occupied[i] = 1;
    }
    /* A hole and a spectator: the grant still reaches the later player. */
    g_playerPointers[1] = NULL;
    occupied[1] = 0;
    spectator[3] = 1;
    local_slot = 0;
    is_host = 1;
    puppets = 0;
    coop_active = 1;

    assert(gevrCoopSharedGadget(ITEM_DOORDECODER));
    assert(gevrCoopSharedGadget(ITEM_DATATHIEF));
    assert(gevrCoopSharedGadget(ITEM_BOMBDEFUSER));
    assert(gevrCoopSharedGadget(ITEM_EXPLOSIVEFLOPPY));
    assert(gevrCoopSharedGadget(ITEM_DATTAPE));
    assert(!gevrCoopSharedGadget(ITEM_WPPK));
    assert(!gevrCoopSharedGadget(ITEM_GOLDENGUN));
    assert(!gevrCoopSharedGadget(ITEM_TANKSHELLS));
    assert(!gevrCoopSharedGadget(ITEM_KEYYALE));
    assert(!gevrCoopSharedGadget(ITEM_GOLDENEYEKEY));
    assert(!gevrCoopSharedGadget(ITEM_TOKEN));

    reset_party();
    gevrCoopGrantItem(ITEM_DOORDECODER);
    assert(owned[0][ITEM_DOORDECODER] && owned[2][ITEM_DOORDECODER]);
    assert(!owned[3][ITEM_DOORDECODER]);
    assert(adds == 2);
    assert(cur_player == 3);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_GRANT);
    assert(netbufReadU8(&packet) == 0);
    assert(netbufReadS32(&packet) == ITEM_DOORDECODER);
    assert(!netbufReadLeft(&packet));
    before = adds;
    gevrCoopGrantItem(ITEM_DOORDECODER);
    assert(adds == before);

    reset_party();
    gevrCoopGrantItem(ITEM_WPPK);
    gevrCoopGrantItem(ITEM_KEYYALE);
    gevrCoopGrantItem(ITEM_TOKEN);
    assert(adds == 0 && broadcasts == 0);

    /* A client grant is an event. The host's copy of that event reaches every slot. */
    reset_party();
    is_host = 0;
    puppets = 1;
    gevrCoopGrantItem(ITEM_DATTAPE);
    assert(owned[0][ITEM_DATTAPE] && owned[2][ITEM_DATTAPE] && adds == 2);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
    assert(netbufReadU8(&packet) == (u8)local_slot);
    assert(netbufReadU8(&packet) == NET_COOP_EVENT_GRANT);
    assert(netbufReadS32(&packet) == ITEM_DATTAPE);

    reset_party();
    is_host = 1;
    puppets = 0;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_GRANT);
    netbufWriteS32(&packet, ITEM_BOMBDEFUSER);
    rewind_written(&packet);
    host_event(1, &packet);
    assert(owned[0][ITEM_BOMBDEFUSER] && owned[2][ITEM_BOMBDEFUSER]);
    assert(!owned[3][ITEM_BOMBDEFUSER]);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_GRANT);
    assert(netbufReadU8(&packet) == (u8)local_slot);
    assert(netbufReadS32(&packet) == ITEM_BOMBDEFUSER);

    /* The host's grant packet, on a client: every local slot, and no echo. */
    reset_party();
    is_host = 0;
    puppets = 1;
    before = broadcasts;
    packet = written(raw, sizeof(raw));
    netbufWriteS32(&packet, ITEM_DOORDECODER);
    rewind_written(&packet);
    coopReceiveGrant(&packet);
    assert(owned[0][ITEM_DOORDECODER] && owned[2][ITEM_DOORDECODER]);
    assert(broadcasts == before);
    before = adds;
    packet = written(raw, sizeof(raw));
    netbufWriteS32(&packet, ITEM_DOORDECODER);
    rewind_written(&packet);
    coopReceiveGrant(&packet);
    assert(adds == before);
    packet = written(raw, sizeof(raw));
    netbufWriteS32(&packet, ITEM_WPPK);
    rewind_written(&packet);
    coopReceiveGrant(&packet);
    assert(adds == before);

    party_items(players, props);

    query.x = 80.0f;
    query.y = 0.0f;
    query.z = 0.0f;
    g_playerPointers[1] = &players[1];
    occupied[1] = 1;
    spectator[1] = 0;
    assert(gevrCoopNearestPlayer(&query) == 1);
    query.x = 20.0f;
    assert(gevrCoopNearestPlayer(&query) == 0);
    players[1].bonddead = TRUE;
    query.x = 80.0f;
    assert(gevrCoopNearestPlayer(&query) == 0);
    players[1].bonddead = FALSE;
    spectator[1] = 1;
    assert(gevrCoopNearestPlayer(&query) == 0);
    spectator[1] = 0;
    downed[1] = 1;
    assert(gevrCoopNearestPlayer(&query) == 0);
    downed[1] = 0;
    props[1].pos.x = 10.0f;
    props[1].pos.y = 100.0f;
    query.x = 10.0f;
    assert(gevrCoopNearestPlayer(&query) == 0);
    props[1].pos.y = 0.0f;
    assert(gevrCoopNearestPlayer(&query) == 1);
    local_slot = 2;
    assert(gevrCoopNearestPlayer(NULL) == 2);
    local_slot = -1;
    assert(gevrCoopNearestPlayer(NULL) == 0);
    local_slot = 0;

    obj = calloc(1, sizeof(*obj));
    objprop = calloc(1, sizeof(*objprop));
    assert(obj && objprop);
    obj->prop = objprop;
    tagged = obj;
    memset(&tag, 0, sizeof(tag));
    tag.ID = 7;
    tag.TaggedObject = obj;
    ptr_last_tag_entry_type16 = (u32 *)&tag;

    puppets = 1;
    cur_player = 0;
    broadcasts = 0;
    gevrCoopReportGadgetUse(obj);
    packet = open_last();
    assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
    assert(netbufReadU8(&packet) == (u8)local_slot);
    assert(netbufReadU8(&packet) == NET_COOP_EVENT_GADGET);
    assert(netbufReadS32(&packet) == 7);

    before = broadcasts;
    puppets = 0;
    gevrCoopReportGadgetUse(obj);
    cur_player = 1;
    puppets = 1;
    gevrCoopReportGadgetUse(obj);
    tag.TaggedObject = NULL;
    cur_player = 0;
    gevrCoopReportGadgetUse(obj);
    assert(broadcasts == before);
    tag.TaggedObject = obj;

    is_host = 1;
    puppets = 0;
    packet = written(raw, sizeof(raw));
    netbufWriteU8(&packet, NET_COOP_EVENT_GADGET);
    netbufWriteS32(&packet, 7);
    rewind_written(&packet);
    host_event(1, &packet);
    assert(obj->state & PROPSTATE_ACTIVATED);

    AiListp = (AIRecord *)(u8[]){ AI_IFBondUsedGadgetOnObject, 7, 9 };
    obj->state = 0;
    Offset = 0;
    goto_calls = 0;
    run_gadget_check();
    assert(goto_calls == 0);
    assert(Offset == (s32)sizeof(AiIFBondUsedGadgetOnObjectRecord));

    coopApplyGadgetUse(1, 7);
    assert(obj->state & PROPSTATE_ACTIVATED);
    Offset = 0;
    goto_offset = 42;
    run_gadget_check();
    assert(goto_calls == 1);
    assert(Offset == 42);
    assert((obj->state & PROPSTATE_ACTIVATED) == 0);
    run_gadget_check();
    assert(goto_calls == 1);
    assert(Offset == 42 + (s32)sizeof(AiIFBondUsedGadgetOnObjectRecord));

    /* #241: Frigate's bomb list. Player 1 uses the defuser while the list
     * runs as player 0 (the nearest), whose hands hold a gun: "is Bond
     * holding the defuser?" asks player 1's hands, in that tick only. */
    {
        static u8 bomb[] = { AI_IFBondUsedGadgetOnObject, 7, 9, AI_IFBondHasItemEquipped, ITEM_BOMBDEFUSER, 9 };
        s32 equipped = (s32)sizeof(AiIFBondUsedGadgetOnObjectRecord);

        AiListp = (AIRecord *)bomb;
        held[0][GUNRIGHT] = ITEM_WPPK;
        held[1][GUNRIGHT] = ITEM_BOMBDEFUSER;
        cur_player = 0;
        g_GlobalTimer = 100;
        obj->state = 0;
        goto_calls = 0;

        /* no use: player 0's own hands, no defuser */
        Offset = equipped;
        run_equipped_check();
        assert(goto_calls == 0 && cur_player == 0);

        /* player 1's use, from its event */
        packet = written(raw, sizeof(raw));
        netbufWriteU8(&packet, NET_COOP_EVENT_GADGET);
        netbufWriteS32(&packet, 7);
        rewind_written(&packet);
        host_event(1, &packet);
        Offset = 0;
        goto_offset = equipped;
        run_gadget_check();
        assert(goto_calls == 1 && Offset == equipped);
        goto_offset = 99;
        run_equipped_check();
        assert(goto_calls == 2 && Offset == 99 && cur_player == 0);

        /* the next tick: the list's own player again */
        g_GlobalTimer++;
        Offset = equipped;
        run_equipped_check();
        assert(goto_calls == 2);

        /* the host's own use: its own hands, even when the list runs as player 1 */
        held[0][GUNLEFT] = ITEM_BOMBDEFUSER;
        held[1][GUNRIGHT] = ITEM_WPPK;
        cur_player = 0;
        gevrCoopReportGadgetUse(obj);
        obj->state |= PROPSTATE_ACTIVATED;
        cur_player = 1;
        Offset = 0;
        goto_offset = equipped;
        run_gadget_check();
        goto_offset = 77;
        run_equipped_check();
        assert(goto_calls == 4 && Offset == 77 && cur_player == 1);

        /* a use with no user on record (a single headset's): unchanged */
        obj->state |= PROPSTATE_ACTIVATED;
        Offset = 0;
        goto_offset = equipped;
        run_gadget_check();
        run_equipped_check();
        assert(goto_calls == 5 && cur_player == 1);
        memset(held, 0, sizeof(held));
        cur_player = 0;
    }
    test_party_and_presses();
    test_outro_skip();
    test_script_door_hold();

    /* Player A is this headset. Player B's tick must not take the deck. */
    memset(&tank, 0, sizeof(tank));
    net_active = 1;
    local_slot = 0;
    cur_player = 0;
    g_WorldTankProp = &tank;
    g_PlayerTankProp = &tank;
    g_PlayerTankYOffset = 48.0f;
    g_BondCanEnterTank = 1;
    g_PlayerIsInTank = 0;
    tank_solid = 1;
    {
        GevrTankGuard guard;
        gevrCoopPushTank(&guard);
        assert(!guard.active);
        assert(g_WorldTankProp == &tank && g_BondCanEnterTank == 1);
        gevrCoopPopTank(&guard);

        cur_player = 1;
        gevrCoopPushTank(&guard);
        assert(guard.active);
        assert(g_WorldTankProp == NULL);
        assert(g_PlayerTankProp == NULL);
        assert(g_PlayerTankYOffset == 0.0f);
        assert(g_BondCanEnterTank == 0);
        assert(g_PlayerIsInTank == 0);
        if (g_WorldTankProp != NULL && g_PlayerTankProp != NULL) gevrCoopReleaseTank();
        assert(tank_solid == 1);
        assert(collision_calls == 0);
        gevrCoopPopTank(&guard);
        assert(g_WorldTankProp == &tank);
        assert(g_PlayerTankProp == &tank);
        assert(g_PlayerTankYOffset == 48.0f);
        assert(g_BondCanEnterTank == 1);
        assert(tank_solid == 1);
    }

    cur_player = 0;
    tank_solid = 0;
    collision_calls = 0;
    gevrCoopReleaseTank();
    assert(g_WorldTankProp == NULL);
    assert(g_PlayerTankProp == NULL);
    assert(g_PlayerTankYOffset == 0.0f);
    assert(g_BondCanEnterTank == 0);
    assert(tank_solid == 1);
    assert(collision_prop == &tank);
    collision_calls = 0;
    gevrCoopReleaseTank();
    assert(collision_calls == 0);

    net_active = 0;
    cur_player = 1;
    g_WorldTankProp = &tank;
    g_PlayerTankYOffset = 12.0f;
    g_BondCanEnterTank = 1;
    {
        GevrTankGuard guard;
        gevrCoopPushTank(&guard);
        assert(!guard.active);
        assert(g_WorldTankProp == &tank);
        assert(g_PlayerTankYOffset == 12.0f);
        assert(g_BondCanEnterTank == 1);
    }

    /* Surface 2: a settled remote mine that is not on the helicopter fails.
     * One still in the air does not. The host places the thrower's mine. */
    {
        WeaponObjRecord *mine = calloc(1, sizeof(*mine));
        PropRecord *mineprop = calloc(1, sizeof(*mineprop));
        struct Projectile flight;
        int before_tx;
        assert(mine && mineprop);
        mine->type = PROPDEF_COLLECTABLE;
        mine->weaponnum = ITEM_REMOTEMINE;
        mine->runtime_bitflags = RUNTIMEBITFLAG_HASPROJECTILE | RUNTIME_OWNER_BITS(1);
        mine->projectile = &flight;
        mine->prop = mineprop;
        mineprop->type = PROP_TYPE_WEAPON;
        mineprop->weapon = mine;
        active_tail = mineprop;
        objprop->type = PROP_TYPE_OBJ;
        objprop->obj = obj;
        objprop->child = NULL;

        assert(gevrCoopThrownMissionItem(ITEM_REMOTEMINE));
        assert(gevrCoopThrownMissionItem(ITEM_TIMEDMINE));
        assert(gevrCoopThrownMissionItem(ITEM_BUG));
        assert(!gevrCoopThrownMissionItem(ITEM_WPPK));
        assert(!gevrCoopThrownMissionItem(ITEM_GRENADE));

        is_host = 1;
        puppets = 0;
        coop_active = 1;
        local_slot = 0;
        assert(gevrCoopDeferRemoteMineSettle(mine));
        mine->runtime_bitflags = RUNTIMEBITFLAG_HASPROJECTILE | RUNTIME_OWNER_BITS(0);
        assert(!gevrCoopDeferRemoteMineSettle(mine));
        mine->runtime_bitflags = RUNTIMEBITFLAG_HASPROJECTILE | RUNTIME_OWNER_BITS(1);
        is_host = 0;
        assert(!gevrCoopDeferRemoteMineSettle(mine));
        is_host = 1;
        coop_active = 0;
        assert(!gevrCoopDeferRemoteMineSettle(mine));
        coop_active = 1;
        mine->weaponnum = ITEM_WPPK;
        assert(!gevrCoopDeferRemoteMineSettle(mine));
        mine->weaponnum = ITEM_REMOTEMINE;

        /* In the air: not landed, not on the helicopter. */
        assert(objprop->child == NULL);
        assert(mine->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE);

        puppets = 1;
        is_host = 0;
        cur_player = 0;
        local_slot = 0;
        before_tx = broadcasts;
        gevrCoopReportMineSettled(mine, objprop);
        packet = open_last();
        assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
        assert(netbufReadU8(&packet) == (u8)local_slot);
        assert(netbufReadU8(&packet) == NET_COOP_EVENT_MINE);
        assert(netbufReadS32(&packet) == ITEM_REMOTEMINE);
        assert(netbufReadS32(&packet) == 7);
        gevrCoopReportMineSettled(mine, NULL);
        packet = open_last();
        assert(netbufReadU8(&packet) == NET_MSG_COOP_EVENT);
        assert(netbufReadU8(&packet) == (u8)local_slot);
        assert(netbufReadU8(&packet) == NET_COOP_EVENT_MINE);
        assert(netbufReadS32(&packet) == ITEM_REMOTEMINE);
        assert(netbufReadS32(&packet) == -1);
        before_tx = broadcasts;
        puppets = 0;
        gevrCoopReportMineSettled(mine, objprop);
        cur_player = 1;
        puppets = 1;
        gevrCoopReportMineSettled(mine, objprop);
        mine->weaponnum = ITEM_WPPK;
        cur_player = 0;
        gevrCoopReportMineSettled(mine, objprop);
        mine->weaponnum = ITEM_REMOTEMINE;
        assert(broadcasts == before_tx);

        is_host = 1;
        puppets = 0;
        delist_calls = 0;
        reparent_calls = 0;
        projectile_frees = 0;
        coopApplyMineSettled(1, ITEM_REMOTEMINE, 7);
        assert(mineprop->parent == objprop);
        assert(objprop->child == mineprop);
        assert((mine->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) == 0);
        assert(mine->projectile == NULL);
        assert(delist_calls == 1 && reparent_calls == 1 && projectile_frees == 1);

        mine->runtime_bitflags = RUNTIMEBITFLAG_HASPROJECTILE | RUNTIME_OWNER_BITS(1);
        mine->projectile = &flight;
        mineprop->parent = NULL;
        objprop->child = NULL;
        delist_calls = 0;
        reparent_calls = 0;
        coopApplyMineSettled(1, ITEM_REMOTEMINE, -1);
        assert(mineprop->parent == NULL);
        assert(objprop->child == NULL);
        assert((mine->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) == 0);
        assert(delist_calls == 0 && reparent_calls == 0);
        /* Settled and not on the helicopter: the list fails the objective. */
        assert(active_tail == mineprop);

        free(mine);
        free(mineprop);
    }

    free(obj);
    free(objprop);
    run_tank_sync();
    return 0;
}
