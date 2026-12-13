/*
 * The achievements card (docs/achievements.md): a picture of the player's
 * progress to share, drawn here in the name tag's 5x7 letters
 * (port/vr/gevr_bitmap_font.h) and written as a PNG beside the saves
 * (gevrPngWrite). No game state: the list and what is unlocked come from
 * gevr_achievements.c. port/tests/test_achievements.py draws it.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gevr_achievements.h"
#include "gevr_achievements_card.h"
#include "../vr/gevr_bitmap_font.h"

#define CARD_W GEVR_ACH_CARD_W
#define CARD_H GEVR_ACH_CARD_H

typedef struct { unsigned char r, g, b; } Rgb;

static const Rgb kBack = { 0x14, 0x14, 0x16 };
static const Rgb kPanel = { 0x24, 0x24, 0x28 };
static const Rgb kGold = { 0xE0, 0xB0, 0x40 };
static const Rgb kDim = { 0x6A, 0x6A, 0x70 };
static const Rgb kText = { 0xE8, 0xE8, 0xE8 };
static const Rgb kLocked = { 0x34, 0x34, 0x3A };

static void fill(unsigned char *px, int x, int y, int w, int h, Rgb c)
{
    int i, j;

    for (j = y; j < y + h; j++) {
        if (j < 0 || j >= CARD_H) continue;
        for (i = x; i < x + w; i++) {
            unsigned char *p;

            if (i < 0 || i >= CARD_W) continue;
            p = px + ((size_t) j * CARD_W + i) * 4;
            p[0] = c.r;
            p[1] = c.g;
            p[2] = c.b;
            p[3] = 0xFF;
        }
    }
}

/* the text's width at a scale: 6 columns a letter (5 and a gap) */
static int textW(const char *s, int scale)
{
    return (int) strlen(s) * 6 * scale - scale;
}

static void text(unsigned char *px, int x, int y, const char *s, int scale, Rgb c)
{
    for (; *s; s++, x += 6 * scale) {
        const unsigned char *rows = mr_font_glyph(*s);
        int r, b;

        for (r = 0; r < 7; r++) {
            for (b = 0; b < 5; b++) {
                if (rows[r] & (0x10 >> b)) {
                    fill(px, x + b * scale, y + r * scale, scale, scale, c);
                }
            }
        }
    }
}

/* text cut to fit a width, "..." when cut */
static void textFit(unsigned char *px, int x, int y, const char *s, int scale, int width, Rgb c)
{
    char buf[96];
    size_t n;

    snprintf(buf, sizeof(buf), "%s", s);
    n = strlen(buf);
    while (n > 3 && textW(buf, scale) > width) {
        n--;
        buf[n] = '\0';
        memcpy(buf + n - 3, "...", 3);
    }
    text(px, x, y, buf, scale, c);
}

void gevrAchCardDraw(unsigned char *px, const char *player)
{
    char line[96];
    int count = gevrAchCount(), have = gevrAchUnlockedCount();
    int i, cols = 12, cell = 56, gap = 8, gx, gy, bar, rowH;
    int recent[5], nrecent = 0;

    fill(px, 0, 0, CARD_W, CARD_H, kBack);
    fill(px, 0, 0, CARD_W, 8, kGold);

    text(px, 48, 40, "GOLDENEYE VR", 6, kGold);
    text(px, 48, 100, "ACHIEVEMENTS", 3, kText);
    if (player && player[0]) {
        textFit(px, CARD_W - 48 - textW(player, 3) < 560 ? 560 : CARD_W - 48 - textW(player, 3), 100, player, 3, 592, kDim);
    }

    /* the count and the bar */
    snprintf(line, sizeof(line), "%d / %d", have, count);
    text(px, 48, 150, line, 5, kText);
    snprintf(line, sizeof(line), "%d PERCENT", count ? have * 100 / count : 0);   /* the font has no %% */
    text(px, CARD_W - 48 - textW(line, 5), 150, line, 5, kGold);
    fill(px, 48, 200, CARD_W - 96, 16, kPanel);
    bar = count ? (CARD_W - 96) * have / count : 0;
    fill(px, 48, 200, bar, 16, kGold);

    /* a square per achievement, in the list's order: gold unlocked */
    gx = 48;
    gy = 244;
    rowH = (CARD_H - 80 - gy) / ((count + cols - 1) / cols) - gap;   /* the rows fill down to the footer */
    if (rowH > cell) rowH = cell;
    for (i = 0; i < count; i++) {
        int x = gx + (i % cols) * (cell + gap), y = gy + (i / cols) * (rowH + gap);

        fill(px, x, y, cell, rowH, gevrAchUnlockedAt(i) ? kGold : kLocked);
    }

    /* the latest unlocks, newest first, beside the squares */
    for (i = 0; i < count; i++) {
        int j, k;

        if (!gevrAchUnlockedAt(i)) continue;
        for (j = 0; j < nrecent && gevrAchUnlockedAt(recent[j]) >= gevrAchUnlockedAt(i); j++) {
        }
        if (j >= 5) continue;
        for (k = (nrecent < 5 ? nrecent : 4); k > j; k--) {
            recent[k] = recent[k - 1];
        }
        recent[j] = i;
        if (nrecent < 5) nrecent++;
    }
    {
        int x = gx + cols * (cell + gap) + 24, w = CARD_W - 48 - x, y = gy;

        text(px, x, y, "LATEST", 3, kDim);
        y += 36;
        if (nrecent == 0) {
            textFit(px, x, y, "None yet", 3, w, kText);
        }
        for (i = 0; i < nrecent; i++, y += 34) {
            textFit(px, x, y, gevrAchDef(recent[i])->name, 3, w, kText);
        }
    }
    text(px, 48, CARD_H - 40, "GOLDENEYEVR.COM", 2, kDim);
}

int gevrAchCardWrite(const char *path, const char *player, int (*writePng)(const char *, const unsigned char *, int, int))
{
    unsigned char *px = malloc((size_t) CARD_W * CARD_H * 4);
    int ok;

    if (!px) {
        return 0;
    }
    gevrAchCardDraw(px, player);
    ok = writePng(path, px, CARD_W, CARD_H);
    free(px);
    return ok;
}
