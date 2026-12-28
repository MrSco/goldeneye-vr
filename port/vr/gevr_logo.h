#ifndef GEVR_LOGO_H
#define GEVR_LOGO_H
#include <SDL.h>
#include <vector>

/* The GoldenEye VR logo, RGBA, top row first (tools/make_icons.py), or NULL: read once, by the
 * loading screen before the game plays, and kept, so the panel's first opening in play asks
 * nothing of the disk (the launcher's header, vr_menus.cpp; the panel's, vr_pause_menu.cpp). */
const int kGevrLogoW = 384, kGevrLogoH = 128;

inline const unsigned char *gevrLogoPixels()
{
    static std::vector<unsigned char> px;
    static bool asked;
    if (!asked) {
        asked = true;
        SDL_RWops *rw = SDL_RWFromFile("gevr_logo.rgba", "rb");
        if (!rw) return nullptr;
        px.resize((size_t)kGevrLogoW * kGevrLogoH * 4);
        if (SDL_RWread(rw, px.data(), 1, px.size()) != px.size()) px.clear();
        SDL_RWclose(rw);
    }
    return px.empty() ? nullptr : px.data();
}
#endif
