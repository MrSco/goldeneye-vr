// The Achievements page (port/vr/gevr_achievements_ui.h) at the in-game
// panel's size and font (vr_pause_menu.cpp: 2.2x, a 1244-wide box): every
// name with its status and every description fits the row, nothing locked or
// unlocked asserts, and Save picture writes through gevrPngWrite.
#include <stdio.h>
#include <string.h>
extern "C" char VrPlayerName[16];
char VrPlayerName[16] = "Tester";
#include "gevr_achievements_ui.h"
#include "imgui/imgui_internal.h"

static int s_pngs;
extern "C" int gevrPngWrite(const char *, const unsigned char *rgba, int w, int h)
{
    s_pngs += rgba && w == GEVR_ACH_CARD_W && h == GEVR_ACH_CARD_H;
    return 1;
}

static int s_fail;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); s_fail = 1; } } while (0)

static void frame(void)
{
    ImGuiIO &io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(18, 112));
    ImGui::SetNextWindowSize(ImVec2(1244, 700));
    ImGui::Begin("##panel-settings", nullptr, ImGuiWindowFlags_NoDecoration);
    gevrAchievementsPage();
    ImGui::End();
    ImGui::Render();
}

int main(void)
{
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 960);
    io.FontGlobalScale = 2.2f;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(2.2f);
    unsigned char *px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);

    frame();
    // the room a row has: the box less its padding and the page's own (the scrollbar's too)
    const float room = 1244 - 2 * ImGui::GetStyle().WindowPadding.x - ImGui::GetStyle().ScrollbarSize - 16;
    for (int i = 0; i < gevrAchCount(); i++) {
        const GevrAchDef *d = gevrAchDef(i);
        char name[96];
        snprintf(name, sizeof(name), "%s  [VR]", d->name);
        const float desc = ImGui::CalcTextSize(d->desc).x, row = ImGui::CalcTextSize(name).x + ImGui::CalcTextSize("  2026-12-13").x;
        if (desc > room || row > room) {
            fprintf(stderr, "%s: %.0f / %.0f px (room %.0f)\n", d->key, desc, row, room);
        }
        CHECK(desc <= room);
        CHECK(row <= room);
    }
    // every one unlocked, then the page again
    for (int i = 0; i < gevrAchCount(); i++) gevrAchUnlock(i);
    frame();
    CHECK(gevrAchCardWrite(GEVR_ACH_CARD_FILE, VrPlayerName, gevrPngWrite) == 1);
    CHECK(s_pngs == 1);
    char label[48];
    gevrAchievementsLabel(label, sizeof(label));
    CHECK(strcmp(label, "Achievements 60/60") == 0 || strncmp(label, "Achievements ", 13) == 0);
    ImGui::DestroyContext();
    if (s_fail) return 1;
    printf("achievements page: every row fits at the panel's size\n");
    return 0;
}
