// A file list the game draws itself, for a headset whose system file window can't be
// counted on: the Quest 1's (issue #403), where a player's pick never reached the game.
// vr_menus.cpp gevrOpenPicker opens it in place of the system's window where the app may
// read the shared storage (MainActivity.sharedStorageAccess), for every picker alike, and
// hands the chosen file to the same Java code as the system's pick.
// No engine, XR or GL state: launcher_ui_native.cpp draws it over a folder of its own.
#ifndef GEVR_FILE_LIST_UI_H
#define GEVR_FILE_LIST_UI_H
#include "imgui/imgui.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

// MainActivity.sharedStorageAccess's answers
enum { GEVR_STORAGE_NONE, GEVR_STORAGE_ASK, GEVR_STORAGE_READ };
enum { GEVR_FILES_NONE, GEVR_FILES_PICKED, GEVR_FILES_CANCELLED, GEVR_FILES_SYSTEM, GEVR_FILES_ALLOW };

struct GevrFileEntry {
    std::string name;
    bool folder = false;
    long long size = 0;
};

struct GevrFileList {
    std::string method;             // the picker it stands in for (MainActivity.openRomPicker...)
    std::string title = "Choose a file";
    std::string only;               // the endings listed (".jpg.png."), as the system's window greys the rest; "" all
    std::string root, dir;          // never above root; dir is where the list is, kept for the next pick
    std::vector<GevrFileEntry> entries;
    bool readable = false;
    bool wantOpen = false, shown = false, focus = false;
    double listedAt = -1;

    void begin(const char *forMethod, const std::string &top, const std::string &start) {
        method = forMethod;
        title = "Choose a file";
        only.clear();
        if (root != top || dir.compare(0, top.size(), top) != 0) dir = start;
        root = top;
        wantOpen = true;
        go(dir);
    }
    bool up() const { return wantOpen || shown; }
    bool lists(const std::string &name) const {
        const size_t dot = name.find_last_of('.');
        if (only.empty()) return true;
        if (dot == std::string::npos) return false;
        std::string end = name.substr(dot) + ".";
        for (char &c : end) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        return only.find(end) != std::string::npos;
    }
    void go(const std::string &to) {
        dir = to;
        focus = true;
        listedAt = -1;
    }
    void list() {
        entries.clear();
        DIR *d = opendir(dir.c_str());
        readable = d != nullptr;
        if (!d) return;
        while (struct dirent *e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            struct stat st;
            if (stat((dir + "/" + e->d_name).c_str(), &st) != 0) continue;
            GevrFileEntry f;
            f.name = e->d_name;
            f.folder = S_ISDIR(st.st_mode);
            f.size = (long long)st.st_size;
            if (!f.folder && !lists(f.name)) continue;
            entries.push_back(f);
        }
        closedir(d);
        std::sort(entries.begin(), entries.end(), [](const GevrFileEntry &a, const GevrFileEntry &b) {
            return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
        });
    }
};

// Draws the list while it is open, in the window that is current. PICKED fills *chosen.
inline int gevrFileListModal(GevrFileList &s, int access, std::string *chosen) {
    const std::string label = s.title + "###gevr-files";
    const char *id = label.c_str();
    if (s.wantOpen) {
        s.wantOpen = false;
        s.shown = true;
        ImGui::OpenPopup(id);
    }
    if (!s.shown) return GEVR_FILES_NONE;
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x * 0.86f, vp->Size.y * 0.86f));
    ImGui::SetNextWindowBgAlpha(1.0f);   // the page under it read through the rows
    if (!ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        s.shown = false;   // closed from under it, with the page that asked
        return GEVR_FILES_CANCELLED;
    }
    int result = GEVR_FILES_NONE;
    const float foot = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    if (access != GEVR_STORAGE_READ) {
        ImGui::BeginChild("ask", ImVec2(0, -foot), ImGuiChildFlags_NavFlattened);   // a pad reaches in and out
        ImGui::TextWrapped("To list the files on this headset, GoldenEye VR needs access to its storage.");
        ImGui::Spacing();
        if (ImGui::Button("Allow access...")) result = GEVR_FILES_ALLOW;
        ImGui::SetItemDefaultFocus();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("If nothing asks, turn on Storage for GoldenEye VR in the headset's Settings, under Apps.");
        ImGui::PopStyleColor();
        ImGui::EndChild();
    } else {
        // again each second: a file copied in over USB shows up by itself
        if (s.listedAt < 0 || ImGui::GetTime() - s.listedAt > 1.0) {
            s.listedAt = ImGui::GetTime();
            s.list();
        }
        const std::string base = s.root.substr(s.root.find_last_of('/') + 1);
        ImGui::TextDisabled("%s%s", base == "sdcard" ? "Headset" : base.c_str(), s.dir.substr(s.root.size()).c_str());
        ImGui::BeginChild("files", ImVec2(0, -foot), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        std::string to;
        bool first = true;
        auto row = [&](const char *label, const char *size) {
            const bool hit = ImGui::Selectable(label, false, ImGuiSelectableFlags_NoAutoClosePopups);
            if (first && s.focus) {
                ImGui::SetItemDefaultFocus();
                ImGui::SetKeyboardFocusHere(-1);
                s.focus = false;
            }
            first = false;
            if (size[0]) {
                const float w = ImGui::CalcTextSize(size).x;
                const ImVec2 at(ImGui::GetItemRectMax().x - w - ImGui::GetStyle().FramePadding.x, ImGui::GetItemRectMin().y);
                // over a long name's end
                if (ImGui::GetItemRectMin().x + ImGui::CalcTextSize(label, nullptr, true).x > at.x - 16)
                    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x - 8, at.y), ImGui::GetItemRectMax(),
                                                              ImGui::GetColorU32(ImGuiCol_PopupBg, 1.0f));
                ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(ImGui::IsItemFocused() ? ImGuiCol_Text : ImGuiCol_TextDisabled), size);
            }
            return hit;
        };
        if (s.dir != s.root && row("..  (up)###up", "")) to = s.dir.substr(0, s.dir.find_last_of('/'));
        for (size_t i = 0; i < s.entries.size(); i++) {
            const GevrFileEntry &f = s.entries[i];
            char size[32] = "";
            if (!f.folder) snprintf(size, sizeof(size), f.size < 1024 * 1024 ? "%.0f KB" : "%.0f MB",
                                    f.size < 1024 * 1024 ? f.size / 1024.0 + 0.5 : f.size / 1048576.0);
            ImGui::PushID((int)i);
            // ### keeps a name's own # signs out of the id
            const bool hit = row((f.name + (f.folder ? "/" : "") + "###f").c_str(), size);
            ImGui::PopID();
            if (!hit) continue;
            if (f.folder) {
                to = s.dir + "/" + f.name;
            } else {
                *chosen = s.dir + "/" + f.name;
                result = GEVR_FILES_PICKED;
            }
        }
        if (!s.readable) ImGui::TextWrapped("This folder can't be read.");
        else if (s.entries.empty()) ImGui::TextWrapped("Nothing here yet. Files you download or copy over USB show up here.");
        ImGui::EndChild();
        if (!to.empty()) s.go(to);
    }
    // a modal's B is its own to read, as gevrConfirmModal does
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)
        || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) result = GEVR_FILES_CANCELLED;
    ImGui::SameLine();
    if (ImGui::Button("Use the headset's file window")) result = GEVR_FILES_SYSTEM;
    if (result != GEVR_FILES_NONE && result != GEVR_FILES_ALLOW) {
        s.shown = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return result;
}
#endif
