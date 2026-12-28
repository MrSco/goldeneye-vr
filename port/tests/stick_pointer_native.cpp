// A pad on the panel, through flat_launcher.cpp itself (whole file, against the fake SDL of
// test_stick_pointer.py): the left stick's crosshair points, clicks, drags and scrolls, and the
// d-pad steps the focus as it did.
#include "imgui.h"
#include "imgui_internal.h"
#include "SDL.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

FakePad g_fakePad;
int g_fakeMouse[3];
SDL_Window *wnd = (SDL_Window *)1;
static int s_capture;
extern "C" int inputIsBindingCapture(void) { return s_capture; }
extern "C" void flatSwapWindow(void) {}
// input.c's: the pad's button, a tap since the panel's last frame too (test_pad_taps.py has those)
extern "C" void inputPanelFrame(void) {}
extern "C" int inputPanelPadButton(SDL_GameController *pad, int button) { return SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button); }
extern "C" int inputPanelKey(int, int held) { return held; }
extern "C" void inputPanelForget(void) {}
void flatLauncherFeedInput(ImGuiIO &io);
void flatLauncherDrawPointer(void);
extern "C" void gevrFeedPauseInput(int opening);
extern "C" bool vr_screen_present_tex2d(unsigned int srcTex, int w, int h);

static int failures;
static void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    failures += !ok;
}

static int s_first, s_second, s_back;
static float s_slider = 1.0f, s_scroll;
static ImVec2 s_secondAt, s_sliderAt, s_listAt;
static ImGuiID s_firstId, s_secondId;

static void frame(bool opening = false)
{
    ImGuiIO &io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    if (opening) gevrFeedPauseInput(1);
    else flatLauncherFeedInput(io);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove);
    if (ImGui::Button("First", ImVec2(200, 60))) s_first++;
    s_firstId = ImGui::GetItemID();
    ImGui::SetItemDefaultFocus();
    if (ImGui::Button("Second", ImVec2(200, 60))) s_second++;
    s_secondId = ImGui::GetItemID();
    s_secondAt = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()).GetCenter();
    ImGui::SetCursorPos(ImVec2(700, 300));
    ImGui::SetNextItemWidth(400);
    ImGui::SliderFloat("##look", &s_slider, 0.5f, 2.0f, "%.1fx");
    s_sliderAt = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()).GetCenter();
    ImGui::SetCursorPos(ImVec2(700, 500));
    ImGui::BeginChild("list", ImVec2(400, 200));
    for (int i = 0; i < 60; i++) ImGui::Text("row %d", i);
    s_scroll = ImGui::GetScrollY();
    ImGui::EndChild();
    s_listAt = ImVec2(900, 600);
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) s_back++;
    ImGui::End();
    flatLauncherDrawPointer();
    ImGui::Render();
}
static void frames(int n) { while (n-- > 0) frame(); }
static void tap(int button)
{
    g_fakePad.button[button] = 1;
    frames(5);
    g_fakePad.button[button] = 0;
    frames(5);
}
static ImVec2 at(void) { return ImGui::GetIO().MousePos; }
static bool crosshair(void) { return ImGui::GetForegroundDrawList()->VtxBuffer.Size > 0; }
static void stick(float x, float y) { g_fakePad.axis[0] = (short)(x * 32767); g_fakePad.axis[1] = (short)(y * 32767); }

// a player's hand: full push while far, easing off near it, let go on it
static bool steerTo(ImVec2 to)
{
    for (int i = 0; i < 60 * 6; i++) {
        const float dx = to.x - at().x, dy = to.y - at().y, d = std::sqrt(dx * dx + dy * dy);
        if (crosshair() && d < 4.0f) break;
        const float push = d > 250.0f ? 1.0f : d > 60.0f ? 0.55f : 0.35f;
        stick(crosshair() ? dx / d * push : 0.35f, crosshair() ? dy / d * push : 0.0f);
        frame();
    }
    stick(0, 0);
    frames(2);
    const float dx = to.x - at().x, dy = to.y - at().y;
    return std::sqrt(dx * dx + dy * dy) < 8.0f;
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 960);
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_RendererHasTextures;
    ImGuiContext &g = *ImGui::GetCurrentContext();
    vr_screen_present_tex2d(1, 1280, 960);   // the canvas is in the window: the mouse maps through it
    frame(true);
    frames(5);

    check(!crosshair(), "a pad at rest: no crosshair");
    tap(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    check(g.NavId == s_secondId && !crosshair(), "the d-pad steps the focus");
    tap(SDL_CONTROLLER_BUTTON_A);
    check(s_second == 1 && s_first == 0, "A chooses the item in focus");
    tap(SDL_CONTROLLER_BUTTON_DPAD_UP);
    check(g.NavId == s_firstId, "and back up");

    stick(0.35f, 0);
    frame();
    check(crosshair() && std::fabs(at().x - 108.0f) < 12.0f && std::fabs(at().y - 38.0f) < 12.0f, "the stick brings the crosshair out on the item in focus");
    const float x0 = at().x;
    frames(10);
    const float nudge = (at().x - x0) / 10.0f;
    check(nudge > 0.5f && nudge < 4.0f, "a slight push moves it a pixel or so a frame");
    stick(1.0f, 0);
    int across = 0;
    while (at().x < 1270.0f && across < 600) frame(), across++;
    check(across > 40 && across < 110, "the whole stick crosses the panel in about a second");
    frames(30);
    check(at().x <= 1280.0f, "and stops at its edge");
    check(g.NavId == s_firstId, "the stick moves no focus");
    stick(0, 0);

    check(steerTo(s_secondAt), "steered onto a button");
    tap(SDL_CONTROLLER_BUTTON_A);
    check(s_second == 2 && s_first == 0, "A clicks what it points at, once, not the item in focus");

    check(steerTo(s_sliderAt), "steered onto a slider");
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 1;
    frames(3);
    const float mid = s_slider;
    stick(0.6f, 0);
    frames(20);
    check(s_slider > mid + 0.1f, "A held drags the slider");
    g_fakePad.button[SDL_CONTROLLER_BUTTON_DPAD_LEFT] = 1;
    frames(3);
    check(crosshair(), "a d-pad press in a drag waits");
    g_fakePad.button[SDL_CONTROLLER_BUTTON_DPAD_LEFT] = 0;
    stick(0, 0);
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 0;
    frames(3);
    const float let = s_slider;
    stick(-0.6f, 0);
    frames(20);
    stick(0, 0);
    check(s_slider == let, "let go, it stays");

    check(steerTo(s_listAt), "steered over a list");
    g_fakePad.axis[3] = 32767;
    frames(40);
    g_fakePad.axis[3] = 0;
    check(s_scroll > 50.0f, "the right stick scrolls it");
    tap(SDL_CONTROLLER_BUTTON_B);
    check(s_back == 1 && crosshair(), "B is B still");

    tap(SDL_CONTROLLER_BUTTON_DPAD_UP);
    check(!crosshair() && g.NavCursorVisible, "the d-pad puts the crosshair away and shows the focus");
    while (g.NavId != s_firstId && failures == 0 && s_back++ < 20) tap(SDL_CONTROLLER_BUTTON_DPAD_UP);
    const int second = s_second;
    tap(SDL_CONTROLLER_BUTTON_A);
    check(s_first == 1 && s_second == second, "and A chooses the item in focus again");

    // an A that chose by the focus, still down as the stick moves, clicks nothing
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 1;
    frames(3);
    steerTo(s_secondAt);
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 0;
    frames(3);
    check(s_second == second, "an A held since before the crosshair clicks nothing");

    g_fakeMouse[0] = 640;
    g_fakeMouse[1] = 480;
    frames(2);
    check(!crosshair() && at().x == 640.0f && at().y == 480.0f, "the mouse, moved, is the pointer");
    stick(0.5f, 0);
    frames(5);
    stick(0, 0);
    check(crosshair(), "and the stick takes it back");

    // a bind being captured takes the pad: no click, and none left over
    s_capture = 1;
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 1;
    frames(5);
    check(!io.MouseDown[0], "a bind capture gets A, not the crosshair");
    s_capture = 0;
    g_fakePad.button[SDL_CONTROLLER_BUTTON_A] = 0;
    frames(8);
    frame(true);
    check(!crosshair(), "opened anew: no crosshair");
    return failures != 0;
}
