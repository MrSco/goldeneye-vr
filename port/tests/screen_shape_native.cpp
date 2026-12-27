/* test_screen_shape.py: the loading screen (gevr_loading.cpp) and lvlRender's view shape */
#include <SDL.h>
#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "gevr_screen_fit.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

Uint32 g_ticks;
extern "C" int VrScreenShape, VrScreenFit;
int VrScreenShape, VrScreenFit;
static struct { unsigned width, height; } gfx_current_window_dimensions = { 1280, 720 };
/* SHAPE */

/* the picture: what is drawn into it, and how it is shown */
static int s_iniShape = -1;                        /* the settings file's, until it is read */
static bool s_scissorOn, s_open, s_logoDrawn;
static int s_box[4], s_drawn[4], s_logo[4], s_shown[2], s_shows;
static void drew(int x0, int y0, int x1, int y1)
{
    s_drawn[0] = std::min(s_drawn[0], x0); s_drawn[1] = std::min(s_drawn[1], y0);
    s_drawn[2] = std::max(s_drawn[2], x1); s_drawn[3] = std::max(s_drawn[3], y1);
}
void glEnable(int cap) { if (cap == GL_SCISSOR_TEST) s_scissorOn = true; }
void glDisable(int cap) { if (cap == GL_SCISSOR_TEST) s_scissorOn = false; }
void glScissor(int x, int y, int w, int h) { s_box[0] = x; s_box[1] = y; s_box[2] = x + w; s_box[3] = y + h; }
void glClear(int)
{
    if (s_scissorOn) { drew(s_box[0], s_box[1], s_box[2], s_box[3]); return; }
    s_drawn[0] = s_drawn[1] = 1 << 20; s_drawn[2] = s_drawn[3] = -1;   /* a new picture */
    s_logoDrawn = false;                               /* a fade's first has none */
}
void glBlitFramebuffer(int, int, int, int, int x0, int y0, int x1, int y1, int, int)
{
    s_logo[0] = x0; s_logo[1] = y0; s_logo[2] = x1; s_logo[3] = y1;
    s_logoDrawn = true;
    drew(x0, y0, x1, y1);
}
extern "C" {
void vrSettingsLoad(void) { if (s_iniShape >= 0) VrScreenShape = s_iniShape; s_iniShape = -1; }
void vr_screen_set_visible(int) {}
void gevrBeanSetLoadingHook(void (*)(float)) {}
void sysLogPrintf(int, const char *, ...) {}
int gevrVrLoadingFrameBegin(void) { vrSettingsLoad(); s_open = true; return 1; }   /* gevr_engine_shim.c: the session's */
void gevrVrLoadingFrameEnd(void) { s_open = false; }
void gevrLoadingBegin(void); void gevrLoadingBoot(const char *, float); void gevrLoadingEnd(void);
void gevrLoadingStatus(const char *, float); int gevrLoadingHoldFrame(void);
bool vr_screen_present_tex2d(unsigned, int w, int h)
{
    s_shows++;
    s_shown[0] = w; s_shown[1] = h;
#ifdef GEVR_FLAT
    const float shape = 16.0f / 9.0f;               /* the window's */
#else
    CHECK(s_open);
    const float shape = gevr_screen_shape_aspect();   /* the menus' and the cutscenes' */
#endif
    CHECK(fabsf((float)w / (float)h - shape) < 0.002f);
    CHECK(s_drawn[0] >= 0 && s_drawn[1] >= 0 && s_drawn[2] <= w && s_drawn[3] <= h);   /* nothing cut off */
    if (!s_logoDrawn) return true;
    CHECK(s_logo[1] == h / 2 && s_logo[0] == w - s_logo[2]);                         /* in the middle */
    CHECK((s_logo[2] - s_logo[0]) / 3 == s_logo[3] - s_logo[1]);                     /* its own shape, 384 x 128 */
    return true;
}
}
bool vr_begin_eye_render() { return true; }
void vr_end_eye_render() {}

static void load(void)
{
    gevrLoadingBegin();
    gevrLoadingStatus("Building level", 0.5f);
    gevrLoadingEnd();
    for (int i = 0; i < 9; i++) gevrLoadingHoldFrame();
}

/* src/game/lv.c lvlRender: solo, the view the tick left */
typedef float f32; typedef short s16;
struct player { s16 viewx, viewy, viewleft, viewtop; f32 fovy, aspect; } s_player, *g_CurrentPlayer = &s_player;
static float s_native, s_viAspect;
static float portNativeAspect(void) { return s_native; }
static int gevrViewsBySeat(void) { return 0; }
static bool netIsActive(void) { return false; }
static void netSpectatorFrame(void) {}
static s16 bondviewGetCurrentPlayerViewportWidth(void) { return s_player.viewx; }
static s16 bondviewGetCurrentPlayerViewportHeight(void) { return s_player.viewy; }
static s16 get_curplayer_viewport_ulx(void) { return 0; }
static s16 bondviewGetCurrentPlayerViewportUly(void) { return 10; }
static void set_cur_player_screen_size(s16, s16) {}
static void set_cur_player_viewport_size(s16, s16) {}
static void set_cur_player_aspect(f32 a) { s_player.aspect = a; }
static void viSetViewSize(s16, s16) {}
static void viSetViewPosition(s16, s16) {}
static void viSetFovY(f32) {}
static void viSetAspect(f32 a) { s_viAspect = a; }
static float render(float native, float tick)
{
    s_native = native;
    s_player = { 320, 220, 0, 10, 60.0f, tick };
    /* VIEW */
    return s_viAspect;
}

int main()
{
    s_iniShape = 1;
    gevrLoadingBoot("Connecting controllers", 0.21f);   /* the boot's first picture, before the session */
    CHECK(s_shows == 1);
    load();
    CHECK(s_shows > 3);
    const int wideLogo = s_logo[2] - s_logo[0];
    VrScreenShape = 0;                                /* changed in the options */
    load();
    CHECK(s_logo[2] - s_logo[0] == wideLogo);         /* the logo's own size stays */
    VrScreenShape = 1;
    load();

    const float full = 320.0f / 220.0f;
    CHECK(fabsf(render(16.0f / 9.0f, full) - full * 0.75f * 16.0f / 9.0f) < 1e-4f);   /* a cutscene out of stereo play */
    CHECK(fabsf(render(4.0f / 3.0f, full) - full) < 1e-4f);
    CHECK(render(0.0f, full) == full);                /* stereo: the eyes' own, set after */
#ifdef GEVR_FLAT
    puts("PASS: a flat game's loading pictures are 16:9");
#else
    puts("PASS: the headset's loading pictures and a cutscene's first frame have the screen's shape");
#endif
    return 0;
}
