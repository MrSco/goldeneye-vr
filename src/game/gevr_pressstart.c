/*
 * PRESS START when a multiplayer stage loads (GE32's "Press Start"), so nobody
 * runs off while still holding the stick from the menus. GoldenEye's own match
 * start has only the camera's swirl round Bond (CAMERAMODE_MP), and its "press
 * start" is the death screen's; this is GE32's.
 *
 * Each of this machine's players waits on its own: the match does not wait for
 * anyone (online, the others play on). While waiting a player stands still,
 * fires nothing and takes no harm (its owner's machine decides its damage), and
 * a press made after the load (START, A or the trigger; a headset's trigger or
 * A; a touch screen's FIRE or START) lets it go. After GEVR_PRESS_START_MAX_US it goes by itself, so a player away
 * from the screen cannot hold up an elimination round.
 *
 * Armed at the stage's load (lv.c), read by the input (port/src/input.c), drawn
 * in the view (bondview2.c).
 */
#include <ultra64.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <bondtypes.h>
#include <fr.h>
#include "player.h"
#include "textrelated.h"
#include "net_game.h"
#include "system.h"
#include "gevr_pressstart.h"

#define GEVR_PRESS_START_MAX_US 15000000ull

static u8 s_waiting[MAX_PLAYER_COUNT];
static u8 s_upSeen[MAX_PLAYER_COUNT];   /* every button let go since the load: the next press is a new one */
static u64 s_armedUs[MAX_PLAYER_COUNT];
static u8 s_swallow[MAX_PLAYER_COUNT];   /* the releasing press, held: still the prompt's */

extern bool netIsActive(void);
extern bool netIsDedicated(void);
extern bool netSlotIsLocalHuman(int slot);
extern bool netSlotIsSpectator(int slot);
extern s32 g_gevrStereo;
extern s32 bossGetStageNum(void);
extern int netInMatchLobby(void);

/* a player of this machine who plays (not a bot, not watching) */
static s32 pressStartLocal(s32 slot)
{
    if (slot < 0 || slot >= getPlayerCount() || slot >= MAX_PLAYER_COUNT) return FALSE;
    if (!netIsActive()) return TRUE;
    return !netIsDedicated() && netSlotIsLocalHuman(slot) && !netSlotIsSpectator(slot);
}

void gevrPressStartArm(void)
{
    s32 i;

    memset(s_waiting, 0, sizeof(s_waiting));
    memset(s_swallow, 0, sizeof(s_swallow));
    {
        /* the play tests' runs (port/tests test_boot_straight.py prepare) play on at once */
        const char *off = getenv("GEVR_TEST_NO_PRESS_START");

        if (off != NULL && off[0] == '1') return;
    }
    if (!gevrMpRules() || bossGetStageNum() == LEVELID_TITLE || (netIsActive() && netInMatchLobby())) return;
    for (i = 0; i < getPlayerCount() && i < MAX_PLAYER_COUNT; i++)
    {
        if (!pressStartLocal(i)) continue;
        s_waiting[i] = 1;
        s_upSeen[i] = 0;
        s_armedUs[i] = sysGetMicroseconds();
        sysLogPrintf(LOG_NOTE, "pressstart: player %d waits for a press", i);
    }
}

s32 gevrPressStartWaiting(s32 slot)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT || !s_waiting[slot]) return FALSE;
    if (!pressStartLocal(slot) || bossGetStageNum() == LEVELID_TITLE)
    {
        s_waiting[slot] = 0;   /* watching, or the stage gone */
        return FALSE;
    }
    if (sysGetMicroseconds() - s_armedUs[slot] >= GEVR_PRESS_START_MAX_US)
    {
        s_waiting[slot] = 0;
        sysLogPrintf(LOG_NOTE, "pressstart: player %d goes by itself", slot);
        return FALSE;
    }
    return TRUE;
}

s32 gevrPressStartInput(s32 slot, s32 pressed, s32 anyHeld)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return FALSE;
    /* the press that let it go is the prompt's alone: its buttons stay away until let go,
     * so START does not open the pause as well */
    if (s_swallow[slot])
    {
        if (anyHeld) return TRUE;
        s_swallow[slot] = 0;
        return FALSE;
    }
    if (!gevrPressStartWaiting(slot)) return FALSE;
    if (!anyHeld) s_upSeen[slot] = 1;
    if (pressed && s_upSeen[slot])
    {
        s_waiting[slot] = 0;
        s_swallow[slot] = 1;
        sysLogPrintf(LOG_NOTE, "pressstart: player %d pressed start, %.1f s after the load", slot,
                     (double) (sysGetMicroseconds() - s_armedUs[slot]) / 1e6);
    }
    return TRUE;
}

s32 gevrPressStartAnyWaiting(void)
{
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
        if (s_waiting[i]) return TRUE;
    return FALSE;
}

Gfx *gevrPressStartDraw(Gfx *gdl)
{
    const s32 me = get_cur_playernum();
    char text[96];
    s32 x, y, w = 0, h = 0, lineheight;

    if (!gevrPressStartWaiting(me) || g_CurrentPlayer == NULL || g_CurrentPlayer->mpmenuon) return gdl;
    {
        extern const char *gevrPressStartKey(void);   /* input.c: START's name on the device in hand */
        const char *key = g_gevrStereo ? "TRIGGER" : gevrPressStartKey();

        snprintf(text, sizeof(text), "PRESS %s", key && key[0] ? key : "START");
        for (char *c = text; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char) (*c - 'a' + 'A');   /* the HUD font's capitals */
    }
    gdl = microcode_constructor(gdl);
    textMeasure(&h, &w, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    lineheight = ptrFontBankGothicChars['['].height + ptrFontBankGothicChars['['].baseline;
    if (h < lineheight) h = lineheight;
    x = viGetViewLeft() + (viGetViewWidth() - w) / 2;
    y = viGetViewTop() + (viGetViewHeight() * 62) / 100;
    if (g_gevrStereo)
    {
        y = viGetViewTop() + (viGetViewHeight() * 45) / 100;
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
    }
    {
        /* a slow pulse, as GoldenEye's own "press start" on the title */
        const u32 t = (u32) ((sysGetMicroseconds() / 1000ull) % 1200ull);
        const u32 a = 0x90u + (t < 600 ? t : 1200 - t) * 0x6Fu / 600u;

        gdl = microcode_constructor_related_to_menus(gdl, x - 8, y - 4, x + w + 8, y + h + 4, 0x000000B0);
        gdl = textRender(gdl, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, 0xffffff00u | (a & 0xff),
                         viGetX(), viGetY(), 0, 0);
    }
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    return gdl;
}
