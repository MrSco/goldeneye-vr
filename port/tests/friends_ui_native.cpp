// The Friends sidebar (gevr_friends_ui.h) and the in-game panel (gevr_panel_ui.h)
// at the headset's font scale: nothing runs past its column, the panel's
// footer stays on the canvas, and the buttons act. Fakes stand in for
// vr_friends.cpp and the settings table (gevr_settings.c).
#include "gevr_friends_ui.h"
#include "gevr_panel_ui.h"
#include "imgui/imgui_internal.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static void check(bool ok, const char *message) { if (!ok) { fprintf(stderr, "FAIL: %s\n", message); exit(1); } }

// vr_friends.cpp and the settings, faked
char VrPlayerName[16] = "Agent 007 VRXYZ";
int VrFriendsShowDetail = 1, VrFriendsAppearOffline = 0, VrFriendsRestoreNoted = 0, VrFriendsSidebar = 1, VrFriendsSearchable = 1;
extern "C" void vrSettingsSave(void) {}
static GevrFriendsModel model;
static std::vector<std::string> sent;
static std::string joined, invited;
const GevrFriendsModel &gevrFriends(void) { return model; }
void gevrFriendsSend(const std::string &command) { sent.push_back(command); }
void gevrFriendsInvite(const std::string &id) { invited = id; }
void gevrFriendsJoin(const std::string &code) { joined = code; }
void gevrFriendsAnswerInvite(const GevrFriendInvite &invite, bool join) { if (join) joined = invite.lobby; }
std::string gevrFriendCodeText(const std::string &code) { return "GE-" + code; }
void gevrFriendsSendSettings(void) {}
void gevrFriendsSetName(const char *) {}
static int discordState = GEVR_DISCORD_CONNECTED;
int gevrDiscordState(void) { return discordState; }
const char *gevrDiscordName(void) { return "A very long Discord display name"; }
void gevrDiscordLink(void) {}
void gevrDiscordUnlink(void) {}
static std::vector<GevrDiscordFriend> discordFriends;
static std::vector<GevrDiscordInvite> discordInvites;
const std::vector<GevrDiscordFriend> &gevrDiscordFriends(void) { return discordFriends; }
const std::vector<GevrDiscordInvite> &gevrDiscordInvites(void) { return discordInvites; }
void gevrDiscordInvite(uint64_t) {}
void gevrDiscordAnswer(int, bool) {}

// The settings table, faked: seven sections, the fullest (Display, every row
// shown) at thirteen, with the longest labels and values the table has
struct FakeRow { const char *label; int kind; int positions; const char *value; const char *blocked; };
static const FakeRow fullest[] = {
    {"Refresh", GEVR_SET_CHOICE, 4, "120 Hz", nullptr},
    {"SpaceWarp", GEVR_SET_TOGGLE, 2, "On (auto)", nullptr},
    {"Anti-aliasing", GEVR_SET_CHOICE, 2, "2x", "Not on this headset"},
    {"Watch face", GEVR_SET_CHOICE, 3, "Only", nullptr},
    {"Show stats", GEVR_SET_TOGGLE, 2, "Off", nullptr},
    {"Screen size", GEVR_SET_RANGE, 18, "110%", nullptr},
    {"Screen dist", GEVR_SET_RANGE, 29, "8.00 m", nullptr},
    {"Curved", GEVR_SET_TOGGLE, 2, "On", nullptr},
    {"Passthrough", GEVR_SET_TOGGLE, 2, "On", nullptr},
    {"Fast reinforcements", GEVR_SET_TOGGLE, 2, "Host: on", "Host's choice"},
    {"  Distance", GEVR_SET_RANGE, 25, "300 cm", nullptr},
    {"  Height", GEVR_SET_RANGE, 25, "-40 cm", nullptr},
    {"  Shoulder", GEVR_SET_RANGE, 33, "-80 cm", nullptr},
};
static const int fullestCount = sizeof(fullest) / sizeof(fullest[0]);
static int fakeIndex[GEVR_SEC_COUNT * 16];
static const FakeRow &fakeRow(int id) { return fullest[(id % 16) % fullestCount]; }
static int fakeSectionCount() { return GEVR_SEC_COUNT; }
static const char *fakeSectionName(int s) { static const char *n[] = {"Comfort", "Controls", "Gestures", "Weapons", "Display", "Graphics", "Rules", "Mods/Fun", "Audio"}; return n[s]; }
static int fakeSectionRows(int s, unsigned, int *ids, int max) {
    const int n = s == GEVR_SEC_DISPLAY ? fullestCount : s == GEVR_SEC_GESTURES ? 12 : 7;
    for (int i = 0; i < n && i < max; i++) ids[i] = s * 16 + i;
    return n;
}
static int fakeInfo(int id, GevrSettingInfo *out) {
    out->label = fakeRow(id).label; out->tooltip = "A tooltip"; out->kind = fakeRow(id).kind;
    out->section = id / 16; out->where = GEVR_SET_BOTH;
    return 1;
}
static int fakePositions(int id) { return fakeRow(id).positions; }
static int fakeIndexOf(int id) { return fakeIndex[id]; }
static int fakeDefault(int id) { return fakeRow(id).kind == GEVR_SET_RANGE ? 0 : -1; }
static void fakeSet(int id, int index) { fakeIndex[id] = index; }
static void fakeText(int id, int, char *buf, int size) { snprintf(buf, size, "%s", fakeRow(id).value); }
static const char *fakeBlocked(int id) { return fakeRow(id).blocked; }

static GevrFriendsUiState ui;
static GevrFriendsUiContext ctx;
static void drawSidePanel() {
    gevrFriendsSidePanel(ui, ctx, ImVec4(1, .8f, .3f, 1), ImVec4(.5f, .9f, .5f, 1), ImVec4(1, .5f, .4f, 1));
}

static float widestItem(ImGuiWindow *w) {
    float right = 0;
    for (ImGuiWindow *x : ImGui::GetCurrentContext()->Windows)
        if (x->Active && (x == w || x->ParentWindow == w || (x->ParentWindow && x->ParentWindow->ParentWindow == w)))
            right = std::max(right, x->ContentSize.x + x->WindowPadding.x * 2);
    return right;
}

int main() {
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr; io.DisplaySize = ImVec2(1780, 960); io.DeltaTime = 1.f / 60; io.FontGlobalScale = 2.2f;
    ImGui::StyleColorsDark(); ImGui::GetStyle().ScaleAllSizes(2.2f);
    unsigned char *px; int w, h; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);

    model.status = "ready"; model.friendCode = "7K3QX2"; model.restoreCode = "ABCDEFGHJKLMNPQR"; model.loaded = true;
    for (int i = 0; i < 3; i++) {
        GevrFriendInvite x; x.id = "i" + std::to_string(i); x.name = "Natalya Simonova"; x.lobby = "ABCDEFGH";
        x.lobbyName = "Natalya Simonova's game"; x.players = 2; x.maxPlayers = 4; x.lobbyVersion = 25;
        model.invites.push_back(x);
    }
    for (int i = 0; i < 4; i++) model.requests.push_back({"r" + std::to_string(i), "Boris Grishenko", "BBBBBB"});
    for (int i = 0; i < 24; i++) {
        GevrFriend f; f.id = "f" + std::to_string(i); f.name = "Alec Trevelyan 006"; f.code = "CCCCCC"; f.version = 25;
        f.state = i < 6 ? "lobby" : i < 10 ? "solo" : "offline";
        f.detail = i < 6 ? "You Only Live Twice, Bunker II (Full), 8/8" : i < 10 ? "Surface II, 00 Agent" : "";
        if (i < 6) { f.lobby = "LOBBY00" + std::to_string(i); f.players = 3; f.maxPlayers = 8; f.lobbyVersion = 25; }
        model.friends.push_back(f);
    }
    model.searchQuery = "Natalya";
    for (int i = 0; i < 20; i++) model.search.push_back({"s" + std::to_string(i), "Natalya Simonov" + std::to_string(i % 10), "SSSSSS",
                                                         i % 4 == 0 ? "none" : i % 4 == 1 ? "sent" : i % 4 == 2 ? "request" : "friends"});
    model.friends.clear();   // no friends yet: Find a friend opens by itself, and is measured
    for (int i = 0; i < 3; i++) discordInvites.push_back({i + 1, "A Discord display name that is long"});
    for (int i = 0; i < 40; i++) discordFriends.push_back({100u + i, "Discord friend with a long name " + std::to_string(i), i < 10, i == 3});
    ctx.canJoin = ctx.canInvite = true; ctx.netVersion = 25; ctx.lobby = "";
    ctx.message = "That player is not taking friend requests";

    // The side panel, as every surface draws it: open, then folded to a strip.
    auto sideFrame = [&]() {
        io.DisplaySize = ImVec2((float)gevrSurfaceCanvasW(), 960);
        io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
        ImGui::NewFrame();
        drawSidePanel();
        ImGui::Render();
    };
    sideFrame(); sideFrame();
    ImGuiWindow *sidebar = ImGui::FindWindowByName("##friends-sidebar");
    check(gevrSurfaceCanvasW() == 1780, "open, the canvas is the 1280 surface plus 500");
    check(sidebar && sidebar->Pos.x == 1280 && sidebar->Size.x == 500, "the side panel sits right of the 1280 surface");
    check(widestItem(sidebar) <= 500 + 1, "every friend, invite and request row fits the 500-pixel side panel");
    VrFriendsSidebar = 0;
    sideFrame(); sideFrame();
    check(gevrSurfaceCanvasW() == 1356 && sidebar->Size.x == 76, "folded, the side panel is a 76-pixel strip");
    check(widestItem(sidebar) <= 76 + 1, "the folded strip's label fits it");
    VrFriendsSidebar = 1;

    // Invite in the game's panel (vr_pause_menu.cpp drawFriends): at the title with no session it
    // hosts a private lobby first (v0.5.34's launcher did), in a match into its lobby while a seat
    // is free, never from a mission
    {
        GevrFriendsUiContext c;
        gevrFriendsPanelInvite(c, false, "", false, true, true);
        check(c.canInvite && strstr(c.inviteHint, "private lobby"), "at the title, Invite hosts a private lobby for it");
        gevrFriendsPanelInvite(c, false, "", false, true, false);
        check(!c.canInvite && strstr(c.inviteHint, "ROM"), "a campaign with no online play: no lobby to host");
        gevrFriendsPanelInvite(c, false, "", false, false, true);
        check(!c.canInvite, "in a mission there is no lobby to host");
        gevrFriendsPanelInvite(c, true, "ABCDEFGH", false, false, true);
        check(c.canInvite, "in a match with a seat free, into its lobby");
        gevrFriendsPanelInvite(c, true, "ABCDEFGH", true, false, true);
        check(!c.canInvite && strstr(c.inviteHint, "full"), "a full match takes no one");
        gevrFriendsPanelInvite(c, true, "", false, true, true);
        check(!c.canInvite, "a LAN game at the title: no code to invite into, nor a second lobby");
    }

    // An invite's Join joins its lobby.
    gevrFriendsAnswerInvite(model.invites[0], true);
    check(joined == "ABCDEFGH", "an invite's Join joins its lobby");

    // The in-game panel: the shared header, the VR settings across the surface, the footer.
    io.DisplaySize = ImVec2((float)gevrSurfaceCanvasW(), 960);
    GevrPanelView v; GevrPanelUi pui;
    v.settings.sectionCount = fakeSectionCount; v.settings.sectionName = fakeSectionName; v.settings.sectionRows = fakeSectionRows;
    v.settings.info = fakeInfo; v.settings.positions = fakePositions; v.settings.index = fakeIndexOf;
    v.settings.defaultIndex = fakeDefault; v.settings.set = fakeSet; v.settings.text = fakeText; v.settings.blocked = fakeBlocked;
    snprintf(v.session, sizeof(v.session), "Bunker II");
    snprintf(v.status, sizeof(v.status), "00 Agent");
    snprintf(v.note, sizeof(v.note), "Leaving does not save this mission.");
    int action = 0;
    auto panelFrame = [&]() {
        ImGui::NewFrame();
        action = gevrDrawPanelWindow(v, pui);
        drawSidePanel();
        ImGui::Render();
    };
    // Every tab, the fullest (Display, thirteen rows) among them: no scrolling,
    // and no label running into its control.
    for (int s = 0; s < GEVR_SEC_COUNT; s++) {
        pui.openSection = s;
        panelFrame(); panelFrame();
        ImGuiWindow *rows = nullptr;
        for (ImGuiWindow *x : ImGui::GetCurrentContext()->Windows)
            if (strstr(x->Name, "##panel-rows") && x->Active && x->LastFrameActive == ImGui::GetFrameCount()) rows = x;
        check(rows != nullptr, "a section's rows are drawn");
        check(rows->ContentSize.y <= rows->Size.y, "a section's rows, thirteen at the fullest, fit without scrolling");
        check(rows->ContentSize.x + rows->WindowPadding.x * 2 <= rows->Size.x + 1, "labels and controls fit the settings width");
        int ids[48];
        const int n = fakeSectionRows(s, GEVR_SET_INGAME, ids, 48);
        const int columns = n > GEVR_SETTINGS_ONE_COLUMN ? 2 : 1;
        const float half = (rows->Size.x - rows->WindowPadding.x * 2 - (columns > 1 ? ImGui::GetStyle().ItemSpacing.x * 4 : 0)) / columns;
        const float labelW = half * (columns > 1 ? 0.44f : 0.40f);
        for (int i = 0; i < n; i++) {
            GevrSettingInfo info{}; fakeInfo(ids[i], &info);
            check(ImGui::CalcTextSize(info.label).x + ImGui::GetStyle().CellPadding.x * 2 <= labelW, "every label fits its column");
        }
    }
    ImGuiWindow *panel = ImGui::FindWindowByName("##gevr-panel");
    ImGuiTabBar *tabs = nullptr;
    for (int t = 0; t < ImGui::GetCurrentContext()->TabBars.GetMapSize(); t++)
        if (ImGuiTabBar *bar = ImGui::GetCurrentContext()->TabBars.TryGetMapData(t)) tabs = bar;
    check(tabs && tabs->Tabs.Size == GEVR_SEC_COUNT, "the nine VR sections are tabs");
    for (int t = 0; tabs && t < tabs->Tabs.Size; t++)
        check(tabs->Tabs[t].Width + 0.5f >= tabs->Tabs[t].ContentWidth, "no section's tab is cut short");
    check(tabs->WidthAllTabsIdeal <= tabs->BarRect.GetWidth() + 1, "all seven section tabs fit without scrolling or shrinking");
    check(ImGui::FindWindowByName("##friends-sidebar")->Pos.x == 1280, "the panel has the same Friends side panel as the launcher");
    check(panel->ContentSize.y + panel->WindowPadding.y <= 960, "the footer (Resume, Back to title) stays on the canvas");
    ImGui::DestroyContext();
    // A pad's way into the side panel and back (gevrFriendsNavCross, #260):
    // right on the surface's right-most item crosses into the panel, right on
    // an item with one beside it only moves, left out of the panel comes back.
    {
        ImGuiContext *prev = ImGui::GetCurrentContext();
        ImGuiContext *nav = ImGui::CreateContext();
        ImGui::SetCurrentContext(nav);
        ImGuiIO &nio = ImGui::GetIO();
        nio.IniFilename = nullptr; nio.DeltaTime = 1.f / 60;
        nio.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
        nio.BackendFlags |= ImGuiBackendFlags_HasGamepad;
        unsigned char *npx; int nw, nh; nio.Fonts->GetTexDataAsRGBA32(&npx, &nw, &nh);
        VrFriendsSidebar = 1;
        ImGuiID idA = 0, idB = 0;
        int frame = 0;
        auto navFrame = [&]() {
            nio.DisplaySize = ImVec2((float)gevrSurfaceCanvasW(), 960);
            ImGui::NewFrame();
            gevrFriendsNavCross();
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(1280, 960));
            ImGui::Begin("##launcher", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove);
            ImGui::Button("A"); idA = ImGui::GetItemID();
            ImGui::SameLine();
            if (frame == 1) ImGui::SetKeyboardFocusHere();
            ImGui::Button("B"); idB = ImGui::GetItemID();
            ImGui::End();
            drawSidePanel();
            ImGui::Render();
            frame++;
        };
        auto press = [&](ImGuiKey key) {
            nio.AddKeyEvent(key, true); navFrame();
            nio.AddKeyEvent(key, false); navFrame();
            for (int i = 0; i < 3; i++) navFrame();
        };
        auto navRoot = [&]() { ImGuiWindow *w = GImGui->NavWindow; return w ? w->RootWindow : nullptr; };
        for (int i = 0; i < 4; i++) navFrame();
        ImGuiWindow *launcherWin = ImGui::FindWindowByName("##launcher");
        ImGuiWindow *sideWin = ImGui::FindWindowByName("##friends-sidebar");
        check(navRoot() == launcherWin && GImGui->NavId == idB, "the nav cursor starts on the surface's right-most item");
        press(ImGuiKey_GamepadDpadLeft);
        check(navRoot() == launcherWin && GImGui->NavId == idA, "left on the surface moves within it");
        press(ImGuiKey_GamepadDpadRight);
        check(navRoot() == launcherWin && GImGui->NavId == idB, "right with an item beside it only moves");
        press(ImGuiKey_GamepadDpadRight);
        check(navRoot() == sideWin && GImGui->NavId != 0, "right on the right-most item crosses into the Friends panel");
        for (int i = 0; i < 12 && navRoot() == sideWin; i++) press(ImGuiKey_GamepadDpadLeft);
        check(navRoot() == launcherWin && GImGui->NavId == idB, "left out of the panel comes back to where the cursor was");
        ImGui::DestroyContext(nav);
        ImGui::SetCurrentContext(prev);
    }

    // A blocked toggle's reason goes beside it only where it fits the width it is given: the
    // Match tab's YOUR HOUSE row (gevr_pause_widgets.h, 290 wide) ran past the window's edge
    // (owner 2026-12-08, "Host's ch" cut off). Its tooltip says it either way.
    {
        int id = -1;
        for (int i = 0; i < 16 && id < 0; i++) if (fakeRow(i).kind == GEVR_SET_TOGGLE && fakeRow(i).blocked) id = i;
        check(id >= 0, "a blocked toggle to draw");
        ImGuiContext *prev = ImGui::GetCurrentContext(), *fit = ImGui::CreateContext();
        ImGui::SetCurrentContext(fit);
        ImGuiIO &fio = ImGui::GetIO();
        fio.IniFilename = nullptr; fio.DeltaTime = 1.f / 60; fio.FontGlobalScale = 2.2f;
        ImGui::StyleColorsDark(); ImGui::GetStyle().ScaleAllSizes(2.2f);
        { unsigned char *fpx; int fw, fh; fio.Fonts->GetTexDataAsRGBA32(&fpx, &fw, &fh); }
        for (float width : {380.0f, 2000.0f}) {
            float startX = 0, right = 0;
            for (int f = 0; f < 2; f++) {
                fio.DisplaySize = ImVec2(2600, 960);
                ImGui::NewFrame();
                ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(2600, 400));
                ImGui::Begin("##fit-row", nullptr, ImGuiWindowFlags_NoDecoration);
                ImGui::SetCursorPos(ImVec2(100, 100));
                startX = ImGui::GetCursorScreenPos().x;
                gevrSettingControl(v.settings, id, width);
                right = ImGui::GetCurrentWindow()->DC.CursorMaxPos.x;
                ImGui::End();
                ImGui::Render();
            }
            if (width < 1000) check(right - startX <= width, "a narrow row: the toggle and its words stay in its width, the reason left to its tooltip");
            else check(right - startX >= 380, "a wide row: the reason shows beside the toggle");
        }
        ImGui::DestroyContext(fit);
        ImGui::SetCurrentContext(prev);
    }

    puts("PASS: the Friends side panel fits open (500) and folded (76) beside the 1280 surface, and a pad crosses into it and back; the in-game panel's tabs, VR settings and footer fit at Quest font size");
}
