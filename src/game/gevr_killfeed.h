#ifndef GEVR_KILLFEED_H
#define GEVR_KILLFEED_H

/* The kill feed (gevr_killfeed.c, GE32's lines): noted where a death is counted, drawn per view */
enum { GEVR_FEED_KILL = 0, GEVR_FEED_SELF = 1, GEVR_FEED_DIED = 2 };

void gevrKillFeedNote(s32 killer, s32 victim, s32 noAttacker);   /* bondview2.c record_damage_kills */
void gevrKillFeedText(char *out, u32 size, const char *killer, const char *victim, s32 kind);
void gevrKillFeedClear(void);                                      /* a stage's load */
Gfx *gevrKillFeedDraw(Gfx *gdl, s32 below);                       /* the view's HUD; below: the stats box's foot, 0 none */

#endif
