#ifndef _NET_DISCOVERY_H
#define _NET_DISCOVERY_H

#include <stdbool.h>
#include <stdint.h>
#include "net_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_DISCOVERY_PORT 27008
#define GEVR_MAX_LAN_SERVERS 8
#define NET_LAN_PING_UNKNOWN 0xFFFFu
#define NET_LAN_PINGS 5          /* the least of the last this many is shown: each waits for both games' next frame */

typedef struct {
    char     host_ip[32];
    uint16_t port;
    char     server_name[GEVR_MAX_NAME_LEN];
    uint8_t  player_count;
    uint8_t  max_players;
    uint8_t  stage_num;
    uint8_t  weapon_set;
    uint8_t  phase;
    uint8_t  joinable;
    uint8_t  vr_only;       /* the host's "VR players only" */
    uint8_t  flat_players;  /* how many play flat; 0xFF: an older host did not say */
    uint8_t  hand_only;     /* the host's "Hand reload only" */
    uint8_t  button_players;/* how many reload with the button; 0xFF: an older host did not say */
    uint8_t  spectators;    /* the host's "Allow spectators"; 0xFF: an older host did not say */
    uint8_t  scenario;      /* a deathmatch's scenario; 0xFF: co-op, Horde, or an older host */
    uint32_t last_seen_ms;
    uint32_t host_id;       /* the beacon's, which its ping asks for */
    uint16_t ping_ms;       /* the way there and back; NET_LAN_PING_UNKNOWN: no answer (yet, or an older host) */
    uint16_t pings[NET_LAN_PINGS];
    uint8_t  pings_heard;
} NetDiscoveredServer;

bool netDiscoveryInit(void);
void netDiscoveryShutdown(void);
void netDiscoveryUpdate(uint32_t current_time_ms);

/* Host beacon control */
void netDiscoveryStartBroadcasting(const char *server_name);   /* each beacon names the port the host holds (netGetHostPort) */
void netDiscoveryStopBroadcasting(void);
void netDiscoveryAlsoSendTo(const char *ip);   /* each beacon to this address too (a server in WSL2) */

/* Client LAN list query */
int netDiscoveryGetServerCount(void);
const NetDiscoveredServer *netDiscoveryGetServer(int index);

#ifdef __cplusplus
}
#endif

#endif /* _NET_DISCOVERY_H */
