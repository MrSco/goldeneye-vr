#ifndef _GEVR_CTF_H_
#define _GEVR_CTF_H_
#include <ultra64.h>
#include <bondtypes.h>

/* Capture the flag's game side (gevr_ctf.c; the rules are net_ctf.h's) */
void gevrCtfStageLoaded(void);                      /* bondview_r.c: a stage's objects are new */
s32 gevrCtfStartPad(s32 slot, s32 *share);          /* bondview_r.c: a side's start pad, -1 not playing */
s32 gevrCtfRespawnPad(void);                        /* bondview2.c: the current player's, -1 not playing */
void gevrCtfTick(void);                             /* bondview2.c: each player's tick */
void gevrCtfHudText(s32 slot, char *text, u32 size, s32 narrow);   /* net_player_sync.c */
s32 gevrCtfBotGoal(s32 slot, coord3d *pos, StandTile **stan, s32 *chase);   /* gevr_bot.c */
s32 gevrCtfCarries(s32 slot);                       /* the slot has a flag */
#endif
