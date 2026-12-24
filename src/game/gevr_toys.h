#ifndef _GEVR_TOYS_H_
#define _GEVR_TOYS_H_
/*
 * The Diorama's copies (gevr_toys.c): characters of this machine alone, plucked off the table
 * online or while spectating, who play in the player's own room and touch nothing of the game.
 */
#include <ultra64.h>
#include <bondtypes.h>

/* Their slots are g_ChrSlots' own, past g_NumChrSlots (initguards.c): everything that walks the
 * game's guards (the network, Horde, the AI, the spawns, the free-slot count) stops before them */
#define GEVR_TOY_SLOTS 10
#define GEVR_TOYS_OUT  8     /* at once: vr_mr.h VR_MR_ROOM_MAX_ACTORS */

s32 gevrToyIs(const ChrRecord *chr);
/* by vr_mr.cpp's entity id (VR_MR_TOY_ENTITY + number): his character, NULL when gone; and back, -1 */
ChrRecord *gevrToyChr(s32 entity);
s32 gevrToyEntity(const ChrRecord *chr);
/* whom he was copied from, by entity id (gevr_spectator.c: their eyes); a figure's own else */
s32 gevrToySource(s32 entity);
s32 gevrToyPlayer(s32 entity);   /* the player he is a copy of, -1 a guard's */
extern s32 g_gevrToySlot;        /* chr.c: the slot gevrToyMake is filling, -1 none */
/* a copy of the live figure source (his prop src, a player's number or -1): his entity id, or -1
 * with no room for one. A copy of him already out goes first */
s32 gevrToyMake(s32 source, PropRecord *src, s32 player);
/* propobj.c weaponCreate, hatCreate: while a copy is dressed, his gun or hat is one of the copies'
 * own records, NULL with none left; never one of the game's 30 (a wave's guards' and the party's) */
s32 gevrToyDressing(void);
ObjectRecord *gevrToyObject(s32 hat);
/* each tick after the hands: the ones no hand, table or room holds any more go */
void gevrToysTick(void);
void gevrToysReset(void);
void gevrToyRemove(s32 entity);
/* chr.c round his tick: what he does is done to the figure he fights, on his own paths, and
 * counts for nobody. Every Enter has its Leave */
void gevrToyEnter(ChrRecord *chr);
void gevrToyLeave(void);
s32 gevrToyThinks(void);
/* chraction.c: TRUE when he has nobody to fight (he stands; his list waits) */
s32 gevrToyThink(ChrRecord *chr);
/* chraction.c: his shot found the one he fights, not Bond: TRUE when that is so */
s32 gevrToyShot(ChrRecord *chr, ITEM_IDS item);

#endif
