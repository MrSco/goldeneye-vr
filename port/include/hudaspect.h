#ifndef _HUDASPECT_H_
#define _HUDASPECT_H_

/*
 * Screen shape 16:9 (VrScreenShape): the HUD and the front end on a wide 2D
 * screen. Ported from gepc-ref's port/include/hudaspect.h (D335).
 *
 * The world is projected at the screen's aspect (bondview2.c, D334), but HUD
 * and front-end draws are laid out in the game's 4:3 canvas, which fast3d
 * stretches across the screen. Wrapped in an aspect mode, a draw keeps the
 * canvas's proportions, anchored to the left edge, the right edge or the
 * centre (fast3d gfx_adjust_x_for_aspect_ratio, the PD port's
 * G_ASPECT_*_EXT extra-geometry modes in gepc-ref's encoding,
 * port/fast3d/gfx_pc.h).
 *
 * PORT_HUD_ASPECT emits only when this frame goes to a 2D screen wider than
 * 4:3 (portNativeAspect, fast3d gfx_pc.cpp); a 4:3 screen and stereo frames
 * get exactly the display list they had before.
 */

#define GE_HUD_ASPECT_NONE     0x00u
#define GE_HUD_ASPECT_LEFT     0x10u   /* G_ASPECT_LEFT_EXT   (port/fast3d/gfx_pc.h) */
#define GE_HUD_ASPECT_RIGHT    0x20u   /* G_ASPECT_RIGHT_EXT  */
#define GE_HUD_ASPECT_CENTER   0x30u   /* G_ASPECT_CENTER_EXT */
#define GE_HUD_ASPECT_MASK     0x70u   /* G_ASPECT_MODE_EXT   */
#define GE_EXTRAGEOMETRYMODE_EXT 0x71  /* G_EXTRAGEOMETRYMODE_EXT */

/* fast3d does extra_mode = (extra_mode & ~clear) | set with clear =
 * ~(w0 & 0xFFFFFF): ~MASK in the low 24 bits clears the aspect bits. */
#define gSPHudAspectEXT(pkt, mode)                                                       \
    do {                                                                                 \
        Gfx *_g = (Gfx *)(pkt);                                                          \
        _g->words.w0 = ((u32)GE_EXTRAGEOMETRYMODE_EXT << 24) | ((~GE_HUD_ASPECT_MASK) & 0xFFFFFFu); \
        _g->words.w1 = (mode);                                                           \
    } while (0)

/*
 * A whole page of the menus drawn into a part of the screen: the split screen's lobby, each
 * player's folder in its own (front.c constructor_menu_mplobby; front.c frontFolderPageBegin has the part, gevr_mpoptions.c gevrLobbyPageBox works it out). x, y,
 * w, h are GE_PAGE_BOX_UNITS to the screen's width and height; w 0 ends it. Everything the page
 * draws (its 3D folder, its text, its scissors) goes there, and the aspect modes above are off:
 * the box itself has the page's shape.
 */
#define GE_PAGE_BOX_UNITS 3600
#define GE_PAGE_BOX_EXT 0x66   /* G_PAGE_BOX_EXT (port/fast3d/gfx_pc.h) */
#define gSPPageBoxEXT(pkt, x, y, w, h)                                                   \
    do {                                                                                 \
        Gfx *_g = (Gfx *)(pkt);                                                          \
        _g->words.w0 = ((u32)GE_PAGE_BOX_EXT << 24) | (((u32)(x) & 0xFFFu) << 12) | ((u32)(y) & 0xFFFu); \
        _g->words.w1 = (((u32)(w) & 0xFFFFu) << 16) | ((u32)(h) & 0xFFFFu);              \
    } while (0)

extern float portNativeAspect(void);   /* port/fast3d/gfx_pc.cpp */
extern int gevrLocalViewCount(void);    /* port/src/net/net_core.c */

/* 1.3334 so a 4:3 screen emits nothing. A local split screen (2-4 local views,
 * offline or online) gets nothing either: the modes anchor to the whole screen's
 * edges, and each player's HUD belongs in its own view, where the game lays it out. */
#define PORT_HUD_ASPECT(gdl, mode) \
    do { if (portNativeAspect() > 1.3334f && gevrLocalViewCount() < 2) { gSPHudAspectEXT((gdl)++, (mode)); } } while (0)

#endif
