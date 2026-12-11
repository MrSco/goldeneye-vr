/*
 * Dynamic lights (issue #386), the game's side (gevr_dlights.c); the
 * emitters and the renderer's sets are port/include/gevr_dlight.h.
 */
#ifndef GEVR_DLIGHTS_H
#define GEVR_DLIGHTS_H

#include <ultra64.h>

/* lv.c: once a game frame (the clock's ticks), then around each view's world */
void gevrDlightFrame(s32 clockTicks);
Gfx *gevrDlightBeginView(Gfx *gdl);
Gfx *gevrDlightEndView(Gfx *gdl);
/* bg.c: the lights reaching the room drawn next; -1 every light of the view */
Gfx *gevrDlightRoomTag(Gfx *gdl, s32 room);
/* explosion.c: a fireball's sprites give off light, they don't take it */
Gfx *gevrDlightSuspend(Gfx *gdl);
Gfx *gevrDlightResume(Gfx *gdl);

/* sources */
void gevrDlightGunFlash(u32 key, f32 x, f32 y, f32 z, s32 room, s32 item);
s32 gevrDlightGunKind(s32 item);   /* the light an item's shot gives, -1 none (#404: the detonator) */
void gevrDlightGunStats(u32 *shots, u32 *lit);   /* shots seen and lit since the last call ("dlstat") */
void gevrDlightSpark(f32 x, f32 y, f32 z, s32 room);
void explosionFeedDynamicLights(void);   /* explosion.c */

/* emitter keys: a local player's hand, a character's hand */
#define GEVR_DL_KEY_PLAYER(player, hand) (0x1000u + (u32)(player) * 2u + (u32)(hand))
#define GEVR_DL_KEY_CHR(chrnum, hand)    (0x20000u + ((u32)(chrnum) & 0xFFFFu) * 2u + (u32)(hand))

#endif
