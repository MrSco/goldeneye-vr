/* Production co-op hand sync and drop lifecycle; only world services are stubbed. */
#include "net_core.h"  /* Match the production network file's bool/include order. */
#include "game/chr.h"
#include "game/objecthandler.h"
#include "game/model.h"
#include "game/matrixmath.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/bondview.h"
#include "random.h"
#include <string.h>
#define EXPORT __declspec(dllexport)
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

static Projectile projectiles[8];
static int allocations, freed, given, last_give_flags, room_updates, firing_stops;
PropRecord *g_ActivePropsHead, *g_ActivePropsTail;
static PropRecord player;
static Mtxf view;
static WeaponObjRecord replacement;
static PropRecord replacement_prop;
static Model replacement_model;
static int horde, guard_host_slot = -1;
static u64 throw_seed;
u64 g_randomSeed = 77;
int netHordeActive(void) { return horde; }
int netCoopGuardHostSlot(struct ChrRecord *chr) { (void)chr; return guard_host_slot; }
static ChrRecord *guard_of_slot;   /* this machine's guard for host slot guard_host_slot */
struct ChrRecord *netCoopGuardOfHostSlot(int hostslot) { return hostslot == guard_host_slot ? guard_of_slot : NULL; }
/* the setup's objects, by index (net_core.c netObjectIndex, loadobjectmodel.c) */
static ObjectRecord *setup_objs[4];
int netSetupObjectIndex(ObjectRecord *obj) {
    for (int i = 0; obj && i < 4; i++) if (setup_objs[i] == obj) return 40 + i;
    return -1;
}
ObjectRecord *setupGetPtrToCommandByIndex(s32 index) { return index >= 40 && index < 44 ? setup_objs[index - 40] : NULL; }
void chrDropItems(ChrRecord *self);

void objDetach(PropRecord *prop);
void chrpropReparent(PropRecord *prop, PropRecord *parent);
void chrpropDelist(PropRecord *prop);
void propobjSetDropped(PropRecord *prop, DROPTYPE droptype);
s32 objDrop(PropRecord *prop);

Projectile *projectileAllocate(void) {
    if (allocations == 8) return NULL;
    return &projectiles[allocations++];
}
void embedmentFree(Embedment *embedment) { (void)embedment; }
u32 randomGetNext(void) { return 0x80000000; }
PropRecord *getCurrentPlayerProp(void) { return &player; }
Mtxf *currentPlayerGetViewToWorldMtxf(void) { return &view; }
Mtxf *getsubmatrix(Model *model) { return (Mtxf *)model->render_pos; }
f32 getsubroty(Model *model) { (void)model; return 0; }
f32 objGetWidth(ObjectRecord *obj) { (void)obj; return 1; }
void chrSetFiring(ChrRecord *chr, s32 hand, s32 firing) {
    (void)chr; (void)hand; if (!firing) firing_stops++;
}
void sub_GAME_7F03D058(PropRecord *prop, bool unset) { (void)prop; (void)unset; }
s32 gevrToyDressing(void) { return FALSE; }                       /* gevr_toys.c: no copy is being dressed here */
ObjectRecord *gevrToyObject(s32 hat) { (void)hat; return NULL; }
void sub_GAME_7F0402B4(PropRecord *prop, rgba_u8 *color) {
    (void)prop; memset(color, 255, sizeof(*color));
}
void setupUpdateObjectRoomPosition(ObjectRecord *obj) { (void)obj; room_updates++; }
/* #380: a floor of two tiles, when a test asks for it: x < 0 at height 0 (room 1), a step
 * x >= 0 at height 20 (room 2), with no walls; a walk ends on the tile under its end */
static StandTile floor_tiles[2];
static int floor_model;
static StandTile *floorAt(f32 x) { return &floor_tiles[x < 0 ? 0 : 1]; }
static f32 floorY(const StandTile *t) { return t == &floor_tiles[1] ? 20.0f : 0.0f; }
s32 stanTestLineUnobstructed(StandTile **tile, f32 x, f32 z, f32 dx, f32 dz,
                            int types, f32 height, f32 a, f32 b, f32 c) {
    (void)x; (void)z; (void)dz;
    (void)types; (void)height; (void)a; (void)b; (void)c;
    if (floor_model) *tile = floorAt(dx);
    return 1;
}
s32 walkTilesBetweenPoints_NoCallback(StandTile **tile, f32 sx, f32 sz, f32 dx, f32 dz) {
    (void)sx; (void)sz; (void)dz;
    if (floor_model) *tile = floorAt(dx);
    return 1;
}
s32 stanTestVolume(StandTile **tile, f32 x, f32 z, f32 radius, s32 types, f32 a, f32 b) {
    (void)tile; (void)x; (void)z; (void)radius; (void)types; (void)a; (void)b; return -1;
}
void sub_GAME_7F057C14(coord3d *speed, Mtxf *rotation) {
    throw_seed = g_randomSeed;   /* what the throw's random numbers would start from */
    *speed = (coord3d){1, 2, 3}; matrix_4x4_set_identity(rotation);
}
void matrix_4x4_set_rotation_around_xyz(coord3d *angles, Mtxf *matrix) {
    (void)angles; matrix_4x4_set_identity(matrix);
}
void objFreePermanently(ObjectRecord *obj, s32 freeprop) {
    s32 canregen = 0;
    (void)freeprop;
    /* INSERT_PRODUCTION_FREE_HOOK */
    if (obj->prop->parent) objDetach(obj->prop);
    else if (obj->prop->flags & PROPFLAG_ENABLED) chrpropDelist(obj->prop);
    obj->prop->flags &= ~PROPFLAG_ENABLED;
    freed++;
}
enum PROP getPropForHeldItem(ITEM_IDS item) { (void)item; return PROP_CHRKALASH; }
PropRecord *chrGiveWeapon(ChrRecord *chr, s32 model, ITEM_IDS item, s32 flags) {
    (void)model; given++; last_give_flags = flags;
    replacement.weaponnum = item; replacement.prop = &replacement_prop;
    replacement.model = &replacement_model;
    replacement_prop.type = PROP_TYPE_WEAPON; replacement_prop.weapon = &replacement;
    chrpropReparent(&replacement_prop, chr->prop);
    chr->weapons_held[(flags & PROPFLAG_WEAPON_LEFTHANDED) ? GUNLEFT : GUNRIGHT] = &replacement_prop;
    return &replacement_prop;
}

/* #374: the party's one gun (net_coop.c), its packets and the engine edges it calls */
#include "net/netbuf.h"
#include "net_protocol.h"
#include "net_coop.h"
#include <math.h>
static int coop_logs;
#define COOP_LOG(...) ((void)coop_logs++)
#define COOP_MAX_SLOTS 512
s32 g_GlobalTimer;
s32 g_gevrStereo;
s32 gevrWeaponUsesCopies(s32 item) { (void)item; return 0; }
void gevrPlayerDropObjectFreed(ObjectRecord *obj) { (void)obj; }
s32 gevrPlayerDropIsTracked(ObjectRecord *obj) { (void)obj; return 0; }
s32 gevrPlayerDropBlockedForPlayer(PropRecord *p, s32 playernum) { (void)p; (void)playernum; return 0; }
s32 gevrPlayerDropGetAmmo(WeaponObjRecord *wep, s32 *ammo_out) { (void)wep; (void)ammo_out; return 0; }
s32 gevrPlayerDropHandleClientPickup(PropRecord *p, s32 playernum) { (void)p; (void)playernum; return 0; }
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }   /* netbuf.c's overrun notes */
static int is_host, local_slot = 1, places, collisions, projectile_frees;
static u8 sent[256], sent_log[8][256];
static unsigned sent_size, sends, sent_log_size[8];
static int sent_to[8];   /* the one player a packet went to, -1 everyone */
static StandTile below;
bool netIsHost(void) { return is_host; }
int netCoopActive(void) { return 1; }
bool netSlotIsLocalHuman(int slot) { return slot == local_slot; }
int netGetLocalSlot(void) { return local_slot; }
void netCoopBroadcast(const unsigned char *data, unsigned int size, int reliable) {
    (void)reliable; if (size > sizeof(sent)) size = sizeof(sent);
    memcpy(sent, data, size); sent_size = size;
    memcpy(sent_log[sends % 8], data, size); sent_log_size[sends % 8] = size; sent_to[sends % 8] = -1; sends++;
}
void netCoopSendTo(int slot, const unsigned char *data, unsigned int size) {
    netCoopBroadcast(data, size, 1); sent_to[(sends - 1) % 8] = slot;
}
/* a dropped gun made where its guard is gone (propobj.c) */
static WeaponObjRecord made; static PropRecord made_prop; static Model made_model; static int makes;
ObjectRecord *create_new_item_instance_of_model(PROP modelnum, s32 weaponid) {
    (void)modelnum; makes++;
    memset(&made, 0, sizeof(made)); memset(&made_prop, 0, sizeof(made_prop));
    made.type = PROPDEF_COLLECTABLE; made.weaponnum = weaponid; made.prop = &made_prop; made.model = &made_model;
    made_model.scale = 1; made_prop.type = PROP_TYPE_WEAPON; made_prop.weapon = &made;
    return (ObjectRecord *)&made;
}
StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *y) {
    (void)rooms; (void)y;
    if (!floor_model) return &below;
    /* stan.c: the tile under the point's x and z, if the point is not below it */
    return pos->y >= floorY(floorAt(pos->x)) ? floorAt(pos->x) : NULL;
}
void chrobjCollisionRelated(ObjectRecord *obj) { (void)obj; collisions++; }
void projectileFree(Projectile *projectile) { (void)projectile; projectile_frees++; }
void objChangeShading(ObjectRecord *obj, coord3d *pos, Mtxf *matrix, StandTile *stan);
static void coopHeaderSlot(struct netbuf *b, u8 type, int slot);
/* #377: the weapon pool (propobj.c weaponCreate, loadobjectmodel.c setupFindObjForReuse) */
WeaponObjRecord g_WeaponSlots[MAX_WEAPON_SLOTS];
s32 g_NextWeaponSlot;
stagesetup g_CurrentSetup;
bool modelmgrCanSlotFitRwdata(Model *modelslot, ModelFileHeader *modeldef) { (void)modelslot; (void)modeldef; return 1; }
s32 sizepropdef(PropDefHeaderRecord *pdef) { return pdef->type == PROPDEF_END ? 1 : (s32)(sizeof(WeaponObjRecord) / 4); }
ObjectRecord *setupFindObjForReuse(s32 wanttype, ObjectRecord **offscreenobjptr, ObjectRecord **anyobjptr, bool musthaveprop,
                                   bool musthavemodel, ModelFileHeader *modeldef);

/* #380: what objTickPlayer (propobj.c) asks of the player and inventory */
struct player *g_CurrentPlayer, *g_playerPointers[4];
static struct player the_player;
s32 get_cur_playernum(void) { return local_slot; }
PropRecord *g_gevrHandGrabProp;
s32 g_gevrHandGrabMine;
static int picked;
bool objCanPickupFromSafe(ObjectRecord *obj) { (void)obj; return 1; }
int bondinvHasInvItem(ITEM_IDS item) { (void)item; return 0; }
s32 get_ammo_type_for_weapon(ITEM_IDS weapon) { (void)weapon; return 0; }
s32 get_ammo_count_for_weapon(ITEM_IDS weapon) { (void)weapon; return 0; }
s32 get_max_ammo_for_weapon(ITEM_IDS weapon) { (void)weapon; return 1; }
s32 bondinvHasDualWeapon(s32 a, s32 b) { (void)a; (void)b; return 0; }
s32 check_cur_player_ammo_amount_in_inventory(s32 type) { (void)type; return 0; }
s32 get_max_ammo_for_type(s32 type) { (void)type; return 1; }
s32 objGetDestroyedLevel(ObjectRecord *obj) { (void)obj; return 0; }
f32 currentPlayerGetArmor(void) { return 0; }
s32 getPlayerCount(void) { return 2; }
MPSCENARIOS get_scenario(void) { return 0; }
s32 bondinvIsAliveWithFlag(void) { return 0; }
bool bondinvHasGoldenGun(void) { return 0; }
f32 bondviewGetPlayerPitchRadians(void) { return 0; }
s32 gevrPullBlocksWalkOver(PropRecord *prop) { (void)prop; return 0; }
TICKOP propPickupByPlayer(PropRecord *prop, bool showstring) { (void)prop; (void)showstring; picked++; return TICKOP_FREE; }

/* #446 (test_coop_items.py has the rest): the party's keys; one a joiner is told was taken before */
static int key_taken = -1, taken_before, taken_before_type;
static int coopItemTaken(s32 index) { return index == key_taken; }
static void coopItemTakenBefore(s32 index, u8 type) { taken_before = index; taken_before_type = type; }
/* INSERT_PRODUCTION_DROP_FUNCTIONS */

static void tickDrops(ChrRecord *chr) {
    PropRecord *prop = chr->prop;
    /* INSERT_PRODUCTION_DROP_TICK */
}
static void syncHands(ChrRecord *chr, u8 right, u8 left) {
    NetChrState state = {0}, *st = &state;
    st->actiontype = chr->actiontype; st->weapon[0] = right; st->weapon[1] = left;
    /* INSERT_PRODUCTION_DYING */
    /* INSERT_PRODUCTION_SYNC_HANDS */
}

typedef struct {
    ChrRecord chr;
    PropRecord guard, guns[2];
    WeaponObjRecord weapons[2];
    Model models[2];
    ModelNode attachment;
    Mtxf held[2];
    StandTile tile;
} Guard;

static void reset(void) {
    horde=0;
    memset(projectiles, 0, sizeof(projectiles));
    memset(&replacement, 0, sizeof(replacement));
    memset(&replacement_prop, 0, sizeof(replacement_prop));
    allocations = freed = given = room_updates = firing_stops = 0;
    g_ActivePropsHead = g_ActivePropsTail = NULL;
    matrix_4x4_set_identity(&view);
}
static void initGuard(Guard *g, int hands, int onscreen, int action) {
    memset(g, 0, sizeof(*g));
    g->guard.type = PROP_TYPE_CHR; g->guard.chr = &g->chr;
    g->guard.pos = (coord3d){100, 20, 300}; g->guard.stan = &g->tile;
    g->chr.prop = &g->guard; g->chr.actiontype = action;
    for (int hand = 0; hand < 2; hand++) if (hands & (1 << hand)) {
        PropRecord *prop = &g->guns[hand]; WeaponObjRecord *weapon = &g->weapons[hand];
        prop->type = PROP_TYPE_WEAPON; prop->weapon = weapon;
        if (onscreen) prop->flags = PROPFLAG_ONSCREEN;
        weapon->type = PROPDEF_COLLECTABLE; weapon->weaponnum = ITEM_AK47;
        weapon->prop = prop; weapon->model = &g->models[hand];
        weapon->runtime_bitflags = RUNTIMEBITFLAG_HASOWNER;
        weapon->model->scale = .75f; weapon->model->render_pos = (RenderPosView *)&g->held[hand];
        weapon->model->attachedto_objinst = &g->attachment;
        matrix_4x4_set_identity(&g->held[hand]);
        coord3d pos = {101 + hand, 25, 302};
        matrix_4x4_set_position(&pos, &g->held[hand]);
        chrpropReparent(prop, &g->guard); g->chr.weapons_held[hand] = prop;
    }
}
static int activeCount(void) {
    int count = 0;
    for (PropRecord *p = g_ActivePropsHead; p && count < 9; p = p->next) count++;
    return count;
}

EXPORT int test_coop_guard_drops(void) {
    for (int hands = 1; hands <= 3; hands++) for (int onscreen = 0; onscreen <= 1; onscreen++)
    for (int dead = 0; dead <= 1; dead++) {
        Guard g; reset(); initGuard(&g, hands, onscreen, dead ? ACT_DEAD : ACT_DIE);
        int count = !!(hands & 1) + !!(hands & 2);
        syncHands(&g.chr, 0, 0);
        CHECK(g.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS);
        tickDrops(&g.chr);
        CHECK(!g.guard.child && !(g.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS));
        CHECK(allocations == count && activeCount() == count && room_updates == count);
        CHECK(firing_stops == count && freed == 0 && given == 0);
        for (int hand = 0; hand < 2; hand++) if (hands & (1 << hand)) {
            PropRecord *prop = &g.guns[hand]; WeaponObjRecord *weapon = &g.weapons[hand];
            CHECK(!g.chr.weapons_held[hand] && !prop->parent && prop->stan == &g.tile);
            CHECK(prop->type == PROP_TYPE_WEAPON && (prop->flags & PROPFLAG_ENABLED));
            CHECK(!(weapon->runtime_bitflags & RUNTIMEBITFLAG_HASOWNER));
            CHECK(!weapon->model->attachedto_objinst && weapon->projectile);
            CHECK(weapon->projectile->droptype == DROPTYPE_DEFAULT);
            CHECK(weapon->projectile->flags & PROJECTILEFLAG_AIRBORNE);
            CHECK(weapon->projectile->ownerprop == &g.guard);
            CHECK(prop->pos.x == (onscreen ? 101 + hand : 100));
            CHECK(prop->pos.y == (onscreen ? 25 : 20));
            CHECK(prop->pos.z == (onscreen ? 302 : 300));
            CHECK(!memcmp(&weapon->runtime_pos, &prop->pos, sizeof(prop->pos)));
        }
        syncHands(&g.chr, 0, 0); tickDrops(&g.chr);
        CHECK(allocations == count && activeCount() == count && room_updates == count);
        for (int hand = 0; hand < 2; hand++) if (hands & (1 << hand))
            objFreePermanently((ObjectRecord *)&g.weapons[hand], 1);  /* Local collection removes the prop. */
        syncHands(&g.chr, 0, 0); tickDrops(&g.chr);
        CHECK(activeCount() == 0 && allocations == count && given == 0);
    }
    return 0;
}

EXPORT int test_coop_guard_hand_changes(void) {
    for (int hand = 0; hand < 2; hand++) {
        Guard g; reset(); initGuard(&g, 1 << hand, 0, ACT_STAND);
        g.weapons[hand].flags |= PROPFLAG_AIUNDROPPABLE;
        syncHands(&g.chr, hand == GUNRIGHT ? ITEM_AK47 : 0, hand == GUNLEFT ? ITEM_AK47 : 0);
        CHECK(g.chr.weapons_held[hand] == &g.guns[hand] && allocations == 0 && freed == 0 && given == 0);
        syncHands(&g.chr, 0, 0); tickDrops(&g.chr);
        CHECK(!g.chr.weapons_held[hand] && !g.guard.child && freed == 1);
        CHECK(allocations == 0 && activeCount() == 0 && !(g.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS));
        reset(); initGuard(&g, 1 << hand, 0, ACT_STAND);
        syncHands(&g.chr, hand == GUNRIGHT ? ITEM_TT33 : 0, hand == GUNLEFT ? ITEM_TT33 : 0);
        CHECK(freed == 1 && given == 1 && allocations == 0);
        CHECK(coopWeaponOf(&g.chr, hand) == ITEM_TT33 && g.guard.child == &replacement_prop);
        CHECK(last_give_flags == (hand == GUNLEFT ? PROPFLAG_WEAPON_LEFTHANDED : 0));
    }
    return 0;
}

/* #374: every machine throws its copy of a guard's gun the same way */
EXPORT int test_coop_guard_drop_throw(void) {
    u64 seeds[2][2] = {{0}};
    for (int machine = 0; machine < 2; machine++) for (int hand = 0; hand < 2; hand++) {
        Guard g; reset(); initGuard(&g, 3, machine, ACT_DIE);   /* one sees the guard, the other does not */
        g_randomSeed = 1000 + machine; guard_host_slot = 5; throw_seed = 0;
        propobjSetDropped(&g.guns[hand], DROPTYPE_DEFAULT);
        CHECK(objDrop(&g.guns[hand]));
        CHECK(throw_seed && throw_seed != 1000u + machine);   /* thrown from the shared seed */
        CHECK(g_randomSeed == 1000u + machine);               /* the game's own numbers go on where they were */
        CHECK(g.weapons[hand].projectile->speed.y == 2);
        seeds[machine][hand] = throw_seed;
    }
    CHECK(seeds[0][0] == seeds[1][0] && seeds[0][1] == seeds[1][1] && seeds[0][0] != seeds[0][1]);
    {   /* another guard, another gun: another throw */
        Guard g; u64 other;
        reset(); initGuard(&g, 1, 0, ACT_DIE); guard_host_slot = 6; g_randomSeed = 77;
        propobjSetDropped(&g.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g.guns[0]));
        other = throw_seed; CHECK(other != seeds[0][0] && g_randomSeed == 77);
        reset(); initGuard(&g, 1, 0, ACT_DIE); guard_host_slot = 5; g.weapons[0].weaponnum = ITEM_TT33;
        propobjSetDropped(&g.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g.guns[0]));
        CHECK(throw_seed != seeds[0][0] && throw_seed != other);
        /* solo, a guard this machine cannot name yet, and Horde: the game's own random throw */
        reset(); initGuard(&g, 1, 0, ACT_DIE); guard_host_slot = -1; g_randomSeed = 77;
        propobjSetDropped(&g.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g.guns[0]));
        CHECK(throw_seed == 77);
        reset(); horde = 1; initGuard(&g, 1, 0, ACT_DIE); guard_host_slot = 5; g_randomSeed = 77;
        propobjSetDropped(&g.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g.guns[0]));
        CHECK(throw_seed == 77);
        horde = 0; guard_host_slot = -1;
    }
    return 0;
}

EXPORT int test_horde_guard_guns_are_bounded(void) {
    Guard g;reset();horde=1;initGuard(&g,1,0,ACT_DIE);
    syncHands(&g.chr,0,0);tickDrops(&g.chr);
    CHECK(freed==1 && !allocations && !activeCount());
    reset();horde=1;initGuard(&g,0,0,ACT_STAND);
    syncHands(&g.chr,ITEM_TT33,0);
    CHECK(given==1 && (last_give_flags&PROPFLAG_AIUNDROPPABLE));
    horde=0;return 0;
}
/*
 * #374: a guard's dropped gun is one gun for the party (Perfect Dark's co-op): on
 * every screen flying the host's path to the one place the host's came to rest,
 * gone from every screen when anyone takes it. Each machine is played in turn through the production
 * tracking, objDrop and the packets it sends; the user's reports were copies
 * metres apart and a gun one player took still lying on the other's screen.
 */
static Guard g_gun;

/* this machine's guard (host slot 7) drops its right-hand KF7, as chrTick does */
static int dropGun(int onscreen, ITEM_IDS item) {
    reset(); initGuard(&g_gun, 1, onscreen, ACT_DIE); guard_host_slot = 7;
    g_gun.weapons[0].weaponnum = item;
    propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT);
    return objDrop(&g_gun.guns[0]);
}
/* the packet just sent, as the receiving machine reads it: past the header, from its slot */
static void deliver(int from_host) {
    struct netbuf b = { .data = sent, .size = sent_size };
    netbufStartRead(&b);
    netbufReadU32(&b); netbufReadU16(&b); netbufReadU8(&b);
    int slot = netbufReadU8(&b);
    coopReceiveGun(slot, from_host, &b);
}
static int sentOp(void) { return sent_size > 8 ? sent[8] : -1; }
/* the guard and hand the packet just sent names */
static int sentGun(int guard, int hand) {
    struct netbuf b = { .data = sent, .size = sent_size };
    netbufStartRead(&b); b.rp = 9;
    int g = netbufReadS16(&b), h = netbufReadU8(&b);
    return !b.error && g == guard && h == hand;
}

EXPORT int test_coop_guard_gun_rest(void) {
    f32 at[3] = {123.5f, -101.25f, 456.75f};
    u8 fly[192], rest[96]; unsigned fly_size, rest_size;
    /* the host: its throw goes out as it drops, as a guard's grenade's does */
    is_host = 1; local_slot = 0; coopGunReset(); sends = 0; g_GlobalTimer = 100;
    CHECK(dropGun(1, ITEM_AK47));
    CHECK(sends == 1 && sent[6] == NET_MSG_COOP_GUN && sent[7] == 0 && sentOp() == NET_COOP_GUN_FLY && sentGun(7, 0));
    fly_size = sent_size; memcpy(fly, sent, fly_size);
    const coord3d start = g_gun.guns[0].pos;
    const coord3d speed = g_gun.weapons[0].projectile->speed;
    /* its place only once it lies still, and once, by whatever path its flight ended */
    gevrCoopGuardGunRested((ObjectRecord *)&g_gun.weapons[0]); coopGunHostTick();
    CHECK(sends == 1);
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    g_gun.guns[0].pos = (coord3d){at[0], at[1], at[2]};
    g_gun.weapons[0].mtx.m[0][1] = .5f; g_gun.weapons[0].mtx.m[2][0] = -.25f;
    coopGunHostTick();
    CHECK(sends == 2 && sentOp() == NET_COOP_GUN_REST && sentGun(7, 0));
    gevrCoopGuardGunRested((ObjectRecord *)&g_gun.weapons[0]); coopGunHostTick();
    CHECK(sends == 2);
    rest_size = sent_size; memcpy(rest, sent, rest_size);
    /* a client whose guard falls just after: its copy flies from the host's throw,
     * not from its own hand, the same speed and spin */
    is_host = 0; local_slot = 1; coopGunReset(); sends = 0; g_GlobalTimer = 100;
    memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(1);
    CHECK(dropGun(0, ITEM_AK47));
    CHECK(g_gun.guns[0].pos.x == start.x && g_gun.guns[0].pos.y == start.y && g_gun.guns[0].pos.z == start.z);
    CHECK(!memcmp(&g_gun.weapons[0].projectile->speed, &speed, sizeof(speed)));
    CHECK(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE);
    /* the host's throw arriving as the copy drops does the same; long after, the copy keeps its own flight */
    coopGunReset(); CHECK(dropGun(0, ITEM_AK47)); g_GlobalTimer += 2;
    memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(1);
    CHECK(g_gun.guns[0].pos.x == start.x && !memcmp(&g_gun.weapons[0].projectile->speed, &speed, sizeof(speed)));
    coopGunReset(); CHECK(dropGun(0, ITEM_AK47)); g_GlobalTimer += 30;
    memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(1);
    CHECK(g_gun.guns[0].pos.x == 100);
    /* the host's place: the copy keeps flying while it flies, then slides there, never jumps */
    coopGunReset(); g_GlobalTimer = 100; CHECK(dropGun(0, ITEM_AK47));
    memcpy(sent, rest, rest_size); sent_size = rest_size; deliver(1);
    coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 100 && (g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    g_gun.guns[0].pos = (coord3d){103.5f, -101.25f, 456.75f};   /* 20 units short */
    coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 103.5f);   /* the slide's first step: where it lay */
    g_GlobalTimer += 9; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x > 103.5f && g_gun.guns[0].pos.x < at[0]);   /* half way */
    g_GlobalTimer += 9; projectile_frees = 0; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == at[0] && g_gun.guns[0].pos.y == at[1] && g_gun.guns[0].pos.z == at[2]);
    CHECK(!memcmp(&g_gun.weapons[0].runtime_pos, &g_gun.guns[0].pos, sizeof(coord3d)));
    CHECK(g_gun.weapons[0].mtx.m[0][1] == .5f && g_gun.weapons[0].mtx.m[2][0] == -.25f);
    CHECK(g_gun.guns[0].stan == &g_gun.tile && sends == 0);   /* the walk over this flat floor stays on its tile (#380) */
    g_gun.guns[0].pos.x = 0; g_GlobalTimer += 30; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 0);   /* settled: left alone after */
    /* only the host's word counts: a teammate's is refused, and the host ignores one */
    coopGunReset(); CHECK(dropGun(0, ITEM_AK47));
    memcpy(sent, rest, rest_size); sent_size = rest_size; deliver(0);
    memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(0);
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE; g_GlobalTimer += 30; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 100);
    is_host = 1; memcpy(sent, rest, rest_size); sent_size = rest_size; deliver(1);
    is_host = 0; g_GlobalTimer += 30; coopGunClientTick(); CHECK(g_gun.guns[0].pos.x == 100);
    /* a mangled place or throw is refused */
    coopGunReset(); CHECK(dropGun(0, ITEM_AK47));
    memcpy(sent, rest, rest_size); sent_size = rest_size;
    { f32 nan = NAN; memcpy(&sent[12], &nan, 4); } deliver(1);
    memcpy(sent, fly, fly_size); sent_size = fly_size;
    { f32 inf = INFINITY; memcpy(&sent[16], &inf, 4); } deliver(1);
    CHECK(g_gun.guns[0].pos.x == 100);
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE; g_GlobalTimer += 30; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 100);
    is_host = 0; local_slot = 1; guard_host_slot = -1; g_GlobalTimer = 0;
    return 0;
}

EXPORT int test_coop_guard_gun_taken(void) {
    u8 taken[96]; unsigned taken_size;
    /* the client takes its copy: the game frees it first (propPickupByPlayer), then
     * the pickup is reported; it is still named, by its guard and hand */
    is_host = 0; local_slot = 1; coopGunReset(); sends = 0;
    CHECK(dropGun(1, ITEM_AK47));
    CHECK(sends == 0);   /* a client tells no throw */
    g_gun.weapons[0].prop = NULL;
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 1);
    CHECK(sends == 1 && sent[7] == 1 && sentOp() == NET_COOP_GUN_TAKEN);
    CHECK(sentGun(7, 0) && sent_size == 12);
    taken_size = sent_size; memcpy(taken, sent, taken_size);
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 0);   /* once */
    /* the host: its copy goes, and the word goes on to the others in the taker's name */
    is_host = 1; local_slot = 0; coopGunReset();
    CHECK(dropGun(1, ITEM_AK47)); sends = 0;
    memcpy(sent, taken, taken_size); sent_size = taken_size; deliver(0);
    CHECK(freed == 1 && !(g_gun.guns[0].flags & PROPFLAG_ENABLED));
    CHECK(sends == 1 && sent[7] == 1 && sentOp() == NET_COOP_GUN_TAKEN && sentGun(7, 0));
    /* a third player: gone from its screen too */
    is_host = 0; local_slot = 2; coopGunReset(); CHECK(dropGun(0, ITEM_AK47)); deliver(1);
    CHECK(freed == 1);
    /* the taker hears its own word back from the host: nothing more happens */
    local_slot = 1; coopGunReset(); CHECK(dropGun(0, ITEM_AK47)); deliver(1);
    CHECK(freed == 0 && (g_gun.guns[0].flags & PROPFLAG_ENABLED));
    /* taken before this machine's guard fell: the copy goes as it drops */
    local_slot = 2; coopGunReset(); deliver(1); CHECK(dropGun(0, ITEM_AK47)); CHECK(freed == 1);
    /* the word is about an earlier guard in a reused slot: a later drop stays */
    coopGunReset(); g_GlobalTimer = 1000; deliver(1);
    g_GlobalTimer += 6 * 60; CHECK(dropGun(0, ITEM_AK47)); CHECK(freed == 0);
    /* the host's own pickup takes the client's copies */
    is_host = 1; local_slot = 0; coopGunReset(); CHECK(dropGun(1, ITEM_AK47)); sends = 0;
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 0) == 1 && sends == 1 && sent[7] == 0);
    is_host = 0; local_slot = 1; coopGunReset(); CHECK(dropGun(0, ITEM_AK47)); deliver(1); CHECK(freed == 1);
    guard_host_slot = -1; g_GlobalTimer = 0;
    return 0;
}

/*
 * #377: a guard's gun on the floor, shot. It was knocked away on the shooter's screen
 * only, and the client's shots then seemed to hit the floor where it had been. The
 * host knocks its copy (its own shot, or a client's word) and every copy flies that
 * knock from the same place at the same speed; a teammate's shot played on another
 * screen moves nothing there.
 */
static void restHere(f32 x) {   /* this machine's copy's flight ended at x */
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    g_gun.guns[0].pos = (coord3d){x, -101.25f, 456.75f};
}
EXPORT int test_coop_guard_gun_shot(void) {
    const f32 dir[3] = {0.6f, 0.0f, -0.8f}, bad[3] = {0, 0, 0};
    u8 knocked[256]; unsigned knocked_size;
    ObjectRecord *obj = (ObjectRecord *)&g_gun.weapons[0];
    Projectile host_flight;
    coord3d host_at;

    /* the host shoots the KF7 lying on its floor */
    is_host = 1; local_slot = 0; coopGunReset(); g_GlobalTimer = 100;
    CHECK(dropGun(1, ITEM_AK47)); restHere(200); coopGunHostTick(); sends = 0;
    CHECK(gevrCoopGuardGunShot(obj, dir, 0) == 1);
    CHECK(sends == 1 && sent[7] == 0 && sentOp() == NET_COOP_GUN_KNOCKED && sentGun(7, 0));
    CHECK(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE);
    host_flight = *g_gun.weapons[0].projectile; host_at = g_gun.guns[0].pos;
    CHECK(host_flight.flags & PROJECTILEFLAG_AIRBORNE);
    CHECK(fabsf(host_flight.speed.x - 3.3333333f * dir[0]) < 1e-4f && host_flight.speed.y > 3.3f);   /* objBounce's knock */
    CHECK(fabsf(host_flight.speed.z - 3.3333333f * dir[2]) < 1e-4f && host_flight.ownerprop == NULL && host_flight.unk90 == 1);
    knocked_size = sent_size; memcpy(knocked, sent, knocked_size);
    /* where it comes to rest now is said again */
    restHere(260); coopGunHostTick();
    CHECK(sends == 2 && sentOp() == NET_COOP_GUN_REST && sentGun(7, 0));
    /* a teammate's shot played on the host's screen: theirs to tell */
    sends = 0; CHECK(gevrCoopGuardGunShot(obj, dir, 1) == 1 && sends == 0);
    CHECK(!(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && g_gun.guns[0].pos.x == 260);

    /* the client's copy lies where the host's did: it flies the same knock */
    is_host = 0; local_slot = 1; coopGunReset(); g_GlobalTimer = 100;
    CHECK(dropGun(0, ITEM_AK47)); restHere(200);
    memcpy(sent, knocked, knocked_size); sent_size = knocked_size; sends = 0; deliver(1);
    CHECK(sends == 0 && (g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
    CHECK(!memcmp(&g_gun.guns[0].pos, &host_at, sizeof(host_at)));
    CHECK(!memcmp(&g_gun.weapons[0].projectile->speed, &host_flight.speed, sizeof(coord3d)));
    CHECK(!memcmp(&g_gun.weapons[0].projectile->mtx, &host_flight.mtx, sizeof(Mtxf)));
    CHECK(g_gun.weapons[0].projectile->flags == host_flight.flags);
    CHECK(g_gun.weapons[0].projectile->ownerprop == NULL && g_gun.weapons[0].projectile->unk90 == 1);
    /* its flight ends a little off the host's; the host's word of where its own came to
     * rest after the knock: this one slides there, as after the drop */
    restHere(250);
    {
        CoopGun rest;
        memset(&rest, 0, sizeof(rest));
        rest.slot = 7; rest.pos[0] = 260; rest.pos[1] = -101.25f; rest.pos[2] = 456.75f;
        rest.rot[0] = rest.rot[4] = rest.rot[8] = 1;
        coopSendGun(0, NET_COOP_GUN_REST, &rest, NULL); deliver(1);
    }
    coopGunClientTick(); CHECK(g_gun.guns[0].pos.x == 250);
    g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 260);

    /* the client shoots: it asks the host and its copy waits for the host's knock */
    coopGunReset(); g_GlobalTimer = 100; CHECK(dropGun(0, ITEM_AK47)); restHere(200); sends = 0;
    CHECK(gevrCoopGuardGunShot(obj, dir, 1) == 1);
    CHECK(sends == 1 && sent[7] == 1 && sentOp() == NET_COOP_GUN_SHOT && sentGun(7, 0) && sent_size == 24);
    CHECK(!(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && g_gun.guns[0].pos.x == 200);
    memcpy(knocked, sent, sent_size); knocked_size = sent_size;
    /* the host's screen played that shot as a teammate's: nothing; then the word comes */
    is_host = 1; local_slot = 0; coopGunReset(); CHECK(dropGun(1, ITEM_AK47)); restHere(200); coopGunHostTick();
    sends = 0; CHECK(gevrCoopGuardGunShot(obj, dir, 1) == 1 && sends == 0);
    memcpy(sent, knocked, knocked_size); sent_size = knocked_size; deliver(0);
    CHECK(sends == 1 && sent[7] == 0 && sentOp() == NET_COOP_GUN_KNOCKED && sentGun(7, 0));
    CHECK(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE);
    CHECK(fabsf(g_gun.weapons[0].projectile->speed.x - 3.3333333f * dir[0]) < 1e-4f);
    /* a word with no direction, or from the host's own address, knocks nothing */
    {
        struct netbuf b = { .data = sent, .size = sizeof(sent) };
        restHere(200);
        coopHeaderSlot(&b, NET_MSG_COOP_GUN, 1);
        netbufWriteU8(&b, NET_COOP_GUN_SHOT); netbufWriteS16(&b, 7); netbufWriteU8(&b, 0);
        for (int i = 0; i < 3; i++) netbufWriteF32(&b, bad[i]);
        sent_size = b.wp; sends = 0; deliver(0);
        CHECK(sends == 0 && !(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
        memcpy(sent, knocked, knocked_size); sent_size = knocked_size; deliver(1);
        CHECK(sends == 0 && !(g_gun.weapons[0].runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
    }
    /* not a gun the party shares (no host slot for its guard): the game's own knock */
    is_host = 0; local_slot = 1; coopGunReset(); reset(); initGuard(&g_gun, 1, 1, ACT_DIE); guard_host_slot = -1;
    propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g_gun.guns[0]));
    sends = 0; CHECK(gevrCoopGuardGunShot(obj, dir, 1) == 0 && sends == 0);
    guard_host_slot = -1; g_GlobalTimer = 0;
    return 0;
}

/* keys, documents, gadgets and the Golden Gun keep their own paths; Horde's and
 * solo's guns are not named at all */
EXPORT int test_coop_guard_gun_items(void) {
    static const ITEM_IDS other[] = { ITEM_KEYYALE, ITEM_KEYBOLT, ITEM_KEYCARD, ITEM_DATTAPE, ITEM_DOORDECODER,
                                      ITEM_BOMBDEFUSER, ITEM_GOLDENGUN, ITEM_REMOTEMINE, ITEM_WATCHLASER };
    static const ITEM_IDS guns[] = { ITEM_KNIFE, ITEM_WPPK, ITEM_AK47, ITEM_SNIPERRIFLE, ITEM_ROCKETLAUNCH, ITEM_TASER };
    is_host = 0; local_slot = 1;
    for (unsigned i = 0; i < sizeof(other) / sizeof(other[0]); i++) {
        coopGunReset(); sends = 0; CHECK(dropGun(1, other[i]));
        CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 0 && sends == 0);
    }
    for (unsigned i = 0; i < sizeof(guns) / sizeof(guns[0]); i++) {
        coopGunReset(); sends = 0; CHECK(dropGun(1, guns[i]));
        CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 1 && sends == 1);
    }
    coopGunReset(); sends = 0; reset(); horde = 1; initGuard(&g_gun, 1, 1, ACT_DIE); guard_host_slot = 7;
    propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g_gun.guns[0]));
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 0 && sends == 0); horde = 0;
    coopGunReset(); sends = 0; reset(); initGuard(&g_gun, 1, 1, ACT_DIE); guard_host_slot = -1;
    propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g_gun.guns[0]));
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 0 && sends == 0);
    return 0;
}

/*
 * #377: the weapon pool. A full pool frees a gun lying on the floor, an off-screen one
 * first, and each machine's pool is its own, so each freed a different one: a gun the
 * party shares vanished from one screen only, and its record then named whatever gun
 * the pool put in that slot next (a REST for one guard's gun moved another's).
 */
static PropRecord pool_props[MAX_WEAPON_SLOTS], pool_holder, setup_prop;
static Model pool_models[MAX_WEAPON_SLOTS];
static struct { WeaponObjRecord pickup; PropDefHeaderRecord end; } setup_defs;
/* every slot holds a gun; those below held are in a hand */
static void poolFill(int held) {
    memset(g_WeaponSlots, 0, sizeof(g_WeaponSlots)); memset(pool_props, 0, sizeof(pool_props));
    for (int i = 0; i < MAX_WEAPON_SLOTS; i++) {
        WeaponObjRecord *w = &g_WeaponSlots[i]; PropRecord *p = &pool_props[i];
        w->prop = p; w->type = PROPDEF_COLLECTABLE; w->weaponnum = ITEM_AK47; w->timer = -1;
        w->model = &pool_models[i];
        p->type = PROP_TYPE_WEAPON; p->weapon = w; p->flags = PROPFLAG_ONSCREEN;
        if (i < held) p->parent = &pool_holder;
    }
    g_NextWeaponSlot = 0;
    memset(&setup_defs, 0, sizeof(setup_defs)); memset(&setup_prop, 0, sizeof(setup_prop));
    g_CurrentSetup.propDefs = NULL;
}
/* slot i: the gun guard 7 dropped from its right hand, lying off screen */
static void poolShare(int i) {
    pool_props[i].parent = NULL; pool_props[i].flags = 0; guard_host_slot = 7;
    g_gun.chr.weapons_held[GUNRIGHT] = &pool_props[i];   /* objDrop asks while it is still held */
    gevrCoopGuardDropped(&g_gun.chr, &pool_props[i], DROPTYPE_DEFAULT);
    g_gun.chr.weapons_held[GUNRIGHT] = NULL;
}

EXPORT int test_coop_shared_gun_not_evicted(void) {
    WeaponObjRecord *got;
    is_host = 0; local_slot = 1; coopGunReset(); reset(); initGuard(&g_gun, 0, 0, ACT_DIE);
    /* a hand-held gun everywhere but two: a gun only this machine has, on screen, and
     * the party's, off screen; and a setup pickup on the floor, off screen */
    poolFill(MAX_WEAPON_SLOTS - 2); poolShare(MAX_WEAPON_SLOTS - 1);
    pool_props[MAX_WEAPON_SLOTS - 2].parent = NULL;
    setup_defs.pickup.type = PROPDEF_COLLECTABLE; setup_defs.pickup.prop = &setup_prop;
    setup_prop.type = PROP_TYPE_WEAPON; setup_prop.weapon = &setup_defs.pickup;
    setup_defs.end.type = PROPDEF_END;
    CHECK((char *)&setup_defs.end - (char *)&setup_defs.pickup == sizeof(WeaponObjRecord));
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *)&setup_defs;
    sends = 0; freed = 0;
    got = weaponCreate(FALSE, FALSE, NULL);
    CHECK(got == &g_WeaponSlots[MAX_WEAPON_SLOTS - 2]);   /* this machine's own gun goes */
    CHECK(freed == 1 && sends == 0 && setup_defs.pickup.prop == &setup_prop);
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_WeaponSlots[MAX_WEAPON_SLOTS - 1], 1) == 1);   /* still the party's */

    /* nothing else to free: the party's gun goes, from every screen */
    coopGunReset(); poolFill(MAX_WEAPON_SLOTS - 1); poolShare(MAX_WEAPON_SLOTS - 1);
    sends = 0; freed = 0;
    got = weaponCreate(FALSE, FALSE, NULL);
    CHECK(got == &g_WeaponSlots[MAX_WEAPON_SLOTS - 1] && freed == 1);
    CHECK(sends == 1 && sent[7] == 1 && sentOp() == NET_COOP_GUN_TAKEN && sentGun(7, 0));
    CHECK(gevrCoopGuardGunShot((ObjectRecord *)got, (const f32[3]){1, 0, 0}, 1) == 0);   /* no record names the slot now */
    {   /* the host: its copy goes too, and the word goes on */
        u8 word[64]; unsigned size = sent_size; memcpy(word, sent, size);
        is_host = 1; local_slot = 0; coopGunReset(); CHECK(dropGun(1, ITEM_AK47)); sends = 0;
        memcpy(sent, word, size); sent_size = size; deliver(0);
        CHECK(freed == 1 && !(g_gun.guns[0].flags & PROPFLAG_ENABLED) && sends == 1);
    }
    is_host = 0; local_slot = 1; guard_host_slot = -1; g_CurrentSetup.propDefs = NULL;
    return 0;
}

EXPORT int test_coop_freed_gun_forgets_its_record(void) {
    WeaponObjRecord *w = &g_WeaponSlots[3];
    CoopGun rest;
    is_host = 0; local_slot = 1; coopGunReset(); reset(); initGuard(&g_gun, 0, 0, ACT_DIE);
    poolFill(0); poolShare(3);
    /* this machine's copy is freed (a pickup, a full pool), and the pool gives its slot to
     * another KF7, which comes to lie on the floor */
    objFreePermanently((ObjectRecord *)w, 1);
    pool_props[3].pos = (coord3d){40, 0, 40}; pool_props[3].flags = PROPFLAG_ENABLED;
    w->runtime_bitflags = 0;
    /* the host says where guard 7's gun lies: that other gun stays where it is */
    memset(&rest, 0, sizeof(rest));
    rest.slot = 7; rest.pos[0] = 500; rest.rot[0] = rest.rot[4] = rest.rot[8] = 1;
    coopSendGun(0, NET_COOP_GUN_REST, &rest, NULL); deliver(1);
    g_GlobalTimer += COOP_GUN_GLIDE_TICKS * 2; coopGunClientTick(); coopGunClientTick();
    CHECK(pool_props[3].pos.x == 40);
    CHECK(gevrCoopGuardGunShot((ObjectRecord *)w, (const f32[3]){1, 0, 0}, 1) == 0);
    /* a pickup frees its copy before it says so: still told as taken, once */
    coopGunReset(); poolFill(0); poolShare(4); sends = 0;
    objFreePermanently((ObjectRecord *)&g_WeaponSlots[4], 1);
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_WeaponSlots[4], 1) == 1 && sends == 1);
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_WeaponSlots[4], 1) == 0);
    guard_host_slot = -1; g_GlobalTimer = 0;
    return 0;
}

/*
 * #377: a living guard's drop (a surrender, a hit, a script's AI_DropObject or
 * AI_ChrDropAllHeldItems) ran on the host only: objDrop named only a dying guard's
 * gun, and a client, seeing the hand empty, freed its copy. Now it drops on every
 * screen as the same gun; a gun put away makes no floor gun.
 */
EXPORT int test_coop_live_guard_drop(void) {
    static const DROPTYPE types[] = { DROPTYPE_SURRENDER, DROPTYPE_DEFAULT };
    for (unsigned t = 0; t < sizeof(types) / sizeof(types[0]); t++) {
        u8 fly[192]; unsigned fly_size;
        coord3d start, speed;
        /* the host: a standing guard surrenders, or a script drops its gun */
        is_host = 1; local_slot = 0; coopGunReset(); reset(); g_GlobalTimer = 100;
        initGuard(&g_gun, 1, 1, ACT_STAND); guard_host_slot = 7; sends = 0;
        propobjSetDropped(&g_gun.guns[0], types[t]); g_gun.chr.hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
        tickDrops(&g_gun.chr);
        CHECK(!g_gun.chr.weapons_held[0] && activeCount() == 1);
        CHECK(sends == 1 && sentOp() == NET_COOP_GUN_FLY && sentGun(7, 0));
        fly_size = sent_size; memcpy(fly, sent, fly_size);
        start = g_gun.guns[0].pos; speed = g_gun.weapons[0].projectile->speed;

        /* a client hears the hand is empty first: the gun stays in it until the throw */
        is_host = 0; local_slot = 1; coopGunReset(); reset(); g_GlobalTimer = 100;
        initGuard(&g_gun, 1, 0, ACT_STAND); guard_of_slot = &g_gun.chr;
        syncHands(&g_gun.chr, 0, 0);
        CHECK(g_gun.chr.weapons_held[0] == &g_gun.guns[0] && freed == 0);
        g_GlobalTimer += 2; coopGunClientTick(); syncHands(&g_gun.chr, 0, 0);
        CHECK(g_gun.chr.weapons_held[0] == &g_gun.guns[0] && freed == 0);
        memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(1);
        CHECK(g_gun.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS);
        tickDrops(&g_gun.chr);
        /* it drops, and flies from the host's throw: the same gun on both screens */
        CHECK(!g_gun.chr.weapons_held[0] && activeCount() == 1 && freed == 0);
        CHECK(!memcmp(&g_gun.guns[0].pos, &start, sizeof(start)));
        CHECK(!memcmp(&g_gun.weapons[0].projectile->speed, &speed, sizeof(speed)));
        g_GlobalTimer += 60; coopGunClientTick(); CHECK(freed == 0);
        sends = 0; g_gun.weapons[0].prop = NULL;
        CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&g_gun.weapons[0], 1) == 1 && sends == 1);   /* the party's */

        /* the throw first: the gun drops at once, and the empty hand changes nothing */
        coopGunReset(); reset(); g_GlobalTimer = 100;
        initGuard(&g_gun, 1, 0, ACT_STAND); guard_of_slot = &g_gun.chr;
        memcpy(sent, fly, fly_size); sent_size = fly_size; deliver(1);
        tickDrops(&g_gun.chr); syncHands(&g_gun.chr, 0, 0);
        CHECK(!g_gun.chr.weapons_held[0] && activeCount() == 1 && freed == 0);
        CHECK(!memcmp(&g_gun.guns[0].pos, &start, sizeof(start)));
    }
    /* put away on the host: no throw comes, and the gun goes after half a second; no floor gun */
    is_host = 0; local_slot = 1; coopGunReset(); reset(); g_GlobalTimer = 100;
    initGuard(&g_gun, 1, 0, ACT_STAND); guard_host_slot = 7; guard_of_slot = &g_gun.chr;
    syncHands(&g_gun.chr, 0, 0); coopGunClientTick();
    CHECK(freed == 0 && g_gun.chr.weapons_held[0]);
    g_GlobalTimer += COOP_GUN_LETGO_TICKS + 1; coopGunClientTick();
    CHECK(freed == 1 && !g_gun.chr.weapons_held[0] && allocations == 0 && activeCount() == 0);
    /* a gun it may not drop, or a key in its hand: gone at once, as before */
    reset(); initGuard(&g_gun, 1, 0, ACT_STAND); g_gun.weapons[0].flags |= PROPFLAG_AIUNDROPPABLE;
    syncHands(&g_gun.chr, 0, 0); CHECK(freed == 1 && allocations == 0);
    reset(); initGuard(&g_gun, 1, 0, ACT_STAND); g_gun.weapons[0].weaponnum = ITEM_KEYCARD;
    syncHands(&g_gun.chr, 0, 0); CHECK(freed == 1 && allocations == 0);
    /* a guard's grenade throw is not a gun for the party (NET_MSG_COOP_SHOT is its path) */
    is_host = 1; local_slot = 0; coopGunReset(); reset(); initGuard(&g_gun, 1, 1, ACT_STAND); sends = 0;
    g_gun.weapons[0].weaponnum = ITEM_GRENADE;
    propobjSetDropped(&g_gun.guns[0], DROPTYPE_THROWGRENADE); g_gun.chr.hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
    tickDrops(&g_gun.chr); CHECK(sends == 0 && activeCount() == 1);
    is_host = 0; local_slot = 1; guard_host_slot = -1; guard_of_slot = NULL; g_GlobalTimer = 0;
    return 0;
}

/*
 * #379: a key or a keycard a guard carried never showed on a client. The host's guard
 * drops what it carries (chrDropItems: its death, its surrender, a script); a client
 * runs no guard AI, so its guard kept the key, out of sight and out of reach, until its
 * body went with it. Now the host's drop is said for the setup object (its index, as a
 * pickup is) and the client's guard lets go of its copy, which flies the host's throw
 * and lies where the host's does; taking it stays the setup pickup's (NET_OBJECT_PICKUP).
 */
typedef struct { WeaponObjRecord obj; PropRecord prop; Model model; Mtxf held; } Carried;
static Carried carried[2];
/* the guard's key (setup object 40) and keycard (41), carried, not held */
static void carry(Guard *g, int onscreen) {
    memset(carried, 0, sizeof(carried));
    for (int i = 0; i < 2; i++) {
        Carried *c = &carried[i];
        c->obj.type = i ? PROPDEF_COLLECTABLE : PROPDEF_KEY;
        c->obj.weaponnum = i ? ITEM_KEYCARD : 0;
        c->obj.prop = &c->prop; c->obj.model = &c->model;
        c->prop.type = i ? PROP_TYPE_WEAPON : PROP_TYPE_OBJ; c->prop.obj = (ObjectRecord *)&c->obj;
        c->model.scale = 1; c->model.render_pos = (RenderPosView *)&c->held; c->model.attachedto_objinst = &g->attachment;
        matrix_4x4_set_identity(&c->held);
        if (onscreen) {   /* the host sees it: it starts from the guard's body, not its feet */
            coord3d at = {50.0f + i, 10, 60};
            matrix_4x4_set_position(&at, &c->held); c->prop.flags = PROPFLAG_ONSCREEN;
        }
        chrpropReparent(&c->prop, &g->guard);
        setup_objs[i] = (ObjectRecord *)&c->obj;
    }
}
/* the logged packet that is op for setup object index (of type), -1 none */
static int item_sent(int index, int type, int op) {
    for (unsigned n = 0; n < sends && n < 8; n++) {
        struct netbuf b = { .data = sent_log[n], .size = sent_log_size[n] };
        netbufStartRead(&b); b.rp = 8;
        int o = netbufReadU8(&b), i = netbufReadS16(&b), t = netbufReadU8(&b);
        if (!b.error && o == (op | NET_COOP_GUN_ITEM) && i == index && t == type) return (int)n;
    }
    return -1;
}
static void deliverLogged(int n, int from_host) {
    memcpy(sent, sent_log[n], sent_log_size[n]); sent_size = sent_log_size[n]; deliver(from_host);
}
EXPORT int test_coop_guard_key_drop(void) {
    static const int types[2] = { PROPDEF_KEY, PROPDEF_COLLECTABLE };
    u8 fly[2][192], rest[2][96]; unsigned fly_size[2], rest_size[2];
    coord3d start[2], speed[2];
    /* the host: the guard dies and drops what it carries */
    is_host = 1; local_slot = 0; coopGunReset(); reset(); g_GlobalTimer = 100;
    initGuard(&g_gun, 0, 1, ACT_DIE); guard_host_slot = 7; carry(&g_gun, 1); sends = 0;
    chrDropItems(&g_gun.chr); tickDrops(&g_gun.chr);
    CHECK(activeCount() == 2 && !g_gun.guard.child && sends == 2);
    for (int i = 0; i < 2; i++) {
        int n = item_sent(40 + i, types[i], NET_COOP_GUN_FLY);
        CHECK(n >= 0);   /* its throw, by its setup index and type */
        memcpy(fly[i], sent_log[n], sent_log_size[n]); fly_size[i] = sent_log_size[n];
        start[i] = carried[i].prop.pos; speed[i] = carried[i].obj.projectile->speed;
    }
    /* where each comes to rest */
    sends = 0;
    for (int i = 0; i < 2; i++) {
        carried[i].obj.runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
        carried[i].prop.pos = (coord3d){300.0f + i, -50, 200};
    }
    coopGunHostTick();
    CHECK(sends == 2);
    for (int i = 0; i < 2; i++) {
        int n = item_sent(40 + i, types[i], NET_COOP_GUN_REST);
        CHECK(n >= 0);
        memcpy(rest[i], sent_log[n], sent_log_size[n]); rest_size[i] = sent_log_size[n];
    }

    /* the client: its guard dies too, and still carries both (the report) */
    is_host = 0; local_slot = 1; coopGunReset(); reset(); g_GlobalTimer = 100;
    initGuard(&g_gun, 0, 0, ACT_DIE); guard_of_slot = &g_gun.chr; carry(&g_gun, 0);
    syncHands(&g_gun.chr, 0, 0); tickDrops(&g_gun.chr);
    CHECK(carried[0].prop.parent == &g_gun.guard && carried[1].prop.parent == &g_gun.guard);
    for (int i = 0; i < 2; i++) { memcpy(sent, fly[i], fly_size[i]); sent_size = fly_size[i]; deliver(1); }
    CHECK(g_gun.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS);
    tickDrops(&g_gun.chr);
    for (int i = 0; i < 2; i++) {   /* in the world, from the host's throw */
        CHECK(start[i].x == 50.0f + i);
        CHECK(!carried[i].prop.parent && (carried[i].prop.flags & PROPFLAG_ENABLED));
        CHECK(!memcmp(&carried[i].prop.pos, &start[i], sizeof(coord3d)));
        CHECK(!memcmp(&carried[i].obj.projectile->speed, &speed[i], sizeof(coord3d)));
    }
    /* each lands a little off, then slides to where the host's lies */
    for (int i = 0; i < 2; i++) {
        carried[i].obj.runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
        carried[i].prop.pos = (coord3d){290, -50, 200};
        memcpy(sent, rest[i], rest_size[i]); sent_size = rest_size[i]; deliver(1);
    }
    coopGunClientTick(); g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick();
    for (int i = 0; i < 2; i++) CHECK(carried[i].prop.pos.x == 300.0f + i && carried[i].prop.pos.y == -50);
    /* taking one is the setup pickup's word (NET_OBJECT_PICKUP by index), not a gun's */
    sends = 0; CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&carried[1].obj, 1) == 0 && sends == 0);
    /* where that frees the copy, nothing more moves it */
    objFreePermanently((ObjectRecord *)&carried[1].obj, 1);
    carried[1].prop.pos.x = 7;
    carried[1].prop.flags = 0; carried[1].obj.prop = NULL;   /* objFree's */
    memcpy(sent, rest[1], rest_size[1]); sent_size = rest_size[1]; deliver(1);
    g_GlobalTimer += COOP_GUN_GLIDE_TICKS * 2; coopGunClientTick();
    CHECK(carried[1].prop.pos.x == 7);
    /* only the host's word; a type that is not the object's drops nothing */
    coopGunReset(); reset(); initGuard(&g_gun, 0, 0, ACT_DIE); guard_of_slot = &g_gun.chr; carry(&g_gun, 0);
    memcpy(sent, fly[0], fly_size[0]); sent_size = fly_size[0]; deliver(0);
    CHECK(!(g_gun.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS) && carried[0].prop.parent);
    memcpy(sent, fly[0], fly_size[0]); sent_size = fly_size[0]; sent[11] = PROPDEF_ARMOUR; deliver(1);
    CHECK(!(g_gun.chr.hidden & CHRHIDDEN_DROP_HELD_ITEMS) && carried[0].prop.parent);
    memset(setup_objs, 0, sizeof(setup_objs)); guard_host_slot = -1; guard_of_slot = NULL; g_GlobalTimer = 0;
    return 0;
}

/*
 * #377: a setup pickup on the floor (a gun, armour, a magazine, a key), shot. objBounce
 * threw it on the shooter's screen only, with its own random numbers. Now, as a guard's
 * gun: the host knocks its copy and every copy flies that knock, rests where the host's
 * does, and a teammate's shot played on another screen moves nothing there. Taking it
 * is still the setup pickup's word.
 */
static Carried *lying(int i, f32 x) {   /* setup object 40 + i lies on the floor at x */
    Carried *c = &carried[i];
    memset(c, 0, sizeof(*c));
    c->obj.type = i ? PROPDEF_ARMOUR : PROPDEF_KEY;
    c->obj.prop = &c->prop; c->obj.model = &c->model; c->model.scale = 1;
    c->prop.type = PROP_TYPE_OBJ; c->prop.obj = (ObjectRecord *)&c->obj; c->prop.flags = PROPFLAG_ENABLED;
    c->prop.pos = (coord3d){x, -50, 200};
    matrix_4x4_set_identity(&c->obj.mtx);
    setup_objs[i] = (ObjectRecord *)&c->obj;
    return c;
}
EXPORT int test_coop_pickup_shot(void) {
    const f32 dir[3] = {0.6f, 0.0f, -0.8f};
    for (int i = 0; i < 2; i++) {
        u8 shot[64], knocked[192]; unsigned shot_size, knocked_size;
        Carried *c; Projectile flight; coord3d at;
        int type = i ? PROPDEF_ARMOUR : PROPDEF_KEY;
        /* the client shoots it: it asks the host, and its own copy does not move yet */
        is_host = 0; local_slot = 1; coopGunReset(); reset(); g_GlobalTimer = 100;
        c = lying(i, 200); sends = 0;
        CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 1) == 1);
        CHECK(sends == 1 && sent[7] == 1 && item_sent(40 + i, type, NET_COOP_GUN_SHOT) == 0);
        CHECK(!(c->obj.runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && c->prop.pos.x == 200);
        shot_size = sent_size; memcpy(shot, sent, shot_size);
        /* the host: its screen played that shot as a teammate's (nothing), then the word comes */
        is_host = 1; local_slot = 0; coopGunReset(); reset(); c = lying(i, 200);
        sends = 0; CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 1) == 1 && sends == 0);
        CHECK(!(c->obj.runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
        memcpy(sent, shot, shot_size); sent_size = shot_size; deliver(0);
        CHECK(sends == 1 && sent[7] == 0 && item_sent(40 + i, type, NET_COOP_GUN_KNOCKED) == 0);
        CHECK(c->obj.runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE);
        CHECK(fabsf(c->obj.projectile->speed.x - 3.3333333f * dir[0]) < 1e-4f && c->obj.projectile->ownerprop == NULL);
        flight = *c->obj.projectile; at = c->prop.pos;
        knocked_size = sent_size; memcpy(knocked, sent, knocked_size);
        /* it lands; the host says where, once */
        c->obj.runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE; c->prop.pos.x = 260;
        sends = 0; coopGunHostTick(); coopGunHostTick();
        CHECK(sends == 1 && item_sent(40 + i, type, NET_COOP_GUN_REST) == 0);
        {
            u8 rest[96]; unsigned rest_size = sent_size; memcpy(rest, sent, rest_size);
            /* the client's copy flies the same knock from the same place, then slides there */
            is_host = 0; local_slot = 1; coopGunReset(); reset(); c = lying(i, 200);
            memcpy(sent, knocked, knocked_size); sent_size = knocked_size; sends = 0; deliver(1);
            CHECK(sends == 0 && (c->obj.runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
            CHECK(!memcmp(&c->prop.pos, &at, sizeof(at)));
            CHECK(!memcmp(&c->obj.projectile->speed, &flight.speed, sizeof(coord3d)));
            CHECK(!memcmp(&c->obj.projectile->mtx, &flight.mtx, sizeof(Mtxf)));
            c->obj.runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE; c->prop.pos.x = 250;
            memcpy(sent, rest, rest_size); sent_size = rest_size; deliver(1);
            coopGunClientTick(); g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick();
            CHECK(c->prop.pos.x == 260 && c->prop.pos.y == -50);
        }
        /* still the setup's pickup: taking it is NET_OBJECT_PICKUP's word, not the gun path's */
        sends = 0; CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&c->obj, 1) == 0 && sends == 0);
        CHECK(c->obj.type == type && c->prop.obj == (ObjectRecord *)&c->obj);
    }
    /* not one the setup placed (no index here), or on a guard: the game's own knock */
    is_host = 0; local_slot = 1; coopGunReset(); reset();
    {
        Carried *c = lying(0, 200); setup_objs[0] = NULL; sends = 0;
        CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 1) == 0 && sends == 0);
        c = lying(0, 200); c->prop.parent = &pool_holder;
        CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 1) == 0 && sends == 0);
        c->prop.parent = NULL; c->obj.type = PROPDEF_DOOR;
        CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 1) == 0 && sends == 0);
    }
    memset(setup_objs, 0, sizeof(setup_objs)); g_GlobalTimer = 0;
    return 0;
}

/*
 * #377: a player who joins late, or comes back. Its guards' copies were never thrown
 * from the host's throw, never told where the host's came to rest or who took them:
 * its copies lay elsewhere, and guns already taken lay there again. The host's roster
 * now says where each one lies (NET_COOP_GUN_LIES) and which were taken (TAKEN),
 * to that player only.
 */
static int logged(int op, int guard, int hand, int to) {   /* the logged packet, -1 none */
    for (unsigned n = 0; n < sends && n < 8; n++) {
        struct netbuf b = { .data = sent_log[n], .size = sent_log_size[n] };
        netbufStartRead(&b); b.rp = 8;
        int o = netbufReadU8(&b), g = netbufReadS16(&b), h = netbufReadU8(&b);
        if (!b.error && o == op && g == guard && h == hand && sent_to[n] == to) return (int)n;
    }
    return -1;
}
EXPORT int test_coop_late_join_guns(void) {
    static Guard taken_guard;
    const f32 dir[3] = {1, 0, 0};
    u8 roster[8][192]; unsigned roster_size[8], count;
    int lies, gone, key;
    /* the host: guard 8's gun was taken, guard 7's lies at 123 -101 456, and a key a shot
     * knocked lies at 260 */
    is_host = 1; local_slot = 0; coopGunReset(); reset(); g_GlobalTimer = 100;
    initGuard(&taken_guard, 1, 1, ACT_DIE); guard_host_slot = 8;
    propobjSetDropped(&taken_guard.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&taken_guard.guns[0]));
    taken_guard.weapons[0].prop = NULL;
    CHECK(gevrCoopGuardGunTaken((ObjectRecord *)&taken_guard.weapons[0], 0) == 1);
    CHECK(dropGun(1, ITEM_AK47)); restHere(123); coopGunHostTick();
    {
        Carried *c = lying(0, 200);
        CHECK(gevrCoopGuardGunShot((ObjectRecord *)&c->obj, dir, 0) == 1);
        c->obj.runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE; c->prop.pos.x = 260; coopGunHostTick();
    }
    /* player 2 joins: its roster says so, to it alone */
    sends = 0; coopGunSendRoster(2);
    CHECK(sends == 3);
    lies = logged(NET_COOP_GUN_LIES, 7, 0, 2); gone = logged(NET_COOP_GUN_TAKEN, 8, 0, 2);
    key = logged(NET_COOP_GUN_LIES | NET_COOP_GUN_ITEM, 40, PROPDEF_KEY, 2);
    CHECK(lies >= 0 && gone >= 0 && key >= 0 && sent_log[lies][7] == 0);
    count = sends;
    for (unsigned n = 0; n < count; n++) { memcpy(roster[n], sent_log[n], sent_log_size[n]); roster_size[n] = sent_log_size[n]; }

    /* #446: once someone has the key, it lies nowhere for the joiner */
    key_taken = 40; sends = 0; coopGunSendRoster(2);
    CHECK(sends == 2 && logged(NET_COOP_GUN_LIES | NET_COOP_GUN_ITEM, 40, PROPDEF_KEY, 2) < 0);
    key_taken = -1;
    {
        CoopGun k = { .kind = COOP_GUN_ITEM, .slot = 40, .hand = PROPDEF_PROP };
        coopSendGunTo(2, 0, NET_COOP_GUN_TAKEN, &k, NULL);
        taken_before = 0; deliver(1);
        CHECK(!taken_before);                                   /* the host needs no telling */
        is_host = 0; local_slot = 2; deliver(0);
        CHECK(!taken_before);                                   /* nor does a teammate's word do */
        deliver(1);
        CHECK(taken_before == 40 && taken_before_type == PROPDEF_PROP);
        is_host = 1; local_slot = 0;
    }

    /* the joiner, three ways its guard 7 may be: gone (its body went), still holding the
     * gun, or the gun on its floor somewhere else. Each way it lies where the host's does */
    for (int way = 0; way < 3; way++) {
        is_host = 0; local_slot = 2; coopGunReset(); reset(); g_GlobalTimer = 5000; makes = 0;
        initGuard(&g_gun, way ? 1 : 0, 0, ACT_DEAD); guard_host_slot = 7;   /* gone: nothing in its hand here */
        guard_of_slot = way == 0 ? NULL : &g_gun.chr;
        if (way == 2) {   /* its own drop, its own throw, landed short */
            propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g_gun.guns[0]));
            restHere(100);
        }
        lying(0, 200);
        memcpy(sent, roster[lies], roster_size[lies]); sent_size = roster_size[lies]; deliver(1);
        memcpy(sent, roster[key], roster_size[key]); sent_size = roster_size[key]; deliver(1);
        g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick(); g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick();
        {
            WeaponObjRecord *copy = way == 0 ? &made : &g_gun.weapons[0];
            CHECK(makes == (way == 0));
            CHECK(copy->prop->pos.x == 123 && copy->prop->pos.y == -101.25f && copy->prop->pos.z == 456.75f);
            CHECK(!copy->prop->parent && (copy->prop->flags & PROPFLAG_ENABLED) && !g_gun.chr.weapons_held[0]);
            CHECK(carried[0].prop.pos.x == 260);
            sends = 0; copy->prop = NULL;   /* the joiner takes it: the party's gun */
            CHECK(gevrCoopGuardGunTaken((ObjectRecord *)copy, 2) == 1 && sends == 1);
        }
    }
    /* guard 8's gun, taken before the join: the joiner's copy goes as it drops, or at once */
    for (int way = 0; way < 2; way++) {
        is_host = 0; local_slot = 2; coopGunReset(); reset(); g_GlobalTimer = 5000;
        initGuard(&g_gun, 1, 0, ACT_DIE); guard_host_slot = 8; guard_of_slot = &g_gun.chr;
        if (way) { propobjSetDropped(&g_gun.guns[0], DROPTYPE_DEFAULT); CHECK(objDrop(&g_gun.guns[0])); }
        memcpy(sent, roster[gone], roster_size[gone]); sent_size = roster_size[gone]; deliver(1);
        if (!way) { syncHands(&g_gun.chr, 0, 0); tickDrops(&g_gun.chr); }
        CHECK(freed == 1 && !(g_gun.guns[0].flags & PROPFLAG_ENABLED));
    }
    /* only the host's word; a gun's item that is no gun makes nothing */
    is_host = 0; local_slot = 2; coopGunReset(); reset(); makes = 0; guard_host_slot = 7; guard_of_slot = NULL;
    memcpy(sent, roster[lies], roster_size[lies]); sent_size = roster_size[lies]; deliver(0);
    CHECK(makes == 0);
    memcpy(sent, roster[lies], roster_size[lies]); sent_size = roster_size[lies]; sent[sent_size - 1] = ITEM_KEYCARD; deliver(1);
    CHECK(makes == 0);
    memset(setup_objs, 0, sizeof(setup_objs)); is_host = 0; local_slot = 1; guard_host_slot = -1; g_GlobalTimer = 0;
    return 0;
}

/*
 * #380: "walk over a gun several times and the client won't pick it up". A client's
 * copy of a shared gun is put in place by gevrCoopGunPlace (its slide to the host's
 * place, the host's throw), and objTickPlayer takes a pickup only if the walk from the
 * player's floor tile to it ends on the gun's own tile. The copy's tile was found by a
 * search down from the slide's point: sliding up a step, the point is below the step,
 * no tile was found, and the copy kept the one it left: a player at its feet could not
 * pick it up. The tile is now the one a walk reaches.
 */
static void standAt(f32 x, f32 y) {
    player.pos = (coord3d){x, y, 0}; player.stan = floorAt(x);
}
EXPORT int test_coop_shared_gun_pickup(void) {
    CoopGun rest;
    floor_model = 1; floor_tiles[0].room = 1; floor_tiles[1].room = 2;
    memset(&the_player, 0, sizeof(the_player)); the_player.magnetattracttime = -1;
    g_CurrentPlayer = &the_player; g_playerPointers[1] = &the_player; the_player.prop = &player;
    /* the client's copy lands on the low floor, short of the host's, which lies on the step */
    is_host = 0; local_slot = 1; coopGunReset(); g_GlobalTimer = 100;
    CHECK(dropGun(0, ITEM_AK47));
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    g_gun.guns[0].pos = g_gun.weapons[0].runtime_pos = (coord3d){-30, 4, 0}; g_gun.guns[0].stan = &floor_tiles[0];
    memset(&rest, 0, sizeof(rest));
    rest.slot = 7; rest.pos[0] = 40; rest.pos[1] = 24; rest.rot[0] = rest.rot[4] = rest.rot[8] = 1;
    coopSendGun(0, NET_COOP_GUN_REST, &rest, NULL); deliver(1);
    coopGunClientTick();                                  /* the slide begins where it lies */
    CHECK(g_gun.guns[0].stan == &floor_tiles[0]);
    g_GlobalTimer += COOP_GUN_GLIDE_TICKS / 2; coopGunClientTick();
    /* half way: over the step's edge, at the player's feet */
    CHECK(g_gun.guns[0].pos.x > 0 && g_gun.guns[0].pos.x < 40 && g_gun.guns[0].pos.y < 20);
    CHECK(g_gun.guns[0].stan == &floor_tiles[1]);
    standAt(g_gun.guns[0].pos.x + 5, 20); picked = 0;
    CHECK(objTickPlayer(&g_gun.guns[0]) == TICKOP_FREE && picked == 1);
    /* settled at the host's place */
    g_GlobalTimer += COOP_GUN_GLIDE_TICKS; coopGunClientTick();
    CHECK(g_gun.guns[0].pos.x == 40 && g_gun.guns[0].stan == &floor_tiles[1]);
    standAt(35, 20); picked = 0;
    CHECK(objTickPlayer(&g_gun.guns[0]) == TICKOP_FREE && picked == 1);
    /* the host's throw flies a copy from where the host's started, its tile the walk's */
    coopGunReset(); g_GlobalTimer = 100; CHECK(dropGun(0, ITEM_AK47));
    g_gun.guns[0].stan = &floor_tiles[0];
    {
        f32 at[3] = {12, 10, 0}, zero[9] = {0}, id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        gevrCoopGunFly((ObjectRecord *)&g_gun.weapons[0], at, id, zero, zero, id, 0, 0, 0);
        CHECK(g_gun.guns[0].stan == &floor_tiles[1]);
    }
    /* a refusal near the player is told once in a while, naming the check: out of reach */
    coopGunReset(); g_GlobalTimer = 100; CHECK(dropGun(0, ITEM_AK47));
    g_gun.weapons[0].runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    g_gun.guns[0].pos = g_gun.weapons[0].runtime_pos = (coord3d){30, 24, 0}; g_gun.guns[0].stan = &floor_tiles[1];
    standAt(-90, 0); coop_logs = 0; picked = 0;   /* 1.2 m away: near, but out of reach */
    CHECK(objTickPlayer(&g_gun.guns[0]) == TICKOP_NONE && picked == 0 && coop_logs == 1);
    CHECK(objTickPlayer(&g_gun.guns[0]) == TICKOP_NONE && coop_logs == 1);
    g_GlobalTimer += COOP_PICKUP_LOG_TICKS; objTickPlayer(&g_gun.guns[0]); CHECK(coop_logs == 2);
    standAt(-300, 0); g_GlobalTimer += COOP_PICKUP_LOG_TICKS; objTickPlayer(&g_gun.guns[0]); CHECK(coop_logs == 2);
    floor_model = 0; g_CurrentPlayer = NULL; g_playerPointers[1] = NULL; guard_host_slot = -1; g_GlobalTimer = 0;
    player.pos = (coord3d){0, 0, 0}; player.stan = NULL;
    return 0;
}
