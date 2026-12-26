// Every decimal and whole-number slider of the panel, moved with a pad's d-pad as a player does:
// A picks it, then one tap = one step of the number it shows, each way, and back to where it was.
// (Owner, 2026-12-26, a controller on the Apple TV: "it takes like three taps to go from 1 to 0.9".)
#include "imgui.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

struct Slider { const char *where; bool decimal; float lo, hi; const char *format; };
static const Slider kSliders[] = {
/* SLIDERS */
};

static float f;
static int n;

static void frame(const Slider &s, ImGuiKey down)
{
    static const ImGuiKey keys[] = { ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadFaceDown };
    ImGuiIO &io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    for (ImGuiKey k : keys) io.AddKeyEvent(k, k == down);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(600, 200));
    ImGui::Begin(s.where);
    ImGui::SetNextItemWidth(250);
    if (s.decimal) ImGui::SliderFloat("##s", &f, s.lo, s.hi, s.format);
    else ImGui::SliderInt("##s", &n, (int)s.lo, (int)s.hi, s.format);
    ImGui::SetItemDefaultFocus();
    ImGui::SetNavCursorVisible(true);   // as flat_launcher.cpp does for a pad
    ImGui::End();
    ImGui::Render();
}

static void tap(const Slider &s, ImGuiKey key)
{
    for (int i = 0; i < 4; i++) frame(s, key);   // about 65 ms, a real press
    for (int i = 0; i < 4; i++) frame(s, ImGuiKey_None);
}

static std::string shown(const Slider &s)
{
    char b[64];
    if (s.decimal) std::snprintf(b, sizeof(b), s.format, f);
    else std::snprintf(b, sizeof(b), s.format, n);
    return b;
}

int main()
{
    int bad = 0;
    for (const Slider &s : kSliders) {
        const char *dot = std::strchr(s.format, '.');
        const int places = s.decimal && dot ? std::atoi(dot + 1) : 0;
        const float step = std::pow(10.0f, (float)-places);
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(800, 400);
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_RendererHasTextures;
        f = std::round((s.lo + (s.hi - s.lo) / 3.0f) / step) * step;
        n = (int)f;
        for (int i = 0; i < 5; i++) frame(s, ImGuiKey_None);
        tap(s, ImGuiKey_GamepadFaceDown);
        const std::string first = shown(s);
        for (int way = 0; way < 2; way++) {
            for (int i = 0; i < 6; i++) {
                const float before = s.decimal ? f : (float)n;
                const std::string was = shown(s);
                tap(s, way ? ImGuiKey_GamepadDpadLeft : ImGuiKey_GamepadDpadRight);
                const float moved = std::fabs((s.decimal ? f : (float)n) - before);
                // a whole-number slider over a long range may take bigger steps, but always a step
                const bool ok = shown(s) != was && (s.decimal ? std::fabs(moved - step) < step * 0.02f
                                                    : (s.hi - s.lo > 100.0f || moved == 1.0f));
                if (!ok) {
                    std::fprintf(stderr, "FAIL: %s (%s, %g..%g): a tap %s went from %s to %s (%g)\n", s.where, s.format,
                                 s.lo, s.hi, way ? "left" : "right", was.c_str(), shown(s).c_str(), moved);
                    bad++;
                    way = 2;
                    break;
                }
            }
        }
        if (s.decimal && !bad && shown(s) != first) {
            std::fprintf(stderr, "FAIL: %s: six taps right and six left: %s, not %s\n", s.where, shown(s).c_str(), first.c_str());
            bad++;
        }
        // held against the end it stays there, and the first tap back counts
        for (int i = 0; i < 60 * 30; i++) frame(s, ImGuiKey_GamepadDpadRight);
        if ((s.decimal ? f : (float)n) != s.hi) {
            std::fprintf(stderr, "FAIL: %s: held right it stops at %s\n", s.where, shown(s).c_str());
            bad++;
        }
        frame(s, ImGuiKey_None);
        const std::string end = shown(s);
        tap(s, ImGuiKey_GamepadDpadLeft);
        if (shown(s) == end) {
            std::fprintf(stderr, "FAIL: %s: the first tap back from the end did nothing\n", s.where);
            bad++;
        }
        ImGui::DestroyContext();
    }
    if (bad) return 1;
    std::printf("PASS: %d sliders, one d-pad tap a step each\n", (int)(sizeof(kSliders) / sizeof(kSliders[0])));
    return 0;
}
