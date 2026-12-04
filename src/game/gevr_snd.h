#ifndef _GEVR_SND_H_
#define _GEVR_SND_H_
#include <ultra64.h>
#include <bondtypes.h>

/* Search and destroy's game side (gevr_snd.c; the rules are net_snd.h's) */
void gevrSndStageLoaded(void);                      /* bondview_r.c: a stage's objects are new */
void gevrSndTick(void);                             /* bondview2.c: each player's tick */
s32 gevrSndHoldsDead(void);                         /* bondview2.c: the dead wait for the next round */
void gevrSndHudText(s32 slot, char *text, u32 size, s32 narrow);   /* net_player_sync.c */
s32 gevrSndBotGoal(s32 slot, coord3d *pos, StandTile **stan);      /* gevr_bot.c: 0 none, 1 go, 2 stand there */
#endif
