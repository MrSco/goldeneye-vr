/*
 * The loading screen (#269): the GoldenEye VR logo and a gold bar, shown on
 * every platform while a level loads (src/boss.c gevrStageFrontLoad) and
 * while the game boots (port/src/main.c).
 *
 * The picture is drawn into a texture with plain GL (scissored clears for the
 * bar, blits for the logo, which is pre-darkened in steps for the fades: no
 * shaders), then shown as the launcher shows its own: a flat game's window
 * (port/flat/window/flat_launcher.cpp vr_screen_present_tex2d), or a headset's
 * screen quad in XR frames of its own (gevr_engine_shim.c
 * gevrVrLoadingFrameBegin/End, which first close the frame the game's tick had
 * open). At most a picture per 33 ms between the steps; the window's events are
 * pumped as it draws, so no system takes the game for hung.
 *
 * A step drawn only between steps stops the bar for as long as it takes, so the
 * long CPU work (Bean's level, sky and hand) runs on a thread of its own
 * (gevrLoadingBehind) while this one, the GL and XR thread, draws every frame.
 * The work's steps then only move the bar; GL work (pictures to the GPU,
 * shaders) stays on this thread, a picture between its steps as before.
 */
#include <SDL.h>
#include <atomic>
#include <vector>
#include "gevr_bitmap_font.h"

#if defined(ANDROID) || defined(GEVR_GLES)   // GLES 3: Android (Quest, phones), iOS/tvOS (ANGLE)
#include <GLES3/gl3.h>
#else
#include "../fast3d/glad/glad.h"
#endif

extern "C" {
#if defined(GEVR_IOS) && defined(GEVR_FLAT)
int gevrIosWatchConnecting(void);
#endif
bool vr_screen_present_tex2d(unsigned int srcTex, int w, int h);   // the window, or the headset's screen quad
void vr_screen_set_visible(int visible);
void vrSettingsLoad(void);                                         // vr_settings.cpp: once, then nothing
float gevr_screen_shape_aspect(void);                              // gfx_pc.cpp: the game's 2D screen, 4:3 or 16:9
void gevrBeanSetLoadingHook(void (*hook)(float progress));         // gevr_bean_load.c
void sysLogPrintf(int level, const char *fmt, ...);               // system.c
#ifndef GEVR_FLAT
int gevrVrLoadingFrameBegin(void);                                 // gevr_engine_shim.c
void gevrVrLoadingFrameEnd(void);
#endif
#ifdef GEVR_PCVR
void gfx_pc_mirror_frame(void);                                    // gfx_pc.cpp: the desktop mirror
#endif
}
bool vr_begin_eye_render();
void vr_end_eye_render();

namespace {

#ifdef GEVR_FLAT
const int kW = 1280, kH = 720;     // the window's shape: no letterbox on a TV or monitor
#else
const int kW = 1280, kH = 960;     // the headset's screen quad: room for its tallest shape, 4:3
#endif
int s_h = kH;                      // the picture's height (frame): the headset's follows Screen shape
const int kLogoW = 384, kLogoH = 128, kFadeSteps = 8;
const Uint32 kFadeMs = 220, kFrameMs = 33;

GLuint s_tex, s_fbo;
GLuint s_logoTex[kFadeSteps + 1], s_logoFbo[kFadeSteps + 1];
bool s_ready, s_tried, s_active;
const char *s_status;
float s_levelBase;
bool s_holding;                    // a flat game: loaded, the screen held over its first frames
Uint32 s_holdStart, s_holdLast;
int s_holdFrames, s_holdQuick;
std::atomic<float> s_shown;        // the bar: a step on the work's thread moves it too
SDL_threadID s_drawThread;         // the GL thread, the only one that draws
Uint32 s_start, s_last;
Uint32 s_pictures, s_longestGap;   // the log's: how smoothly this load's screen moved

bool readLogo(std::vector<unsigned char> &px)
{
    SDL_RWops *rw = SDL_RWFromFile("gevr_logo.rgba", "rb");
    if (!rw) return false;
    px.resize((size_t)kLogoW * kLogoH * 4);
    const bool read = SDL_RWread(rw, px.data(), 1, px.size()) == px.size();
    SDL_RWclose(rw);
    return read;
}

void makeLogos()
{
    std::vector<unsigned char> px;
    if (!readLogo(px)) return;
    std::vector<unsigned char> dim(px.size());
    for (int s = 1; s <= kFadeSteps; s++) {
        // the stored rows are top first: stood up here, so blits need no flip
        for (int y = 0; y < kLogoH; y++)
            for (int x = 0; x < kLogoW * 4; x++) {
                const unsigned char v = px[(size_t)(kLogoH - 1 - y) * kLogoW * 4 + x];
                dim[(size_t)y * kLogoW * 4 + x] = (x & 3) == 3 ? v : (unsigned char)(v * s / kFadeSteps);
            }
        glGenTextures(1, &s_logoTex[s]);
        glBindTexture(GL_TEXTURE_2D, s_logoTex[s]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kLogoW, kLogoH, 0, GL_RGBA, GL_UNSIGNED_BYTE, dim.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenFramebuffers(1, &s_logoFbo[s]);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, s_logoFbo[s]);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_logoTex[s], 0);
    }
}

bool ensure()
{
    if (s_tried) return s_ready;
    s_tried = true;
    GLint tex = 0, draw = 0, read = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGenTextures(1, &s_tex);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kW, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &s_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex, 0);
    s_ready = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    makeLogos();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    return s_ready;
}

void box(int x, int y, int w, int h, float r, float g, float b)
{
    if (w <= 0 || h <= 0) return;
    glScissor(x, y, w, h);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

template<typename Fill>
void drawLabel(const char *text, int top, const float *gold, Fill fill);

const int lw = kW * 2 / 5, lh = lw * kLogoH / kLogoW;
const int lx = (kW - lw) / 2;
inline int ly() { return s_h / 2; }
template<typename Fill>
void drawProgress(float fade, Uint32 elapsed, Fill fill);

// The picture at brightness fade (0..1), into s_tex
void paint(float fade, Uint32 now)
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo);
    glViewport(0, 0, kW, s_h);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    const int step = (int)(fade * kFadeSteps + 0.5f);
    if (step > 0 && s_logoFbo[step]) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, s_logoFbo[step]);
        glBlitFramebuffer(0, 0, kLogoW, kLogoH, lx, ly(), lx + lw, ly() + lh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    glEnable(GL_SCISSOR_TEST);
    drawProgress(fade, now - s_start, box);
    glDisable(GL_SCISSOR_TEST);
}

template<typename Fill>
void drawProgress(float fade, Uint32 elapsed, Fill fill)
{
    const int bw = lw, bh = s_h / 90 > 6 ? s_h / 90 : 6, bx = lx, by = ly() - bh * 5;
    const float gold[3] = { 1.0f * fade, 0.84f * fade, 0.47f * fade };
    fill(bx - 2, by - 2, bw + 4, bh + 4, gold[0] * 0.55f, gold[1] * 0.55f, gold[2] * 0.55f);
    fill(bx, by, bw, bh, 0.08f * fade, 0.07f * fade, 0.05f * fade);
    const int done = (int)(bw * s_shown.load());
    fill(bx, by, done, bh, gold[0], gold[1], gold[2]);
    const int glintW = bw / 10;
    const int glintX = bx + (int)((float)(bw - glintW) * (float)(elapsed % 1400) / 1400.0f);
    const bool over = glintX + glintW <= bx + done;
    fill(glintX, by, glintW, bh, (over ? 1.0f : 0.35f) * fade, (over ? 0.95f : 0.3f) * fade, (over ? 0.8f : 0.2f) * fade);
    drawLabel(s_status, by - 18, gold, fill);
#if defined(GEVR_IOS) && defined(GEVR_FLAT)
    if (gevrIosWatchConnecting()) drawLabel("Connecting Apple Watch", by - 52, gold, fill);
#endif
}

template<typename Fill>
void drawLabel(const char *text, int top, const float *gold, Fill fill)
{
    const int pixel = 3;
    int left = (kW - (int)strlen(text) * 6 * pixel) / 2;
    for (const char *letter = text; *letter; ++letter, left += 6 * pixel) {
        const unsigned char *glyph = mr_font_glyph(*letter);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5;) {
                if (!(glyph[row] & (16 >> col))) { ++col; continue; }
                const int start = col++;
                while (col < 5 && (glyph[row] & (16 >> col))) ++col;
                fill(left + start * pixel, top - (row + 1) * pixel, (col - start) * pixel, pixel,
                    gold[0], gold[1], gold[2]);
            }
        }
    }
}

void present()
{
#ifdef GEVR_FLAT
    vr_screen_present_tex2d(s_tex, kW, s_h);   // the window, letterboxed, and swapped
#else
    if (gevrVrLoadingFrameBegin()) {
        if (vr_begin_eye_render()) vr_end_eye_render();   // the eyes black behind the screen
        vr_screen_set_visible(1);
        vr_screen_present_tex2d(s_tex, kW, s_h);
#ifdef GEVR_PCVR
        gfx_pc_mirror_frame();
#endif
        gevrVrLoadingFrameEnd();
    }
#endif
}

// One picture, keeping the GL state the renderer expects
void frame(float fade)
{
    if (!ensure()) return;
#ifndef GEVR_FLAT
    // The headset's screen is as tall as its picture: 4:3 between 16:9 menus and cutscenes, it
    // grew for every load. The settings now, for the boot's first picture is before the session's.
    vrSettingsLoad();
    s_h = (int)((float)kW / gevr_screen_shape_aspect() + 0.5f);
#endif
    SDL_PumpEvents();
    GLint draw = 0, read = 0, viewport[4], scissor[4];
    GLfloat clear[4];
    const GLboolean scissorOn = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_SCISSOR_BOX, scissor);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    const Uint32 now = SDL_GetTicks();
    paint(fade, now);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    present();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
    if (scissorOn) glEnable(GL_SCISSOR_TEST);
    else glDisable(GL_SCISSOR_TEST);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    if (s_last && now - s_last > s_longestGap) s_longestGap = now - s_last;
    s_pictures++;
    s_last = now;
}

void logLoad(const char *what)
{
    sysLogPrintf(0, "loading: %s, %u pictures over %u ms, the longest wait between two %u ms", what,
                 (unsigned)s_pictures, (unsigned)(SDL_GetTicks() - s_start), (unsigned)s_longestGap);
}

void fadeIn()
{
#ifdef GEVR_WEB
    // A page shows its canvas only when the frame hands back to the browser, so a fade
    // drawn here is never seen; and the stage's load never got past this fade's first
    // wait (SDL_Delay on the page's thread): it began again, over and over, with no
    // error (Practice, 2026-12-03; touch_playtest.mjs checks one load). One picture,
    // the fade's end.
    frame(1.0f);
    return;
#endif
    const Uint32 t0 = SDL_GetTicks();
    for (;;) {
        const Uint32 t = SDL_GetTicks() - t0;
        const float k = t >= kFadeMs ? 1.0f : (float)t / (float)kFadeMs;
        frame(k);
        if (t >= kFadeMs) break;
#ifdef GEVR_FLAT
        SDL_Delay(kFrameMs / 2);   // a window without VSync would spin; a headset's frame wait paces it
#endif
    }
}

void progressHook(float progress)
{
    if (!s_active) return;
    if (progress >= 0) progress = s_levelBase + (1.0f - s_levelBase) * progress;
    if (progress > s_shown.load()) s_shown.store(progress > 1.0f ? 1.0f : progress);
    if (SDL_ThreadID() != s_drawThread) return;   // the work's thread: the GL thread draws it
    if (SDL_GetTicks() - s_last < kFrameMs) return;
    frame(1.0f);
}

struct Behind {
    void (*work)(void *);
    void *arg;
    SDL_sem *done;
};

int behindThread(void *data)
{
    Behind *b = (Behind *)data;
    b->work(b->arg);
    SDL_SemPost(b->done);
    return 0;
}

struct Register {
    Register() { gevrBeanSetLoadingHook(progressHook); }
} s_register;

}   // namespace

#if defined(GEVR_IOS) && defined(GEVR_FLAT)
extern "C" SDL_Surface *gevrLoadingFirstFrame(void)
{
    SDL_Surface *frame = SDL_CreateRGBSurfaceWithFormat(0, kW, kH, 32, SDL_PIXELFORMAT_BGRA32);
    if (!frame) return nullptr;
    SDL_FillRect(frame, nullptr, SDL_MapRGB(frame->format, 0, 0, 0));
    std::vector<unsigned char> pixels;
    if (readLogo(pixels)) {
        SDL_Surface *logo = SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), kLogoW, kLogoH, 32,
            kLogoW * 4, SDL_PIXELFORMAT_RGBA32);
        if (logo) {
            SDL_Rect rect = { lx, kH - ly() - lh, lw, lh };
            SDL_SetSurfaceBlendMode(logo, SDL_BLENDMODE_NONE);
            SDL_BlitScaled(logo, nullptr, frame, &rect);
            SDL_FreeSurface(logo);
        }
    }
    s_status = "Starting graphics";
    s_shown.store(0.01f);
    drawProgress(1.0f, 0, [frame](int left, int bottom, int width, int height, float red, float green, float blue) {
        SDL_Rect rect = { left, kH - bottom - height, width, height };
        SDL_FillRect(frame, &rect, SDL_MapRGB(frame->format, red * 255, green * 255, blue * 255));
    });
    return frame;
}
#endif

static void beginLoad(const char *status, float progress)
{
    s_status = status;
    s_active = true;
    s_levelBase = 0;
    s_holding = false;
    s_shown.store(progress);
    s_drawThread = SDL_ThreadID();
    s_start = SDL_GetTicks();
    s_last = 0;
    s_pictures = s_longestGap = 0;
    if (progress > 0) frame(1.0f);
    else fadeIn();
}

extern "C" void gevrLoadingBegin(void)
{
    if (!s_active || s_holding) {
        beginLoad("Loading level", 0.0f);
        return;
    }
    s_levelBase = s_shown.load();
    s_status = "Loading level";
    frame(1.0f);
}
extern "C" void gevrLoadingBoot(const char *status, float progress) { beginLoad(status, progress); }

extern "C" void gevrLoadingStatus(const char *status, float progress)
{
    if (!s_active) return;
    s_status = status;
    progress = s_levelBase + (1.0f - s_levelBase) * progress;
    if (progress > s_shown.load()) s_shown.store(progress);
    frame(1.0f);
}

/*
 * work(arg) on a thread of its own, this one drawing the screen until it is
 * done: every frame on a headset (its frame wait paces the loop), about 60 a
 * second in a window. The work must not touch GL or the window; its progress
 * calls only move the bar. Run here instead when the screen is not up or no
 * thread can be made, and on the web, whose page thread must not wait (fadeTo).
 */
extern "C" void gevrLoadingBehind(void (*work)(void *), void *arg)
{
#ifdef GEVR_WEB
    const bool here = true;
#else
    const bool here = false;
#endif
    if (here || !s_active || !ensure() || SDL_ThreadID() != s_drawThread) {
        work(arg);
        return;
    }
    Behind b = { work, arg, SDL_CreateSemaphore(0) };
    // 8 MB: the level's build was written for the game thread's stack
    SDL_Thread *t = b.done ? SDL_CreateThreadWithStackSize(behindThread, "gevr-loading", 8u << 20, &b) : nullptr;
    if (!t) {
        sysLogPrintf(1, "loading: no thread for the work (%s), done between pictures", SDL_GetError());
        if (b.done) SDL_DestroySemaphore(b.done);
        work(arg);
        return;
    }
    for (;;) {
        const Uint32 t0 = SDL_GetTicks();
        frame(1.0f);
        const Uint32 spent = SDL_GetTicks() - t0;
#ifdef GEVR_FLAT
        const Uint32 wait = spent < 16 ? 16 - spent : 0;
#else
        const Uint32 wait = spent < 3 ? kFrameMs : 0;   // no frame wait (the session not running): no spin
#endif
        if (SDL_SemWaitTimeout(b.done, wait) == 0) break;
    }
    SDL_WaitThread(t, nullptr);
    SDL_DestroySemaphore(b.done);
}

/* 0..1: the bar; the picture again if a frame's time has passed (any step may call it) */
extern "C" void gevrLoadingProgress(float progress)
{
    progressHook(progress);
}

/*
 * The end of a load. A level's first frames are slow too (its models,
 * pictures and shaders as they are first drawn: 0.4-0.6 s on an Apple TV HD),
 * so a flat game keeps the screen up over them (gevrLoadingHoldFrame, in place
 * of their swaps) until frames come quickly.
 */
extern "C" void gevrLoadingEnd(void)
{
    if (!s_active) return;
    s_status = "Ready";
    s_shown.store(1.0f);
    frame(1.0f);
    logLoad("loaded");
#ifdef GEVR_FLAT
    s_holding = true;
    s_holdStart = s_holdLast = SDL_GetTicks();
    s_holdFrames = s_holdQuick = 0;
#else
    s_active = false;
#endif
}

/* flat_window.cpp, at each of the game's swaps: 1 if the loading screen was
 * shown in its place (the game's picture is not) */
extern "C" int gevrLoadingHoldFrame(void)
{
    if (!s_holding) return 0;
    const Uint32 now = SDL_GetTicks();
    const Uint32 took = now - s_holdLast;
    s_holdFrames++;
    s_holdQuick = took < 45 ? s_holdQuick + 1 : 0;
    // three quick frames in a row (the slow first ones are done), or 4 s at most
    if (s_holdQuick >= 3 || now - s_holdStart > 4000) {
        sysLogPrintf(0, "loading: held over the first %d frames, %u ms", s_holdFrames, (unsigned)(now - s_holdStart));
        s_holding = false;
        s_active = false;
        return 0;
    }
    frame(1.0f);
    s_holdLast = SDL_GetTicks();
    return 1;
}
