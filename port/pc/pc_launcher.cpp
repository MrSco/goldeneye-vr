/*
 * The Quest launcher (port/vr/vr_menus.cpp) in the PC window
 * (docs/pc-platforms.md, P1).
 *
 * The launcher draws itself with ImGui into a texture and hands it to the
 * headset's screen quad (vr_screen_present_tex2d); here that texture goes into
 * the window. Its input on the Quest is the Touch pointer and sticks; here it
 * is the mouse (mapped from the window onto the launcher's canvas), the
 * keyboard (arrows, Return, Escape, Tab) and a pad. What the Quest asks of
 * Java goes through pc_services.cpp, and the file pickers are Windows' own.
 */

#include <string>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <SDL.h>

#include "../fast3d/glad/glad.h"
#include "../vr/imgui/imgui.h"
#include "pc_testinput.h"
#include "gevr_romimport.h"

#include <atomic>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>   // SHGetKnownFolderPath
#else
#include <filesystem>
#include <string>
#include <vector>
#include <spawn.h>      // pcRestartSelf
#include <sys/wait.h>   // pclose's status
extern char **environ;
#endif

extern SDL_Window *wnd;   // pc_window.cpp

extern "C" {
const char *fsFullPath(const char *relPath);   // port/src/fs.c
void sysLogPrintf(int level, const char *fmt, ...);
#ifdef GEVR_IOS
int gevrIosChooseFile(const char *title, char *out, int outLen);   // port/ios/ios_picker.m
#endif
}

/*
 * The game's own file list (vr_menus.cpp, port/vr/gevr_file_list_ui.h; PC VR): the file it
 * chose, UTF-8, which the next picker takes in place of asking the desktop; "" none.
 */
static std::string s_handFile;
void pcUseFile(const char *utf8) { s_handFile = utf8 ? utf8 : ""; }

/* What that list opens on: the player's own folders, then the drives. Returns Downloads. */
std::string pcFilePlaces(std::vector<std::pair<std::string, std::string>> *places)
{
    std::string downloads;
#ifdef _WIN32
    static const GUID folders[] = {   // FOLDERID_Downloads, _Desktop, _Documents, _Pictures
        { 0x374DE290, 0x123F, 0x4565, { 0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B } },
        { 0xB4BFCC3A, 0xDB2C, 0x424C, { 0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41 } },
        { 0xFDD39AD0, 0x238F, 0x46AF, { 0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7 } },
        { 0x33E28130, 0x4E1E, 0x4676, { 0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB } } };
    static const char *const names[] = { "Downloads", "Desktop", "Documents", "Pictures" };
    for (int i = 0; i < 4; i++) {
        PWSTR w = nullptr;
        if (SHGetKnownFolderPath(folders[i], 0, nullptr, &w) == S_OK && w) {
            char path[MAX_PATH * 4] = "";
            WideCharToMultiByte(CP_UTF8, 0, w, -1, path, (int)sizeof(path), nullptr, nullptr);
            for (char *c = path; *c; c++) if (*c == '\\') *c = '/';
            if (path[0]) places->push_back({ names[i], path });
            if (i == 0) downloads = path;
        }
        CoTaskMemFree(w);
    }
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        if (!(drives >> i & 1)) continue;
        const std::string drive = std::string(1, (char)('A' + i)) + ":";
        places->push_back({ drive, drive + "/" });
    }
#else
    const char *home = getenv("HOME");
    const char *user = getenv("USER");
    std::error_code ec;
    auto add = [&](const char *name, const std::string &path) {
        if (std::filesystem::is_directory(path, ec)) places->push_back({ name, path });
    };
    if (home && home[0]) {
        downloads = std::string(home) + "/Downloads";
        if (!std::filesystem::is_directory(downloads, ec)) downloads = home;
        add("Downloads", std::string(home) + "/Downloads");
        add("Desktop", std::string(home) + "/Desktop");
        add("Documents", std::string(home) + "/Documents");
        add("Pictures", std::string(home) + "/Pictures");
        add("Home", home);
    }
    if (user && user[0]) add("Drives", std::string("/run/media/") + user);
    add("Media", "/media");
    places->push_back({ "All folders", "/" });
#endif
    return downloads;
}

#ifdef _WIN32
enum PickResult { PICK_CHOSEN, PICK_CANCELLED, PICK_FAILED };

/*
 * Windows' Open dialog: the file chosen, in *file. A test script
 * (pc_testinput.c "pick") answers instead, so a scripted run never leaves a
 * modal dialog on the desktop; with no answer waiting the pick is cancelled.
 */
static PickResult pcChooseFile(const wchar_t *filter, const wchar_t *title, std::wstring *file)
{
    if (!s_handFile.empty()) {
        wchar_t w[MAX_PATH * 4];
        if (!MultiByteToWideChar(CP_UTF8, 0, s_handFile.c_str(), -1, w, MAX_PATH * 4)) return PICK_FAILED;
        *file = w;
        return PICK_CHOSEN;
    }
    if (pcTestInputActive()) {
        char scripted[400];
        if (!pcTestInputTakePick(scripted, (s32)sizeof(scripted)) || !strcmp(scripted, "-")) {
            sysLogPrintf(0, "launcher: scripted file picker: cancelled");
            return PICK_CANCELLED;
        }
        wchar_t w[400];
        MultiByteToWideChar(CP_UTF8, 0, scripted, -1, w, 400);
        *file = w;
        sysLogPrintf(0, "launcher: scripted file picker: %s", scripted);
        return PICK_CHOSEN;
    }
    wchar_t buf[MAX_PATH * 4] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) {
        // a closed dialog is no error; one that could not open is (CommDlgExtendedError)
        return CommDlgExtendedError() ? PICK_FAILED : PICK_CANCELLED;
    }
    *file = buf;
    return PICK_CHOSEN;
}

static std::string pcNarrow(const std::wstring &w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

/*
 * The Open dialog taking several files (the main ROM picker, gevr_romimport.c).
 * A test script answers with the paths joined by '|'.
 */
static PickResult pcChooseFiles(const wchar_t *filter, const wchar_t *title, std::vector<std::wstring> *files)
{
    if (!s_handFile.empty()) {
        files->emplace_back();
        return pcChooseFile(filter, title, &files->back());
    }
    if (pcTestInputActive()) {
        std::wstring one;
        const PickResult r = pcChooseFile(filter, title, &one);
        if (r != PICK_CHOSEN) return r;
        size_t at = 0;
        for (size_t bar; (bar = one.find(L'|', at)) != std::wstring::npos; at = bar + 1) files->push_back(one.substr(at, bar - at));
        files->push_back(one.substr(at));
        return PICK_CHOSEN;
    }
    std::vector<wchar_t> buf(1 << 16, L'\0');
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) {
        return CommDlgExtendedError() ? PICK_FAILED : PICK_CANCELLED;
    }
    // one file: its path; several: the folder, then each name, each ending in a NUL
    const std::wstring first = buf.data();
    const wchar_t *p = buf.data() + first.size() + 1;
    if (!*p) {
        files->push_back(first);
        return PICK_CHOSEN;
    }
    for (; *p; p += wcslen(p) + 1) files->push_back(first + L"\\" + p);
    return PICK_CHOSEN;
}
#else
enum PickResult { PICK_CHOSEN, PICK_CANCELLED, PICK_FAILED };

static std::string pcShellQuote(const std::string &s)
{
    std::string q = "'";
    for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}

/*
 * Linux: the desktop's own open dialog, zenity (GNOME and most others) or
 * kdialog (KDE), whichever is installed. patterns: "*.z64 *.v64 *.n64", or
 * "" for any file. A test script answers as on Windows.
 */
static PickResult pcChooseFile(const char *title, const char *patterns, std::string *file)
{
    if (!s_handFile.empty()) {
        *file = s_handFile;
        return PICK_CHOSEN;
    }
    if (pcTestInputActive()) {
        char scripted[400];
        if (!pcTestInputTakePick(scripted, (s32)sizeof(scripted)) || !strcmp(scripted, "-")) {
            sysLogPrintf(0, "launcher: scripted file picker: cancelled");
            return PICK_CANCELLED;
        }
        if (strcmp(scripted, "!") != 0) {
            *file = scripted;
            sysLogPrintf(0, "launcher: scripted file picker: %s", scripted);
            return PICK_CHOSEN;
        }
        // "pick !": the real picker (an Apple TV's upload dialog, port/tvos)
        sysLogPrintf(0, "launcher: scripted file picker: the real one");
    }
#ifdef GEVR_IOS
    {
        // iOS: the system's document picker (port/ios/ios_picker.m), any file
        char chosen[4096];
        const int r = gevrIosChooseFile(title, chosen, (int)sizeof(chosen));
        if (r > 0) *file = chosen;
        return r > 0 ? PICK_CHOSEN : r == 0 ? PICK_CANCELLED : PICK_FAILED;
    }
#endif
    const std::string zenity = "zenity --file-selection --title=" + pcShellQuote(title)
        + (patterns[0] ? " --file-filter=" + pcShellQuote(patterns) : std::string()) + " 2>/dev/null";
    const std::string kdialog = "kdialog --title " + pcShellQuote(title) + " --getopenfilename . "
        + pcShellQuote(patterns[0] ? patterns : "*") + " 2>/dev/null";
    for (const std::string &cmd : { zenity, kdialog }) {
        FILE *p = popen(cmd.c_str(), "r");
        if (!p) continue;
        char line[4096] = "";
        const bool read = fgets(line, sizeof(line), p) != nullptr;
        const int status = pclose(p);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 127) continue;   // not installed
        std::string chosen = read ? line : "";
        while (!chosen.empty() && (chosen.back() == '\n' || chosen.back() == '\r')) chosen.pop_back();
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0 && !chosen.empty()) {
            *file = chosen;
            return PICK_CHOSEN;
        }
        return PICK_CANCELLED;
    }
    sysLogPrintf(1, "launcher: no file dialog (install zenity or kdialog)");
    return PICK_FAILED;
}

/* Several files (the main ROM picker); a test script joins them with '|'. iOS: one. */
static PickResult pcChooseFiles(const char *title, const char *patterns, std::vector<std::string> *files)
{
    std::string joined;
    PickResult r;
    if (!s_handFile.empty()) {   // its name may hold a '|'
        files->push_back(s_handFile);
        return PICK_CHOSEN;
    }
#ifndef GEVR_IOS
    if (!pcTestInputActive()) {
        const std::string zenity = "zenity --file-selection --multiple --separator='|' --title=" + pcShellQuote(title)
            + (patterns[0] ? " --file-filter=" + pcShellQuote(patterns) : std::string()) + " 2>/dev/null";
        const std::string kdialog = "kdialog --title " + pcShellQuote(title) + " --multiple --separate-output --getopenfilename . "
            + pcShellQuote(patterns[0] ? patterns : "*") + " 2>/dev/null";
        r = PICK_FAILED;
        for (const std::string &cmd : { zenity, kdialog }) {
            FILE *p = popen(cmd.c_str(), "r");
            if (!p) continue;
            std::string out;
            char line[4096];
            while (fgets(line, sizeof(line), p)) out += line;
            const int status = pclose(p);
            if (WIFEXITED(status) && WEXITSTATUS(status) == 127) continue;   // not installed
            for (char &c : out) if (c == '\n') c = '|';
            while (!out.empty() && (out.back() == '|' || out.back() == '\r')) out.pop_back();
            r = WIFEXITED(status) && WEXITSTATUS(status) == 0 && !out.empty() ? PICK_CHOSEN : PICK_CANCELLED;
            joined = out;
            break;
        }
        if (r == PICK_FAILED) sysLogPrintf(1, "launcher: no file dialog (install zenity or kdialog)");
    } else
#endif
    {
        r = pcChooseFile(title, patterns, &joined);
    }
    if (r != PICK_CHOSEN) return r;
    size_t at = 0;
    for (size_t bar; (bar = joined.find('|', at)) != std::string::npos; at = bar + 1)
        if (bar > at) files->push_back(joined.substr(at, bar - at));
    if (at < joined.size()) files->push_back(joined.substr(at));
    return files->empty() ? PICK_CANCELLED : PICK_CHOSEN;
}
#endif

bool pcModsImportOwn(const char *id, const std::string &path);   // pc_mods.cpp: false when Mods is busy
void pcModsApplyCe(const std::string &path);
extern "C" void gevrLauncherModPicked(FILE *f, const char *removeAfter, const char *label);   // vr_menus.cpp
int pcModsApplyCeWhenReady(const std::string &path);   // 0 started, 1 no Bean, 2 busy

// What the launcher says when a pick left nothing for its ROM check (MainActivity.pickResult).
static std::string s_pickNote;
static std::mutex s_pickNoteLock;
static std::atomic<bool> s_taking{false};   // a pick from the game's own list is being read

std::string pcTakePickResult(void)
{
    std::string out;
    std::lock_guard<std::mutex> lock(s_pickNoteLock);
    out.swap(s_pickNote);
    return out;
}

static FILE *pcOpenRead(const std::string &utf8)
{
#ifdef _WIN32
    wchar_t w[MAX_PATH * 4];
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, w, MAX_PATH * 4)) return nullptr;
    return _wfopen(w, L"rb");
#else
    return fopen(utf8.c_str(), "rb");
#endif
}

/*
 * The Play page's picker, as MainActivity.takeMainPick: each file chosen is
 * read where it is (gevrRomImportTake). ROMs, loose or in a zip (a zip of
 * everything, a zip in it), go to data/picked-import/ for the launcher's sort;
 * the GoldenEye XBLA copy to the Mods page's Bean import, and the Community
 * Edition updater to its apply, after that import when both were chosen.
 */
static void pcTakeMainPick(const std::vector<std::string> &files, const std::string &data)
{
    std::string xbla, ce, ceLabel;
    gevrRomImportTakeBegin(data.c_str());
    for (const std::string &file : files) {
        struct gevrRomImportTake t;
        FILE *f = pcOpenRead(file);
        if (!f) {
            sysLogPrintf(1, "launcher: could not open a picked file");
            continue;
        }
        gevrRomImportTake(f, file.c_str(), data.c_str(), &t);
        if (t.xbla && xbla.empty()) xbla = file;
        if (ce.empty() && (t.cePath[0] || t.ce)) {
            ce = t.cePath[0] ? std::string(t.cePath) : file;
            ceLabel = file;
        }
    }
    // Handed on before the pick ends, so what could not be is said with the
    // ROMs: a note goes in with them for the sort's summary. Their progress is
    // on the Play page beside the ROM (vr_menus.cpp gevrBeanImportLine).
    const bool bean = !xbla.empty() && pcModsImportOwn("ge007-bean", xbla);
    if (!xbla.empty() && !bean) gevrRomImportTakeNote(data.c_str(), xbla.c_str(), GEVR_ROM_IMPORT_NOTE_MODS_BUSY);
    const int ceResult = ce.empty() ? -1 : pcModsApplyCeWhenReady(ce);   // drops a picked-ce.zip it can't use
    if (ceResult > 0) {
        gevrRomImportTakeNote(data.c_str(), ceLabel.c_str(),
                              ceResult == 1 ? GEVR_ROM_IMPORT_NOTE_NEEDS_BEAN : GEVR_ROM_IMPORT_NOTE_MODS_BUSY);
    }
    const int staged = gevrRomImportTakeEnd(data.c_str());
    if (staged == 0) {   // nothing for the ROM check: the message ends the pick
        std::lock_guard<std::mutex> lock(s_pickNoteLock);
        s_pickNote = bean ? "Importing Bean from your GoldenEye XBLA copy."
            : ceResult == 0 ? "Applying the Community Edition."
            : "Nothing this knows in that: choose ROMs, a .zip of them or your GoldenEye XBLA copy.";
    }
    sysLogPrintf(0, "launcher: main pick: %d file(s), %d for the sort%s%s", (int)files.size(), staged,
                 bean ? ", the XBLA copy" : "", ceResult == 0 ? ", the Community Edition" : "");
}

/*
 * The main pick, read at once after the desktop's dialog (the game stood still under it).
 * From the game's own list it is read off the frame, as MainActivity's rom-copy thread and
 * Klepton's pick are: a zip of everything takes seconds, and a headset must not freeze.
 */
static void pcMainPick(const std::vector<std::string> &files)
{
    const std::string data = fsFullPath("$B");
    if (s_taking.exchange(true)) {   // a second pick would clear the first's files half taken
        std::lock_guard<std::mutex> lock(s_pickNoteLock);
        s_pickNote = "Still reading the files you chose: try again in a moment.";
        return;
    }
    if (s_handFile.empty()) {
        pcTakeMainPick(files, data);
        s_taking = false;
        return;
    }
    std::thread([files, data] {
        pcTakeMainPick(files, data);
        s_taking = false;
    }).detach();
}

/*
 * A picture for the FACE page's photos (vr_menus.cpp gevrPhotoPickOpen): the
 * chooser above, answered at once; the poll hands the answer over. Read where
 * it is: gevr_photo.c only reads it.
 */
static int s_photoPick;            /* 0 none waiting, 1 chosen, -1 cancelled */
static std::string s_photoPickPath;

extern "C" s32 pcPhotoPickOpen(void)
{
#ifdef _WIN32
    std::wstring file;
    const PickResult r = pcChooseFile(L"Pictures (JPEG, PNG, BMP, GIF)\0*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.tga\0All files\0*.*\0",
                                      L"Choose a picture of your face", &file);
    if (r == PICK_CHOSEN) s_photoPickPath = pcNarrow(file);
#else
    std::string file;
    const PickResult r = pcChooseFile("Choose a picture of your face", "*.jpg *.jpeg *.png *.bmp *.gif *.tga", &file);
    if (r == PICK_CHOSEN) s_photoPickPath = file;
#endif
    s_photoPick = r == PICK_CHOSEN ? 1 : -1;
    sysLogPrintf(0, "face: photo picker %s", r == PICK_CHOSEN ? "chose a file" : r == PICK_CANCELLED ? "cancelled" : "failed");
    return r != PICK_FAILED;
}

extern "C" s32 pcPhotoPickPoll(char *path, s32 size)
{
    const int r = s_photoPick;
    s_photoPick = 0;
    if (r == 1) snprintf(path, (size_t)size, "%s", s_photoPickPath.c_str());
    return r;
}

/*
 * The Quest's file pickers (MainActivity.openRomPicker and friends) copy the
 * chosen file to data/picked*.z64, which the launcher adopts. Here Windows'
 * Open dialog does the same, at once.
 *
 * The Mods page's XBLA / Bean (MainActivity.openXblaPicker / openCePicker):
 * nothing is copied; the chosen file goes to the Mods page's import
 * (ModManager.importOwn / applyCe, pc_mods.cpp), whose progress the Bean row
 * shows. As on the Quest, true means the picker opened, chosen or not.
 */
bool pcOpenPicker(const char *method)
{
#ifdef _WIN32
    const bool xbla = !strcmp(method, "openXblaPicker"), ce = !strcmp(method, "openCePicker");
    if (xbla || ce) {
        std::wstring file;
        const PickResult r = xbla
            ? pcChooseFile(L"GoldenEye XBLA (.7z, .zip or the Xbox 360 package)\0*.*\0", L"Choose your copy of GoldenEye XBLA", &file)
            : pcChooseFile(L"Community Edition updater (CommunityEditionUpdaterV6.zip)\0*.zip\0All files\0*.*\0",
                           L"Choose the GoldenEye XBLA Community Edition updater", &file);
        if (r == PICK_CHOSEN) {
            sysLogPrintf(0, "launcher: %s: a file chosen", xbla ? "XBLA copy" : "Community Edition");
            if (xbla) pcModsImportOwn("ge007-bean", pcNarrow(file));
            else pcModsApplyCe(pcNarrow(file));
        }
        return r != PICK_FAILED;
    }
#else
    const bool xbla = !strcmp(method, "openXblaPicker"), ce = !strcmp(method, "openCePicker");
    if (xbla || ce) {
        std::string file;
        const PickResult r = xbla
            ? pcChooseFile("Choose your copy of GoldenEye XBLA", "", &file)
            : pcChooseFile("Choose the GoldenEye XBLA Community Edition updater", "*.zip", &file);
        if (r == PICK_CHOSEN) {
            sysLogPrintf(0, "launcher: %s: a file chosen", xbla ? "XBLA copy" : "Community Edition");
            if (xbla) pcModsImportOwn("ge007-bean", file);
            else pcModsApplyCe(file);
        }
        return r != PICK_FAILED;
    }
#endif
    // Keep the wide Windows path for opening, and pass only the filename as the hack title.
    if (!strcmp(method, "openModPicker")) {
        FILE *f = nullptr;
#ifdef _WIN32
        std::wstring file;
        const PickResult r = pcChooseFile(L"Mods and ROM hacks\0*.ips;*.bps;*.xdelta;*.vcdiff;*.z64;*.v64;*.n64;*.zip;*.rar;*.7z\0All files\0*.*\0", L"Choose a patch, hacked ROM, mod ZIP, RAR or 7z", &file);
        if (r == PICK_CHOSEN && (f = _wfopen(file.c_str(), L"rb")) != nullptr)
            gevrLauncherModPicked(f, nullptr, pcNarrow(file.substr(file.find_last_of(L"/\\") + 1)).c_str());
#else
        std::string file;
        const PickResult r = pcChooseFile("Choose a patch, hacked ROM, mod ZIP, RAR or 7z", "*.ips *.bps *.xdelta *.vcdiff *.z64 *.v64 *.n64 *.zip *.rar *.7z", &file);
#ifdef GEVR_IOS
        const char *copy = file.c_str();   // ios_picker.m's, tvos_upload.mm's or VosApp.swift's own copy
#else
        const char *copy = nullptr;        // the player's own file
#endif
        if (r == PICK_CHOSEN && (f = fopen(file.c_str(), "rb")) != nullptr)
            gevrLauncherModPicked(f, copy, file.substr(file.find_last_of('/') + 1).c_str());
#endif
        sysLogPrintf(r == PICK_CHOSEN && !f ? 1 : 0, "launcher: ROM hack %s", r != PICK_CHOSEN ? "not chosen" : f ? "chosen" : "unreadable");
        return r != PICK_FAILED && (r != PICK_CHOSEN || f != nullptr);
    }
    const char *dest = !strcmp(method, "openRomPicker") ? "picked.z64"
                     : !strcmp(method, "openGexPicker") ? "picked-gex.z64"
                     : !strcmp(method, "openGoldfingerPicker") ? "picked-goldfinger.z64"
                     : !strcmp(method, "openTndPicker") ? "picked-tnd.z64"
                     : !strcmp(method, "openMirrorPicker") ? "picked-mirror.z64"
                     : !strcmp(method, "openMarioPicker") ? "picked-mario.z64" : nullptr;
    if (!dest) return false;
#ifdef _WIN32
    std::wstring file;
    if (!strcmp(dest, "picked.z64")) {
        // the main picker: ROMs, zips of them, the XBLA copy, the CE updater
        std::vector<std::wstring> files;
        if (pcChooseFiles(L"ROMs, zips, the XBLA copy, the CE updater\0*.z64;*.v64;*.n64;*.zip;*.7z\0All files (the Xbox 360 package has no extension)\0*.*\0",
                          L"Choose ROMs, a .zip of them, your GoldenEye XBLA copy or the CE updater", &files) != PICK_CHOSEN) {
            return false;
        }
        std::vector<std::string> narrow;
        for (const std::wstring &f : files) narrow.push_back(pcNarrow(f));
        pcMainPick(narrow);
        return true;
    } else if (pcChooseFile(L"N64 ROMs (*.z64;*.v64;*.n64)\0*.z64;*.v64;*.n64\0All files\0*.*\0", L"Choose the ROM", &file) != PICK_CHOSEN) {
        return false;
    }
    char to[MAX_PATH * 2];
    snprintf(to, sizeof(to), "%s", fsFullPath(dest));
    wchar_t wto[MAX_PATH * 2];
    MultiByteToWideChar(CP_UTF8, 0, to, -1, wto, MAX_PATH * 2);
    const bool ok = CopyFileW(file.c_str(), wto, FALSE) != 0;
    sysLogPrintf(ok ? 0 : 1, "launcher: picked a file for %s (%s)", dest, ok ? "copied" : "copy failed");
    return ok;
#else
    std::string file;
    if (!strcmp(dest, "picked.z64")) {
        // the main picker: ROMs, zips of them, the XBLA copy, the CE updater
        std::vector<std::string> files;
        if (pcChooseFiles("Choose ROMs, a .zip of them, your GoldenEye XBLA copy or the CE updater", "", &files) != PICK_CHOSEN) {
            return false;
        }
        pcMainPick(files);
        return true;
    } else if (pcChooseFile("Choose the ROM", "*.z64 *.v64 *.n64", &file) != PICK_CHOSEN) {
        return false;
    }
    std::error_code ec;
    std::filesystem::copy_file(file, fsFullPath(dest), std::filesystem::copy_options::overwrite_existing, ec);
    sysLogPrintf(ec ? 1 : 0, "launcher: picked a file for %s (%s)", dest, ec ? "copy failed" : "copied");
    return !ec;
#endif
}

void pcReportCleanExit(void);         // pc_reports.cpp
extern "C" void gevrLogClose(void);   // port/src/system.c
#ifndef GEVR_IOS
void pcInstanceMarkRestart(void);     // pc_instance.cpp
#endif

/* The Quest restarts its activity into the launcher; the PC runs itself again. */
void pcRestartSelf(void)
{
    pcReportCleanExit();   // before the new run looks for this one's marker (MainActivity.restartToLauncher)
    gevrLogClose();        // and before it rotates gevr.log to gevr.prev.log
#ifndef GEVR_IOS
    pcInstanceMarkRestart();   // the new run waits for this one's folder lock (pc_instance.cpp)
#endif
#ifdef _WIN32
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(nullptr, GetCommandLineW(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#else
    // the same command line again (/proc/self/cmdline), started before this one exits
    std::string cmdline;
    if (FILE *f = fopen("/proc/self/cmdline", "rb")) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) cmdline.append(buf, n);
        fclose(f);
    }
    std::vector<char *> argv;
    for (size_t i = 0; i < cmdline.size(); i += strlen(&cmdline[i]) + 1) argv.push_back(&cmdline[i]);
    argv.push_back(nullptr);
    pid_t pid;
#ifndef GEVR_IOS   // an iOS app cannot start itself: it closes, and the player opens it again
    // The exe by its path, not /proc/self/exe: after an update that is the
    // old file, moved to NAME.old and deleted, and it started the old version
    // again (Linux update test, 2026-11-09)
    char self[4096];
    const ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    std::string path = n > 0 ? std::string(self, (size_t)n) : std::string("/proc/self/exe");
    const std::string deleted = " (deleted)";
    if (path.size() > deleted.size() && path.compare(path.size() - deleted.size(), deleted.size(), deleted) == 0)
        path.resize(path.size() - deleted.size());
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".old") == 0) path.resize(path.size() - 4);
    if (argv.size() > 1) posix_spawn(&pid, path.c_str(), nullptr, nullptr, argv.data(), environ);
#endif
#endif
    exit(0);
}

void pcQuitApp(void)
{
    pcReportCleanExit();
    gevrLogClose();
    exit(0);
}
