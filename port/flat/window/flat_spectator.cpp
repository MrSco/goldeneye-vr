/*
 * A flat screen's spectator overlay (docs/spectator.md): the scoreboard, the
 * players' names on the Diorama, the card of the player followed, and the
 * prompts in the buttons of the device in hand (gevr_spectator.c builds what is
 * shown; this draws it). ImGui's draw lists in a context of its own, over the
 * game's frame in the window, as the touch controls (flat_touch.cpp).
 *
 * It lays the scoreboard out each frame and tells gevr_spectator.c where its rows
 * fell: a row clicked picks that player, as a body on the table does.
 */

#ifdef GEVR_FLAT

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#if defined(ANDROID) || defined(GEVR_GLES)
#include <GLES3/gl3.h>
#else
#include "../../fast3d/glad/glad.h"
#endif
#include "../../vr/imgui/imgui.h"
#include "../../vr/imgui/imgui_impl_opengl3.h"
#include <PR/ultratypes.h>
#include "system.h"
#include "gevr_spectator.h"

extern "C" void flatPictureRect(float *x, float *y, float *w, float *h);   // flat_render.cpp

namespace {

ImGuiContext *s_imgui;

/* the game's own gold, the menus' (vr_menus.cpp gold) */
const ImU32 kGold = IM_COL32(244, 204, 74, 255);
const ImU32 kWhite = IM_COL32(240, 240, 236, 255);
const ImU32 kDim = IM_COL32(170, 172, 176, 255);
const ImU32 kPanel = IM_COL32(9, 11, 15, 190);
const ImU32 kPanelEdge = IM_COL32(244, 204, 74, 70);
const ImU32 kRed = IM_COL32(222, 70, 62, 255);
const ImU32 kBlue = IM_COL32(70, 132, 232, 255);
const ImU32 kHealth = IM_COL32(96, 208, 102, 255);
const ImU32 kArmour = IM_COL32(92, 158, 255, 255);

ImU32 alpha(ImU32 c, float a)
{
    const unsigned int ca = (c >> IM_COL32_A_SHIFT) & 0xff;
    return (c & ~IM_COL32_A_MASK) | ((ImU32)(ca * (a < 0 ? 0 : a > 1 ? 1 : a)) << IM_COL32_A_SHIFT);
}

struct Pic { float x, y, w, h; };   // the game's picture in the window, pixels

ImVec2 toWin(const Pic &p, float u, float v) { return ImVec2(p.x + u * p.w, p.y + v * p.h); }

void text(ImDrawList *dl, float size, ImVec2 at, ImU32 col, const char *s)
{
    dl->AddText(ImGui::GetFont(), size, at, col, s);
}
float textW(float size, const char *s)
{
    return ImGui::GetFont()->CalcTextSizeA(size, 1e9f, 0.0f, s).x;
}
void textShadow(ImDrawList *dl, float size, ImVec2 at, ImU32 col, const char *s)
{
    const float o = size * 0.07f;
    text(dl, size, ImVec2(at.x + o, at.y + o), IM_COL32(0, 0, 0, (col >> IM_COL32_A_SHIFT) & 0xff), s);
    text(dl, size, at, col, s);
}

const char *platformName(int p) { return gevrSpecPlatformName(p); }   /* the headset's card names them too */

ImU32 teamColour(int team) { return team == 0 ? kRed : team == 1 ? kBlue : kGold; }

/* A player's health over their armour, a bar each across w (owner, 2026-12-09: "why
 * can't we see the health of players in spectator diorama views? seems like an
 * important stat about their status (armor too)"): health green, red at a quarter or
 * less; armour blue, the thinner. Nothing when not known (health < 0). */
void drawVitals(ImDrawList *dl, float x, float y, float w, float hpH, float arH, float gap, float health, float armour)
{
    if (health < 0.0f) return;
    const ImU32 track = IM_COL32(255, 255, 255, 34);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + hpH), track);
    if (health > 0.0f) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w * health, y + hpH), health <= 0.25f ? kRed : kHealth);
    const float ay = y + hpH + gap;
    dl->AddRectFilled(ImVec2(x, ay), ImVec2(x + w, ay + arH), track);
    if (armour > 0.0f) dl->AddRectFilled(ImVec2(x, ay), ImVec2(x + w * armour, ay + arH), kArmour);
}

/* The scoreboard, top right: rank, name, kills, losses, points; the player
 * followed in gold, the one under the pointer lit. Its rows go back to the picking. */
void drawScoreboard(ImDrawList *dl, const GevrSpecHud &h, const Pic &pic, float s, bool compact)
{
    const float w = (compact ? 270.0f : 300.0f) * s;
    const float rowH = (compact ? 24.0f : 30.0f) * s;
    const float headH = (compact ? 46.0f : 54.0f) * s;
    const float pad = 10.0f * s;
    /* in a player's eyes, top left: the top right is their radar's */
    const float x0 = compact ? pic.x + 16.0f * s : pic.x + pic.w - 16.0f * s - w, x1 = x0 + w;
    const float y0 = pic.y + 16.0f * s;
    const float y1 = y0 + headH + rowH * (h.rows > 0 ? h.rows : 1) + pad;
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), kPanel, 9.0f * s);
    dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), kPanelEdge, 9.0f * s, 0, 1.5f * s);
    const float fs = (compact ? 15.0f : 18.0f) * s;
    char head[64];
    snprintf(head, sizeof(head), "%s", h.stage[0] ? h.stage : "LIVE");
    text(dl, fs, ImVec2(x0 + pad, y0 + 8.0f * s), kGold, head);
    if (h.clock[0]) text(dl, fs, ImVec2(x1 - pad - textW(fs, h.clock), y0 + 8.0f * s), kWhite, h.clock);
    const float colPts = x1 - pad, colD = colPts - 58.0f * s, colK = colD - 40.0f * s;
    const float small = fs * 0.72f;
    text(dl, small, ImVec2(colK - textW(small, "K"), y0 + headH - small - 1.0f * s), kDim, "K");
    text(dl, small, ImVec2(colD - textW(small, "D"), y0 + headH - small - 1.0f * s), kDim, "D");
    text(dl, small, ImVec2(colPts - textW(small, "PTS"), y0 + headH - small - 1.0f * s), kDim, "PTS");
    int slots[GEVR_SPEC_ROWS];
    float rects[GEVR_SPEC_ROWS][4];
    for (int i = 0; i < h.rows; i++) {
        const GevrSpecRow &r = h.row[i];
        const float ry = y0 + headH + rowH * i;
        if (r.followed) dl->AddRectFilled(ImVec2(x0 + 4 * s, ry), ImVec2(x1 - 4 * s, ry + rowH - 2 * s), IM_COL32(244, 204, 74, 52), 5.0f * s);
        else if (r.hovered) dl->AddRectFilled(ImVec2(x0 + 4 * s, ry), ImVec2(x1 - 4 * s, ry + rowH - 2 * s), IM_COL32(255, 255, 255, 30), 5.0f * s);
        dl->AddRectFilled(ImVec2(x0 + 8 * s, ry + 5 * s), ImVec2(x0 + 12 * s, ry + rowH - 7 * s), teamColour(r.team), 2.0f * s);
        const ImU32 nameCol = !r.alive ? kDim : r.followed ? kGold : kWhite;
        char rank[8];
        snprintf(rank, sizeof(rank), "%d", i + 1);
        const float ty = ry + (rowH - fs) * 0.5f - 1.0f * s;
        text(dl, fs * 0.8f, ImVec2(x0 + 18 * s, ty + fs * 0.12f), kDim, rank);
        char name[32];
        snprintf(name, sizeof(name), "%s", r.name);
        // clip the name to its column
        const float nameMax = colK - 30.0f * s - (x0 + 38 * s);
        while (name[0] && textW(fs, name) > nameMax) name[strlen(name) - 1] = '\0';
        text(dl, fs, ImVec2(x0 + 38 * s, ty), nameCol, name);
        if (r.alive) drawVitals(dl, x0 + 38 * s, ry + rowH - 6.5f * s, nameMax, 2.5f * s, 1.5f * s, 0.5f * s, r.health, r.armour);
        char n[16];
        snprintf(n, sizeof(n), "%d", r.kills);
        text(dl, fs * 0.9f, ImVec2(colK - textW(fs * 0.9f, n), ty + fs * 0.05f), kDim, n);
        snprintf(n, sizeof(n), "%d", r.losses);
        text(dl, fs * 0.9f, ImVec2(colD - textW(fs * 0.9f, n), ty + fs * 0.05f), kDim, n);
        snprintf(n, sizeof(n), "%d", r.points);
        text(dl, fs * 1.1f, ImVec2(colPts - textW(fs * 1.1f, n), ty - fs * 0.06f), r.followed ? kGold : kWhite, n);
        slots[i] = r.slot;
        rects[i][0] = (x0 - pic.x) / pic.w;
        rects[i][1] = (ry - pic.y) / pic.h;
        rects[i][2] = (x1 - pic.x) / pic.w;
        rects[i][3] = (ry + rowH - pic.y) / pic.h;
    }
    if (h.rows == 0) text(dl, fs * 0.9f, ImVec2(x0 + pad, y0 + headH + 4 * s), kDim, "Waiting for players");
    gevrSpecSetRowRects(h.rows, slots, rects);
}

/* The players' names over their heads on the table; two close together stack */
void drawLabels(ImDrawList *dl, const GevrSpecHud &h, const Pic &pic, float s)
{
    ImVec2 placedA[GEVR_SPEC_ROWS], placedB[GEVR_SPEC_ROWS];
    int placed = 0;
    int slots[GEVR_SPEC_ROWS];   /* each label's player, for the pointer (gevrSpecSetLabelRects) */
    float rects[GEVR_SPEC_ROWS][4];
    for (int i = 0; i < h.rows; i++) {
        const GevrSpecRow &r = h.row[i];
        if (!r.shown) continue;
        const bool big = r.followed || r.hovered;
        const float fs = (big ? 19.0f : 15.0f) * s;
        const ImVec2 at = toWin(pic, r.u, r.v);
        /* the one under the pointer or followed: their kills, deaths and points under the
         * name (owner, 2026-12-02: "show some stats like kills when you hover/select") */
        char stats[48] = "";
        if (big) snprintf(stats, sizeof(stats), "%d K  %d D  %d PTS", r.kills, r.losses, r.points);
        const float sfs = 13.0f * s;
        const float sh = stats[0] ? sfs + 2.0f * s : 0.0f;
        const float vb = r.health >= 0.0f ? 7.0f * s : 0.0f;   /* their health and armour bars */
        /* on a floor over the one cut at (their body is cut away with the roofs): "^" */
        char nameShown[32];
        snprintf(nameShown, sizeof(nameShown), "%s%s", r.above ? "^ " : "", r.name);
        const float nameW = textW(fs, nameShown), statW = stats[0] ? textW(sfs, stats) : 0.0f;
        const float tw = nameW > statW ? nameW : statW;
        const float px = 7.0f * s, py = 3.0f * s;
        ImVec2 a(at.x - tw * 0.5f - px, at.y - fs - sh - vb - py * 2.0f), b(at.x + tw * 0.5f + px, at.y);
        for (int tries = 0; tries < GEVR_SPEC_ROWS; tries++) {
            bool moved = false;
            for (int k = 0; k < placed; k++) {
                if (a.x < placedB[k].x && b.x > placedA[k].x && a.y < placedB[k].y && b.y > placedA[k].y) {
                    const float up = b.y - placedA[k].y + 2.0f * s;
                    a.y -= up;
                    b.y -= up;
                    moved = true;
                }
            }
            if (!moved) break;
        }
        if (placed < GEVR_SPEC_ROWS) {
            placedA[placed] = a; placedB[placed] = b;
            slots[placed] = r.slot;
            rects[placed][0] = (a.x - pic.x) / pic.w;
            rects[placed][1] = (a.y - pic.y) / pic.h;
            rects[placed][2] = (b.x - pic.x) / pic.w;
            rects[placed][3] = (b.y - pic.y) / pic.h;
            placed++;
        }
        dl->AddRectFilled(a, b, r.followed ? IM_COL32(40, 32, 6, 215) : IM_COL32(8, 10, 14, 185), 6.0f * s);
        dl->AddRect(a, b, r.hovered ? kWhite : r.followed ? kGold : alpha(teamColour(r.team), 0.75f), 6.0f * s, 0,
                    (r.hovered ? 2.0f : 1.3f) * s);
        text(dl, fs, ImVec2(at.x - textW(fs, nameShown) * 0.5f, a.y + py), r.followed ? kGold : r.above ? kDim : kWhite, nameShown);
        if (stats[0]) text(dl, sfs, ImVec2(at.x - textW(sfs, stats) * 0.5f, a.y + py + fs + 2.0f * s), alpha(kWhite, 0.85f), stats);
        if (vb > 0.0f) drawVitals(dl, at.x - tw * 0.5f, b.y - py - 5.5f * s, tw, 3.0f * s, 2.0f * s, 0.5f * s, r.health, r.armour);
        // a stem down to the head
        dl->AddLine(ImVec2(at.x, b.y), ImVec2(at.x, at.y + 6.0f * s), r.followed ? kGold : alpha(kWhite, 0.6f), 1.5f * s);
    }
    gevrSpecSetLabelRects(placed, slots, rects);
}

/* The player followed: name, place, score, where they play from */
void drawCard(ImDrawList *dl, const GevrSpecHud &h, const Pic &pic, float s)
{
    int idx = -1;
    for (int i = 0; i < h.rows; i++) if (h.row[i].followed) idx = i;
    if (idx < 0) return;
    const GevrSpecRow &r = h.row[idx];
    const bool eyes = h.view == GEVR_SPEC_PLAYER;
    const float w = 330.0f * s, hh = (r.health >= 0.0f ? 128.0f : 104.0f) * s, pad = 12.0f * s;
    const float x0 = eyes ? pic.x + (pic.w - w) * 0.5f : pic.x + 16.0f * s;
    const float y0 = pic.y + 16.0f * s;
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + hh), kPanel, 9.0f * s);
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + 5.0f * s, y0 + hh), teamColour(r.team), 9.0f * s, ImDrawFlags_RoundCornersLeft);
    dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + w, y0 + hh), kPanelEdge, 9.0f * s, 0, 1.5f * s);
    text(dl, 14.0f * s, ImVec2(x0 + pad + 4 * s, y0 + 9 * s), kDim, eyes ? "WATCHING" : "FOLLOWING");
    char name[32];
    snprintf(name, sizeof(name), "%s", r.name);
    while (name[0] && textW(27.0f * s, name) > w - 2 * pad - 70 * s) name[strlen(name) - 1] = '\0';
    textShadow(dl, 27.0f * s, ImVec2(x0 + pad + 4 * s, y0 + 27 * s), kGold, name);
    char place[24];
    snprintf(place, sizeof(place), "#%d of %d", idx + 1, h.rows);
    text(dl, 16.0f * s, ImVec2(x0 + w - pad - textW(16.0f * s, place), y0 + 10 * s), kWhite, place);
    char line[96];
    snprintf(line, sizeof(line), "%d pts   %d kills   %d deaths%s", r.points, r.kills, r.losses, r.alive ? "" : "   (down)");
    text(dl, 16.0f * s, ImVec2(x0 + pad + 4 * s, y0 + 60 * s), kWhite, line);
    const char *plat = platformName(r.platform);
    if (r.ping >= 0) snprintf(line, sizeof(line), "%s%s%d ms", plat, plat[0] ? "  -  " : "", r.ping);
    else snprintf(line, sizeof(line), "%s", plat);
    text(dl, 14.0f * s, ImVec2(x0 + pad + 4 * s, y0 + 81 * s), kDim, line);
    if (r.health >= 0.0f) {
        snprintf(line, sizeof(line), "Health %d  Armor %d", (int)(r.health * 100.0f + 0.5f), (int)(r.armour * 100.0f + 0.5f));
        const float lw = textW(14.0f * s, line);
        text(dl, 14.0f * s, ImVec2(x0 + pad + 4 * s, y0 + 102 * s), kWhite, line);
        const float bx = x0 + pad + 4 * s + lw + 12.0f * s;
        drawVitals(dl, bx, y0 + 104 * s, x0 + w - pad - bx, 6.0f * s, 3.0f * s, 1.5f * s, r.health, r.armour);
    }
}

/* The prompts: keycaps in the device in hand's own buttons, along the bottom */
void drawPrompts(ImDrawList *dl, const GevrSpecHud &h, const Pic &pic, float s)
{
    if (h.prompts <= 0) return;
    const float fs = 16.0f * s, gap = 18.0f * s, kp = 7.0f * s, kh = fs + 8.0f * s;
    float total = 0.0f;
    float keyW[GEVR_SPEC_PROMPTS], labW[GEVR_SPEC_PROMPTS];
    for (int i = 0; i < h.prompts; i++) {
        keyW[i] = textW(fs, h.prompt[i].key) + kp * 2.0f;
        labW[i] = textW(fs, h.prompt[i].label);
        total += keyW[i] + 6.0f * s + labW[i] + (i ? gap : 0.0f);
    }
    float scale = 1.0f;
    if (total > pic.w - 32.0f * s) scale = (pic.w - 32.0f * s) / total;   // a narrow window: smaller
    const float y = pic.y + pic.h - kh * scale - 16.0f * s;
    float x = pic.x + (pic.w - total * scale) * 0.5f;
    dl->AddRectFilled(ImVec2(x - 12.0f * s, y - 8.0f * s), ImVec2(x + total * scale + 12.0f * s, y + kh * scale + 8.0f * s),
                      IM_COL32(9, 11, 15, 150), 10.0f * s);
    for (int i = 0; i < h.prompts; i++) {
        if (i) x += gap * scale;
        const ImVec2 a(x, y), b(x + keyW[i] * scale, y + kh * scale);
        dl->AddRectFilled(a, b, IM_COL32(236, 232, 220, 235), 5.0f * s);
        dl->AddRect(a, b, IM_COL32(0, 0, 0, 120), 5.0f * s, 0, 1.0f * s);
        text(dl, fs * scale, ImVec2(a.x + kp * scale, a.y + 4.0f * s * scale), IM_COL32(18, 18, 22, 255), h.prompt[i].key);
        x = b.x + 6.0f * s * scale;
        text(dl, fs * scale, ImVec2(x, y + 4.0f * s * scale), kWhite, h.prompt[i].label);
        x += labW[i] * scale;
    }
}

} // namespace

extern "C" void flatSpectatorDraw(int winW, int winH)
{
    GevrSpecHud h;
    gevrSpecHudGet(&h);
    if (!h.active || winW <= 0 || winH <= 0) {
        if (!h.active) { gevrSpecSetRowRects(0, nullptr, nullptr); gevrSpecSetLabelRects(0, nullptr, nullptr); }
        return;
    }
    ImGuiContext *prev = ImGui::GetCurrentContext();
    if (!s_imgui) {
        s_imgui = ImGui::CreateContext();
        ImGui::SetCurrentContext(s_imgui);
        ImGui::GetIO().IniFilename = nullptr;
#if defined(ANDROID) || defined(GEVR_GLES)
        ImGui_ImplOpenGL3_Init("#version 300 es");
#else
        ImGui_ImplOpenGL3_Init("#version 330");
#endif
        sysLogPrintf(LOG_NOTE, "spectator: overlay up, %dx%d", winW, winH);
    }
    ImGui::SetCurrentContext(s_imgui);
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)winW, (float)winH);
    io.DeltaTime = 1.0f / 60.0f;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
    ImDrawList *dl = ImGui::GetForegroundDrawList();

    Pic pic;
    {
        float fx, fy, fw, fh;
        flatPictureRect(&fx, &fy, &fw, &fh);
        pic.x = fx * winW; pic.y = fy * winH; pic.w = fw * winW; pic.h = fh * winH;
        if (pic.w < 8 || pic.h < 8) { pic.x = pic.y = 0; pic.w = (float)winW; pic.h = (float)winH; }
    }
    const float s = pic.h / 720.0f;
    if (!h.clean) {
        if (h.view == GEVR_SPEC_DIORAMA) drawLabels(dl, h, pic, s);
        else gevrSpecSetLabelRects(0, nullptr, nullptr);
        drawScoreboard(dl, h, pic, s, h.view == GEVR_SPEC_PLAYER);
        drawCard(dl, h, pic, s);
        if (h.view == GEVR_SPEC_DIORAMA && h.arena) {
            const char *t = "SPECTATING";
            textShadow(dl, 22.0f * s, ImVec2(pic.x + 18.0f * s, pic.y + 16.0f * s), kGold, t);
            text(dl, 15.0f * s, ImVec2(pic.x + 19.0f * s, pic.y + 42.0f * s), kDim, "The whole arena. Pick a player to follow.");
            /* floors over floors: which one the arena is cut at (gevrSpecFloorNext steps it) */
            if (h.floor[0]) text(dl, 15.0f * s, ImVec2(pic.x + 19.0f * s, pic.y + 62.0f * s), kGold, h.floor);
        }
        drawPrompts(dl, h, pic, s);
    } else {
        gevrSpecSetRowRects(0, nullptr, nullptr);
        gevrSpecSetLabelRects(0, nullptr, nullptr);
    }
    if (h.toast[0] && h.toastAlpha > 0.0f) {
        const float fs = 22.0f * s;
        const float tw = textW(fs, h.toast);
        const ImVec2 at(pic.x + (pic.w - tw) * 0.5f, pic.y + pic.h * 0.2f);
        dl->AddRectFilled(ImVec2(at.x - 16 * s, at.y - 10 * s), ImVec2(at.x + tw + 16 * s, at.y + fs + 10 * s),
                          alpha(kPanel, h.toastAlpha), 8.0f * s);
        text(dl, fs, at, alpha(kWhite, h.toastAlpha), h.toast);
    }

    ImGui::Render();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, winW, winH);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(prev);
}

#endif   // GEVR_FLAT
