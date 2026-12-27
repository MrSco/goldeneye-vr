/* Co-op: a list's guard takes a setup object (AI_ChrEquipObject), on every screen.
 * The production AI cases, chrai.c's chraiEquipObject and net_coop.c's equip
 * section, with the game's netbuf; the world around them is stubbed: two worlds
 * (the host's and a teammate's), each with Facility's decoder and Dr. Doak. */
#include "net_core.h"
#include "net_protocol.h"
#include "net/netbuf.h"
#include "aicommands2.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/loadobjectmodel.h"
#include "game/objective_status.h"
#include "game/propobj.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }
#define COOP_LOG(...) ((void)0)
#define COOP_MAX_SLOTS 512

struct stagesetup g_CurrentSetup;
static PropDefHeaderRecord setup_end = { .type = PROPDEF_END };

#define DECODER 376   /* Facility's door decoder: its setup index */
#define DOAK 35       /* Dr. Doak's host slot */
#define TAG 0
typedef struct {
    WeaponObjRecord decoder;
    PropRecord decoder_prop;
    Model doak_model;
    ChrRecord doak;
    PropRecord doak_prop;
    int doak_made;            /* the teammate's copy: its spawn has been made here */
    WeaponObjRecord copy;     /* a decoder the guard's state made in its hand (coopSyncHand) */
    PropRecord copy_prop;
    PropRecord player_prop;   /* this screen's player */
    int copy_freed, deregistered, delisted, disabled, detached, dropped;
} World;
static World host_world, team_world;
static World *w = &host_world;

static void world_reset(World *x, int concealed)
{
    memset(x, 0, sizeof(*x));
    x->decoder.type = PROPDEF_COLLECTABLE;
    x->decoder.weaponnum = ITEM_DOORDECODER;
    x->decoder.flags = concealed ? PROPFLAG_CONCEAL_GUN : 0;
    x->decoder.prop = &x->decoder_prop;
    x->decoder_prop.type = PROP_TYPE_WEAPON;
    x->decoder_prop.weapon = &x->decoder;
    x->decoder_prop.flags = PROPFLAG_ENABLED;
    x->doak.model = &x->doak_model;
    x->doak.chrnum = 0x4f;
    x->doak.bodynum = 7;
    x->doak.headnum = 30;
    x->doak.prop = &x->doak_prop;
    x->doak_prop.type = PROP_TYPE_CHR;
    x->doak_prop.chr = &x->doak;
    x->doak_made = 1;
    x->player_prop.type = PROP_TYPE_VIEWER;
}

/* ---- the game, as far as these need it ---- */
static int is_host = 1, coop_active = 1, local_slot;
static u64 now_us = 1000000;
static u8 last[64];
static unsigned last_len;
static int broadcasts, last_reliable, sent_to = -1, sends;
static int gun_messages, pickups_sent, picked_op, picked_tx;
static TICKOP pickup_op = TICKOP_FREE;   /* what the list's Bond's pickup returns (a tagged decoder: TICKOP_GIVETOPLAYER) */

int netGetLocalSlot(void) { return local_slot; }
bool netIsHost(void) { return is_host; }
int netCoopActive(void) { return coop_active; }
u64 sysGetMicroseconds(void) { return now_us; }
void netCoopBroadcast(const unsigned char *data, unsigned int size, int reliable)
{
    assert(size <= sizeof(last));
    memcpy(last, data, size);
    last_len = size;
    broadcasts++;
    last_reliable = reliable;
}
void netCoopSendTo(int slot, const unsigned char *data, unsigned int size)
{
    assert(size <= sizeof(last));
    memcpy(last, data, size);
    last_len = size;
    sent_to = slot;
    sends++;
}
ObjectRecord *setupGetPtrToCommandByIndex(s32 index)
{
    return index == DECODER ? (ObjectRecord *)&w->decoder : NULL;
}
int netSetupObjectIndex(ObjectRecord *obj)
{
    return obj == (ObjectRecord *)&host_world.decoder || obj == (ObjectRecord *)&team_world.decoder ? DECODER : -1;
}
int netCoopGuardHostSlot(struct ChrRecord *chr)
{
    return chr == &host_world.doak || chr == &team_world.doak ? DOAK : -1;
}
struct ChrRecord *netCoopGuardOfHostSlot(int hostslot)
{
    return hostslot == DOAK && w->doak_made ? &w->doak : NULL;
}
ObjectRecord *objFindByTagId(s32 tag) { return tag == TAG ? (ObjectRecord *)&w->decoder : NULL; }
ChrRecord *chrFindById(ChrRecord *self, s32 id) { return id == CHR_SELF || id == (u8)CHR_SELF ? self : NULL; }
TICKOP propPickupByPlayer(PropRecord *prop, bool showstring) { (void)prop; (void)showstring; return pickup_op; }
void chrpropDeregisterRooms(PropRecord *prop);
void chrpropDelist(PropRecord *prop);
void chrpropDisable(PropRecord *prop);
void chrpropReparent(PropRecord *child, PropRecord *host);
void objDetach(PropRecord *prop);
/* chrprop.c's, for these ops */
void propExecuteTickOperation(PropRecord *prop, TICKOP op)
{
    if (op == TICKOP_FREE && prop->obj) prop->obj->prop = NULL;
    if (op == TICKOP_DISABLE || op == TICKOP_GIVETOPLAYER) {
        chrpropDeregisterRooms(prop);
        chrpropDelist(prop);
        chrpropDisable(prop);
    }
    if (op == TICKOP_GIVETOPLAYER) {
        objDetach(prop);
        chrpropReparent(prop, &w->player_prop);   /* getCurrentPlayerProp() */
    }
}
void netSendHostObjectPickup(ObjectRecord *obj, int tickop)
{
    assert(obj == (ObjectRecord *)&w->decoder);
    pickups_sent++;
    picked_op = tickop;
}
static void coopReceiveGun(int slot, int from_host, struct netbuf *b) { (void)slot; (void)from_host; (void)b; gun_messages++; }

void chrpropDeregisterRooms(PropRecord *prop) { (void)prop; w->deregistered++; }
void chrpropDelist(PropRecord *prop) { (void)prop; w->delisted++; }
void chrpropDisable(PropRecord *prop) { prop->flags &= ~PROPFLAG_ENABLED; w->disabled++; }
void chrpropReparent(PropRecord *child, PropRecord *host)
{
    child->parent = host;
    child->prev = host->child;
    child->next = NULL;
    host->child = child;
}
void objDetach(PropRecord *prop)
{
    ChrRecord *chr = prop->parent && prop->parent->type == PROP_TYPE_CHR ? prop->parent->chr : NULL;
    w->detached++;
    if (chr && chr->weapons_held[GUNRIGHT] == prop) chr->weapons_held[GUNRIGHT] = NULL;
    if (chr && chr->weapons_held[GUNLEFT] == prop) chr->weapons_held[GUNLEFT] = NULL;
    if (prop->parent && prop->parent->child == prop) prop->parent->child = prop->prev;
    prop->parent = NULL;
}
/* propobj.c's: a gun not concealed goes in its hand if the hand is free, else it fails */
bool chrEquipWeapon(WeaponObjRecord *wep, ChrRecord *chr)
{
    GUNHAND hand = (wep->flags & PROPFLAG_WEAPON_LEFTHANDED) ? GUNLEFT : GUNRIGHT;
    if (!(wep->flags & PROPFLAG_CONCEAL_GUN)) {
        if (chr->weapons_held[hand]) return FALSE;
        chr->weapons_held[hand] = wep->prop;
    }
    chrpropReparent(wep->prop, chr->prop);
    return TRUE;
}
void objFreePermanently(struct ObjectRecord *obj, bool freeprop)
{
    (void)freeprop;
    assert(obj == (ObjectRecord *)&w->copy || obj == (ObjectRecord *)&w->decoder);
    if (obj->prop) objDetach(obj->prop);
    obj->prop = NULL;
    w->copy_freed++;
}

void propobjSetDropped(PropRecord *prop, DROPTYPE droptype) { (void)prop; (void)droptype; w->dropped++; }
/* net_core.c's netSendObjectPickup around it */
bool netIsActive(void) { return coop_active; }
static int netActingSlot(void) { return local_slot; }
int gevrCoopGuardGunTaken(ObjectRecord *obj, s32 playernum) { (void)obj; (void)playernum; return 0; }
/* a key or mission item anyone takes is everyone's (#446) */
static ObjectRecord *party_obj;
void gevrCoopItemTaken(ObjectRecord *obj, int tickop) { party_obj = tickop == TICKOP_GIVETOPLAYER ? obj : NULL; }
s32 gevrPlayerDropOnTakenLocal(ObjectRecord *obj, s32 playernum) { (void)obj; (void)playernum; return 0; }
static void netSendObjectEvent(int slot, ObjectRecord *obj, uint8_t action, int8_t value)
{
    (void)slot; (void)obj; (void)value;
    assert(action == NET_OBJECT_PICKUP);
    picked_tx++;
}

/* ---- production ---- */
/* INSERT_CHR_LIVE */

/* INSERT_HEADER_SLOT */

/* INSERT_EQUIP_OBJECT */

/* INSERT_EQUIP_SECTION */

/* chr.c: a guard's death drops what he carries out of his hands */
/* INSERT_DROP_ITEMS */

/* net_core.c: a local player's pickup goes out */
/* INSERT_PICKUP_TX */

/* net_core.c NET_MSG_OBJECT_STATE: a player collected obj on another screen */
static void pickup_rx(ObjectRecord *obj, int8_t value)
{
    int action = NET_OBJECT_PICKUP;
    do {
        /* INSERT_PICKUP_RX */
    } while (0);
}

static void receive(int slot, int from_host, struct netbuf *b)
{
    switch (NET_MSG_COOP_GUN) {
        /* INSERT_GUN_CASE */
        default:
            break;
    }
}

static AIRecord ai_list[8];
static AIRecord *AiListp = ai_list;
static s32 Offset;

static void run_case(u8 cmd, ChrRecord *ChrEntityp)
{
    Offset = 0;
    switch (cmd) {
        /* INSERT_EQUIP_CASE */
        /* INSERT_COLLECT_CASE */
        default:
            assert(0);
            break;
    }
}

/* the host's last word, delivered to the teammate's world */
static void deliver(int from_host)
{
    struct netbuf b;
    World *keep = w;
    is_host = 0;
    w = &team_world;
    netbufStartReadData(&b, last, last_len);
    assert(netbufReadU32(&b) == GEVR_NET_MAGIC && netbufReadU16(&b) == GEVR_NET_VERSION);
    assert(netbufReadU8(&b) == NET_MSG_COOP_GUN);
    int slot = netbufReadU8(&b);
    receive(slot, from_host, &b);
    w = keep;
}

static void host_equips(void)
{
    AiChrEquipObjectRecord *rec = (AiChrEquipObjectRecord *)ai_list;
    memset(ai_list, 0, sizeof(ai_list));
    rec->cmd = AI_ChrEquipObject;
    rec->OBJECT_TAG = TAG;
    rec->CHR_NUM = (u8)CHR_SELF;
    is_host = 1;
    w = &host_world;
    run_case(AI_ChrEquipObject, &host_world.doak);
}

int main(void)
{
    g_CurrentSetup.propDefs = &setup_end;
    /* 1. the host's list: Doak takes the decoder off the floor, and says so, reliably */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    assert(host_world.decoder_prop.parent == &host_world.doak_prop);
    assert(host_world.delisted == 1 && host_world.disabled == 1 && !(host_world.decoder_prop.flags & PROPFLAG_ENABLED));
    assert(broadcasts == 1 && last_reliable);

    /* 2. a teammate: its Doak takes its copy, the same way (out of sight, off the floor) */
    deliver(1);
    assert(gun_messages == 0);
    assert(team_world.decoder_prop.parent == &team_world.doak_prop);
    assert(team_world.delisted == 1 && team_world.disabled == 1 && !team_world.doak.weapons_held[GUNRIGHT]);
    /* said again (a second roster): nothing changes */
    deliver(1);
    assert(team_world.delisted == 1 && team_world.decoder_prop.parent == &team_world.doak_prop);

    /* 3. only the host's word counts; a gun's or an item's drop still goes to its own receiver */
    world_reset(&team_world, 1);
    deliver(0);
    assert(team_world.decoder_prop.parent == NULL && team_world.delisted == 0);
    last[8] = NET_COOP_GUN_REST | NET_COOP_GUN_ITEM;
    deliver(1);
    assert(gun_messages == 1 && team_world.decoder_prop.parent == NULL);

    /* 4. Doak not made here yet (his spawn waits for a slot): the decoder waits for him */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    team_world.doak_made = 0;
    deliver(1);
    assert(team_world.decoder_prop.parent == NULL);
    is_host = 0; w = &team_world;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == NULL);
    team_world.doak_made = 1;
    now_us += 2000000;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == &team_world.doak_prop);

    /* 5. another guard in that slot here (not Doak's body and head): not his; given up after 10 s */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    team_world.doak.headnum = 31;
    deliver(1);
    is_host = 0; w = &team_world;
    now_us += 11000000;
    coopRetryEquips();
    team_world.doak.headnum = 30;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == NULL);

    /* 6. a gun in the hand: the copy the guard's state made here gives way to the setup object */
    world_reset(&host_world, 0);
    world_reset(&team_world, 0);
    coopEquipReset();
    host_equips();
    assert(host_world.doak.weapons_held[GUNRIGHT] == &host_world.decoder_prop);
    team_world.copy.type = PROPDEF_COLLECTABLE;
    team_world.copy.weaponnum = ITEM_DOORDECODER;
    team_world.copy.prop = &team_world.copy_prop;
    team_world.copy_prop.type = PROP_TYPE_WEAPON;
    team_world.copy_prop.weapon = &team_world.copy;
    team_world.copy_prop.obj = (ObjectRecord *)&team_world.copy;
    w = &team_world;
    chrpropReparent(&team_world.copy_prop, &team_world.doak_prop);
    team_world.doak.weapons_held[GUNRIGHT] = &team_world.copy_prop;
    deliver(1);
    assert(team_world.copy_freed == 1);
    assert(team_world.doak.weapons_held[GUNRIGHT] == &team_world.decoder_prop);
    assert(team_world.decoder_prop.parent == &team_world.doak_prop);

    /* 7. a joiner's roster: the host says it again while Doak holds it; not once it is gone */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    is_host = 1; w = &host_world;
    sends = 0;
    coopEquipSendRoster(2);
    assert(sends == 1 && sent_to == 2);
    coopEquipReset();   /* the teammate's own records (one process plays both machines here) */
    deliver(1);
    assert(team_world.decoder_prop.parent == &team_world.doak_prop);
    /* the teammate that takes over as host remembers it too */
    is_host = 1; w = &team_world; sends = 0;
    coopEquipSendRoster(3);
    assert(sends == 1 && sent_to == 3);

    /* 8. the list's Bond collects it (Doak hands it over): gone from every screen */
    is_host = 1; w = &host_world;
    {
        AiBondCollectObjectRecord *rec = (AiBondCollectObjectRecord *)ai_list;
        memset(ai_list, 0, sizeof(ai_list));
        rec->cmd = AI_BondCollectObject;
        rec->OBJECT_TAG = TAG;
        run_case(AI_BondCollectObject, &host_world.doak);
    }
    assert(pickups_sent == 1 && picked_op == TICKOP_FREE);
    sends = 0;
    coopEquipSendRoster(2);
    assert(sends == 0);   /* gone on the host: nothing to say */

    /* 9. solo, or a teammate's own list run: nothing goes out */
    world_reset(&host_world, 1);
    coopEquipReset();
    broadcasts = 0;
    coop_active = 0;
    host_equips();
    assert(broadcasts == 0 && host_world.decoder_prop.parent == &host_world.doak_prop);
    coop_active = 1;
    world_reset(&host_world, 1);
    is_host = 0; w = &host_world;
    gevrCoopChrEquippedObject((ObjectRecord *)&host_world.decoder, &host_world.doak);
    assert(broadcasts == 0);

    /* 10. Doak takes it, the host's list gives it to its Bond (a tagged decoder: TICKOP_GIVETOPLAYER),
     * then Doak dies on the teammate's screen: nothing drops there. The teammate's copy came out of
     * his hands with the pickup, as the host's did; in his hand (0) or out of sight (1). */
    for (int concealed = 0; concealed < 2; concealed++) {
        world_reset(&host_world, concealed);
        world_reset(&team_world, concealed);
        coopEquipReset();
        host_equips();
        deliver(1);
        assert(team_world.decoder_prop.parent == &team_world.doak_prop);
        is_host = 1; w = &host_world;
        pickup_op = TICKOP_GIVETOPLAYER;
        {
            AiBondCollectObjectRecord *rec = (AiBondCollectObjectRecord *)ai_list;
            memset(ai_list, 0, sizeof(ai_list));
            rec->cmd = AI_BondCollectObject;
            rec->OBJECT_TAG = TAG;
            run_case(AI_BondCollectObject, &host_world.doak);
        }
        pickup_op = TICKOP_FREE;
        assert(host_world.decoder_prop.parent == &host_world.player_prop && !host_world.doak_prop.child);
        assert(picked_op == TICKOP_GIVETOPLAYER);
        /* the host's NET_OBJECT_PICKUP, on the teammate's screen */
        is_host = 0; w = &team_world;
        party_obj = NULL;
        pickup_rx((ObjectRecord *)&team_world.decoder, (int8_t)picked_op);
        assert(party_obj == (ObjectRecord *)&team_world.decoder);
        assert(team_world.decoder_prop.parent == NULL && !team_world.doak_prop.child);
        assert(!team_world.doak.weapons_held[GUNRIGHT] && !team_world.doak.weapons_held[GUNLEFT]);
        assert(!(team_world.decoder_prop.flags & PROPFLAG_ENABLED) && team_world.decoder.prop);
        chrDropItems(&team_world.doak);
        assert(team_world.dropped == 0);
        /* the roster a teammate that takes over as host sends: Doak holds nothing */
        is_host = 1; sends = 0;
        coopEquipSendRoster(3);
        assert(sends == 0);
    }
    /* the death drop does drop what he still carries (this test's own check) */
    world_reset(&host_world, 1);
    coopEquipReset();
    host_equips();
    chrDropItems(&host_world.doak);
    assert(host_world.dropped == 1);

    /* 11. the pickup lands before the late equip: Doak, made here after it, does not get it */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    team_world.doak_made = 0;
    deliver(1);
    is_host = 0; w = &team_world;
    pickup_rx((ObjectRecord *)&team_world.decoder, TICKOP_GIVETOPLAYER);
    assert(!(team_world.decoder_prop.flags & PROPFLAG_ENABLED));
    team_world.doak_made = 1;
    now_us += 1000000;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == NULL && !team_world.doak_prop.child);
    now_us += 20000000;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == NULL);

    /* 12. a player here took it first: the equip does not pull it out of the player's inventory */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    is_host = 0; w = &team_world;
    propExecuteTickOperation(&team_world.decoder_prop, TICKOP_GIVETOPLAYER);
    deliver(1);
    assert(team_world.decoder_prop.parent == &team_world.player_prop && !team_world.doak_prop.child);
    /* ... and while it waits for Doak: its own pickup voids the wait, even once the player lets it go */
    world_reset(&host_world, 1);
    world_reset(&team_world, 1);
    coopEquipReset();
    host_equips();
    team_world.doak_made = 0;
    deliver(1);
    is_host = 0; w = &team_world;
    propExecuteTickOperation(&team_world.decoder_prop, TICKOP_GIVETOPLAYER);
    picked_tx = 0;
    party_obj = NULL;
    netSendObjectPickup((ObjectRecord *)&team_world.decoder, TICKOP_GIVETOPLAYER);
    assert(picked_tx == 1 && party_obj == (ObjectRecord *)&team_world.decoder);
    objDetach(&team_world.decoder_prop);   /* dropped again (the player died) */
    team_world.decoder_prop.flags |= PROPFLAG_ENABLED;
    team_world.doak_made = 1;
    now_us += 1000000;
    coopRetryEquips();
    assert(team_world.decoder_prop.parent == NULL && !team_world.doak_prop.child);
    return 0;
}
