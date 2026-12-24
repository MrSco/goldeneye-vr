/*
 * The headset's half of the renderer, for the flat PC game (docs/pc-platforms.md).
 *
 * fast3d (gfx_pc.cpp, gfx_opengl.cpp) calls into vr_openxr.cpp, vr_screen.cpp
 * and vr_hub.cpp for eye matrices, the virtual screen and the hub room. It
 * only takes those paths while a stereo session runs with multiview, which
 * the flat game never has (gfx_pc.cpp gevr_pc_flat), so each answer here is
 * "no eyes, nothing to replay". The virtual screen is real: the flat frame is
 * drawn into the Quest's screen target and shown in the window. PDVR's mirror
 * window lives in port/fast3d/gfx_sdl2.cpp, which the PC build leaves out
 * until PCVR (P2): its globals say "no mirror".
 */

#include <stdint.h>
#include <SDL.h>
#ifdef ANDROID
#include <jni.h>   // SDLSurface.java's size questions (GEVR_MOBILE, below)
#include <GLES3/gl3.h>   // the mobile APK: GLES 3, as the Quest's
#elif defined(GEVR_GLES)
#include <GLES3/gl3.h>   // iOS: GLES 3 through ANGLE
#else
#include "../../fast3d/glad/glad.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#ifdef GEVR_PC
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include "../../pc/pc_testinput.h"
#endif
#include <PR/ultratypes.h>
#include <string.h>
#include "system.h"
#include "gevr_interp.h"

extern SDL_Window *wnd;   // flat_window.cpp
#ifdef GEVR_FLAT
extern "C" void flatTouchDraw(int winW, int winH);   // flat_touch.cpp: the on-screen controls
extern "C" void flatSpectatorDraw(int winW, int winH);   // flat_spectator.cpp: a spectator's overlay
extern "C" int gevrNativePauseOpen(void);            // input.c: the in-game panel or the online pause
extern "C" void gevrNativePauseRender(void);         // vr_pause_menu.cpp
extern "C" int flatTouchEditing(void);               // flat_touch.cpp: the layout editor is up
extern bool g_flatPresentNoSwap;                     // flat_launcher.cpp
#endif

/* --- vr_openxr.cpp: eyes and their matrices -------------------------------- */

float vr_world_scale = 100.0f;      // game units per metre, unused without eyes
bool is_meta_runtime = false;
float g_eyeTanHalfFov[2] = { 1.0f, 1.0f };

bool vr_begin_eye_render() { return false; }
void vr_end_eye_render() { }
float *vr_get_eye_proj_mtx(int eye)
{
    static float identity[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    (void)eye;
    return identity;
}
void vr_get_eye_view_offset(int eye, float *out_tx, float *out_ty, float *out_tz, float *out_tx_HUD)
{
    (void)eye;
    if (out_tx) *out_tx = 0.0f;
    if (out_ty) *out_ty = 0.0f;
    if (out_tz) *out_tz = 0.0f;
    if (out_tx_HUD) *out_tx_HUD = 0.0f;
}
float vr_get_horizontal_fov_offset_ratio(int eye) { (void)eye; return 0.0f; }

extern "C" {

void vr_get_eye_view_proj_gl(int eye, float outVP[16])
{
    (void)eye;
    for (int i = 0; i < 16; i++) outVP[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
unsigned int vr_get_current_multiview_swapchain_tex(void) { return 0; }
int vr_eye_multisampled(void) { return 0; }
void vr_relocate_on_begin(void) { }
int vr_spacewarp_begin(void) { return 0; }
void vr_spacewarp_end(void) { }

/* the redraw replay and motion vectors (issue #53, SpaceWarp): never drawn again */
int gevrVrRedrawDelta(float out[16]) { (void)out; return 0; }
int gevrVrRedrawHandDelta(int hand, float out[16]) { (void)hand; (void)out; return 0; }
int gevrVrRedrawBodyDelta(float out[16]) { (void)out; return 0; }
int gevrVrPresentationDelta(float out[16]) { (void)out; return 0; }
int gevrVrInterpClock(int64_t* now, int64_t* period, int64_t* latestPose) { *now = *period = *latestPose = 0; return 0; }
void gevrVrMotionRemember(void) { }
int gevrVrMotionPrevDelta(float out[16]) { (void)out; return 0; }
int gevrVrMotionPrevHandDelta(int hand, float out[16]) { (void)hand; (void)out; return 0; }
void gevrVrMarkRedrawn(void) { }
void gevrVrMarkEyesRendered(int stereo) { (void)stereo; }

/* vr_openxr.cpp: the menu mirror's matrices (gfx_opengl.cpp VrMirrorMenuEntry) */
struct VrMirrorMenuEntry;
int vrGetMenuMirrorMVPList(int eyeIndex, struct VrMirrorMenuEntry *outEntries) { (void)eyeIndex; (void)outEntries; return 0; }

/* --- vr_screen.cpp / vr_hub.cpp: the virtual screen and the hub room ------- */

#ifdef GEVR_PC
/* the window's back buffer, bottom-up BGR rows as BMP stores them */
static void pc_read_back(unsigned char *px, int w, int h, int stride)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
#ifdef GEVR_GLES
    // GLES reads RGB only: BMP's BGR by hand
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);   // bottom-up rows, as BMP stores them
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char *p = px + y * stride + x * 3;
            const unsigned char r = p[0];
            p[0] = p[2];
            p[2] = r;
        }
    }
#else
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, px);   // bottom-up rows, as BMP stores them
#endif
}

static int pc_write_bmp(const char *path, const unsigned char *px, int w, int h, int stride)
{
    FILE *f = fopen(path, "wb");
    if (f) {
        const unsigned int size = 54u + (unsigned)stride * (unsigned)h;
        unsigned char hdr[54] = { 'B', 'M' };
        hdr[2] = size; hdr[3] = size >> 8; hdr[4] = size >> 16; hdr[5] = size >> 24;
        hdr[10] = 54; hdr[14] = 40;
        hdr[18] = w; hdr[19] = w >> 8; hdr[20] = w >> 16; hdr[21] = w >> 24;
        hdr[22] = h; hdr[23] = h >> 8; hdr[24] = h >> 16; hdr[25] = h >> 24;
        hdr[26] = 1; hdr[28] = 24;
        fwrite(hdr, 1, sizeof(hdr), f);
        fwrite(px, 1, (size_t)stride * h, f);
        fclose(f);
        return 1;
    }
    return 0;
}

/* A test script's shot (pc_testinput.c): the window's back buffer as a 24-bit BMP in shots/. */
void pc_write_shot(const char *name, int w, int h)
{
    const int stride = (w * 3 + 3) & ~3;
    unsigned char *px = (unsigned char *)malloc((size_t)stride * h);
    char path[96];

    if (!px) return;
#ifdef _WIN32
    _mkdir("shots");
#else
    mkdir("shots", 0755);
#endif
    snprintf(path, sizeof(path), "shots/%s.bmp", name);
    pc_read_back(px, w, h, stride);
    if (pc_write_bmp(path, px, w, h, stride)) sysLogPrintf(LOG_NOTE, "input script: wrote %s", path);
    free(px);
}

/*
 * A test script's burst (pc_testinput.c "burst"): every frame shown, game
 * frames and the frames between them alike, read back into memory as it is
 * presented (writing files then would slow the frames it is measuring), then
 * written out with a line a frame: its present time, whether it was a frame
 * between game frames, the alpha it showed and how many things it moved
 * (docs/high-refresh.md, tools/gevr_interp_capture.py).
 */
extern "C" int g_gevrFlatPresentRedraw;   // gfx_pc.cpp: the frame being shown is a redraw
extern "C" unsigned gfx_opengl_kept_draws(void);   // gfx_opengl.cpp: the draws a replay issues
static struct {
    char name[48];
    int want, have, w, h, stride;
    unsigned char *px;
    char *lines;
} s_burst;

static void pc_burst_frame(int w, int h)
{
    if (!s_burst.want) {
        char name[48];
        const s32 count = pcTestInputTakeBurst(name, (s32)sizeof(name));
        if (count <= 0) return;
        s_burst.stride = (w * 3 + 3) & ~3;
        s_burst.px = (unsigned char *)malloc((size_t)s_burst.stride * h * count);
        s_burst.lines = (char *)calloc((size_t)count, 128);
        if (!s_burst.px || !s_burst.lines) {
            free(s_burst.px);
            free(s_burst.lines);
            s_burst.px = NULL;
            s_burst.lines = NULL;
            sysLogPrintf(LOG_ERROR, "input script: no memory for a burst of %d", (int)count);
            pcTestInputBurstDone();
            return;
        }
        snprintf(s_burst.name, sizeof(s_burst.name), "%s", name);
        s_burst.want = count;
        s_burst.have = 0;
        s_burst.w = w;
        s_burst.h = h;
    }
    if (w != s_burst.w || h != s_burst.h) return;   // a resize mid-burst: those frames are left out
    pc_read_back(s_burst.px + (size_t)s_burst.stride * h * s_burst.have, w, h, s_burst.stride);
    {
        unsigned slots = 0, matched = 0, moving = 0;
        const int redraw = g_gevrFlatPresentRedraw;
        gevrInterpStats(&slots, &matched, &moving);
        // microseconds, split so the count times a million cannot overflow (21 days at 10 MHz)
        const uint64_t count = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency();
        const uint64_t us = count / hz * 1000000ull + count % hz * 1000000ull / hz;
        snprintf(s_burst.lines + 128 * s_burst.have, 128, "%d %llu %d %.4f %u %u %u %lld %u\n", s_burst.have,
                 (unsigned long long)us,
                 redraw, redraw ? gevrInterpRedrawAlpha() : gevrInterpTickAlpha(), slots, matched, moving,
                 (long long)(gevrInterpShownTime() / 1000), gfx_opengl_kept_draws());
    }
    if (++s_burst.have < s_burst.want) return;

#ifdef _WIN32
    _mkdir("shots");
#else
    mkdir("shots", 0755);
#endif
    char path[96];
    snprintf(path, sizeof(path), "shots/%s.txt", s_burst.name);
    if (FILE *f = fopen(path, "w")) {
        fputs("# frame present_us redraw alpha slots matched moving shown_us draws\n", f);
        for (int i = 0; i < s_burst.have; i++) fputs(s_burst.lines + 128 * i, f);
        fclose(f);
    }
    for (int i = 0; i < s_burst.have; i++) {
        snprintf(path, sizeof(path), "shots/%s_%03d.bmp", s_burst.name, i);
        pc_write_bmp(path, s_burst.px + (size_t)s_burst.stride * h * i, w, h, s_burst.stride);
    }
    sysLogPrintf(LOG_NOTE, "input script: wrote the burst %s, %d frames", s_burst.name, s_burst.have);
    free(s_burst.px);
    free(s_burst.lines);
    memset(&s_burst, 0, sizeof(s_burst));
    pcTestInputBurstDone();   // a quit waiting for it goes now
}
#endif   /* GEVR_PC */

/* Where the last copy put the game's picture in the window, as fractions of
 * it: input.c maps the mouse through it onto the front end's cursor. */
static float s_pictureRect[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
extern "C" void flatPictureRect(float *x, float *y, float *w, float *h)
{
    *x = s_pictureRect[0];
    *y = s_pictureRect[1];
    *w = s_pictureRect[2];
    *h = s_pictureRect[3];
}

/*
 * The screen target itself is the Quest's (port/vr/vr_screen.cpp). Where the
 * headset hands its layer 0 to the compositor as a quad, the PC copies it
 * into the window, letterboxed to the game's aspect.
 */
bool vr_screen_present(unsigned int srcArrayTex, int w, int h)
{
    static GLuint readFbo;
    int winW = 0, winH = 0;

    if (!srcArrayTex || w <= 0 || h <= 0 || !wnd) return false;
#ifdef GEVR_FLAT
    // The in-game panel (vr_pause_menu.cpp) takes the window while it is up;
    // the game's own swap shows it (vr_screen_present_tex2d doesn't swap).
    if (gevrNativePauseOpen()) {
        if (!flatTouchEditing()) {   // the touch layout editor shows the game under it
            g_flatPresentNoSwap = true;
            gevrNativePauseRender();
            g_flatPresentNoSwap = false;
            return true;
        }
    } else {
        gevrNativePauseRender();   // closed: lets it tidy up after itself
    }
#endif
    SDL_GL_GetDrawableSize(wnd, &winW, &winH);
    if (winW <= 0 || winH <= 0) return false;

    // the largest rectangle of the game's aspect that fits, centred
    int dw = winW, dh = (int)((long long)winW * h / w);
    if (dh > winH) {
        dh = winH;
        dw = (int)((long long)winH * w / h);
    }
    const int dx = (winW - dw) / 2, dy = (winH - dh) / 2;
    s_pictureRect[0] = (float)dx / (float)winW;
    s_pictureRect[1] = (float)dy / (float)winH;
    s_pictureRect[2] = (float)dw / (float)winW;
    s_pictureRect[3] = (float)dh / (float)winH;

    if (!readFbo) glGenFramebuffers(1, &readFbo);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, srcArrayTex, 0, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, winW, winH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    static int told;
    GLenum before = GL_NO_ERROR;
    if (told < 3) {
        for (GLenum e; (e = glGetError()) != GL_NO_ERROR;) before = e;   // the frame's, not the copy's
    }
    glBlitFramebuffer(0, 0, w, h, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    {
        if (told < 3) {   // the first copies: say if the driver refused one
            told++;
            if (before != GL_NO_ERROR) sysLogPrintf(LOG_WARNING, "screen: GL error 0x%x before the copy", (unsigned)before);
            const GLenum rs = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
            const GLenum err = glGetError();
            if (rs != GL_FRAMEBUFFER_COMPLETE || err != GL_NO_ERROR) {
                sysLogPrintf(LOG_WARNING, "screen: copy to the window: read fb 0x%x, GL error 0x%x", (unsigned)rs, (unsigned)err);
            }
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
#ifdef GEVR_FLAT
    flatSpectatorDraw(winW, winH);
    flatTouchDraw(winW, winH);
#endif
#ifdef GEVR_PC
    if (const char *shot = pcTestInputTakeShot()) {
        pc_write_shot(shot, winW, winH);
    }
    pc_burst_frame(winW, winH);
#endif
    if (scissor) glEnable(GL_SCISSOR_TEST);
    return true;
}
void vr_screen_set_visible(int visible) { (void)visible; }
void vr_screen_set_overlay(int overlay) { (void)overlay; }   // the panel replaces the frame (vr_screen_present)
void vr_pointer_draw(void) { }
void vr_hub_render(const float eyeViewProj[2][16]) { (void)eyeViewProj; }

/* --- gfx_sdl2.cpp: PDVR's PCVR mirror window, not opened ------------------- */

bool mirror_enabled = false;
void mirror_apply_size(bool enabled) { (void)enabled; }
bool gfx_sdl_is_mirror_sbs(void) { return false; }
bool gfx_sdl_is_mirror_enabled(void) { return false; }
int gfx_sdl_get_mirror_eye(void) { return 0; }
void gfx_sdl_get_mirror_dimensions(int *w, int *h) { if (w) *w = 0; if (h) *h = 0; }

/* --- vr_openxr.cpp: the session the launcher asks about ---------------------- */

int gevrVrSessionRunning(void) { return 1; }   // the window is always "up"
#ifdef GEVR_MOBILE
/* flat_headset.c's pacing: a dedicated server slows down while empty; a
 * player's game never does (the PC's is port/pc/pc_host.c) */
int gevrServerIdle(void) { return 0; }
#endif
#ifdef GEVR_MOBILE
/* SDLSurface.java asks for the VR renderer's size (vr_openxr.cpp on the
 * Quest); under 2 it keeps the surface's own: the phone's screen */
JNIEXPORT jint JNICALL Java_org_libsdl_app_SDLSurface_get_1targetW(JNIEnv *, jobject) { return 0; }
JNIEXPORT jint JNICALL Java_org_libsdl_app_SDLSurface_get_1targetH(JNIEnv *, jobject) { return 0; }
#endif

}   // extern "C"

/* port/vr/vr_haptics.cpp is linked here too (CMakeLists.txt): its per-gun
 * table sets a pad's rumble (input.c gevrRumbleGunfire, #268). */

GLuint g_multiviewFBO = 0;   // vr_openxr.cpp's eye buffer; vr_screen.cpp hands fast3d back to it (none: the window)

SDL_Window *mirror_wnd = nullptr;
SDL_GLContext mirror_ctx = nullptr;
