// The update check's offer at the title (vr_menus.cpp gevrUpdateOfferTick,
// gevrTitleNoticesTick, gevrTitleNoticeDraw's GEVR_NOTICE_UPDATE page,
// gevrUpdateWaiting), cut from vr_menus.cpp by test_update_offer.py and driven
// here with a fake updater: the notice comes up once a run when the check says
// "available" (never while it checks, never when up to date, never in a run
// Restart Game began), OK sends Options' "update" and shows its progress, Cancel
// or closing the panel lets it be for the run, and the file select's Options dot
// is up while an update waits. One scenario a run (argv[1]): the cut code's
// statics are a run's, as the game's are.
#include "imgui/imgui.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

typedef unsigned int Uint32;

static void check(bool ok, const char *what)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}

/* UPDATE_STATUS */

// the fake updater (gevrUpdaterStatus / gevrUpdaterCommand: Java, or pc_updater.cpp)
static UpdateStatus s_status;
static std::vector<std::string> s_commands;
static UpdateStatus gevrUpdaterStatus() { return s_status; }
static void gevrUpdaterCommand(const char *cmd) { s_commands.push_back(cmd); }
static Uint32 s_now = 1000;
static Uint32 SDL_GetTicks() { return s_now; }
static void vr_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
}
static const char *s_resume = "";
static const char *gevrResumeWhere(void) { return s_resume; }

// the panel (input.c): open or not, and how often the title opened it
static int s_panelOpen, s_panelOpened;
static int gevrNativePauseOpen(void) { return s_panelOpen; }
static void gevrNativePauseOpenPanel(void) { s_panelOpen = 1; s_panelOpened++; }
static void gevrSaveCheckTick() {}
static void gevrSyncSaveCheckDone() {}
static void gevrHouseDecline(const char *) {}
static void gevrPhotoFilesClosed() {}

// what the page drew: its words and its buttons; a button named in s_press is pressed
static std::vector<std::string> s_texts, s_buttons;
static std::string s_press;
static bool testButton(const char *label, const ImVec2 &size = ImVec2(0, 0))
{
    s_buttons.push_back(label);
    ImGui::Button(label, size);
    return s_press == label;
}
static void testTextV(const char *fmt, va_list ap)
{
    char buf[512];
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    s_texts.push_back(buf);
    ImGui::TextUnformatted(buf);
}
static void testText(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    testTextV(fmt, ap);
    va_end(ap);
}
static void testTextColored(const ImVec4 &, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    testTextV(fmt, ap);
    va_end(ap);
}
static void gevrTooltip(const char *) {}

/* NOTICES */

/* UPDATE_LINE */

/* the notice page as gevrTitleNoticeDraw draws it: 1 still up, 0 answered */
static int testNoticeDraw()
{
    const ImVec4 gold(0.88f, 0.69f, 0.25f, 1.0f), good(0.5f, 0.9f, 0.5f, 1.0f), bad(0.95f, 0.5f, 0.4f, 1.0f);
    const unsigned first = gevrNoticeFirst();
    bool done = false;
    const ImVec2 size(220, 52);
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
    if (false) {
    /* UPDATE_PAGE */
    } else {
        done = true;
    }
    ImGui::PopTextWrapPos();
    if (!done) return 1;
    s_notices &= ~first;
    if (!s_notices) s_noticeOpened = false;
    return s_notices ? 1 : 0;
}

/* a frame of the panel showing the notice; press: the button pressed in it */
static int frame(const char *press)
{
    s_texts.clear();
    s_buttons.clear();
    s_press = press ? press : "";
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(900, 600));
    ImGui::Begin("panel");
    const int up = testNoticeDraw();
    ImGui::End();
    ImGui::Render();
    return up;
}

static bool drew(const std::vector<std::string> &list, const char *what)
{
    for (const std::string &s : list)
        if (s.find(what) != std::string::npos) return true;
    return false;
}

/* the title's frames: time on, the title's tick */
static void ticks(int n)
{
    for (int i = 0; i < n; i++) {
        s_now += 100;
        gevrTitleNoticesTick();
    }
}

int main(int argc, char **argv)
{
    const std::string scenario = argc > 1 ? argv[1] : "";
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1000, 700);
    io.IniFilename = nullptr;   // no imgui.ini left in the checkout
    unsigned char *pixels;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);

    if (scenario == "badge") {
        // the Options dot: up while an update is offered or on its way in, never else
        const char *up[] = {"available", "downloading", "permission", "installing"};
        const char *down[] = {"", "idle", "checking", "uptodate", "error"};
        for (const char *s : up) {
            s_status.state = s;
            s_now += 1000;
            char what[96];
            std::snprintf(what, sizeof(what), "the Options dot is up while the updater is %s", s);
            check(gevrUpdateWaiting() == 1, what);
        }
        for (const char *s : down) {
            s_status.state = s;
            s_now += 1000;
            char what[96];
            std::snprintf(what, sizeof(what), "no Options dot while the updater is '%s'", s);
            check(gevrUpdateWaiting() == 0, what);
        }
        std::printf("PASS: update offer (badge): the Options dot follows the updater's state\n");
        return 0;
    }

    // the check under way, then nothing newer: no notice
    s_status.state = "checking";
    s_status.installed = "0.6.6";
    ticks(10);
    check(s_notices == 0 && s_panelOpened == 0, "no notice while the check runs");
    s_status.state = "uptodate";
    ticks(10);
    check(s_notices == 0 && s_panelOpened == 0, "no notice when the game is up to date");
    check(gevrUpdateWaiting() == 0, "no Options dot when the game is up to date");

    // a newer release: the notice, the panel opened for it
    if (scenario == "restarted") s_resume = "options";
    s_status.state = "available";
    s_status.offered = "0.6.7";
    ticks(10);
    check(gevrUpdateWaiting() == 1, "the Options dot is up once an update is offered");
    if (scenario == "restarted") {
        check(s_notices == 0 && s_panelOpened == 0, "a run Restart Game began is not asked again");
        std::printf("PASS: update offer (restarted): no notice in a restarted run, the dot still up\n");
        return 0;
    }
    check(s_notices != 0, "the update check's \"available\" raises the notice at the title");
    check(s_panelOpened == 1 && s_noticeOpened, "the title opens the panel for the update notice, once");
    check(frame(nullptr) == 1, "the update notice stays up unanswered");
    check(drew(s_texts, "UPDATE AVAILABLE") && drew(s_texts, "v0.6.7") && drew(s_texts, "v0.6.6"),
          "the notice names the offered and the installed versions");
    check(drew(s_buttons, "OK") && drew(s_buttons, "Cancel"), "the notice has OK and Cancel");
    for (const std::string &t : s_texts) check(t.find("GoldenEye 007 VR") == std::string::npos, "copy says GoldenEye VR");
    check(s_commands.empty(), "nothing is sent before an answer");

    if (scenario == "cancel") {
        check(frame("Cancel") == 0, "Cancel answers the notice");
        check(s_notices == 0 && !s_noticeOpened, "Cancel takes the notice down");
        check(s_commands.empty(), "Cancel sends the updater nothing");
    } else if (scenario == "closed") {
        // the panel closed with B or Resume: as Cancel
        s_panelOpen = 0;
        ticks(1);
        check(s_notices == 0 && !s_noticeOpened, "the panel closed unanswered lets the notice go");
        check(s_commands.empty(), "closing the panel sends the updater nothing");
    } else if (scenario == "ok") {
        check(frame("OK") == 1, "after OK the notice stays up with the update's progress");
        check(s_commands.size() == 1 && s_commands[0] == "update", "OK sends the updater's update (Options' Update)");
        s_status.state = "downloading";
        s_status.progress = 40;
        s_now += 1000;
        check(frame(nullptr) == 1, "the notice stays up while it downloads");
        check(drew(s_texts, "Downloading v0.6.7... 40%"), "the notice shows the download's progress");
        check(drew(s_buttons, "Close") && !drew(s_buttons, "OK"), "the progress page has Close, no second OK");
        check(gevrUpdateWaiting() == 1, "the Options dot stays up while it downloads");
        s_status.state = "error";
        s_status.message = "Could not reach GitHub.";
        s_now += 1000;
        check(frame(nullptr) == 1 && drew(s_buttons, "Retry##update") && drew(s_texts, "Could not reach GitHub."),
              "a failed download shows its reason and Retry in the notice");
        check(frame("Close") == 0 && s_notices == 0, "Close takes the notice down");
        check(s_commands.size() == 1, "Close sends the updater nothing (the download goes on)");
        s_status.state = "available";
        s_status.message.clear();
    } else {
        check(false, "a scenario: badge, cancel, closed, ok, restarted");
    }
    // asked once a run: the offer still there, the title's frames go on, no second notice
    s_panelOpen = 0;
    ticks(50);
    check(s_notices == 0 && s_panelOpened == 1, "the update notice is asked once a run");
    check(gevrUpdateWaiting() == 1, "the Options dot stays up after the notice is answered");
    ImGui::DestroyContext();
    std::printf("PASS: update offer (%s): asked once at the title, answered, the dot stays while the update waits\n",
                scenario.c_str());
    return 0;
}
