#ifndef _NET_CORE_H
#define _NET_CORE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "net_protocol.h"
#include "net_match.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * No bool parameters here (#393). net_core.c sees the game's 4-byte bool
 * (netenet.h undoes <stdbool.h>, bondtypes.h then typedefs s32), every C++
 * and most C callers a 1-byte one. On Windows x64 a caller sets only the
 * argument's low byte, so netSetJoinAsSpectator(false) from the launcher
 * stored the register's other bytes and every PC client joined as a
 * spectator. Flags in are int; port/tests/test_net_bool_abi.py checks.
 */

typedef enum {
    NET_STATE_OFFLINE = 0,
    NET_STATE_HOSTING_LOBBY,
    NET_STATE_CONNECTING,
    NET_STATE_CLIENT_LOBBY,
    NET_STATE_INGAME,
    NET_STATE_MIGRATING     /* the host left mid-match: taking over, or rejoining the new host */
} NetState;

typedef enum {
    NET_PHASE_WAITING = 0,
    NET_PHASE_WARMUP = 1,
    NET_PHASE_IN_PROGRESS = 2
} NetPhase;

/* Lifecycle */
bool netInit(void);
void netShutdown(void);
void netPoll(void);
/* Local host policy, persisted on this headset; no additional wire fields. */
void netSetHostEqualization(int enabled, unsigned cap_ms);
int netGetHostEqualization(unsigned *cap_ms);
unsigned netGetSlotHostDelayMs(int slot);
void netHostEqualizationText(char *text, unsigned size);
void netBeginLocalShot(void);
void netEndLocalShot(void);

/* Session Management */
bool netHostStart(uint16_t port);   /* port 0: the game's, 27007 or a free fallback when another program holds it */
uint16_t netGetHostPort(void);      /* the UDP port this host holds (the LAN beacon's), 0 when not hosting */
const char *netHostError(void);     /* why the last host start failed ("" when it did not) */
bool netCouchCoopStart(int seats);   /* couch co-op: a co-op party on this machine only, its seats the players */
int netCouchCoopActive(void);
/* Practice: a deathmatch against bots on this machine only (net_core.c). Host, then the
 * player's character and loadout, then Launch; int returns (net_core's bool is 4 bytes) */
int netPracticeHost(void);
int netPracticeLaunch(void);
int netPracticeActive(void);
int netPracticeLoadStage(int code);   /* a test's: Practice's next round on that stage code */
int netHordeSoloHost(void);   /* the folder's solo Horde: Practice's loopback, Horde's saved choices */
int netHordeSoloLaunch(void);
int netHordeSoloActive(void);
/* the config Practice plays (the saved choices, Fixed bots), and how many bots it seats */
NetMatchConfig netPracticeConfig(void);
int netPracticeBotCount(const NetMatchConfig *c);
/* the Practice page's left and right on a CFG_* choice (net_game.h), by the host's rules, saved; whether it changed */
int netPracticeStep(int field, int dir);
/* the Practice page's value of a CFG_* choice: the stage as its list index, the bots it seats */
int netPracticeValue(int field);
/* its Cheats page (net_rules.h NET_PRACTICE_CHEATS): on, toggled; and Turbo mode now */
int netPracticeCheat(int bit);
void netPracticeToggleCheat(int bit);
int netPracticeTurbo(void);
/* Watch bots / Watch gun game (net_rules.h NET_PRACTICE_WATCH): the host watches; the Scenario row's name */
int netPracticeWatching(void);
const char *netPracticeScenarioName(void);
bool netConnect(const char *host_addr, uint16_t port);
bool netResolveHost(const char *name, char *ip, size_t cap);   /* blocks on DNS: off the frame thread */
void netDisconnect(void);
/* The host, before it leaves for its community ROM hack's data: every guest told why
 * (NET_DISCONNECT_HACK_DATA), waiting at most half a second for them to hear it. */
void netHostEndForHackData(void);

/* Status Queries */
NetState netGetState(void);
bool netIsActive(void);
bool netIsHost(void);
bool netIsDedicated(void);              /* a dedicated server: nobody plays here */
/* mod.net (gevr_modapi.c): a mod's message (NET_MOD_*) to a slot or 0xFF
 * everyone else, in a game; 1 when it went out */
int netSendModMessage(int kind, int to, const char *mod, const char *channel, const void *data, int len);
void netSetDedicated(int dedicated);   /* port/server, at start */
int netGetLocalSlot(void);
int netLocalSlotCount(void);        /* local human players on this machine (0 dedicated, 1..4) */
bool netSlotIsLocalHuman(int slot); /* true if slot is controlled by a human at this machine */
int netLocalSeatOfSlot(int slot);   /* 0..3 local viewport/seat index for slot, or -1 */
int netSlotOfLocalSeat(int seat);   /* match slot 0..7 for local seat 0..3, or -1 */
int netGetSlotOwner(int slot);      /* primary slot of the machine owning slot, or -1 */
void netSetLocalDesiredCount(int count); /* 1..GEVR_MAX_LOCAL_PLAYERS before host/connect */
void netSetLocalSeatConfig(int seat, const char *name, uint8_t chr_id, uint8_t input_class, const uint8_t loadout[4]);
int netRequestAddLocalGuest(const char *name, uint8_t chr_id, uint8_t input_class, const uint8_t loadout[4]);
bool netRequestRemoveLocalGuest(int slot);
const char *netTakeLocalGuestNotice(void);
int netGetHostSlot(void);
int netGetConnectedPlayerCount(void);
int netGetHumanPlayerCount(void);   /* connected slots that are not bots */
int netGetContenderCount(void);     /* connected slots but those who joined to watch */
bool netSlotIsBot(int slot);        /* a slot the host runs with AI input (gevr_bot.c) */
bool netSlotOwned(int slot);        /* this headset decides the slot's life: its own, the host's bots */
void netSendOwnedMove(int slot, const struct netplayermove *input);
int netGetMaxPlayers(void);
int netLobbyMinPlayers(void);   /* the fewest players the host can pick with this lobby */
NetPhase netGetPhase(void);
/* the window's and the browser tab's title online: "GoldenEye VR lobby - 2/8 - <mode> - <map> - starting in 10 s"; "" offline */
void netLobbyTitleText(char *out, int size);
bool netSlotOccupied(int slot);
bool netTakeRoundReset(void);
void netStageLoaded(void);
uint64_t netGetCountdownEndUs(void);   /* the next round's start, sysGetMicroseconds clock; 0 none */
bool netTakeStageFadeIn(void);         /* once after each online stage load */
void netHostRoundEnded(void);
void netHostContinue(void);
void netHostReturnToLobby(void);
void netHostStartRoundNow(void);
void netHostRestartWarmup(void);   /* host: this map again, in warmup (a dedicated server left empty) */
/* The pre-match lobby (docs/match-lobby.md): the party on the title stage until the host's START */
int netInMatchLobby(void);          /* this round is the lobby (every machine) */
int netLobbyRuleOn(void);           /* the host's Lobby rule, pending */
int netHostCanEnterLobby(void);     /* host: RETURN TO LOBBY would take everyone to it now */
void netHostIdleReset(void);        /* host: a dedicated server left empty: the lobby (its rule on) or the warmup */
int netLobbyReadyCount(int *humans); /* the humans in it who are READY (a dedicated server's seat aside); *humans all of them */
int netCountdownSecondsLeft(void);
void netHostRequestVotes(void);
int netHostStartRequested(void);
int netWarmupSecondsLeft(void);
void netRoundNoticeText(char *text, unsigned size);
void netRoundNoticeTextFit(char *text, unsigned size, int narrow);   /* narrow: quarter views */
int netHostKickPlayer(int slot);
int netHostCanKickPlayer(int slot);
int netLobbySlotConnected(int slot);
void netTouchLocalActivity(void);
const NetMsgLobbyState *netGetLobbyState(void);
const char *netGetSlotName(int slot);   /* NULL for an empty slot */
void netSetLocalAppVersion(const char *version);
const char *netGetLocalAppVersion(void);   /* "v0.5.15 (5a3b786)", "" before the launcher set it */
const char *netGetSlotAppVersion(int slot); /* NULL or empty if not announced */
const char *netTakeJoinRefusal(void);   /* why the host turned this join away (the content check), once; else NULL */
uint8_t netGetLobbyStage(void);
uint8_t netGetLobbyWeaponSet(void);
uint8_t netGetLobbyScenario(void);   /* a deathmatch's scenario; 0xFF co-op and Horde */
uint32_t netGetRandomSeed(void);
uint32_t netGetWorldEpoch(void);

/* Lobby Operations */
void netLobbySetReady(int ready);
void netLobbySetReadySlot(int slot, int ready);
int netSlotReady(int slot);
void netLobbySetCharacter(uint8_t chr_id);
void netLobbySetCharacterSlot(int slot, uint8_t chr_id);
void netSetPreferredCharacter(uint8_t chr_id);
void netLobbySetLoadout(const uint8_t items[4]);   /* my four spawn guns */
void netLobbySetLoadoutSlot(int slot, const uint8_t items[4]);
void netLobbySetTeamSlot(int slot, uint8_t team);
bool netLobbyHostLaunchMatch(void);
int netLobbyCanLaunch(void);

/* The match config (net_protocol.h NetMatchConfig) */
const NetMatchConfig *netGetMatchConfig(void);
const NetMatchConfig *netGetActiveMatchConfig(void);
NetMatchConfig netMatchConfigFromSettings(void);   /* the host's saved choices: launcher and dedicated server */
void netMatchConfigText(const NetMatchConfig *c, char *out, int size);   /* one line for the log */
void netLobbySetConfig(const NetMatchConfig *config);   /* host: kept and told to everyone */
void netApplyMatchConfig(void);             /* every headset, before each stage load */
int netGetPlayingCount(void);               /* connected and not spectating */
int netCoopActive(void);                    /* online in a co-op mission (NetMatchConfig.mode) */
int netCoopSession(void);                   /* a co-op party, in its menus or a mission */
void netCoopMissionEnded(int result);       /* boss.c bossReturnTitleStage: the mission ended here (NET_COOP_RESULT_*) */
int netMpPlayerCount(int fallback);         /* the game's player_count online: the humans in the round */
bool netSlotIsSpectator(int slot);
bool netLocalIsSpectator(void);
bool netSlotIsPermanentSpectator(int slot);
bool netLocalIsPermanentSpectator(void);
int gevrLocalWatches(void);          /* a spectator, or out of the round (bondview2.c gevrSlotOut) */
int netSlotsEnemies(int a, int b);   /* opposite sides of a team game in play */
int  netGetSpectatorCount(void);
int  netGetLeadSpectatorSlot(void);
bool netLocalIsLeadSpectator(void);
void netSetJoinAsSpectator(int spectator);
bool netGetJoinAsSpectator(void);
int netVoiceSameGroup(int a, int b);
int netVoiceModeForPair(int a, int b);
void netSendSpecialTaken(s32 item);         /* the local player took the flag or the Golden Gun */

/* Gameplay State Sending */
void netSendLocalPlayerMove(const struct netplayermove *move);
void netSendLocalPlayerState(const NetMsgPlayerState *state);
void netSendHitReport(uint8_t target_slot, uint8_t weapon_id, uint8_t hit_part, float hit_x, float hit_y, float hit_z, float dmg);
void netSendWorldHitReport(uint8_t target_slot, uint8_t weapon_id, float hit_x, float hit_y, float hit_z, float dmg);
void netSendRespawnEvent(uint8_t pad_index, float theta);
void netSendFireEvent(uint8_t weapon_id);

/* Remote State Retrieval */
const struct netplayermove *netGetRemotePlayerMove(int slot_id);
const NetMsgPlayerState *netGetRemotePlayerState(int slot_id);
int netGetAvatarPose(int slot, GevrAvatarPose *pose, float weight[3]);
bool netIsRemotePlayerActive(int slot_id);
int netLastAttacker(int slot);   /* the last slot whose damage this headset applied to slot's player, or slot itself */
int netGetRemoteAim(int slot_id, int hand, coord3d *origin, coord3d *dir);   /* 1 with the owner's world-space barrel */

/* VoIP */
void netSendVoipChunk(uint32_t sequence, const uint8_t *opus_data, uint16_t size);

/* Ballots (mpmenu.c NEXT MAP / NEXT WEAPONS rows); kind is NET_BALLOT_* */
void netSetLocalVote(int kind, int idx);    /* -1: no vote */
void netSetVoteSlot(int slot, int kind, int idx);
int netGetVote(int kind, int slot);         /* -1 none */

/* Host migration (vr_menus.cpp gevrLobbyGameTick drives the transports) */
void netSetGameName(const char *name);              /* the LAN beacon's name, shared with the clients */
void netSetLobbyHandoff(const char *code, const char *token);   /* the internet lobby, shared with the clients */
const char *netGetGameName(void);
const char *netGetLobbyCode(void);
const char *netGetLobbyToken(void);
int netGetLivePlayerCount(void);            /* connected players with a live connection (the lobby service's count) */
int netGetFlatPlayerCount(void);            /* the people playing flat: this host and guests by their HELLO (the lobby's count) */
int netGetSlotInputClass(int slot);         /* NET_INPUT_*: what a slot plays with (the roster's "Device" tooltip) */
int netGetSlotPlatform(int slot);           /* NET_PLATFORM_*: what a slot runs on */
const char *netGetSlotDeviceKey(int slot);  /* "quest", "pcvr", "visionos"...; "" if unknown (the lobby service's devices) */
const char *netGetSlotDeviceName(int slot); /* "Quest", "PC VR", "Vision Pro"...; "" if unknown (the roster's "Device") */
/* The roster's Add friend: this player's friend code from the friends service (vr_friends.cpp
 * gevrFriendsTick), "" none, carried to the lobby (NET_MSG_FRIEND_CODE); each slot's, "" unknown. */
void netSetLocalFriendCode(const char *code);
const char *netGetSlotFriendCode(int slot);
/* How each player reloads, NET_RELOAD_* (net_protocol.h): this player's from vr_friends.cpp
 * every tick, each slot's (UNKNOWN for a bot, a server seat or an older build), and how many
 * reload with the button (the lobby list's count). */
void netSetLocalReloadMode(int mode);
int netGetLocalReloadMode(void);
int netGetSlotReloadMode(int slot);
int netGetButtonReloadCount(void);
void netGetSlotBuild(int slot, char *out, size_t size);   /* "0.5.20" from the slot's app version; "" if none */
const char *netGetLocalDeviceKey(void);     /* this player's device key, online or not */
void netGetLocalBuild(char *out, size_t size);   /* this player's build, as netGetSlotBuild */
bool netTakeHostTakeover(void);             /* once: this headset was elected host; set the transport, then netHostTakeOver */
bool netHostTakeOver(uint16_t port);   /* port 0 as netHostStart's */
bool netMigrationWantsRejoin(const char **old_host_ip);   /* a client still looking for the new host */
bool netMigrationConnecting(void);          /* its ENet connection is under way */
void netMigrationGiveUp(void);

#ifdef __cplusplus
}
#endif

#endif /* _NET_CORE_H */
