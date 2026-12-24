/* Production state functions with the socket and game clock stubbed. */
#include "net/netenet.h"
#undef s_host /* Winsock's in_addr byte-field macro */
static void fixtureDamage(uint8_t,uint8_t,uint8_t,float,float,float);
#include "../src/net/net_core.c"
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
struct player_data g_playerPlayerData[MAX_PLAYER_COUNT];
s32 g_gameOverFlag, D_80048394;
struct player *g_playerPointers[MAX_PLAYER_COUNT];
s32 startpadcount=8;
static unsigned char sent_data[1024];   /* an eight-player match snapshot is 739 bytes */
static size_t sent_size;
static int fixture_cur=-1;   /* the player ticking, when not the local one (a bot) */
s32 get_cur_playernum(void) { return fixture_cur>=0 ? fixture_cur : s_local_slot; }
s32 gevrSlotOut(s32 slot) { (void)slot; return 0; }   /* bondview2.c: out of the round */
s32 getPlayerCount(void) { return s_max_players; }
static int respawn_calls;
void set_cur_player(s32 slot) { (void)slot; }
void mp_respawn_handler_net(s32 pad,float theta) { (void)pad;(void)theta;respawn_calls++; }

int bondinvHasInvItem(ITEM_IDS item) { (void)item; return 0; }
static s32 fixture_points[MAX_PLAYER_COUNT];   /* mpmenu.c's, a player's points (Gun Game's rung) */
s32 get_points_for_mp_player(s32 playernum) { return playernum>=0 && playernum<MAX_PLAYER_COUNT ? fixture_points[playernum] : 0; }
int gevrCatchOddjobChr(void) { return 10; }   /* gevr_catch.c: front.c's Oddjob row */
int VrMpStage,VrMpWeaponSet,VrMpChr,VrMpScenario,VrMpLength,VrMpHealth;
int VrGuestChr[3];
int VrMpDual,VrMpLoadouts,VrMpNextRound,VrMpCustom[4],VrMpLoadout[4],VrMpVoiceMode,VrMpFriendlyFire,VrMpFunFlags,VrMpGunSize,VrMpMaxPlayers;
int VrPracticeCheats, VrMpMode;
int VrMpMovementSpeed;
int VrMpHandicaps;
int VrMpLobby, VrMpWarmup, VrMpMusic;
int VrMpOutfit[4], VrMpHead[4], VrMpHands[4];
/* players' photos (gevr_photo.c, gevr_photohead.c): a seat's packed photo and what arrived */
static uint32_t photo_shared[4];
static unsigned char photo_packed[2500];
static int photo_set_calls,photo_set_slot,photo_set_size,photo_set_halves,photo_set_first,photo_clears;
static int photo_shared_chr=-1;   /* the character gevrPhotoShared was last asked about */
u32 gevrPhotoShared(s32 seat,s32 chr) { photo_shared_chr=chr;return seat>=0 && seat<4 ? photo_shared[seat] : 0; }
s32 gevrPhotoPack(s32 seat,u8 **data,s32 *size,u8 *halves) {
    (void)seat;*data=(u8 *)malloc(sizeof(photo_packed));memcpy(*data,photo_packed,sizeof(photo_packed));
    *size=(s32)sizeof(photo_packed);*halves=3;return 1;
}
s32 gevrPhotoOtherSet(s32 slot,const u8 *data,s32 size,u8 halves) {
    photo_set_calls++;photo_set_slot=slot;photo_set_size=data ? size : 0;photo_set_halves=halves;photo_set_first=data && size ? data[0] : -1;
    return 1;
}
void gevrPhotoOthersClear(void) { photo_clears++; }
static int photo_invalid;   /* gevrPhotoPackValid says no (the real one reads a JPEG's header) */
s32 gevrPhotoPackValid(const u8 *data,s32 size,u8 halves) { return data && size>0 && halves>=1 && halves<=3 && !photo_invalid; }
/* front.c's MP_handicap_table damage modifiers, filled from front.c by test_multiplayer.py */
static const float s_mp_damage[11] = { /* MP_HANDICAP_TABLE */ };
s32 player_handicap[MAX_PLAYER_COUNT];
f32 get_player_mp_handicap(s32 player) { return s_mp_damage[player_handicap[player]]; }
int VrMpBotMode,VrMpBotCount=3,VrMpBotDifficulty=2,VrMpBotFace;
int VrMpBotPersonality,VrMpBotLook[7],VrMpBotPers[7];
/* the face library (gevr_photo.h gevrFace*): two saved faces, 0 with a photo, 2 without */
static const char *face_names[10]={"Red Face",NULL,"Blue Face"};
static int face_chr[10]={5,0,9},face_outfit[10]={0,0,3},face_head[10]={0,0,2},face_hands[10]={0,0,4};
static int face_packs;   /* gevrPhotoPackFile calls */
s32 gevrFaceUsed(s32 face) { return face>=0 && face<10 && face_names[face]!=NULL; }
const char *gevrFaceName(s32 face) { return gevrFaceUsed(face) ? face_names[face] : ""; }
s32 gevrFaceLook(s32 face,s32 *chr,s32 *outfit,s32 *head) {
    if(!gevrFaceUsed(face)) return 0;
    *chr=face_chr[face];*outfit=face_outfit[face];*head=face_head[face];return 1;
}
s32 gevrFaceHands(s32 face) { return gevrFaceUsed(face) ? face_hands[face] : 0; }
s32 gevrFacePath(s32 face,char *out,s32 size) {
    if(!gevrFaceUsed(face) || face==2) { if(size>0) out[0]='\0'; return 0; }
    snprintf(out,(size_t)size,"face%d.png",(int)face);return 1;
}
s32 gevrPhotoPackFile(const char *path,u8 **data,s32 *size,u8 *halves) {
    face_packs++;
    if(strcmp(path,"face0.png")) return 0;
    *data=(u8 *)malloc(100);for(int i=0;i<100;i++) (*data)[i]=(u8)(200+i);
    *size=100;*halves=1;return 1;
}
int VrHostEqualization=1,VrHostLatencyCapMs=50;
int VrCoopFastReinforcements;
int VrMpDropWeapon=1;
int VrHordeFriendlyFire, VrHordeStage, VrHordeStartWave, VrHordeHouse;
int VrHouseWarned;   /* Your House's safety warning read (vr_settings_defaults.c) */
/* gevr_house_level.c: "Your House" needs a scan; the fixture has none */
int gevrHouseLevelAvailable(void) { return 0; }
static int house_pack_size;   /* test_core_house: the host's packed house, this many bytes */
int gevrHouseLevelPackSource(unsigned char *out, int max) {
    if (house_pack_size <= 0 || house_pack_size > max) return 0;
    for (int i = 0; i < house_pack_size; i++) out[i] = (unsigned char)(i * 3 + 1);
    return house_pack_size;
}
void gevrHouseLevelSetNet(const unsigned char *pack, int size) { (void)pack; (void)size; }
static int house_kept = -1;   /* test_core_house: the last gevrHouseLevelKeepNet */
void gevrHouseLevelKeepNet(int keep) { house_kept = keep; }
int VrMpVrOnly,VrMpHandReloadOnly,VrMpAllowSpectators=1;
int VrMpFaces=1;
unsigned long long VrMpFavStages;
unsigned VrMpFavSets;
char VrPlayerName[16]="Test";
static uint64_t clock_us=10000000;
static int voice_resets;
static struct player hit_players[GEVR_MAX_PLAYERS];
static ENetPeer hit_peers[GEVR_MAX_PLAYERS];
static int damage_count,damage_target[2048],kill_on_damage;
static uint64_t damage_time[2048];
static void fixtureDamage(uint8_t target,uint8_t attacker,uint8_t weapon,float dmg,float vx,float vz) {
    (void)attacker;(void)weapon;(void)dmg;(void)vx;(void)vz;
    damage_target[damage_count]=target;damage_time[damage_count++]=clock_us;
    if(kill_on_damage) { hit_players[target].bonddead=1;s_hit_death_us[target]=clock_us; }
}
uint32_t enet_time_get(void) { return (uint32_t)(clock_us/1000); }
static ObjectRecord test_ammo;
static PropRecord test_ammo_prop;
static int ammo_applied;
WeaponObjRecord g_WeaponSlots[MAX_WEAPON_SLOTS];
AmmoCrateRecord g_AmmoCrates[MAX_AMMO_CRATES];
ObjectRecord *setupGetPtrToCommandByIndex(s32 index) { return index==29 ? &test_ammo : NULL; }
int gevrAmmoNetworked(ObjectRecord *obj) { return obj && obj==&test_ammo; }
ObjectRecord *gevrAmmoAt(int ordinal,int *index) { if(ordinal) return NULL;*index=29;return &test_ammo; }
void gevrAmmoApplyTransform(ObjectRecord *obj,const coord3d *p,const coord3d *runtime,const Mtxf *m,int regen,int enabled,int moving,const coord3d *speed,const Mtxf *rotation) {
    (void)enabled;(void)moving;(void)speed;(void)rotation;ammo_applied++;
    obj->prop->pos=*p;obj->runtime_pos=*runtime;obj->mtx=*m;obj->prop->timetoregen=regen;
}
void sysLogPrintf(s32 level,const char *fmt,...) { (void)level;(void)fmt; }
u64 sysGetMicroseconds(void) { return clock_us; }
static u64 fixture_rom_hash = 0x1122334455667788ull;
u64 gevrRomContentHash(void) { return fixture_rom_hash; }
static int fixture_campaign;   /* GEVR_CAMPAIGN_GE */
int gevrRomPlayCampaign(void) { return fixture_campaign; }
static gevrModInfo fixture_mod;   /* the mod campaign this machine plays (gevr_modpack.c gevrModPlay) */
static int fixture_mod_on;
static gevrModInfo *fixture_pack;
const gevrModInfo *gevrModPlay(void) { return fixture_mod_on ? &fixture_mod : fixture_pack; }
void vrSettingsSave(void) {}
void netVoiceForgetSlot(uint8_t slot) { (void)slot;voice_resets++; }
void netCoopHostLost(int oldhost,int elected) { (void)oldhost;(void)elected; }
static int sent_peer_count;
static void (*sent_tap)(ENetPeer *peer,const unsigned char *data,size_t size);   /* a test's: each packet a peer is sent */
ENetPacket *enet_packet_create(const void *data,size_t size,uint32_t flags) { (void)flags;if(size<=sizeof(sent_data)) { memcpy(sent_data,data,size);sent_size=size; }return NULL; }
static ENetPeer *sent_peer;   /* the last peer sent to, and how many sends */
static int send_count;
int enet_peer_send(ENetPeer *peer,uint8_t channel,ENetPacket *packet) { (void)channel;(void)packet;sent_peer=peer;send_count++;sent_peer_count++;if(sent_tap)sent_tap(peer,sent_data,sent_size);return 0; }
/* mods' messages and peer_ready (gevr_modapi.c), as net_core.c hands them over */
static char mod_got[4096];
static void modNote(const char *line) { size_t n=strlen(mod_got);snprintf(mod_got+n,sizeof(mod_got)-n,"%s",line); }
void gevrModNetReceive(const char *mod,int from,const char *channel,const void *data,int len) {
    char line[160];snprintf(line,sizeof(line),"recv %s %d %s %d %02x;",mod,from,channel,len,len>3?((const u8*)data)[3]:0);modNote(line);
}
void gevrModNetStopped(const char *mod,int from) { char line[96];snprintf(line,sizeof(line),"off %s %d;",mod,from);modNote(line); }
void gevrModNetPickup(const char *mod,int from,int kind,const void *data,int len) {
    char line[96];(void)data;snprintf(line,sizeof(line),"pickup %s %d %d %d;",mod,from,kind,len);modNote(line);
}
void gevrModApiPeerReady(int slot) { char line[32];snprintf(line,sizeof(line),"ready %d;",slot);modNote(line); }
void gevrModNetAttach(const char *mod,int from,const void *data,int len) {
    char line[96];snprintf(line,sizeof(line),"attach %s %d %d %02x;",mod,from,len,len>0?((const u8*)data)[len-1]:0);modNote(line);
}
static const char *fixture_peer_ip;   /* NULL: "127.0.0.1" */
int enet_address_get_ip(const ENetAddress *address,char *buffer,size_t size) { (void)address;snprintf(buffer,size,"%s",fixture_peer_ip ? fixture_peer_ip : "127.0.0.1");return 0; }
static ENetPeer *disconnected_peer;
static uint32_t disconnect_reason;
static int launcher_stops,launcher_restarts;
void enet_peer_disconnect(ENetPeer *peer,uint32_t reason) { disconnected_peer=peer;disconnect_reason=reason; }
void netCoopSlotLeft(int slot) { (void)slot; }
/* net_coop.c: went to watch while down this wave */
static int fixture_left_down[4];
int netCoopLeftDown(int slot) { return slot >= 0 && slot < 4 && fixture_left_down[slot]; }
static int fixture_downed[4];
int gevrCoopDowned(int player) { return player >= 0 && player < 4 && fixture_downed[player]; }
void netIceForgetPeer(const char *ip) { (void)ip; }
void enet_peer_reset(ENetPeer *peer) { (void)peer; }
void enet_peer_timeout(ENetPeer *peer, uint32_t limit, uint32_t minimum, uint32_t maximum) {
    peer->timeoutLimit=limit; peer->timeoutMinimum=minimum; peer->timeoutMaximum=maximum;
}
void enet_peer_disconnect_now(ENetPeer *peer, uint32_t data) { (void)peer; (void)data; }
void enet_host_destroy(ENetHost *host) { (void)host; }
void netCoopMenuReset(void) {}
static HordeState fixture_horde;
static int coop_joins, horde_snapshots;
const HordeState *gevrHordeState(void) { return &fixture_horde; }
void netCoopPlayerJoined(int slot, int returning) { (void)slot; (void)returning; coop_joins++; }
void netHordeSend(int slot) { (void)slot; horde_snapshots++; }
/* gevr_horde.c's setup break, as the director answers (horde_rules.h) */
static unsigned horde_started_ticks, horde_set_wave;
int gevrHordeStartRun(unsigned ticks) { if(!hordeStartRun(&fixture_horde,ticks)) return 0; horde_started_ticks=ticks; return 1; }
int gevrHordeSetStartWave(unsigned wave) { if(!hordeSetStartWave(&fixture_horde,wave)) return 0; horde_set_wave=wave; return 1; }
void randomSetSeed(u32 seed) { (void)seed; }
void netSpectatorReset(void) {}
void netPlayersTickedReset(void) {}
void netVoiceReset(void) { voice_resets++; }
void gevrLobbySessionStopped(void) { launcher_stops++; }
void gevrRestartToTitle(void) { launcher_restarts++; }
void gevrLeaveMatch(void) { gevrLobbySessionStopped(); gevrRestartToTitle(); }
static int hud_messages;
void hudmsgTopShow(char *mess) { (void)mess; hud_messages++; }
/* #393: what the screens are told when a player drops (net_coop.c netShowLocalNotice) */
static int stage_ticked, notices;
static char notice_text[4][64];
int netStagePlayersTicked(void) { return stage_ticked; }
void netShowLocalNotice(const char *text) { if(notices<4) snprintf(notice_text[notices],sizeof(notice_text[0]),"%s",text); notices++; }
static void fixture(int scenario) {
    memset(&s_round,0,sizeof(s_round)); memset(g_playerPlayerData,0,sizeof(g_playerPlayerData));
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=s_host_slot=0;s_local_count=1;s_local_desired_count=1;
    s_local_slots[0]=0;for(int k=1;k<GEVR_MAX_LOCAL_PLAYERS;k++)s_local_slots[k]=-1;
    s_local_guest_notice[0]='\0';netResetLobbyState();
    s_lobby_state.config.scenario=scenario; s_lobby_state.config.stage=34;
    s_lobby_state.config.voice_mode=NET_VOICE_PROXIMITY; s_phase=NET_PHASE_WAITING;
    s_server_peer=NULL;s_host=NULL;s_match_ended=false;s_next_round_at_us=0;s_countdown_end_us=0;voice_resets=0;
    s_dedicated=false;
    s_round_reset_loading=false;s_waiting_for_match_snapshot=false;
    s_round_reset_pending=s_start_after_load=s_stage_ready_sent=false;s_results_deadline_us=0;
    clock_us=10000000;
    netClearVotes(-1); /* match the real session start: no ballots cast yet */
    memset(g_playerPointers,0,sizeof(g_playerPointers));memset(s_client_peers,0,sizeof(s_client_peers));
    for(int i=0;i<4;i++) {s_lobby_state.slots[i].connected=1;s_lobby_state.slots[i].ready=1;s_lobby_state.slots[i].loaded=1;}
}
/* A peer still loading the round keeps a long ENet timeout, a loaded one six
 * seconds: a browser spectator joining a match in progress was timed out by the
 * PC host during its blocking stage load, and timed the host out after it
 * (2026-12-01). Both ends: the host's peer for the joiner, the joiner's for the host. */
/* #393: a player who drops out of a match is named on the screens still in it,
 * and a client that lost the host is told who carries the match on */
static void noticeFixture(void) {
    fixture(0); s_state=NET_STATE_INGAME; s_phase=NET_PHASE_IN_PROGRESS; s_round.config.mode=NET_MODE_COOP;
    for(int i=0;i<3;i++){ s_lobby_state.slots[i].connected=1; s_lobby_state.slots[i].owner_slot=(uint8_t)i; }
    snprintf(s_lobby_state.slots[0].name,sizeof(s_lobby_state.slots[0].name),"Boris");
    snprintf(s_lobby_state.slots[1].name,sizeof(s_lobby_state.slots[1].name),"Natalya");
    snprintf(s_lobby_state.slots[2].name,sizeof(s_lobby_state.slots[2].name),"Jack");
    notices=0; memset(notice_text,0,sizeof(notice_text)); stage_ticked=1; s_host=NULL;
}
EXPORT int test_core_left_notice(void) {
    /* the host frees a client's slot: its name, once */
    noticeFixture(); s_local_slot=s_host_slot=0;
    netHostDropSlot(1,NULL);
    CHECK(notices==1 && strcmp(notice_text[0],"Natalya DISCONNECTED")==0);
    /* nothing while the level is still loading, nor for a bot */
    noticeFixture(); s_local_slot=s_host_slot=0; stage_ticked=0;
    netHostDropSlot(1,NULL); CHECK(notices==0);
    noticeFixture(); s_local_slot=s_host_slot=0; s_lobby_state.slots[2].is_bot=1;
    netHostDropSlot(2,NULL); CHECK(notices==0);
    /* a client loses the host and is elected: told the host went and that it hosts now */
    noticeFixture(); s_local_slot=1; s_local_slots[0]=1; s_host_slot=0;
    { ENetPeer host={0}; s_server_peer=&host; netHostLost(&host); }
    CHECK(notices==2 && strcmp(notice_text[0],"Boris (HOST) DISCONNECTED")==0 && strcmp(notice_text[1],"YOU ARE THE HOST NOW")==0);
    /* another client is elected: named as the new host */
    noticeFixture(); s_local_slot=2; s_local_slots[0]=2; s_host_slot=0;
    { ENetPeer host={0}; s_server_peer=&host; netHostLost(&host); }
    CHECK(notices==2 && strcmp(notice_text[1],"Natalya IS THE HOST NOW")==0);
    s_server_peer=NULL; stage_ticked=0; s_host=NULL;
    return 0;
}

EXPORT int test_core_loading_timeouts(void) {
    fixture(NET_SCENARIO_4V4);
    ENetPeer player={0},joiner={0},host={0};
    clock_us=100000000ull;s_stall_grace_until_us=0;s_last_poll_us=0;
    memset(s_slot_loaded_us,0,sizeof(s_slot_loaded_us));
    s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    s_client_peers[1]=&player;s_client_peers[2]=&joiner;
    s_lobby_state.slots[2].loaded=0;   /* joined the match in progress: loading */
    netApplyLoadingTimeouts();
    CHECK(joiner.timeoutMinimum==NET_LOADING_TIMEOUT_MS && joiner.timeoutMaximum==NET_LOADING_TIMEOUT_MS);
    CHECK(player.timeoutMinimum==3000 && player.timeoutMaximum==6000);
    /* its stage-ready came in: the long timeout a while yet (what was sent across its
     * load is still unacknowledged), then six seconds */
    s_lobby_state.slots[2].loaded=1;s_slot_loaded_us[2]=clock_us;
    netApplyLoadingTimeouts();
    CHECK(joiner.timeoutMaximum==NET_LOADING_TIMEOUT_MS);
    clock_us+=NET_LOAD_GRACE_US+1;
    netApplyLoadingTimeouts();
    CHECK(joiner.timeoutMinimum==3000 && joiner.timeoutMaximum==6000);
    /* this game's own thread stalled (a hitch, a load): every peer gets the grace */
    s_last_poll_us=clock_us;clock_us+=2000000;netNoteStall();
    netApplyLoadingTimeouts();
    CHECK(joiner.timeoutMaximum==NET_LOADING_TIMEOUT_MS && player.timeoutMaximum==NET_LOADING_TIMEOUT_MS);
    clock_us+=NET_LOAD_GRACE_US+1;s_last_poll_us=clock_us;
    netApplyLoadingTimeouts();
    CHECK(player.timeoutMaximum==6000);
    /* the joiner's own side: its host, while it loads and a while after, then six seconds */
    memset(s_client_peers,0,sizeof(s_client_peers));
    s_local_slot=2;s_host_slot=0;s_server_peer=&host;
    CHECK(!netIsHost());
    s_lobby_state.slots[2].loaded=0;
    netApplyLoadingTimeouts();
    CHECK(host.timeoutMaximum==NET_LOADING_TIMEOUT_MS);
    s_lobby_state.slots[2].loaded=1;s_slot_loaded_us[2]=clock_us;
    netApplyLoadingTimeouts();
    CHECK(host.timeoutMaximum==NET_LOADING_TIMEOUT_MS);
    clock_us+=NET_LOAD_GRACE_US+1;
    netApplyLoadingTimeouts();
    CHECK(host.timeoutMinimum==3000 && host.timeoutMaximum==6000);
    s_server_peer=NULL;s_local_slot=s_host_slot=0;
    return 0;
}
EXPORT int test_core_horde_lobby(void) {
    fixture(NET_SCENARIO_4V4);
    for(int i=1;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    NetMatchConfig c=s_lobby_state.config;
    c.mode=NET_MODE_HORDE;c.stage=NET_HORDE_STAGE;c.difficulty=0;c.max_players=4;c.horde_start_wave=1;
    c.bot_mode=NET_BOT_OFF;c.fun_flags=0;c.friendly_fire=0;
    netLobbySetConfig(&c);
    CHECK(s_lobby_state.config.mode==NET_MODE_HORDE && netGetMaxPlayers()==4);
    CHECK(netTeamRosterReady() && netLobbyCanLaunch()); /* a solo Horde can launch */
    netLatchRoundSettings();
    CHECK(s_round.config.scenario==SCENARIO_NORMAL && !s_round.config.loadouts && !s_round.config.game_length);
    CHECK(!netDamageAllowed(0,1));
    s_state=NET_STATE_INGAME;s_round_reset_loading=true;s_phase=NET_PHASE_WARMUP;
    netReadyProgress();
    CHECK(!s_round_reset_loading && s_phase==NET_PHASE_IN_PROGRESS);
    CHECK(!netHostCanStartRound()); /* no deathmatch warmup/reset action */
    int stage=VrMpStage,max=VrMpMaxPlayers,bots=VrMpBotMode;
    VrMpStage=34;VrMpMaxPlayers=8;VrMpBotMode=NET_BOT_FILL;
    gevrNetConfigSet(CFG_FRIENDLY_FIRE,1);
    CHECK(netDamageAllowed(0,1) && VrHordeFriendlyFire==1);
    CHECK(VrMpStage==34 && VrMpMaxPlayers==8 && VrMpBotMode==NET_BOT_FILL);
    VrMpStage=stage;VrMpMaxPlayers=max;VrMpBotMode=bots;
    return 0;
}
/* Horde's setup break (owner, 2026-11-24): the first wave waits for the host's
 * START WAVE; nobody is hurt; the host's map and first wave from the game */
EXPORT int test_core_horde_setup(void) {
    fixture(SCENARIO_NORMAL);
    for(int i=2;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    s_lobby_state.config.mode=NET_MODE_HORDE;s_lobby_state.config.stage=NET_HORDE_STAGE;
    s_lobby_state.config.horde_start_wave=1;s_lobby_state.config.max_players=4;s_lobby_state.config.bot_mode=NET_BOT_OFF;
    CHECK(netLobbyHostLaunchMatch());
    fixture_horde=(HordeState){0};
    hordeInit(&fixture_horde,123);hordeHoldSetup(&fixture_horde);
    s_lobby_state.slots[1].loaded=1;netStageLoaded();
    CHECK(netHordeRunning());
    CHECK(netHordeSetupBreak() && netHordeHostCanStart());
    /* nothing hurts anyone, friendly fire or the world, until the run starts */
    gevrNetConfigSet(CFG_FRIENDLY_FIRE,1);
    CHECK(!netDamageAllowed(0,1) && !netDamageAllowed(-1,1) && !netDamageAllowed(1,1));
    /* the wave: range-checked, saved, applied at once while nothing has started */
    int wave=VrHordeStartWave,stage=VrHordeStage;
    horde_set_wave=0;
    gevrNetConfigSet(CFG_HORDE_START_WAVE,0);gevrNetConfigSet(CFG_HORDE_START_WAVE,NET_HORDE_MAX_START_WAVE+1);
    CHECK(s_lobby_state.config.horde_start_wave==1 && !horde_set_wave);
    gevrNetConfigSet(CFG_HORDE_START_WAVE,7);
    CHECK(s_lobby_state.config.horde_start_wave==7 && VrHordeStartWave==7 && gevrNetConfigGet(CFG_HORDE_START_WAVE)==7);
    CHECK(s_round.config.horde_start_wave==7 && horde_set_wave==7 && fixture_horde.completed==6);
    CHECK(fixture_horde.credits[1]==hordeStartCredits(7) && netHordeStartWave()==7);
    /* the map: Horde's own list only, pending until START restarts the run on it */
    gevrNetConfigSet(CFG_HORDE_STAGE,netHordeStageCount());
    CHECK(s_lobby_state.config.stage==NET_HORDE_STAGE && !netHordeRestartPending());
    gevrNetConfigSet(CFG_HORDE_STAGE,3);
    CHECK(s_lobby_state.config.stage==netStage(3)->level_id && VrHordeStage==netStage(3)->level_id);
    CHECK(gevrNetConfigGet(CFG_HORDE_STAGE)==netStage(3)->level_id && netHordeRestartPending());
    CHECK(s_round.config.stage==NET_HORDE_STAGE);
    uint32_t epoch=s_round.world_epoch;horde_started_ticks=0;
    netHordeHostStart();   /* RESTART RUN: latched as a retry is, into a new setup break */
    CHECK(s_round_reset_loading && s_round.world_epoch==epoch+1 && s_round.config.stage==netStage(3)->level_id);
    CHECK(s_round.config.horde_start_wave==7 && !horde_started_ticks && !netHordeHostCanStart());
    netReadyProgress();CHECK(s_round_reset_loading);   /* the players load the new map */
    for(int i=0;i<2;i++)s_lobby_state.slots[i].loaded=1;
    hordeInitAt(&fixture_horde,9,netHordeStartWave());hordeHoldSetup(&fixture_horde);netReadyProgress();
    CHECK(!s_round_reset_loading && netHordeSetupBreak() && !netHordeRestartPending() && fixture_horde.completed==6);
    /* START WAVE with nothing pending: the wave in a few seconds; a client cannot */
    s_local_slot=1;netHordeHostStart();CHECK(!horde_started_ticks && netHordeSetupBreak());
    s_local_slot=0;netHordeHostStart();
    CHECK(horde_started_ticks==HORDE_START_TICKS && !netHordeSetupBreak() && !netHordeHostCanStart());
    CHECK(netDamageAllowed(1,0) && netDamageAllowed(-1,0));   /* friendly fire on, the run under way */
    /* after the start the wave is the next run's, and Deathmatch refuses both */
    horde_set_wave=0;gevrNetConfigSet(CFG_HORDE_START_WAVE,9);
    CHECK(s_lobby_state.config.horde_start_wave==9 && s_round.config.horde_start_wave==7 && !horde_set_wave);
    s_lobby_state.config.mode=NET_MODE_DEATHMATCH;
    gevrNetConfigSet(CFG_HORDE_START_WAVE,3);gevrNetConfigSet(CFG_HORDE_STAGE,1);
    CHECK(s_lobby_state.config.horde_start_wave==9 && gevrNetConfigGet(CFG_HORDE_STAGE)==0);
    /* a dedicated server has no START WAVE of its own (net_horde.c releases it) */
    s_lobby_state.config.mode=NET_MODE_HORDE;hordeInit(&fixture_horde,5);hordeHoldSetup(&fixture_horde);
    CHECK(netHordeHostCanStart());s_dedicated=true;CHECK(!netHordeHostCanStart());s_dedicated=false;
    /* nobody to fight it: every seat watching, no START WAVE (owner, 2026-12-09: a wave nobody
     * fights runs on with no end); one of them playing again, it can */
    s_lobby_state.slots[0].spectator=1;s_lobby_state.slots[1].spectator=1;CHECK(!netHordeHostCanStart());
    s_lobby_state.slots[1].spectator=0;CHECK(netHordeHostCanStart());s_lobby_state.slots[0].spectator=0;
    /* late joiners play at once in the setup break, as in any break */
    CHECK(!netJoinStartsSpectating());
    VrHordeStartWave=wave;VrHordeStage=stage;fixture_horde=(HordeState){0};
    return 0;
}
static void fixtureStageReady(ENetPeer *peer, size_t size) {
    u8 raw[16]; struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);
    netbufWriteF32(&buf,100); netbufWriteF32(&buf,200);
    netbufWriteF32(&buf,300); netbufWriteF32(&buf,90);
    netbufStartReadData(&buf,raw,sizeof(raw));
    netReceiveStageReady(peer,&buf,size); /* packet header already consumed */
}
EXPORT int test_core_horde_admission(void) {
    for (int host_first=0;host_first<2;host_first++) {
        fixture(SCENARIO_NORMAL);
        for (int i=2;i<GEVR_MAX_PLAYERS;i++) s_lobby_state.slots[i].connected=0;
        s_lobby_state.config.mode=NET_MODE_HORDE;
        s_lobby_state.config.stage=NET_HORDE_STAGE;
        s_lobby_state.config.horde_start_wave=1;
        memset(s_slot_grace_us,0,sizeof(s_slot_grace_us));
        ENetPeer peer={0}; peer.data=(void *)(intptr_t)2; s_client_peers[1]=&peer;
        fixture_horde.phase=HORDE_DEFEAT; /* a previous run, before host map load */
        coop_joins=horde_snapshots=0;
        CHECK(netLobbyHostLaunchMatch());
        CHECK(s_phase==NET_PHASE_IN_PROGRESS && !netHordeRunning());
        CHECK(!netJoinStartsSpectating());
        if (host_first) { hordeInit(&fixture_horde,123); netStageLoaded(); }
        fixtureStageReady(&peer,23);
        CHECK(!s_lobby_state.slots[1].loaded && !netHordeRunning());
        fixtureStageReady(&peer,24);
        CHECK(s_lobby_state.slots[1].loaded && !netSlotIsSpectator(1));
        CHECK(coop_joins==1 && horde_snapshots==1);
        if (!host_first) {
            CHECK(!netHordeRunning());
            hordeInit(&fixture_horde,123); netStageLoaded();
        }
        CHECK(netHordeRunning() && netMpPlayerCount(1)==2 && netSlotOccupied(1));
        for (unsigned ticks=0;ticks<HORDE_BREAK_TICKS;ticks+=15)
            hordeAdvance(&fixture_horde,15,netMpPlayerCount(1));
        CHECK(fixture_horde.phase==HORDE_WAVE && fixture_horde.remaining==hordeQuota(1,2));
        fixtureStageReady(&peer,24); /* duplicate ack during combat cannot demote */
        CHECK(!netSlotIsSpectator(1) && coop_joins==1);

        /* A true combat arrival waits without freezing the wave. */
        CHECK(netJoinStartsSpectating());
        s_lobby_state.slots[1].spectator=netJoinStartsSpectating();
        s_lobby_state.slots[1].loaded=0;
        CHECK(netHordeRunning());
        fixtureStageReady(&peer,24);
        CHECK(netSlotIsSpectator(1) && netMpPlayerCount(1)==1);
        fixture_horde.phase=HORDE_INTERMISSION;
        netHordeAdmitPlayers();
        CHECK(!netSlotIsSpectator(1) && netMpPlayerCount(1)==2);

        /* Finishing the load after the break starts admits immediately. */
        s_lobby_state.slots[1].spectator=1; s_lobby_state.slots[1].loaded=0;
        fixtureStageReady(&peer,24);
        CHECK(!netSlotIsSpectator(1));
        CHECK(!netJoinStartsSpectating());
        fixture_horde.phase=HORDE_DEFEAT;
        CHECK(netJoinStartsSpectating());
        /* Migration return keeps the slot's active status. */
        s_lobby_state.slots[1].loaded=0; s_slot_grace_us[1]=clock_us;
        fixtureStageReady(&peer,24);
        CHECK(!netSlotIsSpectator(1) && !s_slot_grace_us[1]);

        s_round.config.mode=NET_MODE_DEATHMATCH;
        s_lobby_state.slots[1].loaded=0;
        fixtureStageReady(&peer,24);
        CHECK(netSlotIsSpectator(1));
        s_round.config.mode=NET_MODE_COOP;
        CHECK(!netJoinStartsSpectating());
        s_lobby_state.slots[1].spectator=0; s_lobby_state.slots[1].loaded=0;
        fixtureStageReady(&peer,24);
        CHECK(!netSlotIsSpectator(1));
    }
    return 0;
}
EXPORT int test_core_teams(void) {
    fixture(5);
    if(netTeamRosterReady()) return 1;
    if(!netSetSlotTeam(0,0) || s_lobby_state.slots[0].ready) return 2;
    if(!netSetSlotTeam(1,0) || netSetSlotTeam(2,0)) return 3;
    if(!netSetSlotTeam(2,1) || !netSetSlotTeam(3,1) || !netTeamRosterReady()) return 4;
    if(netSetSlotTeam(1,255)) return 5;
    netLobbySetReady(true);if(!s_lobby_state.slots[0].ready) return 11;
    /* no side asked for: the game places them at once, and the change takes READY back */
    netSetSlotTeam(0,NET_TEAM_NONE);
    if(s_lobby_state.slots[0].team!=NET_TEAM_RED || s_lobby_state.slots[0].ready) return 12;
    netLobbySetReady(true);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    for(int i=0;i<4;i++) s_lobby_state.slots[i].ready=1;
    if(!netVoiceSameGroup(0,1) || !netVoiceSameGroup(0,2) ||
       netVoiceModeForPair(0,1)!=NET_VOICE_COUCH || netVoiceModeForPair(0,2)!=NET_VOICE_PROXIMITY) return 6;
    if(!netSetSlotTeam(1,NET_TEAM_NONE) || s_round.team[1] != 0 || s_lobby_state.slots[1].ready || !s_lobby_state.slots[1].loaded) return 7;
    /* placed again at once (red has the room): the roster stays whole */
    if(!netVoiceSameGroup(0,1) || !netTeamRosterReady() || s_lobby_state.slots[1].team!=NET_TEAM_RED || netVoiceModeForPair(0,1)!=NET_VOICE_COUCH) return 8;
    s_lobby_state.slots[0].eliminated=1;s_lobby_state.slots[2].spectator=1;
    if(!netVoiceSameGroup(0,2) || netVoiceSameGroup(0,1)) return 9;
    voice_resets=0;netHostRoundEnded();if(!netVoiceSameGroup(0,1) || voice_resets!=GEVR_MAX_PLAYERS) return 10;
    return 0;
}
/* Even sides (owner 2026-12-04, net_rules.h): the game places a human with no side, a
 * pick that leaves the sides uneven is refused, and a side two places short gets a human */
EXPORT int test_core_team_balance(void) {
    /* the rule alone: a side's room is its size less its humans */
    CHECK(netTeamBalancedSide(NET_SCENARIO_4V4,8,0,0)==NET_TEAM_RED && netTeamBalancedSide(NET_SCENARIO_4V4,8,1,0)==NET_TEAM_BLUE);
    CHECK(netTeamBalancedSide(NET_SCENARIO_4V4,8,2,1)==NET_TEAM_BLUE && netTeamBalancedSide(NET_SCENARIO_4V4,8,4,4)==NET_TEAM_NONE);
    CHECK(netTeamBalancedSide(6,8,0,0)==NET_TEAM_RED && netTeamBalancedSide(6,8,2,0)==NET_TEAM_BLUE);   /* 3v1: even at its own sizes */
    CHECK(netTeamBalancedSide(6,8,3,1)==NET_TEAM_NONE && netTeamBalancedSide(NET_SCENARIO_CTF,5,1,1)==NET_TEAM_RED);
    CHECK(netTeamPickAllowed(NET_SCENARIO_4V4,8,NET_TEAM_RED,1,0,0)==NET_SIDE_UNEVEN);
    CHECK(netTeamPickAllowed(NET_SCENARIO_4V4,8,NET_TEAM_RED,1,1,0)==NET_SIDE_OK);
    CHECK(netTeamPickAllowed(NET_SCENARIO_4V4,8,NET_TEAM_RED,4,0,0)==NET_SIDE_FULL);
    CHECK(netTeamPickAllowed(NET_SCENARIO_4V4,8,NET_TEAM_RED,1,0,1)==NET_SIDE_OK);   /* one not yet placed evens it */
    CHECK(netTeamPickAllowed(6,8,NET_TEAM_RED,1,0,0)==NET_SIDE_OK && netTeamPickAllowed(6,8,NET_TEAM_BLUE,0,1,0)==NET_SIDE_UNEVEN);
    CHECK(netTeamPickAllowed(6,8,NET_TEAM_BLUE,0,2,0)==NET_SIDE_OK);

    /* the host: four humans in a 4v4 placed in turn, two a side; even, nothing more to do */
    fixture(NET_SCENARIO_4V4);
    CHECK(netBalanceSides());
    CHECK(s_lobby_state.slots[0].team==NET_TEAM_RED && s_lobby_state.slots[1].team==NET_TEAM_BLUE);
    CHECK(s_lobby_state.slots[2].team==NET_TEAM_RED && s_lobby_state.slots[3].team==NET_TEAM_BLUE);
    CHECK(!netBalanceSides());
    /* a pick that leaves three against one is refused, as the menus show it */
    CHECK(netSlotSideChoice(1,NET_TEAM_RED)==NET_SIDE_UNEVEN && !netSetSlotTeam(1,NET_TEAM_RED) && s_lobby_state.slots[1].team==NET_TEAM_BLUE);
    /* a fifth human is placed; crossing over keeps the sides even, so it stands */
    s_lobby_state.slots[4].connected=1;CHECK(netBalanceSides() && s_lobby_state.slots[4].team==NET_TEAM_RED);
    CHECK(netSlotSideChoice(4,NET_TEAM_BLUE)==NET_SIDE_OK && netSetSlotTeam(4,NET_TEAM_BLUE));
    /* no side asked for: the game places them */
    CHECK(netSetSlotTeam(4,NET_TEAM_NONE) && s_lobby_state.slots[4].team==NET_TEAM_RED);
    /* the blue side leaves: red's latest human goes over, not the host */
    s_lobby_state.slots[1].connected=s_lobby_state.slots[3].connected=0;
    CHECK(netBalanceSides() && s_lobby_state.slots[4].team==NET_TEAM_BLUE);
    CHECK(s_lobby_state.slots[0].team==NET_TEAM_RED && s_lobby_state.slots[2].team==NET_TEAM_RED && !netBalanceSides());
    s_lobby_state.slots[4].connected=0;
    CHECK(netBalanceSides() && s_lobby_state.slots[2].team==NET_TEAM_BLUE && s_lobby_state.slots[0].team==NET_TEAM_RED);
    /* a joiner taking a bot's place: the bot's side while that is even, else the other */
    s_lobby_state.slots[3].connected=1;s_lobby_state.slots[3].team=NET_TEAM_RED;   /* red 2, blue 1 */
    CHECK(netJoinerSide(NET_TEAM_RED)==NET_TEAM_BLUE && netJoinerSide(NET_TEAM_BLUE)==NET_TEAM_BLUE);
    CHECK(netJoinerSide(NET_TEAM_NONE)==NET_TEAM_BLUE);
    /* no teams: nobody placed */
    fixture(0);
    CHECK(!netBalanceSides() && s_lobby_state.slots[1].team==NET_TEAM_NONE);
    return 0;
}
/*
 * Per-player health (protocol 29): a player's own pick counts only under the
 * host's Handicaps rule, the host's always; the round latches it, the wire
 * carries it, a pending change reloads the warmup, and the owner's copy of a
 * player takes damage scaled by their own row of front.c's table.
 */
EXPORT int test_core_handicaps(void) {
    fixture(SCENARIO_NORMAL);
    s_lobby_state.config.health=5;s_lobby_state.config.handicaps=0;
    CHECK(netSlotHandicapIndex(1)==5 && s_lobby_state.slots[1].handicap==NET_HANDICAP_MATCH);
    /* the rule off: a player's own is refused, the host's counts and is marked */
    CHECK(!netSetSlotHandicap(1,netHandicapOf(10),false) && netSlotHandicapIndex(1)==5);
    netHostSetSlotHandicap(1,netHandicapOf(0));
    CHECK(s_lobby_state.slots[1].handicap==(NET_HANDICAP_HOST|netHandicapOf(0)) && netSlotHandicapIndex(1)==0);
    CHECK(!netSetSlotHandicap(2,netHandicapOf(11),true) && !netSetSlotHandicap(2,0x7F,true));
    /* the rule on: anyone their own, but not one the host set */
    gevrNetConfigSet(CFG_HANDICAPS,1);
    CHECK(s_lobby_state.config.handicaps==1 && VrMpHandicaps==1);
    CHECK(netSetSlotHandicap(2,netHandicapOf(10),false) && netSlotHandicapIndex(2)==10);
    CHECK(!netSetSlotHandicap(1,netHandicapOf(9),false) && netSlotHandicapIndex(1)==0);
    CHECK(netSetSlotHandicap(3,NET_HANDICAP_MATCH,false) && netSlotHandicapIndex(3)==5);
    /* the host's match health moves those on the match's, not the picks */
    gevrNetConfigSet(CFG_HEALTH,7);
    CHECK(netSlotHandicapIndex(3)==7 && netSlotHandicapIndex(2)==10 && netSlotHandicapIndex(1)==0);
    /* the rule off again: the own pick waits, the host's stays */
    gevrNetConfigSet(CFG_HANDICAPS,0);
    CHECK(netSlotHandicapIndex(2)==7 && netSlotHandicapIndex(1)==0 && s_lobby_state.slots[2].handicap==netHandicapOf(10));
    gevrNetConfigSet(CFG_HANDICAPS,1);gevrNetConfigSet(CFG_HEALTH,5);
    /* the screen's step: back onto the match's health is the match's again */
    CHECK(netHandicapStep(NET_HANDICAP_MATCH,1,5,11,1)==netHandicapOf(6));
    CHECK(netHandicapStep(netHandicapOf(6),1,5,11,-1)==NET_HANDICAP_MATCH);
    CHECK(netHandicapStep(netHandicapOf(10),1,5,11,1)==netHandicapOf(10) && netHandicapStep(netHandicapOf(0),1,5,11,-1)==netHandicapOf(0));
    /* the round latches them and carries them */
    netLatchRoundSettings();
    CHECK(s_round.handicap[0]==5 && s_round.handicap[1]==0 && s_round.handicap[2]==10 && s_round.handicap[3]==5 && s_round.handicap[5]==5);
    u8 raw[192];struct netbuf b={.data=raw,.size=sizeof(raw)};NetRoundSettings r;
    netbufStartWrite(&b);netWriteRoundSettings(&b);netbufStartReadData(&b,raw,b.wp);
    CHECK(netReadRoundSettings(&b,&r) && !netbufReadLeft(&b) && r.handicap[1]==0 && r.handicap[2]==10 && r.config.handicaps==1);
    s_round.handicap[4]=11;netbufStartWrite(&b);netWriteRoundSettings(&b);netbufStartReadData(&b,raw,b.wp);
    CHECK(!netReadRoundSettings(&b,&r));   /* past the table */
    s_round.handicap[4]=5;
    /* a pending change is a change to load into the warmup */
    s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    CHECK(!netWarmupSettingsChanged());
    netHostSetSlotHandicap(3,netHandicapOf(2));
    CHECK(netWarmupSettingsChanged() && s_round.handicap[3]==5);
    /* the damage each takes: the owner's copy multiplies by its own row (bondview2.c) */
    for(int p=0;p<MAX_PLAYER_COUNT;p++){player_handicap[p]=5;g_playerPlayerData[p].handicap=1.0f;}
    netLatchRoundSettings();netSyncRoundHandicaps();
    CHECK(player_handicap[1]==0 && player_handicap[2]==10 && player_handicap[3]==2 && player_handicap[0]==5);
    CHECK(g_playerPlayerData[1].handicap==s_mp_damage[0] && g_playerPlayerData[2].handicap==s_mp_damage[10]);
    CHECK(g_playerPlayerData[1].handicap*1.0f>9.0f && g_playerPlayerData[2].handicap*1.0f<0.2f && g_playerPlayerData[0].handicap==1.0f);
    /* License to Kill keeps its one-shot damage */
    s_round.config.scenario=SCENARIO_LTK;player_handicap[2]=5;g_playerPlayerData[2].handicap=200.0f;netSyncRoundHandicaps();
    CHECK(g_playerPlayerData[2].handicap==200.0f);
    s_round.config.scenario=SCENARIO_NORMAL;player_handicap[2]=10;g_playerPlayerData[2].handicap=s_mp_damage[10];
    /* a joiner in a seat a player with their own health left plays at theirs, at once */
    s_lobby_state.slots[2].handicap=NET_HANDICAP_MATCH;netSlotHandicapJoined(2);
    CHECK(s_round.handicap[2]==5 && player_handicap[2]==5 && g_playerPlayerData[2].handicap==s_mp_damage[5]);
    /* this machine: the host's own seat may change its own; a guest at the host's screen
     * is a player like any other, its own only under the rule; nobody else's here */
    s_local_slots[1]=2;s_local_count=2;   /* slot 3 the host set: not the player's own to change */
    CHECK(netSlotHandicapEditable(0) && netSlotHandicapEditable(2) && !netSlotHandicapEditable(1) && !netSlotHandicapEditable(3));
    gevrNetConfigSet(CFG_HANDICAPS,0);
    CHECK(netSlotHandicapEditable(0) && !netSlotHandicapEditable(2));
    netLobbySetHandicapSlot(2,netHandicapOf(9));CHECK(s_lobby_state.slots[2].handicap==NET_HANDICAP_MATCH);
    netLobbySetHandicapSlot(0,netHandicapOf(9));CHECK(s_lobby_state.slots[0].handicap==(NET_HANDICAP_HOST|netHandicapOf(9)));
    s_local_slots[1]=-1;s_local_count=1;
    /* PvE: the difficulty and the waves decide; nobody's own */
    fixture(SCENARIO_NORMAL);s_lobby_state.config.mode=NET_MODE_HORDE;s_lobby_state.config.handicaps=1;
    s_lobby_state.slots[1].handicap=netHandicapOf(0);
    CHECK(netSlotHandicapIndex(1)==5 && !netSetSlotHandicap(1,netHandicapOf(10),true) && !netSlotHandicapEditable(0));
    return 0;
}
/* Teammates are always heard at full gain: in Horde and co-op everyone is one,
 * so the host's Proximity choice only reaches free-for-all opponents. */
EXPORT int test_core_pve_voice_teammates(void) {
    fixture(SCENARIO_NORMAL);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(netVoiceModeForPair(0,1)==NET_VOICE_PROXIMITY);
    s_round.config.voice_mode=NET_VOICE_COUCH;CHECK(netVoiceModeForPair(0,1)==NET_VOICE_COUCH);
    const uint8_t modes[2]={NET_MODE_HORDE,NET_MODE_COOP};
    for(int m=0;m<2;m++) {
        fixture(NET_SCENARIO_4V4);   /* teams in the lobby; the PvE latch drops them, the mode decides */
        s_lobby_state.config.mode=modes[m];
        netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
        CHECK(s_round.config.voice_mode==NET_VOICE_PROXIMITY);
        for(int i=1;i<4;i++) CHECK(netVoiceSameGroup(0,i) && netVoiceModeForPair(0,i)==NET_VOICE_COUCH);
    }
    return 0;
}
/* The missions leave the host's Dual wield choice behind (#365): a headset's left
 * hand takes any gun carried, as solo's, and no flat screen pairs a second copy. */
EXPORT int test_core_pve_hands(void) {
    fixture(SCENARIO_NORMAL);s_lobby_state.config.dual_wield=NET_DUAL_DOUBLES;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(netActiveDualWield()==NET_DUAL_DOUBLES && netActiveCopiesPair());
    s_lobby_state.config.dual_wield=NET_DUAL_OFF;netLatchRoundSettings();
    CHECK(!netActiveDualWield() && !netActiveCopiesPair());
    const uint8_t modes[2]={NET_MODE_HORDE,NET_MODE_COOP};
    for(int m=0;m<2;m++) for(int dual=NET_DUAL_OFF;dual<=NET_DUAL_ANY;dual++) {
        fixture(SCENARIO_NORMAL);s_lobby_state.config.mode=modes[m];s_lobby_state.config.dual_wield=(uint8_t)dual;
        netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
        CHECK(netActiveDualWield()==NET_DUAL_ANY && !netActiveCopiesPair());
    }
    return 0;
}
EXPORT int test_core_live_voice(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    NetMatchConfig c=s_lobby_state.config;c.voice_mode=1;c.stage=31;netLobbySetConfig(&c);
    if(s_round.config.voice_mode != 1 || s_round.config.stage != 34 || s_lobby_state.config.stage != 31 || voice_resets != GEVR_MAX_PLAYERS) return 1;
    c.voice_mode=2;netLobbySetConfig(&c);if(s_lobby_state.config.voice_mode != 1) return 2;
    u8 raw[192];struct netbuf b={.data=raw,.size=sizeof(raw)};NetRoundSettings restored;
    s_round.team[1]=1;s_round.departed_score[1]=-3;
    netbufStartWrite(&b);netWriteRoundSettings(&b);netbufStartReadData(&b,raw,b.wp);
    if(!netReadRoundSettings(&b,&restored) || netbufReadLeft(&b) || restored.team[1]!=1 || restored.departed_score[1]!=-3 || restored.config.voice_mode!=1) return 3;
    unsigned length=b.rp;
    for(unsigned n=0;n<length;n++) {
        netbufStartReadData(&b,raw,n);if(netReadRoundSettings(&b,&restored)) return 4;
    }
    return 0;
}
EXPORT int test_core_friendly_fire(void) {
    fixture(5);for(int i=0;i<4;i++)s_lobby_state.slots[i].team=i/2;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    NetMatchConfig c=s_lobby_state.config;c.friendly_fire=0;netLobbySetConfig(&c);
    if(netDamageAllowed(0,1) || !netDamageAllowed(0,2) || !netDamageAllowed(0,0) || !netDamageAllowed(-1,0)) return 1;
    s_lobby_state.slots[1].team=NET_TEAM_BLUE; // Pending choice cannot change active damage rules.
    if(netDamageAllowed(0,1)) return 2;
    c.friendly_fire=2;netLobbySetConfig(&c);if(s_round.config.friendly_fire) return 3;
    c.friendly_fire=1;netLobbySetConfig(&c);if(!netDamageAllowed(0,1)) return 4;
    u8 raw[192];struct netbuf b={.data=raw,.size=sizeof(raw)};NetRoundSettings r;
    netbufStartWrite(&b);netWriteRoundSettings(&b);netbufStartReadData(&b,raw,b.wp);
    if(!netReadRoundSettings(&b,&r) || !r.config.friendly_fire || r.team[1]!=NET_TEAM_RED) return 5;
    s_local_slot=2;ENetPeer peer={0};netHostLost(&peer);
    if(!s_round.config.friendly_fire || s_round.team[1]!=NET_TEAM_RED) return 6;
    return 0;
}
EXPORT int test_core_ammo_packets(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;
    memset(&test_ammo,0,sizeof(test_ammo));memset(&test_ammo_prop,0,sizeof(test_ammo_prop));
    test_ammo.type=PROPDEF_AMMO;test_ammo.prop=&test_ammo_prop;test_ammo_prop.obj=&test_ammo;
    test_ammo_prop.pos.x=500;test_ammo_prop.timetoregen=1200;
    ENetPeer peer={0};netSendAmmoState(&peer);
    struct netbuf b;netbufStartReadData(&b,sent_data,sent_size);
    if(netbufReadU32(&b)!=GEVR_NET_MAGIC || netbufReadU16(&b)!=GEVR_NET_VERSION || netbufReadU8(&b)!=NET_MSG_AMMO_STATE) return 1;
    netbufReadU8(&b);ammo_applied=0;test_ammo_prop.pos.x=0;
    if(!netApplyAmmoPacket(&b) || ammo_applied!=1 || test_ammo_prop.pos.x!=500 || test_ammo_prop.timetoregen!=1200) return 2;
    // Reject wrong map, truncated frames, and a whole batch if any record is invalid.
    u8 raw[256];b=(struct netbuf){.data=raw,.size=sizeof(raw)};
    NetAmmoState a={0};a.index=29;a.enabled=1;a.pos.x=777;
    netbufStartWrite(&b);netbufWriteU8(&b,34);netbufWriteU32(&b,s_round.world_epoch);netbufWriteU8(&b,2);netbufWriteAmmoState(&b,&a);
    a.pos.y=NAN;netbufWriteAmmoState(&b,&a);unsigned len=b.wp;
    ammo_applied=0;netbufStartReadData(&b,raw,len);
    if(netApplyAmmoPacket(&b) || ammo_applied) return 3;
    raw[0]=31;netbufStartReadData(&b,raw,len);if(netApplyAmmoPacket(&b) || ammo_applied) return 4;
    raw[0]=34;netbufStartReadData(&b,raw,len-1);if(netApplyAmmoPacket(&b) || ammo_applied) return 5;
    // A valid packet from the preceding round of the same stage is stale.
    s_round.world_epoch++;netbufStartReadData(&b,sent_data+8,sent_size-8);
    if(netApplyAmmoPacket(&b) || ammo_applied) return 6;
    return 0;
}
EXPORT int test_core_scores_after_departure(void) {
    fixture(5);for(int i=0;i<4;i++) s_lobby_state.slots[i].team=i/2;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    g_playerPlayerData[0].kill_counts[2]=3;g_playerPlayerData[1].kill_counts[0]=1;
    if(netTeamScore(0)!=2) return 1;
    netForgetPlayerScore(2);s_lobby_state.slots[2].connected=0;if(netTeamScore(0)!=2) return 2;
    netForgetPlayerScore(0);s_lobby_state.slots[0].connected=0;if(netTeamScore(0)!=2) return 3;
    return 0;
}
EXPORT int test_core_latency_and_migration(void) {
    fixture(0);s_state=NET_STATE_CLIENT_LOBBY;s_host_slot=0;s_local_slot=2;
    s_lobby_received_us=clock_us;s_lobby_state.slots[1].ping_ms=42;
    if(netGetSlotPing(0)!=0 || netGetSlotPing(1)!=42) return 1;
    clock_us+=5000001;if(netGetSlotPing(1)!=-1) return 2;
    s_lobby_received_us=clock_us;s_state=NET_STATE_INGAME;netLatchRoundSettings();
    s_lobby_state.slots[1].eliminated=1;s_round.config.voice_mode=1;
    ENetPeer peer={0};netHostLost(&peer);
    if(s_host_slot!=1 || s_state!=NET_STATE_MIGRATING || netGetSlotPing(1)!=-1 || s_round.config.voice_mode!=1 || !s_lobby_state.slots[1].eliminated) return 3;
    for(int i=0;i<4;i++) if(s_lobby_state.slots[i].ping_ms!=NET_PING_UNKNOWN) return 4;
    return 0;
}

EXPORT int test_core_late_join_snapshot(void) {
    fixture(5);for(int i=0;i<4;i++) s_lobby_state.slots[i].team=i/2;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    s_lobby_state.config.voice_mode=s_round.config.voice_mode=NET_VOICE_COUCH;
    s_lobby_state.slots[1].team=NET_TEAM_NONE; // Pending change leaves the active team intact.
    s_lobby_state.slots[2].eliminated=1;s_lobby_state.slots[2].ping_ms=83;
    g_playerPlayerData[2].order_out_in_yolt=1;s_round.departed_score[0]=-2;
    netSendMatchSnapshot(NULL);
    struct netbuf b;NetRoundSettings r;NetMatchConfig pending;
    netbufStartReadData(&b,sent_data,sent_size);
    if(netbufReadU32(&b)!=GEVR_NET_MAGIC || netbufReadU16(&b)!=GEVR_NET_VERSION || netbufReadU8(&b)!=NET_MSG_MATCH_SNAPSHOT) return 1;
    netbufReadU8(&b);netbufReadU8(&b);netbufReadU32(&b);
    if(!netReadRoundSettings(&b,&r)) return 2;
    netbufReadMatchConfig(&b,&pending);
    if(r.team[1]!=NET_TEAM_RED || r.departed_score[0]!=-2 || r.config.voice_mode!=1 || pending.voice_mode!=1) return 3;
    for(int i=0;i<4;i++) {
        int team=netbufReadU8(&b), eliminated=netbufReadU8(&b),ping=netbufReadU16(&b),order=netbufReadU8(&b);
        if(i==1 && team!=NET_TEAM_NONE) return 4;
        if(i==2 && (!eliminated || ping!=83 || order!=1)) return 5;
    }
    return b.error ? 6 : 0;
}

EXPORT int test_core_movement_speed(void) {
    for (int coop=0;coop<2;coop++) {
        fixture(0);s_max_players=4;
        if(coop) {s_lobby_state.config.mode=NET_MODE_COOP;s_lobby_state.config.stage=NET_COOP_FRONT_STAGE;}
        netLatchRoundSettings();
        s_phase=NET_PHASE_WARMUP;s_countdown_end_us=clock_us+5000000;
        gevrNetConfigSet(CFG_MOVEMENT_SPEED,NET_MOVE_50);
        CHECK(netActiveMovementSpeed()==NET_MOVE_50 && VrMpMovementSpeed==NET_MOVE_50);
        CHECK(s_phase==NET_PHASE_WARMUP && s_countdown_end_us==clock_us+5000000);
        for(int i=0;i<4;i++) CHECK(s_lobby_state.slots[i].ready);
        s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
        gevrNetConfigSet(CFG_MOVEMENT_SPEED,NET_MOVE_200);
        CHECK(netActiveMovementSpeed()==NET_MOVE_200 && gevrNetConfigGet(CFG_MOVEMENT_SPEED)==NET_MOVE_200);
        CHECK(s_phase==NET_PHASE_IN_PROGRESS);
        gevrNetConfigSet(CFG_MOVEMENT_SPEED,NET_MOVE_COUNT);
        CHECK(netActiveMovementSpeed()==NET_MOVE_200);
        s_local_slot=2;gevrNetConfigSet(CFG_MOVEMENT_SPEED,NET_MOVE_50);
        CHECK(netActiveMovementSpeed()==NET_MOVE_200 && VrMpMovementSpeed==NET_MOVE_200);
        s_local_slot=0;netSendMatchSnapshot(NULL);
        struct netbuf b;NetRoundSettings active;NetMatchConfig pending;
        netbufStartReadData(&b,sent_data,sent_size);
        netbufReadU32(&b);netbufReadU16(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU32(&b);
        CHECK(netReadRoundSettings(&b,&active));netbufReadMatchConfig(&b,&pending);
        CHECK(!b.error && active.config.movement_speed==NET_MOVE_200 && pending.movement_speed==NET_MOVE_200);
        s_local_slot=1;ENetPeer peer={0};netHostLost(&peer);
        CHECK(s_host_slot==1 && netActiveMovementSpeed()==NET_MOVE_200 && s_lobby_state.config.movement_speed==NET_MOVE_200);
    }
    return 0;
}

EXPORT int test_core_fun(void) {
    fixture(5);for(int i=0;i<4;i++)s_lobby_state.slots[i].team=i/2;
    s_max_players=4;
    gevrNetConfigSet(CFG_FUN_FLAGS,7);gevrNetConfigSet(CFG_GUN_SIZE,1);
    if(s_lobby_state.config.fun_flags!=7 || VrMpFunFlags!=7 || VrMpGunSize!=1) return 1;
    gevrNetConfigSet(CFG_FUN_FLAGS,NET_FUN_NO_RADAR);
    if(s_lobby_state.config.fun_flags!=NET_FUN_NO_RADAR || VrMpFunFlags!=NET_FUN_NO_RADAR) return 9;
    gevrNetConfigSet(CFG_FUN_FLAGS,7);
    gevrNetConfigSet(CFG_FUN_FLAGS,8);gevrNetConfigSet(CFG_GUN_SIZE,3);
    if(s_lobby_state.config.fun_flags!=7 || s_lobby_state.config.gun_size!=1) return 2;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    gevrNetConfigSet(CFG_FUN_FLAGS,2);gevrNetConfigSet(CFG_GUN_SIZE,2);
    if(netActiveFunFlags()!=7 || !netActiveLineMode() || netActiveGunSize()!=1 || s_round.team[1]!=NET_TEAM_RED) return 3;
    s_state=NET_STATE_CLIENT_LOBBY;gevrNetConfigSet(CFG_FUN_FLAGS,0);
    if(s_lobby_state.config.fun_flags!=2) return 4;
    s_state=NET_STATE_INGAME;
    netSendMatchSnapshot(NULL);
    struct netbuf b;NetRoundSettings active;NetMatchConfig pending;
    netbufStartReadData(&b,sent_data,sent_size);
    netbufReadU32(&b);netbufReadU16(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU32(&b);
    if(!netReadRoundSettings(&b,&active)) return 5;
    netbufReadMatchConfig(&b,&pending);
    if(b.error || active.config.fun_flags!=7 || active.config.gun_size!=1 || pending.fun_flags!=2 || pending.gun_size!=2) return 6;
    s_local_slot=1;ENetPeer peer={0};netHostLost(&peer);
    if(s_host_slot!=1 || netActiveFunFlags()!=7 || netActiveGunSize()!=1 || s_lobby_state.config.fun_flags!=2) return 7;
    s_state=NET_STATE_HOSTING_LOBBY;netLatchRoundSettings();netLatchRoundSettings();
    if(netActiveFunFlags()!=2 || netActiveLineMode() || netActiveGunSize()!=2 || s_round.team[1]!=NET_TEAM_RED) return 8;
    return 0;
}
EXPORT int test_core_coop_fast(void) {
    fixture(0);s_max_players=4;VrCoopFastReinforcements=0;
    NetMatchConfig c=s_lobby_state.config;c.mode=NET_MODE_COOP;c.stage=NET_COOP_FRONT_STAGE;c.fun_flags=0;
    netLobbySetConfig(&c);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(!gevrCoopFastReinforcements() && !gevrNetConfigGet(CFG_FAST_REINFORCEMENTS));
    VrCoopFastReinforcements=1; /* a stored local choice cannot override the active host rule */
    CHECK(!gevrCoopFastReinforcements());
    gevrNetConfigSet(CFG_FAST_REINFORCEMENTS,2);CHECK(!gevrCoopFastReinforcements());
    for(int i=0;i<4;i++)s_lobby_state.slots[i].ready=1;
    gevrNetConfigSet(CFG_FAST_REINFORCEMENTS,1);
    CHECK(gevrCoopFastReinforcements() && gevrNetConfigGet(CFG_FAST_REINFORCEMENTS) && VrCoopFastReinforcements==1);
    CHECK(VrMpFunFlags==0); /* co-op's bit never contaminates deathmatch preferences */
    for(int i=0;i<4;i++)CHECK(s_lobby_state.slots[i].ready);
    gevrNetConfigSet(CFG_FUN_FLAGS,NET_FUN_PAINTBALL);
    CHECK(gevrCoopFastReinforcements() && s_round.config.fun_flags==NET_COOP_FAST_REINFORCEMENTS);
    CHECK(s_lobby_state.config.fun_flags==(NET_FUN_PAINTBALL|NET_COOP_FAST_REINFORCEMENTS));
    s_local_slot=1;VrCoopFastReinforcements=0;
    gevrNetConfigSet(CFG_FAST_REINFORCEMENTS,0);CHECK(gevrCoopFastReinforcements());
    s_local_slot=0;netSendMatchSnapshot(NULL);
    struct netbuf b;NetRoundSettings active;NetMatchConfig pending;
    netbufStartReadData(&b,sent_data,sent_size);
    netbufReadU32(&b);netbufReadU16(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU32(&b);
    CHECK(netReadRoundSettings(&b,&active));netbufReadMatchConfig(&b,&pending);
    CHECK(!b.error && (active.config.fun_flags&NET_COOP_FAST_REINFORCEMENTS) && (pending.fun_flags&NET_COOP_FAST_REINFORCEMENTS));
    s_local_slot=1;ENetPeer peer={0};netHostLost(&peer);
    CHECK(s_host_slot==1 && gevrCoopFastReinforcements());
    s_state=NET_STATE_INGAME;
    gevrNetConfigSet(CFG_FAST_REINFORCEMENTS,0);
    CHECK(!gevrCoopFastReinforcements() && !VrCoopFastReinforcements);
    s_round.config.mode=s_lobby_state.config.mode=NET_MODE_DEATHMATCH;
    gevrNetConfigSet(CFG_FAST_REINFORCEMENTS,1);CHECK(!gevrCoopFastReinforcements());
    return 0;
}
EXPORT int test_core_launch_consent(void) {
    fixture(7);s_max_players=4;
    for(int i=1;i<4;i++)s_lobby_state.slots[i].connected=0;
    s_lobby_state.slots[0].ready=0;
    if(!netLobbyCanLaunch() || netRoundRosterReady()) return 1;
    NetMatchConfig c=s_lobby_state.config;c.scenario=0;netLobbySetConfig(&c);
    if(!netLobbyCanLaunch() || !netRoundRosterReady() || s_lobby_state.slots[0].team!=NET_TEAM_NONE) return 2;
    s_lobby_state.slots[1].connected=1;s_lobby_state.slots[1].ready=0;
    if(netLobbyCanLaunch()) return 3;
    s_lobby_state.slots[1].ready=1;
    c.voice_mode=1;c.friendly_fire=0;netLobbySetConfig(&c);
    if(!netLobbyCanLaunch()) return 4;
    c.fun_flags=NET_FUN_DK;netLobbySetConfig(&c);
    if(netLobbyCanLaunch() || s_lobby_state.slots[1].ready) return 5;
    s_lobby_state.slots[1].ready=1;c.scenario=7;netLobbySetConfig(&c);
    if(netLobbyCanLaunch() || s_lobby_state.slots[1].team!=NET_TEAM_NONE) return 6;
    s_lobby_state.slots[1].ready=1;
    if(!netLobbyCanLaunch() || netRoundRosterReady()) return 7;
    netSetSlotTeam(0,NET_TEAM_RED);netSetSlotTeam(1,NET_TEAM_BLUE);
    s_lobby_state.slots[1].ready=1;s_lobby_state.slots[2].connected=1;
    netSetSlotTeam(2,NET_TEAM_RED);s_lobby_state.slots[2].ready=1;
    if(!netRoundRosterReady()) return 8;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    netHostStartRoundNow();if(!s_next_round_at_us) return 9;
    c=s_lobby_state.config;c.health=6;netLobbySetConfig(&c);
    if(s_next_round_at_us || s_round.config.health==6 || s_lobby_state.slots[1].loaded!=1) return 10;
    netHostStartRoundNow();if(s_next_round_at_us) return 11;
    s_lobby_state.slots[1].ready=s_lobby_state.slots[2].ready=1;
    netHostStartRoundNow();if(!s_round_reset_loading || s_next_round_at_us || s_phase!=NET_PHASE_WARMUP) return 12;
    s_host_slot=s_local_slot=2;s_lobby_state.slots[2].ready=0;s_lobby_state.slots[0].ready=1;
    if(!netLobbyCanLaunch()) return 13;
    s_lobby_state.slots[0].ready=0;if(netLobbyCanLaunch()) return 14;
    return 0;
}

static void readyPacket(ENetPeer *peer,int slot,int ready,int length) {
    u8 raw[2]={(u8)ready,0};struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartReadData(&b,raw,length);
    netReceiveLobbyReady(peer,slot,&b,8+length);
}
EXPORT int test_core_coop_team_scenario_ready(void) {
    fixture(NET_SCENARIO_4V4);s_max_players=4;
    for(int i=2;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    memset(hit_peers,0,sizeof(hit_peers));
    hit_peers[1].data=(void*)(intptr_t)2;s_client_peers[1]=&hit_peers[1];
    s_lobby_state.slots[1].team=NET_TEAM_NONE;s_lobby_state.slots[1].ready=0;
    readyPacket(&hit_peers[1],1,1,1);
    CHECK(!s_lobby_state.slots[1].ready && !netLobbyCanLaunch());
    s_lobby_state.config.mode=NET_MODE_COOP;
    readyPacket(&hit_peers[1],1,1,1);
    CHECK(s_lobby_state.slots[1].ready && netLobbyCanLaunch());
    return 0;
}
/* #245: a teammate that never confirms its load cannot hold a co-op mission
 * (guards' sync, revives, the end's return to the menus) for good. */
EXPORT int test_core_coop_load_grace(void) {
    for (int mode=0; mode<2; mode++) {
        fixture(0);s_max_players=4;
        for(int i=2;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
        memset(hit_peers,0,sizeof(hit_peers));
        hit_peers[1].data=(void*)(intptr_t)2;s_client_peers[1]=&hit_peers[1];
        s_lobby_state.config.mode=mode?NET_MODE_DEATHMATCH:NET_MODE_COOP;
        netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
        netBeginRoundReset(true);
        CHECK(s_round_reset_loading && !s_lobby_state.slots[0].loaded && !s_lobby_state.slots[1].loaded);
        clock_us+=20000000;netStageLoaded();   /* the host's own load, 20 s in */
        CHECK(s_lobby_state.slots[0].loaded && s_round_reset_loading);
        clock_us+=59000000;netReadyProgress();
        CHECK(s_round_reset_loading && s_lobby_state.slots[1].connected);
        clock_us+=2000000;netReadyProgress();
        if (mode) {   /* deathmatch keeps its own ready rules */
            CHECK(s_round_reset_loading && s_lobby_state.slots[1].connected);
            continue;
        }
        CHECK(!s_lobby_state.slots[1].connected && !s_client_peers[1] && !s_round_reset_loading);
    }
    /* everyone loaded, one link too slow for a clock: held, then let go after the grace */
    fixture(0);s_max_players=4;
    for(int i=2;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    memset(hit_peers,0,sizeof(hit_peers));memset(s_clock_sync,0,sizeof(s_clock_sync));
    hit_peers[1].data=(void*)(intptr_t)2;hit_peers[1].state=ENET_PEER_STATE_CONNECTED;s_client_peers[1]=&hit_peers[1];
    s_lobby_state.config.mode=NET_MODE_COOP;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    netBeginRoundReset(true);netStageLoaded();s_lobby_state.slots[1].loaded=1;
    netReadyProgress();CHECK(s_round_reset_loading);
    clock_us+=61000000;netReadyProgress();
    CHECK(!s_round_reset_loading && s_lobby_state.slots[1].connected);
    return 0;
}
EXPORT int test_core_menu_ready(void) {
    fixture(0);s_max_players=4;netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    for(int i=2;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    memset(hit_peers,0,sizeof(hit_peers));
    hit_peers[1].data=(void*)(intptr_t)2;s_client_peers[1]=&hit_peers[1];
    s_lobby_state.slots[1].ready=0;
    CHECK(netHostCanStartRound());
    netHostStartRoundNow();CHECK(s_start_requested && !s_next_round_at_us);
    readyPacket(&hit_peers[1],1,1,1);
    CHECK(s_lobby_state.slots[1].ready && netHostCanStartRound());
    netBroadcastLobbyState();CHECK(s_lobby_state.slots[1].ready);
    netHostStartRoundNow();CHECK(s_next_round_at_us);
    readyPacket(&hit_peers[1],1,0,1);
    CHECK(!s_next_round_at_us && !s_lobby_state.slots[1].ready);
    readyPacket(&hit_peers[1],1,2,1);CHECK(!s_lobby_state.slots[1].ready);
    readyPacket(&hit_peers[1],0,1,1);CHECK(!s_lobby_state.slots[1].ready);
    readyPacket(&hit_peers[2],1,1,1);CHECK(!s_lobby_state.slots[1].ready);
    readyPacket(&hit_peers[1],1,1,0);CHECK(!s_lobby_state.slots[1].ready);
    readyPacket(&hit_peers[1],1,1,2);CHECK(!s_lobby_state.slots[1].ready);
    s_phase=NET_PHASE_IN_PROGRESS;readyPacket(&hit_peers[1],1,1,1);
    CHECK(s_lobby_state.slots[1].ready && netHostCanStartRound());
    NetMatchConfig c=s_lobby_state.config;c.stage=31;netLobbySetConfig(&c);
    CHECK(!s_lobby_state.slots[1].ready && netHostCanStartRound());
    readyPacket(&hit_peers[1],1,1,1);netHostStartRoundNow();
    CHECK(s_round_reset_loading && s_phase==NET_PHASE_WARMUP && !s_next_round_at_us);
    s_round_reset_loading=false;for(int i=0;i<2;i++)s_lobby_state.slots[i].loaded=1;
    netCancelRound();c.scenario=5;netLobbySetConfig(&c);
    readyPacket(&hit_peers[1],1,1,1);CHECK(!s_lobby_state.slots[1].ready);
    s_lobby_state.slots[1].team=NET_TEAM_BLUE;readyPacket(&hit_peers[1],1,1,1);
    CHECK(s_lobby_state.slots[1].ready && netHostCanStartRound() && !netRoundRosterReady());
    s_lobby_state.slots[0].team=NET_TEAM_RED;
    for(int i=2;i<4;i++) {
        s_lobby_state.slots[i].connected=s_lobby_state.slots[i].ready=s_lobby_state.slots[i].loaded=1;
        s_lobby_state.slots[i].team=i==2?NET_TEAM_RED:NET_TEAM_BLUE;
    }
    CHECK(netHostCanStartRound());
    s_lobby_state.slots[1].loaded=0;netHostStartRoundNow();CHECK(netHostCanStartRound() && !s_next_round_at_us);
    s_lobby_state.slots[1].loaded=1;s_local_slot=1;CHECK(!netHostCanStartRound());
    s_local_slot=0;s_round_reset_loading=true;CHECK(!netHostCanStartRound());
    return 0;
}
EXPORT int test_core_solo_restart(void) {
    fixture(7);s_max_players=4;netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    for(int i=1;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].connected=0;
    s_round_reset_pending=false;s_rotate_next=true;
    NetMatchConfig c=s_lobby_state.config;c.stage=31;c.weapon_set=4;c.health=6;netLobbySetConfig(&c);
    CHECK(netHostCanStartRound() && !netRoundRosterReady());
    uint32_t epoch=s_round.world_epoch;
    netHostStartRoundNow();
    CHECK(s_round_reset_pending && s_round_reset_loading && !s_start_after_load && s_lobby_open);
    CHECK(s_phase==NET_PHASE_WARMUP && s_round.config.stage==31 && s_round.config.weapon_set==4 && s_round.config.health==6);
    CHECK(s_round.world_epoch==epoch+1 && !s_rotate_next && !s_next_round_at_us);
    CHECK(!netHostCanStartRound() && !s_lobby_state.slots[0].loaded);
    s_lobby_state.slots[0].loaded=1;netReadyProgress();
    CHECK(!s_round_reset_loading && s_phase==NET_PHASE_WARMUP && netHostCanStartRound());
    s_phase=NET_PHASE_IN_PROGRESS;s_match_ended=true;netHostStartRoundNow();
    CHECK(s_round_reset_loading && !s_match_ended && s_phase==NET_PHASE_WARMUP);
    return 0;
}
EXPORT int test_core_connected_roster(void) {
    fixture(0);s_max_players=8;netLatchRoundSettings();s_state=NET_STATE_INGAME;
    for(int i=0;i<8;i++) {
        s_lobby_state.slots[i].connected=1;
        s_lobby_state.slots[i].loaded=i%2;
        s_lobby_state.slots[i].spectator=i>=4;
        CHECK(netLobbySlotConnected(i));
        if(i!=s_local_slot && (!s_lobby_state.slots[i].loaded || i>=4))CHECK(!netSlotOccupied(i));
    }
    CHECK(!netLobbySlotConnected(-1) && !netLobbySlotConnected(8));
    s_lobby_state.slots[3].connected=0;CHECK(!netLobbySlotConnected(3));
    /* A spectator sends STAGE_READY and is included in loading gates. */
    s_local_slot=6;s_host=(ENetHost*)1;s_server_peer=&hit_peers[0];
    netStageLoaded();CHECK(s_stage_ready_sent && s_lobby_state.slots[6].loaded);
    CHECK(sent_size==24 && sent_data[6]==NET_MSG_STAGE_READY && sent_data[7]==6);
    CHECK(s_lobby_state.slots[6].spectator && !s_remote_active[6]);
    s_host=NULL;
    return 0;
}
/* A dedicated server (port/server): its seat is no player, and the warmup
 * clock running out starts a round only with a person in it, never bots alone. */
char VrCampaignMod[GEVR_MOD_ID_MAX + 1];

EXPORT int test_core_content_pack(void) {
    u8 raw[64];
    struct netbuf w = { .data = raw, .size = sizeof(raw) }, r;
    gevrModInfo pack = {0};
    pack.m.kind = GEVR_MOD_ROM;
    pack.m.coop = 1;
    strcpy(pack.m.id, "test");
    strcpy(VrCampaignMod, pack.m.id);
    fixture_pack = &pack;
    pack.content[0] = 9;
    netbufStartWrite(&w);netContentWrite(&w);
    CHECK(!w.error && w.wp == 55);
    netbufStartReadData(&r, raw, w.wp);CHECK(!netContentDiffers(&r));
    for (int i = 0; i < 32; ++i) {
        pack.content[i] ^= 1;
        netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
        pack.content[i] ^= 1;
    }
    for (int n = 0; n < w.wp; ++n) {
        netbufStartReadData(&r, raw, n);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    }
    raw[28] = NET_CONTENT_MOD;  /* duplicate part */
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    raw[28] = NET_CONTENT_MOD + 1;
    pack.m.coop = 0;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    pack.m.coop = 1;
    fixture_pack = NULL;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    VrCampaignMod[0] = 0;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    netbufStartWrite(&w);netContentWrite(&w);
    strcpy(VrCampaignMod, pack.m.id);
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    fixture_pack = &pack;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    fixture_pack = NULL;
    netbufStartWrite(&w);netContentWrite(&w);
    VrCampaignMod[0] = 0;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    return 0;
}

EXPORT int test_core_content_check(void) {
    u8 raw[32];
    struct netbuf w = { .data = raw, .size = sizeof(raw) }, r;
    netbufStartWrite(&w);netContentWrite(&w);
    CHECK(!w.error && w.wp == 19);   /* built-in ROM and campaign */
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);
    fixture_rom_hash ^= 1;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_ROM);
    CHECK(strstr(netContentPartName(NET_CONTENT_ROM), "ROM") != NULL);
    netbufStartReadData(&r, raw, 0);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);   /* missing block */
    u64 host = fixture_rom_hash;fixture_rom_hash = 0;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);   /* this host has no ROM hash */
    fixture_rom_hash = host;
    netbufStartWrite(&w);fixture_rom_hash = 0;netContentWrite(&w);fixture_rom_hash = host;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);   /* the joiner has none */
    fixture_rom_hash = 0x1122334455667788ull;
    /* refused: the client is offline and the launcher gets the reason once */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(!netClientContentRefused(&hit_peers[0], NET_DISCONNECT_KICKED));
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_ROM));
    CHECK(s_state == NET_STATE_OFFLINE && !s_server_peer);
    const char *why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "ROM") && !netTakeJoinRefusal());
    /* a GoldenEye joiner (this block) at a Goldfinger 64 host: the campaign, named */
    /* Exercise two real, nonzero ROM hashes as well as different campaigns. */
    netbufStartWrite(&w);netContentWrite(&w);
    fixture_campaign = 1;fixture_rom_hash ^= 2;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_CAMPAIGN);
    fixture_rom_hash ^= 2;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_CAMPAIGN);
    /* the same campaign with another dump of it: its ROM, named by the campaign */
    netbufStartWrite(&w);netContentWrite(&w);fixture_rom_hash ^= 4;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_ROM);
    CHECK(strstr(netContentPartName(NET_CONTENT_ROM), "Goldfinger 64 ROM") != NULL);
    fixture_rom_hash ^= 4;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);
    fixture_rom_hash = 0x1122334455667788ull;fixture_campaign = 0;
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CAMPAIGN | 2u));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "Tomorrow Never Dies 64") && strstr(why, "START"));
    /* another protocol: the reason carries the host's, so the message says whose game needs the update */
    CHECK((NET_DISCONNECT_VR_ONLY & 0xFFFFFF00u) != NET_DISCONNECT_VERSION && (NET_DISCONNECT_HAND_RELOAD & 0xFFFFFF00u) != NET_DISCONNECT_VERSION);
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_VERSION | ((GEVR_NET_VERSION + 1) & 0xFFu)));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "newer version") && strstr(why, "Update this game") && s_state == NET_STATE_OFFLINE);
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_VERSION | ((GEVR_NET_VERSION - 1) & 0xFFu)));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "older version") && strstr(why, "host needs to update"));
    /* no reason: only after this join's HELLO went out (an unreachable host never had it), only while connecting */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    s_hello_sent = false;
    CHECK(!netClientContentRefused(&hit_peers[0], 0) && !netTakeJoinRefusal());
    s_hello_sent = true;s_state = NET_STATE_CLIENT_LOBBY;
    CHECK(!netClientContentRefused(&hit_peers[0], 0) && !netTakeJoinRefusal());
    s_state = NET_STATE_CONNECTING;
    CHECK(netClientContentRefused(&hit_peers[0], 0));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "turned the connection away") && strstr(why, "another version") && !s_server_peer);
    s_hello_sent = false;
    return 0;
}
/* The mod part (NET_CONTENT_MOD, docs/mod-system.md): modded peers send the
 * full digest, so a party plays one mod build. The mod is named before the
 * campaign, and the joiner turned away hears which mod (NET_MSG_MOD_REQUIRED). */
static void modRefusal(const char *packet, size_t size) {
    struct netbuf b;
    netbufStartReadData(&b, packet + 8, (u32)(size - 8));   /* past magic, version, type, slot */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    netReceiveModRequired(&hit_peers[0], &b);
}
/* A NET_MSG_MOD packet: badlen says more payload than there is; bare writes the channel with no terminator */
static size_t modPacket(u8 *raw,size_t cap,uint8_t from,uint8_t kind,uint8_t to,const char *mod,const char *channel,
                        const void *data,int len,int badlen,int bare) {
    struct netbuf w={.data=raw,.size=(u32)cap};
    netbufStartWrite(&w);
    netbufWriteU32(&w,GEVR_NET_MAGIC);netbufWriteU16(&w,GEVR_NET_VERSION);netbufWriteU8(&w,NET_MSG_MOD);netbufWriteU8(&w,from);
    netbufWriteU8(&w,kind);netbufWriteU8(&w,to);netbufWriteStr(&w,mod);
    if(kind==NET_MOD_DATA) {
        if(bare) { netbufWriteU16(&w,(u16)strlen(channel));netbufWriteData(&w,channel,(u32)strlen(channel)); }
        else netbufWriteStr(&w,channel);
        netbufWriteU16(&w,(u16)(len+badlen));if(len) netbufWriteData(&w,data,(u32)len);
    }
    return w.wp;
}
/* as netHandlePacket reads the header, then netReceiveMod */
static void modArrives(ENetPeer *peer,const u8 *raw,size_t n) {
    struct netbuf r;netbufStartReadData(&r,raw,(u32)n);
    netbufReadU32(&r);netbufReadU16(&r);netbufReadU8(&r);
    const uint8_t slot=netbufReadU8(&r);
    netReceiveMod(peer,slot,raw,n,&r);
}
EXPORT int test_core_mod_messages(void) {
    static u8 raw[1200];
    static ENetHost mod_host;
    char big[1100];
    size_t n;
    fixture(NET_SCENARIO_4V4);
    s_state=NET_STATE_INGAME;s_host=&mod_host;
    for(int i=1;i<4;i++) {s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(intptr_t)(i+1);s_lobby_state.slots[i].connected=1;}
    /* the host: a player's to everyone is delivered here and relayed to the others, not back */
    mod_got[0]=0;send_count=0;
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0xFF,"tactical","pos","ab\0z",4,0,0);
    modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"recv tactical 1 pos 4 7a;") && send_count==2 && sent_peer!=&hit_peers[1]);
    /* the sender is its peer's own: another seat claimed is dropped */
    mod_got[0]=0;send_count=0;
    n=modPacket(raw,sizeof(raw),2,NET_MOD_DATA,0xFF,"tactical","pos","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);CHECK(!mod_got[0] && !send_count);
    n=modPacket(raw,sizeof(raw),0xFF,NET_MOD_DATA,0xFF,"tactical","pos","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);CHECK(!mod_got[0] && !send_count);
    /* to one player: forwarded to that peer alone, not delivered here; to the host: here alone */
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,3,"tactical","pos","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);CHECK(!mod_got[0] && send_count==1 && sent_peer==&hit_peers[3]);
    send_count=0;n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,1,"tactical","pos","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);CHECK(!mod_got[0] && !send_count);   /* back to itself: no one */
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","pos","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);CHECK(!strcmp(mod_got,"recv tactical 1 pos 1 00;") && !send_count);
    /* malformed: dropped whole */
    mod_got[0]=0;
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","a b","x",1,0,0);modArrives(&hit_peers[1],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","pos","x",1,1,0);modArrives(&hit_peers[1],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","pos","x",1,0,1);modArrives(&hit_peers[1],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"","pos","x",1,0,0);modArrives(&hit_peers[1],raw,n);
    n=modPacket(raw,sizeof(raw),1,7,0,"tactical","pos","x",1,0,0);modArrives(&hit_peers[1],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","123456789012345678901234567890123","x",1,0,0);
    modArrives(&hit_peers[1],raw,n);
    memset(big,'q',sizeof(big));
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","pos",big,NET_MOD_PAYLOAD_MAX+1,0,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!mod_got[0]);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0,"tactical","pos",big,NET_MOD_PAYLOAD_MAX,0,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"recv tactical 1 pos 1024 71;"));   /* the most there may be */
    /* the host's relay: 64 of a player's a second, then none until the next */
    mod_got[0]=0;clock_us+=2000000;
    n=modPacket(raw,sizeof(raw),2,NET_MOD_DATA,0,"tactical","pos","x",1,0,0);
    for(int i=0;i<70;i++) modArrives(&hit_peers[2],raw,n);
    {
        int got=0;for(const char *p=mod_got;(p=strstr(p,"recv"))!=NULL;p++) got++;
        CHECK(got==NET_MOD_HOST_RELAY_A_SECOND);
    }
    mod_got[0]=0;clock_us+=1000000;modArrives(&hit_peers[2],raw,n);CHECK(!strcmp(mod_got,"recv tactical 2 pos 1 00;"));
    /* a mod stopped on a player's headset: stopped here, and told to the others */
    mod_got[0]=0;send_count=0;
    n=modPacket(raw,sizeof(raw),3,NET_MOD_OFF,0xFF,"tactical",NULL,NULL,0,0,0);
    modArrives(&hit_peers[3],raw,n);CHECK(!strcmp(mod_got,"off tactical 3;") && send_count==2);
    /* nothing outside a game */
    mod_got[0]=0;s_state=NET_STATE_HOSTING_LOBBY;
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0xFF,"tactical","pos","x",1,0,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!mod_got[0]);
    /* the host sends: to everyone, to one, never to itself or a seat with no one */
    s_state=NET_STATE_INGAME;send_count=0;
    CHECK(netSendModMessage(NET_MOD_DATA,0xFF,"tactical","pos","xyz",3) && send_count==3);
    send_count=0;CHECK(netSendModMessage(NET_MOD_DATA,3,"tactical","pos","xyz",3) && send_count==1 && sent_peer==&hit_peers[3]);
    CHECK(sent_data[6]==NET_MSG_MOD && sent_data[7]==0 && sent_data[8]==NET_MOD_DATA && sent_data[9]==3);
    send_count=0;
    CHECK(!netSendModMessage(NET_MOD_DATA,0,"tactical","pos","x",1) && !netSendModMessage(NET_MOD_DATA,5,"tactical","pos","x",1));
    CHECK(!netSendModMessage(NET_MOD_DATA,0xFF,"tactical","pos",big,NET_MOD_PAYLOAD_MAX+1));
    CHECK(!netSendModMessage(NET_MOD_DATA,0xFF,"tactical","","x",1) && !netSendModMessage(NET_MOD_DATA,0xFF,"","pos","x",1));
    CHECK(!netSendModMessage(NET_MOD_DATA,0xFF,"tactical","123456789012345678901234567890123","x",1) && !send_count);
    CHECK(netSendModMessage(NET_MOD_OFF,0xFF,"tactical",NULL,NULL,0) && send_count==3 && sent_data[8]==NET_MOD_OFF);
    /* a player (slot 2): to the host; the host's or a relayed one to all or to it, from the host's peer alone */
    s_local_slot=2;s_host_slot=0;s_server_peer=&hit_peers[0];
    for(int i=1;i<4;i++) s_client_peers[i]=NULL;
    CHECK(!netIsHost());
    send_count=0;CHECK(netSendModMessage(NET_MOD_DATA,0xFF,"tactical","pos","x",1) && send_count==1 && sent_peer==&hit_peers[0]);
    CHECK(sent_data[7]==2 && !netSendModMessage(NET_MOD_DATA,2,"tactical","pos","x",1));
    mod_got[0]=0;
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0xFF,"tactical","pos","x",1,0,0);modArrives(&hit_peers[0],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,3,"tactical","pos","x",1,0,0);modArrives(&hit_peers[0],raw,n);
    n=modPacket(raw,sizeof(raw),0,NET_MOD_DATA,2,"tactical","hi","x",1,0,0);modArrives(&hit_peers[0],raw,n);
    n=modPacket(raw,sizeof(raw),0xFF,NET_MOD_DATA,0xFF,"tactical","srv","x",1,0,0);modArrives(&hit_peers[0],raw,n);
    n=modPacket(raw,sizeof(raw),1,NET_MOD_DATA,0xFF,"tactical","pos","x",1,0,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"recv tactical 1 pos 1 00;recv tactical 0 hi 1 00;recv tactical -1 srv 1 00;"));
    s_server_peer=NULL;
    return 0;
}
/* NET_MOD_ATTACH (mod.attach on the other players, #335): the mod's id, u16 n, n bytes
 * (badlen says more than there is) */
static size_t attachPacket(u8 *raw,size_t cap,uint8_t from,uint8_t to,const u8 *bytes,int len,int badlen) {
    struct netbuf w={.data=raw,.size=(u32)cap};
    netbufStartWrite(&w);
    netbufWriteU32(&w,GEVR_NET_MAGIC);netbufWriteU16(&w,GEVR_NET_VERSION);netbufWriteU8(&w,NET_MSG_MOD);netbufWriteU8(&w,from);
    netbufWriteU8(&w,NET_MOD_ATTACH);netbufWriteU8(&w,to);netbufWriteStr(&w,"tactical");
    netbufWriteU16(&w,(u16)(len+badlen));netbufWriteData(&w,bytes,(u32)len);
    return w.wp;
}
/* A player's attachments: anyone's, to everyone (delivered here and relayed
 * to the others, not back) or to one (forwarded alone); its length checked
 * (2 to NET_MOD_ATTACH_BYTES, exactly what's there), under the host's relay
 * rate; the bytes themselves are gevr_modapi.c's to check */
EXPORT int test_core_mod_attach(void) {
    static u8 raw[1200],bytes[1100];
    static ENetHost mod_host;
    size_t n;
    fixture(NET_SCENARIO_4V4);
    clock_us+=5000000;
    s_state=NET_STATE_INGAME;s_host=&mod_host;
    for(int i=1;i<4;i++) {s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(intptr_t)(i+1);s_lobby_state.slots[i].connected=1;}
    for(int i=0;i<(int)sizeof(bytes);i++) bytes[i]=(u8)i;
    /* the host: a player's to everyone, here and to the other two */
    mod_got[0]=0;send_count=0;
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,80,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"attach tactical 1 80 4f;") && send_count==2 && sent_peer!=&hit_peers[1]);
    /* to one (an answer to a player who joined): forwarded to it alone */
    mod_got[0]=0;send_count=0;
    n=attachPacket(raw,sizeof(raw),1,3,bytes,40,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!mod_got[0] && send_count==1 && sent_peer==&hit_peers[3]);
    /* another seat claimed, the wrong length, too few or too many bytes: dropped, not relayed */
    send_count=0;
    n=attachPacket(raw,sizeof(raw),2,0xFF,bytes,80,0);modArrives(&hit_peers[1],raw,n);
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,80,1);modArrives(&hit_peers[1],raw,n);
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,1,0);modArrives(&hit_peers[1],raw,n);
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,NET_MOD_ATTACH_BYTES+1,0);modArrives(&hit_peers[1],raw,n);
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,80,0);raw[n++]=0;modArrives(&hit_peers[1],raw,n);   /* a byte past n */
    CHECK(!mod_got[0] && !send_count);
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,NET_MOD_ATTACH_BYTES,0);modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"attach tactical 1 1024 ff;") && send_count==2);   /* the most there may be */
    /* under the relay's rate, with mod.net's own */
    mod_got[0]=0;clock_us+=2000000;
    n=attachPacket(raw,sizeof(raw),2,0xFF,bytes,8,0);
    for(int i=0;i<70;i++) modArrives(&hit_peers[2],raw,n);
    {
        int got=0;for(const char *p=mod_got;(p=strstr(p,"attach"))!=NULL;p++) got++;
        CHECK(got==NET_MOD_HOST_RELAY_A_SECOND);
    }
    /* the host sends: to everyone or one; its length checked */
    clock_us+=2000000;send_count=0;
    CHECK(netSendModMessage(NET_MOD_ATTACH,0xFF,"tactical",NULL,bytes,300) && send_count==3);
    CHECK(sent_data[6]==NET_MSG_MOD && sent_data[8]==NET_MOD_ATTACH && sent_data[9]==0xFF);
    send_count=0;CHECK(netSendModMessage(NET_MOD_ATTACH,2,"tactical",NULL,bytes,3) && send_count==1 && sent_peer==&hit_peers[2]);
    send_count=0;
    CHECK(!netSendModMessage(NET_MOD_ATTACH,0xFF,"tactical",NULL,bytes,1) && !netSendModMessage(NET_MOD_ATTACH,0xFF,"tactical",NULL,NULL,4));
    CHECK(!netSendModMessage(NET_MOD_ATTACH,0xFF,"tactical",NULL,bytes,NET_MOD_ATTACH_BYTES+1) && !send_count);
    CHECK(!netSendModMessage(7,0xFF,"tactical",NULL,bytes,4) && !send_count);   /* no kind past it */
    /* a player (slot 2): to the host; the host's or a relayed one, from the host's peer alone */
    s_local_slot=2;s_host_slot=0;s_server_peer=&hit_peers[0];
    for(int i=1;i<4;i++) s_client_peers[i]=NULL;
    send_count=0;CHECK(netSendModMessage(NET_MOD_ATTACH,0xFF,"tactical",NULL,bytes,5) && send_count==1 && sent_peer==&hit_peers[0]);
    send_count=0;CHECK(netSendModMessage(NET_MOD_ATTACH,3,"tactical",NULL,bytes,5) && send_count==1 && sent_peer==&hit_peers[0]);
    mod_got[0]=0;
    n=attachPacket(raw,sizeof(raw),0,0xFF,bytes,4,0);modArrives(&hit_peers[0],raw,n);
    n=attachPacket(raw,sizeof(raw),3,2,bytes,4,0);modArrives(&hit_peers[0],raw,n);
    n=attachPacket(raw,sizeof(raw),3,1,bytes,4,0);modArrives(&hit_peers[0],raw,n);   /* for someone else */
    n=attachPacket(raw,sizeof(raw),1,0xFF,bytes,4,0);modArrives(&hit_peers[1],raw,n);   /* not the host's peer */
    CHECK(!strcmp(mod_got,"attach tactical 0 4 03;attach tactical 3 4 03;"));
    s_server_peer=NULL;
    return 0;
}
/* A shared pickup's NET_MSG_MOD: the mod's id, then its fixed bytes */
static size_t pickupPacket(u8 *raw,size_t cap,uint8_t from,uint8_t kind,uint8_t to,const u8 *bytes,int len) {
    struct netbuf w={.data=raw,.size=(u32)cap};
    netbufStartWrite(&w);
    netbufWriteU32(&w,GEVR_NET_MAGIC);netbufWriteU16(&w,GEVR_NET_VERSION);netbufWriteU8(&w,NET_MSG_MOD);netbufWriteU8(&w,from);
    netbufWriteU8(&w,kind);netbufWriteU8(&w,to);netbufWriteStr(&w,"tactical");netbufWriteData(&w,bytes,(u32)len);
    return w.wp;
}
/* Shared pickups (mod.pickups.drop's shared): a drop and an award are the
 * host's alone, to everyone; a claim a player's, to the host alone, delivered
 * there and not relayed; a gone anyone's, relayed; the wrong length, an
 * unknown kind or the wrong way is dropped */
EXPORT int test_core_mod_pickups(void) {
    static u8 raw[256];
    static ENetHost mod_host;
    static const u8 drop[NET_MOD_DROP_BYTES]={9,8,0,0,0,0,0,0x40,0xed,0x03,0,0};
    static const u8 one[NET_MOD_PICKUP_BYTES]={9,1,0,0,0,0,0,0x40};
    size_t n;
    fixture(NET_SCENARIO_4V4);
    clock_us+=2000000;
    s_state=NET_STATE_INGAME;s_host=&mod_host;
    for(int i=1;i<4;i++) {s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(intptr_t)(i+1);s_lobby_state.slots[i].connected=1;}
    /* the host: a player's claim to it, here alone; a player's gone, here and to the other two */
    mod_got[0]=0;send_count=0;
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_CLAIM,0,one,(int)sizeof(one));modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"pickup tactical 1 3 8;") && !send_count);
    mod_got[0]=0;
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_GONE,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[1],raw,n);
    CHECK(!strcmp(mod_got,"pickup tactical 1 5 8;") && send_count==2 && sent_peer!=&hit_peers[1]);
    /* a player's drop or award, a claim to everyone, a short claim, an unknown kind: none */
    mod_got[0]=0;send_count=0;
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_DROP,0xFF,drop,(int)sizeof(drop));modArrives(&hit_peers[1],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_GRANT,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[1],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_CLAIM,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[1],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_CLAIM,0,one,(int)sizeof(one)-1);modArrives(&hit_peers[1],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,6,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[1],raw,n);
    CHECK(!mod_got[0] && !send_count);
    /* the host sends a drop and an award to everyone, a gone to one; never a claim, a drop to one, short */
    CHECK(netSendModMessage(NET_MOD_DROP,0xFF,"tactical",NULL,drop,(int)sizeof(drop)) && send_count==3);
    /* the bytes after the id (u16 9, "tactical" and its NUL) */
    CHECK(sent_data[8]==NET_MOD_DROP && sent_data[9]==0xFF && !memcmp(sent_data+21,drop,sizeof(drop)));
    send_count=0;
    CHECK(netSendModMessage(NET_MOD_GRANT,0xFF,"tactical",NULL,one,(int)sizeof(one)) && send_count==3);
    send_count=0;
    CHECK(netSendModMessage(NET_MOD_GONE,3,"tactical",NULL,one,(int)sizeof(one)) && send_count==1 && sent_peer==&hit_peers[3]);
    send_count=0;
    CHECK(!netSendModMessage(NET_MOD_CLAIM,0xFF,"tactical",NULL,one,(int)sizeof(one)));
    CHECK(!netSendModMessage(NET_MOD_DROP,3,"tactical",NULL,drop,(int)sizeof(drop)));
    CHECK(!netSendModMessage(NET_MOD_GRANT,0xFF,"tactical",NULL,one,4) && !netSendModMessage(NET_MOD_DROP,0xFF,"tactical",NULL,NULL,12));
    CHECK(!send_count);
    /* a player (slot 2): a claim to the host, a gone to everyone through it; never a drop or an award, nor a claim
     * to everyone; the host's drop and award taken, a relayed gone too, another player's drop or award not */
    s_local_slot=2;s_host_slot=0;s_server_peer=&hit_peers[0];
    for(int i=1;i<4;i++) s_client_peers[i]=NULL;
    send_count=0;
    CHECK(!netSendModMessage(NET_MOD_DROP,0xFF,"tactical",NULL,drop,(int)sizeof(drop)));
    CHECK(!netSendModMessage(NET_MOD_GRANT,0xFF,"tactical",NULL,one,(int)sizeof(one)));
    CHECK(!netSendModMessage(NET_MOD_CLAIM,0xFF,"tactical",NULL,one,(int)sizeof(one)) && !send_count);
    CHECK(netSendModMessage(NET_MOD_CLAIM,0,"tactical",NULL,one,(int)sizeof(one)) && send_count==1 && sent_peer==&hit_peers[0]);
    send_count=0;
    CHECK(netSendModMessage(NET_MOD_GONE,0xFF,"tactical",NULL,one,(int)sizeof(one)) && send_count==1 && sent_peer==&hit_peers[0]);
    mod_got[0]=0;
    n=pickupPacket(raw,sizeof(raw),0,NET_MOD_DROP,0xFF,drop,(int)sizeof(drop));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),0,NET_MOD_GRANT,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_DROP,0xFF,drop,(int)sizeof(drop));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_GRANT,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_CLAIM,0,one,(int)sizeof(one));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),1,NET_MOD_GONE,0xFF,one,(int)sizeof(one));modArrives(&hit_peers[0],raw,n);
    n=pickupPacket(raw,sizeof(raw),0,NET_MOD_GONE,2,one,(int)sizeof(one));modArrives(&hit_peers[0],raw,n);
    CHECK(!strcmp(mod_got,"pickup tactical 0 2 12;pickup tactical 0 4 8;pickup tactical 1 5 8;pickup tactical 0 5 8;"));
    s_server_peer=NULL;
    return 0;
}
EXPORT int test_core_content_mod(void) {
    u8 raw[64], sent[256];
    size_t sentSize;
    struct netbuf w = { .data = raw, .size = sizeof(raw) }, r;
    const char *why;
    fixture_rom_hash = 0x1122334455667788ull;fixture_campaign = 0;fixture_mod_on = 0;
    memset(&fixture_mod, 0, sizeof(fixture_mod));
    strcpy(fixture_mod.m.id, "tactical");strcpy(fixture_mod.m.title, "Tactical");strcpy(fixture_mod.m.version, "1.0.0");
    fixture_mod.m.kind = GEVR_MOD_CAMPAIGN;fixture_mod.m.coop = 1;
    for (int i = 0; i < 32; i++) fixture_mod.content[i] = (u8)(0xA0 + i);
    /* none on either side: both send the part (1), nothing differs */
    netbufStartWrite(&w);netContentWrite(&w);
    CHECK(!w.error && w.wp == 19);
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);
    /* a joiner without the host's mod; then one with a mod at a host without */
    fixture_mod_on = 1;strcpy(VrCampaignMod, fixture_mod.m.id);
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    netbufStartWrite(&w);netContentWrite(&w);
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == 0);   /* the same build */
    fixture_mod_on = 0;VrCampaignMod[0] = 0;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    /* another build of the same mod */
    fixture_mod_on = 1;strcpy(VrCampaignMod, fixture_mod.m.id);fixture_mod.content[3] ^= 1;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    fixture_mod.content[3] ^= 1;
    /* a mod on another cartridge: the mod is said, not the campaign nor its ROM */
    fixture_campaign = 1;fixture_rom_hash ^= 8;fixture_mod.content[0] ^= 1;
    netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
    fixture_campaign = 0;fixture_rom_hash ^= 8;fixture_mod.content[0] ^= 1;
    CHECK(strcmp(netContentPartName(NET_CONTENT_MOD), "mod") == 0);
    /* a content ID starting with 0 or 1 still reads as neither "none" nor "unknown" */
    {
        const gevrModInfo keep = fixture_mod;
        memset(fixture_mod.content, 0, 8);
        netbufStartWrite(&w);netContentWrite(&w);
        CHECK(!w.error && w.wp == 55);
        netbufStartReadData(&r, raw, w.wp);CHECK(!netContentDiffers(&r));
        fixture_mod.content[0] = 1;
        netbufStartReadData(&r, raw, w.wp);CHECK(netContentDiffers(&r) == NET_CONTENT_MOD);
        fixture_mod = keep;VrCampaignMod[0] = 0;
    }
    /* the host's word to the joiner it turns away, and what the joiner is told */
    sent_size = 0;netSendModRequired(&hit_peers[1]);
    CHECK(sent_size > 8 && sent_data[6] == NET_MSG_MOD_REQUIRED);
    sentSize = sent_size;memcpy(sent, sent_data, sentSize);
    fixture_mod_on = 0;   /* the joiner has none */
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_MOD));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "the mod Tactical 1.0.0") && strstr(why, "Mods page") && strstr(why, "beside START"));
    fixture_mod_on = 1;strcpy(fixture_mod.m.version, "0.9");   /* an older version of it */
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_MOD));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "Tactical 1.0.0, and yours is 0.9"));
    strcpy(fixture_mod.m.version, "1.0.0");   /* the same version, another build */
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_MOD));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "different build"));
    /* a host with none */
    fixture_mod_on = 0;sent_size = 0;netSendModRequired(&hit_peers[1]);
    sentSize = sent_size;memcpy(sent, sent_data, sentSize);
    fixture_mod_on = 1;
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_MOD));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "without a mod"));
    /* no word from the host: still refused, said plainly */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_CONTENT | NET_CONTENT_MOD));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "mod is not the same"));
    /* a hostile word: unprintable bytes become '?', and nothing runs past the packet */
    {
        u8 bad[64];
        struct netbuf b = { .data = bad, .size = sizeof(bad) };
        netbufStartWrite(&b);
        netbufWriteU32(&b, GEVR_NET_MAGIC);netbufWriteU16(&b, GEVR_NET_VERSION);netbufWriteU8(&b, NET_MSG_MOD_REQUIRED);netbufWriteU8(&b, 0);
        netbufWriteStr(&b, "evil");netbufWriteStr(&b, "Ta\x01" "ctical");   /* split: "\x01c" would be one escape */
        netbufWriteU16(&b, 40);netbufWriteData(&b, "1.0", 3);   /* a version longer than the packet */
        modRefusal((const char *)bad, b.wp);
        CHECK(strcmp(s_refusal_mod_title, "Ta?ctical") == 0 && !s_refusal_mod_known);
    }
    fixture_mod_on = 0;
    return 0;
}
/* A mod made for some play modes (docs/mod-system.md, Play modes): the host
 * turns away a joiner whose HELLO class it doesn't run with, naming the mod
 * first, and the joiner reads which mode it needs. */
EXPORT int test_core_mod_play_modes(void) {
    u8 sent[256];
    size_t sentSize;
    const char *why;
    fixture(0);
    fixture_mod_on = 0;
    memset(&fixture_mod, 0, sizeof(fixture_mod));
    strcpy(fixture_mod.m.id, "tactical");strcpy(fixture_mod.m.title, "Tactical");strcpy(fixture_mod.m.version, "1.0.0");
    fixture_mod.m.kind = GEVR_MOD_CAMPAIGN;fixture_mod.m.coop = 1;
    /* no mod, or one without "playModes" (both, and 0 reads as both): everyone joins */
    for (int c = 0; c <= NET_INPUT_TOUCH; c++) CHECK(netModPlayRefusal((uint8_t)c) == 0);
    fixture_mod_on = 1;
    for (int c = 0; c <= NET_INPUT_TOUCH; c++) CHECK(netModPlayRefusal((uint8_t)c) == 0);
    fixture_mod.m.playModes = GEVR_MOD_PLAY_ALL;
    for (int c = 0; c <= NET_INPUT_TOUCH; c++) CHECK(netModPlayRefusal((uint8_t)c) == 0);
    /* VR only: keyboard and mouse, a pad (a headset's flat screen too) and touch are turned away */
    fixture_mod.m.playModes = GEVR_MOD_PLAY_VR;
    CHECK(netModPlayRefusal(NET_INPUT_VR) == 0 && netModPlayRefusal(NET_INPUT_UNKNOWN) == 0);
    CHECK(netModPlayRefusal(NET_INPUT_MOUSE) == (NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    CHECK(netModPlayRefusal(NET_INPUT_PAD) == (NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    CHECK(netModPlayRefusal(NET_INPUT_TOUCH) == (NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    CHECK(netModPlayRefusal(7) == 0);   /* a class this build doesn't know: let in, as "VR players only" does */
    /* flat only */
    fixture_mod.m.playModes = GEVR_MOD_PLAY_FLAT;
    CHECK(netModPlayRefusal(NET_INPUT_VR) == (NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_FLAT));
    CHECK(netModPlayRefusal(NET_INPUT_PAD) == 0 && netModPlayRefusal(NET_INPUT_MOUSE) == 0 && netModPlayRefusal(NET_INPUT_UNKNOWN) == 0);
    /* the reason is none of the others' */
    CHECK((NET_DISCONNECT_MOD_PLAY & 0xFFFFFF00u) != NET_DISCONNECT_CAMPAIGN && (NET_DISCONNECT_MOD_PLAY & 0xFFFFFF00u) != NET_DISCONNECT_CONTENT);
    CHECK((NET_DISCONNECT_VR_ONLY & 0xFFFFFF00u) != NET_DISCONNECT_MOD_PLAY && (NET_DISCONNECT_HAND_RELOAD & 0xFFFFFF00u) != NET_DISCONNECT_MOD_PLAY);
    /* the joiner: the host named the mod first (NET_MSG_MOD_REQUIRED) */
    fixture_mod.m.playModes = GEVR_MOD_PLAY_VR;
    sent_size = 0;netSendModRequired(&hit_peers[1]);
    sentSize = sent_size;memcpy(sent, sent_data, sentSize);
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    why = netTakeJoinRefusal();
    /* this fixture builds flat (no headset): it says where to play it */
    CHECK(why && !strcmp(why, "Cannot join: this party's mod Tactical is for VR only. Join from a headset."));
    CHECK(s_state == NET_STATE_OFFLINE && !s_server_peer && !s_refusal_mod_known);
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    modRefusal((const char *)sent, sentSize);
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_FLAT));
    why = netTakeJoinRefusal();
    CHECK(why && !strcmp(why, "Cannot join: this party's mod Tactical is for flat screen only. Set Play mode to Flat screen to join."));
    /* no word from the host: its own copy of the mod names it (the content check matched it) */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    strcpy(fixture_mod.m.title, "Same Mod");
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "this party's mod Same Mod is for VR only."));
    fixture_mod_on = 0;
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(netClientContentRefused(&hit_peers[0], NET_DISCONNECT_MOD_PLAY | GEVR_MOD_PLAY_VR));
    why = netTakeJoinRefusal();
    CHECK(why && !strcmp(why, "Cannot join: this party's mod is for VR only. Join from a headset."));
    /* a reason with no mode bits isn't this one */
    fixture(0);s_local_slot = 2;s_host_slot = 0;s_state = NET_STATE_CONNECTING;s_server_peer = &hit_peers[0];
    CHECK(!netClientContentRefused(&hit_peers[0], NET_DISCONNECT_MOD_PLAY));
    s_server_peer = NULL;
    return 0;
}
/* Who plays flat: the host's count for the lobby list and the LAN beacon,
 * kept from each guest's HELLO and NET_MSG_INPUT_CLASS. */
static void inputClass(int slot,int value,size_t size) {
    u8 raw[2]={(u8)value,0};struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartReadData(&b,raw,size-8);netReceiveInputClass(&hit_peers[slot],slot,&b,size);
}
EXPORT int test_core_flat_count(void) {
    fixture(0);
    memset(s_client_input,NET_INPUT_UNKNOWN,sizeof(s_client_input));
    for(int i=1;i<4;i++){s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(uintptr_t)(1u<<i);}
    CHECK(netGetFlatPlayerCount()==0);   /* the host (unknown here) and three that said nothing */
    s_client_input[1]=NET_INPUT_MOUSE;s_client_input[2]=NET_INPUT_VR;s_client_input[3]=NET_INPUT_TOUCH;
    CHECK(netGetFlatPlayerCount()==2);
    inputClass(2,NET_INPUT_PAD,9);CHECK(s_client_input[2]==NET_INPUT_PAD && netGetFlatPlayerCount()==3);
    inputClass(1,NET_INPUT_VR,9);CHECK(netGetFlatPlayerCount()==2);
    /* not taken: the wrong size, a peer speaking for another slot, a class out of range */
    inputClass(3,NET_INPUT_VR,10);inputClass(3,NET_INPUT_VR,8);CHECK(s_client_input[3]==NET_INPUT_TOUCH);
    {u8 raw[1]={NET_INPUT_VR};struct netbuf b={.data=raw,.size=1};
     netbufStartReadData(&b,raw,1);netReceiveInputClass(&hit_peers[2],3,&b,9);}
    CHECK(s_client_input[3]==NET_INPUT_TOUCH);
    inputClass(3,7,9);CHECK(s_client_input[3]==NET_INPUT_TOUCH);
    /* a bot never counts; a dropped slot forgets its class */
    s_lobby_state.slots[3].is_bot=1;CHECK(netGetFlatPlayerCount()==1);
    s_lobby_state.slots[3].is_bot=0;
    netHostDropSlot(3,NULL);CHECK(s_client_input[3]==NET_INPUT_UNKNOWN && netGetFlatPlayerCount()==1);
    /* a client says its class again only when it changes */
    s_state=NET_STATE_CLIENT_LOBBY;s_local_slot=2;s_host_slot=0;s_server_peer=&hit_peers[0];s_host=(ENetHost*)1;
    s_sent_input=NET_INPUT_UNKNOWN;sent_size=0;netClientInputTick();CHECK(sent_size==0);
    s_sent_input=NET_INPUT_VR;netClientInputTick();
    CHECK(sent_size==9 && sent_data[6]==NET_MSG_INPUT_CLASS && sent_data[7]==2 && sent_data[8]==NET_INPUT_UNKNOWN);
    CHECK(s_sent_input==NET_INPUT_UNKNOWN);
    sent_size=0;netClientInputTick();CHECK(sent_size==0);
    /* the roster's table: the client keeps what the host sends, its own slot its own */
    memset(s_client_input,NET_INPUT_UNKNOWN,sizeof(s_client_input));
    {u8 raw[16]={GEVR_MAX_PLAYERS,NET_INPUT_VR,NET_INPUT_MOUSE,NET_INPUT_PAD,9,NET_INPUT_UNKNOWN,0,0,0};
     struct netbuf b={.data=raw,.size=sizeof(raw)};
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceiveInputClasses(&hit_peers[1],&b,9+GEVR_MAX_PLAYERS);
     CHECK(s_client_input[1]==NET_INPUT_UNKNOWN);   /* not from the host's peer */
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceiveInputClasses(&hit_peers[0],&b,8+GEVR_MAX_PLAYERS);
     CHECK(s_client_input[1]==NET_INPUT_UNKNOWN);   /* the wrong size */
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceiveInputClasses(&hit_peers[0],&b,9+GEVR_MAX_PLAYERS);}
    CHECK(netGetSlotInputClass(0)==NET_INPUT_VR && netGetSlotInputClass(1)==NET_INPUT_MOUSE);
    CHECK(netGetSlotInputClass(2)==NET_INPUT_UNKNOWN);   /* this player's own (unknown here), not the table's */
    CHECK(s_client_input[3]==NET_INPUT_UNKNOWN && netGetSlotInputClass(9)==NET_INPUT_UNKNOWN);
    /* the host sends the table when it changes, and again for a joiner */
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=0;s_server_peer=NULL;
    memset(s_client_input,NET_INPUT_UNKNOWN,sizeof(s_client_input));s_client_input[1]=NET_INPUT_TOUCH;
    s_input_table_resend=true;sent_size=0;netHostInputTableTick();
    CHECK(sent_size==9+GEVR_MAX_PLAYERS && sent_data[6]==NET_MSG_INPUT_CLASSES && sent_data[8]==GEVR_MAX_PLAYERS);
    CHECK(sent_data[9+1]==NET_INPUT_TOUCH && sent_data[9+2]==NET_INPUT_UNKNOWN);
    sent_size=0;netHostInputTableTick();CHECK(sent_size==0);
    s_client_input[2]=NET_INPUT_VR;netHostInputTableTick();CHECK(sent_size==9+GEVR_MAX_PLAYERS && sent_data[9+2]==NET_INPUT_VR);
    s_lobby_state.slots[1].is_bot=1;sent_size=0;netHostInputTableTick();CHECK(sent_data[9+1]==NET_INPUT_UNKNOWN);
    s_lobby_state.slots[1].is_bot=0;
    /* the platforms beside it (the roster's "Device"): sent when one changes */
    netHostInputTableTick();sent_size=0;netHostInputTableTick();CHECK(sent_size==0);
    s_client_platform[1]=NET_PLATFORM_PC;netHostInputTableTick();
    CHECK(sent_size==9+GEVR_MAX_PLAYERS && sent_data[6]==NET_MSG_PLATFORMS && sent_data[8]==GEVR_MAX_PLAYERS);
    CHECK(sent_data[9+1]==NET_PLATFORM_PC && sent_data[9+2]==NET_PLATFORM_UNKNOWN);
    sent_size=0;netHostInputTableTick();CHECK(sent_size==0);
    /* the device each slot shows: platform and input together, the input alone from an older build */
    CHECK(!strcmp(netGetSlotDeviceKey(1),"pc") && !strcmp(netGetSlotDeviceName(1),"PC"));   /* touch on a PC: flat */
    s_client_input[1]=NET_INPUT_VR;CHECK(!strcmp(netGetSlotDeviceKey(1),"pcvr") && !strcmp(netGetSlotDeviceName(1),"PC VR"));
    s_client_platform[2]=NET_PLATFORM_QUEST;s_client_input[2]=NET_INPUT_PAD;
    CHECK(!strcmp(netGetSlotDeviceKey(2),"quest-flat") && !strcmp(netGetSlotDeviceName(2),"Quest (flat)"));
    s_client_input[2]=NET_INPUT_VR;CHECK(!strcmp(netGetSlotDeviceKey(2),"quest"));
    s_client_platform[2]=NET_PLATFORM_VISIONOS;CHECK(!strcmp(netGetSlotDeviceName(2),"Vision Pro"));
    s_client_platform[2]=NET_PLATFORM_UNKNOWN;CHECK(!strcmp(netGetSlotDeviceKey(2),"vr"));
    s_client_input[2]=NET_INPUT_UNKNOWN;CHECK(!strcmp(netGetSlotDeviceKey(2),"") && !strcmp(netGetSlotDeviceName(2),""));
    s_lobby_state.slots[1].is_bot=1;CHECK(!strcmp(netGetSlotDeviceKey(1),""));s_lobby_state.slots[1].is_bot=0;
    CHECK(!strcmp(netGetSlotDeviceKey(9),"") && netGetSlotPlatform(-1)==NET_PLATFORM_UNKNOWN);
    /* the build the lobby service counts: the version without its "v" and commit */
    {char b[24];
     strcpy(s_slot_app_version[1],"v0.5.20 (5a3b786)");netGetSlotBuild(1,b,sizeof(b));CHECK(!strcmp(b,"0.5.20"));
     strcpy(s_slot_app_version[1],"v0.5.15-test.5 (abc)");netGetSlotBuild(1,b,sizeof(b));CHECK(!strcmp(b,"0.5.15-test.5"));
     strcpy(s_slot_app_version[1],"v0.5|20");netGetSlotBuild(1,b,sizeof(b));CHECK(!strcmp(b,""));
     strcpy(s_slot_app_version[1],"beta");netGetSlotBuild(1,b,sizeof(b));CHECK(!strcmp(b,""));
     s_slot_app_version[1][0]=0;netGetSlotBuild(1,b,sizeof(b));CHECK(!strcmp(b,""));}
    /* a client keeps the host's table, only from the host's peer and at its size */
    s_state=NET_STATE_CLIENT_LOBBY;s_local_slot=2;s_server_peer=&hit_peers[0];
    memset(s_client_platform,NET_PLATFORM_UNKNOWN,sizeof(s_client_platform));
    {u8 raw[16]={GEVR_MAX_PLAYERS,NET_PLATFORM_QUEST,NET_PLATFORM_TVOS,NET_PLATFORM_IOS,99,0,0,0,0};
     struct netbuf b={.data=raw,.size=sizeof(raw)};
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceivePlatforms(&hit_peers[1],&b,9+GEVR_MAX_PLAYERS);
     CHECK(s_client_platform[1]==NET_PLATFORM_UNKNOWN);   /* not from the host's peer */
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceivePlatforms(&hit_peers[0],&b,8+GEVR_MAX_PLAYERS);
     CHECK(s_client_platform[1]==NET_PLATFORM_UNKNOWN);   /* the wrong size */
     netbufStartReadData(&b,raw,1+GEVR_MAX_PLAYERS);netReceivePlatforms(&hit_peers[0],&b,9+GEVR_MAX_PLAYERS);}
    CHECK(s_client_platform[0]==NET_PLATFORM_QUEST && s_client_platform[1]==NET_PLATFORM_TVOS && s_client_platform[3]==NET_PLATFORM_UNKNOWN);
    CHECK(netGetSlotPlatform(1)==NET_PLATFORM_TVOS && !strcmp(netGetSlotDeviceName(1),"Apple TV"));
    CHECK(netGetSlotPlatform(2)==NET_PLATFORM_UNKNOWN);   /* this player's own (unknown here), not the table's */
    s_server_peer=NULL;
    s_host=NULL;
    return 0;
}
EXPORT int test_core_dedicated_warmup(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    for(int i=1;i<4;i++)s_lobby_state.slots[i].is_bot=1;
    CHECK(netGetHumanPlayerCount()==1);
    s_dedicated=true;
    CHECK(netGetHumanPlayerCount()==0 && netDedicatedSeat(0) && !netDedicatedSeat(1));
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netHostRoundTick(clock_us);CHECK(s_warmup_end_us);
    clock_us=s_warmup_end_us;netHostRoundTick(clock_us);
    CHECK(!s_start_requested && !s_next_round_at_us && !s_round_reset_loading);
    s_lobby_state.slots[2].is_bot=0;
    CHECK(netGetHumanPlayerCount()==1);
    /* requested, and (everyone ready) acted on in the same tick */
    netHostRoundTick(clock_us);CHECK(s_start_requested || s_next_round_at_us || s_round_reset_loading);
    s_dedicated=false;
    return 0;
}
EXPORT int test_core_warmup_lifecycle(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    s_lobby_state.slots[3].loaded=0;netHostRoundTick(clock_us);CHECK(!s_warmup_end_us);
    s_lobby_state.slots[3].loaded=1;netHostRoundTick(clock_us);
    CHECK(netWarmupSecondsLeft()==120 && !s_next_round_at_us);
    uint64_t end=s_warmup_end_us;clock_us=end-1;netHostRoundTick(clock_us);
    CHECK(netWarmupSecondsLeft()==1 && !s_next_round_at_us);
    s_lobby_state.slots[3].ready=0;clock_us=end;netHostRoundTick(clock_us);
    CHECK(s_start_requested && !s_next_round_at_us);
    s_lobby_state.slots[3].ready=1;netHostRoundTick(clock_us);
    CHECK(s_next_round_at_us==clock_us+10000000ull && !s_round_reset_loading);
    clock_us=s_next_round_at_us;netHostRoundTick(clock_us);
    CHECK(s_round_reset_loading && s_start_after_load && s_phase==NET_PHASE_WARMUP);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(s_phase==NET_PHASE_IN_PROGRESS && !s_round_reset_loading && !s_warmup_end_us);
    g_playerPlayerData[1].kill_counts[2]=5;netHostRoundEnded();
    CHECK(s_match_ended && !s_lobby_state.slots[1].ready && s_start_requested);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].ready=1;
    uint32_t epoch=s_round.world_epoch;netHostContinue();
    CHECK(s_round_reset_loading && !s_start_after_load && s_phase==NET_PHASE_WARMUP);
    CHECK(s_round.world_epoch==epoch+1 && !s_match_ended && !s_next_round_at_us);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(netWarmupSecondsLeft()==120);
    /* Host can shorten the next warmup, with exactly ten seconds' notice. */
    netHostStartRoundNow();CHECK(s_next_round_at_us==clock_us+10000000ull);
    netHostReturnToLobby();CHECK(!s_next_round_at_us && !s_start_requested && !s_warmup_end_us);
    clock_us+=180000000ull;netHostRoundTick(clock_us);CHECK(!s_next_round_at_us);
    /* A lone host never auto-starts a match. */
    for(int i=1;i<4;i++)s_lobby_state.slots[i].connected=0;
    s_warmup_started=false;netHostRoundTick(clock_us);clock_us+=120000000ull;netHostRoundTick(clock_us);
    CHECK(!s_next_round_at_us && s_phase==NET_PHASE_WARMUP);
    return 0;
}
EXPORT int test_core_warmup_join_and_votes(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    s_lobby_state.slots[3].connected=0;netReadyProgress();
    netHostStartRoundNow();CHECK(s_next_round_at_us);
    s_lobby_state.slots[3].connected=1;s_lobby_state.slots[3].ready=0;s_lobby_state.slots[3].loaded=0;
    netHostRoundTick(clock_us);CHECK(!s_next_round_at_us && s_start_requested);
    CHECK(netLobbySlotConnected(3) && !netSlotOccupied(3));
    s_lobby_state.slots[3].ready=1;netHostRoundTick(clock_us);CHECK(!s_next_round_at_us);
    s_lobby_state.slots[3].loaded=1;netHostRoundTick(clock_us);CHECK(s_next_round_at_us==clock_us+10000000ull);
    netHostReturnToLobby();CHECK(!s_next_round_at_us);
    /* A voted map is available during warmup, rather than loading only at
     * the end of the countdown and bypassing the next warmup entirely. */
    s_lobby_state.config.next_round=NET_NEXT_VOTE;netClearVotes(-1);
    int choice=netStageIndexOf(31);CHECK(choice>=0 && netStageEligible(choice));
    for(int i=0;i<4;i++){s_vote[0][i]=choice;s_vote[1][i]=4;}
    netHostStartRoundNow();
    CHECK(s_round.config.stage==31 && s_round.config.weapon_set==4);
    CHECK(s_phase==NET_PHASE_WARMUP && s_round_reset_loading && !s_start_after_load && !s_next_round_at_us);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(netWarmupSecondsLeft()==120);
    netHostStartRoundNow();CHECK(s_next_round_at_us==clock_us+10000000ull);
    return 0;
}
/*
 * The in-match Multiplayer Options folder (mpmenu.c) opens by itself after the
 * host's RETURN TO LOBBY: cancelling a start is not one, the reload is; the
 * vote it opens on, and START's word for changes the warmup has yet to load.
 */
static void roundNoticePacket(ENetPeer*peer,unsigned flags,uint32_t ms,int length);
EXPORT int test_core_lobby_returns(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();
    unsigned before=netLobbyReturnCount();
    CHECK(!netWarmupSettingsPending());
    gevrNetConfigSet(CFG_GAME_LENGTH,(gevrNetConfigGet(CFG_GAME_LENGTH)+1)%4);CHECK(netWarmupSettingsPending());
    netLatchRoundSettings();CHECK(!netWarmupSettingsPending());
    for(int i=0;i<4;i++)s_lobby_state.slots[i].ready=1;   /* the change un-readied them */
    netHostStartRoundNow();CHECK(s_next_round_at_us);
    netHostReturnToLobby();CHECK(!s_next_round_at_us && netLobbyReturnCount()==before);   /* a start cancelled */
    s_host=(ENetHost*)1;s_client_peers[1]=&hit_peers[1];sent_size=0;
    netHostReturnToLobby();CHECK(netLobbyReturnCount()==before+1 && s_round_reset_loading && !s_start_after_load);
    /* the reset's round notice (its last packet) says it is a return (NET_NOTICE_LOBBY), the next one does not */
    CHECK(sent_size==13 && sent_data[6]==NET_MSG_ROUND_NOTICE && (sent_data[8]&NET_NOTICE_LOBBY));
    sent_size=0;netBroadcastRoundNotice();CHECK(sent_size==13 && !(sent_data[8]&NET_NOTICE_LOBBY) && !s_notice_lobby);
    s_host=NULL;s_client_peers[1]=NULL;
    /* a client counts the notices that say so, and nothing else */
    s_server_peer=&hit_peers[0];s_local_slot=3;before=netLobbyReturnCount();
    roundNoticePacket(s_server_peer,NET_NOTICE_WARMUP,10000,5);CHECK(netLobbyReturnCount()==before);
    roundNoticePacket(s_server_peer,NET_NOTICE_LOBBY,0,5);CHECK(netLobbyReturnCount()==before+1);
    roundNoticePacket(s_server_peer,NET_NOTICE_LOBBY|16,0,5);CHECK(netLobbyReturnCount()==before+1);
    roundNoticePacket(&hit_peers[1],NET_NOTICE_LOBBY,0,5);CHECK(netLobbyReturnCount()==before+1);
    s_local_slot=0;s_server_peer=NULL;
    CHECK(!netWarmupSettingsPending());   /* loading */
    s_lobby_state.config.next_round=NET_NEXT_SHUFFLE;s_vote_requested=true;CHECK(!netVoteRequested());
    s_lobby_state.config.next_round=NET_NEXT_VOTE;CHECK(netVoteRequested());
    s_vote_requested=false;CHECK(!netVoteRequested());
    return 0;
}
static void roundNoticePacket(ENetPeer*peer,unsigned flags,uint32_t ms,int length) {
    u8 raw[6];struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&b);netbufWriteU8(&b,flags);netbufWriteU32(&b,ms);netbufWriteU8(&b,0);
    netbufStartReadData(&b,raw,length);netReceiveRoundNotice(peer,&b,8+length);
}
/* The pre-match lobby (docs/match-lobby.md): launch into it, START to the map, back after the match */
EXPORT int test_core_match_lobby(void) {
    fixture(0);s_lobby_state.config.lobby=1;s_lobby_state.config.warmup=NET_WARMUP_RULE_OFF;
    CHECK(netLobbyHostLaunchMatch());
    CHECK(s_round.lobby && netInMatchLobby() && netRoundLoadStage()==LEVELID_TITLE && s_phase==NET_PHASE_WARMUP);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(s_warmup_started && !s_warmup_end_us && s_lobby_open);   /* no clock: the host's START */
    /* a change waits for START (there is no warmup to load it into) */
    gevrNetConfigSet(CFG_GAME_LENGTH,(gevrNetConfigGet(CFG_GAME_LENGTH)+1)%4);CHECK(!netWarmupSettingsPending());
    for(int i=0;i<4;i++)s_lobby_state.slots[i].ready=1;
    int humans=0;s_lobby_state.slots[2].ready=0;
    CHECK(netLobbyReadyCount(&humans)==3 && humans==4);   /* the host's START is its READY */
    s_lobby_state.slots[2].ready=1;
    /* START: the lobby's short countdown, then the map, the match under way once loaded */
    netHostStartRoundNow();
    CHECK(s_next_round_at_us==clock_us+NET_LOBBY_COUNTDOWN_SECONDS*1000000ull && s_round.lobby);
    clock_us=s_next_round_at_us;netHostRoundTick(clock_us);
    CHECK(!s_round.lobby && !netInMatchLobby() && s_round_reset_loading && s_start_after_load);
    CHECK(netRoundLoadStage()==(int)netStageLevelId(34) && s_round.config.game_length==s_lobby_state.config.game_length);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(!s_round_reset_loading);
    /* the match's end, its results, then everyone back to the lobby, the vote going on there */
    s_phase=NET_PHASE_IN_PROGRESS;s_lobby_state.config.next_round=NET_NEXT_VOTE;
    netHostRoundEnded();CHECK(s_match_ended);
    unsigned returns=netLobbyReturnCount();
    netHostContinue();
    CHECK(s_round.lobby && s_round_reset_loading && !s_match_ended && s_vote_requested && netLobbyReturnCount()==returns+1);
    CHECK(netRoundLoadStage()==LEVELID_TITLE);
    /* Shuffle turns as the lobby is entered, so the lobby shows the next map */
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    s_round_reset_loading=false;s_phase=NET_PHASE_IN_PROGRESS;s_round.lobby=0;s_match_ended=false;
    s_lobby_state.config.next_round=NET_NEXT_SHUFFLE;VrMpFavStages=0;
    netHostRoundEnded();netHostContinue();
    CHECK(s_round.lobby && !s_vote_requested);
    /* the Warmup rule: START from the lobby loads the map into its practice, on its clock */
    for(int i=0;i<4;i++){s_lobby_state.slots[i].loaded=1;s_lobby_state.slots[i].ready=1;}
    s_round_reset_loading=false;s_lobby_state.config.warmup=NET_WARMUP_RULE_30;
    netHostStartRoundNow();CHECK(s_next_round_at_us);
    clock_us=s_next_round_at_us;netHostRoundTick(clock_us);
    CHECK(!s_round.lobby && s_round_reset_loading && !s_start_after_load);
    for(int i=0;i<4;i++)s_lobby_state.slots[i].loaded=1;
    netReadyProgress();CHECK(!s_round_reset_loading && netWarmupSecondsLeft()==30);
    /* RETURN TO LOBBY from the practice */
    CHECK(netHostCanEnterLobby());
    netHostReturnToLobby();CHECK(s_round.lobby && s_round_reset_loading);
    /* alone in the lobby, START practices on the map */
    s_round_reset_loading=false;
    for(int i=1;i<4;i++)s_lobby_state.slots[i].connected=0;
    netHostStartRoundNow();CHECK(!s_round.lobby && s_round_reset_loading && !s_start_after_load);
    for(int i=1;i<4;i++)s_lobby_state.slots[i].connected=1;
    /* the rule off: RETURN TO LOBBY is the old warmup, and a dedicated server left empty restarts it */
    s_round_reset_loading=false;s_lobby_state.config.lobby=0;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(!netHostCanEnterLobby());
    netHostReturnToLobby();CHECK(!s_round.lobby && s_round_reset_loading);
    s_round_reset_loading=false;s_lobby_state.config.lobby=1;s_phase=NET_PHASE_IN_PROGRESS;
    netHostIdleReset();CHECK(s_round.lobby);
    /* the round settings carry the lobby byte; one past 1, or a lobby outside deathmatch, is refused */
    {
        u8 raw[256];struct netbuf b={.data=raw,.size=sizeof(raw)};NetRoundSettings r;
        netbufStartWrite(&b);netWriteRoundSettings(&b);size_t n=b.wp;
        netbufStartReadData(&b,raw,n);CHECK(netReadRoundSettings(&b,&r) && r.lobby==1);
        raw[n-1]=2;netbufStartReadData(&b,raw,n);CHECK(!netReadRoundSettings(&b,&r));
        raw[n-1]=0;netbufStartReadData(&b,raw,n);CHECK(netReadRoundSettings(&b,&r) && r.lobby==0);
    }
    /* the rules ride the config: bad values refused, the setter takes the good ones */
    {
        NetMatchConfig c=s_lobby_state.config;c.warmup=NET_WARMUP_RULE_COUNT;CHECK(!netValidConfig(&c));
        c.warmup=0;c.lobby=2;CHECK(!netValidConfig(&c));
        gevrNetConfigSet(CFG_WARMUP,NET_WARMUP_RULE_120);CHECK(gevrNetConfigGet(CFG_WARMUP)==NET_WARMUP_RULE_120 && VrMpWarmup==3);
        gevrNetConfigSet(CFG_LOBBY,0);CHECK(!gevrNetConfigGet(CFG_LOBBY) && !VrMpLobby && !netLobbyRuleOn());
        gevrNetConfigSet(CFG_WARMUP,NET_WARMUP_RULE_COUNT);CHECK(gevrNetConfigGet(CFG_WARMUP)==NET_WARMUP_RULE_120);
    }
    return 0;
}
/* Practice (net_core.c): the Host page's saved choices as a deathmatch with Fixed bots, no lobby or
 * warmup, its own Cheats; the Host page's player count, bots, lobby, warmup and rules never
 * written by it; every next round straight into play */
static int practiceChecks(void) {
    fixture(0);
    VrMpMode=NET_MODE_COOP;VrMpMaxPlayers=6;VrMpBotMode=NET_BOT_FILL;VrMpBotCount=4;VrMpLobby=1;VrMpWarmup=NET_WARMUP_RULE_30;
    VrMpFunFlags=NET_FUN_DK;VrPracticeCheats=NET_FUN_NO_RADAR|NET_PRACTICE_TURBO;VrMpScenario=0;VrMpStage=34;
    NetMatchConfig c=netPracticeConfig();
    CHECK(c.mode==NET_MODE_DEATHMATCH && c.bot_mode==NET_BOT_FIXED && c.bot_count==4 && c.max_players==5);
    CHECK(!c.lobby && c.warmup==NET_WARMUP_RULE_OFF && !c.spectators && VrMpMode==NET_MODE_COOP);
    CHECK((c.fun_flags&NET_FUN_NO_RADAR) && !(c.fun_flags&NET_FUN_DK) && netValidConfig(&c));   /* its Cheats, not the host's */
    CHECK(netPracticeBotCount(&c)==4 && netPracticeValue(CFG_BOT_COUNT)==4 && netPracticeValue(CFG_STAGE)==netStageIndexOf(34));
    /* the bots step 1..7 round; a team scenario's size caps them */
    for(int i=0;i<3;i++) CHECK(netPracticeStep(CFG_BOT_COUNT,1));
    CHECK(VrMpBotCount==7 && netPracticeStep(CFG_BOT_COUNT,1) && VrMpBotCount==1 && netPracticeStep(CFG_BOT_COUNT,-1) && VrMpBotCount==7);
    VrMpScenario=5;c=netPracticeConfig();CHECK(netPracticeBotCount(&c)==netConfigMaxPlayers(&c)-1);
    /* a scenario takes its own weapons: The Man With The Golden Gun's are fixed */
    VrMpScenario=2;CHECK(netPracticeStep(CFG_SCENARIO,1) && VrMpScenario==3 && VrMpWeaponSet==13 && !netPracticeStep(CFG_WEAPON_SET,1));
    VrMpScenario=0;
    /* the Cheats page toggles its own bits only */
    netPracticeToggleCheat(NET_FUN_PAINTBALL);CHECK(netPracticeCheat(NET_FUN_PAINTBALL) && netPracticeCheat(NET_PRACTICE_TURBO));
    netPracticeToggleCheat(NET_FUN_PAINTBALL);CHECK(!netPracticeCheat(NET_FUN_PAINTBALL) && VrMpFunFlags==NET_FUN_DK);
    /* hosting it: the pause window's changes keep the Host page's own, its rules go to the Cheats */
    s_practice=true;c=netPracticeConfig();
    for(int i=1;i<GEVR_MAX_PLAYERS;i++)memset(&s_lobby_state.slots[i],0,sizeof(s_lobby_state.slots[i]));   /* the host alone, as Practice is */
    netLobbySetConfig(&c);CHECK(s_lobby_state.config.bot_mode==NET_BOT_FIXED && !s_lobby_state.config.lobby);
    { int bots=0;for(int i=0;i<GEVR_MAX_PLAYERS;i++)bots+=netSlotIsBot(i);CHECK(bots==VrMpBotCount && bots==7 && netGetContenderCount()==8); }
    CHECK(netPracticeTurbo());
    gevrNetConfigSet(CFG_GAME_LENGTH,(gevrNetConfigGet(CFG_GAME_LENGTH)+1)%4);
    CHECK(VrMpMaxPlayers==6 && VrMpBotMode==NET_BOT_FILL && VrMpLobby==1 && VrMpWarmup==NET_WARMUP_RULE_30);
    gevrNetConfigSet(CFG_FUN_FLAGS,NET_FUN_PAINTBALL);
    CHECK(VrMpFunFlags==NET_FUN_DK && VrPracticeCheats==(NET_FUN_PAINTBALL|NET_PRACTICE_TURBO));
    /* every next round loads straight into play: Restart match, and the match's end */
    for(int i=0;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].ready=1;
    CHECK(netLobbyHostLaunchMatch());
    for(int i=0;i<GEVR_MAX_PLAYERS;i++)s_lobby_state.slots[i].loaded=1;   /* the map loaded */
    s_phase=NET_PHASE_IN_PROGRESS;s_round_reset_loading=false;
    netHostStartRoundNow();
    CHECK(s_round_reset_loading && s_start_after_load && !s_next_round_at_us && !s_round.lobby);
    s_round_reset_loading=false;s_phase=NET_PHASE_IN_PROGRESS;
    /* loaded, and READY (in Practice the host is the only human: no READY to wait for) */
    for(int i=0;i<GEVR_MAX_PLAYERS;i++){s_lobby_state.slots[i].loaded=1;s_lobby_state.slots[i].ready=1;}
    netHostRoundEnded();CHECK(s_match_ended);netHostContinue();
    CHECK(s_round_reset_loading && s_start_after_load && !s_next_round_at_us && !s_match_ended);
    s_practice=false;CHECK(!netPracticeTurbo());
    return 0;
}
EXPORT int test_core_practice(void) {
    /* the settings and Practice as they were, whatever line failed (the next tests share them) */
    const int mode=VrMpMode,maxp=VrMpMaxPlayers,botMode=VrMpBotMode,botCount=VrMpBotCount,lobby=VrMpLobby,warmup=VrMpWarmup,
              fun=VrMpFunFlags,scenario=VrMpScenario,weapons=VrMpWeaponSet,stage=VrMpStage,cheats=VrPracticeCheats;
    const int r=practiceChecks();
    s_practice=false;
    VrMpMode=mode;VrMpMaxPlayers=maxp;VrMpBotMode=botMode;VrMpBotCount=botCount;VrMpLobby=lobby;VrMpWarmup=warmup;
    VrMpFunFlags=fun;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpStage=stage;VrPracticeCheats=cheats;
    return r;
}
/* Gun Game (net_rules.h, net_match.c): its own weapons (nothing on the pads) and the time
 * limits only, every weapons choice refused; a player's gun is their points' rung,
 * clamped to the ladder, the Golden Gun last, and nothing else in the loadout */
EXPORT int test_core_gun_game(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=NET_SCENARIO_ODDJOB_HATS;VrMpWeaponSet=4;VrMpLength=5;VrMpStage=34;
    /* the Practice page: back from Oddjob Hats, its set, a points length back to 10 minutes */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_GUN_GAME && !strcmp(netScenarioName(VrMpScenario),"Gun Game"));
    CHECK(VrMpWeaponSet==0 && VrMpLength==2 && !netPracticeStep(CFG_WEAPON_SET,1));
    VrMpLength=3;CHECK(netPracticeStep(CFG_GAME_LENGTH,1) && VrMpLength==0);
    /* the host's setter: the same */
    gevrNetConfigSet(CFG_GAME_LENGTH,5);gevrNetConfigSet(CFG_WEAPON_SET,4);
    gevrNetConfigSet(CFG_SCENARIO,NET_SCENARIO_GUN_GAME);
    CHECK(s_lobby_state.config.scenario==NET_SCENARIO_GUN_GAME && s_lobby_state.config.weapon_set==0 && s_lobby_state.config.game_length==2);
    gevrNetConfigSet(CFG_WEAPON_SET,4);CHECK(s_lobby_state.config.weapon_set==0);
    /* in the round: the rung's gun */
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;s_round.lobby=0;
    CHECK(netGunGameActive() && netGunGameRungs()==12);
    fixture_points[1]=0;CHECK(netActiveLoadoutItem(1,0)==ITEM_FNP90 && !netActiveLoadoutItem(1,1));
    fixture_points[1]=3;CHECK(netActiveLoadoutItem(1,0)==ITEM_UZI && netGunGameRung(1)==3);
    fixture_points[1]=-2;CHECK(netActiveLoadoutItem(1,0)==ITEM_FNP90);   /* suicides below the first gun */
    fixture_points[1]=11;CHECK(netActiveLoadoutItem(1,0)==ITEM_GOLDENGUN);
    fixture_points[1]=40;CHECK(netActiveLoadoutItem(1,0)==ITEM_GOLDENGUN);
    /* another scenario: no gun of its own (no loadouts in this match) */
    s_round.config.scenario=0;CHECK(!netGunGameActive() && !netActiveLoadoutItem(1,0));
    s_round.config.scenario=NET_SCENARIO_GUN_GAME;s_round.lobby=1;CHECK(!netGunGameActive());   /* the pre-match lobby */
    memset(fixture_points,0,sizeof(fixture_points));
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;
    return 0;
}
/* Oddjob Hats (net_rules.h): the game's Normal with the throwing knives, every weapons
 * choice refused, any length; in the round only (not its pre-match lobby, not another
 * scenario) its knives draw as the hat (netOddjobHatsActive, gevr_oddjobhat.c) */
EXPORT int test_core_oddjob_hats(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage,cheats=VrPracticeCheats;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpWeaponSet=4;VrMpLength=5;VrMpStage=34;VrPracticeCheats=0;
    /* the Practice page: before Catch Oddjob, Capture the flag and Search and destroy, the scenarios' last; the knives, the length kept */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_SND);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CTF);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CATCH_ODDJOB);
    VrMpLength=5;VrMpWeaponSet=4;
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_ODDJOB_HATS && !strcmp(netScenarioName(VrMpScenario),"Oddjob Hats"));
    CHECK(VrMpWeaponSet==NET_WEAPON_SET_KNIVES && !strcmp(netWeaponSetName(VrMpWeaponSet),"Throwing Knives"));
    CHECK(VrMpLength==5 && !netPracticeStep(CFG_WEAPON_SET,1) && netScenarioLengthCount(NET_SCENARIO_ODDJOB_HATS)==7);
    CHECK(netGameScenario(NET_SCENARIO_ODDJOB_HATS)==0 && !netScenarioHasTeams(NET_SCENARIO_ODDJOB_HATS));
    CHECK(!netScenarioWatchable(NET_SCENARIO_ODDJOB_HATS));
    /* the host's setter: the same */
    gevrNetConfigSet(CFG_WEAPON_SET,4);gevrNetConfigSet(CFG_SCENARIO,NET_SCENARIO_ODDJOB_HATS);
    CHECK(s_lobby_state.config.scenario==NET_SCENARIO_ODDJOB_HATS && s_lobby_state.config.weapon_set==NET_WEAPON_SET_KNIVES);
    gevrNetConfigSet(CFG_WEAPON_SET,4);CHECK(s_lobby_state.config.weapon_set==NET_WEAPON_SET_KNIVES);
    /* in the round: the hats, each spawn holding one (a loadout of the knives alone); no Gun Game */
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;s_round.lobby=0;
    CHECK(netOddjobHatsActive() && !netGunGameActive());
    CHECK(netActiveLoadoutItem(1,0)==ITEM_THROWKNIFE && !netActiveLoadoutItem(1,1) && !netActiveLoadoutItem(GEVR_MAX_PLAYERS,0));
    s_round.lobby=1;CHECK(!netOddjobHatsActive());   /* the pre-match lobby */
    s_round.lobby=0;s_round.config.scenario=0;CHECK(!netOddjobHatsActive());
    s_round.config.scenario=NET_SCENARIO_ODDJOB_HATS;s_round.config.mode=NET_MODE_COOP;CHECK(!netOddjobHatsActive());
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;VrPracticeCheats=cheats;
    return 0;
}
/* Catch Oddjob (net_rules.h): the rules, the host's rounds, and its message read by a client */
EXPORT int test_core_catch_oddjob(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage,cheats=VrPracticeCheats;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpWeaponSet=4;VrMpLength=5;VrMpStage=34;VrPracticeCheats=0;
    /* the Practice page: before Capture the flag and Search and destroy, the scenarios' last; the host's weapons, time limits only */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_SND);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CTF);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CATCH_ODDJOB && !strcmp(netScenarioName(VrMpScenario),"Catch Oddjob"));
    CHECK(VrMpWeaponSet==4 && netPracticeStep(CFG_WEAPON_SET,1) && VrMpWeaponSet!=4);
    CHECK(netScenarioLengthCount(NET_SCENARIO_CATCH_ODDJOB)==4 && VrMpLength<4);
    CHECK(netGameScenario(NET_SCENARIO_CATCH_ODDJOB)==0 && !netScenarioHasTeams(NET_SCENARIO_CATCH_ODDJOB));
    CHECK(!netScenarioWatchable(NET_SCENARIO_CATCH_ODDJOB) && netScenarioWeaponSet(NET_SCENARIO_CATCH_ODDJOB)<0);
    /* the next Oddjob: after the last, in slot order, round the end; none with fewer than two */
    CHECK(netCatchNextOddjob(-1,0x0b,8)==0 && netCatchNextOddjob(0,0x0b,8)==1 && netCatchNextOddjob(1,0x0b,8)==3);
    CHECK(netCatchNextOddjob(3,0x0b,8)==0 && netCatchNextOddjob(5,0x0b,8)==0 && netCatchNextOddjob(7,0x81,8)==0);
    CHECK(netCatchNextOddjob(2,0x04,8)==NET_CATCH_NONE && netCatchNextOddjob(-1,0,8)==NET_CATCH_NONE);
    /* who hurts whom: only Oddjob is hurt, by a hunter or the world, after his head start */
    CHECK(netCatchDamageAllowed(2,1,2,0) && !netCatchDamageAllowed(2,1,2,1) && !netCatchDamageAllowed(2,2,1,0));
    CHECK(!netCatchDamageAllowed(2,1,3,0) && !netCatchDamageAllowed(2,2,2,0) && netCatchDamageAllowed(2,-1,3,0));
    CHECK(netCatchDamageAllowed(2,-1,2,0) && !netCatchDamageAllowed(2,-1,2,1) && netCatchDamageAllowed(NET_CATCH_NONE,1,3,0));
    /* the match: no round in its warmup; the host's first */
    gevrNetConfigSet(CFG_SCENARIO,NET_SCENARIO_CATCH_ODDJOB);
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;s_round.lobby=0;s_phase=NET_PHASE_WARMUP;
    netCatchReset();
    CHECK(netCatchScenario() && !netCatchPlaying() && netCatchOddjob()==NET_CATCH_NONE && !netGunGameActive());
    CHECK(netDamageAllowed(1,3));   /* no round: the deathmatch's rule */
    netTransitionRoundPhase(NET_PHASE_IN_PROGRESS);CHECK(netCatchPlaying());
    static ENetHost catch_host;ENetPeer client={0};s_host=&catch_host;s_client_peers[2]=&client;
    sent_size=0;netCatchHostRound(2,NET_CATCH_RESULT_NONE,-1);
    CHECK(netCatchOddjob()==2 && netCatchRound()==1 && netCatchHeadStart() && netCatchMsLeft()==(int)NET_CATCH_ROUND_MS);
    CHECK(sent_size==8+5+4+GEVR_MAX_PLAYERS && sent_data[6]==NET_MSG_CATCH_STATE);
    /* the head start: nobody hurts him; then only the hunters; he hurts nobody */
    CHECK(!netDamageAllowed(1,2) && !netDamageAllowed(1,3) && !netDamageAllowed(2,1));
    clock_us+=NET_CATCH_HEAD_START_MS*1000ull;
    CHECK(!netCatchHeadStart() && netDamageAllowed(1,2) && !netDamageAllowed(1,3) && !netDamageAllowed(2,1) && netDamageAllowed(-1,3));
    /* his body is Oddjob's, his hands empty; the bots hunt him alone */
    s_lobby_state.slots[1].chr_id=4;s_lobby_state.slots[2].chr_id=5;
    CHECK(gevrNetSlotChr(2)==10 && gevrNetSlotChr(1)==4 && !netActiveLoadoutItem(2,0));
    CHECK(gevrNetBotFoes(1,2) && gevrNetBotFoes(2,1) && !gevrNetBotFoes(1,3));
    /* the clock runs out: an escape, his point; the next round's Oddjob */
    clock_us+=(NET_CATCH_ROUND_MS-NET_CATCH_HEAD_START_MS)*1000ull;CHECK(netCatchMsLeft()==0);
    netCatchHostRound(3,NET_CATCH_RESULT_ESCAPED,-1);
    int catcher=0;
    CHECK(netCatchOddjob()==3 && netCatchRound()==2 && netCatchEscapes(2)==1 && !netCatchEscapes(3));
    CHECK(netCatchResult(&catcher)==NET_CATCH_RESULT_ESCAPED && catcher==-1 && gevrNetSlotChr(2)==5);
    clock_us+=7000000;netCatchHostRound(0,NET_CATCH_RESULT_CAUGHT,1);
    CHECK(netCatchResult(&catcher)==NET_CATCH_RESULT_CAUGHT && catcher==1 && netCatchEscapes(3)==0 && netCatchRound()==3);
    /* the host's message, read on a client: the same round, its clock from the milliseconds left */
    clock_us+=10000000;netCatchHostKeepSending();CHECK(sent_data[6]==NET_MSG_CATCH_STATE);
    unsigned char wire[64];const size_t wire_size=sent_size;memcpy(wire,sent_data,wire_size);
    netCatchReset();s_local_slot=2;s_server_peer=&client;CHECK(!netIsHost());
    struct netbuf b;netbufStartReadData(&b,wire+8,wire_size-8);netCatchReceive(&client,&b);
    CHECK(netCatchOddjob()==0 && netCatchRound()==3 && netCatchEscapes(2)==1);
    CHECK(netCatchMsLeft()==(int)NET_CATCH_ROUND_MS-10000 && !netCatchHeadStart());
    CHECK(netCatchResult(&catcher)==NET_CATCH_RESULT_CAUGHT && catcher==1);
    /* a short or bad message changes nothing; nor does one from a peer not the host */
    wire[8+2]=GEVR_MAX_PLAYERS;netbufStartReadData(&b,wire+8,wire_size-8);netCatchReceive(&client,&b);CHECK(netCatchOddjob()==0);
    wire[8+2]=1;netbufStartReadData(&b,wire+8,wire_size-9);netCatchReceive(&client,&b);CHECK(netCatchOddjob()==0);
    ENetPeer other={0};netbufStartReadData(&b,wire+8,wire_size-8);netCatchReceive(&other,&b);CHECK(netCatchOddjob()==0);
    /* the next match phase starts afresh; out of the scenario nothing is Oddjob */
    s_server_peer=NULL;s_local_slot=0;
    netTransitionRoundPhase(NET_PHASE_WARMUP);CHECK(netCatchOddjob()==NET_CATCH_NONE && netCatchRound()==0);
    netCatchHostRound(1,NET_CATCH_RESULT_NONE,-1);s_round.config.scenario=0;
    CHECK(!netCatchScenario() && netCatchOddjob()==NET_CATCH_NONE && !netCatchEscapes(1) && gevrNetSlotChr(1)==4);
    s_host=NULL;s_client_peers[2]=NULL;
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;VrPracticeCheats=cheats;
    return 0;
}
/* Capture the flag (net_ctf.h): the rules' steps, the sides' sizes, the host's message read by a client */
static NetCtfPlayer ctf_at(int team, float x, float y, float z) {
    NetCtfPlayer p; memset(&p,0,sizeof(p)); p.in=1; p.team=(uint8_t)team; p.pos[0]=x; p.pos[1]=y; p.pos[2]=z; return p;
}
EXPORT int test_core_ctf(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage,cheats=VrPracticeCheats;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpWeaponSet=4;VrMpLength=0;VrMpStage=27;VrPracticeCheats=0;
    /* the Practice page: before Search and destroy, the scenarios' last; teams, a deathmatch's lengths */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_SND);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CTF && !strcmp(netScenarioName(VrMpScenario),"Capture the Flag"));
    CHECK(netScenarioHasTeams(NET_SCENARIO_CTF) && !netScenarioFixedTeams(NET_SCENARIO_CTF) && netGameScenario(NET_SCENARIO_CTF)==5);
    /* the sides: the host's count halved, red the odd one; a side of one is enough */
    CHECK(netTeamCapacity(NET_SCENARIO_CTF,5,0)==3 && netTeamCapacity(NET_SCENARIO_CTF,5,1)==2);
    CHECK(netTeamCapacity(NET_SCENARIO_CTF,8,0)==4 && netTeamCapacity(NET_SCENARIO_CTF,8,1)==4);
    CHECK(netTeamCapacity(NET_SCENARIO_CTF,1,0)==1 && netTeamCapacity(NET_SCENARIO_CTF,12,1)==4);
    CHECK(netTeamRequiredPlayers(NET_SCENARIO_CTF,6)==6 && netTeamRequiredPlayers(NET_SCENARIO_CTF,2)==2);

    /* the rules alone */
    NetCtfState s; netCtfClear(&s);
    const float red[3]={0,100,0}, blue[3]={5000,100,0};
    NetCtfPlayer p[4]={ctf_at(0,2500,100,0),ctf_at(1,2500,100,500),ctf_at(0,2500,100,900),ctf_at(1,2500,100,1300)};
    CHECK(!netCtfStep(&s,p,4,16));   /* no bases: nothing */
    netCtfSetBases(&s,red,blue);
    CHECK(s.bases && s.flag[0].state==NET_CTF_HOME && s.flag[1].pos[0]==5000 && netCtfValid(&s));
    CHECK(!netCtfStep(&s,p,4,16) && s.seq==0);
    /* a touch from below (another floor) or a step away takes nothing; a touch takes it */
    p[0]=ctf_at(0,5000,-200,0);CHECK(!netCtfStep(&s,p,4,16));
    p[0]=ctf_at(0,5130,100,0);CHECK(!netCtfStep(&s,p,4,16));
    p[0]=ctf_at(0,5100,150,50);CHECK(netCtfStep(&s,p,4,16));
    CHECK(s.flag[1].state==NET_CTF_CARRIED && s.flag[1].carrier==0 && s.ev==NET_CTF_EV_TOOK && s.ev_slot==0 && s.ev_flag==1);
    CHECK(netCtfCarried(&s,0)==1 && netCtfCarried(&s,1)<0 && netCtfValid(&s));
    /* its own side's touch does not take it back off a carrier; it rides along */
    p[1]=ctf_at(1,5100,150,50);p[0]=ctf_at(0,4000,100,0);
    CHECK(!netCtfStep(&s,p,4,16) && s.flag[1].pos[0]==4000 && s.flag[1].carrier==0);
    /* blue takes red's: then red's carrier cannot score with its flag away */
    p[1]=ctf_at(1,0,100,0);CHECK(netCtfStep(&s,p,4,16) && s.flag[0].carrier==1);
    p[1]=ctf_at(1,2500,100,0);p[0]=ctf_at(0,0,100,0);
    CHECK(!netCtfStep(&s,p,4,16) && s.captures[0]==0 && s.flag[1].state==NET_CTF_CARRIED);
    /* blue's carrier dies: red's flag falls where they were, and red's touch sends it home */
    p[1].in=0;CHECK(netCtfStep(&s,p,4,16) && s.flag[0].state==NET_CTF_DROPPED && s.flag[0].pos[0]==2500);
    CHECK(s.ev==NET_CTF_EV_DROPPED && s.ev_slot==1 && s.ev_flag==0 && s.flag[0].back_ms==NET_CTF_RETURN_MS);
    p[2]=ctf_at(0,2550,100,40);CHECK(netCtfStep(&s,p,4,16) && s.flag[0].state==NET_CTF_HOME && s.flag[0].pos[0]==0);
    CHECK(s.ev==NET_CTF_EV_RETURNED && s.ev_slot==2 && s.ev_flag==0);
    /* now red's carrier at home scores: blue's flag goes home */
    p[2]=ctf_at(0,2500,100,900);
    CHECK(netCtfStep(&s,p,4,16) && s.captures[0]==1 && s.captures[1]==0 && s.caps[0]==1);
    CHECK(s.flag[1].state==NET_CTF_HOME && s.flag[1].pos[0]==5000 && s.ev==NET_CTF_EV_CAPTURED && s.ev_slot==0 && s.ev_flag==1);
    /* a dropped flag a foe touches is theirs again; left alone it goes home in thirty seconds */
    p[0]=ctf_at(0,3000,100,0);p[3]=ctf_at(1,0,100,60);CHECK(netCtfStep(&s,p,4,16) && s.flag[0].carrier==3);
    p[3]=ctf_at(1,1000,100,0);CHECK(!netCtfStep(&s,p,4,16) && s.flag[0].pos[0]==1000);
    p[3]=ctf_at(0,2000,100,0);   /* changed side: dropped where they were */
    CHECK(netCtfStep(&s,p,4,16) && s.flag[0].state==NET_CTF_DROPPED && s.flag[0].pos[0]==1000);
    p[3]=ctf_at(1,1000,100,0);CHECK(netCtfStep(&s,p,4,16) && s.flag[0].state==NET_CTF_CARRIED && s.flag[0].carrier==3);
    CHECK(netCtfStep(&s,p,3,16) && s.flag[0].state==NET_CTF_DROPPED);   /* left the match */
    p[3]=ctf_at(1,2500,100,1300);
    CHECK(!netCtfStep(&s,p,4,NET_CTF_RETURN_MS-1) && s.flag[0].state==NET_CTF_DROPPED && s.flag[0].back_ms==1);
    CHECK(netCtfStep(&s,p,4,1) && s.flag[0].state==NET_CTF_HOME && s.ev==NET_CTF_EV_WENT_HOME && s.ev_slot==NET_CTF_NONE);
    /* two events at once (a carrier killed on a defender's spot): a step ends at
     * the first, so each is the state's event once, in order (test_ctf_play's
     * event 5, 2026-12-04: dropped and returned in one step, the drop never seen) */
    {
        unsigned short seq;

        p[3]=ctf_at(1,0,100,0);CHECK(netCtfStep(&s,p,4,16) && s.flag[0].carrier==3);
        p[3]=ctf_at(1,2000,100,0);p[2]=ctf_at(0,2000,100,30);
        CHECK(!netCtfStep(&s,p,4,16) && s.flag[0].pos[0]==2000);   /* a defender beside the carrier */
        seq=s.seq;p[3].in=0;
        CHECK(netCtfStep(&s,p,4,16) && s.seq==(unsigned short)(seq+1) && s.ev==NET_CTF_EV_DROPPED && s.ev_slot==3);
        CHECK(s.flag[0].state==NET_CTF_DROPPED);
        CHECK(netCtfStep(&s,p,4,16) && s.seq==(unsigned short)(seq+2) && s.ev==NET_CTF_EV_RETURNED && s.ev_slot==2);
        CHECK(s.flag[0].state==NET_CTF_HOME && !netCtfStep(&s,p,4,16) && s.seq==(unsigned short)(seq+2));
    }
    /* a bad state is refused: states, carriers, the event */
    NetCtfState bad=s;bad.flag[0].state=3;CHECK(!netCtfValid(&bad));
    bad=s;bad.flag[0].state=NET_CTF_CARRIED;CHECK(!netCtfValid(&bad));   /* carried by nobody */
    bad=s;bad.flag[1].carrier=2;CHECK(!netCtfValid(&bad));                /* home, yet carried */
    bad=s;bad.flag[0].state=bad.flag[1].state=NET_CTF_CARRIED;bad.flag[0].carrier=bad.flag[1].carrier=2;CHECK(!netCtfValid(&bad));
    bad=s;bad.flag[0].state=NET_CTF_DROPPED;bad.flag[0].back_ms=NET_CTF_RETURN_MS+1;CHECK(!netCtfValid(&bad));
    bad=s;bad.ev=NET_CTF_EV_WENT_HOME+1;CHECK(!netCtfValid(&bad));
    bad=s;bad.ev_flag=2;CHECK(!netCtfValid(&bad));

    /* the match: bases offered, nothing played in its warmup */
    gevrNetConfigSet(CFG_SCENARIO,NET_SCENARIO_CTF);
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;s_round.lobby=0;s_phase=NET_PHASE_WARMUP;
    netCtfReset();
    CHECK(netCtfScenario() && !netCtfPlaying() && !netCtfState()->bases);
    netCtfOfferBases(red,blue);CHECK(netCtfState()->bases && netCtfState()->flag[1].pos[0]==5000);
    const float elsewhere[3]={1,2,3};netCtfOfferBases(elsewhere,elsewhere);CHECK(netCtfState()->base[0][0]==0);   /* the first kept */
    static ENetHost ctf_host;ENetPeer client={0};s_host=&ctf_host;s_client_peers[2]=&client;
    p[0]=ctf_at(0,5000,100,0);sent_size=0;netCtfHostStep(p,4);CHECK(sent_size==0 && netCtfState()->seq==0);   /* warmup */
    netTransitionRoundPhase(NET_PHASE_IN_PROGRESS);CHECK(netCtfPlaying() && !netCtfState()->bases);   /* afresh */
    netCtfOfferBases(red,blue);
    /* the host steps: a take is sent at once; the score is the captures */
    sent_size=0;netCtfHostStep(p,4);
    CHECK(netCtfState()->flag[1].carrier==0 && sent_size==86 && sent_data[6]==NET_MSG_CTF_STATE);
    sent_size=0;clock_us+=100000;p[0]=ctf_at(0,4000,100,0);netCtfHostStep(p,4);CHECK(sent_size==0);   /* only a move */
    clock_us+=2000000;netCtfHostStep(p,4);CHECK(sent_size==86);   /* every two seconds anyway */
    p[0]=ctf_at(0,0,100,0);netCtfHostStep(p,4);
    CHECK(netCtfState()->captures[0]==1 && netTeamScore(NET_TEAM_RED)==1 && netTeamScore(NET_TEAM_BLUE)==0);
    /* the host's message, read on a client */
    unsigned char wire[128];const size_t wire_size=sent_size;memcpy(wire,sent_data,wire_size);
    const NetCtfState sent=*netCtfState();
    netCtfReset();s_local_slot=2;s_server_peer=&client;CHECK(!netIsHost() && netTeamScore(NET_TEAM_RED)==0);
    struct netbuf b;netbufStartReadData(&b,wire+8,wire_size-8);netCtfReceive(&client,&b);
    CHECK(!memcmp(netCtfState(),&sent,sizeof(sent)) && netTeamScore(NET_TEAM_RED)==1);
    /* the client's own step does nothing: the host's rules alone */
    p[1]=ctf_at(1,0,100,0);netCtfHostStep(p,4);CHECK(netCtfState()->flag[0].state==NET_CTF_HOME);
    /* a short, bad or stray message changes nothing */
    netCtfReset();
    netbufStartReadData(&b,wire+8,wire_size-9);netCtfReceive(&client,&b);CHECK(!netCtfState()->bases);
    wire[8+1+24]=7;netbufStartReadData(&b,wire+8,wire_size-8);netCtfReceive(&client,&b);CHECK(!netCtfState()->bases);
    wire[8+1+24]=NET_CTF_HOME;
    ENetPeer other={0};netbufStartReadData(&b,wire+8,wire_size-8);netCtfReceive(&other,&b);CHECK(!netCtfState()->bases);
    memset(wire+8+1,0xff,4);netbufStartReadData(&b,wire+8,wire_size-8);netCtfReceive(&client,&b);
    CHECK(!netCtfState()->bases);
    /* out of the scenario: no flags, the team score the kills' */
    s_server_peer=NULL;s_local_slot=0;s_round.config.scenario=0;CHECK(!netCtfScenario() && !netCtfPlaying());
    s_host=NULL;s_client_peers[2]=NULL;
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;VrPracticeCheats=cheats;
    return 0;
}
/* The kill feed (gevr_killfeed.c): the owner names its killer in the state's dead byte
 * (net_rules.h netDeadCode), so every machine credits and announces the same death */
EXPORT int test_core_dead_code(void) {
    int none=0;
    CHECK(netDeadCode(0,3,0)==0 && netDeadKiller(0,&none)==-1 && !none);                 /* alive: nothing */
    CHECK(netDeadCode(1,3,0)&1);                                                       /* dead stays true */
    CHECK(netDeadKiller(netDeadCode(1,3,0),&none)==3 && !none);                         /* killed by slot 3 */
    CHECK(netDeadKiller(netDeadCode(1,0,0),&none)==0 && !none);                         /* by slot 0 (themselves, if 0) */
    CHECK(netDeadKiller(netDeadCode(1,7,0),&none)==7 && !none);
    CHECK(netDeadKiller(netDeadCode(1,-1,1),&none)==-1 && none);                        /* no attacker: died */
    CHECK(netDeadKiller(netDeadCode(1,5,1),&none)==-1 && none);                         /* no attacker wins */
    CHECK(netDeadKiller(1,&none)==-1 && !none);                                         /* an older word: dead, unsaid */
    CHECK(netDeadCode(1,-1,0)==1);                                                      /* unknown killer: unsaid */
    /* through the wire: a player state's byte, written and read back */
    struct netplayermove out,in;memset(&out,0,sizeof(out));memset(&in,0,sizeof(in));
    out.dead=(u8)netDeadCode(1,6,0);
    static u8 raw[1024];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);netbufWritePlayerMove(&buf,&out);
    netbufStartReadData(&buf,raw,buf.wp);netbufReadPlayerMove(&buf,&in);
    CHECK(!buf.error && in.dead && netDeadKiller(in.dead,&none)==6 && !none);
    return 0;
}

/* Search and destroy (net_snd.h): the rules alone, then the host's round, its message and a client's ask */
static NetSndPlayer snd_at(int team,float x,float y,float z) { NetSndPlayer p={1,1,(uint8_t)team,{x,y,z}};return p; }
/* the step past a round's first seconds, everyone in */
static void snd_to_play(NetSndState *s,NetSndPlayer *p) {
    for (int i=0;i<4;i++) p[i].in=p[i].member=1;
    if (s->phase==NET_SND_END) netSndStep(s,p,4,NET_SND_END_MS);
    netSndStep(s,p,4,NET_SND_START_MS);
}
EXPORT int test_core_snd(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage,cheats=VrPracticeCheats;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpWeaponSet=4;VrMpLength=0;VrMpStage=27;VrPracticeCheats=0;
    /* the Practice page: the scenarios' last; teams split as Capture the flag's, a deathmatch's lengths */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_SND && !strcmp(netScenarioName(VrMpScenario),"Search and Destroy"));
    CHECK(netScenarioHasTeams(NET_SCENARIO_SND) && !netScenarioFixedTeams(NET_SCENARIO_SND) && netScenarioSplitsSides(NET_SCENARIO_SND));
    CHECK(netGameScenario(NET_SCENARIO_SND)==5 && netScenarioLengthCount(NET_SCENARIO_SND)==7 && netScenarioWeaponSet(NET_SCENARIO_SND)<0);
    CHECK(netTeamCapacity(NET_SCENARIO_SND,5,0)==3 && netTeamCapacity(NET_SCENARIO_SND,5,1)==2 && netTeamRequiredPlayers(NET_SCENARIO_SND,2)==2);

    /* the rules alone: no sites, nothing; then round 1's first seconds */
    NetSndState s;netSndClear(&s);
    const float A[3]={4000,100,-1000},B[3]={4000,100,1000};
    NetSndPlayer p[4]={snd_at(0,0,100,0),snd_at(1,4000,100,0),snd_at(0,0,100,300),snd_at(1,4000,100,300)};
    CHECK(!netSndStep(&s,p,4,16) && s.round==0 && s.phase==NET_SND_WAIT);
    netSndSetSites(&s,A,B);
    CHECK(netSndStep(&s,p,4,16) && s.round==1 && s.phase==NET_SND_START && s.ms==NET_SND_START_MS && s.ev==NET_SND_EV_ROUND);
    CHECK(netSndValid(&s) && s.bomb_site==NET_SND_NONE && s.winner==NET_SND_NONE);
    /* the first seconds: nobody is eliminated (the dead are still coming back), nothing planted */
    p[1].in=p[3].in=0;CHECK(!netSndStep(&s,p,4,1000) && s.phase==NET_SND_START && s.ms==NET_SND_START_MS-1000);
    CHECK(!netSndPlant(&s,0,NET_SND_ATTACK,A,1.0f) && netSndActionAt(&s,NET_SND_ATTACK,A)==0);
    p[1].in=p[3].in=1;
    CHECK(netSndStep(&s,p,4,2000) && s.phase==NET_SND_PLAY && s.ms==NET_SND_ROUND_MS);
    /* where an attacker may plant: in a site's reach, on its floor; a defender never */
    const float nearA[3]={4200,150,-1100},out[3]={4310,100,-1000},below[3]={4000,-200,-1000};
    CHECK(netSndActionAt(&s,NET_SND_ATTACK,nearA)==NET_SND_ACT_PLANT && netSndActionAt(&s,NET_SND_DEFEND,nearA)==0);
    CHECK(netSndActionAt(&s,NET_SND_ATTACK,B)==NET_SND_ACT_PLANT && netSndSiteAt(&s,B,1.0f)==1);
    CHECK(netSndActionAt(&s,NET_SND_ATTACK,out)==0 && netSndActionAt(&s,NET_SND_ATTACK,below)==0);
    CHECK(!netSndPlant(&s,1,NET_SND_DEFEND,nearA,1.0f) && !netSndPlant(&s,0,NET_SND_ATTACK,out,1.0f) && s.phase==NET_SND_PLAY);
    CHECK(netSndSiteAt(&s,out,NET_SND_SLACK)==0);   /* the host's check: its copy a little behind still counts */
    /* planted at A: the bomb's clock, once a round, defusable by a defender beside it */
    CHECK(netSndPlant(&s,2,NET_SND_ATTACK,nearA,1.0f) && s.phase==NET_SND_PLANTED && s.bomb_site==0 && s.ms==NET_SND_BOMB_MS);
    CHECK(s.ev==NET_SND_EV_PLANTED && s.ev_slot==2 && s.bomb[0]==4200 && s.bomb[1]==150 && netSndValid(&s));
    CHECK(!netSndPlant(&s,0,NET_SND_ATTACK,B,1.0f) && s.bomb_site==0);
    CHECK(netSndActionAt(&s,NET_SND_DEFEND,nearA)==NET_SND_ACT_DEFUSE && netSndActionAt(&s,NET_SND_ATTACK,nearA)==0);
    /* the attackers all dead: the bomb runs on */
    p[0].in=p[2].in=0;CHECK(!netSndStep(&s,p,4,1000) && s.phase==NET_SND_PLANTED && s.ms==NET_SND_BOMB_MS-1000);
    /* out of the bomb's reach, or an attacker: no defuse; a defender beside it: blue's round */
    const float bombnear[3]={4300,150,-1100};
    CHECK(!netSndDefuse(&s,1,NET_SND_DEFEND,A,1.0f) && !netSndDefuse(&s,0,NET_SND_ATTACK,bombnear,1.0f));
    CHECK(netSndDefuse(&s,3,NET_SND_DEFEND,bombnear,1.0f) && s.phase==NET_SND_END && s.ms==NET_SND_END_MS);
    CHECK(s.winner==NET_SND_DEFEND && s.result==NET_SND_R_DEFUSED && s.wins[1]==1 && s.wins[0]==0 && s.ev==NET_SND_EV_END && s.ev_slot==3);
    CHECK(!netSndDefuse(&s,3,NET_SND_DEFEND,bombnear,1.0f) && s.wins[1]==1);   /* once */
    /* the result shows, then round 2 begins */
    CHECK(!netSndStep(&s,p,4,NET_SND_END_MS-1) && s.phase==NET_SND_END);
    CHECK(netSndStep(&s,p,4,1) && s.round==2 && s.phase==NET_SND_START && s.bomb_site==NET_SND_NONE && s.ev==NET_SND_EV_ROUND);
    snd_to_play(&s,p);CHECK(s.phase==NET_SND_PLAY);
    /* the defenders all dead: red's round */
    p[1].in=p[3].in=0;
    CHECK(netSndStep(&s,p,4,16) && s.winner==NET_SND_ATTACK && s.result==NET_SND_R_DEFENDERS_DEAD && s.wins[0]==1 && s.ev_slot==NET_SND_NONE);
    /* round 3: the attackers all dead before a plant: blue's */
    snd_to_play(&s,p);CHECK(s.round==3 && s.phase==NET_SND_PLAY);
    p[0].in=p[2].in=0;CHECK(netSndStep(&s,p,4,16) && s.winner==NET_SND_DEFEND && s.result==NET_SND_R_ATTACKERS_DEAD && s.wins[1]==2);
    /* round 4: the clock runs out unplanted: blue's */
    snd_to_play(&s,p);
    CHECK(!netSndStep(&s,p,4,NET_SND_ROUND_MS-1) && s.phase==NET_SND_PLAY && s.ms==1);
    CHECK(netSndStep(&s,p,4,1) && s.winner==NET_SND_DEFEND && s.result==NET_SND_R_TIME && s.wins[1]==3);
    /* round 5: planted at B and left: it goes off, red's */
    snd_to_play(&s,p);CHECK(netSndPlant(&s,0,NET_SND_ATTACK,B,1.0f) && s.bomb_site==1);
    CHECK(!netSndStep(&s,p,4,NET_SND_BOMB_MS-1) && s.phase==NET_SND_PLANTED);
    CHECK(netSndStep(&s,p,4,1) && s.winner==NET_SND_ATTACK && s.result==NET_SND_R_EXPLODED && s.wins[0]==2 && s.bomb_site==1);
    /* round 6: planted, then the defenders all dead: red's at once */
    snd_to_play(&s,p);CHECK(netSndPlant(&s,2,NET_SND_ATTACK,A,1.0f));
    p[1].in=p[3].in=0;CHECK(netSndStep(&s,p,4,16) && s.result==NET_SND_R_DEFENDERS_DEAD && s.wins[0]==3);
    /* round 7: a side with nobody on it is never eliminated: the clock runs */
    snd_to_play(&s,p);p[1].member=p[3].member=p[1].in=p[3].in=0;
    CHECK(!netSndStep(&s,p,4,16) && s.phase==NET_SND_PLAY && s.round==7);
    /* a player's held use button: asked once done; refused by the host (its event unchanged), asked again
       every NET_SND_ASK_AGAIN_MS while the same hold goes on, never more often; let go, it starts again */
    {
        NetSndHold h;memset(&h,0,sizeof(h));
        CHECK(!netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,NET_SND_PLANT_MS-1) && h.ms==NET_SND_PLANT_MS-1 && !h.asked);
        CHECK(netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,16)==NET_SND_ACT_PLANT && h.asked && h.ms==NET_SND_PLANT_MS);
        CHECK(!netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,NET_SND_ASK_AGAIN_MS-1));   /* waiting for the host's word */
        CHECK(netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,1)==NET_SND_ACT_PLANT);       /* refused: asked again */
        CHECK(!netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,16) && h.asked);
        int asks=0;for (int i=0;i<300;i++) asks+=netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,10)!=0;
        CHECK(asks==3000/NET_SND_ASK_AGAIN_MS);                                    /* bounded: once a period */
        CHECK(!netSndHoldStep(&h,NET_SND_ACT_PLANT,0,5,16) && h.act==0 && h.ms==0 && !h.asked);   /* let go */
        CHECK(!netSndHoldStep(&h,NET_SND_ACT_PLANT,1,5,16) && h.ms==16);
        /* the host's word: a new event clears the ask; a done hold still there is asked again at once */
        h.ms=0;h.asked=0;netSndHoldStep(&h,NET_SND_ACT_DEFUSE,1,6,NET_SND_DEFUSE_MS);CHECK(h.asked && h.seq==6);
        CHECK(netSndHoldStep(&h,NET_SND_ACT_DEFUSE,1,7,16)==NET_SND_ACT_DEFUSE && h.seq==7);
        CHECK(!netSndHoldStep(&h,0,1,8,16) && h.act==0 && h.ms==0);                 /* nothing to do here */
    }
    /* a player's round respawn: once a round, begun or already live (a stalled machine's first state of
       the round can be PLAY), never into a round already over, never before the first */
    {
        NetSndState r=s;r.round=8;r.phase=NET_SND_START;CHECK(netSndRoundRespawn(&r,7) && !netSndRoundRespawn(&r,8));
        r.phase=NET_SND_PLAY;CHECK(netSndRoundRespawn(&r,7) && !netSndRoundRespawn(&r,8));
        r.phase=NET_SND_PLANTED;CHECK(netSndRoundRespawn(&r,7) && !netSndRoundRespawn(&r,8));
        r.phase=NET_SND_END;CHECK(!netSndRoundRespawn(&r,7));
        r.round=0;r.phase=NET_SND_WAIT;CHECK(!netSndRoundRespawn(&r,7));
    }
    /* a side's last member whose machine stalled through the round's first seconds (the host has not
       seen them back yet): waited for through play's first NET_SND_BACK_MS, then counted dead */
    {
        NetSndState r=s;NetSndPlayer q[4];memcpy(q,p,sizeof(q));
        for (int i=0;i<4;i++) {q[i].member=q[i].in=1;q[i].back=0;}
        r.phase=NET_SND_END;r.ms=0;snd_to_play(&r,q);CHECK(r.phase==NET_SND_PLAY && r.ms==NET_SND_ROUND_MS);
        q[1].in=q[3].in=0;q[1].back=q[3].back=1;
        CHECK(!netSndStep(&r,q,4,16) && r.phase==NET_SND_PLAY);
        CHECK(!netSndStep(&r,q,4,NET_SND_BACK_MS-16) && r.phase==NET_SND_PLAY);
        CHECK(netSndStep(&r,q,4,16) && r.phase==NET_SND_END && r.result==NET_SND_R_DEFENDERS_DEAD);
        /* not back after the wait: dead as before */
        r=s;for (int i=0;i<4;i++) {q[i].in=1;q[i].back=0;}
        r.phase=NET_SND_END;r.ms=0;snd_to_play(&r,q);netSndStep(&r,q,4,NET_SND_BACK_MS);
        q[1].in=q[3].in=0;q[1].back=q[3].back=1;
        CHECK(netSndStep(&r,q,4,16) && r.result==NET_SND_R_DEFENDERS_DEAD);
    }
    /* a bad state is refused */
    NetSndState bad=s;bad.phase=NET_SND_END+1;CHECK(!netSndValid(&bad));
    bad=s;bad.phase=NET_SND_PLANTED;bad.bomb_site=NET_SND_NONE;CHECK(!netSndValid(&bad));   /* planted nowhere */
    bad=s;bad.bomb_site=2;CHECK(!netSndValid(&bad));
    bad=s;bad.ms=NET_SND_ROUND_MS+1;CHECK(!netSndValid(&bad));
    bad=s;bad.winner=2;CHECK(!netSndValid(&bad));
    bad=s;bad.result=NET_SND_R_TIME+1;CHECK(!netSndValid(&bad));
    bad=s;bad.ev=NET_SND_EV_END+1;CHECK(!netSndValid(&bad));
    bad=s;bad.ev_slot=8;CHECK(!netSndValid(&bad));

    /* the match: sites offered, nothing played in its warmup */
    gevrNetConfigSet(CFG_SCENARIO,NET_SCENARIO_SND);
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;s_round.lobby=0;s_phase=NET_PHASE_WARMUP;
    netSndReset();
    CHECK(netSndScenario() && !netSndPlaying() && !netSndState()->sites && !netCtfScenario());
    netSndOfferSites(A,B);CHECK(netSndState()->sites && netSndState()->site[1][2]==1000);
    const float elsewhere[3]={1,2,3};netSndOfferSites(elsewhere,elsewhere);CHECK(netSndState()->site[0][0]==4000);   /* the first kept */
    static ENetHost snd_host;ENetPeer client={0};client.data=(void *)(uintptr_t)(1u<<2);s_host=&snd_host;s_client_peers[2]=&client;
    for (int i=0;i<4;i++) p[i]=snd_at(i&1,0,100,i*300.0f);
    sent_size=0;netSndHostStep(p,4);CHECK(sent_size==0 && netSndState()->round==0);   /* warmup */
    CHECK(!netSndHostAct(0,NET_SND_ATTACK,NET_SND_ACT_PLANT,A,1.0f));
    netTransitionRoundPhase(NET_PHASE_IN_PROGRESS);CHECK(netSndPlaying() && !netSndState()->sites);   /* afresh */
    netSndOfferSites(A,B);
    /* the host steps: round 1 sent at once; its clock not, but every two seconds anyway */
    sent_size=0;netSndHostStep(p,4);
    CHECK(netSndState()->round==1 && sent_size==63 && sent_data[6]==NET_MSG_SND_STATE);
    sent_size=0;clock_us+=100000;netSndHostStep(p,4);CHECK(sent_size==0 && netSndMsLeft()==NET_SND_START_MS-100);
    clock_us+=3000000;netSndHostStep(p,4);CHECK(sent_size==63 && netSndState()->phase==NET_SND_PLAY);
    /* the host's own plant counts at once and is sent; a wrong one changes nothing */
    sent_size=0;CHECK(!netSndHostAct(1,NET_SND_DEFEND,NET_SND_ACT_PLANT,nearA,1.0f) && sent_size==0);
    CHECK(netSndHostAct(0,NET_SND_ATTACK,NET_SND_ACT_PLANT,nearA,1.0f) && sent_size==63 && netSndState()->phase==NET_SND_PLANTED);
    /* a client's ask: its own slot only, kept for the host's next step */
    unsigned char ask[32];struct netbuf b;
    struct netbuf w={.data=ask,.size=sizeof(ask)};netbufStartWrite(&w);
    netbufWriteU32(&w,GEVR_NET_MAGIC);netbufWriteU16(&w,GEVR_NET_VERSION);netbufWriteU8(&w,NET_MSG_SND_ACT);netbufWriteU8(&w,2);
    netbufWriteU8(&w,NET_SND_ACT_DEFUSE);netbufWriteF32(&w,4300);netbufWriteF32(&w,150);netbufWriteF32(&w,-1100);
    CHECK(w.wp==21);
    netbufStartReadData(&b,ask+8,w.wp-8);netSndReceiveAsk(&client,2,&b,w.wp);
    CHECK(netSndTakeAsk(2)==NET_SND_ACT_DEFUSE && netSndTakeAsk(2)==0);
    ENetPeer stray={0};netbufStartReadData(&b,ask+8,w.wp-8);netSndReceiveAsk(&stray,2,&b,w.wp);CHECK(netSndTakeAsk(2)==0);
    netbufStartReadData(&b,ask+8,w.wp-8);netSndReceiveAsk(&client,1,&b,w.wp);CHECK(netSndTakeAsk(1)==0);   /* not its slot */
    ask[8]=3;netbufStartReadData(&b,ask+8,w.wp-8);netSndReceiveAsk(&client,2,&b,w.wp);CHECK(netSndTakeAsk(2)==0);   /* no such act */
    ask[8]=NET_SND_ACT_DEFUSE;
    /* ruled by the host's copy: blue's round, the score its rounds */
    CHECK(netSndHostAct(3,NET_SND_DEFEND,NET_SND_ACT_DEFUSE,bombnear,NET_SND_SLACK) && netSndState()->phase==NET_SND_END);
    CHECK(netTeamScore(NET_TEAM_BLUE)==1 && netTeamScore(NET_TEAM_RED)==0);
    /* the match ended (its results up, the phase still IN_PROGRESS): no next round, no plant, no ask;
       the last state stays, shown, and the dead stay down */
    {
        const NetSndState last=*netSndState();
        const size_t keep=sent_size;
        s_match_ended=true;
        CHECK(!netSndPlaying() && netSndShown() && !netCtfPlaying());
        sent_size=0;clock_us+=NET_SND_END_MS*1000ull+3000000;netSndHostStep(p,4);
        CHECK(sent_size==0 && !memcmp(netSndState(),&last,sizeof(last)) && netTeamScore(NET_TEAM_BLUE)==1);
        CHECK(!netSndHostAct(0,NET_SND_ATTACK,NET_SND_ACT_PLANT,nearA,1.0f));
        netbufStartReadData(&b,ask+8,w.wp-8);netSndReceiveAsk(&client,2,&b,w.wp);CHECK(netSndTakeAsk(2)==0);
        s_round.config.scenario=NET_SCENARIO_CTF;CHECK(netCtfScenario() && !netCtfPlaying() && netCtfShown());
        s_round.config.scenario=NET_SCENARIO_CATCH_ODDJOB;CHECK(netCatchScenario() && !netCatchPlaying());
        s_match_ended=false;CHECK(netCatchPlaying());
        s_round.config.scenario=NET_SCENARIO_CTF;CHECK(netCtfPlaying());
        s_round.config.scenario=NET_SCENARIO_SND;CHECK(netSndPlaying() && netSndShown());
        sent_size=keep;   /* the defuse's message, read below */
    }
    /* the host's message, read on a client, whose clock counts down from it */
    unsigned char wire[128];const size_t wire_size=sent_size;memcpy(wire,sent_data,wire_size);
    const NetSndState sent=*netSndState();
    netSndReset();s_local_slot=2;s_server_peer=&client;CHECK(!netIsHost() && netTeamScore(NET_TEAM_BLUE)==0);
    netbufStartReadData(&b,wire+8,wire_size-8);netSndReceive(&client,&b);
    CHECK(!memcmp(netSndState(),&sent,sizeof(sent)) && netTeamScore(NET_TEAM_BLUE)==1 && netSndMsLeft()==NET_SND_END_MS);
    clock_us+=1000000;CHECK(netSndMsLeft()==NET_SND_END_MS-1000);
    clock_us+=9000000;CHECK(netSndMsLeft()==0);
    /* the client's own step and rulings do nothing: the host's rules alone */
    netSndHostStep(p,4);CHECK(netSndState()->round==1 && netSndState()->phase==NET_SND_END);
    CHECK(!netSndHostAct(2,NET_SND_ATTACK,NET_SND_ACT_PLANT,A,1.0f));
    /* the client asks; the host's slot it does not own it may not */
    s_snd.phase=NET_SND_PLAY;
    sent_size=0;netSndAsk(2,NET_SND_ACT_PLANT,A);CHECK(sent_size==21 && sent_data[6]==NET_MSG_SND_ACT && sent_data[7]==2 && sent_data[8]==NET_SND_ACT_PLANT);
    sent_size=0;netSndAsk(0,NET_SND_ACT_PLANT,A);CHECK(sent_size==0);
    /* a short, bad or stray message changes nothing */
    netSndReset();
    netbufStartReadData(&b,wire+8,wire_size-9);netSndReceive(&client,&b);CHECK(!netSndState()->sites);
    wire[8+2]=NET_SND_END+1;netbufStartReadData(&b,wire+8,wire_size-8);netSndReceive(&client,&b);CHECK(!netSndState()->sites);
    wire[8+2]=NET_SND_END;
    netbufStartReadData(&b,wire+8,wire_size-8);netSndReceive(&stray,&b);CHECK(!netSndState()->sites);
    memset(wire+8+8,0xff,4);netbufStartReadData(&b,wire+8,wire_size-8);netSndReceive(&client,&b);CHECK(!netSndState()->sites);   /* a NaN site */
    /* out of the scenario: no rounds */
    s_server_peer=NULL;s_local_slot=0;s_round.config.scenario=0;CHECK(!netSndScenario() && !netSndPlaying());
    s_host=NULL;s_client_peers[2]=NULL;
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;VrPracticeCheats=cheats;
    return 0;
}
/* Practice's Scenario row: GE32's Watch bots after Normal, Watch gun game after Gun Game */
/* A player's look (gevr_look.c): the host sets its own slots from the saved
 * choice, a client asks once per change and the host takes it for the slots
 * the client owns, within NET_LOOK_MAX; the lobby state carries it to everyone */
static void lookReceive(ENetPeer *peer, int slot, int outfit, int head, int hands, size_t cut) {
    u8 raw[32];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&buf);
    netbufWriteU32(&buf,GEVR_NET_MAGIC);netbufWriteU16(&buf,GEVR_NET_VERSION);
    netbufWriteU8(&buf,NET_MSG_LOBBY_LOOK);netbufWriteU8(&buf,(uint8_t)slot);
    netbufWriteU8(&buf,(uint8_t)outfit);netbufWriteU8(&buf,(uint8_t)head);netbufWriteU8(&buf,(uint8_t)hands);
    const size_t size=buf.wp-cut;
    netbufStartReadData(&buf,raw,size);
    netbufReadU32(&buf);netbufReadU16(&buf);netbufReadU8(&buf);netbufReadU8(&buf);   /* the header, as netHandlePacket reads it */
    netReceiveLobbyLook(peer,slot,&buf,size);
}
EXPORT int test_core_look(void) {
    fixture(0);
    CHECK(!s_lobby_state.slots[0].outfit && !s_lobby_state.slots[0].head);
    /* the host: its own slot from the saved choice */
    VrMpOutfit[0]=3;VrMpHead[0]=5;VrMpHands[0]=2;netSyncLocalLooks();
    CHECK(s_lobby_state.slots[0].outfit==3 && s_lobby_state.slots[0].head==5 && s_lobby_state.slots[0].hands==2);
    CHECK(gevrNetSlotHands(0)==2);
    int o,h;CHECK(gevrNetSlotLook(0,&o,&h) && o==3 && h==5);
    /* a joiner's message, for its own slot; another's slot, a value past the lists, a short packet: refused */
    s_max_players=8;ENetPeer peer={0};netPeerAttachSlot(&peer,1);
    lookReceive(&peer,1,7,9,3,0);CHECK(s_lobby_state.slots[1].outfit==7 && s_lobby_state.slots[1].head==9 && gevrNetSlotHands(1)==3);
    lookReceive(&peer,2,4,4,0,0);CHECK(!s_lobby_state.slots[2].outfit);
    lookReceive(&peer,1,NET_LOOK_MAX+1,1,0,0);CHECK(s_lobby_state.slots[1].outfit==7);
    lookReceive(&peer,1,1,1,NET_HANDS_MAX+1,0);CHECK(s_lobby_state.slots[1].outfit==7 && gevrNetSlotHands(1)==3);   /* no such sleeve */
    lookReceive(&peer,1,NET_LOOK_MAX,0,0,1);CHECK(s_lobby_state.slots[1].outfit==7);
    lookReceive(&peer,1,0,0,0,0);CHECK(!s_lobby_state.slots[1].outfit && !gevrNetSlotLook(1,&o,&h) && !gevrNetSlotHands(1));
    lookReceive(&peer,1,NET_LOOK_MAX,NET_LOOK_MAX,NET_HANDS_MAX,0);CHECK(gevrNetSlotLook(1,&o,&h) && o==NET_LOOK_MAX && h==NET_LOOK_MAX && gevrNetSlotHands(1)==NET_HANDS_MAX);
    /* the lobby state carries it: a slot written and read back; a look past the lists is no slot a build sends */
    snprintf(s_lobby_state.slots[0].name,sizeof(s_lobby_state.slots[0].name),"Boris");
    u8 raw[96];struct netbuf buf={.data=raw,.size=sizeof(raw)};
    NetLobbySlot out=s_lobby_state.slots[0],in;memset(&in,0,sizeof(in));
    netbufStartWrite(&buf);netWriteLobbySlot(&buf,&out);
    netbufStartReadData(&buf,raw,buf.wp);CHECK(netReadLobbySlot(&buf,&in) && !buf.error && !netbufReadLeft(&buf));
    CHECK(in.outfit==3 && in.head==5 && in.hands==2 && in.chr_id==out.chr_id && !strcmp(in.name,out.name));
    out.head=NET_LOOK_MAX+1;netbufStartWrite(&buf);netWriteLobbySlot(&buf,&out);
    netbufStartReadData(&buf,raw,buf.wp);CHECK(!netReadLobbySlot(&buf,&in));
    out.head=0;out.hands=NET_HANDS_MAX+1;netbufStartWrite(&buf);netWriteLobbySlot(&buf,&out);
    netbufStartReadData(&buf,raw,buf.wp);CHECK(!netReadLobbySlot(&buf,&in));
    /* eight slots with full names fit the lobby state's buffer */
    for (int i=0;i<GEVR_MAX_PLAYERS;i++) memset(s_lobby_state.slots[i].name,'W',GEVR_MAX_NAME_LEN-1);
    ENetHost enethost;memset(&enethost,0,sizeof(enethost));s_host=&enethost;   /* netBroadcastPacket sends through a host */
    sent_size=0;netBroadcastLobbyState();CHECK(sent_size>500 && sent_size<=640);
    netResetLobbyState();CHECK(!s_lobby_state.slots[1].outfit && !s_lobby_state.slots[1].head);
    /* a client asks for its seat's choice once per change: not again while the answer is on its way */
    ENetPeer host={0};
    s_state=NET_STATE_CLIENT_LOBBY;s_local_slot=1;s_local_slots[0]=1;s_host_slot=0;s_server_peer=&host;
    VrMpOutfit[0]=2;VrMpHead[0]=0;VrMpHands[0]=4;memset(s_look_asked,0xff,sizeof(s_look_asked));
    sent_size=0;netSyncLocalLooks();
    CHECK(sent_size==11 && sent_data[6]==NET_MSG_LOBBY_LOOK && sent_data[7]==1 && sent_data[8]==2 && sent_data[9]==0 && sent_data[10]==4);
    sent_size=0;netSyncLocalLooks();CHECK(sent_size==0);
    s_lobby_state.slots[1].outfit=2;s_lobby_state.slots[1].head=0;s_lobby_state.slots[1].hands=4;sent_size=0;netSyncLocalLooks();CHECK(sent_size==0);
    /* the hands alone changed: asked again */
    VrMpHands[0]=1;sent_size=0;netSyncLocalLooks();CHECK(sent_size==11 && sent_data[10]==1);
    VrMpHands[0]=4;
    /* a saved value past NET_LOOK_MAX is the character's own */
    VrMpOutfit[0]=NET_LOOK_MAX+5;sent_size=0;netSyncLocalLooks();CHECK(sent_size==11 && sent_data[8]==0);
    VrMpOutfit[0]=VrMpHead[0]=VrMpHands[0]=0;s_host=NULL;s_server_peer=NULL;
    return 0;
}
/* Players' photos (net_photo.h, step 6c): a client sends its seat's photo up once per
 * change, in chunks; the host takes chunks only for a slot the sender owns, sets it for
 * drawing, sends every slot's to each peer but the peer's own, once, and a slot that
 * leaves as a removal; a client takes chunks only from its host, never for its own seat */
static ENetPeer *photo_wire_peer[64];
static unsigned char photo_wire[64][8+NET_PHOTO_HEAD+NET_PHOTO_CHUNK];
static size_t photo_wire_size[64];
static int photo_wires;
static void photoTap(ENetPeer *peer,const unsigned char *data,size_t size) {
    if(photo_wires>=64 || size<8 || data[6]!=NET_MSG_LOBBY_PHOTO) return;
    photo_wire_peer[photo_wires]=peer;memcpy(photo_wire[photo_wires],data,size);photo_wire_size[photo_wires++]=size;
}
static ENetPeer *house_watch;
static int house_sent_to;   /* NET_MSG_HOUSE packets house_watch was sent */
static void houseTap(ENetPeer *peer,const unsigned char *data,size_t size) {
    if(size>=8 && data[6]==NET_MSG_HOUSE && peer==house_watch) house_sent_to++;
}
static void photoPut(void *ctx,const uint8_t *chunk,uint32_t size) {
    (void)ctx;memcpy(photo_wire[photo_wires]+8,chunk,size);photo_wire_size[photo_wires++]=8+size;
}
EXPORT int test_core_photo(void) {
    NetPhoto a,b;memset(&a,0,sizeof(a));memset(&b,0,sizeof(b));
    for(size_t i=0;i<sizeof(photo_packed);i++) photo_packed[i]=(unsigned char)(i*7+1);
    /* the pure part: a photo's chunks put together again; out of place, damaged, too big: refused */
    CHECK(netPhotoTake(&a,photo_packed,sizeof(photo_packed),3)==1 && a.id);
    CHECK(netPhotoTake(&a,photo_packed,sizeof(photo_packed),3)==0);
    photo_wires=0;CHECK(netPhotoChunks(&a,photoPut,NULL)==3 && photo_wire_size[2]==8+NET_PHOTO_HEAD+500);
    uint32_t id,total,offset,len;uint8_t halves;const uint8_t *bytes;
    for(int i=0;i<3;i++) {
        CHECK(netPhotoReadChunk(photo_wire[i]+8,(uint32_t)photo_wire_size[i]-8,&id,&total,&offset,&halves,&bytes,&len));
        CHECK(netPhotoChunk(&b,id,total,offset,halves,bytes,len)==(i==2));
    }
    CHECK(b.id==a.id && b.size==a.size && b.halves==3 && !memcmp(b.data,a.data,a.size) && !b.in_data);
    CHECK(!netPhotoReadChunk(photo_wire[0]+8,(uint32_t)photo_wire_size[0]-9,&id,&total,&offset,&halves,&bytes,&len));
    netPhotoReadChunk(photo_wire[1]+8,(uint32_t)photo_wire_size[1]-8,&id,&total,&offset,&halves,&bytes,&len);
    CHECK(netPhotoChunk(&b,id,total,offset,halves,bytes,len)==-1 && b.id==a.id);   /* the middle first */
    netPhotoReadChunk(photo_wire[0]+8,(uint32_t)photo_wire_size[0]-8,&id,&total,&offset,&halves,&bytes,&len);
    CHECK(netPhotoChunk(&b,id,total,offset,halves,bytes,len)==0);
    netPhotoReadChunk(photo_wire[2]+8,(uint32_t)photo_wire_size[2]-8,&id,&total,&offset,&halves,&bytes,&len);
    CHECK(netPhotoChunk(&b,id,total,offset,halves,bytes,len)==-1 && !b.in_data);   /* a chunk skipped */
    for(int i=0;i<3;i++) {
        netPhotoReadChunk(photo_wire[i]+8,(uint32_t)photo_wire_size[i]-8,&id,&total,&offset,&halves,&bytes,&len);
        if(i==2) photo_wire[i][8+NET_PHOTO_HEAD+7]^=1;
        netPhotoReadChunk(photo_wire[i]+8,(uint32_t)photo_wire_size[i]-8,&id,&total,&offset,&halves,&bytes,&len);
        CHECK(netPhotoChunk(&b,id,total,offset,halves,bytes,len)==(i==2 ? -1 : 0));   /* damaged: not the id */
    }
    CHECK(netPhotoChunk(&b,1,NET_PHOTO_MAX+1,0,1,photo_packed,10)==-1);
    CHECK(netPhotoChunk(&b,1,100,95,1,photo_packed,10)==-1);
    CHECK(netPhotoChunk(&b,0,0,0,0,NULL,0)==1 && !b.id && !b.data);
    netPhotoClear(&a);
    netPhotoResetAll();

    /* a client: its seat's photo goes up once, again when it changes, a removal when it stops */
    fixture(0);s_max_players=8;
    ENetPeer host={0};host.state=ENET_PEER_STATE_CONNECTED;
    s_state=NET_STATE_CLIENT_LOBBY;s_local_slot=1;s_local_slots[0]=1;s_host_slot=0;s_server_peer=&host;
    photo_shared[0]=5;photo_wires=0;sent_tap=photoTap;
    s_lobby_state.slots[1].chr_id=4;photo_shared_chr=-1;
    netSyncLocalPhotos();
    CHECK(photo_wires==3 && photo_wire_peer[0]==&host && photo_wire[0][7]==1);
    CHECK(photo_shared_chr==4);   /* whether it is worn: on the slot's character, under the look */
    netSyncLocalPhotos();CHECK(photo_wires==3);
    photo_shared[0]=0;netSyncLocalPhotos();
    CHECK(photo_wires==4 && photo_wire_size[3]==8+NET_PHOTO_HEAD && !s_photo[1].id);
    photo_shared[0]=6;netSyncLocalPhotos();CHECK(photo_wires==7);
    /* a client takes chunks from its host for others' slots; not from anyone else, not for its own seat */
    ENetPeer stray={0};
    photo_set_calls=0;
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&stray,3,photo_wire[i],photo_wire_size[i]);
    CHECK(!photo_set_calls && !s_photo[3].id);
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&host,1,photo_wire[i],photo_wire_size[i]);
    netReceiveLobbyPhoto(&host,1,photo_wire[3],photo_wire_size[3]);   /* a removal of its own: kept */
    CHECK(!photo_set_calls && s_photo[1].id);
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&host,3,photo_wire[i],photo_wire_size[i]);
    CHECK(photo_set_calls==1 && photo_set_slot==3 && photo_set_size==2500 && photo_set_halves==3 && photo_set_first==1);
    /* one that is not a photo (gevrPhotoPackValid): not kept, the slot shown none */
    photo_invalid=1;photo_set_calls=0;
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&host,3,photo_wire[i],photo_wire_size[i]);
    CHECK(!s_photo[3].id && !s_photo[3].data && photo_set_calls==1 && photo_set_slot==3 && photo_set_size==0);
    photo_invalid=0;
    /* leaving forgets them all */
    photo_clears=0;netPhotoResetAll();CHECK(photo_clears==1 && !s_photo[3].id && !s_photo[1].id);

    /* the host: a joiner's chunks for its own slot are taken and set; for another's, refused */
    fixture(0);s_max_players=8;photo_shared[0]=0;
    ENetPeer joiner={0},other={0};joiner.state=other.state=ENET_PEER_STATE_CONNECTED;
    netPeerAttachSlot(&joiner,1);netPeerAttachSlot(&other,2);
    s_lobby_state.slots[1].connected=s_lobby_state.slots[2].connected=1;
    photo_set_calls=0;
    for(int i=4;i<7;i++) netReceiveLobbyPhoto(&other,1,photo_wire[i],photo_wire_size[i]);
    CHECK(!photo_set_calls && !s_photo[1].id);
    for(int i=4;i<7;i++) netReceiveLobbyPhoto(&joiner,1,photo_wire[i],photo_wire_size[i]);
    CHECK(photo_set_calls==1 && photo_set_slot==1 && s_photo[1].id && s_photo[1].size==2500);
    /* ... and sent to the other peer once, never back to the joiner; the host's own too */
    photo_shared[0]=9;photo_wires=0;
    netSyncLocalPhotos();
    int to_joiner=0,to_other_1=0,to_other_0=0;
    for(int i=0;i<photo_wires;i++) {
        if(photo_wire_peer[i]==&joiner) { to_joiner++;CHECK(photo_wire[i][7]==0); }
        if(photo_wire_peer[i]==&other) { if(photo_wire[i][7]==1) to_other_1++; if(photo_wire[i][7]==0) to_other_0++; }
    }
    CHECK(to_joiner==3 && to_other_1==3 && to_other_0==3 && photo_wires==9);
    photo_wires=0;netSyncLocalPhotos();CHECK(photo_wires==0);
    /* a peer that comes back gets them again, the house too: ENet hands the reconnect the
     * same ENetPeer, so only its slot being given again can say it is a new connection */
    netPhotoTake(&s_house,photo_packed,sizeof(photo_packed),0);house_watch=&other;house_sent_to=0;sent_tap=houseTap;
    netHouseSend(NULL);CHECK(house_sent_to==3);netHouseSend(NULL);CHECK(house_sent_to==3);
    sent_tap=photoTap;
    netHostDropSingleSlot(2,false);netPeerAttachSlot(&other,2);s_lobby_state.slots[2].connected=1;
    netSyncLocalPhotos();CHECK(photo_wires==6);
    sent_tap=houseTap;netHouseSend(NULL);CHECK(house_sent_to==6);
    sent_tap=photoTap;netPhotoClear(&s_house);
    /* the joiner leaves: its photo is gone here and goes as a removal to the other */
    photo_wires=0;photo_set_calls=0;
    netPeerDetachSlot(&joiner,1);s_lobby_state.slots[1].connected=0;
    netSyncLocalPhotos();
    CHECK(!s_photo[1].id && photo_set_calls==1 && photo_set_slot==1 && photo_set_size==0);
    CHECK(photo_wires==1 && photo_wire_peer[0]==&other && photo_wire[0][7]==1 && photo_wire_size[0]==8+NET_PHOTO_HEAD);
    /* a server relays but draws none */
    netPeerAttachSlot(&joiner,1);s_lobby_state.slots[1].connected=1;s_dedicated=true;photo_set_calls=0;
    photo_shared[0]=5;netSyncLocalPhotos();
    photo_shared[0]=6;photo_wires=0;
    s_state=NET_STATE_CLIENT_LOBBY;s_dedicated=false;s_local_slot=1;s_local_slots[0]=1;s_server_peer=&host;
    netPhotoResetAll();netSyncLocalPhotos();CHECK(photo_wires==3);   /* (a fresh upload to use) */
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=0;s_local_slots[0]=0;s_server_peer=NULL;s_dedicated=true;
    netPhotoResetAll();
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&joiner,1,photo_wire[i],photo_wire_size[i]);
    CHECK(s_photo[1].id && !photo_set_calls);
    photo_wires=0;netSyncLocalPhotos();CHECK(photo_wires==3 && photo_wire_peer[0]==&other);
    /* the host keeps none to relay that is not a photo */
    netPhotoResetAll();photo_invalid=1;
    for(int i=0;i<3;i++) netReceiveLobbyPhoto(&joiner,1,photo_wire[i],photo_wire_size[i]);
    CHECK(!s_photo[1].id);
    photo_wires=0;netSyncLocalPhotos();CHECK(photo_wires==0);
    photo_invalid=0;
    s_dedicated=false;sent_tap=NULL;memset(photo_shared,0,sizeof(photo_shared));netPhotoResetAll();
    s_client_peers[1]=s_client_peers[2]=NULL;
    return 0;
}
/* "Your House" to the peers (review, 2026-12-05): the round being played keeps it for a late
 * joiner when the next is set without it; and a round reset sends it before the reset itself
 * (a guest back on the same ENet peer: test_core_photo) */
static int house_wire_msg[256];
static ENetPeer *house_wire_peer[256];
static int house_wires;
static void roundHouseTap(ENetPeer *peer,const unsigned char *data,size_t size) {
    if(house_wires<256 && size>=8) { house_wire_peer[house_wires]=peer;house_wire_msg[house_wires++]=data[6]; }
}
static int roundHouseTo(const ENetPeer *peer) {
    int n=0;
    for(int i=0;i<house_wires;i++) if(house_wire_peer[i]==peer && house_wire_msg[i]==NET_MSG_HOUSE) n++;
    return n;
}
EXPORT int test_core_house(void) {
    static ENetHost house_host;
    fixture(0);s_max_players=8;s_host=&house_host;
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=0;s_local_slots[0]=0;s_host_slot=0;s_server_peer=NULL;
    ENetPeer joiner={0};joiner.state=ENET_PEER_STATE_CONNECTED;
    netPeerAttachSlot(&joiner,1);s_lobby_state.slots[1].connected=1;
    house_pack_size=600;
    s_lobby_state.config.mode=NET_MODE_HORDE;s_lobby_state.config.stage=(uint8_t)(34|NET_STAGE_HOUSE);
    s_round.config=s_lobby_state.config;
    netPhotoResetAll();house_wires=0;sent_tap=roundHouseTap;
    s_house_tick=0;netSyncHouse();
    CHECK(s_house.id!=0 && roundHouseTo(&joiner)>0);
    house_wires=0;s_house_tick=1;netSyncHouse();CHECK(roundHouseTo(&joiner)==0);   /* once per change */
    /* the next run set without the house while this one plays in it: kept */
    s_lobby_state.config.stage=34;
    house_wires=0;s_house_tick=0;netSyncHouse();
    CHECK(s_house.id!=0 && roundHouseTo(&joiner)==0);
    /* neither: none now, and a house a migration kept goes with it (release review 7) */
    s_round.config.stage=34;house_kept=-1;
    s_house_tick=0;netSyncHouse();CHECK(s_house.id==0 && house_kept==0);
    /* turned on in a setup break and the run restarted at once, the next repack a second off:
     * the house goes before the reset */
    s_lobby_state.config.stage=(uint8_t)(34|NET_STAGE_HOUSE);
    house_wires=0;s_house_tick=1;
    netLatchRoundSettings();netBeginRoundReset(false);
    int house_at=-1,reset_at=-1;
    for(int i=0;i<house_wires;i++) {
        if(house_wire_peer[i]!=&joiner) continue;
        if(house_wire_msg[i]==NET_MSG_HOUSE && house_at<0) house_at=i;
        if(house_wire_msg[i]==NET_MSG_ROUND_RESET && reset_at<0) reset_at=i;
    }
    CHECK(reset_at>=0 && house_at>=0 && house_at<reset_at);
    sent_tap=NULL;house_pack_size=0;netPhotoResetAll();
    netPeerDetachSlot(&joiner,1);s_lobby_state.slots[1].connected=0;s_host=NULL;
    return 0;
}
/* The match's music (NetMatchConfig.music, gevr_mpmusic.c): the Practice page's and the host's row
 * step through the level's own, Random and GoldenEye's 43 tracks, saved; only an online deathmatch
 * plays it; Random is the same on every machine (the seed and the round's epoch), never one round's
 * track twice in a row, and every track before any comes again */
EXPORT int test_core_music(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,music=VrMpMusic,scenario=VrMpScenario,stage=VrMpStage;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpStage=27;VrMpMusic=NET_MUSIC_OWN;
    CHECK(NET_MUSIC_CHOICES==45 && netPracticeValue(CFG_MUSIC)==NET_MUSIC_OWN);
    /* the Practice row wraps both ways and saves */
    CHECK(netPracticeStep(CFG_MUSIC,-1) && VrMpMusic==NET_MUSIC_CHOICES-1 && netPracticeValue(CFG_MUSIC)==NET_MUSIC_CHOICES-1);
    CHECK(netPracticeStep(CFG_MUSIC,1) && VrMpMusic==NET_MUSIC_OWN);
    CHECK(netPracticeStep(CFG_MUSIC,1) && VrMpMusic==NET_MUSIC_RANDOM && netPracticeConfig().music==NET_MUSIC_RANDOM);
    /* a saved choice past the list is the level's own */
    VrMpMusic=NET_MUSIC_CHOICES;CHECK(netMatchConfigFromSettings().music==NET_MUSIC_OWN);
    VrMpMusic=NET_MUSIC_FIRST_TRACK+5;CHECK(netMatchConfigFromSettings().music==NET_MUSIC_FIRST_TRACK+5);
    /* offline: the level's own, whatever was chosen */
    s_state=NET_STATE_OFFLINE;s_round.config.music=NET_MUSIC_FIRST_TRACK+5;
    CHECK(netActiveMusic()==NET_MUSIC_OWN && netActiveMusicTrack()==-1);
    /* the host's row: in the lobby, the next round's; saved; a value past the list refused */
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=s_host_slot=0;s_lobby_state.config=netMatchConfigFromSettings();
    s_lobby_state.config.mode=NET_MODE_DEATHMATCH;
    gevrNetConfigSet(CFG_MUSIC,NET_MUSIC_FIRST_TRACK+9);CHECK(gevrNetConfigGet(CFG_MUSIC)==NET_MUSIC_FIRST_TRACK+9 && VrMpMusic==NET_MUSIC_FIRST_TRACK+9);
    gevrNetConfigSet(CFG_MUSIC,NET_MUSIC_CHOICES);CHECK(gevrNetConfigGet(CFG_MUSIC)==NET_MUSIC_FIRST_TRACK+9);
    /* in a deathmatch: a chosen track plays; co-op and Horde keep their own */
    s_state=NET_STATE_INGAME;s_round.config=s_lobby_state.config;
    CHECK(netActiveMusic()==NET_MUSIC_FIRST_TRACK+9 && netActiveMusicTrack()==9);
    s_round.config.mode=NET_MODE_COOP;CHECK(netActiveMusicTrack()==-1);
    s_round.config.mode=NET_MODE_HORDE;CHECK(netActiveMusicTrack()==-1);
    s_round.config.mode=NET_MODE_DEATHMATCH;s_round.config.music=NET_MUSIC_OWN;CHECK(netActiveMusicTrack()==-1);
    /* Random: from the seed and the round alone; 43 rounds play every track once, never one twice running */
    s_round.config.music=NET_MUSIC_RANDOM;
    for (uint32_t seed=1; seed<4000000000u; seed+=397000013u) {
        int seen[NET_MUSIC_TRACKS]={0},last=-1;
        s_rng_seed=seed;s_round.world_epoch=seed;
        for (int round=0; round<NET_MUSIC_TRACKS; round++, s_round.world_epoch++) {
            const int t=netActiveMusicTrack();
            CHECK(t>=0 && t<NET_MUSIC_TRACKS && t!=last && !seen[t] && netActiveMusicTrack()==t);
            seen[t]=1;last=t;
        }
        CHECK(netActiveMusicTrack()!=last);   /* the 44th round: a new walk round, still not the last */
    }
    /* another seed walks another way */
    s_rng_seed=11;s_round.world_epoch=11;const int a0=netActiveMusicTrack();s_round.world_epoch++;const int a1=netActiveMusicTrack();
    s_rng_seed=12;s_round.world_epoch=12;const int b0=netActiveMusicTrack();s_round.world_epoch++;const int b1=netActiveMusicTrack();
    CHECK(a0!=b0 || a1!=b1);
    s_state=NET_STATE_OFFLINE;
    VrMpMode=mode;VrMpMusic=music;VrMpScenario=scenario;VrMpStage=stage;
    return 0;
}
/* the host's Faces rule (J4): saved, in the config every mode, on the wire, refused past 1, live */
EXPORT int test_core_faces(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,faces=VrMpFaces;
    fixture(0);
    s_state=NET_STATE_OFFLINE;
    CHECK(netMatchFacesShown());   /* offline: always the seats' own */
    for (int m=NET_MODE_DEATHMATCH;m<=NET_MODE_HORDE;m++) {
        VrMpMode=m;VrMpFaces=1;CHECK(netMatchConfigFromSettings().faces_off==0);
        VrMpFaces=0;CHECK(netMatchConfigFromSettings().faces_off==1);
    }
    VrMpMode=NET_MODE_DEATHMATCH;VrMpFaces=0;
    NetMatchConfig c=netMatchConfigFromSettings(),back;
    CHECK(netMatchConfigValid(&c) && c.faces_off==1);
    {
        u8 raw[256];struct netbuf w={.data=raw,.size=sizeof(raw)},r;
        netbufStartWrite(&w);CHECK(!netbufWriteMatchConfig(&w,&c));
        netbufStartReadData(&r,raw,w.wp);memset(&back,0,sizeof(back));
        CHECK(!netbufReadMatchConfig(&r,&back) && back.faces_off==1 && !memcmp(&back,&c,sizeof(c)));
    }
    c.faces_off=2;CHECK(!netMatchConfigValid(&c));
    /* the host's row: live, saved, every mode */
    s_state=NET_STATE_HOSTING_LOBBY;s_local_slot=s_host_slot=0;VrMpFaces=1;s_lobby_state.config=netMatchConfigFromSettings();
    CHECK(gevrNetConfigGet(CFG_FACES)==1 && netMatchFacesShown());
    gevrNetConfigSet(CFG_FACES,0);CHECK(gevrNetConfigGet(CFG_FACES)==0 && VrMpFaces==0 && !netMatchFacesShown());
    gevrNetConfigSet(CFG_FACES,2);CHECK(gevrNetConfigGet(CFG_FACES)==0);
    gevrNetConfigSet(CFG_FACES,1);CHECK(gevrNetConfigGet(CFG_FACES)==1 && VrMpFaces==1 && netMatchFacesShown());
    VrMpMode=NET_MODE_COOP;s_lobby_state.config=netMatchConfigFromSettings();
    gevrNetConfigSet(CFG_FACES,0);CHECK(s_lobby_state.config.faces_off==1 && !netMatchFacesShown());
    s_state=NET_STATE_OFFLINE;CHECK(netMatchFacesShown());
    VrMpMode=mode;VrMpFaces=faces;
    return 0;
}
/* Co-op & Horde Drop Weapon host rule (#409, next protocol) */
EXPORT int test_core_drop_weapon(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,drop=VrMpDropWeapon;
    fixture(0);
    s_state=NET_STATE_OFFLINE;
    CHECK(!gevrDropWeaponEnabled());
    VrMpDropWeapon=1;
    VrMpMode=NET_MODE_COOP; CHECK(netMatchConfigFromSettings().drop_weapon==1);
    VrMpMode=NET_MODE_HORDE; CHECK(netMatchConfigFromSettings().drop_weapon==1);
    VrMpMode=NET_MODE_DEATHMATCH; CHECK(netMatchConfigFromSettings().drop_weapon==0);
    VrMpMode=NET_MODE_COOP;
    NetMatchConfig c=netMatchConfigFromSettings(),back;
    CHECK(netMatchConfigValid(&c) && c.drop_weapon==1);
    {
        u8 raw[256];struct netbuf w={.data=raw,.size=sizeof(raw)},r;
        netbufStartWrite(&w);CHECK(!netbufWriteMatchConfig(&w,&c));
        netbufStartReadData(&r,raw,w.wp);memset(&back,0,sizeof(back));
        CHECK(!netbufReadMatchConfig(&r,&back) && back.drop_weapon==1 && !memcmp(&back,&c,sizeof(c)));
    }
    c.drop_weapon=2;CHECK(!netMatchConfigValid(&c));
    /* live toggle in Co-op and Horde preserves ready state and updates s_round.config */
    s_state=NET_STATE_INGAME;s_local_slot=s_host_slot=0;VrMpDropWeapon=1;
    VrMpMode=NET_MODE_COOP;s_lobby_state.config=s_round.config=netMatchConfigFromSettings();
    s_lobby_state.slots[0].connected=1;s_lobby_state.slots[0].ready=1;
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==1 && gevrDropWeaponEnabled());
    gevrNetConfigSet(CFG_DROP_WEAPON,0);
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==0 && VrMpDropWeapon==0 && !gevrDropWeaponEnabled() && s_lobby_state.slots[0].ready==1);
    gevrNetConfigSet(CFG_DROP_WEAPON,2);CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==0);
    gevrNetConfigSet(CFG_DROP_WEAPON,1);
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==1 && VrMpDropWeapon==1 && gevrDropWeaponEnabled());
    VrMpMode=NET_MODE_HORDE;s_lobby_state.config=s_round.config=netMatchConfigFromSettings();
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==1 && gevrDropWeaponEnabled());
    gevrNetConfigSet(CFG_DROP_WEAPON,0);
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==0 && !gevrDropWeaponEnabled());
    /* Deathmatch refuses Drop Weapon */
    VrMpMode=NET_MODE_DEATHMATCH;s_lobby_state.config=s_round.config=netMatchConfigFromSettings();
    CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==0 && !gevrDropWeaponEnabled());
    gevrNetConfigSet(CFG_DROP_WEAPON,1);CHECK(gevrNetConfigGet(CFG_DROP_WEAPON)==0 && !gevrDropWeaponEnabled());
    s_state=NET_STATE_OFFLINE;VrMpMode=mode;VrMpDropWeapon=drop;
    return 0;
}
/* the Host Options page (J1) and its Custom set's guns (J5): the saved match hosting starts with */
EXPORT int test_core_host_options(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,stage=VrMpStage,weapons=VrMpWeaponSet,length=VrMpLength,max=VrMpMaxPlayers;
    const int botmode=VrMpBotMode,bots=VrMpBotCount,skill=VrMpBotDifficulty,horde=VrHordeStage;
    int custom[4];for(int k=0;k<4;k++)custom[k]=VrMpCustom[k];
    fixture(0);
    s_state=NET_STATE_OFFLINE;
    VrMpMode=NET_MODE_COOP;   /* the page's deathmatch rows whatever the Mode row says */
    VrMpScenario=0;VrMpStage=27;VrMpWeaponSet=4;VrMpLength=2;VrMpMaxPlayers=4;VrMpBotMode=NET_BOT_OFF;VrMpBotCount=3;VrMpBotDifficulty=2;
    for(int k=0;k<4;k++)VrMpCustom[k]=netItem(k)->item;
    CHECK(netHostValue(CFG_SCENARIO)==0 && netHostValue(CFG_STAGE)==netStageIndexOf(27) && netHostValue(CFG_BOT_COUNT)==0);
    /* Scenario: the next one, saved; a team one sizes the players and the Players row will not step */
    CHECK(netHostStep(CFG_SCENARIO,1) && VrMpScenario==1);
    VrMpScenario=NET_SCENARIO_3V3-1;CHECK(netHostStep(CFG_SCENARIO,1) && VrMpScenario==NET_SCENARIO_3V3);
    CHECK(netHostValue(CFG_MAX_PLAYERS)==6 && !netHostStep(CFG_MAX_PLAYERS,1));
    /* Capture the flag and Search and destroy split the host's count, 2 to 8: the row steps
     * (release review 11: it was refused as a fixed size) */
    VrMpScenario=NET_SCENARIO_CTF;VrMpMaxPlayers=4;
    CHECK(netHostValue(CFG_MAX_PLAYERS)==4 && netHostStep(CFG_MAX_PLAYERS,1) && VrMpMaxPlayers==5 && netHostValue(CFG_MAX_PLAYERS)==5);
    VrMpScenario=NET_SCENARIO_SND;VrMpMaxPlayers=8;
    CHECK(netHostStep(CFG_MAX_PLAYERS,1) && VrMpMaxPlayers==2 && netHostStep(CFG_MAX_PLAYERS,-1) && VrMpMaxPlayers==8);
    VrMpMaxPlayers=4;
    VrMpScenario=0;
    /* Level and Players wrap and save */
    CHECK(netHostStep(CFG_STAGE,1) && netHostValue(CFG_STAGE)==netStageIndexOf(27)+1 && VrMpStage==netStage(netStageIndexOf(27)+1)->level_id);
    VrMpMaxPlayers=8;CHECK(netHostStep(CFG_MAX_PLAYERS,1) && VrMpMaxPlayers==2 && netHostStep(CFG_MAX_PLAYERS,-1) && VrMpMaxPlayers==8);
    /* Bots: Off, Fill, then a fixed 1..7, round again; their skill only with bots */
    CHECK(!netHostStep(CFG_BOT_DIFFICULTY,1));
    CHECK(netHostStep(CFG_BOT_COUNT,1) && VrMpBotMode==NET_BOT_FILL && netHostValue(CFG_BOT_COUNT)==1);
    CHECK(netHostStep(CFG_BOT_COUNT,1) && VrMpBotMode==NET_BOT_FIXED && VrMpBotCount==1);
    for(int i=2;i<=7;i++) CHECK(netHostStep(CFG_BOT_COUNT,1) && VrMpBotMode==NET_BOT_FIXED && VrMpBotCount==i);
    CHECK(netHostStep(CFG_BOT_COUNT,1) && VrMpBotMode==NET_BOT_OFF);
    CHECK(netHostStep(CFG_BOT_COUNT,-1) && VrMpBotMode==NET_BOT_FIXED && VrMpBotCount==7);
    CHECK(netHostStep(CFG_BOT_DIFFICULTY,1) && VrMpBotDifficulty==3);
    /* Weapons: a scenario with its own refuses; Custom's four guns step through the list, wrap, save */
    VrMpWeaponSet=NET_WEAPON_SET_CUSTOM-1;CHECK(netHostStep(CFG_WEAPON_SET,1) && VrMpWeaponSet==NET_WEAPON_SET_CUSTOM);
    CHECK(netHostValue(CFG_CUSTOM0+2)==2 && netHostStep(CFG_CUSTOM0+2,1) && VrMpCustom[2]==netItem(3)->item && netHostValue(CFG_CUSTOM0+2)==3);
    CHECK(netHostStep(CFG_CUSTOM0,-1) && VrMpCustom[0]==netItem(netItemCount()-1)->item);
    {
        const NetMatchConfig c=netMatchConfigFromSettings();
        CHECK(c.weapon_set==NET_WEAPON_SET_CUSTOM && c.custom_set[0]==netItem(netItemCount()-1)->item && c.custom_set[2]==netItem(3)->item);
    }
    VrMpScenario=NET_SCENARIO_GUN_GAME;CHECK(!netHostStep(CFG_WEAPON_SET,1));
    VrMpScenario=SCENARIO_YOLT;CHECK(!netHostStep(CFG_GAME_LENGTH,1));
    VrMpScenario=0;
    CHECK(netHostStep(CFG_MUSIC,1) && netHostValue(CFG_MUSIC)==VrMpMusic);
    /* Horde's map: its list, wrapping */
    VrHordeStage=netStage(netHordeStageCount()-1)->level_id;
    CHECK(netHostStep(CFG_HORDE_STAGE,1) && VrHordeStage==netStage(0)->level_id && netHostValue(CFG_HORDE_STAGE)==0);
    {
        char text[256];
        NetMatchConfig c=netMatchConfigFromSettings();c.mode=NET_MODE_DEATHMATCH;
        netMatchConfigText(&c,text,sizeof(text));CHECK(strstr(text,"bots Fixed count 7")!=NULL && strstr(text,"faces on")!=NULL);
    }
    VrMpMode=mode;VrMpScenario=scenario;VrMpStage=stage;VrMpWeaponSet=weapons;VrMpLength=length;VrMpMaxPlayers=max;
    VrMpBotMode=botmode;VrMpBotCount=bots;VrMpBotDifficulty=skill;VrHordeStage=horde;for(int k=0;k<4;k++)VrMpCustom[k]=custom[k];
    return 0;
}
EXPORT int test_core_practice_watch(void) {
    extern int VrMpMode;
    const int mode=VrMpMode,scenario=VrMpScenario,weapons=VrMpWeaponSet,length=VrMpLength,stage=VrMpStage,cheats=VrPracticeCheats;
    fixture(0);
    VrMpMode=NET_MODE_DEATHMATCH;VrMpScenario=0;VrMpWeaponSet=4;VrMpLength=0;VrMpStage=34;VrPracticeCheats=NET_PRACTICE_TURBO;
    CHECK(!netPracticeWatching() && !strcmp(netPracticeScenarioName(),netScenarioName(0)));
    CHECK(netPracticeStep(CFG_SCENARIO,1) && VrMpScenario==0 && netPracticeWatching() && !strcmp(netPracticeScenarioName(),"Watch Bots"));
    CHECK(VrPracticeCheats==(NET_PRACTICE_TURBO|NET_PRACTICE_WATCH));   /* the Cheats kept */
    CHECK(netPracticeStep(CFG_SCENARIO,1) && VrMpScenario==1 && !netPracticeWatching());   /* You Only Live Twice: no Watch */
    CHECK(!strcmp(netPracticeScenarioName(),netScenarioName(1)) && !(VrPracticeCheats&NET_PRACTICE_WATCH));
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==0 && netPracticeWatching());   /* back: Watch Bots */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==0 && !netPracticeWatching());   /* Normal */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_SND && !netPracticeWatching());   /* wraps to the last */
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CTF && !netPracticeWatching());
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_CATCH_ODDJOB && !netPracticeWatching());
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_ODDJOB_HATS && !netPracticeWatching());
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_GUN_GAME && netPracticeWatching());
    CHECK(!strcmp(netPracticeScenarioName(),"Watch Gun Game") && VrMpWeaponSet==0);
    CHECK(netPracticeStep(CFG_SCENARIO,-1) && VrMpScenario==NET_SCENARIO_GUN_GAME && !netPracticeWatching());
    CHECK(!strcmp(netPracticeScenarioName(),"Gun Game"));
    /* a watch saved, a scenario without one: the scenario's own name */
    VrPracticeCheats|=NET_PRACTICE_WATCH;VrMpScenario=1;CHECK(!netPracticeWatching());
    /* every scenario reached once, each watchable one twice, either way round */
    for (int dir=-1;dir<=1;dir+=2) {
        int seen=0;VrMpScenario=0;VrPracticeCheats=0;
        for (int i=0;i<64 && seen<netScenarioCount()+2;i++) { CHECK(netPracticeStep(CFG_SCENARIO,dir));seen++;if(VrMpScenario==0&&!netPracticeWatching())break; }
        CHECK(seen==netScenarioCount()+2);
    }
    /* the Watch shares PracticeCheats with the Cheats page: a cheat toggled, and the pause window's
     * rules in a watched match, keep it (release review 10: both cleared it, back to playing) */
    VrMpScenario=0;VrPracticeCheats=NET_PRACTICE_WATCH;CHECK(netPracticeWatching());
    netPracticeToggleCheat(NET_FUN_DK);CHECK(netPracticeWatching() && netPracticeCheat(NET_FUN_DK));
    netPracticeToggleCheat(NET_PRACTICE_TURBO);CHECK(netPracticeWatching() && netPracticeCheat(NET_PRACTICE_TURBO));
    netPracticeToggleCheat(NET_PRACTICE_WATCH);CHECK(netPracticeWatching());   /* not a cheat: the Scenario row's */
    netPracticeToggleCheat(NET_FUN_DK);CHECK(netPracticeWatching() && !netPracticeCheat(NET_FUN_DK));
    {
        const int maxp=VrMpMaxPlayers,botMode=VrMpBotMode,botCount=VrMpBotCount,lobby=VrMpLobby,warmup=VrMpWarmup,fun=VrMpFunFlags;
        s_practice=true;NetMatchConfig c=netPracticeConfig();
        for(int i=1;i<GEVR_MAX_PLAYERS;i++)memset(&s_lobby_state.slots[i],0,sizeof(s_lobby_state.slots[i]));
        netLobbySetConfig(&c);
        gevrNetConfigSet(CFG_FUN_FLAGS,NET_FUN_PAINTBALL);
        CHECK(VrPracticeCheats==(NET_PRACTICE_WATCH|NET_PRACTICE_TURBO|NET_FUN_PAINTBALL) && netPracticeWatching());
        gevrNetConfigSet(CFG_GAME_LENGTH,(gevrNetConfigGet(CFG_GAME_LENGTH)+1)%4);
        CHECK(netPracticeWatching() && !strcmp(netPracticeScenarioName(),"Watch Bots"));
        s_practice=false;
        VrMpMaxPlayers=maxp;VrMpBotMode=botMode;VrMpBotCount=botCount;VrMpLobby=lobby;VrMpWarmup=warmup;VrMpFunFlags=fun;
    }
    VrMpMode=mode;VrMpScenario=scenario;VrMpWeaponSet=weapons;VrMpLength=length;VrMpStage=stage;VrPracticeCheats=cheats;
    return 0;
}
EXPORT int test_core_round_prompts(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    s_lobby_state.slots[3].ready=0;netHostStartRoundNow();
    CHECK(s_start_requested && !s_next_round_at_us);
    char message[128];s_local_slot=3;netRoundNoticeText(message,sizeof(message));CHECK(strstr(message,"READY"));
    s_lobby_state.slots[3].spectator=1;netRoundNoticeText(message,sizeof(message));CHECK(strstr(message,"READY"));
    s_lobby_state.config.scenario=5;s_lobby_state.slots[3].team=NET_TEAM_NONE;
    netRoundNoticeText(message,sizeof(message));CHECK(strstr(message,"CHOOSE TEAM"));
    s_lobby_state.config.scenario=0;s_lobby_state.slots[3].ready=1;
    s_vote_requested=true;s_lobby_state.config.next_round=NET_NEXT_VOTE;netClearVotes(-1);
    netRoundNoticeText(message,sizeof(message));CHECK(strstr(message,"VOTES"));
    s_vote[0][3]=0;s_vote[1][3]=4;netRoundNoticeText(message,sizeof(message));CHECK(!strstr(message,"VOTES"));
    s_vote[0][3]=-1;netRoundNoticeTextFit(message,sizeof(message),1);CHECK(strstr(message,"VOTE") && strlen(message)<=18);
    s_vote[0][3]=0;
    s_countdown_end_us=clock_us+10000000;netRoundNoticeText(message,sizeof(message));CHECK(!message[0]);
    s_countdown_end_us=0;s_server_peer=&hit_peers[0];s_start_requested=s_vote_requested=false;
    roundNoticePacket(&hit_peers[1],7,10000,5);CHECK(!s_start_requested && !s_warmup_end_us);
    for(int length=0;length<5;length++){roundNoticePacket(s_server_peer,7,10000,length);CHECK(!s_start_requested);}
    roundNoticePacket(s_server_peer,16|7,10000,5);CHECK(!s_start_requested);
    roundNoticePacket(s_server_peer,8,10000,5);CHECK(!s_start_requested);
    roundNoticePacket(s_server_peer,7,120001,5);CHECK(!s_start_requested);
    roundNoticePacket(s_server_peer,3,10000,5);CHECK(!s_start_requested);
    roundNoticePacket(s_server_peer,7,10000,6);CHECK(!s_start_requested);
    roundNoticePacket(s_server_peer,7,10000,5);CHECK(s_start_requested && s_vote_requested && netWarmupSecondsLeft()==10);
    roundNoticePacket(s_server_peer,0,0,5);CHECK(!s_start_requested && !s_vote_requested && !s_warmup_end_us);
    s_local_slot=0;s_server_peer=NULL;netHostRequestVotes();CHECK(s_vote_requested);
    s_vote_requested=false;s_lobby_state.config.next_round=NET_NEXT_SHUFFLE;netHostRequestVotes();CHECK(!s_vote_requested);
    return 0;
}
EXPORT int test_core_host_kick(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    disconnected_peer=NULL;disconnect_reason=0;
    for(int i=1;i<4;i++){s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(uintptr_t)(1u<<i);}
    s_lobby_state.slots[1].spectator=1;s_lobby_state.slots[1].loaded=0;s_vote[0][1]=2;
    CHECK(!netHostKickPlayer(-1) && !netHostKickPlayer(0) && !netHostKickPlayer(8));
    /* Older protocol-17 guests interpret a server disconnect as host loss.
     * Require their authenticated capability before using the kick reason. */
    CHECK(!netHostCanKickPlayer(1) && !netHostKickPlayer(1));
    u8 raw[2]={NET_CLIENT_CAP_KICK,0};struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartReadData(&b,raw,1);netReceiveClientCaps(&hit_peers[2],1,&b,9);CHECK(!netHostCanKickPlayer(1));
    netbufStartReadData(&b,raw,0);netReceiveClientCaps(&hit_peers[1],1,&b,8);CHECK(!netHostCanKickPlayer(1));
    netbufStartReadData(&b,raw,2);netReceiveClientCaps(&hit_peers[1],1,&b,10);CHECK(!netHostCanKickPlayer(1));
    netbufStartReadData(&b,raw,1);netReceiveClientCaps(&hit_peers[1],1,&b,9);CHECK(netHostCanKickPlayer(1));
    CHECK(netHostKickPlayer(1));
    CHECK(disconnected_peer==&hit_peers[1] && disconnect_reason==NET_DISCONNECT_KICKED);
    CHECK(!netLobbySlotConnected(1) && !s_client_peers[1] && !hit_peers[1].data && s_vote[0][1]<0);
    CHECK(!s_client_can_be_kicked[1]);
    CHECK(netLobbySlotConnected(2) && netLobbySlotConnected(3));
    CHECK(!netHostKickPlayer(1));s_local_slot=2;CHECK(!netHostKickPlayer(3));
    /* Only the current host's intentional disconnect exits to the launcher. */
    s_server_peer=&hit_peers[0];launcher_stops=launcher_restarts=0;
    s_host=(ENetHost*)1;netSendClientCaps();
    CHECK(sent_size==9 && sent_data[6]==NET_MSG_CLIENT_CAPS && sent_data[7]==2 &&
          sent_data[8]==(NET_CLIENT_CAP_KICK|NET_CLIENT_CAP_NO_RADAR));
    s_host=NULL;
    CHECK(!netClientKickDisconnected(&hit_peers[1],NET_DISCONNECT_KICKED));
    CHECK(!netClientKickDisconnected(s_server_peer,0) && s_state==NET_STATE_INGAME);
    CHECK(netClientKickDisconnected(s_server_peer,NET_DISCONNECT_KICKED));
    CHECK(s_state==NET_STATE_OFFLINE && !s_server_peer && launcher_stops==1 && launcher_restarts==1);
    return 0;
}
/* No radar: the host removes only a guest whose app said it lacks the rule. */
static void caps(int slot,unsigned value) {
    u8 raw[1]={(u8)value};struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartReadData(&b,raw,1);netReceiveClientCaps(&hit_peers[slot],slot,&b,9);
}
EXPORT int test_core_no_radar_caps(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_HOSTING_LOBBY;
    for(int i=1;i<4;i++){s_client_peers[i]=&hit_peers[i];hit_peers[i].data=(void*)(uintptr_t)(1u<<i);}
    caps(1,NET_CLIENT_CAP_KICK);                          /* v0.4.11 */
    caps(2,NET_CLIENT_CAP_KICK|NET_CLIENT_CAP_NO_RADAR);  /* this build */
    /* slot 3 has not said yet */
    disconnected_peer=NULL;disconnect_reason=0;hud_messages=0;
    /* The rule off: older apps still play. */
    CHECK(netHostRemoveOldForNoRadar()==0 && netLobbySlotConnected(1) && !disconnected_peer);
    /* Pending for the next round: the older app is removed with the kick reason, in the lobby without a HUD line. */
    s_lobby_state.config.fun_flags=NET_FUN_NO_RADAR;
    CHECK(netHostRemoveOldForNoRadar()==1);
    CHECK(!netLobbySlotConnected(1) && disconnected_peer==&hit_peers[1] && disconnect_reason==NET_DISCONNECT_KICKED);
    CHECK(netLobbySlotConnected(2) && netLobbySlotConnected(3) && hud_messages==0);
    CHECK(netHostRemoveOldForNoRadar()==0);
    /* Live in this round, no longer pending: a guest that says it is older goes, and the host is told. */
    s_state=NET_STATE_INGAME;s_lobby_state.config.fun_flags=0;s_round.config.fun_flags=NET_FUN_NO_RADAR;
    caps(3,NET_CLIENT_CAP_KICK);
    CHECK(netHostRemoveOldForNoRadar()==1 && !netLobbySlotConnected(3) && netLobbySlotConnected(2) && hud_messages==1);
    /* A dropped slot forgets its capabilities; a returning guest is asked again. */
    CHECK(!s_client_caps_known[1] && !s_client_caps_known[3]);
    /* A guest never removes anyone. */
    s_lobby_state.slots[1].connected=1;s_client_peers[1]=&hit_peers[1];hit_peers[1].data=(void*)(intptr_t)2;caps(1,NET_CLIENT_CAP_KICK);
    s_host_slot=2;CHECK(netHostRemoveOldForNoRadar()==0 && netLobbySlotConnected(1));
    return 0;
}
static void hitFixture(void) {
    fixture(0);netLatchRoundSettings();s_max_players=4;s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    clock_us=10000000;damage_count=kill_on_damage=0;VrHostEqualization=1;VrHostLatencyCapMs=50;
    memset(hit_players,0,sizeof(hit_players));memset(hit_peers,0,sizeof(hit_peers));
    for(int i=0;i<4;i++) {
        g_playerPointers[i]=&hit_players[i];s_client_peers[i]=&hit_peers[i];
        hit_peers[i].state=ENET_PEER_STATE_CONNECTED;hit_peers[i].lastReceiveTime=enet_time_get();
        hit_peers[i].roundTripTime=i==1?20:i==2?60:180;hit_peers[i].data=(void*)(uintptr_t)(1u<<i);
        netClockSample(&s_clock_sync[i],clock_us-2000,clock_us-1000,clock_us-1000,clock_us);
    }
}
static int queued(void) {int n=0;for(int i=0;i<NET_HOST_HIT_CAPACITY;i++)n+=s_host_hits[i].active;return n;}
static void shoot(int target) {netSendHitReport(target,ITEM_WPPK,0,1,2,3,.5f);}
EXPORT int test_core_host_delay(void) {
    hitFixture();shoot(3);shoot(2);shoot(1);
    CHECK(!damage_count && queued()==3);
    for(int ms=5;ms<=50;ms+=5) {clock_us=10000000+ms*1000;netDrainHostHits();}
    CHECK(damage_count==3 && !queued());
    CHECK(damage_target[0]==1 && damage_time[0]==10010000);
    CHECK(damage_target[1]==2 && damage_time[1]==10030000);
    CHECK(damage_target[2]==3 && damage_time[2]==10050000);
    CHECK(netGetSlotHostDelayMs(0)==0 && netGetSlotHostDelayMs(-1)==0);
    char text[128];netHostEqualizationText(text,sizeof(text));CHECK(strstr(text,"P2=10ms") && strstr(text,"P4=50ms"));
    hit_peers[1].lastReceiveTime=0;CHECK(netGetSlotHostDelayMs(1)==0);shoot(1);CHECK(damage_count==4);
    hit_peers[2].lastReceiveTime=enet_time_get()-5001;CHECK(netGetSlotHostDelayMs(2)==0);
    hit_peers[3].state=ENET_PEER_STATE_DISCONNECTED;CHECK(netGetSlotHostDelayMs(3)==0);
    hitFixture();shoot(1);netSetHostEqualization(0,50);netDrainHostHits();CHECK(damage_count==1 && !queued());
    shoot(2);CHECK(damage_count==2);netSetHostEqualization(1,80);shoot(3);
    clock_us+=40000;netSetHostEqualization(1,40);netDrainHostHits();CHECK(damage_count==3 && !queued());
    netSetHostEqualization(1,500);unsigned cap;CHECK(netGetHostEqualization(&cap) && cap==80);
    s_host_slot=1;netSetHostEqualization(0,0);CHECK(netGetHostEqualization(&cap) && cap==80);
    // Incoming pre-death lethal shot resolves before a queued host shot; both trade.
    hitFixture();kill_on_damage=1;shoot(2);clock_us+=30000;
    NetHitReport trade={s_combat_epoch,clock_us-30000,s_hit_life[2],s_hit_life[0],1,1,0,ITEM_WPPK,0,1,2,3,1};
    unsigned u;CHECK(netAcceptHit(2,&trade,&u));netProcessHitReport(2,&trade,u);netDrainHostHits();
    CHECK(damage_count==2 && hit_players[0].bonddead && hit_players[2].bonddead);
    kill_on_damage=0;clock_us+=150000;
    trade.shot_us=10030000;trade.hit_id=2;CHECK(netAcceptHit(2,&trade,&u));netProcessHitReport(2,&trade,u);CHECK(damage_count==3);
    trade.shot_us=clock_us;trade.hit_id=3;CHECK(!netAcceptHit(2,&trade,&u)); // Fired after death, even inside arrival grace.
    trade.weapon=ITEM_GRENADE;CHECK(netAcceptHit(2,&trade,&u));netProcessHitReport(2,&trade,u);CHECK(damage_count==4);
    hitFixture();shoot(99);netSendHitReport(1,ITEM_WPPK,0,NAN,0,0,1);netSendHitReport(1,ITEM_WPPK,0,0,0,0,-1);
    CHECK(!queued() && !damage_count);
    s_phase=NET_PHASE_WAITING;shoot(1);CHECK(!queued());
    s_phase=NET_PHASE_WARMUP;shoot(1);clock_us+=10000;netDrainHostHits();CHECK(damage_count==1);
    return 0;
}
EXPORT int test_core_host_delay_lifecycle(void) {
    hitFixture();for(int i=0;i<NET_HOST_HIT_CAPACITY+20;i++)shoot(1);
    CHECK(queued()==NET_HOST_HIT_CAPACITY && damage_count==20 && s_hit_overflow_warned);
    clock_us+=10000;netDrainHostHits();CHECK(damage_count==NET_HOST_HIT_CAPACITY+20 && !queued());
    hitFixture();shoot(1);netInvalidateHitSlot(1);clock_us+=10000;netDrainHostHits();CHECK(!damage_count && !queued());
    shoot(2);netInvalidateHitSlot(0);clock_us+=30000;netDrainHostHits();CHECK(!damage_count);
    shoot(1);netForgetPlayerScore(1);clock_us+=10000;netDrainHostHits();CHECK(!damage_count);
    shoot(2);netTransitionRoundPhase(NET_PHASE_WARMUP);clock_us+=30000;netDrainHostHits();CHECK(!damage_count);
    shoot(1);netResetLobbyState();clock_us+=10000;netDrainHostHits();CHECK(!damage_count);
    hitFixture();shoot(1);s_local_slot=1;ENetPeer oldhost={0};netHostLost(&oldhost);
    CHECK(!queued());netDrainHostHits();CHECK(!damage_count);
    hitFixture();s_round.config.scenario=5;s_round.config.friendly_fire=0;
    s_round.team[0]=s_round.team[1]=NET_TEAM_RED;shoot(1);CHECK(!queued());
    s_round.team[2]=NET_TEAM_BLUE;shoot(2);CHECK(queued()==1);
    s_round.team[2]=NET_TEAM_RED;clock_us+=30000;netDrainHostHits();CHECK(!damage_count && !queued());
    return 0;
}
EXPORT int test_core_score_boundary(void) {
    hitFixture();s_phase=NET_PHASE_WARMUP;
    for(int i=0;i<4;i++) {
        g_playerPlayerData[i].kill_count=7;g_playerPlayerData[i].killed_gg_owner_count=3;
        g_playerPlayerData[i].gevr_score_bank=5;g_playerPlayerData[i].flag_counter=2;g_playerPlayerData[i].order_out_in_yolt=1;
        for(int j=0;j<4;j++)g_playerPlayerData[i].kill_counts[j]=4;
    }
    s_round.departed_score[0]=10;s_round.departed_score[1]=-3;shoot(1);
    s_round_reset_loading=s_start_after_load=true;netReadyProgress();
    CHECK(s_phase==NET_PHASE_IN_PROGRESS && !s_round_reset_loading && !queued());
    for(int i=0;i<4;i++) {
        CHECK(!g_playerPlayerData[i].kill_count && !g_playerPlayerData[i].killed_gg_owner_count);
        CHECK(!g_playerPlayerData[i].gevr_score_bank && !g_playerPlayerData[i].flag_counter && !g_playerPlayerData[i].order_out_in_yolt);
        for(int j=0;j<4;j++)CHECK(!g_playerPlayerData[i].kill_counts[j]);
    }
    CHECK(!s_round.departed_score[0] && !s_round.departed_score[1]);
    g_playerPlayerData[0].kill_counts[1]=8;netTransitionRoundPhase(NET_PHASE_IN_PROGRESS);
    CHECK(g_playerPlayerData[0].kill_counts[1]==8);
    s_phase=NET_PHASE_WARMUP;s_waiting_for_match_snapshot=true;netTransitionRoundPhase(NET_PHASE_IN_PROGRESS);
    CHECK(g_playerPlayerData[0].kill_counts[1]==8);
    return 0;
}

static void receiveClockBody(int slot,ENetPeer *peer,NetClockExchange c) {
    u8 raw[64];struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&b);netbufWriteClock(&b,&c);netbufStartReadData(&b,raw,b.wp);netReceiveClock(peer,slot,&b);
}
EXPORT int test_core_clock_exchange(void) {
    hitFixture();memset(&s_clock_sync[1],0,sizeof(s_clock_sync[1]));netClockTick();
    NetClockExchange c=s_clock_pending[1];CHECK(c.nonce && c.epoch==s_combat_epoch);
    c.reply=1;c.t1=c.t0+100000000+30000;c.t2=c.t1+1000;clock_us=c.t0+61000;
    receiveClockBody(1,&hit_peers[2],c);CHECK(!netClockBest(&s_clock_sync[1],clock_us));
    c.nonce++;receiveClockBody(1,&hit_peers[1],c);CHECK(!netClockBest(&s_clock_sync[1],clock_us));
    c.nonce--;receiveClockBody(1,&hit_peers[1],c);CHECK(netClockBest(&s_clock_sync[1],clock_us));
    uint64_t mapped;unsigned uncertainty;
    CHECK(netMapShotTime(1,c.t1-10000,&mapped,&uncertainty) && mapped==c.t0+20000 && uncertainty==30000);
    CHECK(!s_clock_pending[1].nonce);
    unsigned cursor=s_clock_sync[1].cursor;receiveClockBody(1,&hit_peers[1],c);CHECK(s_clock_sync[1].cursor==cursor);
    c.epoch++;receiveClockBody(1,&hit_peers[1],c);CHECK(s_clock_sync[1].cursor==cursor);
    s_local_slot=1;s_host_slot=0;s_server_peer=&hit_peers[0];s_state=NET_STATE_INGAME;
    clock_us=110100000;c=(NetClockExchange){.epoch=s_combat_epoch,.nonce=123,.t0=10100000};
    sent_size=0;receiveClockBody(0,&hit_peers[2],c);CHECK(!sent_size);
    receiveClockBody(0,s_server_peer,c);CHECK(sent_size==8+NET_CLOCK_EXCHANGE_BYTES);
    struct netbuf b;netbufStartReadData(&b,sent_data+8,sent_size-8);NetClockExchange reply;
    CHECK(netbufReadClock(&b,&reply) && reply.reply && reply.nonce==123 && reply.t0==10100000 && reply.t1==clock_us && reply.t2==clock_us);
    hitFixture();memset(s_clock_sync,0,sizeof(s_clock_sync));netClockTick();c=s_clock_pending[1];
    clock_us+=600000;netClockTick();CHECK(s_clock_pending[1].nonce==c.nonce); // Do not overwrite a slow pending probe.
    clock_us+=500001;netClockTick();CHECK(s_clock_pending[1].nonce!=c.nonce);
    return 0;
}
static void receiveHitBody(int shooter,NetHitReport h) {
    u8 raw[128];struct netbuf b={.data=raw,.size=sizeof(raw)};
    netbufStartWrite(&b);netbufWriteHitReport(&b,&h);netbufStartReadData(&b,raw,b.wp);netReceiveHitReport(shooter,&b);
}
static NetHitReport remoteHit(int shooter,int target,unsigned id,uint64_t stamp) {
    NetHitReport h={s_combat_epoch,stamp,s_hit_life[shooter],s_hit_life[target],id,id,target,ITEM_WPPK,0,1,2,3,1};return h;
}
EXPORT int test_core_timed_hits(void) {
    hitFixture();netClockSample(&s_clock_sync[1],clock_us-2000,clock_us-1000+100000000,clock_us-1000+100000000,clock_us);
    // Remove equal-RTT old sample so the test represents one consistent client clock.
    memset(&s_clock_sync[1],0,sizeof(s_clock_sync[1]));
    CHECK(netClockSample(&s_clock_sync[1],clock_us-2000,clock_us-1000+100000000,clock_us-1000+100000000,clock_us));
    NetHitReport h=remoteHit(1,0,1,clock_us+100000000-1000);
    receiveHitBody(1,h);CHECK(damage_count==1);receiveHitBody(1,h);CHECK(damage_count==1);
    h.hit_id=2;receiveHitBody(1,h);CHECK(damage_count==2); // A second pellet keeps the shot ID but has its own hit ID.
    h.hit_id=3;h.target_life++;receiveHitBody(1,h);CHECK(damage_count==2);h.target_life--;
    h.shooter_life++;receiveHitBody(1,h);CHECK(damage_count==2);h.shooter_life--;
    h.epoch++;receiveHitBody(1,h);CHECK(damage_count==2);h.epoch--;
    h.shot_us=clock_us+100000000-500001;receiveHitBody(1,h);CHECK(damage_count==2);
    h.shot_us=clock_us+100000000+51001;receiveHitBody(1,h);CHECK(damage_count==2);
    h.shot_us=UINT64_MAX;receiveHitBody(1,h);CHECK(damage_count==2);
    h.shot_us=clock_us+100000000-1000;h.damage=NAN;receiveHitBody(1,h);CHECK(damage_count==2);h.damage=1;
    s_hit_death_us[1]=clock_us-10000;receiveHitBody(1,h);CHECK(damage_count==2); // Shot actually happened after death.
    h.shot_us=s_hit_death_us[1]+100000000-1000;receiveHitBody(1,h);CHECK(damage_count==3);
    h.hit_id=4;h.shot_us=s_hit_death_us[1]+100000000-150001;receiveHitBody(1,h);CHECK(damage_count==3);
    h.weapon=ITEM_GRENADE;h.shot_us=clock_us+100000000;receiveHitBody(1,h);CHECK(damage_count==4);
    uint32_t previous=s_hit_life[0];CHECK(netAcceptRespawn(0,s_combat_epoch,previous,netNextLife(previous)));
    h.hit_id=5;receiveHitBody(1,h);CHECK(damage_count==4); // Old target-life damage cannot hit its respawn.
    h.target_life=s_hit_life[0];receiveHitBody(1,h);CHECK(damage_count==5);
    CHECK(!netAcceptRespawn(0,s_combat_epoch,previous,netNextLife(previous)));
    CHECK(!netAcceptRespawn(0,s_combat_epoch+1,s_hit_life[0],netNextLife(s_hit_life[0])));
    CHECK(!netAcceptRespawn(0,s_combat_epoch,s_hit_life[0],s_hit_life[0]+2));
    hitFixture();netBeginLocalShot();NetHitReport a=netMakeLocalHit(s_local_slot,1,ITEM_SHOTGUN,0,1,2,3,1);
    clock_us+=1000;NetHitReport b=netMakeLocalHit(s_local_slot,1,ITEM_SHOTGUN,0,1,2,3,1);netEndLocalShot();
    CHECK(a.shot_id==b.shot_id && a.shot_us==b.shot_us && a.hit_id!=b.hit_id);
    NetHitReport c=netMakeLocalHit(s_local_slot,1,ITEM_WPPK,0,1,2,3,1);CHECK(c.shot_id!=a.shot_id && c.shot_us==clock_us);
    shoot(1);CHECK(queued()==1);CHECK(netAcceptRespawn(1,s_combat_epoch,s_hit_life[1],netNextLife(s_hit_life[1])));
    clock_us+=20000;netDrainHostHits();CHECK(!damage_count && !queued());
    // Owner death uses synchronized time and life; older movement cannot reset it.
    struct netplayermove m={0};m.epoch=s_combat_epoch;m.life_id=s_hit_life[2];m.tick=5;m.dead=1;m.death_us=clock_us-5000;
    netObserveHitMove(2,&m);CHECK(s_hit_death_us[2]==clock_us-5000);
    m.dead=0;m.tick=6;netObserveHitMove(2,&m);CHECK(s_hit_death_us[2]);
    CHECK(netAcceptRespawn(2,s_combat_epoch,s_hit_life[2],netNextLife(s_hit_life[2])));CHECK(!s_hit_death_us[2]);
    m.tick=7;m.dead=1;netObserveHitMove(2,&m);CHECK(!s_hit_death_us[2]); // Movement still belongs to old life.
    return 0;
}
EXPORT int test_core_combat_identity(void) {
    hitFixture();s_hit_life[1]=7;s_hit_life[2]=9;
    u8 raw[192];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);netWriteRoundSettings(&b);
    unsigned len=b.wp;NetRoundSettings r;netbufStartReadData(&b,raw,len);CHECK(netReadRoundSettings(&b,&r));
    CHECK(r.combat_epoch==s_combat_epoch && r.life[1]==7 && r.life[2]==9);
    for(unsigned n=0;n<len;n++){netbufStartReadData(&b,raw,n);CHECK(!netReadRoundSettings(&b,&r));}
    netbufStartReadData(&b,raw,len);CHECK(netReadRoundSettings(&b,&r));
    s_hit_life[0]=2;netImportCombatIdentity(&r);CHECK(s_hit_life[0]==2); // A lagging snapshot cannot revert local respawn.
    r.life[2]=10;netImportCombatIdentity(&r);CHECK(s_hit_life[2]==10);
    uint64_t epoch=s_combat_epoch;netResetCombatEpoch();CHECK(s_combat_epoch!=epoch && s_hit_life[1]==1);
    netImportCombatIdentity(&r);CHECK(s_combat_epoch==epoch && s_hit_life[1]==7);
    shoot(1);CHECK(queued());s_state=NET_STATE_MIGRATING;netDrainHostHits();CHECK(!queued());
    s_state=NET_STATE_INGAME;s_host_slot=s_local_slot=1;netResetCombatEpoch();CHECK(s_combat_epoch!=epoch);
    CHECK(!netClockBest(&s_clock_sync[2],clock_us));
    NetHitReport h=remoteHit(2,0,1,clock_us);h.epoch=epoch;unsigned uncertainty;
    CHECK(!netAcceptHit(2,&h,&uncertainty));
    return 0;
}

static void receiveDamageBody(ENetPeer *peer,int shooter,NetHitReport h,int extra) {
    u8 raw[128];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);netbufWriteHitReport(&b,&h);
    if(extra)netbufWriteU8(&b,0);netbufStartReadData(&b,raw,b.wp);netReceiveDamageEvent(peer,shooter,&b);
}
static void receiveRespawnBody(ENetPeer *peer,int slot,uint64_t epoch,uint32_t previous,uint32_t next) {
    u8 raw[64];struct netbuf b={.data=raw,.size=sizeof(raw)};netbufStartWrite(&b);
    netbufWriteU8(&b,1);netbufWriteF32(&b,90);netbufWriteU64(&b,epoch);netbufWriteU32(&b,previous);netbufWriteU32(&b,next);
    netbufStartReadData(&b,raw,b.wp);netReceiveRespawn(peer,slot,&b,raw,b.size);
}
EXPORT int test_core_owner_packets(void) {
    hitFixture();s_local_slot=1;s_host_slot=0;s_server_peer=&hit_peers[0];
    NetHitReport h=remoteHit(2,1,1,clock_us);receiveDamageBody(&hit_peers[2],2,h,0);CHECK(!damage_count);
    receiveDamageBody(s_server_peer,2,h,1);CHECK(!damage_count);
    receiveDamageBody(s_server_peer,2,h,0);CHECK(damage_count==1);
    uint32_t previous=s_hit_life[1];CHECK(netAcceptRespawn(1,s_combat_epoch,previous,netNextLife(previous)));
    receiveDamageBody(s_server_peer,2,h,0);CHECK(damage_count==1);
    h.target_life=s_hit_life[1];receiveDamageBody(s_server_peer,2,h,0);CHECK(damage_count==2);
    h.epoch++;receiveDamageBody(s_server_peer,2,h,0);CHECK(damage_count==2);
    // A client polling host queues must retain its original owner death time.
    struct netplayermove m={0};m.dead=1;m.tick=1;netSendLocalPlayerMove(&m);uint64_t death=s_local_death_us[s_local_slot];CHECK(death);
    clock_us+=20000;netDrainHostHits();netSendLocalPlayerMove(&m);CHECK(s_local_death_us[s_local_slot]==death);
    hitFixture();static PropRecord prop;hit_players[1].prop=&prop;respawn_calls=0;
    previous=s_hit_life[1];s_remote_moves[1].dead=1;s_remote_moves[1].death_us=clock_us;s_remote_active[1]=true;
    receiveRespawnBody(&hit_peers[2],1,s_combat_epoch,previous,netNextLife(previous));CHECK(!respawn_calls);
    receiveRespawnBody(&hit_peers[1],1,s_combat_epoch+1,previous,netNextLife(previous));CHECK(!respawn_calls);
    receiveRespawnBody(&hit_peers[1],1,s_combat_epoch,previous,previous+2);CHECK(!respawn_calls);
    receiveRespawnBody(&hit_peers[1],1,s_combat_epoch,previous,netNextLife(previous));CHECK(respawn_calls==1);
    CHECK(s_hit_life[1]==netNextLife(previous) && !s_remote_moves[1].dead && !s_remote_moves[1].death_us && !s_remote_active[1]);
    receiveRespawnBody(&hit_peers[1],1,s_combat_epoch,previous,netNextLife(previous));CHECK(respawn_calls==1);
    hitFixture();s_round_reset_loading=s_start_after_load=true;memset(&s_clock_sync[1],0,sizeof(s_clock_sync[1]));
    netReadyProgress();CHECK(s_round_reset_loading);
    netClockTick();NetClockExchange c=s_clock_pending[1];c.reply=1;c.t1=c.t0+1000;c.t2=c.t1;clock_us+=2000;
    receiveClockBody(1,&hit_peers[1],c);CHECK(!s_round_reset_loading && s_phase==NET_PHASE_IN_PROGRESS);
    return 0;
}

/* Issue #88: slots 4..7 through the packets that grew with the player count,
 * the team rules, damage, voice, start pads and the combat epoch. */
/* The host's player count: any stage, never below who is connected, a team
 * scenario's own size, and in a match from the next load. */
EXPORT int test_core_player_count(void) {
    fixture(0);   /* hosting the lobby, slots 0..3 connected */
    NetMatchConfig c=s_lobby_state.config;
    CHECK(c.max_players==4);
    c.stage=32;c.max_players=8;netLobbySetConfig(&c);   /* eight on Egypt */
    CHECK(s_lobby_state.config.max_players==8 && s_max_players==8 && netGetMaxPlayers()==8);
    CHECK(netLobbyMinPlayers()==4);
    c.max_players=3;netLobbySetConfig(&c);CHECK(s_lobby_state.config.max_players==8);
    /* a departed player's gap at slot 3, a player in slot 5: six or more */
    s_lobby_state.slots[3].connected=0;s_lobby_state.slots[5].connected=1;
    CHECK(netLobbyMinPlayers()==6);
    c.max_players=5;netLobbySetConfig(&c);CHECK(s_lobby_state.config.max_players==8);
    c.max_players=6;netLobbySetConfig(&c);CHECK(s_lobby_state.config.max_players==6 && s_max_players==6);
    /* 2v2 takes its four, its slots stay open to slot 5; 2v1 cannot take four */
    c.scenario=5;netLobbySetConfig(&c);
    CHECK(s_lobby_state.config.scenario==5 && netGetMaxPlayers()==4 && s_max_players==6);
    c.scenario=7;netLobbySetConfig(&c);CHECK(s_lobby_state.config.scenario==5);
    /* in a match the count changes at the next load */
    c.scenario=0;c.max_players=8;netLobbySetConfig(&c);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;
    c.max_players=7;netLobbySetConfig(&c);
    CHECK(s_lobby_state.config.max_players==7 && s_max_players==8 && netGetMaxPlayers()==8);
    netLatchRoundSettings();CHECK(s_max_players==7 && netGetMaxPlayers()==7);
    /* the lobby page's row, saved for the next session */
    gevrNetConfigSet(CFG_MAX_PLAYERS,6);CHECK(s_lobby_state.config.max_players==6 && VrMpMaxPlayers==6);
    gevrNetConfigSet(CFG_MAX_PLAYERS,9);CHECK(s_lobby_state.config.max_players==6);
    s_state=NET_STATE_HOSTING_LOBBY;
    return 0;
}

/* 2026-12-03 report: a Quest host's Team 4v4 with a browser spectator. Every
 * connection holds one of the eight slots, so the sides could fill to 4 v 3 at
 * most, and the exact roster rule held START at "Waiting for ready" for good. */
EXPORT int test_core_team_spectator_place(void) {
    fixture(NET_SCENARIO_4V4);
    for(int i=4;i<GEVR_MAX_PLAYERS;i++) {s_lobby_state.slots[i].connected=1;s_lobby_state.slots[i].ready=1;s_lobby_state.slots[i].loaded=1;}
    s_max_players=GEVR_MAX_PLAYERS;   /* the match's eight places */
    s_lobby_state.slots[7].spectator=NET_SPECTATOR_PERMANENT;s_lobby_state.slots[7].ready=0;
    CHECK(netTeamPlacesHeld()==1);
    for(int i=0;i<4;i++) CHECK(netSetSlotTeam(i,NET_TEAM_RED));
    for(int i=4;i<7;i++) CHECK(netSetSlotTeam(i,NET_TEAM_BLUE));
    for(int i=1;i<7;i++) s_lobby_state.slots[i].ready=1;   /* a team pick takes READY back */
    CHECK(netTeamRosterReady() && netRoundRosterReady());
    /* the watcher's place is the only one that may stay empty */
    CHECK(netSetSlotTeam(6,NET_TEAM_RED)==0 || !netTeamRosterReady());
    CHECK(netSetSlotTeam(6,NET_TEAM_BLUE) && netTeamRosterReady());
    s_lobby_state.slots[6].ready=1;s_lobby_state.slots[6].connected=0;
    CHECK(!netTeamRosterReady());
    /* the host is told which gate holds START */
    s_start_requested=true;
    CHECK(netHostStartWaitReason()==NET_START_WAIT_TEAMS);
    s_lobby_state.slots[6].connected=1;
    CHECK(netHostStartWaitReason()==NET_START_WAIT_NONE);
    s_lobby_state.slots[5].ready=0;
    CHECK(netHostStartWaitReason()==NET_START_WAIT_READY);
    s_start_requested=false;
    /* no watcher: the exact rule stands */
    s_lobby_state.slots[7].spectator=NET_SPECTATOR_NONE;s_lobby_state.slots[5].ready=1;
    CHECK(netTeamPlacesHeld()==0 && !netTeamRosterReady());
    /* a 2v2 in eight places has room for its four around a watcher */
    fixture(5);s_lobby_state.config.max_players=8;
    s_lobby_state.slots[4].connected=1;s_lobby_state.slots[4].spectator=NET_SPECTATOR_PERMANENT;
    CHECK(netTeamPlacesHeld()==0);
    /* the same report's other wait: a player left a Team 4v4 during the match.
     * The bots stand still in a match, so the results found blue a place short,
     * and the bot that fills it comes with the START's latch, which waited for it. */
    fixture(NET_SCENARIO_4V4);s_max_players=GEVR_MAX_PLAYERS;s_lobby_state.config.bot_mode=NET_BOT_FILL;
    s_lobby_state.slots[0].team=NET_TEAM_RED;s_lobby_state.slots[1].team=NET_TEAM_BLUE;
    for(int i=2;i<7;i++) {NetLobbySlot *b=&s_lobby_state.slots[i];b->connected=b->ready=b->loaded=b->is_bot=1;b->team=i<5?NET_TEAM_RED:NET_TEAM_BLUE;}
    s_lobby_state.slots[2].connected=1;s_lobby_state.slots[3].connected=1;
    s_lobby_state.slots[7].connected=0;   /* the leaver's place */
    s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;s_match_ended=true;
    CHECK(netBotsAtLatch()==6 && netTeamRosterReady() && netRoundRosterReady());
    s_start_requested=true;CHECK(netHostStartWaitReason()==NET_START_WAIT_NONE);s_start_requested=false;
    /* no bots: the place stays empty, and START waits for the sides */
    s_lobby_state.config.bot_mode=NET_BOT_OFF;
    CHECK(netBotsAtLatch()==0 && !netTeamRosterReady());
    s_match_ended=false;
    return 0;
}

static ENetHost eight_host;
EXPORT int test_core_eight_slots(void) {
    fixture(NET_SCENARIO_4V4);
    for(int i=4;i<GEVR_MAX_PLAYERS;i++) {s_lobby_state.slots[i].connected=1;s_lobby_state.slots[i].ready=1;s_lobby_state.slots[i].loaded=1;}
    CHECK(netGetConnectedPlayerCount()==GEVR_MAX_PLAYERS);
    /* four a side, and no fifth */
    for(int i=0;i<4;i++) CHECK(netSetSlotTeam(i,NET_TEAM_RED));
    CHECK(!netTeamRosterReady());
    for(int i=4;i<7;i++) CHECK(netSetSlotTeam(i,NET_TEAM_BLUE));
    CHECK(!netSetSlotTeam(7,NET_TEAM_RED));
    CHECK(netSetSlotTeam(7,NET_TEAM_BLUE) && netTeamRosterReady() && netGetSlotTeam(7)==NET_TEAM_BLUE);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;s_round.config.friendly_fire=0;
    CHECK(netDamageAllowed(7,0) && !netDamageAllowed(7,6) && !netDamageAllowed(0,GEVR_MAX_PLAYERS));
    CHECK(netVoiceSameGroup(0,7) && netVoiceModeForPair(4,7)==NET_VOICE_COUCH && netVoiceModeForPair(0,7)==NET_VOICE_PROXIMITY);
    g_playerPlayerData[7].kill_counts[0]=2;g_playerPlayerData[4].kill_counts[5]=1;
    CHECK(netTeamScore(NET_TEAM_BLUE)==1 && netTeamScore(NET_TEAM_RED)==0);

    /* the late-join snapshot: 96 + 50N + 4N^2 bytes (two match configs with co-op's mode and difficulty, the bots, Horde's start wave, the Handicaps rule, the lobby's two rules, Allow spectators, the music, the Faces rule and the Drop Weapon rule; each player's handicap; the round's lobby byte), past the old 512 */
    s_lobby_state.slots[7].eliminated=1;s_lobby_state.slots[7].ping_ms=77;g_playerPlayerData[7].order_out_in_yolt=GEVR_MAX_PLAYERS;
    g_playerPlayerData[6].kill_counts[7]=5;g_playerPlayerData[7].gevr_score_bank=9;
    sent_size=0;netSendMatchSnapshot(NULL);
    CHECK(sent_size==96+50*GEVR_MAX_PLAYERS+4*GEVR_MAX_PLAYERS*GEVR_MAX_PLAYERS && sent_size>512);
    struct netbuf b;NetRoundSettings r;NetMatchConfig pending;
    netbufStartReadData(&b,sent_data,sent_size);
    netbufReadU32(&b);netbufReadU16(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU8(&b);netbufReadU32(&b);
    CHECK(netReadRoundSettings(&b,&r) && r.team[7]==NET_TEAM_BLUE);
    netbufReadMatchConfig(&b,&pending);CHECK(pending.scenario==NET_SCENARIO_4V4);
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {
        int team=netbufReadU8(&b),eliminated=netbufReadU8(&b),ping=netbufReadU16(&b),order=netbufReadU8(&b);
        if(i==7) CHECK(team==NET_TEAM_BLUE && eliminated && ping==77 && order==GEVR_MAX_PLAYERS);
    }
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {
        u32 bank=netbufReadU32(&b);
        for(int j=0;j<GEVR_MAX_PLAYERS;j++) {u32 k=netbufReadU32(&b);if(i==6&&j==7) CHECK(k==5);}
        if(i==7) CHECK(bank==9);
    }
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) {netbufReadU8(&b);for(int j=0;j<7;j++)netbufReadF32(&b);netbufReadU8(&b);}
    CHECK(!b.error && !netbufReadLeft(&b));

    /* a ballot carries every slot's vote: 9 + N bytes, past the old 16 */
    s_host=&eight_host;s_client_peers[7]=&hit_peers[7];
    netClearVotes(-1);s_vote[NET_BALLOT_STAGE][7]=3;
    sent_size=0;netBroadcastVotes(NET_BALLOT_STAGE);
    CHECK(sent_size==9+GEVR_MAX_PLAYERS && sent_data[sent_size-1]==3);
    s_host=NULL;s_client_peers[7]=NULL;

    /* start pads: past the pads a slot shares one, and stands beside it */
    CHECK(netStartPadShare(3,5)==0 && netStartPadShare(5,5)==1 && netStartPadShare(7,5)==1);
    CHECK(netStartPadShare(7,3)==2 && netStartPadShare(7,0)==0 && netStartPadShare(0,1)==0);
    for(int slot=0;slot<GEVR_MAX_PLAYERS;slot++) CHECK(netStartPad(slot,GEVR_MAX_PLAYERS)>=0 && netStartPad(slot,GEVR_MAX_PLAYERS)<GEVR_MAX_PLAYERS);
    for(int a=0;a<GEVR_MAX_PLAYERS;a++) for(int c=a+1;c<GEVR_MAX_PLAYERS;c++) CHECK(netStartPad(a,GEVR_MAX_PLAYERS)!=netStartPad(c,GEVR_MAX_PLAYERS));

    /* the combat epoch keeps host slot 7 apart from the clock */
    s_host_slot=7;netResetCombatEpoch();CHECK((s_combat_epoch&15)==8);
    uint64_t epoch=s_combat_epoch;netResetCombatEpoch();CHECK(s_combat_epoch!=epoch && (s_combat_epoch&15)==8);
    s_host_slot=0;
    return 0;
}

/* Bots: the host's roster follows the config (Fill, Fixed, the count, teams) */
static int botsIn(void) { int n=0;for(int i=0;i<GEVR_MAX_PLAYERS;i++) if(netSlotIsBot(i)) n++;return n; }
/* a bot's name from our list (s_bot_names), whole */
static int botNameListed(const char *name) {
    for(int i=0;i<NET_BOT_NAMES;i++) if(!strcmp(name,s_bot_names[i])) return 1;
    return 0;
}
static void botFixture(int scenario) {
    fixture(scenario);
    VrMpBotPersonality=0;memset(VrMpBotLook,0,sizeof(VrMpBotLook));memset(VrMpBotPers,0,sizeof(VrMpBotPers));
    for(int i=1;i<GEVR_MAX_PLAYERS;i++) memset(&s_lobby_state.slots[i],0,sizeof(s_lobby_state.slots[i]));
    for(int i=1;i<GEVR_MAX_PLAYERS;i++) {s_lobby_state.slots[i].team=NET_TEAM_NONE;s_lobby_state.slots[i].ping_ms=NET_PING_UNKNOWN;}
    s_lobby_state.slots[0].chr_id=0;
    gevrNetConfigSet(CFG_MAX_PLAYERS,4);
}
EXPORT int test_core_bot_roster(void) {
    botFixture(0);
    CHECK(s_max_players==4 && botsIn()==0 && netLobbyMinPlayers()==2);
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);
    CHECK(VrMpBotMode==NET_BOT_FILL && botsIn()==3 && netGetHumanPlayerCount()==1 && netGetConnectedPlayerCount()==4);
    /* the leads, ready, outside the human counts, named from our list, none twice */
    CHECK(s_lobby_state.slots[1].chr_id==1 && botNameListed(s_lobby_state.slots[1].name));
    CHECK(s_lobby_state.slots[2].chr_id==2 && botNameListed(s_lobby_state.slots[2].name));
    CHECK(strcmp(s_lobby_state.slots[1].name,s_lobby_state.slots[2].name) && strcmp(s_lobby_state.slots[2].name,s_lobby_state.slots[3].name)
          && strcmp(s_lobby_state.slots[1].name,s_lobby_state.slots[3].name) && !strstr(s_lobby_state.slots[1].name,"(Bot)"));
    CHECK(s_lobby_state.slots[3].chr_id==3 && s_lobby_state.slots[3].ready && !s_lobby_state.slots[3].loaded);
    CHECK(netLobbyMinPlayers()==2 && netLobbyCanLaunch() && netRoundRosterReady());
    /* a config change clears consent; a bot gives it again */
    gevrNetConfigSet(CFG_HEALTH,3);CHECK(s_lobby_state.slots[2].ready && netLobbyCanLaunch());
    /* fewer players: the bots past the count leave, the rest fill it */
    gevrNetConfigSet(CFG_MAX_PLAYERS,2);
    CHECK(gevrNetConfigGet(CFG_MAX_PLAYERS)==2 && botsIn()==1 && netSlotIsBot(1) && !s_lobby_state.slots[2].connected && !s_lobby_state.slots[3].connected);
    gevrNetConfigSet(CFG_MAX_PLAYERS,8);CHECK(botsIn()==7);
    /* Fixed keeps its count; a count of none is refused */
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FIXED);gevrNetConfigSet(CFG_BOT_COUNT,2);
    CHECK(botsIn()==2 && netSlotIsBot(1) && netSlotIsBot(2) && VrMpBotCount==2);
    gevrNetConfigSet(CFG_BOT_COUNT,0);CHECK(gevrNetConfigGet(CFG_BOT_COUNT)==2);
    gevrNetConfigSet(CFG_BOT_DIFFICULTY,NET_BOT_DARK);CHECK(VrMpBotDifficulty==NET_BOT_DARK);
    gevrNetConfigSet(CFG_BOT_DIFFICULTY,NET_BOT_DIFF_COUNT);CHECK(gevrNetConfigGet(CFG_BOT_DIFFICULTY)==NET_BOT_DARK);
    /* a kick in Fixed counts one fewer; in Fill it becomes Fixed */
    CHECK(netHostCanKickPlayer(2) && netHostKickPlayer(2) && botsIn()==1 && gevrNetConfigGet(CFG_BOT_COUNT)==1);
    gevrNetConfigSet(CFG_MAX_PLAYERS,4);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    CHECK(netHostKickPlayer(3) && botsIn()==2 && gevrNetConfigGet(CFG_BOT_MODE)==NET_BOT_FIXED && gevrNetConfigGet(CFG_BOT_COUNT)==2);
    CHECK(!s_lobby_state.slots[3].connected);
    /* teams: the bots fill the sides the humans leave, and move for a human's pick */
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);gevrNetConfigSet(CFG_SCENARIO,5);   /* 2v2 */
    CHECK(botsIn()==3 && s_max_players==4);
    CHECK(netSetSlotTeam(0,NET_TEAM_BLUE) && netTeamRosterReady());
    CHECK(netSetSlotTeam(0,NET_TEAM_RED) && netTeamRosterReady());
    int red=0,blue=0;for(int i=0;i<4;i++) {red+=s_lobby_state.slots[i].team==NET_TEAM_RED;blue+=s_lobby_state.slots[i].team==NET_TEAM_BLUE;}
    CHECK(red==2 && blue==2);
    gevrNetConfigSet(CFG_SCENARIO,0);CHECK(s_lobby_state.slots[1].team==NET_TEAM_NONE);
    /* the folder's Scenario list asks without changing anything (mpmenu.c) */
    CHECK(gevrNetScenarioAccepted(5) && gevrNetScenarioAccepted(0) && !gevrNetScenarioAccepted(netScenarioCount()) && !gevrNetScenarioAccepted(-1) && gevrNetConfigGet(CFG_SCENARIO)==0);
    /* eight bots' names fit the lobby packet */
    static ENetHost bot_host;s_host=&bot_host;
    gevrNetConfigSet(CFG_MAX_PLAYERS,8);CHECK(botsIn()==7);
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) memset(s_lobby_state.slots[i].name,'W',GEVR_MAX_NAME_LEN-1);
    s_client_peers[1]=&hit_peers[1];
    /* netBroadcastLobbyState's buffer (640 since split screen's owner_slot; 512 before), inside one datagram (NET_ENET_MTU) */
    sent_size=0;netBroadcastLobbyState();CHECK(sent_size>400 && sent_size<=640 && sent_size<NET_ENET_MTU);
    s_host=NULL;s_client_peers[1]=NULL;
    /* the round in progress keeps its players: the rows stop and the roster stays */
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(!gevrNetBotRowsEditable());
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_OFF);CHECK(gevrNetConfigGet(CFG_BOT_MODE)==NET_BOT_FILL && botsIn()==7);
    /* the host's load stands its bots in the stage */
    for(int i=0;i<GEVR_MAX_PLAYERS;i++) s_lobby_state.slots[i].loaded=0;
    netStageLoaded();CHECK(s_lobby_state.slots[5].loaded && netSlotOccupied(5));
    /* co-op has no bots */
    s_state=NET_STATE_HOSTING_LOBBY;s_phase=NET_PHASE_WAITING;
    s_lobby_state.config.mode=NET_MODE_COOP;netUpdateBots(false);CHECK(botsIn()==0);
    s_lobby_state.config.mode=NET_MODE_DEATHMATCH;VrMpBotMode=0;
    return 0;
}
/* #397: the host sets a bot's character and its name with it; the place's next bot
 * keeps the pick; a player's slot, a character off the list and a client are refused;
 * a new session forgets it */
EXPORT int test_core_bot_character(void) {
    char want[GEVR_MAX_NAME_LEN];
    botFixture(0);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    CHECK(!netHostSetBotCharacter(0,5) && s_lobby_state.slots[0].chr_id==0);   /* the host's own seat */
    CHECK(!netHostSetBotCharacter(2,netCharacterCount()) && !netHostSetBotCharacter(2,-1) && !netHostSetBotCharacter(GEVR_MAX_PLAYERS,7));
    snprintf(want,sizeof(want),"%s",s_lobby_state.slots[2].name);
    CHECK(netHostSetBotCharacter(2,7) && s_lobby_state.slots[2].chr_id==7);
    CHECK(!strcmp(s_lobby_state.slots[2].name,want));   /* a character pick keeps the bot's name */
    /* the place's next bot is the host's pick, the others take the leads no one has */
    gevrNetConfigSet(CFG_MAX_PLAYERS,2);CHECK(!s_lobby_state.slots[2].connected);
    gevrNetConfigSet(CFG_MAX_PLAYERS,4);CHECK(netSlotIsBot(2) && s_lobby_state.slots[2].chr_id==7 && botNameListed(s_lobby_state.slots[2].name));
    CHECK(s_lobby_state.slots[3].chr_id==2);   /* the lead the pick left free: no two the same */
    /* the next round loads it */
    netLatchRoundSettings();CHECK(s_round.character[2]==7);
    /* a client is not the host */
    s_state=NET_STATE_CLIENT_LOBBY;CHECK(!netHostSetBotCharacter(3,9) && s_lobby_state.slots[3].chr_id==2);
    s_state=NET_STATE_HOSTING_LOBBY;
    /* a new session forgets the picks */
    botFixture(0);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(s_lobby_state.slots[2].chr_id==2);
    return 0;
}

/* Bots in a saved face (2026-12-05): the host puts a library face on a bot: its
 * character, look and name, and its photo as the slot's, sent to every peer as a
 * player's; the place keeps it; Bots' face puts one on every bot; a character pick
 * takes it off; a server, a client and a free face are refused; a bot that leaves
 * takes its photo with it */
EXPORT int test_core_bot_face(void) {
    botFixture(0);VrMpBotFace=0;gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    CHECK(!netHostSetBotFace(0,0));            /* the host's own seat */
    CHECK(!netHostSetBotFace(2,1) && !netHostSetBotFace(2,10) && !netHostSetBotFace(2,-1));   /* free, past the library */
    photo_set_calls=0;face_packs=0;
    CHECK(netHostSetBotFace(2,0) && netBotFaceOf(2)==0 && netBotFaceOf(1)<0);
    CHECK(s_lobby_state.slots[2].chr_id==5 && !s_lobby_state.slots[2].outfit && !s_lobby_state.slots[2].head);
    CHECK(!strcmp(s_lobby_state.slots[2].name,"Red Face"));   /* the face's name */
    /* its photo: the slot's, drawn here */
    CHECK(face_packs==1 && s_photo[2].id && s_photo[2].size==100 && s_photo[2].halves==1);
    CHECK(photo_set_calls==1 && photo_set_slot==2 && photo_set_size==100 && photo_set_first==200);
    /* a face without a photo: its look alone, the photo gone */
    CHECK(netHostSetBotFace(3,2) && s_lobby_state.slots[3].chr_id==9 && s_lobby_state.slots[3].outfit==3 && s_lobby_state.slots[3].head==2);
    CHECK(!strcmp(s_lobby_state.slots[3].name,"Blue Face") && !s_photo[3].id);
    /* two bots may wear the same face */
    CHECK(netHostSetBotFace(1,0) && s_photo[1].id==s_photo[2].id && s_lobby_state.slots[1].chr_id==5);
    /* the lobby state carries the look: a joiner reads it as a player's */
    {
        u8 raw[96];struct netbuf buf={.data=raw,.size=sizeof(raw)};NetLobbySlot in;memset(&in,0,sizeof(in));
        netbufStartWrite(&buf);netWriteLobbySlot(&buf,&s_lobby_state.slots[3]);
        netbufStartReadData(&buf,raw,buf.wp);CHECK(netReadLobbySlot(&buf,&in) && in.outfit==3 && in.head==2 && in.chr_id==9);
    }
    /* ... and the photo goes to a peer as the bot slot's, a late joiner's too */
    {
        ENetPeer joiner={0},late={0};joiner.state=late.state=ENET_PEER_STATE_CONNECTED;
        gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FIXED);gevrNetConfigSet(CFG_BOT_COUNT,3);gevrNetConfigSet(CFG_MAX_PLAYERS,5);
        CHECK(botsIn()==3 && !s_lobby_state.slots[4].connected && netBotFaceOf(2)==0);
        s_lobby_state.slots[4].connected=1;netPeerAttachSlot(&joiner,4);
        sent_tap=photoTap;photo_wires=0;netSyncLocalPhotos();
        int to1=0,to2=0,to3=0;
        for(int i=0;i<photo_wires;i++) if(photo_wire_peer[i]==&joiner) { to1+=photo_wire[i][7]==1;to2+=photo_wire[i][7]==2;to3+=photo_wire[i][7]==3; }
        CHECK(to1==1 && to2==1 && to3==0 && photo_wires==2);
        photo_wires=0;netSyncLocalPhotos();CHECK(photo_wires==0);   /* once */
        /* a joiner arriving later gets them as well */
        netHostDropSingleSlot(4,false);netPeerAttachSlot(&late,4);s_lobby_state.slots[4].connected=1;
        photo_wires=0;netSyncLocalPhotos();CHECK(photo_wires==2 && photo_wire_peer[0]==&late);
        netHostDropSingleSlot(4,false);memset(&s_lobby_state.slots[4],0,sizeof(NetLobbySlot));s_client_peers[4]=NULL;sent_tap=NULL;
        gevrNetConfigSet(CFG_MAX_PLAYERS,4);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3 && netBotFaceOf(2)==0);
    }
    /* the place keeps it: the next bot there wears it */
    gevrNetConfigSet(CFG_MAX_PLAYERS,2);CHECK(!s_lobby_state.slots[2].connected && !s_photo[2].id);
    gevrNetConfigSet(CFG_MAX_PLAYERS,4);
    CHECK(netSlotIsBot(2) && netBotFaceOf(2)==0 && !strcmp(s_lobby_state.slots[2].name,"Red Face") && s_photo[2].id);
    /* the round loads it */
    netLatchRoundSettings();CHECK(s_round.character[2]==5);
    /* a character picked for it takes the face off, the photo with it */
    photo_set_calls=0;
    CHECK(netHostSetBotCharacter(2,7) && netBotFaceOf(2)<0 && s_lobby_state.slots[2].chr_id==7);
    CHECK(!s_lobby_state.slots[2].outfit && !s_lobby_state.slots[2].head && !s_photo[2].id && photo_set_calls==1 && photo_set_size==0);
    /* the same character as the face's: still taken off */
    CHECK(netHostSetBotCharacter(1,5) && !s_photo[1].id && netBotFaceOf(1)<0);
    CHECK(botNameListed(s_lobby_state.slots[1].name));   /* the face's name gone: one from our list */
    /* Bots' face: every bot in it, the places' character picks given up; off, each its own character again */
    CHECK(netHostSetBotsFace(0) && VrMpBotFace==1);
    for(int i=1;i<4;i++) CHECK(netBotFaceOf(i)==0 && s_lobby_state.slots[i].chr_id==5 && s_photo[i].id);
    CHECK(netHostSetBotsFace(-1) && VrMpBotFace==0);
    for(int i=1;i<4;i++) CHECK(netBotFaceOf(i)<0 && !s_photo[i].id && !s_lobby_state.slots[i].outfit && strstr(s_lobby_state.slots[i].name,"Red Face")==NULL);
    CHECK(s_lobby_state.slots[1].chr_id!=s_lobby_state.slots[2].chr_id && s_lobby_state.slots[2].chr_id!=s_lobby_state.slots[3].chr_id);
    /* Bots' face saved: new bots wear it */
    netHostSetBotsFace(0);gevrNetConfigSet(CFG_MAX_PLAYERS,2);gevrNetConfigSet(CFG_MAX_PLAYERS,4);
    CHECK(netBotFaceOf(3)==0 && s_photo[3].id);
    /* a bot that leaves for a joiner takes its photo with it */
    netReleaseBotSlot(3);CHECK(!s_photo[3].id && netBotFaceOf(3)<0);
    /* a client sets no bots and has no faces of its own on them */
    s_state=NET_STATE_CLIENT_LOBBY;CHECK(!netHostSetBotFace(2,0) && netBotFaceOf(2)<0);
    s_state=NET_STATE_HOSTING_LOBBY;
    /* a server has no library */
    s_dedicated=true;CHECK(!netHostSetBotFace(2,0));s_dedicated=false;
    /* a new session forgets the places' picks */
    VrMpBotFace=0;netPhotoResetAll();botFixture(0);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);   /* (leaving forgets the photos) */
    CHECK(netBotFaceOf(2)<0 && !s_photo[2].id && s_lobby_state.slots[2].chr_id==2);
    netPhotoResetAll();VrMpBotMode=0;
    return 0;
}

/* Personalities and the bot editor (2026-12-05, GE32's BOTS and EDIT BOT): each bot
 * numbered as it comes in; its personality its own, else All personalities, the
 * host's only; the editor's look and personality per bot number, a hosted match
 * taking them at once, the next bot of the number too */
EXPORT int test_core_bot_personality(void) {
    botFixture(0);VrMpBotFace=0;gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    CHECK(s_bot_number[1]==1 && s_bot_number[2]==2 && s_bot_number[3]==3 && !s_bot_number[0]);
    CHECK(netBotPersonality(1)==NET_PERS_NORMAL && netBotPersonality(0)==NET_PERS_NORMAL);
    /* bot 2's own; then All personalities, every bot's own giving way */
    CHECK(netBotPersonalityStep(1,1) && netBotPersonalityStep(1,1) && netBotPersonalityStep(1,1) && VrMpBotPers[1]==1+NET_PERS_SNIPER);
    CHECK(netBotPersonality(2)==NET_PERS_SNIPER && netBotPersonality(1)==NET_PERS_NORMAL && !strcmp(netBotPersonalityOf(1),"Sniper"));
    CHECK(netBotsPersonalityMixed(3) && !netBotsPersonalityMixed(1));   /* bot 2 its own: All personalities' page says Mixed */
    CHECK(netBotsPersonalityStep(-1) && VrMpBotPersonality==NET_PERS_VENGEFUL && !VrMpBotPers[1]);
    CHECK(!netBotsPersonalityMixed(3) && !netBotsPersonalitySet(-1) && !netBotsPersonalitySet(NET_PERS_COUNT) && VrMpBotPersonality==NET_PERS_VENGEFUL);
    for(int i=1;i<4;i++) CHECK(netBotPersonality(i)==NET_PERS_VENGEFUL);
    CHECK(!strcmp(netBotsPersonalityName(),"Vengeful") && !strcmp(netBotPersonalityOf(2),"Vengeful"));
    CHECK(netBotPersonalityStep(0,-1) && VrMpBotPers[0]==NET_PERS_COUNT && netBotPersonality(1)==NET_PERS_VENGEFUL);
    CHECK(netBotPersonalityStep(0,-1) && netBotPersonality(1)==NET_PERS_RUSHER && netBotPersonality(2)==NET_PERS_VENGEFUL);
    /* a client runs no bots: Normal there */
    s_state=NET_STATE_CLIENT_LOBBY;CHECK(netBotPersonality(1)==NET_PERS_NORMAL);s_state=NET_STATE_HOSTING_LOBBY;
    /* the editor: its rows the match's bots */
    CHECK(netBotEditorCount(1)==3 && netBotEditorCount(0)==3);
    /* before hosting, Host Options' Bot Looks row: the bots its saved choices seat, not the
     * unhosted lobby's config (#431: only Bot 1 to edit, with Fill or 7 bots) */
    {
        const NetState was=s_state;const int mode=VrMpBotMode,count=VrMpBotCount,max=VrMpMaxPlayers;
        s_state=NET_STATE_OFFLINE;VrMpMaxPlayers=8;
        VrMpBotMode=NET_BOT_FILL;CHECK(netBotEditorCount(0)==7);
        VrMpBotMode=NET_BOT_FIXED;VrMpBotCount=7;CHECK(netBotEditorCount(0)==7);
        VrMpBotCount=4;CHECK(netBotEditorCount(0)==4);
        VrMpMaxPlayers=4;VrMpBotCount=7;CHECK(netBotEditorCount(0)==3);   /* as many as there is room for */
        VrMpBotMode=NET_BOT_OFF;CHECK(netBotEditorCount(0)==1);           /* the row is greyed then; one row */
        s_state=was;VrMpBotMode=mode;VrMpBotCount=count;VrMpMaxPlayers=max;
    }
    /* bot 1's look: a character, taken at once, its name kept */
    char name[GEVR_MAX_NAME_LEN];snprintf(name,sizeof(name),"%s",s_lobby_state.slots[1].name);
    CHECK(netBotLookStep(0,1) && VrMpBotLook[0]==100 && s_lobby_state.slots[1].chr_id==0 && !strcmp(s_lobby_state.slots[1].name,name));
    CHECK(!strcmp(netBotLookName(0),netCharacterName(0)));
    CHECK(netBotsLookMixed(1) && !netBotsLookMixed(0));
    /* back to All looks, then down past it to the last saved face (Blue Face, face 2): worn, named for it */
    CHECK(netBotLookStep(0,-1) && VrMpBotLook[0]==0 && !strcmp(netBotLookName(0),"Any"));
    CHECK(netBotLookStep(0,-1) && VrMpBotLook[0]==3 && netBotFaceOf(1)==2 && !strcmp(s_lobby_state.slots[1].name,"Blue Face"));
    CHECK(!strcmp(netBotLookName(0),"Blue Face"));
    /* the strip's pick shows on the editor's row */
    CHECK(netHostSetBotCharacter(1,6) && VrMpBotLook[0]==106 && botNameListed(s_lobby_state.slots[1].name));
    /* All looks: every bot's own gives way */
    CHECK(netHostSetBotsFace(0) && !VrMpBotLook[0] && !strcmp(netBotLookName(0),"Red Face"));
    CHECK(!netBotsLookMixed(3));
    netHostSetBotsFace(-1);
    /* the next bot of a number takes its look: bot 3 a character */
    VrMpBotLook[2]=100+9;
    gevrNetConfigSet(CFG_MAX_PLAYERS,3);CHECK(botsIn()==2 && !s_bot_number[3]);
    gevrNetConfigSet(CFG_MAX_PLAYERS,4);CHECK(netSlotIsBot(3) && s_bot_number[3]==3 && s_lobby_state.slots[3].chr_id==9);
    /* outside a match the editor counts the match it would make */
    VrMpBotMode=0;VrMpBotPersonality=0;memset(VrMpBotLook,0,sizeof(VrMpBotLook));memset(VrMpBotPers,0,sizeof(VrMpBotPers));
    return 0;
}

/* Joins: a bot gives its place up (the lowest score), a leaver's comes back to the bots between rounds */
EXPORT int test_core_bot_join(void) {
    bool rb;uint8_t team,side;
    botFixture(0);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    int slot=netJoinSlot(0xFF,"Guest",&rb,&team,&side);
    CHECK(slot==3 && rb && team==NET_TEAM_NONE && !s_lobby_state.slots[3].connected);
    s_lobby_state.slots[3].connected=1;snprintf(s_lobby_state.slots[3].name,GEVR_MAX_NAME_LEN,"Guest");
    netUpdateBots(false);CHECK(botsIn()==2 && netGetHumanPlayerCount()==2);
    netPhotoTake(&s_photo[3],photo_packed,sizeof(photo_packed),3);   /* the leaver's face */
    netHostDropSlot(3,NULL);CHECK(botsIn()==3 && netSlotIsBot(3));
    /* the bot filled the slot at once: the leaver's photo went with them (the next holder never wears it) */
    CHECK(!s_photo[3].id && !s_photo[3].data);
    /* Fixed below the room: a free slot first */
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FIXED);gevrNetConfigSet(CFG_BOT_COUNT,1);CHECK(botsIn()==1);
    slot=netJoinSlot(0xFF,"Guest",&rb,&team,&side);CHECK(slot==2 && !rb);
    /* mid-round: the lowest score leaves, the joiner plays on its side, no refill after */
    gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    g_playerPlayerData[3].kill_counts[0]=2;
    slot=netJoinSlot(0xFF,"Late",&rb,&team,&side);CHECK(slot==2 && rb);
    CHECK(g_playerPlayerData[0].gevr_score_bank==0 && g_playerPlayerData[3].kill_counts[0]==2);
    s_lobby_state.slots[2].connected=1;s_lobby_state.slots[2].loaded=1;
    netHostDropSlot(2,NULL);CHECK(botsIn()==2 && !s_lobby_state.slots[2].connected);
    /* full of people: no place */
    for(int i=1;i<4;i++) {memset(&s_lobby_state.slots[i],0,sizeof(NetLobbySlot));s_lobby_state.slots[i].connected=1;}
    CHECK(netJoinSlot(0xFF,"Nope",&rb,&team,&side)<0 && !rb);
    /* a host change never elects a bot */
    s_state=NET_STATE_INGAME;s_host_slot=0;s_local_slot=3;
    memset(&s_lobby_state.slots[1],0,sizeof(NetLobbySlot));memset(&s_lobby_state.slots[2],0,sizeof(NetLobbySlot));
    s_lobby_state.slots[1].connected=s_lobby_state.slots[1].is_bot=1;s_lobby_state.slots[2].connected=s_lobby_state.slots[2].is_bot=1;
    netHostLost(&hit_peers[0]);CHECK(s_host_slot==3);
    s_state=NET_STATE_HOSTING_LOBBY;s_host_slot=s_local_slot=0;VrMpBotMode=0;
    return 0;
}

/*
 * Four split-screen players on a 2v2 with bots (owner, 2026-11-24): the Teams
 * screen showed three of them, "TOO MANY ON A TEAM". A joiner taking a bot's
 * place took the bot's side from the warmup's load while the host's pick had
 * moved the bots since. Now no side ever gets more humans than it takes: the
 * bot from the side with room, the joiner on a side with room, else none.
 */
EXPORT int test_core_bot_join_teams(void) {
    bool rb;uint8_t team,side;
    botFixture(5);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);CHECK(botsIn()==3);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    netSetSlotTeam(0,NET_TEAM_RED);   /* the host on red: the bots move, the round's teams stay as loaded */
    for(int i=1;i<4;i++) s_round.team[i]=NET_TEAM_RED;
    for(int g=0;g<3;g++) {
        char name[16];snprintf(name,sizeof(name),"Guest %d",g);
        int slot=netJoinSlot(0xFF,name,&rb,&team,&side);
        CHECK(slot>0 && rb && team==side);
        s_lobby_state.slots[slot].connected=1;s_lobby_state.slots[slot].team=side;s_round.team[slot]=team;
        snprintf(s_lobby_state.slots[slot].name,GEVR_MAX_NAME_LEN,"%s",name);
        netUpdateBots(false);
        CHECK(netTeamHumans(NET_TEAM_RED)<=2 && netTeamHumans(NET_TEAM_BLUE)<=2);
    }
    CHECK(netTeamHumans(NET_TEAM_RED)==2 && netTeamHumans(NET_TEAM_BLUE)==2 && botsIn()==0);
    /* two humans on red, none on blue: the latch evens the sides (net_rules.h, owner 2026-12-04);
     * mid-round a joiner plays the bot's side now, and next round too while that is even
     * (a bot's side that would be uneven: test_core_team_balance) */
    botFixture(5);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);
    netSetSlotTeam(0,NET_TEAM_RED);
    for(int i=1;i<4;i++) if(netSlotIsBot(i)) s_lobby_state.slots[i].team=NET_TEAM_RED;
    s_lobby_state.slots[1].connected=1;s_lobby_state.slots[1].is_bot=0;s_lobby_state.slots[1].team=NET_TEAM_RED;
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    CHECK(s_lobby_state.slots[1].team==NET_TEAM_BLUE && s_lobby_state.slots[0].team==NET_TEAM_RED);
    for(int i=0;i<4;i++) s_round.team[i]=NET_TEAM_RED;
    int slot=netJoinSlot(0xFF,"Late",&rb,&team,&side);
    CHECK(slot>1 && rb && team==NET_TEAM_RED && side==NET_TEAM_RED);
    s_state=NET_STATE_HOSTING_LOBBY;s_phase=NET_PHASE_WAITING;VrMpBotMode=0;
    return 0;
}

/* The host owns its bots: their moves, hits and respawns go out as an owner's */
EXPORT int test_core_bot_owner(void) {
    botFixture(0);gevrNetConfigSet(CFG_BOT_MODE,NET_BOT_FILL);
    netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;netResetCombatEpoch();
    for(int i=0;i<4;i++) {s_lobby_state.slots[i].loaded=1;g_playerPointers[i]=&hit_players[i];memset(&hit_players[i],0,sizeof(hit_players[i]));}
    CHECK(netSlotOwned(0) && netSlotOwned(2) && !netSlotOwned(5) && !netIsRemotePlayerActive(2));
    s_remote_active[2]=true;CHECK(!netIsRemotePlayerActive(2) && !netRemoteTrigger(2,GUNRIGHT));
    /* a bot's move carries its own slot and life */
    static ENetHost owner_host;s_host=&owner_host;s_client_peers[1]=&hit_peers[1];
    struct netplayermove m={0};m.tick=5;
    sent_size=0;netSendOwnedMove(2,&m);CHECK(sent_size>8 && sent_data[6]==NET_MSG_PLAYER_STATE && sent_data[7]==2);
    m.dead=1;netSendOwnedMove(2,&m);CHECK(s_local_death_us[2] && !s_local_death_us[0]);
    m.dead=0;netSendOwnedMove(2,&m);
    /* a bot's shot: its own ids and life, through the host's queue to the damage */
    netSetHostEqualization(0,0);damage_count=0;
    fixture_cur=2;netBeginLocalShot();CHECK(s_local_shot_active[2] && !s_local_shot_active[0]);
    netSendHitReport(3,ITEM_AK47,0,1,2,3,0.2f);netEndLocalShot();
    CHECK(damage_count==1 && damage_target[0]==3 && s_last_hit_id[2]==s_local_hit_id[2]);
    /* a copy's hit is its owner's to send */
    fixture_cur=5;netSendHitReport(3,ITEM_AK47,0,1,2,3,0.2f);CHECK(damage_count==1);
    /* a bot's blast, reported for it while another player ticks */
    fixture_cur=-1;netSendHitReportAs(2,1,ITEM_GRENADE,0,1,2,3,0.5f);CHECK(damage_count==2 && damage_target[1]==1);
    /* a bot's respawn: a new life, sent as the bot's */
    uint32_t life=s_hit_life[2];fixture_cur=2;sent_size=0;netSendRespawnEvent(1,0);fixture_cur=-1;
    CHECK(s_hit_life[2]==netNextLife(life) && sent_data[6]==NET_MSG_RESPAWN && sent_data[7]==2);
    /* a client owns its own slot only */
    s_host=NULL;s_server_peer=&hit_peers[0];s_local_slot=1;
    CHECK(!netIsHost() && netSlotOwned(1) && !netSlotOwned(2));
    s_server_peer=NULL;s_local_slot=0;s_client_peers[1]=NULL;fixture_cur=-1;
    memset(g_playerPointers,0,sizeof(g_playerPointers));
    s_state=NET_STATE_HOSTING_LOBBY;VrMpBotMode=0;netSetHostEqualization(1,50);
    return 0;
}

/* A "(Full)" stage (tester, 2026-10-27): the round loads the mission's LEVELID
 * and says so; the rotation and favourites reach the list's last entries. */
EXPORT int test_core_full_maps(void) {
    const int full = netStageIndexOf(34 | NET_STAGE_FULL), last = netStageCount() - 1;
    CHECK(full >= 26 && last >= 32 && netStageEligible(last));
    int old_state = s_state;
    s_state = NET_STATE_INGAME;
    s_round.config.mode = NET_MODE_DEATHMATCH;
    s_round.config.stage = 34;
    CHECK(netRoundLoadStage() == 34 && !netRoundFullMap());
    s_round.config.stage = netStage(full)->level_id;
    CHECK(netRoundLoadStage() == 34 && netRoundFullMap());
    s_round.config.mode = NET_MODE_COOP; s_round.config.stage = NET_COOP_FRONT_STAGE; /* 90 has the bit */
    CHECK(netRoundLoadStage() == LEVELID_TITLE && !netRoundFullMap());
    s_round.config.mode = NET_MODE_COOP; s_round.config.stage = 34;
    CHECK(netRoundLoadStage() == 34 && !netRoundFullMap());
    s_round.config.mode = NET_MODE_DEATHMATCH; s_round.config.stage = netStage(full)->level_id;
    s_state = NET_STATE_MIGRATING; CHECK(netRoundFullMap());
    s_state = NET_STATE_HOSTING_LOBBY; CHECK(!netRoundFullMap()); /* the last round's config, kept */
    s_state = NET_STATE_OFFLINE; CHECK(!netRoundFullMap());
    /* PR #224: a rejoin reuses the loaded world only for the same layout,
     * Facility and Facility (Full) both being LEVELID 34 */
    fixture(0); s_state = NET_STATE_INGAME; s_local_slot = 0;
    s_round.config.mode = NET_MODE_DEATHMATCH; s_round.config.stage = 34;
    netStageLoaded(); CHECK(netRoundMatchesLoadedMap(34) && !netRoundMatchesLoadedMap(39));
    s_round.config.stage = netStage(full)->level_id;
    CHECK(netRoundLoadStage() == 34 && !netRoundMatchesLoadedMap(34));
    netStageLoaded(); CHECK(netRoundMatchesLoadedMap(34));
    /* the favourites past bit 31: the playlist steps to them, the shuffle picks only them */
    unsigned long long fav = (1ull << full) | (1ull << last);
    CHECK(netRotationPick(NET_BALLOT_STAGE, full, fav, NET_NEXT_PLAYLIST) == last);
    CHECK(netRotationPick(NET_BALLOT_STAGE, last, fav, NET_NEXT_PLAYLIST) == full);
    for (int i = 0; i < 16; i++) CHECK(netRotationPick(NET_BALLOT_STAGE, full, fav, NET_NEXT_SHUFFLE) == last);
    s_state = old_state; s_round.config.stage = 34;
    return 0;
}

/* A ROM hack's cartridge lacks some maps' setup files (net_match.c netStagePlayable, the
 * game's check prop.c gevrStageSetupInRom): Goldfinger 64 has no Statue, Archives or Bunker II
 * multiplayer setup (v0.6.4 offered them in Practice and crashed loading the missing file).
 * No list offers them: the eligibility every grid, dropdown, vote and rotation uses, the
 * steps passing over them, the setters and the lobby refusing them, a saved one moved to the
 * list's first the hack has; a guest given one leaves with the reason. Unset (GoldenEye's,
 * every map present) the lists are as before. Stack's multiplayer setup is dropped too, for
 * Horde's list (Statue, Archives and Bunker II are missions: Horde plays their solo setups). */
static int fixtureHackSetups(int level, int mp) { return !(mp && (level == 22 || level == 24 || level == 27 || level == 46)); }
static int stagePlayableChecks(void) {
    const int egypt = netStageIndexOf(32), bunker = netStageIndexOf(27), archives = netStageIndexOf(24),
              statue = netStageIndexOf(22), cradle = netStageIndexOf(41), stack = netStageIndexOf(46);
    CHECK(egypt == 8 && bunker == 9 && archives == 10 && statue == 11 && cradle == 12);   /* the list's order */
    netStageSetSetupCheck(NULL);
    for (int i = 0; i < netStageCount(); i++) CHECK(netStageEligible(i));
    for (int i = 0; i < netHordeStageCount(); i++) CHECK(netHordeStageEligible(i));
    netStageSetSetupCheck(fixtureHackSetups);
    CHECK(!netStageEligible(bunker) && !netStageEligible(archives) && !netStageEligible(statue) && !netStageEligible(stack));
    CHECK(netStageEligible(egypt) && netStageEligible(cradle));
    /* the "(Full)" entries and the campaign levels play the mission's setup, which the hack has */
    CHECK(netStageEligible(netStageIndexOf(22 | NET_STAGE_FULL)) && netStageEligible(netStageIndexOf(33)));
    CHECK(netHordeStageEligible(statue) && netHordeStageEligible(bunker) && !netHordeStageEligible(stack));
    CHECK(netStagePlayable(22 | NET_STAGE_HOUSE, NET_MODE_HORDE) && !netStagePlayable(46 | NET_STAGE_HOUSE, NET_MODE_HORDE));
    CHECK(!netStagePlayable(0x3f, NET_MODE_DEATHMATCH));   /* not a listed stage */

    /* the saved map (Bunker II, the default): Practice and hosting take the list's first the hack has */
    fixture(0);
    VrMpMode = NET_MODE_DEATHMATCH; VrMpStage = 27;
    CHECK(netPracticeConfig().stage == 34 && netMatchConfigFromSettings().stage == 34);
    VrMpStage = 41; CHECK(netPracticeConfig().stage == 41);
    VrMpMode = NET_MODE_HORDE; VrHordeStage = 46; VrHordeHouse = 0;
    CHECK(netMatchConfigFromSettings().stage == 34);
    VrMpMode = NET_MODE_DEATHMATCH;
    /* the Practice page's and the Host page's left and right pass over them */
    VrMpStage = 32; CHECK(netPracticeStep(CFG_STAGE, 1) && VrMpStage == 41);
    CHECK(netPracticeStep(CFG_STAGE, -1) && VrMpStage == 32);
    VrMpStage = 32; CHECK(netHostStep(CFG_STAGE, 1) && VrMpStage == 41);
    /* the setters (a grid's or a dropdown's pick) refuse them */
    VrMpStage = 32;
    CHECK(!netPracticeSet(CFG_STAGE, statue) && !netHostSet(CFG_STAGE, bunker) && VrMpStage == 32);
    CHECK(netPracticeSet(CFG_STAGE, cradle) && VrMpStage == 41);
    CHECK(!netHostSet(CFG_HORDE_STAGE, stack));
    /* the host's lobby: the setter and the config itself */
    fixture(0);
    gevrNetConfigSet(CFG_STAGE, statue); CHECK(s_lobby_state.config.stage == 34);
    gevrNetConfigSet(CFG_STAGE, cradle); CHECK(s_lobby_state.config.stage == 41);
    NetMatchConfig c = s_lobby_state.config; c.stage = 24;
    netLobbySetConfig(&c); CHECK(s_lobby_state.config.stage == 41);
    /* the rotation and the ballots: never one of them */
    CHECK(netRotationPick(NET_BALLOT_STAGE, egypt, 0, NET_NEXT_PLAYLIST) == cradle);
    for (int i = 0; i < 32; i++) {
        const int pick = netRotationPick(NET_BALLOT_STAGE, egypt, 0, NET_NEXT_SHUFFLE);
        CHECK(netStageEligible(pick));
    }
    s_vote[NET_BALLOT_STAGE][0] = (int8_t)statue; s_vote[NET_BALLOT_STAGE][1] = (int8_t)statue;
    s_vote[NET_BALLOT_STAGE][2] = (int8_t)cradle;
    CHECK(netTallyBallot(NET_BALLOT_STAGE) == cradle);
    netClearVotes(-1);
    /* a guest given a round on one leaves, saying why; the pre-match lobby and co-op stay */
    NetRoundSettings round; memset(&round, 0, sizeof(round));
    round.config = s_lobby_state.config; round.config.mode = NET_MODE_DEATHMATCH; round.config.stage = 22;
    CHECK(netClientRoundUnplayable(&round));
    const char *why = netTakeJoinRefusal();
    CHECK(why && strstr(why, "Statue") && strstr(why, "no setup"));
    round.config.stage = 41; CHECK(!netClientRoundUnplayable(&round));
    round.config.stage = 22; round.lobby = 1; CHECK(!netClientRoundUnplayable(&round));
    round.lobby = 0; round.config.mode = NET_MODE_COOP; CHECK(!netClientRoundUnplayable(&round));
    return 0;
}
EXPORT int test_core_stage_playable(void) {
    const int mode = VrMpMode, stage = VrMpStage, horde = VrHordeStage, house = VrHordeHouse;
    const int r = stagePlayableChecks();
    netStageSetSetupCheck(NULL);
    netClearVotes(-1);
    VrMpMode = mode; VrMpStage = stage; VrHordeStage = horde; VrHordeHouse = house;
    return r;
}

/* Protocol 28: No teleport host rule (NET_FUN_NO_TELEPORT) in Deathmatch, Co-op and Horde. */
EXPORT int test_core_no_teleport_rule(void) {
    fixture(0);
    s_lobby_state.config.fun_flags = 0;
    gevrNetConfigSet(CFG_FUN_FLAGS, NET_FUN_NO_TELEPORT);
    CHECK((s_lobby_state.config.fun_flags & NET_FUN_NO_TELEPORT) != 0);
    CHECK((VrMpFunFlags & NET_FUN_NO_TELEPORT) != 0);
    netLatchRoundSettings();
    CHECK((netActiveFunFlags() & NET_FUN_NO_TELEPORT) != 0);
    /* Co-op and Horde configs also accept NET_FUN_NO_TELEPORT. */
    NetMatchConfig c = s_lobby_state.config;
    c.mode = NET_MODE_COOP; c.stage = 34; c.difficulty = 0;
    c.fun_flags = NET_FUN_NO_TELEPORT | NET_COOP_FAST_REINFORCEMENTS;
    CHECK(netMatchConfigValid(&c));
    c.mode = NET_MODE_HORDE; c.stage = NET_HORDE_STAGE; c.difficulty = 0;
    c.max_players = 4; c.horde_start_wave = 1; c.bot_mode = NET_BOT_OFF;
    c.fun_flags = NET_FUN_NO_TELEPORT;
    CHECK(netMatchConfigValid(&c));
    return 0;
}

/* Protocol 28: online split screen (multi-slot local humans, multi-slot remote peers,
 * deduplicated broadcasts/clocks, NET_MSG_LOCAL_GUEST add/remove, selective guest kick,
 * and multi-slot host migration). */
EXPORT int test_core_online_splitscreen(void) {
    /* 1. Host local guests: add, ownership, viewport mapping, flat count, remove. */
    fixture(0);
    for (int i = 1; i < GEVR_MAX_PLAYERS; i++) s_lobby_state.slots[i].connected = 0;
    s_lobby_state.slots[0].owner_slot = 0;
    s_lobby_state.config.max_players = 4; s_max_players = 4;
    VrMpVrOnly = 0;
    CHECK(netLocalSlotCount() == 1 && gevrLocalViewCount() == 1 && gevrLocalViewIndex(0) == 0);
    int g1 = netRequestAddLocalGuest("Couch P2", 5, NET_INPUT_PAD, NULL);
    CHECK(g1 == 1 && netLocalSlotCount() == 2 && gevrLocalViewCount() == 2);
    CHECK(netSlotIsLocalHuman(0) && netSlotIsLocalHuman(1) && netSlotOwned(1));
    CHECK(netLocalSeatOfSlot(1) == 1 && netSlotOfLocalSeat(1) == 1 && gevrLocalViewIndex(1) == 1);
    CHECK(netGetSlotOwner(1) == 0 && s_lobby_state.slots[1].chr_id == 5);
    CHECK(netGetFlatPlayerCount() == 1);
    /* A guest's character chosen in the match is the seat's saved one too (Guest2Chr). */
    netLobbySetCharacterSlot(1, 9);
    CHECK(s_lobby_state.slots[1].chr_id == 9 && VrGuestChr[0] == 9);
    /* A guest choosing their character after dropping in (mpmenu.c) takes no damage,
     * environmental included, on the machine that plays them; a slot played elsewhere
     * is not theirs to spare. */
    {
        const int hurt = netDamageAllowed(0, 1);
        netSetSlotChoosing(1, 1);
        CHECK(netSlotChoosing(1) && !netDamageAllowed(0, 1) && !netDamageAllowed(-1, 1));
        netSetSlotChoosing(1, 0);
        CHECK(!netSlotChoosing(1) && netDamageAllowed(0, 1) == hurt);
        netSetSlotChoosing(2, 1);
        CHECK(!netSlotChoosing(2));
        netSetSlotChoosing(2, 0);
        /* Seen from the other machines: the moves of a player choosing say so (co-op's guards and revives). */
        netSetSlotChoosing(1, 1);
        CHECK(netSlotChoosingSeen(1) && !netSlotChoosingSeen(2));
        netSetSlotChoosing(1, 0);
        s_remote_active[2] = true; s_remote_moves[2].ucmd = UCMD_CHOOSING;
        CHECK(!netSlotChoosingSeen(1) && netSlotChoosingSeen(2));
        s_remote_active[2] = false;
        CHECK(!netSlotChoosingSeen(2));
        s_remote_moves[2].ucmd = 0;
    }
    CHECK(netRequestRemoveLocalGuest(1));
    CHECK(netLocalSlotCount() == 1 && !netSlotIsLocalHuman(1) && !s_lobby_state.slots[1].connected);
    CHECK(!netRequestRemoveLocalGuest(0)); /* cannot drop primary seat via guest-remove */

    /* 2. Multi-slot remote peer: deduplicated broadcast, single clock probe, shared sync,
     * anti-spoofing, combined STAGE_READY, and single-guest vs primary kick. */
    fixture(0);
    s_max_players = 4; s_lobby_state.config.max_players = 4;
    static ENetHost split_host;
    s_host = &split_host;
    ENetPeer peerA = {0}, peerB = {0};
    peerA.state = peerB.state = ENET_PEER_STATE_CONNECTED;
    peerA.lastReceiveTime = peerB.lastReceiveTime = enet_time_get();
    peerA.roundTripTime = 30; peerB.roundTripTime = 60;
    netPeerAttachSlot(&peerA, 1);
    netPeerAttachSlot(&peerA, 2);
    netPeerAttachSlot(&peerB, 3);
    s_lobby_state.slots[0].owner_slot = 0;
    s_lobby_state.slots[1].owner_slot = 1;
    s_lobby_state.slots[2].owner_slot = 1;
    s_lobby_state.slots[3].owner_slot = 3;
    CHECK(netPeerOwnsSlot(&peerA, 1) && netPeerOwnsSlot(&peerA, 2) && !netPeerOwnsSlot(&peerA, 3));
    CHECK(netPeerPrimarySlot(&peerA) == 1 && netSlotSyncIndex(2) == 1);

    /* Broadcast sends once per unique ENetPeer (2 sends, not 3). */
    sent_peer_count = 0;
    u8 dummy[8] = {0};
    netBroadcastPacket(dummy, sizeof(dummy), NET_CHAN_RELIABLE, ENET_PACKET_FLAG_RELIABLE, NULL);
    CHECK(sent_peer_count == 2);

    /* Clock tick probes peerA once (not twice) and sync covers both slots 1 and 2. */
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    netResetCombatEpoch();
    sent_peer_count = 0;
    netClockTick();
    CHECK(sent_peer_count == 2); /* peerA (slot 1) + peerB (slot 3) */
    netClockSample(&s_clock_sync[1], clock_us - 2000, clock_us - 1000, clock_us - 1000, clock_us);
    netClockSample(&s_clock_sync[3], clock_us - 2000, clock_us - 1000, clock_us - 1000, clock_us);
    CHECK(netCombatClocksReady()); /* slot 2 reuses slot 1's synced clock */

    /* Anti-spoofing: peerA cannot set ready for peerB's slot 3, CAN set ready for its own slot 2. */
    s_lobby_state.slots[2].ready = 0; s_lobby_state.slots[3].ready = 0;
    {
        u8 r1[1] = {1}; struct netbuf b = {.data = r1, .size = 1};
        netbufStartReadData(&b, r1, 1); netReceiveLobbyReady(&peerA, 3, &b, 9);
        CHECK(!s_lobby_state.slots[3].ready);
        netbufStartReadData(&b, r1, 1); netReceiveLobbyReady(&peerA, 2, &b, 9);
        CHECK(s_lobby_state.slots[2].ready == 1);
    }

    /* One STAGE_READY from peerA marks BOTH slots 1 and 2 loaded. */
    s_lobby_state.slots[1].loaded = s_lobby_state.slots[2].loaded = 0;
    fixtureStageReady(&peerA, 24);
    CHECK(s_lobby_state.slots[1].loaded == 1 && s_lobby_state.slots[2].loaded == 1);

    /* Kicking remote guest (slot 2) drops ONLY slot 2 without disconnecting peerA. */
    {
        u8 c1[1] = {NET_CLIENT_CAP_KICK}; struct netbuf b = {.data = c1, .size = 1};
        netbufStartReadData(&b, c1, 1); netReceiveClientCaps(&peerA, 1, &b, 9);
        CHECK(s_client_can_be_kicked[1] && s_client_can_be_kicked[2]);
    }
    disconnected_peer = NULL; disconnect_reason = 0;
    CHECK(netHostKickPlayer(2));
    CHECK(disconnected_peer == NULL);
    CHECK(!s_lobby_state.slots[2].connected && s_lobby_state.slots[1].connected && netPeerOwnsSlot(&peerA, 1));

    /* 3. Dynamic NET_MSG_LOCAL_GUEST ADD & REMOVE from remote peerA (mid-match drop-in). */
    s_phase = NET_PHASE_IN_PROGRESS;
    {
        u8 raw[64]; struct netbuf wb = {.data = raw, .size = sizeof(raw)};
        netbufStartWrite(&wb);
        netbufWriteU8(&wb, NET_GUEST_OP_ADD);
        netbufWriteU8(&wb, 1);
        netbufWriteU8(&wb, 7);
        netbufWriteU8(&wb, NET_INPUT_PAD);
        for (int k = 0; k < 4; k++) netbufWriteU8(&wb, 0);
        netbufWriteStr(&wb, "DropIn P2");
        struct netbuf rb; netbufStartReadData(&rb, raw, wb.wp);
        sent_size = 0;
        netReceiveLocalGuest(&peerA, 1, &rb);
        CHECK(sent_data[6] == NET_MSG_LOCAL_GUEST && sent_data[8] == NET_GUEST_OP_ADD && sent_data[9] == NET_GUEST_RESULT_OK);
        int added = sent_data[11];
        CHECK(added == 2 && netPeerOwnsSlot(&peerA, 2) && s_lobby_state.slots[2].owner_slot == 1);
        CHECK(s_lobby_state.slots[2].loaded == 1 && !s_lobby_state.slots[2].spectator);
    }
    /* Match is now full (4/4): another ADD is refused with NET_GUEST_RESULT_FULL. */
    {
        u8 raw[64]; struct netbuf wb = {.data = raw, .size = sizeof(raw)};
        netbufStartWrite(&wb);
        netbufWriteU8(&wb, NET_GUEST_OP_ADD);
        netbufWriteU8(&wb, 2); netbufWriteU8(&wb, 3); netbufWriteU8(&wb, NET_INPUT_PAD);
        for (int k = 0; k < 4; k++) netbufWriteU8(&wb, 0);
        netbufWriteStr(&wb, "TooMany");
        struct netbuf rb; netbufStartReadData(&rb, raw, wb.wp);
        sent_size = 0;
        netReceiveLocalGuest(&peerA, 1, &rb);
        CHECK(sent_data[6] == NET_MSG_LOCAL_GUEST && sent_data[9] == NET_GUEST_RESULT_FULL);
    }
    /* PeerA removes its guest slot 2; trying to remove primary slot 1 is denied. */
    {
        u8 raw[8] = { NET_GUEST_OP_REMOVE, 1 }; struct netbuf rb; netbufStartReadData(&rb, raw, 2);
        sent_size = 0; netReceiveLocalGuest(&peerA, 1, &rb);
        CHECK(sent_data[9] == NET_GUEST_RESULT_DENIED && s_lobby_state.slots[1].connected);
        raw[1] = 2; netbufStartReadData(&rb, raw, 2);
        sent_size = 0; netReceiveLocalGuest(&peerA, 1, &rb);
        CHECK(sent_data[9] == NET_GUEST_RESULT_OK && !s_lobby_state.slots[2].connected && s_lobby_state.slots[1].connected);
    }
    /* Kicking peerA's primary slot 1 disconnects peerA cleanly. */
    disconnected_peer = NULL; disconnect_reason = 0;
    CHECK(netHostKickPlayer(1));
    CHECK(disconnected_peer == &peerA && disconnect_reason == NET_DISCONNECT_KICKED && !s_lobby_state.slots[1].connected);

    /* 4. Multi-slot host migration: host owns slots 0+1, client owns slots 2+3 -> host leaves ->
     * both 0 and 1 drop, slot 2 (lowest primary human) is elected. */
    s_host = NULL;
    fixture(0);
    s_state = NET_STATE_INGAME; s_local_slot = 2; s_local_count = 2;
    s_local_slots[0] = 2; s_local_slots[1] = 3;
    s_host_slot = 0; s_server_peer = &peerB;
    s_lobby_state.slots[0].owner_slot = 0;
    s_lobby_state.slots[1].owner_slot = 0;
    s_lobby_state.slots[2].owner_slot = 2;
    s_lobby_state.slots[3].owner_slot = 2;
    netHostLost(&peerB);
    CHECK(!s_lobby_state.slots[0].connected && !s_lobby_state.slots[1].connected);
    CHECK(s_host_slot == 2 && s_takeover_pending);

    /* 5. Client-side NET_MSG_LOCAL_GUEST reply handling (ADD OK, ADD FULL, REMOVE OK). */
    s_host = NULL;
    fixture(0);
    s_state = NET_STATE_INGAME; s_local_slot = 1; s_local_count = 1;
    s_local_slots[0] = 1; s_local_slots[1] = -1; s_server_peer = &peerB;
    snprintf(s_lobby_state.slots[3].name, sizeof(s_lobby_state.slots[3].name), "Guest Three");
    {
        u8 rep[4] = { NET_GUEST_OP_ADD, NET_GUEST_RESULT_OK, 1, 3 };
        struct netbuf rb; netbufStartReadData(&rb, rep, 4);
        netReceiveLocalGuest(&peerB, 0, &rb);
        CHECK(netLocalSlotCount() == 2 && netSlotIsLocalHuman(3) && netLocalSeatOfSlot(3) == 1);
        const char *n = netTakeLocalGuestNotice();
        CHECK(n != NULL && strstr(n, "Guest Three") != NULL);
        u8 full[4] = { NET_GUEST_OP_ADD, NET_GUEST_RESULT_FULL, 2, 0xFF };
        netbufStartReadData(&rb, full, 4);
        netReceiveLocalGuest(&peerB, 0, &rb);
        CHECK(netLocalSlotCount() == 2);
        n = netTakeLocalGuestNotice();
        CHECK(n != NULL && strstr(n, "full") != NULL);
        u8 rem[4] = { NET_GUEST_OP_REMOVE, NET_GUEST_RESULT_OK, 0, 3 };
        netbufStartReadData(&rb, rem, 4);
        netReceiveLocalGuest(&peerB, 0, &rb);
        CHECK(netLocalSlotCount() == 1 && !netSlotIsLocalHuman(3));
    }

    /* 6. Client-side NET_DISCONNECT_NO_ROOM refusal text. */
    s_state = NET_STATE_CONNECTING; s_local_slot = -1; s_server_peer = &peerB;
    CHECK(netClientContentRefused(&peerB, NET_DISCONNECT_NO_ROOM));
    const char *why = netTakeJoinRefusal();
    CHECK(why != NULL && strstr(why, "open slots") != NULL);

    s_host = NULL; s_server_peer = NULL; s_local_slot = 0; s_local_count = 1;
    s_local_slots[0] = 0; for (int k = 1; k < GEVR_MAX_LOCAL_PLAYERS; k++) s_local_slots[k] = -1;
    s_state = NET_STATE_HOSTING_LOBBY;
    return 0;
}

/* A player's WATCH NEXT ROUND (owner, 2026-12-02: "anyway for a player to become a
 * spectator?"): a spectator from the next round, the place kept, and a READY plays
 * again; the host's seat too (#396); never a split screen's, a bot's, co-op, or
 * against the host's Allow spectators */
EXPORT int test_core_player_watches(void) {
    fixture(0);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.max_players = 4;
    s_lobby_state.config.bot_mode = NET_BOT_OFF;
    netLatchRoundSettings();
    CHECK(!netWarmupSettingsChanged());
    /* the host's own seat too (#396): it watches from the next round and still runs the
     * match and its START; its READY (NEXT ROUND READY: PLAY) brings it back; its own
     * Allow spectators is for the others */
    VrMpAllowSpectators = 0;
    CHECK(netSlotMayWatch(0));
    VrMpAllowSpectators = 1;
    netLobbySetWatchSlot(0, 1);
    CHECK(netSlotWantsToWatch(0) && netWarmupSettingsChanged());
    netLatchRoundSettings();
    CHECK(netSlotIsPermanentSpectator(0) && netLocalIsPermanentSpectator() && netIsHost() && netHostCanStartRound());
    {
        int watching_humans = 0;
        CHECK(netLobbyReadyCount(&watching_humans) == 3 && watching_humans == 3 && netLobbyCanLaunch());
    }
    CHECK(!netSlotMayWatch(0));                                      /* already watching */
    netLobbySetReadySlot(0, 1);                                      /* PLAY */
    CHECK(netWarmupSettingsChanged());                               /* the warmup's START reloads with the host in it */
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(0) && !netLocalIsPermanentSpectator());
    CHECK(netSlotMayWatch(2));
    netSetSlotWatch(2, 1);                                           /* a client's ask, as the host takes it */
    CHECK(netSlotWantsToWatch(2) && !netSlotIsPermanentSpectator(2)); /* the round in progress keeps them */
    CHECK(netWarmupSettingsChanged());                               /* the warmup's START reloads without them */
    s_lobby_state.slots[2].ready = 0;
    int humans = 0;
    CHECK(netLobbyCanLaunch() && netLobbyReadyCount(&humans) == 3 && humans == 3);   /* no READY to wait for */
    netSetSlotWatch(2, 0);
    CHECK(!netSlotWantsToWatch(2) && !netWarmupSettingsChanged());   /* withdrawn */
    CHECK(!netLobbyCanLaunch());                                     /* and their READY counts again */
    s_lobby_state.slots[2].ready = 1;
    netSetSlotWatch(2, 1);
    netLatchRoundSettings();
    CHECK(netSlotIsPermanentSpectator(2) && !netSlotWantsToWatch(2));
    CHECK(s_lobby_state.slots[2].ready == 0 && s_lobby_state.slots[2].team == NET_TEAM_NONE && s_round.team[2] == NET_TEAM_NONE);
    netBeginRoundReset(false);
    CHECK(netSlotIsPermanentSpectator(2) && s_lobby_state.slots[2].connected);   /* watches the round it loads, the place theirs */
    CHECK(!netSlotMayWatch(2));                                      /* already watching */
    s_lobby_state.slots[2].ready = 1;                                /* their READY: play again */
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(2));

    /* the host's Allow spectators: off, no ask; an ask it then refuses drops at the latch */
    VrMpAllowSpectators = 0;
    netSetSlotWatch(1, 1);
    CHECK(!netSlotMayWatch(1) && !netSlotWantsToWatch(1));
    VrMpAllowSpectators = 1;
    netSetSlotWatch(1, 1);
    CHECK(netSlotWantsToWatch(1));
    VrMpAllowSpectators = 0;
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(1) && !netSlotWantsToWatch(1));
    VrMpAllowSpectators = 1;
    /* a client knows the rule from the match config: no WATCH NEXT ROUND row under a
     * host that refuses spectators (review, 2026-12-02) */
    {
        const int host_local = s_local_slot;
        s_local_slot = 1;
        CHECK(!netIsHost());
        s_lobby_state.config.spectators = 0;
        CHECK(!netSlotMayWatch(1));
        s_lobby_state.config.spectators = 1;
        CHECK(netSlotMayWatch(1));
        s_local_slot = host_local;
        CHECK(netIsHost());
    }

    /* a split screen's seats never (a spectator brings no guests, as at the join) */
    s_lobby_state.slots[1].owner_slot = s_lobby_state.slots[3].owner_slot = 1;
    CHECK(!netSlotMayWatch(1) && !netSlotMayWatch(3));
    s_lobby_state.slots[1].owner_slot = s_lobby_state.slots[3].owner_slot = 0xFF;
    /* nor a bot, nor co-op; Horde's players may (owner, 2026-12-07), its host's seat too (owner, 2026-12-09) */
    s_lobby_state.slots[3].is_bot = 1;
    CHECK(!netSlotMayWatch(3));
    s_lobby_state.slots[3].is_bot = 0;
    s_lobby_state.config.mode = NET_MODE_COOP;
    CHECK(!netSlotMayWatch(1));
    s_lobby_state.config.mode = NET_MODE_HORDE;
    CHECK(netSlotMayWatch(1) && netSlotMayWatch(0));
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    CHECK(netSlotMayWatch(1));
    s_state = NET_STATE_HOSTING_LOBBY;
    return 0;
}

/* Horde's switches at once, mid-wave too (owner, 2026-12-08: "if the player goes down.
 * They don't have to wait to get brought back up or for the round to end, to become a
 * spectator, they should be able to quit and become a spectator, at any time, and be able
 * to join at any time. back in"): a player's WATCH watches at once, a watcher's READY plays
 * at once, an arrival plays once its stage has loaded; a defeat, or a host still loading
 * the run, waits (net_core.c netHordeMaySwitch). Until then all three waited for the
 * wave's end. */
EXPORT int test_core_horde_switch_now(void) {
    fixture(0);
    for (int i = 3; i < GEVR_MAX_PLAYERS; i++) s_lobby_state.slots[i].connected = 0;
    s_lobby_state.config.mode = NET_MODE_HORDE; s_lobby_state.config.stage = NET_HORDE_STAGE;
    s_lobby_state.config.max_players = 4; s_lobby_state.config.bot_mode = NET_BOT_OFF;
    netLatchRoundSettings();
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_IN_PROGRESS;
    VrMpAllowSpectators = 1;
    fixture_horde = (HordeState){0}; hordeInit(&fixture_horde, 123);
    fixture_horde.phase = HORDE_WAVE;   /* mid-wave */
    coop_joins = 0;
    CHECK(netHordeActive() && netHordeMaySwitch());
    /* 1. a player's WATCH (one down, or not): a spectator at once, the place theirs, mid-wave too */
    CHECK(netSlotMayWatch(1));
    netSetSlotWatch(1, 1);
    netHordeSwitchTick();
    CHECK(netSlotIsPermanentSpectator(1) && !netSlotWantsToWatch(1) && s_lobby_state.slots[1].connected);
    CHECK(netMpPlayerCount(1) == 2);
    /* 2. their READY at a break: back in at once, beside a teammate (net_coop.c
     * netCoopPlayerJoined); one from a watch begun mid-wave waits for its end (6.) */
    fixture_horde.phase = HORDE_INTERMISSION;
    s_lobby_state.slots[1].ready = 1;
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(1) && coop_joins == 1 && netMpPlayerCount(1) == 3);
    /* 3. an arrival mid-wave watches while its stage loads (the waves run on), then plays */
    fixture_horde.phase = HORDE_WAVE;
    s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN; s_lobby_state.slots[2].loaded = 0;
    netHordeSwitchTick();
    CHECK(netSlotIsSpectator(2) && netHordeRunning());
    s_lobby_state.slots[2].loaded = 1;
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(2) && coop_joins == 2);
    /* 4. a defeat waits for the retry; so does a host still loading the run */
    fixture_horde.phase = HORDE_DEFEAT;
    netSetSlotWatch(1, 1);
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(1) && netSlotWantsToWatch(1));
    fixture_horde.phase = HORDE_WAVE; s_lobby_state.slots[0].loaded = 0;
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(1) && netSlotWantsToWatch(1));
    s_lobby_state.slots[0].loaded = 1;
    netHordeSwitchTick();
    CHECK(netSlotIsPermanentSpectator(1));
    /* 5. the host's seat too (owner, 2026-12-09: the Quest host "couldn't switch to being a
     * spectator"): it watches at once, the run still its own, and its READY plays again */
    netSetSlotWatch(0, 1);
    netHordeSwitchTick();
    CHECK(netSlotIsPermanentSpectator(0) && !netSlotWantsToWatch(0) && netHordeRunning());
    s_lobby_state.slots[0].ready = 1;
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(0));
    /* 6. not a way round a revive (owner, 2026-12-08: "you can't exploit it by leaving as a
     * spectator and then rejoining. If you're down"), nor a way out of a tight spot (owner,
     * 2026-12-09): one that went to watch in a wave, down or up (net_coop.c netCoopLeftDown),
     * plays again only at the wave's end, its READY kept */
    fixture_left_down[1] = 1;
    s_lobby_state.slots[1].ready = 1;
    CHECK(netHordeHeldOut(1));
    netHordeSwitchTick();
    CHECK(netSlotIsPermanentSpectator(1) && s_lobby_state.slots[1].ready);
    fixture_horde.phase = HORDE_INTERMISSION;
    CHECK(!netHordeHeldOut(1));
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(1));
    fixture_left_down[1] = 0;
    /* 7. nor is leaving the game (owner, 2026-12-08: "if they leave the game entirely and then
     * rejoin the match, it will make them wait until the next wave, right?"): one that dropped
     * out while down in a wave watches on its return till the wave is over, known by its name or
     * by its address; one that dropped out up plays once loaded */
    fixture_horde.phase = HORDE_WAVE;
    snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Natalya");
    fixture_downed[2] = 1;
    ENetPeer gone = {0};
    gone.data = (void *)(intptr_t)3;
    s_client_peers[2] = &gone;   /* its address noted as it drops */
    netHostDropSlot(2, NULL);
    s_client_peers[2] = NULL;
    fixture_downed[2] = 0;
    CHECK(!s_lobby_state.slots[2].connected && s_horde_left_down_count == 1);
    s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].loaded = 1;
    s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN;
    snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "natalya");   /* by name */
    CHECK(netHordeHeldOut(2));
    netHordeSwitchTick();
    netHordeAdmitPlayers();   /* nor any other path in a wave */
    CHECK(netSlotIsSpectator(2));
    {
        ENetPeer back = {0};   /* by address (the fixture's every peer is 127.0.0.1), under a new name */
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Boris");
        s_client_peers[2] = &back;
        CHECK(netHordeHeldOut(2));
        s_client_peers[2] = NULL;
        CHECK(!netHordeHeldOut(2));   /* a new name, another address: a new player */
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Natalya");
    }
    fixture_horde.phase = HORDE_INTERMISSION;   /* the wave is over */
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(2) && s_horde_left_down_count == 0);
    /* one that dropped out up is held as well (owner, 2026-12-09: "quitting the game mid-wave
     * and rejoining gets the same wait"); one that watched all wave long is no one to hold */
    fixture_horde.phase = HORDE_WAVE;
    netHostDropSlot(2, NULL);
    CHECK(s_horde_left_down_count == 1);
    s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].loaded = 1;
    s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN;
    snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Natalya");
    netHordeSwitchTick();
    CHECK(netSlotIsSpectator(2));
    fixture_horde.phase = HORDE_INTERMISSION;
    netHordeSwitchTick();
    CHECK(!netSlotIsSpectator(2) && s_horde_left_down_count == 0);
    fixture_horde.phase = HORDE_WAVE;
    s_lobby_state.slots[2].spectator = NET_SPECTATOR_PERMANENT;
    netHostDropSlot(2, NULL);
    CHECK(s_horde_left_down_count == 0);
    /* 8. internet peers share recycled ICE virtual addresses 127.100.0.x (net_ice.cpp,
     * web_net_rtc.cpp): the holdout ignores virtual ICE IPs so an unrelated joiner on
     * the recycled slot is not locked out, and still holds the quitter by name or friend code. */
    fixture_horde.phase = HORDE_WAVE;
    s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].loaded = 1;
    s_lobby_state.slots[2].spectator = NET_SPECTATOR_NONE;
    snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Natalya");
    snprintf(s_slot_friend_code[2], sizeof(s_slot_friend_code[2]), "NATALYA1");
    fixture_peer_ip = "127.100.0.2";
    s_client_peers[2] = &gone;
    netHostDropSlot(2, NULL);
    s_client_peers[2] = NULL;
    CHECK(s_horde_left_down_count == 1 && s_horde_left_down[0].ip[0] == '\0');
    {
        /* unrelated internet joiner gets the recycled virtual address 127.100.0.2: must play */
        ENetPeer back = {0};
        s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].loaded = 1;
        s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN;
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Boris");
        snprintf(s_slot_friend_code[2], sizeof(s_slot_friend_code[2]), "BORIS999");
        s_client_peers[2] = &back;
        CHECK(!netHordeHeldOut(2));
        netHordeSwitchTick();
        CHECK(!netSlotIsSpectator(2));
        /* quitter returns under a different name with the same friend code: held out */
        s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN;
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Alec");
        snprintf(s_slot_friend_code[2], sizeof(s_slot_friend_code[2]), "NATALYA1");
        fixture_peer_ip = "127.100.0.3";
        CHECK(netHordeHeldOut(2));
        netHordeSwitchTick();
        CHECK(netSlotIsSpectator(2));
        /* quitter returns with the same name and no friend code: held out */
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "natalya");
        s_slot_friend_code[2][0] = '\0';
        CHECK(netHordeHeldOut(2));
        /* IPv4-mapped IPv6 virtual ICE address is ignored the same way */
        s_lobby_state.slots[2].spectator = NET_SPECTATOR_NONE;
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Xenia");
        fixture_peer_ip = "::ffff:127.100.0.2";
        netHostDropSlot(2, NULL);
        s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].loaded = 1;
        s_lobby_state.slots[2].spectator = NET_SPECTATOR_LATE_JOIN;
        snprintf(s_lobby_state.slots[2].name, sizeof(s_lobby_state.slots[2].name), "Ourumov");
        s_client_peers[2] = &back;
        CHECK(!netHordeHeldOut(2));
        s_client_peers[2] = NULL;
    }
    fixture_peer_ip = NULL;
    s_slot_friend_code[2][0] = '\0';
    fixture_horde.phase = HORDE_INTERMISSION;
    netHordeSwitchTick();
    CHECK(s_horde_left_down_count == 0);
    fixture_horde = (HordeState){0};
    s_state = NET_STATE_HOSTING_LOBBY;
    return 0;
}

/* Someone watching is no one to play (owner, 2026-12-02, spectating on Quest): a host
 * alone with a spectator stays in the warmup when its clock runs out, rather than
 * counting down and reloading everyone; the watcher's READY makes two; and a round left
 * to one player and a spectator goes back to the warmup as a lone player's does */
EXPORT int test_core_spectator_not_a_player(void) {
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_WARMUP;
    s_lobby_state.config.mode=NET_MODE_DEATHMATCH;
    s_lobby_state.slots[2].connected=s_lobby_state.slots[3].connected=0;
    s_lobby_state.slots[1].spectator=NET_SPECTATOR_PERMANENT;s_lobby_state.slots[1].ready=0;
    CHECK(netGetConnectedPlayerCount()==2 && netGetContenderCount()==1);
    netHostRoundTick(clock_us);
    clock_us=s_warmup_end_us ? s_warmup_end_us : clock_us+200000000ull;
    netHostRoundTick(clock_us);netHostRoundTick(clock_us+1);
    CHECK(!s_start_requested && !s_next_round_at_us && !s_round_reset_loading && s_phase==NET_PHASE_WARMUP);
    s_lobby_state.slots[1].ready=1;
    CHECK(netGetContenderCount()==2);   /* PLAY NEXT ROUND: a player to come */
    /* two in a round and a spectator; one leaves */
    fixture(0);netLatchRoundSettings();s_state=NET_STATE_INGAME;s_phase=NET_PHASE_IN_PROGRESS;
    s_lobby_state.config.mode=NET_MODE_DEATHMATCH;s_round.config.mode=NET_MODE_DEATHMATCH;
    s_lobby_state.slots[3].connected=0;
    s_lobby_state.slots[2].spectator=NET_SPECTATOR_PERMANENT;s_lobby_state.slots[2].ready=0;
    netHostDropSlot(1,NULL);
    CHECK(!s_lobby_state.slots[1].connected && netGetConnectedPlayerCount()==2);
    CHECK(s_round_reset_loading);   /* back to the warmup, as a lone player's round */
    return 0;
}

/* A watcher's READY (owner, 2026-12-02: "I hit ready up, but when the next round
 * started, I was still a spectator"): the next round's roster takes them when it has
 * room or a bot's place; with neither they keep watching */
EXPORT int test_core_watcher_joins(void) {
    /* room: four players of six, a watcher in slot 4 */
    fixture(0);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.max_players = 6;
    s_lobby_state.config.bot_mode = NET_BOT_OFF;
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;
    s_lobby_state.slots[4].ready = 0;
    netLatchRoundSettings();
    CHECK(netSlotIsPermanentSpectator(4));                   /* no READY: still watching */
    CHECK(!netWarmupSettingsChanged());
    s_lobby_state.slots[4].ready = 1;
    CHECK(netWarmupSettingsChanged());                      /* the warmup's START reloads with them */
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(4) && s_lobby_state.slots[4].spectator == NET_SPECTATOR_NONE);
    netBeginRoundReset(false);
    CHECK(s_lobby_state.slots[4].spectator == NET_SPECTATOR_NONE);   /* and plays the round it loads */

    /* PLAY NEXT ROUND pressed during a match: the match's end keeps it (a player's
     * READY is cleared as before), and the next round's latch takes them */
    fixture(0);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_IN_PROGRESS; s_match_ended = false;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.max_players = 6;
    s_lobby_state.config.bot_mode = NET_BOT_OFF;
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;
    s_lobby_state.slots[4].ready = 1;
    s_lobby_state.slots[1].ready = 1;
    netHostRoundEnded();
    CHECK(s_match_ended && s_lobby_state.slots[4].ready == 1 && s_lobby_state.slots[1].ready == 0);
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(4));
    s_match_ended = false;

    /* a full 2v2 of people: no place, they keep watching */
    fixture(5);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.max_players = 6;
    s_lobby_state.config.bot_mode = NET_BOT_OFF;
    for (int i = 0; i < 4; i++) s_lobby_state.slots[i].team = (uint8_t)(i < 2 ? NET_TEAM_RED : NET_TEAM_BLUE);
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;
    s_lobby_state.slots[4].ready = 1;
    netLatchRoundSettings();
    CHECK(netSlotIsPermanentSpectator(4));
    CHECK(!netWarmupSettingsChanged());   /* and no reload for them */

    /* a 2v2 with a bot: the watcher takes the bot's place and side */
    fixture(5);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.max_players = 6;
    s_lobby_state.config.bot_mode = NET_BOT_FILL;
    for (int i = 0; i < 4; i++) s_lobby_state.slots[i].team = (uint8_t)(i < 2 ? NET_TEAM_RED : NET_TEAM_BLUE);
    s_lobby_state.slots[3].is_bot = 1;
    s_round.team[3] = NET_TEAM_BLUE;
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;
    s_lobby_state.slots[4].ready = 1;
    CHECK(netWarmupSettingsChanged());
    netLatchRoundSettings();
    CHECK(!netSlotIsPermanentSpectator(4) && s_lobby_state.slots[4].team == NET_TEAM_BLUE);
    CHECK(!netSlotIsBot(3));

    /* a watcher's READY in a team scenario needs no side first */
    fixture(5);
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;
    s_lobby_state.slots[4].ready = 0;
    s_local_slot = 4;
    netLobbySetReadySlot(4, 1);
    CHECK(s_lobby_state.slots[4].ready == 1);
    s_local_slot = 0;
    s_state = NET_STATE_HOSTING_LOBBY;
    return 0;
}

__declspec(dllexport) int test_core_permanent_spectator(void) {
    /* 1. Role queries: only spectator == 2 (or dedicated seat) is a permanent spectator. */
    fixture(1);
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_IN_PROGRESS;
    s_lobby_state.slots[0].connected = 1; s_lobby_state.slots[0].spectator = NET_SPECTATOR_NONE;
    s_lobby_state.slots[1].connected = 1; s_lobby_state.slots[1].spectator = NET_SPECTATOR_LATE_JOIN;
    s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[3].connected = 1; s_lobby_state.slots[3].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[0].eliminated = 1; /* eliminated active player is NOT a permanent spectator */

    CHECK(!netSlotIsPermanentSpectator(0) && !netSlotIsPermanentSpectator(1));
    CHECK(netSlotIsPermanentSpectator(2) && netSlotIsPermanentSpectator(3));
    CHECK(netSlotIsSpectator(1) && netSlotIsSpectator(2) && !netSlotIsSpectator(0));
    CHECK(netGetSpectatorCount() == 2);
    CHECK(netGetLeadSpectatorSlot() == 2); /* 1st permanent spectator is Lead Director */

    s_local_slot = 0; CHECK(!netLocalIsPermanentSpectator() && !netLocalIsLeadSpectator());
    s_local_slot = 1; CHECK(!netLocalIsPermanentSpectator() && !netLocalIsLeadSpectator());
    s_local_slot = 2; CHECK(netLocalIsPermanentSpectator() && netLocalIsLeadSpectator());
    s_local_slot = 3; CHECK(netLocalIsPermanentSpectator() && !netLocalIsLeadSpectator());
    s_local_slot = 0;

    /* 2. Round reset & Horde admission never auto-promote permanent spectators, while promoting late-joiners. */
    s_lobby_state.slots[1].loaded = s_lobby_state.slots[2].loaded = s_lobby_state.slots[3].loaded = 1;
    netBeginRoundReset(true);
    CHECK(s_lobby_state.slots[0].spectator == NET_SPECTATOR_NONE);
    CHECK(s_lobby_state.slots[1].spectator == NET_SPECTATOR_NONE); /* late-join promoted */
    CHECK(s_lobby_state.slots[2].spectator == NET_SPECTATOR_PERMANENT); /* permanent preserved */
    CHECK(s_lobby_state.slots[3].spectator == NET_SPECTATOR_PERMANENT); /* permanent preserved */

    s_round.config.mode = NET_MODE_HORDE;
    s_lobby_state.config.mode = NET_MODE_HORDE;
    s_lobby_state.slots[1].spectator = NET_SPECTATOR_LATE_JOIN;
    s_lobby_state.slots[1].loaded = s_lobby_state.slots[2].loaded = 1;
    s_lobby_state.slots[2].ready = 0;   /* a watcher plays by its READY only (b9280e22): the fixture readies everyone */
    netHordeAdmitPlayers();
    CHECK(s_lobby_state.slots[1].spectator == NET_SPECTATOR_NONE);
    CHECK(s_lobby_state.slots[2].spectator == NET_SPECTATOR_PERMANENT);

    /* 3. Permanent spectators never block ready, launch, team roster, all-loaded, or warmup settings. */
    fixture(1);
    s_state = NET_STATE_HOSTING_LOBBY; s_max_players = 6;
    s_lobby_state.config.mode = NET_MODE_DEATHMATCH;
    s_lobby_state.config.scenario = 5; /* 2v2 */
    for (int i = 0; i < 4; i++) {
        s_lobby_state.slots[i].connected = 1;
        s_lobby_state.slots[i].ready = 1;
        s_lobby_state.slots[i].loaded = 1;
        s_lobby_state.slots[i].spectator = NET_SPECTATOR_NONE;
        s_lobby_state.slots[i].team = (uint8_t)(i < 2 ? NET_TEAM_RED : NET_TEAM_BLUE);
    }
    /* Slot 4: permanent spectator, unready, unloaded, NET_TEAM_NONE */
    s_lobby_state.slots[4].connected = 1;
    s_lobby_state.slots[4].ready = 0;
    s_lobby_state.slots[4].loaded = 0;
    s_lobby_state.slots[4].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[4].team = NET_TEAM_NONE;

    int humans = 0;
    int ready = netLobbyReadyCount(&humans);
    CHECK(humans == 4 && ready == 4);
    CHECK(netLobbyCanLaunch());
    CHECK(netTeamRosterReady());
    CHECK(netAllLoaded());
    CHECK(!netSetSlotTeam(4, NET_TEAM_RED)); /* permanent spectator cannot claim a team */

    netLatchRoundSettings();
    s_state = NET_STATE_INGAME; s_phase = NET_PHASE_WARMUP;
    CHECK(!netWarmupSettingsChanged()); /* permanent spectator does not dirty warmup */

    /* Permanent spectator is not prompted to ready up / choose team in round notice */
    s_start_requested = true;
    s_local_slot = 4;
    char notice[128];
    netRoundNoticeTextFit(notice, sizeof(notice), 0);
    CHECK(notice[0] == '\0');
    s_local_slot = 0; s_start_requested = false;

    /* 4. Voice isolation: permanent spectator isolated from combatants during active round, hears other spectators. */
    s_phase = NET_PHASE_IN_PROGRESS; s_match_ended = false;
    s_lobby_state.slots[5].connected = 1; s_lobby_state.slots[5].spectator = NET_SPECTATOR_LATE_JOIN;
    CHECK(!netVoiceSameGroup(4, 0));
    CHECK(netVoiceSameGroup(4, 5));

    /* 5. Host migration NEVER elects a permanent spectator. */
    ENetPeer hostPeer = {0};
    fixture(0);
    s_state = NET_STATE_INGAME; s_max_players = 4; s_host_slot = 0; s_server_peer = &hostPeer;
    s_local_slot = 1;
    s_lobby_state.slots[0].connected = 1; s_lobby_state.slots[0].owner_slot = 0; s_lobby_state.slots[0].spectator = 0;
    s_lobby_state.slots[1].connected = 1; s_lobby_state.slots[1].owner_slot = 1; s_lobby_state.slots[1].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[2].connected = 1; s_lobby_state.slots[2].owner_slot = 2; s_lobby_state.slots[2].spectator = NET_SPECTATOR_NONE;
    s_lobby_state.slots[3].connected = 0;
    netHostLost(&hostPeer);
    CHECK(s_host_slot == 2 && !s_takeover_pending && s_rejoining); /* slot 2 elected, NOT spectator slot 1 */

    /* When ONLY permanent spectator remains after host leaves: give up migration, never elect spectator! */
    fixture(0);
    s_state = NET_STATE_INGAME; s_max_players = 4; s_host_slot = 0; s_server_peer = &hostPeer;
    s_local_slot = 1;
    s_lobby_state.slots[0].connected = 1; s_lobby_state.slots[0].owner_slot = 0; s_lobby_state.slots[0].spectator = 0;
    s_lobby_state.slots[1].connected = 1; s_lobby_state.slots[1].owner_slot = 1; s_lobby_state.slots[1].spectator = NET_SPECTATOR_PERMANENT;
    s_lobby_state.slots[2].connected = 0; s_lobby_state.slots[3].connected = 0;
    netHostLost(&hostPeer);
    CHECK(s_state == NET_STATE_OFFLINE && !s_takeover_pending);

    /* Host migration elects a native player over a lower browser tab (release review 6): the
     * internet lobby keeps its creator's transport, and a native rejoiner would offer juice to a
     * browser host. A browser only when no native player is left (app.js resumes the lobby). */
    fixture(0);
    s_state = NET_STATE_INGAME; s_max_players = 4; s_host_slot = 0; s_server_peer = &hostPeer;
    s_local_slot = 3;
    for (int k = 0; k < 4; k++) { s_lobby_state.slots[k].connected = 1; s_lobby_state.slots[k].owner_slot = (uint8_t)k; s_lobby_state.slots[k].spectator = NET_SPECTATOR_NONE; }
    s_client_platform[1] = NET_PLATFORM_WEB; s_client_platform[2] = NET_PLATFORM_PC;
    netHostLost(&hostPeer);
    CHECK(s_host_slot == 2 && s_rejoining && !s_takeover_pending);   /* the PC in slot 2, not the browser in slot 1 */
    fixture(0);
    s_state = NET_STATE_INGAME; s_max_players = 4; s_host_slot = 0; s_server_peer = &hostPeer;
    s_local_slot = 3;
    for (int k = 0; k < 4; k++) { s_lobby_state.slots[k].connected = 1; s_lobby_state.slots[k].owner_slot = (uint8_t)k; s_lobby_state.slots[k].spectator = NET_SPECTATOR_NONE; }
    s_lobby_state.slots[3].spectator = NET_SPECTATOR_PERMANENT;   /* this machine only watches */
    s_client_platform[1] = NET_PLATFORM_WEB; s_client_platform[2] = NET_PLATFORM_WEB;
    netHostLost(&hostPeer);
    CHECK(s_host_slot == 1 && s_rejoining);   /* browsers alone: the lowest of them */
    s_client_platform[1] = s_client_platform[2] = NET_PLATFORM_UNKNOWN;

    /* 6. Refusal text when host disables spectators (NET_DISCONNECT_NO_SPECTATORS). */
    s_state = NET_STATE_CONNECTING; s_local_slot = -1; s_server_peer = &hostPeer;
    CHECK(netClientContentRefused(&hostPeer, NET_DISCONNECT_NO_SPECTATORS));
    const char *why = netTakeJoinRefusal();
    CHECK(why != NULL && strstr(why, "spectators") != NULL);

    /* 7. Join-as-spectator flag toggle. */
    netSetJoinAsSpectator(true);  CHECK(netGetJoinAsSpectator());
    netSetJoinAsSpectator(false); CHECK(!netGetJoinAsSpectator());

    s_host = NULL; s_server_peer = NULL; s_local_slot = 0; s_local_count = 1;
    s_local_slots[0] = 0; for (int k = 1; k < GEVR_MAX_LOCAL_PLAYERS; k++) s_local_slots[k] = -1;
    s_state = NET_STATE_HOSTING_LOBBY;
    return 0;
}
