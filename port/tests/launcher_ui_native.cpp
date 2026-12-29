#include "gevr_launcher_ui.h"
#include "gevr_file_list_ui.h"
#include "imgui/imgui_internal.h"
#include <cstdio>
#include <vector>
#include <cstdlib>
#include <filesystem>
#include <fstream>
static int selected = 20, disabledRow = -1;
static std::vector<std::pair<int, ImVec2>> visible;
static ImVec2 combo;
static const char *nameAt(int n) {
    static char names[64][16];
    std::snprintf(names[n], 16, "Choice %02d", n);
    return names[n];
}
static void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}
static void frame() {
    visible.clear();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(800, 600));
    ImGui::Begin("Test", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::SetNextItemWidth(240);
    combo = ImGui::GetCursorScreenPos();
    combo.x += 120;
    combo.y += ImGui::GetFrameHeight() / 2;
    gevrNamedCombo("choice", 64, nameAt, &selected, true, [](int n) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImRect clip = ImGui::GetCurrentWindow()->ClipRect;
        p.x += 50;
        p.y += ImGui::GetTextLineHeight() / 2;
        if (p.y > clip.Min.y + 2 && p.y < clip.Max.y - 2)
            visible.emplace_back(n, p);
        return n == disabledRow;
    });
    ImGui::End();
    ImGui::Render();
}
static void click(ImVec2 p) {
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(p.x, p.y);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMouseButtonEvent(0, false);
    frame();
    frame();
}
static void openCombo() {
    click(combo);
    frame();
    frame();
    check(visible.size() > 3, "combo popup visible");
}
static void reset() {
    ImGui::DestroyContext();
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    unsigned char *pixels;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    selected = 20;
    disabledRow = -1;
    frame();
    frame();
}
static GevrLauncherSession session;
static bool romReady = false, romError = false, romOpen = false, debugClicked = false;
static ImVec2 romHeader, debugButton, tabButtons[GEVR_LTAB_COUNT], subButtons[8];
static int activeTab = -1, activeSub = -1;
static GevrLauncherTabs tabs;
static ImVec2 tabCentre(ImGuiTabBar *b, int i) {
    if (!b || i >= b->Tabs.Size) return ImVec2(-1000, -1000);
    return ImVec2(b->BarRect.Min.x + b->Tabs[i].Offset + b->Tabs[i].Width * .5f, (b->BarRect.Min.y + b->BarRect.Max.y) * .5f);
}
static void settingsFrame() {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    debugClicked = gevrLauncherDebugButton(session);
    debugButton = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()).GetCenter();
    romOpen = gevrLauncherRomHeader(session, romReady, romError, "ROM###rom");
    romHeader = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()).GetCenter();
    if (romOpen) {
        gevrLauncherBeginRomDetails();
        ImGui::TextUnformatted("Choose a ROM or fix the selection error.");
        ImGui::EndChild();
    }
    gevrLauncherTabRows(tabs, [&](int tab, int sub) {
        activeTab = tab;
        activeSub = sub;
        // inside a sub-tab the open bar is the sub-tab row
        if (sub >= 0)
            for (int i = 0; i < gevrLauncherSubCount(tab); i++)
                subButtons[i] = tabCentre(ImGui::GetCurrentContext()->CurrentTabBar, i);
        gevrLauncherBeginPage("settings-page", gevrLauncherFooterHeight());
        ImGui::TextUnformatted("Settings content");
        ImGui::EndChild();
    });
    for (int i = 0; i < GEVR_LTAB_COUNT; ++i)
        tabButtons[i] = tabCentre(ImGui::GetCurrentContext()->TabBars.GetByKey(ImGui::GetID("launcher-tabs")), i);
    ImGui::Button("START", ImVec2(-1, ImGui::GetFrameHeight() * 1.6f));
    check(ImGui::GetItemRectMax().y <= ImGui::GetIO().DisplaySize.y - 4,
          "tabbed launcher keeps START visible");
    ImGui::End();
    ImGui::Render();
}
static bool settingsClick(ImVec2 p) {
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(p.x, p.y); settingsFrame();
    io.AddMouseButtonEvent(0, true); settingsFrame();
    io.AddMouseButtonEvent(0, false); settingsFrame();
    const bool clicked = debugClicked;
    settingsFrame();
    return clicked;
}
static void settingsChecks() {
    reset();
    ImGui::GetIO().DisplaySize = ImVec2(1280, 960);
    ImGui::GetIO().FontGlobalScale = 2.2f;
    ImGui::GetStyle().ScaleAllSizes(2.2f);
    settingsFrame(); settingsFrame();
    check(romOpen, "missing ROM expands the section");
    check(!settingsClick(debugButton), "locked debug button ignores clicks");
    session.updateDebugCombo(false, false);
    session.updateDebugCombo(true, false);
    session.updateDebugCombo(false, true);
    check(!session.debugUnlocked, "separate stick clicks cannot unlock debug");
    session.updateDebugCombo(true, true);
    session.updateDebugCombo(false, false);
    check(session.debugUnlocked && settingsClick(debugButton), "both stick clicks unlock for this session");
    romReady = true; settingsFrame();
    check(!romOpen, "successful ROM validation collapses the section");
    settingsClick(romHeader); check(romOpen, "valid ROM can be manually expanded");
    session.romSelectionFinished(); settingsFrame();
    check(!romOpen, "selecting another valid ROM collapses an expanded section");
    settingsClick(romHeader); settingsClick(romHeader);
    check(!romOpen, "valid ROM can be manually collapsed");
    romError = true; settingsFrame(); check(romOpen, "selection error reopens a valid ROM section");
    romError = false; settingsFrame(); check(!romOpen, "cleared ROM error collapses the section");
    for (int tab : {1, 2, 3, 4, 5, 0}) {
        settingsClick(tabButtons[tab]);
        check(activeTab == tab && tabs.top == tab, "each top tab can be selected with the pointer");
    }
    settingsClick(tabButtons[GEVR_LTAB_CONTROLS]);
    check(activeSub == GEVR_LSUB_HANDS, "Controls opens on Hands in VR");
    settingsClick(subButtons[2]); // Throwing is visible index 2 in VR (Hands, Gestures, Throwing, Haptics, Look)
    check(activeTab == GEVR_LTAB_CONTROLS && activeSub == GEVR_LSUB_THROWING, "a sub-tab can be selected with the pointer");
    settingsClick(tabButtons[GEVR_LTAB_GAME]);
    check(activeSub == GEVR_LSUB_GAME_RULES, "Game keeps its own sub-tab");
    settingsClick(tabButtons[GEVR_LTAB_CONTROLS]);
    check(activeSub == GEVR_LSUB_THROWING, "Controls remembers its sub-tab");
    tabs.open(GEVR_LTAB_GAME, GEVR_LSUB_ALLY);
    for (int i = 0; i < 4; i++) settingsFrame();   // a tab, then its sub-tab: a frame each
    check(activeTab == GEVR_LTAB_GAME && activeSub == GEVR_LSUB_ALLY, "the launcher can bring up a tab and sub-tab (a friend's invite)");
    tabs.open(GEVR_LTAB_ONLINE, GEVR_LSUB_JOIN);
    for (int i = 0; i < 4; i++) settingsFrame();
    check(activeTab == GEVR_LTAB_ONLINE && activeSub == GEVR_LSUB_JOIN, "deep link lands on Online > Join");
    tabs.open(GEVR_LTAB_PLAY, GEVR_LSUB_PLAY_GHOSTS);
    for (int i = 0; i < 4; i++) settingsFrame();
    check(activeTab == GEVR_LTAB_PLAY && activeSub == GEVR_LSUB_PLAY_GHOSTS, "deep link lands on Play > Ghosts");

    // Visibility table checks across all contexts: PC flat, PC VR, Quest, Mobile, iOS, tvOS
    /* Spectating (docs/spectator.md) is last on every platform's Controls: watching is everyone's */
    check(gevrLauncherSubCount(GEVR_LTAB_CONTROLS, GEVR_CTX_PC_FLAT) == 4 &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 0, GEVR_CTX_PC_FLAT) == GEVR_LSUB_KBM &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 1, GEVR_CTX_PC_FLAT) == GEVR_LSUB_GAMEPAD &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 2, GEVR_CTX_PC_FLAT) == GEVR_LSUB_LOOK &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 3, GEVR_CTX_PC_FLAT) == GEVR_LSUB_SPECTATE,
          "PC flat Controls shows Keyboard & mouse, Gamepad, Look, Spectating");
    check(gevrLauncherSubCount(GEVR_LTAB_CONTROLS, GEVR_CTX_APPLE_TV) == 3 &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 0, GEVR_CTX_APPLE_TV) == GEVR_LSUB_GAMEPAD &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 1, GEVR_CTX_APPLE_TV) == GEVR_LSUB_LOOK &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 2, GEVR_CTX_APPLE_TV) == GEVR_LSUB_SPECTATE,
          "Apple TV Controls hides Keyboard & mouse");
    check(gevrLauncherSubCount(GEVR_LTAB_CONTROLS, GEVR_CTX_QUEST) == 6 &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 0, GEVR_CTX_QUEST) == GEVR_LSUB_HANDS &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 4, GEVR_CTX_QUEST) == GEVR_LSUB_LOOK &&
          gevrLauncherSubId(GEVR_LTAB_CONTROLS, 5, GEVR_CTX_QUEST) == GEVR_LSUB_SPECTATE,
          "Quest/PC VR Controls shows Hands, Gestures, Throwing, Haptics, Look, Spectating");
    check(gevrLauncherSubCount(GEVR_LTAB_CONTROLS, GEVR_CTX_PC_VR) == 6, "PC VR matches Quest Controls sub-tabs");
    check(gevrLauncherSubCount(GEVR_LTAB_PLAY, GEVR_CTX_PC_FLAT) == 3, "Play has General, Ghosts and Sync sub-tabs");
    check(gevrLauncherSubCount(GEVR_LTAB_COMFORT_DISPLAY, GEVR_CTX_PC_FLAT) == 2 &&
          gevrLauncherSubCount(GEVR_LTAB_COMFORT_DISPLAY, GEVR_CTX_QUEST) == 3 &&
          gevrLauncherSubId(GEVR_LTAB_COMFORT_DISPLAY, 1, GEVR_CTX_QUEST) == GEVR_LSUB_GRAPHICS &&
          gevrLauncherSubId(GEVR_LTAB_COMFORT_DISPLAY, 2, GEVR_CTX_QUEST) == GEVR_LSUB_MR,
          "Comfort & display has General and Graphics in both flat and VR");
    session = GevrLauncherSession{};
    session.updateDebugCombo(true, true);
    check(!session.debugUnlocked, "returning to launcher relocks and requires a fresh combo");
    settingsFrame(); check(!settingsClick(debugButton), "new session debug button is disabled");
    session.updateDebugCombo(false, false); session.updateDebugCombo(true, true);
    check(session.debugUnlocked, "fresh combo unlocks the next launcher session");
}
/* Options > Mods' Base ROM row (gevrBaseRomRow): its Change... restarts at Add your ROM, as
 * v0.5.34's ROM details offered with a good ROM; not during an online game */
static bool baseRomFrame(bool canChange, ImVec2 *at) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(800, 600));
    ImGui::Begin("Mods", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    const bool change = gevrBaseRomRow(ImVec4(1, 1, 0, 1), "GoldenEye 007 (USA)", canChange);
    *at = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    ImGui::End();
    ImGui::Render();
    return change;
}
static void testBaseRomRow() {
    for (bool canChange : {true, false}) {
        reset();
        auto &io = ImGui::GetIO();
        ImVec2 at;
        baseRomFrame(canChange, &at);
        check(at.x > 0 && at.y > 0, "the Base ROM row has a Change... button");
        io.AddMousePosEvent(at.x, at.y);
        bool chosen = baseRomFrame(canChange, &at);
        io.AddMouseButtonEvent(0, true);
        chosen |= baseRomFrame(canChange, &at);
        io.AddMouseButtonEvent(0, false);
        chosen |= baseRomFrame(canChange, &at);
        chosen |= baseRomFrame(canChange, &at);
        check(chosen == canChange, canChange ? "Base ROM's Change... is chosen with a click" : "no Change... during an online game");
    }
}

/* Options' page (gevrLauncherBeginPage) and the bar the caller draws under it: a pad
 * focused inside the page moves down out of it to Restart now (the headset's pad
 * couldn't, 2026-12-11; its B closes the whole panel, so a child can't be left by B) */
static bool restartFocused;
static void pageNavFrame(bool focusInPage) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Options", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    gevrLauncherBeginPage("options-page", ImGui::GetFrameHeightWithSpacing() * 2);
    ImGui::Button("Page row 1");
    if (focusInPage) ImGui::SetKeyboardFocusHere();
    ImGui::Button("Page row 2");
    ImGui::EndChild();
    ImGui::Button("Restart now");
    restartFocused = ImGui::IsItemFocused();
    ImGui::End();
    ImGui::Render();
}
static void testPageNavDown() {
    reset();
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(-1000, -1000);
    pageNavFrame(true);
    pageNavFrame(false);
    pageNavFrame(false);
    check(!restartFocused, "focus starts in the page");
    for (int i = 0; i < 4 && !restartFocused; i++) {
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown, true);
        pageNavFrame(false);
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
        pageNavFrame(false);
        pageNavFrame(false);
    }
    check(restartFocused, "a pad moves down out of a page to the bar under it (Options' Restart now)");
}
/* ImGui's own B closes an open popup or combo inside NewFrame, before the panel's code
 * runs: the panel's B (vr_pause_menu.cpp) must go by the frame before, or that one B
 * closes the popup and the whole panel with it (test_launcher_ui.py checks it does) */
static void testCancelInsideNewFrame() {
    reset();
    openCombo();
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(-1000, -1000);
    frame();
    const bool before = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight, true);
    ImGui::NewFrame();
    const bool after = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    ImGui::EndFrame();
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight, false);
    frame();
    check(before && !after, "B closes a popup inside NewFrame (so a panel must remember the frame before)");
}

// The game's own file list (gevr_file_list_ui.h: the Quest 1, issue #403, and PC VR) over a real folder, with a pad
static GevrFileList files;
static std::string chosenFile;
static int fileAnswer;
static void filesFrame(int access) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::Button("Under it");
    const int r = gevrFileListModal(files, access, &chosenFile);
    if (r != GEVR_FILES_NONE) {
        check(fileAnswer == GEVR_FILES_NONE, "the file list answers once");
        fileAnswer = r;
    }
    ImGui::End();
    ImGui::Render();
}
static int filesPress(ImGuiKey key, int access = GEVR_STORAGE_READ) {
    fileAnswer = GEVR_FILES_NONE;
    filesFrame(access); filesFrame(access);
    ImGui::GetIO().AddKeyEvent(key, true); filesFrame(access); filesFrame(access);
    ImGui::GetIO().AddKeyEvent(key, false); filesFrame(access); filesFrame(access);
    return fileAnswer;
}
static void fileListChecks() {
    namespace fs = std::filesystem;
    const fs::path top = fs::temp_directory_path() / "gevr-file-list-test";
    fs::remove_all(top);
    fs::create_directories(top / "Download" / "roms");
    auto put = [&](const char *name, size_t n) { std::ofstream(top / name, std::ios::binary) << std::string(n, 'x'); };
    put("Download/notes.txt", 10);
    put("Download/Bond #1.z64", 3 << 20);
    put("Download/.hidden", 1);
    put("Download/photo.png", 2);
    put("Download/A5C3", 2);       // the Xbox 360 package has no ending
    put("Download/roms/a.zip", 5);
    const std::string root = top.generic_string();
    reset();
    ImGui::GetIO().DisplaySize = ImVec2(1280, 960);

    // opened with the laser, then the stick: it starts at the files, never on Cancel
    files.begin("openRomPicker", root, root + "/Download");
    filesPress(ImGuiKey_GamepadDpadDown);
    check(filesPress(ImGuiKey_GamepadFaceDown) != GEVR_FILES_CANCELLED, "the stick starts at the files");
    if (files.shown) filesPress(ImGuiKey_GamepadFaceRight);
    files.begun = false;

    filesPress(ImGuiKey_GamepadDpadDown);   // the pad already at work, as on Choose ROM file...
    files.begin("openRomPicker", root, root + "/Download");
    check(filesPress(ImGuiKey_GamepadFaceDown, GEVR_STORAGE_ASK) == GEVR_FILES_ALLOW, "without access, A asks for it");
    check(files.shown, "the list stays up while the headset asks");
    // some of the files (a Steam Frame without the access): they are listed, and the rest asked for under them
    filesFrame(GEVR_STORAGE_SOME); filesFrame(GEVR_STORAGE_SOME);
    check(files.entries.size() == 3, "what can be read is listed");
    {
        auto onAllow = [] {
            for (ImGuiWindow *w : GImGui->Windows) if (GImGui->NavId == w->GetID("Allow access...")) return true;
            return false;
        };
        for (int i = 0; i < 8 && !onAllow(); i++) filesPress(ImGuiKey_GamepadDpadDown, GEVR_STORAGE_SOME);
        check(onAllow() && filesPress(ImGuiKey_GamepadFaceDown, GEVR_STORAGE_SOME) == GEVR_FILES_ALLOW && files.shown,
              "with some of the files, the stick reaches the question under them");
        files.go(root + "/Download");
        for (int i = 0; i < 8; i++) filesPress(ImGuiKey_GamepadDpadUp, GEVR_STORAGE_READ);
    }
    filesFrame(GEVR_STORAGE_READ); filesFrame(GEVR_STORAGE_READ);
    check(files.entries.size() == 3 && files.entries[0].name == "roms" && files.entries[0].folder
          && files.entries[1].name == "A5C3" && files.entries[2].name == "Bond #1.z64" && files.entries[2].size == 3 << 20,
          "allowed: folders, then what a ROM pick reads, by name");
    // up, roms/, the package, the ROM: down three times from the first row
    filesPress(ImGuiKey_GamepadDpadDown);
    check(filesPress(ImGuiKey_GamepadFaceDown) == GEVR_FILES_NONE && files.dir == root + "/Download/roms", "A opens a folder");
    check(filesPress(ImGuiKey_GamepadFaceDown) == GEVR_FILES_NONE && files.dir == root + "/Download", "the first row goes up");
    filesPress(ImGuiKey_GamepadDpadDown);
    filesPress(ImGuiKey_GamepadDpadDown);
    filesPress(ImGuiKey_GamepadDpadDown);
    check(filesPress(ImGuiKey_GamepadFaceDown) == GEVR_FILES_PICKED && chosenFile == root + "/Download/Bond #1.z64",
          "A on a file picks it");
    check(!files.shown, "a pick closes the list");

    // a file copied in while it is up appears by itself; the top folder has no way up; B cancels
    files.begin("openModPicker", root, root + "/Download");
    filesPress(ImGuiKey_GamepadFaceDown);   // up
    check(files.dir == root && files.entries.size() == 1, "up to the top");
    put("late.zip", 7);
    for (int i = 0; i < 90; i++) filesFrame(GEVR_STORAGE_READ);
    check(files.entries.size() == 2, "a file copied in shows up within a second or so");
    filesPress(ImGuiKey_GamepadFaceDown);   // Download/ again: the first row, for the top has no "up"
    check(files.dir == root + "/Download", "nothing above the top folder");
    check(filesPress(ImGuiKey_GamepadFaceRight) == GEVR_FILES_CANCELLED && !files.shown, "B cancels, once");
    files.begin("openRomPicker", root, root);
    check(files.dir == root + "/Download", "the next pick opens where the last one was");
    filesPress(ImGuiKey_GamepadFaceRight);
    // a photo's list: pictures alone (any case), and folders to look in; the next pick lists all again
    put("Download/Me.JPG", 9);
    put("Download/me", 9);
    files.begin("openPhotoPicker", root, root + "/Download");
    filesFrame(GEVR_STORAGE_READ); filesFrame(GEVR_STORAGE_READ);
    check(files.entries.size() == 3 && files.entries[0].folder && files.entries[1].name == "Me.JPG"
          && files.entries[2].name == "photo.png" && files.title == "Choose a picture of your face", "a photo's list holds pictures");
    files.all = true;
    files.listedAt = -1;
    filesFrame(GEVR_STORAGE_READ);
    check(files.entries.size() == 7, "All files lists the rest, none hidden");
    filesPress(ImGuiKey_GamepadFaceRight);
    files.begin("openGexPicker", root, root);
    filesFrame(GEVR_STORAGE_READ); filesFrame(GEVR_STORAGE_READ);
    check(!files.all && files.entries.size() == 2 && files.entries[1].name == "Bond #1.z64" && files.title == "Choose a file",
          "the next pick has its own filter");
    filesPress(ImGuiKey_GamepadFaceRight);

    // the Steam Frame (#445): no system window to offer, so right of Cancel is All files
    const std::string label = files.systemLabel;
    files.systemLabel.clear();
    files.begin("openGexPicker", root, root + "/Download/roms");
    files.go(root + "/Download/roms");
    filesPress(ImGuiKey_GamepadDpadDown);   // past "up", the one row: Cancel
    filesPress(ImGuiKey_GamepadDpadRight);
    check(filesPress(ImGuiKey_GamepadFaceDown) == GEVR_FILES_NONE && files.all && files.shown, "no window of the system's is offered");
    filesPress(ImGuiKey_GamepadFaceRight);
    files.systemLabel = label;

    // a folder gone (a stick pulled out): said, and the next pick opens where a first one does
    fs::create_directories(top / "stick");
    put("stick/a.z64", 1);
    files.begin("openRomPicker", root, root);
    files.go(root + "/stick");
    filesFrame(GEVR_STORAGE_READ); filesFrame(GEVR_STORAGE_READ);
    check(files.readable && files.entries.size() == 1, "a stick's folder");
    fs::remove_all(root + "/stick");
    files.listedAt = -1;
    files.listEvery = 0;
    filesFrame(GEVR_STORAGE_READ);
    check(!files.readable && files.entries.empty() && files.listEvery >= 1.0, "gone: can't be read, and is not tried each frame");
    filesPress(ImGuiKey_GamepadFaceRight);
    files.begin("openRomPicker", root, root + "/Download");
    check(files.dir == root + "/Download", "the next pick is not sent back there");
    filesFrame(GEVR_STORAGE_READ);
    filesPress(ImGuiKey_GamepadFaceRight);

    // a PC: no top folder, its places instead; up from a drive or a place's folder ends there
    GevrFileList pc;
    pc.places = { { "Downloads", root + "/Download" }, { "C:", "C:/" } };
    pc.begin("openRomPicker", "", root + "/Download");
    check(pc.dir == root + "/Download" && pc.wantOpen, "a PC's list opens on Downloads");
    const char *const ups[][2] = { { "C:/Users/A", "C:/Users" }, { "C:/Users", "C:/" }, { "C:/", "" }, { "/home/a", "/home" },
                                   { "/home", "/" }, { "/", "" }, { "", "" } };
    for (const auto &u : ups) {
        pc.dir = u[0];
        check(pc.above() == u[1], "up, folder by folder, to the places");
    }
    check(GevrFileList::join("C:/", "a") == "C:/a" && GevrFileList::join("/", "a") == "/a" && GevrFileList::join("/b", "a") == "/b/a",
          "a path under a drive has one slash");
    files = pc;
    files.go("");
    filesFrame(GEVR_STORAGE_READ); filesFrame(GEVR_STORAGE_READ);
    check(files.entries.size() == 2 && files.entries[0].name == "Downloads", "the places, in their order");
    filesPress(ImGuiKey_GamepadFaceDown);
    check(files.dir == root + "/Download" && files.entries.size() == 4, "a place opens its folder");
    filesPress(ImGuiKey_GamepadFaceRight);
    fs::remove_all(top);
}

int main() {
    ImGui::CreateContext();
    for (int which = 0; which < 3; which++) {
        reset();
        openCombo();
        auto row = visible[which == 0 ? 0 : which == 1 ? visible.size() / 2 : visible.size() - 1];
        click(row.second);
        check(selected == row.first, "top/middle/bottom laser choice selects directly");
    }
    reset();
    openCombo();
    auto row = visible[0];
    disabledRow = row.first;
    click(row.second);
    check(selected == 20, "disabled row cannot be selected");
    check(!visible.empty(), "disabled click retains popup");
    // Hovering another visible row cannot keep recentering the selected row.
    auto other = visible.back();
    float y = visible.front().second.y;
    ImGui::GetIO().AddMousePosEvent(other.second.x, other.second.y);
    for (int i = 0; i < 12; i++)
        frame();
    check(std::fabs(visible.front().second.y - y) < .1f, "hover does not scroll the popup");
    reset();
    openCombo();
    auto &io = ImGui::GetIO();
    io.AddMousePosEvent(-1000, -1000);
    frame();
    // Stick navigation selects the next row and Enter/A confirms it.
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, true);
    frame();
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
    frame();
    frame();
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, true);
    frame();
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, false);
    frame();
    frame();
    check(selected == 21, "stick navigation and confirmation");
    GevrPointerOwner owner;
    check(owner.update(true, .5f, .5f, false, false), "moving laser takes ownership");
    check(!owner.update(true, .5f, .5f, false, true), "stick takes ownership");
    bool pointer = owner.update(true, .5f, .5f, true, false);
    check(pointer && !gevrGamepadActivate(pointer, false, true), "same-frame trigger is mouse only");
    check(!owner.update(false, 0, 0, true, false) && gevrGamepadActivate(false, false, true),
          "off-panel trigger can activate navigation");
    // Fixed footer under four maximum-length names and many long body messages.
    reset();
    ImGui::GetIO().FontGlobalScale=2.2f;
    ImGui::GetStyle().ScaleAllSizes(2.2f);
    for (int height : {360, 600, 960}) {
        auto &footerIo = ImGui::GetIO();
        footerIo.DisplaySize = ImVec2(1280, float(height));
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(footerIo.DisplaySize);
        ImGui::Begin("Footer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
        ImGui::Dummy(ImVec2(0,ImGui::GetTextLineHeight()*3));
        ImGui::TextUnformatted("ONLINE MULTIPLAYER");
        gevrLauncherBeginBody("body");
        for (int i = 0; i < 4; i++)
            ImGui::TextUnformatted("abcdefghijklmnopqrstuvwx Character Team Ready 99999ms");
        for (int i = 0; i < 30; i++)
            ImGui::TextWrapped("Very long connection message with more details than the available launcher width "
                               "allows in one row. Repeat this to exceed the body's height.");
        ImGui::EndChild();
        ImGui::Separator();
        gevrLauncherStatus("Very long status with\nseveral\nlines that must occupy one fixed footer row even when a "
                           "connection error includes\nnewlines.");
        ImGui::Button("Launch", ImVec2(0, ImGui::GetFrameHeight() * 1.5f));
        check(ImGui::GetItemRectMax().y <= height - 4, "footer button remains on screen");
        ImGui::TextUnformatted("Point and pull trigger to select");
        check(ImGui::GetItemRectMax().y <= height - 4, "outer help line remains on screen");
        ImGui::End();
        ImGui::Render();
    }
    settingsChecks();
    testBaseRomRow();
    testPageNavDown();
    testCancelInsideNewFrame();
    fileListChecks();
    ImGui::DestroyContext();
    std::puts("PASS: launcher UI (combo clicks/navigation, pointer routing, footer bounds, settings tabs, "
              "ROM collapse/error recovery, the tab rows and sub-tabs, debug combo and session reset, a pad out of a "
              "page to Restart now, B closing a popup first, the game's own file list)");
}
