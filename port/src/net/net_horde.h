/* Integer-only game/port interface (the game's bool is s32). */
#ifndef GEVR_NET_HORDE_H
#define GEVR_NET_HORDE_H
#include "horde_rules.h"
#ifdef __cplusplus
extern "C" {
#endif
struct ChrRecord;
struct DoorRecord;
struct netbuf;
int netHordeActive(void);
int netHordeRunning(void); /* loaded, all players ready, not migrating */
void netHordeRetry(void);
/* The setup break (horde_rules.h hordeHoldSetup, protocol 29). */
int netHordeSetupBreak(void);        /* this run waits for its START WAVE */
int netHordeRestartPending(void);    /* the host's pending map differs from the run's: START restarts */
int netHordeHostCanStart(void);      /* the host, in the setup break, everyone loaded */
void netHordeHostStart(void);        /* START WAVE, or the restart on the pending map */
int gevrHordeStartRun(unsigned ticks);        /* the host: release the setup break */
int gevrHordeSetStartWave(unsigned wave);     /* the host: a new first wave, in the setup break */
void netHordeAdmitPlayers(void);
int netHordeHeldOut(int slot);   /* left the fight mid-wave, down or up: plays again at the wave's end */
void netHordeTick(void);
void netHordeReceive(struct netbuf *b);
void netHordeReceiveClient(int slot, struct netbuf *b);
void netHordeRequestAction(unsigned action, unsigned item);
void netHordeRequestActionSlot(int slot, unsigned action, unsigned item);
void netHordeSend(int slot); /* -1 broadcasts, otherwise late-join snapshot */
void gevrHordePrepareSetup(void);
int gevrHordeSkipProp(int type);
void gevrHordeStageLoaded(void);
void gevrHordeTick(int ticks);
void gevrHordeDefeat(void);
void gevrHordeRevived(void);
int gevrHordeDefeated(void);
void gevrHordeBecameHost(void);
void gevrHordeNotifyGuardHit(struct ChrRecord *chr, int attacker, int hitpart);
int gevrHordeOnUse(void);
int gevrHordeOnGrip(int ctrl, const float hand[3]);
void gevrHordeHoldInput(int channel, int pressed, int held, const float *hand, unsigned ticks);
int gevrHordeBossNoStun(const struct ChrRecord *chr);
int gevrHordeInstaKill(const struct ChrRecord *chr);
int gevrHordeDoorHeldOpen(const struct DoorRecord *door);
int gevrHordeXeniaWeapon(struct ChrRecord *chr);
int gevrHordeHandleAction(int slot, unsigned action, unsigned item);
uint64_t gevrHordeGuardToken(const struct ChrRecord *chr);
int gevrHordeTokenCurrent(uint64_t token);
unsigned gevrHordeGuardId(const struct ChrRecord *chr);
void gevrHordeSetGuardId(struct ChrRecord *chr, unsigned id);
/* The radar's enemies (radar.c, owner 2026-12-07): the world x and z of each wave
 * guard still standing, at most max; how many were written. 0 outside Horde. */
/* feet (NULL: not wanted): each guard's floor height, for the radar's floor carets */
int gevrHordeRadarGuards(float (*xz)[2], float *feet, int max);
/* The kind's look and run speed from the body the host chose (every headset). */
void gevrHordeDecorateGuard(struct ChrRecord *chr, int body);
/* The lobby's Start at wave, 1 normally (net_core.c). */
unsigned netHordeStartWave(void);
const HordeState *gevrHordeState(void);
void gevrHordeApplyState(const HordeState *state);
void gevrHordeText(char *text, unsigned size);
#ifdef __cplusplus
}
#endif
#endif
