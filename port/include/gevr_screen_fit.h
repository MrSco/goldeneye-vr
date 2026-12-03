#ifndef GEVR_SCREEN_FIT_H
#define GEVR_SCREEN_FIT_H

/*
 * Fit window (Screen shape's third choice, a flat game's window only;
 * vr_settings.cpp VrScreenFit): the shape the picture takes in a window of
 * this aspect. A window wider than 16:9 is filled up to GEVR_SCREEN_FIT_MAX;
 * any other draws as 16:9 does (fast3d gfx_pc.cpp gevr_screen_shape_aspect).
 *
 * The cap is 64:27, a 21:9 monitor's 2560x1080 and 3440x1440 (2.39), wider
 * than any phone held sideways (20:9, 2.22). Past it the window gets bars at
 * the sides. The fork's patch saw the game cull in view past 2.4.
 */
#define GEVR_SCREEN_FIT_MAX (64.0f / 27.0f)

static inline float gevrScreenFitAspect(float windowAspect)
{
    const float wide = 16.0f / 9.0f;
    if (!(windowAspect > wide)) return wide;   /* NaN too */
    return windowAspect < GEVR_SCREEN_FIT_MAX ? windowAspect : GEVR_SCREEN_FIT_MAX;
}

#endif
