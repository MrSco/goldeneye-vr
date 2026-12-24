// Options (docs/in-game-launcher.md) in the in-game panel at the title
// (gevr_panel_ui.h), at Quest font size, with the real settings table
// (port/src/gevr_settings.c, stubbed by settings_table_stubs.h) and the
// production pages, update line and Send debug log cut from vr_menus.cpp
// (gevrOptionsDraw) by test_options_fit.py: every tab and sub-tab drawn at its
// fullest fits with no scrolling, every label fits its column, the tab rows
// fit, and the bar under the pages stays in the panel, the update line clear
// of Send debug log.
#include "gevr_launcher_ui.h"
#include "gevr_panel_ui.h"
#include "gevr_settings_ui.h"
#include "gevr_romlayout.h"
#include "gevr_modpack.h"   /* the START row's mod campaigns (GEVR_MOD_ID_MAX) */
#include <vector>
#include "gevr_ghosts_ui.h"
#include "gevr_sync.h"   // Play tab: Google Drive sync (stubs: no GEVR_PC here)
/* Play > Sync drawn with its longest state: linked, a pack on its way, a device
 * name, and five saves set aside, as a build with the Google client shows it */
static int s_testDriveWaiting;   // the sign-in instead: the code and the QR code
static int gevrTestSyncDrive(GevrSyncDriveInfo *out)
{
    memset(out, 0, sizeof(*out));
    if (s_testDriveWaiting) {
        out->state = GEVR_SYNC_DRIVE_WAITING;
        snprintf(out->url, sizeof(out->url), "https://www.google.com/device");
        snprintf(out->code, sizeof(out->code), "WXYZ-WXYZ");
        return out->state;
    }
    out->state = GEVR_SYNC_DRIVE_LINKED;
    out->syncing = 1;
    snprintf(out->account, sizeof(out->account), "a.rather.long.address.for.a.player@gmail.com");
    snprintf(out->status, sizeof(out->status), "Sync: 12 settings from your other devices");
    return out->state;
}
static int gevrTestSyncProgress(float *done, char *buf, int size)
{
    *done = 0.4f;
    snprintf(buf, (size_t)size, "Sync: downloading ge007-bean-community-edition");
    return 1;
}
static int gevrTestSyncSavesAside(char (*names)[96], int max)
{
    int n = 0;
    for (; n < 5 && n < max; n++) snprintf(names[n], 96, "eeprom-hack-mario.bin.before-sync-2026112%d-201400", n);
    return n;
}
/* Play > Sync on an Apple build signed for iCloud: the Off / iCloud / Google Drive
 * choice above Drive's page (the last sweep) */
#include "gevr_icloud.h"
extern "C" int VrICloudSync, VrICloudPacks;   // gevr_settings.c
static int s_testICloud;
#define gevrSyncDrive gevrTestSyncDrive
#define gevrSyncProgress gevrTestSyncProgress
#define gevrSyncSavesAside gevrTestSyncSavesAside
#include "gevr_sync_ui.h"
#include "imgui/imgui_internal.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "settings_table_stubs.h"
#include "settings_fit.h"

static void check(bool ok, const char *what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}

// what the cut code reads from vr_menus.cpp
struct UpdateStatus { std::string state, offered, message, installed; int progress = -1; bool testBuilds = false; };
static UpdateStatus upd;
static void gevrUpdaterCommand(const char *) {}
static UpdateStatus gevrUpdaterStatus() { return upd; }   // the update line's and the pages' own polls
typedef unsigned Uint32;   // SDL's, in the pages' signature
static Uint32 SDL_GetTicks() { static Uint32 t; return t += 300; }   // the update line polls each frame
static void gevrDebugLogAsk() {}
#define GEVR_RESUME_OPTIONS "options"
#define GEVR_RESUME_ROM "rom"   // Options > Mods' Base ROM row (drawn, measured)
static void vr_log(const char *, ...) {}
static void gevrRestartTo(const char *) {}
static bool s_testRestart = true;   // a choice only a fresh boot applies: Restart now, the bar's fullest
static void gevrCampaignRow(Uint32, const ImVec4 &, const ImVec4 &) {}   // Options' Mods tab: the campaign
static int VrUnlockAll = 1;
static int customPages;
static bool s_modPicking;
static void gevrFileListDraw() {}   // the Quest 1's file list, over the page
static struct { bool busy; } s_modsView;
static void gevrHackLibrary(const ImVec4 &, const ImVec4 &, const ImVec4 &) {}
static void gevrHapticsPage(const ImVec4 &, const ImVec4 &, const ImVec4 &) { customPages++; }
/* SPECTATE */   // Controls > Spectating: the real page, from vr_menus.cpp
static void gevrModsPage(unsigned, const ImVec4 &, const ImVec4 &, const ImVec4 &) { customPages++; }
// Play's LiveSplit row at its fullest: on, the longest address, the longest status
int VrLiveSplit = 1;
char VrLiveSplitHost[64] = "speedrun-pc.example.local";
static const char *gevrLiveSplitStatus(void) { return "No LiveSplit server at speedrun-pc.example.local (LiveSplit: Control > Start TCP Server)"; }
static int gevrLiveSplitConnected(void) { return 0; }
// and its Apple Watch row: on, the longest status (gevr_companion.c)
int VrWatchCompanion = 1;
static const char *gevrCompanionStatus(void) { return "Looking for the iPhone app"; }
// the Ghosts tab (gevr_ghosts_ui.h) at its fullest: a page of the board with the
// longest names the Friends service allows, your run ranked and refused, a
// downloaded run raced with the setting off, and a message that wraps
static void gevrGhostsPage(const ImVec4 &gold, const ImVec4 &good, const ImVec4 &bad) {
    static const char *const missions[] = { "Surface II", "Dam" };
    static GevrGhostsView v;
    v.missions = missions; v.missionCount = 2; v.difficulty = 1; v.plays = 2;
    v.haveBest = true; v.bestTime60 = 59 * 3600 + 59 * 60 + 59; v.bestFlags = 0x09; v.bestRank = 100; v.bestUnranked = true;
    v.racing = std::string(32, 'W') + " (GE-7K3QX2), 1:02:03.05"; v.racingOther = true; v.raceOn = false;
    v.state = GEVR_GHOSTS_LOADED;
    v.rows.clear();
    for (int i = 0; i < 100; i++) {
        GevrGhostRow r;
        r.id = i; r.time60 = 216000 + i; r.flags = (i & 1) | (i % 4 == 0 ? 0x200 : i % 4 == 1 ? 0x400 : i % 4 == 2 ? 0x600 : 0); r.code = "7K3QX2";
        r.name = std::string(32, 'W');
        r.mine = i == 1; r.racing = i == 2;
        v.rows.push_back(r);
    }
    v.page = 0;
    v.message = "Uploaded 60 runs: 58 on the boards. Friends is still signing in; try again in a moment, and a little more.";
    v.messageBad = true;
    gevrGhostsPageDraw(v, gold, good, bad);
}
/* CHEATS */

static GevrLauncherTabs launcherTabs;   // gevrOptionsDraw's (its static, made this)
static float pageBottom, pageLimit, pageRight, pageLimitX, pageWidth;
static float barBottom, barLimit, updRight, debugLeft;
static int pageTab = -1, pageSub = -1;
/* OPTIONS_DRAW */
static GevrPanelUi panelUi;
static void frame() {
    ImGui::NewFrame();
    GevrPanelView v;   // the title (vr_pause_menu.cpp): Options, no mission to leave
    v.menus = true;
    snprintf(v.session, sizeof(v.session), "Options");
    v.drawOptions = gevrOptionsDraw;
    pageTab = pageSub = -1;
    gevrDrawPanelWindow(v, panelUi);
    ImGui::Render();
}
static int sweep(const char *state) {
    const GevrSettingsApi api = gevrSettingsLive();
    int pages = 0;
    for (int tab = 0; tab < GEVR_LTAB_COUNT; tab++) {
        if (!gevrLauncherTabVisible(tab) || tab == GEVR_LTAB_ONLINE) continue;   // Online is the game's folder
        const int subs = gevrLauncherSubCount(tab);
        const int count = subs > 0 ? subs : 1;
        for (int si = 0; si < count; si++) {
            const int sub = subs > 0 ? gevrLauncherSubId(tab, si) : -1;
            launcherTabs.open(tab, sub);
            frame(); frame(); frame();
            check(launcherTabs.top == tab && (sub < 0 || launcherTabs.sub[tab] == sub), "each tab and sub-tab opens");
            char bar[200];
            std::snprintf(bar, sizeof(bar), "%s: the bar under %s stays in the panel's Options (bottom %.0f, limit %.0f)",
                          state, gevrLauncherTabName(tab), barBottom, barLimit);
            check(barBottom > 0 && barBottom <= barLimit, bar);
            std::snprintf(bar, sizeof(bar), "%s: the update line ends before Send debug log (%.0f, %.0f)", state, updRight, debugLeft);
            check(updRight <= debugLeft, bar);
            if ((tab == GEVR_LTAB_CONTROLS && sub == GEVR_LSUB_HAPTICS) || tab == GEVR_LTAB_MODS)
                continue;   // their own pages (the haptics box, test_launcher_mods)
            pages++;
            char what[160];
            std::snprintf(what, sizeof(what), "%s: %s%s%s fits without scrolling (content %.0f, page %.0f)", state, gevrLauncherTabName(tab),
                          sub >= 0 ? " > " : "", sub >= 0 ? gevrLauncherSubNameById(tab, sub) : "", pageBottom, pageLimit);
            check(pageTab == tab && pageSub == sub, "the page drawn is the tab's");
            // nor scrolls inside (v0.5.4 put the rules in a scrolling child that fit the page)
            for (ImGuiWindow *w : ImGui::GetCurrentContext()->Windows)
                if (w->WasActive && w->ScrollMax.y > 0.5f) {
                    std::fprintf(stderr, "%s scrolls by %.1f on %s (content %.0f, page %.0f)\n", w->Name,
                                 w->ScrollMax.y, what, pageBottom, pageLimit);
                    check(false, "no part of a page scrolls");
                }
            check(pageBottom <= pageLimit, what);
            std::snprintf(what, sizeof(what), "%s: %s%s%s fits the width", state, gevrLauncherTabName(tab), sub >= 0 ? " > " : "",
                          sub >= 0 ? gevrLauncherSubNameById(tab, sub) : "");
            check(pageRight <= pageLimitX + 1, what);
            // the table's labels fit their column (gevrSettingsSection's split)
            int section = -1;
            if (tab == GEVR_LTAB_PLAY && sub == GEVR_LSUB_PLAY_MAIN) section = GEVR_LSEC_PLAY;
            else if (tab == GEVR_LTAB_CONTROLS && sub == GEVR_LSUB_HANDS) section = GEVR_LSEC_HANDS;
            else if (tab == GEVR_LTAB_CONTROLS && sub == GEVR_LSUB_GESTURES) section = GEVR_LSEC_GESTURES;
            else if (tab == GEVR_LTAB_CONTROLS && sub == GEVR_LSUB_THROWING) section = GEVR_LSEC_THROWING;
            else if (tab == GEVR_LTAB_CONTROLS && sub == GEVR_LSUB_LOOK) section = GEVR_LSEC_LOOK;
            else if (tab == GEVR_LTAB_COMFORT_DISPLAY && sub == GEVR_LSUB_GRAPHICS) section = GEVR_LSEC_GRAPHICS;
            else if (tab == GEVR_LTAB_COMFORT_DISPLAY && sub == GEVR_LSUB_MR) section = GEVR_LSEC_MR;
            else if (tab == GEVR_LTAB_COMFORT_DISPLAY) section = GEVR_LSEC_COMFORT_DISPLAY;
            else if (tab == GEVR_LTAB_GAME && sub == GEVR_LSUB_GAME_RULES) section = GEVR_LSEC_RULES;
            else if (tab == GEVR_LTAB_GAME && sub == GEVR_LSUB_ALLY) section = GEVR_LSEC_ALLY;
            if (section >= 0) settingsFitControls(api, section, GEVR_SET_LAUNCHER, pageWidth, state);
        }
    }
    return pages;
}

int main() {
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr; io.DisplaySize = ImVec2(1280, 960); io.DeltaTime = 1.f / 72; io.FontGlobalScale = 2.2f;
    ImGui::StyleColorsDark(); ImGui::GetStyle().ScaleAllSizes(2.2f); ImGui::GetStyle().WindowRounding = 0;
    unsigned char *px; int w, h; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);

    // every row there is: ragdolls with dismemberment, body slots, the ally,
    // motion throw and force pull; an update to offer; Bean's 120 Hz warning
    VrRagdolls = VrDismemberment = 1; VrBodySlots = 1; VrAlly = 1;
    VrMotionThrowing = VrForcePull = 1; s_bean = 1; VrRefreshRate = 120; VrSpaceWarp = 0;
    s_hmdClass = GEVR_HMD_QUEST3;   // the Quest 3's Auto values, the widest ("Auto (16x)")
    upd.state = "available"; upd.offered = "0.5.15-test.99";
    upd.message = "Notes: a long line about what the update brings, longer than the row it shares with Update.";
    int pages = 0;
    // flat screen with third person's camera; stereo (third person greyed: "Flat screen only");
    // diorama with dollhouse ceiling cutoff (all Diorama sub-rows visible)
    VrPlayMode = 0; VrThirdPerson = 1; VrMixedReality = 0;
    pages += sweep("flat, third person");
    VrFlatDiorama = 1;
    pages += sweep("flat, the Diorama");
    VrFlatDiorama = 0;
    VrPlayMode = 1; VrMixedReality = 0;
    pages += sweep("stereo");
    VrPlayMode = 1; VrMixedReality = 2; VrMrDioramaRoofCut = 1;
    pages += sweep("diorama, dollhouse");
    VrMixedReality = 0;
    // online: a co-op host (the live rules), a deathmatch joiner (the host's, greyed with their reason)
    VrPlayMode = 0; s_net = 1; s_host = 1; s_coop = 1;
    pages += sweep("co-op host");
    s_host = 0; s_coop = 0; s_netSpeed = 4;
    pages += sweep("deathmatch joiner");
    // an Apple build signed for iCloud: Play > Sync asks which sync first (Drive linked, its fullest)
    s_net = 0; s_testICloud = 1;
    pages += sweep("Apple, iCloud or Google Drive");
    s_testDriveWaiting = 1;
    pages += sweep("Apple, signing in to Google Drive");
    // 13 a state (Game > Cheats went, 2026-12-15): Comfort & display > Graphics and Mixed reality keep General and Graphics uncrowded,
    // Play > Sync (Google Drive) joined Play's sub-tabs, Controls > Spectating (docs/spectator.md)
    check(pages == 8 * 13, "every settings page, Ghosts and Sync, in eight states");   // 13: Game > Cheats went (the game's Cheat Options)
    // the update line's other long states stop before Send debug log too
    for (const char *state : {"error", "installing", ""}) {
        upd.state = state;
        upd.message = std::string("Could not reach the update server; check the headset's connection and try ") + state +
                      " again in a while, a line far longer than the room beside Send debug log.";
        frame(); frame();
        char what[160];
        std::snprintf(what, sizeof(what), "the update line (%s) ends before Send debug log (%.0f, %.0f)", state, updRight, debugLeft);
        check(updRight <= debugLeft, what);
    }
    // both tab rows fit without shrinking
    ImGuiContext &g = *ImGui::GetCurrentContext();
    int bars = 0;
    for (int t = 0; t < g.TabBars.GetMapSize(); t++)
        if (ImGuiTabBar *bar = g.TabBars.TryGetMapData(t)) {
            bars++;
            check(bar->WidthAllTabsIdeal <= bar->BarRect.GetWidth() + 1, "a tab row's names fit without shrinking");
        }
    check(bars >= 3, "the top row and the Controls and Rules rows were drawn");
    ImGui::DestroyContext();
    std::printf("PASS: options fit: %d pages (flat, stereo, co-op host, joiner, Apple), their controls and reasons, "
                "the tab rows, the update line and Send debug log fit the panel at Quest font size\n", pages);
}
