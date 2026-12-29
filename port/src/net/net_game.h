/* Integer-only bridge for the original game C headers (which define bool). */
#ifndef GEVR_NET_GAME_H
#define GEVR_NET_GAME_H
#include "net_match.h"
#include "net_rules.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { CFG_STAGE, CFG_SCENARIO, CFG_WEAPON_SET, CFG_GAME_LENGTH, CFG_HEALTH,
       CFG_DUAL_WIELD, CFG_LOADOUTS, CFG_NEXT_ROUND, CFG_CUSTOM0, CFG_CUSTOM1,
       CFG_CUSTOM2, CFG_CUSTOM3, CFG_VOICE_MODE, CFG_FRIENDLY_FIRE, CFG_FUN_FLAGS, CFG_GUN_SIZE,
       CFG_MAX_PLAYERS, CFG_FAST_REINFORCEMENTS, CFG_BOT_MODE, CFG_BOT_COUNT, CFG_BOT_DIFFICULTY, CFG_MOVEMENT_SPEED,
       CFG_HANDICAPS, CFG_HORDE_STAGE, CFG_HORDE_START_WAVE, CFG_LOBBY, CFG_WARMUP, CFG_MUSIC,
       CFG_HORDE_HOUSE, CFG_FACES, CFG_DROP_WEAPON };
/* the host's Faces rule (NetMatchConfig.faces_off): 1 while players' photo faces are drawn in this
 * session (always offline) */
int netMatchFacesShown(void);
/* the host's Drop Weapon rule (NetMatchConfig.drop_weapon, #409): 1 when active in Co-op or Horde */
int gevrDropWeaponEnabled(void);
int netTakeJoinedInProgress(int *watching, int *over);   /* the joiner, once: came into a running match */
/* The Host Options page (gevr_online.c): the saved match hosting starts with, a row's value and its
 * step by the host's rules, saved (net_core.c netHostStep: CFG_BOT_COUNT is the Bots row, 0 Off,
 * 1 Fill, 2.. a fixed count; CFG_CUSTOM0..3 an item's list position; CFG_HORDE_STAGE Horde's map) */
int netHostValue(int field);
int netHostStep(int field, int dir);
/* The folder's list and grid pages: a choice set straight to a value (a stage, Horde's map too, as
 * its list index), by the steps' rules, saved; whether the config took it (net_core.c). Practice's
 * scenario is a position, 2 * scenario + 1 for its Watch: its choices in the row's order, a name, the one set */
int netHostSet(int field, int value);
int netPracticeSet(int field, int value);
int netPracticeScenarioChoices(int *pos, int max);
const char *netPracticeScenarioPosName(int pos);
int netPracticeScenarioPos(void);
int gevrNetConfigGet(int field);
/* Bot personalities (GE32's EDIT BOT; gevr_bot.c's header has each one's PD simulant) */
enum { NET_PERS_NORMAL, NET_PERS_CAMPER, NET_PERS_SNIPER, NET_PERS_RUSHER, NET_PERS_VENGEFUL, NET_PERS_COUNT };
int netBotPersonality(int slot);              /* the host's bot's, else Normal */
const char *netBotPersonalityName(int personality);
/* The bot editor (gevr_online.c's BOTS and EDIT BOT pages): bot n (0-based, the
 * bots' order) and All looks / All personalities. Names; steps (whether it changed:
 * the caller saves the settings). A hosted match takes a change at once. */
int netBotEditorCount(int practice);
const char *netBotLookName(int n);
const char *netBotPersonalityOf(int n);
int netBotLookStep(int n, int dir);
int netBotPersonalityStep(int n, int dir);
const char *netBotsPersonalityName(void);
int netBotsPersonalityStep(int dir);
/* a bot's Look page (gevr_online.c): bot n's look as VrMpBotLook has it (0 as All looks,
 * 100 + a character, 1 + a saved face), set to one; a saved face a bot may wear */
int netBotLook(int n);
int netBotLookSet(int n, int look);
int netBotFaceUsable(int face);
/* All looks' and All personalities' pages: All personalities set to one; whether bots
 * 0..count-1 have personalities / looks of their own ("Mixed") */
int netBotsPersonalitySet(int personality);
int netBotsPersonalityMixed(int count);
int netBotsLookMixed(int count);
/* The round's music choice (NET_MUSIC_*) and its track in GoldenEye's pool, -1 the level's own (gevr_mpmusic.c) */
int netActiveMusic(void);
int netActiveMusicTrack(void);
/* Horde's setup break and START WAVE (net_core.c; horde_rules.h hordeHoldSetup) */
int netHordeActive(void);
/* a Horde round in the scanned home (net_match.h NET_STAGE_HOUSE) is loading or loaded */
int netRoundHouse(void);
int netHordeSetupBreak(void);
int netHordeRestartPending(void);
int netHordeHostCanStart(void);
void netHordeHostStart(void);
/* Online in a co-op mission: where retail reads two or more players as a
 * deathmatch, the game asks this and plays the solo mission's rules. */
int gevrCoopActive(void);
int gevrCoopFastReinforcements(void); /* active host rule; independent of this headset's solo preference */
/* The lobby's or match's mode, for the settings table (port/src/gevr_settings.c):
 * co-op, or co-op and Horde. Unlike gevrCoopActive, true in the launcher's lobby. */
int gevrNetConfigCoop(void);
int gevrNetConfigPve(void);
void gevrNetConfigSet(int field, int value);
int gevrNetSlotChr(int slot);
int gevrNetSlotIsBot(int slot);       /* the host runs this slot with AI input (gevr_bot.c) */
int gevrNetOwnsSlot(int slot);        /* this headset decides the slot's life: its own, the host's bots */
int gevrNetSlotIsLocalHuman(int slot); /* controlled by a local human at this machine */
int gevrNetPlayerPaused(int playernum); /* co-op: local or remote player has pause/watch menu open */
int gevrLocalViewCount(void);         /* viewports drawn on this screen (online: local humans; a couch match: its seats; offline: getPlayerCount) */
int gevrLocalViewIndex(int slot);     /* 0..3 viewport index on this screen, or -1 if remote/bot */
int gevrCouchLoadPlayers(int players, int eligible); /* a couch match loads four for drop-ins (net_core.c) */
int gevrCouchSeats(void);             /* a couch match's seated players (slots 0..n-1), 0 if not one */
int gevrCouchSeatAdd(void);           /* a drop-in's slot, or -1 */
int gevrSlotInWorld(int slot);        /* the slot's player is in the world (online: occupied; couch: seated) */
int gevrSlotInRound(int slot);        /* ... and in the round (online: not spectating) */
int gevrViewsBySeat(void);            /* views from gevrLocalViewCount/Index: online, or a couch match */
int gevrNetBotFoes(int a, int b);     /* b is a's foe: not itself, not its side in a team round */
int gevrNetBotDifficulty(void);       /* the round's NET_BOT_MEAT .. NET_BOT_DARK */
int gevrNetBotRowsEditable(void);     /* the host's bot rows: deathmatch, outside a round in progress */
int netGetSlotTeam(int slot);
int netGetActiveSlotTeam(int slot);   /* the round's (netGetSlotTeam: the next round's) */
/* Per-player health (protocol 29, net_rules.h NET_HANDICAP_*): the slot's value, the
 * table index it will play with, the round's, whether this machine may change it */
int netGetSlotHandicap(int slot);
int netSlotHandicapIndex(int slot);
int netRoundHandicapIndex(int slot);
int netSlotHandicapEditable(int slot);
int gevrNetScenarioAccepted(int scenario);
unsigned netSessionCount(void);      /* hosting, joining or leaving: a new session */
unsigned netStageLoadCount(void);    /* this machine's stage loads */
unsigned netLobbyReturnCount(void);  /* the host's RETURN TO LOBBY, as this machine has seen them */
int netVoteRequested(void);          /* the host asked for the next round's votes */
int netBallotOpen(void);             /* a vote is taken now: not while the pre-match lobby counts down */
int netWarmupSettingsPending(void);  /* the host's changes wait for a reload into the warmup (START) */   /* the host's setter would take it (the folder's Scenario list) */
void netLobbySetHandicapSlot(int slot, int value);   /* a local seat's own (the host's seat: the host's) */
void netHostSetSlotHandicap(int slot, int value);    /* the host: anyone's */
int netHostSetBotCharacter(int slot, int chr_id);    /* the host: a bot's character (#397) */
int netHostSetBotFace(int slot, int face);           /* the host: a bot in a saved face (gevr_photo.h gevrFace*) */
int netHostSetBotsFace(int face);                    /* Bots' face: every bot in face, or -1 their own characters */
int netBotFaceOf(int slot);                          /* the saved face the host put on a bot, or -1 */
int netBotFacesSaved(void);                          /* Bot Looks: the saved faces there are (a server: none) */
const char *netBotsFaceName(void);                   /* ... the choice's name */
int netBotsFaceStep(int dir);                        /* ... a step through them: whether it changed */
/* a player's WATCH NEXT ROUND (docs/spectator.md): whether the slot may ask, whether
 * it has (the host's answer, with the lobby), and a local seat's ask */
int netSlotMayWatch(int slot);
int netSlotWantsToWatch(int slot);
void netLobbySetWatchSlot(int slot, int want);
int netGetSlotPing(int slot);
/* Local host policy. Cap is clamped to 0..80 ms. */
void netSetHostEqualization(int enabled, unsigned cap_ms);
int netGetHostEqualization(unsigned *cap_ms);
unsigned netGetSlotHostDelayMs(int slot);
void netHostEqualizationText(char *text, unsigned size);
void netBeginLocalShot(void);
void netEndLocalShot(void);
int netVoiceSlotSpectating(int slot);
int netTeamRosterReady(void);
enum { NET_START_WAIT_NONE, NET_START_WAIT_READY, NET_START_WAIT_TEAMS, NET_START_WAIT_LOADING, NET_START_WAIT_CLOCKS };
int netHostStartWaitReason(void);   /* what the host's requested START waits on */
int netTeamPlacesHeld(void);   /* the places a team match needs that its watchers hold (net_core.c) */
void netLobbySetTeam(unsigned char team);
int netTeamScore(int team);
int netDamageAllowed(int attacker, int target);
/* a local player choosing their character after dropping in: no damage (net_core.c) */
void netSetSlotChoosing(int slot, int choosing);
int netSlotChoosing(int slot);
int netSlotChoosingSeen(int slot);   /* any machine's player, from their moves */
void gevrVoiceListenerBasis(float forward[3], float up[3]);
int gevrNetSlotLoadout(int slot, int k);
unsigned char gevrNetItemAt(int idx);
int netStageEligible(int idx);
int netHordeStageEligible(int idx);   /* Horde's list: the same, its first entries */
int netActiveDualWield(void);
int netActiveCopiesPair(void);   /* flat screens: a second gun of a kind makes the pair (deathmatch only) */
int netActiveFunFlags(void);
int netActiveLineMode(void);
int netActiveGunSize(void);
int netActiveMovementSpeed(void);
int netLobbyCanLaunch(void);
int netRoundRosterReady(void);
int netLocalReady(void);
void gevrNetSetReady(int ready);
int netRemoteWeapon(int slot, int hand);
int netRemoteTrigger(int slot, int hand);
void netRemoteMovePlayed(int slot);   /* the copy ticks on its newest move: its shot has been fired here */
int netActiveLoadoutItem(int slot, int k);
/* Gun Game (net_match.c's ladder): the round plays it; a player's rung (their points) */
int netGunGameActive(void);
int netGunGameRung(int slot);
int netGunGameRungs(void);
int netGunGameItem(int rung);
const char *netItemName(int item);
/* Oddjob Hats: the round plays it (its throwing knives drawn as the hat) */
int netOddjobHatsActive(void);
/* Catch Oddjob (net_rules.h): the scenario; its rounds running; the round's Oddjob
 * (NET_CATCH_NONE none) and number; the last result (NET_CATCH_RESULT_*, the catcher or -1);
 * a slot's escapes (points); the round's clock; the head start; the host's round */
int netCatchScenario(void);
int netCatchPlaying(void);
int netCatchOddjob(void);
int netCatchRound(void);
int netCatchResult(int *catcher);
int netCatchEscapes(int slot);
int netCatchMsLeft(void);
int netCatchMsIn(void);
int netCatchHeadStart(void);
void netCatchHostRound(int oddjob, int result, int catcher);
void netCatchHostKeepSending(void);
/* Capture the flag (net_ctf.h): the scenario; the flags running (the match on);
 * the host's state, every machine's; the bases where none are set yet (each
 * machine's own reckoning, the host's once it says them); the host's step with
 * the players as it has them (gevr_ctf.c) */
#include "net_ctf.h"
int netCtfScenario(void);
int netCtfPlaying(void);
int netCtfShown(void);
const NetCtfState *netCtfState(void);
void netCtfOfferBases(const float red[3], const float blue[3]);
void netCtfHostStep(const NetCtfPlayer *players, int n);
/* Search and destroy (net_snd.h): the scenario; the rounds running (the match
 * on); the host's state, every machine's, and the phase's time left; the sites
 * where none are set yet; the host's step and its ruling on a done plant or
 * defuse; a client asking it; the host taking a client's ask (gevr_snd.c) */
#include "net_snd.h"
int netSndScenario(void);
int netSndPlaying(void);
int netSndShown(void);
const NetSndState *netSndState(void);
uint32_t netSndMsLeft(void);
void netSndOfferSites(const float a[3], const float b[3]);
void netSndHostStep(const NetSndPlayer *players, int n);
int netSndHostAct(int slot, int team, int act, const float pos[3], float slack);
void netSndAsk(int slot, int act, const float pos[3]);
int netSndTakeAsk(int slot);
int netCountdownSecondsLeft(void);
void netHostContinue(void);
void netHostReturnToLobby(void);
int netHostCanStartRound(void);
void netHostStartRoundNow(void);
void netHostRequestVotes(void);
int netHostStartRequested(void);
int netWarmupSecondsLeft(void);
void netRoundNoticeText(char *text, unsigned size);
void netRoundNoticeTextFit(char *text, unsigned size, int narrow);   /* narrow: quarter views */
int netHostKickPlayer(int slot);
int netHostCanKickPlayer(int slot);
unsigned netSlotOccupant(int slot);   /* who is in slot, as a number (0 nobody): another one there is another */
int netLobbySlotConnected(int slot);
int gevrSpectating(void);
int gevrSlotSpectating(int slot);
int netPlayerIsSpectator(int slot);
int netPlayerIsPermanentSpectator(int slot);
int gevrLocalIsPermanentSpectator(void);
int netGetSpectatorCount(void);
const char *netGetSlotFriendCode(int slot);
int netGetLeadSpectatorSlot(void);
/*
 * A connected slot's name, or NULL. Declared here because bondview2.c called
 * it with no prototype: C's implicit int return truncated the 64-bit pointer
 * and sign-extended it (fault address 0xffffffffbda918ee, report fa289829,
 * a spectator label on a late join), the port's 32-bit-pointer defect class.
 */
const char *netGetSlotName(int slot);
int netPlayerInRound(int slot);
void gevrSpectatorAim(float yaw);
int netSpectatorTarget(void);
void netSpectatorFrame(void);
/* the first seat's watched player, picked by gevr_spectator.c (docs/spectator.md) */
int netSpectatorCanWatch(int slot);
int netSpectatorFollowing(void);
void netSpectatorFollow(int slot);
void netSpectatorStep(int direction);
void netSpectatorReset(void);
void gevrGiveOnlineLoadout(void);
void gevrEquipOnlineLoadout(void);
void gevrPreloadOnlineLoadouts(void);
void netTouchLocalActivity(void);
#ifdef __cplusplus
}
#endif
#endif
