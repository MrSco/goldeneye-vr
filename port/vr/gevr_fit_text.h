#ifndef GEVR_FIT_TEXT_H
#define GEVR_FIT_TEXT_H
/*
 * A name fitted to its room (the pause window's player list: owner, 2026-12-05,
 * a bot's name cut to "Trevelyan (B"): whole when it fits, else cut at the end with
 * "..." (no space before it), the mark after it ("*" for the host) kept whole.
 * measure gives a text's width in the room's units (ImGui::CalcTextSize there).
 */
#include <cstdio>
#include <cstring>

template <class Measure>
static void gevrFitText(char *out, size_t size, const char *text, const char *mark, float room, Measure measure)
{
    const char *t = text != nullptr ? text : "";
    const char *m = mark != nullptr ? mark : "";
    int n = (int)strlen(t);

    snprintf(out, size, "%s%s", t, m);
    if (measure(out) <= room) return;
    while (n > 0)
    {
        n--;
        while (n > 0 && t[n - 1] == ' ') n--;
        snprintf(out, size, "%.*s...%s", n, t, m);
        if (measure(out) <= room) return;
    }
}

#endif
