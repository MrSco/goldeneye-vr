#ifdef GEVR
#include "net_game.h"
#include "gevr_radar_floor.h"
#include "gevr_watch_status.h"
#include "../../port/vr/gevr_pause_menu.h"
#endif
#include <ultra64.h>
#include "math_atan2f.h"
#include "textrelated.h"
#include "front.h"
#include "fr.h"
#include "player.h"
#include "othermodemicrocode.h"
#include "image_bank.h"
#ifdef GEVR
extern bool netIsActive(void);
#endif


/**
 * NTSC address 0x7F0C6090.
 * PAL address 0x7F0C55A0.
*/

#ifdef GEVR
/*
 * #393: the radar's canvas units across, for one unit down. The HUD is laid out
 * on the game's 4:3 canvas, which fast3d stretches across a wider screen: the
 * radar's disc, blips and the health and armour arcs round it came out a third
 * wider than tall (the arcs' segments also snapped to whole canvas pixels,
 * bondview2.c gevrRenderRadarGauges). Dab's Mod lays the radar out in a square
 * frame (gehud.c hudFrame, geHudRadarBegin: 41 in from the view's right edge in
 * it); here its sizes across are multiplied by this. The aspect modes the
 * single-screen HUD uses (hudaspect.h) leave a split screen out, so the radar
 * keeps its own: 1 on a 4:3 screen and in stereo (portNativeAspect 0).
 */
f32 gevrRadarSqueeze(void)
{
    extern float portNativeAspect(void);   /* fast3d gfx_pc.cpp: 0 in stereo */
    const f32 aspect = portNativeAspect();

    return aspect > 1.3334f ? (4.0f / 3.0f) / aspect : 1.0f;
}

/*
 * Where the top message (bondview2.c gevrTopMessageLayout) stops: the canvas x
 * left of this view's radar and the health and armour arcs drawn round it,
 * or -1 when no radar shows. The radar's own tests and place, below.
 */
s32 gevrRadarClearX(void)
{
    extern s32 g_gevrStereo;
    extern int gevrLocalViewCount(void);
    extern int gevrLocalViewIndex(int slot);
    s32 left;
    s32 vidx;

    if ((getPlayerCount() == 1 && !netHordeActive()) || g_CurrentPlayer == NULL || g_CurrentPlayer->mpmenuon || g_CurrentPlayer->bonddead)
    {
        return -1;
    }
    if (!gevrWatchShowsStandard(g_gevrStereo, FALSE, VrWatchFaceStatus) || cheatIsActive(CHEAT_NO_RADAR_MP))
    {
        return -1;
    }
    left = (viGetViewLeft() + viGetViewWidth()) - (s32) (0x29 * gevrRadarSqueeze() + 0.5f);
    vidx = gevrLocalViewIndex(get_cur_playernum());
    if (gevrLocalViewCount() >= 3 && vidx >= 0 && !(vidx & 1))
    {
        left += (s32) (0xF * gevrRadarSqueeze() + 0.5f);
    }
    return left - (s32) (30 * gevrRadarSqueeze() + 0.5f);   /* the arcs reach about 24 left of the radar's centre */
}
#endif

#ifdef GEVR
#include "net_horde.h"
#include "system.h"
/*
 * Enemies on the radar (owner 2026-12-07): this port brings guards into
 * multiplayer, and GoldenEye's radar shows a match's opponents as dots, as
 * Call of Duty's zombies show on its map. Horde's wave guards are drawn as
 * the radar draws the players - their bearing from the heading, the same
 * bright range, clamped and dimmed past it - in red, the other players
 * keeping GoldenEye's yellow, so teammates and enemies read apart.
 */
#define GEVR_RADAR_ENEMIES 48

/* the floor caret (gevr_radar_floor.h): a little ^ over the dot for one a floor above, a v
 * under it for one below, in the dot's colour */
static Gfx *gevrRadarCaret(Gfx *DL, s32 x, s32 y, s32 rs, s32 colour, s32 step)
{
    if (step > 0)
    {
        DL = microcode_constructor_related_to_menus(DL, x - 2 * rs, y - 4 * rs, x + 2 * rs, y - 3 * rs, colour | 0xFF);
        DL = microcode_constructor_related_to_menus(DL, x - rs, y - 5 * rs, x + rs, y - 4 * rs, colour | 0xFF);
    }
    else if (step < 0)
    {
        DL = microcode_constructor_related_to_menus(DL, x - 2 * rs, y + 3 * rs, x + 2 * rs, y + 4 * rs, colour | 0xFF);
        DL = microcode_constructor_related_to_menus(DL, x - rs, y + 4 * rs, x + rs, y + 5 * rs, colour | 0xFF);
    }
    return DL;
}

/* this player's feet (gevr_radar_floor.h gevrRadarFeetOf): a player at this machine
 * stands on its own ground (field_70), another machine's on the ground the sync found
 * under its eye (gevrNetRemoteGround); one with neither has only its eye */
static f32 gevrRadarFeet(struct player *pl)
{
    extern bool netIsActive(void);
    extern bool netSlotIsLocalHuman(int slot);
    extern f32 gevrNetRemoteGround(PropRecord *prop, f32 ground);
    const f32 none = -3.4028235e38f;
    const f32 own = !netIsActive() || netSlotIsLocalHuman(getPlayerPointerIndex(pl->prop)) ? pl->field_70 : none;
    return gevrRadarFeetOf(pl->prop->pos.f[1], pl->eyeheight, gevrNetRemoteGround(pl->prop, own));
}

/* the log when a dot's caret changes: each height the step could come from, viewer and dot */
static void gevrRadarNote(s32 dot, s32 step)
{
    static s8 s_last[4][8];
    const s32 me = get_cur_playernum();
    struct player *a = g_CurrentPlayer, *b = g_playerPointers[dot];
    if (me < 0 || me >= 4 || dot < 0 || dot >= 8 || s_last[me][dot] == (s8) (step + 2)) return;
    s_last[me][dot] = (s8) (step + 2);
    sysLogPrintf(LOG_NOTE, "radar: player %d sees player %d caret %d: feet %.0f (prop %.0f eye %.0f stan %.0f ground %.0f), "
                 "own feet %.0f (prop %.0f eye %.0f stan %.0f ground %.0f)", me, dot, step,
                 gevrRadarFeet(b), b->prop->pos.f[1], b->eyeheight, b->stanHeight, b->field_70,
                 gevrRadarFeet(a), a->prop->pos.f[1], a->eyeheight, a->stanHeight, a->field_70);
}

static Gfx *gevrRadarEnemies(Gfx *DL, s32 start_left, s32 start_top, s32 radar_scale, f32 sq)
{
    f32 xz[GEVR_RADAR_ENEMIES][2], feet[GEVR_RADAR_ENEMIES];
    s32 n = gevrHordeRadarGuards(xz, feet, GEVR_RADAR_ENEMIES);
    s32 i;
    const f32 range = 16 * radar_scale;
    PropRecord *self = g_CurrentPlayer->prop;

    for (i = 0; i < n && self != NULL; i++)
    {
        f32 dx = xz[i][0] - self->pos.f[0];
        f32 dz = xz[i][1] - self->pos.f[2];
        f32 angle = ((atan2f(dx, dz) * 180.0f) / M_PI_F) + g_CurrentPlayer->vv_theta + 180.0f;
        f32 dist = sqrtf(dx * dx + dz * dz) * (range / NET_RADAR_BRIGHT_RANGE);
        s32 colour = 0xFF0000A0;
        s32 x, y;

        if (dist >= range)
        {
            dist = range;
            colour = 0xFF000060;
        }
        x = (s32) (sinf(angle * 0.017453292f) * dist * sq) + start_left;
#if defined(VERSION_EU)
        y = (s32) (cosf(angle * 0.017453292f) * dist * 1.2f) + start_top;
#else
        y = (s32) (cosf(angle * 0.017453292f) * dist) + start_top;
#endif
        DL = microcode_constructor_related_to_menus(DL, x - 2 * radar_scale, y - 2 * radar_scale,
                                                    x + 2 * radar_scale, y + 2 * radar_scale, 0x40);
        DL = microcode_constructor_related_to_menus(DL, x - radar_scale, y - radar_scale,
                                                    x + radar_scale, y + radar_scale, colour);
        DL = gevrRadarCaret(DL, x, y, radar_scale, colour, gevrRadarFloorStep(feet[i], gevrRadarFeet(g_CurrentPlayer)));
    }
    return DL;
}
#endif

Gfx *display_red_blue_on_radar(Gfx *DL)
{
    s32 padding[4];
    s32 player_count;
    s32 cur_playernum;
    enum MPSCENARIOS current_scenario;
    
    s32 start_left;
    s32 start_top;
    s32 dl_color_1;
    s32 i;
    PropRecord *other_player_prop;
    PropRecord *player_prop;

    f32 temp_f20;
    f32 temp_f22;
    s32 temp_f24;
    f32 temp_f28;
    f32 temp_f2;
    s32 dl_color_2;
    s32 loop_start_left;
    s32 loop_start_top;
    f32 temp_f16;
    s32 radar_scale = 1;

#if defined(VERSION_EU)
    #define RADAR_TOP_OFFSET 0x1d
    #define RADAR_RECT1_OFFSET 0x13
    #define RADAR_RECT1_D 0x355
    #define RADAR_VERT_SCALE 1.2f
#else
    #define RADAR_TOP_OFFSET 0x1a
    #define RADAR_RECT1_OFFSET 0x10
    #define RADAR_RECT1_D 0x400
    #define RADAR_VERT_SCALE 1.0f
#endif
    
    current_scenario = get_scenario();
    cur_playernum = get_cur_playernum();
    player_count = getPlayerCount();
    
#ifdef GEVR
    /* Horde's guards are its opponents: the radar shows them alone too (gevrRadarEnemies) */
    if (player_count == 1 && !netHordeActive())
#else
    if (player_count == 1)
#endif
    {
        return DL;
    }
    
    if ((g_CurrentPlayer->mpmenuon != FALSE) || (g_CurrentPlayer->bonddead != FALSE))
    {
        return DL;
    }
#ifdef GEVR
    /* co-op's pause is the solo watch (pause_state), not the multiplayer menu
     * above: the radar would draw over it, cut off by the watch's frame */
    if (g_CurrentPlayer->pause_state != 0)
    {
        return DL;
    }
    extern s32 g_gevrStereo;
    if (!gevrWatchShowsStandard(g_gevrStereo, FALSE, VrWatchFaceStatus)) return DL;
#endif
    
    if (cheatIsActive(CHEAT_NO_RADAR_MP) != 0)
    {
        return DL;
    }

#ifdef GEVR
    const f32 sq = gevrRadarSqueeze();   /* #393: across, for one down */
    start_left = (viGetViewLeft() + viGetViewWidth()) - (s32) (0x29 * sq + 0.5f);
#else
    start_left = (viGetViewLeft() + viGetViewWidth()) - 0x29;
#endif
    start_top = viGetViewTop() + RADAR_TOP_OFFSET;
#ifdef GEVR
    {
        extern s32 g_gevrStereo;
        if (g_gevrStereo)
        {
            /* Keep the radar within the comfortable centre of the HUD quad. */
            start_left -= 32;
            start_top += 20;
            radar_scale = 2;
        }
    }
#endif
#ifdef GEVR
    {
        extern s32 g_gevrStereo;
        extern int gevrLocalViewCount(void);
        extern int gevrLocalViewIndex(int slot);
        s32 vcount = gevrLocalViewCount();
        s32 vidx = gevrLocalViewIndex(cur_playernum);
        if (!g_gevrStereo && (vcount >= 3) && (vidx >= 0) && !(vidx & 1))
        {
            start_left += (s32) (0xF * sq + 0.5f);
        }
    }
#else
    if ((player_count >= 3) && !(cur_playernum & 1))
    {
        start_left += 0xF;
    }
#endif
    
    texSelect(&DL, mpradarimages, 2, 0, 2);

    DL = microcode_constructor(DL);
#ifdef GEVR
    /*
     * Issue #377: the disc is a CI8 picture (IMAGE_RUSTYDRUM_END, RGBA16
     * palette) and microcode_constructor() just turned the TLUT off, so its
     * alpha was each texel's palette index - 0x0e..0xc4, a faint mottled
     * smear. Look it up as texSelect() set it: the palette's 1-bit alpha
     * cuts out a solid disc at the prim colour's 0xA0 (Dab's Mod gehud.c).
     */
    gDPSetTextureLUT(DL++, G_TT_RGBA16);
#endif

    gDPSetCombineLERP(DL++, 0, 0, 0, PRIMITIVE, PRIMITIVE, 0, TEXEL0, 0, 0, 0, 0, PRIMITIVE, PRIMITIVE, 0, TEXEL0, 0);
    gDPSetPrimColor(DL++, 0, 0, 0x00, 0x00, 0x00, 0xA0);

#ifdef GEVR
    /*
     * Dab's Mod (gehud.c): less the picture's first row, which is not the disc's (a
     * few stray opaque texels, a row of grey dashes over the radar at a window's size
     * that a 240 line screen never resolved), and 31 texels across and 30 down from
     * centre to centre: stretched over more pixels than the N64's one texel a pixel,
     * the game's span wraps its last rows round to the first.
     */
    {
        /* in quarter pixels: 16 across at the squeeze is a fraction of a canvas pixel */
        const s32 half4 = (s32) (0x10 * radar_scale * sq * 4.0f + 0.5f);
        /*
         * The 31 texels across start at s 1.0, not Dab's 0.5: texSelect()'s tile
         * starts half a texel in (its ulst 2), and the renderer, like the RDP,
         * samples from the tile's origin. From 0.5 the disc ran over texels 0..31
         * of its 32: the whole left column and none of the right, its right edge
         * a flat cut down column 30 (the headset's stretched radar showed it).
         * From 1.0 it runs 0.5..31.5, half a column off each side.
         */
        const s32 uls = 0x20;
        const s32 dsdx = (s32) ((31 * 0x400 * 4) / (f32) (2 * half4));

        gSPTextureRectangle(
            DL++,
            (start_left << 2) - half4,
            (start_top - (RADAR_RECT1_OFFSET - 1) * radar_scale) << 2,
            (start_left << 2) + half4,
            (start_top + RADAR_RECT1_OFFSET * radar_scale) << 2,
            G_TX_RENDERTILE,
            uls,
            0x30,
            dsdx,
            (30 * 0x400) / ((2 * RADAR_RECT1_OFFSET - 1) * radar_scale));
        {
            static s32 logged;
            if (!logged)
            {
                /* the tile texels the disc spans: s from the tile's origin (texSelect's ulst 2) */
                const f32 lo = uls / 32.0f - 2 / 4.0f;
                const f32 hi = lo + dsdx / 1024.0f * (2 * half4) / 4.0f;
                logged = 1;
                sysLogPrintf(LOG_NOTE, "radar disc: texels %.2f..%.2f across of 32", (double) lo, (double) hi);
            }
        }
    }
#else
    gSPTextureRectangle(
        DL++,
        (start_left - 0x10 * radar_scale) << 2,
        (start_top - RADAR_RECT1_OFFSET * radar_scale) << 2,
        (start_left + 0x10 * radar_scale) << 2,
        (start_top + RADAR_RECT1_OFFSET * radar_scale) << 2,
        G_TX_RENDERTILE,
        0x10,
        0x10,
        0x400 / radar_scale,
        RADAR_RECT1_D / radar_scale);
#endif
    
    DL = microcode_constructor_related_to_menus(DL, start_left - 2 * radar_scale, start_top - 2 * radar_scale,
                                                  start_left + 2 * radar_scale, start_top + 2 * radar_scale, 0x40);
    
    if ((current_scenario == SCENARIO_2v2)
        || (current_scenario == SCENARIO_3v1)
        || (current_scenario == SCENARIO_2v1)
        || (current_scenario == SCENARIO_TLD)
        || (current_scenario == SCENARIO_MWTGG))
    {
        if (g_playerPlayerData[cur_playernum].have_token_or_goldengun == 0)
        {
            dl_color_1 = 0xFF7777FF;
        }
        else
        {
            dl_color_1 = 0x8888FFFF;
        }
        
        DL = microcode_constructor_related_to_menus(DL, start_left - radar_scale, start_top - radar_scale,
                                                      start_left + radar_scale, start_top + radar_scale, dl_color_1);
    }
    else
    {
        DL = microcode_constructor_related_to_menus(DL, start_left - radar_scale, start_top - radar_scale,
                                                      start_left + radar_scale, start_top + radar_scale, -0x60);
    }

    for (i = 0; i < player_count; i++)
    {
#ifdef GEVR
        {
            extern bool netIsActive(void);
            extern bool netSlotOccupied(int slot);
            extern bool netIsRemotePlayerActive(int slot);
            extern int gevrNetOwnsSlot(int slot);
            /* a copy driven by its owner, or a player this headset runs (the host's bots) */
            if (netIsActive() && (i == netSpectatorTarget() || !netSlotOccupied(i) ||
                (i != cur_playernum && !netIsRemotePlayerActive(i) && !gevrNetOwnsSlot(i)))) continue;
            {
                extern int gevrSlotInWorld(int slot);
                if (!gevrSlotInWorld(i)) continue;   /* a couch match's empty seat: no blip */
            }
        }
#endif
        if (i != cur_playernum)
        {
            if (g_playerPointers[i] && g_playerPointers[i]->prop &&
                g_playerPointers[i]->bonddead == FALSE)
            {
                f32 tt1;
                other_player_prop = g_playerPointers[i]->prop;
                player_prop = g_CurrentPlayer->prop;

                temp_f20 = other_player_prop->pos.f[0] - player_prop->pos.f[0];
                temp_f22 = other_player_prop->pos.f[2] - player_prop->pos.f[2];
                
                temp_f28 = ((atan2f(temp_f20, temp_f22) * 180.0f) / M_PI_F) + g_CurrentPlayer->vv_theta + 180.0f;
                
                temp_f24 = 16 * radar_scale;
#ifdef GEVR
                temp_f16 = NET_RADAR_BRIGHT_RANGE;
#else
                temp_f16 = 4000;
#endif

                tt1 = (temp_f24 / temp_f16);
                temp_f2 = sqrtf((temp_f20 * temp_f20) + (temp_f22 * temp_f22)) * tt1;
            
                if ((current_scenario == SCENARIO_2v2)
                    || (current_scenario == SCENARIO_3v1)
                    || (current_scenario == SCENARIO_2v1)
                    || (current_scenario == SCENARIO_TLD)
                    || (current_scenario == SCENARIO_MWTGG))
                {
                    if (temp_f2 < temp_f24)
                    {
                        if (g_playerPlayerData[i].have_token_or_goldengun == 0)
                        {
                            dl_color_2 = 0xFF0000A0;
                        }
                        else
                        {
                            dl_color_2 = 0x2828FFFF;
                        }
                    }
                    else
                    {
                        temp_f2 = temp_f24;
                        if (g_playerPlayerData[i].have_token_or_goldengun == 0)
                        {
                            dl_color_2 = 0xFF000060;
                        }
                        else
                        {
                            dl_color_2 = 0x2828FFB0;
                        }
                    }
                }
                else
                {
                    dl_color_2 = 0xFFFF0060;
                    if (temp_f2 < temp_f24)
                    {
                        dl_color_2 = 0xFFFF00A0;
                    }
                    else
                    {
                        temp_f2 = temp_f24;
                    }
                }

                // 0.017453292f = DegToRad(1)
#ifdef GEVR
                loop_start_left = (s32) (sinf(temp_f28 * 0.017453292f) * temp_f2 * sq) + start_left;
#else
                loop_start_left = (s32) (sinf(temp_f28 * 0.017453292f) * temp_f2) + start_left;
#endif
                loop_start_top = (s32) (cosf(temp_f28 * 0.017453292f) * temp_f2 * RADAR_VERT_SCALE) + start_top;
                
                DL = microcode_constructor_related_to_menus(DL, loop_start_left - 2 * radar_scale,
                    loop_start_top - 2 * radar_scale, loop_start_left + 2 * radar_scale,
                    loop_start_top + 2 * radar_scale, 0x40);
                DL = microcode_constructor_related_to_menus(DL, loop_start_left - radar_scale,
                    loop_start_top - radar_scale, loop_start_left + radar_scale,
                    loop_start_top + radar_scale, dl_color_2);
#ifdef GEVR
                {
                    const s32 step = gevrRadarFloorStep(gevrRadarFeet(g_playerPointers[i]), gevrRadarFeet(g_CurrentPlayer));
                    gevrRadarNote(i, step);
                    DL = gevrRadarCaret(DL, loop_start_left, loop_start_top, radar_scale, dl_color_2, step);
                }
#endif
            }
        }
    }

#ifdef GEVR
    DL = gevrRadarEnemies(DL, start_left, start_top, radar_scale, sq);
    if (netIsActive()) {
        extern Gfx *gevrRenderRadarGauges(Gfx *, s32, s32, s32);
        DL = gevrRenderRadarGauges(DL, start_left, start_top, 16 * radar_scale);
    }
#endif
    return combiner_bayer_lod_perspective(DL);

    #undef RADAR_TOP_OFFSET
    #undef RADAR_RECT1_OFFSET
    #undef RADAR_RECT1_D
    #undef RADAR_VERT_SCALE
}

#ifdef GEVR
/* A read-only view for the pause header. The gameplay radar above is unchanged.
 * Read the local slot each frame: g_CurrentPlayer rotates through remote slots.
 * Keep the gameplay radar's range, heading, colors and remote-player filters,
 * but allow this view while mpmenuon is set because the match keeps running. */
void gevrPauseLocalRadar(GevrPauseRadarView *radar)
{
    extern int netGetLocalSlot(void);
    radar->visible=radar->count=0;
    if(!netIsActive())return;
    gevrPlayerRadar(netGetLocalSlot(),1,radar);
}

/* The same view for any player: online, the session's filters (occupied and
 * active slots, the followed player hidden); offline (GoldenEye's own split
 * screen) every other player in the match. The Apple Watch's radar in an
 * offline split screen is player 1's (gevr_companion_game.c; owner
 * 2026-12-07: the watch had none there, the game's views each have theirs). */
void gevrPlayerRadar(int slot,int online,GevrPauseRadarView *radar)
{
    extern bool netSlotOccupied(int slot);
    extern bool netIsRemotePlayerActive(int slot);
    extern int gevrNetOwnsSlot(int slot);
    extern int gevrSlotInRound(int slot);
    radar->visible=radar->count=0;
    if(slot<0 || slot>=MAX_PLAYER_COUNT ||
        !g_playerPointers[slot] || !g_playerPointers[slot]->prop ||
        g_playerPointers[slot]->bonddead || cheatIsActive(CHEAT_NO_RADAR_MP))return;
    struct player *local=g_playerPointers[slot];
    enum MPSCENARIOS scenario=get_scenario();
    int teams=scenario==SCENARIO_2v2 || scenario==SCENARIO_3v1 ||
        scenario==SCENARIO_2v1 || scenario==SCENARIO_TLD || scenario==SCENARIO_MWTGG;
    radar->visible=1;
    GevrPauseRadarBlip *center=&radar->blips[radar->count++];
    const f32 mine=gevrRadarFeet(local);
    center->x=center->y=0;center->floor=0;
    center->r=center->g=center->b=255;center->a=160;
    if(teams) {
        int token=g_playerPlayerData[slot].have_token_or_goldengun;
        center->r=token?136:255;center->g=token?136:119;center->b=token?255:119;center->a=255;
    }
    for(int i=0;i<getPlayerCount() && i<MAX_PLAYER_COUNT;i++) {
        struct player *other=g_playerPointers[i];
        if(i==slot || !other || !other->prop || other->bonddead)continue;
        if(online && (i==netSpectatorTarget() || !netSlotOccupied(i) ||
            (!netIsRemotePlayerActive(i) && !gevrNetOwnsSlot(i))))continue;
        if(!online && !gevrSlotInRound(i))continue;   /* a couch match loads four: its empty seats */
        f32 dx=other->prop->pos.f[0]-local->prop->pos.f[0];
        f32 dz=other->prop->pos.f[2]-local->prop->pos.f[2];
        f32 angle=(((atan2f(dx,dz)*180.f)/M_PI_F)+local->vv_theta+180.f)*0.017453292f;
        f32 distance=sqrtf(dx*dx+dz*dz)/NET_RADAR_BRIGHT_RANGE;
        int far=distance>=1.f;if(far)distance=1.f;
        GevrPauseRadarBlip *blip=&radar->blips[radar->count++];
        blip->x=sinf(angle)*distance;blip->y=cosf(angle)*distance;
        blip->r=255;blip->g=255;blip->b=0;blip->a=far?96:160;
        blip->floor=(signed char)gevrRadarFloorStep(gevrRadarFeet(other),mine);
        if(teams) {
            int token=g_playerPlayerData[i].have_token_or_goldengun;
            blip->r=token?40:255;blip->g=token?40:0;blip->b=token?255:0;
            blip->a=token?(far?176:255):(far?96:160);
        }
    }
    {
        /* Horde's guards, red as on the gameplay radar (gevrRadarEnemies) */
        f32 xz[GEVR_RADAR_ENEMIES][2], feet[GEVR_RADAR_ENEMIES];
        int room=(int)(sizeof(radar->blips)/sizeof(radar->blips[0]))-radar->count;
        int n=gevrHordeRadarGuards(xz, feet, room<GEVR_RADAR_ENEMIES?room:GEVR_RADAR_ENEMIES);
        for(int k=0;k<n;k++) {
            f32 dx=xz[k][0]-local->prop->pos.f[0];
            f32 dz=xz[k][1]-local->prop->pos.f[2];
            f32 angle=(((atan2f(dx,dz)*180.f)/M_PI_F)+local->vv_theta+180.f)*0.017453292f;
            f32 distance=sqrtf(dx*dx+dz*dz)/NET_RADAR_BRIGHT_RANGE;
            int far=distance>=1.f;if(far)distance=1.f;
            GevrPauseRadarBlip *blip=&radar->blips[radar->count++];
            blip->x=sinf(angle)*distance;blip->y=cosf(angle)*distance;
            blip->r=255;blip->g=0;blip->b=0;blip->a=far?96:160;
            blip->floor=(signed char)gevrRadarFloorStep(feet[k],mine);
        }
    }
}
#endif
