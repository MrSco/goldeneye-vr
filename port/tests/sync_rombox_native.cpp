// Add your ROM's sync box (gevr_sync_ui.h gevrSyncRomBox) with the bundled ImGui at the
// headset's font scale: a fresh device's Link Google Drive starts the sign-in, its code
// fits the screen, and once linked the box's Restart now is the restart that brings the
// ROM down (a start syncs); a start that synced has no restart; a build without Google
// shows nothing. test_sync_rombox.py builds it.
#include <cstdio>
#include <cstring>
#include "gevr_sync.h"   // the builds without the native services' stand-ins, replaced below
static int s_state = GEVR_SYNC_DRIVE_UNLINKED, s_syncing = 0, s_links = 0;
static int testSyncDrive(GevrSyncDriveInfo *out)
{
    memset(out, 0, sizeof(*out));
    out->state = s_state;
    out->syncing = s_syncing;
    if (s_state == GEVR_SYNC_DRIVE_WAITING) {
        snprintf(out->url, sizeof(out->url), "https://www.google.com/device");
        snprintf(out->code, sizeof(out->code), "WXYZ-WXYZ");
    }
    if (s_state == GEVR_SYNC_DRIVE_LINKED) snprintf(out->account, sizeof(out->account), "player@example.com");
    return s_state;
}
static void testSyncDriveLink(void) { s_links++; s_state = GEVR_SYNC_DRIVE_STARTING; }
#define gevrSyncDrive testSyncDrive
#define gevrSyncDriveLink testSyncDriveLink
#include "gevr_sync_ui.h"
#include "imgui/imgui_internal.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

static ImVec2 s_last;        // the last item the box drew: its button, when it ends on one
static float s_height;       // how tall the box was
static bool s_drew;

static bool boxFrame()
{
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(1280, 960));
    ImGui::Begin("Add your ROM", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    const float top = ImGui::GetCursorPosY();
    const bool restart = gevrSyncRomBox(ImVec4(1, .8f, .2f, 1), ImVec4(1, .4f, .4f, 1));
    s_height = ImGui::GetCursorPosY() - top;
    s_drew = s_height > 0;
    s_last = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
                    (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2);
    ImGui::End();
    ImGui::Render();
    return restart;
}

/* a click on the box's last item; whether any frame of it asked for the restart */
static bool clickLast()
{
    auto &io = ImGui::GetIO();
    bool restart = boxFrame();
    io.AddMousePosEvent(s_last.x, s_last.y);
    restart |= boxFrame();
    io.AddMouseButtonEvent(0, true);
    restart |= boxFrame();
    io.AddMouseButtonEvent(0, false);
    restart |= boxFrame();
    io.AddMousePosEvent(-1000, -1000);
    restart |= boxFrame();
    return restart;
}

int main()
{
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 960);
    io.DeltaTime = 1.0f / 60;
    io.FontGlobalScale = 2.2f;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(2.2f);
    unsigned char *px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);

    // a fresh device: Link Google Drive starts the sign-in
    check(!clickLast() && s_links == 1, "Add your ROM's Link Google Drive starts the sign-in");
    // the code to enter (and the QR code) fits under the ROM box: the screen is 960 high
    s_state = GEVR_SYNC_DRIVE_WAITING;
    boxFrame();
    boxFrame();
    check(s_drew && s_height < 420, "the sign-in's code and QR code fit the screen under the ROM box");
    // linked, this start not synced yet: Restart now brings the ROM
    s_state = GEVR_SYNC_DRIVE_LINKED;
    s_syncing = 0;
    check(clickLast(), "linked: Restart now restarts, the start that syncs brings the ROM");
    // a start that synced: the ROM comes by itself, no restart
    s_syncing = 1;
    check(!clickLast(), "a start that synced has nothing to restart for");
    // no Google client (and no iCloud): the box draws nothing
    s_state = GEVR_SYNC_DRIVE_NONE;
    boxFrame();
    check(!s_drew, "a build without Google Drive shows no sync on Add your ROM");
    ImGui::DestroyContext();
    std::puts("PASS: Add your ROM's sync (sign-in, the restart that brings the ROM, none without Drive)");
    return 0;
}
