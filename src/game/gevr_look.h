#ifndef GEVR_LOOK_H
#define GEVR_LOOK_H
#include <ultra64.h>

/*
 * A player's look (docs/in-game-launcher.md step 6, GE32's FACE page): an
 * outfit and a head on top of their character. 0 keeps the character's own;
 * else 1 + an index into the lists below, which every machine builds the same
 * from the character table (front.c mp_chr_setup).
 */
s32 gevrLookOutfitCount(void);
s32 gevrLookHeadCount(void);
const char *gevrLookOutfitName(s32 outfit);   /* 0: "Custom" (the character's own, a photo once set: 6b) */
const char *gevrLookHeadName(s32 head);       /* 0: "Custom" (the character's own, a photo once set: 6b) */
s32 gevrLookOutfitPhoto(s32 outfit);          /* the character whose portrait pictures it (mp_chr_setup's index) */
s32 gevrLookHeadPhoto(s32 head);
s32 gevrLookOutfitHasHead(s32 outfit);        /* the outfit carries its own head (its tile; not a seat's look: below) */
/* the body chr wears with this outfit (Custom: chr's own) takes a separate head: the
 * one test for the Head and photo rows, the preview, the portrait and what goes online */
s32 gevrLookBodyTakesHead(s32 chr, s32 outfit);
/* the player's photo is chr's face with this look (6b): the Custom head, worn on a
 * body without a head of its own (the head the photos are drawn on) */
s32 gevrLookPhotoShows(s32 chr, s32 outfit, s32 head);

/* the player's look: online the lobby slot's, else this screen's seat's (VrMpOutfit, VrMpHead) */
void gevrLookOf(s32 player, s32 *outfit, s32 *head);
/* what the player wears, given their character's (front.c get_player_mp_char_*) */
s32 gevrLookBody(s32 player, s32 chr);
s32 gevrLookHead(s32 player, s32 chr);
f32 gevrLookHeight(s32 player, s32 chr);
s32 gevrLookGender(s32 player, s32 chr);
/* the body and head the look gives a character (the FACE page's preview) */
void gevrLookModels(s32 chr, s32 outfit, s32 head, s32 *body, s32 *headmodel);

/* solo (#405): the seat's look over the mission's Bond, as Dab's Mod's Customize Character
 * goes over Joanna. body and head come in as the mission's; 0: no look, both kept */
s32 gevrLookSoloBond(s32 *body, s32 *head);

/* the sleeve the first-person hands wear (#405): Auto, or one of the game's own five
 * (bondview2.c gevrPlayerCuff turns it into a cuff). Online the lobby slot's, else the seat's */
#define GEVR_HANDS_AUTO    0
#define GEVR_HANDS_TUXEDO  1
#define GEVR_HANDS_BLUE    2
#define GEVR_HANDS_BOILER  3
#define GEVR_HANDS_JUNGLE  4
#define GEVR_HANDS_SNOW    5
#define GEVR_HANDS_COUNT   6
s32 gevrLookHands(s32 player);
const char *gevrLookHandsName(s32 hands);

/* the look the player's body was last built with (bondview2.c: a change reloads it) */
s32 gevrLookLoadedKey(s32 player);
s32 gevrLookKey(s32 player);

#endif
