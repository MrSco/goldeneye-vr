/*
 * The kill feed (GE32's "%s killed %s", "%s killed themselves", "%s died"): a few
 * short-lived lines in each view's top-left corner, every multiplayer mode, every
 * screen (a split screen's views each draw them; a headset's HUD panel too).
 *
 * A line is noted where the game counts the death (bondview2.c record_damage_kills,
 * at kill_counts): on the owner's machine for its own players and the host's bots,
 * and on every other machine when the owner reports the death (net_player_sync.c),
 * credited to the killer the owner names in its state (net_rules.h netDeadCode).
 * So every machine notes the same line for each death.
 */
#include <ultra64.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <fr.h>
#include "player.h"
#include "textrelated.h"
#include "net_game.h"
#include "system.h"
#include "gevr_killfeed.h"

#define FEED_LINES   6          /* kept */
#define FEED_SHOWN   4          /* drawn, newest last */
#define FEED_US      5000000ull /* each line's life */
#define FEED_FADE_US 600000ull  /* its fade at the end */

typedef struct {
    char text[64];
    s32 killer, victim;
    u64 at;
} FeedLine;

static FeedLine s_feed[FEED_LINES];
static s32 s_next;

extern bool netIsActive(void);
extern const char *netGetSlotName(int slot);
extern s32 g_gevrStereo;
extern int VrMrSpectatorCleanHud;
extern int gevrSpectating(void);

static void feedName(s32 slot, char *out, u32 size)
{
    const char *name = netIsActive() && slot >= 0 && slot < MAX_PLAYER_COUNT ? netGetSlotName(slot) : NULL;

    if (name != NULL && name[0]) snprintf(out, size, "%.20s", name);
    else snprintf(out, size, "Player %d", (int) slot + 1);
}

void gevrKillFeedText(char *out, u32 size, const char *killer, const char *victim, s32 kind)
{
    if (kind == GEVR_FEED_DIED) snprintf(out, size, "%s died", victim);
    else if (kind == GEVR_FEED_SELF) snprintf(out, size, "%s killed themselves", victim);
    else snprintf(out, size, "%s killed %s", killer, victim);
}

void gevrKillFeedNote(s32 killer, s32 victim, s32 noAttacker)
{
    FeedLine *l = &s_feed[s_next];
    char k[24], v[24];
    const s32 kind = noAttacker ? GEVR_FEED_DIED : killer == victim ? GEVR_FEED_SELF : GEVR_FEED_KILL;

    feedName(killer, k, sizeof(k));
    feedName(victim, v, sizeof(v));
    gevrKillFeedText(l->text, sizeof(l->text), k, v, kind);
    l->killer = kind == GEVR_FEED_KILL ? killer : -1;
    l->victim = victim;
    l->at = sysGetMicroseconds();
    s_next = (s_next + 1) % FEED_LINES;
    sysLogPrintf(LOG_NOTE, "killfeed: %s", l->text);
}

void gevrKillFeedClear(void)
{
    memset(s_feed, 0, sizeof(s_feed));
    s_next = 0;
}

Gfx *gevrKillFeedDraw(Gfx *gdl, s32 below)
{
    const u64 now = sysGetMicroseconds();
    const s32 me = get_cur_playernum();
    const FeedLine *shown[FEED_SHOWN];
    s32 n = 0, i, x, y, lineheight, wmax = 0;

    if (!gevrMpRules() || g_CurrentPlayer == NULL || g_CurrentPlayer->mpmenuon || (gevrSpectating() && VrMrSpectatorCleanHud))
    {
        return gdl;
    }
    /* the newest FEED_SHOWN still alive, oldest first */
    for (i = 1; i <= FEED_LINES && n < FEED_SHOWN; i++)
    {
        const FeedLine *l = &s_feed[(s_next - i + FEED_LINES * 2) % FEED_LINES];

        if (l->at == 0 || now - l->at >= FEED_US) break;
        shown[n++] = l;
    }
    if (n == 0) return gdl;
    for (i = 0; i < n / 2; i++)
    {
        const FeedLine *t = shown[i];
        shown[i] = shown[n - 1 - i];
        shown[n - 1 - i] = t;
    }
    gdl = microcode_constructor(gdl);
    lineheight = ptrFontBankGothicChars['['].height + ptrFontBankGothicChars['['].baseline;
    for (i = 0; i < n; i++)
    {
        s32 w = 0, h = 0;

        textMeasure(&h, &w, (char *) shown[i]->text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        if (w > wmax) wmax = w;
    }
    if (g_gevrStereo)
    {
        /* the HUD panel's upper left, as the stats (bondview2.c gevrDrawStats) */
        x = viGetViewLeft() + (viGetViewWidth() * 22) / 100;
        y = viGetViewTop() + (viGetViewHeight() * 20) / 100;
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
    else
    {
        x = viGetViewLeft() + 12;
        y = viGetViewTop() + 10;
    }
    if (below > y) y = below;
    for (i = 0; i < n; i++)
    {
        const FeedLine *l = shown[i];
        const u64 age = now - l->at;
        const u32 a = age + FEED_FADE_US > FEED_US ? (u32) ((FEED_US - age) * 255ull / FEED_FADE_US) : 255u;
        /* you: gold when you killed, red when you died */
        const u32 rgb = l->killer == me ? 0xffd060u : l->victim == me ? 0xff8080u : 0xf0f0f0u;
        s32 tx = x, ty = y;

        gdl = microcode_constructor_related_to_menus(gdl, x - 3, y - 1, x + wmax + 3, y + lineheight + 1, (a * 0xA0u / 255u) & 0xff);
        gdl = textRender(gdl, &tx, &ty, (char *) l->text, ptrFontBankGothicChars, ptrFontBankGothic, (rgb << 8) | (a & 0xff),
                         viGetX(), viGetY(), 0, 0);
        y += lineheight + 2;
    }
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    return gdl;
}
