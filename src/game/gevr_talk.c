/*
 * The HUD's "talking" (Options > Voice, Talk: Push to talk or Toggle): while
 * the mic sends, a green ">)) TALKING" in the lower left, over the speedrun
 * clock's line (gevr_speedrun.c), so the player knows the others hear them.
 * Nothing with Open mic, as before (net_voice.c netVoiceTalking).
 *
 * Stereo: on the head-locked HUD panel with the messages and the countdown
 * (VR_HUD_CAPTURE_*_H), at full size in its corner, as the clock is.
 */
#include <ultra64.h>
#include <stdio.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondview.h"
#include "player.h"
#include "textrelated.h"
#include "hudaspect.h"
#include "fr.h"

extern int netVoiceTalking(void);
extern int netSlotIsLocalHuman(int slot);
extern s32 g_gevrStereo;

/* the clock's left edge (gevr_speedrun.c TIMER_LEFT, less its digit's half) and a line over its foot */
#define TALK_LEFT   0x1E
#define TALK_BOTTOM 16

Gfx *gevrTalkIndicatorRender(Gfx *gdl)
{
    static char text[] = ">)) TALKING\n";
    s32 x;
    s32 y;
    s32 w = 0;
    s32 h = 0;

    if (g_CurrentPlayer == NULL || !netVoiceTalking() || !netSlotIsLocalHuman(get_cur_playernum()))
    {
        return gdl;
    }
    textMeasure(&h, &w, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = viGetViewLeft() + TALK_LEFT;
    y = viGetViewTop() + viGetViewHeight() - TALK_BOTTOM - h;
    if (g_gevrStereo)
    {
        /* the panel shows the view's middle: in as far as the clock is */
        x = viGetViewLeft() + (viGetViewWidth() * 22) / 100;
    }
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_LEFT);
    gdl = microcode_constructor(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56570000); /* VR_HUD_CAPTURE_BEGIN_H */
        gDPNoOpTag(gdl++, 0x56590000); /* VR_HUD_FULL_SIZE_BEGIN */
    }
    gdl = textRenderOutlined(gdl, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0x40FF40FF, 0x000000A0,
                             (s32)viGetX(), viGetY(), 0, 0);
    gdl = combiner_bayer_lod_perspective(gdl);
    if (g_gevrStereo)
    {
        gDPNoOpTag(gdl++, 0x56590001); /* VR_HUD_FULL_SIZE_END */
        gDPNoOpTag(gdl++, 0x56570001); /* VR_HUD_CAPTURE_END_H */
    }
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
    return gdl;
}
