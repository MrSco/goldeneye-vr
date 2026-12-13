#ifndef GEVR_ACHIEVEMENTS_CARD_H
#define GEVR_ACHIEVEMENTS_CARD_H
/*
 * The achievements card (port/src/gevr_achievements_card.c, docs/achievements.md):
 * the player's progress as a picture to share, 1200 x 630 (a link preview's size).
 */
#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_ACH_CARD_W 1200
#define GEVR_ACH_CARD_H 630
#define GEVR_ACH_CARD_FILE "achievements.png"   /* beside the saves */

/* draw into px (GEVR_ACH_CARD_W x GEVR_ACH_CARD_H, RGBA); player: a name or "" */
void gevrAchCardDraw(unsigned char *px, const char *player);
/* draw and write it with writePng (gevrPngWrite: 1 written, 0 not) */
int gevrAchCardWrite(const char *path, const char *player, int (*writePng)(const char *, const unsigned char *, int, int));

#ifdef __cplusplus
}
#endif
#endif
