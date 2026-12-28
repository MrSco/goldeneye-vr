#include "net_discovery.h"
#include "net_core.h"
#include "platform.h"
#include "system.h"   /* sysLogPrintf */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef ntohl
#undef ntohl
#endif
#ifdef ntohs
#undef ntohs
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define CLOSE_SOCKET closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#define CLOSE_SOCKET close
#define SOCKET int
#define INVALID_SOCKET -1
#endif
#include "gevr_udp.h"

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;      /* GEVR_NET_MAGIC */
    uint16_t version;    /* GEVR_NET_VERSION */
    uint16_t port;
    char     name[GEVR_MAX_NAME_LEN];
    uint8_t  player_count;
    uint8_t  max_players;
    uint8_t  stage_num;
    uint8_t  weapon_set; /* mp_weapon.c's set, the host's choice */
    uint8_t  phase;
    uint8_t  joinable;
    uint32_t host_id;    /* the sender's s_self_id: a headset hears its own broadcast */
} NetDiscoveryBeacon;
/*
 * Additive, no bump: the beacon, then a tag, "VR players only" and how many
 * play flat (as the lobby service lists them). An older build reads the
 * beacon above and leaves the rest; one without the tail lists as unknown.
 */
#define NET_BEACON_TAIL_TAG 0x56u   /* 'V' */
typedef struct {
    NetDiscoveryBeacon base;
    uint8_t tail_tag;
    uint8_t vr_only;
    uint8_t flat_players;
} NetDiscoveryBeaconTail;
/* Additive, no bump: after that tail, a reload tail: "Hand reload only" and how many reload
 * with the button. An older build reads up to the tail above. */
#define NET_BEACON_RELOAD_TAG 0x52u   /* 'R' */
typedef struct {
    NetDiscoveryBeaconTail tail;
    uint8_t reload_tag;
    uint8_t hand_only;
    uint8_t button_players;
} NetDiscoveryBeaconReload;
/* Additive, no bump: after the reload tail, the host's "Allow spectators", so a player is
 * offered Watch only where the host takes a watcher. An older build reads up to the above. */
#define NET_BEACON_SPECTATORS_TAG 0x53u   /* 'S' */
typedef struct {
    NetDiscoveryBeaconReload reload;
    uint8_t spectators_tag;
    uint8_t spectators;
} NetDiscoveryBeaconSpectators;
/* Additive, no bump: after the spectators tail, a deathmatch's scenario, for the list's mode
 * column (GE32's "Ops CTF Streets 0/16"); 0xFF co-op and Horde. An older build reads up to the above. */
#define NET_BEACON_SCENARIO_TAG 0x43u   /* 'C' */
typedef struct {
    NetDiscoveryBeaconSpectators spectators;
    uint8_t scenario_tag;
    uint8_t scenario;
} NetDiscoveryBeaconScenario;
/*
 * A LAN game's ping (issue #447; Dab's Mod's LAN list has "the finder's own round trip to the
 * host"): a player with LAN Games open asks each game it hears once a beacon, and the host
 * sends the packet back. Additive, no bump: an older host never answers (its row says "--").
 * As long as a beacon, so that an older build's reader, which ends its frame at a shorter
 * packet, passes over it as it does over another game's.
 */
#define NET_LAN_PING_MAGIC 0x50564547u   /* 'GEVP' */
typedef struct {
    uint32_t magic;
    uint32_t to;         /* the ask: the host's beacon id; the answer: the asker's */
    uint32_t from;
    uint32_t stamp;      /* the asker's clock, microseconds: comes back as it went */
    uint8_t  answer;
    uint8_t  fill[sizeof(NetDiscoveryBeacon) - 17];
} NetDiscoveryPing;
#pragma pack(pop)
_Static_assert(sizeof(NetDiscoveryPing) == sizeof(NetDiscoveryBeacon), "an older build passes over a ping");

extern int VrMpVrOnly;   /* the host's "VR players only" (vr_settings_defaults.c) */
extern int VrMpHandReloadOnly;   /* the host's "Hand reload only" */
extern int VrMpAllowSpectators;   /* the host's "Allow spectators" */

extern bool netTestLoopback(void);   /* net_core.c: a test copy stays on 127.0.0.1 */
static SOCKET s_disc_socket = INVALID_SOCKET;
static bool s_broadcasting = false;
static char s_broadcast_name[GEVR_MAX_NAME_LEN] = "GoldenEye VR Host";
static uint32_t s_last_broadcast_ms = 0;

static NetDiscoveredServer s_servers[GEVR_MAX_LAN_SERVERS];
static int s_server_count = 0;
static uint32_t s_now_ms;             /* the last update's clock */
static uint32_t s_looked_ms;          /* the list was last read then: only a list on the screen pings */

/* This run's id, stamped on our beacons: our own game came back in the Join
 * list (user). Random per run, so it holds on any number of interfaces. */
static uint32_t s_self_id = 0;

bool netDiscoveryInit(void) {
#ifdef GEVR_WEB
    return false;
#endif
    if (s_disc_socket != INVALID_SOCKET) return true;

    while (s_self_id == 0) {
#ifdef __ANDROID__
        s_self_id = arc4random();
#else
        s_self_id = (uint32_t)time(NULL) ^ (uint32_t)clock() ^ (uint32_t)(uintptr_t)&s_self_id;
#endif
    }
    
    s_disc_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_disc_socket == INVALID_SOCKET) return false;
    gevrUdpNoReset(s_disc_socket);
    
    /* Enable broadcast */
    int broadcast_enable = 1;
    setsockopt(s_disc_socket, SOL_SOCKET, SO_BROADCAST, (const char *)&broadcast_enable, sizeof(broadcast_enable));
    
    /* Allow address reuse */
    int reuse = 1;
#ifdef SO_REUSEADDR
    setsockopt(s_disc_socket, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));
#endif
#ifdef SO_REUSEPORT
    setsockopt(s_disc_socket, SOL_SOCKET, SO_REUSEPORT, (const char *)&reuse, sizeof(reuse));
#endif
    
    /* Non-blocking socket */
#ifdef _WIN32
    u_long non_blocking = 1;
    ioctlsocket(s_disc_socket, FIONBIO, &non_blocking);
#else
    int flags = fcntl(s_disc_socket, F_GETFL, 0);
    fcntl(s_disc_socket, F_SETFL, flags | O_NONBLOCK);
#endif

    struct sockaddr_in recv_addr;
    memset(&recv_addr, 0, sizeof(recv_addr));
    recv_addr.sin_family = AF_INET;
    recv_addr.sin_port = htons(GEVR_DISCOVERY_PORT);
    {
        /* a test copy stays on 127.0.0.1 (net_core.c). Off Windows a socket bound there gets no
         * broadcast at all (the kernel gives one to sockets bound to its address or to any), so
         * it binds to any, broadcasts on the loopback's 127.255.255.255, which never leaves the
         * machine, and takes only beacons from 127.x (test_online_folder's LAN Games, Linux) */
#ifdef _WIN32
        recv_addr.sin_addr.s_addr = netTestLoopback() ? htonl(INADDR_LOOPBACK) : INADDR_ANY;
#else
        recv_addr.sin_addr.s_addr = INADDR_ANY;
#endif
    }
    
    bind(s_disc_socket, (struct sockaddr *)&recv_addr, sizeof(recv_addr));
    
    s_server_count = 0;
    return true;
}

void netDiscoveryShutdown(void) {
    if (s_disc_socket != INVALID_SOCKET) {
        CLOSE_SOCKET(s_disc_socket);
        s_disc_socket = INVALID_SOCKET;
    }
    s_broadcasting = false;
    s_server_count = 0;
}

void netDiscoveryStartBroadcasting(const char *server_name) {
    s_broadcasting = true;
    if (server_name) {
        snprintf(s_broadcast_name, GEVR_MAX_NAME_LEN, "%s", server_name);
    }
}

void netDiscoveryStopBroadcasting(void) {
    s_broadcasting = false;
}

/* Each beacon to this address as well (a dedicated server in WSL2, whose
 * broadcasts stay inside WSL: tools/gevr_udp_relay.py puts them on the LAN). */
static struct sockaddr_in s_also_to;
void netDiscoveryAlsoSendTo(const char *ip) {
    memset(&s_also_to, 0, sizeof(s_also_to));
    if (ip && inet_pton(AF_INET, ip, &s_also_to.sin_addr) == 1) {
        s_also_to.sin_family = AF_INET;
        s_also_to.sin_port = htons(GEVR_DISCOVERY_PORT);
    }
}

/* where a beacon goes; a test's copies stay on the loopback (its socket is bound there on Windows) */
static uint32_t discoveryEveryone(void) {
#ifndef _WIN32
    if (netTestLoopback()) return htonl(0x7fffffffu);   /* 127.255.255.255 */
#endif
    return INADDR_BROADCAST;
}

/* a test's copies share one address and port, where a packet to it reaches one of them: to all, as a beacon */
static void discoverySend(const void *packet, size_t size, struct sockaddr_in to) {
    if (netTestLoopback()) to.sin_addr.s_addr = discoveryEveryone();
    sendto(s_disc_socket, (const char *)packet, (int)size, 0, (struct sockaddr *)&to, sizeof(to));
}

static void discoveryAsk(const NetDiscoveredServer *srv, struct sockaddr_in to) {
    NetDiscoveryPing ask;
    memset(&ask, 0, sizeof(ask));
    ask.magic = PD_LE32(NET_LAN_PING_MAGIC);
    ask.to = PD_LE32(srv->host_id);
    ask.from = PD_LE32(s_self_id);
    ask.stamp = PD_LE32((uint32_t)sysGetMicroseconds());
    discoverySend(&ask, sizeof(ask), to);
}

/* an ask for this host is sent back; an answer to this player is that game's ping */
static void discoveryPing(const NetDiscoveryPing *got, struct sockaddr_in sender) {
    if (PD_LE32(got->to) != s_self_id) return;
    if (!got->answer) {
        if (!s_broadcasting) return;
        NetDiscoveryPing answer = *got;
        answer.to = got->from;
        answer.from = got->to;
        answer.answer = 1;
        discoverySend(&answer, sizeof(answer), sender);
        return;
    }
    const uint32_t us = (uint32_t)sysGetMicroseconds() - PD_LE32(got->stamp);
    if (us > 5000000u) return;   /* not an answer to anything asked lately */
    for (int i = 0; i < s_server_count; i++) {
        NetDiscoveredServer *srv = &s_servers[i];
        if (srv->host_id != PD_LE32(got->from)) continue;
        const uint16_t was = srv->ping_ms;
        srv->pings[srv->pings_heard++ % NET_LAN_PINGS] = (uint16_t)(us < 1000 ? 1 : (us + 500) / 1000);
        srv->ping_ms = NET_LAN_PING_UNKNOWN;
        for (int k = 0; k < srv->pings_heard && k < NET_LAN_PINGS; k++)
            if (srv->pings[k] < srv->ping_ms) srv->ping_ms = srv->pings[k];
        if (srv->pings_heard >= 2 * NET_LAN_PINGS) srv->pings_heard -= NET_LAN_PINGS;
        if (was == NET_LAN_PING_UNKNOWN) sysLogPrintf(LOG_NOTE, "lan: %s answers in %u ms", srv->server_name, (unsigned)srv->ping_ms);
    }
}

void netDiscoveryUpdate(uint32_t current_time_ms) {
    if (s_disc_socket == INVALID_SOCKET) return;
    s_now_ms = current_time_ms;
    
    /* 1. Broadcast beacon if hosting */
    /* the port the host's socket holds, read at each beacon: 27007, or the fallback when another
     * program held it (net_core.c netCreateHost), and a host that took a match over */
    if (s_broadcasting && netGetHostPort() && (current_time_ms - s_last_broadcast_ms >= 1000)) {
        s_last_broadcast_ms = current_time_ms;
        
        NetDiscoveryBeacon beacon;
        beacon.magic = PD_LE32(GEVR_NET_MAGIC);
        beacon.version = PD_LE16(GEVR_NET_VERSION);
        beacon.port = PD_LE16(netGetHostPort());
        {
            static uint16_t logged;   /* the port each beacon names, logged when it changes */
            if (netGetHostPort() != logged) {
                logged = netGetHostPort();
                sysLogPrintf(LOG_NOTE, "lan: beacons name port %u", (unsigned)logged);
            }
        }
        snprintf(beacon.name, GEVR_MAX_NAME_LEN, "%s", s_broadcast_name);
        beacon.player_count = (uint8_t)netGetHumanPlayerCount();   /* a joiner takes a bot's place */
        beacon.max_players = (uint8_t)netGetMaxPlayers();
        beacon.stage_num = (uint8_t)netGetLobbyStage();
        beacon.weapon_set = netGetLobbyWeaponSet();
        beacon.phase = (uint8_t)netGetPhase();
        beacon.joinable = beacon.player_count < beacon.max_players;
        beacon.host_id = PD_LE32(s_self_id);
        NetDiscoveryBeaconReload sentReload;
        NetDiscoveryBeaconTail sent;
        sent.base = beacon;
        sent.tail_tag = NET_BEACON_TAIL_TAG;
        sent.vr_only = VrMpVrOnly ? 1 : 0;
        {
            const int flat = netGetFlatPlayerCount();
            sent.flat_players = (uint8_t)(flat < beacon.player_count ? flat : beacon.player_count);
        }
        sentReload.tail = sent;
        sentReload.reload_tag = NET_BEACON_RELOAD_TAG;
        sentReload.hand_only = VrMpHandReloadOnly ? 1 : 0;
        {
            const int button = netGetButtonReloadCount();
            sentReload.button_players = (uint8_t)(button < beacon.player_count ? button : beacon.player_count);
        }
        NetDiscoveryBeaconSpectators sentAll;
        sentAll.reload = sentReload;
        sentAll.spectators_tag = NET_BEACON_SPECTATORS_TAG;
        sentAll.spectators = VrMpAllowSpectators ? 1 : 0;
        NetDiscoveryBeaconScenario sentScenario;
        sentScenario.spectators = sentAll;
        sentScenario.scenario_tag = NET_BEACON_SCENARIO_TAG;
        sentScenario.scenario = netGetLobbyScenario();
        
        struct sockaddr_in broadcast_addr;
        memset(&broadcast_addr, 0, sizeof(broadcast_addr));
        broadcast_addr.sin_family = AF_INET;
        broadcast_addr.sin_port = htons(GEVR_DISCOVERY_PORT);
        broadcast_addr.sin_addr.s_addr = discoveryEveryone();
        
        sendto(s_disc_socket, (const char *)&sentScenario, sizeof(sentScenario), 0,
               (struct sockaddr *)&broadcast_addr, sizeof(broadcast_addr));
        if (s_also_to.sin_family == AF_INET) {
            sendto(s_disc_socket, (const char *)&sentScenario, sizeof(sentScenario), 0,
                   (struct sockaddr *)&s_also_to, sizeof(s_also_to));
        }
    }
    
    /* 2. Receive incoming beacons */
    char buffer[256];
    struct sockaddr_in sender_addr;
    socklen_t addr_len = sizeof(sender_addr);
    
    int bytes = recvfrom(s_disc_socket, buffer, sizeof(buffer), 0,
                         (struct sockaddr *)&sender_addr, &addr_len);
    while (bytes >= (int)sizeof(NetDiscoveryBeacon)) {
        const NetDiscoveryBeacon *b = (const NetDiscoveryBeacon *)buffer;
        uint32_t magic = PD_LE32(b->magic);
        uint16_t version = PD_LE16(b->version);
        uint16_t port = PD_LE16(b->port);
        const bool outside = netTestLoopback() && (ntohl(sender_addr.sin_addr.s_addr) >> 24) != 127;
        if (magic == NET_LAN_PING_MAGIC && !outside) discoveryPing((const NetDiscoveryPing *)buffer, sender_addr);
        if (magic == GEVR_NET_MAGIC && version == GEVR_NET_VERSION && PD_LE32(b->host_id) != s_self_id && !outside) {
            char sender_ip[32];
            inet_ntop(AF_INET, &sender_addr.sin_addr, sender_ip, sizeof(sender_ip));
            
            /* Update existing or add new server */
            int found_idx = -1;
            for (int i = 0; i < s_server_count; i++) {
                if (strcmp(s_servers[i].host_ip, sender_ip) == 0 && s_servers[i].port == port) {
                    found_idx = i;
                    break;
                }
            }
            
            if (found_idx < 0 && s_server_count < GEVR_MAX_LAN_SERVERS) {
                found_idx = s_server_count++;
                memset(&s_servers[found_idx], 0, sizeof(s_servers[found_idx]));
                s_servers[found_idx].ping_ms = NET_LAN_PING_UNKNOWN;
            }
            
            if (found_idx >= 0) {
                NetDiscoveredServer *srv = &s_servers[found_idx];
                if (srv->host_id != PD_LE32(b->host_id)) {   /* another game at that address now */
                    srv->host_id = PD_LE32(b->host_id);
                    srv->ping_ms = NET_LAN_PING_UNKNOWN;
                    srv->pings_heard = 0;
                }
                snprintf(srv->host_ip, sizeof(srv->host_ip), "%s", sender_ip);
                srv->port = port;
                snprintf(srv->server_name, sizeof(srv->server_name), "%s", b->name);
                srv->player_count = b->player_count;
                srv->max_players = b->max_players;
                srv->stage_num = b->stage_num;
                srv->weapon_set = b->weapon_set;
                srv->phase = b->phase;
                srv->joinable = b->joinable;
                if (bytes >= (int)sizeof(NetDiscoveryBeaconTail) &&
                    ((const NetDiscoveryBeaconTail *)buffer)->tail_tag == NET_BEACON_TAIL_TAG) {
                    const NetDiscoveryBeaconTail *t = (const NetDiscoveryBeaconTail *)buffer;
                    srv->vr_only = t->vr_only != 0;
                    srv->flat_players = t->flat_players;
                } else {
                    srv->vr_only = 0;
                    srv->flat_players = 0xFF;   /* an older host: not said */
                }
                if (bytes >= (int)sizeof(NetDiscoveryBeaconReload) &&
                    ((const NetDiscoveryBeaconReload *)buffer)->reload_tag == NET_BEACON_RELOAD_TAG) {
                    const NetDiscoveryBeaconReload *r = (const NetDiscoveryBeaconReload *)buffer;
                    srv->hand_only = r->hand_only != 0;
                    srv->button_players = r->button_players;
                } else {
                    srv->hand_only = 0;
                    srv->button_players = 0xFF;   /* an older host: not said */
                }
                if (bytes >= (int)sizeof(NetDiscoveryBeaconSpectators) &&
                    ((const NetDiscoveryBeaconSpectators *)buffer)->spectators_tag == NET_BEACON_SPECTATORS_TAG) {
                    srv->spectators = ((const NetDiscoveryBeaconSpectators *)buffer)->spectators != 0;
                } else {
                    srv->spectators = 0xFF;   /* an older host: not said */
                }
                if (bytes >= (int)sizeof(NetDiscoveryBeaconScenario) &&
                    ((const NetDiscoveryBeaconScenario *)buffer)->scenario_tag == NET_BEACON_SCENARIO_TAG)
                    srv->scenario = ((const NetDiscoveryBeaconScenario *)buffer)->scenario;
                else
                    srv->scenario = 0xFF;   /* an older host: not said */
                srv->last_seen_ms = current_time_ms;
                if (current_time_ms - s_looked_ms < 2000) discoveryAsk(srv, sender_addr);
            }
        }
        
        bytes = recvfrom(s_disc_socket, buffer, sizeof(buffer), 0,
                         (struct sockaddr *)&sender_addr, &addr_len);
    }
    
    /* 3. Prune servers older than 5 seconds */
    for (int i = 0; i < s_server_count; i++) {
        if (current_time_ms - s_servers[i].last_seen_ms > 5000) {
            s_servers[i] = s_servers[s_server_count - 1];
            s_server_count--;
            i--;
        }
    }
}

int netDiscoveryGetServerCount(void) {
    return s_server_count;
}

const NetDiscoveredServer *netDiscoveryGetServer(int index) {
    if (index < 0 || index >= s_server_count) return NULL;
    s_looked_ms = s_now_ms;
    return &s_servers[index];
}
