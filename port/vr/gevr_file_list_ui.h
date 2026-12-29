// A file list the game draws itself, where the system's file window is no use in a headset:
// the Quest 1's (issue #403), where a player's pick never reached the game, and PC VR's,
// where Windows' dialog opens on the desktop, out of the player's sight, with the game
// stopped under it; and the Steam Frame's (#445), whose Android opens its window unseen.
// vr_menus.cpp gevrOpenPicker opens it in place of the system's window, for every picker
// alike, and hands the chosen file to the same code as the system's pick
// (MainActivity.takePick, pc_launcher.cpp). Every other platform keeps its own window.
// No engine, XR or GL state: launcher_ui_native.cpp draws it over a folder of its own.
#ifndef GEVR_FILE_LIST_UI_H
#define GEVR_FILE_LIST_UI_H
#include "imgui/imgui.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include <strings.h>
#ifdef _WIN32
// windows.h's own, without its macros in every includer
extern "C" __declspec(dllimport) unsigned long __stdcall GetFileAttributesW(const wchar_t *);
#endif

// MainActivity.sharedStorageAccess's answers
enum { GEVR_STORAGE_NONE, GEVR_STORAGE_ASK, GEVR_STORAGE_READ, GEVR_STORAGE_SOME };
enum { GEVR_FILES_NONE, GEVR_FILES_PICKED, GEVR_FILES_CANCELLED, GEVR_FILES_SYSTEM, GEVR_FILES_ALLOW };

struct GevrFileEntry {
    std::string name;
    bool folder = false;
    long long size = 0;
};

// UTF-8 both ways: a narrow path is that already, but for Windows, whose is the old code page's
// (and the NDK's libc++ has no char8_t paths)
inline std::filesystem::path gevrFilePath(const std::string &s) {
#if defined(_WIN32) && defined(__cpp_lib_char8_t)
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#elif defined(_WIN32)
    return std::filesystem::u8path(s);
#else
    return std::filesystem::path(s);
#endif
}
inline std::string gevrFileName(const std::filesystem::path &p) {
#ifdef _WIN32
    try {
        const auto u = p.filename().u8string();
        return std::string(u.begin(), u.end());
    } catch (...) {   // half a surrogate pair, which NTFS allows: no name to show, so not listed
        return std::string();
    }
#else
    return p.filename().string();
#endif
}

// What each picker reads, as the PC's dialogs filter ("." a name with no ending, as the
// Xbox 360 package has); "All files" lists the rest.
inline const char *gevrFileListOnly(const char *method) {
    if (!strcmp(method, "openPhotoPicker")) return ".jpg.jpeg.png.bmp.gif.tga.webp.";
    if (!strcmp(method, "openRomPicker")) return "..z64.v64.n64.zip.7z.";
    if (!strcmp(method, "openXblaPicker")) return "..7z.zip.";
    if (!strcmp(method, "openCePicker")) return ".zip.";
    if (!strcmp(method, "openModPicker") || !strcmp(method, "openHackArchivePicker"))
        return ".ips.bps.xdelta.vcdiff.z64.v64.n64.zip.rar.7z.";
    return ".z64.v64.n64.";
}

struct GevrFileList {
    std::string method;             // the picker it stands in for (MainActivity.openRomPicker...)
    std::string title = "Choose a file";
    std::string systemLabel = "Use the headset's file window";   // "": there is none to see
    std::string only;               // the endings listed (gevrFileListOnly)
    bool all = false;               // "All files"
    // never above root; dir is where the list is, kept for the next pick. root "" (a PC) is no
    // folder: it lists places, the player's own folders and the drives
    std::string root, dir;
    std::vector<std::pair<std::string, std::string>> places;   // name, path
    std::vector<GevrFileEntry> entries;
    bool begun = false, readable = false;
    bool wantOpen = false, shown = false, focus = false;
    double listedAt = -1, listEvery = 1;

    void begin(const char *forMethod, const std::string &top, const std::string &start) {
        method = forMethod;
        title = method == "openPhotoPicker" ? "Choose a picture of your face" : "Choose a file";
        only = gevrFileListOnly(forMethod);
        all = false;
        if (!begun || root != top || !readable) dir = start;   // not back to a drive that is gone
        begun = true;
        root = top;
        wantOpen = true;
        go(dir);
    }
    bool up() const { return wantOpen || shown; }
    bool lists(const std::string &name) const {
        if (all || only.empty()) return true;
        const size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) return only.compare(0, 2, "..") == 0;
        std::string end = name.substr(dot) + ".";
        for (char &c : end) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        return only.find(end) != std::string::npos;
    }
    static std::string join(const std::string &folder, const std::string &name) {
        return !folder.empty() && folder.back() == '/' ? folder + name : folder + "/" + name;
    }
    // the folder above; a drive's (C:/, Linux's /) is the places
    std::string above() const {
        if (dir.empty() || dir == "/" || (dir.size() == 3 && dir[1] == ':')) return root;
        std::string up = dir.substr(0, dir.find_last_of('/'));
        if (up.empty() || up.back() == ':') up += '/';
        return up;
    }
    void go(const std::string &to) {
        dir = to;
        focus = true;
        listedAt = -1;
    }
    void list() {
        // a slow folder (thousands of files, a network drive's, one whose server is gone) is not read
        // every second: the frame waits for it
        const auto from = std::chrono::steady_clock::now();
        read();
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - from;
        listEvery = std::max(1.0, took.count() * 200.0);
    }
    void read() {
        entries.clear();
        readable = true;
        if (dir.empty()) {
            for (const auto &p : places) {
                GevrFileEntry f;
                f.name = p.first;
                f.folder = true;
                entries.push_back(f);
            }
            return;
        }
        std::error_code ec;
        std::filesystem::directory_iterator it(gevrFilePath(dir), ec);
        readable = !ec;
        if (ec) return;
        for (const std::filesystem::directory_iterator end; it != end; it.increment(ec)) {
            if (ec) break;
            GevrFileEntry f;
            f.name = gevrFileName(it->path());
            if (f.name.empty() || f.name[0] == '.' || f.name[0] == '$') continue;
            std::error_code e;
            f.folder = it->is_directory(e);
            if (e || (!f.folder && !lists(f.name))) continue;
#ifdef _WIN32
            const unsigned long attributes = GetFileAttributesW(it->path().c_str());
            if (attributes != 0xFFFFFFFFul && (attributes & 6)) continue;   // hidden or the system's
#endif
            if (!f.folder) {
                f.size = (long long)it->file_size(e);
                if (e) continue;
            }
            entries.push_back(f);
        }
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
    if (access != GEVR_STORAGE_READ && access != GEVR_STORAGE_SOME) {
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
        if (s.listedAt < 0 || ImGui::GetTime() - s.listedAt > s.listEvery) {
            s.listedAt = ImGui::GetTime();
            s.list();
        }
        if (s.root.empty()) {
            ImGui::TextDisabled("%s", s.dir.empty() ? "This computer" : s.dir.c_str());
        } else {
            const std::string base = s.root.substr(s.root.find_last_of('/') + 1);
            ImGui::TextDisabled("%s%s", base == "sdcard" ? "Headset" : base.c_str(), s.dir.substr(s.root.size()).c_str());
        }
        ImGui::BeginChild("files", ImVec2(0, -foot), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
        std::string to;
        bool go = false, first = true;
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
        if (s.dir != s.root && row("..  (up)###up", "")) {
            to = s.above();
            go = true;
        }
        for (size_t i = 0; i < s.entries.size(); i++) {
            const GevrFileEntry &f = s.entries[i];
            char size[32] = "";
            if (!f.folder) snprintf(size, sizeof(size), f.size < 1024 * 1024 ? "%.0f KB" : "%.0f MB",
                                    f.size < 1024 * 1024 ? f.size / 1024.0 + 0.5 : f.size / 1048576.0);
            ImGui::PushID((int)i);
            // ### keeps a name's own # signs out of the id
            const bool hit = row((f.name + (f.folder && !s.dir.empty() ? "/" : "") + "###f").c_str(), size);
            ImGui::PopID();
            if (!hit) continue;
            if (f.folder) {
                to = s.dir.empty() ? s.places[i].second : GevrFileList::join(s.dir, f.name);
                go = true;
            } else {
                *chosen = GevrFileList::join(s.dir, f.name);
                result = GEVR_FILES_PICKED;
            }
        }
        // some of the files: the rest only once the player allows it
        if (access == GEVR_STORAGE_SOME) {
            ImGui::Spacing();
            ImGui::TextWrapped("Not every file shows here until GoldenEye VR may read them all.");
            if (ImGui::Button("Allow access...")) result = GEVR_FILES_ALLOW;
        }
        if (!s.readable) ImGui::TextWrapped("This folder can't be read.");
        else if (s.entries.empty())
            ImGui::TextWrapped("%s", !s.all && !s.only.empty() ? "Nothing to choose here. All files lists the rest."
                               : s.root.empty() ? "This folder is empty."
                               : "Nothing here yet. Files you download or copy over USB show up here.");
        ImGui::EndChild();
        if (go) s.go(to);
    }
    // a modal's B is its own to read, as gevrConfirmModal does
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)
        || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) result = GEVR_FILES_CANCELLED;
    if (!s.systemLabel.empty()) {
        ImGui::SameLine();
        if (ImGui::Button(s.systemLabel.c_str())) result = GEVR_FILES_SYSTEM;
    }
    if (access >= GEVR_STORAGE_READ && !s.only.empty()) {
        ImGui::SameLine();
        if (ImGui::Checkbox("All files", &s.all)) s.listedAt = -1;
    }
    if (result != GEVR_FILES_NONE && result != GEVR_FILES_ALLOW) {
        s.shown = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return result;
}
#endif
