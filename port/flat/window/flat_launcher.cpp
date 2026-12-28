/*
 * The Quest launcher (port/vr/vr_menus.cpp) in a flat game's window: the
 * PC's flat game and the Android phone/tablet APK (docs/pc-platforms.md,
 * docs/mobile-platforms.md).
 *
 * The launcher draws itself with ImGui into a texture and hands it to the
 * headset's screen quad (vr_screen_present_tex2d); here that texture goes into
 * the window. Its input on the Quest is the Touch pointer and sticks; here it
 * is the mouse (mapped from the window onto the launcher's canvas; on Android
 * a touch is SDL's mouse), the keyboard (arrows, Return, Escape, Tab) and a
 * pad (its d-pad steps, its left stick points: flat_stick_pointer.h). The file pickers, restart and services are each platform's own
 * (port/pc/pc_launcher.cpp on PC, Java on Android).
 */
#ifdef GEVR_FLAT

#include <cfloat>
#include <cmath>
#include <SDL.h>

#if defined(ANDROID) || defined(GEVR_GLES)   // GLES 3: Android, iOS (ANGLE)
#include <GLES3/gl3.h>
#else
#include "../../fast3d/glad/glad.h"
#endif
#include "../../vr/imgui/imgui.h"
#include "../../vr/imgui/imgui_internal.h"   // the focused item's place
#include "flat_stick_pointer.h"
#include <PR/ultratypes.h>
extern "C" s32 inputIsBindingCapture(void);
extern "C" void inputPanelFrame(void);   // input.c: the panel's own presses
extern "C" s32 inputPanelPadButton(SDL_GameController *pad, s32 button);
extern "C" void inputPanelForget(void);
extern "C" s32 inputPanelKey(s32 scancode, s32 held);
#ifdef GEVR_PC_FLAT
extern "C" s32 videoGetFullscreen(void);
extern "C" void videoSetFullscreen(s32 fs);
extern "C" s32 configSave(const char *fname);
#endif

#ifdef GEVR_PC
#include "../../pc/pc_testinput.h"
extern "C" void pc_write_shot(const char *name, int w, int h);   // flat_render.cpp
#else
/* no test scripts off PC */
static inline int pcTestInputActive(void) { return 0; }
static inline int pcTestInputPadAllowed(s32) { return 1; }
static inline void pcTestInputFrame(s32 *, s32 *, u32 *, s32 *) { }
static inline int pcTestInputPointer(s32 *, s32 *) { return 0; }
static inline int pcTestInputLeftDown(void) { return 0; }
static inline int pcTestInputKey(int) { return 0; }
#endif

extern SDL_Window *wnd;   // flat_window.cpp

/* Where the canvas was last drawn in the window: the mouse maps through it. */
static int s_rectX, s_rectY, s_rectW = 1, s_rectH = 1;
static float s_wheel;
static FlatStickPointer s_stick;   // a pad's crosshair
/* Button presses as they happen: a tap on a touch screen (SDL's mouse on
 * Android) goes down and up between two frames, which a once-a-frame look at
 * the button never sees. ImGui's input queue takes both in order. */
static struct { Uint8 button; bool down; int x, y; } s_clicks[16];
static int s_clickCount;

static int SDLCALL flatLauncherWheelWatch(void *, SDL_Event *e)
{
    if (e->type == SDL_MOUSEWHEEL) {
        s_wheel += (float)e->wheel.y;
#ifdef GEVR_PC_FLAT
    } else if (e->type == SDL_KEYDOWN && !e->key.repeat && !inputIsBindingCapture()
               && e->key.keysym.sym == SDLK_RETURN && (e->key.keysym.mod & KMOD_ALT)) {
        videoSetFullscreen(!videoGetFullscreen());
        configSave("$S/goldeneye.ini");
#endif
    } else if ((e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) && s_clickCount < 16
               && (e->button.button == SDL_BUTTON_LEFT || e->button.button == SDL_BUTTON_RIGHT)) {
        s_clicks[s_clickCount].button = e->button.button;
        s_clicks[s_clickCount].down = e->type == SDL_MOUSEBUTTONDOWN;
        s_clicks[s_clickCount].x = e->button.x;
        s_clicks[s_clickCount].y = e->button.y;
        s_clickCount++;
    }
    return 1;
}

extern "C" void flatSwapWindow(void);   // flat_window.cpp: a swap that survives a new surface

/* Set while the in-game panel is drawn inside the game's frame (flat_render.cpp):
 * the game swaps the window itself. */
bool g_flatPresentNoSwap = false;

/* The launcher's texture (w x h, its canvas) into the window, letterboxed, and shown. */
extern "C" bool vr_screen_present_tex2d(unsigned int srcTex, int w, int h)
{
    static GLuint readFbo;
    int winW = 0, winH = 0;

    if (!wnd || !srcTex || w <= 0 || h <= 0) return false;
    SDL_GL_GetDrawableSize(wnd, &winW, &winH);
    if (winW <= 0 || winH <= 0) return false;
    int dw = winW, dh = (int)((long long)winW * h / w);
    if (dh > winH) {
        dh = winH;
        dw = (int)((long long)winH * w / h);
    }
    const int dx = (winW - dw) / 2, dy = (winH - dh) / 2;
    s_rectX = dx;
    s_rectY = dy;
    s_rectW = dw > 0 ? dw : 1;
    s_rectH = dh > 0 ? dh : 1;

    if (!readFbo) glGenFramebuffers(1, &readFbo);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, srcTex, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, winW, winH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBlitFramebuffer(0, 0, w, h, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
#ifdef GEVR_PC
    if (const char *shot = pcTestInputTakeShot()) {
        pc_write_shot(shot, winW, winH);   // flat_render.cpp
    }
#endif
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (!g_flatPresentNoSwap) flatSwapWindow();
    return true;
}

/*
 * The in-game panel's input (vr_pause_menu.cpp): the launcher's own, the
 * mouse or a finger on the canvas, the keyboard and a pad. The headset's
 * version points the controllers instead (vr_menus.cpp).
 */
void flatLauncherInit(ImGuiIO &io);
void flatLauncherFeedInput(ImGuiIO &io);
static bool s_enterHeldAtOpen = false;   // the Enter (Start) that opened the pause
/* A pad's A or B, or Escape, still held as the window comes back from the game's
 * own screen (Select Character, Select Stage: mpmenu.c): the B that left the
 * screen also closed the window, the A reopened the screen. Not a press until let go. */
static bool s_faceAHeldAtOpen = false, s_faceBHeldAtOpen = false, s_escHeldAtOpen = false;
extern "C" void gevrFeedPauseInput(int opening)
{
    static bool watching = false;
    ImGuiIO &io = ImGui::GetIO();
    if (!watching) {   // the launcher's click queue: a tap's down and up can share a frame
        flatLauncherInit(io);
        watching = true;
    }
    if (opening) {
        s_clickCount = 0;   // presses from before it opened
        inputPanelForget();
        s_stick = FlatStickPointer();
        s_enterHeldAtOpen = true;   // its Enter, still down, would press the focused Resume (5.25 report)
        s_faceAHeldAtOpen = s_faceBHeldAtOpen = s_escHeldAtOpen = true;   // cleared below once up
    }
    flatLauncherFeedInput(io);
}

/* The launcher's canvas is wider than the game's screen when the friends
 * sidebar shows; the headset widens its quad. The window letterboxes anyway. */
extern "C" void vr_screen_set_width_scale(float scale) { (void)scale; }

void flatLauncherInit(ImGuiIO &io)
{
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = false;
    SDL_AddEventWatch(flatLauncherWheelWatch, nullptr);
}

void flatLauncherShutdown(void)
{
    SDL_DelEventWatch(flatLauncherWheelWatch, nullptr);
}

#ifdef GEVR_TVOS
/*
 * The Siri Remote's touch surface (#260): SDL reads it as a stick whose value
 * is the finger's travel from where it landed, back to 0 when it lifts. As a
 * held d-pad past half way, a short swipe did nothing and a long one kept
 * repeating. As tvOS's own menus do, each third of the surface swiped is one
 * step, a d-pad press for one frame and its release on the next.
 */
extern "C" void sysLogPrintf(int level, const char *fmt, ...);
extern "C" void gevrTvRemoteLogPoll(void);   // port/ios/ios_app.m
extern "C" int gevrTvRemoteMenu(int *step, int *select);

struct TvSwipe {
    float anchorX = 0.0f, anchorY = 0.0f;   // where the last step was taken
    int touchDir = 0;                       // this touch's way (a touch steps one way only)
    int pending = 0;                        // steps still to send: 1 up, 2 down, 3 left, 4 right
    int queued = 0, held = 0;               // steps waiting; the frame a step is down
};
static TvSwipe s_swipe;

static void tvQueueStep(int dir)
{
    static const char *names[] = { "", "up", "down", "left", "right" };
    sysLogPrintf(0, "tvremote: launcher step %s", names[dir]);
    if (s_swipe.queued && s_swipe.pending != dir) s_swipe.queued = 0;   // turned: drop the old way's steps
    s_swipe.pending = dir;
    if (s_swipe.queued < 3) s_swipe.queued++;
}

/*
 * A 1st generation remote, touch only. SDL's stick is the finger's travel
 * from where it landed. Logged on a 2nd generation one (#268): a third of
 * the surface per step made two or three steps of an ordinary swipe; the
 * last reading before the lift (a few hundredths, not 0) read as travel
 * back, a step the other way; and a long drag wandered every way. Now half
 * the surface a step, one way per touch, and near 0 is lifted.
 */
static void tvSwipeTrack(float x, float y)
{
    const float step = 0.5f;
    if (fabsf(x) < 0.05f && fabsf(y) < 0.05f) {   // lifted: the next touch starts its own travel
        s_swipe.anchorX = s_swipe.anchorY = 0.0f;
        s_swipe.touchDir = 0;
        return;
    }
    const float dx = x - s_swipe.anchorX, dy = y - s_swipe.anchorY;
    int dir = 0;
    if (fabsf(dx) >= step && fabsf(dx) >= fabsf(dy)) dir = dx > 0.0f ? 4 : 3;
    else if (fabsf(dy) >= step) dir = dy > 0.0f ? 2 : 1;   // SDL's y is down-positive
    if (!dir) return;
    s_swipe.anchorX = x;
    s_swipe.anchorY = y;
    if (s_swipe.touchDir && dir != s_swipe.touchDir) return;   // the finger turned: not a step back
    s_swipe.touchDir = dir;
    tvQueueStep(dir);
}

/* this frame's step, 0 none: down one frame, up the next */
static int tvSwipeStep(void)
{
    if (s_swipe.held) {
        s_swipe.held = 0;
        return 0;
    }
    if (!s_swipe.queued) return 0;
    s_swipe.queued--;
    s_swipe.held = 1;
    return s_swipe.pending;
}
#endif

/* Anything the panel answers to, held: a mouse button, one of its keys, a button of any pad */
static bool captureHeld(bool scripted, Uint32 mouse)
{
    static const SDL_Scancode kKeys[] = { SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_TAB, SDL_SCANCODE_SPACE, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_RETURN };
    static const SDL_GameControllerButton kButtons[] = { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
    if (scripted ? pcTestInputLeftDown() != 0 : (mouse & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0) return true;
    const Uint8 *keys = SDL_GetKeyboardState(nullptr);
    for (SDL_Scancode sc : kKeys) {
        if (scripted ? pcTestInputKey(sc) != 0 : (keys && keys[sc])) return true;
    }
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i) || !pcTestInputPadAllowed(i)) continue;
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));   // input.c's
        for (SDL_GameControllerButton b : kButtons) {
            if (pad && inputPanelPadButton(pad, b)) return true;
        }
    }
    return false;
}

/* This frame's mouse, keys and pad for ImGui. */
void flatLauncherFeedInput(ImGuiIO &io)
{
#ifdef GEVR_TVOS
    gevrTvRemoteLogPoll();   // port/ios/ios_app.m: what the Siri Remote sends (#268)
#endif
    // Drain the queue (the launcher reads its input through event watches and
    // state): on Android SDL completes a pause, unbinding the context, only once
    // the app has taken its SDL_APP_DIDENTERBACKGROUND. A quit is the window's own.
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) exit(0);
    }
    const bool scripted = pcTestInputActive() != 0;
    if (scripted) {
        // the game's input poll (input.c) isn't running yet: tick the script here
        s32 dx = 0, dy = 0, lock = -1;
        u32 b = 0;
        pcTestInputFrame(&dx, &dy, &b, &lock);
    }
    inputPanelFrame();   // what was tapped since the last frame counts as held in this one (input.c)

    // the mouse, from the window onto the canvas
    int mx = 0, my = 0;
    const Uint32 buttons = SDL_GetMouseState(&mx, &my);
    int winW = 0, winH = 0, drawW = 0, drawH = 0;
    SDL_GetWindowSize(wnd, &winW, &winH);
    SDL_GL_GetDrawableSize(wnd, &drawW, &drawH);
    if (winW > 0 && winH > 0) {   // high-DPI: the drawable may be bigger than the window
        mx = mx * drawW / winW;
        my = my * drawH / winH;
    }
    const bool inside = mx >= s_rectX && mx < s_rectX + s_rectW && my >= s_rectY && my < s_rectY + s_rectH;
    const bool focused = SDL_GetMouseFocus() == wnd && !scripted;
    static float lastX = -FLT_MAX, lastY = -FLT_MAX;   // where ImGui last had the pointer
    s32 px, py;
    // a pad's crosshair is the pointer until the mouse moves or presses, or a finger touches
    bool otherPointer = false;
    {
        static int wasX, wasY, wasScriptX, wasScriptY;
        if (scripted) {
            if (pcTestInputPointer(&px, &py)) {
                otherPointer = px != wasScriptX || py != wasScriptY || pcTestInputLeftDown() != 0;
                wasScriptX = px;
                wasScriptY = py;
            }
        } else {
            otherPointer = s_clickCount > 0 || (focused && (mx != wasX || my != wasY || (buttons & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) != 0));
        }
        wasX = mx;
        wasY = my;
    }
    if (s_stick.on && !otherPointer) {
        // its place and its A go to ImGui with the pad, below
    } else if (scripted && pcTestInputPointer(&px, &py)) {
        io.AddMousePosEvent((float)px, (float)py);
        io.AddMouseButtonEvent(0, pcTestInputLeftDown() != 0);
    } else if (!scripted && s_clickCount > 0) {
        /*
         * The presses in order, each where it happened (a tap's down and up
         * share a frame), one step a frame: the pointer moves there first and
         * presses on the next frame. A tab (ImGui's AllowOverlap items) counts
         * as hovered only once the pointer was on it the frame before, so a
         * tap that moved and pressed at once only lit the tab up.
         */
        int cx = s_clicks[0].x, cy = s_clicks[0].y;
        if (winW > 0 && winH > 0) {
            cx = cx * drawW / winW;
            cy = cy * drawH / winH;
        }
        bool press = true;
        if (cx >= s_rectX && cx < s_rectX + s_rectW && cy >= s_rectY && cy < s_rectY + s_rectH) {
            const float fx = (float)(cx - s_rectX) * io.DisplaySize.x / (float)s_rectW;
            const float fy = (float)(cy - s_rectY) * io.DisplaySize.y / (float)s_rectH;
            press = fx == lastX && fy == lastY;
            io.AddMousePosEvent(fx, fy);
            lastX = fx;
            lastY = fy;
        }
        if (press) {
            io.AddMouseButtonEvent(s_clicks[0].button == SDL_BUTTON_LEFT ? 0 : 1, s_clicks[0].down);
            for (int i = 1; i < s_clickCount; i++) s_clicks[i - 1] = s_clicks[i];
            s_clickCount--;
        }
    } else {
        if (focused && inside) {
            lastX = (float)(mx - s_rectX) * io.DisplaySize.x / (float)s_rectW;
            lastY = (float)(my - s_rectY) * io.DisplaySize.y / (float)s_rectH;
        } else {
            lastX = lastY = -FLT_MAX;
        }
        io.AddMousePosEvent(lastX, lastY);
        if (!scripted) {   // the buttons' state, for a hold or a drag
            io.AddMouseButtonEvent(0, focused && (buttons & SDL_BUTTON_LMASK) != 0);
            io.AddMouseButtonEvent(1, focused && (buttons & SDL_BUTTON_RMASK) != 0);
        }
    }
    if (s_wheel != 0.0f) {
        if (!inputIsBindingCapture()) {
            io.AddMouseWheelEvent(0.0f, s_wheel);
        }
        s_wheel = 0.0f;
    }

    // During keybind capture (gevr_keybinds_ui.h), suppress ImGui mouse clicks,
    // keyboard navigation and gamepad navigation so the launcher never consumes
    // the key, mouse button, wheel or pad button being bound. Keep a short
    // cooldown after capture ends, and wait for what was pressed to be let go: B, held
    // a moment longer than the cooldown, closed the panel it was being bound in (#443).
    static int s_captureCooldown = 0;
    const bool capturing = inputIsBindingCapture() != 0;
    if (capturing) {
        s_captureCooldown = 2;
    }
    if (capturing || s_captureCooldown > 0) {
        s_stick.a = FlatStickPointer::A_UP;
        if (!capturing && !captureHeld(scripted, buttons)) s_captureCooldown--;
        io.AddMouseButtonEvent(0, false);
        io.AddMouseButtonEvent(1, false);
        io.AddKeyEvent(ImGuiKey_UpArrow, false);
        io.AddKeyEvent(ImGuiKey_DownArrow, false);
        io.AddKeyEvent(ImGuiKey_LeftArrow, false);
        io.AddKeyEvent(ImGuiKey_RightArrow, false);
        io.AddKeyEvent(ImGuiKey_Tab, false);
        io.AddKeyEvent(ImGuiKey_Space, false);
        io.AddKeyEvent(ImGuiKey_Escape, false);
        io.AddKeyEvent(ImGuiKey_Enter, false);
        io.AddKeyEvent(ImGuiKey_GamepadDpadUp, false);
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown, false);
        io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, false);
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight, false);
        io.AddKeyEvent(ImGuiKey_GamepadFaceDown, false);
        io.AddKeyEvent(ImGuiKey_GamepadFaceRight, false);
        io.AddKeyEvent(ImGuiKey_GamepadL1, false);
        io.AddKeyEvent(ImGuiKey_GamepadR1, false);
        return;
    }

    // the keyboard: ImGui's own navigation keys (text goes through the launcher's keyboardWatch)
    const Uint8 *keys = SDL_GetKeyboardState(nullptr);
    bool padKeys = false;   // iOS: with a pad connected, the arrows and Return are visionOS's, not a keyboard's (input.c)
#ifdef GEVR_IOS
    for (int i = 0; i < SDL_NumJoysticks() && !padKeys; i++) padKeys = SDL_IsGameController(i) && pcTestInputPadAllowed(i);
#endif
    auto key = [&](SDL_Scancode sc) -> bool {
        if (scripted) return pcTestInputKey(sc) != 0;
        if (padKeys && (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_LEFT
                        || sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER)) {
            return false;
        }
        return inputPanelKey(sc, keys && keys[sc]) && SDL_GetKeyboardFocus() == wnd;
    };
    io.AddKeyEvent(ImGuiKey_UpArrow, key(SDL_SCANCODE_UP));
    io.AddKeyEvent(ImGuiKey_DownArrow, key(SDL_SCANCODE_DOWN));
    io.AddKeyEvent(ImGuiKey_LeftArrow, key(SDL_SCANCODE_LEFT));
    io.AddKeyEvent(ImGuiKey_RightArrow, key(SDL_SCANCODE_RIGHT));
    io.AddKeyEvent(ImGuiKey_Tab, key(SDL_SCANCODE_TAB));
    io.AddKeyEvent(ImGuiKey_Space, key(SDL_SCANCODE_SPACE));
    const bool escDown = key(SDL_SCANCODE_ESCAPE);
    if (!escDown) s_escHeldAtOpen = false;
    io.AddKeyEvent(ImGuiKey_Escape, escDown && !s_escHeldAtOpen);
    io.AddKeyEvent(ImGuiKey_LeftShift, key(SDL_SCANCODE_LSHIFT));
    io.AddKeyEvent(ImGuiKey_LeftCtrl, key(SDL_SCANCODE_LCTRL));
    // Return activates; in a text box the launcher's queue types it, and ImGui
    // must see it up there: one held as the box opened repeated new lines
    // An Enter held since the pause opened is the Start that opened it: not a
    // press until it is let go
    const bool enterDown = key(SDL_SCANCODE_RETURN);
    if (!enterDown) s_enterHeldAtOpen = false;
    io.AddKeyEvent(ImGuiKey_Enter, !io.WantTextInput && !s_enterHeldAtOpen && enterDown);
    bool navKey = key(SDL_SCANCODE_UP) || key(SDL_SCANCODE_DOWN) || key(SDL_SCANCODE_LEFT) || key(SDL_SCANCODE_RIGHT)
               || key(SDL_SCANCODE_TAB) || key(SDL_SCANCODE_SPACE) || key(SDL_SCANCODE_RETURN);

    // the first pad, as the Quest's sticks and A/B drive the launcher; on
    // Apple TV every pad together, since the Siri Remote is always connected
    // and a game pad comes after it
    bool padSeen = false, up = false, down = false, left = false, right = false;
    bool faceA = false, faceB = false, l1 = false, r1 = false;
    FlatStickInput stick;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
#ifndef GEVR_TVOS
        if (padSeen) break;
#endif
        if (!SDL_IsGameController(i) || !pcTestInputPadAllowed(i)) continue;
        SDL_GameController *pad = SDL_GameControllerOpen(i);   // the one input.c holds, by reference
        if (!pad) continue;
        padSeen = true;
        const float lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
        const float ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
#ifdef GEVR_TVOS
        // the Siri Remote: no right stick, and its stick is the touch surface
        if (!SDL_GameControllerHasAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX)) {
            int ringStep = 0, centre = 0;
            if (gevrTvRemoteMenu(&ringStep, &centre)) {
                // the remote's edge clicks move, the centre click chooses,
                // either generation (port/ios/ios_app.m); SDL's A is any click
                // (the swipes below only if GameController has no remote)
                if (ringStep) tvQueueStep(ringStep);
                faceA = faceA || centre;
            } else {
                tvSwipeTrack(lx, ly);
                faceA = faceA || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_A);
            }
            faceB = faceB || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_B);
            SDL_GameControllerClose(pad);
            continue;
        }
#endif
        up = up || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP);
        down = down || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        left = left || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        right = right || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        if (lx * lx + ly * ly > stick.lx * stick.lx + stick.ly * stick.ly) {
            stick.lx = lx;
            stick.ly = ly;
        }
        const float ry = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
        if (fabsf(ry) > fabsf(stick.ry)) stick.ry = ry;
        faceA = faceA || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_A);
        faceB = faceB || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_B);
        l1 = l1 || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        r1 = r1 || inputPanelPadButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        SDL_GameControllerClose(pad);   // drop this reference; input.c keeps its own
    }
#ifdef GEVR_TVOS
    if (const int swipe = tvSwipeStep()) {
        up = up || swipe == 1;
        down = down || swipe == 2;
        left = left || swipe == 3;
        right = right || swipe == 4;
    }
#endif
    if (!faceA) s_faceAHeldAtOpen = false;
    if (!faceB) s_faceBHeldAtOpen = false;
    faceA = faceA && !s_faceAHeldAtOpen;
    faceB = faceB && !s_faceBHeldAtOpen;
    if (padSeen) {
        const bool step = up || down || left || right;
        stick.a = faceA;
        stick.step = step || navKey;
        stick.otherPointer = otherPointer;
        stick.dt = io.DeltaTime;
        stick.w = io.DisplaySize.x;
        stick.h = io.DisplaySize.y;
        stick.startX = stick.w * 0.5f;
        stick.startY = stick.h * 0.5f;
        const ImGuiContext &g = *ImGui::GetCurrentContext();
        if (g.NavWindow && g.NavId) {   // out of the item in focus
            const ImRect at = ImGui::WindowRectRelToAbs(g.NavWindow, g.NavWindow->NavRectRel[g.NavLayer]);
            if (ImRect(0.0f, 0.0f, stick.w, stick.h).Contains(at.GetCenter())) {
                stick.startX = at.GetCenter().x;
                stick.startY = at.GetCenter().y;
            }
        }
        const bool wasOn = s_stick.on, wasDown = s_stick.a == FlatStickPointer::A_CLICKS;
        const float wheel = flatStickPointerStep(s_stick, stick);
        const bool isDown = s_stick.a == FlatStickPointer::A_CLICKS;
        if (s_stick.on) {
            io.AddMousePosEvent(s_stick.x, s_stick.y);
            if (!wasOn) ImGui::SetNavCursorVisible(false);
        }
        if (isDown != wasDown) io.AddMouseButtonEvent(0, isDown);
        if (wheel != 0.0f) io.AddMouseWheelEvent(0.0f, wheel);
        if (isDown) up = down = left = right = false;   // a drag: the d-pad waits
        faceA = s_stick.a == FlatStickPointer::A_CHOOSES;
        io.AddKeyEvent(ImGuiKey_GamepadDpadUp, up);
        io.AddKeyEvent(ImGuiKey_GamepadDpadDown, down);
        io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, left);
        io.AddKeyEvent(ImGuiKey_GamepadDpadRight, right);
        io.AddKeyEvent(ImGuiKey_GamepadFaceDown, faceA);
        io.AddKeyEvent(ImGuiKey_GamepadFaceRight, faceB);
        io.AddKeyEvent(ImGuiKey_GamepadL1, l1);
        io.AddKeyEvent(ImGuiKey_GamepadR1, r1);
        navKey = navKey || (step && !isDown) || faceA;
    }
    // A key or the pad shows ImGui's navigation cursor, so the same press that
    // reaches START activates it (with the cursor hidden, ImGui spends the first
    // press on showing it); the launcher puts the focus on START at open.
    if (navKey) {
        ImGui::SetNavCursorVisible(true);
    }
}

/* The pad's crosshair over what the panel drew, just before ImGui::Render(): the folder's
 * shape and red, dark-edged to show on any page. */
void flatLauncherDrawPointer(void)
{
    if (!s_stick.on) return;
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    const float s = ImGui::GetIO().DisplaySize.y / 720.0f;
    const ImVec2 c(s_stick.x, s_stick.y);
    const bool pressed = s_stick.a == FlatStickPointer::A_CLICKS;
    for (int pass = 0; pass < 2; pass++) {
        const ImU32 col = pass ? (pressed ? IM_COL32(255, 150, 120, 255) : IM_COL32(230, 30, 25, 255)) : IM_COL32(0, 0, 0, 190);
        const float w = (pass ? 2.0f : 5.0f) * s, edge = pass ? 0.0f : 1.5f * s;
        const float in = 5.0f * s - edge, out = 19.0f * s + edge;
        dl->AddCircle(c, 12.0f * s, col, 32, w);
        dl->AddLine(ImVec2(c.x - out, c.y), ImVec2(c.x - in, c.y), col, w);
        dl->AddLine(ImVec2(c.x + in, c.y), ImVec2(c.x + out, c.y), col, w);
        dl->AddLine(ImVec2(c.x, c.y - out), ImVec2(c.x, c.y - in), col, w);
        dl->AddLine(ImVec2(c.x, c.y + in), ImVec2(c.x, c.y + out), col, w);
    }
}

/* The Quest's thumbstick click (hand 0 left, 1 right): a pad's stick clicks.
 * Both together unlock the launcher's "Send debug log", as on the Quest.
 * Without a pad, Ctrl+Shift+D held clicks both (unlabelled, like the Quest's
 * gesture): released first, then held, as the sticks are. */
bool flatLauncherStickClick(int hand)
{
    const Uint8 *keys = SDL_GetKeyboardState(nullptr);
    const bool scripted = pcTestInputActive() != 0;
    auto held = [&](SDL_Scancode sc) -> bool {
        return scripted ? pcTestInputKey(sc) != 0 : (keys && keys[sc] && SDL_GetKeyboardFocus() == wnd);
    };
    if ((held(SDL_SCANCODE_LCTRL) || held(SDL_SCANCODE_RCTRL)) && (held(SDL_SCANCODE_LSHIFT) || held(SDL_SCANCODE_RSHIFT))
        && held(SDL_SCANCODE_D)) {
        return true;
    }
    bool down = false;
    for (int i = 0; i < SDL_NumJoysticks() && !down; i++) {
        if (!SDL_IsGameController(i) || !pcTestInputPadAllowed(i)) continue;
        SDL_GameController *pad = SDL_GameControllerOpen(i);
        if (!pad) continue;
        down = inputPanelPadButton(pad, hand ? SDL_CONTROLLER_BUTTON_RIGHTSTICK : SDL_CONTROLLER_BUTTON_LEFTSTICK) != 0;
        SDL_GameControllerClose(pad);   // input.c keeps its own reference
    }
    return down;
}

#endif   /* GEVR_FLAT */
