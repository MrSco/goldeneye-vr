#ifdef ntohl
#undef ntohl
#endif
#ifdef ntohs
#undef ntohs
#endif

#include "net/netenet.h"
#include "net_core.h"
#include "net_game.h"
#include "game/mpmenu.h"
#include "net_ice.h"
#include "net/netbuf.h"
#include "net_voice.h"
#include "net_objects.h"
#include "net_coop.h"
#include "net_horde.h"
#include "net_timing.h"
#include "net_fire_rule.h"
#include "bondconstants.h"
#include "boss.h"
#include "game/front.h"
#include "game/mp_weapon.h"
#include "game/bondinv.h"
#include "game/player.h"
#include "game/front.h"
#include "game/bondview.h"
#include "game/lv.h"
#include "game/chrai.h"
#include "game/loadobjectmodel.h"
#include "game/propobj.h"
#include "music.h"   /* g_musicSfxBufferPtr: the hit heard at a copy (netApplyDamage) */
#include "snd.h"
#include "system.h"
#include "gevr_house_level.h"   /* "Your House": a scan to play in */
#include "gevr_house_pack.h"    /* ...and the host's, packed for its peers */
#include "gevr_modpack.h"
#include "gevr_romlayout.h"   /* the campaign: the content check and co-op in a hack (gevrCampaignCoop) */
#include "gevr_photo.h"       /* players' photos (step 6c): packed to send, set as they arrive */
#include "gevr_photohead.h"   /* gevrPhotoShared: what of a seat's photos goes */
#include "net_photo.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/*
 * Through the game's log (system.c sysLogPrintf): logcat under the app's tag
 * and the gevr.log file the launcher's "Send debug log" bundles. As a
 * separate "GEVR-Net" logcat tag these lines were missing from a tester's
 * bundle (2026-09-30): the bundle's logcat tail is 1500 lines, which the
 * Quest's own services fill in under a minute.
 */
#define NET_LOG(...) sysLogPrintf(LOG_NOTE, "net: " __VA_ARGS__)
#define NET_ERR(...) sysLogPrintf(LOG_ERROR, "net: " __VA_ARGS__)

static bool s_initialized = false;
static NetState s_state = NET_STATE_OFFLINE;
static NetPhase s_phase = NET_PHASE_WAITING;
static int s_max_players = GEVR_MAX_PLAYERS;
static bool s_round_reset_pending = false;
static bool s_round_reset_loading = false;
static bool s_start_after_load = false;
static bool s_lobby_open = false;
static bool s_warmup_started = false, s_start_requested = false, s_vote_requested = false;
static unsigned s_sessions, s_stage_loads, s_lobby_returns;   /* netSessionCount, netStageLoadCount, netLobbyReturnCount */
static uint64_t s_warmup_end_us = 0;
#define NET_WARMUP_SECONDS 120
#define NET_LOBBY_COUNTDOWN_SECONDS 5
/* NET_NOTICE_LOBBY (protocol 29): this notice follows the host's RETURN TO LOBBY (netLobbyReturnCount) */
enum { NET_NOTICE_READY = 1, NET_NOTICE_VOTE = 2, NET_NOTICE_WARMUP = 4, NET_NOTICE_LOBBY = 8, NET_NOTICE_MASK = 15 };
static bool s_notice_lobby;   /* the next round notice carries NET_NOTICE_LOBBY */
static bool s_match_ended = false;
static uint64_t s_results_deadline_us = 0;
static uint64_t s_next_round_at_us = 0;
static ENetHost *s_host = NULL;
static ENetPeer *s_server_peer = NULL; /* Used when we are a client */
static ENetPeer *s_client_peers[GEVR_MAX_PLAYERS]; /* Host peer-to-slot map. */
static bool s_client_can_be_kicked[GEVR_MAX_PLAYERS];
static bool s_join_took_bot[GEVR_MAX_PLAYERS];   /* this join took a bot's place: it plays at once */
static uint8_t s_client_caps[GEVR_MAX_PLAYERS];        /* NET_CLIENT_CAP_*, as the guest last said */
static bool s_client_caps_known[GEVR_MAX_PLAYERS];     /* ... and whether it has said */
static uint8_t s_client_input[GEVR_MAX_PLAYERS];       /* NET_INPUT_*, from the guest's HELLO (the lobby's flat count) */
static uint8_t s_input_table_sent[GEVR_MAX_PLAYERS];   /* the host's last NET_MSG_INPUT_CLASSES */
static bool s_input_table_resend = true;                /* ... and send it again (someone joined) */
static uint8_t s_client_platform[GEVR_MAX_PLAYERS];    /* NET_PLATFORM_*, from the guest's HELLO or the host's table */
static uint8_t s_platform_table_sent[GEVR_MAX_PLAYERS];   /* the host's last NET_MSG_PLATFORMS */
static ENetVirtualSendCallback s_virtual_send = NULL;
static ENetVirtualReceiveCallback s_virtual_receive = NULL;
static void *s_virtual_context = NULL;

void netSetVirtualTransport(ENetVirtualSendCallback sendCallback,
                            ENetVirtualReceiveCallback receiveCallback, void *context) {
    s_virtual_send = sendCallback;
    s_virtual_receive = receiveCallback;
    s_virtual_context = context;
    if (s_host) enet_host_set_virtual_transport(s_host, sendCallback, receiveCallback, context);
}

/* ENet's datagrams, with their IP and UDP headers, fit a path of 1280 bytes
 * (VPNs such as Tailscale and WireGuard, IPv6's minimum). ENet's default, 1280
 * bytes of UDP payload, did not: on such a path every near-full datagram was
 * lost, its reliable messages were resent in datagrams just as full, and the
 * peer timed out at the first burst (a co-op mission's start, Quest host and
 * PC guest, 2026-11-25). A peer takes the mtu its connect names, so the
 * joiner's sets both directions. */
#define NET_ENET_MTU 1200
static void netHostSetUp(void) {
    s_host->mtu = NET_ENET_MTU;
    enet_host_set_virtual_transport(s_host, s_virtual_send, s_virtual_receive, s_virtual_context);
}
static int s_local_slot = 0;
static int s_host_slot = 0;   /* the host's slot: 0, or the elected one after a migration */

/*
 * Protocol 28 (docs/online-split-screen.md): a flat machine can seat 1..4 local
 * human players in one online session. s_local_slots[0] tracks s_local_slot
 * (the primary/account/host seat); seats 1..s_local_count-1 are local guests.
 */
typedef struct {
    char name[GEVR_MAX_NAME_LEN];
    uint8_t chr_id;
    uint8_t input_class;
    uint8_t loadout[4];
    bool configured;
} NetLocalSeatConfig;
static int s_local_desired_count = 1;
static int s_local_count = 1;
static int s_local_slots[GEVR_MAX_LOCAL_PLAYERS] = { 0, -1, -1, -1 };
static int s_look_asked[GEVR_MAX_LOCAL_PLAYERS] = { -1, -1, -1, -1 };   /* netSyncLocalLooks: the look each seat last asked for */
struct netbuf;
static void netReceiveLobbyLook(ENetPeer *peer, int slot_id, struct netbuf *buf, size_t size);
static void netSyncLocalLooks(void);
static void netReceiveLobbyPhoto(ENetPeer *peer, int slot_id, const uint8_t *data, size_t size);
static void netPhotoResetAll(void);
static void netPhotoSlotLeft(int slot);
static void netPhotoSlotAttached(int slot);
static void netReceiveHouse(ENetPeer *peer, const uint8_t *data, size_t size);
static void netHouseBeforeStart(ENetPeer *only);
static NetLocalSeatConfig s_local_seat_cfg[GEVR_MAX_LOCAL_PLAYERS];
static char s_local_guest_notice[96];

/*
 * Host peer-to-slot ownership: peer->data stores a bitmask of the slots
 * (1u << slot) owned by that ENetPeer, so one connection can carry 1..4 local
 * split-screen players.
 */
static uint32_t netPeerSlotMask(const ENetPeer *peer) {
    return peer ? (uint32_t)(uintptr_t)peer->data : 0u;
}
static bool netPeerOwnsSlot(const ENetPeer *peer, int slot) {
    return peer && slot >= 0 && slot < GEVR_MAX_PLAYERS &&
           s_client_peers[slot] == peer &&
           ((netPeerSlotMask(peer) & (1u << slot)) != 0);
}
static void netPeerAttachSlot(ENetPeer *peer, int slot) {
    if (!peer || slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    s_client_peers[slot] = peer;
    peer->data = (void *)(uintptr_t)(netPeerSlotMask(peer) | (1u << slot));
    netPhotoSlotAttached(slot);
}
static void netPeerDetachSlot(ENetPeer *peer, int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (peer && s_client_peers[slot] == peer)
        peer->data = (void *)(uintptr_t)(netPeerSlotMask(peer) & ~(1u << slot));
    s_client_peers[slot] = NULL;
}
/* A peer's primary: the slot its join gave its first seat, which owns the
 * others (owner_slot). Not simply its lowest slot: seats taking bots' places
 * can come out in any order, and a guest below its primary was then taken for
 * the primary (kick, drop-out). The lowest slot only if none owns itself. */
static bool netSlotOwnsItself(int slot);   /* below, past the lobby state */
static int netPeerPrimarySlot(const ENetPeer *peer) {
    uint32_t mask = netPeerSlotMask(peer);
    int first = -1;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!(mask & (1u << i)) || s_client_peers[i] != peer) continue;
        if (first < 0) first = i;
        if (netSlotOwnsItself(i)) return i;
    }
    return first;
}
static bool netPeerSeenBefore(int idx, const ENetPeer *peer) {
    for (int j = 0; j < idx; j++) {
        if (s_client_peers[j] == peer) return true;
    }
    return false;
}
static int netSlotSyncIndex(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return -1;
    if (s_client_peers[slot]) {
        int primary = netPeerPrimarySlot(s_client_peers[slot]);
        if (primary >= 0) return primary;
    }
    return slot;
}

/*
 * Host migration: the host gone mid-match, the lowest remaining slot serves
 * the same match (netHostLost). What the clients keep for it: the internet
 * lobby and its owner token, the LAN beacon's name (NET_MSG_LOBBY_HANDOFF).
 */
static char s_game_name[GEVR_MAX_NAME_LEN] = "";
static char s_lobby_code[16] = "";
static char s_lobby_token[96] = "";
static uint8_t s_lobby_max_players = GEVR_MAX_PLAYERS;
static bool s_takeover_pending = false;      /* elected: the launcher glue sets the transport, then netHostTakeOver */
static bool s_rejoining = false;             /* a client between hosts: its slot and match are kept */
static uint64_t s_migrate_deadline_us = 0;   /* a client gives up on the new host at this time */
static char s_old_host_ip[64] = "";          /* the old host's LAN beacon may linger: skipped */
static uint16_t s_old_host_port;             /* where a guest that stood still goes back to it (netReturnToHost) */
static bool s_returning = false;             /* a guest on its way back to the same host: nobody is elected yet */
static bool s_return_answered = false;       /* and that host has answered since: it lives, nobody is to be elected at all */
static uint64_t s_slot_grace_us[GEVR_MAX_PLAYERS];   /* a slot kept for its player until this time: a new host's guests, a silent guest */
static bool s_slot_new_link[GEVR_MAX_PLAYERS];       /* host: its player came back to it on a new link and loads the level again (netHostParkPeer) */
static bool s_slot_away[GEVR_MAX_PLAYERS];           /* a guest gone quiet, its link and slot kept by the host (netAwayTick) */
static uint64_t s_slot_heard_us[GEVR_MAX_PLAYERS];   /* last application packet from this remote slot */
static uint64_t s_slot_loaded_us[GEVR_MAX_PLAYERS];  /* when the slot last finished a load (netApplyLoadingTimeouts) */
static uint64_t s_host_heard_us;                     /* client: last application packet from the host */
static uint64_t netWallSeconds(void) { return (uint64_t)time(NULL); }
#define NET_SILENCE_TIMEOUT_US (30ull * 1000000ull)
/* co-op/Horde (#245): a teammate still not loaded this long after the host is dropped */
#define NET_PVE_LOAD_GRACE_US (60ull * 1000000ull)
static void netBroadcastAllVotes(void);
static void netClearVotes(int slot);
static void netBroadcastVotes(int kind);
static int netBallotSize(int kind);
/* Each slot's vote on each ballot (NET_BALLOT_*): a stage index or a weapon set, -1 none */
static int8_t s_vote[NET_BALLOT_COUNT][GEVR_MAX_PLAYERS];
static void netSendLobbyHandoffTo(ENetPeer *peer);
static void netMigrationGiveUpNow(void);
static bool netHostLoading(void);
static bool s_coop_ended;                /* co-op: this mission has ended (every headset; netCoopApplyEnd) */
static void netCoopApplyEnd(bool success);

static uint8_t s_preferred_chr_id = 0;

void netSetPreferredCharacter(uint8_t chr_id) {
    if (chr_id < netCharacterCount()) s_preferred_chr_id = chr_id;
}

/* The host's ENet peers: every client slot, plus room for a player back on a
 * new connection while the old one drains and for a joiner being turned away. */
#define NET_HOST_PEERS (GEVR_MAX_PLAYERS + 1)

/* Remote player state cache */
static struct netplayermove s_remote_moves[GEVR_MAX_PLAYERS];
static bool s_remote_move_played[GEVR_MAX_PLAYERS];   /* the copy has ticked on that move (net_fire_rule.h netFireKept) */
static int8_t s_last_attacker[GEVR_MAX_PLAYERS] = { [0 ... GEVR_MAX_PLAYERS - 1] = -1 };   /* per target: who last damaged it here */

int netLastAttacker(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return slot;
    return s_last_attacker[slot] >= 0 ? s_last_attacker[slot] : slot;
}

#define NET_HOST_HIT_CAPACITY 256
extern int VrHostEqualization, VrHostLatencyCapMs;
typedef struct {
    bool active;
    uint8_t shooter;
    unsigned delay_ms;
    uint64_t queued_us,order;
    NetHitReport report; /* shot_us has been mapped to host time before queuing */
} QueuedHostHit;
static QueuedHostHit s_host_hits[NET_HOST_HIT_CAPACITY];
static uint64_t s_combat_epoch,s_hit_death_us[GEVR_MAX_PLAYERS],s_hit_order,s_local_death_us[GEVR_MAX_PLAYERS];
static uint32_t s_hit_life[GEVR_MAX_PLAYERS],s_last_hit_id[GEVR_MAX_PLAYERS];
/* s_local_*: per owned slot, the local player's and (the host) its bots' (netSlotOwned) */
static uint32_t s_hit_move_tick[GEVR_MAX_PLAYERS],s_local_shot_id[GEVR_MAX_PLAYERS],s_local_hit_id[GEVR_MAX_PLAYERS];
static bool s_hit_move_seen[GEVR_MAX_PLAYERS];
static bool s_hit_overflow_warned,s_local_shot_active[GEVR_MAX_PLAYERS];
static unsigned s_host_hit_cursor;
static NetHitReport s_local_shot[GEVR_MAX_PLAYERS];
static NetClockSync s_clock_sync[GEVR_MAX_PLAYERS];
static NetClockExchange s_clock_pending[GEVR_MAX_PLAYERS];
static uint64_t s_clock_probe_us[GEVR_MAX_PLAYERS];
static uint32_t s_clock_nonce;
static void netClearHostHits(void);
static void netInvalidateHitSlot(int slot);
static void netDrainHostHits(void);
static void netReadyProgress(void);
static void netBroadcastRoundNotice(void);
static void netTryHostStartRequest(void);

/* Every headset's damage application, logged with the target's accounting (playtest 2026-09-30) */
static void netApplyDamage(uint8_t target, uint8_t attacker, uint8_t weapon, float dmg, float vx, float vz) {
    extern s32 s_gevrExplosionDamage;
    if (!netDamageAllowed(attacker, target)) return;
    struct player *pl = g_playerPointers[target];
    s32 prev = get_cur_playernum();
    f32 h0 = pl->bondhealth, a0 = pl->bondarmour;
    s_last_attacker[target] = (int8_t)attacker;
    if (!netSlotOwned(target)) {
        /*
         * A copy takes no damage of its own: its health is its owner's
         * (protocol 10) and it dies when its owner reports dead
         * (net_player_sync.c), credited to the last attacker recorded here.
         * Applied locally, the same event killed a copy on one headset and
         * not the owner on its own (the owner's damage-flash gate), and the
         * kill was counted where the owner never died: the client won 5-0
         * on its screen, 4-0 on the host's (match 2026-09-30, 15:04). The
         * hit is still heard from where the copy stands.
         */
        if (pl->prop && !pl->bonddead)
            chrobjSndCreatePostEventDamage(sndPlaySfx(g_musicSfxBufferPtr, BOND_GET_HIT1_SFX, 0), &pl->prop->pos);
        NET_LOG("damage: player %d took %.2f from %d (weapon %d): a copy, its owner decides", target, dmg, attacker, weapon);
        return;
    }
    set_cur_player(target);
    s_gevrExplosionDamage = (weapon == ITEM_GRENADE || weapon == ITEM_GRENADELAUNCH || weapon == ITEM_ROCKETLAUNCH || weapon == ITEM_PROXIMITYMINE || weapon == ITEM_TIMEDMINE || weapon == ITEM_REMOTEMINE || weapon == ITEM_TANKSHELLS);
    record_damage_kills(dmg, vx, vz, attacker, 1);
    s_gevrExplosionDamage = 0;
    set_cur_player(prev);
    if (pl->bonddead && !s_hit_death_us[target]) s_hit_death_us[target] = sysGetMicroseconds();
    if (pl->bonddead && !s_local_death_us[target]) s_local_death_us[target] = s_hit_death_us[target];
    NET_LOG("damage: player %d took %.2f from %d (weapon %d): health %.2f -> %.2f, armour %.2f -> %.2f%s%s",
            target, dmg, attacker, weapon, h0, pl->bondhealth, a0, pl->bondarmour,
            pl->bonddead ? ", dead" : "", target == s_local_slot ? " (me)" : "");
}
static NetMsgPlayerState s_remote_players[GEVR_MAX_PLAYERS];
static bool s_remote_active[GEVR_MAX_PLAYERS];
static GevrPoseHistory s_avatar_history[GEVR_MAX_PLAYERS];
#ifdef GEVR_PC
/* test_remote_ik_sweep_play.py: a player whose copy stands still sends no pose, and past 300 ms
 * gevrPoseSample lets go of the hands. The time of the packet that ends it is the arm log's clock. */
static void netTestSilence(int slot) {
    const GevrPoseHistory *h = &s_avatar_history[slot];
    const uint64_t now = sysGetMicroseconds(), last = h->count ? h->time[h->count - 1] : now;
    const char *env = now - last > 250000 ? getenv("GEVR_TEST_AVATAR_IK_LOG") : NULL;
    if (env && env[0] == '1')
        sysLogPrintf(LOG_NOTE, "avatar ik: player %d silent %llu us until %llu", slot,
                     (unsigned long long)(now - last), (unsigned long long)now);
}
#endif
static bool s_waiting_for_match_snapshot = false;
/* this client came into a running match (not back after a host change): told so once its
 * stage is in (netTakeJoinedInProgress) */
static bool s_joined_in_progress = false;
static bool s_hello_sent = false;   /* this join's HELLO went out: a reasonless turn-away after it is the host's */
static bool s_stage_ready_sent = false;
static int s_loaded_map = -1; /* the round's stage code as loaded: Facility and Facility (Full) share a LEVELID (PR #224) */
static uint64_t s_last_stage_ready_us = 0;
static uint64_t s_host_loaded_us = 0;   /* the host: its own load of this round, 0 none yet */

/* Current Lobby State */
static NetMsgLobbyState s_lobby_state;
/* a slot that owns itself: a joiner's primary (its guests' owner_slot is the primary's) */
static bool netSlotOwnsItself(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].owner_slot == (uint8_t)slot;
}
/* Frozen at match load; pending lobby edits must never change a late join's map or kit. */
typedef struct {
    NetMatchConfig config;
    uint32_t world_epoch; /* Reject delayed crate updates after reloading the same map. */
    uint64_t combat_epoch; /* Snapshot envelope: dynamic life identity is separate from frozen teams/kits. */
    uint32_t life[GEVR_MAX_PLAYERS];
    uint8_t character[GEVR_MAX_PLAYERS];
    uint8_t loadout[GEVR_MAX_PLAYERS][4];
    uint8_t team[GEVR_MAX_PLAYERS];
    uint8_t handicap[GEVR_MAX_PLAYERS]; /* protocol 29: the front.c MP_handicap_table index each plays with */
    int32_t departed_score[2];
    uint8_t lobby; /* protocol 29: this "round" is the pre-match lobby, on the title stage (docs/match-lobby.md) */
} NetRoundSettings;
static NetRoundSettings s_round;
extern int VrMpStage, VrMpWeaponSet, VrMpChr, VrMpScenario, VrMpLength, VrMpHealth;
extern int VrMpDual, VrMpLoadouts, VrMpNextRound, VrMpCustom[4], VrMpLoadout[4];
extern int VrMpMovementSpeed;
extern int VrMpHandicaps;
extern int VrMpLobby, VrMpWarmup;
extern int VrMpVoiceMode, VrMpFriendlyFire, VrMpFunFlags, VrMpGunSize, VrMpMaxPlayers;
extern int VrMpBotMode, VrMpBotCount, VrMpBotDifficulty;
extern int VrCoopFastReinforcements;
extern int VrMpDropWeapon;
extern int VrHordeFriendlyFire, VrHordeStage, VrHordeStartWave, VrHordeHouse;
extern int VrHouseWarned;   /* Your House's safety warning read (vr_settings_defaults.c) */
extern unsigned long long VrMpFavStages;
extern unsigned VrMpFavSets;
extern void vrSettingsSave(void);

static void netInvalidateHitSlot(int slot)
{
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    s_hit_death_us[slot] = 0;
    s_last_hit_id[slot]=0;
    s_hit_move_seen[slot]=false;
    s_local_death_us[slot]=0;s_local_shot_active[slot]=false;s_local_shot_id[slot]=s_local_hit_id[slot]=0;
    for (int i=0;i<NET_HOST_HIT_CAPACITY;i++)
        if (s_host_hits[i].active && (s_host_hits[i].report.target == slot || s_host_hits[i].shooter == slot)) s_host_hits[i].active = false;
}

static void netClearHostHits(void)
{
    memset(s_host_hits,0,sizeof(s_host_hits));
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) s_hit_death_us[i]=0;
    memset(s_local_death_us,0,sizeof(s_local_death_us));memset(s_local_shot_active,0,sizeof(s_local_shot_active));
    memset(s_hit_move_seen,0,sizeof(s_hit_move_seen));
    s_hit_overflow_warned=false;
    s_host_hit_cursor=0;
}

void netSetHostEqualization(int enabled, unsigned cap_ms)
{
    if (netIsActive() && !netIsHost()) return;
    VrHostEqualization = enabled != 0;
    VrHostLatencyCapMs = cap_ms > 80 ? 80 : (int)cap_ms;
    vrSettingsSave();
}
int netGetHostEqualization(unsigned *cap_ms)
{
    if (cap_ms) *cap_ms = VrHostLatencyCapMs < 0 ? 0 : VrHostLatencyCapMs > 80 ? 80 : VrHostLatencyCapMs;
    return VrHostEqualization != 0;
}
static int netMapShotTime(int slot,uint64_t stamp,uint64_t *mapped,unsigned *uncertainty)
{
    uint64_t now=sysGetMicroseconds();
    if (netSlotOwned(slot)) { *mapped=stamp;*uncertainty=0;return stamp && stamp<=INT64_MAX; }
    int sync = netSlotSyncIndex(slot);
    return sync>=0 && sync<GEVR_MAX_PLAYERS && netClockMap(&s_clock_sync[sync],stamp,now,mapped,uncertainty);
}
static void netObserveHitMove(int slot,const struct netplayermove *move)
{
    if (slot<0 || slot>=GEVR_MAX_PLAYERS || move->epoch!=s_combat_epoch || move->life_id!=s_hit_life[slot]) return;
    if (s_hit_move_seen[slot] && (int32_t)(move->tick-s_hit_move_tick[slot])<=0) return;
    s_hit_move_seen[slot]=true;s_hit_move_tick[slot]=move->tick;
    if (!move->dead) return; /* Only an explicit new life can clear an observed death. */
    uint64_t death;unsigned uncertainty;
    if (move->death_us && netMapShotTime(slot,move->death_us,&death,&uncertainty)
        && death<=sysGetMicroseconds()+NET_SHOT_FUTURE_US+uncertainty && !s_hit_death_us[slot])
        s_hit_death_us[slot]=death>sysGetMicroseconds()?sysGetMicroseconds():death;
}
static void netResetCombatEpoch(void)
{
    uint64_t next=(sysGetMicroseconds()<<4)|(uint64_t)(s_host_slot+1);   /* slot+1 fits four bits */
    if (next==s_combat_epoch) next+=16;
    s_combat_epoch=next;
    NET_LOG("Combat clock epoch: %llu",(unsigned long long)s_combat_epoch);
    netClearHostHits();
    memset(s_clock_sync,0,sizeof(s_clock_sync));memset(s_clock_pending,0,sizeof(s_clock_pending));
    memset(s_clock_probe_us,0,sizeof(s_clock_probe_us));memset(s_last_hit_id,0,sizeof(s_last_hit_id));
    memset(s_local_shot_id,0,sizeof(s_local_shot_id));memset(s_local_hit_id,0,sizeof(s_local_hit_id));
    for(int i=0;i<GEVR_MAX_PLAYERS;i++)s_hit_life[i]=1;
}
static void netWriteCombatIdentity(struct netbuf *b)
{
    netbufWriteU64(b,s_combat_epoch);
    for(int i=0;i<GEVR_MAX_PLAYERS;i++)netbufWriteU32(b,s_hit_life[i]);
}
static int netReadCombatIdentity(struct netbuf *b,NetRoundSettings *r)
{
    r->combat_epoch=netbufReadU64(b);
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {r->life[i]=netbufReadU32(b);if(!r->life[i])return 0;}
    return !b->error && r->combat_epoch;
}
static void netImportCombatIdentity(const NetRoundSettings *r)
{
    bool changed=r->combat_epoch!=s_combat_epoch;
    if(changed) {
        netClearHostHits();s_combat_epoch=r->combat_epoch;
        memset(s_clock_sync,0,sizeof(s_clock_sync));memset(s_clock_pending,0,sizeof(s_clock_pending));
        memset(s_clock_probe_us,0,sizeof(s_clock_probe_us));
    }
    for(int i=0;i<GEVR_MAX_PLAYERS;i++)
        if(changed || (int32_t)(r->life[i]-s_hit_life[i])>0) {netInvalidateHitSlot(i);s_hit_life[i]=r->life[i];}
}
static void netSendClockTo(ENetPeer *peer,const NetClockExchange *c)
{
    u8 raw[64];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);
    netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_CLOCK);netbufWriteU8(&b,(uint8_t)s_local_slot);netbufWriteClock(&b,c);
    if (!b.error) enet_peer_send(peer,NET_CHAN_RELIABLE,enet_packet_create(b.data,b.wp,ENET_PACKET_FLAG_RELIABLE));
}
static void netClockTick(void)
{
    if(!netIsHost() || !s_combat_epoch) return;
    uint64_t now=sysGetMicroseconds();
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {
        ENetPeer *peer=s_client_peers[i];
        if(netSlotIsLocalHuman(i) || i==s_local_slot || !peer || peer->state!=ENET_PEER_STATE_CONNECTED)continue;
        if(netPeerSeenBefore(i,peer))continue;
        if(s_clock_pending[i].nonce && now-s_clock_pending[i].t0<=NET_CLOCK_MAX_RTT_US)continue;
        uint64_t interval=netClockBest(&s_clock_sync[i],now)?2000000:250000;
        if(s_clock_probe_us[i] && now-s_clock_probe_us[i]<interval)continue;
        s_clock_probe_us[i]=now;
        if(!++s_clock_nonce)++s_clock_nonce;
        s_clock_pending[i]=(NetClockExchange){.epoch=s_combat_epoch,.nonce=s_clock_nonce,.t0=now};
        netSendClockTo(peer,&s_clock_pending[i]);
    }
}
static void netReceiveClock(ENetPeer *peer,int slot,struct netbuf *b)
{
    NetClockExchange c;uint64_t received=sysGetMicroseconds();
    if(!netbufReadClock(b,&c) || netbufReadLeft(b) || c.epoch!=s_combat_epoch) return;
    if(netIsHost()) {
        int sync=netSlotSyncIndex(slot);
        if(!c.reply || !netPeerOwnsSlot(peer,slot) || sync<0 || sync>=GEVR_MAX_PLAYERS
            || c.nonce!=s_clock_pending[sync].nonce
            || c.t0!=s_clock_pending[sync].t0 || c.epoch!=s_clock_pending[sync].epoch)return;
        bool was_synced=netClockBest(&s_clock_sync[sync],received)!=NULL;
        if(netClockSample(&s_clock_sync[sync],c.t0,c.t1,c.t2,received)) {
            if(!was_synced) {
                const NetClockSample *sample=netClockBest(&s_clock_sync[sync],received);
                NET_LOG("Clock synced: slot %d offset %lldus RTT %lluus",sync,(long long)sample->offset_us,(unsigned long long)sample->rtt_us);
            }
            s_clock_pending[sync].nonce=0;
            if(s_state==NET_STATE_INGAME)netReadyProgress();
        }
    } else if(peer==s_server_peer && slot==s_host_slot && !c.reply) {
        c.reply=1;c.t1=received;c.t2=sysGetMicroseconds();netSendClockTo(peer,&c);
    }
}

static unsigned netHostBaseDelayMs(int slot)
{
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS || slot == s_local_slot || netSlotIsLocalHuman(slot)) return 0;
    ENetPeer *peer = s_client_peers[slot];
    if (!peer || peer->state != ENET_PEER_STATE_CONNECTED ||
        netLatencyValue(peer->roundTripTime, peer->lastReceiveTime, enet_time_get()) == NET_PING_UNKNOWN) return 0;
    return peer->roundTripTime / 2;
}
unsigned netGetSlotHostDelayMs(int slot)
{
    unsigned cap=0, delay=netHostBaseDelayMs(slot);
    if (!netGetHostEqualization(&cap)) return 0;
    return delay < cap ? delay : cap;
}
void netHostEqualizationText(char *text, unsigned size)
{
    if (!size) return;
    text[0]=0;
    if (!netIsHost()) return;
    unsigned cap; int on=netGetHostEqualization(&cap);
    int used=snprintf(text,size,"HOST EQ: %s CAP %ums",on ? "ON" : "OFF",cap);
    for (int i=0;i<GEVR_MAX_PLAYERS && used>=0 && (unsigned)used<size;i++)
        if (i!=s_local_slot && s_lobby_state.slots[i].connected)
            used += snprintf(text+used,size-used," P%d=%ums",i+1,netGetSlotHostDelayMs(i));
}

static void netCatchReset(void);
static void netCtfReset(void);
static void netSndReset(void);
static void netBroadcastBuf(struct netbuf *buf, uint8_t channel, uint32_t flags, ENetPeer *except);
/* Reset at the actual warmup -> match boundary, after every player has loaded.
 * A late join's in-progress snapshot must retain the existing round scores. */
static void netTransitionRoundPhase(NetPhase phase)
{
    if (phase == NET_PHASE_IN_PROGRESS && s_phase == NET_PHASE_WARMUP && !s_waiting_for_match_snapshot)
    {
        for (int i=0;i<GEVR_MAX_PLAYERS;i++)
        {
            g_playerPlayerData[i].kill_count=0;
            g_playerPlayerData[i].killed_gg_owner_count=0;
            g_playerPlayerData[i].gevr_score_bank=0;
            g_playerPlayerData[i].flag_counter=0;
            g_playerPlayerData[i].order_out_in_yolt=0;
            memset(g_playerPlayerData[i].kill_counts,0,sizeof(g_playerPlayerData[i].kill_counts));
        }
        s_round.departed_score[0]=s_round.departed_score[1]=0;
    }
    if (phase != s_phase) { netClearHostHits(); netCatchReset(); netCtfReset(); netSndReset(); }
    s_phase=phase;
}

static bool netValidConfig(const NetMatchConfig *c) { return netMatchConfigValid(c) != 0; }

/* The slots a match opens: the host's count, or a team scenario's size when
 * that is larger. Joins stop at netConfigMaxPlayers (netGetMaxPlayers), so a
 * team match keeps working with a gap a departed player left in the slots. */
static int netConfigSlots(const NetMatchConfig *c) {
    int players = netConfigMaxPlayers(c);
    /* a co-op party: the campaign's four, never the deathmatch count riding along (#94) */
    if (netModePve(c->mode)) return players;
    return c->max_players > players ? c->max_players : players;
}

static bool netUpdateBots(bool next_round);
static bool netBalanceSides(void);
/*
 * The health a lobby slot will play with (protocol 29, net_rules.h): its own
 * or the host's pick, else the match's. Deathmatch only: co-op's difficulty
 * and Horde's waves set the damage, at the table's Normal.
 */
int netSlotHandicapIndex(int slot) {
    const NetMatchConfig *c = &s_lobby_state.config;
    if (netModePve(c->mode)) return 5;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected)
        return netHandicapResolve(NET_HANDICAP_MATCH, 0, c->health, netHealthCount());
    return netHandicapResolve(s_lobby_state.slots[slot].handicap, c->handicaps, c->health, netHealthCount());
}
static void netAdmitWatchers(void);
static void netRetireWatchers(void);
static void netLatchRoundSettings(void) {
    netRetireWatchers();   /* a player who asked to watch does from the next round */
    netAdmitWatchers();    /* a watcher who readied plays the next round, room allowing */
    netBalanceSides();     /* the sides even before the bots fill them */
    netUpdateBots(true);   /* the next round's bots, before its roster is frozen */
    s_round.config = s_lobby_state.config;
    if (netModePve(s_round.config.mode)) {
        /* the solo mission's rules, not the host's deathmatch settings riding
         * along: no spawn kits, and each player's hands as in solo (#94, #365).
         * In a headset the left hand takes any gun carried, and a second gun of
         * a kind makes the pair; on a flat screen a pair comes from linked guns
         * alone, as the original's (netActiveCopiesPair) */
        s_round.config.scenario = SCENARIO_NORMAL;
        s_round.config.loadouts = 0;
        s_round.config.dual_wield = NET_DUAL_ANY;
        s_round.config.game_length = 0;
    }
    s_round.departed_score[0] = s_round.departed_score[1] = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        s_round.team[i] = s_lobby_state.slots[i].team;
        s_round.handicap[i] = (uint8_t)netSlotHandicapIndex(i);
        s_round.character[i] = s_lobby_state.slots[i].chr_id;
        memcpy(s_round.loadout[i], s_lobby_state.slots[i].loadout, 4);
    }
    s_max_players = netConfigSlots(&s_round.config);
    s_lobby_max_players = (uint8_t)s_max_players;
    s_round.lobby = 0;   /* a stage's round; netHostEnterLobby makes the lobby's */
}

/*
 * The pre-match lobby (docs/match-lobby.md): with the host's Lobby rule on, a
 * deathmatch party gathers on the title stage, no map loaded, the Multiplayer
 * Options folder up (front.c, mpmenu.c), until the host's START; then the map
 * loads (with the Warmup rule's practice first, when it asks for one), and
 * after the match everyone comes back to it. It is a warmup in all but the
 * stage, so READY, the votes and START MATCH are the warmup's.
 */
static bool netLobbyRule(const NetMatchConfig *c) { return c->mode == NET_MODE_DEATHMATCH && c->lobby; }
int netInMatchLobby(void) {
    return (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) && s_round.lobby &&
           s_round.config.mode == NET_MODE_DEATHMATCH;
}
int netLobbyRuleOn(void) { return netLobbyRule(&s_lobby_state.config); }

static void netWriteRoundSettings(struct netbuf *buf) {
    netWriteCombatIdentity(buf);
    netbufWriteMatchConfig(buf, &s_round.config);
    netbufWriteU32(buf, s_round.world_epoch);
    for (int t=0;t<2;t++) netbufWriteU32(buf, (uint32_t)s_round.departed_score[t]);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        netbufWriteU8(buf, s_round.team[i]);
        netbufWriteU8(buf, s_round.handicap[i]);
        netbufWriteU8(buf, s_round.character[i]);
        for (int k = 0; k < 4; k++) netbufWriteU8(buf, s_round.loadout[i][k]);
    }
    netbufWriteU8(buf, s_round.lobby);
}

static bool netReadRoundSettings(struct netbuf *buf, NetRoundSettings *r) {
    if(!netReadCombatIdentity(buf,r))return false;
    netbufReadMatchConfig(buf, &r->config);
    r->world_epoch = netbufReadU32(buf);
    for (int t=0;t<2;t++) r->departed_score[t] = (int32_t)netbufReadU32(buf);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        r->team[i] = netbufReadU8(buf);
        if (r->team[i] > NET_TEAM_NONE) return false;
        r->handicap[i] = netbufReadU8(buf);
        if (r->handicap[i] >= netHealthCount()) return false;
        r->character[i] = netbufReadU8(buf);
        if (r->character[i] >= netCharacterCount()) return false;
        for (int k = 0; k < 4; k++) {
            r->loadout[i][k] = netbufReadU8(buf);
            if (r->loadout[i][k] && netItemIndexOf(r->loadout[i][k]) < 0) return false;
        }
    }
    r->lobby = netbufReadU8(buf);
    if (r->lobby > 1 || (r->lobby && r->config.mode != NET_MODE_DEATHMATCH)) return false;
    return !buf->error && netValidConfig(&r->config);
}

/* a client taking the host's round settings: the Drop Weapon rule's live change, in the log
 * (#409; the host logs its own in netLobbySetConfig), so a test waits on its arrival */
static void netNoteDropRule(const NetRoundSettings *r) {
    if (netIsHost() || !netModePve(r->config.mode)) return;
    if ((r->config.drop_weapon != 0) != (netModePve(s_round.config.mode) && s_round.config.drop_weapon != 0))
        NET_LOG("drop weapon rule %s, the host's", r->config.drop_weapon ? "on" : "off");
}

int netActiveDualWield(void) { return netIsActive() ? s_round.config.dual_wield : 0; }
/* Deathmatch's house rule, for a flat screen: picking up a second gun of a kind
 * makes the pair. Not in the missions (co-op, Horde): the original gives ammo
 * there, and a pair only from linked guns (bondinv.c bondinvAddWeaponByProp, #365). */
int netActiveCopiesPair(void) { return netActiveDualWield() && !netModePve(s_round.config.mode); }
/* Gun Game (net_match.c's ladder): the round plays it */
int netGunGameActive(void) {
    return netIsActive() && s_state == NET_STATE_INGAME && !s_round.lobby && s_round.config.mode == NET_MODE_DEATHMATCH &&
           s_round.config.scenario == NET_SCENARIO_GUN_GAME;
}
/* Oddjob Hats: the round plays it, so its throwing knives draw as Oddjob's hat
 * (gevr_oddjobhat.c), in every view of it, a spectator's too */
int netOddjobHatsActive(void) {
    return netIsActive() && s_state == NET_STATE_INGAME && !s_round.lobby && s_round.config.mode == NET_MODE_DEATHMATCH &&
           s_round.config.scenario == NET_SCENARIO_ODDJOB_HATS;
}
/*
 * Catch Oddjob (net_rules.h): the host's round, which every machine plays by.
 * The host decides it (gevr_catch.c gevrCatchHostTick: who is Oddjob, caught,
 * escaped) and sends it on each change and every two seconds, so a late
 * joiner has it within two; the clock goes as milliseconds left, so no
 * machine's own clock matters. The escapes are points (mpmenu.c
 * get_points_for_mp_player); a catch is a kill, which is synced already.
 */
static struct {
    uint16_t round;
    uint8_t oddjob, result, catcher;
    uint8_t escapes[GEVR_MAX_PLAYERS];
    uint64_t end_us;       /* this machine's clock at the round's end */
    uint64_t sent_us;      /* the host: its last send */
} s_catch = { .oddjob = NET_CATCH_NONE, .catcher = NET_CATCH_NONE };
static void netCatchReset(void) {
    memset(&s_catch, 0, sizeof(s_catch));
    s_catch.oddjob = s_catch.catcher = NET_CATCH_NONE;
}
int netCatchScenario(void) {
    return netIsActive() && s_state == NET_STATE_INGAME && !s_round.lobby && s_round.config.mode == NET_MODE_DEATHMATCH &&
           s_round.config.scenario == NET_SCENARIO_CATCH_ODDJOB;
}
/* The scenarios' rules step while the match is on: not in its warmup, nor once it has ended (its
 * results up, the last state kept for them; the phase stays IN_PROGRESS until the next round) */
static int netScenarioLive(void) { return s_phase == NET_PHASE_IN_PROGRESS && !s_match_ended; }
/* the rounds run while the match is on (not in its warmup, nor its results) */
int netCatchPlaying(void) { return netCatchScenario() && netScenarioLive(); }
int netCatchOddjob(void) { return netCatchScenario() ? s_catch.oddjob : NET_CATCH_NONE; }
int netCatchRound(void) { return s_catch.round; }
int netCatchResult(int *catcher) { if (catcher) *catcher = s_catch.catcher == NET_CATCH_NONE ? -1 : s_catch.catcher; return s_catch.result; }
int netCatchEscapes(int slot) { return netCatchScenario() && slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_catch.escapes[slot] : 0; }
int netCatchMsLeft(void) {
    const uint64_t now = sysGetMicroseconds();
    if (netCatchOddjob() == NET_CATCH_NONE || s_catch.end_us <= now) return 0;
    return (int)((s_catch.end_us - now) / 1000);
}
int netCatchMsIn(void) {
    const int left = netCatchMsLeft();
    return netCatchOddjob() == NET_CATCH_NONE ? 0 : (int)NET_CATCH_ROUND_MS - (left > 0 ? left : 0);
}
int netCatchHeadStart(void) { return netCatchOddjob() != NET_CATCH_NONE && netCatchMsIn() < (int)NET_CATCH_HEAD_START_MS; }
static void netCatchSend(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    u8 raw[32];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_CATCH_STATE);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netbufWriteU16(&buf, s_catch.round);
    netbufWriteU8(&buf, s_catch.oddjob);
    netbufWriteU8(&buf, s_catch.result);
    netbufWriteU8(&buf, s_catch.catcher);
    netbufWriteU32(&buf, (uint32_t)netCatchMsLeft());
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netbufWriteU8(&buf, s_catch.escapes[i]);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    s_catch.sent_us = sysGetMicroseconds();
}
static void netCatchReceive(ENetPeer *peer, struct netbuf *buf) {
    if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) return;
    const uint16_t round = netbufReadU16(buf);
    const uint8_t oddjob = netbufReadU8(buf), result = netbufReadU8(buf), catcher = netbufReadU8(buf);
    const uint32_t ms = netbufReadU32(buf);
    uint8_t escapes[GEVR_MAX_PLAYERS];
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) escapes[i] = netbufReadU8(buf);
    if (buf->error || netbufReadLeft(buf) || ms > NET_CATCH_ROUND_MS || result > NET_CATCH_RESULT_DOWN ||
        (oddjob != NET_CATCH_NONE && oddjob >= GEVR_MAX_PLAYERS) || (catcher != NET_CATCH_NONE && catcher >= GEVR_MAX_PLAYERS)) return;
    if (round != s_catch.round || oddjob != s_catch.oddjob)
        NET_LOG("catch: round %u, slot %d is Oddjob (%u ms)", round, oddjob == NET_CATCH_NONE ? -1 : oddjob, ms);
    s_catch.round = round;
    s_catch.oddjob = oddjob;
    s_catch.result = result;
    s_catch.catcher = catcher;
    memcpy(s_catch.escapes, escapes, sizeof(escapes));
    s_catch.end_us = sysGetMicroseconds() + (uint64_t)ms * 1000;
}
/* The host (gevr_catch.c): a new round with this Oddjob, after the last one's result */
void netCatchHostRound(int oddjob, int result, int catcher) {
    if (!netIsHost()) return;
    const int last = s_catch.oddjob < GEVR_MAX_PLAYERS ? s_catch.oddjob : -1;
    if (result == NET_CATCH_RESULT_ESCAPED && last >= 0 && s_catch.escapes[last] < 255) s_catch.escapes[last]++;
    s_catch.result = (uint8_t)result;
    s_catch.catcher = catcher >= 0 && catcher < GEVR_MAX_PLAYERS ? (uint8_t)catcher : NET_CATCH_NONE;
    s_catch.oddjob = oddjob >= 0 && oddjob < GEVR_MAX_PLAYERS ? (uint8_t)oddjob : NET_CATCH_NONE;
    if (s_catch.oddjob != NET_CATCH_NONE) s_catch.round++;
    s_catch.end_us = s_catch.oddjob == NET_CATCH_NONE ? 0 : sysGetMicroseconds() + (uint64_t)NET_CATCH_ROUND_MS * 1000;
    NET_LOG("catch: round %u, slot %d is Oddjob (last: slot %d, result %d, catcher %d, escapes %d)", s_catch.round,
            oddjob, last, result, catcher, last >= 0 ? s_catch.escapes[last] : 0);
    netCatchSend();
}
/* The host, each frame: the state again every two seconds (a late joiner's) */
void netCatchHostKeepSending(void) {
    if (netIsHost() && netCatchScenario() && sysGetMicroseconds() - s_catch.sent_us > 2000000) netCatchSend();
}
/*
 * Capture the flag (net_ctf.h): the host's flags and score, which every
 * machine plays by. The host steps the rules with the players as it has them
 * (gevr_ctf.c, on its own player's tick) and sends the state on each change
 * and every two seconds; a carried flag's place on screen is its carrier's
 * (gevr_ctf.c), so the message need not follow him. The score is the sides'
 * captures (netTeamScore).
 */
static NetCtfState s_ctf;
static uint64_t s_ctf_sent_us, s_ctf_step_us;
static void netCtfReset(void) {
    netCtfClear(&s_ctf);
    s_ctf_sent_us = s_ctf_step_us = 0;
}
int netCtfScenario(void) {
    return netIsActive() && s_state == NET_STATE_INGAME && !s_round.lobby && s_round.config.mode == NET_MODE_DEATHMATCH &&
           s_round.config.scenario == NET_SCENARIO_CTF;
}
/* the flags are in play while the match is on (not in its warmup, nor its results) */
int netCtfPlaying(void) { return netCtfScenario() && netScenarioLive(); }
/* its line on screen: the match on, and its results (the final score) */
int netCtfShown(void) { return netCtfScenario() && s_phase == NET_PHASE_IN_PROGRESS; }
const NetCtfState *netCtfState(void) { return &s_ctf; }
static const char *const s_ctf_event_words[] = { "-", "took", "dropped", "returned", "CAPTURED", "went home:" };
static void netCtfLogEvent(const char *who) {
    if (s_ctf.ev == NET_CTF_EV_NONE || s_ctf.ev > NET_CTF_EV_WENT_HOME) return;
    NET_LOG("ctf%s: event %u: slot %d %s the %s flag (score %u-%u)", who, s_ctf.seq,
            s_ctf.ev_slot == NET_CTF_NONE ? -1 : s_ctf.ev_slot, s_ctf_event_words[s_ctf.ev],
            s_ctf.ev_flag == 0 ? "red" : "blue", s_ctf.captures[0], s_ctf.captures[1]);
}
static void netCtfSend(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    u8 raw[128];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_CTF_STATE);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netbufWriteU8(&buf, s_ctf.bases);
    for (int t = 0; t < 2; t++)
        for (int k = 0; k < 3; k++) netbufWriteF32(&buf, s_ctf.base[t][k]);
    for (int f = 0; f < 2; f++) {
        netbufWriteU8(&buf, s_ctf.flag[f].state);
        netbufWriteU8(&buf, s_ctf.flag[f].carrier);
        for (int k = 0; k < 3; k++) netbufWriteF32(&buf, s_ctf.flag[f].pos[k]);
        netbufWriteU32(&buf, s_ctf.flag[f].back_ms);
    }
    for (int t = 0; t < 2; t++) netbufWriteU16(&buf, s_ctf.captures[t]);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netbufWriteU8(&buf, s_ctf.caps[i]);
    netbufWriteU16(&buf, s_ctf.seq);
    netbufWriteU8(&buf, s_ctf.ev);
    netbufWriteU8(&buf, s_ctf.ev_slot);
    netbufWriteU8(&buf, s_ctf.ev_flag);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    s_ctf_sent_us = sysGetMicroseconds();
}
static void netCtfReceive(ENetPeer *peer, struct netbuf *buf) {
    if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) return;
    NetCtfState in;
    netCtfClear(&in);
    in.bases = netbufReadU8(buf);
    for (int t = 0; t < 2; t++)
        for (int k = 0; k < 3; k++) in.base[t][k] = netbufReadF32(buf);
    for (int f = 0; f < 2; f++) {
        in.flag[f].state = netbufReadU8(buf);
        in.flag[f].carrier = netbufReadU8(buf);
        for (int k = 0; k < 3; k++) in.flag[f].pos[k] = netbufReadF32(buf);
        in.flag[f].back_ms = netbufReadU32(buf);
    }
    for (int t = 0; t < 2; t++) in.captures[t] = netbufReadU16(buf);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) in.caps[i] = netbufReadU8(buf);
    in.seq = netbufReadU16(buf);
    in.ev = netbufReadU8(buf);
    in.ev_slot = netbufReadU8(buf);
    in.ev_flag = netbufReadU8(buf);
    if (buf->error || netbufReadLeft(buf) || in.bases > 1 || !netCtfValid(&in)) return;
    for (int t = 0; t < 2; t++)
        for (int k = 0; k < 3; k++)
            if (!isfinite(in.base[t][k]) || !isfinite(in.flag[t].pos[k])) return;
    if (!in.bases) return;   /* the host has none yet: keep this machine's own */
    const bool news = in.seq != s_ctf.seq;
    /* the host's bases, logged as this machine's own are: they can come first (netSndReceive) */
    const bool bases_new = !s_ctf.bases || memcmp(s_ctf.base, in.base, sizeof(in.base)) != 0;
    s_ctf = in;
    if (bases_new)
        NET_LOG("ctf: bases at %.0f %.0f %.0f and %.0f %.0f %.0f (the host's)", in.base[0][0], in.base[0][1],
                in.base[0][2], in.base[1][0], in.base[1][1], in.base[1][2]);
    if (news) netCtfLogEvent(" rx");
}
/* Any machine, at a stage's start: its own bases until the host says its */
void netCtfOfferBases(const float red[3], const float blue[3]) {
    if (!netCtfScenario() || s_ctf.bases) return;
    netCtfSetBases(&s_ctf, red, blue);
    NET_LOG("ctf: bases at %.0f %.0f %.0f and %.0f %.0f %.0f", red[0], red[1], red[2], blue[0], blue[1], blue[2]);
}
/* The host, each frame of play (gevr_ctf.c): the rules' step, sent on a change and every two seconds */
void netCtfHostStep(const NetCtfPlayer *players, int n) {
    if (!netIsHost() || !netCtfPlaying()) return;
    const uint64_t now = sysGetMicroseconds();
    const uint32_t dt = s_ctf_step_us && now > s_ctf_step_us ? (uint32_t)((now - s_ctf_step_us) / 1000) : 0;
    const uint16_t seq = s_ctf.seq;
    s_ctf_step_us = now - (now - s_ctf_step_us) % 1000;   /* the part of a millisecond left over carries */
    const bool changed = netCtfStep(&s_ctf, players, n, dt) != 0;
    if (s_ctf.seq != seq) netCtfLogEvent("");
    if (changed || now - s_ctf_sent_us > 2000000) netCtfSend();
}
/*
 * Search and destroy (net_snd.h): the host's round, which every machine plays
 * by. The host steps the rules with the players as it has them (gevr_snd.c,
 * on its own player's tick) and sends the state on each change and every two
 * seconds; a client counts the time left down from the last it was sent. A
 * plant or defuse is held on the player's own machine: the host's own at once
 * (netSndHostAct), a client's asked (NET_MSG_SND_ACT) and ruled on the host's
 * next step by its own copy of them. The score is the sides' rounds
 * (netTeamScore).
 */
static NetSndState s_snd;
static uint64_t s_snd_sent_us, s_snd_step_us, s_snd_rx_us;
static uint8_t s_snd_asks[GEVR_MAX_PLAYERS];   /* the host: each slot's asked plant or defuse */
static void netSndReset(void) {
    netSndClear(&s_snd);
    s_snd_sent_us = s_snd_step_us = s_snd_rx_us = 0;
    memset(s_snd_asks, 0, sizeof(s_snd_asks));
}
int netSndScenario(void) {
    return netIsActive() && s_state == NET_STATE_INGAME && !s_round.lobby && s_round.config.mode == NET_MODE_DEATHMATCH &&
           s_round.config.scenario == NET_SCENARIO_SND;
}
/* the rounds run while the match is on (not in its warmup, nor its results) */
int netSndPlaying(void) { return netSndScenario() && netScenarioLive(); }
/* its line on screen and the dead held: the match on, and its results (the last round's end) */
int netSndShown(void) { return netSndScenario() && s_phase == NET_PHASE_IN_PROGRESS; }
const NetSndState *netSndState(void) { return &s_snd; }
/* the phase's time left: the host's own, a client's counted down from the last state */
uint32_t netSndMsLeft(void) {
    if (netIsHost() || !s_snd_rx_us) return s_snd.ms;
    const uint64_t gone = (sysGetMicroseconds() - s_snd_rx_us) / 1000;
    return gone >= s_snd.ms ? 0 : s_snd.ms - (uint32_t)gone;
}
static const char *const s_snd_results[] = { "-", "attackers eliminated", "defenders eliminated", "bomb defused",
                                             "the bomb went off", "time is up" };
static void netSndLogEvent(const char *who) {
    const int slot = s_snd.ev_slot == NET_SND_NONE ? -1 : s_snd.ev_slot;
    if (s_snd.ev == NET_SND_EV_ROUND)
        NET_LOG("snd%s: event %u: round %u begins (score %u-%u)", who, s_snd.seq, s_snd.round, s_snd.wins[0], s_snd.wins[1]);
    else if (s_snd.ev == NET_SND_EV_PLANTED)
        NET_LOG("snd%s: event %u: slot %d planted at %c (score %u-%u)", who, s_snd.seq, slot,
                s_snd.bomb_site < 2 ? 'A' + s_snd.bomb_site : '?', s_snd.wins[0], s_snd.wins[1]);
    else if (s_snd.ev == NET_SND_EV_END)
        NET_LOG("snd%s: event %u: round %u to %s: %s, slot %d (score %u-%u)", who, s_snd.seq, s_snd.round,
                s_snd.winner == 0 ? "red" : s_snd.winner == 1 ? "blue" : "-",
                s_snd.result <= NET_SND_R_TIME ? s_snd_results[s_snd.result] : "?", slot, s_snd.wins[0], s_snd.wins[1]);
}
static void netSndSend(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    u8 raw[128];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_SND_STATE);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netbufWriteU16(&buf, s_snd.round);
    netbufWriteU8(&buf, s_snd.phase);
    netbufWriteU32(&buf, s_snd.ms);
    netbufWriteU8(&buf, s_snd.sites);
    for (int k = 0; k < 2; k++)
        for (int j = 0; j < 3; j++) netbufWriteF32(&buf, s_snd.site[k][j]);
    netbufWriteU8(&buf, s_snd.bomb_site);
    for (int j = 0; j < 3; j++) netbufWriteF32(&buf, s_snd.bomb[j]);
    netbufWriteU8(&buf, s_snd.result);
    netbufWriteU8(&buf, s_snd.winner);
    for (int t = 0; t < 2; t++) netbufWriteU16(&buf, s_snd.wins[t]);
    netbufWriteU16(&buf, s_snd.seq);
    netbufWriteU8(&buf, s_snd.ev);
    netbufWriteU8(&buf, s_snd.ev_slot);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    s_snd_sent_us = sysGetMicroseconds();
}
static void netSndReceive(ENetPeer *peer, struct netbuf *buf) {
    if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) return;
    NetSndState in;
    netSndClear(&in);
    in.round = netbufReadU16(buf);
    in.phase = netbufReadU8(buf);
    in.ms = netbufReadU32(buf);
    in.sites = netbufReadU8(buf);
    for (int k = 0; k < 2; k++)
        for (int j = 0; j < 3; j++) in.site[k][j] = netbufReadF32(buf);
    in.bomb_site = netbufReadU8(buf);
    for (int j = 0; j < 3; j++) in.bomb[j] = netbufReadF32(buf);
    in.result = netbufReadU8(buf);
    in.winner = netbufReadU8(buf);
    for (int t = 0; t < 2; t++) in.wins[t] = netbufReadU16(buf);
    in.seq = netbufReadU16(buf);
    in.ev = netbufReadU8(buf);
    in.ev_slot = netbufReadU8(buf);
    if (buf->error || netbufReadLeft(buf) || !netSndValid(&in)) return;
    for (int j = 0; j < 3; j++)
        if (!isfinite(in.site[0][j]) || !isfinite(in.site[1][j]) || !isfinite(in.bomb[j])) return;
    if (!in.sites) return;   /* the host has none yet: keep this machine's own */
    const bool news = in.seq != s_snd.seq;
    /* the host's sites, logged as this machine's own are (netSndOfferSites): they can come before
     * this machine's stage start offers its own, which then says nothing (test_snd_sync, Linux) */
    const bool sites_new = !s_snd.sites || memcmp(s_snd.site, in.site, sizeof(in.site)) != 0;
    s_snd = in;
    if (sites_new)
        NET_LOG("snd: sites at %.0f %.0f %.0f and %.0f %.0f %.0f (the host's)", in.site[0][0], in.site[0][1],
                in.site[0][2], in.site[1][0], in.site[1][1], in.site[1][2]);
    s_snd_rx_us = sysGetMicroseconds();
    if (news) netSndLogEvent(" rx");
}
/* Any machine, at a stage's start: its own sites until the host says its */
void netSndOfferSites(const float a[3], const float b[3]) {
    if (!netSndScenario() || s_snd.sites) return;
    netSndSetSites(&s_snd, a, b);
    NET_LOG("snd: sites at %.0f %.0f %.0f and %.0f %.0f %.0f", a[0], a[1], a[2], b[0], b[1], b[2]);
}
/* The host, each frame of play (gevr_snd.c): the rules' step, sent on a change and every two seconds */
void netSndHostStep(const NetSndPlayer *players, int n) {
    if (!netIsHost() || !netSndPlaying()) return;
    const uint64_t now = sysGetMicroseconds();
    const uint32_t dt = s_snd_step_us && now > s_snd_step_us ? (uint32_t)((now - s_snd_step_us) / 1000) : 0;
    const uint16_t seq = s_snd.seq;
    s_snd_step_us = now - (now - s_snd_step_us) % 1000;   /* the part of a millisecond left over carries */
    const bool changed = netSndStep(&s_snd, players, n, dt) != 0;
    if (s_snd.seq != seq) netSndLogEvent("");
    if (changed || now - s_snd_sent_us > 2000000) netSndSend();
}
/* The host's ruling on a done plant or defuse (its own players' and bots' at once, a client's by its
 * copy of them): planted or defused, sent at once; 1 when it counted */
int netSndHostAct(int slot, int team, int act, const float pos[3], float slack) {
    if (!netIsHost() || !netSndPlaying() || slot < 0 || slot >= GEVR_MAX_PLAYERS) return 0;
    const int ok = act == NET_SND_ACT_PLANT ? netSndPlant(&s_snd, slot, team, pos, slack)
                 : act == NET_SND_ACT_DEFUSE ? netSndDefuse(&s_snd, slot, team, pos, slack) : 0;
    if (!ok) {
        NET_LOG("snd: slot %d's %s refused (phase %u, side %d, at %.0f %.0f %.0f)", slot,
                act == NET_SND_ACT_PLANT ? "plant" : "defuse", s_snd.phase, team, pos[0], pos[1], pos[2]);
        return 0;
    }
    netSndLogEvent("");
    netSndSend();
    return 1;
}
/* A client's done plant or defuse, asked of the host (the slot its own, or its split screen's) */
void netSndAsk(int slot, int act, const float pos[3]) {
    if (netIsHost() || !s_server_peer || !netSndPlaying() || slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    u8 raw[32];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_SND_ACT);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, (uint8_t)act);
    for (int j = 0; j < 3; j++) netbufWriteF32(&buf, pos[j]);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("snd: slot %d asks the host to %s at %.0f %.0f %.0f", slot, act == NET_SND_ACT_PLANT ? "plant" : "defuse",
            pos[0], pos[1], pos[2]);
}
/* The host's next step: a slot's asked plant or defuse, taken (0 none) */
int netSndTakeAsk(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return 0;
    const int act = s_snd_asks[slot];
    s_snd_asks[slot] = 0;
    return act;
}
static void netSndReceiveAsk(ENetPeer *peer, int slot, struct netbuf *buf, size_t size) {
    const uint8_t act = netbufReadU8(buf);
    float pos[3];
    for (int j = 0; j < 3; j++) pos[j] = netbufReadF32(buf);
    if (!netIsHost() || buf->error || size != 8 + 1 + 12 || slot < 0 || slot >= GEVR_MAX_PLAYERS ||
        !netPeerOwnsSlot(peer, slot) || (act != NET_SND_ACT_PLANT && act != NET_SND_ACT_DEFUSE) || !netSndPlaying()) return;
    if (!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) return;
    s_snd_asks[slot] = act;
    NET_LOG("snd: slot %d asked to %s (at %.0f %.0f %.0f on its machine)", slot, act == NET_SND_ACT_PLANT ? "plant" : "defuse",
            pos[0], pos[1], pos[2]);
}
/* A player's rung: their points (each kill one, a suicide one back), as every
 * machine counts them (the kills are synced), so no message says it */
int netGunGameRung(int slot) {
    extern s32 get_points_for_mp_player(s32 playernum);
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return 0;
    const int points = get_points_for_mp_player(slot);
    return points < 0 ? 0 : points >= netGunGameRungs() ? netGunGameRungs() - 1 : points;
}
int netActiveLoadoutItem(int slot, int k) {
    if (netGunGameActive())   /* the rung's gun, as a loadout's first: given at each spawn and preloaded */
        return slot >= 0 && slot < GEVR_MAX_PLAYERS && k == 0 ? netGunGameItem(netGunGameRung(slot)) : 0;
    if (netOddjobHatsActive())   /* each spawn holds a hat (the pads' count of throwing knives); the pads have more */
        return slot >= 0 && slot < GEVR_MAX_PLAYERS && k == 0 ? ITEM_THROWKNIFE : 0;
    if (slot >= 0 && slot == netCatchOddjob()) return 0;   /* Catch Oddjob: Oddjob is unarmed */
    return netIsActive() && s_round.config.loadouts && slot >= 0 && slot < GEVR_MAX_PLAYERS &&
           k >= 0 && k < 4 && netItemIndexOf(s_round.loadout[slot][k]) >= 0 ? s_round.loadout[slot][k] : 0;
}
const NetMatchConfig *netGetActiveMatchConfig(void) { return &s_round.config; }
/*
 * A player who dropped into the match and is choosing their character (the
 * Select Character panel, mpmenu.c) stands frozen where they joined; until
 * they choose, nothing hurts them. Only the machine they play on knows: a
 * player's own machine applies their damage (netApplyDamage: a copy takes
 * none of its own, and dies when its owner reports it dead), so the others'
 * shots land without harm and no message changes.
 */
static bool s_slot_choosing[GEVR_MAX_PLAYERS];
void netSetSlotChoosing(int slot, int choosing) {
    if (slot >= 0 && slot < GEVR_MAX_PLAYERS) s_slot_choosing[slot] = choosing != 0;
}
int netSlotChoosing(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_slot_choosing[slot] && netSlotIsLocalHuman(slot);
}
/*
 * The same, seen from any machine: a remote player's moves carry it
 * (UCMD_CHOOSING). Co-op's guards leave such a player be (they are unhurt
 * anyway) and they revive nobody until they choose, so a joiner left at the
 * panel is no invulnerable decoy nor a teammate's automatic revive.
 */
int netSlotChoosingSeen(int slot) {
    if (netSlotChoosing(slot)) return 1;
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_remote_active[slot] &&
           (s_remote_moves[slot].ucmd & UCMD_CHOOSING) != 0;
}
int netDamageAllowed(int attacker, int target) {
    if (!netIsActive()) return 1;
    if (target < 0 || target >= GEVR_MAX_PLAYERS || attacker >= GEVR_MAX_PLAYERS) return 0;
    if (netSlotChoosing(target)) return 0;
    if (netHordeSetupBreak()) return 0;   /* Horde's setup break: nobody is hurt until START WAVE */
    if (attacker < 0) return 1; /* Environmental damage has no player attacker. */
    /* co-op: the guards are the enemy; a teammate hurts only with friendly fire on */
    if (netModePve(s_round.config.mode)) return attacker == target || s_round.config.friendly_fire;
    /* Catch Oddjob: only Oddjob is hurt, by the hunters, once his head start is over */
    if (netCatchScenario() && !netCatchDamageAllowed(netCatchOddjob(), attacker, target, netCatchHeadStart())) return 0;
    return netTeamDamageAllowed(s_round.config.scenario, s_round.config.friendly_fire,
        attacker == target, s_round.team[attacker], s_round.team[target]);
}
/* Every stage takes the host's player count (net_match.c), so any listed stage
 * the campaign's cartridge has the setup for (netStagePlayable: a ROM hack
 * lacks some) can be picked, voted for or rotated to whoever is in the lobby. */
int netStageEligible(int idx) {
    return idx >= 0 && idx < netStageCount() && netStagePlayable(netStage(idx)->level_id, NET_MODE_DEATHMATCH);
}
/* the same for Horde's list (its first entries) */
int netHordeStageEligible(int idx) {
    return idx >= 0 && idx < netHordeStageCount() && netStagePlayable(netStage(idx)->level_id, NET_MODE_HORDE);
}
/* A map the campaign's cartridge cannot play in mode (a saved choice from
 * another campaign): the list's first it can, as the game's own menu lists
 * only the hack's maps. Every campaign plays some; failing that, the code. */
static uint8_t netPlayableStage(unsigned code, int mode, int count) {
    if (netStagePlayable(code, mode)) return (uint8_t)code;
    for (int i = 0; i < count; i++)
        if (netStagePlayable(netStage(i)->level_id, mode)) return netStage(i)->level_id;
    return (uint8_t)code;
}
static char s_slot_app_version[GEVR_MAX_PLAYERS][32];
static char s_local_app_version[32] = "";
/* Each player's friend code, "" none (the launcher roster's Add friend): sent as a player
 * joins or gets one, and passed on by the host (NET_MSG_FRIEND_CODE). Only while that
 * player lets others find them (vr_friends.cpp gevrFriendsTick). */
static char s_slot_friend_code[GEVR_MAX_PLAYERS][16];
static char s_local_friend_code[16] = "";
/* Each player's reload, NET_RELOAD_* (the roster's Reload, the lobby list's count): from
 * HELLO and NET_MSG_RELOAD_MODE, passed on by the host; this player's from vr_friends.cpp. */
static uint8_t s_slot_reload[GEVR_MAX_PLAYERS];
static uint8_t s_local_reload = NET_RELOAD_UNKNOWN;

extern char VrPlayerName[];   /* port/vr/vr_settings_defaults.c: the launcher's "Your name" */

/*
 * A name off the wire, as the lobby keeps it: printable ASCII (the game's font
 * draws it over the player's head, and '|' separates the lobby service's
 * fields), at most the launcher's 15 characters, trimmed, never empty. Read no
 * further than end: the sender's terminator isn't trusted.
 */
static void netCleanName(char *dst, const char *src, const char *end)
{
    int n = 0;
    for (const char *c = src; c && c < end && *c && n < 15; c++) {
        if (*c >= 0x20 && *c <= 0x7e && *c != '|' && (n > 0 || *c != ' ')) dst[n++] = *c;
    }
    while (n > 0 && dst[n - 1] == ' ') n--;
    dst[n] = '\0';
    if (n == 0) snprintf(dst, GEVR_MAX_NAME_LEN, "Player");
}

/* Host: a joining player's name, numbered when it's someone else's already ("Agent 2"). */
static void netSetJoinerName(int slot, const char *src, const char *end)
{
    char clean[GEVR_MAX_NAME_LEN];
    char *dst = s_lobby_state.slots[slot].name;
    netCleanName(clean, src, end);
    snprintf(dst, GEVR_MAX_NAME_LEN, "%s", clean);
    for (int k = 2; k <= GEVR_MAX_PLAYERS + 1; k++) {
        bool taken = false;
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            if (i != slot && s_lobby_state.slots[i].connected
                && strcasecmp(s_lobby_state.slots[i].name, dst) == 0) taken = true;
        }
        if (!taken) return;
        snprintf(dst, GEVR_MAX_NAME_LEN, "%.13s %d", clean, k);
    }
}

static uint32_t s_rng_seed = 0;

uint32_t netGetRandomSeed(void) {
    return s_rng_seed;
}

/* ENet Peer to slot mapping on host */
extern s32 D_80048394;
extern s32 D_800483A8;
static void netBroadcastBuf(struct netbuf *buf, uint8_t channel, uint32_t flags, ENetPeer *except);
static void netHostDropSlot(int slot, ENetPeer *stale);
static void netHostParkPeer(ENetPeer *peer);
static void netHostLost(ENetPeer *peer);
static void netReturnToHost(ENetPeer *peer);
static uint64_t s_woke_us;
static bool netSlotGoneQuiet(int i, const NetLobbySlot *next, uint32_t epoch);
static void netElectHost(void);
static void netNotice(const char *text);
static void netAnnounceSlotLeft(int slot, const char *what);

/*
 * A player leaves: the kills against them go to their killers' score bank
 * (gevr_score_bank, counted in the points and the awards with the
 * per-victim table). The bank was kill_count until 2026-09-30, which the
 * game's kill message also increments on every kill, so every kill scored
 * twice (three kills read as six, the cap of five was skipped).
 */
static void netForgetPlayerScore(int slot) {
    netInvalidateHitSlot(slot);
    if(netIsHost() && slot>=0 && slot<GEVR_MAX_PLAYERS) {if(!++s_hit_life[slot])++s_hit_life[slot];memset(&s_clock_sync[slot],0,sizeof(s_clock_sync[slot]));s_clock_probe_us[slot]=0;s_clock_pending[slot].nonce=0;}
    if (slot >= 0 && slot < GEVR_MAX_PLAYERS) s_hit_move_seen[slot]=false;
    if (s_state != NET_STATE_INGAME || slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (netScenarioHasTeams(s_round.config.scenario) && s_round.team[slot] < 2) {
        int points = g_playerPlayerData[slot].gevr_score_bank;
        for (int v=0;v<GEVR_MAX_PLAYERS;v++)
            points += netTeamKillPoints(s_round.team[slot], s_round.team[v], g_playerPlayerData[slot].kill_counts[v]);
        s_round.departed_score[s_round.team[slot]] += points;
    }
    for (int shooter = 0; shooter < GEVR_MAX_PLAYERS; shooter++) {
        if (shooter != slot) {
            g_playerPlayerData[shooter].gevr_score_bank += netScenarioHasTeams(s_round.config.scenario) ?
                netTeamKillPoints(s_round.team[shooter], s_round.team[slot], g_playerPlayerData[shooter].kill_counts[slot]) :
                g_playerPlayerData[shooter].kill_counts[slot];
            g_playerPlayerData[shooter].kill_counts[slot] = 0;
        }
    }
    memset(g_playerPlayerData[slot].kill_counts, 0, sizeof(g_playerPlayerData[slot].kill_counts));
    g_playerPlayerData[slot].gevr_score_bank = 0;
    g_playerPlayerData[slot].kill_count = 0;
}

/* The host's character for each place's bot (#397), + 1; 0: none, the leads' order */
static uint8_t s_bot_chr_pick[GEVR_MAX_PLAYERS];
/* The host's bots in a saved face (netHostSetBotFace): the face each place's bot is
 * to wear (+ 1; 0: none, Bots' face), and the face each bot wears now (+ 1) */
static uint8_t s_bot_face_pick[GEVR_MAX_PLAYERS];
/* each bot's number (1..7, the editor's "Bot N", 0: not a bot), the smallest free
 * as it comes in: the place for its own look and personality (VrMpBotLook/Pers) */
static uint8_t s_bot_number[GEVR_MAX_PLAYERS];
static int s_bot_names_from = -1;   /* a session's first name in the bots' list */
static uint8_t s_bot_face_on[GEVR_MAX_PLAYERS];

static void netResetLobbyState(void) {
    s_sessions++;
    memset(s_bot_chr_pick, 0, sizeof(s_bot_chr_pick));
    memset(s_bot_face_pick, 0, sizeof(s_bot_face_pick));
    memset(s_bot_number, 0, sizeof(s_bot_number));
    s_bot_names_from = -1;
    memset(s_bot_face_on, 0, sizeof(s_bot_face_on));
    netClearHostHits();
    if(netIsHost())netResetCombatEpoch();
    else {s_combat_epoch=0;memset(s_hit_life,0,sizeof(s_hit_life));memset(s_clock_sync,0,sizeof(s_clock_sync));}
    memset(&s_lobby_state, 0, sizeof(s_lobby_state));
    s_lobby_state.header.magic = GEVR_NET_MAGIC;
    s_lobby_state.header.version = GEVR_NET_VERSION;
    s_lobby_state.header.msg_type = NET_MSG_LOBBY_STATE;
    /* the defaults; the host's launcher page sets its own before hosting */
    s_lobby_state.config.stage = 27;            /* Bunker II */
    s_lobby_state.config.scenario = 0;          /* Normal */
    s_lobby_state.config.weapon_set = 4;        /* Power Weapons */
    s_lobby_state.config.game_length = 2;       /* 10 minutes */
    s_lobby_state.config.friendly_fire = 1;
    s_lobby_state.config.health = 5;            /* Normal */
    s_lobby_state.config.max_players = 4;       /* the host picks 2..8 */
    s_lobby_state.config.custom_set[0] = ITEM_TT33;   /* the Rockets set's guns, until the host picks */
    s_lobby_state.config.custom_set[1] = ITEM_SKORPION;
    s_lobby_state.config.custom_set[2] = ITEM_AK47;
    s_lobby_state.config.custom_set[3] = ITEM_ROCKETLAUNCH;
    s_lobby_state.config.bot_count = 3;
    s_lobby_state.config.bot_difficulty = NET_BOT_NORMAL;
    netLatchRoundSettings();
    s_lobby_open = false;
    s_warmup_started = s_start_requested = s_vote_requested = false;
    s_warmup_end_us = 0;
    memset(s_client_can_be_kicked, 0, sizeof(s_client_can_be_kicked));
    memset(s_client_caps, 0, sizeof(s_client_caps));
    memset(s_client_caps_known, 0, sizeof(s_client_caps_known));
    memset(s_client_input, NET_INPUT_UNKNOWN, sizeof(s_client_input));
    memset(s_input_table_sent, NET_INPUT_UNKNOWN, sizeof(s_input_table_sent));
    memset(s_client_platform, NET_PLATFORM_UNKNOWN, sizeof(s_client_platform));
    memset(s_platform_table_sent, NET_PLATFORM_UNKNOWN, sizeof(s_platform_table_sent));
    s_input_table_resend = true;
    s_match_ended = false;
    s_results_deadline_us = 0;
    s_lobby_code[0] = '\0';
    s_lobby_token[0] = '\0';
    s_game_name[0] = '\0';
    s_lobby_max_players = GEVR_MAX_PLAYERS;
    s_host_heard_us = 0;
    
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        s_remote_active[i] = false;
        s_client_peers[i] = NULL;
        s_slot_app_version[i][0] = '\0';
        s_slot_friend_code[i][0] = '\0';
        s_slot_reload[i] = NET_RELOAD_UNKNOWN;
        s_slot_grace_us[i] = 0;
        s_slot_away[i] = s_slot_new_link[i] = false;
        s_slot_heard_us[i] = 0;
        s_lobby_state.slots[i].team = s_round.team[i] = NET_TEAM_NONE;
        s_lobby_state.slots[i].owner_slot = 0xFF;
        s_lobby_state.slots[i].ping_ms = NET_PING_UNKNOWN;
        memset(&s_remote_moves[i], 0, sizeof(s_remote_moves[i]));
        memset(&s_remote_players[i], 0, sizeof(s_remote_players[i]));
    }
}

bool netInit(void) {
    netClearVotes(-1);   /* -1 is "no vote"; zero would be the first stage (see netLobbyHostLaunchMatch) */
    if (s_initialized) return true;
    
    if (enet_initialize() != 0) {
        NET_ERR("Failed to initialize ENet!");
        return false;
    }
    
    s_initialized = true;
    s_state = NET_STATE_OFFLINE;
    netResetLobbyState();
    NET_LOG("Network subsystem initialized successfully.");
    return true;
}

void netShutdown(void) {
    if (!s_initialized) return;
    
    netDisconnect();
    netIceStop();
    enet_deinitialize();
    s_initialized = false;
    s_state = NET_STATE_OFFLINE;
    NET_LOG("Network subsystem shutdown.");
}

/* A dedicated server (port/server): nobody plays at this machine. The game asks
 * at run time, so the headset runs the same code (docs/dedicated-server.md).
 * Its seat, slot 0, is a spectator for good: in no round, never shot, never a
 * bot's target, following whoever is alive, so its view pass still runs the
 * world's once-a-frame work (lv.c) where the players are. */
static bool s_dedicated;
static bool s_join_as_spectator = false;
static bool netDedicatedSeat(int slot) { return s_dedicated && slot == s_local_slot && slot >= 0; }
bool netSlotIsPermanentSpectator(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS &&
           (netDedicatedSeat(slot) || s_lobby_state.slots[slot].spectator == NET_SPECTATOR_PERMANENT);
}
void netSetJoinAsSpectator(int spectator) { s_join_as_spectator = spectator != 0; }
bool netGetJoinAsSpectator(void) { return s_join_as_spectator; }

/*
 * Test copies (GEVR_TEST_LOOPBACK set, tools/gevr_coop_playtest.py): every socket on
 * 127.0.0.1. Windows Firewall asks about each new program path that listens on the
 * network, and a test build's copies run from new folders each time, so every run left
 * a rule and a prompt; it never filters the loopback, so the tests need neither.
 */
bool netTestLoopback(void) {
    static int s_loopback = -1;
    if (s_loopback < 0) {
        const char *v = getenv("GEVR_TEST_LOOPBACK");
        s_loopback = v && v[0] && strcmp(v, "0") != 0;
    }
    return s_loopback != 0;
}

/* The host listening at ip:port (port 0: any the system picks, a couch party's) */
/*
 * The game's UDP port. 2026-12-07, the owner hosting on Linux: "Failed to create ENet
 * host on port 27007!". Another program on that computer held 27007: our dedicated
 * server's service (tools/gevr-server-setup.sh) or another copy of the game, and the
 * log never said so. A player's game (NET_PORT_GAME) now takes 27007, or the first
 * free port from NET_PORT_FALLBACK_FIRST. The log says why and which port, and the LAN
 * beacon names the port the socket holds (netGetHostPort). A port asked for by number
 * (a dedicated server's --port) is that port or nothing: its firewall and forwards
 * name it. Internet games go over ICE (the virtual transport), where any port does.
 */
#define NET_PORT_GAME 0xFFFFu   /* netCreateHost: GEVR_DEFAULT_PORT or a fallback (0 stays "any port": the loopback parties) */
#define NET_PORT_FALLBACK_FIRST 27050   /* past the LAN discovery port (27008) and a server's ICE ports (27010-27049) */
#define NET_PORT_FALLBACK_COUNT 10
static char s_host_error[192];   /* why the last host start failed (netHostError), for the menu */

uint16_t netGetHostPort(void) { return s_host ? s_host->address.port : 0; }
const char *netHostError(void) { return s_host_error; }

static int netSocketErrno(void) {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

/* Why no UDP socket opens on this address. ENet frees its socket after a failed
 * bind, which loses the error on Windows, so the socket is made and bound again
 * here, as enet_host_create does, to read it. Returns 1 when the bind failed (another
 * port may do), 0 when no socket opens at all (no port will). */
static int netHostBindError(const ENetAddress *address, char *text, size_t size) {
    int err = 0, bindFailed = 1;
    ENetSocket sock = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (sock == ENET_SOCKET_NULL) {
        err = netSocketErrno();
        bindFailed = 0;
    } else {
        enet_socket_set_option(sock, ENET_SOCKOPT_IPV6_V6ONLY, 0);
        if (enet_socket_bind(sock, address) < 0) err = netSocketErrno();
        enet_socket_destroy(sock);
    }
#ifdef _WIN32
    if (!bindFailed && err == WSAEAFNOSUPPORT)
        snprintf(text, size, "IPv6 is off on this computer, and the game's network needs it (also for IPv4)");
    else if (err == WSAEADDRINUSE)
        snprintf(text, size, "UDP port %u is in use by another program (another copy of the game, or a GoldenEye VR server)", (unsigned)address->port);
    else if (err == WSAEACCES)
        snprintf(text, size, "UDP port %u is reserved by Windows or held by another program", (unsigned)address->port);
    else
        snprintf(text, size, "the UDP %s on port %u failed (Windows socket error %d)", bindFailed ? "bind" : "socket", (unsigned)address->port, err);
#else
    if (!bindFailed && err == EAFNOSUPPORT)
        snprintf(text, size, "IPv6 is off on this computer (ipv6.disable=1?), and the game's network needs it (also for IPv4)");
    else if (err == EADDRINUSE)
        snprintf(text, size, "UDP port %u is in use by another program (another copy of the game, or a GoldenEye VR server)", (unsigned)address->port);
    else
        snprintf(text, size, "the UDP %s on port %u failed: %s", bindFailed ? "bind" : "socket", (unsigned)address->port, err ? strerror(err) : "unknown");
#endif
    return bindFailed;
}

/* The game's one port used, said in the log and, under tools/gevr_run_tests.py, appended to
 * GEVR_TEST_PORT_FILE: the runner fails a test without its port mark whose copies host on
 * the port or join a host on it (tests delete their game folders, so not from the log) */
static void netGamePortUsed(const char *what, const char *addr, unsigned port) {
    const char *path = getenv("GEVR_TEST_PORT_FILE");
    FILE *f;

    NET_LOG("game port: %s %s:%u", what, addr, port);
    if (path && path[0] && (f = fopen(path, "a")) != NULL) {
        fprintf(f, "%s %s:%u\n", what, addr, port);
        fclose(f);
    }
}

/* An ENet host on ip:port; NET_PORT_GAME is GEVR_DEFAULT_PORT, else the next free
 * fallback port. NULL with s_host_error set when none opens. */
static ENetHost *netCreateHost(const char *ip, uint16_t port) {
    ENetAddress address;
    enet_address_set_ip(&address, netTestLoopback() ? "127.0.0.1" : ip);
    const int fallback = port == NET_PORT_GAME;
    address.port = fallback ? GEVR_DEFAULT_PORT : port;
    s_host_error[0] = '\0';
    for (int i = 0;; i++) {
        ENetHost *host = enet_host_create(&address, NET_HOST_PEERS, NET_CHAN_MAX, 0, 0, 0);
        if (host) {
            /* tools/gevr_run_tests.py: a test whose game logs this hosts on the game's one
             * port, and carries the mark that runs such tests one at a time */
            if (fallback)
                netGamePortUsed("hosting on", netTestLoopback() ? "127.0.0.1" : ip, (unsigned)address.port);
            if (i > 0)
                NET_LOG("Hosting on UDP port %u instead of %u: %s. Direct IP players add :%u to the address; LAN and internet players find it as usual",
                        (unsigned)address.port, (unsigned)GEVR_DEFAULT_PORT, s_host_error, (unsigned)address.port);
            s_host_error[0] = '\0';
            return host;
        }
        char why[sizeof(s_host_error)];
        const int bindFailed = netHostBindError(&address, why, sizeof(why));
        if (i == 0) snprintf(s_host_error, sizeof(s_host_error), "%s", why);   /* the first port's reason: the one to fix */
        NET_ERR("Failed to create ENet host on port %u: %s", (unsigned)address.port, why);
        if (!fallback || !bindFailed || i >= NET_PORT_FALLBACK_COUNT) return NULL;
        address.port = (uint16_t)(NET_PORT_FALLBACK_FIRST + i);
    }
}

static bool netHostStartOn(const char *ip, uint16_t port) {
    if (!s_initialized && !netInit()) return false;
    netDisconnect();

    s_host = netCreateHost(ip, port);
    if (!s_host) return false;
    netHostSetUp();
    
    s_state = NET_STATE_HOSTING_LOBBY;
    s_join_as_spectator = false;
    s_phase = NET_PHASE_WAITING;
    s_max_players = GEVR_MAX_PLAYERS;
    s_host_slot = 0;
    s_round_reset_pending = false;
    s_round_reset_loading = false;
    s_start_after_load = false;
    s_next_round_at_us = 0;
    s_local_slot = 0;
    s_local_slots[0] = 0;
    for (int k = 1; k < GEVR_MAX_LOCAL_PLAYERS; k++) s_local_slots[k] = -1;
    s_local_count = s_dedicated ? 0 : 1;
    netResetLobbyState();
    
    /* Host occupies slot 0 */
    s_lobby_state.slots[0].connected = 1;
    s_lobby_state.slots[0].ready = 1;
    s_lobby_state.slots[0].chr_id = 0; /* James Bond */
    s_lobby_state.slots[0].owner_slot = 0;
    netCleanName(s_lobby_state.slots[0].name, VrPlayerName, VrPlayerName + strlen(VrPlayerName));
    strncpy(s_slot_app_version[0], s_local_app_version, sizeof(s_slot_app_version[0]) - 1);
    if (s_dedicated) {
        static const char server_name[] = "Server";
        s_lobby_state.slots[0].spectator = 1;
        netCleanName(s_lobby_state.slots[0].name, server_name, server_name + sizeof(server_name) - 1);
    }

    player_char[0] = 0;

    /* Pre-seated local split-screen guests on the host (flat builds) */
    if (!s_dedicated && s_local_desired_count > 1) {
        int want = s_local_desired_count;
        if (want > GEVR_MAX_LOCAL_PLAYERS) want = GEVR_MAX_LOCAL_PLAYERS;
        for (int seat = 1; seat < want; seat++) {
            const NetLocalSeatConfig *cfg = &s_local_seat_cfg[seat];
            char defname[GEVR_MAX_NAME_LEN];
            const char *gname = cfg->configured && cfg->name[0] ? cfg->name : NULL;
            if (!gname) {
                snprintf(defname, sizeof(defname), "%s (%d)", s_lobby_state.slots[0].name, seat + 1);
                gname = defname;
            }
            uint8_t chr_id = cfg->configured && cfg->chr_id < netCharacterCount() ? cfg->chr_id : (uint8_t)seat;
            uint8_t input_cls = cfg->configured ? cfg->input_class : NET_INPUT_PAD;
            netRequestAddLocalGuest(gname, chr_id, input_cls, cfg->configured ? cfg->loadout : NULL);
        }
    }
    
    NET_LOG("Multiplayer server hosted on port %u", (unsigned)netGetHostPort());
    return true;
}

bool netHostStart(uint16_t port) {
    return netHostStartOn("0.0.0.0", port ? port : NET_PORT_GAME);
}

/*
 * Couch co-op (2026-11-25): the solo campaign for the players at one screen,
 * as an online co-op party (docs/issue-94-coop.md) hosted on this machine
 * only. The host listens on the loopback, and nothing lists it: no LAN
 * beacon, lobby service, ICE or joinable presence. Its players are this
 * machine's seats (input.c), and a pad's START drops in during a mission as
 * an online party's local guest does. Leaving the party's menus ends it.
 */
static bool s_couch_coop;
static bool s_couch_starting;   /* netHostStartOn seats its guests before s_couch_coop is set */

int netCouchCoopActive(void) { return s_couch_coop && netIsActive(); }

bool netCouchCoopStart(int seats) {
    if (netIsActive()) return false;
    if (seats < 1) seats = 1;
    if (seats > NET_COOP_MAX_PLAYERS) seats = NET_COOP_MAX_PLAYERS;
    netSetLocalDesiredCount(seats);   /* netHostStartOn seats the guests */
    s_couch_starting = true;
    const bool hosted = netHostStartOn("127.0.0.1", 0);
    s_couch_starting = false;
    netSetLocalDesiredCount(1);       /* an online host later seats its own */
    if (!hosted) return false;
    s_couch_coop = true;
    if (s_local_count < seats)
        NET_ERR("couch co-op: %d of %d seats taken", s_local_count, seats);
    NetMatchConfig c = netMatchConfigFromSettings();
    c.mode = NET_MODE_COOP;
    c.stage = NET_COOP_FRONT_STAGE;
    c.difficulty = 0;
    c.max_players = NET_COOP_MAX_PLAYERS;
    c.fun_flags = (uint8_t)(c.fun_flags & ~NET_COOP_FAST_REINFORCEMENTS);
    if (VrCoopFastReinforcements) c.fun_flags |= NET_COOP_FAST_REINFORCEMENTS;
    c.drop_weapon = VrMpDropWeapon ? 1 : 0;
    netLobbySetConfig(&c);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected) s_lobby_state.slots[i].ready = 1;
    if (netGetMatchConfig()->mode != NET_MODE_COOP || !netLobbyHostLaunchMatch()) {
        NET_ERR("couch co-op: the party could not start");
        netDisconnect();
        return false;
    }
    netApplyMatchConfig();
    NET_LOG("couch co-op: %d player(s) on this screen", s_local_count);
    return true;
}

/*
 * Practice (2026-12-03, GE32's): a deathmatch against the host's bots on this
 * machine only, hosted as couch co-op is (the loopback, in no list). The
 * Multiplayer folder's Practice page sets the scenario, map, bots, their
 * skill and the weapons (goldeneye-vr.ini's Mp choices, the Host page's own);
 * its START loads the map once, straight into the match: no pre-match lobby,
 * no warmup. Eight players at most, as online (the owner, 2026-12-03).
 * netPracticeHost first, then the player's character and loadout
 * (the engine's), then netPracticeLaunch.
 */
static bool s_practice;
static void netBeginRoundReset(bool start);

int netPracticeActive(void) { return s_practice && netIsActive(); }

/* The config Practice plays: the saved deathmatch choices, Fixed bots */
NetMatchConfig netPracticeConfig(void) {
    extern int VrMpMode;
    const int mode = VrMpMode;
    VrMpMode = NET_MODE_DEATHMATCH;   /* the deathmatch fields, whatever the Host page last hosted */
    NetMatchConfig c = netMatchConfigFromSettings();
    VrMpMode = mode;
    c.mode = NET_MODE_DEATHMATCH;
    c.bot_mode = NET_BOT_FIXED;
    if (c.bot_count < 1) c.bot_count = 1;
    if (c.bot_count > GEVR_MAX_PLAYERS - 1) c.bot_count = GEVR_MAX_PLAYERS - 1;
    c.max_players = (uint8_t)(c.bot_count + 1);   /* a team scenario's size wins (netConfigSlots) */
    c.lobby = 0;
    c.warmup = NET_WARMUP_RULE_OFF;
    c.spectators = 0;
    {
        extern int VrPracticeCheats;   /* its Cheats page's, not the Host page's */
        c.fun_flags = (uint8_t)((c.fun_flags & ~NET_PRACTICE_FUN) | (VrPracticeCheats & NET_PRACTICE_FUN));
    }
    return c;
}

/* Turbo mode in Practice (cheat.c cheatIsActive: lv.c turns it on as a stage starts, and
 * the stage's end off, as the game's cheats) */
int netPracticeTurbo(void) {
    extern int VrPracticeCheats;
    return netPracticeActive() && (VrPracticeCheats & NET_PRACTICE_TURBO) != 0;
}

static void netSetSlotWatch(int slot, int want);
/* Watch bots / Watch gun game: the saved choice, on a scenario that has it */
static bool netPracticeWatchFor(int scenario) {
    extern int VrPracticeCheats;
    return (VrPracticeCheats & NET_PRACTICE_WATCH) && netScenarioWatchable(scenario);
}
int netPracticeWatching(void) { return netPracticeWatchFor(netPracticeConfig().scenario); }
const char *netPracticeScenarioName(void) {
    const int scenario = netPracticeConfig().scenario;
    if (netPracticeWatchFor(scenario)) return scenario == NET_SCENARIO_GUN_GAME ? "Watch Gun Game" : "Watch Bots";
    return netScenarioName(scenario);
}

/* The Cheats page's toggles (gevr_online.c): one of NET_PRACTICE_CHEATS, saved by the caller;
 * the Scenario row's Watch (NET_PRACTICE_WATCH) shares the setting and stays */
int netPracticeCheat(int bit) {
    extern int VrPracticeCheats;
    return (VrPracticeCheats & bit) != 0;
}
void netPracticeToggleCheat(int bit) {
    extern int VrPracticeCheats;
    VrPracticeCheats = (VrPracticeCheats ^ (bit & NET_PRACTICE_CHEATS)) & NET_PRACTICE_SAVED;
}

/* The bots a Practice config plays with: a team scenario's size caps them */
int netPracticeBotCount(const NetMatchConfig *c) {
    const int room = netConfigMaxPlayers(c) - 1;
    return c->bot_count > room ? room : c->bot_count;
}

int netPracticeHost(void) {
    if (netIsActive()) return 0;
    netSetLocalDesiredCount(1);
    if (!netHostStartOn("127.0.0.1", 0)) return 0;
    s_practice = true;
    const NetMatchConfig c = netPracticeConfig();
    netLobbySetConfig(&c);
    if (netGetMatchConfig()->mode != NET_MODE_DEATHMATCH || netGetMatchConfig()->bot_mode != NET_BOT_FIXED) {
        NET_ERR("practice: the config was refused");
        netDisconnect();
        return 0;
    }
    /* Watch bots: the host's own seat watches from the first round (#396, the roster's
     * latch takes the request), its place kept, the bots the players */
    if (netPracticeWatchFor(c.scenario)) netSetSlotWatch(s_local_slot, 1);
    /* a team scenario: the player on red, the bots filling both sides (netUpdateBots);
     * on no side they were everyone's foe and the bots one short a side */
    else if (netScenarioHasTeams(c.scenario) && s_local_slot >= 0 && s_local_slot < GEVR_MAX_PLAYERS)
        s_lobby_state.slots[s_local_slot].team = NET_TEAM_RED;
    return 1;
}

/* A test's (bondview2.c "stage<N>" in Practice, test_campaign_level_sweep.py): the next
 * round on the Deathmatch list's stage code, straight into play as Practice's Restart
 * match loads it. 0 when Practice is not hosting or the code is not a listed stage. */
int netPracticeLoadStage(int code) {
    if (!s_practice || !netIsHost() || !netStageEligible(netStageIndexOf((uint8_t)code))) return 0;
    s_lobby_state.config.stage = (uint8_t)code;
    netLatchRoundSettings();
    netBeginRoundReset(true);
    return 1;
}

int netPracticeLaunch(void) {
    if (!s_practice || !netIsHost()) return 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected) s_lobby_state.slots[i].ready = 1;
    if (!netLobbyHostLaunchMatch()) {
        NET_ERR("practice: the match could not start");
        netDisconnect();
        return 0;
    }
    /* the map's load is the round's: into play once loaded (netReadyProgress), as a lobby's START */
    netBeginRoundReset(true);
    const NetMatchConfig *c = &s_round.config;
    {
        extern int VrPracticeCheats;
        NET_LOG("practice: %s, %s, %d bot(s) (%s), %s, rules 0x%02x%s%s", netStageName(netStageIndexOf(c->stage)), netScenarioName(c->scenario),
                netPracticeBotCount(c), netBotDifficultyName(c->bot_difficulty), netWeaponSetName(c->weapon_set), c->fun_flags,
                (VrPracticeCheats & NET_PRACTICE_TURBO) ? ", Turbo mode" : "",
                netLocalIsSpectator() ? ", the host watches" : "");
    }
    return 1;
}

/*
 * Solo Horde (owner 2026-12-06: "play horde mode MR solo first and foremost"): the
 * Multiplayer folder's Horde page hosts Horde as Practice does, on the loopback, in no
 * list, never joinable but by this screen's own players; its saved map, first wave and
 * Your House (netMatchConfigFromSettings), into the run's setup break. netHordeSoloHost,
 * then the player's character and loadout, then netHordeSoloLaunch.
 */
static bool s_horde_solo;
int netHordeSoloActive(void) { return s_horde_solo && netIsActive(); }

int netHordeSoloHost(void) {
    extern int VrMpMode;
    if (netIsActive()) return 0;
    netSetLocalDesiredCount(1);
    if (!netHostStartOn("127.0.0.1", 0)) return 0;
    s_horde_solo = true;
    const int mode = VrMpMode;
    VrMpMode = NET_MODE_HORDE;
    NetMatchConfig c = netMatchConfigFromSettings();
    VrMpMode = mode;
    c.spectators = 0;
    netLobbySetConfig(&c);
    if (netGetMatchConfig()->mode != NET_MODE_HORDE) {
        NET_ERR("solo horde: the config was refused");
        netDisconnect();
        return 0;
    }
    return 1;
}

int netHordeSoloLaunch(void) {
    if (!s_horde_solo || !netIsHost()) return 0;
    if (!netLobbyHostLaunchMatch()) {
        NET_ERR("solo horde: the run could not start");
        netDisconnect();
        return 0;
    }
    {
        const NetMatchConfig *c = netGetMatchConfig();
        NET_LOG("solo horde: %s%s, wave %d", netStageName(netStageIndexOf((uint8_t)netStageLevelId(c->stage))),
                netStageIsHouse(c->stage) ? " (your house)" : "", c->horde_start_wave);
    }
    return 1;
}

bool netConnect(const char *host_addr, uint16_t port) {
    if (!s_initialized && !netInit()) return false;
    /* To the new host after the old one left (netHostLost): the slot, the
     * lobby and the match stay; only the connection is new. */
    const bool rejoin = s_state == NET_STATE_MIGRATING;
    if (rejoin) {
        if (s_host) {
            enet_host_destroy(s_host);
            s_host = NULL;
        }
        s_server_peer = NULL;
    } else {
        netDisconnect();
    }

    {
        ENetAddress local;   /* a test copy's client socket stays on the loopback too */
        enet_address_set_ip(&local, "127.0.0.1");
        local.port = 0;
        s_host = enet_host_create(netTestLoopback() ? &local : NULL, 1, NET_CHAN_MAX, 0, 0, 0);
    }
    if (!s_host) {
        NET_ERR("Failed to create client ENet host!");
        return false;
    }
    netHostSetUp();
    
    ENetAddress address;
    enet_address_set_ip(&address, host_addr ? host_addr : "127.0.0.1");
    address.port = port ? port : GEVR_DEFAULT_PORT;
    if (address.port == GEVR_DEFAULT_PORT)   /* as a host on it (netCreateHost) */
        netGamePortUsed("joining", host_addr ? host_addr : "127.0.0.1", (unsigned)address.port);
    
    s_server_peer = enet_host_connect(s_host, &address, NET_CHAN_MAX, 0);
    if (!s_server_peer) {
        NET_ERR("Failed to initiate connection to %s:%d!", host_addr, address.port);
        enet_host_destroy(s_host);
        s_host = NULL;
        return false;
    }
    enet_peer_timeout(s_server_peer, 32, 3000, 6000); /* a vanished host is noticed in seconds */
    
    s_hello_sent = false;
    if (!rejoin) {
        s_state = NET_STATE_CONNECTING;
        s_local_slot = -1;
        s_local_count = 0;
        for (int k = 0; k < GEVR_MAX_LOCAL_PLAYERS; k++) s_local_slots[k] = -1;
        netResetLobbyState();
    }

    NET_LOG("Connecting to %s:%d...%s", host_addr, address.port, rejoin ? " (rejoining as slot)" : "");
    return true;
}

/* A server's name or address as netConnect takes it (an IP), for a custom
 * dedicated server the player typed (the launcher's Join page). It blocks on
 * DNS, so the launcher calls it off its own thread, after netInit. */
bool netResolveHost(const char *name, char *ip, size_t cap) {
    ENetAddress address;
    if (!name || !name[0] || !ip || !cap) return false;
    if (enet_address_set_hostname(&address, name) != 0) return false;
    return enet_address_get_ip(&address, ip, cap) == 0;
}

void netDisconnect(void) {
    netPhotoResetAll();
    s_couch_coop = false;
    s_practice = false;
    s_horde_solo = false;
    netClearHostHits();s_combat_epoch=0;memset(s_clock_sync,0,sizeof(s_clock_sync));
    netVoiceReset();
    s_waiting_for_match_snapshot = false;
    s_joined_in_progress = false;
    s_stage_ready_sent = false;
    /* between two hosts there may be no socket (a rejoin that could not open one): the session
     * is left all the same, or MIGRATING held on until its deadline */
    if (!s_host && s_state == NET_STATE_OFFLINE) return;
    
    if (s_server_peer) {
        if (s_host) enet_peer_disconnect_now(s_server_peer, 0);
        s_server_peer = NULL;
    }
    
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        ENetPeer *p = s_client_peers[i];
        if (p) {
            if (s_host && !netPeerSeenBefore(i, p)) enet_peer_disconnect_now(p, 0);
            s_client_peers[i] = NULL;
        }
    }
    
    if (s_host) {
        enet_host_flush(s_host);
        enet_host_destroy(s_host);
        s_host = NULL;
    }
    
    s_state = NET_STATE_OFFLINE;
    s_phase = NET_PHASE_WAITING;
    s_round_reset_pending = false;
    s_round_reset_loading = false;
    s_start_after_load = false;
    s_next_round_at_us = 0;
    s_local_slot = 0;
    s_local_count = s_dedicated ? 0 : 1;
    s_local_slots[0] = 0;
    for (int k = 1; k < GEVR_MAX_LOCAL_PLAYERS; k++) s_local_slots[k] = -1;
    s_host_slot = 0;
    s_takeover_pending = false;
    s_rejoining = false;
    s_returning = false;
    s_migrate_deadline_us = 0;
    netResetLobbyState();
    NET_LOG("Disconnected and reset network state.");
}

NetState netGetState(void) {
    return s_state;
}

bool netIsActive(void) {
    return s_state != NET_STATE_OFFLINE;
}

bool netIsHost(void) {
    return s_state == NET_STATE_HOSTING_LOBBY || (s_state == NET_STATE_INGAME && s_local_slot == s_host_slot);
}

void netSetDedicated(int dedicated) { s_dedicated = dedicated != 0; }
bool netIsDedicated(void) { return s_dedicated; }

int netGetLocalSlot(void) {
    return s_local_slot;
}

int netLocalSlotCount(void) {
    if (s_dedicated || s_local_slot < 0) return 0;
    return s_local_count > 0 ? s_local_count : 1;
}

bool netSlotIsLocalHuman(int slot) {
    if (s_dedicated || slot < 0 || slot >= GEVR_MAX_PLAYERS) return false;
    if (slot == s_local_slot) return true;
    for (int i = 1; i < s_local_count && i < GEVR_MAX_LOCAL_PLAYERS; i++) {
        if (s_local_slots[i] == slot) return true;
    }
    return false;
}

int gevrNetSlotIsLocalHuman(int slot) { return netSlotIsLocalHuman(slot) ? 1 : 0; }

int netLocalSeatOfSlot(int slot) {
    if (s_dedicated || slot < 0 || slot >= GEVR_MAX_PLAYERS) return -1;
    if (slot == s_local_slot) return 0;
    for (int i = 1; i < s_local_count && i < GEVR_MAX_LOCAL_PLAYERS; i++) {
        if (s_local_slots[i] == slot) return i;
    }
    return -1;
}

int netSlotOfLocalSeat(int seat) {
    if (s_dedicated || seat < 0 || seat >= GEVR_MAX_LOCAL_PLAYERS) return -1;
    if (seat == 0) return s_local_slot;
    return seat < s_local_count ? s_local_slots[seat] : -1;
}

int netGetSlotOwner(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected) return -1;
    uint8_t o = s_lobby_state.slots[slot].owner_slot;
    return o < GEVR_MAX_PLAYERS ? (int)o : slot;
}

/*
 * A couch match (offline split screen, flat builds) with room for more loads
 * all four players, so a pad's START can drop in mid-match: the seats nobody
 * has taken yet are loaded but empty, as an online match's free slots are
 * (switched off, not ticked, not drawn, not scored). The seated players are
 * slots 0 .. seats-1; a drop-in takes the next. 0: not such a match.
 */
static int s_couch_seats;

/* The players a stage loads with: four for a couch match of two or three
 * (eligible: the caller's flat, offline, not in the headset), else as chosen */
int gevrCouchLoadPlayers(int players, int eligible) {
    s_couch_seats = 0;
    if (!eligible || netIsActive() || players < 2 || players >= 4) return players;
    s_couch_seats = players;
    return 4;
}

int gevrCouchSeats(void) { return netIsActive() ? 0 : s_couch_seats; }

/* The next seat for a drop-in (its slot), or -1: full, or not a couch match */
int gevrCouchSeatAdd(void) {
    if (netIsActive() || s_couch_seats < 2 || s_couch_seats >= 4) return -1;
    return s_couch_seats++;
}

/* A slot's player is in the world: online, occupied (netSlotOccupied); in a
 * couch match, seated; otherwise every loaded player */
int gevrSlotInWorld(int slot) {
    if (netIsActive()) return netSlotOccupied(slot);
    return s_couch_seats == 0 || slot < s_couch_seats;   /* offline, as before: no guard (a -1 too) */
}

/* ... and takes part in the round: online, not spectating (netPlayerInRound) */
int gevrSlotInRound(int slot) {
    if (netIsActive()) return netPlayerInRound(slot);
    return gevrSlotInWorld(slot);
}

/* The views come from the seats (gevrLocalViewCount/Index), not the loaded players */
int gevrViewsBySeat(void) { return netIsActive() || gevrCouchSeats() > 0; }

int gevrLocalViewCount(void) {
    if (!netIsActive()) return s_couch_seats > 0 ? s_couch_seats : getPlayerCount();
    int n = netLocalSlotCount();
    return n > 0 ? n : 1;
}

int gevrLocalViewIndex(int slot) {
    if (!netIsActive()) return s_couch_seats > 0 && slot >= s_couch_seats ? -1 : slot;
    if (s_dedicated) return slot == s_local_slot ? 0 : -1;
    return netLocalSeatOfSlot(slot);
}

void netSetLocalDesiredCount(int count) {
    if (count < 1) count = 1;
    if (count > GEVR_MAX_LOCAL_PLAYERS) count = GEVR_MAX_LOCAL_PLAYERS;
    s_local_desired_count = count;
}

void netSetLocalSeatConfig(int seat, const char *name, uint8_t chr_id, uint8_t input_class, const uint8_t loadout[4]) {
    if (seat < 0 || seat >= GEVR_MAX_LOCAL_PLAYERS) return;
    NetLocalSeatConfig *cfg = &s_local_seat_cfg[seat];
    if (name && name[0]) {
        snprintf(cfg->name, sizeof(cfg->name), "%s", name);
    } else {
        cfg->name[0] = '\0';
    }
    cfg->chr_id = chr_id < netCharacterCount() ? chr_id : 0;
    cfg->input_class = input_class <= NET_INPUT_TOUCH ? input_class : NET_INPUT_PAD;
    if (loadout) memcpy(cfg->loadout, loadout, 4);
    cfg->configured = true;
}

const char *netTakeLocalGuestNotice(void) {
    static char out[sizeof(s_local_guest_notice)];
    if (!s_local_guest_notice[0]) return NULL;
    memcpy(out, s_local_guest_notice, sizeof(out));
    s_local_guest_notice[0] = '\0';
    return out;
}

/*
 * The stage and weapons as the game lists show them (the lobby service's
 * entry, the LAN beacon): one byte each, so a co-op game lists its mission's
 * LEVELID with the top bit set (NET_LOBBY_COOP_STAGE) and its difficulty in
 * the weapons' place. Level ids stay under 0x80.
 */
static const NetMatchConfig *netListedConfig(void) {
    return s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING ? &s_round.config : &s_lobby_state.config;
}

uint8_t netGetLobbyStage(void) {
    const NetMatchConfig *c = netListedConfig();
    if (c->mode == NET_MODE_HORDE) return NET_LOBBY_HORDE_STAGE;
    return c->mode == NET_MODE_COOP ? (uint8_t)(NET_LOBBY_COOP_STAGE | c->stage) : c->stage;
}

uint8_t netGetLobbyWeaponSet(void) {
    const NetMatchConfig *c = netListedConfig();
    /* co-op lists its difficulty here, Horde its map (vr_menus.cpp listedGameLabel) */
    return c->mode == NET_MODE_COOP ? c->difficulty : c->mode == NET_MODE_HORDE ? c->stage : c->weapon_set;
}

/* a deathmatch's scenario for the lists (the "match" command, the LAN beacon's tail); 0xFF co-op
 * and Horde, whose stage byte says their mode */
uint8_t netGetLobbyScenario(void) {
    const NetMatchConfig *c = netListedConfig();
    return c->mode == NET_MODE_DEATHMATCH ? c->scenario : 0xFF;
}

/* gevr_horde.c: the run's first wave, from the latched round's config. */
unsigned netHordeStartWave(void) {
    unsigned wave = s_round.config.horde_start_wave;
    return wave >= 1 && wave <= NET_HORDE_MAX_START_WAVE ? wave : 1;
}

int netGetConnectedPlayerCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (s_lobby_state.slots[i].connected) count++;
    }
    return count;
}

/*
 * Bots: player slots the host runs with AI input (gevr_bot.c). In the
 * roster, the scores and the start gates they are players; joins, the LAN
 * beacon and the host election count the humans.
 */
bool netSlotIsBot(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].connected && s_lobby_state.slots[slot].is_bot;
}

/* This headset decides the slot's life and sends its events: its own local
 * human slots, and on the host the bots. During a host change no one owns bots. */
bool netSlotOwned(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS &&
           (slot == s_local_slot || netSlotIsLocalHuman(slot) || (netIsHost() && netSlotIsBot(slot)));
}
int gevrNetOwnsSlot(int slot) { return netSlotOwned(slot); }

/* The owned player ticking now, whose events go out; -1 for a copy */
static int netActingSlot(void) {
    int slot = get_cur_playernum();
    return netSlotOwned(slot) ? slot : -1;
}

/* The slots the start and stop gates count: humans and bots, not someone who joined
 * to watch (NET_SPECTATOR_PERMANENT) unless their READY asks to play the next round
 * (netAdmitWatchers). A late joiner watching until the next round counts
 * (netGetPlayingCount leaves them out). A host alone with someone watching is
 * alone, and stays in the warmup rather than counting down and reloading everyone
 * (owner, 2026-12-02, spectating on Quest). A dedicated server's own seat still counts
 * as before: server_host.c starts a lone human's round with netHostStartRoundNow, which
 * would restart the warmup instead for a count of one. */
int netGetContenderCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected &&
            (s_lobby_state.slots[i].spectator != NET_SPECTATOR_PERMANENT || s_lobby_state.slots[i].ready)) count++;
    return count;
}

/* Those of them a round can start with: not a guest gone quiet, whose place is kept (netAwayTick) */
static int netPresentContenders(void) {
    int count = netGetContenderCount();
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_slot_away[i] && s_lobby_state.slots[i].connected &&
            (s_lobby_state.slots[i].spectator != NET_SPECTATOR_PERMANENT || s_lobby_state.slots[i].ready)) count--;
    return count;
}

int netGetHumanPlayerCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot && !netDedicatedSeat(i)) count++;
    return count;
}

/* A bot leaves: its kills are kept as a departure's (netForgetPlayerScore); a
 * face it wore goes with it, its photo too (a joiner taking the place never wears it) */
static void netReleaseBotSlot(int slot) {
    netForgetPlayerScore(slot);
    s_remote_active[slot] = false;
    memset(&s_lobby_state.slots[slot], 0, sizeof(NetLobbySlot));
    s_lobby_state.slots[slot].team = NET_TEAM_NONE;
    s_lobby_state.slots[slot].ping_ms = NET_PING_UNKNOWN;
    s_bot_face_on[slot] = 0;
    s_bot_number[slot] = 0;
    netPhotoSlotLeft(slot);
}

/*
 * Bots' names (owner, 2026-12-05: names of our own in the spirit of GE32's), one
 * each, none twice in a match; a bot in a saved face has the face's name. A
 * session starts the list somewhere new.
 */
static const char *const s_bot_names[] = {
    "Major Mayhem", "Agent Biscuit", "Captain Crumpet", "Sergeant Sprocket", "Doctor Dynamo",
    "Baron Von Boom", "Lady Lockpick", "Professor Plunger", "Corporal Kettle", "Admiral Anchovy",
    "Count Cufflink", "Madame Mortar", "Private Pickle", "Lieutenant Lint", "Duke Dynamite",
    "Commander Crouton", "Sister Shrapnel", "General Gumdrop", "Inspector Inkwell", "Brigadier Bunsen",
    "Captain Kumquat", "Agent Paperclip", "Mister Marmalade", "Countess Caviar", "Sheriff Sardine",
    "Mechanic Mabel", "Nurse Nitro", "Chef Saboteur", "Viscount Velcro", "Deacon Detonator",
};
#define NET_BOT_NAMES ((int)(sizeof(s_bot_names) / sizeof(s_bot_names[0])))

static void netBotName(int slot, char *out, size_t size) {
    if (s_bot_names_from < 0) s_bot_names_from = (int)((sysGetMicroseconds() / 1000) % NET_BOT_NAMES);
    for (int k = 0; k < NET_BOT_NAMES; k++) {
        const char *name = s_bot_names[(s_bot_names_from + k) % NET_BOT_NAMES];
        bool used = false;
        for (int i = 0; i < GEVR_MAX_PLAYERS && !used; i++)
            used = i != slot && s_lobby_state.slots[i].connected && !strcmp(s_lobby_state.slots[i].name, name);
        if (!used) { snprintf(out, size, "%s", name); return; }
    }
    snprintf(out, size, "Bot %d", slot + 1);
}

/* a bot's character when the host chose none: one of the eight leads no one
 * plays, else the first character no one plays */
static int netBotFreeCharacter(int slot) {
    bool taken[64] = { false };
    int chr = -1;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (i != slot && s_lobby_state.slots[i].connected && s_lobby_state.slots[i].chr_id < 64)
            taken[s_lobby_state.slots[i].chr_id] = true;
    for (int n = 0; chr < 0 && netBotCharacter(n) >= 0; n++)
        if (!taken[netBotCharacter(n)]) chr = netBotCharacter(n);
    for (int k = 0; chr < 0 && k < netCharacterCount() && k < 64; k++)
        if (!taken[k]) chr = k;
    return chr < 0 || chr >= netCharacterCount() ? 0 : chr;
}

/*
 * A bot in a saved face (owner, 2026-12-05: fight a face you uploaded; GE32's bot
 * Look, "My face"): the host dresses a bot as one of the face library's faces
 * (gevr_photo.h gevrFace*): its character, outfit and head in the lobby slot as a
 * player's look, its name the face's, and its photo (the face's cut, packed as a
 * player's) as the bot slot's, which netSyncLocalPhotos sends to every peer as any
 * slot's, a late joiner too. Nothing new on the wire; only faces a bot wears travel.
 * Whether the place's bot wears one: a character the host picked for it (#397)
 * wins, then a face picked for it (netHostSetBotFace), then Bots' face (VrMpBotFace,
 * netHostSetBotsFace). A server has no library (s_dedicated): none there.
 */
#ifndef GEVR_FACES
#define GEVR_FACES 10   /* the face library's size (gevr_photo.h) */
#endif
extern s32 gevrFaceUsed(s32 face);
extern const char *gevrFaceName(s32 face);
extern s32 gevrFaceLook(s32 face, s32 *chr, s32 *outfit, s32 *head);
extern s32 gevrFaceHands(s32 face);
extern s32 gevrFacePath(s32 face, char *out, s32 size);

static NetPhoto *netPhotoOf(int slot);   /* s_photo[slot], below with the players' photos */
static void netPhotoApply(int slot);

static int netBotFaceValid(int face) {
    return !s_dedicated && face >= 0 && face < GEVR_FACES && gevrFaceUsed(face);
}

/* bot number n's own look (the editor's, VrMpBotLook): -1 none, else a face
 * (*chr -1) or a character (*chr) */
static int netBotOwnLook(int number, int *chr) {
    extern int VrMpBotLook[7];
    *chr = -1;
    if (number < 1 || number > 7) return -1;
    const int look = VrMpBotLook[number - 1];
    if (look >= 100 && look - 100 < netCharacterCount()) { *chr = look - 100; return -1; }
    return look >= 1 && look <= GEVR_FACES && netBotFaceValid(look - 1) ? look - 1 : -1;
}

static int netBotFaceWanted(int slot) {
    extern int VrMpBotFace;
    int chr;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || s_bot_chr_pick[slot]) return -1;
    if (s_bot_face_pick[slot]) return netBotFaceValid(s_bot_face_pick[slot] - 1) ? s_bot_face_pick[slot] - 1 : -1;
    const int own = netBotOwnLook(s_bot_number[slot], &chr);
    if (own >= 0) return own;
    if (chr >= 0) return -1;   /* the bot's own character */
    return netBotFaceValid(VrMpBotFace - 1) ? VrMpBotFace - 1 : -1;
}

/* the bot in slot dressed as the face: the slot's look and name, and the face's
 * photo as the slot's (set here for drawing, sent by netSyncLocalPhotos). Whether
 * the slot changed. */
static bool netBotWearFace(int slot, int face) {
    NetLobbySlot *s = &s_lobby_state.slots[slot];
    s32 chr = 0, outfit = 0, head = 0;
    char name[GEVR_MAX_NAME_LEN];
    char path[512];
    u8 *packed = NULL;
    s32 packed_size = 0;
    u8 halves = 0;
    if (!netBotFaceValid(face) || !gevrFaceLook(face, &chr, &outfit, &head)) return false;
    if (chr < 0 || chr >= netCharacterCount()) chr = 0;
    if (outfit < 0 || outfit > NET_LOOK_MAX) outfit = 0;
    if (head < 0 || head > NET_LOOK_MAX) head = 0;
    {
        const char *fname = gevrFaceName(face);
        snprintf(name, sizeof(name), "%s", fname && fname[0] ? fname : "Face");
    }
    s_bot_face_on[slot] = (uint8_t)(face + 1);
    if (gevrFacePath(face, path, (s32)sizeof(path)) && gevrPhotoPackFile(path, &packed, &packed_size, &halves) &&
        netPhotoTake(netPhotoOf(slot), packed, (uint32_t)packed_size, halves) == 1) {
        NET_LOG("photo: bot %d wears face %d's photo, %d bytes", slot, face, (int)packed_size);
        netPhotoApply(slot);
    } else if (!packed && netPhotoTake(netPhotoOf(slot), NULL, 0, 0) == 1) {
        netPhotoApply(slot);   /* a face with no photo: its look alone */
    }
    free(packed);
    const int hands = gevrFaceHands(face) >= 0 && gevrFaceHands(face) <= NET_HANDS_MAX ? gevrFaceHands(face) : 0;
    if (s->chr_id == chr && s->outfit == outfit && s->head == head && s->hands == hands && !strcmp(s->name, name)) return false;
    s->chr_id = (uint8_t)chr;
    s->outfit = (uint8_t)outfit;
    s->head = (uint8_t)head;
    s->hands = (uint8_t)hands;
    snprintf(s->name, sizeof(s->name), "%s", name);
    return true;
}

/* the bot in slot back in a character of its own: no look, no photo */
static void netBotTakeOffFace(int slot) {
    NetLobbySlot *s = &s_lobby_state.slots[slot];
    s_bot_face_on[slot] = 0;
    s->outfit = s->head = s->hands = 0;
    s->chr_id = (uint8_t)netBotFreeCharacter(slot);
    netBotName(slot, s->name, sizeof(s->name));
    if (netPhotoTake(netPhotoOf(slot), NULL, 0, 0) == 1) netPhotoApply(slot);
}

/* A bot takes an empty slot: the body the loaded stage already has for the
 * slot (a warmup refill), the host's pick for the place, or one of the eight
 * leads no one plays; then a saved face, when the place has one (netBotFaceWanted) */
static void netAddBot(int slot, bool in_level) {
    NetLobbySlot *s = &s_lobby_state.slots[slot];
    int number = 1, own = -1;
    for (bool taken = true; taken && number <= 7; ) {
        taken = false;
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
            if (i != slot && s_bot_number[i] == number && netSlotIsBot(i)) { taken = true; number++; break; }
    }
    int chr = in_level ? s_round.character[slot] : -1;
    if (chr < 0 && s_bot_chr_pick[slot] && s_bot_chr_pick[slot] - 1 < netCharacterCount()) chr = s_bot_chr_pick[slot] - 1;
    if (chr < 0 && !s_bot_face_pick[slot]) netBotOwnLook(number <= 7 ? number : 0, &own);
    if (chr < 0 && own >= 0) chr = own;
    if (chr < 0) chr = netBotFreeCharacter(slot);
    if (chr < 0 || chr >= netCharacterCount()) chr = 0;
    memset(s, 0, sizeof(*s));
    s->connected = s->ready = s->is_bot = 1;
    s->loaded = in_level;
    s->chr_id = (uint8_t)chr;
    s->team = NET_TEAM_NONE;
    s->owner_slot = 0xFF;
    s->ping_ms = NET_PING_UNKNOWN;
    memcpy(s->loadout, s_lobby_state.config.custom_set, 4);
    s_bot_number[slot] = (uint8_t)(number <= 7 ? number : 0);
    netBotName(slot, s->name, sizeof(s->name));
    s_client_peers[slot] = NULL;
    s_remote_active[slot] = false;
    s_slot_grace_us[slot] = 0;
    s_slot_away[slot] = false;
    s_slot_heard_us[slot] = 0;
    s_slot_app_version[slot][0] = '\0';
    s_slot_friend_code[slot][0] = '\0';
    s_slot_reload[slot] = NET_RELOAD_UNKNOWN;
    s_bot_face_on[slot] = 0;
    {
        const int face = netBotFaceWanted(slot);
        if (face >= 0) {
            netBotWearFace(slot, face);
            NET_LOG("bot %d: in face %d, as %s", slot, face, s->name);
        }
    }
    NET_LOG("bot %d: bot %d, %s, %s, %s", slot, s_bot_number[slot], s->name, netCharacterName(s->chr_id),
            netBotPersonalityName(netBotPersonality(slot)));
}

/*
 * The host: a bot's character (#397: the Select Character screen on a bot), and
 * its name with it. The place keeps the pick for its next bots (netAddBot). A
 * body in the stage takes it as a player's change does (bondview2.c
 * gevrNetBodyFollowsCharacter); the lobby state carries it, so nothing new on
 * the wire. A face the bot wore comes off, its photo with it.
 */
static void netBroadcastLobbyState(void);
int netHostSetBotCharacter(int slot, int chr_id) {
    if (!netIsHost() || !netSlotIsBot(slot) || chr_id < 0 || chr_id >= netCharacterCount()) return 0;
    NetLobbySlot *s = &s_lobby_state.slots[slot];
    const bool faced = s_bot_face_on[slot] != 0 || s->outfit || s->head;
    s_bot_chr_pick[slot] = (uint8_t)(chr_id + 1);
    s_bot_face_pick[slot] = 0;
    s_bot_face_on[slot] = 0;
    if (faced && netPhotoTake(netPhotoOf(slot), NULL, 0, 0) == 1) netPhotoApply(slot);
    if (s_bot_number[slot]) {
        extern int VrMpBotLook[7];
        VrMpBotLook[s_bot_number[slot] - 1] = 100 + chr_id;   /* the editor's Bot N shows it */
    }
    if (s->chr_id == chr_id && !faced) return 1;
    s->chr_id = (uint8_t)chr_id;
    s->outfit = s->head = s->hands = 0;
    if (faced) netBotName(slot, s->name, sizeof(s->name));
    NET_LOG("bot %d: the host chose %s", slot, netCharacterName(chr_id));
    netBroadcastLobbyState();
    return 1;
}

/* The host: a bot in a saved face (netBotWearFace); the place keeps it for its next
 * bots. 0: not the host, not a bot, no such face. */
int netHostSetBotFace(int slot, int face) {
    if (!netIsHost() || !netSlotIsBot(slot) || !netBotFaceValid(face)) return 0;
    s_bot_chr_pick[slot] = 0;
    s_bot_face_pick[slot] = (uint8_t)(face + 1);
    if (s_bot_number[slot]) {
        extern int VrMpBotLook[7];
        VrMpBotLook[s_bot_number[slot] - 1] = 1 + face;   /* the editor's Bot N shows it */
    }
    if (netBotWearFace(slot, face)) {
        NET_LOG("bot %d: the host chose face %d, as %s", slot, face, s_lobby_state.slots[slot].name);
        netBroadcastLobbyState();
    }
    return 1;
}

/* The saved face the host put on the bot in slot, or -1 (none, or not the host:
 * a joiner sees the slot's photo as any player's) */
int netBotFaceOf(int slot) {
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_bot_face_on[slot] || !netSlotIsBot(slot)) return -1;
    return s_bot_face_on[slot] - 1;
}

/* Bots' face (GE32's All looks): every bot in one saved face (face), or each in a
 * character of its own (-1). Saved by the caller (VrMpBotFace); the places' own
 * face picks give way to it, and a face for all takes the places' character picks
 * too. Outside a hosted match only the setting changes (the Practice page). */
int netHostSetBotsFace(int face) {
    extern int VrMpBotFace, VrMpBotLook[7];
    if (face < -1 || face >= GEVR_FACES) return 0;
    VrMpBotFace = face + 1;
    memset(VrMpBotLook, 0, sizeof(int) * 7);   /* All looks: every bot's own gives way */
    memset(s_bot_face_pick, 0, sizeof(s_bot_face_pick));
    if (face >= 0) memset(s_bot_chr_pick, 0, sizeof(s_bot_chr_pick));
    if (!netIsHost() || s_dedicated || (s_state != NET_STATE_HOSTING_LOBBY && s_state != NET_STATE_INGAME)) return 1;
    bool changed = false;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        if (!netSlotIsBot(slot)) continue;
        if (face >= 0 && netBotFaceWanted(slot) == face) changed |= netBotWearFace(slot, face);
        else if (face < 0 && s_bot_face_on[slot]) {
            netBotTakeOffFace(slot);
            changed = true;
        }
    }
    NET_LOG("bots: %s", face >= 0 ? "in a saved face" : "in their own characters");
    if (changed) netBroadcastLobbyState();
    return 1;
}

/* Bot Looks' choices (the Practice page, the Bots sheet): their own characters, then
 * each saved face. How many are saved (a server: none); the choice's name; a step
 * (whether it changed: the caller saves it). */
int netBotFacesSaved(void) {
    int n = 0;
    for (int f = 0; f < GEVR_FACES; f++) n += netBotFaceValid(f) ? 1 : 0;
    return n;
}
const char *netBotsFaceName(void) {
    extern int VrMpBotFace;
    return netBotFaceValid(VrMpBotFace - 1) ? gevrFaceName(VrMpBotFace - 1) : "Their own";
}
int netBotsFaceStep(int dir) {
    extern int VrMpBotFace;
    const int was = netBotFaceValid(VrMpBotFace - 1) ? VrMpBotFace - 1 : -1;
    int at = was;
    for (int k = 0; k <= GEVR_FACES; k++) {
        at += dir < 0 ? -1 : 1;
        if (at >= GEVR_FACES) at = -1;
        if (at < -1) at = GEVR_FACES - 1;
        if (at < 0 || netBotFaceValid(at)) break;
    }
    return at != was && netHostSetBotsFace(at);
}

/*
 * Personalities (GE32's EDIT BOT; gevr_bot.c plays them): the host's choice
 * per bot (VrMpBotPers, by the bot's number) or for all (VrMpBotPersonality).
 * Only the host runs bots, so only the host needs them: nothing on the wire.
 * After a host migration the new host's bots play its own settings.
 */
static const char *const s_bot_personality_names[NET_PERS_COUNT] = {
    "Normal", "Camper", "Sniper", "Rusher", "Vengeful",
};
const char *netBotPersonalityName(int personality) {
    return personality >= 0 && personality < NET_PERS_COUNT ? s_bot_personality_names[personality] : "Normal";
}
int netBotPersonality(int slot) {
    extern int VrMpBotPersonality, VrMpBotPers[7];
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS || !netSlotIsBot(slot)) return NET_PERS_NORMAL;
    const int n = s_bot_number[slot];
    const int p = n >= 1 && n <= 7 && VrMpBotPers[n - 1] ? VrMpBotPers[n - 1] - 1 : VrMpBotPersonality;
    return p >= 0 && p < NET_PERS_COUNT ? p : NET_PERS_NORMAL;
}
const char *netBotsPersonalityName(void) {
    extern int VrMpBotPersonality;
    return netBotPersonalityName(VrMpBotPersonality);
}
/* All personalities: every bot's own gives way (a step, or one chosen on its list) */
int netBotsPersonalitySet(int personality) {
    extern int VrMpBotPersonality, VrMpBotPers[7];
    if (personality < 0 || personality >= NET_PERS_COUNT) return 0;
    VrMpBotPersonality = personality;
    memset(VrMpBotPers, 0, sizeof(int) * 7);
    NET_LOG("bots: all %s", netBotPersonalityName(VrMpBotPersonality));
    return 1;
}
int netBotsPersonalityStep(int dir) {
    extern int VrMpBotPersonality;
    return netBotsPersonalitySet((VrMpBotPersonality + (dir < 0 ? NET_PERS_COUNT - 1 : 1)) % NET_PERS_COUNT);
}
/* bots 0..count-1 not all as All personalities / All looks: some have their own */
int netBotsPersonalityMixed(int count) {
    extern int VrMpBotPers[7];
    for (int n = 0; n < count && n < 7; n++)
        if (VrMpBotPers[n]) return 1;
    return 0;
}
int netBotsLookMixed(int count) {
    extern int VrMpBotLook[7];
    for (int n = 0; n < count && n < 7; n++)
        if (VrMpBotLook[n]) return 1;
    return 0;
}
/* a saved face a bot may wear (a server has none) */
int netBotFaceUsable(int face) { return netBotFaceValid(face); }

/* The editor's rows: the bots a hosted match has, else the count the match
 * would play (practice: the Practice page's, else the host's config) */
/* The bots a config seats: Fill takes every seat but the host's (who else joins is not known
 * yet), a fixed count as many as there is room for, Off none */
static int netBotSeatsOf(const NetMatchConfig *c) {
    const int room = netConfigMaxPlayers(c) - 1;
    const int n = c->bot_mode == NET_BOT_FILL ? room : c->bot_mode == NET_BOT_FIXED ? c->bot_count : 0;
    return n > room ? room : n;
}
static NetMatchConfig netHostOptionsConfig(void);
/* The bot editor's rows (gevr_online.c's BOTS): the match's bots once they are in; before that
 * the bots the match it opens from would seat: Practice's, the hosted lobby's, or Host Options'
 * (the saved choices; the lobby's own config is not set up before hosting, #431) */
int netBotEditorCount(int practice) {
    int n = 0;
    const bool hosting = netIsHost() && (s_state == NET_STATE_HOSTING_LOBBY || s_state == NET_STATE_INGAME);
    if (hosting)
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) n += netSlotIsBot(i) ? 1 : 0;
    if (n == 0) {
        if (practice) n = netPracticeValue(CFG_BOT_COUNT);
        else if (hosting) n = netBotSeatsOf(&s_lobby_state.config);
        else {
            const NetMatchConfig c = netHostOptionsConfig();
            n = netBotSeatsOf(&c);
        }
    }
    return n < 1 ? 1 : n > 7 ? 7 : n;
}
static int netBotSlotOfNumber(int number) {
    if (!netIsHost() || (s_state != NET_STATE_HOSTING_LOBBY && s_state != NET_STATE_INGAME)) return -1;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (netSlotIsBot(i) && s_bot_number[i] == number) return i;
    return -1;
}
const char *netBotLookName(int n) {
    extern int VrMpBotFace;
    int chr;
    if (n < 0 || n > 6) return "";
    const int face = netBotOwnLook(n + 1, &chr);
    if (face >= 0) return gevrFaceName(face);
    if (chr >= 0) return netCharacterName(chr);
    return netBotFaceValid(VrMpBotFace - 1) ? gevrFaceName(VrMpBotFace - 1) : "Any";   /* as All looks */
}
const char *netBotPersonalityOf(int n) {
    extern int VrMpBotPersonality, VrMpBotPers[7];
    if (n < 0 || n > 6) return "";
    return netBotPersonalityName(VrMpBotPers[n] ? VrMpBotPers[n] - 1 : VrMpBotPersonality);
}
/* Bot n's look (VrMpBotLook's: 0 as All looks, 100 + a character, 1 + a saved face),
 * stepped through in that order or chosen on the Look page */
int netBotLook(int n) {
    extern int VrMpBotLook[7];
    return n >= 0 && n <= 6 ? VrMpBotLook[n] : 0;
}
int netBotLookStep(int n, int dir) {
    extern int VrMpBotLook[7];
    if (n < 0 || n > 6) return 0;
    const int chars = netCharacterCount() < 64 ? netCharacterCount() : 64;
    int at = VrMpBotLook[n];
    for (int k = 0; k <= chars + GEVR_FACES + 1; k++) {
        /* the order: 0, 100.., 1.. */
        if (dir >= 0) at = at == 0 ? 100 : at >= 100 ? (at + 1 < 100 + chars ? at + 1 : 1) : (at + 1 <= GEVR_FACES ? at + 1 : 0);
        else at = at == 0 ? GEVR_FACES : at >= 100 ? (at > 100 ? at - 1 : 0) : (at > 1 ? at - 1 : 100 + chars - 1);
        if (at == 0 || at >= 100 || netBotFaceValid(at - 1)) break;
    }
    return netBotLookSet(n, at);
}
int netBotLookSet(int n, int at) {
    extern int VrMpBotLook[7], VrMpBotFace;
    const int chars = netCharacterCount() < 64 ? netCharacterCount() : 64;
    if (n < 0 || n > 6) return 0;
    if (at != 0 && !(at >= 100 && at < 100 + chars) && !(at >= 1 && at <= GEVR_FACES && netBotFaceValid(at - 1))) return 0;
    VrMpBotLook[n] = at;
    const int slot = netBotSlotOfNumber(n + 1);
    if (slot >= 0) {
        if (at >= 100) netHostSetBotCharacter(slot, at - 100);
        else if (at >= 1) netHostSetBotFace(slot, at - 1);
        else {
            /* back to All looks: Bots' face, else a character of its own */
            s_bot_chr_pick[slot] = s_bot_face_pick[slot] = 0;
            if (netBotFaceValid(VrMpBotFace - 1)) { if (netBotWearFace(slot, VrMpBotFace - 1)) netBroadcastLobbyState(); }
            else if (s_bot_face_on[slot]) { netBotTakeOffFace(slot); netBroadcastLobbyState(); }
        }
    }
    NET_LOG("bots: bot %d's look %s", n + 1, netBotLookName(n));
    return 1;
}
/* Bot n's personality: As All personalities, then each */
int netBotPersonalityStep(int n, int dir) {
    extern int VrMpBotPers[7];
    if (n < 0 || n > 6) return 0;
    VrMpBotPers[n] = (VrMpBotPers[n] + (dir < 0 ? NET_PERS_COUNT : 1)) % (NET_PERS_COUNT + 1);
    NET_LOG("bots: bot %d %s", n + 1, VrMpBotPers[n] ? netBotPersonalityName(VrMpBotPers[n] - 1) : "as all");
    return 1;
}

/*
 * The host's bots follow the config: Fill takes every place no human holds,
 * Fixed keeps bot_count of them, inside the match's player count, and in a
 * team scenario they fill the sides the humans leave open. A round in
 * progress keeps its players (a joiner still takes a bot's place,
 * netBotToReplace); next_round is the latch for the round about to load.
 * Returns whether the roster changed; the caller broadcasts it.
 */
static bool netUpdateBots(bool next_round) {
    if (!netIsHost() || s_state == NET_STATE_MIGRATING) return false;
    if (!next_round && s_state == NET_STATE_INGAME && s_phase == NET_PHASE_IN_PROGRESS) return false;
    const NetMatchConfig *c = &s_lobby_state.config;
    const bool in_level = !next_round && s_state == NET_STATE_INGAME && !s_round_reset_loading;
    int slots = netConfigSlots(c);
    if (in_level && slots > s_max_players) slots = s_max_players;   /* the loaded stage has these players */
    if (slots > GEVR_MAX_PLAYERS) slots = GEVR_MAX_PLAYERS;
    int room = netConfigMaxPlayers(c) - netGetHumanPlayerCount(), target = 0;
    if (c->mode == NET_MODE_DEATHMATCH && c->bot_mode != NET_BOT_OFF)
        target = c->bot_mode == NET_BOT_FILL || c->bot_count > room ? room : c->bot_count;
    if (target < 0) target = 0;
    bool changed = false;
    int bots = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!netSlotIsBot(i)) continue;
        if (i >= slots) { netReleaseBotSlot(i); changed = true; }
        else bots++;
    }
    for (int i = GEVR_MAX_PLAYERS - 1; i >= 0 && bots > target; i--)
        if (netSlotIsBot(i)) { netReleaseBotSlot(i); bots--; changed = true; }
    for (int i = 0; i < slots && bots < target; i++) {
        if (i == s_host_slot || s_lobby_state.slots[i].connected) continue;
        netAddBot(i, in_level);
        bots++;
        changed = true;
    }
    /* The sides: humans first, a bot keeps its side while it has room, the rest balance */
    const bool teams = c->mode == NET_MODE_DEATHMATCH && netScenarioHasTeams(c->scenario);
    int room_on[2] = { 0, 0 };
    if (teams) {
        room_on[0] = netTeamCapacity(c->scenario, c->max_players, 0);
        room_on[1] = netTeamCapacity(c->scenario, c->max_players, 1);
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
            if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot && !netSlotIsPermanentSpectator(i) && s_lobby_state.slots[i].team < 2)
                room_on[s_lobby_state.slots[i].team]--;
    }
    bool placed[GEVR_MAX_PLAYERS] = { false };
    for (int i = 0; teams && i < GEVR_MAX_PLAYERS; i++) {
        uint8_t t = s_lobby_state.slots[i].team;
        if (netSlotIsBot(i) && t < 2 && room_on[t] > 0) { room_on[t]--; placed[i] = true; }
    }
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!netSlotIsBot(i)) continue;
        s_lobby_state.slots[i].ready = 1;   /* a bot consents to everything */
        if (placed[i]) continue;
        uint8_t t = NET_TEAM_NONE;
        if (teams && (room_on[0] > 0 || room_on[1] > 0)) t = room_on[0] >= room_on[1] ? 0 : 1;
        if (t < 2) room_on[t]--;
        if (s_lobby_state.slots[i].team != t) { s_lobby_state.slots[i].team = t; changed = true; }
    }
    if (changed) NET_LOG("bots: %d of %d (%s, %s)", bots, target, netBotModeName(c->bot_mode), netBotDifficultyName(c->bot_difficulty));
    return changed;
}

/* A bot's points, as the scoreboard counts them: kills, less suicides */
static int netBotPoints(int slot) {
    int points = g_playerPlayerData[slot].gevr_score_bank;
    for (int j = 0; j < GEVR_MAX_PLAYERS; j++)
        points += j == slot ? -g_playerPlayerData[slot].kill_counts[j] : g_playerPlayerData[slot].kill_counts[j];
    return points;
}

/* A human who plays on a side: connected, not a bot, not a watcher (nor a dedicated server's seat),
 * nor a guest gone quiet (netAwayTick): the round starts without them, and a side of nobody else is empty */
static bool netSideHuman(int i) {
    return s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot && !netSlotIsPermanentSpectator(i) && !s_slot_away[i];
}
/* The humans on a side of the next round's teams (the lobby's), but one slot (-1: all) */
static int netTeamHumansBut(int team, int except) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (i != except && netSideHuman(i) && s_lobby_state.slots[i].team == team) count++;
    return count;
}
static int netTeamHumans(int team) { return netTeamHumansBut(team, -1); }
/* Whether a slot may take a side for the next round (net_rules.h netTeamPickAllowed): NET_SIDE_OK,
 * _FULL or _UNEVEN; no side (the game places them) is always allowed. The menus show the same. */
int netSlotSideChoice(int slot, int team) {
    const NetMatchConfig *c = &s_lobby_state.config;
    if (team > 1 || slot < 0 || slot >= GEVR_MAX_PLAYERS || !netScenarioHasTeams(c->scenario) ||
        s_lobby_state.slots[slot].team == team) return NET_SIDE_OK;
    int unplaced = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (i != slot && netSideHuman(i) && s_lobby_state.slots[i].team > 1) unplaced++;
    return netTeamPickAllowed(c->scenario, c->max_players, team, netTeamHumansBut(team, slot), netTeamHumansBut(1 - team, slot),
                              unplaced);
}

/* The bot a joiner replaces when every place is taken: in a team match one
 * from the side with the most room left for humans (a side the host or a
 * player already filled keeps its people; owner, 2026-11-24: four split-screen
 * players on 2v2 put three on one side), then the side with more bots; then
 * the lowest score (the later slot on a tie) */
static int netBotToReplace(void) {
    const bool ingame = s_state == NET_STATE_INGAME;
    const NetMatchConfig *c = ingame ? &s_round.config : &s_lobby_state.config;
    int bots_on[2] = { 0, 0 }, side = -1, best = -1, best_points = 0;
    for (int i = 0; i < s_max_players; i++) {
        int t = ingame ? s_round.team[i] : s_lobby_state.slots[i].team;
        if (netSlotIsBot(i) && t < 2) bots_on[t]++;
    }
    if (netScenarioHasTeams(c->scenario) && bots_on[0] + bots_on[1] > 0) {
        const int room0 = netTeamCapacity(c->scenario, c->max_players, 0) - netTeamHumans(0);
        const int room1 = netTeamCapacity(c->scenario, c->max_players, 1) - netTeamHumans(1);
        if (!bots_on[0] || !bots_on[1]) side = bots_on[1] ? 1 : 0;
        else side = room1 != room0 ? (room1 > room0 ? 1 : 0) : bots_on[1] > bots_on[0] ? 1 : 0;
    }
    for (int i = 0; i < s_max_players; i++) {
        int t = ingame ? s_round.team[i] : s_lobby_state.slots[i].team;
        if (!netSlotIsBot(i) || i == s_host_slot || (side >= 0 && t != side)) continue;
        int points = netBotPoints(i);
        if (best < 0 || points <= best_points) { best = i; best_points = points; }
    }
    return best;
}

/* Menus need the connection roster, including loading players and spectators.
 * netSlotOccupied remains the separate list of characters in the world. */
int netLobbySlotConnected(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].connected;
}

/* The fewest players the host can pick now: every connected slot must stay
 * inside the count (netLobbySetConfig refuses less), at least two. */
int netLobbyMinPlayers(void) {
    int min = 2;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot && i + 1 > min) min = i + 1;
    return min;
}

/* The players who may be in the match: the loaded round's count in a match,
 * the host's current choice in the lobby (LAN beacon, internet lobby, roster). */
int netGetMaxPlayers(void) {
    /* the pre-match lobby is a round on the title stage, but its count is the
     * host's current choice: the next match's, as its admission must be */
    const bool ingame = (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) && !netInMatchLobby();
    return netConfigMaxPlayers(ingame ? &s_round.config : &s_lobby_state.config);
}

NetPhase netGetPhase(void) {
    return s_phase;
}

/*
 * The window's and the browser tab's title online (GE32: "GE32 lobby - 2/8 -
 * <mode> - <map> - starting in 10 s"): who is in of how many, the mode, the
 * map, and where the match is. "" offline. flat_window.cpp and web_host.c.
 */
void netLobbyTitleText(char *out, int size) {
    if (!out || size <= 0) return;
    out[0] = '\0';
    if (!netIsActive()) return;
    const bool ingame = (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) && !netInMatchLobby();
    const NetMatchConfig *c = ingame ? &s_round.config : &s_lobby_state.config;
    const char *mode = c->mode == NET_MODE_COOP ? "Co-op" : c->mode == NET_MODE_HORDE ? "Horde"
                     : netScenarioName(c->scenario);
    const char *map = c->mode == NET_MODE_COOP ? netCoopStageName(c->stage)
                    : c->mode == NET_MODE_HORDE ? netHordeStageName(c->stage)
                    : netStageName(netStageIndexOf(c->stage));
    const char *where;
    char clock[32];
    const int left = netCountdownSecondsLeft();
    if (left > 0) { snprintf(clock, sizeof(clock), "starting in %d s", left); where = clock; }
    else if (s_state != NET_STATE_INGAME && s_state != NET_STATE_MIGRATING) where = "joining";
    else if (netInMatchLobby()) where = "lobby";
    else if (s_phase == NET_PHASE_WARMUP) where = "warmup";
    else if (s_phase == NET_PHASE_WAITING) where = "waiting for players";
    else where = netLocalIsSpectator() ? "watching" : "";   /* in play: GE32 says no more */
    int players = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !netDedicatedSeat(i)) players++;
    snprintf(out, (size_t)size, "GoldenEye VR %s - %d/%d - %s - %s%s%s", s_practice ? "practice" : "lobby",
             players, netConfigMaxPlayers(c), mode && mode[0] ? mode : "?", map && map[0] ? map : "?", where[0] ? " - " : "", where);
}

int netPlayerInRound(int slot) {
    return slot >= 0 && slot < s_max_players && s_lobby_state.slots[slot].connected && !netSlotIsSpectator(slot);
}

bool netSlotOccupied(int slot) {
    return slot >= 0 && slot < s_max_players &&
           (slot == s_local_slot || (s_lobby_state.slots[slot].connected &&
            (s_state != NET_STATE_INGAME ||
             (s_lobby_state.slots[slot].loaded && !s_lobby_state.slots[slot].spectator))));
}

/* The stage a round reset loads: the config's, the party's menus being the title stage (co-op, #94) */
int netRoundLoadStage(void) {
    if (s_round.config.mode == NET_MODE_COOP && s_round.config.stage == NET_COOP_FRONT_STAGE) return LEVELID_TITLE;
    if (s_round.lobby) return LEVELID_TITLE;   /* the pre-match lobby */
    if (s_round.config.mode == NET_MODE_DEATHMATCH || s_round.config.mode == NET_MODE_HORDE)
        return (int)netStageLevelId(s_round.config.stage);
    return s_round.config.stage;
}

/* a Horde round in the player's scanned home is loading or loaded (gevr_house_level.c) */
int netRoundHouse(void) {
    return (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) && !s_round.lobby &&
        s_round.config.mode == NET_MODE_HORDE && netStageIsHouse(s_round.config.stage);
}

/* only a match loading or loaded: a lobby keeps the last round's config (PR #224) */
int netRoundFullMap(void) {
    return (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) &&
        s_round.config.mode == NET_MODE_DEATHMATCH && netStageIsFull(s_round.config.stage);
}

static bool netRoundMatchesLoadedMap(int engineStage) {
    return s_loaded_map == s_round.config.stage && netRoundLoadStage() == engineStage;
}

/* The host says what it does before it stands still for it. A START of the round's own clock
 * (netRoundTick, after the poll's sends) waited in the queue through the host's load: the
 * others loaded only after it, or, past NET_HOST_GONE_MS, had lost a host that was loading. And
 * until they have it, half a second at most: what is lost on the way is sent again by this
 * thread alone, which has the level to load from here on. */
#define NET_TELL_LOAD_US 500000ull
static void netTellBeforeLoad(void) {
    enet_host_flush(s_host);
#ifndef __EMSCRIPTEN__   /* a browser reads nothing while this waits */
    for (const uint64_t from = sysGetMicroseconds(); sysGetMicroseconds() - from < NET_TELL_LOAD_US;) {
        bool waits = false;
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            const ENetPeer *peer = s_client_peers[i];
            if (peer && !s_slot_away[i] && peer->state == ENET_PEER_STATE_CONNECTED &&
                !enet_list_empty(&peer->sentReliableCommands)) waits = true;
        }
        if (!waits || enet_host_service(s_host, NULL, 5) < 0) break;
    }
#endif
}

bool netTakeRoundReset(void) {
    bool pending = s_round_reset_pending;
    s_round_reset_pending = false;
    /* The stage is about to reload and the players' structs with it: world
     * events wait for the new stage's first tick (netPlayersWereTicked). */
    if (pending) netPlayersTickedReset();
    if (pending && netIsHost() && s_host) netTellBeforeLoad();
    return pending;
}

static void netBroadcastRoundPhase(NetPhase phase) {
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_ROUND_PHASE);
    netbufWriteU8(&buf, 0);
    netbufWriteU8(&buf, (uint8_t)phase);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    netTransitionRoundPhase(phase);
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
}

const NetMsgLobbyState *netGetLobbyState(void) {
    return &s_lobby_state;
}

const char *netGetSlotName(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected) return NULL;
    return s_lobby_state.slots[slot].name;
}

static void netBroadcastPacket(const void *data, size_t size, uint8_t channel, uint32_t flags, ENetPeer *except) {
    if (!s_host) return;
    
    if (netIsHost()) {
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            ENetPeer *peer = s_client_peers[i];
            if (peer && peer != except && !netPeerSeenBefore(i, peer)) {
                ENetPacket *packet = enet_packet_create(data, size, flags);
                enet_peer_send(peer, channel, packet);
            }
        }
    } else if (s_server_peer && s_server_peer != except) {
        ENetPacket *packet = enet_packet_create(data, size, flags);
        enet_peer_send(s_server_peer, channel, packet);
    }
}

void netSetLocalAppVersion(const char *version) {
    if (!version) return;
    strncpy(s_local_app_version, version, sizeof(s_local_app_version) - 1);
    s_local_app_version[sizeof(s_local_app_version) - 1] = '\0';
}

const char *netGetLocalAppVersion(void) { return s_local_app_version; }

const char *netGetSlotAppVersion(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected) return NULL;
    return s_slot_app_version[slot];
}

/* The content check (net_protocol.h NET_CONTENT_*): this machine's parts. */
extern char VrCampaignMod[GEVR_MOD_ID_MAX + 1];

static uint64_t netContentPart(uint32_t part, const gevrModInfo *pack) {
    if (pack && part >= NET_CONTENT_MOD && part < NET_CONTENT_MOD + NET_CONTENT_MOD_WORDS) {
        uint64_t word = 0;
        for (unsigned i = 0; i < 8; ++i)
            word |= (uint64_t)pack->content[8 * (part - NET_CONTENT_MOD) + i] << (8 * i);
        return word;
    }
    extern u64 gevrRomContentHash(void);   /* gevr_romload.c */
    if (part == NET_CONTENT_CAMPAIGN) return (uint64_t)gevrRomPlayCampaign() + 1u;
    return part == NET_CONTENT_ROM ? gevrRomContentHash() : 0;
}

/* gevr_romlayout.h GEVR_CAMPAIGN_*, as the launcher names them */
static const char *netCampaignName(int campaign) {
    static const char *const names[] = { "GoldenEye", "Goldfinger 64", "Tomorrow Never Dies 64", "Mirror Mode",
                                         "Mario Characters" };
    typedef char namesForEveryCampaign[sizeof(names) / sizeof(names[0]) == GEVR_CAMPAIGN_COUNT ? 1 : -1];
    (void)sizeof(namesForEveryCampaign);
    return campaign >= 0 && campaign < GEVR_CAMPAIGN_COUNT ? names[campaign] : "another campaign";
}

static const char *netContentPartName(uint32_t part) {
    static char rom[48];
    if (part == NET_CONTENT_CAMPAIGN) return "campaign";
    if (part == NET_CONTENT_MOD) return "ROM pack (select the same pack and version)";
    if (part != NET_CONTENT_ROM) return "game content";
    snprintf(rom, sizeof(rom), "%s ROM", netCampaignName(gevrRomPlayCampaign()));
    return rom;
}

/* A selected pack that cannot be loaded must never advertise a built-in game. */
static unsigned netContentCount(const gevrModInfo *pack) {
    if (!pack) return VrCampaignMod[0] ? 0 : 2;
    if (pack->m.kind != GEVR_MOD_ROM || !pack->m.coop || strcmp(pack->m.id, VrCampaignMod)) return 0;
    return 2 + NET_CONTENT_MOD_WORDS;
}

static void netContentWrite(struct netbuf *buf) {
    const gevrModInfo *pack = gevrModPlay();
    const unsigned count = netContentCount(pack);
    netbufWriteU8(buf, (uint8_t)count);
    for (unsigned part = 1; part <= count; ++part) {
        const uint64_t v = netContentPart(part, pack);
        netbufWriteU8(buf, (uint8_t)part);
        netbufWriteU32(buf, (uint32_t)v);
        netbufWriteU32(buf, (uint32_t)(v >> 32));
    }
}

/* How this player plays (net_protocol.h NET_INPUT_*), for "VR players only". */
static uint8_t netLocalInputClass(void) {
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)
    extern int VrPlayMode;   /* 0 flat screen, 1 stereo VR */
    return VrPlayMode == 1 ? NET_INPUT_VR : NET_INPUT_PAD;
#elif defined(GEVR_MOBILE) || defined(GEVR_IOS)
    extern int flatTouchSeenAny(void);   /* port/flat/window/flat_touch.cpp */
    return flatTouchSeenAny() ? NET_INPUT_TOUCH : NET_INPUT_PAD;
#elif defined(GEVR_PC)
    return NET_INPUT_MOUSE;
#else
    return NET_INPUT_UNKNOWN;
#endif
}

/* The same for the lobby service (vr_menus.cpp): a flat player's list leaves
 * out "VR players only" games, and the Worker refuses its join to one. */
int gevrNetLocalInputClass(void) { return netLocalInputClass(); }

static bool netInputIsFlat(uint8_t c) { return c == NET_INPUT_MOUSE || c == NET_INPUT_PAD || c == NET_INPUT_TOUCH; }

/* The people here who play flat, for the lobby service's list and the LAN
 * beacon (a VR player may hide such games): this host when it plays flat, and
 * each guest by its HELLO and any NET_MSG_INPUT_CLASS since. A guest from an
 * older build says nothing and is not counted. After a host change the guests
 * join the new host with a HELLO again, so it counts them too. */
int netGetFlatPlayerCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!s_lobby_state.slots[i].connected || s_lobby_state.slots[i].is_bot || netSlotIsPermanentSpectator(i)) continue;
        if (netInputIsFlat(i == s_local_slot ? netLocalInputClass() : s_client_input[i])) count++;
    }
    return count;
}

static uint8_t netLocalPlatform(void) {
#if defined(GEVR_HEADLESS)
    return NET_PLATFORM_SERVER;
#elif defined(GEVR_VISIONOS)
    return NET_PLATFORM_VISIONOS;
#elif defined(GEVR_TVOS)
    return NET_PLATFORM_TVOS;
#elif defined(GEVR_IOS)
    return NET_PLATFORM_IOS;
#elif defined(GEVR_MOBILE)
    return NET_PLATFORM_ANDROID;
#elif defined(GEVR_WEB)
    return NET_PLATFORM_WEB;
#elif defined(GEVR_PC)
    return NET_PLATFORM_PC;
#elif defined(GEVR_FRAME)
    return NET_PLATFORM_FRAME;
#elif defined(ANDROID)
    return NET_PLATFORM_QUEST;
#else
    return NET_PLATFORM_UNKNOWN;
#endif
}

static const char *netInputClassName(uint8_t c) {
    return c == NET_INPUT_VR ? "VR" : c == NET_INPUT_MOUSE ? "keyboard and mouse" : c == NET_INPUT_PAD ? "gamepad"
         : c == NET_INPUT_TOUCH ? "touch" : "unknown";
}

/* Validate the entire block before assigning any seats, including on migration.
 * A zero digest word is data. Only the built-in ROM hash may be unknown. */
static uint32_t netContentDiffers(struct netbuf *buf) {
    const gevrModInfo *pack = gevrModPlay();
    const unsigned count = netContentCount(pack);
    if (!count || netbufReadLeft(buf) < 1 || netbufReadU8(buf) != count || netbufReadLeft(buf) < 9 * count)
        return NET_CONTENT_MOD;
    uint32_t differs = 0;
    for (unsigned part = 1; part <= count; ++part) {
        if (netbufReadU8(buf) != part) return NET_CONTENT_MOD;
        uint64_t theirs = netbufReadU32(buf);
        theirs |= (uint64_t)netbufReadU32(buf) << 32;
        const uint64_t ours = netContentPart(part, pack);
        if (part >= NET_CONTENT_MOD) {
            if (theirs != ours) return NET_CONTENT_MOD;
        } else if ((!differs || part == NET_CONTENT_CAMPAIGN) && theirs != ours && (pack || part != NET_CONTENT_ROM || (theirs && ours))) {
            differs = part;
        }
    }
    return buf->error ? NET_CONTENT_MOD : differs;
}

/* A join this host refused for its content: the launcher shows why. */
static char s_join_refusal[128];

static bool netClientContentRefused(ENetPeer *peer, uint32_t reason) {
    if (!peer || netIsHost() || peer != s_server_peer) return false;
    if (reason == NET_DISCONNECT_VR_ONLY) {
        snprintf(s_join_refusal, sizeof(s_join_refusal), "Cannot join: this game is for VR players only.");
    } else if (reason == NET_DISCONNECT_HAND_RELOAD) {
        snprintf(s_join_refusal, sizeof(s_join_refusal),
                 "Cannot join: this game is for hand reload. Turn on Hand reload (Controls > Gestures) in VR.");
    } else if (reason == NET_DISCONNECT_NO_ROOM) {
        snprintf(s_join_refusal, sizeof(s_join_refusal),
                 "Cannot join: not enough open slots for all local players.");
    } else if (reason == NET_DISCONNECT_NO_SPECTATORS) {
        snprintf(s_join_refusal, sizeof(s_join_refusal),
                 "Cannot spectate: the host has disabled spectators for this game.");
    } else if ((reason & 0xFFFFFF00u) == NET_DISCONNECT_CAMPAIGN) {
        snprintf(s_join_refusal, sizeof(s_join_refusal), "Cannot join: this party plays %s. Choose it beside START.",
                 netCampaignName((int)(reason & 0xFFu)));
    } else if ((reason & 0xFFFFFF00u) == NET_DISCONNECT_CONTENT) {
        snprintf(s_join_refusal, sizeof(s_join_refusal),
                 "Cannot join: this game's %s is not the same as yours.", netContentPartName(reason & 0xFFu));
    } else if ((reason & 0xFFFFFF00u) == NET_DISCONNECT_VERSION) {
        snprintf(s_join_refusal, sizeof(s_join_refusal), (reason & 0xFFu) > (GEVR_NET_VERSION & 0xFFu)
                 ? "Cannot join: the host has a newer version of GoldenEye VR. Update this game to join."
                 : "Cannot join: the host has an older version of GoldenEye VR. The host needs to update.");
    } else if (reason == 0 && s_state == NET_STATE_CONNECTING && s_hello_sent) {
        /* turned away after its HELLO, before the welcome, with no reason: a host
         * from before NET_DISCONNECT_VERSION on another version, or a full game
         * (an unreachable host never gets the HELLO) */
        snprintf(s_join_refusal, sizeof(s_join_refusal),
                 "Cannot join: the host turned the connection away. The game may be full, or the host has another version of GoldenEye VR.");
    } else {
        return false;
    }
    NET_ERR("%s", s_join_refusal);
    s_server_peer = NULL;
    s_state = NET_STATE_OFFLINE;
    netVoiceReset();
    return true;
}

/* A guest given a round on a map its campaign's cartridge has no setup for
 * (netStagePlayable): out of the session with the reason, never a crash in the
 * stage's load. The content check gives a guest the host's cartridge, whose
 * lists never offer such a map; this is the backstop. */
static bool netClientRoundUnplayable(const NetRoundSettings *round) {
    const NetMatchConfig *c = &round->config;
    if (round->lobby || c->mode == NET_MODE_COOP || netStagePlayable(c->stage, c->mode)) return false;
    snprintf(s_join_refusal, sizeof(s_join_refusal), "Cannot play %s: this game's campaign has no setup for it.",
             netStageName(netStageIndexOf((uint8_t)netStageLevelId(c->stage))));
    NET_ERR("%s", s_join_refusal);
    netDisconnect();
    return true;
}

/* The guest's side of NET_DISCONNECT_HACK_DATA: out of the session, and the game's tick
 * (vr_menus.cpp gevrHackStopTick) takes it from there. */
static bool netClientHackDataDisconnected(ENetPeer *peer, uint32_t reason) {
    if (!peer || netIsHost() || peer != s_server_peer || reason != NET_DISCONNECT_HACK_DATA) return false;
    NET_LOG("The host ended the session: its community ROM hack ran into data this game can't play");
    gevrModHackStopRemote();
    s_server_peer = NULL;
    s_state = NET_STATE_OFFLINE;
    netVoiceReset();
    return true;
}

void netHostEndForHackData(void) {
    if (!s_host || !netIsHost()) return;
    int told = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        ENetPeer *p = s_client_peers[i];
        if (p && !netPeerSeenBefore(i, p) && p->state == ENET_PEER_STATE_CONNECTED) {
            enet_peer_disconnect(p, NET_DISCONNECT_HACK_DATA);
            told++;
        }
    }
    NET_LOG("Ending the session for the community ROM hack's data: %d guest%s told", told, told == 1 ? "" : "s");
    /* a graceful disconnect is acknowledged: serve the host until each has it, or half a second */
    const uint64_t until = sysGetMicroseconds() + 500000;
    ENetEvent event;
    while (told > 0 && sysGetMicroseconds() < until) {
        const int got = enet_host_service(s_host, &event, 20);
        if (got < 0) break;
        if (got == 0) continue;
        if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        else if (event.type == ENET_EVENT_TYPE_DISCONNECT || event.type == ENET_EVENT_TYPE_DISCONNECT_TIMEOUT) told--;
    }
    enet_host_flush(s_host);
}

const char *netTakeJoinRefusal(void) {
    static char taken[sizeof(s_join_refusal)];
    if (!s_join_refusal[0]) return NULL;
    memcpy(taken, s_join_refusal, sizeof(taken));
    s_join_refusal[0] = '\0';
    return taken;
}

static void netSendLocalAppVersion(ENetPeer *target_peer) {
    if (!s_local_app_version[0]) return;
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_APP_VERSION);
    netbufWriteU8(&buf, (uint8_t)s_local_slot);
    netbufWriteStr(&buf, s_local_app_version);
    ENetPacket *packet = enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE);
    if (target_peer) {
        enet_peer_send(target_peer, NET_CHAN_RELIABLE, packet);
    } else {
        netBroadcastPacket(buf.data, buf.wp, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    }
}

/* Helper to broadcast a netbuf */
static void netBroadcastBuf(struct netbuf *buf, uint8_t channel, uint32_t flags, ENetPeer *except) {
    if (!buf || buf->error || buf->wp == 0) return;
    netBroadcastPacket(buf->data, buf->wp, channel, flags, except);
}

static void netSendClientCaps(void) {
    u8 raw[9];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);
    netbufWriteU32(&buf,GEVR_NET_MAGIC);netbufWriteU16(&buf,GEVR_NET_VERSION);
    netbufWriteU8(&buf,NET_MSG_CLIENT_CAPS);netbufWriteU8(&buf,(uint8_t)s_local_slot);
    netbufWriteU8(&buf,NET_CLIENT_CAP_KICK|NET_CLIENT_CAP_NO_RADAR);
    netBroadcastBuf(&buf,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
}

/*
 * What this player plays with, sent again when it changes after the HELLO:
 * a headset switched to its flat screen (input.c's stick hold) or back, a
 * phone's first touch. The host's flat count (the lobby list) follows it;
 * "VR players only" is checked at the join only.
 */
static uint8_t s_sent_input = NET_INPUT_UNKNOWN;   /* as the HELLO or the last NET_MSG_INPUT_CLASS said */
static void netSendInputClass(uint8_t c) {
    u8 raw[9];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);
    netbufWriteU32(&buf,GEVR_NET_MAGIC);netbufWriteU16(&buf,GEVR_NET_VERSION);
    netbufWriteU8(&buf,NET_MSG_INPUT_CLASS);netbufWriteU8(&buf,(uint8_t)s_local_slot);
    netbufWriteU8(&buf,c);
    netBroadcastBuf(&buf,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
    s_sent_input=c;
}
static void netClientInputTick(void) {
    if (netIsHost() || !s_server_peer || (s_state != NET_STATE_CLIENT_LOBBY && s_state != NET_STATE_INGAME)) return;
    if (s_local_slot < 0 || s_local_slot >= GEVR_MAX_PLAYERS) return;
    const uint8_t c = netLocalInputClass();
    if (c != s_sent_input) netSendInputClass(c);
}
/*
 * Everyone's class, for the roster ("Plays"): the host sends the table when it
 * changes or someone joins, and a client keeps it in s_client_input (so a new
 * host after a migration starts from it, until each guest's HELLO).
 */
static uint8_t netSlotInputNow(int i) {
    if (!s_lobby_state.slots[i].connected || s_lobby_state.slots[i].is_bot || netDedicatedSeat(i)) return NET_INPUT_UNKNOWN;
    return i == s_local_slot ? netLocalInputClass() : s_client_input[i];
}
/* Each slot's platform, for the roster ("Device"): from the guest's HELLO, sent
 * by the host beside the input table; a platform never changes mid-session. */
static uint8_t netSlotPlatformNow(int i) {
    if (!s_lobby_state.slots[i].connected || s_lobby_state.slots[i].is_bot || netDedicatedSeat(i)) return NET_PLATFORM_UNKNOWN;
    return i == s_local_slot ? netLocalPlatform() : s_client_platform[i];
}
static void netReceivePlatforms(ENetPeer *peer, struct netbuf *buf, size_t size) {
    if (netIsHost() || !peer || peer != s_server_peer || size < 9) return;
    const int n = netbufReadU8(buf);
    if (buf->error || n < 1 || n > GEVR_MAX_PLAYERS || size != (size_t)(9 + n)) return;
    for (int i = 0; i < n; i++) {
        const uint8_t p = netbufReadU8(buf);
        s_client_platform[i] = p <= NET_PLATFORM_MAX ? p : NET_PLATFORM_UNKNOWN;
    }
}
static void netHostInputTableTick(void) {
    if (!netIsHost() || (s_state != NET_STATE_HOSTING_LOBBY && s_state != NET_STATE_INGAME)) return;
    uint8_t table[GEVR_MAX_PLAYERS];
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) table[i] = netSlotInputNow(i);
    uint8_t platforms[GEVR_MAX_PLAYERS];
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) platforms[i] = netSlotPlatformNow(i);
    if (s_input_table_resend || memcmp(platforms, s_platform_table_sent, sizeof(platforms))) {
        u8 praw[9 + GEVR_MAX_PLAYERS];struct netbuf pbuf={.data=praw,.size=sizeof(praw)};
        netbufStartWrite(&pbuf);
        netbufWriteU32(&pbuf,GEVR_NET_MAGIC);netbufWriteU16(&pbuf,GEVR_NET_VERSION);
        netbufWriteU8(&pbuf,NET_MSG_PLATFORMS);netbufWriteU8(&pbuf,(uint8_t)s_local_slot);
        netbufWriteU8(&pbuf,GEVR_MAX_PLAYERS);
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netbufWriteU8(&pbuf,platforms[i]);
        netBroadcastBuf(&pbuf,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
        memcpy(s_platform_table_sent, platforms, sizeof(platforms));
    }
    if (!s_input_table_resend && !memcmp(table, s_input_table_sent, sizeof(table))) return;
    u8 raw[9 + GEVR_MAX_PLAYERS];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);
    netbufWriteU32(&buf,GEVR_NET_MAGIC);netbufWriteU16(&buf,GEVR_NET_VERSION);
    netbufWriteU8(&buf,NET_MSG_INPUT_CLASSES);netbufWriteU8(&buf,(uint8_t)s_local_slot);
    netbufWriteU8(&buf,GEVR_MAX_PLAYERS);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netbufWriteU8(&buf,table[i]);
    netBroadcastBuf(&buf,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
    memcpy(s_input_table_sent, table, sizeof(table));
    s_input_table_resend = false;
}
static void netReceiveInputClasses(ENetPeer *peer, struct netbuf *buf, size_t size) {
    if (netIsHost() || !peer || peer != s_server_peer || size < 9) return;
    const int n = netbufReadU8(buf);
    if (buf->error || n < 1 || n > GEVR_MAX_PLAYERS || size != (size_t)(9 + n)) return;
    for (int i = 0; i < n; i++) {
        const uint8_t c = netbufReadU8(buf);
        s_client_input[i] = c <= NET_INPUT_TOUCH ? c : NET_INPUT_UNKNOWN;
    }
}
/* A slot's NET_PLATFORM_*: this player's own, or as the host says. */
int netGetSlotPlatform(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_lobby_state.slots[slot].is_bot)
        return NET_PLATFORM_UNKNOWN;
    if (slot == s_local_slot) return netLocalPlatform();
    return s_client_platform[slot];
}

/* What a slot runs on, as one word for the lobby service (lobbies.goldeneyevr.com)
 * and the roster: the platform, "-flat" where a headset plays on its flat
 * screen; from the input class alone when an older build sent no platform.
 * "" for a bot, a server seat or nothing known. */
static const char *netDeviceKey(int platform, int input) {
    const bool vr = input == NET_INPUT_VR, flat = input != NET_INPUT_UNKNOWN && !vr;
    switch (platform) {
    case NET_PLATFORM_QUEST: return flat ? "quest-flat" : "quest";
    case NET_PLATFORM_FRAME: return flat ? "frame-flat" : "frame";
    case NET_PLATFORM_PC: return vr ? "pcvr" : "pc";
    case NET_PLATFORM_ANDROID: return "android";
    case NET_PLATFORM_IOS: return "ios";
    case NET_PLATFORM_TVOS: return "tvos";
    case NET_PLATFORM_VISIONOS: return "visionos";
    case NET_PLATFORM_WEB: return "web";
    case NET_PLATFORM_SERVER: return "";
    default: break;
    }
    return vr ? "vr" : flat ? "flat" : "";
}
const char *netGetSlotDeviceKey(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_lobby_state.slots[slot].is_bot)
        return "";
    return netDeviceKey(netGetSlotPlatform(slot), netGetSlotInputClass(slot));
}
/* This player's, in or out of a game (the friends service's presence). */
const char *netGetLocalDeviceKey(void) { return netDeviceKey(netLocalPlatform(), netLocalInputClass()); }

/* The roster's "Device" for a key above. */
const char *netGetSlotDeviceName(int slot) {
    static const char *const names[][2] = {
        {"quest", "Quest"}, {"quest-flat", "Quest (flat)"}, {"frame", "Steam Frame"}, {"frame-flat", "Steam Frame (flat)"},
        {"pcvr", "PC VR"}, {"pc", "PC"}, {"android", "Android"}, {"ios", "iPhone / iPad"}, {"tvos", "Apple TV"},
        {"visionos", "Vision Pro"}, {"web", "Web Browser"}, {"vr", "VR"}, {"flat", "Flat"},
    };
    const char *key = netGetSlotDeviceKey(slot);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!strcmp(key, names[i][0])) return names[i][1];
    return "";
}

/* A slot's build as the lobby service counts it: "0.5.20" from "v0.5.20 (5a3b786)",
 * "" if it said none or something else. */
static void netBuildOf(const char *v, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = '\0';
    if (!v) return;
    if (*v == 'v') v++;
    size_t n = 0;
    while (v[n] && v[n] != ' ' && n + 1 < size) {
        const char c = v[n];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '.' || c == '-')) { out[0] = '\0'; return; }
        out[n] = c;
        n++;
    }
    out[n] = '\0';
    if (n == 0 || out[0] < '0' || out[0] > '9') out[0] = '\0';
}
void netGetSlotBuild(int slot, char *out, size_t size) {
    netBuildOf(slot >= 0 && slot < GEVR_MAX_PLAYERS ? netGetSlotAppVersion(slot) : NULL, out, size);
}
void netGetLocalBuild(char *out, size_t size) { netBuildOf(s_local_app_version, out, size); }

/* A friend code as the friends service gives one: capitals and digits, at most 12, or "" */
static bool netFriendCodeValid(const char *c) {
    if (!c) return false;
    for (size_t n = 0; c[n]; n++)
        if (n >= 12 || !((c[n] >= 'A' && c[n] <= 'Z') || (c[n] >= '0' && c[n] <= '9'))) return false;
    return true;
}
static void netSendFriendCode(ENetPeer *target, int slot, const char *code) {
    u8 raw[48];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_FRIEND_CODE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteStr(&buf, code ? code : "");
    if (buf.error) return;
    if (target) enet_peer_send(target, NET_CHAN_RELIABLE, enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE));
    else netBroadcastPacket(buf.data, buf.wp, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}
/* Called every friends tick: a change goes to the lobby at once (a host's to everyone) */
void netSetLocalFriendCode(const char *code) {
    char next[sizeof(s_local_friend_code)] = "";
    if (netFriendCodeValid(code)) snprintf(next, sizeof(next), "%s", code);
    if (!strcmp(next, s_local_friend_code)) return;
    memcpy(s_local_friend_code, next, sizeof(next));
    if (s_local_slot < 0 || s_local_slot >= GEVR_MAX_PLAYERS) return;
    memcpy(s_slot_friend_code[s_local_slot], next, sizeof(next));
    if (netIsHost()) netSendFriendCode(NULL, s_local_slot, next);
    else if (s_server_peer && (s_state == NET_STATE_CLIENT_LOBBY || s_state == NET_STATE_INGAME))
        netSendFriendCode(s_server_peer, s_local_slot, next);
}
const char *netGetSlotFriendCode(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_lobby_state.slots[slot].is_bot)
        return "";
    return slot == s_local_slot ? s_local_friend_code : s_slot_friend_code[slot];
}

static void netSendReloadMode(ENetPeer *target, int slot, uint8_t mode) {
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_RELOAD_MODE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, mode);
    if (buf.error) return;
    if (target) enet_peer_send(target, NET_CHAN_RELIABLE, enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE));
    else netBroadcastPacket(buf.data, buf.wp, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}
/* Called every friends tick: a change goes to the lobby at once (a host's to everyone) */
void netSetLocalReloadMode(int mode) {
    const uint8_t next = mode == NET_RELOAD_HAND || mode == NET_RELOAD_BUTTON ? (uint8_t)mode : NET_RELOAD_UNKNOWN;
    if (next == s_local_reload) return;
    s_local_reload = next;
    if (s_local_slot < 0 || s_local_slot >= GEVR_MAX_PLAYERS) return;
    s_slot_reload[s_local_slot] = next;
    if (netIsHost()) netSendReloadMode(NULL, s_local_slot, next);
    else if (s_server_peer && (s_state == NET_STATE_CLIENT_LOBBY || s_state == NET_STATE_INGAME))
        netSendReloadMode(s_server_peer, s_local_slot, next);
}
int netGetLocalReloadMode(void) { return s_local_reload; }
int netGetSlotReloadMode(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_lobby_state.slots[slot].is_bot
        || netDedicatedSeat(slot))
        return NET_RELOAD_UNKNOWN;
    return slot == s_local_slot ? s_local_reload : s_slot_reload[slot];
}
int netGetButtonReloadCount(void) {
    int n = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) n += netGetSlotReloadMode(i) == NET_RELOAD_BUTTON;
    return n;
}

/* What a slot plays with (NET_INPUT_*): this player's own, or as the host says. */
int netGetSlotInputClass(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_lobby_state.slots[slot].is_bot)
        return NET_INPUT_UNKNOWN;
    if (slot == s_local_slot) return netLocalInputClass();
    return s_client_input[slot];
}

static void netReceiveInputClass(ENetPeer *peer, int slot, struct netbuf *buf, size_t size) {
    if (!netIsHost() || !peer || size!=9 || !netLobbySlotConnected(slot) ||
        !netPeerOwnsSlot(peer, slot)) return;
    const uint8_t c=netbufReadU8(buf);
    if (buf->error || netbufReadLeft(buf)) return;
    if (c > NET_INPUT_TOUCH && c != NET_INPUT_UNKNOWN) return;
    if (c != s_client_input[slot]) NET_LOG("Slot %d now plays with %s", slot, netInputClassName(c));
    s_client_input[slot]=c;
}

static void netReceiveClientCaps(ENetPeer *peer, int slot, struct netbuf *buf, size_t size) {
    if (!netIsHost() || !peer || size!=9 || !netLobbySlotConnected(slot) ||
        !netPeerOwnsSlot(peer, slot)) return;
    unsigned caps=netbufReadU8(buf);
    if (buf->error || netbufReadLeft(buf)) return;
    uint32_t mask = netPeerSlotMask(peer);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if ((mask & (1u << i)) && s_client_peers[i] == peer) {
            s_client_can_be_kicked[i]=(caps & NET_CLIENT_CAP_KICK)!=0;
            s_client_caps[i]=(uint8_t)caps;
            s_client_caps_known[i]=true;
        }
    }
}

/*
 * No radar (protocol 19). Protocol 19 already turns v0.4.11 and older away;
 * this is the rule's own guarantee: while it is pending or live, the host
 * removes a guest that has said it does not know it, which would reject the
 * config and sit in a lobby it cannot read.
 */
static int netHostRemoveOldForNoRadar(void) {
    int removed = 0;
    if (!netIsHost() || (s_state != NET_STATE_INGAME && s_state != NET_STATE_HOSTING_LOBBY)) return 0;
    if (!((s_lobby_state.config.fun_flags | s_round.config.fun_flags) & NET_FUN_NO_RADAR)) return 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (i == s_local_slot || !s_client_caps_known[i] || (s_client_caps[i] & NET_CLIENT_CAP_NO_RADAR)) continue;
        if (!netHostKickPlayer(i)) continue;
        NET_LOG("Slot %d runs an app without No radar: removed while the rule is on", i);
        removed++;
    }
    if (removed && s_state == NET_STATE_INGAME) {
        extern void hudmsgTopShow(char *mess);
        hudmsgTopShow("NO RADAR: AN OLDER APP WAS REMOVED");
    }
    return removed;
}

/* One slot of the lobby state, as netBroadcastLobbyState writes it and the
 * NET_MSG_LOBBY_STATE handler reads it (false: a value no build sends) */
static void netWriteLobbySlot(struct netbuf *buf, const NetLobbySlot *slot) {
    netbufWriteU8(buf, slot->connected);
    netbufWriteU8(buf, slot->ready);
    netbufWriteU8(buf, slot->loaded);
    netbufWriteU8(buf, slot->chr_id);
    netbufWriteU8(buf, slot->spectator);
    netbufWriteU8(buf, slot->team);
    netbufWriteU8(buf, slot->eliminated);
    netbufWriteU8(buf, slot->is_bot);
    netbufWriteU8(buf, slot->owner_slot);
    netbufWriteU8(buf, slot->handicap);
    netbufWriteU8(buf, slot->watch_next);
    netbufWriteU16(buf, slot->ping_ms);
    for (int k = 0; k < 4; k++) netbufWriteU8(buf, slot->loadout[k]);
    netbufWriteU8(buf, slot->outfit);
    netbufWriteU8(buf, slot->head);
    netbufWriteU8(buf, slot->hands);
    netbufWriteStr(buf, slot->name);
}
static bool netReadLobbySlot(struct netbuf *buf, NetLobbySlot *slot) {
    bool valid = true;
    slot->connected = netbufReadU8(buf);
    slot->ready = netbufReadU8(buf);
    slot->loaded = netbufReadU8(buf);
    slot->chr_id = netbufReadU8(buf);
    slot->spectator = netbufReadU8(buf);
    slot->team = netbufReadU8(buf);
    slot->eliminated = netbufReadU8(buf);
    slot->is_bot = netbufReadU8(buf);
    slot->owner_slot = netbufReadU8(buf);
    slot->handicap = netbufReadU8(buf);
    slot->watch_next = netbufReadU8(buf);
    slot->ping_ms = netbufReadU16(buf);
    if (!netHandicapValid(slot->handicap, netHealthCount()) || slot->watch_next > 1) valid = false;
    if (slot->connected > 1 || slot->ready > 1 || slot->loaded > 1 || slot->spectator > NET_SPECTATOR_PERMANENT || slot->eliminated > 1 || slot->is_bot > 1 || slot->team > NET_TEAM_NONE || slot->chr_id >= netCharacterCount() || (slot->owner_slot >= GEVR_MAX_PLAYERS && slot->owner_slot != 0xFF)) valid = false;
    for (int k = 0; k < 4; k++) {
        slot->loadout[k] = netbufReadU8(buf);
        if (slot->loadout[k] && netItemIndexOf(slot->loadout[k]) < 0) valid = false;
    }
    slot->outfit = netbufReadU8(buf);
    slot->head = netbufReadU8(buf);
    slot->hands = netbufReadU8(buf);
    if (slot->outfit > NET_LOOK_MAX || slot->head > NET_LOOK_MAX || slot->hands > NET_HANDS_MAX) valid = false;
    char *name = netbufReadStr(buf);
    if (name) netCleanName(slot->name, name, (const char *)buf->data + buf->rp);
    return valid;
}

static uint64_t s_lobby_received_us, s_last_latency_us;

/* Who is in each slot, as a number (netSlotOccupant): the next one is another's, a player's who
 * came into a free slot or a bot's in a player's place. A page about a player keeps it
 * (gevr_lobby.inc.h, gevr_online.c): Bots on Fill put one in the place of a guest who left while
 * Kick was asked, and the answer kicked the bot. Noted as the host tells of its slots and as a
 * guest hears it, so that nobody comes and goes unseen; a name, a face or a new connection to a
 * place that was kept is the same player still. */
static struct { unsigned number; uint8_t is; } s_occupant[GEVR_MAX_PLAYERS];   /* is: 1 a player, 2 a bot */
static void netNoteOccupants(void) {
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        const uint8_t is = !s_lobby_state.slots[i].connected ? 0 : s_lobby_state.slots[i].is_bot ? 2 : 1;
        if (is && is != s_occupant[i].is && !++s_occupant[i].number) s_occupant[i].number = 1;
        s_occupant[i].is = is;
    }
}

static void netBroadcastLobbyState(void) {
    netNoteOccupants();
    u8 raw[640];   /* 538 bytes at eight players with full names */
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_STATE);
    netbufWriteU8(&buf, 0);
    netbufWriteMatchConfig(&buf, &s_lobby_state.config);
    netWriteRoundSettings(&buf);
    netbufWriteU8(&buf, s_lobby_open);
    netbufWriteU8(&buf, s_start_after_load);
    netbufWriteU8(&buf, s_lobby_state.countdown_secs);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netWriteLobbySlot(&buf, &s_lobby_state.slots[i]);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

static void netTakeSpecialItem(int slot, int item);

static void netSendMatchSnapshot(ENetPeer *peer) {
    u8 raw[1024];   /* 92 + 50N + 4N^2 bytes: 748 at eight players */
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_MATCH_SNAPSHOT);
    netbufWriteU8(&buf, 0);
    netbufWriteU8(&buf, s_match_ended || g_gameOverFlag != 0);
    netbufWriteU32(&buf, (u32)D_80048394);
    netWriteRoundSettings(&buf);
    netbufWriteMatchConfig(&buf, &s_lobby_state.config);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        netbufWriteU8(&buf, s_lobby_state.slots[i].team);
        netbufWriteU8(&buf, s_lobby_state.slots[i].eliminated);
        netbufWriteU16(&buf, s_lobby_state.slots[i].ping_ms);
        netbufWriteU8(&buf, (uint8_t)g_playerPlayerData[i].order_out_in_yolt);
    }
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        netbufWriteU32(&buf, (u32)g_playerPlayerData[i].gevr_score_bank);
        for (int j = 0; j < GEVR_MAX_PLAYERS; j++)
            netbufWriteU32(&buf, (u32)g_playerPlayerData[i].kill_counts[j]);
    }
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        struct player *pl = g_playerPointers[i];
        netbufWriteU8(&buf, pl && netSlotOccupied(i) ? 1 : 0);
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.x : 0);
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.y : 0);
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.z : 0);
        netbufWriteF32(&buf, pl ? pl->vv_theta : 0);
        netbufWriteF32(&buf, pl ? pl->vv_verta : 0);
        netbufWriteF32(&buf, pl ? pl->bondhealth : 0);
        netbufWriteF32(&buf, pl ? pl->bondarmour : 0);
        uint8_t special = 0;
        if (pl && netPlayerInRound(i)) {
            int previous = get_cur_playernum();
            set_cur_player(i);
            if (bondinvHasInvItem(ITEM_TOKEN)) special |= 1;
            if (bondinvHasInvItem(ITEM_GOLDENGUN)) special |= 2;
            set_cur_player(previous);
        }
        netbufWriteU8(&buf, special);
    }
    if (buf.error) { NET_LOG("Match snapshot does not fit its buffer"); return; }
    ENetPacket *packet = enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE);
    enet_peer_send(peer, NET_CHAN_RELIABLE, packet);
}

static bool netSnapshotObjectType(int type) {
    switch (type) {
        case PROPDEF_DOOR:
        case PROPDEF_PROP:
        case PROPDEF_KEY:
        case PROPDEF_MAGAZINE:
        case PROPDEF_COLLECTABLE:
        case PROPDEF_AMMO:
        case PROPDEF_ARMOUR:
        case PROPDEF_GLASS:
        case PROPDEF_TINTED_GLASS:
            return true;
        default: return false;
    }
}

/* The world-object index both headsets share: 0x9000+ ammo crates, 0x8000+
 * multiplayer weapon slots, else the setup command index (the snapshot's). */
static ObjectRecord *netObjectByIndex(u16 index, u8 type) {
    ObjectRecord *obj = NULL;
    if (index >= 0x9000 && index < 0x9000 + MAX_AMMO_CRATES)
        obj = (ObjectRecord *)&g_AmmoCrates[index - 0x9000];
    else if (index >= 0x8000 && index < 0x8000 + MAX_WEAPON_SLOTS)
        obj = (ObjectRecord *)&g_WeaponSlots[index - 0x8000];
    else if (index < 0x8000 && netSnapshotObjectType(type))
        obj = setupGetPtrToCommandByIndex(index);
    if (!obj || obj->type != type) return NULL;
    return obj;
}

static int netObjectIndex(ObjectRecord *target) {
    if (!target) return -1;
    for (int slot = 0; slot < MAX_AMMO_CRATES; slot++)
        if ((ObjectRecord *)&g_AmmoCrates[slot] == target) return 0x9000 + slot;
    for (int slot = 0; slot < MAX_WEAPON_SLOTS; slot++)
        if ((ObjectRecord *)&g_WeaponSlots[slot] == target) return 0x8000 + slot;
    PropDefHeaderRecord *def = g_CurrentSetup.propDefs;
    if (!def) return -1;
    for (int index = 0; def->type != PROPDEF_END && index < 0x8000; index++) {
        if ((ObjectRecord *)def == target) return index;
        def += sizepropdef(def);
    }
    return -1;
}

/* net_coop.c: a setup object's index, the same on every headset; -1 a pool's object */
int netSetupObjectIndex(ObjectRecord *obj) {
    int index = netObjectIndex(obj);
    return index >= 0 && index < 0x8000 ? index : -1;
}

void netSendAmmoImpulse(ObjectRecord *obj, const coord3d *dir) {
    int slot = netActingSlot();
    if (s_state != NET_STATE_INGAME || slot < 0 || !gevrAmmoNetworked(obj) || netSlotIsSpectator(slot)) return;
    if (netIsHost()) { gevrAmmoImpulseWorld(obj, dir); return; }
    int index = netObjectIndex(obj);
    if (index < 0 || index >= 0x8000) return;
    u8 raw[32]; struct netbuf b = {.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&b);
    netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_AMMO_IMPULSE);netbufWriteU8(&b,(uint8_t)slot);
    netbufWriteU8(&b,s_round.config.stage);netbufWriteU32(&b,s_round.world_epoch);netbufWriteU16(&b,index);
    for(int i=0;i<3;i++) netbufWriteF32(&b,dir->f[i]);
    netBroadcastBuf(&b,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
}

/* At 20 Hz the host sends each setup crate's physical state, including
 * velocity for migration. A loaded late joiner also gets a reliable copy. */
static void netSendAmmoState(ENetPeer *peer) {
    u8 raw[512]; struct netbuf b = {.data=raw,.size=sizeof(raw)};
    for(int ordinal=0;;) {
        netbufStartWrite(&b);
        netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
        netbufWriteU8(&b,NET_MSG_AMMO_STATE);netbufWriteU8(&b,s_host_slot);
        netbufWriteU8(&b,s_round.config.stage);netbufWriteU32(&b,s_round.world_epoch);netbufWriteU8(&b,0);
        int count=0,index; ObjectRecord *obj;
        while(count < 4 && (obj=gevrAmmoAt(ordinal++,&index))) {
            if (!obj->prop) continue;
            NetAmmoState s = {0};
            s.index=index;s.pos=obj->prop->pos;s.runtime_pos=obj->runtime_pos;s.mtx=obj->mtx;
            s.regen=obj->prop->timetoregen;s.enabled=!!(obj->prop->flags&PROPFLAG_ENABLED);
            if ((obj->runtime_bitflags&RUNTIMEBITFLAG_HASPROJECTILE) && obj->projectile && !s.regen) {
                s.moving=1;s.speed=obj->projectile->speed;s.rotation=obj->projectile->mtx;
            }
            if (!netAmmoStateValid(&s)) continue;
            netbufWriteAmmoState(&b,&s);count++;
        }
        if (!count) break;
        raw[13]=count;
        if (peer) {
            ENetPacket *packet=enet_packet_create(raw,b.wp,ENET_PACKET_FLAG_RELIABLE);
            enet_peer_send(peer,NET_CHAN_RELIABLE,packet);
        } else netBroadcastBuf(&b,NET_CHAN_PLAYER_STATE,0,NULL);
        if (count < 4) break;
    }
}

static bool netApplyAmmoPacket(struct netbuf *b) {
    int stage=netbufReadU8(b);uint32_t epoch=netbufReadU32(b);int count=netbufReadU8(b);
    if (stage != s_round.config.stage || epoch != s_round.world_epoch || count < 1 || count > 4 ||
        netbufReadLeft(b) != count*NET_AMMO_STATE_BYTES) return false;
    NetAmmoState states[4];
    /* Validate the entire batch before mutating any world object. */
    for(int i=0;i<count;i++) if (!netbufReadAmmoState(b,&states[i])) return false;
    for(int i=0;i<count;i++) {
        NetAmmoState *s=&states[i]; ObjectRecord *obj=netObjectByIndex(s->index,PROPDEF_AMMO);
        if (gevrAmmoNetworked(obj)) gevrAmmoApplyTransform(obj,&s->pos,&s->runtime_pos,&s->mtx,
            s->regen,s->enabled,s->moving,&s->speed,&s->rotation);
    }
    return true;
}

static void netSendObjectEvent(int slot, ObjectRecord *obj, uint8_t action, int8_t value) {
    if (s_state != NET_STATE_INGAME || slot < 0 || !obj) return;
    int index = netObjectIndex(obj);
    /* Only the setup's objects are the same on every headset. The
     * g_WeaponSlots / g_AmmoCrates pools (0x8000+, 0x9000+) are recycled per
     * headset for held models, projectiles and dropped guns, so a slot
     * number names a different object on each one. */
    if (index < 0 || index >= 0x8000) return;

    u8 raw[24];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_OBJECT_STATE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU16(&buf, (uint16_t)index);
    netbufWriteU8(&buf, (uint8_t)obj->type);
    netbufWriteU8(&buf, action);
    netbufWriteS8(&buf, value);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("object tx: index 0x%04x type %d action %d value %d", index, obj->type, action, value);
}

/* chrprop.c propsTickPlayer: the local player collected this (Perfect Dark
 * port-net SVC_PROP_PICKUP carries the tick operation the same way). */
void netSendObjectPickup(ObjectRecord *obj, s32 tickop) {
    extern int gevrCoopGuardGunTaken(ObjectRecord *obj, s32 playernum);   /* net_coop.c */
    if (!netIsActive()) return;
    /* co-op: a guard's dropped gun is named by its guard and hand, the same on every
     * machine, whatever slot its object has here (net_coop.c, #374) */
    if (gevrCoopGuardGunTaken(obj, netActingSlot())) return;
    {
        extern s32 gevrPlayerDropOnTakenLocal(ObjectRecord *obj, s32 playernum);   /* gevr_weapondrop.c */
        if (gevrPlayerDropOnTakenLocal(obj, netActingSlot())) return;
    }
    {
        extern void gevrCoopObjectCollected(ObjectRecord *obj);   /* net_coop.c */
        gevrCoopObjectCollected(obj);
    }
    gevrCoopItemTaken(obj, tickop);
    netSendObjectEvent(netActingSlot(), obj, NET_OBJECT_PICKUP, (int8_t)tickop);
}

/* propobj.c propdoorInteract: the local player opened or closed this door
 * (SVC_PROP_DOOR sends the door's new mode). */
void netSendDoorState(ObjectRecord *door, s32 state) {
    if (!netIsActive()) return;
    netSendObjectEvent(netActingSlot(), door, NET_OBJECT_DOOR, (int8_t)state);
}

/* Co-op (#94), the host: a door its guards, scripts or timers moved, and a
 * script's lock (propobj.c doorActivate, chrai.c AI_DoorSetLock): the same
 * on every headset. A player's own door still goes as netSendDoorState. */
void netSendHostDoorState(ObjectRecord *door, s32 state) {
    if (!netIsHost() || !netCoopActive() || !netStagePlayersTicked()) return;
    if (state != DOORSTATE_OPENING && state != DOORSTATE_CLOSING && state != DOORSTATE_WAITING) return;
    netSendObjectEvent(s_local_slot, door, NET_OBJECT_DOOR, (int8_t)state);
}

/* net_coop.c (#379): a list's locked door is held open on every headset, or let go */
void netSendHostDoorHold(ObjectRecord *door, int hold) {
    if (!netIsHost() || !netCoopActive() || !netStagePlayersTicked() || !door || door->type != PROPDEF_DOOR) return;
    netSendObjectEvent(s_local_slot, door, NET_OBJECT_DOOR_HOLD, (int8_t)(hold ? 1 : 0));
}

void netSendHostDoorLock(ObjectRecord *door) {
    if (!netIsHost() || !netCoopActive() || !netStagePlayersTicked() || !door || door->type != PROPDEF_DOOR) return;
    netSendObjectEvent(s_local_slot, door, NET_OBJECT_DOOR_LOCK, (int8_t)(uint8_t)((DoorRecord *)door)->keyflags);
}

/*
 * Co-op (#374): a setup object destroyed on one machine is destroyed on all of
 * them (propobj.c objExplode). Each machine keeps its own health for a drone gun,
 * a crate or a console and saw a teammate's shots only through that teammate's
 * copy, whose aim is a 20 Hz sample of the view's centre: a client's drone gun went
 * off on its own screen and went on shooting the host. The attacker's machine says
 * so, and the host for anyone's (its copy's kill, a script's, a guard's rocket), so
 * whichever copy gets there first settles it. Not while one is being applied.
 */
static int s_object_destroyed_rx;
void netSendObjectDestroyed(ObjectRecord *obj, s32 playernum) {
    if (s_object_destroyed_rx || !netCoopActive() || !netStagePlayersTicked() || !obj) return;
    if (netIsHost())
        netSendObjectEvent(s_local_slot, obj, NET_OBJECT_DESTROYED,
                           (int8_t)(playernum >= 0 && playernum < GEVR_MAX_PLAYERS ? playernum : -1));
    else if (netSlotOwned(playernum))
        netSendObjectEvent(playernum, obj, NET_OBJECT_DESTROYED, (int8_t)playernum);
}

void netSendHostGlassBreak(ObjectRecord *obj) {
    if (!netCoopActive() || !netIsHost() || !obj || (obj->state & PROPSTATE_DESTROYED) ||
        (obj->type != PROPDEF_GLASS && obj->type != PROPDEF_TINTED_GLASS)) return;
    netSendObjectEvent(s_local_slot, obj, NET_OBJECT_GLASS_BREAK, 0);
}

/* chrai.c AI_BondCollectObject, the host: a list gave its Bond this setup object
 * (Facility's decoder, from Dr. Doak). Only the host runs the lists, so the others
 * free their copy as after a player's pickup; the item itself is the grant's
 * (gevrCoopGrantItem). */
void netSendHostObjectPickup(ObjectRecord *obj, s32 tickop) {
    if (!netIsHost() || !netCoopActive() || !netStagePlayersTicked() || !obj) return;
    gevrCoopItemTaken(obj, tickop);
    netSendObjectEvent(s_local_slot, obj, NET_OBJECT_PICKUP, (int8_t)tickop);
}

/* chrprop.c: the local player now holds the flag or the Golden Gun, from the
 * setup or a dropped one. The others put it in that copy's inventory
 * (netTakeSpecialItem), so the holder rules (lv.c) and the drop on death run
 * on every headset. A pool object has no shared identity, so the item is
 * the message. */
void netSendSpecialTaken(s32 item) {
    int slot = netActingSlot();
    if (s_state != NET_STATE_INGAME || slot < 0) return;
    if (item != ITEM_GOLDENGUN && item != ITEM_TOKEN) return;
    u8 raw[24];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_OBJECT_STATE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU16(&buf, 0);
    netbufWriteU8(&buf, 0);
    netbufWriteU8(&buf, NET_OBJECT_SPECIAL_TAKEN);
    netbufWriteS8(&buf, (int8_t)(uint8_t)item);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("special item tx: item %d", item);
}

/* The dropped one it took, if that is what it was, still lies here: the
 * nearest such prop goes. */
static void netTakeSpecialItem(int slot, int item) {
    struct player *pl = slot >= 0 && slot < GEVR_MAX_PLAYERS ? g_playerPointers[slot] : NULL;
    if (!pl || !pl->prop || (item != ITEM_GOLDENGUN && item != ITEM_TOKEN)) return;
    s32 prev = get_cur_playernum();
    set_cur_player(slot);
    bondinvAddInvItem((ITEM_IDS)item);
    set_cur_player(prev);
    PropRecord *closest = NULL;
    f32 best = 300.0f * 300.0f;
    for (PropRecord *prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev) {
        if (prop->type != PROP_TYPE_WEAPON || prop->weapon == NULL || !(prop->flags & PROPFLAG_ENABLED)) continue;
        if (prop->weapon->weaponnum != item) continue;
        f32 dx = prop->pos.x - pl->prop->pos.x;
        f32 dy = prop->pos.y - pl->prop->pos.y;
        f32 dz = prop->pos.z - pl->prop->pos.z;
        f32 d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < best) {
            best = d2;
            closest = prop;
        }
    }
    if (closest) objFreePermanently((ObjectRecord *)closest->weapon, TRUE);
    NET_LOG("special item rx: slot %d took item %d%s", slot, item, closest ? ", a dropped one" : "");
}

static void netSendWorldSnapshot(ENetPeer *peer) {
    PropDefHeaderRecord *def = g_CurrentSetup.propDefs;
    if (!def) return;
    u8 raw[512];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    int count = 0;
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_WORLD_SNAPSHOT);
    netbufWriteU8(&buf, 0);
    netbufWriteU8(&buf, 0); /* record count, filled before sending */
    /* Setup objects only (source 0): the weapon and ammo-crate pools are
     * recycled per headset, so their slot numbers name different objects on
     * the joiner (see netSendObjectEvent). */
    for (int source = 0; source < 1; source++) {
        int limit = source == 1 ? MAX_WEAPON_SLOTS : MAX_AMMO_CRATES;
        for (int slot = 0; source == 0 ? (def->type != PROPDEF_END && slot < 0x8000) :
             slot < limit; slot++) {
            ObjectRecord *obj;
            u16 index;
            if (source == 0) {
                obj = (ObjectRecord *)def;
                index = (u16)slot;
                def += sizepropdef(def);
                if (!netSnapshotObjectType(obj->type)) continue;
            } else if (source == 1) {
                obj = (ObjectRecord *)&g_WeaponSlots[slot];
                index = (u16)(0x8000 + slot);
            } else {
                obj = (ObjectRecord *)&g_AmmoCrates[slot];
                index = (u16)(0x9000 + slot);
            }
            netbufWriteU16(&buf, index);
            netbufWriteU8(&buf, (u8)obj->type);
            netbufWriteU8(&buf, obj->prop ? 1 : 0);
            netbufWriteU8(&buf, obj->prop && (obj->prop->flags & PROPFLAG_ENABLED) ? 1 : 0);
            netbufWriteU32(&buf, obj->runtime_bitflags &
                           (RUNTIMEBITFLAG_REMOVE | RUNTIMEBITFLAG_DESTROYED | RUNTIMEBITFLAG_BEENOPENED));
            if (source == 0 && obj->type == PROPDEF_DOOR) {
                DoorRecord *door = (DoorRecord *)obj;
                netbufWriteF32(&buf, door->openPosition);
                netbufWriteU8(&buf, (u8)door->openstate);
            } else {
                netbufWriteF32(&buf, 0);
                netbufWriteU8(&buf, 0);
            }
            netbufWriteU32(&buf, obj->prop ? (u32)obj->prop->timetoregen : 0);
            count++;
            if (count == 24) {
                if (!buf.error) {
                    raw[8] = (u8)count;
                    ENetPacket *packet = enet_packet_create(raw, buf.wp, ENET_PACKET_FLAG_RELIABLE);
                    enet_peer_send(peer, NET_CHAN_RELIABLE, packet);
                }
                netbufStartWrite(&buf);
                netbufWriteU32(&buf, GEVR_NET_MAGIC);
                netbufWriteU16(&buf, GEVR_NET_VERSION);
                netbufWriteU8(&buf, NET_MSG_WORLD_SNAPSHOT);
                netbufWriteU8(&buf, 0);
                netbufWriteU8(&buf, 0);
                count = 0;
            }
        }
    }
    if (count && !buf.error) {
        raw[8] = (u8)count;
        ENetPacket *packet = enet_packet_create(raw, buf.wp, ENET_PACKET_FLAG_RELIABLE);
        enet_peer_send(peer, NET_CHAN_RELIABLE, packet);
    }
}

static bool netCombatClocksReady(void) {
    uint64_t now=sysGetMicroseconds();
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {
        /* a permanent spectator fires no shot to time: its clock holds no START (a
         * browser tab in the background answers late, and the host waited on it) */
        if(!netSlotIsLocalHuman(i) && i!=s_local_slot && netSlotOccupied(i) && !netSlotIsPermanentSpectator(i) && !s_slot_away[i] && s_client_peers[i]
            && s_client_peers[i]->state==ENET_PEER_STATE_CONNECTED) {
            int sync = netSlotSyncIndex(i);
            if (sync < 0 || !netClockBest(&s_clock_sync[sync],now)) return false;
        }
    }
    return true;
}
static bool netAllLoaded(void) {
    /* a bot has no machine of its own to load: one that took a leaver's place
     * after the host's load was never marked, and held the lobby's START.
     * Permanent spectators never block active round loading gates either, nor a
     * guest gone quiet (netAwayTick): its place is kept, the others play. */
    for (int i = 0; i < s_max_players; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot && !netSlotIsPermanentSpectator(i) && !s_slot_away[i] &&
            !s_lobby_state.slots[i].loaded) return false;
    return true;
}

/* The countdown to the next round, as every headset shows it
 * (net_player_sync.c): the host schedules the round reset and tells the
 * clients when it falls. 0 cancels. */
static uint64_t s_countdown_end_us = 0;
static bool s_stage_fade_in = false;

static void netSendCountdown(uint32_t ms) {
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_COUNTDOWN);
    netbufWriteU8(&buf, 0);
    netbufWriteU32(&buf, ms);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

static void netScheduleRound(uint32_t secs) {
    s_next_round_at_us = sysGetMicroseconds() + (uint64_t)secs * 1000000;
    s_countdown_end_us = s_next_round_at_us;
    netSendCountdown(secs * 1000);
    NET_LOG("Next round in %u s", secs);
}

static void netCancelRound(void) {
    if (!s_next_round_at_us && !s_countdown_end_us) return;
    s_next_round_at_us = 0;
    s_countdown_end_us = 0;
    netSendCountdown(0);
    NET_LOG("Next round countdown cancelled");
}

int netCountdownSecondsLeft(void) {
    uint64_t now = sysGetMicroseconds();
    return s_countdown_end_us > now ? (int)((s_countdown_end_us - now + 999999) / 1000000) : 0;
}

uint64_t netGetCountdownEndUs(void) {
    return s_countdown_end_us;
}

int netWarmupSecondsLeft(void) {
    uint64_t now = sysGetMicroseconds();
    return s_phase == NET_PHASE_WARMUP && s_warmup_end_us > now ?
        (int)((s_warmup_end_us - now + 999999) / 1000000) : 0;
}

int netHostStartRequested(void) { return s_start_requested; }

/*
 * For the in-match Multiplayer Options folder (mpmenu.c), which opens by
 * itself on arriving and after RETURN TO LOBBY: the stage loads this machine
 * has made, and the returns to the lobby it has seen. The host counts its
 * own; a client counts the round notices that say so (NET_NOTICE_LOBBY, sent
 * after the round reset of the return, protocol 29), rather than telling a
 * return from the other reloads into a warmup by what came before it.
 */
unsigned netSessionCount(void) { return s_sessions; }
unsigned netStageLoadCount(void) { return s_stage_loads; }
unsigned netLobbyReturnCount(void) { return s_lobby_returns; }
/* the host asked for the next round's votes, which the folder opens on */
int netVoteRequested(void) {
    return s_state == NET_STATE_INGAME && s_vote_requested && s_lobby_state.config.next_round == NET_NEXT_VOTE &&
           !netModePve(s_lobby_state.config.mode);
}

static void netBroadcastRoundNotice(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    u8 raw[13];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_ROUND_NOTICE);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netbufWriteU8(&buf, (s_start_requested ? NET_NOTICE_READY : 0) |
        (s_vote_requested ? NET_NOTICE_VOTE : 0) | (s_warmup_end_us ? NET_NOTICE_WARMUP : 0) |
        (s_notice_lobby ? NET_NOTICE_LOBBY : 0));
    uint64_t now = sysGetMicroseconds();
    netbufWriteU32(&buf, s_warmup_end_us > now ? (uint32_t)((s_warmup_end_us - now + 999) / 1000) : 0);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

static void netReceiveRoundNotice(ENetPeer *peer, struct netbuf *buf, size_t size) {
    if (!peer || netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME || size != 13) return;
    unsigned flags = netbufReadU8(buf);
    uint32_t ms = netbufReadU32(buf);
    if (buf->error || netbufReadLeft(buf) || (flags & ~(unsigned)NET_NOTICE_MASK) || ms > NET_WARMUP_SECONDS * 1000u ||
        (!(flags & NET_NOTICE_WARMUP) && ms)) return;
    /* the host's RETURN TO LOBBY: the folder opens after the reload (mpmenu.c) */
    if (flags & NET_NOTICE_LOBBY) s_lobby_returns++;
    s_start_requested = (flags & NET_NOTICE_READY) != 0;
    s_vote_requested = (flags & NET_NOTICE_VOTE) != 0;
    s_warmup_started = (flags & NET_NOTICE_WARMUP) != 0;
    s_warmup_end_us = s_warmup_started ? sysGetMicroseconds() + (uint64_t)ms * 1000 : 0;
}

void netHostRequestVotes(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || netModePve(s_round.config.mode) ||
        netModePve(s_lobby_state.config.mode) ||
        s_lobby_state.config.next_round != NET_NEXT_VOTE || s_round_reset_loading || s_countdown_end_us) return;
    s_vote_requested = true;
    netBroadcastRoundNotice();
}

void netRoundNoticeText(char *text, unsigned size) { netRoundNoticeTextFit(text, size, 0); }

/* narrow: a quarter split-screen view (3 or 4 local players), where the full
 * wording took three lines beside the radar (owner, 2026-11-24): the same
 * notices in a few words each. */
void netRoundNoticeTextFit(char *text, unsigned size, int narrow) {
    if (!text || !size) return;
    text[0] = 0;
    if (s_state != NET_STATE_INGAME || netModePve(s_round.config.mode) ||
        s_local_slot < 0 || s_local_slot >= GEVR_MAX_PLAYERS || s_countdown_end_us || s_round_reset_loading) return;
    if (netLocalIsPermanentSpectator()) return;
    bool need_ready = s_start_requested && s_local_slot != s_host_slot && !netLocalReady();
    bool need_team = need_ready && s_lobby_state.config.mode == NET_MODE_DEATHMATCH &&
        netScenarioHasTeams(s_lobby_state.config.scenario) &&
        s_lobby_state.slots[s_local_slot].team == NET_TEAM_NONE;
    bool need_vote = s_vote_requested && s_lobby_state.config.next_round == NET_NEXT_VOTE &&
        (netGetVote(NET_BALLOT_STAGE, s_local_slot) < 0 || netGetVote(NET_BALLOT_WEAPONS, s_local_slot) < 0);
    /* START: the Multiplayer Options folder (mpmenu.c), its START tab the READY */
    if (need_team) snprintf(text,size,"%s",narrow ? "START: TEAM, READY" : "HOST REQUESTS READY - START: CHOOSE TEAM / READY UP");
    else if (need_ready && need_vote) snprintf(text,size,"%s",narrow ? "START: READY, VOTE" : "HOST REQUESTS READY / VOTES - START: MULTIPLAYER OPTIONS");
    else if (need_ready) snprintf(text,size,"%s",narrow ? "START: READY UP" : "HOST REQUESTS READY - START: READY UP");
    else if (need_vote) snprintf(text,size,"%s",narrow ? "START: VOTE" : "HOST REQUESTS VOTES - START: NEXT MAP / WEAPONS");
    else if (s_start_requested && netHostStartWaitReason() == NET_START_WAIT_TEAMS)
        snprintf(text,size,"%s",narrow ? "WAITING FOR TEAMS" : "WAITING FOR TEAMS - A SIDE IS OVER OR SHORT");
    else if (s_start_requested) snprintf(text,size,"%s",narrow ? "WAITING FOR READY" : "WAITING FOR PLAYERS TO READY UP / LOAD");
    else if (s_phase == NET_PHASE_WARMUP) {
        int seconds = netWarmupSecondsLeft();
        if (seconds > 0 && narrow) snprintf(text,size,"WARMUP %d:%02d",seconds/60,seconds%60);
        else if (seconds > 0) snprintf(text,size,"WARMUP %d:%02d - HOST CAN START EARLY",seconds/60,seconds%60);
        else snprintf(text,size,"%s",narrow ? "WARMUP" : "WARMUP - WAITING FOR HOST / PLAYERS");
    }
}

/* bondview_r.c: the start pad of a slot at stage load, the slot's entry in a
 * permutation of the pads drawn from the match seed, so every headset puts
 * every player on the same pad and no two players share one. */
int netStartPad(int slot, int padcount) {
    int order[64];
    uint32_t x = s_rng_seed ^ 0x5bd1e995u;
    int n = padcount > 64 ? 64 : padcount;
    if (n <= 0) return 0;
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = n - 1; i > 0; i--) {
        x = x * 1664525u + 1013904223u;
        int j = (int)((x >> 16) % (uint32_t)(i + 1));
        int t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    if (slot < 0) slot = 0;
    return order[slot % n];
}

/* The slots before this one that netStartPad gave its pad: a stage with fewer
 * start pads than players hands them out again (bondview_r.c then stands the
 * player beside the pad). 0 when the pad is the slot's own. */
int netStartPadShare(int slot, int padcount) {
    int n = padcount > 64 ? 64 : padcount;
    return n > 0 && slot > 0 ? slot / n : 0;
}

/* One fade from black per online stage load (net_player_sync.c). */
bool netTakeStageFadeIn(void) {
    bool pending = s_stage_fade_in;
    s_stage_fade_in = false;
    return pending;
}

static void netResolveVotes(void);
static void netReceiveVote(ENetPeer *peer, int slot, struct netbuf *buf, size_t size);
static bool netWatcherWantsIn(int slot);
static bool netWatcherRoom(int *bot);
static bool netPlayerWantsOut(int slot);
static void netQuietAtReset(void);
static bool s_rotate_next;   /* the next round follows a finished match: rotate (see netResolveVotes) */

static void netBeginRoundReset(bool start) {
    netQuietAtReset();
    netResetCombatEpoch();
    u8 raw[256];   /* 45 + 10N bytes: 125 at eight players */
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netCancelRound();
    s_round.world_epoch++;
    s_results_deadline_us = 0;
    s_match_ended = false;
    s_start_after_load = start;
    s_lobby_open = !start;
    s_warmup_started = s_start_requested = s_vote_requested = false;
    s_warmup_end_us = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        /* (a guest gone quiet stays away, its place kept as long as it was: taken for one that
         * has yet to load, a player who had quit held the next round up for 35 s) */
        if (s_lobby_state.slots[i].connected) s_lobby_state.slots[i].loaded = 0;
        s_lobby_state.slots[i].spectator = netDedicatedSeat(i) ? NET_SPECTATOR_LATE_JOIN
            : (s_lobby_state.slots[i].spectator == NET_SPECTATOR_PERMANENT ? NET_SPECTATOR_PERMANENT : NET_SPECTATOR_NONE);
        s_lobby_state.slots[i].eliminated = 0;
        s_remote_active[i] = false;
        netVoiceForgetSlot((uint8_t)i);
    }
    netBroadcastLobbyState();
    /* "Your House": the round's house before the reset on the same reliable channel, as the
     * match start sends it (YOUR HOUSE turned on in a setup break and the run restarted at
     * once: the reset came before the next second's repack, and the peers loaded the map
     * bare) */
    netHouseBeforeStart(NULL);
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_ROUND_RESET);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netWriteRoundSettings(&buf);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    netBroadcastRoundPhase(NET_PHASE_WARMUP);
    s_round_reset_pending = true;
    s_round_reset_loading = true;
    s_host_loaded_us = 0;
    netBroadcastRoundNotice();
}

void netHostRoundEnded(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || s_phase != NET_PHASE_IN_PROGRESS || s_match_ended) return;
    s_match_ended = true;
    NET_LOG("round: the match ended");
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
    s_results_deadline_us = sysGetMicroseconds() + 30000000ull;
    u8 raw[8];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_MATCH_END);
    netbufWriteU8(&buf, (uint8_t)s_host_slot);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    /* Readiness belongs to the next match; a permanent spectator's READY is its PLAY
     * NEXT ROUND, taken at the next round's latch (netAdmitWatchers), so it stays
     * (review, 2026-12-02: pressed during a match, the end wiped it and they kept
     * watching; it counts for no one's countdown, netLobbyReadyCount) */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].spectator != NET_SPECTATOR_PERMANENT) s_lobby_state.slots[i].ready = 0;
    s_start_requested = true;
    s_vote_requested = s_lobby_state.config.next_round == NET_NEXT_VOTE;
    netBroadcastLobbyState();
    netBroadcastRoundNotice();
}

static void netHostEnterLobby(bool after_match);
void netHostContinue(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || !s_match_ended || s_next_round_at_us || s_round_reset_loading) return;
    if (netLobbyRule(&s_lobby_state.config)) {
        /* back to the lobby for the next map's votes and READY */
        netHostEnterLobby(true);
        return;
    }
    s_results_deadline_us = 0;
    s_start_requested = true;
    s_vote_requested = s_lobby_state.config.next_round == NET_NEXT_VOTE;
    netBroadcastRoundNotice();
    netTryHostStartRequest();
}

void netHostReturnToLobby(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || s_round_reset_loading) return;
    if (s_countdown_end_us || s_start_requested) {
        netCancelRound();
        s_start_requested = s_vote_requested = false;
        s_results_deadline_us = s_warmup_end_us = 0;
        /* Keep practicing until the host requests a start again. */
        s_warmup_started = true;
        netBroadcastRoundNotice();
        return;
    }
    if (netLobbyRule(&s_lobby_state.config) && !s_round.lobby) {
        netHostEnterLobby(false);
        return;
    }
    NET_LOG("host: lobby");
    s_lobby_returns++;
    /* Keep the active stage and kits. Pending choices wait for START MATCH.
     * The reset's round notice tells the clients it is a return (NET_NOTICE_LOBBY). */
    s_notice_lobby = true;
    netBeginRoundReset(false);
    s_notice_lobby = false;
}

/*
 * Everyone to the pre-match lobby (the title stage): RETURN TO LOBBY, and the
 * end of a match's results with the Lobby rule on. After a match, Shuffle and
 * Playlist turn now, so the lobby shows the map that comes next, and a vote
 * goes on in the lobby until the host's START. The round's kits stay latched;
 * START latches the lobby's.
 */
static void netHostEnterLobby(bool after_match) {
    bool vote = after_match && s_lobby_state.config.next_round == NET_NEXT_VOTE;
    NET_LOG("host: to the pre-match lobby%s", after_match ? " after the match" : "");
    if (after_match && !vote) {
        s_rotate_next = true;
        netResolveVotes();
    }
    s_results_deadline_us = 0;
    s_lobby_returns++;
    s_round.lobby = 1;
    s_notice_lobby = true;
    netBeginRoundReset(false);
    s_notice_lobby = false;
    if (vote) {
        s_vote_requested = true;
        netBroadcastRoundNotice();
    }
}
int netHostCanEnterLobby(void) {
    return netIsHost() && s_state == NET_STATE_INGAME && !s_round.lobby && !s_round_reset_loading &&
           netLobbyRule(&s_lobby_state.config);
}
/* A dedicated server whose players all left a round (port/server): back to the lobby, or to the warmup */
void netHostIdleReset(void) {
    if (netHostCanEnterLobby()) netHostEnterLobby(false);
    else netHostRestartWarmup();
}

/* Reload this map into a warmup with the host's pending choices: no second
 * player or complete team roster needed, and joinable after the load. A
 * dedicated server does this when its last player leaves (port/server), so
 * the next one to join plays at once instead of spectating the bots' round. */
void netHostRestartWarmup(void) {
    if (!netHostCanStartRound()) return;
    s_rotate_next = false;
    netClearVotes(-1);
    netLatchRoundSettings();
    netBeginRoundReset(false);
}

void netHostStartRoundNow(void) {
    if (!netHostCanStartRound()) return;
    if (netGetContenderCount() == 1) {
        netHostRestartWarmup();
        return;
    }
    s_results_deadline_us = 0;
    s_start_requested = true;
    s_vote_requested = s_lobby_state.config.next_round == NET_NEXT_VOTE;
    netBroadcastRoundNotice();
    netTryHostStartRequest();
}

int netHostCanStartRound(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || s_next_round_at_us || s_round_reset_loading
        || netModePve(s_round.config.mode) || netModePve(s_lobby_state.config.mode)) return 0;
    /* An unready/loading player must not disable the request button. */
    return 1;
}

static bool netWarmupSettingsChanged(void);
/* the host's pending settings differ from the warmup's: START loads them into a new warmup first */
int netWarmupSettingsPending(void) {
    return netIsHost() && s_state == NET_STATE_INGAME && s_phase == NET_PHASE_WARMUP && !s_round_reset_loading &&
           !s_round.lobby && !netModePve(s_lobby_state.config.mode) && netWarmupSettingsChanged();
}
static bool netWarmupSettingsChanged(void) {
    NetMatchConfig active = s_round.config, pending = s_lobby_state.config;
    active.next_round = pending.next_round = 0;
    active.voice_mode = pending.voice_mode = 0;
    active.friendly_fire = pending.friendly_fire = 0;
    if (memcmp(&active, &pending, sizeof(active))) return true;
    /* a watcher who readied and has room comes in: the warmup reloads with them */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        int bot;
        if (netWatcherWantsIn(i) && netWatcherRoom(&bot)) return true;
        if (netPlayerWantsOut(i)) return true;   /* and one who asked to watch leaves it */
    }
    /* a dedicated server's seat or permanent spectator spectates every round: no change to load for */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) if (netLobbySlotConnected(i) && !netSlotIsPermanentSpectator(i)) {
        if (s_lobby_state.slots[i].spectator || s_round.team[i] != s_lobby_state.slots[i].team ||
            s_round.handicap[i] != netSlotHandicapIndex(i) ||
            s_round.character[i] != s_lobby_state.slots[i].chr_id ||
            (pending.loadouts && memcmp(s_round.loadout[i], s_lobby_state.slots[i].loadout, 4))) return true;
    }
    return false;
}

/* What the host's requested START waits on, first gate first (netTryHostStartRequest's) */
int netHostStartWaitReason(void) {
    if (!netIsHost() || !s_start_requested) return NET_START_WAIT_NONE;
    if (!netLobbyCanLaunch()) return NET_START_WAIT_READY;
    if (!netTeamRosterReady()) return NET_START_WAIT_TEAMS;
    if (!netAllLoaded()) return NET_START_WAIT_LOADING;
    if (!netCombatClocksReady()) return NET_START_WAIT_CLOCKS;
    return NET_START_WAIT_NONE;
}

static void netTryHostStartRequest(void) {
    if (!netIsHost() || !s_start_requested || s_next_round_at_us || s_round_reset_loading ||
        netModePve(s_round.config.mode) || netModePve(s_lobby_state.config.mode) || netPresentContenders() < 2 ||
        !netRoundRosterReady() || !netAllLoaded() || !netCombatClocksReady()) return;
    s_rotate_next = s_match_ended;
    netResolveVotes();
    if (s_practice) {
        /* Practice: every next round (the match's end, the host's Restart match) loads
         * straight into play, as its first did: no warmup, no countdown */
        NET_LOG("practice: the next round%s", s_match_ended ? " (the match ended)" : "");
        netLatchRoundSettings();
        netBeginRoundReset(true);
        return;
    }
    if (s_round.lobby) {
        /* the lobby: a short countdown there, then the map loads (netHostRoundTick) */
        s_start_requested = s_vote_requested = false;
        s_warmup_end_us = 0;
        netScheduleRound(NET_LOBBY_COUNTDOWN_SECONDS);
        netBroadcastRoundNotice();
    } else if (s_match_ended || s_phase != NET_PHASE_WARMUP || netWarmupSettingsChanged()) {
        /* Load the chosen next map into warmup before starting its countdown. */
        netLatchRoundSettings();
        netBeginRoundReset(false);
    } else {
        s_start_requested = s_vote_requested = false;
        s_warmup_end_us = 0;
        netScheduleRound(10);
        netBroadcastRoundNotice();
    }
}

/*
 * Co-op/Horde (#245): until every teammate has loaded, the host holds the
 * mission in its loading state, which also holds the guards' sync, revives
 * and the end's return to the menus. A teammate whose headset never confirmed
 * the load (stuck, or its STAGE_READY lost with the link) held all of that
 * for the whole mission: the party played on, a downed player stayed down,
 * and the exit faded to black for good. Once the host has been loaded for
 * NET_PVE_LOAD_GRACE_US, such a slot is dropped like a silent one (it can
 * join again: drop-in), and the clock check stops holding the party.
 */
static bool netPveLoadGraceOver(void) {
    uint64_t now = sysGetMicroseconds();
    if (!netIsHost() || !s_round_reset_loading || !netModePve(s_round.config.mode) || !s_host_loaded_us ||
        now - s_host_loaded_us < NET_PVE_LOAD_GRACE_US) return false;
    for (int i = 0; i < s_max_players && i < GEVR_MAX_PLAYERS; i++) {
        if (i == s_local_slot || netSlotIsLocalHuman(i) || !s_lobby_state.slots[i].connected || s_lobby_state.slots[i].loaded || netSlotIsBot(i) || netSlotIsPermanentSpectator(i))
            continue;
        NET_LOG("Slot %d has not loaded the mission %llu s after the host: dropping", i,
                (unsigned long long)((now - s_host_loaded_us) / 1000000ull));
        netHostDropSlot(i, s_client_peers[i]);
    }
    return true;
}

/*
 * How long a warmup runs before the match starts by itself: the Lobby rule's
 * lobby has no clock (the host's START; a dedicated server starts on READY,
 * port/server), the practice after it is the Warmup rule's (none: the host's
 * START, as alone), the warmup without a lobby NET_WARMUP_SECONDS.
 */
static int netWarmupClockSeconds(void) {
    if (s_round.lobby) return 0;
    if (netLobbyRule(&s_round.config)) return netWarmupRuleSeconds(s_round.config.warmup);
    return NET_WARMUP_SECONDS;
}

static void netReadyProgress(void) {
    bool grace_over = netPveLoadGraceOver();
    if (!netIsHost() || !netAllLoaded() || (!netCombatClocksReady() && !grace_over)) return;
    if (netModePve(s_round.config.mode)) {
        /* the next mission (netCoopTick) is under way once everyone has loaded it, alone too */
        if (s_round_reset_loading) {
            s_round_reset_loading = false;
            s_start_after_load = false;
            s_lobby_open = false;
            netBroadcastRoundPhase(NET_PHASE_IN_PROGRESS);
            netBroadcastLobbyState();
        }
        return;
    }
    if (s_round_reset_loading) {
        s_round_reset_loading = false;
        if (s_start_after_load && netPresentContenders() >= 2 && netRoundRosterReady()) {
            s_start_after_load = false;
            s_lobby_open = false;
            netBroadcastRoundPhase(NET_PHASE_IN_PROGRESS);
            NET_LOG("round: loaded, into play (%d players)", netGetContenderCount());
        } else s_lobby_open = true;
        netBroadcastLobbyState();
    }
    if (s_phase == NET_PHASE_WARMUP && !s_warmup_started && !s_next_round_at_us) {
        int secs = netWarmupClockSeconds();
        s_warmup_started = true;
        s_warmup_end_us = secs ? sysGetMicroseconds() + (uint64_t)secs * 1000000ull : 0;
        s_lobby_open = true;
        netBroadcastRoundNotice();
    }
}

void netStageLoaded(void) {
    s_stage_loads++;
    s_coop_ended = false;
    netCoopMenuReset();
    netSpectatorReset();
    netPlayersTickedReset(); /* events queued through the load are for the old stage */
    /* Spectators must acknowledge their load too: otherwise they block the
     * next round forever and never receive their in-progress snapshot. */
    if (s_state != NET_STATE_INGAME || s_local_slot < 0) return;
    s_loaded_map = s_round.config.stage;
    s_stage_fade_in = true;
    s_lobby_state.slots[s_local_slot].loaded = 1;
    s_slot_loaded_us[s_local_slot] = sysGetMicroseconds();
    for (int seat = 1; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
        int gs = s_local_slots[seat];
        if (gs >= 0 && gs < GEVR_MAX_PLAYERS && s_lobby_state.slots[gs].connected)
            s_lobby_state.slots[gs].loaded = 1;
    }
    if (!netIsHost()) {
        s_stage_ready_sent = true;
        s_last_stage_ready_us = sysGetMicroseconds();
        u8 raw[24];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        netbufStartWrite(&buf);
        netbufWriteU32(&buf, GEVR_NET_MAGIC);
        netbufWriteU16(&buf, GEVR_NET_VERSION);
        netbufWriteU8(&buf, NET_MSG_STAGE_READY);
        netbufWriteU8(&buf, (uint8_t)s_local_slot);
        struct player *pl = g_playerPointers[s_local_slot];
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.x : 0);
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.y : 0);
        netbufWriteF32(&buf, pl && pl->prop ? pl->prop->pos.z : 0);
        netbufWriteF32(&buf, pl ? pl->vv_theta : 0);
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    } else {
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
            if (netSlotIsBot(i)) s_lobby_state.slots[i].loaded = 1;
        s_host_loaded_us = sysGetMicroseconds();
        netBroadcastLobbyState();
        netReadyProgress();
    }
}

void netLobbySetReadySlot(int slot, int ready) {
    ready = ready != 0;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    /* a watcher's READY asks to play the next round: no team yet (netAdmitWatchers) */
    if (ready && s_lobby_state.config.mode == NET_MODE_DEATHMATCH && netScenarioHasTeams(s_lobby_state.config.scenario) &&
        s_lobby_state.slots[slot].team == NET_TEAM_NONE && !netSlotIsPermanentSpectator(slot) &&
        !(netIsHost() && netGetContenderCount() == 1)) return;
    s_lobby_state.slots[slot].ready = ready ? 1 : 0;
    
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_READY);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, ready ? 1 : 0);
    
    if (netIsHost()) {
        if (!ready && !netSlotIsPermanentSpectator(slot)) netCancelRound();
        netBroadcastLobbyState();
    } else if (s_server_peer) {
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    }
}

void netLobbySetReady(int ready) {
    netLobbySetReadySlot(s_local_slot, ready);
}

/* Next-round consent also belongs to players already in the loaded stage. */
static void netReceiveLobbyReady(ENetPeer *peer, int slot_id, struct netbuf *buf, size_t size) {
    if (!netIsHost() || !peer) return;
    uint8_t ready = netbufReadU8(buf);
    if (slot_id < 0 || slot_id >= s_max_players || !netPeerOwnsSlot(peer, slot_id)
        || !s_lobby_state.slots[slot_id].connected || buf->error || netbufReadLeft(buf)
        || size != 9 || ready > 1) return;
    if (ready && s_lobby_state.config.mode == NET_MODE_DEATHMATCH && !netSlotIsPermanentSpectator(slot_id)
        && netScenarioHasTeams(s_lobby_state.config.scenario) && s_lobby_state.slots[slot_id].team >= 2) return;
    s_lobby_state.slots[slot_id].ready = ready;
    /* a watcher changing its mind about the next round stops no one's countdown */
    if (!ready && !netSlotIsPermanentSpectator(slot_id)) netCancelRound();
    netBroadcastLobbyState();
}

void netLobbySetCharacterSlot(int slot, uint8_t chr_id) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    if (chr_id >= netCharacterCount()) return;
    s_lobby_state.slots[slot].chr_id = chr_id;
    if (slot == s_local_slot) {
        VrMpChr = chr_id;
        s_preferred_chr_id = chr_id;
        vrSettingsSave();
    } else {
        int seat = netLocalSeatOfSlot(slot);
        if (seat > 0 && seat < GEVR_MAX_LOCAL_PLAYERS) {
            /* the seat's saved character, as the launcher's guest row keeps it (Guest2Chr...) */
            extern int VrGuestChr[3];
            s_local_seat_cfg[seat].chr_id = chr_id;
            VrGuestChr[seat - 1] = chr_id;
            vrSettingsSave();
        }
    }
    
    if (netIsHost()) {
        netBroadcastLobbyState();
    } else if (s_server_peer) {
        u8 raw[64];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        netbufStartWrite(&buf);
        netbufWriteU32(&buf, GEVR_NET_MAGIC);
        netbufWriteU16(&buf, GEVR_NET_VERSION);
        netbufWriteU8(&buf, NET_MSG_LOBBY_CHARACTER);
        netbufWriteU8(&buf, (uint8_t)slot);
        netbufWriteU8(&buf, chr_id);
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    }
}

void netLobbySetCharacter(uint8_t chr_id) {
    netLobbySetCharacterSlot(s_local_slot, chr_id);
}

void netLobbySetLoadoutSlot(int slot, const uint8_t items[4]) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !items) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    for (int k = 0; k < 4; k++) if (netItemIndexOf(items[k]) < 0) return;
    memcpy(s_lobby_state.slots[slot].loadout, items, 4);
    if (slot == s_local_slot) {
        for (int k = 0; k < 4; k++) VrMpLoadout[k] = items[k];
        vrSettingsSave();
    } else {
        int seat = netLocalSeatOfSlot(slot);
        if (seat > 0 && seat < GEVR_MAX_LOCAL_PLAYERS) memcpy(s_local_seat_cfg[seat].loadout, items, 4);
    }
    if (netIsHost()) {
        netBroadcastLobbyState();
        return;
    }
    if (!s_server_peer) return;
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_LOADOUT);
    netbufWriteU8(&buf, (uint8_t)slot);
    for (int k = 0; k < 4; k++) netbufWriteU8(&buf, items[k]);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

void netLobbySetLoadout(const uint8_t items[4]) {
    netLobbySetLoadoutSlot(s_local_slot, items);
}

const NetMatchConfig *netGetMatchConfig(void) {
    return &s_lobby_state.config;
}

/* The host's Faces rule (Host Options, the pause window's rules): Off draws every player's head as
 * their own on every screen, as Others' faces: Hide does for one screen. The lobby's config, so a
 * change applies at once; offline the photos are always the seats' own. */
int netMatchFacesShown(void) {
    static int s_last = -1;
    const int shown = !netIsActive() || !s_lobby_state.config.faces_off;
    if (netIsActive() && shown != s_last) {
        if (s_last >= 0 || !shown) NET_LOG("faces: the host's rule shows photo faces %s", shown ? "on" : "off");
        s_last = shown;
    }
    if (!netIsActive()) s_last = -1;
    return shown;
}

static int netClampChoice(int v, int n, int dflt) { return v >= 0 && v < n ? v : dflt; }

/* The host's match config from the saved choices (goldeneye-vr.ini), clamped
 * to the lists: the launcher's Host page and the dedicated server both start
 * their games from it. */
NetMatchConfig netMatchConfigFromSettings(void) {
    extern int VrMpMode, VrHordeStage, VrHordeStartWave, VrHordeHouse;
    NetMatchConfig c;
    memset(&c, 0, sizeof(c));
    c.stage = (uint8_t)(netStageIndexOf((uint8_t)VrMpStage) >= 0 ? VrMpStage : 27);
    c.stage = netPlayableStage(c.stage, NET_MODE_DEATHMATCH, netStageCount());
    c.scenario = (uint8_t)netClampChoice(VrMpScenario, netScenarioCount(), 0);
    c.weapon_set = (uint8_t)netClampChoice(VrMpWeaponSet, netWeaponSetCount(), 4);
    if (netScenarioWeaponSet(c.scenario) >= 0) c.weapon_set = (uint8_t)netScenarioWeaponSet(c.scenario);   /* its own */
    c.game_length = (uint8_t)netClampChoice(VrMpLength, 7, 2);
    c.health = (uint8_t)netClampChoice(VrMpHealth, netHealthCount(), 5);
    c.handicaps = VrMpHandicaps ? 1 : 0;
    {
        extern int VrMpAllowSpectators;
        c.spectators = VrMpAllowSpectators ? 1 : 0;
    }
    {
        extern int VrMpMusic;
        c.music = (uint8_t)netClampChoice(VrMpMusic, NET_MUSIC_CHOICES, NET_MUSIC_OWN);
    }
    c.lobby = VrMpLobby ? 1 : 0;
    {
        extern int VrMpFaces;   /* the host's Faces rule, every mode's */
        c.faces_off = VrMpFaces ? 0 : 1;
    }
    c.warmup = (uint8_t)netClampChoice(VrMpWarmup, NET_WARMUP_RULE_COUNT, NET_WARMUP_RULE_OFF);
    c.dual_wield = (uint8_t)netClampChoice(VrMpDual, 3, 0);
    c.loadouts = VrMpLoadouts ? 1 : 0;
    c.next_round = (uint8_t)netClampChoice(VrMpNextRound, 3, 0);
    c.friendly_fire = VrMpFriendlyFire != 0;
    c.voice_mode = (uint8_t)netClampChoice(VrMpVoiceMode, 2, 0);
    c.fun_flags = (uint8_t)(VrMpFunFlags & NET_FUN_MASK);
    c.gun_size = (uint8_t)netClampChoice(VrMpGunSize, 3, 0);
    c.movement_speed = (uint8_t)netClampChoice(VrMpMovementSpeed, NET_MOVE_COUNT, NET_MOVE_NORMAL);
    for (int i = 0; i < 4; i++)
        c.custom_set[i] = (uint8_t)(netItemIndexOf(VrMpCustom[i]) >= 0 ? VrMpCustom[i] : netItem(0)->item);
    c.max_players = (uint8_t)(VrMpMaxPlayers >= 2 && VrMpMaxPlayers <= GEVR_MAX_PLAYERS ? VrMpMaxPlayers : 4);
    c.bot_mode = (uint8_t)netClampChoice(VrMpBotMode, NET_BOT_MODE_COUNT, NET_BOT_OFF);
    c.bot_count = (uint8_t)(VrMpBotCount >= 1 && VrMpBotCount < GEVR_MAX_PLAYERS ? VrMpBotCount : 3);
    c.bot_difficulty = (uint8_t)netClampChoice(VrMpBotDifficulty, NET_BOT_DIFF_COUNT, NET_BOT_NORMAL);
    if (VrMpMode == NET_MODE_HORDE) {
        c.mode=NET_MODE_HORDE;c.difficulty=0;
        c.stage=(uint8_t)(netHordeStageValid((unsigned)VrHordeStage)?VrHordeStage:NET_HORDE_STAGE);
        c.stage=netPlayableStage(netStageLevelId(c.stage),NET_MODE_HORDE,netHordeStageCount());
        /* a saved YOUR HOUSE counts once its safety warning was read (mpmenu.c gevrHordeHouseToggle) */
        if (VrHordeHouse && VrHouseWarned && gevrHouseLevelAvailable()) c.stage|=NET_STAGE_HOUSE;
        c.horde_start_wave=(uint8_t)(VrHordeStartWave<1?1:VrHordeStartWave>NET_HORDE_MAX_START_WAVE?NET_HORDE_MAX_START_WAVE:VrHordeStartWave);
        c.friendly_fire=VrHordeFriendlyFire!=0;
        c.max_players=NET_COOP_MAX_PLAYERS;c.bot_mode=NET_BOT_OFF;
        c.scenario=0;c.game_length=0;c.loadouts=0;c.dual_wield=NET_DUAL_ANY;c.handicaps=0;
        c.lobby=0;c.warmup=0;
        c.drop_weapon = VrMpDropWeapon ? 1 : 0;
        return c;
    }
    if (VrMpMode == NET_MODE_COOP) {
        /* the solo campaign for the party: it starts in the game's menus, where the
         * host picks each mission and difficulty; four players at most (the deathmatch
         * fields ride along unused) */
        c.mode = NET_MODE_COOP;
        if (VrCoopFastReinforcements) c.fun_flags |= NET_COOP_FAST_REINFORCEMENTS;
        c.stage = NET_COOP_FRONT_STAGE;
        c.difficulty = 0;
        c.max_players = NET_COOP_MAX_PLAYERS;
        c.drop_weapon = VrMpDropWeapon ? 1 : 0;
        return c;
    }
    c.drop_weapon = 0;
    return c;
}

/* The host's settings (the launcher's pages, the game's lobby page): kept
 * in the lobby state and told to everyone; they take effect at the next load. */
void netLobbySetConfig(const NetMatchConfig *config) {
    if (!netIsHost() || !config || !netValidConfig(config)) return;
    /* never a map the campaign's cartridge has no setup for (netStagePlayable) */
    if (config->mode != NET_MODE_COOP && !netStagePlayable(config->stage, config->mode)) {
        NET_ERR("lobby: %s is not in this campaign", netStageName(netStageIndexOf((uint8_t)netStageLevelId(config->stage))));
        return;
    }
    /* Fewer players than are connected (or a slot past the new count) is refused. */
    int cap = netConfigSlots(config);
    for (int i=cap;i<GEVR_MAX_PLAYERS;i++) if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot) return;
    if (netGetHumanPlayerCount() > netConfigMaxPlayers(config)) return;
    NetMatchConfig oldRound = s_lobby_state.config, newRound = *config;
    oldRound.voice_mode = newRound.voice_mode = 0;
    oldRound.movement_speed = newRound.movement_speed = 0;
    oldRound.friendly_fire = newRound.friendly_fire = 0;
    oldRound.drop_weapon = newRound.drop_weapon = 0;
    if (oldRound.mode == NET_MODE_COOP && newRound.mode == NET_MODE_COOP) {
        oldRound.fun_flags &= ~NET_COOP_FAST_REINFORCEMENTS;
        newRound.fun_flags &= ~NET_COOP_FAST_REINFORCEMENTS;
    }
    if (memcmp(&oldRound, &newRound, sizeof(oldRound)) != 0) {
        for (int i=0;i<GEVR_MAX_PLAYERS;i++) s_lobby_state.slots[i].ready = 0;
        netCancelRound();
    }
    if (config->scenario != s_lobby_state.config.scenario)
        for (int i=0;i<GEVR_MAX_PLAYERS;i++) s_lobby_state.slots[i].team = NET_TEAM_NONE;
    if (config->voice_mode != s_lobby_state.config.voice_mode) {
        s_round.config.voice_mode = config->voice_mode;
        for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
    }
    s_round.config.friendly_fire = config->friendly_fire;
    s_round.config.movement_speed = config->movement_speed;
    if (netModePve(s_round.config.mode) && netModePve(config->mode)) {
        if ((s_round.config.drop_weapon != 0) != (config->drop_weapon != 0))
            NET_LOG("drop weapon rule %s, live", config->drop_weapon ? "on" : "off");
        s_round.config.drop_weapon = config->drop_weapon;
    }
    if (s_round.config.mode == NET_MODE_COOP && config->mode == NET_MODE_COOP)
        s_round.config.fun_flags = (s_round.config.fun_flags & ~NET_COOP_FAST_REINFORCEMENTS)
            | (config->fun_flags & NET_COOP_FAST_REINFORCEMENTS);
    s_lobby_state.config = *config;
    if ((s_state != NET_STATE_INGAME && s_state != NET_STATE_MIGRATING) || netInMatchLobby()) {
        s_max_players = cap;   /* the pre-match lobby too: its title stage holds no players */
        s_lobby_max_players = (uint8_t)cap;
    }
    netUpdateBots(false);
    netBroadcastLobbyState();
}

/* Online with a co-op mission loaded or loading: the game's code asks this
 * where retail reads "two or more players" as a deathmatch (gevrCoopActive). */
int netCoopActive(void) {
    /* the stage loaded, not the config's: a mission keeps its rules until the menus replace it */
    return (netCoopSession() || netHordeActive()) && bossGetStageNum() != LEVELID_TITLE;
}
int gevrCoopActive(void) { return netCoopActive(); }
int gevrNetConfigCoop(void) { return netGetMatchConfig()->mode == NET_MODE_COOP; }
int gevrNetConfigPve(void) { return netModePve(netGetMatchConfig()->mode); }

/* Co-op (#94): a number every headset shares for this mission (the launch's seed, the round's epoch): the intro's camera */
unsigned int gevrCoopIntroSeed(void) {
    uint32_t x = s_rng_seed ^ (s_round.world_epoch * 2654435761u);
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    return x;
}

/* Horde shares PvE simulation, but never the campaign front end. */
int netHordeActive(void) {
    return (s_state==NET_STATE_INGAME || s_state==NET_STATE_MIGRATING)
        && s_round.config.mode==NET_MODE_HORDE;
}
/* Network IN_PROGRESS includes Horde's map load and preparation. Only a
 * join during combat (or defeat) waits for a break. Before the host loads,
 * the director may still contain the previous run's final state. */
static bool netJoinStartsSpectating(void) {
    if (s_state != NET_STATE_INGAME || s_phase != NET_PHASE_IN_PROGRESS || s_round.config.mode == NET_MODE_COOP) return false;
    if (s_round.config.mode == NET_MODE_HORDE) {
        unsigned phase = gevrHordeState()->phase;
        return s_lobby_state.slots[s_host_slot].loaded && (phase == HORDE_WAVE || phase == HORDE_DEFEAT);
    }
    return true;
}
/* The joiner, once: 1 when it came into a running match and has it now (the match
 * snapshot in, its stage loaded); *watching: it waits for the next round (or Horde's
 * break), *over: the match had ended. net_player_sync.c tells the player (#J3). */
int netTakeJoinedInProgress(int *watching, int *over) {
    if (!s_joined_in_progress || s_waiting_for_match_snapshot || netIsHost() || s_local_slot < 0 ||
        s_local_slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[s_local_slot].loaded)
        return 0;
    s_joined_in_progress = false;
    /* one who came to watch (Open Games' Watch) never plays: no "joined in progress" for it */
    if (s_lobby_state.slots[s_local_slot].spectator == NET_SPECTATOR_PERMANENT) return 0;
    if (watching) *watching = s_lobby_state.slots[s_local_slot].spectator == NET_SPECTATOR_LATE_JOIN;
    if (over) *over = s_match_ended;
    return 1;
}
/* A late joiner spectates until the next break; its load must not pause the waves. */
static bool netAllPlayersLoaded(void) {
    for (int i = 0; i < s_max_players; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].spectator && !s_lobby_state.slots[i].loaded && !s_slot_away[i]) return false;
    return true;
}
int netHordeRunning(void) {
    return netHordeActive() && s_state==NET_STATE_INGAME && !s_round_reset_loading
        && s_phase==NET_PHASE_IN_PROGRESS && netAllPlayersLoaded();
}
uint32_t netGetWorldEpoch(void) { return s_round.world_epoch; }
void netHordeRetry(void) {
    if (!netIsHost() || !netHordeActive() || !gevrHordeDefeated() || s_round_reset_loading) return;
    netLatchRoundSettings(); netBeginRoundReset(true);
}
/*
 * The setup break (owner, 2026-11-24: "the first wave waits for the host";
 * horde_rules.h hordeHoldSetup). Every machine knows it from the Horde
 * snapshot (protocol 29), so a late joiner arrives in it and a new host after
 * a migration inherits it, with START WAVE now its own.
 */
int netHordeSetupBreak(void) {
    return netHordeActive() && hordeInSetup(gevrHordeState());
}
/* The host's map (the LOBBY row, the photos) is not the run's: START restarts on it */
int netHordeRestartPending(void) {
    return netIsHost() && netHordeActive() && s_lobby_state.config.mode == NET_MODE_HORDE &&
        s_lobby_state.config.stage != s_round.config.stage;
}
/* someone in the run to fight a wave: a slot in the game that does not watch */
static bool netHordeSomeonePlays(void) {
    for (int i = 0; i < 4; i++) {
        const bool in = i == s_local_slot || (s_lobby_state.slots[i].connected && s_lobby_state.slots[i].loaded);
        if (in && !s_lobby_state.slots[i].spectator) return true;
    }
    return false;
}
/* (not with every player watching: a wave nobody fights would run on with no end; owner,
 * 2026-12-09, net_coop.c netCoopReviveTick: nobody fighting a wave loses the run) */
int netHordeHostCanStart(void) {
    return netIsHost() && !s_dedicated && netHordeSetupBreak() && s_state == NET_STATE_INGAME &&
        !s_round_reset_loading && netHordeSomeonePlays();
}
/* START WAVE: the first wave in a few seconds, or, with another map chosen,
 * the run again on it (latched as a retry, so it arrives in a new setup break) */
void netHordeHostStart(void) {
    if (!netHordeHostCanStart()) return;
    if (netHordeRestartPending()) { netLatchRoundSettings(); netBeginRoundReset(true); return; }
    gevrHordeStartRun(HORDE_START_TICKS);
}
/*
 * Horde's run is one long round, so the switches deathmatch makes at the next round
 * (netAdmitWatchers, netRetireWatchers) are made during the run itself: a watcher's READY
 * plays beside a teammate, a player's WATCH watches. Owner 2026-12-07: "someone in a match
 * can switch to spectating or join as spectator and then join as teammate to fight
 * together". Only Horde's four player places can play.
 *
 * At once, mid-wave too (owner, 2026-12-08: "if the player goes down. They don't have to
 * wait to get brought back up or for the round to end, to become a spectator, they should
 * be able to quit and become a spectator, at any time, and be able to join at any time.
 * back in"); until then both waited for the wave's end. A downed player who watches is
 * down no more (net_coop.c netCoopReviveTick); one who arrives mid-wave still watches while
 * its stage loads (netJoinStartsSpectating: a load must not pause the waves), then plays.
 * Not after a defeat, nor before the host has the run loaded: those wait for the retry.
 */
static bool netHordeMaySwitch(void) {
    if (s_state != NET_STATE_INGAME || s_round.config.mode != NET_MODE_HORDE || !netHordeActive() ||
        s_round_reset_loading || !s_lobby_state.slots[s_host_slot].loaded) return false;
    return gevrHordeState()->phase != HORDE_DEFEAT;
}
/*
 * Not a way round a revive (owner, 2026-12-08: "We gotta be careful that you can't exploit it by
 * leaving as a spectator and then rejoining. If you're down"): one that went to watch in a wave,
 * down or up (owner, 2026-12-09: no way out of a tight spot either; net_coop.c netCoopLeftDown),
 * plays again only once the wave is over, its READY kept till then.
 *
 * Nor is leaving the game (owner, the same evening: "if they leave the game entirely and then
 * rejoin the match, it will make them wait until the next wave, right?"): the host notes who
 * dropped out in a wave, down or up (owner, 2026-12-09), by name and by address (a name can be changed, an address
 * shared: either holds), and such an arrival watches until the wave is over. The notes go at
 * the wave's end. The host's alone: a client's own hold shows only its own watch's.
 */
#define NET_HORDE_LEFT_DOWN_MAX 8
static struct { char name[32]; char ip[64]; char friend_code[16]; } s_horde_left_down[NET_HORDE_LEFT_DOWN_MAX];
static int s_horde_left_down_count;
/* ICE/WebRTC peers receive recycled virtual addresses 127.100.0.x (net_ice.cpp, web_net_rtc.cpp),
 * not the player's real address: never treat them as peer identity. */
static bool netIsVirtualIceIp(const char *ip) {
    return strncmp(ip, "127.100.0.", 10) == 0 || strncmp(ip, "::ffff:127.100.0.", 17) == 0;
}
static void netSlotAddress(int slot, char *ip, size_t size) {
    ip[0] = '\0';
    if (slot >= 0 && slot < GEVR_MAX_PLAYERS && s_client_peers[slot]) {
        enet_address_get_ip(&s_client_peers[slot]->address, ip, size);
        if (netIsVirtualIceIp(ip)) ip[0] = '\0';
    }
}
/* the host, as a slot drops in a wave: a player in the fight, down or up (owner, 2026-12-09:
 * "quitting the game mid-wave and rejoining gets the same wait"), or one already held, noted */
static void netHordeNoteLeftDown(int slot) {
    if (!netIsHost() || !netHordeActive() || gevrHordeState()->phase != HORDE_WAVE || s_lobby_state.slots[slot].is_bot) return;
    if (s_lobby_state.slots[slot].spectator && !netHordeHeldOut(slot)) return;   /* a watcher all wave long */
    int at = s_horde_left_down_count < NET_HORDE_LEFT_DOWN_MAX ? s_horde_left_down_count++ : NET_HORDE_LEFT_DOWN_MAX - 1;
    snprintf(s_horde_left_down[at].name, sizeof(s_horde_left_down[at].name), "%s", s_lobby_state.slots[slot].name);
    netSlotAddress(slot, s_horde_left_down[at].ip, sizeof(s_horde_left_down[at].ip));
    snprintf(s_horde_left_down[at].friend_code, sizeof(s_horde_left_down[at].friend_code), "%s",
             slot == s_local_slot ? s_local_friend_code : s_slot_friend_code[slot]);
    NET_LOG("%s left the run mid-wave (slot %d, %s%s%s): back only at the wave's end", s_lobby_state.slots[slot].name, slot,
            s_horde_left_down[at].ip[0] ? s_horde_left_down[at].ip : "no address",
            s_horde_left_down[at].friend_code[0] ? ", friend " : "",
            s_horde_left_down[at].friend_code);
}
static bool netHordeRejoinHeld(int slot) {
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS) return false;
    char ip[64];
    netSlotAddress(slot, ip, sizeof(ip));
    const char *fc = slot == s_local_slot ? s_local_friend_code : s_slot_friend_code[slot];
    for (int i = 0; i < s_horde_left_down_count; i++)
        if ((s_horde_left_down[i].name[0] && strcasecmp(s_horde_left_down[i].name, s_lobby_state.slots[slot].name) == 0) ||
            (ip[0] && strcmp(s_horde_left_down[i].ip, ip) == 0) ||
            (fc[0] && strcmp(s_horde_left_down[i].friend_code, fc) == 0)) return true;
    return false;
}
int netHordeHeldOut(int slot) {
    if (!netHordeActive() || gevrHordeState()->phase != HORDE_WAVE) return 0;
    return netCoopLeftDown(slot) || netHordeRejoinHeld(slot);
}
void netHordeAdmitPlayers(void) {
    if (!netIsHost() || !netHordeActive()) return;
    const char *when = gevrHordeState()->phase == HORDE_WAVE ? "mid-wave" : "at a break";
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) if (s_lobby_state.slots[i].watch_next) {
        const bool may=netSlotMayWatch(i);
        s_lobby_state.slots[i].watch_next=0;
        if (!may) continue;
        s_lobby_state.slots[i].spectator=NET_SPECTATOR_PERMANENT;
        s_lobby_state.slots[i].team=NET_TEAM_NONE;
        s_lobby_state.slots[i].ready=0;   /* its READY asks to play again */
        NET_LOG("%s watches the run from now (slot %d, %s)",s_lobby_state.slots[i].name,i,when);
    }
    for (int i=0;i<NET_COOP_MAX_PLAYERS;i++) if(s_lobby_state.slots[i].connected && s_lobby_state.slots[i].loaded) {
        if (s_lobby_state.slots[i].spectator && !netSlotIsPermanentSpectator(i)) {
            if (netHordeHeldOut(i)) continue;   /* left the run mid-wave: at the wave's end */
            s_lobby_state.slots[i].spectator=0;
            NET_LOG("%s has the run loaded and plays from now (slot %d, %s)",s_lobby_state.slots[i].name,i,when);
            netCoopPlayerJoined(i,0);
        } else if (netWatcherWantsIn(i) && !netHordeHeldOut(i)) {
            s_lobby_state.slots[i].spectator=NET_SPECTATOR_NONE;
            s_lobby_state.slots[i].team=NET_TEAM_NONE;
            s_lobby_state.slots[i].eliminated=0;
            NET_LOG("%s stops watching and plays the run from now (slot %d, %s)",s_lobby_state.slots[i].name,i,when);
            netCoopPlayerJoined(i,0);
        }
    }
    netBroadcastLobbyState();
}
/* the host, each poll: an ask is taken at once, and an arrival plays once loaded */
static void netHordeSwitchTick(void) {
    if (s_horde_left_down_count && (!netHordeActive() || gevrHordeState()->phase != HORDE_WAVE)) {
        s_horde_left_down_count = 0;   /* the wave is over: those that left down may play */
        memset(s_horde_left_down, 0, sizeof(s_horde_left_down));
    }
    if (!netIsHost() || !netHordeMaySwitch()) return;
    for (int i=0;i<GEVR_MAX_PLAYERS;i++)
        if (s_lobby_state.slots[i].watch_next || (i<NET_COOP_MAX_PLAYERS && s_lobby_state.slots[i].connected &&
                                                  s_lobby_state.slots[i].loaded &&
                                                  !netHordeHeldOut(i) &&
                                                  (netWatcherWantsIn(i) || (s_lobby_state.slots[i].spectator &&
                                                                            !netSlotIsPermanentSpectator(i))))) {
            netHordeAdmitPlayers();
            return;
        }
}

/* A campaign party lasts through the title stage and its mission menus. */
int netCoopSession(void) {
    return (s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING) && s_round.config.mode == NET_MODE_COOP;
}
int gevrCoopSession(void) { return netCoopSession(); }

int gevrCoopFastReinforcements(void) {
    return netCoopSession() && (s_round.config.fun_flags & NET_COOP_FAST_REINFORCEMENTS) != 0;
}
int gevrDropWeaponEnabled(void) {
    return (netCoopSession() || netHordeActive()) && netDropWeaponRuleActive(s_round.config.mode, s_round.config.drop_weapon);
}

/*
 * The party's tally, for the statistics page (front.c): each player's guard
 * kills and hits as the host counted them. A teammate's hits on the host's
 * guards are the host's to count (net_coop.c coopApplyHit); its shots fired
 * are its own.
 */
#define NET_COOP_TALLY_REGS 6   /* shot_count[1..6]: head, body, limb, gun, hat, object */
static bool s_coop_tally_valid;
static bool s_coop_tally_in[GEVR_MAX_PLAYERS];
static uint16_t s_coop_tally_kills[GEVR_MAX_PLAYERS];
static uint16_t s_coop_tally_hits[GEVR_MAX_PLAYERS][NET_COOP_TALLY_REGS];
static char s_coop_tally_name[GEVR_MAX_PLAYERS][16];

static void netCoopTallyName(int slot) {
    const char *name = netGetSlotName(slot);
    snprintf(s_coop_tally_name[slot], sizeof(s_coop_tally_name[slot]), "%s", name && name[0] ? name : "Player");
}

/* The host: every player's count, as the mission ends */
static void netCoopTallyCollect(void) {
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        const struct player_data *d = &g_playerPlayerData[i];
        s_coop_tally_in[i] = netSlotOccupied(i) && !netSlotIsSpectator(i);
        s_coop_tally_kills[i] = (uint16_t)(d->kill_count < 0 ? 0 : d->kill_count > 0xFFFF ? 0xFFFF : d->kill_count);
        for (int r = 0; r < NET_COOP_TALLY_REGS; r++) {
            s32 v = d->shot_count[r + 1];
            s_coop_tally_hits[i][r] = (uint16_t)(v < 0 ? 0 : v > 0xFFFF ? 0xFFFF : v);
        }
        if (s_coop_tally_in[i]) netCoopTallyName(i);
    }
    s_coop_tally_valid = true;
}

/* Every headset: this player's kills and hits as the host counted them */
static void netCoopTallyApplyLocal(void) {
    int me = s_local_slot;
    if (!s_coop_tally_valid || netIsHost() || me < 0 || me >= GEVR_MAX_PLAYERS) return;
    g_playerPlayerData[me].kill_count = s_coop_tally_kills[me];
    for (int r = 0; r < NET_COOP_TALLY_REGS; r++) g_playerPlayerData[me].shot_count[r + 1] = s_coop_tally_hits[me][r];
}

int gevrCoopTallyCount(void) { return s_coop_tally_valid && netCoopSession() ? GEVR_MAX_PLAYERS : 0; }
int gevrCoopTallyPlayed(int slot) { return s_coop_tally_valid && slot >= 0 && slot < GEVR_MAX_PLAYERS && s_coop_tally_in[slot]; }
int gevrCoopTallyKills(int slot) { return gevrCoopTallyPlayed(slot) ? s_coop_tally_kills[slot] : 0; }
const char *gevrCoopTallyName(int slot) { return gevrCoopTallyPlayed(slot) ? s_coop_tally_name[slot] : ""; }

/*
 * Every headset, back in the menus: the debrief and statistics pages read
 * player one's stats (front.c), on a teammate's headset the host's copy:
 * this headset's own player's take their place.
 */
static void netCoopStatsToPlayerOne(void) {
    int me = s_local_slot;
    if (me <= 0 || me >= GEVR_MAX_PLAYERS) return;
    g_playerPlayerData[0] = g_playerPlayerData[me];
    array_favweapon[0][0] = array_favweapon[me][0];
    array_favweapon[0][1] = array_favweapon[me][1];
}

/*
 * A co-op mission, as the solo game starts one (file.c set_solo_and_ptr_briefing,
 * front.c init_menu0B_runstage) but with a player struct for every slot: the
 * game mode stays GAMEMODE_MULTI, which is what sizes the players
 * (front.c get_selected_num_players, boss.c), and the code that reads two or
 * more players as a deathmatch asks gevrCoopActive() instead.
 */
static void netApplyCoopConfig(const NetMatchConfig *c) {
    extern void init_mp_options_for_scenario(s32 numplayers);
    extern void do_extended_cast_display(s32 arg0);
    extern s32 g_StageNum;
    gevrCoopPrepareSaveFolder();
    s_max_players = NET_COOP_MAX_PLAYERS;
    s_lobby_max_players = NET_COOP_MAX_PLAYERS;
    if (c->stage == NET_COOP_FRONT_STAGE) {
        /*
         * The party's menus: the solo front end on every headset, each player
         * with their own save folder (front.c). The first time in, the folder
         * screen; back from a mission, the debrief its launch chose.
         */
        gamemode = GAMEMODE_SOLO;
        selected_num_players = 1;
        g_StageNum = LEVELID_TITLE;
        if (menu_update == MENU_INVALID && current_menu == MENU_INVALID)
            menu_update = MENU_FILE_SELECT;
        if (menu_update == MENU_MISSION_FAILED)
            netCoopStatsToPlayerOne();
        NET_LOG("co-op config applied: the party's menus");
        return;
    }
    gamemode = GAMEMODE_MULTI;
    selected_num_players = NET_COOP_MAX_PLAYERS;
    s_coop_tally_valid = false;   /* the statistics page's tally is the next end's */
    g_StageNum = c->stage;
    selected_stage = c->stage;
    /* the mission's folder entry (the save's index): the co-op table is in the solo mission order */
    if (netCoopMissionIndexOf(c->stage) >= 0)
        briefingpage = pull_and_display_text_for_folder_a0(netCoopMissionIndexOf(c->stage));
    selected_difficulty = (DIFFICULTY)(c->difficulty < NET_DIFFICULTY_COUNT ? c->difficulty : DIFFICULTY_AGENT);
    lvlSetSelectedDifficulty(selected_difficulty);
    /* back in the menus afterwards, the debrief (Cuba: the cast), as front.c's MENU_RUN_STAGE picks it */
    if (c->stage == NET_COOP_CUBA_STAGE) {
        do_extended_cast_display(TRUE);
        menu_update = MENU_DISPLAY_CAST;
    } else {
        menu_update = MENU_MISSION_FAILED;
    }
    init_mp_options_for_scenario(selected_num_players);
    reset_mp_options_for_scenario(SCENARIO_NORMAL);
    game_length = 0;   /* no time or point limit: the mission ends the round */
    for (int p = 0; p < GEVR_MAX_PLAYERS; p++) {
        player_char[p] = s_round.character[p] < netCharacterCount() ? s_round.character[p] : p;
        player_handicap[p] = 5;   /* normal: the difficulty sets the damage */
    }
    NET_LOG("co-op config applied: mission %s (level %d) difficulty %s",
            c->stage == NET_COOP_CUBA_STAGE ? "Cuba" : netCoopMissionName(netCoopMissionIndexOf(c->stage)),
            c->stage, netDifficultyName(c->difficulty));
}

static void netApplyHordeConfig(const NetMatchConfig *c) {
    extern void init_mp_options_for_scenario(s32 numplayers);
    extern s32 g_StageNum;
    gamemode=GAMEMODE_MULTI; selected_num_players=NET_COOP_MAX_PLAYERS;
    s_max_players=s_lobby_max_players=NET_COOP_MAX_PLAYERS;
    g_StageNum=selected_stage=(s32)netStageLevelId(c->stage);   /* "Your House": its theme */
    selected_difficulty=DIFFICULTY_AGENT; lvlSetSelectedDifficulty(selected_difficulty);
    init_mp_options_for_scenario(selected_num_players); reset_mp_options_for_scenario(SCENARIO_NORMAL);
    game_length=0;
    for (int p=0;p<GEVR_MAX_PLAYERS;p++) {
        player_char[p]=s_round.character[p]<netCharacterCount()?s_round.character[p]:p;
        player_handicap[p]=5;
    }
}

_Static_assert(NET_WEAPON_SET_CUSTOM == MP_WEAPON_SET_CUSTOM, "the custom set's index must agree between net_match.h and mp_weapon.h");

/*
 * Every headset, before each stage load (the launcher's launch, boss.c's
 * round reset): GoldenEye's match globals from the lobby's config. The game
 * reads them at load only (lv.c lvlStageLoad the limits and handicaps,
 * prop.c the weapon pads), never mid-round, so this is the one place they
 * change. The scenario's own rules come first (front.c: YOLT is last one
 * standing, the Golden Gun scenario has its own set), the host's choices after.
 */
void netApplyMatchConfig(void) {
    extern void init_mp_options_for_scenario(s32 numplayers);
    extern s32 g_StageNum;
    const NetMatchConfig *c = &s_round.config;
    /* a new load starts nobody mid-choice (the panel closes with the stage) */
    memset(s_slot_choosing, 0, sizeof(s_slot_choosing));
    if (c->mode == NET_MODE_HORDE) {
        netApplyHordeConfig(c);
        return;
    }
    if (c->mode == NET_MODE_COOP) {
        netApplyCoopConfig(c);
        return;
    }
    if (s_round.lobby) {
        /* the pre-match lobby: the title stage, its own screen (front.c); the match's globals wait for START */
        extern void gevrMatchLobbyArrive(void);
        g_StageNum = LEVELID_TITLE;
        gevrMatchLobbyArrive();
        NET_LOG("config applied: the pre-match lobby");
        return;
    }
    int cap = netConfigSlots(c);

    gamemode = GAMEMODE_MULTI;
    s_max_players = cap;
    s_lobby_max_players = (uint8_t)cap;
    selected_num_players = cap;   /* a slot for every player who may join */
    g_StageNum = (s32)netStageLevelId(c->stage);
    init_mp_options_for_scenario(selected_num_players);
    reset_mp_options_for_scenario((MPSCENARIOS)netGameScenario(c->scenario < netScenarioCount() ? c->scenario : 0));
    if (c->scenario == SCENARIO_YOLT) {
        game_length = 7;   /* last one standing, as reset_mp_options_for_scenario forces */
    } else {
        const int limit = netScenarioLengthCount(c->scenario) - 1;   /* the game's own caps per scenario */
        game_length = c->game_length <= limit ? c->game_length : 2;
    }
    if (netScenarioWeaponSet(c->scenario) >= 0) {   /* the Golden Gun's, Gun Game's empty pads */
        setMPWeaponSet(netScenarioWeaponSet(c->scenario));
    } else {
        if (c->weapon_set == NET_WEAPON_SET_CUSTOM) {
            mpBuildCustomWeaponSet(c->custom_set);
            setMPWeaponSet(MP_WEAPON_SET_CUSTOM);
        } else {
            setMPWeaponSet(c->weapon_set < NET_WEAPON_SET_CUSTOM ? c->weapon_set : 4);
        }
    }
    for (int p = 0; p < GEVR_MAX_PLAYERS; p++) {
        player_char[p] = s_round.character[p] < netCharacterCount() ? s_round.character[p] : p;
        /* each player's own (protocol 29), latched with the round; the match's health otherwise */
        player_handicap[p] = s_round.handicap[p] < netHealthCount() ? s_round.handicap[p] : c->health < netHealthCount() ? c->health : 5;
        if (netScenarioHasTeams(c->scenario)) set_players_team_or_scenario_item_flag(p, s_round.team[p] == NET_TEAM_BLUE ? 1 : 0);
    }
    NET_LOG("config applied: stage %d scenario %d set %d length %d health %d dual %d loadouts %d next %d",
            c->stage, c->scenario, getMPWeaponSet(), game_length, c->health, c->dual_wield, c->loadouts, c->next_round);
    {
        char text[256];   /* the whole match, as Host Options set it (test_host_options.py) */
        netMatchConfigText(c, text, sizeof(text));
        NET_LOG("config applied: %s", text);
    }
}

/* Connected players in the round: a spectator (a late join, watching until
 * the next round) is not in it. */
int netGetPlayingCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].spectator) count++;
    return count;
}

/* The game's player_count online: the humans in the round, not the stage's
 * slots (lv.c's YOLT end, mpmenu.c's Golden Gun bonus); a couch match's: its
 * seated players, not the four it loaded */
int netMpPlayerCount(int fallback) {
    if (!netIsActive() && s_couch_seats > 0) return s_couch_seats;
    return s_state == NET_STATE_INGAME || s_state == NET_STATE_MIGRATING ? netGetPlayingCount() : fallback;
}

bool netSlotIsSpectator(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].spectator != 0;
}

int netPlayerIsSpectator(int slot) { return netIsActive() && netSlotIsSpectator(slot); }
int netPlayerIsPermanentSpectator(int slot) { return netIsActive() && netSlotIsPermanentSpectator(slot); }
int gevrLocalIsPermanentSpectator(void) { return netLocalIsPermanentSpectator() ? 1 : 0; }
int netGetSpectatorCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !netDedicatedSeat(i) &&
            s_lobby_state.slots[i].spectator == NET_SPECTATOR_PERMANENT) count++;
    return count;
}
int netGetLeadSpectatorSlot(void) {
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !netDedicatedSeat(i) &&
            s_lobby_state.slots[i].spectator == NET_SPECTATOR_PERMANENT) return i;
    return -1;
}
bool netLocalIsLeadSpectator(void) {
    return netIsActive() && s_local_slot >= 0 && netGetLeadSpectatorSlot() == s_local_slot;
}
extern s32 gevrSlotOut(s32 slot);   /* bondview2.c: out of the round, dead (S&D, YOLT) */
/* the player in this slot, one of this machine's, watches: for code that runs outside
 * the players' turns (input.c), where the current player is whoever went last (#443) */
int gevrSlotSpectating(int slot) {
    return netSlotIsLocalHuman(slot) && (netSlotIsSpectator(slot) || gevrSlotOut(slot));
}
int gevrSpectating(void) { return gevrSlotSpectating(get_cur_playernum()); }
/* this machine's player watches: a spectator (late or for good), or out of the round
 * (docs/spectator.md): the Diorama, the players, their eyes */
int gevrLocalWatches(void) {
    if (!netIsActive()) return 0;
    if (netSlotIsSpectator(s_local_slot)) return 1;
    /* out of the round: every seat of this machine. A split screen's seat out while
     * another plays follows a player in its own view (net_player_sync.c, per seat); the
     * machine's Diorama, its controls and its hiding of the other side wait for the last */
    const int seats = s_local_count > 0 ? s_local_count : 1;
    for (int seat = 0; seat < seats && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
        const int ls = seat == 0 ? s_local_slot : s_local_slots[seat];
        if (ls < 0 || ls >= GEVR_MAX_PLAYERS || !gevrSlotOut(ls)) return 0;
    }
    return 1;
}
/* two players on opposite sides of a team game in play */
int netSlotsEnemies(int a, int b) {
    if (s_round.config.mode != NET_MODE_DEATHMATCH || !netScenarioHasTeams(s_round.config.scenario)) return 0;
    const int ta = netGetActiveSlotTeam(a), tb = netGetActiveSlotTeam(b);
    return (ta == NET_TEAM_RED || ta == NET_TEAM_BLUE) && (tb == NET_TEAM_RED || tb == NET_TEAM_BLUE) && ta != tb;
}
static int netBotsAtLatch(void);
int netTeamRosterReady(void) {
    if (netModePve(s_lobby_state.config.mode)) return 1;
    uint8_t connected[GEVR_MAX_PLAYERS], team[GEVR_MAX_PLAYERS];
    /* a dedicated server's seat and permanent spectators play on no team */
    /* The humans' sides, and the bots the next round's latch gives them
     * (netUpdateBots(true)): during a match the bots stand still, so a player
     * who left one made a side short at the results, and the START that waited
     * for the sides was the latch that would have filled them (2026-12-03 report,
     * Team 4v4 after a player left). */
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) { connected[i]=netSideHuman(i); team[i]=s_lobby_state.slots[i].team; }
    return netTeamRosterComplete(s_lobby_state.config.scenario, s_lobby_state.config.max_players, GEVR_MAX_PLAYERS, connected, team, netTeamPlacesHeld(), netBotsAtLatch());
}
/* The bots netUpdateBots(true) keeps or adds for the next round: its target,
 * inside the places no human holds */
static int netBotsAtLatch(void) {
    const NetMatchConfig *c = &s_lobby_state.config;
    if (c->mode != NET_MODE_DEATHMATCH || c->bot_mode == NET_BOT_OFF) return 0;
    int slots = netConfigSlots(c), free_places = 0;
    if (slots > GEVR_MAX_PLAYERS) slots = GEVR_MAX_PLAYERS;
    for (int i = 0; i < slots; i++)
        if (i != s_host_slot && (!s_lobby_state.slots[i].connected || s_lobby_state.slots[i].is_bot)) free_places++;
    const int room = netConfigMaxPlayers(c) - netGetHumanPlayerCount();
    int target = c->bot_mode == NET_BOT_FILL || c->bot_count > room ? room : c->bot_count;
    if (target > free_places) target = free_places;
    return target > 0 ? target : 0;
}
/* The places the sides need that watchers hold, and those kept for a guest gone quiet: each
 * takes one of the match's slots, so with every slot needed it leaves a side short */
int netTeamPlacesHeld(void) {
    const NetMatchConfig *c = &s_lobby_state.config;
    if (!netScenarioHasTeams(c->scenario)) return 0;
    int slots = netConfigSlots(c), watchers = 0;
    if (slots > GEVR_MAX_PLAYERS) slots = GEVR_MAX_PLAYERS;
    for (int i = 0; i < slots; i++)
        if (s_lobby_state.slots[i].connected && (netSlotIsPermanentSpectator(i) || s_slot_away[i])) watchers++;
    const int held = netTeamRequiredPlayers(c->scenario, c->max_players) - (slots - watchers);
    return held > 0 ? held : 0;
}
int netGetSlotTeam(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_lobby_state.slots[slot].team : NET_TEAM_NONE; }
/* the team the slot plays on in the round loaded (its lobby team is the next round's) */
int netGetActiveSlotTeam(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_round.team[slot] : NET_TEAM_NONE; }
int netGetSlotPing(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected || s_state == NET_STATE_MIGRATING) return -1;
    if (slot == s_host_slot) return 0;
    if (!netIsHost() && sysGetMicroseconds() - s_lobby_received_us > 5000000) return -1;
    return s_lobby_state.slots[slot].ping_ms == NET_PING_UNKNOWN ? -1 : s_lobby_state.slots[slot].ping_ms;
}
int netVoiceSlotSpectating(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && (s_lobby_state.slots[slot].spectator || s_lobby_state.slots[slot].eliminated);
}
int netVoiceModeForPair(int a, int b) {
    if (a < 0 || b < 0 || a >= GEVR_MAX_PLAYERS || b >= GEVR_MAX_PLAYERS) return NET_VOICE_PROXIMITY;
    if (s_phase != NET_PHASE_IN_PROGRESS || s_match_ended ||
        netVoiceSlotSpectating(a) || netVoiceSlotSpectating(b)) return NET_VOICE_COUCH;
    /* Horde and co-op: everyone is a teammate, and teammates are always heard
     * at full gain, as in team battles. The host's mode is for opponents. */
    if (netModePve(s_round.config.mode)) return NET_VOICE_COUCH;
    return netVoicePairMode(s_round.config.scenario, s_round.config.voice_mode, s_round.team[a], s_round.team[b]);
}
int netVoiceSameGroup(int a, int b) {
    if (a < 0 || b < 0 || a >= GEVR_MAX_PLAYERS || b >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[a].connected || !s_lobby_state.slots[b].connected) return 0;
    return netVoiceGroupsMatch(s_state == NET_STATE_INGAME && s_phase == NET_PHASE_IN_PROGRESS && !s_match_ended,
        s_round.config.scenario, netVoiceSlotSpectating(a), netVoiceSlotSpectating(b), s_round.team[a], s_round.team[b]);
}
int netTeamScore(int team) {
    if (team < 0 || team > 1) return 0;
    if (netCtfScenario()) return s_ctf.captures[team];   /* Capture the flag: the captures alone */
    if (netSndScenario()) return s_snd.wins[team];       /* Search and destroy: the rounds won */
    int points = s_round.departed_score[team];
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) if (netPlayerInRound(i) && s_round.team[i] == team) {
        points += g_playerPlayerData[i].gevr_score_bank;
        for (int j=0;j<GEVR_MAX_PLAYERS;j++) points += netTeamKillPoints(team, s_round.team[j], g_playerPlayerData[i].kill_counts[j]);
    }
    return points;
}
/*
 * The host keeps the sides even (net_rules.h, owner 2026-12-04): every human
 * with no side is placed where there is more room, and a side left with two
 * fewer places than the other (a player left, or watchers came in) gives its
 * latest human over. The lobby's teams are the next round's, so a round in
 * play keeps its own. Each frame of the host's, and at a round's latch.
 */
static bool netBalanceSides(void) {
    const NetMatchConfig *c = &s_lobby_state.config;
    if (!netIsHost() || c->mode != NET_MODE_DEATHMATCH || !netScenarioHasTeams(c->scenario)) return false;
    const int cap0 = netTeamCapacity(c->scenario, c->max_players, 0), cap1 = netTeamCapacity(c->scenario, c->max_players, 1);
    bool changed = false;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!netSideHuman(i) || s_lobby_state.slots[i].team < 2) continue;
        const int side = netTeamBalancedSide(c->scenario, c->max_players, netTeamHumans(0), netTeamHumans(1));
        if (side > 1) break;
        s_lobby_state.slots[i].team = (uint8_t)side;
        NET_LOG("teams: %s (slot %d) placed on %s", s_lobby_state.slots[i].name, i, side ? "blue" : "red");
        changed = true;
    }
    for (int moves = 0; moves < GEVR_MAX_PLAYERS; moves++) {
        const int room0 = cap0 - netTeamHumans(0), room1 = cap1 - netTeamHumans(1);
        const int from = room0 + 2 <= room1 ? 0 : room1 + 2 <= room0 ? 1 : -1;
        if (from < 0) break;
        int mover = -1;
        for (int i = GEVR_MAX_PLAYERS - 1; i >= 0; i--)
            if (netSideHuman(i) && s_lobby_state.slots[i].team == from && (mover < 0 || mover == s_host_slot)) mover = i;
        if (mover < 0) break;
        s_lobby_state.slots[mover].team = (uint8_t)(1 - from);
        s_lobby_state.slots[mover].ready = 0;
        NET_LOG("teams: %s (slot %d) moved to %s: the sides were uneven", s_lobby_state.slots[mover].name, mover,
                from ? "red" : "blue");
        changed = true;
    }
    if (changed) {
        netUpdateBots(false);   /* a bot on a side a human took moves over */
        netBroadcastLobbyState();
    }
    return changed;
}
static bool netSetSlotTeam(int slot, uint8_t team) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected ||
        netSlotIsPermanentSpectator(slot) || team > NET_TEAM_NONE || !netScenarioHasTeams(s_lobby_state.config.scenario)) return false;
    if (s_lobby_state.slots[slot].team == team) return true;
    const int why = netSlotSideChoice(slot, team);
    if (why != NET_SIDE_OK) {
        NET_LOG("teams: %s (slot %d) may not join %s: %s", s_lobby_state.slots[slot].name, slot, team ? "blue" : "red",
                why == NET_SIDE_FULL ? "it is full" : "the sides would be uneven");
        return false;
    }
    s_lobby_state.slots[slot].team = team;
    if (team > 1) netBalanceSides();   /* no side: the game places them */
    s_lobby_state.slots[slot].ready = 0; // Next-round consent never changes the loaded active player.
    netCancelRound();
    netUpdateBots(false);   /* a bot on the side picked moves over */
    netBroadcastLobbyState();
    return true;
}
void netLobbySetTeamSlot(int slot, uint8_t team) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    if (netIsHost()) { netSetSlotTeam(slot, team); return; }
    if (!s_server_peer || team > NET_TEAM_NONE) return;
    u8 raw[9]; struct netbuf buf = { .data=raw, .size=sizeof(raw) };
    netbufStartWrite(&buf); netbufWriteU32(&buf, GEVR_NET_MAGIC); netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_TEAM); netbufWriteU8(&buf, (uint8_t)slot); netbufWriteU8(&buf, team);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}
void netLobbySetTeam(uint8_t team) {
    netLobbySetTeamSlot(s_local_slot, team);
}

/*
 * Per-player health (protocol 29, net_rules.h NET_HANDICAP_*): the host sets
 * anyone's (by_host: marked the host's, always counted; a bot's too), a
 * player their own while the Handicaps rule is on and the host has not set
 * it. Deathmatch only. Like the match's health it is latched with the round
 * (netLatchRoundSettings) and applied at the next load.
 */
static bool netSetSlotHandicap(int slot, int value, bool by_host) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected ||
        s_lobby_state.config.mode != NET_MODE_DEATHMATCH || value < 0 || value > 0xFF) return false;
    if (value != NET_HANDICAP_MATCH) value &= ~NET_HANDICAP_HOST;
    if (!netHandicapValid(value, netHealthCount())) return false;
    if (by_host) {
        if (value != NET_HANDICAP_MATCH) value |= NET_HANDICAP_HOST;
    } else if (s_lobby_state.slots[slot].is_bot ||
               !netHandicapOwnEditable(s_lobby_state.slots[slot].handicap, s_lobby_state.config.handicaps)) {
        return false;
    }
    if (s_lobby_state.slots[slot].handicap == value) return true;
    s_lobby_state.slots[slot].handicap = (uint8_t)value;
    netBroadcastLobbyState();
    return true;
}
int netGetSlotHandicap(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_lobby_state.slots[slot].handicap : NET_HANDICAP_MATCH; }
/* The round's: what the slot plays with now */
int netRoundHandicapIndex(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_round.handicap[slot] < netHealthCount() ? s_round.handicap[slot] : 5; }
/* The player in slot, at this machine, may change their own: the host's own seat always, a
 * player (a guest at the host's screen too) under the rule. The host sets the others' with
 * netHostSetSlotHandicap. */
int netSlotHandicapEditable(int slot) {
    if (!netIsActive() || slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_lobby_state.slots[slot].connected ||
        s_lobby_state.config.mode != NET_MODE_DEATHMATCH) return 0;
    if (netIsHost() && slot == s_local_slot) return 1;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return 0;
    return netHandicapOwnEditable(s_lobby_state.slots[slot].handicap, s_lobby_state.config.handicaps);
}
/* A local seat's own pick: the host's own seat sets it as the host's */
void netLobbySetHandicapSlot(int slot, int value) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || value < 0 || value > 0xFF) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    if (netIsHost()) { netSetSlotHandicap(slot, value, slot == s_local_slot); return; }
    if (!s_server_peer || !netHandicapValid(value, netHealthCount()) || netHandicapIsHosts(value)) return;
    u8 raw[9]; struct netbuf buf = { .data=raw, .size=sizeof(raw) };
    netbufStartWrite(&buf); netbufWriteU32(&buf, GEVR_NET_MAGIC); netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_HANDICAP); netbufWriteU8(&buf, (uint8_t)slot); netbufWriteU8(&buf, (uint8_t)value);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}
/* The host: anyone's, a bot's too */
void netHostSetSlotHandicap(int slot, int value) {
    if (netIsHost()) netSetSlotHandicap(slot, value, true);
}
/*
 * The round's handicaps into the game, for a player who arrived after the
 * load (a drop-in guest, a joiner in a seat a player with their own health
 * left): lv.c reads them at the load only. The owner's machine applies its
 * player's damage (netApplyDamage), so its copy is the one that counts.
 */
static void netSyncRoundHandicaps(void) {
    if (s_state != NET_STATE_INGAME || s_round.config.mode != NET_MODE_DEATHMATCH ||
        netGameScenario(s_round.config.scenario) == SCENARIO_LTK) return;
    for (int p = 0; p < GEVR_MAX_PLAYERS; p++) {
        if (s_round.handicap[p] >= netHealthCount() || player_handicap[p] == s_round.handicap[p]) continue;
        player_handicap[p] = s_round.handicap[p];
        g_playerPlayerData[p].handicap = get_player_mp_handicap(p);
    }
}
/* A player took the slot after the round was latched: theirs from now on */
static void netSlotHandicapJoined(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    s_round.handicap[slot] = (uint8_t)netSlotHandicapIndex(slot);
    netSyncRoundHandicaps();
}

bool netLocalIsSpectator(void) {
    return netIsActive() && netSlotIsSpectator(s_local_slot);
}
bool netLocalIsPermanentSpectator(void) {
    return netIsActive() && netSlotIsPermanentSpectator(s_local_slot);
}

static int netConfigFieldOf(const NetMatchConfig *c, int field);
int gevrNetConfigGet(int field) { return netConfigFieldOf(&s_lobby_state.config, field); }
/* The Practice page's values (gevr_online.c): the config it would play; the stage as its
 * list index, the bots as many as it seats (a team scenario's size caps them) */
int netPracticeValue(int field) {
    const NetMatchConfig c = netPracticeConfig();
    if (field == CFG_STAGE) return netStageIndexOf(c.stage);
    if (field == CFG_BOT_COUNT) return netPracticeBotCount(&c);
    return netConfigFieldOf(&c, field);
}
static int netConfigFieldOf(const NetMatchConfig *c, int field) {
    switch (field) {
    case CFG_STAGE: return c->stage;
    case CFG_SCENARIO: return c->scenario;
    case CFG_WEAPON_SET: return c->weapon_set;
    case CFG_GAME_LENGTH: return c->game_length;
    case CFG_HEALTH: return c->health;
    case CFG_DUAL_WIELD: return c->dual_wield;
    case CFG_LOADOUTS: return c->loadouts;
    case CFG_NEXT_ROUND: return c->next_round;
    case CFG_FRIENDLY_FIRE: return c->friendly_fire;
    case CFG_VOICE_MODE: return c->voice_mode;
    case CFG_FUN_FLAGS: return c->fun_flags;
    case CFG_GUN_SIZE: return c->gun_size;
    case CFG_MAX_PLAYERS: return c->max_players;
    case CFG_FAST_REINFORCEMENTS: return c->mode == NET_MODE_COOP && (c->fun_flags & NET_COOP_FAST_REINFORCEMENTS) != 0;
    case CFG_BOT_MODE: return c->bot_mode;
    case CFG_BOT_COUNT: return c->bot_count;
    case CFG_BOT_DIFFICULTY: return c->bot_difficulty;
    case CFG_MOVEMENT_SPEED: return c->movement_speed;
    case CFG_HANDICAPS: return c->handicaps;
    case CFG_LOBBY: return c->mode == NET_MODE_DEATHMATCH && c->lobby;
    case CFG_WARMUP: return c->mode == NET_MODE_DEATHMATCH ? c->warmup : 0;
    case CFG_HORDE_STAGE: return c->mode == NET_MODE_HORDE ? (int)netStageLevelId(c->stage) : 0;
    case CFG_HORDE_HOUSE: return c->mode == NET_MODE_HORDE && netStageIsHouse(c->stage);
    case CFG_HORDE_START_WAVE: return c->mode == NET_MODE_HORDE ? c->horde_start_wave : 0;
    case CFG_MUSIC: return c->mode == NET_MODE_DEATHMATCH ? c->music : NET_MUSIC_OWN;
    case CFG_FACES: return !c->faces_off;
    case CFG_DROP_WEAPON: return netModePve(c->mode) && c->drop_weapon != 0;
    default: return field >= CFG_CUSTOM0 && field <= CFG_CUSTOM3 ? c->custom_set[field-CFG_CUSTOM0] : 0;
    }
}
/* a scenario's own weapons and length, as the host chooses it */
static void netConfigTakeScenario(NetMatchConfig *c, int value) {
    c->scenario = value;
    if (netScenarioWeaponSet(value) >= 0) c->weapon_set = (uint8_t)netScenarioWeaponSet(value);
    if (value == SCENARIO_LTK) c->weapon_set = 1;
    if (value == SCENARIO_YOLT) c->game_length = 7;
    else if (c->game_length >= netScenarioLengthCount(value)) c->game_length = 2;
}
static int netCycle(int v, int dir, int count) { v += dir; return v < 0 ? count - 1 : v >= count ? 0 : v; }
/* the next map along the list the campaign's cartridge can play in mode (netStagePlayable) */
static int netCycleStage(int idx, int dir, int count, int mode) {
    for (int i = 0; i < count; i++) {
        idx = netCycle(idx, dir, count);
        if (netStagePlayable(netStage(idx)->level_id, mode)) break;
    }
    return idx;
}
/* The Practice page's left and right (gevr_online.c): a choice stepped by the host's
 * rules (a scenario's own weapons and length), saved; whether it changed */
int netPracticeStep(int field, int dir) {
    NetMatchConfig c = netPracticeConfig();
    const NetMatchConfig was = c;
    const int stage = netStageIndexOf(c.stage);
    switch (field) {
    case CFG_STAGE: c.stage = netStage(netCycleStage(stage < 0 ? 0 : stage, dir, netStageCount(), NET_MODE_DEATHMATCH))->level_id; break;
    case CFG_SCENARIO: {
        /* each scenario, and after Normal and Gun Game their Watch (GE32's Watch bots, Watch gun game) */
        extern int VrPracticeCheats;
        const int count = 2 * netScenarioCount();
        int pos = 2 * c.scenario + (netPracticeWatchFor(c.scenario) ? 1 : 0);
        do pos = netCycle(pos, dir, count); while ((pos & 1) && !netScenarioWatchable(pos >> 1));
        netConfigTakeScenario(&c, pos >> 1);
        if (!netValidConfig(&c)) return 0;
        const bool watch_changed = ((VrPracticeCheats & NET_PRACTICE_WATCH) != 0) != ((pos & 1) != 0);
        VrPracticeCheats = (VrPracticeCheats & ~NET_PRACTICE_WATCH) | ((pos & 1) ? NET_PRACTICE_WATCH : 0);
        if (watch_changed && !memcmp(&c, &was, sizeof(c))) return 1;
        break;
    }
    case CFG_WEAPON_SET:
        if (netScenarioWeaponSet(c.scenario) >= 0) return 0;
        c.weapon_set = (uint8_t)netCycle(c.weapon_set, dir, netWeaponSetCount());
        break;
    case CFG_GAME_LENGTH:
        if (c.scenario == SCENARIO_YOLT) return 0;
        c.game_length = (uint8_t)netCycle(c.game_length, dir, netScenarioLengthCount(c.scenario));
        break;
    case CFG_BOT_COUNT: c.bot_count = (uint8_t)(1 + netCycle(c.bot_count - 1, dir, GEVR_MAX_PLAYERS - 1)); break;
    case CFG_BOT_DIFFICULTY: c.bot_difficulty = (uint8_t)netCycle(c.bot_difficulty, dir, NET_BOT_DIFF_COUNT); break;
    case CFG_MUSIC: c.music = (uint8_t)netCycle(c.music, dir, NET_MUSIC_CHOICES); break;
    default: return 0;
    }
    if (!netValidConfig(&c) || !memcmp(&c, &was, sizeof(c))) return 0;
    VrMpStage = c.stage; VrMpScenario = c.scenario; VrMpWeaponSet = c.weapon_set;
    VrMpLength = c.game_length; VrMpBotCount = c.bot_count; VrMpBotDifficulty = c.bot_difficulty;
    {
        extern int VrMpMusic;
        VrMpMusic = c.music;
    }
    return 1;
}
/*
 * The Host Options page (gevr_online.c, docs/in-game-launcher.md step 9): the match hosting
 * starts with, before it is hosted (the pause window's rows change it after). The saved choices
 * (netMatchConfigFromSettings, a deathmatch's whatever the Mode row says), stepped by the host's
 * rules as Practice's page is, and saved. Its own rows beyond Practice's: CFG_BOT_COUNT is the
 * Bots row (0 Off, 1 Fill, 2.. a fixed 1..7), CFG_MAX_PLAYERS the player count (a fixed-size
 * team scenario's own size shown), CFG_CUSTOM0..3 the Custom set's four guns (an item's list
 * position), CFG_HORDE_STAGE Horde's map (its list position).
 */
static NetMatchConfig netHostOptionsConfig(void) {
    extern int VrMpMode;
    const int mode = VrMpMode;
    VrMpMode = NET_MODE_DEATHMATCH;
    NetMatchConfig c = netMatchConfigFromSettings();
    VrMpMode = mode;
    return c;
}
int netHostValue(int field) {
    const NetMatchConfig c = netHostOptionsConfig();
    if (field == CFG_STAGE) return netStageIndexOf(c.stage);
    if (field == CFG_BOT_COUNT) return c.bot_mode == NET_BOT_OFF ? 0 : c.bot_mode == NET_BOT_FILL ? 1 : 1 + c.bot_count;
    if (field == CFG_MAX_PLAYERS) return netConfigMaxPlayers(&c);
    if (field >= CFG_CUSTOM0 && field <= CFG_CUSTOM3) return netItemIndexOf(c.custom_set[field - CFG_CUSTOM0]);
    if (field == CFG_HORDE_STAGE) {
        extern int VrHordeStage;
        const int idx = netStageIndexOf((uint8_t)VrHordeStage);
        return idx >= 0 && idx < netHordeStageCount() ? idx : netStageIndexOf(NET_HORDE_STAGE);
    }
    return netConfigFieldOf(&c, field);
}
int netHostStep(int field, int dir) {
    NetMatchConfig c = netHostOptionsConfig();
    const NetMatchConfig was = c;
    const int stage = netStageIndexOf(c.stage);
    switch (field) {
    case CFG_STAGE: c.stage = netStage(netCycleStage(stage < 0 ? 0 : stage, dir, netStageCount(), NET_MODE_DEATHMATCH))->level_id; break;
    case CFG_SCENARIO: {
        int scenario = c.scenario;
        /* the next scenario the config takes (each is valid on its own; a team one sizes itself) */
        for (int i = 0; i < netScenarioCount(); i++) {
            scenario = netCycle(scenario, dir, netScenarioCount());
            NetMatchConfig t = c;
            netConfigTakeScenario(&t, scenario);
            if (netValidConfig(&t)) { c = t; break; }
        }
        break;
    }
    case CFG_WEAPON_SET:
        if (netScenarioWeaponSet(c.scenario) >= 0) return 0;
        c.weapon_set = (uint8_t)netCycle(c.weapon_set, dir, netWeaponSetCount());
        break;
    case CFG_GAME_LENGTH:
        if (c.scenario == SCENARIO_YOLT) return 0;
        c.game_length = (uint8_t)netCycle(c.game_length, dir, netScenarioLengthCount(c.scenario));
        break;
    case CFG_MUSIC: c.music = (uint8_t)netCycle(c.music, dir, NET_MUSIC_CHOICES); break;
    case CFG_MAX_PLAYERS:
        /* 2v2 .. 4v4: their own size; Capture the flag's and Search and destroy's sides split this count */
        if (netScenarioFixedTeams(c.scenario)) return 0;
        c.max_players = (uint8_t)(2 + netCycle(c.max_players - 2, dir, GEVR_MAX_PLAYERS - 1));
        break;
    case CFG_BOT_COUNT: {
        const int pos = netCycle(c.bot_mode == NET_BOT_OFF ? 0 : c.bot_mode == NET_BOT_FILL ? 1 : 1 + c.bot_count, dir, GEVR_MAX_PLAYERS + 1);
        c.bot_mode = (uint8_t)(pos == 0 ? NET_BOT_OFF : pos == 1 ? NET_BOT_FILL : NET_BOT_FIXED);
        if (pos >= 2) c.bot_count = (uint8_t)(pos - 1);
        break;
    }
    case CFG_BOT_DIFFICULTY:
        if (c.bot_mode == NET_BOT_OFF) return 0;
        c.bot_difficulty = (uint8_t)netCycle(c.bot_difficulty, dir, NET_BOT_DIFF_COUNT);
        break;
    case CFG_CUSTOM0: case CFG_CUSTOM1: case CFG_CUSTOM2: case CFG_CUSTOM3: {
        const int k = field - CFG_CUSTOM0, idx = netItemIndexOf(c.custom_set[k]);
        c.custom_set[k] = netItem(netCycle(idx < 0 ? 0 : idx, dir, netItemCount()))->item;
        break;
    }
    case CFG_HORDE_STAGE: {
        extern int VrHordeStage;
        const int idx = netCycleStage(netHostValue(CFG_HORDE_STAGE), dir, netHordeStageCount(), NET_MODE_HORDE);
        VrHordeStage = (int)netStage(idx)->level_id;
        return 1;
    }
    default: return 0;
    }
    if (!netValidConfig(&c) || !memcmp(&c, &was, sizeof(c))) return 0;
    VrMpStage = c.stage; VrMpScenario = c.scenario; VrMpWeaponSet = c.weapon_set; VrMpLength = c.game_length;
    VrMpMaxPlayers = c.max_players; VrMpBotMode = c.bot_mode; VrMpBotCount = c.bot_count; VrMpBotDifficulty = c.bot_difficulty;
    for (int k = 0; k < 4; k++) VrMpCustom[k] = c.custom_set[k];
    {
        extern int VrMpMusic;
        VrMpMusic = c.music;
    }
    return 1;
}
/*
 * The folder's list and grid pages (gevr_online.c, owner 2026-12-06: "see them all at once and
 * choose"): a choice set straight to a value, by the same rules as the steps above; saved;
 * whether the config took it. Practice's scenario is a position, 2 * scenario + 1 for its
 * Watch (the Scenario row's order); a stage, Horde's map too, is its list index.
 */
int netPracticeScenarioChoices(int *pos, int max) {
    int n = 0;
    for (int s = 0; s < netScenarioCount() && n < max; s++) {
        pos[n++] = 2 * s;
        if (netScenarioWatchable(s) && n < max) pos[n++] = 2 * s + 1;
    }
    return n;
}
const char *netPracticeScenarioPosName(int pos) {
    if (pos & 1) return (pos >> 1) == NET_SCENARIO_GUN_GAME ? "Watch Gun Game" : "Watch Bots";
    return netScenarioName(pos >> 1);
}
int netPracticeScenarioPos(void) {
    const int scenario = netPracticeConfig().scenario;
    return 2 * scenario + (netPracticeWatchFor(scenario) ? 1 : 0);
}
int netPracticeSet(int field, int value) {
    extern int VrPracticeCheats, VrMpMusic;
    NetMatchConfig c = netPracticeConfig();
    int watch = (VrPracticeCheats & NET_PRACTICE_WATCH) != 0;
    switch (field) {
    case CFG_STAGE:
        if (!netStageEligible(value)) return 0;
        c.stage = netStage(value)->level_id;
        break;
    case CFG_SCENARIO:
        if (value < 0 || (value >> 1) >= netScenarioCount() || ((value & 1) && !netScenarioWatchable(value >> 1))) return 0;
        netConfigTakeScenario(&c, value >> 1);
        watch = value & 1;
        break;
    case CFG_WEAPON_SET:
        if (netScenarioWeaponSet(c.scenario) >= 0 || value < 0 || value >= netWeaponSetCount()) return 0;
        c.weapon_set = (uint8_t)value;
        break;
    case CFG_MUSIC:
        if (value < 0 || value >= NET_MUSIC_CHOICES) return 0;
        c.music = (uint8_t)value;
        break;
    default: return 0;
    }
    if (!netValidConfig(&c)) return 0;
    VrPracticeCheats = (VrPracticeCheats & ~NET_PRACTICE_WATCH) | (watch ? NET_PRACTICE_WATCH : 0);
    VrMpStage = c.stage; VrMpScenario = c.scenario; VrMpWeaponSet = c.weapon_set;
    VrMpLength = c.game_length; VrMpBotCount = c.bot_count; VrMpBotDifficulty = c.bot_difficulty;
    VrMpMusic = c.music;
    return 1;
}
int netHostSet(int field, int value) {
    extern int VrMpMusic, VrHordeStage;
    NetMatchConfig c = netHostOptionsConfig();
    switch (field) {
    case CFG_STAGE:
        if (!netStageEligible(value)) return 0;
        c.stage = netStage(value)->level_id;
        break;
    case CFG_SCENARIO: {
        NetMatchConfig t = c;
        if (value < 0 || value >= netScenarioCount()) return 0;
        netConfigTakeScenario(&t, value);
        if (!netValidConfig(&t)) return 0;
        c = t;
        break;
    }
    case CFG_WEAPON_SET:
        if (netScenarioWeaponSet(c.scenario) >= 0 || value < 0 || value >= netWeaponSetCount()) return 0;
        c.weapon_set = (uint8_t)value;
        break;
    case CFG_MUSIC:
        if (value < 0 || value >= NET_MUSIC_CHOICES) return 0;
        c.music = (uint8_t)value;
        break;
    case CFG_HORDE_STAGE:
        if (!netHordeStageEligible(value)) return 0;
        VrHordeStage = (int)netStage(value)->level_id;
        return 1;
    default: return 0;
    }
    if (!netValidConfig(&c)) return 0;
    VrMpStage = c.stage; VrMpScenario = c.scenario; VrMpWeaponSet = c.weapon_set; VrMpLength = c.game_length;
    VrMpMaxPlayers = c.max_players; VrMpBotMode = c.bot_mode; VrMpBotCount = c.bot_count; VrMpBotDifficulty = c.bot_difficulty;
    for (int k = 0; k < 4; k++) VrMpCustom[k] = c.custom_set[k];
    VrMpMusic = c.music;
    return 1;
}
/* the host's match config, one line for the log: what hosting and each load play */
void netMatchConfigText(const NetMatchConfig *c, char *out, int size) {
    if (!c || !out || size <= 0) return;
    if (c->mode != NET_MODE_DEATHMATCH) {
        snprintf(out, (size_t)size, "%s, stage %d, faces %s, drop %s", c->mode == NET_MODE_COOP ? "co-op" : "horde", c->stage,
                 c->faces_off ? "off" : "on", c->drop_weapon ? "on" : "off");
        return;
    }
    snprintf(out, (size_t)size, "%s on %s, %s (%s %s %s %s), %s, players %d, bots %s %d %s, music %d, rules 0x%02x, faces %s",
             netScenarioName(c->scenario), netStageName(netStageIndexOf(c->stage)), netWeaponSetName(c->weapon_set),
             netItemName(c->custom_set[0]), netItemName(c->custom_set[1]), netItemName(c->custom_set[2]), netItemName(c->custom_set[3]),
             netGameLengthName(c->game_length), netConfigMaxPlayers(c), netBotModeName(c->bot_mode), c->bot_count,
             netBotDifficultyName(c->bot_difficulty), c->music, c->fun_flags, c->faces_off ? "off" : "on");
}
/* whether the host's setter takes scenario now: valid, and the party fits its sides (netLobbySetConfig) */
int gevrNetScenarioAccepted(int scenario) {
    if (!netIsHost() || scenario < 0 || scenario > 255) return 0;
    NetMatchConfig c = s_lobby_state.config;
    netConfigTakeScenario(&c, scenario);
    if (!netValidConfig(&c)) return 0;
    for (int i = netConfigSlots(&c); i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot) return 0;
    return netGetHumanPlayerCount() <= netConfigMaxPlayers(&c);
}
void gevrNetConfigSet(int field, int value) {
    if (!netIsHost() || value < 0 || value > 255) return;
    NetMatchConfig c = s_lobby_state.config;
    const int old_max_players = VrMpMaxPlayers, old_bot_mode = VrMpBotMode, old_lobby = VrMpLobby, old_warmup = VrMpWarmup;
    const int old_fun_flags = VrMpFunFlags;
    switch (field) {
    case CFG_STAGE: if (!netStageEligible(value)) return; c.stage = netStage(value)->level_id; break;
    case CFG_SCENARIO: netConfigTakeScenario(&c, value); break;
    case CFG_WEAPON_SET: if (netScenarioWeaponSet(c.scenario) >= 0) return; c.weapon_set = value; break;
    case CFG_GAME_LENGTH: c.game_length = value; break;
    case CFG_HEALTH: c.health = value; break;
    case CFG_DUAL_WIELD: c.dual_wield = value; break;
    case CFG_LOADOUTS: c.loadouts = value; break;
    case CFG_NEXT_ROUND: c.next_round = value; break;
    case CFG_FRIENDLY_FIRE: c.friendly_fire = value; break;
    case CFG_VOICE_MODE: c.voice_mode = value; break;
    case CFG_FUN_FLAGS:
        if (value & ~NET_FUN_MASK) return;
        c.fun_flags = value | (c.mode == NET_MODE_COOP ? c.fun_flags & NET_COOP_FAST_REINFORCEMENTS : 0);
        break;
    case CFG_GUN_SIZE: c.gun_size = value; break;
    case CFG_MAX_PLAYERS: c.max_players = value; break;
    case CFG_FAST_REINFORCEMENTS:
        if (c.mode == NET_MODE_DEATHMATCH || value > 1) return;
        c.fun_flags = (c.fun_flags & ~NET_COOP_FAST_REINFORCEMENTS) | (value ? NET_COOP_FAST_REINFORCEMENTS : 0);
        break;
    case CFG_BOT_MODE: if (!gevrNetBotRowsEditable()) return; c.bot_mode = value; break;
    case CFG_BOT_COUNT: if (!gevrNetBotRowsEditable() || value < 1) return; c.bot_count = value; break;
    case CFG_BOT_DIFFICULTY: if (!gevrNetBotRowsEditable()) return; c.bot_difficulty = value; break;
    case CFG_MOVEMENT_SPEED: c.movement_speed = value; break;
    case CFG_HANDICAPS: if (c.mode != NET_MODE_DEATHMATCH) return; c.handicaps = value; break;
    case CFG_LOBBY: if (c.mode != NET_MODE_DEATHMATCH || value > 1) return; c.lobby = (uint8_t)value; break;
    case CFG_WARMUP: if (c.mode != NET_MODE_DEATHMATCH || value >= NET_WARMUP_RULE_COUNT) return; c.warmup = (uint8_t)value; break;
    /* the next round's (the stage's load picks its track, gevr_mpmusic.c) */
    case CFG_MUSIC: if (c.mode != NET_MODE_DEATHMATCH || value >= NET_MUSIC_CHOICES) return; c.music = (uint8_t)value; break;
    /* the host's Faces rule: every mode, live (gevr_photohead.c reads the lobby's config) */
    case CFG_FACES: if (value > 1) return; c.faces_off = (uint8_t)!value; break;
    /* Co-op & Horde Drop Weapon rule (#409, next protocol): applies live */
    case CFG_DROP_WEAPON:
        if (!netModePve(c.mode) || value > 1) return;
        c.drop_weapon = (uint8_t)value;
        break;
    /* Horde's map (the setter takes its list position, as CFG_STAGE) and first wave:
     * the next run's; a new wave in the setup break applies at once (below) */
    case CFG_HORDE_STAGE: if (c.mode != NET_MODE_HORDE || !netHordeStageEligible(value)) return;
        c.stage = netStage(value)->level_id | (c.stage & NET_STAGE_HOUSE); break;
    /* "Your House" (docs/house-mixed-reality.md): the map above is its theme */
    case CFG_HORDE_HOUSE: if (c.mode != NET_MODE_HORDE || value > 1 || (value && (!gevrHouseLevelAvailable() || !VrHouseWarned))) return;
        c.stage = (uint8_t)(netStageLevelId(c.stage) | (value ? NET_STAGE_HOUSE : 0)); break;
    case CFG_HORDE_START_WAVE:
        if (c.mode != NET_MODE_HORDE || value < 1 || value > NET_HORDE_MAX_START_WAVE) return;
        c.horde_start_wave = (uint8_t)value;
        break;
    default: if (field < CFG_CUSTOM0 || field > CFG_CUSTOM3) return; c.custom_set[field-CFG_CUSTOM0] = value; break;
    }
    if (!netValidConfig(&c)) return;
    netLobbySetConfig(&c);
    c = s_lobby_state.config; // Persist the accepted host settings.
    if (c.mode != NET_MODE_HORDE) {
        VrMpStage=c.stage; VrMpScenario=c.scenario; VrMpWeaponSet=c.weapon_set;
        VrMpLength=c.game_length; VrMpHealth=c.health; VrMpDual=c.dual_wield;
        VrMpLoadouts=c.loadouts; VrMpNextRound=c.next_round; VrMpMaxPlayers=c.max_players;
        VrMpBotMode=c.bot_mode; VrMpBotCount=c.bot_count; VrMpBotDifficulty=c.bot_difficulty;
    }
    if (c.mode == NET_MODE_DEATHMATCH) {
        extern int VrMpMusic;
        VrMpHandicaps=c.handicaps; VrMpLobby=c.lobby; VrMpWarmup=c.warmup; VrMpMusic=c.music;
    }
    if (s_practice) {
        /* Practice's own (netPracticeConfig): the Host page's player count, bots, lobby and warmup stay as they were */
        VrMpMaxPlayers=old_max_players; VrMpBotMode=old_bot_mode; VrMpLobby=old_lobby; VrMpWarmup=old_warmup;
    }
    VrMpVoiceMode=c.voice_mode;
    {
        extern int VrMpFaces;
        VrMpFaces = !c.faces_off;
    }
    if(c.mode==NET_MODE_HORDE) VrHordeFriendlyFire=c.friendly_fire; else VrMpFriendlyFire=c.friendly_fire;
    if (c.mode == NET_MODE_HORDE) {
        VrHordeStage = (int)netStageLevelId(c.stage); VrHordeHouse = netStageIsHouse(c.stage); VrHordeStartWave = c.horde_start_wave;
        /* nothing has started: the run takes the new first wave now (its points with it) */
        if (field == CFG_HORDE_START_WAVE && c.horde_start_wave == value && netHordeSetupBreak() &&
            s_round.config.mode == NET_MODE_HORDE) {
            s_round.config.horde_start_wave = c.horde_start_wave;
            gevrHordeSetStartWave(c.horde_start_wave);
        }
    }
    VrMpFunFlags=c.fun_flags & NET_FUN_MASK; VrMpGunSize=c.gun_size;
    VrMpMovementSpeed=c.movement_speed;
    if (c.mode == NET_MODE_COOP) VrCoopFastReinforcements = (c.fun_flags & NET_COOP_FAST_REINFORCEMENTS) != 0;
    if (netModePve(c.mode)) VrMpDropWeapon = c.drop_weapon != 0;
    if (s_practice) {
        /* the pause window's DK Mode, Paintball, No radar: Practice's Cheats, not the Host page's
         * rules; its Turbo mode and the Scenario row's Watch stay */
        extern int VrPracticeCheats;
        VrPracticeCheats = (VrPracticeCheats & NET_PRACTICE_SAVED & ~NET_PRACTICE_FUN) | (c.fun_flags & NET_PRACTICE_FUN);
        VrMpFunFlags = old_fun_flags;
    }
    for (int k=0;k<4;k++) VrMpCustom[k]=c.custom_set[k];
    vrSettingsSave();
}
int gevrNetSlotIsBot(int slot) { return netSlotIsBot(slot); }
/* A bot's foes: everyone else, or the other side in a team round */
int gevrNetBotFoes(int a, int b) {
    if (a == b || a < 0 || b < 0 || a >= GEVR_MAX_PLAYERS || b >= GEVR_MAX_PLAYERS) return 0;
    /* Catch Oddjob: the hunters are after Oddjob, and he runs from them */
    if (netCatchOddjob() != NET_CATCH_NONE) return a == netCatchOddjob() || b == netCatchOddjob();
    return !netScenarioHasTeams(s_round.config.scenario) || s_round.team[a] != s_round.team[b];
}
int gevrNetBotDifficulty(void) { return s_round.config.bot_difficulty < NET_BOT_DIFF_COUNT ? s_round.config.bot_difficulty : NET_BOT_NORMAL; }
/* Bots change between rounds: the lobby and the warmup, never a round in progress */
int gevrNetBotRowsEditable(void) {
    return netIsHost() && s_lobby_state.config.mode == NET_MODE_DEATHMATCH &&
           !(s_state == NET_STATE_INGAME && s_phase == NET_PHASE_IN_PROGRESS);
}
/* the character a slot's body wears: its own, or Oddjob for the round's Oddjob
 * (Catch Oddjob; the body follows as a changed character does, bondview2.c
 * gevrNetBodyFollowsCharacter) */
int gevrNetSlotChr(int slot) {
    extern int gevrCatchOddjobChr(void);
    if (slot >= 0 && slot == netCatchOddjob() && gevrCatchOddjobChr() >= 0) return gevrCatchOddjobChr();
    return slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_lobby_state.slots[slot].chr_id : 0;
}
/* the slot's look (gevr_look.c); Catch Oddjob's Oddjob wears Oddjob, nothing over him */
int gevrNetSlotLook(int slot, int *outfit, int *head) {
    *outfit = *head = 0;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return 0;
    if (slot == netCatchOddjob()) return 0;
    *outfit = s_lobby_state.slots[slot].outfit;
    *head = s_lobby_state.slots[slot].head;
    return *outfit || *head;
}
/* the slot's hands (gevr_look.c gevrLookHands, #405): 0 Auto */
int gevrNetSlotHands(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_lobby_state.slots[slot].hands : 0;
}
int gevrNetSlotLoadout(int slot, int k) { return slot >= 0 && slot < GEVR_MAX_PLAYERS && k >= 0 && k < 4 ? s_lobby_state.slots[slot].loadout[k] : 0; }
unsigned char gevrNetItemAt(int idx) { return netItem(idx)->item; }

static void netSendMatchStartTo(ENetPeer *peer) {
    u8 raw[256];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netHouseBeforeStart(peer);   /* "Your House": its load needs the host's house first */
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_START_MATCH);
    netbufWriteU8(&buf, 0);
    netWriteRoundSettings(&buf);
    netbufWriteU32(&buf, s_rng_seed);
    netbufWriteU8(&buf, (uint8_t)netGetConnectedPlayerCount());
    netbufWriteU8(&buf, (uint8_t)s_phase);
    if (peer) {
        ENetPacket *packet = enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE);
        enet_peer_send(peer, NET_CHAN_RELIABLE, packet);
    } else {
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    }
}

/* Launch enters warmup. The complete team roster is enforced separately
 * before a real round starts. The host consents by pressing Launch. */
int netSlotReady(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].ready; }
int netSlotLoaded(int slot) { return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].loaded; }
int netLocalReady(void) { return netSlotReady(s_local_slot); }
void gevrNetSetReady(int ready) { netLobbySetReady(ready != 0); }
int netRoundRosterReady(void) { return netLobbyCanLaunch() && netTeamRosterReady(); }
int netGetHostSlot(void) { return s_host_slot; }
int netLobbyCanLaunch(void) {
    if (!netIsHost()) return 0;
    int connected = 0;
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) if (s_lobby_state.slots[i].connected) {
        if (s_lobby_state.slots[i].spectator == NET_SPECTATOR_PERMANENT) continue;
        if (netPlayerWantsOut(i)) continue;   /* watches the next round: no READY to wait for */
        if (s_slot_away[i]) continue;         /* gone quiet (netAwayTick): none will come */
        /* a dedicated server has no host to wait for players' Ready: in its
         * warmup they are playing already, and the round starts by itself */
        if (i >= s_max_players || (i != s_host_slot && !s_lobby_state.slots[i].ready && !s_lobby_state.slots[i].is_bot && !s_dedicated)) return 0;
        connected++;
    }
    return connected > 0;
}
int netLobbyReadyCount(int *humans) {
    int ready = 0, count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        const NetLobbySlot *s = &s_lobby_state.slots[i];
        if (!s->connected || s->is_bot || netSlotIsPermanentSpectator(i) || netPlayerWantsOut(i) || s_slot_away[i]) continue;
        count++;
        /* the host's START is its READY */
        if (s->ready || (i == s_host_slot && !s_dedicated)) ready++;
    }
    if (humans) *humans = count;
    return ready;
}
int netActiveFunFlags(void) { return s_round.config.fun_flags; }
int netActiveLineMode(void) { return netIsActive() && (s_round.config.fun_flags & NET_FUN_LINE) != 0; }
int netActiveGunSize(void) { return s_round.config.gun_size; }
int netActiveMovementSpeed(void) { return s_round.config.movement_speed; }
/* The round's music choice (gevr_mpmusic.c): the level's own outside an online deathmatch */
int netActiveMusic(void) {
    return netIsActive() && s_round.config.mode == NET_MODE_DEATHMATCH && s_round.config.music < NET_MUSIC_CHOICES
         ? s_round.config.music : NET_MUSIC_OWN;
}
/* The round's track, an index into GoldenEye's pool (gevr_mpmusic.c, NET_MUSIC_TRACKS
 * of them), or -1 for the level's own. Random walks the pool by a step the match's
 * seed chooses, a round at a time (the round's epoch counts up from the seed): the
 * same on every machine, never one round's track twice in a row (the pool's size is
 * prime, so any step reaches every track before one comes again; PD's rule only
 * kept the last one out). */
int netActiveMusicTrack(void) {
    const int choice = netActiveMusic();
    if (choice == NET_MUSIC_OWN) return -1;
    if (choice >= NET_MUSIC_FIRST_TRACK) return choice - NET_MUSIC_FIRST_TRACK;
    uint32_t x = s_rng_seed ^ 0x6d757369u;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    const uint64_t round = (uint32_t)(s_round.world_epoch - s_rng_seed);
    const uint64_t step = 1 + (x >> 8) % (NET_MUSIC_TRACKS - 1);
    return (int)((x % NET_MUSIC_TRACKS + round * step) % NET_MUSIC_TRACKS);
}

bool netLobbyHostLaunchMatch(void) {
    if (!netLobbyCanLaunch()) return false;
    
    s_rng_seed = (uint32_t)(sysGetMicroseconds());
    if (s_rng_seed == 0) s_rng_seed = 0x12345678;
    s_round.world_epoch = s_rng_seed;
    
    extern void randomSetSeed(u32);
    randomSetSeed(s_rng_seed);
    
    /* this machine's seats' looks into their slots before the match's state goes out: a
     * mode straight into its stage (Horde) loaded before netPoll's sync, the first
     * spawn in the character's own look and a rebuild a second later */
    netSyncLocalLooks();
    netLatchRoundSettings();
    /* the Lobby rule: the party gathers on the title stage first (docs/match-lobby.md) */
    s_round.lobby = netLobbyRule(&s_round.config);
    /*
     * No votes yet. The ballots are zero from the start, and zero is a vote
     * for the first stage and set: the warmup join's countdown tallied
     * "Facility, Power Weapons" from every connected slot and the match
     * left the host's Bunker II for it (playtest 2026-09-30, "round
     * settings ... ballot stage 0 set 4").
     */
    netClearVotes(-1);
    s_lobby_open = false;
    /* a co-op mission is under way from the load: the party plays as it arrives (#94) */
    s_phase = netModePve(s_round.config.mode) ? NET_PHASE_IN_PROGRESS : NET_PHASE_WARMUP;
    netSendMatchStartTo(NULL);
    s_state = NET_STATE_INGAME;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected) s_lobby_state.slots[i].loaded = 0;
    NET_LOG("Match launched! Stage: %d, Players: %d, Seed: 0x%08X%s", s_lobby_state.config.stage, netGetConnectedPlayerCount(), s_rng_seed,
            s_round.lobby ? " (the pre-match lobby first)" : "");
    return true;
}

/* An owned player's move: the local player's, or the host's bot's */
_Static_assert(NET_PLAYER_STATE_BYTES + 128 <= NET_PLAYER_STATE_BUF, "a player state keeps headroom in its send buffer");
void netSendOwnedMove(int slot, const struct netplayermove *input) {
    if(!netSlotOwned(slot) || !s_combat_epoch)return;
    struct netplayermove local=*input;local.epoch=s_combat_epoch;local.life_id=s_hit_life[slot];
    local.clock_us=sysGetMicroseconds();
    if(local.dead && !s_local_death_us[slot])s_local_death_us[slot]=local.clock_us;
    local.death_us=local.dead?s_local_death_us[slot]:0;
    const struct netplayermove *move=&local;
    if (netIsHost()) netObserveHitMove(slot,move);
    if (s_state != NET_STATE_INGAME || netSlotIsSpectator(slot)) return;
    
    u8 raw[NET_PLAYER_STATE_BUF];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_PLAYER_STATE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWritePlayerMove(&buf, move);

    netBroadcastBuf(&buf, NET_CHAN_PLAYER_STATE, ENET_PACKET_FLAG_UNSEQUENCED, NULL);
}
void netSendLocalPlayerMove(const struct netplayermove *input) { netSendOwnedMove(s_local_slot, input); }

void netSendLocalPlayerState(const NetMsgPlayerState *state) {
    if (s_state != NET_STATE_INGAME || s_local_slot < 0 || netLocalIsSpectator()) return;
    
    struct netplayermove m;
    memset(&m, 0, sizeof(m));
    m.tick = state->sequence;
    m.ucmd = state->is_firing ? UCMD_FIRE : 0;
    if (state->stance == 1) m.ucmd |= UCMD_DUCK;
    m.angles[0] = state->head_yaw;
    m.angles[1] = state->head_pitch;
    m.weaponnum = state->weapon_id;
    m.crouchpos = state->stance;
    m.pos.x = state->pos_x;
    m.pos.y = state->pos_y;
    m.pos.z = state->pos_z;
    m.handpos.x = state->hand_x;
    m.handpos.y = state->hand_y;
    m.handpos.z = state->hand_z;
    m.handrot.x = state->hand_pitch;
    m.handrot.y = state->hand_yaw;
    m.handrot.z = state->hand_roll;
    
    netSendLocalPlayerMove(&m);
}

const struct netplayermove *netGetRemotePlayerMove(int slot_id) {
    if (slot_id < 0 || slot_id >= GEVR_MAX_PLAYERS) return NULL;
    return &s_remote_moves[slot_id];
}

void netRemoteMovePlayed(int slot_id) {
    if (slot_id >= 0 && slot_id < GEVR_MAX_PLAYERS) s_remote_move_played[slot_id] = true;
}

int netGetAvatarPose(int slot,GevrAvatarPose *pose,float weight[3]) {
    if(!netIsActive() || !netIsRemotePlayerActive(slot) || netSlotIsBot(slot) ||
       s_remote_moves[slot].dead)return 0;
    return gevrPoseSample(&s_avatar_history[slot],sysGetMicroseconds(),pose,weight);
}

const NetMsgPlayerState *netGetRemotePlayerState(int slot_id) {
    if (slot_id < 0 || slot_id >= GEVR_MAX_PLAYERS) return NULL;
    return &s_remote_players[slot_id];
}

bool netIsRemotePlayerActive(int slot_id) {
    if (slot_id < 0 || slot_id >= GEVR_MAX_PLAYERS || netSlotOwned(slot_id)) return false;
    return s_remote_active[slot_id];
}

/* The remote player's right gun barrel in world space, when its owner aims
 * from a tracked controller (bondview2.c gevrStereoShot for a copy). */
int netRemoteWeapon(int slot, int hand) {
    if (!netIsRemotePlayerActive(slot) || !netSlotOccupied(slot) || hand < 0 || hand > 1) return ITEM_UNARMED;
    if (hand == GUNLEFT && !netActiveDualWield()) return ITEM_UNARMED;
    int item = hand == GUNLEFT ? s_remote_moves[slot].weaponnum_left : s_remote_moves[slot].weaponnum;
    return item >= ITEM_UNARMED && item < ITEM_IDS_MAX ? item : ITEM_UNARMED;
}
int netRemoteTrigger(int slot, int hand) {
    return netIsRemotePlayerActive(slot) && netSlotOccupied(slot) && hand >= 0 && hand <= 1 &&
           (hand != GUNLEFT || netActiveDualWield()) &&
           (s_remote_moves[slot].ucmd & (hand == GUNLEFT ? UCMD_FIRE_LEFT : UCMD_FIRE)) != 0;
}
int netGetRemoteAim(int slot_id, int hand, coord3d *origin, coord3d *dir) {
    if (!netIsRemotePlayerActive(slot_id) || hand < 0 || hand > 1 || !origin || !dir) return 0;
    const struct netplayermove *m = &s_remote_moves[slot_id];
    if (!(m->ucmd & (hand == GUNLEFT ? UCMD_AIMVALID_LEFT : UCMD_AIMVALID))) return 0;
    const coord3d *aim = hand == GUNLEFT ? &m->aimdir_l : &m->aimdir;
    const coord3d *pos = hand == GUNLEFT ? &m->aimorigin_l : &m->aimorigin;
    float len = sqrtf(aim->x * aim->x + aim->y * aim->y + aim->z * aim->z);
    if (!(len > 0.0001f) || !isfinite(len) || !isfinite(pos->x) || !isfinite(pos->y) || !isfinite(pos->z)) return 0;
    *origin = *pos;
    dir->x = aim->x / len; dir->y = aim->y / len; dir->z = aim->z / len;
    return 1;
}

static bool netExplosiveWeapon(int weapon)
{
    return weapon==ITEM_GRENADE || weapon==ITEM_GRENADELAUNCH || weapon==ITEM_ROCKETLAUNCH
        || weapon==ITEM_PROXIMITYMINE || weapon==ITEM_TIMEDMINE || weapon==ITEM_REMOTEMINE || weapon==ITEM_TANKSHELLS;
}
static bool netHitReportAllowed(int shooter,const NetHitReport *h,unsigned uncertainty)
{
    if (!netIsHost() || s_state!=NET_STATE_INGAME || s_round_reset_loading || s_match_ended
        || (s_phase!=NET_PHASE_IN_PROGRESS && s_phase!=NET_PHASE_WARMUP)
        || !netSlotOccupied(shooter) || !netSlotOccupied(h->target)
        || h->epoch!=s_combat_epoch || h->shooter_life!=s_hit_life[shooter] || h->target_life!=s_hit_life[h->target]
        || !h->hit_id || !h->shot_id || h->weapon>=ITEM_IDS_MAX || !isfinite(h->damage) || h->damage<=0
        || !isfinite(h->hx) || !isfinite(h->hy) || !isfinite(h->hz)
        || !netShotTimeValid(h->shot_us,sysGetMicroseconds(),uncertainty) || !netDamageAllowed(shooter,h->target))return false;
    struct player *pl=g_playerPointers[shooter];
    if(netSlotOwned(shooter) && pl && pl->bonddead && !s_hit_death_us[shooter])s_hit_death_us[shooter]=sysGetMicroseconds();
    /* Blast time is impact time; a grenade thrown before death remains dangerous. */
    return netExplosiveWeapon(h->weapon) || netShotTradeValid(h->shot_us,s_hit_death_us[shooter],uncertainty);
}
static void netProcessHitReport(int shooter,const NetHitReport *h,unsigned uncertainty)
{
    if(!netHitReportAllowed(shooter,h,uncertainty))return;
    NET_LOG("Hit: P%d life %u shot %u hit %u -> P%d life %u age %lluus",shooter+1,h->shooter_life,h->shot_id,h->hit_id,h->target+1,h->target_life,
        (unsigned long long)(sysGetMicroseconds()>h->shot_us?sysGetMicroseconds()-h->shot_us:0));
    u8 raw[128];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);
    netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_DAMAGE_EVENT);netbufWriteU8(&b,(uint8_t)shooter);
    netbufWriteHitReport(&b,h);
    netBroadcastBuf(&b,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
    if(g_playerPointers[h->target])netApplyDamage(h->target,shooter,h->weapon,h->damage,h->hx,h->hz);
}
static bool netAcceptHit(int shooter,NetHitReport *h,unsigned *uncertainty)
{
    if(shooter<0 || shooter>=GEVR_MAX_PLAYERS)return false;
    uint64_t mapped;
    if(!netMapShotTime(shooter,h->shot_us,&mapped,uncertainty))return false;
    h->shot_us=mapped;
    if(!netHitReportAllowed(shooter,h,*uncertainty)
        || (s_last_hit_id[shooter] && (int32_t)(h->hit_id-s_last_hit_id[shooter])<=0))return false;
    s_last_hit_id[shooter]=h->hit_id;
    if(h->shot_us>sysGetMicroseconds())h->shot_us=sysGetMicroseconds();
    return true;
}
static void netReceiveHitReport(int shooter,struct netbuf *b)
{
    NetHitReport h;unsigned uncertainty;
    if(netbufReadHitReport(b,&h) && !netbufReadLeft(b) && netAcceptHit(shooter,&h,&uncertainty))
        netProcessHitReport(shooter,&h,uncertainty);
}
static void netExecuteHostHit(QueuedHostHit *hit)
{
    if(!hit->active)return;
    hit->active=false;netProcessHitReport(hit->shooter,&hit->report,0);
}
static void netQueueHostHit(int shooter,NetHitReport h)
{
    unsigned uncertainty;
    if(!netAcceptHit(shooter,&h,&uncertainty))return;
    unsigned delay=netGetSlotHostDelayMs(h.target);
    if(!delay) {netProcessHitReport(shooter,&h,0);return;}
    int free_slot=-1,oldest=0;
    for(int n=0;n<NET_HOST_HIT_CAPACITY;n++) {
        int i=(s_host_hit_cursor+n)%NET_HOST_HIT_CAPACITY;
        if(!s_host_hits[i].active) {free_slot=i;break;}
        if(s_host_hits[i].order<s_host_hits[oldest].order)oldest=i;
    }
    if(free_slot<0) {
        if(!s_hit_overflow_warned) {NET_LOG("Host hit queue full: dispatching oldest early");s_hit_overflow_warned=true;}
        netExecuteHostHit(&s_host_hits[oldest]);free_slot=oldest;
    }
    s_host_hit_cursor=(free_slot+1)%NET_HOST_HIT_CAPACITY;
    s_host_hits[free_slot]=(QueuedHostHit){true,(uint8_t)shooter,netHostBaseDelayMs(h.target),sysGetMicroseconds(),++s_hit_order,h};
}
static void netDrainHostHits(void)
{
    if(s_state!=NET_STATE_INGAME) {netClearHostHits();return;}
    if(!netIsHost()) return;
    uint64_t now=sysGetMicroseconds();unsigned cap;int on=netGetHostEqualization(&cap);
    for(;;) {
        int next=-1;uint64_t first=UINT64_MAX;
        for(int i=0;i<NET_HOST_HIT_CAPACITY;i++)if(s_host_hits[i].active) {
            unsigned delay=on?(s_host_hits[i].delay_ms<cap?s_host_hits[i].delay_ms:cap):0;
            uint64_t due=s_host_hits[i].queued_us+(uint64_t)delay*1000;
            if(due<=now && (next<0 || due<first || (due==first && s_host_hits[i].order<s_host_hits[next].order))) {next=i;first=due;}
        }
        if(next<0)break;
        netExecuteHostHit(&s_host_hits[next]);
    }
}
void netBeginLocalShot(void)
{
    int slot=netActingSlot();
    if(!s_combat_epoch || slot<0)return;
    if(!++s_local_shot_id[slot])++s_local_shot_id[slot];
    s_local_shot[slot]=(NetHitReport){.epoch=s_combat_epoch,.shot_us=sysGetMicroseconds(),.shooter_life=s_hit_life[slot],.shot_id=s_local_shot_id[slot]};
    s_local_shot_active[slot]=true;
}
void netEndLocalShot(void) {int slot=netActingSlot();if(slot>=0)s_local_shot_active[slot]=false;}
static NetHitReport netMakeLocalHit(int slot,uint8_t target,uint8_t weapon,uint8_t part,float hx,float hy,float hz,float damage)
{
    NetHitReport h=s_local_shot[slot];
    if(!s_local_shot_active[slot] || netExplosiveWeapon(weapon)) {
        if(!++s_local_shot_id[slot])++s_local_shot_id[slot];
        h=(NetHitReport){.epoch=s_combat_epoch,.shot_us=sysGetMicroseconds(),.shooter_life=s_hit_life[slot],.shot_id=s_local_shot_id[slot]};
    }
    if(!++s_local_hit_id[slot])++s_local_hit_id[slot];
    h.hit_id=s_local_hit_id[slot];h.target=target;h.target_life=target<GEVR_MAX_PLAYERS?s_hit_life[target]:0;
    h.weapon=weapon;h.part=part;h.hx=hx;h.hy=hy;h.hz=hz;h.damage=damage;
    return h;
}
void netSendWorldHitReport(uint8_t target,uint8_t weapon,float x,float y,float z,float damage)
{
    if(s_state!=NET_STATE_INGAME || !netIsHost() || target>=GEVR_MAX_PLAYERS)return;
    NetHitReport h=netMakeLocalHit(s_local_slot,target,weapon,0,x,y,z,damage);
    h.shooter_life=s_hit_life[target];
    /* Environmental blasts have no remote clock or player attacker. */
    netProcessHitReport(target,&h,0);
}
/* An owned player's hit on another player: a bot's (the host) or the local player's */
void netSendHitReportAs(int shooter,uint8_t target,uint8_t weapon,uint8_t part,float x,float y,float z,float damage)
{
    if(s_state!=NET_STATE_INGAME || !s_combat_epoch || !netSlotOwned(shooter))return;
    NetHitReport h=netMakeLocalHit(shooter,target,weapon,part,x,y,z,damage);
    if(netIsHost()) {netQueueHostHit(shooter,h);return;}
    u8 raw[128];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);
    netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_HIT_REPORT);netbufWriteU8(&b,(uint8_t)shooter);netbufWriteHitReport(&b,&h);
    netBroadcastBuf(&b,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
}
/* The player ticking now, when it is owned */
void netSendHitReport(uint8_t target,uint8_t weapon,uint8_t part,float x,float y,float z,float damage)
{
    int slot=netActingSlot();
    if(slot>=0) netSendHitReportAs(slot,target,weapon,part,x,y,z,damage);
}
static uint32_t netNextLife(uint32_t life) {return life==UINT32_MAX?1:life+1;}
static bool netAcceptRespawn(int slot,uint64_t epoch,uint32_t previous,uint32_t next)
{
    if(slot<0 || slot>=GEVR_MAX_PLAYERS || epoch!=s_combat_epoch || previous!=s_hit_life[slot] || next!=netNextLife(previous))return false;
    netInvalidateHitSlot(slot);s_hit_life[slot]=next;return true;
}
void netSendRespawnEvent(uint8_t pad_index,float theta)
{
    int slot=netActingSlot();
    if(s_state!=NET_STATE_INGAME || slot<0 || !s_combat_epoch || pad_index>=startpadcount)return;
    uint32_t previous=s_hit_life[slot],next=netNextLife(previous);
    netAcceptRespawn(slot,s_combat_epoch,previous,next);
    u8 raw[40];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);
    netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_RESPAWN);netbufWriteU8(&b,(uint8_t)slot);
    netbufWriteU8(&b,pad_index);netbufWriteF32(&b,theta);netbufWriteU64(&b,s_combat_epoch);
    netbufWriteU32(&b,previous);netbufWriteU32(&b,next);
    netBroadcastBuf(&b,NET_CHAN_RELIABLE,ENET_PACKET_FLAG_RELIABLE,NULL);
}

void netSendFireEvent(uint8_t weapon_id) {
    int slot = netActingSlot();
    if (s_state != NET_STATE_INGAME || slot < 0) return;
    
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_FIRE_EVENT);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, weapon_id);
    
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

/* gun.c gevrNetProjectile: the local player's thrown or launched projectile */
void netSendProjectile(s32 kind, s32 hand, s32 item, const coord3d *pos, const coord3d *vel,
                       const f32 *rot9, const coord3d *extra, s32 cooktimer) {
    int slot = netActingSlot();
    if (s_state != NET_STATE_INGAME || slot < 0 || !pos || !vel || !rot9) return;

    u8 raw[128];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    coord3d zero = { 0 };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_PROJECTILE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, (uint8_t)kind);
    netbufWriteU8(&buf, (uint8_t)hand);
    netbufWriteU8(&buf, (uint8_t)item);
    netbufWriteU32(&buf, (uint32_t)cooktimer);
    netbufWriteCoord(&buf, pos);
    netbufWriteCoord(&buf, vel);
    for (int i = 0; i < 9; i++) netbufWriteF32(&buf, rot9[i]);
    netbufWriteCoord(&buf, extra ? extra : &zero);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("projectile tx: kind %d item %d at %.0f,%.0f,%.0f", (int)kind, (int)item, pos->x, pos->y, pos->z);
}

/*
 * gevr_forcepull.c: what the local player's pull, catch or throw does
 * (NET_MSG_FORCE_PULL, docs/force-pull.md "Online"). A setup object goes by
 * its index; a dropped gun or a grenade (the per-headset pools) by its item
 * and where it is, each peer finding its own copy.
 */
void netSendForcePull(s32 phase, s32 hand, ObjectRecord *obj, s32 type, s32 item, s32 aux, s32 guard,
                      const f32 *pos, const f32 *vel, f32 dur, s32 timer) {
    int slot = netActingSlot();
    if (s_state != NET_STATE_INGAME || slot < 0 || netSlotIsSpectator(slot)) return;
    NetForcePull fp = {0};
    int index = netObjectIndex(obj);
    fp.phase = (uint8_t)phase;
    fp.hand = hand ? 1 : 0;
    fp.type = (uint8_t)(obj ? obj->type : type);
    fp.item = item >= 0 && item < ITEM_IDS_MAX ? (uint8_t)item : 0xFF;
    fp.index = index >= 0 && index < 0x8000 ? (uint16_t)index : GEVR_PULL_NET_NONE;
    fp.guard = guard >= 0 && guard < 0xFFFF ? (uint16_t)guard : GEVR_PULL_NET_NONE;
    fp.aux = (uint8_t)aux;
    if (pos) { fp.pos.x = pos[0]; fp.pos.y = pos[1]; fp.pos.z = pos[2]; }
    if (vel) { fp.vel.x = vel[0]; fp.vel.y = vel[1]; fp.vel.z = vel[2]; }
    fp.dur = isfinite(dur) && dur > 0.0f ? fminf(dur, 2.0f) : 0.0f;
    fp.timer = timer < -1 ? -1 : timer;

    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_FORCE_PULL);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteForcePull(&buf, &fp);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("pull tx: phase %d hand %d index 0x%04x type %d item %d aux %d", phase, fp.hand, fp.index, fp.type, fp.item, aux);
}

/* The host: a second claim on a pickup another pull has; only the claimant hears */
static void netSendForcePullRefused(int claimant, const NetForcePull *claim) {
    if (!netIsHost() || claimant < 0 || claimant >= GEVR_MAX_PLAYERS || !s_client_peers[claimant]) return;
    NetForcePull fp = *claim;
    fp.phase = GEVR_PULL_NET_REFUSED;
    fp.aux = (uint8_t)claimant;
    u8 raw[64];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_FORCE_PULL);
    netbufWriteU8(&buf, (uint8_t)(s_local_slot >= 0 ? s_local_slot : 0xFF));
    netbufWriteForcePull(&buf, &fp);
    if (buf.error) return;
    ENetPacket *packet = enet_packet_create(raw, buf.wp, ENET_PACKET_FLAG_RELIABLE);
    enet_peer_send(s_client_peers[claimant], NET_CHAN_RELIABLE, packet);
    NET_LOG("pull refused: slot %d index 0x%04x", claimant, fp.index);
}

/* explosion.c explosionCreate: a damaging explosion an owned player caused
 * (the local player, or the host's bot); -1 is the world's, sent as the host's */
void netSendExplosionAs(s32 owner, s32 type, const coord3d *pos, const u8 *rooms, s32 ground, s32 flag8) {
    int slot = owner < 0 ? s_local_slot : owner;
    if (s_state != NET_STATE_INGAME || !netSlotOwned(slot) || !pos) return;

    u8 raw[48];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_EXPLOSION);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, (uint8_t)type);
    netbufWriteU8(&buf, rooms ? rooms[0] : 0xff);
    netbufWriteU8(&buf, (uint8_t)((ground ? 1 : 0) | (flag8 ? 2 : 0) |
        (owner < 0 && netCoopActive() && netIsHost() ? 4 : 0)));
    netbufWriteCoord(&buf, pos);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    NET_LOG("explosion tx: type %d at %.0f,%.0f,%.0f", (int)type, pos->x, pos->y, pos->z);
}
void netSendExplosion(s32 type, const coord3d *pos, const u8 *rooms, s32 ground, s32 flag8) {
    netSendExplosionAs(-1, type, pos, rooms, ground, flag8);
}

/* A world event from player slot: sent by that player's own headset, relayed
 * by the host, applied only while the level's players are live. */
static bool netAcceptPlayerEvent(ENetPeer *peer, int slot) {
    if (s_state != NET_STATE_INGAME || slot < 0 || slot >= s_max_players || slot == s_local_slot ||
        netSlotIsLocalHuman(slot) || !s_lobby_state.slots[slot].connected) return false;
    if (netIsHost()) {
        if (slot == s_host_slot || !netPeerOwnsSlot(peer, slot)) return false;
    } else if (peer != s_server_peer) {
        return false;
    }
    return true;
}

static bool netCoordFinite(const coord3d *c) {
    return isfinite(c->x) && isfinite(c->y) && isfinite(c->z) &&
           fabsf(c->x) < 1.0e6f && fabsf(c->y) < 1.0e6f && fabsf(c->z) < 1.0e6f;
}

/* Whether any slot owned by peer shares a voice group with sender_slot. */
static bool netPeerVoiceSameGroup(const ENetPeer *peer, int sender_slot) {
    uint32_t mask = netPeerSlotMask(peer);
    for (int j = 0; j < GEVR_MAX_PLAYERS; j++) {
        if ((mask & (1u << j)) && s_client_peers[j] == peer && netVoiceSameGroup(j, sender_slot))
            return true;
    }
    return false;
}

void netSendVoipChunk(uint32_t sequence, const uint8_t *opus_data, uint16_t size) {
    if ((s_state != NET_STATE_INGAME && s_state != NET_STATE_HOSTING_LOBBY &&
         s_state != NET_STATE_CLIENT_LOBBY) || s_local_slot < 0 || !opus_data ||
        size == 0 || size > GEVR_VOIP_MAX_BYTES) return;
    
    u8 raw[256];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_VOIP_FRAME);
    netbufWriteU8(&buf, (uint8_t)s_local_slot);
    netbufWriteU32(&buf, sequence);
    netbufWriteU16(&buf, size);
    netbufWriteData(&buf, opus_data, size);
    
    if (netIsHost()) {
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            ENetPeer *peer = s_client_peers[i];
            if (peer && !netPeerSeenBefore(i, peer) && netPeerVoiceSameGroup(peer, s_local_slot))
                enet_peer_send(peer, NET_CHAN_VOIP, enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_UNSEQUENCED));
        }
    } else netBroadcastBuf(&buf, NET_CHAN_VOIP, ENET_PACKET_FLAG_UNSEQUENCED, NULL);
}

static void netReceiveDamageEvent(ENetPeer *peer,int slot,struct netbuf *b)
{
    NetHitReport h;
    if(!netIsHost() && peer==s_server_peer && s_state==NET_STATE_INGAME
        && (s_phase==NET_PHASE_IN_PROGRESS || s_phase==NET_PHASE_WARMUP)
        && slot>=0 && slot<GEVR_MAX_PLAYERS && netbufReadHitReport(b,&h) && !netbufReadLeft(b)
        && h.epoch==s_combat_epoch && h.target_life==s_hit_life[h.target]
        && netSlotOccupied(h.target) && g_playerPointers[h.target])
        netApplyDamage(h.target,slot,h.weapon,h.damage,h.hx,h.hz);

}
static void netReceiveRespawn(ENetPeer *peer,int slot,struct netbuf *b,const u8 *data,size_t size)
{
    if (netSlotIsSpectator(slot)) return;
    uint8_t pad_index = netbufReadU8(b);
    float theta = netbufReadF32(b);
    uint64_t epoch=netbufReadU64(b);uint32_t previous_life=netbufReadU32(b),next_life=netbufReadU32(b);
    /* Applied whether or not this headset saw the player die: the
     * respawn resets health, armour and position, so it also brings
     * a copy that drifted back in line with its owner. */
    if (s_state != NET_STATE_INGAME || b->error || netbufReadLeft(b) || !isfinite(theta) ||
        slot < 0 || slot >= GEVR_MAX_PLAYERS || slot == s_local_slot || netSlotIsLocalHuman(slot) ||
        pad_index >= startpadcount || g_playerPointers[slot] == NULL ||
        g_playerPointers[slot]->prop == NULL) return;
    if (netIsHost()) {
        if (slot == s_host_slot || !netPeerOwnsSlot(peer, slot)) return;
    } else if (peer != s_server_peer) {
        return;
    }

    s32 prev = get_cur_playernum();
    if(!netAcceptRespawn(slot,epoch,previous_life,next_life))return;
    set_cur_player(slot);
    mp_respawn_handler_net(pad_index, theta);
    s_remote_moves[slot].pos = g_playerPointers[slot]->prop->pos;
    s_remote_moves[slot].angles[0] = theta;
    /* A transform from the old life must not restore death or health. */
    s_remote_moves[slot].epoch = epoch;
    s_remote_moves[slot].life_id = next_life;
    s_remote_moves[slot].death_us = 0;
    s_remote_moves[slot].dead = 0;
    s_remote_moves[slot].health = g_playerPointers[slot]->bondhealth;
    s_remote_moves[slot].armour = g_playerPointers[slot]->bondarmour;
    s_remote_active[slot] = false;
    set_cur_player(prev);

    if (netIsHost()) {
        netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
    }

}

/*
 * A joiner's slot (HELLO). A player back after a host migration names its
 * slot, kept for it (s_slot_grace_us); otherwise the first free one. Slot 0
 * is the first host's: after a migration it stays empty. With every place
 * taken a bot gives its own up, in any phase: the joiner drops in at once,
 * on the bot's side. -1: full.
 */
/* A joiner who took a bot's place: the bot's side in the round it plays at once
 * (bot_team), and for the next round that side while it has room for another
 * human, else the other side with room, else none (they choose on Teams) */
static uint8_t netJoinerSide(uint8_t bot_team) {
    const int scenario = s_lobby_state.config.scenario;
    if (s_lobby_state.config.mode != NET_MODE_DEATHMATCH || !netScenarioHasTeams(scenario)) return bot_team;
    const int players = s_lobby_state.config.max_players;
    const int h0 = netTeamHumans(0), h1 = netTeamHumans(1);
    /* the bot's side while that keeps the sides even, else the side with more room */
    if (bot_team < 2 && netTeamPickAllowed(scenario, players, bot_team, bot_team ? h1 : h0, bot_team ? h0 : h1, 0) == NET_SIDE_OK)
        return bot_team;
    return (uint8_t)netTeamBalancedSide(scenario, players, h0, h1);
}

/*
 * A watcher's READY (owner, 2026-12-02: "how do you transition from being a spectator
 * to joining in on the game when there's an open spot... I hit ready up, but when the
 * next round started, I was still a spectator"): a permanent spectator who readied
 * plays the next round when it has room, or takes a bot's place, as a joiner does
 * (netJoinSlot). The roster is decided where the next round's settings are latched
 * (netLatchRoundSettings), so it loads with them as a player; the READY travels as
 * every READY does (NET_MSG_LOBBY_READY), and a match's end clears it as everyone's.
 */
static bool netWatcherWantsIn(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && slot < netConfigSlots(&s_lobby_state.config) &&
           s_lobby_state.slots[slot].connected && !s_lobby_state.slots[slot].is_bot && !netDedicatedSeat(slot) &&
           s_lobby_state.slots[slot].spectator == NET_SPECTATOR_PERMANENT && s_lobby_state.slots[slot].ready;
}
/* room for one more player in the next round, or the bot (*bot) whose place they take */
static bool netWatcherRoom(int *bot) {
    int playing = 0;
    *bot = -1;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && !netSlotIsPermanentSpectator(i)) playing++;
    if (playing < netConfigMaxPlayers(&s_lobby_state.config)) return true;
    *bot = netBotToReplace();
    return *bot >= 0;
}
static void netAdmitWatchers(void) {
    if (!netIsHost()) return;
    const NetMatchConfig *c = &s_lobby_state.config;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        int bot;
        if (!netWatcherWantsIn(i)) continue;
        if (!netWatcherRoom(&bot)) {
            NET_LOG("%s asked to play: no room in the next round", s_lobby_state.slots[i].name);
            continue;
        }
        uint8_t side = NET_TEAM_NONE;
        if (bot >= 0) {
            side = s_lobby_state.slots[bot].team;
            NET_LOG("%s takes the place of %s (slot %d) for the next round", s_lobby_state.slots[i].name,
                    s_lobby_state.slots[bot].name, bot);
            netReleaseBotSlot(bot);
        }
        if (c->mode == NET_MODE_DEATHMATCH && netScenarioHasTeams(c->scenario)) {
            side = netJoinerSide(side);
        } else {
            side = NET_TEAM_NONE;
        }
        s_lobby_state.slots[i].spectator = NET_SPECTATOR_NONE;
        s_lobby_state.slots[i].team = side;
        s_lobby_state.slots[i].eliminated = 0;
        NET_LOG("%s stops watching and plays the next round (slot %d)", s_lobby_state.slots[i].name, i);
    }
}

/*
 * A player's WATCH NEXT ROUND, the reverse of a watcher's READY (owner, 2026-12-02:
 * "anyway for a player to become a spectator?"; before, only the join's Spectate
 * made one). The host keeps the request in the slot (watch_next, broadcast with
 * the lobby; NET_MSG_LOBBY_WATCH from a client) and takes it where the next
 * round's roster is latched, as a watcher's READY: from that round the player is
 * a permanent spectator. The place stays theirs (a spectator holds its slot, so no
 * bot takes it), and their READY then asks to play again. Never a split screen's
 * (a spectator brings no guests, as at the join), a bot's or a dedicated server's
 * seat; deathmatch only, and only while the host allows spectators.
 *
 * The host's own seat too (#396, owner 2026-12-03: "host on device x, enter
 * spectator mode, capture overall gameplay, play on VR as an active participant"):
 * it still runs the match and its START, as a dedicated server's seat watches, and
 * its READY (the Player tab's NEXT ROUND READY, PLAY) brings it back. Its own
 * Allow spectators rule is for others.
 */
int netSlotMayWatch(int slot) {
    extern int VrMpAllowSpectators;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return false;
    const NetLobbySlot *s = &s_lobby_state.slots[slot];
    if (!s->connected || s->is_bot || netDedicatedSeat(slot) || s->spectator == NET_SPECTATOR_PERMANENT ||
        (s_lobby_state.config.mode != NET_MODE_DEATHMATCH && s_lobby_state.config.mode != NET_MODE_HORDE)) return false;
    /* Horde's host too (owner, 2026-12-09: the Quest host "couldn't switch to being a spectator to
     * watch the PC client play in my house"): it runs the run and its START WAVE as it watches,
     * as a deathmatch host's seat does (#396) */
    if (s->owner_slot != 0xFF && s->owner_slot != slot) return false;   /* a split screen's guest */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (i != slot && s_lobby_state.slots[i].connected && s_lobby_state.slots[i].owner_slot == slot) return false;
    if (slot == s_host_slot) return netIsHost();   /* the host's own seat (#396): its rule is for others */
    /* a client knows the host's rule from the match config (review, 2026-12-02: the
     * row showed under a host that refuses spectators, and did nothing) */
    return netIsHost() ? VrMpAllowSpectators != 0 : s_lobby_state.config.spectators != 0;
}
int netSlotWantsToWatch(int slot) {
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].watch_next;
}
static bool netPlayerWantsOut(int slot) {
    return netIsHost() && netSlotWantsToWatch(slot) && netSlotMayWatch(slot);
}
/* the host takes (or drops) a slot's request */
static void netSetSlotWatch(int slot, int want) {
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    want = want && netSlotMayWatch(slot);
    if (s_lobby_state.slots[slot].watch_next == want) return;
    s_lobby_state.slots[slot].watch_next = (uint8_t)want;
    NET_LOG("%s %s", s_lobby_state.slots[slot].name, want ? "asks to watch from the next round" : "plays on");
    netBroadcastLobbyState();
}
void netLobbySetWatchSlot(int slot, int want) {
    want = want != 0;
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    if (slot != s_local_slot && !netSlotIsLocalHuman(slot)) return;
    if (netIsHost()) { netSetSlotWatch(slot, want); return; }
    if (!s_server_peer || (want && !netSlotMayWatch(slot))) return;
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_WATCH);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, (uint8_t)want);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}
static void netRetireWatchers(void) {
    if (!netIsHost()) return;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!s_lobby_state.slots[i].watch_next) continue;
        const bool may = netSlotMayWatch(i);   /* the host's rule may have changed, or the match's mode */
        s_lobby_state.slots[i].watch_next = 0;
        if (!may) continue;
        s_lobby_state.slots[i].spectator = NET_SPECTATOR_PERMANENT;
        s_lobby_state.slots[i].team = NET_TEAM_NONE;
        s_lobby_state.slots[i].ready = 0;   /* a watcher's READY asks to play again */
        s_lobby_state.slots[i].eliminated = 0;
        NET_LOG("%s watches from the next round (slot %d)", s_lobby_state.slots[i].name, i);
    }
}

/* two links from one address (an internet game's each have their own, net_ice.cpp) */
static bool netSameMachine(const ENetPeer *a, const ENetPeer *b) {
    return memcmp(&a->address.ipv6, &b->address.ipv6, sizeof(a->address.ipv6)) == 0;
}

/* side: the joiner's side for the next round (the lobby's), bot_team the round's */
static int netJoinSlot(int previous, const char *clean, bool *replacing_bot, uint8_t *bot_team, uint8_t *side) {
    int assigned = -1;
    *replacing_bot = false;
    *bot_team = NET_TEAM_NONE;
    *side = NET_TEAM_NONE;
    if (previous >= 0 && previous < s_max_players && previous != s_host_slot &&
        s_lobby_state.slots[previous].connected && s_client_peers[previous] == NULL &&
        s_slot_grace_us[previous] && strcasecmp(s_lobby_state.slots[previous].name, clean) == 0) {
        assigned = previous;
        NET_LOG("%s is back in slot %d", clean, previous);
    }
    /* away so long that its slot was freed (netAwayTick): the same one while no other
     * player has it. Its game goes on in the level it has loaded, so no other slot fits it */
    bool own_bot = false;
    if (assigned < 0 && previous >= 0 && previous < s_max_players && previous != s_host_slot) {
        if (!s_lobby_state.slots[previous].connected) assigned = previous;
        else own_bot = netSlotIsBot(previous) && netGetHumanPlayerCount() < netGetMaxPlayers();
    }
    for (int i = 0; assigned < 0 && !own_bot && i < s_max_players; i++) {
        if (i != s_host_slot && !s_lobby_state.slots[i].connected) {
            assigned = i;
        }
    }
    if (assigned >= 0 && (assigned == previous || netGetConnectedPlayerCount() < netGetMaxPlayers())) return assigned;
    int bot = own_bot ? previous : netGetHumanPlayerCount() < netGetMaxPlayers() ? netBotToReplace() : -1;
    if (bot < 0) return -1;
    *replacing_bot = true;
    *bot_team = s_state == NET_STATE_INGAME ? s_round.team[bot] : s_lobby_state.slots[bot].team;
    NET_LOG("%s takes the place of %s (slot %d)", clean, s_lobby_state.slots[bot].name, bot);
    netReleaseBotSlot(bot);
    *side = netJoinerSide(*bot_team);
    /* the warmup's teams are the next round's: one side for both */
    if (s_state != NET_STATE_INGAME || s_phase != NET_PHASE_IN_PROGRESS) *bot_team = *side;
    return bot;
}

static void netReceiveStageReady(ENetPeer *peer, struct netbuf *buf, size_t size) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    int primary = netPeerPrimarySlot(peer);
    if (primary < 0 || primary >= s_max_players || s_client_peers[primary] != peer ||
        !s_lobby_state.slots[primary].connected || size != 24) return;
    float x = netbufReadF32(buf), y = netbufReadF32(buf);
    float z = netbufReadF32(buf), yaw = netbufReadF32(buf);
    if (buf->error) return;
    uint32_t mask = netPeerSlotMask(peer);
    bool sent_snapshots = false;
    for (int slot = 0; slot < s_max_players && slot < GEVR_MAX_PLAYERS; slot++) {
        if (!(mask & (1u << slot)) || s_client_peers[slot] != peer || !s_lobby_state.slots[slot].connected) continue;
        bool was_ready = s_lobby_state.slots[slot].loaded != 0;
        /* back after a host change: still standing where it was, not respawned */
        bool returning = s_slot_grace_us[slot] != 0;
        s_slot_grace_us[slot] = 0;
        if (!was_ready && !returning) {
            if (!netSlotIsPermanentSpectator(slot)) {
                if (s_round.config.mode == NET_MODE_HORDE) {
                    /* Keep the launching party active regardless of load order. A
                     * combat join already became a spectator in HELLO; if its load
                     * finishes during a break, admit it now instead of a wave later. */
                    if (!netJoinStartsSpectating()) s_lobby_state.slots[slot].spectator = 0;
                } else if (netJoinStartsSpectating() && !s_join_took_bot[slot]) {
                    /* not one who took a bot's place: HELLO let them drop in, and this
                     * load made them spectate the round out anyway (a headset on a
                     * dedicated server, 2026-10-29) */
                    s_lobby_state.slots[slot].spectator = 1;
                }
            }
            s_join_took_bot[slot] = false;
            if (s_lobby_state.slots[slot].spectator) netVoiceForgetSlot((uint8_t)slot);
        }
        if (slot == primary && !was_ready && g_playerPointers[slot] && g_playerPointers[slot]->prop) {
            struct player *pl = g_playerPointers[slot];
            pl->prop->pos.x = x;
            pl->prop->pos.y = y;
            pl->prop->pos.z = z;
            pl->pos = pl->prop->pos;
            pl->vv_theta = yaw;
        }
        if (s_phase == NET_PHASE_IN_PROGRESS && !sent_snapshots) {
            netSendMatchSnapshot(peer);
            netSendWorldSnapshot(peer);
            netSendAmmoState(peer);
            sent_snapshots = true;
        }
        s_lobby_state.slots[slot].loaded = 1;
        s_slot_loaded_us[slot] = sysGetMicroseconds();   /* the timeout grace after its load (netApplyLoadingTimeouts) */
        /* co-op: its guards and where to start (a mission under way), or the new host's slots */
        if (!was_ready || returning) { netCoopPlayerJoined(slot, returning && !s_slot_new_link[slot]); netHordeSend(slot); }
        s_slot_new_link[slot] = false;
    }
    netBroadcastLobbyState();
    netReadyProgress();
}

/* Remove a local guest slot from this machine's s_local_slots[] table (seat >= 1). */
static void netRemoveLocalSlotEntry(int slot) {
    for (int i = 1; i < s_local_count && i < GEVR_MAX_LOCAL_PLAYERS; i++) {
        if (s_local_slots[i] == slot) {
            for (int j = i; j + 1 < s_local_count && j + 1 < GEVR_MAX_LOCAL_PLAYERS; j++)
                s_local_slots[j] = s_local_slots[j + 1];
            s_local_slots[--s_local_count] = -1;
            return;
        }
    }
}

/* Whether a live-round local guest drop-in starts spectating (protocol 28). */
static bool netLocalGuestStartsSpectating(bool replacing_bot) {
    if (s_state != NET_STATE_INGAME || s_phase != NET_PHASE_IN_PROGRESS) return false;
    if (s_round.config.mode == NET_MODE_COOP) return false;
    if (s_round.config.mode == NET_MODE_HORDE) return netJoinStartsSpectating();
    if (replacing_bot) return false;
    if (s_round.config.scenario == SCENARIO_YOLT || netScenarioHasTeams(s_round.config.scenario)) return true;
    return false;
}

static void netHostDropSingleSlot(int slot, bool broadcast);

/* Send a NET_MSG_LOCAL_GUEST reply from host to client peer. */
static void netSendLocalGuestReply(ENetPeer *peer, uint8_t op, uint8_t result, uint8_t seat, uint8_t slot) {
    if (!peer) return;
    u8 raw[16];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&b);
    netbufWriteU32(&b, GEVR_NET_MAGIC);
    netbufWriteU16(&b, GEVR_NET_VERSION);
    netbufWriteU8(&b, NET_MSG_LOCAL_GUEST);
    netbufWriteU8(&b, (uint8_t)(s_host_slot >= 0 ? s_host_slot : 0));
    netbufWriteU8(&b, op);
    netbufWriteU8(&b, result);
    netbufWriteU8(&b, seat);
    netbufWriteU8(&b, slot);
    if (!b.error) enet_peer_send(peer, NET_CHAN_RELIABLE, enet_packet_create(b.data, b.wp, ENET_PACKET_FLAG_RELIABLE));
}

int netRequestAddLocalGuest(const char *name, uint8_t chr_id, uint8_t input_class, const uint8_t loadout[4]) {
    if (s_dedicated || !netIsActive()) return -1;
    if (s_state != NET_STATE_HOSTING_LOBBY && s_state != NET_STATE_CLIENT_LOBBY && s_state != NET_STATE_INGAME) return -1;
    if (s_local_count >= GEVR_MAX_LOCAL_PLAYERS) {
        snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Up to 4 local players supported.");
        return -1;
    }
    const int seat_idx = s_local_count;
    const NetLocalSeatConfig *scfg = &s_local_seat_cfg[seat_idx];
    if ((!name || !name[0]) && scfg->name[0]) name = scfg->name;
    if (chr_id == 0xFF) chr_id = scfg->chr_id;
    if (!loadout) loadout = scfg->loadout;
    if (chr_id >= netCharacterCount()) chr_id = 0;
    if (input_class > NET_INPUT_TOUCH) input_class = NET_INPUT_PAD;
    char clean[GEVR_MAX_NAME_LEN];
    if (name && name[0]) {
        netCleanName(clean, name, name + strlen(name));
    } else {
        char def[GEVR_MAX_NAME_LEN];
        const char *base = (s_local_slot >= 0 && s_lobby_state.slots[s_local_slot].name[0]) ? s_lobby_state.slots[s_local_slot].name : VrPlayerName;
        snprintf(def, sizeof(def), "%s (%d)", base, s_local_count + 1);
        netCleanName(clean, def, def + strlen(def));
    }
    uint8_t kit[4] = { 0, 0, 0, 0 };
    if (loadout) {
        for (int k = 0; k < 4; k++) kit[k] = netItemIndexOf(loadout[k]) >= 0 ? loadout[k] : 0;
    }
    if (netIsHost()) {
        extern int VrMpVrOnly;
        /* "VR players only" is an online host's rule: a couch party is this screen's pads */
        if (VrMpVrOnly && netInputIsFlat(input_class) && !s_couch_coop && !s_couch_starting && !s_practice && !s_horde_solo) {
            snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Cannot add guest: VR players only.");
            return -1;
        }
        bool replacing_bot = false;
        uint8_t bot_team = NET_TEAM_NONE, side = NET_TEAM_NONE;
        int assigned = netJoinSlot(-1, clean, &replacing_bot, &bot_team, &side);
        if (assigned < 0) {
            snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Match is full.");
            return -1;
        }
        NetLobbySlot *sl = &s_lobby_state.slots[assigned];
        memset(sl, 0, sizeof(*sl));
        sl->connected = 1;
        sl->ready = 1;
        sl->loaded = (s_state == NET_STATE_INGAME && s_host_slot >= 0 && s_lobby_state.slots[s_host_slot].loaded) ? 1 : 0;
        sl->chr_id = chr_id;
        sl->team = side;
        sl->owner_slot = (uint8_t)s_host_slot;
        sl->spectator = netLocalGuestStartsSpectating(replacing_bot) ? 1 : 0;
        sl->ping_ms = 0;
        memcpy(sl->loadout, kit, 4);
        netSetJoinerName(assigned, clean, clean + strlen(clean));
        s_client_peers[assigned] = NULL;
        s_client_input[assigned] = input_class;
        s_client_platform[assigned] = netLocalPlatform();
        s_slot_reload[assigned] = s_local_reload;
        strncpy(s_slot_app_version[assigned], s_local_app_version, sizeof(s_slot_app_version[0]) - 1);
        s_round.team[assigned] = bot_team;
        netSlotHandicapJoined(assigned);
        if (!replacing_bot || s_state != NET_STATE_INGAME) s_round.character[assigned] = chr_id;
        memcpy(s_round.loadout[assigned], kit, 4);
        s_input_table_resend = true;
        int seat = s_local_count++;
        s_local_slots[seat] = assigned;
        netSetLocalSeatConfig(seat, sl->name, chr_id, input_class, kit);
        netUpdateBots(false);
        netBroadcastLobbyState();
        if (s_state == NET_STATE_INGAME && sl->loaded) {
            netCoopPlayerJoined(assigned, 0);
        }
        snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "%s joined", sl->name);
        NET_LOG("Host added local guest '%s' to slot %d (seat %d)", sl->name, assigned, seat);
        return assigned;
    }
    if (!s_server_peer || s_local_slot < 0) return -1;
    u8 raw[64];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&b);
    netbufWriteU32(&b, GEVR_NET_MAGIC);
    netbufWriteU16(&b, GEVR_NET_VERSION);
    netbufWriteU8(&b, NET_MSG_LOCAL_GUEST);
    netbufWriteU8(&b, (uint8_t)s_local_slot);
    netbufWriteU8(&b, NET_GUEST_OP_ADD);
    netbufWriteU8(&b, (uint8_t)s_local_count);
    netbufWriteU8(&b, chr_id);
    netbufWriteU8(&b, input_class);
    for (int k = 0; k < 4; k++) netbufWriteU8(&b, kit[k]);
    netbufWriteStr(&b, clean);
    netBroadcastBuf(&b, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    return 0;
}

bool netRequestRemoveLocalGuest(int slot) {
    int seat = netLocalSeatOfSlot(slot);
    if (seat <= 0) return false;
    if (netIsHost()) {
        char gone[GEVR_MAX_NAME_LEN];
        snprintf(gone, sizeof(gone), "%s", s_lobby_state.slots[slot].name);
        netRemoveLocalSlotEntry(slot);
        netHostDropSingleSlot(slot, true);
        snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "%s left", gone[0] ? gone : "Guest");
        return true;
    }
    if (!s_server_peer || s_local_slot < 0) return false;
    u8 raw[16];
    struct netbuf b = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&b);
    netbufWriteU32(&b, GEVR_NET_MAGIC);
    netbufWriteU16(&b, GEVR_NET_VERSION);
    netbufWriteU8(&b, NET_MSG_LOCAL_GUEST);
    netbufWriteU8(&b, (uint8_t)s_local_slot);
    netbufWriteU8(&b, NET_GUEST_OP_REMOVE);
    netbufWriteU8(&b, (uint8_t)slot);
    netBroadcastBuf(&b, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    return true;
}

static void netReceiveLocalGuest(ENetPeer *peer, int slot_id, struct netbuf *buf) {
    if (netIsHost()) {
        int primary = netPeerPrimarySlot(peer);
        if (primary < 0 || !netPeerOwnsSlot(peer, slot_id)) return;
        uint8_t op = netbufReadU8(buf);
        if (buf->error) return;
        if (op == NET_GUEST_OP_ADD) {
            uint8_t seat = netbufReadU8(buf);
            uint8_t chr_id = netbufReadU8(buf);
            uint8_t input_cls = netbufReadU8(buf);
            uint8_t kit[4];
            for (int k = 0; k < 4; k++) kit[k] = netbufReadU8(buf);
            char *name = netbufReadStr(buf);
            const char *name_end = (const char *)buf->data + buf->rp;
            if (buf->error || !name) return;
            /* Count how many slots this peer already owns */
            int owned = 0;
            uint32_t mask = netPeerSlotMask(peer);
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) if ((mask & (1u << i)) && s_client_peers[i] == peer) owned++;
            extern int VrMpVrOnly;
            if (owned >= GEVR_MAX_LOCAL_PLAYERS || (VrMpVrOnly && netInputIsFlat(input_cls))) {
                netSendLocalGuestReply(peer, NET_GUEST_OP_ADD, NET_GUEST_RESULT_DENIED, seat, 0xFF);
                return;
            }
            if (chr_id >= netCharacterCount()) chr_id = 0;
            if (input_cls > NET_INPUT_TOUCH) input_cls = NET_INPUT_PAD;
            char clean[GEVR_MAX_NAME_LEN];
            netCleanName(clean, name, name_end);
            bool replacing_bot = false;
            uint8_t bot_team = NET_TEAM_NONE, side = NET_TEAM_NONE;
            int assigned = netJoinSlot(-1, clean, &replacing_bot, &bot_team, &side);
            if (assigned < 0) {
                netSendLocalGuestReply(peer, NET_GUEST_OP_ADD, NET_GUEST_RESULT_FULL, seat, 0xFF);
                return;
            }
            netPeerAttachSlot(peer, assigned);
            s_client_can_be_kicked[assigned] = s_client_can_be_kicked[primary];
            s_client_caps[assigned] = s_client_caps[primary];
            s_client_caps_known[assigned] = s_client_caps_known[primary];
            s_client_input[assigned] = input_cls;
            s_client_platform[assigned] = s_client_platform[primary];
            s_slot_friend_code[assigned][0] = '\0';
            s_slot_reload[assigned] = s_slot_reload[primary];
            strncpy(s_slot_app_version[assigned], s_slot_app_version[primary], sizeof(s_slot_app_version[0]) - 1);
            s_slot_heard_us[assigned] = sysGetMicroseconds();
            s_input_table_resend = true;
            NetLobbySlot *sl = &s_lobby_state.slots[assigned];
            memset(sl, 0, sizeof(*sl));
            sl->connected = 1;
            sl->ready = s_lobby_state.slots[primary].ready;
            sl->loaded = (s_state == NET_STATE_INGAME && s_lobby_state.slots[primary].loaded) ? 1 : 0;
            sl->chr_id = chr_id;
            sl->team = side;
            sl->owner_slot = (uint8_t)primary;
            sl->spectator = netLocalGuestStartsSpectating(replacing_bot) ? 1 : 0;
            sl->ping_ms = s_lobby_state.slots[primary].ping_ms;
            for (int k = 0; k < 4; k++) sl->loadout[k] = netItemIndexOf(kit[k]) >= 0 ? kit[k] : 0;
            netSetJoinerName(assigned, name, name_end);
            s_round.team[assigned] = bot_team;
            netSlotHandicapJoined(assigned);
            s_join_took_bot[assigned] = replacing_bot;
            if (!replacing_bot || s_state != NET_STATE_INGAME) s_round.character[assigned] = chr_id;
            memcpy(s_round.loadout[assigned], sl->loadout, 4);
            netUpdateBots(false);
            netBroadcastLobbyState();
            netSendLocalGuestReply(peer, NET_GUEST_OP_ADD, NET_GUEST_RESULT_OK, seat, (uint8_t)assigned);
            if (s_state == NET_STATE_INGAME && sl->loaded) {
                netCoopPlayerJoined(assigned, 0);
                netHordeSend(assigned);
            }
            NET_LOG("Peer primary slot %d added local guest '%s' in slot %d", primary, sl->name, assigned);
        } else if (op == NET_GUEST_OP_REMOVE) {
            uint8_t target = netbufReadU8(buf);
            if (buf->error || target >= GEVR_MAX_PLAYERS || !netPeerOwnsSlot(peer, target) || target == primary) {
                netSendLocalGuestReply(peer, NET_GUEST_OP_REMOVE, NET_GUEST_RESULT_DENIED, 0, target);
                return;
            }
            netHostDropSingleSlot(target, true);
            netSendLocalGuestReply(peer, NET_GUEST_OP_REMOVE, NET_GUEST_RESULT_OK, 0, target);
            NET_LOG("Peer primary slot %d removed local guest in slot %d", primary, target);
        }
    } else if (peer == s_server_peer) {
        uint8_t op = netbufReadU8(buf);
        uint8_t result = netbufReadU8(buf);
        uint8_t seat = netbufReadU8(buf);
        uint8_t slot = netbufReadU8(buf);
        if (buf->error) return;
        if (op == NET_GUEST_OP_ADD) {
            if (result == NET_GUEST_RESULT_OK && slot < GEVR_MAX_PLAYERS && !netSlotIsLocalHuman(slot) &&
                s_local_count < GEVR_MAX_LOCAL_PLAYERS) {
                int idx = s_local_count++;
                s_local_slots[idx] = slot;
                if (s_lobby_state.slots[slot].name[0])
                    snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "%s joined", s_lobby_state.slots[slot].name);
                else
                    snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Player %d joined", idx + 1);
                NET_LOG("Local guest added in slot %d (seat %d)", slot, idx);
            } else if (result == NET_GUEST_RESULT_FULL) {
                snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Match is full.");
            } else if (result != NET_GUEST_RESULT_OK) {
                snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Cannot add local player.");
            }
            (void)seat;
        } else if (op == NET_GUEST_OP_REMOVE && result == NET_GUEST_RESULT_OK && slot < GEVR_MAX_PLAYERS) {
            if (netLocalSeatOfSlot(slot) > 0) {
                netRemoveLocalSlotEntry(slot);
                snprintf(s_local_guest_notice, sizeof(s_local_guest_notice), "Local player left");
                NET_LOG("Local guest slot %d removed", slot);
            }
        }
    }
}

static void netHandlePacket(ENetPeer *peer, const uint8_t *data, size_t size) {
    if (size < 8) return;
    
    struct netbuf buf;
    netbufStartReadData(&buf, data, (u32)size);
    
    const uint32_t magic = netbufReadU32(&buf);
    const uint16_t version = netbufReadU16(&buf);
    const uint8_t msg_type = netbufReadU8(&buf);
    const uint8_t slot_id = netbufReadU8(&buf);
    
    if (magic != GEVR_NET_MAGIC || version != GEVR_NET_VERSION) {
        NET_ERR("Ignored packet with invalid magic/version: %08x v%d", magic, version);
        if (magic == GEVR_NET_MAGIC && version != GEVR_NET_VERSION)   /* the reason says which side is older */
            enet_peer_disconnect(peer, NET_DISCONNECT_VERSION | (GEVR_NET_VERSION & 0xFFu));
        return;
    }
    /* Pose packets keep an idle player alive. A frozen or force-quit headset stops here. */
    {
        uint64_t heard = sysGetMicroseconds();
        if (netIsHost()) {
            uint32_t mask = netPeerSlotMask(peer);
            for (int from = 0; from < GEVR_MAX_PLAYERS; from++) {
                if ((mask & (1u << from)) && s_client_peers[from] == peer)
                    s_slot_heard_us[from] = heard;
            }
        } else if (peer == s_server_peer) {
            s_host_heard_us = heard;
        }
    }
    
    switch (msg_type) {
        case NET_MSG_CLOCK: netReceiveClock(peer,slot_id,&buf);break;
        case NET_MSG_HELLO: {
            if (!netIsHost()) break;
            if (peer->data) break;
            char *name = netbufReadStr(&buf);
            const char *name_end = (const char *)buf.data + buf.rp;
            uint8_t requested_chr = netbufReadU8(&buf);
            if (buf.error) break;
            if (requested_chr >= netCharacterCount()) requested_chr = 0;
            char clean[GEVR_MAX_NAME_LEN];
            netCleanName(clean, name, name_end);
            int previous = netbufReadLeft(&buf) >= 1 ? netbufReadU8(&buf) : 0xFF;
            const uint32_t differs = netContentDiffers(&buf);
            if (differs) {
                NET_ERR("Turning %s away: its %s differs from this host's", clean, netContentPartName(differs));
                enet_peer_disconnect(peer, differs == NET_CONTENT_CAMPAIGN
                    ? NET_DISCONNECT_CAMPAIGN | (uint32_t)gevrRomPlayCampaign() : NET_DISCONNECT_CONTENT | differs);
                break;
            }
            uint8_t joiner_input, joiner_platform, joiner_reload;
            {
                /* who is joining: an older build sends nothing, and is let in. A build
                 * that sends it sends all three bytes, even when it has no class (a
                 * headless client): read them by their presence, not the class, or the
                 * platform byte reads as the split-screen guests' count below */
                const bool described = netbufReadLeft(&buf) >= 2;
                const uint8_t input = described ? netbufReadU8(&buf) : NET_INPUT_UNKNOWN;
                joiner_input = input;
                const uint8_t platform = described ? netbufReadU8(&buf) : NET_PLATFORM_UNKNOWN;
                joiner_platform = platform <= NET_PLATFORM_MAX ? platform : NET_PLATFORM_UNKNOWN;
                /* how it reloads: an older build sends nothing, and is let in */
                const uint8_t reload = described && netbufReadLeft(&buf) >= 1 ? netbufReadU8(&buf) : NET_RELOAD_UNKNOWN;
                joiner_reload = reload <= NET_RELOAD_HAND ? reload : NET_RELOAD_UNKNOWN;
            }
            /* Protocol 28: optional local split-screen guests joining atomically with this peer */
            int total_req = 1;
            char seat_names[GEVR_MAX_LOCAL_PLAYERS][GEVR_MAX_NAME_LEN];
            uint8_t seat_chrs[GEVR_MAX_LOCAL_PLAYERS];
            int seat_prev[GEVR_MAX_LOCAL_PLAYERS];
            uint8_t seat_input[GEVR_MAX_LOCAL_PLAYERS];
            snprintf(seat_names[0], sizeof(seat_names[0]), "%s", clean);
            seat_chrs[0] = requested_chr;
            seat_prev[0] = previous;
            seat_input[0] = joiner_input;
            if (netbufReadLeft(&buf) >= 1) {
                uint8_t extra = netbufReadU8(&buf);
                if (extra >= GEVR_MAX_LOCAL_PLAYERS) {
                    enet_peer_disconnect(peer, NET_DISCONNECT_NO_ROOM);
                    break;
                }
                bool bad = false;
                for (uint8_t e = 0; e < extra; e++) {
                    char *gn = netbufReadStr(&buf);
                    const char *gn_end = (const char *)buf.data + buf.rp;
                    uint8_t gc = netbufReadU8(&buf);
                    uint8_t gp = netbufReadU8(&buf);
                    uint8_t gi = netbufReadU8(&buf);
                    if (buf.error || !gn) { bad = true; break; }
                    netCleanName(seat_names[1 + e], gn, gn_end);
                    seat_chrs[1 + e] = gc < netCharacterCount() ? gc : 0;
                    seat_prev[1 + e] = gp;
                    seat_input[1 + e] = gi <= NET_INPUT_TOUCH ? gi : NET_INPUT_PAD;
                }
                if (bad) break;
                total_req = 1 + (int)extra;
            }
            /* Additive tail byte: voluntary permanent spectator join flag (no protocol bump). */
            const uint8_t join_flags = netbufReadLeft(&buf) >= 1 ? netbufReadU8(&buf) : 0u;
            const bool want_spectator = (join_flags & NET_HELLO_FLAG_SPECTATOR) != 0;
            NET_LOG("%s joins%s with %s (platform %u)", clean, want_spectator ? " as spectator" : "",
                    netInputClassName(joiner_input), (unsigned)joiner_platform);
            if (want_spectator) {
                extern int VrMpAllowSpectators;
                if (!VrMpAllowSpectators) {
                    NET_ERR("Turning %s away: host disallows spectators", clean);
                    enet_peer_disconnect(peer, NET_DISCONNECT_NO_SPECTATORS);
                    break;
                }
                /* Permanent spectators never bring local split-screen guests */
                total_req = 1;
            } else {
                extern int VrMpVrOnly;   /* the host's "VR players only" */
                bool vr_rejected = false;
                for (int s = 0; s < total_req; s++) {
                    if (VrMpVrOnly && seat_input[s] != NET_INPUT_UNKNOWN && seat_input[s] != NET_INPUT_VR) {
                        NET_ERR("Turning %s away: VR players only, and it plays with %s", clean, netInputClassName(seat_input[s]));
                        enet_peer_disconnect(peer, NET_DISCONNECT_VR_ONLY);
                        vr_rejected = true;
                        break;
                    }
                }
                if (vr_rejected) break;
                extern int VrMpHandReloadOnly;   /* the host's "Hand reload only" */
                if (VrMpHandReloadOnly && joiner_reload == NET_RELOAD_BUTTON) {
                    NET_ERR("Turning %s away: hand reload only, and it reloads with the button", clean);
                    enet_peer_disconnect(peer, NET_DISCONNECT_HAND_RELOAD);
                    break;
                }
            }

            /* The same name back on a new connection: the earlier one is dead
             * (a crash, a quit without a goodbye) and its slot is theirs again.
             * Not while the earlier one is still heard from: that is another
             * device of the same player (netSameNameIsReconnect). */
            /* one that asks for the slot it had is that player, back after its link broke:
             * the slot waits for it, its score and its place in the round with it. From the
             * same address there is no silence to wait for: a host that stood still reads the
             * old link's last words and this together */
            if (previous >= 0 && previous < s_max_players && previous != s_host_slot && s_lobby_state.slots[previous].connected &&
                s_client_peers[previous] && s_client_peers[previous] != peer && !netSlotIsBot(previous) &&
                strcasecmp(s_lobby_state.slots[previous].name, clean) == 0 &&
                (s_slot_away[previous] || netSameNameIsReconnect(s_client_peers[previous]->lastReceiveTime, enet_time_get()) ||
                 netSameMachine(s_client_peers[previous], peer)))
                netHostParkPeer(s_client_peers[previous]);
            /* found now, dropped only once the joiner fits (the room check below
             * counts the seats they free): a join refused for room must not cost a
             * live party its place */
            int stale_slot = -1, stale_freed = 0;
            for (int i = 0; i < s_max_players && stale_slot < 0; i++) {
                if (s_lobby_state.slots[i].connected && s_client_peers[i] && s_client_peers[i] != peer &&
                    strcasecmp(s_lobby_state.slots[i].name, clean) == 0 &&
                    netSameNameIsReconnect(s_client_peers[i]->lastReceiveTime, enet_time_get())) {
                    stale_slot = i;
                    for (int j = 0; j < GEVR_MAX_PLAYERS; j++)
                        if (s_client_peers[j] == s_client_peers[i] && s_lobby_state.slots[j].connected) stale_freed++;
                }
            }

            /* All-or-nothing room check before allocating any slots for this peer. */
            {
                int reclaimed = 0;
                for (int s = 0; s < total_req; s++) {
                    int prev = seat_prev[s];
                    if (prev >= 0 && prev < s_max_players && prev != s_host_slot &&
                        s_lobby_state.slots[prev].connected && s_client_peers[prev] == NULL &&
                        s_slot_grace_us[prev] && strcasecmp(s_lobby_state.slots[prev].name, seat_names[s]) == 0) {
                        reclaimed++;
                    }
                }
                int need_new = total_req - reclaimed;
                int max_humans = netGetMaxPlayers();
                int open_capacity = max_humans - netGetHumanPlayerCount() + stale_freed;
                int free_or_bot = stale_freed;
                for (int i = 0; i < s_max_players; i++) {
                    if (i != s_host_slot && (!s_lobby_state.slots[i].connected || s_lobby_state.slots[i].is_bot))
                        free_or_bot++;
                }
                if (need_new > open_capacity || need_new > free_or_bot) {
                    NET_ERR("Rejecting connection (%d local player(s)): not enough open slots", total_req);
                    enet_peer_disconnect(peer, total_req > 1 ? NET_DISCONNECT_NO_ROOM : 0);
                    break;
                }
            }
            if (stale_slot >= 0 && s_client_peers[stale_slot]) {
                NET_LOG("%s is back on a new connection; slot %d's earlier one dropped", clean, stale_slot);
                netHostDropSlot(stale_slot, s_client_peers[stale_slot]);
            }

            int assigned_slots[GEVR_MAX_LOCAL_PLAYERS];
            int assigned_count = 0;
            bool failed = false;
            for (int s = 0; s < total_req; s++) {
                bool replacing_bot = false;
                uint8_t bot_team = NET_TEAM_NONE, side = NET_TEAM_NONE;
                int slot = netJoinSlot(seat_prev[s], seat_names[s], &replacing_bot, &bot_team, &side);
                if (slot < 0) { failed = true; break; }
                assigned_slots[assigned_count++] = slot;
                netPeerAttachSlot(peer, slot);
                s_client_can_be_kicked[slot] = false;
                s_client_caps[slot] = 0;
                s_client_caps_known[slot] = false;
                s_client_input[slot] = seat_input[s];
                s_client_platform[slot] = joiner_platform;
                s_slot_friend_code[slot][0] = '\0';   /* theirs comes after WELCOME, not the seat's last player's */
                s_slot_reload[slot] = joiner_reload;
                s_input_table_resend = true;   /* the joiner needs everyone's (netHostInputTableTick) */
                s_lobby_state.slots[slot].connected = 1;
                s_lobby_state.slots[slot].ready = 0;
                s_lobby_state.slots[slot].loaded = 0;
                s_slot_away[slot] = false;                  /* here again: the round waits for its load */
                s_lobby_state.slots[slot].watch_next = 0;   /* not the seat's last player's */
                s_lobby_state.slots[slot].outfit = 0;       /* the joiner sends its own (NET_MSG_LOBBY_LOOK) */
                s_lobby_state.slots[slot].head = 0;
                s_lobby_state.slots[slot].hands = 0;
                s_lobby_state.slots[slot].chr_id = seat_chrs[s];
                s_lobby_state.slots[slot].owner_slot = (uint8_t)assigned_slots[0];
                if (!s_slot_grace_us[slot]) {
                    s_lobby_state.slots[slot].team = want_spectator ? NET_TEAM_NONE : side;
                    s_lobby_state.slots[slot].handicap = NET_HANDICAP_MATCH;   /* not the seat's last player's */
                    s_lobby_state.slots[slot].eliminated = 0;
                    s_lobby_state.slots[slot].ping_ms = NET_PING_UNKNOWN;
                    s_round.team[slot] = want_spectator ? NET_TEAM_NONE : bot_team;
                    netSlotHandicapJoined(slot);
                    /* Horde admits arrivals during preparation/breaks; campaign
                     * and players taking a bot's place can always drop in.
                     * Voluntary spectators remain permanent spectators (2). */
                    s_lobby_state.slots[slot].spectator = want_spectator ? NET_SPECTATOR_PERMANENT
                        : (netJoinStartsSpectating() && !replacing_bot ? NET_SPECTATOR_LATE_JOIN : NET_SPECTATOR_NONE);
                    s_join_took_bot[slot] = !want_spectator && replacing_bot;
                    /* a bot's place in a loaded stage keeps its body until the next load */
                    if (!replacing_bot || s_state != NET_STATE_INGAME) s_round.character[slot] = seat_chrs[s];
                    memset(s_round.loadout[slot], 0, 4);
                } else if (want_spectator) {
                    s_lobby_state.slots[slot].spectator = NET_SPECTATOR_PERMANENT;
                    s_lobby_state.slots[slot].team = NET_TEAM_NONE;
                    s_round.team[slot] = NET_TEAM_NONE;
                }
                if (slot != seat_prev[s]) memset(s_lobby_state.slots[slot].loadout, 0, 4);
                netSetJoinerName(slot, seat_names[s], seat_names[s] + strlen(seat_names[s]));
            }
            if (failed || assigned_count != total_req) {
                for (int s = 0; s < assigned_count; s++) netHostDropSingleSlot(assigned_slots[s], false);
                peer->data = NULL;
                enet_peer_disconnect(peer, total_req > 1 ? NET_DISCONNECT_NO_ROOM : 0);
                break;
            }
            int assigned = assigned_slots[0];
            
            /* Send welcome to client */
            u8 wraw[128];   /* 35 + 4N + 1 + extra bytes */
            struct netbuf wbuf = { .data = wraw, .size = sizeof(wraw) };
            netbufStartWrite(&wbuf);
            netbufWriteU32(&wbuf, GEVR_NET_MAGIC);
            netbufWriteU16(&wbuf, GEVR_NET_VERSION);
            netbufWriteU8(&wbuf, NET_MSG_WELCOME);
            netbufWriteU8(&wbuf, 0);
            netbufWriteU8(&wbuf, (uint8_t)assigned);
            netbufWriteMatchConfig(&wbuf, s_state == NET_STATE_INGAME ? &s_round.config : &s_lobby_state.config);
            netbufWriteU8(&wbuf, (uint8_t)s_host_slot);
            netWriteCombatIdentity(&wbuf);
            netbufWriteU8(&wbuf, (uint8_t)(assigned_count - 1));
            for (int s = 1; s < assigned_count; s++) netbufWriteU8(&wbuf, (uint8_t)assigned_slots[s]);
            if (wbuf.error) { NET_ERR("WELCOME does not fit its buffer; turning %s away", clean); netHostDropSlot(assigned, peer); break; }

            ENetPacket *wp = enet_packet_create(wbuf.data, wbuf.wp, ENET_PACKET_FLAG_RELIABLE);
            enet_peer_send(peer, NET_CHAN_RELIABLE, wp);
            
            /* Send host's app version and known peer versions to the new client */
            netSendLocalAppVersion(peer);
            for (int k = 0; k < s_max_players; k++) {
                if (!netPeerOwnsSlot(peer, k) && s_lobby_state.slots[k].connected && s_slot_app_version[k][0]) {
                    u8 vraw[64];
                    struct netbuf vbuf = { .data = vraw, .size = sizeof(vraw) };
                    netbufStartWrite(&vbuf);
                    netbufWriteU32(&vbuf, GEVR_NET_MAGIC);
                    netbufWriteU16(&vbuf, GEVR_NET_VERSION);
                    netbufWriteU8(&vbuf, NET_MSG_APP_VERSION);
                    netbufWriteU8(&vbuf, (uint8_t)k);
                    netbufWriteStr(&vbuf, s_slot_app_version[k]);
                    ENetPacket *vp = enet_packet_create(vbuf.data, vbuf.wp, ENET_PACKET_FLAG_RELIABLE);
                    enet_peer_send(peer, NET_CHAN_RELIABLE, vp);
                }
            }
            /* and the friend codes known, the host's own among them (the roster's Add friend) */
            for (int k = 0; k < s_max_players; k++) {
                const char *fc = k == s_local_slot ? s_local_friend_code : s_slot_friend_code[k];
                if (!netPeerOwnsSlot(peer, k) && s_lobby_state.slots[k].connected && fc[0]) netSendFriendCode(peer, k, fc);
            }
            /* everyone's reload to the newcomer, and the newcomer's to everyone (the roster's Reload) */
            for (int k = 0; k < s_max_players; k++) {
                const int rm = netGetSlotReloadMode(k);
                if (!netPeerOwnsSlot(peer, k) && rm != NET_RELOAD_UNKNOWN) netSendReloadMode(peer, k, (uint8_t)rm);
            }
            if (joiner_reload != NET_RELOAD_UNKNOWN) {
                for (int s = 0; s < assigned_count; s++) netSendReloadMode(NULL, assigned_slots[s], joiner_reload);
            }
            
            netUpdateBots(false);
            netBroadcastLobbyState();
            if (s_state == NET_STATE_INGAME) netSendMatchStartTo(peer);
            netSendLobbyHandoffTo(peer);
            netBroadcastAllVotes();
            netBroadcastRoundNotice();
            NET_LOG("Assigned player '%s' to slot %d (%d local seat(s))", s_lobby_state.slots[assigned].name, assigned, assigned_count);
            break;
        }
        case NET_MSG_WELCOME: {
            if (netIsHost() || peer != s_server_peer ||
                (s_state != NET_STATE_CONNECTING && s_state != NET_STATE_MIGRATING)) break;
            const bool rejoin = s_state == NET_STATE_MIGRATING;
            int slot = netbufReadU8(&buf);
            if (slot < 0 || slot >= GEVR_MAX_PLAYERS || (rejoin && slot != s_local_slot)) {
                /* a rejoin under another slot would move the player's own struct: not mid-level */
                NET_ERR("Welcomed as slot %d%s; leaving", slot, rejoin ? " after a host change" : "");
                enet_peer_disconnect(peer, 0);
                if (rejoin) netMigrationGiveUpNow();
                break;
            }
            NetMatchConfig wcfg;
            netbufReadMatchConfig(&buf, &wcfg);
            int host = s_host_slot;
            if (netbufReadLeft(&buf) >= 1) {
                int h = netbufReadU8(&buf);
                if (h >= 0 && h < GEVR_MAX_PLAYERS && h != slot) host = h;
            }
            NetRoundSettings identity;
            if (!netReadCombatIdentity(&buf, &identity)) break;
            int extra_count = 0;
            int extra_slots[GEVR_MAX_LOCAL_PLAYERS];
            if (netbufReadLeft(&buf) >= 1) {
                extra_count = netbufReadU8(&buf);
                if (extra_count < 0 || extra_count >= GEVR_MAX_LOCAL_PLAYERS) break;
                for (int e = 0; e < extra_count; e++) {
                    int gs = netbufReadU8(&buf);
                    if (gs < 0 || gs >= GEVR_MAX_PLAYERS || gs == slot) { extra_count = -1; break; }
                    extra_slots[e] = gs;
                }
                if (extra_count < 0) break;
            }
            if (buf.error || netbufReadLeft(&buf)) break;
            if (rejoin && extra_count + 1 != s_local_count) {
                NET_ERR("Rejoin returned %d local seat(s), expected %d; leaving", extra_count + 1, s_local_count);
                enet_peer_disconnect(peer, 0);
                netMigrationGiveUpNow();
                break;
            }
            if (rejoin) {
                bool mismatch = false;
                for (int e = 0; e < extra_count; e++)
                    if (extra_slots[e] != s_local_slots[1 + e]) mismatch = true;
                if (mismatch) {
                    NET_ERR("Rejoin guest slots changed after host migration; leaving");
                    enet_peer_disconnect(peer, 0);
                    netMigrationGiveUpNow();
                    break;
                }
            }
            s_local_slot = slot;
            s_local_slots[0] = slot;
            s_local_count = 1 + extra_count;
            for (int e = 0; e < extra_count; e++) s_local_slots[1 + e] = extra_slots[e];
            for (int e = s_local_count; e < GEVR_MAX_LOCAL_PLAYERS; e++) s_local_slots[e] = -1;
            s_lobby_state.config = wcfg;
            s_host_slot = host;
            netImportCombatIdentity(&identity);
            s_state = NET_STATE_CLIENT_LOBBY;
            netSendClientCaps();
            strncpy(s_slot_app_version[s_local_slot], s_local_app_version, sizeof(s_slot_app_version[0]) - 1);
            netSendLocalAppVersion(s_server_peer);
            memcpy(s_slot_friend_code[s_local_slot], s_local_friend_code, sizeof(s_local_friend_code));
            if (s_local_friend_code[0]) netSendFriendCode(s_server_peer, s_local_slot, s_local_friend_code);
            s_slot_reload[s_local_slot] = s_local_reload;
            if (s_local_reload != NET_RELOAD_UNKNOWN) netSendReloadMode(s_server_peer, s_local_slot, s_local_reload);
            for (int e = 0; e < GEVR_MAX_LOCAL_PLAYERS; e++) s_look_asked[e] = -1;   /* the host reset the looks: ask again */
            uint8_t saved_items[4];
            for (int k = 0; k < 4; k++) saved_items[k] = netItemIndexOf(VrMpLoadout[k]) >= 0 ? VrMpLoadout[k] : netItem(0)->item;
            netLobbySetLoadout(saved_items);
            for (int e = 1; e < s_local_count; e++) {
                const NetLocalSeatConfig *sc = &s_local_seat_cfg[e];
                uint8_t gkit[4];
                for (int k = 0; k < 4; k++)
                    gkit[k] = (sc->configured && netItemIndexOf(sc->loadout[k]) >= 0) ? sc->loadout[k] : saved_items[k];
                netLobbySetLoadoutSlot(s_local_slots[e], gkit);
            }
            NET_LOG("Connected! Assigned local slot: %d (%d local seat(s)), stage: %d", s_local_slot, s_local_count, s_lobby_state.config.stage);
            break;
        }
        case NET_MSG_LOBBY_STATE: {
            if (netIsHost() || peer != s_server_peer) break;
            NetMsgLobbyState next = s_lobby_state;
            NetRoundSettings round;
            netbufReadMatchConfig(&buf, &next.config);
            if (!netReadRoundSettings(&buf, &round) || !netValidConfig(&next.config)) break;
            bool lobby_open = netbufReadU8(&buf) != 0;
            bool start_after_load = netbufReadU8(&buf) != 0;
            next.countdown_secs = netbufReadU8(&buf);
            bool valid = true;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
                if (!netReadLobbySlot(&buf, &next.slots[i])) valid = false;
            if (buf.error || netbufReadLeft(&buf) || !valid) break;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                if (s_lobby_state.slots[i].spectator != next.slots[i].spectator ||
                    (s_lobby_state.slots[i].connected && !next.slots[i].connected)) netVoiceForgetSlot((uint8_t)i);
                if (s_lobby_state.slots[i].connected && !next.slots[i].connected) {
                    netAnnounceSlotLeft(i, "DISCONNECTED");
                    netForgetPlayerScore(i);
                    s_slot_app_version[i][0] = 0;
                    s_slot_friend_code[i][0] = 0;
                    s_slot_reload[i] = NET_RELOAD_UNKNOWN;
                    s_remote_active[i] = false;
                    if (netLocalSeatOfSlot(i) > 0) netRemoveLocalSlotEntry(i);
                }
                /* one that had this round loaded and has not now: the host hears nothing from
                 * it (netAwayTick) and keeps its place; its copy waits out of the level, and
                 * the rounds that follow go on without it, until it has loaded one */
                const bool away = netSlotGoneQuiet(i, &next.slots[i], round.world_epoch);
                if (away && !s_slot_away[i]) {
                    netAnnounceSlotLeft(i, "LOST CONNECTION");
                    if (!netSlotIsLocalHuman(i)) s_remote_active[i] = false;
                } else if (!away && s_slot_away[i] && next.slots[i].connected && next.slots[i].loaded) {
                    netAnnounceSlotLeft(i, "IS BACK");
                }
                s_slot_away[i] = away;
            }
            if (s_local_slot >= 0 && s_lobby_state.slots[s_local_slot].spectator != next.slots[s_local_slot].spectator)
                for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netVoiceForgetSlot((uint8_t)i);
            bool voice_changed = s_round.config.voice_mode != round.config.voice_mode;
            for (int i=0;i<GEVR_MAX_PLAYERS;i++) if (s_lobby_state.slots[i].eliminated != next.slots[i].eliminated || s_round.team[i] != round.team[i]) voice_changed = true;
            if (voice_changed) for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
            s_lobby_received_us = sysGetMicroseconds();
            s_lobby_state = next;
            netNoteOccupants();
            netNoteDropRule(&round);
            s_round = round;netImportCombatIdentity(&round);
            netSyncRoundHandicaps();   /* a guest dropped in here, or a seat changed hands mid-round */
            s_lobby_open = lobby_open;
            s_start_after_load = start_after_load;
            break;
        }
        case NET_MSG_LOCAL_GUEST:
            netReceiveLocalGuest(peer, slot_id, &buf);
            break;
        case NET_MSG_LOBBY_READY: {
            netReceiveLobbyReady(peer, slot_id, &buf, size);
            break;
        }
        case NET_MSG_CLIENT_CAPS:
            netReceiveClientCaps(peer, slot_id, &buf, size);
            break;
        case NET_MSG_INPUT_CLASS:
            netReceiveInputClass(peer, slot_id, &buf, size);
            break;
        case NET_MSG_INPUT_CLASSES:
            netReceiveInputClasses(peer, &buf, size);
            break;
        case NET_MSG_PLATFORMS:
            netReceivePlatforms(peer, &buf, size);
            break;
        case NET_MSG_LOBBY_TEAM: {
            uint8_t team = netbufReadU8(&buf);
            if (netIsHost() && !buf.error && size == 9 && netPeerOwnsSlot(peer, slot_id))
                netSetSlotTeam(slot_id, team);
            break;
        }
        case NET_MSG_LOBBY_WATCH: {
            uint8_t want = netbufReadU8(&buf);
            if (netIsHost() && !buf.error && size == 9 && want <= 1 && netPeerOwnsSlot(peer, slot_id))
                netSetSlotWatch(slot_id, want);
            break;
        }
        case NET_MSG_LOBBY_HANDICAP: {
            /* a player's own health: never the host's mark, and only under the host's rule */
            uint8_t handicap = netbufReadU8(&buf);
            if (netIsHost() && !buf.error && size == 9 && netPeerOwnsSlot(peer, slot_id) && !netHandicapIsHosts(handicap))
                netSetSlotHandicap(slot_id, handicap, false);
            break;
        }
        case NET_MSG_LOBBY_CHARACTER: {
            /* in the lobby, and in a match: the body changes at the next load */
            if (!netIsHost()) break;
            /* netLobbySetCharacter sends the slot in the header, then one byte. */
            uint8_t chr_id = netbufReadU8(&buf);
            if (!buf.error && size == 9 && slot_id < s_max_players &&
                chr_id < netCharacterCount() && netPeerOwnsSlot(peer, slot_id)) {
                s_lobby_state.slots[slot_id].chr_id = chr_id;
                
                netBroadcastLobbyState();
            }
            break;
        }
        case NET_MSG_START_MATCH: {
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_CLIENT_LOBBY) break;
            NetRoundSettings round;
            if (!netReadRoundSettings(&buf, &round)) break;
            uint32_t seed = netbufReadU32(&buf);
            uint8_t num_players = netbufReadU8(&buf);
            uint8_t phase = netbufReadU8(&buf);
            if (buf.error || netbufReadLeft(&buf) || phase > NET_PHASE_IN_PROGRESS) break;
            if (netClientRoundUnplayable(&round)) break;
            netNoteDropRule(&round);
            s_round = round;netImportCombatIdentity(&round);
            s_max_players = netConfigSlots(&round.config);
            s_rng_seed = seed;
            extern void randomSetSeed(u32);
            randomSetSeed(s_rng_seed);
            (void)num_players;
            s_state = NET_STATE_INGAME;
            /* A late joiner stays in warmup until the reliable match snapshot arrives. */
            s_phase = phase == NET_PHASE_IN_PROGRESS ? NET_PHASE_WARMUP : (NetPhase)phase;
            s_waiting_for_match_snapshot = phase == NET_PHASE_IN_PROGRESS;
            s_joined_in_progress = phase == NET_PHASE_IN_PROGRESS && !s_rejoining;
            s_stage_ready_sent = false;
            for (int seat = 0; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
                int ls = seat == 0 ? s_local_slot : s_local_slots[seat];
                if (ls >= 0 && ls < GEVR_MAX_PLAYERS) s_lobby_state.slots[ls].loaded = 0;
            }
            NET_LOG("Starting match on stage %d! Seed: 0x%08X", s_lobby_state.config.stage, s_rng_seed);
            if (s_rejoining) {
                /* Back with the new host, or the same one: the stage is loaded already,
                 * so this is the load's end (STAGE_READY, then the snapshots) - unless
                 * the map changed meanwhile, which is a reload. */
                const bool stood_still = s_returning;
                s_rejoining = false;
                if (s_returning) netNotice("RECONNECTED");
                s_returning = false;
                /* One that stood still missed all that happened meanwhile (guards sent and
                 * killed, guns taken), and what the host tells a joiner is what differs from
                 * the level's setup: so it loads the level again, as any joiner. The title
                 * stage (a party's menus, the pre-match lobby) has nothing to miss. */
                if (netRoundMatchesLoadedMap(bossGetStageNum()) && (!stood_still || bossGetStageNum() == LEVELID_TITLE)) {
                    netStageLoaded();
                    s_stage_fade_in = false;
                } else {
                    s_round_reset_pending = true;
                }
            }
            break;
        }
        case NET_MSG_STAGE_READY:
            netReceiveStageReady(peer, &buf, size);
            break;
        case NET_MSG_ROUND_RESET: {
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) break;
            NetRoundSettings round;
            if (!netReadRoundSettings(&buf, &round) || netbufReadLeft(&buf)) break;
            if (netClientRoundUnplayable(&round)) break;
            netNoteDropRule(&round);
            s_round = round;netImportCombatIdentity(&round);
            s_phase = NET_PHASE_WARMUP;
            s_match_ended = false;
            s_round_reset_pending = true;
            s_stage_ready_sent = false;
            s_countdown_end_us = 0;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) s_remote_active[i] = false;
            for (int seat = 0; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
                int ls = seat == 0 ? s_local_slot : s_local_slots[seat];
                if (ls >= 0 && ls < GEVR_MAX_PLAYERS) s_lobby_state.slots[ls].loaded = 0;
            }
            break;
        }
        case NET_MSG_VOTE:
            netReceiveVote(peer, slot_id, &buf, size);
            break;
        case NET_MSG_VOTES: {
            if (netIsHost() || peer != s_server_peer || size != 9 + GEVR_MAX_PLAYERS) break;
            uint8_t kind = netbufReadU8(&buf);
            if (kind >= NET_BALLOT_COUNT) break;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                uint8_t vote = netbufReadU8(&buf);
                s_vote[kind][i] = vote < netBallotSize(kind) ? (int8_t)vote : -1;
            }
            break;
        }
        case NET_MSG_LOBBY_LOOK:
            netReceiveLobbyLook(peer, slot_id, &buf, size);
            break;
        case NET_MSG_LOBBY_PHOTO:
            netReceiveLobbyPhoto(peer, slot_id, data, size);
            break;
        case NET_MSG_HOUSE:
            netReceiveHouse(peer, data, size);
            break;
        case NET_MSG_LOBBY_LOADOUT: {
            /* a player's four spawn guns (config.loadouts); the lobby state carries them */
            if (!netIsHost() || size != 12) break;
            if (slot_id >= s_max_players || !netPeerOwnsSlot(peer, slot_id)) break;
            uint8_t items[4];
            for (int k = 0; k < 4; k++) items[k] = netbufReadU8(&buf);
            bool valid = !buf.error;
            for (int k = 0; k < 4; k++) if (netItemIndexOf(items[k]) < 0) valid = false;
            if (!valid) break;
            memcpy(s_lobby_state.slots[slot_id].loadout, items, sizeof(items));
            netBroadcastLobbyState();
            break;
        }
        case NET_MSG_LOBBY_HANDOFF: {
            /* what a client keeps to carry the match on without the host */
            if (netIsHost() || peer != s_server_peer) break;
            char *code = netbufReadStr(&buf);
            const char *code_end = (const char *)buf.data + buf.rp;
            char *token = netbufReadStr(&buf);
            const char *token_end = (const char *)buf.data + buf.rp;
            char *name = netbufReadStr(&buf);
            const char *name_end = (const char *)buf.data + buf.rp;
            uint8_t max_players = netbufReadU8(&buf);
            if (buf.error || !code || !token || !name) break;
            snprintf(s_lobby_code, sizeof(s_lobby_code), "%.*s", (int)(code_end - code), code);
            snprintf(s_lobby_token, sizeof(s_lobby_token), "%.*s", (int)(token_end - token), token);
            netCleanName(s_game_name, name, name_end);
            if (max_players >= 2 && max_players <= GEVR_MAX_PLAYERS) s_lobby_max_players = max_players;
            NET_LOG("Lobby handoff kept: code %s, game '%s', %d players", s_lobby_code[0] ? "yes" : "none", s_game_name, max_players);
            break;
        }
        case NET_MSG_COOP_END: {
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME || size < 14) break;
            uint8_t result = netbufReadU8(&buf);
            uint8_t next = netbufReadU8(&buf);
            uint32_t delay = netbufReadU32(&buf);
            bool in[GEVR_MAX_PLAYERS];
            uint16_t kills[GEVR_MAX_PLAYERS], hits[GEVR_MAX_PLAYERS][NET_COOP_TALLY_REGS];
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                in[i] = netbufReadU8(&buf) != 0;
                kills[i] = netbufReadU16(&buf);
                for (int r = 0; r < NET_COOP_TALLY_REGS; r++) hits[i][r] = netbufReadU16(&buf);
            }
            if (buf.error || netbufReadLeft(&buf) || result > NET_COOP_RESULT_ABORTED || !netCoopStageValid(next) ||
                !netCoopActive()) break;
            (void)delay;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                s_coop_tally_in[i] = in[i];
                s_coop_tally_kills[i] = kills[i];
                memcpy(s_coop_tally_hits[i], hits[i], sizeof(hits[i]));
                if (in[i]) netCoopTallyName(i);
            }
            s_coop_tally_valid = true;
            netCoopApplyEnd(result);
            break;
        }
        case NET_MSG_HORDE_STATE:
            if (s_state != NET_STATE_INGAME || !netHordeActive()) break;
            if (!netIsHost()) {
                if (peer == s_server_peer) netHordeReceive(&buf);
            } else if (slot_id < 4 && netPeerOwnsSlot(peer, slot_id)) {
                netHordeReceiveClient(slot_id, &buf);
            }
            break;
        case NET_MSG_COOP_MENU:
            /* the party's menus: the host's screen (net_coop_menu.c) */
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) break;
            netCoopReceiveMenu(&buf);
            break;
        case NET_MSG_CHR_STATE:
        case NET_MSG_CHR_SPAWN:
        case NET_MSG_CHR_REMOVE:
        case NET_MSG_COOP_DAMAGE:
        case NET_MSG_COOP_MISSION:
        case NET_MSG_COOP_TEXT:
        case NET_MSG_COOP_GRANT:
        case NET_MSG_CHR_AI:
        case NET_MSG_CHR_REMAP:
        case NET_MSG_COOP_JOIN:
        case NET_MSG_COOP_CINEMA:
        case NET_MSG_COOP_ALLY:
        case NET_MSG_COOP_CLOCK:
        case NET_MSG_COOP_SCRIPT:
        case NET_MSG_COOP_SHOT:
        case NET_MSG_COOP_WOUND:
        case NET_MSG_COOP_POKES:
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME) break;
            netCoopReceive(msg_type, slot_id, 1, &buf);
            break;
        case NET_MSG_COOP_GUN:
            /* a guard's dropped gun (net_coop.c): the host's word, or a teammate's pickup or shot to the host */
            if (s_state != NET_STATE_INGAME) break;
            if (!netIsHost() && peer == s_server_peer) netCoopReceive(msg_type, slot_id, 1, &buf);
            else if (netIsHost() && slot_id < GEVR_MAX_PLAYERS && netPeerOwnsSlot(peer, slot_id))
                netCoopReceive(msg_type, slot_id, 0, &buf);
            break;
        case NET_MSG_PLAYER_DROP:
            /* Co-op & Horde player-dropped weapon (#409, next protocol): host broadcasts or client requests */
            if (s_state != NET_STATE_INGAME) break;
            if (!netIsHost() && peer == s_server_peer) netCoopReceive(msg_type, slot_id, 1, &buf);
            else if (netIsHost() && slot_id < GEVR_MAX_PLAYERS && netPeerOwnsSlot(peer, slot_id))
                netCoopReceive(msg_type, slot_id, 0, &buf);
            break;
        case NET_MSG_COOP_HIT:
        case NET_MSG_COOP_EVENT:
            if (!netIsHost() || s_state != NET_STATE_INGAME || slot_id >= GEVR_MAX_PLAYERS ||
                !netPeerOwnsSlot(peer, slot_id)) break;
            netCoopReceive(msg_type, slot_id, 0, &buf);
            break;
        case NET_MSG_COOP_TANK:
            /* a player's driven tank: the host poses its own and relays it (net_coop.c netCoopSendTank) */
            if (s_state != NET_STATE_INGAME || slot_id >= GEVR_MAX_PLAYERS || (int)slot_id == s_local_slot ||
                netSlotIsLocalHuman(slot_id)) break;
            if (netIsHost()) {
                if (s_client_peers[slot_id] != peer || !netPeerOwnsSlot(peer, slot_id)) break;
                if (size > 8 && (data[8] & NET_COOP_TANK_DRIVEN))
                    netBroadcastPacket(data, size, NET_CHAN_PLAYER_STATE, 0, peer);
                else
                    netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            } else if (peer != s_server_peer) {
                break;
            }
            netCoopReceive(msg_type, slot_id, !netIsHost(), &buf);
            break;
        case NET_MSG_COUNTDOWN: {
            if (netIsHost() || peer != s_server_peer || size != 12) break;
            uint32_t ms = netbufReadU32(&buf);
            s_countdown_end_us = ms ? sysGetMicroseconds() + (uint64_t)ms * 1000 : 0;
            break;
        }
        case NET_MSG_ROUND_NOTICE:
            netReceiveRoundNotice(peer, &buf, size);
            break;
        case NET_MSG_CATCH_STATE:
            netCatchReceive(peer, &buf);
            break;
        case NET_MSG_CTF_STATE:
            netCtfReceive(peer, &buf);
            break;
        case NET_MSG_SND_STATE:
            netSndReceive(peer, &buf);
            break;
        case NET_MSG_SND_ACT:
            netSndReceiveAsk(peer, slot_id, &buf, size);
            break;
        case NET_MSG_MATCH_END: {
            if (netIsHost() || peer != s_server_peer || size != 8 ||
                s_state != NET_STATE_INGAME || s_phase != NET_PHASE_IN_PROGRESS) break;
            s_match_ended = true;
            for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
            mpCalculateAwards(false);
            break;
        }
        case NET_MSG_ROUND_PHASE: {
            if (netIsHost() || peer != s_server_peer || size != 9) break;
            uint8_t phase = netbufReadU8(&buf);
            if (phase != NET_PHASE_WARMUP && phase != NET_PHASE_IN_PROGRESS) break;
            netTransitionRoundPhase((NetPhase)phase);
            for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i);
            break;
        }
        case NET_MSG_MATCH_SNAPSHOT: {
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME ||
                s_local_slot < 0) break;
            bool game_over = netbufReadU8(&buf) != 0;
            u32 clock = netbufReadU32(&buf);
            NetRoundSettings round;
            NetMatchConfig pending;
            uint8_t teams[GEVR_MAX_PLAYERS], eliminated[GEVR_MAX_PLAYERS], order_out[GEVR_MAX_PLAYERS];
            uint16_t ping[GEVR_MAX_PLAYERS];
            if (!netReadRoundSettings(&buf, &round)) break;
            netbufReadMatchConfig(&buf, &pending);
            if (!netValidConfig(&pending)) break;
            bool valid_roster = true;
            for (int i=0;i<GEVR_MAX_PLAYERS;i++) {
                teams[i]=netbufReadU8(&buf); eliminated[i]=netbufReadU8(&buf);
                ping[i]=netbufReadU16(&buf); order_out[i]=netbufReadU8(&buf);
                if (teams[i]>NET_TEAM_NONE || eliminated[i]>1 || order_out[i]>GEVR_MAX_PLAYERS) valid_roster=false;
            }
            if (!valid_roster || buf.error) break;
            u32 score_bank[GEVR_MAX_PLAYERS];
            u32 scores[GEVR_MAX_PLAYERS][GEVR_MAX_PLAYERS];
            uint8_t occupied[GEVR_MAX_PLAYERS], special[GEVR_MAX_PLAYERS];
            float state[GEVR_MAX_PLAYERS][7];
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                score_bank[i] = netbufReadU32(&buf);
                for (int j = 0; j < GEVR_MAX_PLAYERS; j++) scores[i][j] = netbufReadU32(&buf);
            }
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                occupied[i] = netbufReadU8(&buf);
                for (int j = 0; j < 7; j++) state[i][j] = netbufReadF32(&buf);
                special[i] = netbufReadU8(&buf);
            }
            if (buf.error || netbufReadLeft(&buf) != 0) break;
            netNoteDropRule(&round);
            s_round = round;netImportCombatIdentity(&round);
            netSyncRoundHandicaps();
            s_lobby_state.config = pending;
            s_lobby_received_us = sysGetMicroseconds();
            for (int i=0;i<GEVR_MAX_PLAYERS;i++) {
                s_lobby_state.slots[i].team=teams[i];
                s_lobby_state.slots[i].eliminated=eliminated[i];
                s_lobby_state.slots[i].ping_ms=ping[i];
                g_playerPlayerData[i].order_out_in_yolt=order_out[i];
                netVoiceForgetSlot((uint8_t)i);
            }
            D_80048394 = (s32)clock;
            D_800483A8 = (s32)clock;
            for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                g_playerPlayerData[i].gevr_score_bank = (s32)score_bank[i];
                for (int j = 0; j < GEVR_MAX_PLAYERS; j++)
                    g_playerPlayerData[i].kill_counts[j] = (s32)scores[i][j];
                if (i == s_local_slot || !occupied[i] || !g_playerPointers[i] ||
                    !g_playerPointers[i]->prop) continue;
                struct player *pl = g_playerPointers[i];
                pl->prop->pos.x = state[i][0];
                pl->prop->pos.y = state[i][1];
                pl->prop->pos.z = state[i][2];
                pl->pos = pl->prop->pos;
                pl->vv_theta = state[i][3];
                pl->vv_verta = state[i][4];
                pl->bondhealth = state[i][5];
                pl->bondarmour = state[i][6];
                pl->bonddead = pl->bondhealth <= 0;
                if (special[i] & 1) netTakeSpecialItem(i, ITEM_TOKEN);
                if (special[i] & 2) netTakeSpecialItem(i, ITEM_GOLDENGUN);
            }
            s_phase = NET_PHASE_IN_PROGRESS;
            s_waiting_for_match_snapshot = false;
            s_match_ended = game_over;
            if (game_over) mpCalculateAwards(false);
            break;
        }
        case NET_MSG_AMMO_STATE: {
            if (!netIsHost() && peer == s_server_peer && s_state == NET_STATE_INGAME &&
                netPlayersWereTicked()) netApplyAmmoPacket(&buf);
            break;
        }
        case NET_MSG_AMMO_IMPULSE: {
            if (!netIsHost() || s_state != NET_STATE_INGAME || !netPlayersWereTicked() ||
                !netAcceptPlayerEvent(peer,slot_id) || netSlotIsSpectator(slot_id)) break;
            u8 stage=netbufReadU8(&buf);uint32_t epoch=netbufReadU32(&buf);u16 index=netbufReadU16(&buf);coord3d dir;
            for(int i=0;i<3;i++) dir.f[i]=netbufReadF32(&buf);
            if (buf.error || netbufReadLeft(&buf) || stage != s_round.config.stage || epoch != s_round.world_epoch || index >= 0x8000) break;
            float len=dir.x*dir.x+dir.y*dir.y+dir.z*dir.z;
            if (!isfinite(len) || len < .5f || len > 1.5f) break;
            ObjectRecord *obj=netObjectByIndex(index,PROPDEF_AMMO);
            if (gevrAmmoNetworked(obj)) gevrAmmoImpulseWorld(obj,&dir);
            break;
        }
        case NET_MSG_WORLD_SNAPSHOT: {
            if (netIsHost() || peer != s_server_peer || s_state != NET_STATE_INGAME ||
                !g_CurrentSetup.propDefs) break;
            u8 count = netbufReadU8(&buf);
            if (count == 0 || count > 24 || size != 9u + (size_t)count * 18u) break;
            for (int i = 0; i < count; i++) {
                u16 index = netbufReadU16(&buf);
                u8 type = netbufReadU8(&buf);
                u8 has_prop = netbufReadU8(&buf);
                u8 enabled = netbufReadU8(&buf);
                u32 runtime = netbufReadU32(&buf);
                float position = netbufReadF32(&buf);
                u8 state = netbufReadU8(&buf);
                u32 regen = netbufReadU32(&buf);
                if (buf.error) break;
                if (index >= 0x8000) continue; /* pool slots are not a shared identity */
                ObjectRecord *obj = netObjectByIndex(index, type);
                if (!obj) continue;
                if (!has_prop) {
                    if (obj->prop) objFreePermanently(obj, true);
                    continue;
                }
                if (!obj->prop) continue;
                const u32 mask = RUNTIMEBITFLAG_REMOVE | RUNTIMEBITFLAG_DESTROYED |
                                 RUNTIMEBITFLAG_BEENOPENED;
                obj->runtime_bitflags = (obj->runtime_bitflags & ~mask) | (runtime & mask);
                if ((type == PROPDEF_GLASS || type == PROPDEF_TINTED_GLASS) && (runtime & RUNTIMEBITFLAG_REMOVE))
                    obj->state |= PROPSTATE_DESTROYED; /* join mid-shatter: remove without replaying the shards */
                if (enabled) chrpropEnable(obj->prop);
                else if (!regen && !obj->prop->parent && (obj->prop->flags & PROPFLAG_ENABLED))
                    /* taken before this player joined, or in someone's hands: out of the world, as
                     * there. Only hidden, it stayed on the floor to be walked over: a second key */
                    propExecuteTickOperation(obj->prop, TICKOP_DISABLE);
                else chrpropDisable(obj->prop);
                obj->prop->timetoregen = (s32)regen;
                if (type == PROPDEF_DOOR) {
                    DoorRecord *door = (DoorRecord *)obj;
                    door->openPosition = position;
                    door->openstate = (s8)state;
                    doorUpdateBbox(door);
                    extern void doorBuildClippedVertices(DoorRecord *door);
                    doorBuildClippedVertices(door);
                }
            }
            break;
        }
        case NET_MSG_PLAYER_STATE: {
            int slot = slot_id;
            if (s_state == NET_STATE_INGAME && slot >= 0 && slot < s_max_players &&
                slot != s_local_slot && !netSlotIsLocalHuman(slot) && s_lobby_state.slots[slot].connected &&
                s_lobby_state.slots[slot].loaded && !s_lobby_state.slots[slot].spectator &&
                ((!netIsHost() && peer == s_server_peer) ||
                 (netIsHost() && slot != s_host_slot && netPeerOwnsSlot(peer, slot)))) {
                struct netplayermove move;
                netbufReadPlayerMove(&buf, &move);
                if (buf.error || netbufReadLeft(&buf) != 0 || move.epoch!=s_combat_epoch || move.life_id!=s_hit_life[slot]) break;
                if(s_remote_active[slot] && (int32_t)(move.tick-s_remote_moves[slot].tick)<=0)break;
                if(!s_remote_active[slot])memset(&s_avatar_history[slot],0,sizeof(s_avatar_history[slot]));
#ifdef GEVR_PC
                netTestSilence(slot);
#endif
                gevrPosePush(&s_avatar_history[slot],&move.avatar,move.pos.f,move.epoch,move.life_id,sysGetMicroseconds());
                {
                    const struct netplayermove *last = &s_remote_moves[slot];
                    const u32 now = move.ucmd;
                    move.ucmd = netFireKept(last->ucmd, now, UCMD_FIRE, !s_remote_active[slot] || s_remote_move_played[slot],
                                            !move.dead && last->life_id == move.life_id && last->weaponnum == move.weaponnum);
                    move.ucmd = netFireKept(last->ucmd, move.ucmd, UCMD_FIRE_LEFT, !s_remote_active[slot] || s_remote_move_played[slot],
                                            !move.dead && last->life_id == move.life_id && last->weaponnum_left == move.weaponnum_left);
                    s_remote_moves[slot] = move;
                    s_remote_move_played[slot] = false;
                    move.ucmd = now;   /* the host's hit check reads the move as sent */
                }
                if (netIsHost()) netObserveHitMove(slot,&move);
                
                /* Mirror to legacy NetMsgPlayerState for components that read it */
                s_remote_players[slot].header.slot_id = (uint8_t)slot;
                s_remote_players[slot].sequence = move.tick;
                s_remote_players[slot].pos_x = move.pos.x;
                s_remote_players[slot].pos_y = move.pos.y;
                s_remote_players[slot].pos_z = move.pos.z;
                s_remote_players[slot].head_yaw = move.angles[0];
                s_remote_players[slot].head_pitch = move.angles[1];
                s_remote_players[slot].stance = (uint8_t)move.crouchpos;
                s_remote_players[slot].weapon_id = (uint8_t)move.weaponnum;
                s_remote_players[slot].is_firing = (move.ucmd & UCMD_FIRE) ? 1 : 0;
                s_remote_players[slot].hand_x = move.handpos.x;
                s_remote_players[slot].hand_y = move.handpos.y;
                s_remote_players[slot].hand_z = move.handpos.z;
                s_remote_players[slot].hand_pitch = move.handrot.x;
                s_remote_players[slot].hand_yaw = move.handrot.y;
                s_remote_players[slot].hand_roll = move.handrot.z;
                
                s_remote_active[slot] = true;
                
                /* If host, relay to other clients */
                if (netIsHost()) {
                    netBroadcastPacket(data, size, NET_CHAN_PLAYER_STATE, ENET_PACKET_FLAG_UNSEQUENCED, peer);
                }
            }
            break;
        }
        case NET_MSG_HIT_REPORT: {
            if(netIsHost() && slot_id<GEVR_MAX_PLAYERS && netPeerOwnsSlot(peer, slot_id))
                netReceiveHitReport(slot_id,&buf);
            break;
        }
        case NET_MSG_DAMAGE_EVENT: netReceiveDamageEvent(peer,slot_id,&buf);break;
        case NET_MSG_RESPAWN: netReceiveRespawn(peer,slot_id,&buf,data,size);break;
        case NET_MSG_PROJECTILE: {
            if (netSlotIsSpectator(slot_id)) break;
            extern void gevrNetSpawnProjectile(s32 slot, s32 kind, s32 hand, s32 item, const coord3d *pos,
                                               const coord3d *vel, const f32 *rot9, const coord3d *extra, s32 cooktimer);
            int slot = slot_id;
            uint8_t kind = netbufReadU8(&buf);
            uint8_t hand = netbufReadU8(&buf);
            uint8_t item = netbufReadU8(&buf);
            int32_t cooktimer = (int32_t)netbufReadU32(&buf);
            coord3d pos, vel, extra;
            f32 rot[9];
            netbufReadCoord(&buf, &pos);
            netbufReadCoord(&buf, &vel);
            for (int i = 0; i < 9; i++) rot[i] = netbufReadF32(&buf);
            netbufReadCoord(&buf, &extra);
            if (buf.error || netbufReadLeft(&buf) != 0 || !netAcceptPlayerEvent(peer, slot)) break;
            if (kind < 1 || kind > 5 || hand > 1 || item >= ITEM_IDS_MAX ||
                !netCoordFinite(&pos) || !netCoordFinite(&vel) || !netCoordFinite(&extra)) break;
            bool rotok = true;
            for (int i = 0; i < 9; i++) rotok = rotok && isfinite(rot[i]) && fabsf(rot[i]) < 100.0f;
            if (!rotok) break;
            if (netIsHost()) {
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            if (netPlayersWereTicked()) {
                NET_LOG("projectile rx: slot %d kind %d item %d", slot, kind, item);
                gevrNetSpawnProjectile(slot, kind, hand, item, &pos, &vel, rot, &extra, cooktimer);
            }
            break;
        }
        case NET_MSG_EXPLOSION: {
            if (netSlotIsSpectator(slot_id)) break;
            extern void gevrNetExplosionReceive(s32 slot, s32 type, coord3d *pos, u8 room, s32 ground, s32 flag8, s32 world);
            int slot = slot_id;
            uint8_t type = netbufReadU8(&buf);
            uint8_t room = netbufReadU8(&buf);
            uint8_t flags = netbufReadU8(&buf);
            coord3d pos;
            netbufReadCoord(&buf, &pos);
            if (buf.error || netbufReadLeft(&buf) != 0 || !netAcceptPlayerEvent(peer, slot) ||
                !netCoordFinite(&pos) || (flags & ~7) ||
                ((flags & 4) && (netIsHost() || slot != s_host_slot || !netCoopActive()))) break;
            if (netIsHost()) {
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            if (netPlayersWereTicked()) {
                NET_LOG("explosion rx: slot %d type %d at %.0f,%.0f,%.0f", slot, type, pos.x, pos.y, pos.z);
                gevrNetExplosionReceive(slot, type, &pos, room, (flags & 1) != 0, (flags & 2) != 0, (flags & 4) != 0);
            }
            break;
        }
        case NET_MSG_OBJECT_STATE: {
            if (netSlotIsSpectator(slot_id)) break;
            extern void gevrNetDoorApply(PropRecord *prop, PropRecord *byprop, s32 state);
            int slot = slot_id;
            uint16_t index = netbufReadU16(&buf);
            uint8_t type = netbufReadU8(&buf);
            uint8_t action = netbufReadU8(&buf);
            int8_t value = netbufReadS8(&buf);
            if (buf.error || netbufReadLeft(&buf) != 0 || !netAcceptPlayerEvent(peer, slot) ||
                !g_CurrentSetup.propDefs) break;
            /* A client cannot break glass on behalf of the host. */
            if (action == NET_OBJECT_GLASS_BREAK && (netIsHost() || slot != s_host_slot || !netCoopActive())) break;
            if (netIsHost()) {
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            if (!netPlayersWereTicked()) break;
            if (action == NET_OBJECT_SPECIAL_TAKEN) {
                netTakeSpecialItem(slot, (uint8_t)value);
                break;
            }
            if (action == NET_OBJECT_DESTROYED) {
                /* the host's word for anyone's, a teammate's for its own (netSendObjectDestroyed) */
                extern bool check_if_destroyable_object_type(PropDefHeaderRecord *obj);
                extern void gevrNetObjectDestroyed(ObjectRecord *obj, s32 playernum);
                if (!netCoopActive() || index >= 0x8000 || type == PROPDEF_DOOR || type == PROPDEF_GLASS ||
                    type == PROPDEF_TINTED_GLASS) break;
                if (slot == s_host_slot && !netIsHost() ? (value < -1 || value >= s_max_players) : value != slot) break;
                /* the type first: an index may name a setup command that is no object */
                ObjectRecord *wreck = setupGetPtrToCommandByIndex(index);
                if (!wreck || wreck->type != type || !check_if_destroyable_object_type((PropDefHeaderRecord *)wreck) ||
                    !wreck->prop) break;
                NET_LOG("object rx: slot %d index 0x%04x type %d destroyed by %d", slot, index, type, value);
                s_object_destroyed_rx = 1;
                gevrNetObjectDestroyed(wreck, value);
                s_object_destroyed_rx = 0;
                break;
            }
            if (index >= 0x8000) break; /* pool slots are not a shared identity (netSendObjectEvent) */
            ObjectRecord *obj = netObjectByIndex(index, type);
            if (!obj || !obj->prop) break;
            NET_LOG("object rx: slot %d index 0x%04x action %d value %d", slot, index, action, value);
            if (action == NET_OBJECT_PICKUP) {
                extern void gevrCoopObjectCollected(ObjectRecord *obj);
                if (obj->prop->type != PROP_TYPE_OBJ && obj->prop->type != PROP_TYPE_WEAPON) break;
                /* co-op: a list's equip still waiting here for its guard came before this on the host */
                gevrCoopObjectCollected(obj);
                if (obj->prop->parent && obj->prop->parent->type == PROP_TYPE_CHR) {
                    /* a guard holds it here (a list gave it him: Facility's decoder on Dr. Doak) and the
                     * host's list gave it to its Bond: out of his hands, as on the host (propExecuteTickOperation
                     * TICKOP_GIVETOPLAYER), or his death drops a second one */
                    objDetach(obj->prop);   /* first: the other clears the links his other things hang on */
                    propExecuteTickOperation(obj->prop, TICKOP_DISABLE);
                }
                if (obj->state & PROPSTATE_RESPAWN) {
                    /* Gone here too, and back on the sender's timer. Already
                     * regenerating here (collected a moment earlier on this
                     * headset, or a late event): the timer restarts, so it
                     * cannot come back before the sender's does. */
                    if ((obj->prop->flags & PROPFLAG_ENABLED) && obj->prop->timetoregen <= 0)
                        propExecuteTickOperation(obj->prop, TICKOP_FREE);
                    else
                        obj->prop->timetoregen = 0x4B0;
                } else if (value == TICKOP_GIVETOPLAYER) {
                    /* kept on the collector's player there; hidden here, and co-op's keys and
                     * mission items are everyone's */
                    if (obj->prop->flags & PROPFLAG_ENABLED) propExecuteTickOperation(obj->prop, TICKOP_DISABLE);
                    gevrCoopItemTaken(obj, value);
                } else {
                    /* freed for good there (objFree in propPickupByPlayer) */
                    objFreePermanently(obj, TRUE);
                }
            } else if (action == NET_OBJECT_GLASS_BREAK) {
                if ((type == PROPDEF_GLASS || type == PROPDEF_TINTED_GLASS) && !(obj->state & PROPSTATE_DESTROYED)) {
                    extern void sub_GAME_7F04DCB4(ObjectRecord *obj);
                    sub_GAME_7F04DCB4(obj);
                }
            } else if (action == NET_OBJECT_DOOR_HOLD) {
                /* co-op (#379): the host holds a list's locked door open; this headset's timer must not shut it */
                if (!netIsHost() && slot == s_host_slot && obj->type == PROPDEF_DOOR && obj->prop->type == PROP_TYPE_DOOR) {
                    DoorRecord *door = (DoorRecord *)obj;
                    if (value) {
                        door->flags |= PROPFLAG_DOOR_KEEPOPEN;
                        if (door->openstate == DOORSTATE_CLOSING || (door->openstate == DOORSTATE_STATIONARY && door->openPosition < 0.5f))
                            gevrNetDoorApply(obj->prop, NULL, DOORSTATE_OPENING);
                    } else door->flags &= ~PROPFLAG_DOOR_KEEPOPEN;
                }
            } else if (action == NET_OBJECT_DOOR_LOCK) {
                /* co-op: the host's script locked or unlocked it */
                if (!netIsHost() && slot == s_host_slot && obj->type == PROPDEF_DOOR && obj->prop->type == PROP_TYPE_DOOR)
                    ((DoorRecord *)obj)->keyflags = (((DoorRecord *)obj)->keyflags & ~0xFFu) | (u8)value;
            } else if (action == NET_OBJECT_DOOR) {
                if (value == DOORSTATE_WAITING) value = DOORSTATE_OPENING; /* opened, held for its sibling door */
                if (obj->type == PROPDEF_DOOR && obj->prop->type == PROP_TYPE_DOOR &&
                    (value == DOORSTATE_OPENING || value == DOORSTATE_CLOSING)) {
                    struct player *by = g_playerPointers[slot];
                    gevrNetDoorApply(obj->prop, by ? by->prop : NULL, value);
                }
            }
            break;
        }
        case NET_MSG_FORCE_PULL: {
            extern int gevrPullNetClaim(int slot, int hand, ObjectRecord *obj);
            extern void gevrPullNetRefused(int hand);
            extern void gevrPullNetReceive(int slot, int phase, int hand, ObjectRecord *obj, int type, int item,
                                           int aux, int guard, const float *pos, const float *vel, float dur, int timer);
            NetForcePull fp;
            if (!netbufReadForcePull(&buf, &fp) || netbufReadLeft(&buf) != 0) break;
            if (fp.phase == GEVR_PULL_NET_REFUSED) {
                if (!netIsHost() && peer == s_server_peer && fp.aux == s_local_slot && netPlayersWereTicked())
                    gevrPullNetRefused(fp.hand);
                break;
            }
            int slot = slot_id;
            if (netSlotIsSpectator(slot) || !netAcceptPlayerEvent(peer, slot)) break;
            ObjectRecord *obj = NULL;
            if (fp.index != GEVR_PULL_NET_NONE) {
                if (fp.index >= 0x8000 || !g_CurrentSetup.propDefs) break;
                obj = netObjectByIndex(fp.index, fp.type);
            }
            /* The host settles two pulls on one pickup: the first claim has it */
            if (netIsHost() && fp.phase == GEVR_PULL_NET_FLY && obj && netPlayersWereTicked()
                && !gevrPullNetClaim(slot, fp.hand, obj)) {
                netSendForcePullRefused(slot, &fp);
                break;
            }
            if (netIsHost()) {
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            if (!netPlayersWereTicked()) break;
            NET_LOG("pull rx: slot %d phase %d hand %d index 0x%04x item %d", slot, fp.phase, fp.hand, fp.index, fp.item);
            f32 pos[3] = { fp.pos.x, fp.pos.y, fp.pos.z }, vel[3] = { fp.vel.x, fp.vel.y, fp.vel.z };
            gevrPullNetReceive(slot, fp.phase, fp.hand, obj, fp.type, fp.item == 0xFF ? -1 : fp.item, fp.aux,
                               fp.guard == GEVR_PULL_NET_NONE ? -1 : fp.guard, pos, vel, fp.dur, fp.timer);
            break;
        }
        case NET_MSG_FIRE_EVENT: {
            uint8_t weapon = netbufReadU8(&buf);
            (void)weapon;
            if (netIsHost() && !buf.error && slot_id >= 0 && slot_id < s_max_players &&
                netPeerOwnsSlot(peer, slot_id) && netSlotOccupied(slot_id)) {
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            break;
        }
        case NET_MSG_VOIP_FRAME: {
            if (s_state != NET_STATE_INGAME && s_state != NET_STATE_HOSTING_LOBBY &&
                s_state != NET_STATE_CLIENT_LOBBY) break;
            if (slot_id >= GEVR_MAX_PLAYERS || slot_id == s_local_slot || netSlotIsLocalHuman(slot_id) ||
                !s_lobby_state.slots[slot_id].connected) break;
            if (netIsHost()) {
                if (slot_id == s_host_slot || !netPeerOwnsSlot(peer, slot_id)) break;
            } else if (peer != s_server_peer) break;
            const uint32_t sequence = netbufReadU32(&buf);
            const uint16_t payload_size = netbufReadU16(&buf);
            if (buf.error || payload_size == 0 || payload_size > GEVR_VOIP_MAX_BYTES ||
                netbufReadLeft(&buf) != payload_size || size != 14u + payload_size) break;
            netVoiceReceive(slot_id, sequence, data + buf.rp, payload_size);
            if (netIsHost()) {
                for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
                    ENetPeer *dst = s_client_peers[i];
                    if (dst && dst != peer && !netPeerSeenBefore(i, dst) && netPeerVoiceSameGroup(dst, slot_id))
                        enet_peer_send(dst, NET_CHAN_VOIP, enet_packet_create(data, size, ENET_PACKET_FLAG_UNSEQUENCED));
                }
            }
            break;
        }
        case NET_MSG_APP_VERSION: {
            uint8_t slot = slot_id;
            if (slot >= GEVR_MAX_PLAYERS) break;
            char *ver = netbufReadStr(&buf);
            if (!ver || buf.error) break;
            strncpy(s_slot_app_version[slot], ver, sizeof(s_slot_app_version[slot]) - 1);
            s_slot_app_version[slot][sizeof(s_slot_app_version[slot]) - 1] = '\0';
            NET_LOG("Received app version from slot %d: %s", slot, s_slot_app_version[slot]);
            if (netIsHost()) {
                /* Copy version onto any local guest slots sharing this peer too */
                if (netPeerOwnsSlot(peer, slot)) {
                    uint32_t mask = netPeerSlotMask(peer);
                    for (int k = 0; k < GEVR_MAX_PLAYERS; k++) {
                        if (k != slot && (mask & (1u << k)) && s_client_peers[k] == peer) {
                            strncpy(s_slot_app_version[k], s_slot_app_version[slot], sizeof(s_slot_app_version[0]) - 1);
                            s_slot_app_version[k][sizeof(s_slot_app_version[0]) - 1] = '\0';
                        }
                    }
                }
                /* Relay peer's version to all other clients */
                netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            }
            break;
        }
        case NET_MSG_FRIEND_CODE: {
            /* a player's own only: the host takes it from the peer in that seat, a guest from the host */
            if (slot_id >= GEVR_MAX_PLAYERS) break;
            if (netIsHost()) {
                if (!netPeerOwnsSlot(peer, slot_id)) break;
            } else if (peer != s_server_peer) break;
            char *code = netbufReadStr(&buf);
            if (!code || buf.error || !netFriendCodeValid(code)) break;
            snprintf(s_slot_friend_code[slot_id], sizeof(s_slot_friend_code[slot_id]), "%s", code);
            if (netIsHost()) netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            break;
        }
        case NET_MSG_RELOAD_MODE: {
            /* a player's own only, as NET_MSG_FRIEND_CODE */
            if (slot_id >= GEVR_MAX_PLAYERS) break;
            if (netIsHost()) {
                if (!netPeerOwnsSlot(peer, slot_id)) break;
            } else if (peer != s_server_peer) break;
            const uint8_t mode = netbufReadU8(&buf);
            if (buf.error || mode > NET_RELOAD_HAND) break;
            s_slot_reload[slot_id] = mode;
            if (netIsHost()) netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, peer);
            break;
        }
        default:
            break;
    }
}

/* ---- Ballots (mpmenu.c NEXT MAP / NEXT WEAPONS rows) ---- */

static int netBallotSize(int kind) {
    return kind == NET_BALLOT_STAGE ? netStageCount() : netWeaponSetCount();
}

/* slot < 0: everyone's */
static void netClearVotes(int slot) {
    for (int k = 0; k < NET_BALLOT_COUNT; k++)
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
            if (slot < 0 || i == slot) s_vote[k][i] = -1;
}

int netGetVote(int kind, int slot) {
    return kind >= 0 && kind < NET_BALLOT_COUNT && slot >= 0 && slot < GEVR_MAX_PLAYERS ? s_vote[kind][slot] : -1;
}

static void netBroadcastVotes(int kind) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || kind < 0 || kind >= NET_BALLOT_COUNT) return;
    u8 raw[9 + GEVR_MAX_PLAYERS];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_VOTES);
    netbufWriteU8(&buf, (uint8_t)s_local_slot);
    netbufWriteU8(&buf, (uint8_t)kind);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        netbufWriteU8(&buf, s_vote[kind][i] < 0 ? 0xFF : (uint8_t)s_vote[kind][i]);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

static void netBroadcastAllVotes(void) {
    for (int k = 0; k < NET_BALLOT_COUNT; k++) netBroadcastVotes(k);
}

/* The pre-match lobby's ballot closes with its START: the tally is taken as the countdown begins
 * (netTryHostStartRequest). A vote then missed this match and stood in the next one's. (In a
 * match the votes are for the round after it, at any time.) */
int netBallotOpen(void) {
    return s_state == NET_STATE_INGAME && s_lobby_state.config.next_round == NET_NEXT_VOTE &&
           !(s_round.lobby && s_countdown_end_us);
}

/* a player's vote on a ballot: the host keeps the tally and tells everyone */
static void netReceiveVote(ENetPeer *peer, int slot, struct netbuf *buf, size_t size) {
    if (!netIsHost() || size != 10 || s_lobby_state.config.next_round != NET_NEXT_VOTE) return;
    uint8_t kind = netbufReadU8(buf);
    uint8_t vote = netbufReadU8(buf);
    if (buf->error || kind >= NET_BALLOT_COUNT || !netAcceptPlayerEvent(peer, slot)) return;
    if (kind == NET_BALLOT_WEAPONS && netScenarioWeaponSet(s_lobby_state.config.scenario) >= 0) return;
    /* one sent as the countdown began is told to them as not counted: their own screen has it. So
     * is one a guest who has yet to load the match sent from the lobby (v0.6.7's take one until
     * their own countdown is out): it stood in the next match's */
    if (netBallotOpen() && !(s_round_reset_loading && !s_lobby_state.slots[slot].loaded)) s_vote[kind][slot] = vote < netBallotSize(kind) ? (int8_t)vote : -1;
    netBroadcastVotes(kind);
}

void netSetVoteSlot(int slot, int kind, int idx) {
    if (s_state != NET_STATE_INGAME || slot < 0 || slot >= GEVR_MAX_PLAYERS ||
        (slot != s_local_slot && !netSlotIsLocalHuman(slot)) ||
        kind < 0 || kind >= NET_BALLOT_COUNT) return;
    if (!netBallotOpen() || netModePve(s_lobby_state.config.mode) ||
        (kind == NET_BALLOT_WEAPONS && netScenarioWeaponSet(s_lobby_state.config.scenario) >= 0)) return;
    if (idx < -1 || idx >= netBallotSize(kind)) idx = -1;
    s_vote[kind][slot] = (int8_t)idx;
    if (netIsHost()) {
        netBroadcastVotes(kind);
        return;
    }
    u8 raw[16];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_VOTE);
    netbufWriteU8(&buf, (uint8_t)slot);
    netbufWriteU8(&buf, (uint8_t)kind);
    netbufWriteU8(&buf, idx < 0 ? 0xFF : (uint8_t)idx);
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
}

void netSetLocalVote(int kind, int idx) {
    netSetVoteSlot(s_local_slot, kind, idx);
}

/* The most voted choice on a ballot, the lowest slot's on a tie; -1 without a vote */
static int netTallyBallot(int kind) {
    int count[64] = { 0 };
    int best = -1;
    int n = netBallotSize(kind);
    if (n > 64) n = 64;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        int v = s_vote[kind][i];
        if (v >= 0 && v < n && s_lobby_state.slots[i].connected &&
            (kind != NET_BALLOT_STAGE || netStageEligible(v))) count[v]++;
    }
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        int v = s_vote[kind][i];
        if (v >= 0 && v < n && s_lobby_state.slots[i].connected && count[v] > 0 && (best < 0 || count[v] > count[best])) best = v;
    }
    return best;
}

/* The host, as the next round is decided: the ballots go into the config
 * (a map the party fits; no weapon vote in the Golden Gun scenario, whose
 * set is fixed), then the votes are cleared everywhere. */
static int netRotationPick(int kind, int current, unsigned long long favorites, int mode) {
    int choices[64], count = 0, n = netBallotSize(kind);
    if (n > 64) n = 64;
    for (int pass = 0; pass < 2 && count == 0; pass++) {
        for (int i = 0; i < n; i++) {
            if (kind == NET_BALLOT_STAGE && !netStageEligible(i)) continue;
            if (pass == 0 && favorites && !(favorites & (1ull << i))) continue;
            choices[count++] = i;
        }
    }
    if (!count) return current;
    if (mode == NET_NEXT_PLAYLIST) {
        for (int i = 0; i < count; i++) if (choices[i] > current) return choices[i];
        return choices[0];
    }
    if (kind == NET_BALLOT_STAGE && count > 1) {
        for (int i = 0; i < count; i++) if (choices[i] == current) {
            memmove(&choices[i], &choices[i+1], (count-i-1)*sizeof(choices[0])); count--; break;
        }
    }
    uint32_t random = (uint32_t)sysGetMicroseconds() ^ s_rng_seed ^ (uint32_t)(kind * 0x9e3779b9u);
    random ^= random << 13; random ^= random >> 17; random ^= random << 5;
    return choices[random % (uint32_t)count];
}
/*
 * The rotation (shuffle, playlist) turns only after a finished match: the
 * round that follows the launcher's launch, a warmup join or the host's
 * START MATCH plays the stage the host chose. Before this the warmup join's
 * countdown resolved the rotation too, so a shuffle host who picked Bunker II
 * warmed up there and started the match on a random other map (tester,
 * 2026-09-30). Ballots still count whenever somebody voted.
 */
static bool s_rotate_next = false;   /* declared with netResolveVotes above */

static void netResolveVotes(void) {
    int mode = s_lobby_state.config.next_round;
    bool rotate = s_rotate_next && mode != NET_NEXT_VOTE;
    int stage = mode == NET_NEXT_VOTE ? netTallyBallot(NET_BALLOT_STAGE) : rotate ?
        netRotationPick(NET_BALLOT_STAGE, netStageIndexOf(s_round.config.stage), VrMpFavStages, mode) : -1;
    int set = mode == NET_NEXT_VOTE ? netTallyBallot(NET_BALLOT_WEAPONS) : rotate ?
        netRotationPick(NET_BALLOT_WEAPONS, s_round.config.weapon_set, VrMpFavSets, mode) : -1;
    NET_LOG("round settings: mode %d (%s), lobby stage %d, last round stage %d, ballot stage %d set %d",
            mode, s_rotate_next ? "after a match" : "first round, no rotation",
            s_lobby_state.config.stage, s_round.config.stage, stage, set);
    s_rotate_next = false;
    if (stage >= 0 && netStageEligible(stage)) s_lobby_state.config.stage = netStage(stage)->level_id;
    if (!netStageEligible(netStageIndexOf(s_lobby_state.config.stage))) s_lobby_state.config.stage = s_round.config.stage;
    if (netScenarioWeaponSet(s_lobby_state.config.scenario) >= 0)
        s_lobby_state.config.weapon_set = (uint8_t)netScenarioWeaponSet(s_lobby_state.config.scenario);
    else if (set >= 0) s_lobby_state.config.weapon_set = (uint8_t)set;
    NET_LOG("Next map: %s", netStageName(netStageIndexOf(s_lobby_state.config.stage)));
    NET_LOG("Next weapons: %s", netWeaponSetName(s_lobby_state.config.weapon_set));
    netClearVotes(-1);
    netBroadcastAllVotes();
}

/* ---- Co-op (#94) ---- */

/* The host: one player only (a joiner's roster) */
void netCoopSendTo(int slot, const u8 *data, u32 size) {
    if (!netIsHost() || slot < 0 || slot >= GEVR_MAX_PLAYERS || !s_client_peers[slot] || !data || !size) return;
    enet_peer_send(s_client_peers[slot], NET_CHAN_RELIABLE, enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE));
}

/* net_coop.c's messages: the host's go to every headset, a client's to the host */
void netCoopBroadcast(const u8 *data, u32 size, int reliable) {
    if (!data || !size) return;
    if (reliable) netBroadcastPacket(data, size, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    else netBroadcastPacket(data, size, NET_CHAN_PLAYER_STATE, 0, NULL);
}

/* The mission's end */

static uint64_t s_coop_next_at_us;       /* host: the party's menus load at this time */
static uint8_t s_coop_next_stage;        /* host: the stage it loads (the menus) */
#define NET_COOP_END_DELAY_MS 4000

static void netCoopApplyEnd(int result) {
    extern void gevrCoopMissionEndLocal(s32 result);
    if (s_coop_ended) return;
    netCoopTallyApplyLocal();
    s_coop_ended = true;
    NET_LOG("co-op: mission %s", result == NET_COOP_RESULT_COMPLETE ? "complete" :
            result == NET_COOP_RESULT_ALL_DOWN ? "failed, every player down" :
            result == NET_COOP_RESULT_ABORTED ? "aborted" : "failed");
    gevrCoopMissionEndLocal(result);
}

/*
 * boss.c bossReturnTitleStage in a co-op mission: the mission's end (the AI's
 * EndLevel, the exit's fade). The host's ends it for everyone: each headset
 * saves the completion to its own save and shows it, and the host loads the
 * next mission after a pause (the same one after a failure). Another
 * headset's own end is only logged: its guards are the host's to run.
 */
void netCoopMissionEnded(int result) {
    if (netHordeActive()) { gevrHordeDefeat(); return; }
    if (!netCoopActive() || s_coop_ended || result < 0 || result > NET_COOP_RESULT_ABORTED) return;
    if (!netIsHost()) {
        NET_LOG("co-op: this headset reached the mission's end (%d); the host's decides", result);
        return;
    }
    /* everyone back to the menus: the debrief, then the host's next choice (front.c) */
    s_coop_next_stage = NET_COOP_FRONT_STAGE;
    s_coop_next_at_us = sysGetMicroseconds() + NET_COOP_END_DELAY_MS * 1000ull;
    netCoopTallyCollect();
    u8 raw[16 + GEVR_MAX_PLAYERS * (3 + 2 * NET_COOP_TALLY_REGS)];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_COOP_END);
    netbufWriteU8(&buf, (uint8_t)s_local_slot);
    netbufWriteU8(&buf, (uint8_t)result);
    netbufWriteU8(&buf, s_coop_next_stage);
    netbufWriteU32(&buf, NET_COOP_END_DELAY_MS);
    /* the party's tally: who played, their kills and their hits */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        netbufWriteU8(&buf, s_coop_tally_in[i] ? 1 : 0);
        netbufWriteU16(&buf, s_coop_tally_kills[i]);
        for (int r = 0; r < NET_COOP_TALLY_REGS; r++) netbufWriteU16(&buf, s_coop_tally_hits[i][r]);
    }
    if (buf.error) return;
    netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    netCoopApplyEnd(result);
}

/*
 * The host's front end (front.c init_menu0B_runstage): the briefing's Start,
 * 007's Start or the statistics page's Next to Cuba. Every headset loads the
 * mission as a round reset (netTakeRoundReset, boss.c).
 */
void netCoopHostStartMission(int stage, int difficulty) {
    if (!netIsHost() || !netCoopSession() || s_round_reset_loading || !netCoopStageValid((uint8_t)stage) ||
        stage == NET_COOP_FRONT_STAGE) return;
    s_coop_next_at_us = 0;
    s_lobby_state.config.stage = (uint8_t)stage;
    s_lobby_state.config.difficulty = (uint8_t)(difficulty >= 0 && difficulty < NET_DIFFICULTY_COUNT ? difficulty : 0);
    NET_LOG("co-op: the host starts %s, %s", stage == NET_COOP_CUBA_STAGE ? "Cuba" :
            netCoopMissionName(netCoopMissionIndexOf((uint8_t)stage)), netDifficultyName(s_lobby_state.config.difficulty));
    netLatchRoundSettings();
    netBeginRoundReset(true);
}

/* The host, each frame: the next mission once the pause is over */
static void netCoopTick(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME || s_round.config.mode != NET_MODE_COOP) return;
    if (s_coop_next_at_us && sysGetMicroseconds() >= s_coop_next_at_us && !s_round_reset_loading) {
        s_coop_next_at_us = 0;
        s_lobby_state.config.stage = s_coop_next_stage;
        NET_LOG("co-op: back to the party's menus");
        netLatchRoundSettings();
        netBeginRoundReset(true);
    }
}

static uint64_t s_last_local_activity_us = 0;
static uint32_t s_last_idle_warning_sec = 0;

void netTouchLocalActivity(void) {
    s_last_local_activity_us = sysGetMicroseconds();
    s_last_idle_warning_sec = 0;
}

/* Isolated from the local inactivity watchdog: this is the host's round
 * state machine, shared by manual starts and automatic warmup expiry. */
static void netHostRoundTick(uint64_t now) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    netBalanceSides();
    if (s_next_round_at_us && (!netRoundRosterReady() || !netAllLoaded())) {
        /* A newly connected player joins the ready check immediately. */
        netCancelRound();
        s_start_requested = true;
        netBroadcastRoundNotice();
    }
    if (s_match_ended && s_results_deadline_us && now >= s_results_deadline_us) netHostContinue();
    if (s_phase == NET_PHASE_WARMUP && !s_round_reset_loading) netReadyProgress();
    /* the warmup clock runs out into a round: never for a dedicated server
     * with only bots on it (it reloaded the map into empty rounds) */
    if (s_phase == NET_PHASE_WARMUP && s_warmup_end_us && now >= s_warmup_end_us &&
        !s_next_round_at_us && netPresentContenders() >= 2 && (!s_dedicated || netGetHumanPlayerCount() > 0)) {
        s_start_requested = true;
        s_vote_requested = s_lobby_state.config.next_round == NET_NEXT_VOTE;
    }
    if (!s_results_deadline_us) netTryHostStartRequest();
    if (s_next_round_at_us && now >= s_next_round_at_us &&
        netPresentContenders() >= 2 && netRoundRosterReady() && netAllLoaded()) {
        /* Reload once at the countdown boundary to clear practice scores,
         * deaths, pickups and clocks before the actual match. From the lobby:
         * the map, into the Warmup rule's practice when it asks for one. */
        bool practice = s_round.lobby && netWarmupRuleSeconds(s_lobby_state.config.warmup) > 0;
        if (s_round.lobby) NET_LOG("host: the lobby's START: loading %s%s", netStageName(netStageIndexOf(s_lobby_state.config.stage)),
                                   practice ? " into the warmup" : "");
        netLatchRoundSettings();
        netBeginRoundReset(!practice);
    }
    if (s_round_reset_loading) netReadyProgress();
}

/* Packets are expected in a live round. Loading, the migration grace and the
 * co-op menus are not: refreshing the stamps there starts the 30 s clock only
 * once pose packets should be arriving again. */
static int netSilenceClockRuns(void) {
    if (s_state != NET_STATE_INGAME) return 0;
    if (s_phase != NET_PHASE_WARMUP && s_phase != NET_PHASE_IN_PROGRESS) return 0;
    if (s_round_reset_loading) return 0;
    if (!netIsHost() && netHostLoading()) return 0;
    if (netCoopSession() && bossGetStageNum() == LEVELID_TITLE) return 0;
    if (netInMatchLobby()) return 0;   /* the pre-match lobby sends no poses */
    return 1;
}

static void netSilenceTick(uint64_t now) {
    if (!netSilenceClockRuns()) {
        s_host_heard_us = now;
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) s_slot_heard_us[i] = now;
        return;
    }
    if (netIsHost()) {
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            ENetPeer *peer;
            if (i == s_local_slot || netSlotIsLocalHuman(i) || !s_lobby_state.slots[i].connected || !s_lobby_state.slots[i].loaded || netSlotIsSpectator(i))
                continue;
            /* No peer yet: the migration grace drops the slot on its own clock. */
            if (!s_client_peers[i] || s_slot_grace_us[i]) continue;
            if (!s_slot_heard_us[i]) { s_slot_heard_us[i] = now; continue; }
            if (now - s_slot_heard_us[i] < NET_SILENCE_TIMEOUT_US) continue;
            peer = s_client_peers[i];
            NET_LOG("Slot %d sent nothing for 30 s: dropping", i);
            /* reset, so the silent peer cannot keep the slot */
            netHostDropSlot(i, peer);
        }
    } else if (s_server_peer) {
        if (!s_host_heard_us) s_host_heard_us = now;
        else if (now - s_host_heard_us >= NET_SILENCE_TIMEOUT_US) {
            NET_LOG("Host sent nothing for 30 s");
            s_host_heard_us = 0;
            if (s_woke_us) netReturnToHost(s_server_peer);   /* this game's own stop: netReturnTick */
            else netHostLost(s_server_peer);
            s_woke_us = 0;
        }
    }
}

static void netRoundTick(void) {
    if (s_state == NET_STATE_INGAME) {
        uint64_t now = sysGetMicroseconds();
        /* co-op (#94): the party's menus are no place to idle out (a teammate follows the host's, input-less);
         * nor a dedicated server, whose seat nobody holds; nor a late joiner watching
         * the round out (kicked after 5 min of spectating, 2026-10-29); nor Practice, whose
         * seats are this machine's alone (the host who watches the bots, 2026-12-03) */
        if (s_last_local_activity_us == 0 || (netCoopSession() && bossGetStageNum() == LEVELID_TITLE) || netInMatchLobby() || s_dedicated
            || netLocalIsSpectator() || s_practice)
            s_last_local_activity_us = now;
        uint64_t idle_us = now - s_last_local_activity_us;
        if (idle_us >= 270ULL * 1000000ULL && idle_us < 300ULL * 1000000ULL) {
            uint32_t left = (uint32_t)((300ULL * 1000000ULL - idle_us) / 1000000ULL);
            if (left != s_last_idle_warning_sec) {
                s_last_idle_warning_sec = left;
                char msg[48];
                extern void hudmsgTopShow(char *mess);
                snprintf(msg, sizeof(msg), "IDLE WARNING: KICK IN %u S", left);
                hudmsgTopShow(msg);
            }
        } else if (idle_us >= 300ULL * 1000000ULL) {
            NET_LOG("Local player idle for 5 minutes: kicking to the Online folder");
            s_last_local_activity_us = 0;
            s_last_idle_warning_sec = 0;
            extern void gevrLeaveMatch(void);
            gevrLeaveMatch();
            return;
        }

        netSilenceTick(now);
        if (s_state != NET_STATE_INGAME) return;

        netCoopTick();
        netHostRoundTick(now);
    }
}

/* ---- Host migration ---- */

void netSetGameName(const char *name) {
    snprintf(s_game_name, sizeof(s_game_name), "%s", name ? name : "");
}

const char *netGetGameName(void) {
    return s_game_name;
}

const char *netGetLobbyCode(void) {
    return s_lobby_code;
}

const char *netGetLobbyToken(void) {
    return s_lobby_token;
}

/* What a client keeps to carry the match on without the host: the internet
 * lobby and its owner token, the LAN beacon's name, the party's size. To each
 * client after WELCOME, to all when the lobby comes online. */
static void netSendLobbyHandoffTo(ENetPeer *peer) {
    if (!netIsHost()) return;
    u8 raw[192];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_HANDOFF);
    netbufWriteU8(&buf, (uint8_t)s_local_slot);
    netbufWriteStr(&buf, s_lobby_code);
    netbufWriteStr(&buf, s_lobby_token);
    netbufWriteStr(&buf, s_game_name);
    netbufWriteU8(&buf, (uint8_t)s_max_players);
    if (buf.error) return;
    if (peer) {
        ENetPacket *packet = enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE);
        enet_peer_send(peer, NET_CHAN_RELIABLE, packet);
    } else {
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    }
}

void netSetLobbyHandoff(const char *code, const char *token) {
    snprintf(s_lobby_code, sizeof(s_lobby_code), "%s", code ? code : "");
    snprintf(s_lobby_token, sizeof(s_lobby_token), "%s", token ? token : "");
    netSendLobbyHandoffTo(NULL);
}

int netGetLivePlayerCount(void) {
    int count = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++)
        if (s_lobby_state.slots[i].connected && (i == s_local_slot || netSlotIsLocalHuman(i) || (s_client_peers[i] && !s_slot_away[i]) || !netIsHost())) count++;
    return count;
}

/* The new host never came, or would not have this player: back to the launcher. */
static void netMigrationGiveUpNow(void) {
    NET_LOG("%s; leaving the match", s_returning ? "Could not go back to the host" : "Host migration failed");
    s_rejoining = false;
    s_returning = false;
    s_takeover_pending = false;
    if (s_host) {
        if (s_server_peer) enet_peer_disconnect_now(s_server_peer, 0);
        enet_host_destroy(s_host);
        s_host = NULL;
    }
    s_server_peer = NULL;
    s_state = NET_STATE_OFFLINE;
    netVoiceReset();
}

void netMigrationGiveUp(void) {
    if (s_state == NET_STATE_MIGRATING) netMigrationGiveUpNow();
}

/*
 * The host is gone mid-match. The lowest remaining slot takes over; the
 * others look for it (vr_menus.cpp gevrLobbyGameTick rejoins through the
 * same internet lobby or the LAN beacon under the same name). Alone, the
 * survivor hosts the warmup.
 */
static void netHostLost(ENetPeer *peer) {
    enet_address_get_ip(&peer->address, s_old_host_ip, sizeof(s_old_host_ip));
    netElectHost();
}

static void netElectHost(void) {
    netClearHostHits();
    int old = s_host_slot;
    int elected = -1;
    s_server_peer = NULL;
    s_returning = false;
    netAnnounceSlotLeft(old, "(HOST) DISCONNECTED");   /* #393: said before its slot goes */
    if (old >= 0 && old < GEVR_MAX_PLAYERS) {
        /* Drop the departing host and all local guests sharing its machine. */
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            bool host_owned = (i == old) ||
                (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot &&
                 s_lobby_state.slots[i].owner_slot == (uint8_t)old);
            if (!host_owned) continue;
            s_lobby_state.slots[i].connected = 0;
            s_lobby_state.slots[i].ready = 0;
            s_lobby_state.slots[i].loaded = 0;
            s_lobby_state.slots[i].owner_slot = 0xFF;
            s_remote_active[i] = false;
            netVoiceForgetSlot((uint8_t)i);
            netForgetPlayerScore(i);
            s_slot_app_version[i][0] = '\0';
            s_slot_friend_code[i][0] = '\0';
            s_slot_reload[i] = NET_RELOAD_UNKNOWN;
            netClearVotes(i);
        }
    }
    /* A browser tab answers WebRTC alone, and the internet lobby keeps the transport its
     * creator registered ("both" for a native host, net_ice.cpp): a native player rejoining
     * through it would offer juice to a browser host and never connect. So the lowest native
     * player takes the match over, and a browser only when none is left (every rejoiner a
     * browser then; app.js resumes the lobby). Every machine elects the same one: each has the
     * host's platform table (NET_MSG_PLATFORMS). Release review 6. */
    for (int pass = 0; pass < 2 && elected < 0; pass++) {
        for (int i = 0; i < s_max_players; i++) {
            if (i == old) continue;
            if (netSlotIsPermanentSpectator(i)) continue;
            if (pass == 0 && netGetSlotPlatform(i) == NET_PLATFORM_WEB) continue;
            bool is_primary = (i == s_local_slot) ||
                (s_lobby_state.slots[i].connected && !s_lobby_state.slots[i].is_bot &&
                 (s_lobby_state.slots[i].owner_slot == (uint8_t)i || s_lobby_state.slots[i].owner_slot == 0xFF));
            if (is_primary) {
                elected = i;
                break;
            }
        }
    }
    if (elected < 0) {
        if (netSlotIsPermanentSpectator(s_local_slot)) {
            /* Never elect a permanent spectator as host when no active players remain. */
            netMigrationGiveUpNow();
            return;
        }
        elected = s_local_slot;
    }
    netCoopHostLost(old, elected == s_local_slot);
    {
        /* #393: who carries the match on (a lone player plays on alone, #94) */
        char msg[64];
        const char *name = elected != s_local_slot ? netGetSlotName(elected) : NULL;
        if (elected == s_local_slot) snprintf(msg, sizeof(msg), "YOU ARE THE HOST NOW");
        else snprintf(msg, sizeof(msg), "%s IS THE HOST NOW", name && name[0] ? name : "A TEAMMATE");
        netNotice(msg);
    }
    s_host_slot = elected;
    s_state = NET_STATE_MIGRATING;
    s_last_latency_us = 0;
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) s_lobby_state.slots[i].ping_ms = NET_PING_UNKNOWN;
    s_migrate_deadline_us = sysGetMicroseconds() + 30ull * 1000000;
    s_countdown_end_us = 0;
    s_next_round_at_us = 0;
    s_start_after_load = false;
    s_round_reset_loading = false;
    s_waiting_for_match_snapshot = false;
    s_takeover_pending = false;
    s_rejoining = false;
    if (elected == s_local_slot) {
        s_takeover_pending = true;
        NET_LOG("Host left: this headset (slot %d) takes the match over", s_local_slot);
    } else {
        s_rejoining = true;
        NET_LOG("Host left: slot %d takes over; rejoining as slot %d", elected, s_local_slot);
    }
}

/*
 * This guest's own game stood still (a phone asleep, a tab in the background, a slow
 * drive) and the host is not heard since: it did not leave, this machine did, and it has
 * let the slot go (netAwayTick) or never kept it (a host before this). So back to the
 * same host, as a guest of an elected one goes to it (netConnect's rejoin): in the slot it
 * had, the level loaded again for what it missed (NET_MSG_START). Only when the host does
 * not answer in NET_RETURN_US is a new one elected, as for one that left. Before
 * (2026-12-27), a guest whose game froze for over six seconds elected itself, was told
 * YOU ARE THE HOST NOW and played on alone, with the match going on without it.
 */
#define NET_RETURN_US (20ull * 1000000ull)
static void netReturnToHost(ENetPeer *peer) {
    enet_address_get_ip(&peer->address, s_old_host_ip, sizeof(s_old_host_ip));
    s_old_host_port = peer->address.port;
    NET_LOG("No word from the host since this game stood still: going back to it (slot %d)", s_local_slot);
    netNotice("RECONNECTING TO THE HOST");
    netClearHostHits();
    netCoopHostSilent();
    s_server_peer = NULL;
    s_state = NET_STATE_MIGRATING;
    s_returning = true;
    s_return_answered = false;
    s_rejoining = true;
    s_takeover_pending = false;
    s_waiting_for_match_snapshot = false;
    s_migrate_deadline_us = sysGetMicroseconds() + NET_RETURN_US;
}

/* The host this guest goes back to has answered (its lobby's answer, or a link): it plays on,
 * so the way back has time to be finished (a relay's can be slow), and if it never is, the
 * match is left, not split. Elected while an answer was under way, the guest was a second host. */
void netMigrationHostAnswered(void) {
    if (s_state != NET_STATE_MIGRATING || !s_returning || s_return_answered) return;
    s_return_answered = true;
    s_migrate_deadline_us = sysGetMicroseconds() + NET_RETURN_US;
    NET_LOG("The host answers");
}

/* The host a returning guest goes back to, for a match joined by address (vr_menus.cpp) */
bool netMigrationReturning(const char **ip, uint16_t *port) {
    if (s_state != NET_STATE_MIGRATING || !s_returning) return false;
    if (ip) *ip = s_old_host_ip;
    if (port) *port = s_old_host_port;
    return true;
}

bool netTakeHostTakeover(void) {
    bool pending = s_takeover_pending;
    s_takeover_pending = false;
    return pending;
}

/* The elected host serves the match from its own slot; the others' slots
 * wait for them (20 s), their copies out of the level meanwhile. */
bool netHostTakeOver(uint16_t port) {
    if (s_state != NET_STATE_MIGRATING || s_host_slot != s_local_slot) return false;
    if (s_host) {
        enet_host_destroy(s_host);
        s_host = NULL;
    }
    s_server_peer = NULL;
    s_host = netCreateHost("0.0.0.0", port ? port : NET_PORT_GAME);
    if (!s_host) {
        NET_ERR("Failed to create the ENet host for the takeover: %s", s_host_error);
        netMigrationGiveUpNow();
        return false;
    }
    netHostSetUp();
    s_state = NET_STATE_INGAME;
    netResetCombatEpoch();
    s_takeover_pending = false;
    s_max_players = s_lobby_max_players;
    uint64_t now = sysGetMicroseconds();
    int waiting = 0, bots = 0;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        s_client_peers[i] = NULL;
        s_slot_away[i] = false;
        s_remote_active[i] = false;
        if (i == s_local_slot || netSlotIsLocalHuman(i)) {
            s_lobby_state.slots[i].connected = 1;
            s_lobby_state.slots[i].loaded = 1;
            s_lobby_state.slots[i].owner_slot = (uint8_t)s_host_slot;
            s_lobby_state.slots[i].ping_ms = 0;
        } else if (netSlotIsBot(i)) {
            /* the bots are this headset's now (gevr_bot.c), from where their copies stand */
            s_lobby_state.slots[i].loaded = 1;
            s_slot_grace_us[i] = 0;
            bots++;
        } else if (s_lobby_state.slots[i].connected) {
            s_lobby_state.slots[i].loaded = 0;
            s_slot_grace_us[i] = now + 20ull * 1000000;
            waiting++;
        }
    }
    /* alone with bots, the match goes on (user, 2026-10-07) */
    if (!waiting && !bots && s_round.config.mode == NET_MODE_DEATHMATCH) netBeginRoundReset(false);
    else if (s_match_ended || g_gameOverFlag) {
        s_match_ended = true;
        s_results_deadline_us = now + 30000000ull;
    }
    NET_LOG("Hosting the match from slot %d on port %u; %d player(s) have 20 s to come back, %d bot(s) adopted", s_local_slot, (unsigned)netGetHostPort(), waiting, bots);
    netCoopBecameHost();
    gevrHordeBecameHost();   /* co-op: the guards' AI resumes here */
    gevrHouseLevelKeepNet(1);   /* a Your House match plays on in the old host's house */
    return true;
}

bool netMigrationWantsRejoin(const char **old_host_ip) {
    if (old_host_ip) *old_host_ip = s_old_host_ip;
    if (s_state != NET_STATE_MIGRATING || s_host_slot == s_local_slot) return false;
    if (sysGetMicroseconds() > s_migrate_deadline_us) {
        if (s_returning && !s_return_answered) {
            NET_LOG("The host did not answer: it is gone after all");
            netElectHost();
            return s_state == NET_STATE_MIGRATING && s_host_slot != s_local_slot;
        }
        netMigrationGiveUpNow();
        return false;
    }
    return true;
}

bool netMigrationConnecting(void) {
    return s_state == NET_STATE_MIGRATING && s_host != NULL && s_server_peer != NULL;
}

/*
 * Free a single slot on the host (used for single local-guest departure/kick
 * and as the building block for full peer drop).
 */
/* a line on this machine's screens, in a level (not over its load, nor the pre-match lobby) */
static void netNotice(const char *text) {
    extern void netShowLocalNotice(const char *text);
    if ((s_state != NET_STATE_INGAME && s_state != NET_STATE_MIGRATING) || netInMatchLobby() || !netStagePlayersTicked()) return;
    NET_LOG("notice: %s", text);
    netShowLocalNotice(text);
}

/*
 * #393: a player who drops out of a match (left, timed out, kicked) is named on
 * the screens of everyone still in it, in every mode: before, co-op went on with
 * no word that a teammate had gone. The host says it as it frees the slot, a
 * client as the host's lobby state shows the slot empty (NET_MSG_LOBBY_STATE).
 * Not for bots, spectators or this machine's own players.
 */
static void netAnnounceSlotLeft(int slot, const char *what) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS || slot == s_local_slot || netSlotIsLocalHuman(slot)) return;
    const NetLobbySlot *left = &s_lobby_state.slots[slot];
    if (!left->connected || left->is_bot || left->spectator) return;
    char msg[64];
    snprintf(msg, sizeof(msg), "%s %s", left->name[0] ? left->name : "A PLAYER", what);
    netNotice(msg);
}

static void netHostDropSingleSlot(int slot, bool broadcast) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    netAnnounceSlotLeft(slot, "DISCONNECTED");
    netHordeNoteLeftDown(slot);   /* before its address and its down are forgotten */
    netPeerDetachSlot(s_client_peers[slot], slot);
    netPhotoSlotLeft(slot);   /* now: a bot can take the slot before netSyncLocalPhotos looks */
    s_client_can_be_kicked[slot] = false;
    s_client_caps[slot] = 0;
    s_client_caps_known[slot] = false;
    s_client_input[slot] = NET_INPUT_UNKNOWN;
    s_client_platform[slot] = NET_PLATFORM_UNKNOWN;
    s_remote_active[slot] = false;
    netVoiceForgetSlot((uint8_t)slot);
    netForgetPlayerScore(slot);
    netCoopSlotLeft(slot);
    memset(&s_lobby_state.slots[slot], 0, sizeof(NetLobbySlot));
    s_lobby_state.slots[slot].team = NET_TEAM_NONE;
    s_lobby_state.slots[slot].owner_slot = 0xFF;
    s_lobby_state.slots[slot].ping_ms = NET_PING_UNKNOWN;
    s_slot_app_version[slot][0] = '\0';
    s_slot_friend_code[slot][0] = '\0';
    s_slot_reload[slot] = NET_RELOAD_UNKNOWN;
    s_slot_grace_us[slot] = 0;
    s_slot_away[slot] = s_slot_new_link[slot] = false;
    s_slot_heard_us[slot] = 0;
    netClearVotes(slot);
    if (!broadcast) return;
    netUpdateBots(false);

    netBroadcastLobbyState();
    netBroadcastAllVotes();
    if (netModePve(s_round.config.mode)) {
        /* co-op: the mission goes on for whoever is left, alone too (#94) */
    } else if (s_state == NET_STATE_INGAME && netGetContenderCount() == 1 &&
        s_phase == NET_PHASE_IN_PROGRESS) {
        s_start_after_load = false;
        s_next_round_at_us = 0;
        netBeginRoundReset(false);
    } else if (s_state == NET_STATE_INGAME && netGetContenderCount() < 2) {
        netCancelRound(); /* the countdown was for the player who left */
    }
}

/*
 * The host frees a client's slot (and any co-located local guest slots sharing
 * the same peer), tells the others and settles the round.
 */
static void netHostDropSlot(int slot, ENetPeer *stale) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    ENetPeer *peer = stale ? stale : s_client_peers[slot];
    if (peer) {
        uint32_t mask = netPeerSlotMask(peer) | (1u << slot);
        if (stale) {
            char ip[64] = "";
            enet_address_get_ip(&stale->address, ip, sizeof(ip));
            netIceForgetPeer(ip);
            stale->data = NULL;
            enet_peer_reset(stale);
        }
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            if ((mask & (1u << i)) && (i == slot || s_client_peers[i] == peer))
                netHostDropSingleSlot(i, false);
        }
    } else {
        netHostDropSingleSlot(slot, false);
    }
    netUpdateBots(false);
    netBroadcastLobbyState();
    netBroadcastAllVotes();
    if (netModePve(s_round.config.mode)) {
        /* co-op: the mission goes on for whoever is left, alone too (#94) */
    } else if (s_state == NET_STATE_INGAME && netGetContenderCount() == 1 &&
        s_phase == NET_PHASE_IN_PROGRESS) {
        s_start_after_load = false;
        s_next_round_at_us = 0;
        netBeginRoundReset(false);
    } else if (s_state == NET_STATE_INGAME && netGetContenderCount() < 2) {
        netCancelRound();
    }
}

unsigned netSlotOccupant(int slot) {
    netNoteOccupants();
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_lobby_state.slots[slot].connected ? s_occupant[slot].number : 0;
}

int netHostCanKickPlayer(int slot) {
    if (!netIsHost() || (s_state != NET_STATE_INGAME && s_state != NET_STATE_HOSTING_LOBBY) ||
        slot == s_local_slot || slot == s_host_slot || !netLobbySlotConnected(slot)) return 0;
    if (netSlotIsBot(slot)) return 1;
    if (netSlotIsLocalHuman(slot)) return 1; /* host can remove its own local guest */
    if (!s_client_can_be_kicked[slot]) return 0;
    return netPeerOwnsSlot(s_client_peers[slot], slot) ? 1 : 0;
}

int netHostKickPlayer(int slot) {
    if (!netHostCanKickPlayer(slot)) return 0;
    if (netSlotIsBot(slot)) {
        /* the bot stays gone: Fill becomes Fixed with one fewer, Fixed counts one fewer */
        NET_LOG("bots: %s removed by the host", s_lobby_state.slots[slot].name);
        netReleaseBotSlot(slot);
        int left = 0;
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) if (netSlotIsBot(i)) left++;
        s_lobby_state.config.bot_mode = left ? NET_BOT_FIXED : NET_BOT_OFF;
        if (left) s_lobby_state.config.bot_count = (uint8_t)left;
        if (!s_practice) VrMpBotMode = s_lobby_state.config.bot_mode;   /* Practice's are always Fixed */
        VrMpBotCount = s_lobby_state.config.bot_count;
        vrSettingsSave();
        netBroadcastLobbyState();
        return 1;
    }
    if (netSlotIsLocalHuman(slot)) {
        return netRequestRemoveLocalGuest(slot) ? 1 : 0;
    }
    ENetPeer *peer = s_client_peers[slot];
    int primary = netPeerPrimarySlot(peer);
    if (primary >= 0 && slot != primary) {
        /* Kicking a remote local guest drops only that guest without disconnecting its primary. */
        netHostDropSingleSlot(slot, true);
        netSendLocalGuestReply(peer, NET_GUEST_OP_REMOVE, NET_GUEST_RESULT_OK, 0, (uint8_t)slot);
        return 1;
    }
    /* Graceful ENet disconnect delivers the reason. Free the peer's slots now;
     * detach the old peer so its eventual event cannot drop a reused slot. */
    enet_peer_disconnect(peer, NET_DISCONNECT_KICKED);
    uint32_t mask = netPeerSlotMask(peer) | (1u << slot);
    peer->data = NULL;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if ((mask & (1u << i)) && (i == slot || s_client_peers[i] == peer))
            netHostDropSingleSlot(i, false);
    }
    netUpdateBots(false);
    netBroadcastLobbyState();
    netBroadcastAllVotes();
    if (!netModePve(s_round.config.mode) && s_state == NET_STATE_INGAME) {
        if (netGetContenderCount() == 1 && s_phase == NET_PHASE_IN_PROGRESS) {
            s_start_after_load = false;
            s_next_round_at_us = 0;
            netBeginRoundReset(false);
        } else if (netGetContenderCount() < 2) {
            netCancelRound();
        }
    }
    return 1;
}

static bool netClientKickDisconnected(ENetPeer *peer, uint32_t reason) {
    if (!peer || netIsHost() || peer != s_server_peer || reason != NET_DISCONNECT_KICKED) return false;
    /* An intentional removal is not a host migration. Detach before the
     * launcher tears down ENet, so no event can retain a freed peer. */
    extern void gevrLeaveMatch(void);
    NET_LOG("Host removed this player from the session");
    peer->data = NULL;
    s_server_peer = NULL;
    s_state = NET_STATE_OFFLINE;
    netVoiceReset();
    gevrLeaveMatch();
    return true;
}

/*
 * A peer still loading the round gets a long ENet timeout, and keeps it for a while
 * after; a loaded one the six seconds that notice a vanished headset (enet_peer_timeout
 * at the connect). A stage load blocks the game's thread, and a browser's runs many
 * seconds on its only thread with no network service: a spectator joining a match in
 * progress from play.goldeneyevr.com was timed out by the PC host (2026-12-01).
 *
 * The grace after the load matters as much: ENet's timeout check (in enet_host_service)
 * runs before it reads what came in, and with the loopback-fast round trip a browser's
 * WebRTC link measures, a packet unacknowledged for timeoutMinimum is a timeout. The
 * packets sent across the stall were, so the six seconds, applied the moment the load
 * ended, timed the peer out at once, on both ends. Hence NET_LOAD_GRACE_US after a
 * slot's load (s_slot_loaded_us) and after any stall of this game's own thread over a
 * second (s_stall_grace_until_us); set at the start of each poll too, before its service.
 */
#define NET_LOADING_TIMEOUT_MS 45000
#define NET_LOAD_GRACE_US (10ull * 1000000ull)
static uint64_t s_stall_grace_until_us;               /* this game's thread stalled: long timeouts until */
static uint64_t s_last_poll_us;
static uint64_t s_last_poll_wall;                     /* the clock on the wall at that poll, in seconds */

/*
 * In a match a silence of a few seconds is no departure: the player's phone slept, its
 * tab was in the background, its Wi-Fi dropped, its drive stood still. The host used to
 * let ENet end the link after six seconds, and the player, back at once, was a guest of
 * nobody: elected by itself, it was told YOU ARE THE HOST NOW and played on alone. Now:
 *  - the host takes a guest that has been silent for NET_AWAY_MS out of the level
 *    (netAwayTick), as noticed as before, but keeps its link and its slot NET_AWAY_KEEP_US
 *    more: whatever it hears on that link puts the guest back where it stood, with all
 *    that was sent meanwhile, on any transport and with no word of a new protocol;
 *  - a guest gives the host NET_HOST_GONE_MS before anyone is elected;
 *  - a guest that itself stood still longer than all that, whose slot is gone, goes back
 *    to the same host and joins it as one that returns (netReturnTick, netReturnToHost).
 * What is left: a guest whose network alone is out for over NET_HOST_GONE_MS, its game
 * running on, cannot tell that from a host that is gone, and has one elected.
 *
 * A level's load is none of this. It stands still as long as it takes, on each machine for
 * its own time, and a host that loads says nothing: a guest that was done first took its own
 * load for the stop and the host's for the silence, went back to the host, and lost its place
 * or the match. So a guest waits for a host that loads (its slot in the lobby state is not
 * loaded) as the host waits for a guest: NET_LOADING_TIMEOUT_MS.
 */
#define NET_AWAY_MS 6000u
#define NET_AWAY_HEARD_MS 1500u                       /* ENet pings twice a second: a link that heard one lately is up */
#define NET_AWAY_KEEP_US (20ull * 1000000ull)
#define NET_MATCH_TIMEOUT_MS 20000                    /* the host's ENet limit: netAwayTick is long before it */
#define NET_HOST_GONE_MS 10000
#define NET_LONG_STALL_US (5ull * 1000000ull)         /* long enough that a host may have let the slot go */
#define NET_RETURN_AFTER_US (3ull * 1000000ull)       /* awake again, and still nothing from the host */
static uint64_t s_woke_us;                            /* guest: this game stood still so long, and runs again since */
static uint32_t s_woke_enet;                          /* the same on ENet's clock (lastReceiveTime's) */
static uint32_t s_away_epoch[GEVR_MAX_PLAYERS];       /* host: the round a guest went quiet in (s_slot_away) */

static bool netSlotLoading(int slot, uint64_t now) {
    return !s_lobby_state.slots[slot].loaded || now - s_slot_loaded_us[slot] < NET_LOAD_GRACE_US;
}

/* guest: this machine's own load, by what it knows itself: the host's list says "not loaded" of a
 * guest it has not heard for a while too (netAwayTick), and one that stood still for 40 s read
 * that as it woke, waited for a load that was none and ended as a second host (review) */
static bool netOwnLoading(uint64_t now) {
    return s_local_slot < 0 || !s_stage_ready_sent || now - s_slot_loaded_us[s_local_slot] < NET_LOAD_GRACE_US;
}

/* guest: the host has the level to load yet */
static bool netHostLoading(void) {
    return s_host_slot >= 0 && s_host_slot < GEVR_MAX_PLAYERS && !s_lobby_state.slots[s_host_slot].loaded;
}

static void netPeerTimeouts(ENetPeer *peer, bool loading) {
    const uint32_t match = netIsHost() ? NET_MATCH_TIMEOUT_MS : NET_HOST_GONE_MS;
    if (loading) enet_peer_timeout(peer, 32, NET_LOADING_TIMEOUT_MS, NET_LOADING_TIMEOUT_MS);
    else if (s_state == NET_STATE_INGAME) enet_peer_timeout(peer, 32, match, match);
    else enet_peer_timeout(peer, 32, 3000, 6000);
}

static void netApplyLoadingTimeouts(void) {
    const uint64_t now = sysGetMicroseconds();
    const bool stalled = now < s_stall_grace_until_us;
    if (netIsHost()) {
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            ENetPeer *peer = s_client_peers[i];
            if (!peer) continue;
            netPeerTimeouts(peer, stalled || (s_lobby_state.slots[i].connected && netSlotLoading(i, now)));
        }
    } else if (s_server_peer) {
        const bool loading = s_state == NET_STATE_INGAME && (netOwnLoading(now) || netHostLoading());
        netPeerTimeouts(s_server_peer, stalled || loading);
    }
}

/* each poll, before the service: a gap since the last one was a stall of this thread */
static void netNoteStall(void) {
    const uint64_t now = sysGetMicroseconds(), wall = netWallSeconds();
    /* the game's clock stops in a device's sleep, the wall's does not (its seconds are
     * whole, and it may be set: only a long gap counts, and a false one costs nothing) */
    uint64_t gap = s_last_poll_us ? now - s_last_poll_us : 0;
    if (s_last_poll_us && wall > s_last_poll_wall + 1 && (wall - s_last_poll_wall - 1) * 1000000ull > gap + NET_LONG_STALL_US)
        gap = (wall - s_last_poll_wall - 1) * 1000000ull;
    s_last_poll_us = now;
    s_last_poll_wall = wall;
    if (gap <= 1000000ull) return;
    s_stall_grace_until_us = now + NET_LOAD_GRACE_US;
    /* the silence was this machine's own: the others' clocks start again */
    if (s_host_heard_us) s_host_heard_us = now;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) if (s_slot_heard_us[i]) s_slot_heard_us[i] = now;
    if (gap >= NET_LONG_STALL_US) {
        NET_LOG("this game stood still for %.1f s", (double)gap / 1e6);
        s_woke_us = now;
        s_woke_enet = enet_time_get();
    }
}

/* guest: slot i, the host's word now being next, is one it hears nothing from. (A newcomer in a
 * bot's place has the round to load too, and was announced as one who is back) */
static bool netSlotGoneQuiet(int i, const NetLobbySlot *next, uint32_t epoch) {
    const NetLobbySlot *was = &s_lobby_state.slots[i];
    return was->connected && next->connected && !next->loaded && was->is_bot == next->is_bot &&
           (s_slot_away[i] || (was->loaded && epoch == s_round.world_epoch));
}

/* guest, each poll, after the service: awake for a while and the host still silent: back to it */
static void netReturnTick(void) {
    if (!s_woke_us) return;
    if (netIsHost() || s_state != NET_STATE_INGAME || !s_server_peer ||
        (int32_t)(s_server_peer->lastReceiveTime - s_woke_enet) > 0) {
        s_woke_us = 0;   /* heard since: the link outlived it */
        return;
    }
    const uint64_t now = sysGetMicroseconds();
    if (netOwnLoading(now) || netHostLoading()) return;   /* a load: above */
    if (now - s_woke_us >= NET_RETURN_AFTER_US) {
        s_woke_us = 0;
        netReturnToHost(s_server_peer);
    }
}

/* The slots of a guest's machine, kept for it with its copies out of the level: as a new
 * host keeps its guests' (netHostTakeOver) */
static void netHostKeepSlots(uint32_t mask, bool away) {
    const uint64_t now = sysGetMicroseconds();
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (!(mask & (1u << i)) || !s_lobby_state.slots[i].connected) continue;
        s_slot_away[i] = away;
        s_away_epoch[i] = s_round.world_epoch;
        s_slot_grace_us[i] = now + NET_AWAY_KEEP_US;
        s_lobby_state.slots[i].loaded = 0;
        s_remote_active[i] = false;
        netVoiceForgetSlot((uint8_t)i);
    }
}

/* host, a new round about to begin: a guest not heard for two seconds and more is away as it does.
 * Silent then for less than NET_AWAY_MS, one who had just quit was taken for one that loads the
 * round, and held it up until a load's own limit (45 s). Heard again, it loads it and is in it */
#define NET_QUIET_AT_RESET_MS 2000u
static void netQuietAtReset(void) {
    const uint64_t now = sysGetMicroseconds();
    if (!netIsHost() || s_state != NET_STATE_INGAME || now < s_stall_grace_until_us) return;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        const ENetPeer *peer = s_client_peers[i];
        if (!peer || netPeerPrimarySlot(peer) != i || !s_lobby_state.slots[i].connected || s_slot_away[i] || netSlotLoading(i, now)) continue;
        const uint32_t silent = enet_time_get() - peer->lastReceiveTime;
        if (silent < NET_QUIET_AT_RESET_MS) continue;
        NET_LOG("Slot %d silent for %u ms as a round begins: it goes on without them, their place kept", i, (unsigned)silent);
        netAnnounceSlotLeft(i, "LOST CONNECTION");
        netHostKeepSlots(netPeerSlotMask(peer), true);
    }
}

/* A guest is back on another link before its old one ended: that one goes, the slots wait */
static void netHostParkPeer(ENetPeer *peer) {
    const uint32_t mask = netPeerSlotMask(peer);
    char ip[64] = "";
    NET_LOG("slot %d's player is back on a new link; the old one is dropped", netPeerPrimarySlot(peer));
    enet_address_get_ip(&peer->address, ip, sizeof(ip));
    netIceForgetPeer(ip);
    netHostKeepSlots(mask, false);
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (s_client_peers[i] != peer) continue;
        s_client_peers[i] = NULL;
        s_slot_new_link[i] = true;
    }
    peer->data = NULL;
    enet_peer_reset(peer);
}

/* A silent guest's link has ended by itself (ENet's timeout) before its place is up: the place waits
 * on without it, for the guest's own way back on a new link. 0: it has none. */
static bool netHostKeepPlace(ENetPeer *peer) {
    const int primary = netPeerPrimarySlot(peer);
    if (s_state != NET_STATE_INGAME || primary < 0 || !s_slot_away[primary] || sysGetMicroseconds() > s_slot_grace_us[primary]) return false;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        if (s_client_peers[i] != peer) continue;
        s_client_peers[i] = NULL;
        s_slot_new_link[i] = true;
    }
    peer->data = NULL;
    NET_LOG("Slot %d's link is gone; its place waits on", primary);
    return true;
}

/* host, each poll, after the service */
static void netAwayTick(void) {
    if (!netIsHost() || s_state != NET_STATE_INGAME) return;
    const uint64_t now = sysGetMicroseconds();
    const bool stalled = now < s_stall_grace_until_us;   /* this machine's own silence is not theirs */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        ENetPeer *peer = s_client_peers[i];
        if (!peer || netPeerPrimarySlot(peer) != i || !s_lobby_state.slots[i].connected) continue;
        const uint32_t silent = enet_time_get() - peer->lastReceiveTime;
        const uint32_t mask = netPeerSlotMask(peer);
        if (s_slot_away[i]) {
            if (silent < NET_AWAY_HEARD_MS) {
                NET_LOG("Slot %d is heard again: back in the match", i);
                for (int k = 0; k < GEVR_MAX_PLAYERS; k++) {
                    if (!(mask & (1u << k)) || !s_slot_away[k]) continue;
                    s_slot_away[k] = false;
                    if (s_away_epoch[k] != s_round.world_epoch) {
                        /* the others have begun another round: it reads that now, loads it and is in
                         * it as one that returns (its STAGE_READY ends the grace) */
                        s_slot_new_link[k] = true;
                        continue;
                    }
                    s_slot_grace_us[k] = 0;
                    s_lobby_state.slots[k].loaded = 1;
                    s_slot_loaded_us[k] = now;
                }
                netAnnounceSlotLeft(i, "IS BACK");
                netBroadcastLobbyState();
            } else if (!stalled && now > s_slot_grace_us[i]) {
                NET_LOG("Slot %d was not heard again: dropping", i);
                netHostDropSlot(i, peer);
            }
        } else if (!stalled && silent >= NET_AWAY_MS && !netSlotLoading(i, now)) {
            NET_LOG("Slot %d silent for %u ms: out of the level, its place kept for %d s", i, (unsigned)silent,
                    (int)(NET_AWAY_KEEP_US / 1000000ull));
            netAnnounceSlotLeft(i, "LOST CONNECTION");
            netHostKeepSlots(mask, true);
            netBroadcastLobbyState();
        }
    }
}

/* a player's outfit, head and hands (gevr_look.c), for a slot the sender owns; the lobby state carries them */
static void netReceiveLobbyLook(ENetPeer *peer, int slot_id, struct netbuf *buf, size_t size) {
    if (!netIsHost() || size != 11) return;
    if (slot_id < 0 || slot_id >= s_max_players || !netPeerOwnsSlot(peer, slot_id)) return;
    const uint8_t outfit = netbufReadU8(buf);
    const uint8_t head = netbufReadU8(buf);
    const uint8_t hands = netbufReadU8(buf);
    if (buf->error || outfit > NET_LOOK_MAX || head > NET_LOOK_MAX || hands > NET_HANDS_MAX) return;
    s_lobby_state.slots[slot_id].outfit = outfit;
    s_lobby_state.slots[slot_id].head = head;
    s_lobby_state.slots[slot_id].hands = hands;
    netBroadcastLobbyState();
}

/* Each seat on this machine wears the look its player chose (VrMpOutfit and
 * VrMpHead, gevr_look.c's FACE page). A host sets its own slots; a client asks
 * the host (NET_MSG_LOBBY_LOOK) when the lobby's look differs from the choice
 * and the choice changed since it last asked: the answer is the lobby state. */
static void netSyncLocalLooks(void) {
    extern int VrMpOutfit[4], VrMpHead[4], VrMpHands[4];
    const bool host = netIsHost() && (s_state == NET_STATE_HOSTING_LOBBY || s_state == NET_STATE_INGAME);
    const bool client = !netIsHost() && s_server_peer && (s_state == NET_STATE_CLIENT_LOBBY || s_state == NET_STATE_INGAME);
    if ((!host && !client) || s_dedicated) return;
    for (int seat = 0; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
        const int slot = netSlotOfLocalSeat(seat);
        if (slot < 0) continue;
        const uint8_t outfit = (uint8_t)netClampChoice(VrMpOutfit[seat], NET_LOOK_MAX + 1, 0);
        const uint8_t head = (uint8_t)netClampChoice(VrMpHead[seat], NET_LOOK_MAX + 1, 0);
        const uint8_t hands = (uint8_t)netClampChoice(VrMpHands[seat], NET_HANDS_MAX + 1, 0);
        const int want = outfit | head << 8 | hands << 16;
        NetLobbySlot *ls = &s_lobby_state.slots[slot];
        if (ls->outfit == outfit && ls->head == head && ls->hands == hands) { s_look_asked[seat] = want; continue; }
        if (host) {
            ls->outfit = outfit;
            ls->head = head;
            ls->hands = hands;
            s_look_asked[seat] = want;
            netBroadcastLobbyState();
            continue;
        }
        if (s_look_asked[seat] == want) continue;
        s_look_asked[seat] = want;
        u8 raw[16];
        struct netbuf buf = { .data = raw, .size = sizeof(raw) };
        netbufStartWrite(&buf);
        netbufWriteU32(&buf, GEVR_NET_MAGIC);
        netbufWriteU16(&buf, GEVR_NET_VERSION);
        netbufWriteU8(&buf, NET_MSG_LOBBY_LOOK);
        netbufWriteU8(&buf, (uint8_t)slot);
        netbufWriteU8(&buf, outfit);
        netbufWriteU8(&buf, head);
        netbufWriteU8(&buf, hands);
        netBroadcastBuf(&buf, NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
        NET_LOG("look: seat %d (slot %d) asks for outfit %d, head %d, hands %d", seat, slot, outfit, head, hands);
    }
}

/*
 * Players' photos (docs/in-game-launcher.md step 6c, net_photo.h): each machine
 * packs its seats' (only while they wear them, gevrPhotoShared) into s_photo at
 * their slots; a client sends its own to the host, the host sends every slot's to
 * each peer but the peer's own, and a slot that leaves goes as a removal. Every
 * machine keeps them all (a new host after a migration has them to send) and sets
 * the others' for drawing (gevrPhotoOtherSet); none are saved, a server's either.
 */
static NetPhoto s_photo[GEVR_MAX_PLAYERS];
/* "Your House" (step 8): the host's scan, packed (gevr_house_pack.h), in net_photo.h's chunks */
static NetPhoto s_house;
static uint32_t s_house_sent[GEVR_MAX_PLAYERS];        /* the host: the id each peer has */
static ENetPeer *s_house_sent_peer[GEVR_MAX_PLAYERS];
static unsigned s_house_tick;
static uint32_t s_photo_local_ver[GEVR_MAX_LOCAL_PLAYERS];   /* gevrPhotoShared at the last pack */
static int s_photo_local_slot[GEVR_MAX_LOCAL_PLAYERS] = { -1, -1, -1, -1 };
static uint32_t s_photo_up[GEVR_MAX_LOCAL_PLAYERS];          /* a client: the id each seat's last went up as */
static ENetPeer *s_photo_up_peer;                            /* ... to this host */
static uint32_t s_photo_sent[GEVR_MAX_PLAYERS][GEVR_MAX_PLAYERS];   /* the host: [peer's index][slot] id sent */
static ENetPeer *s_photo_sent_peer[GEVR_MAX_PLAYERS];
static int s_photo_chunks_sent;                              /* tests: chunks sent since the start */
static NetPhoto *netPhotoOf(int slot) { return &s_photo[slot]; }

static void netPhotoResetAll(void) {
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) netPhotoClear(&s_photo[i]);
    if (s_house.id || s_house.in_data) {
        netPhotoClear(&s_house);
        gevrHouseLevelSetNet(NULL, 0);
    }
    memset(s_house_sent, 0, sizeof(s_house_sent));
    memset(s_house_sent_peer, 0, sizeof(s_house_sent_peer));
    memset(s_photo_local_ver, 0, sizeof(s_photo_local_ver));
    for (int i = 0; i < GEVR_MAX_LOCAL_PLAYERS; i++) s_photo_local_slot[i] = -1;
    memset(s_photo_up, 0, sizeof(s_photo_up));
    s_photo_up_peer = NULL;
    memset(s_photo_sent, 0, sizeof(s_photo_sent));
    memset(s_photo_sent_peer, 0, sizeof(s_photo_sent_peer));
    gevrPhotoOthersClear();
}

/* a slot's photo as it is now, for drawing here (not this machine's own seats', nor on a server) */
static void netPhotoApply(int slot) {
    if (s_dedicated || netLocalSeatOfSlot(slot) >= 0) return;
    gevrPhotoOtherSet(slot, s_photo[slot].id ? s_photo[slot].data : NULL, s_photo[slot].id ? (s32)s_photo[slot].size : 0,
                      s_photo[slot].halves);
    NET_LOG("photo: slot %d %s (%u bytes)", slot, s_photo[slot].id ? "arrived" : "removed", (unsigned)s_photo[slot].size);
}

/* the host: a slot's player left; its photo (and any arriving) goes with them, so the
 * slot's next holder (a bot filling it at once, a joiner with none) never wears it; the
 * peers get the removal. A local seat that held the slot packs again when it is back. */
static void netPhotoSlotLeft(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    for (int seat = 0; seat < GEVR_MAX_LOCAL_PLAYERS; seat++)
        if (s_photo_local_slot[seat] == slot) s_photo_local_slot[seat] = -1;
    if (!s_photo[slot].id && !s_photo[slot].in_data) return;
    netPhotoClear(&s_photo[slot]);
    netPhotoApply(slot);
}

/* the host: a connection given a slot starts with nothing sent at that index. The sent
 * lists are keyed by the ENetPeer, and ENet hands a reconnect the same one: without
 * this the client (its cache cleared) would never get the photos or the house again. */
static void netPhotoSlotAttached(int slot) {
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS) return;
    s_photo_sent_peer[slot] = NULL;
    memset(s_photo_sent[slot], 0, sizeof(s_photo_sent[slot]));
    s_house_sent_peer[slot] = NULL;
    s_house_sent[slot] = 0;
}

struct netPhotoTo { ENetPeer *peer; int slot; };
static void netPhotoPut(void *ctx, const uint8_t *chunk, uint32_t size) {
    const struct netPhotoTo *to = (const struct netPhotoTo *)ctx;
    u8 raw[8 + NET_PHOTO_HEAD + NET_PHOTO_CHUNK];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_LOBBY_PHOTO);
    netbufWriteU8(&buf, (uint8_t)to->slot);
    netbufWriteData(&buf, chunk, size);
    if (buf.error) return;
    enet_peer_send(to->peer, NET_CHAN_RELIABLE, enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE));
    s_photo_chunks_sent++;
}
static void netPhotoSendTo(ENetPeer *peer, int slot) {
    struct netPhotoTo to = { peer, slot };
    netPhotoChunks(&s_photo[slot], netPhotoPut, &to);
}

/* a slot's photo, a chunk at a time: a client's own to the host, the host's relay to a client */
static void netReceiveLobbyPhoto(ENetPeer *peer, int slot_id, const uint8_t *data, size_t size) {
    uint32_t id, total, offset, len;
    uint8_t halves;
    const uint8_t *bytes;
    if (size < 8 || slot_id < 0 || slot_id >= s_max_players) return;
    if (!netPhotoReadChunk(data + 8, (uint32_t)(size - 8), &id, &total, &offset, &halves, &bytes, &len)) return;
    if (netIsHost() ? !netPeerOwnsSlot(peer, slot_id) : (peer != s_server_peer || netLocalSeatOfSlot(slot_id) >= 0)) return;
    const int r = netPhotoChunk(&s_photo[slot_id], id, total, offset, halves, bytes, len);
    if (r < 0) NET_ERR("photo: slot %d's chunk at %u refused", slot_id, (unsigned)offset);
    if (r == 1 && s_photo[slot_id].id &&
        !gevrPhotoPackValid(s_photo[slot_id].data, (s32)s_photo[slot_id].size, s_photo[slot_id].halves)) {
        /* not a photo as gevrPhotoPack makes them: neither drawn nor kept to relay (the slot has none) */
        NET_ERR("photo: slot %d's photo refused (%u bytes, halves %u)", slot_id, (unsigned)s_photo[slot_id].size,
                (unsigned)s_photo[slot_id].halves);
        netPhotoClear(&s_photo[slot_id]);
    }
    if (r == 1) netPhotoApply(slot_id);
}

/* a client in a match plays "Your House" in the host's house (gevr_house_level.c) */
int netHouseFromHost(void) {
    return !netIsHost() && s_server_peer && (s_state == NET_STATE_CLIENT_LOBBY || s_state == NET_STATE_INGAME);
}

static void netHousePut(void *ctx, const uint8_t *chunk, uint32_t size) {
    ENetPeer *peer = (ENetPeer *)ctx;
    u8 raw[8 + NET_PHOTO_HEAD + NET_PHOTO_CHUNK];
    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
    netbufStartWrite(&buf);
    netbufWriteU32(&buf, GEVR_NET_MAGIC);
    netbufWriteU16(&buf, GEVR_NET_VERSION);
    netbufWriteU8(&buf, NET_MSG_HOUSE);
    netbufWriteU8(&buf, 0);
    netbufWriteData(&buf, chunk, size);
    if (buf.error) return;
    enet_peer_send(peer, NET_CHAN_RELIABLE, enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE));
}

/* the host's house, a chunk at a time: whole, the client's rounds play in it */
static void netReceiveHouse(ENetPeer *peer, const uint8_t *data, size_t size) {
    uint32_t id, total, offset, len;
    uint8_t halves;
    const uint8_t *bytes;
    if (netIsHost() || peer != s_server_peer || size < 8) return;
    if (!netPhotoReadChunk(data + 8, (uint32_t)(size - 8), &id, &total, &offset, &halves, &bytes, &len)) return;
    const int r = netPhotoChunk(&s_house, id, total, offset, halves, bytes, len);
    if (r < 0) NET_ERR("house: the chunk at %u refused", (unsigned)offset);
    if (r == 1) gevrHouseLevelSetNet(s_house.id ? s_house.data : NULL, s_house.id ? (int)s_house.size : 0);
}

/* the host: its house packed while a "Your House" round is set or playing (the round being
 * played keeps it for a late joiner when the next is set without it); none, the peers let
 * theirs go */
static void netHousePack(void) {
    static u8 packed[GEVR_HOUSE_NET_MAX];
    const int want = netStageIsHouse(s_lobby_state.config.stage) ||
                     (s_round.config.mode == NET_MODE_HORDE && netStageIsHouse(s_round.config.stage));
    if (!want) gevrHouseLevelKeepNet(0);   /* a house a migration kept goes with Your House */
    const int size = want && !s_dedicated
                     ? gevrHouseLevelPackSource(packed, (int)sizeof(packed)) : 0;
    if (netPhotoTake(&s_house, size > 0 ? packed : NULL, size > 0 ? (uint32_t)size : 0, 0) == 1)
        NET_LOG("house: %s (%d bytes)", s_house.id ? "packed for the peers" : "none now", size > 0 ? size : 0);
}

/* each peer (or only one) sent the host's house once per change */
static void netHouseSend(ENetPeer *only) {
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        ENetPeer *peer = s_client_peers[i];
        if (netSlotIsLocalHuman(i) || i == s_local_slot || !peer || peer->state != ENET_PEER_STATE_CONNECTED) continue;
        if (netPeerSeenBefore(i, peer) || (only && peer != only)) continue;
        if (s_house_sent_peer[i] != peer) {
            s_house_sent_peer[i] = peer;
            s_house_sent[i] = 0;
        }
        if (s_house_sent[i] == s_house.id) continue;
        s_house_sent[i] = s_house.id;
        netPhotoChunks(&s_house, netHousePut, peer);
    }
}

/* the match start (to all, or a late joiner): the house goes first on the same reliable
 * channel, so a peer has it before its load asks (a second's wait loaded the level bare) */
static void netHouseBeforeStart(ENetPeer *only) {
    if (!netIsHost()) return;
    netHousePack();
    netHouseSend(only);
}

/* the host: repacked each second (the stations a player moves go too), sent on a change */
static void netSyncHouse(void) {
    if (!netIsHost() || (s_state != NET_STATE_HOSTING_LOBBY && s_state != NET_STATE_INGAME)) return;
    if (s_house_tick++ % 60 == 0) netHousePack();
    netHouseSend(NULL);
}

static void netSyncLocalPhotos(void) {
    const bool host = netIsHost() && (s_state == NET_STATE_HOSTING_LOBBY || s_state == NET_STATE_INGAME);
    const bool client = !netIsHost() && s_server_peer && (s_state == NET_STATE_CLIENT_LOBBY || s_state == NET_STATE_INGAME);
    if (!host && !client) return;
    /* this machine's seats: packed again when what goes changes */
    for (int seat = 0; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS && !s_dedicated; seat++) {
        const int slot = netSlotOfLocalSeat(seat);
        if (slot < 0 || slot >= GEVR_MAX_PLAYERS) continue;
        const uint32_t ver = gevrPhotoShared(seat, s_lobby_state.slots[slot].chr_id);   /* on the slot's character */
        if (ver == s_photo_local_ver[seat] && slot == s_photo_local_slot[seat]) continue;
        const int was = s_photo_local_slot[seat];
        if (was >= 0 && was != slot && was < GEVR_MAX_PLAYERS && netLocalSeatOfSlot(was) < 0) netPhotoClear(&s_photo[was]);
        s_photo_local_ver[seat] = ver;
        s_photo_local_slot[seat] = slot;
        u8 *packed = NULL;
        s32 packed_size = 0;
        u8 halves = 0;
        if (ver && gevrPhotoPack(seat, &packed, &packed_size, &halves)) {
            netPhotoTake(&s_photo[slot], packed, (uint32_t)packed_size, halves);
            NET_LOG("photo: seat %d (slot %d) packed, %d bytes", seat, slot, (int)packed_size);
        } else {
            netPhotoClear(&s_photo[slot]);
        }
        free(packed);
    }
    if (client) {
        if (s_photo_up_peer != s_server_peer) {   /* a new host (a migration): it hears them again */
            s_photo_up_peer = s_server_peer;
            memset(s_photo_up, 0, sizeof(s_photo_up));
        }
        for (int seat = 0; seat < s_local_count && seat < GEVR_MAX_LOCAL_PLAYERS; seat++) {
            const int slot = netSlotOfLocalSeat(seat);
            if (slot < 0 || slot >= GEVR_MAX_PLAYERS || s_photo_up[seat] == s_photo[slot].id) continue;
            s_photo_up[seat] = s_photo[slot].id;
            netPhotoSendTo(s_server_peer, slot);
        }
        return;
    }
    /* the host: a slot nobody holds now has no photo */
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        if (!s_photo[slot].id && !s_photo[slot].in_data) continue;
        if (slot < s_max_players && s_lobby_state.slots[slot].connected) continue;
        netPhotoClear(&s_photo[slot]);
        netPhotoApply(slot);
    }
    /* each peer, once, the slots' it has not got (never its own) */
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        ENetPeer *peer = s_client_peers[i];
        if (netSlotIsLocalHuman(i) || i == s_local_slot || !peer || peer->state != ENET_PEER_STATE_CONNECTED) continue;
        if (netPeerSeenBefore(i, peer)) continue;
        if (s_photo_sent_peer[i] != peer) {
            s_photo_sent_peer[i] = peer;
            memset(s_photo_sent[i], 0, sizeof(s_photo_sent[i]));
        }
        for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
            if (netPeerOwnsSlot(peer, slot) || s_photo_sent[i][slot] == s_photo[slot].id) continue;
            s_photo_sent[i][slot] = s_photo[slot].id;
            netPhotoSendTo(peer, slot);
        }
    }
}

void netPoll(void) {
    netHordeTick();
    netHordeSwitchTick();
    netSyncLocalLooks();
    netSyncLocalPhotos();
    netSyncHouse();
    static uint64_t last_ammo_us;
    uint64_t ammo_now=sysGetMicroseconds();
    if (netIsHost() && s_state == NET_STATE_INGAME && !s_round_reset_loading && netPlayersWereTicked() &&
        ammo_now-last_ammo_us >= 50000) {
        last_ammo_us=ammo_now;netSendAmmoState(NULL);
    }
    if (netIsHost() && s_state == NET_STATE_INGAME && !s_round_reset_loading && netPlayersWereTicked())
        netCoopHostTick();
    else if (!netIsHost() && s_state == NET_STATE_INGAME && netPlayersWereTicked()) {
        netCoopRunPlayerLists();
        netCoopClientTick();
    }
    if (s_state == NET_STATE_INGAME && !s_round_reset_loading && netPlayersWereTicked())
        netCoopReviveTick();
    if (netIsHost() && s_state == NET_STATE_INGAME && s_phase == NET_PHASE_IN_PROGRESS && netPlayersWereTicked()) {
        bool changed = false;
        for (int i=0;i<GEVR_MAX_PLAYERS;i++) {
            int eliminated = s_round.config.scenario == SCENARIO_YOLT && netPlayerInRound(i) && (s_lobby_state.slots[i].eliminated || g_playerPlayerData[i].order_out_in_yolt != 0);
            if (s_lobby_state.slots[i].eliminated != eliminated) { s_lobby_state.slots[i].eliminated = eliminated; changed = true; }
        }
        if (changed) { for (int i=0;i<GEVR_MAX_PLAYERS;i++) netVoiceForgetSlot((uint8_t)i); netBroadcastLobbyState(); }
    }
    if (!s_host) {
        netVoiceTick();
        return;
    }
    netClientInputTick();
    netHostInputTableTick();
    
    ENetEvent event;
    /*
     * A handler can end the host this loop services: a permanent spectator whose
     * host left gives the match up (netHostLost -> netMigrationGiveUpNow), a new
     * host takes over (netHostTakeOver), a kick disconnects (netDisconnect), each
     * destroying it. Serviced again, the freed host spun forever in ENet's
     * dispatch on a browser (address 0 is readable memory there: a spectator's
     * page froze when its host timed out, 2026-12-01) and would crash a native
     * build. So: only while it is still the host, and its peers only then.
     */
    netNoteStall();
    netApplyLoadingTimeouts();
    ENetHost *const serviced = s_host;
    while (s_host == serviced && enet_host_service(serviced, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                char ip_buf[64] = "unknown";
                enet_address_get_ip(&event.peer->address, ip_buf, sizeof(ip_buf));
                NET_LOG("A peer connected from %s:%u", ip_buf, event.peer->address.port);
                /* A vanished peer (a headset that quit or lost its network) is
                 * dropped in about six seconds, not ENet's half minute: the
                 * two-headset test saw a quitter stay in the match. */
                enet_peer_timeout(event.peer, 32, 3000, 6000);
                if (!netIsHost()) {
                    /* Connected as client -> send hello */
                    u8 raw[256];
                    struct netbuf buf = { .data = raw, .size = sizeof(raw) };
                    netbufStartWrite(&buf);
                    netbufWriteU32(&buf, GEVR_NET_MAGIC);
                    netbufWriteU16(&buf, GEVR_NET_VERSION);
                    netbufWriteU8(&buf, NET_MSG_HELLO);
                    netbufWriteU8(&buf, 0xFF);
                    const bool migrating = s_state == NET_STATE_MIGRATING && s_local_slot >= 0 && s_local_slot < GEVR_MAX_PLAYERS;
                    /* to a new host, the name the old one kept this slot under: a
                     * same-name joiner's was numbered ("Agent 2"), and the seat is
                     * reclaimed by name; its guests already send theirs below */
                    netbufWriteStr(&buf, migrating && s_lobby_state.slots[s_local_slot].name[0]
                                             ? s_lobby_state.slots[s_local_slot].name : VrPlayerName);
                    if (migrating) {
                        /* to the new host: the same character, and the slot it kept for this player */
                        netbufWriteU8(&buf, s_lobby_state.slots[s_local_slot].chr_id);
                        netbufWriteU8(&buf, (uint8_t)s_local_slot);
                    } else {
                        netbufWriteU8(&buf, s_preferred_chr_id);
                        netbufWriteU8(&buf, 0xFF);   /* no slot kept: the content block follows */
                    }
                    netContentWrite(&buf);
                    s_sent_input = netLocalInputClass();
                    netbufWriteU8(&buf, s_sent_input);   /* who is joining (net_protocol.h) */
                    netbufWriteU8(&buf, netLocalPlatform());
                    netbufWriteU8(&buf, s_local_reload);   /* how it reloads (NET_RELOAD_*) */
                    /* Protocol 28: extra local split-screen seats joining atomically with this peer */
                    const bool want_spec = migrating ? netSlotIsPermanentSpectator(s_local_slot) : s_join_as_spectator;
                    int want_extra = want_spec ? 0
                                               : (migrating ? (s_local_count > 1 ? s_local_count - 1 : 0)
                                                            : (s_local_desired_count > 1 ? s_local_desired_count - 1 : 0));
                    if (want_extra >= GEVR_MAX_LOCAL_PLAYERS) want_extra = GEVR_MAX_LOCAL_PLAYERS - 1;
                    netbufWriteU8(&buf, (uint8_t)want_extra);
                    for (int e = 0; e < want_extra; e++) {
                        int seat = 1 + e;
                        const NetLocalSeatConfig *sc = &s_local_seat_cfg[seat];
                        char gname[GEVR_MAX_NAME_LEN];
                        uint8_t gchr = sc->configured && sc->chr_id < netCharacterCount() ? sc->chr_id : (uint8_t)seat;
                        uint8_t gprev = 0xFF;
                        uint8_t ginput = sc->configured ? sc->input_class : NET_INPUT_PAD;
                        if (migrating && s_local_slots[seat] >= 0 && s_local_slots[seat] < GEVR_MAX_PLAYERS) {
                            int gs = s_local_slots[seat];
                            snprintf(gname, sizeof(gname), "%s", s_lobby_state.slots[gs].name);
                            gchr = s_lobby_state.slots[gs].chr_id;
                            gprev = (uint8_t)gs;
                        } else if (sc->configured && sc->name[0]) {
                            snprintf(gname, sizeof(gname), "%s", sc->name);
                        } else {
                            snprintf(gname, sizeof(gname), "%s (%d)", VrPlayerName, seat + 1);
                        }
                        netbufWriteStr(&buf, gname);
                        netbufWriteU8(&buf, gchr);
                        netbufWriteU8(&buf, gprev);
                        netbufWriteU8(&buf, ginput);
                    }
                    /* Additive tail byte: voluntary permanent spectator join flag */
                    netbufWriteU8(&buf, want_spec ? NET_HELLO_FLAG_SPECTATOR : 0u);

                    ENetPacket *packet = enet_packet_create(buf.data, buf.wp, ENET_PACKET_FLAG_RELIABLE);
                    enet_peer_send(event.peer, NET_CHAN_RELIABLE, packet);
                    NET_LOG("Sent hello packet to host (%d local seat(s)).", 1 + want_extra);
                    s_hello_sent = true;
                    netMigrationHostAnswered();
                }
                break;
            }
            case ENET_EVENT_TYPE_RECEIVE: {
                netHandlePacket(event.peer, event.packet->data, event.packet->dataLength);
                enet_packet_destroy(event.packet);
                break;
            }
            /* ENet's own timeout (the six seconds enet_peer_timeout set at the connect):
             * gone as surely as a goodbye. Unhandled, a vanished player kept the slot
             * (in the pre-match lobby, which has no silence clock, for good), and the
             * freed ENet peer kept its slot in peer->data, so the next joiner to get
             * that peer had its HELLO ignored. */
            case ENET_EVENT_TYPE_DISCONNECT_TIMEOUT:
            case ENET_EVENT_TYPE_DISCONNECT: {
                if (event.type == ENET_EVENT_TYPE_DISCONNECT_TIMEOUT) {
                    /* (ENet resets the peer before it says so: its own clocks are gone) */
                    const int ps = netPeerPrimarySlot(event.peer);
                    const uint64_t heard = netIsHost() ? (ps >= 0 ? s_slot_heard_us[ps] : 0) : s_host_heard_us;
                    NET_LOG("Peer timed out (slot %d, last heard %d ms ago%s).", netIsHost() ? ps : s_host_slot,
                            heard ? (int)((sysGetMicroseconds() - heard) / 1000) : -1,
                            sysGetMicroseconds() < s_stall_grace_until_us ? ", after a stall here" : "");
                } else {
                    NET_LOG("Peer disconnected.");
                }
                char departed_ip[64] = "";
                enet_address_get_ip(&event.peer->address, departed_ip, sizeof(departed_ip));
                netIceForgetPeer(departed_ip);
                if (netIsHost()) {
                    int primary = netPeerPrimarySlot(event.peer);
                    if (primary >= 0 && !(event.type == ENET_EVENT_TYPE_DISCONNECT_TIMEOUT && netHostKeepPlace(event.peer)))
                        netHostDropSlot(primary, NULL);
                } else if (netClientKickDisconnected(event.peer, event.data)) {
                    return;
                } else if (netClientHackDataDisconnected(event.peer, event.data)) {
                    /* the game's tick ends the hack's run (vr_menus.cpp gevrHackStopTick) */
                } else if (netClientContentRefused(event.peer, event.data)) {
                    /* the launcher shows why (netTakeJoinRefusal) */
                } else if (s_state == NET_STATE_INGAME && event.peer == s_server_peer) {
                    /* a link this machine's own long stop ended is no host gone; a goodbye is */
                    if (event.type == ENET_EVENT_TYPE_DISCONNECT_TIMEOUT && s_woke_us) netReturnToHost(event.peer);
                    else netHostLost(event.peer);
                    s_woke_us = 0;
                } else if (s_state == NET_STATE_MIGRATING && s_returning && s_hello_sent && event.type == ENET_EVENT_TYPE_DISCONNECT) {
                    /* the host is there and has no place for this player any more: the match is left, not split */
                    NET_LOG("The host has no place left");
                    netMigrationGiveUpNow();
                    return;
                } else if (s_state == NET_STATE_MIGRATING) {
                    /* an attempt at the new host failed; the glue tries again until the deadline */
                    NET_LOG("Rejoin attempt dropped");
                    s_server_peer = NULL;
                } else {
                    /* Server disconnected */
                    s_server_peer = NULL;
                    s_state = NET_STATE_OFFLINE;
                    netVoiceReset();
                }
                if (s_host == serviced) event.peer->data = NULL;   /* (its peers go with a destroyed host) */
                break;
            }
            case ENET_EVENT_TYPE_NONE:
            default:
                break;
        }
    }
    netReturnTick();
    netAwayTick();
    if (netIsHost() && s_state == NET_STATE_INGAME) {
        /* after a host change: a player who has not come back in time is gone */
        uint64_t now = sysGetMicroseconds();
        for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
            if (s_slot_grace_us[i] && !s_client_peers[i] && now > s_slot_grace_us[i]) {
                NET_LOG("Slot %d did not come back in time", i);
                netHostDropSlot(i, NULL);
            }
        }
    }
    uint64_t lobby_now = sysGetMicroseconds();
    if (netIsHost() && lobby_now - s_last_latency_us >= 1000000) {
        s_last_latency_us = lobby_now;
        for (int i=0;i<GEVR_MAX_PLAYERS;i++) {
            ENetPeer *peer = s_client_peers[i];
            s_lobby_state.slots[i].ping_ms = (i == s_host_slot || netSlotIsLocalHuman(i)) ? 0 :
                (peer && peer->state == ENET_PEER_STATE_CONNECTED ?
                    netLatencyValue(peer->roundTripTime, peer->lastReceiveTime, enet_time_get()) : NET_PING_UNKNOWN);
        }
        netBroadcastLobbyState();
        netBroadcastRoundNotice();
    }
    netClockTick();
    netDrainHostHits();
    netHostRemoveOldForNoRadar();
    netRoundTick();
    if (s_waiting_for_match_snapshot && s_stage_ready_sent &&
        s_state == NET_STATE_INGAME && !netIsHost() &&
        sysGetMicroseconds() - s_last_stage_ready_us > 3000000) {
        NET_LOG("Still waiting for in-progress snapshot; repeating stage-ready request");
        netStageLoaded();
    }
    netApplyLoadingTimeouts();
    netVoiceTick();
}
