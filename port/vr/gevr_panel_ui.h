// The in-game panel (hold Menu 1.5 s in solo play; port/src/input.c,
// vr_pause_menu.cpp). Online the same hold opens the match screen on its
// Settings tab (gevr_pause_widgets.h), whose sections are drawn the same way
// (gevrSettingsTabs). The panel:
// what the old "back to the launcher?" prompt offered and the VR settings
// (the settings table, port/src/gevr_settings.c, drawn by gevr_settings_ui.h
// as the launcher's controls), in solo play and online alike. It shares the online pause's header (gevrPauseHeader: health and
// armour, radar online) and surface, and the Friends side panel to its right
// (gevr_friends_ui.h), drawn by vr_pause_menu.cpp like the launcher's.
// No engine pointers, XR or GL state: the layout test draws it with fakes.
#ifndef GEVR_PANEL_UI_H
#define GEVR_PANEL_UI_H
#include "gevr_pause_widgets.h"
#include "gevr_settings_ui.h"

struct GevrPanelView {
    char session[128] = "";      // the mission or match
    char status[128] = "";       // under it: the difficulty, or the match's state
    char note[128] = "";         // what leaving costs ("... does not save this mission.")
    bool online = false;         // leaving says goodbye to the match
    bool menus = false;          // at the title (Options, a notice, a lobby's settings): no mission to leave
    bool touchLayout = false;    // a touch screen: "Edit touch layout" (flat_touch.cpp)
    GevrPauseGaugeVertex gauges[92]{};
    GevrPauseRadarView radar{};
    GevrSettingsApi settings;    // the VR settings: the table, or a test's rows
    // Options at the file select (docs/in-game-launcher.md): every setting, the
    // launcher's tabs but Online (vr_menus.cpp gevrOptionsDraw), in place of
    // the in-game sections; null in a mission or a match
    void (*drawOptions)(float footerH) = nullptr;
    // a question the game asks at the title (vr_menus.cpp gevrTitleNoticeDraw: a crash
    // report, a newer save, a failed campaign, a run that won't count): drawn in place of
    // the settings; it returns 0 once answered
    int (*drawNotice)(void) = nullptr;
    // the Achievements page (vr_achievements.cpp, docs/achievements.md), in place of the
    // settings while its button is on; null: no button (a test's panel)
    void (*drawAchievements)(void) = nullptr;
    char achievementsLabel[48] = "Achievements";   // the button: "Achievements 12/60"
};
struct GevrPanelUi {
    bool focusLeave = true;      // hold Menu then A still leaves (the mission, the match)
    int openSection = -1;        // >= 0: bring that tab up on the next frame (the layout test's)
    bool achievements = false;   // the Achievements page is up (its button)
};
// HD textures is the Mods/Fun tab's row now, and Reset sound (#229's crunchy sound) is gone
// with the bug (owner, 2026-11-23)
enum { GEVR_PANEL_NONE, GEVR_PANEL_RESUME, GEVR_PANEL_LEAVE, GEVR_PANEL_TOUCH_LAYOUT };

inline int gevrDrawPanelWindow(const GevrPanelView &v, GevrPanelUi &ui, ImTextureID icon = 0) {
    int action = GEVR_PANEL_NONE;
    const ImVec4 gold(.88f, .69f, .25f, 1), bad(.95f, .5f, .4f, 1);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(1280, 960));
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::Begin("##gevr-panel", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    gevrPauseHeader(icon, v.radar, v.gauges, v.session, v.status);

    // The VR settings, a tab per section, across the whole surface.
    ImGui::SetCursorPos(ImVec2(18, 112));
    ImGui::BeginChild("##panel-settings", ImVec2(1244, 700));
    if (v.drawNotice) {
        if (!v.drawNotice()) action = GEVR_PANEL_RESUME;
    } else if (ui.achievements && v.drawAchievements) {
        v.drawAchievements();
    } else if (v.drawOptions) {
        v.drawOptions(0.0f);   // "Options" in the header: its tabs take the whole height
    } else {
#ifdef GEVR_FLAT
        ImGui::TextColored(gold, "SETTINGS");
#else
        ImGui::TextColored(gold, "VR SETTINGS");
#endif
        gevrSettingsTabs(v.settings, ui.openSection);
    }
    ImGui::EndChild();
    if (v.note[0]) {
        ImGui::SetCursorPos(ImVec2(18, 822));
        ImGui::TextDisabled("%s", v.note);
    }

    if (v.touchLayout) {   // over the game, which stays paused: Done comes back here
        ImGui::SetCursorPos(ImVec2(948, 812));
        if (ImGui::Button("Edit touch layout", ImVec2(314, 44))) action = GEVR_PANEL_TOUCH_LAYOUT;
    }
    ImGui::SetCursorPos(ImVec2(18, 864));
    ImGui::Separator();
    ImGui::SetCursorPos(ImVec2(18, 886));
    if (ImGui::Button(v.menus ? "Back" : "Resume", ImVec2(244, 52))) action = GEVR_PANEL_RESUME;
    if (v.drawAchievements && !v.drawNotice) {   // a toggle: the page, then the settings again
        ImGui::SetCursorPos(ImVec2(290, 886));
        if (ui.achievements) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        const bool pressed = ImGui::Button(ui.achievements ? "Back to settings" : v.achievementsLabel, ImVec2(340, 52));
        if (ui.achievements) ImGui::PopStyleColor();
        if (pressed) ui.achievements = !ui.achievements;
    }
    if (v.menus) {   // at the title there is no mission to leave; a lobby's page asks for itself
        ImGui::End();
        return action;
    }
    ImGui::SetCursorPos(ImVec2(948, 886));
    ImGui::PushStyleColor(ImGuiCol_Text, bad);
#ifdef GEVR_IOS
    // an iOS app cannot start itself again: leaving the mission closes it
    const char *leaveBtn = v.online ? "Leave and close" : "Close the game";
    const char *confirmTitle = v.online ? "Leave and close?" : "Close the game?";
    const char *confirmBtn = v.online ? "Leave" : "Close";
#else
    const char *leaveBtn = v.online ? "Leave match" : "Back to title";
    const char *confirmTitle = v.online ? "Leave session?" : "Back to the title?";
    const char *confirmBtn = v.online ? "Leave" : "Leave mission";
#endif
    if (ImGui::Button(leaveBtn, ImVec2(314, 52))) ImGui::OpenPopup(confirmTitle);
    ImGui::PopStyleColor();
    if (ui.focusLeave) { ImGui::SetItemDefaultFocus(); ImGui::SetKeyboardFocusHere(-1); ui.focusLeave = false; }
    const char *confirmMsg = v.online
        ? "Disconnect from this match?"
        : (v.note[0] ? v.note : "Leave this mission for the title?");
    if (gevrConfirmModal(confirmTitle, confirmMsg, confirmBtn) == 1) action = GEVR_PANEL_LEAVE;
    ImGui::End();
    return action;
}
#endif
