// The Achievements page (docs/achievements.md): the in-game panel's button
// (gevr_panel_ui.h drawAchievements) brings it up in place of the settings.
// The list in the rules' order (port/src/gevr_achievements.c), a row each:
// the name, what earns it, and when it was unlocked, the progress toward a
// counted one or "Locked"; a secret one locked reads "???". Save picture
// writes the card beside the saves (gevr_achievements_card.c).
// Included by vr_pause_menu.cpp alone (ImGui builds; not the server).
#ifndef GEVR_ACHIEVEMENTS_UI_H
#define GEVR_ACHIEVEMENTS_UI_H
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "imgui/imgui.h"
#include "gevr_achievements.h"
#include "gevr_achievements_card.h"

extern "C" int gevrPngWrite(const char *path, const unsigned char *rgba, int w, int h);   /* gevr_photo.c */
extern "C" const char *fsFullPath(const char *relPath);                                  /* fs.c */
#ifdef GEVR_WEB
extern "C" void gevrWebSyncFs(void);                                                     /* web_host.c */
#endif
// VrPlayerName: gevr_friends_ui.h, included before this

inline void gevrAchievementsLabel(char *out, size_t size)
{
    snprintf(out, size, "Achievements %d/%d", gevrAchUnlockedCount(), gevrAchCount());
}

inline void gevrAchievementsPage(void)
{
    static char note[160] = "";
    const ImVec4 gold(.88f, .69f, .25f, 1), dim(.55f, .55f, .58f, 1), text(.92f, .92f, .92f, 1);
    const int count = gevrAchCount(), have = gevrAchUnlockedCount();

    ImGui::TextColored(gold, "ACHIEVEMENTS");
    ImGui::SameLine();
    ImGui::TextColored(text, "  %d of %d unlocked (%d%%)", have, count, count ? have * 100 / count : 0);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 300);
    if (ImGui::Button("Save picture", ImVec2(300, 48))) {
        // beside the saves ($S), on every platform: a bare name went to the working
        // folder, which is not the save folder on Android or with --savedir
        char path[512];
        snprintf(path, sizeof(path), "%s", fsFullPath("$S/" GEVR_ACH_CARD_FILE));
        if (gevrAchCardWrite(path, VrPlayerName, gevrPngWrite)) {
#ifdef GEVR_WEB
            gevrWebSyncFs();   // into IndexedDB, or it is gone with the tab
#endif
            snprintf(note, sizeof(note), "Saved %.400s", path);
        } else {
            snprintf(note, sizeof(note), "Couldn't save %s.", GEVR_ACH_CARD_FILE);
        }
    }
    ImGui::ProgressBar(count ? (float) have / (float) count : 0.0f, ImVec2(-1, 14), "");
    if (note[0]) ImGui::TextColored(dim, "%s", note);

    ImGui::BeginChild("##ach-list", ImVec2(0, 0), false);
    for (int i = 0; i < count; i++) {
        const GevrAchDef *d = gevrAchDef(i);
        const long long at = gevrAchUnlockedAt(i);
        const bool secret = !at && (d->flags & GEVR_ACH_HIDDEN);
        char status[48], name[80];
        int got = 0, need = 0;

        if (at) {
            time_t t = (time_t) at;
            struct tm *tm = localtime(&t);
            if (tm) strftime(status, sizeof(status), "%Y-%m-%d", tm);
            else snprintf(status, sizeof(status), "Unlocked");
        } else {
            gevrAchProgress(i, &got, &need);
            if (need > 0) snprintf(status, sizeof(status), "%d / %d", got, need);
            else snprintf(status, sizeof(status), "Locked");
        }
        snprintf(name, sizeof(name), "%s%s", secret ? "???" : d->name, (d->flags & GEVR_ACH_VRONLY) ? "  [VR]" : "");

        ImGui::PushID(i);
        // a row the pad's cursor can stop on, so the list scrolls with the stick; its
        // text drawn over it
        const float line = ImGui::GetTextLineHeight();
        ImGui::Selectable("##row", false, ImGuiSelectableFlags_None, ImVec2(0, line * 2 + 10));
        const ImVec2 r0 = ImGui::GetItemRectMin(), r1 = ImGui::GetItemRectMax();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const float sw = ImGui::CalcTextSize(status).x;
        dl->AddText(ImVec2(r0.x + 8, r0.y + 2), ImGui::GetColorU32(at ? gold : text), name);
        dl->AddText(ImVec2(r1.x - sw - 12, r0.y + 2), ImGui::GetColorU32(at ? gold : dim), status);
        dl->AddText(ImVec2(r0.x + 8, r0.y + 4 + line), ImGui::GetColorU32(dim), secret ? "A secret achievement." : d->desc);
        ImGui::PopID();
    }
    ImGui::EndChild();
}
#endif
