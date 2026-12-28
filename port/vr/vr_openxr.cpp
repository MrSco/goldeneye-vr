#include "gevr_control.h"
#if defined(ANDROID) || defined(GEVR_PCVR)
#include "gevr_pause_menu.h"
#endif
// ============================================================================
// VR OpenXR - Perfect Dark VR By Alex_Le_Tux
// Unified: Android (OpenGL ES + OpenXR) / Windows (OpenGL + OpenXR)
//
// Vendored from Alex-LeTux/perfect_dark_VR (branch `port`) and adapted for
// GoldenEye. MIT licensed; the upstream notice is in port/vr/LICENSE and the
// provenance and list of changes are in port/vr/README.md.
// ============================================================================

#ifdef ANDROID
#  define XR_USE_PLATFORM_ANDROID 1
#  define XR_USE_GRAPHICS_API_OPENGL_ES 1
#elif defined(GEVR_VISIONOS)
// Vision Pro, native (docs/visionos-native.md): OpenGL ES through ANGLE, and
// the EGL binding (CMakeLists.txt defines both) to port/visionos's runtime
#elif !defined(_WIN32)
// Linux (and Steam Frame): desktop GL on SDL's X11 window (GLX)
#  ifndef XR_USE_PLATFORM_XLIB
#    define XR_USE_PLATFORM_XLIB
#  endif
#  ifndef XR_USE_GRAPHICS_API_OPENGL
#    define XR_USE_GRAPHICS_API_OPENGL
#  endif
#else
#  ifndef XR_USE_PLATFORM_WIN32
#    define XR_USE_PLATFORM_WIN32
#  endif
#  ifndef XR_USE_GRAPHICS_API_OPENGL
#    define XR_USE_GRAPHICS_API_OPENGL
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#endif

// ============================================================================
// INCLUDES
// ============================================================================

// Standard Library
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <array>
#include <algorithm>
#include <chrono>

#ifdef ANDROID
// Android Platform
//#  include <android/log.h>
#  include <android/native_window.h>
#  include <jni.h>
// Graphics APIs
#  include <EGL/egl.h>
#  include <GLES3/gl3.h>
#elif defined(GEVR_VISIONOS)
// Vision Pro: glad loads ANGLE's GL, as for fast3d; EGL for the session's binding
#  include "../vr/vr_log.h"
#  include "../fast3d/glad/glad.h"
#  include <EGL/egl.h>
#  include <cstdio>
#include "vr_runtime_launcher.h"
#include <PR/ultratypes.h>
#include <PR/os.h>
#elif !defined(_WIN32)
// Linux: glad first, then GLX (openxr_platform.h's Xlib binding needs both)
#  include "../vr/vr_log.h"
#  include "../fast3d/glad/glad.h"
#  include <X11/Xlib.h>
#  include <GL/glx.h>
// Xlib's macros that collide with names in this file and the game's headers
#  undef None
#  undef Bool
#  undef Status
#  undef Success
#  undef Always
#  include <cstdio>
#include "vr_runtime_launcher.h"
#include <PR/ultratypes.h>
#include <PR/os.h>
#else
// Windows API (unknwn.h: openxr_platform.h's Win32 types use IUnknown, which
// WIN32_LEAN_AND_MEAN leaves out of windows.h)
#  include <windows.h>
#  include <unknwn.h>
#  include <wingdi.h>
#  include "../vr/vr_log.h"
// Graphics APIs
#  include "../fast3d/glad/glad.h"
#  include <GL/gl.h>
#  include <cstdio>
#include "vr_runtime_launcher.h"
#include <PR/ultratypes.h>
#include <PR/os.h>   // OSViMode (g_ViModes below; the Quest gets it through gevr_pause_menu.h)
#endif


#include "../port/fast3d/gfx_rendering_api.h"
#include "../port/fast3d/gfx_pc.h"

// OpenXR Runtime
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "../fast3d/gevr_mv_emu.h"

// Project
#include "vr_openxr.h"
#include "vr_input.h"
#include "vr_log.h"
#include "vr_hub.h"
#include "vr_screen.h"
#include "vr_mr.h"
#include "gevr_render_size.h"
#include "gevr_locomotion.h"
#include "gevr_camera_collision.h"
#include "gevr_bean_control.h"
#include "gevr_frame_timing.h"
#include "gevr_xr_metrics.h"
#include "gevr_hud_bounds.h"
#include "gevr_settings.h"                           // the graphics defaults' Auto (gevrAutoRefreshHz ...)
#include "gevr_house.h"                              // the scene pass's whole house, room by room (docs/house-mixed-reality.md)
#include "gevr_house_stairs.h"                       // its stairs, found in the mesh
#include "gevr_envdepth.h"                           // the room's depth hiding the game (XR_META_environment_depth)
extern "C" int gevrHouseFadeNoDepth;                 // gfx_opengl.cpp: a fading draw writes no depth over the room
extern "C" int VrHouseDepth;                         // vr_settings: the house's Depth occlusion

// Which build's GL and runtime the code below is for:
//   GEVR_XR_ES  OpenGL ES 3.0 swapchains and the Quest's GL paths: the Quest,
//               and Vision Pro (ANGLE on Metal, whose runtime, port/visionos,
//               reads images bottom-up as the Quest's does)
//   GEVR_XR_PC  desktop GL on a PC runtime (SteamVR, Meta's, VDXR): their
//               quirks, the mirror window, the eye dump
#if defined(ANDROID) || defined(GEVR_VISIONOS)
#define GEVR_XR_ES 1
#endif
#if defined(GEVR_PCVR) && !defined(GEVR_VISIONOS)
#define GEVR_XR_PC 1
#endif

extern "C" void sysFatalError(const char *fmt, ...) __attribute__((noreturn));

extern "C" struct GfxRenderingAPI* gfx_get_current_rendering_api(void);

// ============================================================================
// LOGGING
// ============================================================================

#define XR_CHECK(call) \
do { \
    XrResult r = (call); \
    if (XR_FAILED(r)) { \
        LOGE("%s failed: %d", #call, (int)r); \
        return; \
    } \
} while (0)

#define XR_CHECK_R(call, retval) \
do { \
    XrResult r = (call); \
    if (XR_FAILED(r)) { \
        LOGE("%s failed: %d", #call, (int)r); \
        return (retval); \
    } \
} while (0)

// ============================================================================
// GLOBAL STATE - Core VR State
// ============================================================================

VRState g_vrState = {};
static bool g_vrInitialized = false;
extern "C" void vr_shutdown();
extern "C" void vr_exit_teardown(void);

// ============================================================================
// GLOBAL STATE - others
// ============================================================================
extern bool vr_dl_is_pause_or_menu;
extern int VrIsPaused;
extern bool copy_fbo_menu;
// ============================================================================
// GLOBAL STATE - Platform-specific context
// ============================================================================

#ifdef ANDROID
extern JavaVM*        g_vm;
extern jobject        g_activity;
extern ANativeWindow* g_window;
extern "C" void vr_android_context_from_sdl(void);
extern "C" int gevrAndroidJava;
#if defined(ANDROID) && defined(GEVR_NATIVE_SERVICES)
extern "C" void pcReportForeground(int active);   // port/pc/pc_reports.cpp
#endif
#else
#ifdef _WIN32
static HGLRC g_xr_hglrc = nullptr;
static HDC   g_xr_hdc   = nullptr;
#endif
extern SDL_Window *wnd;
#ifndef GEVR_VISIONOS
extern "C" void pcReportForeground(int active);   // port/pc/pc_reports.cpp
void pcReportCleanExit(void);                      // port/pc/pc_reports.cpp
#endif
extern SDL_GLContext ctx;
#endif
#if defined(ANDROID) || defined(GEVR_VISIONOS)
static EGLDisplay g_sessionEglDisplay = EGL_NO_DISPLAY;
static EGLContext g_sessionEglContext  = EGL_NO_CONTEXT;
static EGLConfig  g_eglConfigForWindow = (EGLConfig)0;
#endif

// ============================================================================
// GLOBAL STATE - Render Targets
// ============================================================================

static float g_eyeProjMtx[2][16] = {};
static float g_eyeViewMtx[2][16] = {};
extern float s_eye_offsets[8];
float XrFov = 0.0f;
float XrAspect = 1.0f;
float g_eyeTanHalfFov[2];
float ipd_meters = 0.0f;;
float VrStereoCrosshair = 0.70f;
extern int VrLeftHandedMode;

uint32_t VrRecommendedW = 0;
uint32_t VrRecommendedH = 0;
int VrSmallW = 0;
int VrSmallH = 0;
int32_t g_internalRenderWidth  = 0;
int32_t g_internalRenderHeight = 0;
float RENDER_SCALE = 1.0f;
extern "C" int VrEyeMsaa;          // vr_settings: the launcher's Anti-aliasing (EyeMsaa)
extern "C" int VrResetRenderScale; // vr_settings: the test build's RenderScale key was read
extern "C" float VrRenderScale;    // vr_settings: Resolution (EyeResolution), 0 = the config's
static uint32_t g_systemMaxRenderWidth = 0, g_systemMaxRenderHeight = 0;

// The runtime's name for the headset ("Oculus Quest2", "Meta Quest 3", ...):
// the watch's Controls page draws that headset's controllers (gevr_touch.c).
static char g_hmdName[XR_MAX_SYSTEM_NAME_SIZE];

extern "C" const char *gevrHmdName(void)
{
    return g_hmdName;
}
static uint32_t g_maxRenderWidth = 0, g_maxRenderHeight = 0;
extern "C" int vr_get_internal_render_width()  { return g_internalRenderWidth; }
extern "C" int vr_get_internal_render_height() { return g_internalRenderHeight; }
extern "C" s32 videoInitDisplayModes(void);

#ifdef ANDROID
extern "C"
JNIEXPORT jint JNICALL
Java_org_libsdl_app_SDLSurface_get_1targetW(JNIEnv* env, jobject thiz) {
    return g_internalRenderWidth;
}

extern "C"
JNIEXPORT jint JNICALL
Java_org_libsdl_app_SDLSurface_get_1targetH(JNIEnv* env, jobject thiz) {
    return g_internalRenderHeight;
}
#endif

// ============================================================================
// GLOBAL STATE - OVR_multiview
// ============================================================================
extern bool     use_multiview;
static uint32_t g_acquiredSwapchainImageIndex = 0;
// Tracks whether a swapchain image is currently checked out from the runtime, so a
// teardown that lands mid-frame can hand it back instead of destroying it underneath.
static bool     g_swapchainImageAcquired     = false;
GLuint          g_multiviewFBO               = 0;
static GLuint   g_multiviewDepthArray        = 0;
GLuint          g_currentMultiviewSwapchainTex = 0;
extern "C" void gfx_opengl_connect_multiview_fbo(GLuint fbo_id, uint32_t width, uint32_t height);

// ============================================================================
// GLOBAL STATE - Depth / scale
// ============================================================================
float g_camZNear = 10.0f;
float g_camZFar  = 10000.0f;
float vr_world_scale = 0.0f;

// ============================================================================
// GLOBAL STATE - MSAA
// ============================================================================
typedef void (*PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)(GLenum, GLenum, GLuint, GLint, GLint, GLsizei);
extern PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC glFramebufferTextureMultiviewOVR;

typedef void (*PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC)(GLenum, GLenum, GLuint, GLint, GLsizei, GLint, GLsizei);
extern PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC pfnFramebufferTextureMultisampleMultiviewOVR;

extern uint32_t gfx_msaa_level;

// ============================================================================
// GLOBAL STATE - Rendering & Swapchains
// ============================================================================
#ifdef GEVR_XR_ES
static bool g_swapchainImagesInit[1] = { false };
static std::vector<XrSwapchainImageOpenGLESKHR> g_swapchainImages[1];
#else
static bool g_swapchainImagesInit[1] = { false };
static std::vector<XrSwapchainImageOpenGLKHR> g_swapchainImages[1];
#endif

bool g_frameStarted = false;
// The next frame's poses, located before its xrWaitFrame for the frame pump's
// early game tick (vr_prepare_next_frame); current for the game until it begins.
static bool g_posesEarly = false;
static XrTime g_posesEarlyTime = 0, g_lastWaitDisplayTime = 0;
static unsigned g_posesEarlyMissed = 0;   // the wait returned another display time
static bool g_posesRelocate = false;      // vr_relocate_on_begin: locate again at the begin
static bool vr_locate_frame_poses(XrTime t, bool outside);
static XrFrameState g_frameState   = { XR_TYPE_FRAME_STATE };
static std::array<XrView, 2> g_frameViews = { XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW} };
static uint64_t g_viewsLocates, g_viewsLocatedAt;   // locates asked, and the last that knew the head
// GoldenEye stereo: the views the game's camera was built from, and the views of
// the eye image actually in the swapchain. The game runs at 60 Hz against a
// 72+ Hz display and builds its camera a frame or more before the image is
// submitted, so declaring this XR frame's pose made the compositor reproject an
// older image as if it were current: the world jumped (stereo "flicker").
// Perfect Dark renders every XR frame and never hit it.
static std::array<XrView, 2> g_cameraViews = { XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW} };
static std::array<XrView, 2> g_renderedViews = { XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW} };
static bool g_haveCameraViews = false;
static bool g_haveRenderedViews = false;

static XrReferenceSpaceType gPlaySpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
static bool g_colorSpaceExtSupported = false;

// ============================================================================
// GLOBAL STATE - MENU Rendering & Swapchains
// ============================================================================

#ifdef GEVR_XR_ES
static bool g_menuSwapchainIsSrgb = false;
static bool g_srgbWritesRaw = false;   // sRGB write control off: writes to sRGB images are not encoded
#endif
static uint32_t g_menuSwapchainWidth  = 0;
static uint32_t g_menuSwapchainHeight = 0;
extern GLuint gfx_opengl_get_vr_menu_texture(void);  // Left-hand HUD texture
extern GLuint gfx_opengl_get_vr_menu_texture_R(void);// Right-hand HUD texture
extern GLuint gfx_opengl_get_vr_menu_texture_H(void);// Head HUD texture
extern GLuint gfx_opengl_get_vr_menu_texture_P(void);// weapon panel texture (issue #10)
extern GLuint gfx_vr_scope_texture(int hand);        // a hand's scope image (issue #40): GUNRIGHT 0, GUNLEFT 1
#include "gevr_scope.h"                              // bondview2.c: the per-hand scope (lens, gun pose, lensTan)
#define GEVR_SCOPE_RES 512                           // gfx_opengl.cpp's scope target
#define GEVR_SCOPE_MIN_DEPTH_M 0.12f                 // the lens's nearest edge stays this far ahead of the eyes
#define GEVR_SCOPE_TURN_M 0.08f                      // ... and turns toward them within this of it
extern bool is_weapon_hud;
float VrHudDistance = 0.8f;

// GLOBAL STATE - MENU Rendering Swapchains
static XrSwapchain g_menuSwapchain  = XR_NULL_HANDLE; // Left-hand HUD
static XrSwapchain g_menuSwapchainR = XR_NULL_HANDLE; // Right-hand HUD
static XrSwapchain g_menuSwapchainH = XR_NULL_HANDLE; // Head-locked HUD
static XrSwapchain g_menuSwapchainP = XR_NULL_HANDLE; // weapon panel (issue #10)
static XrSwapchain g_scopeSwapchain[2] = { XR_NULL_HANDLE, XR_NULL_HANDLE }; // scope lenses (issue #40), per hand

#ifdef GEVR_XR_ES
static std::vector<XrSwapchainImageOpenGLESKHR> g_menuSwapchainImages;
static std::vector<XrSwapchainImageOpenGLESKHR> g_menuSwapchainImagesR;
static std::vector<XrSwapchainImageOpenGLESKHR> g_menuSwapchainImagesH;
static std::vector<XrSwapchainImageOpenGLESKHR> g_menuSwapchainImagesP;
static std::vector<XrSwapchainImageOpenGLESKHR> g_scopeSwapchainImages[2];
#else
static std::vector<XrSwapchainImageOpenGLKHR> g_menuSwapchainImages;
static std::vector<XrSwapchainImageOpenGLKHR> g_menuSwapchainImagesR;
static std::vector<XrSwapchainImageOpenGLKHR> g_menuSwapchainImagesH;
static std::vector<XrSwapchainImageOpenGLKHR> g_menuSwapchainImagesP;
static std::vector<XrSwapchainImageOpenGLKHR> g_scopeSwapchainImages[2];
#endif

// ============================================================================
// GLOBAL STATE - Miroir layers
// ============================================================================
static XrCompositionLayerQuad g_lastMenuLayerL{};
static XrCompositionLayerQuad g_lastMenuLayerR{};
static XrCompositionLayerQuad g_lastMenuLayerH{};
static bool g_lastSubmitMenuL = false;
static bool g_lastSubmitMenuR = false;
static bool g_lastSubmitMenuH = false;
static std::array<XrView, 2> g_lastViews{};
extern "C" int gfx_sdl_get_mirror_eye();

// ============================================================================
// HEAD TRACKING - State
// ============================================================================

XrQuaternionf vr_HMD_rot_Q = { 0, 0, 0, 1 };
XrVector3f gHeadPos = { 0, 0, 0 };
bool positionValid = false;
bool orientationValid = false;

XrQuaternionf gRawHeadQ = { 0, 0, 0, 1 };
float g_yawOffsetDegrees = 0.0f;

// ============================================================
// FLOOR-REFERENCED HEAD HEIGHT
// ============================================================
// LOCAL_FLOOR/STAGE put the origin on the physical floor, so the runtime's Y is
// already the true head height and nothing has to be calibrated or remembered.
// A plain LOCAL space puts the origin wherever the head was when the space was
// created, so there we calibrate once per level: the median head Y over ~1 s is
// taken to be a standing pose. Median, not maximum -- a running maximum latches
// onto a physical jump and never comes back down, which is what used to leave
// the player permanently shorter for the rest of the session.
bool  gVrFloorRelativeSpace = false;
float gVrHeadHeightCm       = VR_NOMINAL_HEAD_HEIGHT_CM;

extern "C" float VrPlayerHeight;   // your standing height, cm (bondwalk.c)

#define VR_HEIGHT_CALIB_SAMPLES 90   // ~1 s of frames

static float sHeightCalibSamples[VR_HEIGHT_CALIB_SAMPLES];
static int   sHeightCalibCount  = 0;
static bool  sHeightCalibDone   = false;
static float sHeightCalibOffset = VR_NOMINAL_HEAD_HEIGHT_CM;

// The recenter alone, as a quaternion: play space -> recentered play space.
// vr_HMD_rot_Q is this times gRawHeadQ, so anything that starts from a vector
// already expressed in play space wants THIS, not vr_HMD_rot_Q -- applying the
// latter would fold the head yaw in a second time.
XrQuaternionf vr_recenter_rot_Q = { 0, 0, 0, 1 };

// Head linear velocity in play space, raw OpenXR axes, m/s. Subtract it from a
// controller's play-space velocity to get motion relative to the body.
float vr_head_velocity_play[3] = { 0.0f, 0.0f, 0.0f };

// ============================================================
// SMOOTHING HMD — When zoom is enabled
// ============================================================
#define HMD_SMOOTH_ALPHA_POS  0.05f   // Position
#define HMD_SMOOTH_ALPHA_ROT  0.05f   // Rotation

static float          sSmoothedHeadPos[3]  = {0, 0, 0};
static XrQuaternionf  sSmoothedHeadQ       = {0, 0, 0, 1};
static bool           sSmoothedHeadInit    = false;
extern void QuatSlerp(const float a[4], const float b[4], float t, float out[4]);
extern int vr_button_R_grip;
extern int vr_button_L_grip;
extern bool WepCanZoom;
// ============================================================================
// vr_is_initialized
// ============================================================================

extern "C" bool vr_is_initialized() {
    return g_vrInitialized;
}

// ============================================================================
// OpenXR Empty Frame
// ============================================================================

static inline void vr_end_empty_frame(XrTime t)
{
    XrFrameEndInfo endInfo{ XR_TYPE_FRAME_END_INFO };
    endInfo.displayTime            = t;
    endInfo.environmentBlendMode   = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    endInfo.layerCount             = 0;
    endInfo.layers                 = nullptr;
    xrEndFrame(g_vrState.session, &endInfo);
    gevrFrameTimingSubmit(0, 0);
}

// ============================================================================
// PC : Detect Runtime Steam VR / Meta oculus
// ============================================================================

enum class XrRuntimeType {
    Unknown,
    MetaOculusQuest,  // "Oculus" runtimeName
    SteamVR,          // "SteamVR" runtimeName
    VirtualDesktopXR, // "VirtualDesktopXR" runtimeName
};

static XrRuntimeType gActiveRuntime = XrRuntimeType::Unknown;

bool is_meta_runtime = false;
// GoldenEye: the curved virtual screen is a cylinder layer (VrScreenCurve).
static bool g_cylinderSupported = false;
// GoldenEye: the room's passthrough feed behind the virtual screen
// (VrScreenPassthrough). Cleared again if creating it fails.
static bool g_passthroughSupported = false;
static bool g_envDepthSupported = false;
// XR_META_boundary_visibility (vr_boundary_tick), declared here: the vendored openxr.h predates it
#define GEVR_XR_BOUNDARY_VISIBILITY_NAME "XR_META_boundary_visibility"
enum { GEVR_BOUNDARY_NOT_SUPPRESSED = 1, GEVR_BOUNDARY_SUPPRESSED = 2 };   // XrBoundaryVisibilityMETA
static const XrResult GEVR_XR_BOUNDARY_SUPPRESSION_NOT_ALLOWED = (XrResult)1000528000;
typedef XrResult (XRAPI_PTR *PFN_gevrRequestBoundaryVisibility)(XrSession session, int32_t visibility);
static bool g_boundaryVisSupported = false;    // XR_META_environment_depth: the room's depth each frame (Quest 3/3S)
static bool g_sceneSupported = false;
static bool g_sceneStorageSupported = false;   // XR_FB_spatial_entity_storage: queries name where the room is kept (local)
static bool g_sceneCaptureSupported = false;   // XR_FB_scene_capture: Space Setup started from the game (the house's re-scan)
static bool g_sceneMeshSupported = false;   // XR_META_spatial_entity_mesh: the room's scanned mesh (Quest 3)
// Application SpaceWarp (XR_FB_space_warp): the runtime synthesizes every
// other displayed frame from the app's motion vectors and depth, so the app
// renders at half the display rate (vr_spacewarp_*, below).
static bool g_spaceWarpSupported = false;
static uint32_t g_spaceWarpWidth = 0, g_spaceWarpHeight = 0;   // recommended motion-vector size
// XR_EXT_performance_settings: the CPU level asked as a session begins (vr_request_cpu_level).
static bool g_perfSettingsSupported = false;
extern "C" int VrCpuLevel;         // vr_settings: goldeneye-vr.ini CpuLevel
static XrPassthroughFB g_passthrough = XR_NULL_HANDLE;
static XrPassthroughLayerFB g_passthroughLayer = XR_NULL_HANDLE;
static bool g_passthroughRunning = false;
static bool g_refreshRateSupported = false;
static std::vector<float> g_supportedRefreshRates;
static bool g_refreshRatesEnumerated = false;
static float g_sessionRefreshPreference = 0.0f;
static int g_refreshAsked = 0;      // gevrWantedRefreshHz() at the last request
/*
 * Display refresh rate (VrRefreshRate, goldeneye-vr.ini; 0 = the runtime's).
 * The game runs at 60 Hz. At 72 Hz every sixth displayed frame
 * repeats a game frame; head turns are reprojected, but anything moving on
 * its own - the hands and guns above all - judders at that 12 Hz beat. At
 * 120 Hz each game frame is shown exactly twice.
 */
extern int VrRefreshRate;
static void vr_request_refresh_rate(void);
/* the launcher's Start (vr_menus.cpp): the session began before it was shown */
extern "C" void vr_apply_refresh_rate(void) { vr_request_refresh_rate(); }
static bool vr_cache_refresh_rates(void)
{
    if (g_refreshRatesEnumerated) return true;
    if (!g_refreshRateSupported || g_vrState.session == XR_NULL_HANDLE) return false;
    PFN_xrVoidFunction proc = nullptr;
    XrResult result = xrGetInstanceProcAddr(g_vrState.instance, "xrEnumerateDisplayRefreshRatesFB",
                                          &proc);
    const auto enumRates = reinterpret_cast<PFN_xrEnumerateDisplayRefreshRatesFB>(proc);
    if (XR_FAILED(result) || !enumRates) {
        LOGE("display: refresh-rate enumeration unavailable (%d)", (int)result);
        return false;
    }
    uint32_t n = 0;
    result = enumRates(g_vrState.session, 0, &n, nullptr);
    if (XR_FAILED(result)) {
        LOGE("display: enumerating refresh-rate count failed (%d)", (int)result);
        return false;
    }
    std::vector<float> rates(n);
    result = enumRates(g_vrState.session, n, &n, rates.data());
    if (XR_FAILED(result) || n > rates.size()) {
        LOGE("display: enumerating refresh rates failed (%d)", (int)result);
        return false;
    }
    rates.resize(n);
    g_supportedRefreshRates.clear();
    for (float rate : rates) {
        if (std::isfinite(rate) && rate > 0.0f && rate < float(INT32_MAX)) {
            g_supportedRefreshRates.push_back(rate);
            LOGI("display: %.2f Hz available", rate);
        }
    }
    std::sort(g_supportedRefreshRates.begin(), g_supportedRefreshRates.end());
    g_refreshRatesEnumerated = true;
    return true;
}

extern "C" int vr_get_supported_refresh_rates(int *rates, int capacity)
{
    int count = 0, previous = -1;
    for (float rate : g_supportedRefreshRates) {
        const int hz = (int)std::lround(rate);
        if (hz == previous) continue;
        previous = hz;
        if (rates && count < capacity) rates[count] = hz;
        ++count;
    }
    return count;
}

static void vr_request_refresh_rate(void)
{
    if (!g_refreshRateSupported || !g_vrState.sessionRunning) return;
    // Enumerate even in Auto so the launcher can offer the session's real rates.
    const bool haveRates = vr_cache_refresh_rates();
    float desired = 0.0f;
    const int wanted = gevrWantedRefreshHz();   // the rate chosen, held to 120 Hz with Bean on a standalone headset
    g_refreshAsked = wanted;
    if (wanted > 0) {
        if (!haveRates) return;
        const auto rate = std::find_if(g_supportedRefreshRates.begin(), g_supportedRefreshRates.end(),
                                      [wanted](float hz) { return std::fabs(hz - float(wanted)) < 0.5f; });
        if (rate == g_supportedRefreshRates.end()) {
            LOGI("display: %d Hz not offered, leaving runtime rate unchanged", wanted);
            return;
        }
        desired = *rate;
    } else if (gevrAutoRefreshHz() > 0 && haveRates
               && std::any_of(g_supportedRefreshRates.begin(), g_supportedRefreshRates.end(),
                              [](float hz) { return std::fabs(hz - float(gevrAutoRefreshHz())) < 0.5f; })) {
        // Auto on a headset with a measured default (gevr_settings.c gevrAutoRefreshHz:
        // Quest 3 90 Hz, Quest 2 and Pro 72 Hz)
        desired = float(gevrAutoRefreshHz());
    } else if (g_sessionRefreshPreference == 0.0f) {
        return; // A fresh Auto session must not override an external profile.
    }
    PFN_xrVoidFunction proc = nullptr;
    XrResult result = xrGetInstanceProcAddr(g_vrState.instance, "xrRequestDisplayRefreshRateFB",
                                          &proc);
    const auto request = reinterpret_cast<PFN_xrRequestDisplayRefreshRateFB>(proc);
    if (XR_FAILED(result) || !request) {
        LOGE("display: refresh-rate request unavailable (%d)", (int)result);
        return;
    }
    result = request(g_vrState.session, desired);
    if (XR_FAILED(result)) {
        LOGE("display: requesting %.2f Hz failed (%d)", desired, (int)result);
        return;
    }
    g_sessionRefreshPreference = desired;
    LOGI("display: requested %.2f Hz%s", desired, desired == 0.0f ? " (Auto, no app preference)" : "");
}

/* Bean turned on or off in play changes the rate asked for (gevrWantedRefreshHz); once a second */
static void vr_follow_refresh_rate(void)
{
    if (gevrWantedRefreshHz() != g_refreshAsked) vr_request_refresh_rate();
}

/* Each session's CPU level (goldeneye-vr.ini CpuLevel; files/gevr_cpulevel.txt
 * overrides it for profiling). Unplugged, Quest caps the CPU at the level its
 * governor picks from the game's load, which SpaceWarp keeps low, and a busy
 * view overruns before the level rises; sustained high lifts the cap. The GPU
 * is left to the runtime: 545 MHz is already its battery ceiling (2026-10-17). */
static void vr_request_cpu_level(void)
{
    if (!g_perfSettingsSupported || !g_vrState.sessionRunning) return;
    int level = VrCpuLevel;
    if (FILE *control = gevrBeanControlOpen("gevr_cpulevel.txt")) {
        int v = 0;
        if (fscanf(control, "%d", &v) == 1) level = v < 0 ? -1 : v > 2 ? 2 : v;
        fclose(control);
    }
    if (level < 0) {
        LOGI("perf: no CPU level requested");
        return;
    }
    PFN_xrVoidFunction proc = nullptr;
    XrResult result = xrGetInstanceProcAddr(g_vrState.instance, "xrPerfSettingsSetPerformanceLevelEXT", &proc);
    const auto set = reinterpret_cast<PFN_xrPerfSettingsSetPerformanceLevelEXT>(proc);
    if (XR_FAILED(result) || !set) {
        LOGE("perf: level request unavailable (%d)", (int)result);
        return;
    }
    static const XrPerfSettingsLevelEXT levels[] = {XR_PERF_SETTINGS_LEVEL_POWER_SAVINGS_EXT,
        XR_PERF_SETTINGS_LEVEL_SUSTAINED_LOW_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT};
    result = set(g_vrState.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, levels[level]);
    if (XR_FAILED(result)) LOGE("perf: CPU level %d refused (%d)", level, (int)result);
    else LOGI("perf: CPU level %d requested", level);
}

// XR_SESSION_STATE_FOCUSED: the game has the controllers (not the system menu).
static bool g_sessionFocused = false;
extern "C" int gevrVrSessionFocused(void) { return g_sessionFocused ? 1 : 0; }
// The Quest menu may take focus while the session continues running.
extern "C" int gevrVrSessionRunning(void) { return g_vrState.sessionRunning ? 1 : 0; }

/*
 * The game links its own atan2f (src/game/math_atan2f.c, range 0..2pi, as on
 * the N64), acosf and asinf into this library, and they replace libm's for the
 * VR code too. Use the double versions, which it does not define: with the
 * game's atan2f every point left of centre on the curved screen came out near
 * 2pi, far off the edge, and the pointer's dot vanished there.
 */
static inline float vr_atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }
static inline float vr_asinf(float s) { return (float)asin((double)s); }
extern "C" int vr_screen_curve_supported(void) { return g_cylinderSupported ? 1 : 0; }

static void vr_detect_runtime() {
    XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};
    if (XR_SUCCEEDED(xrGetInstanceProperties(g_vrState.instance, &props))) {
        LOGI("OpenXR Runtime: %s (ver %u.%u.%u)",
             props.runtimeName,
             XR_VERSION_MAJOR(props.runtimeVersion),
             XR_VERSION_MINOR(props.runtimeVersion),
             XR_VERSION_PATCH(props.runtimeVersion));

        if (strstr(props.runtimeName, "Oculus")) {
            gActiveRuntime = XrRuntimeType::MetaOculusQuest;
#ifndef ANDROID   // the menu-blur copy is for Meta's PC runtime; the Quest never took it
            is_meta_runtime = true;
#endif
            LOGI("Detected runtime: Meta/Oculus");
        } else if (strstr(props.runtimeName, "VirtualDesktopXR")){
            gActiveRuntime = XrRuntimeType::VirtualDesktopXR;
            is_meta_runtime = false;
            LOGI("Detected runtime: VirtualDesktopXR");
        } else if (strstr(props.runtimeName, "visionOS")) {
            // port/visionos's own runtime (Vision Pro, native): no SteamVR quirks;
            // its quads, sub-images and screen take any size, as the Quest's
            gActiveRuntime = XrRuntimeType::Unknown;
            is_meta_runtime = false;
            LOGI("Detected runtime: visionOS (port/visionos)");
        } else if (strstr(props.runtimeName, "SteamVR")){
            gActiveRuntime = XrRuntimeType::SteamVR;
            is_meta_runtime = false;
            LOGI("Detected runtime: SteamVR");
        }else{
            gActiveRuntime = XrRuntimeType::SteamVR;
            is_meta_runtime = false;
            LOGI("Detected runtime: UNKNOWN, set to SteamVR by default");
        }
    }
}

// ============================================================================
// EXTENSIONS - OpenXR Instance Setup
// ============================================================================

static std::vector<const char*> vr_enumerate_extensions()
{
    LOGI("Querying available OpenXR extensions");
    g_refreshRateSupported = false;
    g_cylinderSupported = false;
    g_colorSpaceExtSupported = false;
    g_passthroughSupported = false;
    g_spaceWarpSupported = false;

    uint32_t extensionCount = 0;
    XrResult result = xrEnumerateInstanceExtensionProperties(nullptr, 0, &extensionCount, nullptr);
    if (XR_FAILED(result)) {
        LOGE("xrEnumerateInstanceExtensionProperties(count) failed: %d", (int)result);
        return {};
    }

    std::vector<XrExtensionProperties> extensionProperties(
            extensionCount, { XR_TYPE_EXTENSION_PROPERTIES }
    );
    result = xrEnumerateInstanceExtensionProperties(
            nullptr, extensionCount, &extensionCount, extensionProperties.data()
    );
    if (XR_FAILED(result) || extensionCount > extensionProperties.size()) {
        LOGE("xrEnumerateInstanceExtensionProperties(data) failed: %d", (int)result);
        return {};
    }
    extensionProperties.resize(extensionCount);

    LOGI("Found %u OpenXR extensions", extensionCount);
    for (const auto& ext : extensionProperties) LOGI("  available: %s v%u", ext.extensionName, ext.extensionVersion);

    std::vector<const char*> enabledExts;

#ifdef ANDROID
    const char* requiredExts[] = {
            "XR_KHR_android_create_instance",
            "XR_KHR_opengl_es_enable"
    };
#elif defined(GEVR_VISIONOS)
    // port/visionos's runtime: ES swapchains, the EGL context as the binding
    const char* requiredExts[] = {
        "XR_KHR_opengl_es_enable",
        "XR_MNDX_egl_enable"
    };
#else
    const char* requiredExts[] = {
        "XR_KHR_opengl_enable"
    };
#endif

    for (const auto& ext : extensionProperties) {
        if (std::strcmp(ext.extensionName, XR_META_PERFORMANCE_METRICS_EXTENSION_NAME) == 0)
            enabledExts.push_back(XR_META_PERFORMANCE_METRICS_EXTENSION_NAME);
        for (const char* required : requiredExts) {
            if (std::strcmp(ext.extensionName, required) == 0) {
                enabledExts.push_back(required);
                LOGI("Extension enabled: %s", required);
            }
        }
        if (std::strcmp(ext.extensionName, "XR_EXT_local_floor") == 0) {
            enabledExts.push_back("XR_EXT_local_floor");
        }
        if (std::strcmp(ext.extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
            g_refreshRateSupported = true;
            LOGI("Extension enabled: %s", XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        }
        if (std::strcmp(ext.extensionName, XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME);
            g_cylinderSupported = true;
            LOGI("Extension enabled: %s", XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME);
        }
        if (std::strcmp(ext.extensionName, "XR_FB_color_space") == 0) {
            enabledExts.push_back("XR_FB_color_space");
            g_colorSpaceExtSupported = true;
            LOGI("Extension enabled: XR_FB_color_space");
        }
        if (std::strcmp(ext.extensionName, XR_FB_PASSTHROUGH_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_FB_PASSTHROUGH_EXTENSION_NAME);
            g_passthroughSupported = true;
            LOGI("Extension enabled: %s", XR_FB_PASSTHROUGH_EXTENSION_NAME);
        }
        if (std::strcmp(ext.extensionName, GEVR_XR_BOUNDARY_VISIBILITY_NAME) == 0) {
            enabledExts.push_back(GEVR_XR_BOUNDARY_VISIBILITY_NAME);
            g_boundaryVisSupported = true;
            LOGI("Extension enabled: %s", GEVR_XR_BOUNDARY_VISIBILITY_NAME);
        }
        if (std::strcmp(ext.extensionName, XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME);
            g_envDepthSupported = true;
            LOGI("Extension enabled: %s", XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME);
        }
    }
    {
        bool hasSpEnt = false, hasSpQuery = false, hasSpCont = false, hasScene = false, hasMesh = false, hasStorage = false;
        for (const auto& ext : extensionProperties) {
            if (std::strcmp(ext.extensionName, XR_FB_SPATIAL_ENTITY_STORAGE_EXTENSION_NAME) == 0) hasStorage = true;
            if (std::strcmp(ext.extensionName, XR_META_SPATIAL_ENTITY_MESH_EXTENSION_NAME) == 0) hasMesh = true;
            if (std::strcmp(ext.extensionName, XR_FB_SPATIAL_ENTITY_EXTENSION_NAME) == 0) hasSpEnt = true;
            if (std::strcmp(ext.extensionName, XR_FB_SPATIAL_ENTITY_QUERY_EXTENSION_NAME) == 0) hasSpQuery = true;
            if (std::strcmp(ext.extensionName, XR_FB_SPATIAL_ENTITY_CONTAINER_EXTENSION_NAME) == 0) hasSpCont = true;
            if (std::strcmp(ext.extensionName, XR_FB_SCENE_EXTENSION_NAME) == 0) hasScene = true;
            if (std::strcmp(ext.extensionName, XR_FB_SCENE_CAPTURE_EXTENSION_NAME) == 0) g_sceneCaptureSupported = true;
        }
        if (hasSpEnt && hasSpQuery && hasSpCont && hasScene) {
            enabledExts.push_back(XR_FB_SPATIAL_ENTITY_EXTENSION_NAME);
            enabledExts.push_back(XR_FB_SPATIAL_ENTITY_QUERY_EXTENSION_NAME);
            enabledExts.push_back(XR_FB_SPATIAL_ENTITY_CONTAINER_EXTENSION_NAME);
            enabledExts.push_back(XR_FB_SCENE_EXTENSION_NAME);
            g_sceneSupported = true;
            LOGI("Extensions enabled: XR_FB_scene + spatial entity query/container");
            if (g_sceneCaptureSupported) {
                enabledExts.push_back(XR_FB_SCENE_CAPTURE_EXTENSION_NAME);
                LOGI("Extension enabled: %s", XR_FB_SCENE_CAPTURE_EXTENSION_NAME);
            }
            if (hasStorage) {
                enabledExts.push_back(XR_FB_SPATIAL_ENTITY_STORAGE_EXTENSION_NAME);
                g_sceneStorageSupported = true;
                LOGI("Extension enabled: %s", XR_FB_SPATIAL_ENTITY_STORAGE_EXTENSION_NAME);
            }
            if (hasMesh) {
                enabledExts.push_back(XR_META_SPATIAL_ENTITY_MESH_EXTENSION_NAME);
                g_sceneMeshSupported = true;
                LOGI("Extension enabled: %s", XR_META_SPATIAL_ENTITY_MESH_EXTENSION_NAME);
            }
        } else {
            g_sceneCaptureSupported = false;
        }
    }

    for (const auto& ext : extensionProperties) {
        if (std::strcmp(ext.extensionName, XR_FB_SPACE_WARP_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_FB_SPACE_WARP_EXTENSION_NAME);
            g_spaceWarpSupported = true;
            LOGI("Extension enabled: %s", XR_FB_SPACE_WARP_EXTENSION_NAME);
        }
        if (std::strcmp(ext.extensionName, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME) == 0) {
            enabledExts.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
            g_perfSettingsSupported = true;
            LOGI("Extension enabled: %s", XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
        }
    }
    return enabledExts;
}

// ============================================================================
// INSTANCE - OpenXR Instance Creation
// ============================================================================

/* The OpenXR version asked for. Meta's runtime reads the patch number: an app that asks
 * for less than 1.0.63 gets a Quest 3's old display rates only, 72 to 120 Hz (Meta,
 * "Set Display Refresh Rates", 2026-11); from 63 it lists 144 Hz too (issue #447). The
 * bundled header is 54. A patch changes no function, so nothing else moves; a runtime
 * that refuses it gets the header's own (vr_create_instance). */
static XrVersion vr_api_version(void)
{
#ifdef ANDROID
    return XR_MAKE_VERSION(1, 0, XR_VERSION_PATCH(XR_CURRENT_API_VERSION) > 63 ? XR_VERSION_PATCH(XR_CURRENT_API_VERSION) : 63);
#else
    return XR_API_VERSION_1_0;
#endif
}

#ifdef ANDROID
static bool vr_create_instance(JavaVM* vm, jobject activity, const std::vector<const char*>& extensions)
#else
static bool vr_create_instance(const std::vector<const char*>& extensions)
#endif
{
    LOGI("Creating OpenXR instance");

#ifdef ANDROID
    if (extensions.size() < 2) {
        LOGE("Missing required extensions (need at least 2)");
        return false;
    }
    XrInstanceCreateInfoAndroidKHR androidInfo{ XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR };
    androidInfo.applicationVM       = vm;
    androidInfo.applicationActivity = activity;
#else
    if (extensions.empty()) {
        LOGE("No required OpenXR extensions found");
        return false;
    }
#endif

    XrInstanceCreateInfo ci{ XR_TYPE_INSTANCE_CREATE_INFO };
#ifdef ANDROID
    ci.next = &androidInfo;
#endif
    std::strncpy(ci.applicationInfo.applicationName, "GoldenEye", XR_MAX_APPLICATION_NAME_SIZE - 1);
    ci.applicationInfo.apiVersion    = vr_api_version();
    ci.enabledExtensionCount         = (uint32_t)extensions.size();
    ci.enabledExtensionNames         = extensions.data();


    LOGI("vrcreateinstance: gvrState.instance = %p", (void*)(uintptr_t)g_vrState.instance);

    if (g_vrState.instance != XR_NULL_HANDLE) {
        LOGE("vrcreateinstance: instance already exists! (%p) — BUG", (void*)g_vrState.instance);
        return false;
    }
    XrResult result = xrCreateInstance(&ci, &g_vrState.instance);
    if (result == XR_ERROR_API_VERSION_UNSUPPORTED && ci.applicationInfo.apiVersion != XR_API_VERSION_1_0) {
        LOGI("OpenXR 1.0.%u refused: asking for this header's own version", XR_VERSION_PATCH(ci.applicationInfo.apiVersion));
        ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        g_vrState.instance = XR_NULL_HANDLE;
        result = xrCreateInstance(&ci, &g_vrState.instance);
    }
    if (XR_FAILED(result)) {
        LOGE("xrCreateInstance failed: %d", (int)result);
        return false;
    }

    LOGI("OpenXR instance created successfully");
    // the house's re-scan row (gevr_settings.c "Scan now") reads this before any scene query
    // runs, which is only once a Diorama or a house wants the rooms (review, 2026-12-05)
    gevrHouseSetRescanSupported(g_sceneCaptureSupported ? 1 : 0);
#if !defined(ANDROID) && !defined(GEVR_VISIONOS)
    {
        // PC VR: every exit() ends the session first, also the launcher's (its
        // window close, Quit, the runtime closing the game), which runs before
        // main.c registers cleanup. Registered after the crash reporter, so it
        // runs before the reporter's own atexit.
        static bool s_exitHooked = false;
        if (!s_exitHooked) {
            s_exitHooked = true;
            atexit(vr_exit_teardown);
        }
    }
#endif
    // Android too: the Steam Frame's APK runs on SteamVR, with its quirks (below)
    vr_detect_runtime();

    return true;
}

// ============================================================================
// SYSTEM - HMD System Detection
// ============================================================================

static bool vr_get_system()
{
    LOGI("Querying HMD system");
    XrSystemGetInfo sysInfo{XR_TYPE_SYSTEM_GET_INFO};
    sysInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;

    XrResult result = xrGetSystem(g_vrState.instance, &sysInfo, &g_vrState.systemId);
    if (XR_FAILED(result)) {
        if (result == XR_ERROR_FORM_FACTOR_UNAVAILABLE)
            LOGE("HMD not connected or runtime not ready");
        LOGE("xrGetSystem failed: %d", (int)result);
        return false;
    }
    if (g_vrState.systemId == 0) {
        LOGE("No HMD system found!");
        return false;
    }
    LOGI("System found: %llu", (unsigned long long)g_vrState.systemId);

    // --- Retrieve HMD model ---
    XrSystemProperties sysProps{XR_TYPE_SYSTEM_PROPERTIES};
    XrSystemSpaceWarpPropertiesFB spaceWarpProps{XR_TYPE_SYSTEM_SPACE_WARP_PROPERTIES_FB};
    if (g_spaceWarpSupported) sysProps.next = &spaceWarpProps;
    XrResult propResult = xrGetSystemProperties(g_vrState.instance, g_vrState.systemId, &sysProps);
    if (XR_SUCCEEDED(propResult)) {
        g_systemMaxRenderWidth = sysProps.graphicsProperties.maxSwapchainImageWidth;
        g_systemMaxRenderHeight = sysProps.graphicsProperties.maxSwapchainImageHeight;
        if (g_spaceWarpSupported) {
            g_spaceWarpWidth = spaceWarpProps.recommendedMotionVectorImageRectWidth;
            g_spaceWarpHeight = spaceWarpProps.recommendedMotionVectorImageRectHeight;
            LOGI("SpaceWarp: recommended motion vectors %u x %u", g_spaceWarpWidth, g_spaceWarpHeight);
        }
        LOGI("HMD model: %s (vendorId=%u)", sysProps.systemName, sysProps.vendorId);
        snprintf(g_hmdName, sizeof(g_hmdName), "%s", sysProps.systemName);
        LOGI("Max swapchain: %u x %u, max layers: %u",
             sysProps.graphicsProperties.maxSwapchainImageWidth,
             sysProps.graphicsProperties.maxSwapchainImageHeight,
             sysProps.graphicsProperties.maxLayerCount);
    } else {
        LOGE("xrGetSystemProperties failed: %d", (int)propResult);
#ifdef ANDROID
        return false; // Never guess swapchain limits for external profiles.
#endif
    }

    return true;
}




// ============================================================================
// RESOLUTION - View Configuration & Target Resolution
// ============================================================================

#if 0
struct vimode {
    s32 fbwidth;
    s32 fbheight;
    s32 width;
    f32 yscale;
    s32 xscale;
    s32 fullheight;
    s32 fulltop;
    s32 wideheight;
    s32 widetop;
    s32 cinemaheight;
    s32 cinematop;
};

extern struct vimode g_ViModes[6];
#else
extern OSViMode g_ViModes[2];
#endif

extern "C" bool vr_get_render_dimensions_for_scale(float scale, int32_t *width, int32_t *height) {
    if (!width || !height) return false;
#ifdef GEVR_XR_ES
    const GevrRenderSize size = gevrQuestRenderSize(VrRecommendedW, VrRecommendedH, scale,
                                                  g_maxRenderWidth, g_maxRenderHeight);
    *width = size.width;
    *height = size.height;
    return size.width >= 2 && size.height >= 2;
#else
    return false; // Desktop display modes retain their existing calculation.
#endif
}

extern "C" bool vr_configure_resolution() {
    uint32_t viewCount = 0;
    XrResult r = xrEnumerateViewConfigurationViews(
            g_vrState.instance,
            g_vrState.systemId,
            XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
            0, &viewCount, nullptr);

    if (XR_FAILED(r) || viewCount != 2) {
        LOGE("xrEnumerateViewConfigurationViews (count) failed: %d", (int)r);
        return false;
    }

    std::vector<XrViewConfigurationView> views(
            viewCount, { XR_TYPE_VIEW_CONFIGURATION_VIEW });

    r = xrEnumerateViewConfigurationViews(
            g_vrState.instance,
            g_vrState.systemId,
            XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
            viewCount, &viewCount, views.data());

    if (XR_FAILED(r) || viewCount != 2) {
        LOGE("xrEnumerateViewConfigurationViews (data) failed: %d", (int)r);
        return false;
    }

    LOGI("HMD recommended resolution: %u x %u", views[0].recommendedImageRectWidth,
         views[0].recommendedImageRectHeight);
#if defined(ANDROID) || defined(GEVR_PCVR)   /* the runtime's recommended size, within its and GL's limits */
    GLint textureLimit = 0, renderbufferLimit = 0, viewportLimits[2] = {};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &textureLimit);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &renderbufferLimit);
    glGetIntegerv(GL_MAX_VIEWPORT_DIMS, viewportLimits);
    if (textureLimit < 2 || renderbufferLimit < 2 || viewportLimits[0] < 2 || viewportLimits[1] < 2 ||
        g_systemMaxRenderWidth < 2 || g_systemMaxRenderHeight < 2) {
        LOGE("Invalid runtime/GL render limits");
        return false;
    }
    g_maxRenderWidth = std::min({g_systemMaxRenderWidth, uint32_t(textureLimit),
                               uint32_t(renderbufferLimit), uint32_t(viewportLimits[0])});
    g_maxRenderHeight = std::min({g_systemMaxRenderHeight, uint32_t(textureLimit),
                                uint32_t(renderbufferLimit), uint32_t(viewportLimits[1])});
    uint32_t recommendedWidth = 0, recommendedHeight = 0;
    for (uint32_t eye = 0; eye < viewCount; ++eye) {
        const auto &view = views[eye];
        LOGI("HMD eye %u recommendation: %u x %u, maximum: %u x %u", eye,
             view.recommendedImageRectWidth, view.recommendedImageRectHeight,
             view.maxImageRectWidth, view.maxImageRectHeight);
        g_maxRenderWidth = std::min(g_maxRenderWidth, view.maxImageRectWidth);
        g_maxRenderHeight = std::min(g_maxRenderHeight, view.maxImageRectHeight);
        const bool valid = view.recommendedImageRectWidth >= 2 && view.recommendedImageRectHeight >= 2;
        recommendedWidth = std::max(recommendedWidth, valid ? view.recommendedImageRectWidth : 1832u);
        recommendedHeight = std::max(recommendedHeight, valid ? view.recommendedImageRectHeight : 1920u);
        if (!valid) LOGE("HMD eye %u invalid recommendation; using 1832 x 1920 fallback", eye);
    }
    // The 2026-10-17 test build's launcher Resolution was saved into
    // Video.VRRenderScale; that option is gone, so its ini key resets it once.
    if (VrResetRenderScale) {
        VrResetRenderScale = 0;
        RENDER_SCALE = 1.0f;
    }
    // Resolution (goldeneye-vr.ini EyeResolution) over Video.VRRenderScale, once:
    // the eye images are made here as VR starts, so a change waits for the next
    // start. Once only, so a later restart at another scale isn't undone.
    // Auto (0): this headset's (gevr_settings.c gevrAutoRenderScale: Quest 3 1.25x at 90 Hz
    // or less), else the game config's as before.
    static bool s_settingScaleRead = false;
    if (!s_settingScaleRead) {
        s_settingScaleRead = true;
        if (VrRenderScale > 0.0f) RENDER_SCALE = VrRenderScale;
        else if (gevrAutoRenderScale() > 0.0f) RENDER_SCALE = gevrAutoRenderScale();
    }
    // This headset's most (vr_render_scale_max): a scale saved on another device, or the
    // game config's Video.VRRenderScale (up to 4), starts at it, and the setting reads it.
    const float scaleMax = vr_render_scale_max();
    if (RENDER_SCALE > scaleMax + 0.001f) {
        LOGI("HMD render scale %.2f is above this headset's most; using %.2f", RENDER_SCALE, scaleMax);
        RENDER_SCALE = scaleMax;
    }
    if (VrRenderScale > scaleMax + 0.001f) VrRenderScale = scaleMax;
    const GevrRenderSize size = gevrQuestRenderSize(recommendedWidth, recommendedHeight, RENDER_SCALE,
                                                  g_maxRenderWidth, g_maxRenderHeight);
    if (size.width < 2 || size.height < 2) {
        LOGE("Invalid view render limits: %u x %u", g_maxRenderWidth, g_maxRenderHeight);
        return false;
    }
    LOGI("HMD render limits: %u x %u", g_maxRenderWidth, g_maxRenderHeight);
    if (size.limited)
        LOGI("HMD render scale limited: requested %.4f, effective %.4f (saved preference retained)",
             RENDER_SCALE, size.effectiveScale);
#else
    const GevrRenderSize size = gevrLegacyRenderSize(views[0].recommendedImageRectWidth,
                                                   views[0].recommendedImageRectHeight, RENDER_SCALE);
#endif
    VrRecommendedW = size.baseWidth;
    VrRecommendedH = size.baseHeight;
    g_internalRenderWidth = size.width;
    g_internalRenderHeight = size.height;
#if defined(ANDROID) || defined(GEVR_PCVR)
    XrAspect = float(VrRecommendedW) / float(VrRecommendedH);
#else
    XrAspect = views[0].recommendedImageRectWidth >= 2 && views[0].recommendedImageRectHeight >= 2
                   ? float(double(views[0].recommendedImageRectWidth) / views[0].recommendedImageRectHeight)
                   : 1832.0f / 1920.0f;
#endif
    // Initial aspect only: located optical FOV replaces it during frame updates.
    VrSmallW = int(VrRecommendedW / 4.5f);
    VrSmallH = int(VrRecommendedH / 4.5f);
    g_ViModes[0].comRegs.width = (u32)VrSmallW;
    g_ViModes[1].comRegs.width = (u32)VrSmallW;
    LOGI("HMD g_internalRenderWidth/Height resolution: %d x %d (requested scale %.4f, effective %.4f)",
         g_internalRenderWidth, g_internalRenderHeight, RENDER_SCALE, size.effectiveScale);

    // Set real VR resolution in Display list
    videoInitDisplayModes();

#ifdef ANDROID
    // Set android surface with/height
    if (gevrAndroidJava) {   // MainActivity.triggerResize: none without our Java
        JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
        jobject activity = (jobject)SDL_AndroidGetActivity();
        jclass clazz = env->GetObjectClass(activity);
        jmethodID method_id = env->GetStaticMethodID(clazz, "triggerResize", "()V");
        env->CallStaticVoidMethod(clazz, method_id);
        env->DeleteLocalRef(activity);
    }
#else
    // Set windows with/height
    SDL_GL_MakeCurrent(wnd, ctx);
    SDL_SetWindowSize(wnd, g_internalRenderWidth, g_internalRenderHeight);
#endif

    return true;
}

// ============================================================================
// PLATFORM CONTEXT - Capture and Verify
// ============================================================================

#if defined(ANDROID) || defined(GEVR_VISIONOS)
static bool vr_capture_egl_context()
{
    LOGI("Capturing EGL context");

    EGLDisplay display = eglGetCurrentDisplay();
    EGLContext context = eglGetCurrentContext();

    if (display == EGL_NO_DISPLAY || context == EGL_NO_CONTEXT) {
        LOGE("No current EGL context!");
        return false;
    }

    g_sessionEglDisplay = display;
    g_sessionEglContext = context;
    LOGI("EGL: display=%p context=%p", display, context);

    EGLint configId = 0;
    eglQueryContext(display, context, EGL_CONFIG_ID, &configId);

    EGLint configAttribs[] = { EGL_CONFIG_ID, configId, EGL_NONE };
    EGLConfig config = nullptr;
    EGLint numConfigs = 0;
    eglChooseConfig(display, configAttribs, &config, 1, &numConfigs);

    if (numConfigs <= 0 || config == nullptr) {
        LOGE("eglChooseConfig failed");
        return false;
    }

    g_eglConfigForWindow = config;
    LOGI("EGL config: %p", config);

    EGLint glVersion;
    eglQueryContext(display, context, EGL_CONTEXT_CLIENT_VERSION, &glVersion);
    LOGI("EGL context version: %d", glVersion);

    return true;
}
#endif // ANDROID

// ============================================================================
// GRAPHICS REQUIREMENTS - Verify Support
// ============================================================================

static bool vr_verify_graphics_requirements()
{
    LOGI("Verifying graphics requirements");

#ifdef GEVR_XR_ES
    PFN_xrGetOpenGLESGraphicsRequirementsKHR xrGetGLReq = nullptr;
    XrResult pr = xrGetInstanceProcAddr(
            g_vrState.instance,
            "xrGetOpenGLESGraphicsRequirementsKHR",
            (PFN_xrVoidFunction*)&xrGetGLReq
    );
    if (XR_FAILED(pr) || !xrGetGLReq) {
        LOGE("xrGetInstanceProcAddr(xrGetOpenGLESGraphicsRequirementsKHR) failed: %d", (int)pr);
        return false;
    }
    XrGraphicsRequirementsOpenGLESKHR reqs{ XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR };
    XrResult reqR = xrGetGLReq(g_vrState.instance, g_vrState.systemId, &reqs);
    if (XR_FAILED(reqR)) {
        LOGE("xrGetOpenGLESGraphicsRequirementsKHR failed: %d", (int)reqR);
        return false;
    }
    LOGI("GLES requirements OK: minApi=0x%x maxApi=0x%x",
         (unsigned)reqs.minApiVersionSupported, (unsigned)reqs.maxApiVersionSupported);
#else
    PFN_xrGetOpenGLGraphicsRequirementsKHR xrGetGLReq = nullptr;
    XrResult pr = xrGetInstanceProcAddr(
        g_vrState.instance,
        "xrGetOpenGLGraphicsRequirementsKHR",
        (PFN_xrVoidFunction*)&xrGetGLReq
    );
    if (XR_FAILED(pr) || !xrGetGLReq) {
        LOGE("xrGetInstanceProcAddr(xrGetOpenGLGraphicsRequirementsKHR) failed: %d", (int)pr);
        return false;
    }
    XrGraphicsRequirementsOpenGLKHR reqs{ XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR };
    XrResult reqR = xrGetGLReq(g_vrState.instance, g_vrState.systemId, &reqs);
    if (XR_FAILED(reqR)) {
        LOGE("xrGetOpenGLGraphicsRequirementsKHR failed: %d", (int)reqR);
        return false;
    }
    LOGI("OpenGL requirements OK: minApi=0x%llx maxApi=0x%llx",
        (unsigned long long)reqs.minApiVersionSupported, (unsigned long long)reqs.maxApiVersionSupported);
#endif

    return true;
}

// ============================================================================
// SESSION - OpenXR Session Creation
// ============================================================================

static bool vr_create_session()
{
    LOGI("Creating OpenXR session");

#ifdef ANDROID
    XrGraphicsBindingOpenGLESAndroidKHR binding{ XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR };
    binding.display = g_sessionEglDisplay;
    binding.config  = g_eglConfigForWindow;
    binding.context = g_sessionEglContext;
#elif defined(GEVR_VISIONOS)
    // ANGLE's context (port/visionos/vos_egl.mm), current on this thread
    XrGraphicsBindingEGLMNDX binding{ XR_TYPE_GRAPHICS_BINDING_EGL_MNDX };
    binding.getProcAddress = (PFN_xrEglGetProcAddressMNDX)eglGetProcAddress;
    binding.display = g_sessionEglDisplay;
    binding.config  = g_eglConfigForWindow;
    binding.context = g_sessionEglContext;
#elif !defined(_WIN32)
    // Linux: SDL's GLX context (SDL_VIDEODRIVER=x11 for PC VR, main.c)
    Display *display = glXGetCurrentDisplay();
    GLXContext context = glXGetCurrentContext();
    GLXDrawable drawable = glXGetCurrentDrawable();
    if (!display || !context) {
        LOGE("No current GLX context (PC VR on Linux needs SDL's X11 driver)");
        return false;
    }
    int fbId = 0, screen = DefaultScreen(display);
    glXQueryContext(display, context, GLX_FBCONFIG_ID, &fbId);
    glXQueryContext(display, context, GLX_SCREEN, &screen);
    const int want[] = { GLX_FBCONFIG_ID, fbId, 0 };
    int count = 0;
    GLXFBConfig *configs = glXChooseFBConfig(display, screen, want, &count);
    if (!configs || count < 1) {
        LOGE("No GLX FB config for the context (%d)", fbId);
        return false;
    }
    XVisualInfo *visual = glXGetVisualFromFBConfig(display, configs[0]);
    XrGraphicsBindingOpenGLXlibKHR binding{ XR_TYPE_GRAPHICS_BINDING_OPENGL_XLIB_KHR };
    binding.xDisplay = display;
    binding.visualid = visual ? (uint32_t)visual->visualid : 0;
    binding.glxFBConfig = configs[0];
    binding.glxDrawable = drawable;
    binding.glxContext = context;
    if (visual) XFree(visual);
    XFree(configs);
#else
    HDC   hdc   = wglGetCurrentDC();
    HGLRC hglrc = wglGetCurrentContext();
    if (!hdc || !hglrc) {
        LOGE("No current GL context");
        return false;
    }
    g_xr_hdc   = hdc;
    g_xr_hglrc = hglrc;

    XrGraphicsBindingOpenGLWin32KHR binding{ XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR };
    binding.hDC   = hdc;
    binding.hGLRC = hglrc;
#endif

    XrSessionCreateInfo sessionInfo{ XR_TYPE_SESSION_CREATE_INFO };
    sessionInfo.next     = &binding;
    sessionInfo.systemId = g_vrState.systemId;

    XrResult result = xrCreateSession(g_vrState.instance, &sessionInfo, &g_vrState.session);
    if (XR_FAILED(result)) {
        LOGE("xrCreateSession failed: %d", (int)result);
        return false;
    }

    LOGI("Session created successfully: %p", (void*)g_vrState.session);
    return true;
}

// ============================================================================
// COLOR SPACE - Declare sRGB content to the OpenXR runtime
// ============================================================================

static void vr_setup_color_space()
{
    if (!g_colorSpaceExtSupported) {
        LOGI("XR_FB_color_space not supported, skipping");
        return;
    }

    PFN_xrSetColorSpaceFB pfnSetColorSpaceFB = nullptr;
    XrResult r = xrGetInstanceProcAddr(
            g_vrState.instance,
            "xrSetColorSpaceFB",
            (PFN_xrVoidFunction*)&pfnSetColorSpaceFB
    );
    if (XR_FAILED(r) || pfnSetColorSpaceFB == nullptr) {
        LOGE("xrGetInstanceProcAddr(xrSetColorSpaceFB) failed: %d", (int)r);
        return;
    }

    XrResult cr = pfnSetColorSpaceFB(g_vrState.session, XR_COLOR_SPACE_REC709_FB);
    if (XR_FAILED(cr)) {
        LOGE("xrSetColorSpaceFB failed: %d", (int)cr);
    } else {
        LOGI("Color space set to XR_COLOR_SPACE_REC709_FB (sRGB)");
    }
}

// ============================================================================
// PASSTHROUGH - Meta Quest Room Passthrough (XR_FB_passthrough)
// ============================================================================

static PFN_xrCreatePassthroughFB pfnCreatePassthroughFB = nullptr;
static PFN_xrDestroyPassthroughFB pfnDestroyPassthroughFB = nullptr;
static PFN_xrPassthroughStartFB pfnPassthroughStartFB = nullptr;
static PFN_xrPassthroughPauseFB pfnPassthroughPauseFB = nullptr;
static PFN_xrCreatePassthroughLayerFB pfnCreatePassthroughLayerFB = nullptr;
static PFN_xrDestroyPassthroughLayerFB pfnDestroyPassthroughLayerFB = nullptr;
static PFN_xrPassthroughLayerPauseFB pfnPassthroughLayerPauseFB = nullptr;
static PFN_xrPassthroughLayerResumeFB pfnPassthroughLayerResumeFB = nullptr;

static void vr_passthrough_create()
{
    /* Query ALPHA_BLEND environment support for future non-Meta MR headsets
     * (Steam Frame, PICO, PCVR passthrough runtimes). */
    {
        uint32_t modeCount = 0;
        bool hasAlpha = false;
        if (XR_SUCCEEDED(xrEnumerateEnvironmentBlendModes(
                g_vrState.instance, g_vrState.systemId,
                XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &modeCount, nullptr)) && modeCount > 0) {
            std::vector<XrEnvironmentBlendMode> modes(modeCount);
            if (XR_SUCCEEDED(xrEnumerateEnvironmentBlendModes(
                    g_vrState.instance, g_vrState.systemId,
                    XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, modeCount, &modeCount, modes.data()))) {
                for (uint32_t i = 0; i < modeCount; ++i) {
                    if (modes[i] == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND) {
                        hasAlpha = true;
                        break;
                    }
                }
            }
        }
        vr_mr_set_alpha_blend_supported(hasAlpha ? 1 : 0);
    }

    if (!g_passthroughSupported) return;

    auto load = [](const char* name) -> PFN_xrVoidFunction {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(g_vrState.instance, name, &fn);
        return fn;
    };

    pfnCreatePassthroughFB = (PFN_xrCreatePassthroughFB)load("xrCreatePassthroughFB");
    pfnDestroyPassthroughFB = (PFN_xrDestroyPassthroughFB)load("xrDestroyPassthroughFB");
    pfnPassthroughStartFB = (PFN_xrPassthroughStartFB)load("xrPassthroughStartFB");
    pfnPassthroughPauseFB = (PFN_xrPassthroughPauseFB)load("xrPassthroughPauseFB");
    pfnCreatePassthroughLayerFB = (PFN_xrCreatePassthroughLayerFB)load("xrCreatePassthroughLayerFB");
    pfnDestroyPassthroughLayerFB = (PFN_xrDestroyPassthroughLayerFB)load("xrDestroyPassthroughLayerFB");
    pfnPassthroughLayerPauseFB = (PFN_xrPassthroughLayerPauseFB)load("xrPassthroughLayerPauseFB");
    pfnPassthroughLayerResumeFB = (PFN_xrPassthroughLayerResumeFB)load("xrPassthroughLayerResumeFB");

    if (!pfnCreatePassthroughFB || !pfnDestroyPassthroughFB || !pfnPassthroughStartFB ||
        !pfnPassthroughPauseFB || !pfnCreatePassthroughLayerFB || !pfnDestroyPassthroughLayerFB ||
        !pfnPassthroughLayerPauseFB || !pfnPassthroughLayerResumeFB) {
        LOGE("passthrough: failed to resolve OpenXR entry points");
        g_passthroughSupported = false;
        return;
    }

    XrPassthroughCreateInfoFB pci{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB};
    pci.flags = 0;
    XrResult r = pfnCreatePassthroughFB(g_vrState.session, &pci, &g_passthrough);
    if (XR_FAILED(r) || g_passthrough == XR_NULL_HANDLE) {
        LOGE("passthrough: xrCreatePassthroughFB failed: %d", (int)r);
        g_passthroughSupported = false;
        g_passthrough = XR_NULL_HANDLE;
        return;
    }

    XrPassthroughLayerCreateInfoFB plci{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB};
    plci.passthrough = g_passthrough;
    plci.flags = 0;
    plci.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
    r = pfnCreatePassthroughLayerFB(g_vrState.session, &plci, &g_passthroughLayer);
    if (XR_FAILED(r) || g_passthroughLayer == XR_NULL_HANDLE) {
        LOGE("passthrough: xrCreatePassthroughLayerFB failed: %d", (int)r);
        pfnDestroyPassthroughFB(g_passthrough);
        g_passthrough = XR_NULL_HANDLE;
        g_passthroughLayer = XR_NULL_HANDLE;
        g_passthroughSupported = false;
        return;
    }

    g_passthroughRunning = false;
    LOGI("passthrough: initialized successfully (idle)");
}

static void vr_scene_destroy();

// ============================================================================
// ENVIRONMENT DEPTH - the room's depth hides the game behind real things
// (XR_META_environment_depth, docs/house-mixed-reality.md step 4, gevr_envdepth.h)
// ============================================================================

static PFN_xrCreateEnvironmentDepthProviderMETA pfnCreateEnvDepthProvider = nullptr;
static PFN_xrDestroyEnvironmentDepthProviderMETA pfnDestroyEnvDepthProvider = nullptr;
static PFN_xrStartEnvironmentDepthProviderMETA pfnStartEnvDepthProvider = nullptr;
static PFN_xrStopEnvironmentDepthProviderMETA pfnStopEnvDepthProvider = nullptr;
static PFN_xrCreateEnvironmentDepthSwapchainMETA pfnCreateEnvDepthSwapchain = nullptr;
static PFN_xrDestroyEnvironmentDepthSwapchainMETA pfnDestroyEnvDepthSwapchain = nullptr;
static PFN_xrEnumerateEnvironmentDepthSwapchainImagesMETA pfnEnumEnvDepthImages = nullptr;
static PFN_xrGetEnvironmentDepthSwapchainStateMETA pfnGetEnvDepthState = nullptr;
static PFN_xrAcquireEnvironmentDepthImageMETA pfnAcquireEnvDepthImage = nullptr;
static XrEnvironmentDepthProviderMETA s_envDepthProvider = XR_NULL_HANDLE;
static XrEnvironmentDepthSwapchainMETA s_envDepthSwapchain = XR_NULL_HANDLE;
static std::vector<uint32_t> s_envDepthImages;
static bool s_envDepthRunning, s_envDepthFailed;
static XrTime s_envDepthTime;
static unsigned s_envDepthFrames, s_envDepthMisses;
extern "C" void gfx_opengl_set_env_depth(const GevrEnvDepthFrame* frame);   // gfx_opengl.cpp
extern "C" void gfx_opengl_set_env_depth_running(int on);                   // ... its shaders' variants
extern "C" int vr_mr_house_holes(void);                                     // vr_mr.cpp

static void vr_envdepth_stop()
{
    gfx_opengl_set_env_depth(nullptr);
    gfx_opengl_set_env_depth_running(0);   // the shaders without the test again
    if (s_envDepthRunning && pfnStopEnvDepthProvider) pfnStopEnvDepthProvider(s_envDepthProvider);
    s_envDepthRunning = false;
    if (s_envDepthSwapchain != XR_NULL_HANDLE && pfnDestroyEnvDepthSwapchain) pfnDestroyEnvDepthSwapchain(s_envDepthSwapchain);
    s_envDepthSwapchain = XR_NULL_HANDLE;
    if (s_envDepthProvider != XR_NULL_HANDLE && pfnDestroyEnvDepthProvider) pfnDestroyEnvDepthProvider(s_envDepthProvider);
    s_envDepthProvider = XR_NULL_HANDLE;
    s_envDepthImages.clear();
    s_envDepthTime = 0;
}

static bool vr_envdepth_start()
{
    auto load = [](const char* name) -> PFN_xrVoidFunction {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(g_vrState.instance, name, &fn);
        return fn;
    };
    pfnCreateEnvDepthProvider = (PFN_xrCreateEnvironmentDepthProviderMETA)load("xrCreateEnvironmentDepthProviderMETA");
    pfnDestroyEnvDepthProvider = (PFN_xrDestroyEnvironmentDepthProviderMETA)load("xrDestroyEnvironmentDepthProviderMETA");
    pfnStartEnvDepthProvider = (PFN_xrStartEnvironmentDepthProviderMETA)load("xrStartEnvironmentDepthProviderMETA");
    pfnStopEnvDepthProvider = (PFN_xrStopEnvironmentDepthProviderMETA)load("xrStopEnvironmentDepthProviderMETA");
    pfnCreateEnvDepthSwapchain = (PFN_xrCreateEnvironmentDepthSwapchainMETA)load("xrCreateEnvironmentDepthSwapchainMETA");
    pfnDestroyEnvDepthSwapchain = (PFN_xrDestroyEnvironmentDepthSwapchainMETA)load("xrDestroyEnvironmentDepthSwapchainMETA");
    pfnEnumEnvDepthImages = (PFN_xrEnumerateEnvironmentDepthSwapchainImagesMETA)load("xrEnumerateEnvironmentDepthSwapchainImagesMETA");
    pfnGetEnvDepthState = (PFN_xrGetEnvironmentDepthSwapchainStateMETA)load("xrGetEnvironmentDepthSwapchainStateMETA");
    pfnAcquireEnvDepthImage = (PFN_xrAcquireEnvironmentDepthImageMETA)load("xrAcquireEnvironmentDepthImageMETA");
    if (!pfnCreateEnvDepthProvider || !pfnDestroyEnvDepthProvider || !pfnStartEnvDepthProvider || !pfnStopEnvDepthProvider ||
        !pfnCreateEnvDepthSwapchain || !pfnDestroyEnvDepthSwapchain || !pfnEnumEnvDepthImages || !pfnGetEnvDepthState ||
        !pfnAcquireEnvDepthImage) {
        LOGE("envdepth: entry points missing");
        return false;
    }
    XrEnvironmentDepthProviderCreateInfoMETA pci{XR_TYPE_ENVIRONMENT_DEPTH_PROVIDER_CREATE_INFO_META};
    XrResult r = pfnCreateEnvDepthProvider(g_vrState.session, &pci, &s_envDepthProvider);
    if (XR_FAILED(r)) { LOGE("envdepth: provider %d", (int)r); s_envDepthProvider = XR_NULL_HANDLE; return false; }
    XrEnvironmentDepthSwapchainCreateInfoMETA sci{XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_CREATE_INFO_META};
    r = pfnCreateEnvDepthSwapchain(s_envDepthProvider, &sci, &s_envDepthSwapchain);
    if (XR_FAILED(r)) { LOGE("envdepth: swapchain %d", (int)r); s_envDepthSwapchain = XR_NULL_HANDLE; vr_envdepth_stop(); return false; }
    XrEnvironmentDepthSwapchainStateMETA state{XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_STATE_META};
    pfnGetEnvDepthState(s_envDepthSwapchain, &state);
    uint32_t n = 0;
    pfnEnumEnvDepthImages(s_envDepthSwapchain, 0, &n, nullptr);
#ifdef GEVR_XR_ES
    std::vector<XrSwapchainImageOpenGLESKHR> images(n, XrSwapchainImageOpenGLESKHR{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
#else
    std::vector<XrSwapchainImageOpenGLKHR> images(n, XrSwapchainImageOpenGLKHR{XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR});
#endif
    r = n ? pfnEnumEnvDepthImages(s_envDepthSwapchain, n, &n, (XrSwapchainImageBaseHeader*)images.data()) : XR_ERROR_RUNTIME_FAILURE;
    if (XR_FAILED(r)) { LOGE("envdepth: images %d", (int)r); vr_envdepth_stop(); return false; }
    for (const auto& im : images) s_envDepthImages.push_back(im.image);
    r = pfnStartEnvDepthProvider(s_envDepthProvider);
    if (XR_FAILED(r)) { LOGE("envdepth: start %d", (int)r); vr_envdepth_stop(); return false; }
    s_envDepthRunning = true;
    gfx_opengl_set_env_depth_running(1);   // world draws take the shaders with the room depth test
    s_envDepthFrames = s_envDepthMisses = 0;
    LOGI("envdepth: running, %ux%u, %u images", state.width, state.height, n);
    return true;
}

/* each frame's poses (vr_locate_frame_poses): on in a house round over passthrough with the
 * setting on, off otherwise; the depth for the frame's display time to the renderer */
static void vr_envdepth_frame(XrTime t)
{
    const bool want = g_envDepthSupported && VrHouseDepth && g_vrState.session != XR_NULL_HANDLE && vr_mr_house_holes();
    if (!want) {
        if (s_envDepthRunning || s_envDepthProvider != XR_NULL_HANDLE) {
            LOGI("envdepth: stopped (%u frames, %u without depth)", s_envDepthFrames, s_envDepthMisses);
            vr_envdepth_stop();
        }
        s_envDepthFailed = false;   /* the next round may try again */
        return;
    }
    if (!s_envDepthRunning) {
        if (s_envDepthFailed) return;
        if (!vr_envdepth_start()) { s_envDepthFailed = true; return; }
    }
    if (t == s_envDepthTime) return;   /* once a display time */
    s_envDepthTime = t;
    XrEnvironmentDepthImageAcquireInfoMETA ai{XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_ACQUIRE_INFO_META};
    ai.space = g_vrState.playSpace;
    ai.displayTime = t;
    XrEnvironmentDepthImageMETA image{XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_META};
    image.views[0].type = image.views[1].type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META;
    const XrResult r = pfnAcquireEnvDepthImage(s_envDepthProvider, &ai, &image);
    GevrEnvDepthFrame frame{};
    if (XR_FAILED(r) || image.swapchainIndex >= s_envDepthImages.size()) {
        if (r != XR_ENVIRONMENT_DEPTH_NOT_AVAILABLE_META && (s_envDepthMisses % 300) == 0) LOGE("envdepth: acquire %d", (int)r);
        s_envDepthMisses++;
        gfx_opengl_set_env_depth(nullptr);
        return;
    }
    frame.texture = s_envDepthImages[image.swapchainIndex];
    frame.nearZ = image.nearZ;
    frame.farZ = std::isfinite(image.farZ) ? image.farZ : 0.0f;
    for (int i = 0; i < 2; i++) {
        const XrPosef& e = g_frameViews[i].pose;
        const XrPosef& d = image.views[i].pose;
        const XrFovf& f = image.views[i].fov;
        const float eq[4] = { e.orientation.x, e.orientation.y, e.orientation.z, e.orientation.w };
        const float ep[3] = { e.position.x, e.position.y, e.position.z };
        const float dq[4] = { d.orientation.x, d.orientation.y, d.orientation.z, d.orientation.w };
        const float dp[3] = { d.position.x, d.position.y, d.position.z };
        const float tan[4] = { std::tan(f.angleLeft), std::tan(f.angleRight), std::tan(f.angleDown), std::tan(f.angleUp) };
        gevrEnvDepthViewMake(eq, ep, dq, dp, tan, &frame.view[i]);
    }
    frame.valid = 1;
    s_envDepthFrames++;
    gfx_opengl_set_env_depth(&frame);
}

static void vr_passthrough_destroy()
{
    vr_envdepth_stop();
    vr_scene_destroy();
    if (g_passthroughLayer != XR_NULL_HANDLE) {
        if (pfnDestroyPassthroughLayerFB) pfnDestroyPassthroughLayerFB(g_passthroughLayer);
        g_passthroughLayer = XR_NULL_HANDLE;
    }
    if (g_passthrough != XR_NULL_HANDLE) {
        if (pfnDestroyPassthroughFB) pfnDestroyPassthroughFB(g_passthrough);
        g_passthrough = XR_NULL_HANDLE;
    }
    g_passthroughRunning = false;
}

/*
 * The Guardian boundary off in a Your House round (owner 2026-12-07: "force the boundary off in
 * horde MR mode"): the room itself shows, so its lines only get in the way.
 * XR_META_boundary_visibility asks the runtime; it allows it only while passthrough is drawn
 * (XR_BOUNDARY_VISIBILITY_SUPPRESSION_NOT_ALLOWED_META until then: asked again a little later),
 * and only for this app. Out of the round, or passthrough paused, the boundary is back. A runtime
 * without the extension keeps its boundary (the headset's own setting turns it off).
 */
static void vr_boundary_tick(bool hide)
{
    static PFN_gevrRequestBoundaryVisibility request = nullptr;
    static int asked = GEVR_BOUNDARY_NOT_SUPPRESSED;   // the runtime's default
    static bool settled = true;
    static int wait = 0;
    static bool refusedSaid = false;
    const int want = hide ? GEVR_BOUNDARY_SUPPRESSED : GEVR_BOUNDARY_NOT_SUPPRESSED;

    if (!g_boundaryVisSupported || g_vrState.session == XR_NULL_HANDLE) return;
    if (want != asked) { asked = want; settled = false; wait = 0; refusedSaid = false; }
    if (settled) return;
    if (wait > 0) { wait--; return; }
    if (!request) {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(g_vrState.instance, "xrRequestBoundaryVisibilityMETA", &fn);
        request = (PFN_gevrRequestBoundaryVisibility)fn;
        if (!request) {
            LOGE("boundary: xrRequestBoundaryVisibilityMETA missing; the boundary stays");
            g_boundaryVisSupported = false;
            return;
        }
    }
    const XrResult r = request(g_vrState.session, want);
    if (r == GEVR_XR_BOUNDARY_SUPPRESSION_NOT_ALLOWED) {
        if (!refusedSaid) LOGI("boundary: not allowed off yet (passthrough not shown); asking again");
        refusedSaid = true;
        wait = 30;
    } else if (XR_FAILED(r)) {
        LOGE("boundary: request %d failed: %d", want, (int)r);
        settled = true;
    } else {
        LOGI("boundary: %s", hide ? "off for the house round" : "back on");
        settled = true;
    }
}

static void vr_passthrough_set_active(bool active)
{
    if (!g_passthroughSupported || g_passthrough == XR_NULL_HANDLE || g_passthroughLayer == XR_NULL_HANDLE) {
        return;
    }
    if (active == g_passthroughRunning) return;
    if (active) {
        if (pfnPassthroughStartFB) pfnPassthroughStartFB(g_passthrough);
        if (pfnPassthroughLayerResumeFB) pfnPassthroughLayerResumeFB(g_passthroughLayer);
        g_passthroughRunning = true;
        LOGI("passthrough: started/resumed");
    } else {
        if (pfnPassthroughLayerPauseFB) pfnPassthroughLayerPauseFB(g_passthroughLayer);
        if (pfnPassthroughPauseFB) pfnPassthroughPauseFB(g_passthrough);
        g_passthroughRunning = false;
        LOGI("passthrough: paused");
    }
}

// ============================================================================
// META QUEST SCENE API (XR_FB_scene) - Real Furniture, Tables & Walls
// ============================================================================
static PFN_xrQuerySpacesFB                 pfnQuerySpacesFB                 = nullptr;
static PFN_xrRequestSceneCaptureFB         pfnRequestSceneCaptureFB         = nullptr;
static PFN_xrRetrieveSpaceQueryResultsFB   pfnRetrieveSpaceQueryResultsFB   = nullptr;
static PFN_xrSetSpaceComponentStatusFB     pfnSetSpaceComponentStatusFB     = nullptr;
static PFN_xrGetSpaceComponentStatusFB     pfnGetSpaceComponentStatusFB     = nullptr;
static PFN_xrGetSpaceContainerFB           pfnGetSpaceContainerFB           = nullptr;
static PFN_xrGetSpaceBoundingBox2DFB       pfnGetSpaceBoundingBox2DFB       = nullptr;
static PFN_xrGetSpaceBoundingBox3DFB       pfnGetSpaceBoundingBox3DFB       = nullptr;
static PFN_xrGetSpaceSemanticLabelsFB      pfnGetSpaceSemanticLabelsFB      = nullptr;
static PFN_xrGetSpaceTriangleMeshMETA      pfnGetSpaceTriangleMeshMETA      = nullptr;
static PFN_xrGetSpaceRoomLayoutFB          pfnGetSpaceRoomLayoutFB          = nullptr;
static PFN_xrGetSpaceBoundary2DFB          pfnGetSpaceBoundary2DFB          = nullptr;

enum VrSceneState { SCENE_IDLE, SCENE_QUERY_ROOM, SCENE_QUERY_CHILDREN, SCENE_LOCATE, SCENE_DONE };
static VrSceneState         g_sceneState = SCENE_IDLE;
static XrAsyncRequestIdFB   g_sceneReqId = 0;
static std::vector<XrSpace> g_sceneRoomSpaces;
static std::vector<XrSpace> g_sceneChildSpaces;
static int                  g_sceneRetryFrames = 0;
// Your House: some of the scan's own entities, located again each frame (vr_house_anchor_tick).
// They stay in the room while a recenter moves the play space, so they say where it went,
// whether or not the runtime's event came and whatever its pose meant (owner 2026-12-07: a
// recenter still threw the house off the room with each event taken once). Not owned: the
// spaces are g_sceneChildSpaces'.
struct HouseAnchor { XrSpace space; float pos[3]; float yaw; int axis; };
static std::vector<HouseAnchor> g_houseAnchors;
static GevrHouseFrame g_houseAnchorFrame;   // the play frame they were read in
static int                  g_sceneLocateFrames = 0;
// The house (gevr_house.h): each child's uuid, which room's container listed it, and each
// room's floor and ceiling (XrRoomLayoutFB), so the rooms stay apart.
static std::vector<XrUuidEXT> g_sceneChildUuids;
static std::vector<std::pair<XrUuidEXT, int>> g_sceneUuidRoom;
static std::vector<XrUuidEXT> g_sceneRoomFloor, g_sceneRoomCeiling;
// Every room's entities, loaded a batch at a time: one XrSpaceQueryInfoFB returns at most
// its maxResultCount, so a whole house of them in one query lost rooms (review, 2026-12-05)
static std::vector<XrUuidEXT> g_sceneChildPending;
static size_t                g_sceneChildNext = 0;
static const uint32_t        kSceneQueryBatch = 64;

static bool vr_scene_uuid_eq(const XrUuidEXT& a, const XrUuidEXT& b)
{
    return std::memcmp(a.data, b.data, XR_UUID_SIZE_EXT) == 0;
}

static int vr_scene_room_of(const XrUuidEXT& id)
{
    for (const auto& ur : g_sceneUuidRoom) if (vr_scene_uuid_eq(ur.first, id)) return ur.second;
    return -1;
}

static void vr_scene_clear_spaces()
{
    g_houseAnchors.clear();   // they are these spaces
    for (XrSpace sp : g_sceneRoomSpaces)  if (sp != XR_NULL_HANDLE) xrDestroySpace(sp);
    for (XrSpace sp : g_sceneChildSpaces) if (sp != XR_NULL_HANDLE) xrDestroySpace(sp);
    g_sceneRoomSpaces.clear();
    g_sceneChildSpaces.clear();
    g_sceneChildUuids.clear();
    g_sceneUuidRoom.clear();
    g_sceneRoomFloor.clear();
    g_sceneRoomCeiling.clear();
    g_sceneChildPending.clear();
    g_sceneChildNext = 0;
}

static void vr_scene_destroy()
{
    vr_scene_clear_spaces();
    vr_mr_scene_clear();
    g_sceneState = SCENE_IDLE;
    g_sceneReqId = 0;
    g_sceneRetryFrames = 0;
    g_sceneLocateFrames = 0;
}

static void vr_scene_init_procs()
{
    if (!g_sceneSupported || g_vrState.instance == XR_NULL_HANDLE || pfnQuerySpacesFB != nullptr) return;
    auto load = [](const char* name) -> PFN_xrVoidFunction {
        PFN_xrVoidFunction fn = nullptr;
        xrGetInstanceProcAddr(g_vrState.instance, name, &fn);
        return fn;
    };
    pfnQuerySpacesFB               = (PFN_xrQuerySpacesFB)load("xrQuerySpacesFB");
    pfnRetrieveSpaceQueryResultsFB = (PFN_xrRetrieveSpaceQueryResultsFB)load("xrRetrieveSpaceQueryResultsFB");
    pfnSetSpaceComponentStatusFB   = (PFN_xrSetSpaceComponentStatusFB)load("xrSetSpaceComponentStatusFB");
    pfnGetSpaceComponentStatusFB   = (PFN_xrGetSpaceComponentStatusFB)load("xrGetSpaceComponentStatusFB");
    pfnGetSpaceContainerFB         = (PFN_xrGetSpaceContainerFB)load("xrGetSpaceContainerFB");
    pfnGetSpaceBoundingBox2DFB     = (PFN_xrGetSpaceBoundingBox2DFB)load("xrGetSpaceBoundingBox2DFB");
    pfnGetSpaceBoundingBox3DFB     = (PFN_xrGetSpaceBoundingBox3DFB)load("xrGetSpaceBoundingBox3DFB");
    pfnGetSpaceSemanticLabelsFB    = (PFN_xrGetSpaceSemanticLabelsFB)load("xrGetSpaceSemanticLabelsFB");
    pfnGetSpaceRoomLayoutFB        = (PFN_xrGetSpaceRoomLayoutFB)load("xrGetSpaceRoomLayoutFB");
    pfnGetSpaceBoundary2DFB        = (PFN_xrGetSpaceBoundary2DFB)load("xrGetSpaceBoundary2DFB");
    if (g_sceneMeshSupported) {
        pfnGetSpaceTriangleMeshMETA = (PFN_xrGetSpaceTriangleMeshMETA)load("xrGetSpaceTriangleMeshMETA");
    }
    if (g_sceneCaptureSupported) {
        pfnRequestSceneCaptureFB = (PFN_xrRequestSceneCaptureFB)load("xrRequestSceneCaptureFB");
    }
    gevrHouseSetRescanSupported(pfnRequestSceneCaptureFB != nullptr);
    if (!pfnQuerySpacesFB || !pfnRetrieveSpaceQueryResultsFB || !pfnGetSpaceSemanticLabelsFB) {
        g_sceneSupported = false;
    }
}

static void vr_scene_start_query()
{
    if (!g_sceneSupported || !g_vrState.sessionRunning || g_vrState.session == XR_NULL_HANDLE) return;
    vr_scene_init_procs();
    if (!g_sceneSupported || !pfnQuerySpacesFB) return;
    vr_scene_clear_spaces();

    // the room is kept on the headset: Horizon OS fails a query without saying where
    // (XR_ERROR_VALIDATION_FAILURE), as Meta's XrSceneModel sample chains it
    XrSpaceStorageLocationFilterInfoFB local{ XR_TYPE_SPACE_STORAGE_LOCATION_FILTER_INFO_FB };
    local.location = XR_SPACE_STORAGE_LOCATION_LOCAL_FB;
    XrSpaceComponentFilterInfoFB filter{ XR_TYPE_SPACE_COMPONENT_FILTER_INFO_FB };
    filter.next = g_sceneStorageSupported ? &local : nullptr;
    filter.componentType = XR_SPACE_COMPONENT_TYPE_ROOM_LAYOUT_FB;
    XrSpaceQueryInfoFB query{ XR_TYPE_SPACE_QUERY_INFO_FB };
    query.queryAction = XR_SPACE_QUERY_ACTION_LOAD_FB;
    query.maxResultCount = 16;
    query.timeout = 0;
    query.filter = reinterpret_cast<const XrSpaceFilterInfoBaseHeaderFB*>(&filter);
    XrResult r = pfnQuerySpacesFB(g_vrState.session, reinterpret_cast<const XrSpaceQueryInfoBaseHeaderFB*>(&query), &g_sceneReqId);
    if (XR_SUCCEEDED(r)) {
        g_sceneState = SCENE_QUERY_ROOM;
        LOGI("scene: started room layout query");
    } else {
        LOGI("scene: room query unavailable (%d); using floor fallback", (int)r);
        g_sceneState = SCENE_IDLE;
        g_sceneRetryFrames = 360;
    }
}

// The next batch of the rooms' entities (g_sceneChildPending): false when none is left, or
// the query failed
static bool vr_scene_children_next()
{
    if (g_sceneChildNext >= g_sceneChildPending.size() || !pfnQuerySpacesFB || g_vrState.session == XR_NULL_HANDLE) return false;
    const size_t left = g_sceneChildPending.size() - g_sceneChildNext;
    const uint32_t count = left < kSceneQueryBatch ? (uint32_t)left : kSceneQueryBatch;
    XrSpaceQueryInfoFB query{ XR_TYPE_SPACE_QUERY_INFO_FB };
    query.queryAction = XR_SPACE_QUERY_ACTION_LOAD_FB;
    query.maxResultCount = count;
    query.timeout = 0;
    XrSpaceStorageLocationFilterInfoFB local{ XR_TYPE_SPACE_STORAGE_LOCATION_FILTER_INFO_FB };
    local.location = XR_SPACE_STORAGE_LOCATION_LOCAL_FB;
    XrSpaceUuidFilterInfoFB uuidFilter{ XR_TYPE_SPACE_UUID_FILTER_INFO_FB };
    uuidFilter.next = g_sceneStorageSupported ? &local : nullptr;
    uuidFilter.uuidCount = count;
    uuidFilter.uuids = g_sceneChildPending.data() + g_sceneChildNext;
    query.filter = reinterpret_cast<const XrSpaceFilterInfoBaseHeaderFB*>(&uuidFilter);
    const XrResult r = pfnQuerySpacesFB(g_vrState.session, reinterpret_cast<const XrSpaceQueryInfoBaseHeaderFB*>(&query), &g_sceneReqId);
    if (XR_FAILED(r)) {
        LOGI("scene: room entities %zu..%zu query failed (%d)", g_sceneChildNext, g_sceneChildNext + count, (int)r);
        return false;
    }
    g_sceneChildNext += count;
    g_sceneState = SCENE_QUERY_CHILDREN;
    return true;
}

static void vr_scene_query_children_or_volumes(const std::vector<XrUuidEXT>& uuids)
{
    if (!g_sceneSupported || !pfnQuerySpacesFB || g_vrState.session == XR_NULL_HANDLE) return;
    g_sceneChildPending = uuids;
    g_sceneChildNext = 0;
    if (!uuids.empty()) {
        if (!vr_scene_children_next()) g_sceneState = SCENE_DONE;
        return;
    }
    XrSpaceQueryInfoFB query{ XR_TYPE_SPACE_QUERY_INFO_FB };
    query.queryAction = XR_SPACE_QUERY_ACTION_LOAD_FB;
    query.maxResultCount = kSceneQueryBatch;
    query.timeout = 0;
    XrSpaceStorageLocationFilterInfoFB local{ XR_TYPE_SPACE_STORAGE_LOCATION_FILTER_INFO_FB };
    local.location = XR_SPACE_STORAGE_LOCATION_LOCAL_FB;
    XrSpaceComponentFilterInfoFB compFilter{ XR_TYPE_SPACE_COMPONENT_FILTER_INFO_FB };
    compFilter.next = g_sceneStorageSupported ? &local : nullptr;
    compFilter.componentType = XR_SPACE_COMPONENT_TYPE_BOUNDED_3D_FB;
    query.filter = reinterpret_cast<const XrSpaceFilterInfoBaseHeaderFB*>(&compFilter);
    XrResult r = pfnQuerySpacesFB(g_vrState.session, reinterpret_cast<const XrSpaceQueryInfoBaseHeaderFB*>(&query), &g_sceneReqId);
    if (XR_SUCCEEDED(r)) {
        g_sceneState = SCENE_QUERY_CHILDREN;
    } else {
        g_sceneState = SCENE_DONE;
    }
}

static void vr_scene_enable_locatable(XrSpace sp)
{
    if (!pfnGetSpaceComponentStatusFB || !pfnSetSpaceComponentStatusFB) return;
    XrSpaceComponentStatusFB st{ XR_TYPE_SPACE_COMPONENT_STATUS_FB };
    if (XR_SUCCEEDED(pfnGetSpaceComponentStatusFB(sp, XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB, &st)) && !st.enabled) {
        XrSpaceComponentStatusSetInfoFB info{ XR_TYPE_SPACE_COMPONENT_STATUS_SET_INFO_FB };
        info.componentType = XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB;
        info.enabled = XR_TRUE;
        info.timeout = 0;
        XrAsyncRequestIdFB req = 0;
        pfnSetSpaceComponentStatusFB(sp, &info, &req);
    }
}

static void vr_scene_on_event(const XrEventDataBaseHeader* baseEvent)
{
    if (!g_sceneSupported || !baseEvent) return;
    if (baseEvent->type == XR_TYPE_EVENT_DATA_SCENE_CAPTURE_COMPLETE_FB) {
        // Space Setup closed (the house's re-scan): the rooms are read again, as at the start
        const auto* ev = reinterpret_cast<const XrEventDataSceneCaptureCompleteFB*>(baseEvent);
        LOGI("house: Space Setup done (%d); reading the rooms again", (int)ev->result);
        vr_scene_destroy();
        gevrHouseRequestScan();
        return;
    }
    if (baseEvent->type == XR_TYPE_EVENT_DATA_SPACE_QUERY_RESULTS_AVAILABLE_FB) {
        const auto* ev = reinterpret_cast<const XrEventDataSpaceQueryResultsAvailableFB*>(baseEvent);
        if (ev->requestId != g_sceneReqId || !pfnRetrieveSpaceQueryResultsFB) return;
        XrSpaceQueryResultsFB res{ XR_TYPE_SPACE_QUERY_RESULTS_FB };
        if (XR_FAILED(pfnRetrieveSpaceQueryResultsFB(g_vrState.session, ev->requestId, &res)) || res.resultCountOutput == 0) return;
        std::vector<XrSpaceQueryResultFB> items(res.resultCountOutput);
        res.resultCapacityInput = (uint32_t)items.size();
        res.results = items.data();
        if (XR_FAILED(pfnRetrieveSpaceQueryResultsFB(g_vrState.session, ev->requestId, &res))) return;
        for (uint32_t i = 0; i < res.resultCountOutput; i++) {
            if (g_sceneState == SCENE_QUERY_ROOM) g_sceneRoomSpaces.push_back(items[i].space);
            else if (g_sceneState == SCENE_QUERY_CHILDREN) {
                vr_scene_enable_locatable(items[i].space);
                g_sceneChildSpaces.push_back(items[i].space);
                g_sceneChildUuids.push_back(items[i].uuid);
            }
        }
    } else if (baseEvent->type == XR_TYPE_EVENT_DATA_SPACE_QUERY_COMPLETE_FB) {
        const auto* ev = reinterpret_cast<const XrEventDataSpaceQueryCompleteFB*>(baseEvent);
        if (ev->requestId != g_sceneReqId) return;
        if (g_sceneState == SCENE_QUERY_ROOM) {
            std::vector<XrUuidEXT> childUuids;
            if (pfnGetSpaceContainerFB) {
                for (size_t ri = 0; ri < g_sceneRoomSpaces.size(); ri++) {
                    XrSpace sp = g_sceneRoomSpaces[ri];
                    XrSpaceContainerFB cont{ XR_TYPE_SPACE_CONTAINER_FB };
                    if (XR_SUCCEEDED(pfnGetSpaceContainerFB(g_vrState.session, sp, &cont)) && cont.uuidCountOutput > 0) {
                        const size_t base = childUuids.size();
                        childUuids.resize(base + cont.uuidCountOutput);
                        cont.uuidCapacityInput = cont.uuidCountOutput;
                        cont.uuids = childUuids.data() + base;
                        if (XR_FAILED(pfnGetSpaceContainerFB(g_vrState.session, sp, &cont))) childUuids.resize(base);
                        // the house: what this room holds
                        for (size_t k = base; k < childUuids.size(); k++) g_sceneUuidRoom.push_back({ childUuids[k], (int)ri });
                    }
                    // its floor and ceiling (a zero uuid: not known)
                    XrUuidEXT floorId{}, ceilId{};
                    if (pfnGetSpaceRoomLayoutFB) {
                        // two calls, as the spec's buffers go: the walls' count, then all of it
                        XrRoomLayoutFB layout{ XR_TYPE_ROOM_LAYOUT_FB };
                        std::vector<XrUuidEXT> wallIds;
                        if (XR_SUCCEEDED(pfnGetSpaceRoomLayoutFB(g_vrState.session, sp, &layout)) && layout.wallUuidCountOutput > 0) {
                            wallIds.resize(layout.wallUuidCountOutput);
                            layout.wallUuidCapacityInput = (uint32_t)wallIds.size();
                            layout.wallUuids = wallIds.data();
                        }
                        if (XR_SUCCEEDED(pfnGetSpaceRoomLayoutFB(g_vrState.session, sp, &layout))) {
                            floorId = layout.floorUuid;
                            ceilId = layout.ceilingUuid;
                        }
                    }
                    g_sceneRoomFloor.push_back(floorId);
                    g_sceneRoomCeiling.push_back(ceilId);
                }
            }
            LOGI("scene: %zu rooms hold %zu entities", g_sceneRoomSpaces.size(), childUuids.size());
            vr_scene_query_children_or_volumes(childUuids);
        } else if (g_sceneState == SCENE_QUERY_CHILDREN) {
            if (vr_scene_children_next()) return;   // the next batch, then the rest
            g_sceneState = SCENE_LOCATE;
            g_sceneLocateFrames = 0;
            LOGI("scene: retrieved %zu room entities (of %zu listed)", g_sceneChildSpaces.size(), g_sceneChildPending.size());
        }
    }
}

// The room's scanned mesh (the GLOBAL_MESH entity) into play space, for the Diorama's
// figures (docs/mixed-reality.md): 1 loaded, 0 not ready yet (its component is being
// switched on), -1 none.
static int vr_scene_load_mesh(XrSpace sp, const XrPosef& pose, GevrHouse* house)
{
    if (!pfnGetSpaceTriangleMeshMETA) return -1;
    if (pfnGetSpaceComponentStatusFB) {
        XrSpaceComponentStatusFB st{ XR_TYPE_SPACE_COMPONENT_STATUS_FB };
        const XrResult rs = pfnGetSpaceComponentStatusFB(sp, XR_SPACE_COMPONENT_TYPE_TRIANGLE_MESH_META, &st);
        if (XR_FAILED(rs)) { LOGI("scene: room mesh component status %d", (int)rs); return -1; }
        if (!st.enabled) {
            if (!st.changePending && pfnSetSpaceComponentStatusFB) {
                XrSpaceComponentStatusSetInfoFB info{ XR_TYPE_SPACE_COMPONENT_STATUS_SET_INFO_FB };
                info.componentType = XR_SPACE_COMPONENT_TYPE_TRIANGLE_MESH_META;
                info.enabled = XR_TRUE;
                info.timeout = 0;
                XrAsyncRequestIdFB req = 0;
                if (XR_FAILED(pfnSetSpaceComponentStatusFB(sp, &info, &req))) return -1;
            }
            return 0;
        }
    }
    XrSpaceTriangleMeshGetInfoMETA info{ XR_TYPE_SPACE_TRIANGLE_MESH_GET_INFO_META };
    XrSpaceTriangleMeshMETA mesh{ XR_TYPE_SPACE_TRIANGLE_MESH_META };
    if (XR_FAILED(pfnGetSpaceTriangleMeshMETA(sp, &info, &mesh)) || mesh.vertexCountOutput < 3 || mesh.indexCountOutput < 3) return -1;
    std::vector<XrVector3f> verts(mesh.vertexCountOutput);
    std::vector<uint32_t> indices(mesh.indexCountOutput);
    mesh.vertexCapacityInput = (uint32_t)verts.size();
    mesh.vertices = verts.data();
    mesh.indexCapacityInput = (uint32_t)indices.size();
    mesh.indices = indices.data();
    if (XR_FAILED(pfnGetSpaceTriangleMeshMETA(sp, &info, &mesh))) return -1;
    std::vector<float> play((size_t)mesh.vertexCountOutput * 3);
    const float x = pose.orientation.x, y = pose.orientation.y, z = pose.orientation.z, w = pose.orientation.w;
    for (uint32_t i = 0; i < mesh.vertexCountOutput; i++) {
        const float lx = verts[i].x, ly = verts[i].y, lz = verts[i].z;
        const float tx = 2.0f * (y * lz - z * ly);
        const float ty = 2.0f * (z * lx - x * lz);
        const float tz = 2.0f * (x * ly - y * lx);
        play[i * 3 + 0] = pose.position.x + lx + w * tx + (y * tz - z * ty);
        play[i * 3 + 1] = pose.position.y + ly + w * ty + (z * tx - x * tz);
        play[i * 3 + 2] = pose.position.z + lz + w * tz + (x * ty - y * tx);
    }
    vr_mr_scene_set_mesh(play.data(), (int)mesh.vertexCountOutput, indices.data(), (int)mesh.indexCountOutput);
    if (house) gevrHouseAddMesh(house, play.data(), (int)mesh.vertexCountOutput, indices.data(), (int)mesh.indexCountOutput);
    LOGI("scene: room mesh, %u vertices, %u triangles", mesh.vertexCountOutput, mesh.indexCountOutput / 3);
    return 1;
}

// An anchor in the play space: where it is, and the yaw of its more level axis (X or Z;
// axis -1 picks one, kept after so every read uses the same). A plane's normal is its Z: a
// floor's stands up, a wall's lies level.
static bool vr_house_anchor_locate(XrSpace sp, XrTime time, float pos[3], float* yaw, int* axis)
{
    XrSpaceLocation loc{ XR_TYPE_SPACE_LOCATION };
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if (XR_FAILED(xrLocateSpace(sp, g_vrState.playSpace, time, &loc)) || (loc.locationFlags & need) != need) return false;
    const XrQuaternionf q = loc.pose.orientation;
    const float ax[3] = { 1.0f - 2.0f * (q.y * q.y + q.z * q.z), 2.0f * (q.x * q.y + q.w * q.z), 2.0f * (q.x * q.z - q.w * q.y) };
    const float az[3] = { 2.0f * (q.x * q.z + q.w * q.y), 2.0f * (q.y * q.z - q.w * q.x), 1.0f - 2.0f * (q.x * q.x + q.y * q.y) };
    if (*axis < 0) *axis = std::fabs(ax[1]) <= std::fabs(az[1]) ? 0 : 2;
    const float* v = *axis == 0 ? ax : az;
    if (v[0] * v[0] + v[2] * v[2] < 0.25f) return false;   // standing up: no yaw to read
    pos[0] = loc.pose.position.x;
    pos[1] = loc.pose.position.y;
    pos[2] = loc.pose.position.z;
    *yaw = gevrHouseYawOf(v[0], v[2]);
    return true;
}

// The scan was read at `time`, in the play frame of now: its first located entities anchor it
static void vr_house_anchor_take(XrTime time)
{
    g_houseAnchors.clear();
    g_houseAnchorFrame = *gevrHousePlayFrame();
    for (XrSpace sp : g_sceneChildSpaces) {
        HouseAnchor a{ sp, { 0.0f, 0.0f, 0.0f }, 0.0f, -1 };
        if (vr_house_anchor_locate(sp, time, a.pos, &a.yaw, &a.axis)) g_houseAnchors.push_back(a);
        if (g_houseAnchors.size() >= 4) break;
    }
    LOGI("house: %d of the scan's entities anchor it to the room through a recenter", (int)g_houseAnchors.size());
}

// Each frame: the first anchor that locates gives the play frame (gevrHouseFrameFromAnchor);
// a change past tracking's own corrections moves the house. True when an anchor decided this
// frame: the runtime's recenter events are then only logged (vr_begin_frame_and_update_poses).
static bool vr_house_anchor_tick(XrTime time)
{
    for (HouseAnchor& a : g_houseAnchors) {
        float pos[3], yaw;
        if (!vr_house_anchor_locate(a.space, time, pos, &yaw, &a.axis)) continue;
        GevrHouseFrame now;
        gevrHouseFrameFromAnchor(&g_houseAnchorFrame, a.pos, a.yaw, pos, yaw, &now);
        const GevrHouseFrame was = *gevrHousePlayFrame();
        if (gevrHouseFrameDiffers(&now, &was)) {
            gevrHouseSetPlayFrame(&now);
            LOGI("house: the room's anchor says the play space moved: frame %.1f deg %.2f %.2f %.2f m, was %.1f deg %.2f %.2f %.2f m; the house follows the room",
                 now.yaw, now.x, now.y, now.z, was.yaw, was.x, was.y, was.z);
        }
        return true;
    }
    return false;
}

// A headset just woken has not found its room yet: the query lists no rooms for the first
// moments (seen 2026-12-07: woken and launched at once, "0 rooms hold 0 entities", and the
// Your House round played the bare level). The query is asked again, every 3 s, 10 times.
// True when there is nothing to read (the state then says what comes next).
static int g_sceneEmptyTries = 0;
#define VR_SCENE_EMPTY_TRIES 10
static bool vr_scene_no_rooms_yet()
{
    if (g_vrState.playSpace == XR_NULL_HANDLE) { g_sceneState = SCENE_DONE; return true; }
    if (!g_sceneChildSpaces.empty()) { g_sceneEmptyTries = 0; return false; }
    if (g_sceneEmptyTries < VR_SCENE_EMPTY_TRIES) {
        g_sceneEmptyTries++;
        LOGI("scene: no rooms yet (a headset just woken may still be finding its room); asking again in 3 s (%d of %d)",
             g_sceneEmptyTries, VR_SCENE_EMPTY_TRIES);
        g_sceneState = SCENE_IDLE;
        g_sceneRetryFrames = 360;
        return true;
    }
    LOGI("scene: no rooms after %d tries: no Space Setup here; Your House plays the level", g_sceneEmptyTries);
    g_sceneState = SCENE_DONE;
    return true;
}

static void vr_scene_extract_surfaces(XrTime time)
{
    if (vr_scene_no_rooms_yet()) return;
    // Wait for every entity to locate first: their locatable components switch on a
    // moment after the query (vr_scene_enable_locatable), and taking the room at the
    // first one found left out the rest (1 of 114 on a Quest 3). Up to 2 s.
    ++g_sceneLocateFrames;
    {
        int ready = 0;
        for (XrSpace sp : g_sceneChildSpaces) {
            XrSpaceLocation loc{ XR_TYPE_SPACE_LOCATION };
            if (XR_SUCCEEDED(xrLocateSpace(sp, g_vrState.playSpace, time, &loc))
                && (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) ready++;
        }
        if (ready < (int)g_sceneChildSpaces.size() && g_sceneLocateFrames < 240) return;
    }
    vr_mr_scene_clear();
    int located = 0;
    bool meshPending = false;
    std::string labelTally;   // for the log: each kind of thing once, in the order found
    // The whole house, room by room (gevr_house.h): one room per Space Setup room, its floor
    // outline from the floor's 2D boundary; the Diorama's surfaces above are unchanged.
    static GevrHouse s_house;
    gevrHouseFree(&s_house);
    for (size_t ri = 0; ri < g_sceneRoomSpaces.size() && ri < GEVR_HOUSE_MAX_ROOMS; ri++)
        gevrHouseAddRoom(&s_house, 0.0f, 0.0f, nullptr, 0);   // its floor and outline filled below
    std::vector<bool> roomHasFloor(s_house.roomCount, false), roomHasCeil(s_house.roomCount, false);
    auto xformPt = [](const XrPosef& pose, float lx, float ly, float lz, float out[3]) {
        const float x = pose.orientation.x, y = pose.orientation.y, z = pose.orientation.z, w = pose.orientation.w;
        const float tx = 2.0f * (y * lz - z * ly);
        const float ty = 2.0f * (z * lx - x * lz);
        const float tz = 2.0f * (x * ly - y * lx);
        out[0] = pose.position.x + lx + w * tx + (y * tz - z * ty);
        out[1] = pose.position.y + ly + w * ty + (z * tx - x * tz);
        out[2] = pose.position.z + lz + w * tz + (x * ty - y * tx);
    };
    size_t childIdx = (size_t)-1;   // the house: this child's place in g_sceneChildUuids
    for (XrSpace sp : g_sceneChildSpaces) {
        childIdx++;
        XrSpaceLocation loc{ XR_TYPE_SPACE_LOCATION };
        if (XR_FAILED(xrLocateSpace(sp, g_vrState.playSpace, time, &loc))) continue;
        const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((loc.locationFlags & need) != need) continue;
        located++;

        char labelBuf[128] = "";
        if (pfnGetSpaceSemanticLabelsFB) {
            // The whole label set (house mode tells a bed from a table, a lamp from a shelf, an
            // open side from a wall); without it Horizon OS gives only spec 1's eight. A runtime
            // that refuses the list is asked again without it.
            static bool s_fullLabels = true;
            XrSemanticLabelsSupportInfoFB support{ XR_TYPE_SEMANTIC_LABELS_SUPPORT_INFO_FB };
            support.flags = XR_SEMANTIC_LABELS_SUPPORT_ACCEPT_DESK_TO_TABLE_MIGRATION_BIT_FB
                          | XR_SEMANTIC_LABELS_SUPPORT_ACCEPT_INVISIBLE_WALL_FACE_BIT_FB;
            support.recognizedLabels = "TABLE,COUCH,FLOOR,CEILING,WALL_FACE,WINDOW_FRAME,DOOR_FRAME,STORAGE,BED,"
                                       "SCREEN,LAMP,PLANT,WALL_ART,INVISIBLE_WALL_FACE,GLOBAL_MESH,OTHER";
            XrSemanticLabelsFB sem{ XR_TYPE_SEMANTIC_LABELS_FB };
            sem.next = s_fullLabels ? &support : nullptr;
            sem.bufferCapacityInput = sizeof(labelBuf) - 1;
            sem.buffer = labelBuf;
            XrResult lr = pfnGetSpaceSemanticLabelsFB(g_vrState.session, sp, &sem);
            if (XR_FAILED(lr) && s_fullLabels) {
                LOGI("scene: the full label list was refused (%d); spec 1's labels", (int)lr);
                s_fullLabels = false;
                sem.next = nullptr;
                lr = pfnGetSpaceSemanticLabelsFB(g_vrState.session, sp, &sem);
            }
            if (XR_SUCCEEDED(lr) && sem.bufferCountOutput < sizeof(labelBuf)) {
                labelBuf[sem.bufferCountOutput] = '\0';
            }
        }
        const bool isWall = std::strstr(labelBuf, "WALL") != nullptr || std::strstr(labelBuf, "DOOR") != nullptr || std::strstr(labelBuf, "WINDOW") != nullptr;
        const bool isFloor = std::strstr(labelBuf, "FLOOR") != nullptr;
        const bool isCeiling = std::strstr(labelBuf, "CEILING") != nullptr;
        // the house: which room it is in (as its room's container listed it)
        int room = childIdx < g_sceneChildUuids.size() ? vr_scene_room_of(g_sceneChildUuids[childIdx]) : -1;
        if (room >= s_house.roomCount) room = -1;
        if ((isFloor || isCeiling) && room >= 0) {
            if (isCeiling) {
                s_house.rooms[room].ceilY = loc.pose.position.y;
                roomHasCeil[room] = true;
            } else {
                // the floor's outline: its 2D boundary, in the plane (z = 0)
                GevrHouseRoom& hr = s_house.rooms[room];
                hr.floorY = loc.pose.position.y;
                roomHasFloor[room] = true;
                if (pfnGetSpaceBoundary2DFB) {
                    XrBoundary2DFB bnd{ XR_TYPE_BOUNDARY_2D_FB };
                    if (XR_SUCCEEDED(pfnGetSpaceBoundary2DFB(g_vrState.session, sp, &bnd)) && bnd.vertexCountOutput >= 3) {
                        std::vector<XrVector2f> pts(bnd.vertexCountOutput);
                        bnd.vertexCapacityInput = (uint32_t)pts.size();
                        bnd.vertices = pts.data();
                        if (XR_SUCCEEDED(pfnGetSpaceBoundary2DFB(g_vrState.session, sp, &bnd))) {
                            // more corners than we keep: every n-th (an outline that size is a scan's noise)
                            const uint32_t n = bnd.vertexCountOutput;
                            const uint32_t step = (n + GEVR_HOUSE_MAX_POLY - 1) / GEVR_HOUSE_MAX_POLY;
                            int k = 0;
                            for (uint32_t i = 0; i < n && k < GEVR_HOUSE_MAX_POLY; i += step) {
                                float p[3];
                                xformPt(loc.pose, pts[i].x, pts[i].y, 0.0f, p);
                                hr.poly[k][0] = p[0];
                                hr.poly[k][1] = p[2];
                                k++;
                            }
                            hr.polyCount = k;
                        }
                    }
                }
            }
        }
        if (isCeiling) continue;
        if (labelBuf[0] && labelTally.find(labelBuf) == std::string::npos && labelTally.size() < 400) {
            labelTally += labelTally.empty() ? "" : " ";
            labelTally += labelBuf;
        }
        if (std::strstr(labelBuf, "GLOBAL_MESH") != nullptr) {
            const int got = vr_scene_load_mesh(sp, loc.pose, &s_house);
            if (got == 0) meshPending = true;
            if (got < 0 && g_sceneLocateFrames % 60 == 0) LOGI("scene: the room mesh could not be read");
            continue;
        }

        /* Try 3D furniture volume first (tables, desks, couches, beds, storage, etc.) */
        XrRect3DfFB box3{};
        if (!isWall && !isFloor && pfnGetSpaceBoundingBox3DFB && XR_SUCCEEDED(pfnGetSpaceBoundingBox3DFB(g_vrState.session, sp, &box3)) && box3.extent.width > 0.05f && box3.extent.height > 0.05f) {
            float corners[8][3];
            int ci = 0;
            for (int ix = 0; ix < 2; ix++) for (int iy = 0; iy < 2; iy++) for (int iz = 0; iz < 2; iz++) {
                xformPt(loc.pose, box3.offset.x + ix * box3.extent.width, box3.offset.y + iy * box3.extent.height, box3.offset.z + iz * box3.extent.depth, corners[ci++]);
            }
            float minY = 1e9f, maxY = -1e9f, cx = 0.0f, cz = 0.0f;
            for (int k = 0; k < 8; k++) { minY = std::min(minY, corners[k][1]); maxY = std::max(maxY, corners[k][1]); cx += corners[k][0]; cz += corners[k][2]; }
            cx *= 0.125f; cz *= 0.125f;
            float ex[3], ez[3];
            xformPt(loc.pose, 1.0f, 0.0f, 0.0f, ex); ex[0] -= loc.pose.position.x; ex[2] -= loc.pose.position.z;
            const float yaw = (ex[0] * ex[0] + ex[2] * ex[2] > 1e-4f) ? (float)std::atan2((double)ex[2], (double)ex[0]) : 0.0f;
            const float c = std::cos(yaw), sn = std::sin(yaw);
            float hx = 0.0f, hz = 0.0f;
            for (int k = 0; k < 8; k++) {
                const float dx = corners[k][0] - cx, dz = corners[k][2] - cz;
                hx = std::max(hx, std::fabs( dx * c + dz * sn));
                hz = std::max(hz, std::fabs(-dx * sn + dz * c));
            }
            (void)ez;
            vr_mr_scene_add_platform(cx, maxY, cz, hx, hz, yaw, maxY - minY, 0);
            gevrHouseAddBox(&s_house, room, labelBuf[0] ? labelBuf : "OTHER", cx, cz, yaw, hx, hz, minY, maxY);
            if (g_sceneLocateFrames < 1000)   // (once a scene) what the Diorama's tables are
                LOGI("scene:   %s top %.2f m at (%.2f, %.2f), %.2f x %.2f m", labelBuf[0] ? labelBuf : "?", maxY, cx, cz, 2.0f * hx, 2.0f * hz);
            continue;
        }

        /* 2D plane (floor, tabletop surface, or wall face) */
        XrRect2Df box2{};
        if (pfnGetSpaceBoundingBox2DFB && XR_SUCCEEDED(pfnGetSpaceBoundingBox2DFB(g_vrState.session, sp, &box2)) && box2.extent.width > 0.05f && box2.extent.height > 0.05f) {
            float c0[3], c1[3], c2[3], c3[3];
            xformPt(loc.pose, box2.offset.x,                    box2.offset.y,                     0.0f, c0);
            xformPt(loc.pose, box2.offset.x + box2.extent.width, box2.offset.y,                    0.0f, c1);
            xformPt(loc.pose, box2.offset.x + box2.extent.width, box2.offset.y + box2.extent.height, 0.0f, c2);
            xformPt(loc.pose, box2.offset.x,                    box2.offset.y + box2.extent.height, 0.0f, c3);
            const float minY = std::min({ c0[1], c1[1], c2[1], c3[1] });
            const float maxY = std::max({ c0[1], c1[1], c2[1], c3[1] });
            if (isWall || (maxY - minY) > 0.35f) {
                const float dx01 = c1[0] - c0[0], dz01 = c1[2] - c0[2];
                const float dx03 = c3[0] - c0[0], dz03 = c3[2] - c0[2];
                const float* end = (dx01 * dx01 + dz01 * dz01 >= dx03 * dx03 + dz03 * dz03) ? c1 : c3;
                vr_mr_scene_add_wall(c0[0], c0[2], end[0], end[2], minY, maxY);
                // the house: a wall face, or an opening in one
                if (std::strstr(labelBuf, "DOOR_FRAME")) {
                    gevrHouseAddOpening(&s_house, room, GEVR_HOUSE_DOOR, c0[0], c0[2], end[0], end[2], minY, maxY);
                } else if (std::strstr(labelBuf, "WINDOW_FRAME")) {
                    gevrHouseAddOpening(&s_house, room, GEVR_HOUSE_WINDOW, c0[0], c0[2], end[0], end[2], minY, maxY);
                } else if (std::strstr(labelBuf, "OPENING")) {
                    gevrHouseAddOpening(&s_house, room, GEVR_HOUSE_GAP, c0[0], c0[2], end[0], end[2], minY, maxY);
                } else if (!std::strstr(labelBuf, "WALL_ART")) {   // a picture on a wall: its wall is there
                    gevrHouseAddWall(&s_house, room, c0[0], c0[2], end[0], end[2], minY, maxY,
                                     std::strstr(labelBuf, "INVISIBLE") != nullptr ? 1 : 0);
                }
            } else {
                const float cx = 0.25f * (c0[0] + c1[0] + c2[0] + c3[0]);
                const float cz = 0.25f * (c0[2] + c1[2] + c2[2] + c3[2]);
                const float yaw = (float)std::atan2((double)(c1[2] - c0[2]), (double)(c1[0] - c0[0]));
                const float c = std::cos(yaw), sn = std::sin(yaw);
                float hx = 0.0f, hz = 0.0f;
                const float* pts[4] = { c0, c1, c2, c3 };
                for (int k = 0; k < 4; k++) {
                    const float dx = pts[k][0] - cx, dz = pts[k][2] - cz;
                    hx = std::max(hx, std::fabs( dx * c + dz * sn));
                    hz = std::max(hz, std::fabs(-dx * sn + dz * c));
                }
                if (isFloor) vr_mr_scene_set_floor_y(maxY);
                vr_mr_scene_add_platform(cx, maxY, cz, hx, hz, yaw, 0.06f, isFloor ? 1 : 0);
            }
        }
    }
    // (the mesh's component may take a moment to switch on: up to 1 s more)
    if (!meshPending || g_sceneLocateFrames > 360) {
        LOGI("scene: located %d entities -> %d platforms, %d walls, %d mesh triangles (%s)", located,
             vr_mr_scene_platform_count(), vr_mr_scene_wall_count(), vr_mr_scene_mesh_tri_count(), labelTally.c_str());
        // the house: a room with no floor found keeps no outline (and says so)
        for (int ri = 0; ri < s_house.roomCount; ri++) {
            GevrHouseRoom& hr = s_house.rooms[ri];
            if (!roomHasFloor[ri]) hr.polyCount = 0;
            if (!roomHasCeil[ri] || hr.ceilY < hr.floorY + 0.5f) hr.ceilY = hr.floorY + 2.4f;
            LOGI("house: room %d floor %.2f m, ceiling %.2f m, %d corners, %.1f m2%s", ri, hr.floorY, hr.ceilY,
                 hr.polyCount, gevrHouseRoomArea(&s_house, ri), roomHasFloor[ri] ? "" : " (no floor found)");
        }
        // squared with the play space's axes first: the stair grid runs along them, and the
        // house came at another angle each launch (gevrHouseSquare); the turn goes into the
        // live frame, so the house still sits on the room
        const float squared = gevrHouseSquare(&s_house);
        LOGI("house: turned %.1f deg to square with the play space's axes", squared);
        // stairs: Space Setup labels none; the mesh shows them (gevr_house_stairs.h), and the
        // house carries them to the PC build and to peers
        gevrHouseFindStairs(&s_house);
        for (int si = 0; si < s_house.stairCount; si++)
            LOGI("house: stair %d from %.2f m up to %.2f m, %d x %d cells at %.2f %.2f", si, s_house.stairs[si].lo,
                 s_house.stairs[si].hi, s_house.stairs[si].nx, s_house.stairs[si].nz, s_house.stairs[si].x0, s_house.stairs[si].z0);
        char desc[256];
        gevrHouseDescribe(&s_house, desc, (int)sizeof(desc));
        gevrHouseSetLiveTurned(&s_house, squared);
        vr_house_anchor_take(time);
        const int saved = gevrHouseSave(&s_house, "gevr_house.txt");
        LOGI("house: %s%s", desc, saved == 0 ? "; saved gevr_house.txt" : "; could not save gevr_house.txt");
        g_sceneState = SCENE_DONE;
    }
}

extern "C" int VrHordeHouse;   // vr_settings: Horde's YOUR HOUSE (docs/house-mixed-reality.md)

static void vr_scene_tick(XrTime time)
{
    if (!g_sceneSupported || !g_vrState.sessionRunning) return;
    // the headset test hook: data/gevr_house_scan.txt saying "setup" asks for Space Setup as
    // Options' Scan now does (checked every 2 s; the file goes once read)
    {
        static int s_setupHookFrames = 0;
        if (++s_setupHookFrames >= 144) {
            s_setupHookFrames = 0;
            if (FILE* f = gevrControlOpen("gevr_house_scan.txt", "rb")) {
                char word[5] = { 0 };
                const size_t n = std::fread(word, 1, sizeof(word), f);
                std::fclose(f);
                if (n == sizeof(word) && std::memcmp(word, "setup", sizeof(word)) == 0) {
                    std::remove("gevr_house_scan.txt");
                    LOGI("house: gevr_house_scan.txt asks for Space Setup");
                    gevrHouseRequestRescan(1);
                }
            }
        }
    }
    // Options > Mixed reality's Scan the house again: Meta's Space Setup, over the game
    if (gevrHouseTakeRescan()) {
        vr_scene_init_procs();
        XrSceneCaptureRequestInfoFB info{ XR_TYPE_SCENE_CAPTURE_REQUEST_INFO_FB };
        XrAsyncRequestIdFB req = 0;
        const XrResult r = pfnRequestSceneCaptureFB ? pfnRequestSceneCaptureFB(g_vrState.session, &info, &req)
                                                    : XR_ERROR_FUNCTION_UNSUPPORTED;
        LOGI("house: Space Setup asked for (%d)", (int)r);
    }
    if (g_sceneState == SCENE_IDLE) {
        if (g_sceneRetryFrames > 0) { g_sceneRetryFrames--; return; }
        // house mode asks for the room too; so does the dump switch (data/gevr_house_scan.txt, checked every 2 s)
        static int s_houseSwitchFrames = 0;
        // YOUR HOUSE left on: the rooms now, before a Horde host reads them (gevr_house_level.c)
        if (VrHordeHouse && !gevrHouseScanRequested()) {
            LOGI("house: Your House is on; asking for the room");
            gevrHouseRequestScan();
        }
        if (!gevrHouseScanRequested() && ++s_houseSwitchFrames >= 144) {
            s_houseSwitchFrames = 0;
            if (FILE* f = gevrControlOpen("gevr_house_scan.txt", "rb")) {
                std::fclose(f);
                LOGI("house: gevr_house_scan.txt asks for the room");
                gevrHouseRequestScan();
            }
        }
        if (vr_mr_mode() != GEVR_MR_OFF || gevrHouseScanRequested()) vr_scene_start_query();
    } else if (g_sceneState == SCENE_LOCATE) {
        vr_scene_extract_surfaces(time);
    }
}

// ============================================================================
// SPACE - Reference Space Creation
// ============================================================================

static bool vr_create_play_space()
{
    LOGI("Creating play space");

    uint32_t count = 0;
    XR_CHECK_R(xrEnumerateReferenceSpaces(g_vrState.session, 0, &count, nullptr), false);

    std::vector<XrReferenceSpaceType> types(count);
    XR_CHECK_R(xrEnumerateReferenceSpaces(g_vrState.session, count, &count, types.data()), false);

    auto has = [&](XrReferenceSpaceType t) {
        return std::find(types.begin(), types.end(), t) != types.end();
    };

    if (has(XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT)) {
        gPlaySpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT;
        LOGI("Play space = LOCAL_FLOOR");
    } else if (has(XR_REFERENCE_SPACE_TYPE_STAGE)) {
        gPlaySpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        LOGI("Play space = STAGE");
    } else {
        gPlaySpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        LOGI("Play space = LOCAL");
    }

    // Only the first two report Y relative to the physical floor; LOCAL needs
    // the one-shot height calibration instead.
    gVrFloorRelativeSpace = (gPlaySpaceType != XR_REFERENCE_SPACE_TYPE_LOCAL);
    vr_recalibrate_head_height();

    XrReferenceSpaceCreateInfo spaceInfo{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    spaceInfo.referenceSpaceType            = gPlaySpaceType;
    spaceInfo.poseInReferenceSpace.orientation = { 0, 0, 0, 1 };
    spaceInfo.poseInReferenceSpace.position    = { 0, 0, 0 };

    XrResult result = xrCreateReferenceSpace(g_vrState.session, &spaceInfo, &g_vrState.playSpace);
    if (XR_FAILED(result)) {
        LOGE("xrCreateReferenceSpace(playSpace) failed: %d", (int)result);
        return false;
    }

    LOGI("Play space type = %d", (int)gPlaySpaceType);
    return true;
}

static bool vr_create_view_space()
{
    LOGI("Creating view space (head)");

    XrReferenceSpaceCreateInfo spaceInfo{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    spaceInfo.referenceSpaceType               = XR_REFERENCE_SPACE_TYPE_VIEW;
    spaceInfo.poseInReferenceSpace.orientation = { 0, 0, 0, 1 };
    spaceInfo.poseInReferenceSpace.position    = { 0, 0, 0 };

    XrResult result = xrCreateReferenceSpace(g_vrState.session, &spaceInfo, &g_vrState.viewSpace);

    if (XR_FAILED(result)) {
        LOGE("xrCreateReferenceSpace(viewSpace) failed: %d", (int)result);
        return false;
    }

    LOGI("View space created: %p", (void*)g_vrState.viewSpace);
    return true;
}

// ============================================================================
// SWAPCHAINS - Format Selection
// ============================================================================

static bool vr_format_supported(const std::vector<int64_t>& formats, int64_t fmt) {
    for (int64_t f : formats) if (f == fmt) return true;
    return false;
}

static int64_t vr_pick_swapchain_format(bool forQuadLayer = false)
{
    uint32_t count = 0;
    XrResult r0 = xrEnumerateSwapchainFormats(g_vrState.session, 0, &count, nullptr);
    if (XR_FAILED(r0) || count == 0) {
        LOGE("xrEnumerateSwapchainFormats(count) failed r=%d count=%u", (int)r0, count);
        return (int64_t)GL_RGBA8;
    }

    std::vector<int64_t> formats(count);
    XrResult r1 = xrEnumerateSwapchainFormats(g_vrState.session, count, &count, formats.data());
    if (XR_FAILED(r1) || count == 0) {
        LOGE("xrEnumerateSwapchainFormats(data) failed r=%d count=%u", (int)r1, count);
        return (int64_t)GL_RGBA8;
    }

    for (uint32_t i = 0; i < count; i++) {
        LOGI("supported[%u] = 0x%llx (%lld)", i,
             (unsigned long long)formats[i], (long long)formats[i]);
    }

#ifdef GEVR_XR_ES
    /*
     * The game's colours are already display-encoded (sRGB). The compositor
     * reads a UNORM swapchain (GL_RGBA8) as linear and encodes it again on
     * output: measured on device, a 128 grey came out as 188 - the whole game
     * too bright. An sRGB swapchain is decoded correctly, which is also what
     * the desktop build (below) and the framebuffer-effect blit's
     * linear_to_srgb assume. GLES encodes every write to an sRGB target unless
     * EXT_sRGB_write_control switches that off, so take the sRGB format only
     * when the extension is there (then writes are raw), and fall back to the
     * old order without it.
     */
    static int srgbWriteControl = -1;
    if (srgbWriteControl < 0) {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        srgbWriteControl = ext && strstr(ext, "GL_EXT_sRGB_write_control") ? 1 : 0;
        LOGI("sRGB write control %s", srgbWriteControl ? "available" : "missing");
    }
    if (srgbWriteControl && vr_format_supported(formats, (int64_t)GL_SRGB8_ALPHA8)) {
        glDisable(0x8DB9 /* GL_FRAMEBUFFER_SRGB_EXT */);
        g_srgbWritesRaw = true;
        LOGI("picked format=0x%llx (sRGB, writes raw)", (unsigned long long)GL_SRGB8_ALPHA8);
        return (int64_t)GL_SRGB8_ALPHA8;
    }
    // Without sRGB write control, upstream's order: eyes RGBA8 first, quads sRGB first.
    // Yeux (projection layer) : inchangé, GL_RGBA8 en premier.
    static const int64_t prefEyes[] = {
            (int64_t)GL_RGBA8,
            (int64_t)GL_RGB10_A2,
            (int64_t)GL_RGBA16F,
            (int64_t)GL_SRGB8_ALPHA8,
    };

    // Quads (menu / HUD armes) : GL_SRGB8_ALPHA8 en premier, sinon le compositeur
    // Quest ré-encode des valeurs déjà en gamma => couleurs délavées.
    static const int64_t prefQuad[] = {
            (int64_t)GL_SRGB8_ALPHA8,
            (int64_t)GL_RGBA8,
            (int64_t)GL_RGB10_A2,
            (int64_t)GL_RGBA16F,
    };

    const int64_t* preferred = forQuadLayer ? prefQuad : prefEyes;
#else
    // PC : inchangé (le paramètre forQuadLayer n'a aucun effet).
    static const int64_t prefPC[] = {
            (int64_t)GL_SRGB8_ALPHA8,
            (int64_t)GL_RGBA8,
            (int64_t)GL_RGB10_A2,
            (int64_t)GL_RGBA16F,
    };

    const int64_t* preferred = prefPC;
#endif

    const size_t preferredCount = 4;

    for (size_t i = 0; i < preferredCount; i++) {
        const int64_t fmt = preferred[i];
        if (vr_format_supported(formats, fmt)) {
            LOGI("picked format=0x%llx (%lld)%s",
                 (unsigned long long)fmt, (long long)fmt,
                 forQuadLayer ? " [quad]" : " [eye]");
            return fmt;
        }
    }

    LOGI("no preferred format found, using first supported=0x%llx (%lld)",
         (unsigned long long)formats[0], (long long)formats[0]);
    return formats[0];
}

// ============================================================================
// SWAPCHAINS - Texture Creation
// ============================================================================

static bool vr_create_swapchains()
{
    const int64_t chosenFormat = vr_pick_swapchain_format();

    XrSwapchainCreateInfo swapInfo{ XR_TYPE_SWAPCHAIN_CREATE_INFO };
    swapInfo.usageFlags  = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    swapInfo.format      = chosenFormat;
    swapInfo.sampleCount = 1;
    swapInfo.width       = g_internalRenderWidth;
    swapInfo.height      = g_internalRenderHeight;
    swapInfo.faceCount   = 1;
    swapInfo.arraySize   = use_multiview ? 2 : 1;
    swapInfo.mipCount    = 1;

    // Under multiview both eyes are array layers of a single swapchain, so only [0] is ever
    // acquired, submitted or enumerated -- a second one was a full extra set of eye buffers
    // that nothing ever read. At a 3.0 render scale that is ~735 MiB of dead VRAM.
    const int swapchainCount = use_multiview ? 1 : 2;

    for (int eye = 0; eye < swapchainCount; eye++) {
        XrResult result = xrCreateSwapchain(g_vrState.session, &swapInfo, &g_vrState.swapchains[eye]);
        if (XR_FAILED(result)) {
            LOGE("xrCreateSwapchain eye=%d failed: %d (format=0x%llx)",
                 eye, (int)result, (unsigned long long)chosenFormat);
            return false;
        }

        uint32_t imageCount = 0;
        XrResult countResult = xrEnumerateSwapchainImages(g_vrState.swapchains[eye], 0, &imageCount, nullptr);
        if (XR_FAILED(countResult)) {
            LOGE("xrEnumerateSwapchainImages(count) eye=%d failed: %d", eye, (int)countResult);
            return false;
        }

        LOGI("Swapchain eye=%d created (format=0x%llx) images=%u",
             eye, (unsigned long long)chosenFormat, imageCount);
    }

    return true;
}


// ============================================================================
// SWAPCHAINS - MENU Texture Creation
// ============================================================================
static void vr_destroy_menu_swapchains()
{
    XrSwapchain *handles[] = {&g_menuSwapchain, &g_menuSwapchainR, &g_menuSwapchainH, &g_menuSwapchainP};
    for (auto handle : handles) {
        if (*handle != XR_NULL_HANDLE) xrDestroySwapchain(*handle);
        *handle = XR_NULL_HANDLE;
    }
    g_menuSwapchainImages.clear();
    g_menuSwapchainImagesR.clear();
    g_menuSwapchainImagesH.clear();
    g_menuSwapchainImagesP.clear();
    g_menuSwapchainWidth = g_menuSwapchainHeight = 0;
}

template <class Images>
static bool vr_load_swapchain_images(XrSwapchain swapchain, Images &images)
{
    uint32_t count = 0;
    XrResult result = xrEnumerateSwapchainImages(swapchain, 0, &count, nullptr);
    if (XR_FAILED(result) || count == 0) return false;
#ifdef GEVR_XR_ES
    images.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
#else
    images.resize(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR});
#endif
    result = xrEnumerateSwapchainImages(swapchain, count, &count,
                                       reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data()));
    if (XR_FAILED(result) || count == 0 || count > images.size()) {
        images.clear();
        return false;
    }
    images.resize(count);
    // the runtime's texture names, for a layer that shows another's picture
    // (SteamVR: a scope lens with the weapon wheel's): are they this context's
    // textures, and how big does this context think they are?
    {
        GLint prevTex = 0, w0 = 0, h0 = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        const GLboolean known = glIsTexture((GLuint)images[0].image);
#ifndef GEVR_XR_ES   // the Quest's GLES 3.0 has no texture size query
        if (known) {
            glBindTexture(GL_TEXTURE_2D, (GLuint)images[0].image);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w0);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h0);
            glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        }
#endif
        LOGI("swapchain %p: %u images, textures %u..%u (this context: %s, %dx%d)", (void *)swapchain, count,
             (unsigned)images[0].image, (unsigned)images[count - 1].image, known ? "known" : "NOT its own", w0, h0);
    }
    return true;
}


/*
 * Application SpaceWarp. A game frame's eye pass is drawn once more, cheaply
 * (gfx_opengl.cpp gfx_vr_motion_pass: one program, no textures), into these
 * motion-vector and depth images at the runtime's recommended size, and they
 * go with the projection layer; the runtime then runs the app at half the
 * display rate and makes the frames between. That removes the redraw replay,
 * which at 120 Hz drew every game frame's draws a second time. The launcher's
 * Display page toggle (goldeneye-vr.ini SpaceWarp) or files/gevr_spacewarp.txt turns it on.
 */
static XrSwapchain g_swMotionSwapchain = XR_NULL_HANDLE, g_swDepthSwapchain = XR_NULL_HANDLE;
#ifdef GEVR_XR_ES
static std::vector<XrSwapchainImageOpenGLESKHR> g_swMotionImages, g_swDepthImages;
#else
static std::vector<XrSwapchainImageOpenGLKHR> g_swMotionImages, g_swDepthImages;
#endif
static GLuint g_swFbo = 0;
static bool g_swOn = false;        // swapchains made: the setting and the runtime allow it
static bool g_swFrameReady = false; // this frame's motion vectors were drawn: chain them
static bool g_swFboChecked = false;
static int g_swOverride = -1;      // files/gevr_spacewarp.txt (profiling): 0 off, 1 on, -1 the setting
static bool g_swMadeTried = false; // the images were made, or failed, this session
extern "C" int VrSpaceWarp;        // vr_settings: goldeneye-vr.ini SpaceWarp (1, 0, -1 with Bean)
extern "C" int gevrBeanIsEnabled(void);

static int vr_spacewarp_override(void)
{
    int value = -1;
    if (FILE *control = gevrBeanControlOpen("gevr_spacewarp.txt")) {
        int v = 0;
        if (fscanf(control, "%d", &v) == 1) value = v != 0;
        fclose(control);
    }
    return value;
}

/* The display's rate as the runtime runs it, asked at most once a second
 * (vr_spacewarp_setting_on reads it every frame); 0 when unknown. */
static float vr_spacewarp_display_hz(void)
{
    static float hz = 0.0f;
    static auto last = std::chrono::steady_clock::time_point();
    const auto now = std::chrono::steady_clock::now();
    if (!g_refreshRateSupported || g_vrState.session == XR_NULL_HANDLE) return 0.0f;
    if (hz > 0.0f && now - last < std::chrono::seconds(1)) return hz;
    last = now;
    PFN_xrVoidFunction proc = nullptr;
    float actual = 0.0f;
    if (XR_SUCCEEDED(xrGetInstanceProcAddr(g_vrState.instance, "xrGetDisplayRefreshRateFB", &proc)) && proc
        && XR_SUCCEEDED(reinterpret_cast<PFN_xrGetDisplayRefreshRateFB>(proc)(g_vrState.session, &actual))
        && std::isfinite(actual) && actual > 0.0f) {
        hz = actual;
    }
    return hz;
}

/* The setting: on or off as chosen, or (-1, the default) on while Bean is,
 * which needs it to hold 120 Hz while turning, and only at 120 Hz (user,
 * 2026-11-05). SpaceWarp draws at half the display rate and the game ticks
 * at 60 Hz: at 120 Hz each drawn frame is one tick, but at 90 Hz the pump
 * steps 1, 1, 2 ticks a frame and nothing eases Bond between them, so stick
 * walking judders at a 15 Hz beat under a smooth head (crash report
 * c4cc34bf, Control at 90 Hz: "feels like it's skipping frames"). Read
 * every frame, so turning Bean on or off in game takes SpaceWarp with it.
 *
 * Never above 120 Hz, chosen or not: half of 144 is 72 drawn frames to 60
 * ticks, and the twelve a second that repeat a tick carry no motion vectors
 * (gfx_pc.cpp, fresh), so the runtime dropped SpaceWarp and set it up again
 * at each one: Dam with Bean fell to 82 fps (2026-12-28), worse than off. */
#define VR_SPACEWARP_MAX_HZ 125.0f
#ifdef GEVR_VISIONOS
extern "C" int vosHoldsFrames(void);   // port/visionos/vos_xr.mm
#endif
extern "C" int vr_spacewarp_setting_on(void)
{
    if (vr_spacewarp_display_hz() > VR_SPACEWARP_MAX_HZ) return 0;
    if (VrSpaceWarp >= 0) return VrSpaceWarp != 0;
#ifdef GEVR_VISIONOS
    /* Vision Pro: while the runtime holds each picture over two or more panel
     * slots, its composite moves the held ones on by these motion vectors
     * (vos_xr.mm vos_proj_fs); at a full 90 Hz they would cost a pass for
     * nothing. The held 45 fps doubled every edge while walking or turning
     * (tester, 2026-11-19).
     * Off by default since 2026-11-25 (report 09265b33): the motion pass is a
     * second run of the frame's draws, and under the emulated multiview it
     * switched eyes per draw too; the frame that turned it on at 45 fps went
     * from 20 to 47 ms, so the hold grew to 3 and 4 slots (22.5 fps). The
     * eye pass now draws each eye whole (gevr_mv_emu_view_pass), and Vision
     * Pro is fast enough to hold its panel rate without it (user, 2026-11-25):
     * off unless the player turns it on. */
    return 0 && vosHoldsFrames();
#else
    return gevrBeanIsEnabled() != 0 && vr_spacewarp_display_hz() > 115.0f;
#endif
}

static bool vr_spacewarp_wanted(void)
{
    if (vr_mr_active()) return false;
    return g_swOverride >= 0 ? g_swOverride != 0 : vr_spacewarp_setting_on() != 0;
}

static void vr_spacewarp_destroy(void)
{
    if (g_swFbo) { glDeleteFramebuffers(1, &g_swFbo); g_swFbo = 0; }
    if (g_swMotionSwapchain != XR_NULL_HANDLE) { xrDestroySwapchain(g_swMotionSwapchain); g_swMotionSwapchain = XR_NULL_HANDLE; }
    if (g_swDepthSwapchain != XR_NULL_HANDLE) { xrDestroySwapchain(g_swDepthSwapchain); g_swDepthSwapchain = XR_NULL_HANDLE; }
    g_swMotionImages.clear();
    g_swDepthImages.clear();
    g_swOn = g_swFrameReady = g_swFboChecked = false;
}

static void vr_spacewarp_make(void)
{
    g_swMadeTried = true;
    if (!g_spaceWarpSupported || !use_multiview || g_spaceWarpWidth < 16 || g_spaceWarpHeight < 16) return;
    XrSwapchainCreateInfo info{ XR_TYPE_SWAPCHAIN_CREATE_INFO };
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    info.format = GL_RGBA16F;
    info.sampleCount = 1;
    info.width = g_spaceWarpWidth;
    info.height = g_spaceWarpHeight;
    info.faceCount = 1;
    info.arraySize = 2;
    info.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &g_swMotionSwapchain))
        || !vr_load_swapchain_images(g_swMotionSwapchain, g_swMotionImages)) {
        LOGE("SpaceWarp: motion-vector swapchain failed");
        vr_spacewarp_destroy();
        return;
    }
    info.usageFlags = XR_SWAPCHAIN_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    info.format = GL_DEPTH24_STENCIL8;
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &g_swDepthSwapchain))
        || !vr_load_swapchain_images(g_swDepthSwapchain, g_swDepthImages)) {
        LOGE("SpaceWarp: depth swapchain failed");
        vr_spacewarp_destroy();
        return;
    }
    glGenFramebuffers(1, &g_swFbo);
    g_swOn = g_swFbo != 0;
    LOGI("SpaceWarp: on (%u x %u, %zu/%zu images)", g_spaceWarpWidth, g_spaceWarpHeight,
         g_swMotionImages.size(), g_swDepthImages.size());
}

/* Session start: the file switch is read once; the images are made the first
 * time a game frame wants them, so the launcher's toggle takes effect in the
 * next level without a restart. */
static void vr_spacewarp_create(void)
{
    g_swOverride = vr_spacewarp_override();
    g_swMadeTried = false;
    const bool wanted = vr_spacewarp_wanted();
    LOGI("gevr spacewarp: wanted=%d supported=%d size=%ux%u multiview=%d", wanted ? 1 : 0,
         g_spaceWarpSupported ? 1 : 0, g_spaceWarpWidth, g_spaceWarpHeight, use_multiview ? 1 : 0);
    if (wanted) vr_spacewarp_make();
}

/* vr_menus.cpp: the toggle is offered where the runtime has the extension. */
extern "C" int vr_spacewarp_supported(void)
{
    return g_spaceWarpSupported && use_multiview && g_spaceWarpWidth >= 16 && g_spaceWarpHeight >= 16;
}

/* gfx_pc.cpp, after a game frame's eye replay: bind and clear this frame's
 * motion-vector and depth images. 0: SpaceWarp is off, or no stereo game frame. */
extern "C" int vr_spacewarp_begin(void)
{
    if (!vr_spacewarp_wanted() || !g_frameStarted || !g_frameState.shouldRender) return 0;
    if (!g_swOn && !g_swMadeTried) vr_spacewarp_make();
    if (!g_swOn) return 0;
    uint32_t mv = 0, depth = 0;
    XrSwapchainImageAcquireInfo acquire{ XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    XrSwapchainImageWaitInfo wait{ XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    wait.timeout = XR_INFINITE_DURATION;
    if (XR_FAILED(xrAcquireSwapchainImage(g_swMotionSwapchain, &acquire, &mv))) return 0;
    if (XR_FAILED(xrWaitSwapchainImage(g_swMotionSwapchain, &wait))) return 0;
    if (XR_FAILED(xrAcquireSwapchainImage(g_swDepthSwapchain, &acquire, &depth))) {
        XrSwapchainImageReleaseInfo release{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
        xrReleaseSwapchainImage(g_swMotionSwapchain, &release);
        return 0;
    }
    xrWaitSwapchainImage(g_swDepthSwapchain, &wait);
    glBindFramebuffer(GL_FRAMEBUFFER, g_swFbo);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, g_swMotionImages[mv].image, 0, 0, 2);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, g_swDepthImages[depth].image, 0, 0, 2);
    if (!g_swFboChecked) {
        g_swFboChecked = true;
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        LOGI("SpaceWarp: framebuffer status 0x%x", status);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            XrSwapchainImageReleaseInfo release{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
            xrReleaseSwapchainImage(g_swMotionSwapchain, &release);
            xrReleaseSwapchainImage(g_swDepthSwapchain, &release);
            vr_spacewarp_destroy();
            return 0;
        }
    }
    glViewport(0, 0, (GLsizei)g_spaceWarpWidth, (GLsizei)g_spaceWarpHeight);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xff);
    const GLfloat zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    glClearBufferfv(GL_COLOR, 0, zero);
    glClearBufferfi(GL_DEPTH_STENCIL, 0, 1.0f, 0);
    return 1;
}

extern "C" void vr_spacewarp_end(void)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    XrSwapchainImageReleaseInfo release{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage(g_swMotionSwapchain, &release);
    xrReleaseSwapchainImage(g_swDepthSwapchain, &release);
    g_swFrameReady = true;
}

static bool vr_create_menu_swapchain()
{
    g_menuSwapchainWidth  = (uint32_t)g_internalRenderWidth;
    g_menuSwapchainHeight = (uint32_t)g_internalRenderHeight;

    // Quad layers: sRGB format preferred on Android (see vr_pick_swapchain_format)
    const int64_t chosenFormat = vr_pick_swapchain_format(/*forQuadLayer=*/true);
#ifdef GEVR_XR_ES
    g_menuSwapchainIsSrgb = (chosenFormat == (int64_t)GL_SRGB8_ALPHA8);
#endif

    XrSwapchainCreateInfo swapchainInfo = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    swapchainInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    swapchainInfo.format     = chosenFormat;
    swapchainInfo.sampleCount = 1;
    swapchainInfo.width      = g_menuSwapchainWidth;
    swapchainInfo.height     = g_menuSwapchainHeight;
    swapchainInfo.faceCount  = 1;
    swapchainInfo.arraySize  = 1;
    swapchainInfo.mipCount   = 1;

    // Swapchain Left
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &swapchainInfo, &g_menuSwapchain))) {
        LOGE("xrCreateSwapchain (menu L) failed (format=0x%llx)", (unsigned long long)chosenFormat);
        return false;
    }
    if (!vr_load_swapchain_images(g_menuSwapchain, g_menuSwapchainImages)) return false;

    // Swapchain Right
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &swapchainInfo, &g_menuSwapchainR))) {
        LOGE("xrCreateSwapchain (menu R) failed (format=0x%llx)", (unsigned long long)chosenFormat);
        return false;
    }
    if (!vr_load_swapchain_images(g_menuSwapchainR, g_menuSwapchainImagesR)) return false;

    // Swapchain head-locked
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &swapchainInfo, &g_menuSwapchainH))) {
        LOGE("xrCreateSwapchain (menu H) failed (format=0x%llx)", (unsigned long long)chosenFormat);
        return false;
    }
    if (!vr_load_swapchain_images(g_menuSwapchainH, g_menuSwapchainImagesH)) return false;

    // Swapchain for the weapon panel (issue #10)
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &swapchainInfo, &g_menuSwapchainP))) {
        LOGE("xrCreateSwapchain (menu P) failed (format=0x%llx)", (unsigned long long)chosenFormat);
        return false;
    }
    if (!vr_load_swapchain_images(g_menuSwapchainP, g_menuSwapchainImagesP)) return false;

    LOGI("Menu swapchains created L/R/H/P: %u x %u (format=0x%llx)",
         g_menuSwapchainWidth, g_menuSwapchainHeight, (unsigned long long)chosenFormat);

    // The scope lenses (issue #40), one per hand: the scope target's size.
    // Without one that scope just doesn't show; the menus above still work.
    swapchainInfo.width  = GEVR_SCOPE_RES;
    swapchainInfo.height = GEVR_SCOPE_RES;
    for (int hand = 0; hand < 2; hand++) {
        if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &swapchainInfo, &g_scopeSwapchain[hand]))) {
            LOGE("xrCreateSwapchain (scope, hand %d) failed (format=0x%llx)", hand, (unsigned long long)chosenFormat);
            g_scopeSwapchain[hand] = XR_NULL_HANDLE;
        } else {
            if (!vr_load_swapchain_images(g_scopeSwapchain[hand], g_scopeSwapchainImages[hand])) {
                xrDestroySwapchain(g_scopeSwapchain[hand]);
                g_scopeSwapchain[hand] = XR_NULL_HANDLE;
            }
        }
    }
    return true;
}





#ifdef GEVR_XR_ES
static GLuint s_menuCopyProg = 0;
static GLuint s_menuCopyVao  = 0;
static bool   s_menuCopyFailed = false;

static bool vr_menu_copy_init()
{
    if (s_menuCopyProg) return true;
    if (s_menuCopyFailed) return false;

    static const char* vsSrc =
            "#version 300 es\n"
            "const vec2 pos[3] = vec2[3](vec2(-1.0,-1.0), vec2(3.0,-1.0), vec2(-1.0,3.0));\n"
            "void main() { gl_Position = vec4(pos[gl_VertexID], 0.0, 1.0); }\n";

    // Source : octets gamma PREMULTIPLIES (blend SRC_ALPHA sur clear transparent).
    // Sortie : on écrit du linéaire; le GPU ré-encode en sRGB à l'écriture dans
    // GL_SRGB8_ALPHA8 => octets finaux == octets du jeu, et le compositeur les
    // décode correctement (recette identique à celle du PC).
    static const char* fsSrc =
            "#version 300 es\n"
            "precision highp float;\n"
            "uniform sampler2D uTex;\n"
            "out vec4 o;\n"
            "vec3 srgb_to_linear(vec3 c) {\n"
            "    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));\n"
            "}\n"
            "void main() {\n"
            "    vec4 c = texelFetch(uTex, ivec2(gl_FragCoord.xy), 0);\n"
            "    vec3 straight = (c.a > 0.0) ? clamp(c.rgb / c.a, 0.0, 1.0) : vec3(0.0);\n"
            "    o = vec4(srgb_to_linear(straight) * c.a, c.a);\n"   // re-prémultiplié en linéaire
            "}\n";

    auto compile = [](GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512]; glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            LOGE("menu copy shader compile error: %s", log);
            glDeleteShader(s); return 0;
        }
        return s;
    };

    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) { s_menuCopyFailed = true; return false; }

    GLuint p = glCreateProgram();
    glAttachShader(p, vs); glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs); glDeleteShader(fs);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { LOGE("menu copy program link failed"); glDeleteProgram(p); s_menuCopyFailed = true; return false; }

    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "uTex"), 0);
    glUseProgram(0);

    glGenVertexArrays(1, &s_menuCopyVao);
    s_menuCopyProg = p;
    return true;
}
#endif

static void vr_copy_menu_layer(GLuint srcTex, GLuint dstTex, GLuint& srcFbo, GLuint& dstFbo)
{
    if (!dstFbo) glGenFramebuffers(1, &dstFbo);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dstTex, 0);

#ifdef GEVR_XR_ES
    if (g_menuSwapchainIsSrgb && vr_menu_copy_init()) {
        GLint prevProg = 0, prevVao = 0, prevTex = 0, prevActive = 0, vp[4];
        GLboolean prevBlend   = glIsEnabled(GL_BLEND);
        GLboolean prevScissor = glIsEnabled(GL_SCISSOR_TEST);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_VIEWPORT, vp);

        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glViewport(0, 0, g_menuSwapchainWidth, g_menuSwapchainHeight);

        glUseProgram(s_menuCopyProg);
        glBindVertexArray(s_menuCopyVao);
        glBindTexture(GL_TEXTURE_2D, srcTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        glActiveTexture((GLenum)prevActive);
        glBindVertexArray((GLuint)prevVao);
        glUseProgram((GLuint)prevProg);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        if (prevBlend)   glEnable(GL_BLEND);        else glDisable(GL_BLEND);
        if (prevScissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
#endif

    if (!srcFbo) glGenFramebuffers(1, &srcFbo);

    // Chemin d'origine (PC, ou Android si le runtime n'offre pas SRGB8_ALPHA8)
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, srcTex, 0);

    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);

    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, g_menuSwapchainWidth, g_menuSwapchainHeight,
                      0, 0, g_menuSwapchainWidth, g_menuSwapchainHeight,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glEnable(GL_SCISSOR_TEST);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}


static void vr_update_menu_swapchain_L()
{
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquireInfo{ XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    xrAcquireSwapchainImage(g_menuSwapchain, &acquireInfo, &imageIndex);

    XrSwapchainImageWaitInfo waitInfo{ XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_menuSwapchain, &waitInfo);

    GLuint srcTex = gfx_opengl_get_vr_menu_texture();
    GLuint dstTex = g_menuSwapchainImages[imageIndex].image;

    static GLuint srcFboL = 0, dstFboL = 0;
    vr_copy_menu_layer(srcTex, dstTex, srcFboL, dstFboL);

    XrSwapchainImageReleaseInfo releaseInfo{ XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage(g_menuSwapchain, &releaseInfo);
}

#ifdef GEVR_XR_PC
/* Tests (vr_pc_eye_dump): the next menu swapchain images as the runtime gets them */
static bool g_dumpMenuSwapchains;
static void vr_pc_write_tex_bmp(GLuint tex, const char *name)
{
    GLint prev = 0, w = 0, h = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glBindTexture(GL_TEXTURE_2D, tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    if (w <= 1 || h <= 1) { glBindTexture(GL_TEXTURE_2D, prev); return; }
    std::vector<uint8_t> px((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindTexture(GL_TEXTURE_2D, prev);
    size_t drawn = 0, alphaSum = 0;
    for (size_t i = 3; i < px.size(); i += 4) { drawn += px[i] != 0; alphaSum += px[i]; }
    FILE *f = fopen(name, "wb");
    if (!f) return;
    const int ow = w / 2, oh = h / 2, stride = (ow * 3 + 3) & ~3;
    uint8_t hdr[54] = {'B', 'M'};
    auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) hdr[at + i] = (uint8_t)(v >> (8 * i)); };
    put32(2, 54u + (uint32_t)stride * oh); put32(10, 54); put32(14, 40); put32(18, (uint32_t)ow); put32(22, (uint32_t)oh);
    hdr[26] = 1; hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    std::vector<uint8_t> row(stride, 0);
    for (int y = 0; y < oh; y++) {
        const uint8_t *src = px.data() + (size_t)(y * 2) * w * 4;
        for (int x = 0; x < ow; x++) {
            const uint8_t *q = src + (size_t)(x * 2) * 4;
            row[x * 3 + 0] = q[2]; row[x * 3 + 1] = q[1]; row[x * 3 + 2] = q[0];
        }
        fwrite(row.data(), 1, stride, f);
    }
    fclose(f);
    LOGI("eye dump: %s %dx%d, %zu pixels drawn, mean alpha of those %.1f", name, w, h, drawn,
         drawn ? (double)alphaSum / drawn : 0.0);
}
#endif

static void vr_update_menu_swapchain_R()
{
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    xrAcquireSwapchainImage(g_menuSwapchainR, &acquireInfo, &imageIndex);
    XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_menuSwapchainR, &waitInfo);

    static GLuint srcFbo = 0, dstFbo = 0;
    vr_copy_menu_layer(gfx_opengl_get_vr_menu_texture_R(),
                       g_menuSwapchainImagesR[imageIndex].image, srcFbo, dstFbo);
#ifdef GEVR_XR_PC
    if (g_dumpMenuSwapchains) vr_pc_write_tex_bmp(g_menuSwapchainImagesR[imageIndex].image, "swR.bmp");
#endif

    XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_menuSwapchainR, &releaseInfo);
}

static void vr_update_menu_swapchain_H()
{
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    xrAcquireSwapchainImage(g_menuSwapchainH, &acquireInfo, &imageIndex);

    XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_menuSwapchainH, &waitInfo);

    GLuint srcTex = gfx_opengl_get_vr_menu_texture_H();
    GLuint dstTex = g_menuSwapchainImagesH[imageIndex].image;

    static GLuint srcFboH = 0, dstFboH = 0;
    vr_copy_menu_layer(srcTex, dstTex, srcFboH, dstFboH);

    XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_menuSwapchainH, &releaseInfo);
}

static void vr_update_menu_swapchain_P()
{
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    xrAcquireSwapchainImage(g_menuSwapchainP, &acquireInfo, &imageIndex);

    XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_menuSwapchainP, &waitInfo);

    static GLuint srcFboP = 0, dstFboP = 0;
    vr_copy_menu_layer(gfx_opengl_get_vr_menu_texture_P(), g_menuSwapchainImagesP[imageIndex].image, srcFboP, dstFboP);
#ifdef GEVR_XR_PC
    if (g_dumpMenuSwapchains) vr_pc_write_tex_bmp(g_menuSwapchainImagesP[imageIndex].image, "swP.bmp");
#endif

    XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_menuSwapchainP, &releaseInfo);
}

/*
 * The sniper scope's lens (issue #40): the scope's view (gfx_opengl.cpp
 * gfx_vr_scope_render) cut round with a thin dark rim, premultiplied. Its
 * sight is the game's own red one, drawn into the view. The colours are the
 * game's display-encoded bytes: with sRGB write control off (the usual case,
 * vr_pick_swapchain_format) they go into the sRGB image unchanged, as the eye
 * buffers' do. Converting them to linear first, as the menu copy does, left
 * the lens very dark (user).
 */
#if defined(ANDROID) || defined(GEVR_PCVR)   /* the round lens: NVIDIA runs the ES 3.0 shader too */
static GLuint s_scopeCopyProg = 0;
static GLint  s_scopeCopySrgbLoc = -1;
static bool   s_scopeCopyFailed = false;
static GLuint s_scopeCopyVao = 0;
// The game's bytes go into the sRGB image unchanged unless the runtime encodes
// writes to it (the Quest's menu path); desktop GL writes them raw.
static int vr_scope_copy_srgb(void)
{
#ifdef GEVR_XR_ES
    return (g_menuSwapchainIsSrgb && !g_srgbWritesRaw) ? 1 : 0;
#else
    return 0;
#endif
}

static bool vr_scope_copy_init()
{
    if (s_scopeCopyProg) return true;
    if (s_scopeCopyFailed) return false;

    static const char* vsSrc =
            "#version 300 es\n"
            "const vec2 pos[3] = vec2[3](vec2(-1.0,-1.0), vec2(3.0,-1.0), vec2(-1.0,3.0));\n"
            "void main() { gl_Position = vec4(pos[gl_VertexID], 0.0, 1.0); }\n";
    static const char* fsSrc =
            "#version 300 es\n"
            "precision highp float;\n"
            "uniform sampler2D uTex;\n"
            "uniform int uSrgb;\n"
            "out vec4 o;\n"
            "void main() {\n"
            "    const float size = 512.0;\n"
            "    vec2 uv = gl_FragCoord.xy / size;\n"
            "    vec2 p = uv * 2.0 - 1.0;\n"
            "    float r = length(p);\n"
            "    float px = 2.0 / size;\n"
            "    float a = 1.0 - smoothstep(1.0 - 2.0 * px, 1.0, r);\n"
            "    if (a <= 0.0) { o = vec4(0.0); return; }\n"
            "    vec3 c = texture(uTex, uv).rgb;\n"
            "    c *= 1.0 - 0.6 * smoothstep(0.9, 1.0, r);\n"
            "    if (uSrgb == 1) c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));\n"
            "    o = vec4(c * a, a);\n"
            "}\n";

    auto compile = [](GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512]; glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            LOGE("scope copy shader compile error: %s", log);
            glDeleteShader(s); return 0;
        }
        return s;
    };

    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) { s_scopeCopyFailed = true; return false; }

    GLuint p = glCreateProgram();
    glAttachShader(p, vs); glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs); glDeleteShader(fs);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { LOGE("scope copy program link failed"); glDeleteProgram(p); s_scopeCopyFailed = true; return false; }

    GLint prevProg = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glUseProgram(p);
    glUniform1i(glGetUniformLocation(p, "uTex"), 0);
    glUseProgram((GLuint)prevProg);
    s_scopeCopySrgbLoc = glGetUniformLocation(p, "uSrgb");
    s_scopeCopyProg = p;
    return true;
}
#endif

static void vr_update_scope_swapchain(int hand, GLuint srcTex)
{
    uint32_t imageIndex = 0;
    XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    xrAcquireSwapchainImage(g_scopeSwapchain[hand], &acquireInfo, &imageIndex);
    XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_scopeSwapchain[hand], &waitInfo);

    static GLuint dstFbo = 0;
    if (!dstFbo) glGenFramebuffers(1, &dstFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           g_scopeSwapchainImages[hand][imageIndex].image, 0);

#if defined(ANDROID) || defined(GEVR_PCVR)
    if (vr_scope_copy_init()) {
        GLint prevProg = 0, prevVao = 0, prevTex = 0, prevActive = 0, vp[4];
        GLboolean prevBlend   = glIsEnabled(GL_BLEND);
        GLboolean prevScissor = glIsEnabled(GL_SCISSOR_TEST);
        GLboolean prevDepth   = glIsEnabled(GL_DEPTH_TEST);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_VIEWPORT, vp);

        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glViewport(0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES);

        glUseProgram(s_scopeCopyProg);
        glUniform1i(s_scopeCopySrgbLoc, vr_scope_copy_srgb());
        if (!s_scopeCopyVao) glGenVertexArrays(1, &s_scopeCopyVao);
        glBindVertexArray(s_scopeCopyVao);
        glBindTexture(GL_TEXTURE_2D, srcTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        glActiveTexture((GLenum)prevActive);
        glBindVertexArray((GLuint)prevVao);
        glUseProgram((GLuint)prevProg);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        if (prevBlend)   glEnable(GL_BLEND);        else glDisable(GL_BLEND);
        if (prevScissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
        if (prevDepth)   glEnable(GL_DEPTH_TEST);   else glDisable(GL_DEPTH_TEST);
    }
#else
    {
        static GLuint srcFbo = 0;
        if (!srcFbo) glGenFramebuffers(1, &srcFbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, srcTex, 0);
        glDisable(GL_SCISSOR_TEST);
        glBlitFramebuffer(0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES, 0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glEnable(GL_SCISSOR_TEST);
    }
#endif
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
#ifdef GEVR_XR_PC
    // the eye dump (gevr_eyedump.txt): the scope's view, and what went into its swapchain
    if (g_dumpMenuSwapchains) {
        char name[16];
        snprintf(name, sizeof(name), "scope%d.bmp", hand);
        vr_pc_write_tex_bmp(srcTex, name);
        snprintf(name, sizeof(name), "swS%d.bmp", hand);
        vr_pc_write_tex_bmp(g_scopeSwapchainImages[hand][imageIndex].image, name);
        LOGI("eye dump: scope %d from texture %u into swapchain image %u (index %u)", hand, (unsigned)srcTex,
             (unsigned)g_scopeSwapchainImages[hand][imageIndex].image, imageIndex);
    }
#endif

    XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_scopeSwapchain[hand], &releaseInfo);
}

// ============================================================================
// VIRTUAL SCREEN - world-locked quad layer (see vr_screen.h)
// ============================================================================
float VrScreenDistance = 2.5f;  // metres in front of the eyes when (re)centred
float VrScreenFov      = 60.0f; // degrees of horizontal view the screen spans at that distance
float VrScreenCurve    = 0.0f;  // 0 flat quad .. 1 a cylinder centred on the viewer (vr_screen_arc)
int   VrScreenPassthrough = 0;  // 1 = room passthrough feed behind the 2D screen, 0 = black void
float VrScreenHeight   = 0.0f;  // metres above (+) or below eye level when (re)centred

/* Meta's passthrough layer (XR_FB_passthrough), live. vr_mr_backend asks this,
 * never vr_passthrough_supported: that asks vr_mr_backend back, and the two
 * called each other until the stack ran out on every runtime without Meta's
 * layer (report ce009aee: the Frame APK on a Quest 3S; SteamVR on PC). */
extern "C" int vr_fb_passthrough_live(void) {
    return g_passthroughSupported && g_passthroughLayer != XR_NULL_HANDLE ? 1 : 0;
}

extern "C" int vr_passthrough_supported(void) {
    if (vr_fb_passthrough_live()) return 1;
    return vr_mr_backend() == GEVR_MR_BACKEND_ALPHA_BLEND ? 1 : 0;
}

static XrSwapchain g_screenSwapchain = XR_NULL_HANDLE;
#ifdef GEVR_XR_ES
static std::vector<XrSwapchainImageOpenGLESKHR> g_screenImages;
#else
static std::vector<XrSwapchainImageOpenGLKHR> g_screenImages;
#endif
static uint32_t g_screenW = 0, g_screenH = 0;          // the picture on the screen
static uint32_t g_screenCapW = 0, g_screenCapH = 0;    // the swapchain's images (PC VR: room for any picture)
static bool     g_screenPending = false;
static bool     g_screenPlaced  = false;
static std::vector<XrTime> g_screenRecenterTimes;
// the play space's moves under a house scan (gevr_house.h gevrHousePlaySpaceMoved), applied
// from their changeTime like the screen's: poses located before it are in the old space
// One recenter changes LOCAL and LOCAL_FLOOR together and the runtime says so twice, once for
// each (owner 2026-12-07: a recenter threw every window, door and guard off the room). The
// play space's own event moves the house; LOCAL's only when no LOCAL_FLOOR event came for
// the same change (its height is the head's, not the floor's: dropped).
struct HousePlayMove { XrTime time; XrPosef pose; bool valid; bool other; };
static std::vector<HousePlayMove> g_housePlayMoves;
static XrTime g_housePlayMovedAt = 0;   // the last change the play space's own event moved the house for
// Placed from a head below the floor (vr_screen_recenter stopped waiting): placed
// again once the head reads up (vr_begin_frame_and_update_poses)
static bool g_screenProvisional;
static XrPosef  g_screenPose    = { {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f} };
static float    g_screenYaw     = 0.0f;   // radians; the quad's +Z (its face) points back along it
// Cleared while the game draws true stereo into the eye buffers (bondview2.c
// gevrStereoFrame): the screen must not hang in front of the stereo view.
static bool     g_screenVisible = true;
static bool g_screenOverlay = false;
static void vr_screen_destroy_swapchain(void)
{
    if (g_screenSwapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_screenSwapchain);
        g_screenSwapchain = XR_NULL_HANDLE;
    }
    g_screenImages.clear();
    g_screenW = g_screenH = 0;
    g_screenCapW = g_screenCapH = 0;
    g_screenPending = false;
    g_screenPlaced = false;
}

/*
 * The screen's swapchain. On the Quest it is the picture's size, made again
 * when that changes (the launcher's 1780x960, the game's 1920x1440). On PC VR
 * it is made once, 1920x1080, and each picture is stretched over all of it:
 * the layer shows the whole image at the picture's own shape, so the stretch
 * cancels out. Under SteamVR a quad 1440 rows tall lost its top fifth (the
 * game's file select at 1920x1440, the launcher in a 2560x1440 image; the
 * launcher at 1780x960 was whole), so the image stays 1080 rows. SteamVR showed the game's
 * file select cut off at the top, and a scope lens with the weapon wheel's
 * picture, after the swapchain was destroyed and made again at the game's size
 * (user, 2026-11-09; Virtual Desktop's runtime was fine). The picture in a
 * corner of the image instead (a sub-rectangle) came out cut in half and
 * upside down under SteamVR: its sub-rectangles are not read as other
 * runtimes read them, so the screen uses none.
 */
static bool vr_screen_ensure_swapchain(uint32_t w, uint32_t h)
{
    if (g_screenSwapchain != XR_NULL_HANDLE && g_screenW == w && g_screenH == h) {
        return true;
    }
#ifdef GEVR_XR_PC
    const bool fixedScreen = true;
#else
    // the Steam Frame (Android on SteamVR): SteamVR's quads, as on PC
    const bool fixedScreen = gActiveRuntime == XrRuntimeType::SteamVR;
#endif
    if (fixedScreen && g_screenSwapchain != XR_NULL_HANDLE) {
        g_screenW = w;
        g_screenH = h;
        LOGI("screen: picture %ux%u in the %ux%u swapchain", w, h, g_screenCapW, g_screenCapH);
        return true;
    }
    const uint32_t capW = fixedScreen ? 1920u : w, capH = fixedScreen ? 1080u : h;
    if (g_screenSwapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_screenSwapchain);
        g_screenSwapchain = XR_NULL_HANDLE;
        g_screenImages.clear();
    }
    if (g_vrState.session == XR_NULL_HANDLE) {
        return false;
    }

    XrSwapchainCreateInfo info = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags  = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    info.format      = vr_pick_swapchain_format();
    info.sampleCount = 1;
    info.width       = capW;
    info.height      = capH;
    info.faceCount   = 1;
    info.arraySize   = 1;
    info.mipCount    = 1;
    if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &g_screenSwapchain))) {
        LOGE("screen: xrCreateSwapchain %ux%u failed", capW, capH);
        g_screenSwapchain = XR_NULL_HANDLE;
        return false;
    }

    uint32_t n = 0;
    xrEnumerateSwapchainImages(g_screenSwapchain, 0, &n, nullptr);
#ifdef GEVR_XR_ES
    g_screenImages.resize(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
#else
    g_screenImages.resize(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR});
#endif
    xrEnumerateSwapchainImages(g_screenSwapchain, n, &n,
                               reinterpret_cast<XrSwapchainImageBaseHeader*>(g_screenImages.data()));
    g_screenW = w;
    g_screenH = h;
    g_screenCapW = capW;
    g_screenCapH = capH;
    LOGI("screen: swapchain %ux%u (picture %ux%u), images %u%s%u%s%u", capW, capH, w, h,
         n > 0 ? (unsigned)g_screenImages[0].image : 0u, n > 1 ? " " : "", n > 1 ? (unsigned)g_screenImages[1].image : 0u,
         n > 2 ? " " : "", n > 2 ? (unsigned)g_screenImages[2].image : 0u);
    return true;
}

// Hang the screen VrScreenDistance metres ahead of the head, at eye height,
// level, facing the viewer. Play space, so it stays put while the head moves.
extern "C" void vr_screen_recenter(void)
{
    const XrPosef& l = g_frameViews[0].pose;
    const XrPosef& r = g_frameViews[1].pose;
    const XrQuaternionf& q = l.orientation;

    // On a floor-based space the eyes are not at the floor: SteamVR's first
    // frames gave the head there (valid flags and all), and the launcher came
    // up at the player's feet until a recenter (log: placed at y -0.07).
    // The first placement waits for a real head, at most three seconds; one
    // made without it is placed again when the head is up. Through Virtual
    // Desktop, started with the headset on the desk, SteamVR gave the head
    // 1.3 m below the floor for good (log: placed at y -1.11), and the user
    // saw the screen upside down until a recenter (2026-11-10).
    {
        static int waited;
        const bool floorSpace = gPlaySpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT
                             || gPlaySpaceType == XR_REFERENCE_SPACE_TYPE_STAGE;
        const bool low = floorSpace && (l.position.y + r.position.y) * 0.5f < 0.3f;
        if (low && waited < 270) {
            if (waited++ == 0) LOGI("screen: the head reads at the floor; placing it once it is up");
            return;
        }
        g_screenProvisional = low;
    }

    // Where the head looks, flattened onto the floor plane.
    float fx = -2.0f * (q.x * q.z + q.w * q.y);
    float fz = -(1.0f - 2.0f * (q.x * q.x + q.y * q.y));
    float len = sqrtf(fx * fx + fz * fz);
    if (len < 0.05f) {
        fx = 0.0f; fz = -1.0f; len = 1.0f;
    }
    fx /= len;
    fz /= len;

    g_screenPose.position.x = (l.position.x + r.position.x) * 0.5f + fx * VrScreenDistance;
    g_screenPose.position.y = (l.position.y + r.position.y) * 0.5f + VrScreenHeight;
    g_screenPose.position.z = (l.position.z + r.position.z) * 0.5f + fz * VrScreenDistance;

    // A quad shows its +Z face, so turn its -Z axis along the view direction.
    const float yaw = vr_atan2f(-fx, -fz);
    g_screenYaw = yaw;
    g_screenPose.orientation = { 0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f) };
    g_screenPlaced = true;
    // the head's up in the play space: (0 1 0) upright, y below 0 upside down
    const float upx = 2.0f * (q.x * q.y - q.w * q.z);
    const float upy = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
    const float upz = 2.0f * (q.y * q.z + q.w * q.x);
    LOGI("screen: placed at (%.2f, %.2f, %.2f), yaw %.0f deg; head at (%.2f, %.2f, %.2f), its up (%.2f %.2f %.2f), "
         "located %llu locates ago%s",
         g_screenPose.position.x, g_screenPose.position.y, g_screenPose.position.z,
         yaw * 180.0f / 3.14159265f, (l.position.x + r.position.x) * 0.5f, (l.position.y + r.position.y) * 0.5f,
         (l.position.z + r.position.z) * 0.5f, upx, upy, upz,
         (unsigned long long)(g_viewsLocates - g_viewsLocatedAt),
         g_screenProvisional ? "; again once the head is up" : "");
}

// The screen's physical width in metres (flat: the chord; curved: the same
// angle as an arc), from the distance and the degrees of view it spans.
static float vr_screen_width(void)
{
    const float fov = VrScreenFov < VR_SCREEN_FOV_FLAT_MAX ? VrScreenFov : VR_SCREEN_FOV_FLAT_MAX;
    return 2.0f * VrScreenDistance * tanf(fov * 0.5f * 3.14159265f / 180.0f);
}

// The launcher's sidebar (vr_screen_set_width_scale): the quad shown and pointed
// at is this much wider than the settings say, around the same centre. The
// grab keeps working in the settings' own width.
static float g_screenWidthScale = 1.0f;
static float vr_screen_shown_width(void) { return vr_screen_width() * g_screenWidthScale; }
static float vr_screen_shown_angle(void) { return VrScreenFov * g_screenWidthScale * 3.14159265f / 180.0f; }

// The curved screen (VrScreenCurve): a cylinder of radius distance / curve, its axis
// that far back from the screen's centre toward the viewer (behind them when the curve
// is under 1), its arc as wide as the screen's angle of view from the viewer. At 1 the
// viewer is on the axis and the arc is the angle itself (the cylinder this always was).
static float vr_screen_curve_amount(void)
{
    if (!g_cylinderSupported) return 0.0f;
    return VrScreenCurve < 0.0f ? 0.0f : VrScreenCurve > 1.0f ? 1.0f : VrScreenCurve;
}
static bool vr_screen_curved(void) { return vr_screen_curve_amount() >= 0.02f; }
static void vr_screen_arc(float* radius, float* angle)
{
    const float d = VrScreenDistance;
    const float r = d / vr_screen_curve_amount();
    const float half = 0.5f * vr_screen_shown_angle();            // from the viewer
    // the arc's half angle phi whose edge the viewer sees at `half`: the edge
    // (r sin phi, r cos phi) about the axis, the viewer r - d in front of it
    float lo = 0.0f, hi = 3.14159265f;
    for (int i = 0; i < 40; i++) {
        const float phi = 0.5f * (lo + hi);
        if (atan2f(r * sinf(phi), r * cosf(phi) - (r - d)) < half) lo = phi; else hi = phi;
    }
    *radius = r;
    *angle = lo + hi;   // twice the half angle
}
extern "C" void vr_screen_set_width_scale(float scale)
{
    g_screenWidthScale = scale < 1.0f ? 1.0f : scale > 2.0f ? 2.0f : scale;
}

static void vr_screen_head(float out[3])
{
    const XrPosef& l = g_frameViews[0].pose;
    const XrPosef& r = g_frameViews[1].pose;
    out[0] = (l.position.x + r.position.x) * 0.5f;
    out[1] = (l.position.y + r.position.y) * 0.5f;
    out[2] = (l.position.z + r.position.z) * 0.5f;
}

/*
 * The watch (#385): the screen it opens on is world-locked where it was last
 * placed (the level start, a cutscene, a recenter), so a player who has turned
 * round in the room since found the watch beside or behind them. Opening it
 * places the screen in front of the head once, then it stays put (a screen
 * that follows the head is nauseating, user 2026-10-04). A screen already
 * within maxDeg of where the head looks, at about the usual distance and
 * height, is left where it is, so the watch does not jump for nothing.
 */
static void vr_screen_face_head(void);
extern "C" void vr_screen_recenter_unless_in_view(float maxDeg)
{
    if (!g_screenPlaced || g_screenProvisional) {
        vr_screen_recenter();
        return;
    }
    const XrQuaternionf& q = g_frameViews[0].pose.orientation;
    float fx = -2.0f * (q.x * q.z + q.w * q.y);
    float fz = -(1.0f - 2.0f * (q.x * q.x + q.y * q.y));
    float flen = sqrtf(fx * fx + fz * fz);
    float h[3];
    vr_screen_head(h);
    const float dx = g_screenPose.position.x - h[0];
    const float dy = g_screenPose.position.y - h[1];
    const float dz = g_screenPose.position.z - h[2];
    const float dlen = sqrtf(dx * dx + dz * dz);
    bool keep = flen >= 0.05f && dlen >= 0.5f * VrScreenDistance && dlen <= 2.0f * VrScreenDistance
             && fabsf(dy - VrScreenHeight) <= 0.4f;
    float deg = 180.0f;
    if (keep) {
        float c = (fx * dx + fz * dz) / (flen * dlen);
        if (c > 1.0f) c = 1.0f;
        if (c < -1.0f) c = -1.0f;
        deg = (float)(acos((double)c) * (180.0 / 3.14159265358979));
        keep = deg <= maxDeg;
    }
    LOGI("screen: watch opens, screen %.0f deg off the view, %.2f m away -> %s",
         deg, dlen, keep ? "left there" : "placed in front");
    if (!keep) vr_screen_recenter();
    else vr_screen_face_head();   // a step aside since: still square to the eye
}

// Face the screen back at the head from where it is now (level: yaw only).
static void vr_screen_face_head(void)
{
    float h[3];
    vr_screen_head(h);
    const float dx = g_screenPose.position.x - h[0];
    const float dz = g_screenPose.position.z - h[2];
    if (dx * dx + dz * dz < 0.01f) return;
    g_screenYaw = vr_atan2f(-dx, -dz);
    g_screenPose.orientation = { 0.0f, sinf(g_screenYaw * 0.5f), 0.0f, cosf(g_screenYaw * 0.5f) };
}

/*
 * Screen controls while the virtual screen is up (port/src/input.c): hold both
 * grips and the screen is in your hands - it follows the midpoint of the two
 * controllers (amplified, so a small move carries it across the room) and
 * turns to keep facing you, at the same physical size; the right stick then
 * moves it nearer/farther along your line of sight and makes it
 * bigger/smaller. On release the new distance, size and height are kept for
 * the next recentre (goldeneye-vr.ini).
 */
extern "C" int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]); // vr_input.cpp
static bool g_screenGrabRebase = false;   // a stick resize moved it: grab on from there

extern "C" void vr_screen_grab(int active)
{
    static bool grabbing = false;
    static float mid0[3], pos0[3];
    float a[3], b[3], q[4];

    if (!g_screenPlaced || !active || !gevrVrGripPosePlay(0, a, q) || !gevrVrGripPosePlay(1, b, q)) {
        if (grabbing) {
            float h[3];
            vr_screen_head(h);
            VrScreenHeight = g_screenPose.position.y - h[1];
            if (VrScreenHeight < -VR_SCREEN_HEIGHT_MAX) VrScreenHeight = -VR_SCREEN_HEIGHT_MAX;
            if (VrScreenHeight > VR_SCREEN_HEIGHT_MAX) VrScreenHeight = VR_SCREEN_HEIGHT_MAX;
        }
        grabbing = false;
        return;
    }
    const float mid[3] = { (a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f, (a[2] + b[2]) * 0.5f };
    if (!grabbing || g_screenGrabRebase) {
        grabbing = true;
        g_screenGrabRebase = false;
        for (int k = 0; k < 3; k++) mid0[k] = mid[k];
        pos0[0] = g_screenPose.position.x;
        pos0[1] = g_screenPose.position.y;
        pos0[2] = g_screenPose.position.z;
        return;
    }

    const float gain = 3.0f;
    const float width = vr_screen_width();
    float p[3] = { pos0[0] + (mid[0] - mid0[0]) * gain,
                   pos0[1] + (mid[1] - mid0[1]) * gain,
                   pos0[2] + (mid[2] - mid0[2]) * gain };
    float h[3];
    vr_screen_head(h);
    float d[3] = { p[0] - h[0], p[1] - h[1], p[2] - h[2] };
    float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dist < 0.01f) return;
    float clamped = dist;
    if (clamped < VR_SCREEN_DISTANCE_MIN) clamped = VR_SCREEN_DISTANCE_MIN;
    if (clamped > VR_SCREEN_DISTANCE_MAX) clamped = VR_SCREEN_DISTANCE_MAX;
    for (int k = 0; k < 3; k++) p[k] = h[k] + d[k] * (clamped / dist);

    g_screenPose.position = { p[0], p[1], p[2] };
    // same physical width at the new distance
    VrScreenDistance = clamped;
    VrScreenFov = 2.0f * atanf(width / (2.0f * clamped)) * 180.0f / 3.14159265f;
    if (VrScreenFov < VR_SCREEN_FOV_MIN) VrScreenFov = VR_SCREEN_FOV_MIN;
    if (VrScreenFov > VR_SCREEN_FOV_MAX) VrScreenFov = VR_SCREEN_FOV_MAX;
    vr_screen_face_head();
}

// The right stick while grabbing: a new distance and size. The screen stays in
// the direction it is in (not snapped back in front of the head).
extern "C" void vr_screen_resize(float dist, float fov)
{
    if (!g_screenPlaced) {
        VrScreenDistance = dist;
        VrScreenFov = fov;
        return;
    }
    float h[3];
    vr_screen_head(h);
    float d[3] = { g_screenPose.position.x - h[0], g_screenPose.position.y - h[1], g_screenPose.position.z - h[2] };
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 0.01f) {
        VrScreenDistance = dist;
        VrScreenFov = fov;
        vr_screen_recenter();
        return;
    }
    g_screenPose.position = { h[0] + d[0] * dist / len, h[1] + d[1] * dist / len, h[2] + d[2] * dist / len };
    VrScreenDistance = dist;
    VrScreenFov = fov;
    vr_screen_face_head();
    g_screenGrabRebase = true;
}

/*
 * Laser pointer: where a controller points on the virtual screen, as 0..1
 * across (u, left to right) and down (v, top to bottom), or false when it
 * points past it or the screen is not up. The pointing direction is the gun's
 * barrel (the grip's -Y, bondview2.c gevrGripAxes). Flat screens take a
 * ray-plane hit, curved ones a ray-cylinder hit from inside. `o` is the
 * controller position (play space).
 */
// PORT probe: why the last hit test failed (logged by vr_pointer_update).
static int g_ptrMissReason[2];      // 0 hit, 1 no pose/screen, 2 no intersection, 3 behind, 4 u, 5 v
static float g_ptrRawU[2], g_ptrRawV[2];

static bool vr_screen_hit(int hand, float *u, float *v, float o[3])
{
    float q[4];
    g_ptrMissReason[hand] = 1;
    if (!g_screenPlaced || !g_screenVisible || g_screenW == 0 || !gevrVrGripPosePlay(hand, o, q)) {
        return false;
    }
    const float qx = q[0], qy = q[1], qz = q[2], qw = q[3];
    const float dir[3] = { -2.0f * (qx * qy - qw * qz),
                           -(1.0f - 2.0f * (qx * qx + qz * qz)),
                           -2.0f * (qy * qz + qw * qx) };
    const float cy = cosf(g_screenYaw), sy = sinf(g_screenYaw);
    const float aspect = (float)g_screenW / (float)g_screenH;

    if (vr_screen_curved()) {
        float arcR, arcAngle;
        vr_screen_arc(&arcR, &arcAngle);
        // cylinder centre: back from the screen centre toward the viewer
        const float c[3] = { g_screenPose.position.x + sy * arcR,
                             g_screenPose.position.y,
                             g_screenPose.position.z + cy * arcR };
        // into the cylinder's frame (rotate by -yaw about Y)
        const float rx = o[0] - c[0], ry = o[1] - c[1], rz = o[2] - c[2];
        const float lo[3] = { cy * rx - sy * rz, ry, sy * rx + cy * rz };
        const float ld[3] = { cy * dir[0] - sy * dir[2], dir[1], sy * dir[0] + cy * dir[2] };
        const float r = arcR;
        const float A = ld[0] * ld[0] + ld[2] * ld[2];
        const float B = 2.0f * (lo[0] * ld[0] + lo[2] * ld[2]);
        const float C = lo[0] * lo[0] + lo[2] * lo[2] - r * r;
        const float disc = B * B - 4.0f * A * C;
        if (A < 1e-6f || disc < 0.0f) { g_ptrMissReason[hand] = 2; return false; }
        const float t = (-B + sqrtf(disc)) / (2.0f * A);
        if (t <= 0.0f) { g_ptrMissReason[hand] = 3; return false; }
        const float hx = lo[0] + ld[0] * t, hy = lo[1] + ld[1] * t, hz = lo[2] + ld[2] * t;
        const float angle = arcAngle;
        const float height = r * angle / aspect;
        *u = 0.5f + vr_atan2f(hx, -hz) / angle;
        *v = 0.5f - hy / height;
    } else {
        const float n[3] = { sy, 0.0f, cy };           // the face's normal (quad +Z)
        const float denom = dir[0] * n[0] + dir[1] * n[1] + dir[2] * n[2];
        if (denom > -1e-4f) { g_ptrMissReason[hand] = 2; return false; }  // pointing away from its face
        const float pp[3] = { g_screenPose.position.x - o[0], g_screenPose.position.y - o[1], g_screenPose.position.z - o[2] };
        const float t = (pp[0] * n[0] + pp[1] * n[1] + pp[2] * n[2]) / denom;
        if (t <= 0.0f) { g_ptrMissReason[hand] = 3; return false; }
        const float hx = o[0] + dir[0] * t - g_screenPose.position.x;
        const float hy = o[1] + dir[1] * t - g_screenPose.position.y;
        const float hz = o[2] + dir[2] * t - g_screenPose.position.z;
        const float width = vr_screen_shown_width();
        const float lx = hx * cy - hz * sy;             // along the quad's +X
        *u = 0.5f + lx / width;
        *v = 0.5f - hy / (width / aspect);
    }
    g_ptrRawU[hand] = *u;
    g_ptrRawV[hand] = *v;
    if (*u < 0.0f || *u > 1.0f) { g_ptrMissReason[hand] = 4; return false; }
    if (*v < 0.0f || *v > 1.0f) { g_ptrMissReason[hand] = 5; return false; }
    g_ptrMissReason[hand] = 0;
    return true;
}

// A point on the screen's surface (play space) from its u, v.
static void vr_screen_uv_to_world(float u, float v, float out[3])
{
    const float cy = cosf(g_screenYaw), sy = sinf(g_screenYaw);
    const float aspect = (float)g_screenW / (float)g_screenH;
    float lx, ly, lz;           // in the screen's own frame, origin at its centre point's axis
    float bx, by, bz;           // origin of that frame
    if (vr_screen_curved()) {
        float r, angle;
        vr_screen_arc(&r, &angle);
        const float th = (u - 0.5f) * angle;
        lx = r * sinf(th);
        ly = (0.5f - v) * r * angle / aspect;
        lz = -r * cosf(th);
        bx = g_screenPose.position.x + sy * r;
        by = g_screenPose.position.y;
        bz = g_screenPose.position.z + cy * r;
    } else {
        const float width = vr_screen_shown_width();
        lx = (u - 0.5f) * width;
        ly = (0.5f - v) * width / aspect;
        lz = 0.0f;
        bx = g_screenPose.position.x;
        by = g_screenPose.position.y;
        bz = g_screenPose.position.z;
    }
    // rotate by yaw about Y
    out[0] = bx + cy * lx + sy * lz;
    out[1] = by + ly;
    out[2] = bz - sy * lx + cy * lz;
}

/*
 * The pointer, worked out once per XR frame (vr_begin_frame_and_update_poses)
 * for both hands. The spot is smoothed with a speed-dependent weight, like
 * the system pointer: heavy when the hand is nearly still (hand tremor and
 * tracking noise at a few metres were visible as jitter), none when it moves
 * fast. The active hand changes only when a button is pressed on the other
 * controller, as on Quest's own UI: switching on motion let an idle hand
 * whose ray happened to land on the screen steal the pointer (on a curved
 * screen, which wraps round, the dot kept vanishing from the middle and left).
 */
extern "C" void gevrMenuActivity(void);   // front.c: the attract timeout starts again
struct VrPointerHand {
    bool hit;
    float u, v;                 // smoothed spot
    float o[3], h[3];           // controller and smoothed spot, play space
    float lastU, lastV;         // for "moved"
    bool moved;
};
static VrPointerHand g_ptr[2];
static int g_ptrActive = 1;
// The beam shows only while something reads the pointer (the launcher and
// the front end's folders call gevrVrScreenPointer every frame): not over
// cutscenes, briefings or the watch.
static unsigned g_ptrFrame, g_ptrWantedFrame;

static void vr_pointer_update(void)
{
    g_ptrFrame++;
    for (int hand = 0; hand < 2; hand++) {
        VrPointerHand &p = g_ptr[hand];
        float u, v, o[3];
        const bool hit = vr_screen_hit(hand, &u, &v, o);
        if (hit) {
            if (!p.hit) {
                p.u = u;
                p.v = v;
            } else {
                const float d = fabsf(u - p.u) + fabsf(v - p.v);
                float a = 0.22f + d * 45.0f;
                if (a > 1.0f) a = 1.0f;
                p.u += (u - p.u) * a;
                p.v += (v - p.v) * a;
            }
            p.o[0] = o[0]; p.o[1] = o[1]; p.o[2] = o[2];
            vr_screen_uv_to_world(p.u, p.v, p.h);
        }
        p.moved = hit && (!p.hit || fabsf(p.u - p.lastU) + fabsf(p.v - p.lastV) > 0.004f);
        if (p.moved) {
            p.lastU = p.u;
            p.lastV = p.v;
        }
        p.hit = hit;
    }
    // The pointing hand's laser moved over the screen (smoothed, and past a
    // resting controller's jitter): the file select's attract timeout starts
    // again (front.c gevrMenuActivity), as for a press.
    if (g_ptr[g_ptrActive].moved) gevrMenuActivity();
    // any button on the other controller makes it the pointer
    {
        const int other = g_ptrActive ^ 1;
        // (not "menu": it is always the left controller's, vr_input.cpp)
        static const char *const buttons[] = { "trigger", "grip", "a", "b", "x", "y", "thumbstick_click" };
        for (const char *b : buttons) {
            if (get_button_state(other, b)) {
                g_ptrActive = other;
                break;
            }
        }
    }
}

/*
 * The pointer for the front end's cursor (front.c) and the launcher: 0 = no
 * controller points at the screen, 1 = one does, 2 = and it moved since the
 * last call.
 */
extern "C" int gevrVrScreenPointer(float *u, float *v)
{
    static float lastU = -1.0f, lastV = -1.0f;
    g_ptrWantedFrame = g_ptrFrame;
    const VrPointerHand &p = g_ptr[g_ptrActive];
    if (!p.hit) {
        lastU = lastV = -1.0f;
        return 0;
    }
    *u = p.u;
    *v = p.v;
    if (fabsf(p.u - lastU) + fabsf(p.v - lastV) > 0.004f) {
        lastU = p.u;
        lastV = p.v;
        return 2;
    }
    return 1;
}

/*
 * The game's folders draw their own cursor, the crosshair, where the laser
 * points (front.c): there the laser has no spot to cover it (user, 2026-11-10:
 * the spot is for the launcher and the in-game panel). Called each frame the
 * folders read the pointer.
 */
static unsigned g_ptrOwnCursorFrame;
static bool g_ptrOwnCursorSeen;
extern "C" void gevrVrScreenPointerOwnCursor(void)
{
    g_ptrOwnCursorFrame = g_ptrFrame;
    g_ptrOwnCursorSeen = true;
}
static bool vr_pointer_own_cursor(void)
{
    return g_ptrOwnCursorSeen && g_ptrFrame - g_ptrOwnCursorFrame < 20;
}

/*
 * The beam and its spot, drawn into the eye buffers while the virtual screen
 * is up (the projection layer is then composited over the screen, with a
 * transparent clear - see the layer order in vr_end_frame): a thin white
 * ray from the controller that fades in, and a soft dot on the screen, as
 * Quest's own panels show. Premultiplied alpha, no depth.
 */
static GLuint s_ptrProg, s_ptrVao, s_ptrVbo;
static GLint s_ptrVp0Loc = -1, s_ptrVp1Loc = -1;
static void QuatToMat4(const XrQuaternionf& q, float* m);          // below
static void Mat4Mul(const float* a, const float* b, float* out);
static void InvertRigidMat4(const float* m, float* out);
static void ProjectionFromFov(const XrFovf& fov, float nearZ, float farZ, float* m);

// PORT probe: a file named gevr_ptrgrid in the app's files directory draws
// dots where the pointer model puts the screen's corners, edge midpoints and
// centre, to check it against the compositor's (curved) screen.
static bool vr_pointer_grid_probe(void)
{
    static unsigned n;
    static bool on;
    if ((n++ % 72) == 0) {
        FILE *f = gevrControlOpen("/sdcard/Android/data/com.gevr.port/files/gevr_ptrgrid", "r");
        on = f != nullptr;
        if (f) fclose(f);
    }
    return on;
}

static bool vr_screen_over_stereo(void);   // below: the pause panel over the stereo game

// The beam (or the grid probe) is to be drawn this frame
static bool vr_pointer_wanted(void)
{
    const bool grid = g_screenVisible && g_screenW != 0 && vr_pointer_grid_probe();
    const bool wanted = g_ptrFrame - g_ptrWantedFrame < 20;
    return g_screenVisible && ((g_ptr[g_ptrActive].hit && wanted) || grid);
}

/*
 * SteamVR draws quad layers over every projection layer, whatever the order
 * (gevrVrQuadsOverScene), so a beam in the eye buffers is lost behind the
 * screen. There the beam is a quad of its own, last in the list
 * (vr_beam_quad), and the eye buffers keep only the spot.
 */
static bool g_beamQuadFailed;
static bool vr_beam_as_quad(void)
{
    return gActiveRuntime == XrRuntimeType::SteamVR && !g_beamQuadFailed && g_screenVisible && g_screenPlaced &&
           g_ptr[g_ptrActive].hit && g_ptrFrame - g_ptrWantedFrame < 20;
}

/*
 * The beam and its spot, into the bound multiview target, from these views.
 * declare: the target is the eye buffers, whose submitted views become these.
 */
static bool vr_dot_quad_failed(void);   // below: SteamVR's spot is a quad too, unless it could not be

static void vr_pointer_paint(const std::array<XrView, 2> &views, bool declare)
{
    const VrPointerHand &p0 = g_ptr[g_ptrActive];
    const bool grid = g_screenVisible && g_screenW != 0 && vr_pointer_grid_probe();
    const bool wanted = g_ptrFrame - g_ptrWantedFrame < 20;
    if (!vr_pointer_wanted()) {
        return;
    }
    VrPointerHand p = p0;
    if (!p.hit || !wanted) {
        // grid only: a zero-length beam at the centre
        vr_screen_uv_to_world(0.5f, 0.5f, p.h);
        p.o[0] = p.h[0]; p.o[1] = p.h[1] + 0.001f; p.o[2] = p.h[2];
    }

    // Save the GL state first: the one-time setup below binds its own vertex
    // array and buffer. (Unbinding the buffer there, before saving, left
    // GL_ARRAY_BUFFER at 0 for fast3d, whose next shader switch then pointed
    // its attributes at address 0 - the driver crashed copying from it.)
    GLint prevProg = 0, prevVao = 0, prevBuf = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);

    if (s_ptrProg == 0) {
        const char *vs =
            "#version 300 es\n"
            "#extension GL_OVR_multiview2 : require\n"
            "layout(num_views = 2) in;\n"
            "uniform mat4 uVP0;\n"
            "uniform mat4 uVP1;\n"
            "layout(location = 0) in vec3 aPos;\n"
            "layout(location = 1) in vec4 aShape;\n"   // x across, y along, z kind (0 beam, 1 dot), w alpha
            "out vec4 vShape;\n"
            "void main() { vShape = aShape; gl_Position = ((gl_ViewID_OVR == 0u) ? uVP0 : uVP1) * vec4(aPos, 1.0); }\n";
        const char *fs =
            "#version 300 es\n"
            "precision mediump float;\n"
            "in vec4 vShape;\n"
            "out vec4 outColor;\n"
            "void main() {\n"
            "    float a;\n"
            "    if (vShape.z < 0.5) {\n"
            "        float c = 1.0 - abs(vShape.x * 2.0 - 1.0);\n"
            "        a = vShape.w * c * c * smoothstep(0.0, 0.35, vShape.y);\n"
            "    } else {\n"
            "        float r = length(vShape.xy * 2.0 - 1.0);\n"
            "        a = vShape.w * (1.0 - smoothstep(0.55, 1.0, r));\n"
            "    }\n"
            "    outColor = vec4(vec3(a), a);\n"
            "}\n";
        GLuint v = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(v, 1, &vs, nullptr);
        glCompileShader(v);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(f, 1, &fs, nullptr);
        glCompileShader(f);
        s_ptrProg = glCreateProgram();
        glAttachShader(s_ptrProg, v);
        glAttachShader(s_ptrProg, f);
        glLinkProgram(s_ptrProg);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok = 0;
        glGetProgramiv(s_ptrProg, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512] = {0};
            glGetProgramInfoLog(s_ptrProg, sizeof(log) - 1, nullptr, log);
            LOGE("pointer: program failed: %s", log);
            glDeleteProgram(s_ptrProg);
            s_ptrProg = 0xffffffffu;
            return;
        }
        s_ptrVp0Loc = glGetUniformLocation(s_ptrProg, "uVP0");
        s_ptrVp1Loc = glGetUniformLocation(s_ptrProg, "uVP1");
        glGenVertexArrays(1, &s_ptrVao);
        glGenBuffers(1, &s_ptrVbo);
        glBindVertexArray(s_ptrVao);
        glBindBuffer(GL_ARRAY_BUFFER, s_ptrVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void *)(3 * sizeof(float)));
        glBindVertexArray((GLuint)prevVao);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    }
    if (s_ptrProg == 0xffffffffu) {
        return;
    }

    // The eye buffers now hold something pose-dependent: declare the views it
    // was drawn with, so that XR frames which reuse this image (72 Hz display,
    // 60 Hz game) are reprojected from the right pose instead of letting the
    // beam and spot swim off the screen as the head turns.
    if (declare) {
        g_renderedViews = views;
        g_haveRenderedViews = true;
    }

    // eye view-projections, play space
    float vp[32];
    for (int eye = 0; eye < 2; eye++) {
        float pose[16], view[16], proj[16];
        QuatToMat4(views[eye].pose.orientation, pose);
        pose[12] = views[eye].pose.position.x;
        pose[13] = views[eye].pose.position.y;
        pose[14] = views[eye].pose.position.z;
        InvertRigidMat4(pose, view);
        ProjectionFromFov(views[eye].fov, 0.05f, 100.0f, proj);
        Mat4Mul(proj, view, vp + eye * 16);
    }

    float head[3];
    vr_screen_head(head);
    const float *o = p.o, *h = p.h;
    float d[3] = { h[0] - o[0], h[1] - o[1], h[2] - o[2] };
    // across the beam, facing the head
    float m[3] = { (o[0] + h[0]) * 0.5f - head[0], (o[1] + h[1]) * 0.5f - head[1], (o[2] + h[2]) * 0.5f - head[2] };
    float s[3] = { d[1] * m[2] - d[2] * m[1], d[2] * m[0] - d[0] * m[2], d[0] * m[1] - d[1] * m[0] };
    float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl < 1e-6f) return;
    const float bw = 0.0035f;           // half width, metres
    for (int k = 0; k < 3; k++) s[k] *= bw / sl;

    // the dot: a square facing the head, sized to a constant angle
    float e[3] = { h[0] - head[0], h[1] - head[1], h[2] - head[2] };
    const float dist = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    if (dist < 0.05f) return;
    float ax[3] = { -e[2], 0.0f, e[0] };                    // horizontal, across the view
    float al = sqrtf(ax[0] * ax[0] + ax[2] * ax[2]);
    if (al < 1e-6f) { ax[0] = 1.0f; ax[2] = 0.0f; al = 1.0f; }
    const float rad = dist * 0.009f;
    for (int k = 0; k < 3; k++) ax[k] *= rad / al;
    float ay[3] = { e[1] * ax[2] - e[2] * ax[1], e[2] * ax[0] - e[0] * ax[2], e[0] * ax[1] - e[1] * ax[0] };
    float yl = sqrtf(ay[0] * ay[0] + ay[1] * ay[1] + ay[2] * ay[2]);
    for (int k = 0; k < 3; k++) ay[k] *= rad / (yl > 1e-6f ? yl : 1.0f);
    // pull the dot a touch toward the viewer so it sits on the surface, not in it
    float hn[3] = { h[0] - e[0] / dist * 0.01f, h[1] - e[1] / dist * 0.01f, h[2] - e[2] / dist * 0.01f };

    const float beamA = 0.55f, dotA = 0.95f;
    const float verts[12][7] = {
        // beam strip (two triangles)
        { o[0] - s[0], o[1] - s[1], o[2] - s[2], 0.0f, 0.0f, 0.0f, beamA },
        { o[0] + s[0], o[1] + s[1], o[2] + s[2], 1.0f, 0.0f, 0.0f, beamA },
        { h[0] + s[0], h[1] + s[1], h[2] + s[2], 1.0f, 1.0f, 0.0f, beamA },
        { o[0] - s[0], o[1] - s[1], o[2] - s[2], 0.0f, 0.0f, 0.0f, beamA },
        { h[0] + s[0], h[1] + s[1], h[2] + s[2], 1.0f, 1.0f, 0.0f, beamA },
        { h[0] - s[0], h[1] - s[1], h[2] - s[2], 0.0f, 1.0f, 0.0f, beamA },
        // dot
        { hn[0] - ax[0] - ay[0], hn[1] - ax[1] - ay[1], hn[2] - ax[2] - ay[2], 0.0f, 0.0f, 1.0f, dotA },
        { hn[0] + ax[0] - ay[0], hn[1] + ax[1] - ay[1], hn[2] + ax[2] - ay[2], 1.0f, 0.0f, 1.0f, dotA },
        { hn[0] + ax[0] + ay[0], hn[1] + ax[1] + ay[1], hn[2] + ax[2] + ay[2], 1.0f, 1.0f, 1.0f, dotA },
        { hn[0] - ax[0] - ay[0], hn[1] - ax[1] - ay[1], hn[2] - ax[2] - ay[2], 0.0f, 0.0f, 1.0f, dotA },
        { hn[0] + ax[0] + ay[0], hn[1] + ax[1] + ay[1], hn[2] + ax[2] + ay[2], 1.0f, 1.0f, 1.0f, dotA },
        { hn[0] - ax[0] + ay[0], hn[1] - ax[1] + ay[1], hn[2] - ax[2] + ay[2], 0.0f, 1.0f, 1.0f, dotA },
    };

    const GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST),
                    cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLint srcRGB, dstRGB, srcA, dstA;
    glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(s_ptrProg);
    glUniformMatrix4fv(s_ptrVp0Loc, 1, GL_FALSE, vp);
    glUniformMatrix4fv(s_ptrVp1Loc, 1, GL_FALSE, vp + 16);
    glBindVertexArray(s_ptrVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_ptrVbo);
    if (p0.hit && wanted) {
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
        const bool spot = !vr_pointer_own_cursor();   // not over the folders' crosshair
        if (vr_beam_as_quad()) {
            if (spot && vr_dot_quad_failed())
                glDrawArrays(GL_TRIANGLES, 6, 6);   // the spot only: the beam is a quad layer
        } else {
            glDrawArrays(GL_TRIANGLES, 0, spot ? 12 : 6);
        }
    }

    if (grid) {
        static const float gu[5] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
        static const float gv[3] = { 0.0f, 0.5f, 1.0f };
        for (int a = 0; a < 5; a++) {
            for (int b = 0; b < 3; b++) {
                float g[3];
                vr_screen_uv_to_world(gu[a], gv[b], g);
                float gverts[6][7];
                const float r2 = rad * 1.6f;
                const float cx[4][2] = { {-1, -1}, {1, -1}, {1, 1}, {-1, 1} };
                const int idx[6] = { 0, 1, 2, 0, 2, 3 };
                for (int k = 0; k < 6; k++) {
                    const float sx = cx[idx[k]][0], sy2 = cx[idx[k]][1];
                    for (int c = 0; c < 3; c++) {
                        gverts[k][c] = g[c] + (ax[c] * sx + ay[c] * sy2) * (r2 / rad);
                    }
                    gverts[k][3] = sx * 0.5f + 0.5f;
                    gverts[k][4] = sy2 * 0.5f + 0.5f;
                    gverts[k][5] = 1.0f;
                    gverts[k][6] = 1.0f;
                }
                glBufferData(GL_ARRAY_BUFFER, sizeof(gverts), gverts, GL_STREAM_DRAW);
                glDrawArrays(GL_TRIANGLES, 0, 6);
            }
        }
    }

    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    glUseProgram((GLuint)prevProg);
    glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
    if (!blend) glDisable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (cull) glEnable(GL_CULL_FACE);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

// The pointer into the eye buffers (the launcher, the 2D screens). Not over
// the stereo game: there the laser has a layer of its own (vr_pointer_layer_render).
extern "C" void vr_pointer_draw(void)
{
    if (!vr_screen_over_stereo()) {
        vr_pointer_paint(g_frameViews, true);
    }
}

/*
 * The pause panel over the stereo game. The launcher's laser is drawn into
 * eye buffers that hold nothing else, submitted over its screen. Here the eye
 * buffers hold the game, under the panel, so the laser gets eye buffers of
 * its own over the panel, drawn on every XR frame from that frame's views.
 * (Cutting the game's eye buffers open over the panel instead left the hole
 * drawn for one pose and the game under it for another, and the eye layer's
 * premultiplied colour still lit the hole: the panel looked washed out and
 * cut off as the head turned. User, 2026-10-07.)
 * Half the eye size: it holds only the beam and its spot.
 */
static XrSwapchain g_ptrLayerSwapchain = XR_NULL_HANDLE;
#ifdef GEVR_XR_ES
static std::vector<XrSwapchainImageOpenGLESKHR> g_ptrLayerImages;
#else
static std::vector<XrSwapchainImageOpenGLKHR> g_ptrLayerImages;
#endif
static GLuint g_ptrLayerFbo;
static int32_t g_ptrLayerW, g_ptrLayerH;
static bool g_ptrLayerFailed;

static bool vr_pointer_layer_render(const std::array<XrView, 2> &views)
{
    if (!vr_pointer_wanted()) {
        return false;
    }
    if (g_ptrLayerSwapchain == XR_NULL_HANDLE) {
        if (g_ptrLayerFailed || !glFramebufferTextureMultiviewOVR) {
            return false;
        }
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        info.usageFlags  = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        info.format      = vr_pick_swapchain_format();
        info.sampleCount = 1;
        info.width       = (uint32_t)(g_internalRenderWidth / 2);
        info.height      = (uint32_t)(g_internalRenderHeight / 2);
        info.faceCount   = 1;
        info.arraySize   = 2;
        info.mipCount    = 1;
        if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &g_ptrLayerSwapchain))) {
            LOGE("pointer layer: xrCreateSwapchain %u x %u failed", info.width, info.height);
            g_ptrLayerSwapchain = XR_NULL_HANDLE;
            g_ptrLayerFailed = true;
            return false;
        }
        if (!vr_load_swapchain_images(g_ptrLayerSwapchain, g_ptrLayerImages)) {
            LOGE("pointer layer: no swapchain images");
            xrDestroySwapchain(g_ptrLayerSwapchain);
            g_ptrLayerSwapchain = XR_NULL_HANDLE;
            g_ptrLayerFailed = true;
            return false;
        }
        g_ptrLayerW = (int32_t)info.width;
        g_ptrLayerH = (int32_t)info.height;
        LOGI("pointer layer: %d x %d", g_ptrLayerW, g_ptrLayerH);
    }

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquireInfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(g_ptrLayerSwapchain, &acquireInfo, &index))) {
        return false;
    }
    XrSwapchainImageWaitInfo waitInfo{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_ptrLayerSwapchain, &waitInfo);

    GLint prevDraw = 0, prevRead = 0, vp[4];
    GLfloat clearCol[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearCol);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

    if (!g_ptrLayerFbo) {
        glGenFramebuffers(1, &g_ptrLayerFbo);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_ptrLayerFbo);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, g_ptrLayerImages[index].image, 0, 0, 2);
    glViewport(0, 0, g_ptrLayerW, g_ptrLayerH);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    vr_pointer_paint(views, false);

    glClearColor(clearCol[0], clearCol[1], clearCol[2], clearCol[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);

    XrSwapchainImageReleaseInfo releaseInfo{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_ptrLayerSwapchain, &releaseInfo);
    return true;
}

static void vr_pointer_layer_destroy(void)
{
    if (g_ptrLayerSwapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_ptrLayerSwapchain);
        g_ptrLayerSwapchain = XR_NULL_HANDLE;
    }
    g_ptrLayerImages.clear();
    if (g_ptrLayerFbo) {
        glDeleteFramebuffers(1, &g_ptrLayerFbo);
        g_ptrLayerFbo = 0;
    }
    g_ptrLayerFailed = false;
}

/*
 * SteamVR's beam and spot (vr_beam_as_quad): quads of their own, last in the
 * list, with the eye-buffer beam's and spot's pictures. A picture is fixed, so
 * each swapchain image is filled once. GL images run bottom-up: row 0 is the
 * quad's -Y end (the beam's controller end).
 */
struct VrFixedImage {
    const char *name;
    int w, h;
    void (*fill)(uint8_t *px, int w, int h, bool srgb);   // premultiplied RGBA, bottom row first
    XrSwapchain swapchain;
#ifdef GEVR_XR_ES
    std::vector<XrSwapchainImageOpenGLESKHR> images;
#else
    std::vector<XrSwapchainImageOpenGLKHR> images;
#endif
    std::vector<bool> filled;
    int64_t format;
    bool failed;
};

// an sRGB image holds the colour encoded, the alpha as is
static uint8_t vr_fixed_rgb(float a, bool srgb)
{
    const float c = srgb ? (a <= 0.0031308f ? a * 12.92f : 1.055f * powf(a, 1.0f / 2.4f) - 0.055f) : a;
    return (uint8_t)(c * 255.0f + 0.5f);
}

// the beam: white, fading in from the controller, soft at the sides
static void vr_beam_fill(uint8_t *px, int w, int h, bool srgb)
{
    for (int r = 0; r < h; r++) {
        const float v = (r + 0.5f) / h;
        const float t = v < 0.35f ? v / 0.35f : 1.0f;
        const float fade = t * t * (3.0f - 2.0f * t);   // smoothstep(0, 0.35, v)
        for (int col = 0; col < w; col++) {
            const float across = 1.0f - fabsf((col + 0.5f) / w * 2.0f - 1.0f);
            const float a = 0.55f * across * across * fade;
            uint8_t *p = px + ((size_t)r * w + col) * 4;
            p[0] = p[1] = p[2] = vr_fixed_rgb(a, srgb);
            p[3] = (uint8_t)(a * 255.0f + 0.5f);
        }
    }
}

// the spot: the eye-buffer spot's soft disc (vr_pointer_paint's shader)
static void vr_dot_fill(uint8_t *px, int w, int h, bool srgb)
{
    for (int r = 0; r < h; r++) {
        for (int col = 0; col < w; col++) {
            const float x = (col + 0.5f) / w * 2.0f - 1.0f, y = (r + 0.5f) / h * 2.0f - 1.0f;
            const float d = sqrtf(x * x + y * y);
            const float t = d <= 0.55f ? 0.0f : d >= 1.0f ? 1.0f : (d - 0.55f) / 0.45f;
            const float a = 0.95f * (1.0f - t * t * (3.0f - 2.0f * t));   // 1 - smoothstep(0.55, 1, d)
            uint8_t *p = px + ((size_t)r * w + col) * 4;
            p[0] = p[1] = p[2] = vr_fixed_rgb(a, srgb);
            p[3] = (uint8_t)(a * 255.0f + 0.5f);
        }
    }
}

static VrFixedImage g_beamImage = { "beam quad", 16, 128, vr_beam_fill };
static VrFixedImage g_dotImage = { "spot quad", 32, 32, vr_dot_fill };
static bool vr_dot_quad_failed(void) { return g_dotImage.failed; }

// The image ready for this frame: made the first time, filled once per swapchain image.
static bool vr_fixed_image_ready(VrFixedImage &f)
{
    if (f.failed) {
        return false;
    }
    if (f.swapchain == XR_NULL_HANDLE) {
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        info.usageFlags  = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT |
                           XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        info.format      = f.format = vr_pick_swapchain_format(true);
        info.sampleCount = 1;
        info.width       = (uint32_t)f.w;
        info.height      = (uint32_t)f.h;
        info.faceCount   = 1;
        info.arraySize   = 1;
        info.mipCount    = 1;
        if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &f.swapchain)) ||
            !vr_load_swapchain_images(f.swapchain, f.images)) {
            LOGE("%s: no swapchain; drawn in the eye buffers instead", f.name);
            if (f.swapchain != XR_NULL_HANDLE) xrDestroySwapchain(f.swapchain);
            f.swapchain = XR_NULL_HANDLE;
            f.failed = true;
            return false;
        }
        f.filled.assign(f.images.size(), false);
        LOGI("%s: %d x %d, format 0x%llx", f.name, f.w, f.h, (unsigned long long)f.format);
    }
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquireInfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(f.swapchain, &acquireInfo, &index))) {
        return false;
    }
    XrSwapchainImageWaitInfo waitInfo{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(f.swapchain, &waitInfo);
    if (index < f.filled.size() && !f.filled[index]) {
        std::vector<uint8_t> px((size_t)f.w * f.h * 4);
        f.fill(px.data(), f.w, f.h, f.format == (int64_t)GL_SRGB8_ALPHA8);
        GLint prevTex = 0, prevAlign = 4;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
        GLint prevUnpackBuf = 0;
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &prevUnpackBuf);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, f.images[index].image);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.w, f.h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)prevUnpackBuf);
        f.filled[index] = true;
    }
    XrSwapchainImageReleaseInfo releaseInfo{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(f.swapchain, &releaseInfo);
    return true;
}

static void vr_fixed_image_destroy(VrFixedImage &f)
{
    if (f.swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(f.swapchain);
        f.swapchain = XR_NULL_HANDLE;
    }
    f.images.clear();
    f.filled.clear();
    f.failed = false;
}

static XrQuaternionf vr_quat_from_basis(const float x[3], const float y[3], const float z[3]);   // below

// The beam: a narrow quad from the controller to the spot, turned about the beam to face the head
static bool vr_beam_quad(XrCompositionLayerQuad *q)
{
    if (!vr_beam_as_quad()) {
        return false;
    }

    // where: the eye-buffer beam's line (vr_pointer_paint), from the same smoothed spot
    const VrPointerHand &p = g_ptr[g_ptrActive];
    float head[3];
    vr_screen_head(head);
    const float d[3] = { p.h[0] - p.o[0], p.h[1] - p.o[1], p.h[2] - p.o[2] };
    const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len < 0.01f) {
        return false;
    }
    const float y[3] = { d[0] / len, d[1] / len, d[2] / len };
    const float c[3] = { (p.o[0] + p.h[0]) * 0.5f, (p.o[1] + p.h[1]) * 0.5f, (p.o[2] + p.h[2]) * 0.5f };
    // toward the head, square to the beam
    float z[3] = { head[0] - c[0], head[1] - c[1], head[2] - c[2] };
    const float along = z[0] * y[0] + z[1] * y[1] + z[2] * y[2];
    for (int k = 0; k < 3; k++) z[k] -= along * y[k];
    const float zl = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (zl < 1e-4f) {
        return false;   // looking straight down the beam: it is a point
    }
    for (int k = 0; k < 3; k++) z[k] /= zl;
    const float x[3] = { y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0] };
    // the rotation whose columns are x, y, z, as a quaternion
    const float m00 = x[0], m11 = y[1], m22 = z[2];
    XrQuaternionf o;
    const float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        const float s = sqrtf(tr + 1.0f) * 2.0f;
        o = { (y[2] - z[1]) / s, (z[0] - x[2]) / s, (x[1] - y[0]) / s, 0.25f * s };
    } else if (m00 > m11 && m00 > m22) {
        const float s = sqrtf(1.0f + m00 - m11 - m22) * 2.0f;
        o = { 0.25f * s, (y[0] + x[1]) / s, (z[0] + x[2]) / s, (y[2] - z[1]) / s };
    } else if (m11 > m22) {
        const float s = sqrtf(1.0f + m11 - m00 - m22) * 2.0f;
        o = { (y[0] + x[1]) / s, 0.25f * s, (z[1] + y[2]) / s, (z[0] - x[2]) / s };
    } else {
        const float s = sqrtf(1.0f + m22 - m00 - m11) * 2.0f;
        o = { (z[0] + x[2]) / s, (z[1] + y[2]) / s, 0.25f * s, (x[1] - y[0]) / s };
    }

    if (!vr_fixed_image_ready(g_beamImage)) {
        if (g_beamImage.failed) g_beamQuadFailed = true;   // the beam goes back into the eye buffers
        return false;
    }

    *q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q->space = g_vrState.playSpace;
    q->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q->subImage.swapchain = g_beamImage.swapchain;
    q->subImage.imageArrayIndex = 0;
    q->subImage.imageRect.offset = {0, 0};
    q->subImage.imageRect.extent = {g_beamImage.w, g_beamImage.h};
    q->pose.orientation = o;
    q->pose.position = { c[0], c[1], c[2] };
    q->size = { 0.007f, len };   // the eye-buffer beam's width
    return true;
}

/*
 * The spot, over the screen too (user, 2026-11-10: in the eye buffers it was
 * behind the screen, as the beam had been): the eye-buffer spot's place and
 * size (vr_pointer_paint), a square facing the head, upright.
 */
static bool vr_dot_quad(XrCompositionLayerQuad *q)
{
    if (!vr_beam_as_quad() || vr_pointer_own_cursor()) {
        return false;
    }
    const VrPointerHand &p = g_ptr[g_ptrActive];
    float head[3];
    vr_screen_head(head);
    const float e[3] = { p.h[0] - head[0], p.h[1] - head[1], p.h[2] - head[2] };
    const float dist = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    if (dist < 0.05f) {
        return false;
    }
    const float z[3] = { -e[0] / dist, -e[1] / dist, -e[2] / dist };   // toward the head
    float y[3] = { -z[1] * z[0], 1.0f - z[1] * z[1], -z[1] * z[2] };    // the world's up, square to z
    const float yl = sqrtf(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    if (yl < 1e-4f) {
        return false;   // straight up or down at it
    }
    for (int k = 0; k < 3; k++) y[k] /= yl;
    const float x[3] = { y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0] };
    if (!vr_fixed_image_ready(g_dotImage)) {
        return false;
    }
    const float rad = dist * 0.009f;
    *q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q->space = g_vrState.playSpace;
    q->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q->subImage.swapchain = g_dotImage.swapchain;
    q->subImage.imageArrayIndex = 0;
    q->subImage.imageRect.offset = {0, 0};
    q->subImage.imageRect.extent = {g_dotImage.w, g_dotImage.h};
    q->pose.orientation = vr_quat_from_basis(x, y, z);
    // a touch toward the viewer, as the eye-buffer spot
    q->pose.position = { p.h[0] + z[0] * 0.01f, p.h[1] + z[1] * 0.01f, p.h[2] + z[2] * 0.01f };
    q->size = { rad * 2.0f, rad * 2.0f };
    return true;
}

static void vr_beam_quad_destroy(void)
{
    vr_fixed_image_destroy(g_beamImage);
    vr_fixed_image_destroy(g_dotImage);
    g_beamQuadFailed = false;
}

static bool vr_screen_present_common(unsigned int srcTex, bool is2d, int w, int h);

#ifdef GEVR_XR_PC
/*
 * The desktop mirror (gfx_opengl.cpp gfx_opengl_mirror_to_desktop) showed the
 * eye images only, and behind the screen they are black: the launcher, the
 * folders, cutscenes and the pause panel never reached it (user, 2026-11-10).
 * The screen's picture is copied here as it goes to the headset, and the mirror
 * shows it while the screen is up.
 */
extern "C" bool gfx_sdl_is_mirror_enabled();
static GLuint g_mirrorScreenTex;
static int g_mirrorScreenW, g_mirrorScreenH;
static void vr_mirror_screen_copy(GLuint src, bool is2d, int w, int h)
{
    if (!gfx_sdl_is_mirror_enabled()) {
        return;
    }
    GLint prevTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    if (!g_mirrorScreenTex || g_mirrorScreenW != w || g_mirrorScreenH != h) {
        if (!g_mirrorScreenTex) glGenTextures(1, &g_mirrorScreenTex);
        glBindTexture(GL_TEXTURE_2D, g_mirrorScreenTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
        g_mirrorScreenW = w;
        g_mirrorScreenH = h;
    }
    static GLuint srcFbo = 0, dstFbo = 0;
    if (!srcFbo) glGenFramebuffers(1, &srcFbo);
    if (!dstFbo) glGenFramebuffers(1, &dstFbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    if (is2d) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, src, 0);
    } else {
        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, src, 0, 0);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_mirrorScreenTex, 0);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glFlush();   // the mirror's context reads it
}

// The screen's picture while the screen is up (the launcher, the folders, cutscenes, the pause panel), else 0
extern "C" GLuint vr_mirror_screen_tex(int *w, int *h)
{
    if (!g_screenVisible || !g_mirrorScreenTex) {
        return 0;
    }
    *w = g_mirrorScreenW;
    *h = g_mirrorScreenH;
    return g_mirrorScreenTex;
}
#endif

// Copy layer 0 of the finished frame into the screen swapchain; the layer is
// added to this frame's submission.
extern "C" bool vr_screen_present(unsigned int srcArrayTex, int w, int h)
{
    return vr_screen_present_common(srcArrayTex, false, w, h);
}

// The same from a plain 2D texture (the in-VR launcher, vr_menus.cpp).
extern "C" bool vr_screen_present_tex2d(unsigned int srcTex, int w, int h)
{
    return vr_screen_present_common(srcTex, true, w, h);
}

static bool vr_screen_present_common(unsigned int srcArrayTex, bool is2d, int w, int h)
{
    if (!g_frameStarted || srcArrayTex == 0 || w <= 0 || h <= 0) {
        return false;
    }
    if (!vr_screen_ensure_swapchain((uint32_t)w, (uint32_t)h)) {
        return false;
    }
    if (!g_screenPlaced) {
        vr_screen_recenter();
    }

    uint32_t idx = 0;
    XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(g_screenSwapchain, &acquireInfo, &idx))) {
        return false;
    }
    XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_screenSwapchain, &waitInfo);

    static GLuint srcFbo = 0, dstFbo = 0;
    if (!srcFbo) glGenFramebuffers(1, &srcFbo);
    if (!dstFbo) glGenFramebuffers(1, &dstFbo);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    if (is2d) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, (GLuint)srcArrayTex, 0);
    } else {
        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, (GLuint)srcArrayTex, 0, 0);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_screenImages[idx].image, 0);
    glDisable(GL_SCISSOR_TEST);
    if ((uint32_t)w == g_screenCapW && (uint32_t)h == g_screenCapH) {
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    } else {
        // PC VR: over the whole image (vr_screen_ensure_swapchain)
        glBlitFramebuffer(0, 0, w, h, 0, 0, (GLint)g_screenCapW, (GLint)g_screenCapH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    glEnable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_screenSwapchain, &releaseInfo);
    g_screenPending = true;
#ifdef GEVR_XR_PC
    vr_mirror_screen_copy((GLuint)srcArrayTex, is2d, w, h);
#endif
    return true;
}

// ============================================================================
// GOLDENEYE STEREO GAMEPLAY - what the game-side camera reads
// ============================================================================
// Perfect Dark's game code reads these globals directly (bondwalk.c
// vr_player_rot, pdmain.c VrApplySettingsOnStart). GoldenEye's game files are
// C and cannot see the C++ globals, so they come through here.

extern "C" void vr_screen_set_visible(int visible) { g_screenVisible = visible != 0; }
extern "C" void vr_screen_set_overlay(int overlay) { g_screenOverlay = overlay != 0; }
extern "C" int gevrVrGripPose(int hand, float pos[3], float quat[4]); // vr_input.cpp
extern "C" bool gfx_vr_menu_R_bbox(float out[4]);                     // gfx_opengl.cpp
extern "C" bool gfx_vr_menu_R_bbox_side(int side, float out[4]);      // gfx_opengl.cpp

// The game sampled the head for this frame's camera (bondview2.c gevrStereoFrame).
extern "C" void gevrVrSnapshotControllers(const XrPosef *head, int focused);   // vr_input.cpp
extern "C" void gevrVrSteadyControllers(XrTime time, int focused);

extern "C" void gevrVrSnapshotCameraPose(void)
{
    g_cameraViews = g_frameViews;
    g_haveCameraViews = true;
    XrPosef head;
    head.orientation = g_frameViews[0].pose.orientation;
    head.position = { (g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x) * 0.5f,
                      (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f,
                      (g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z) * 0.5f };
    const float hp[3] = { head.position.x, head.position.y, head.position.z };
    const float hq[4] = { head.orientation.x, head.orientation.y, head.orientation.z, head.orientation.w };
    vr_mr_set_camera_head_pose(hp, hq);
    gevrVrSnapshotControllers(&head, g_sessionFocused ? 1 : 0);
}

// A play-space direction (a controller's velocity) in the game frame's camera
// space: turned by the head the camera was taken from, as gevrPlayPoseToView
// turns a pose (vr_input.cpp). The motion throw (bondview2.c, #384) used to go
// through the controller's own turn (view = R_ctrl_cam R_ctrl_play^T v), which
// mixed a steadied, game-frame turn with the raw newest one; during a flick the
// wrist turns hundreds of degrees a second, and the difference turned the throw.
extern "C" int gevrVrPlayDirToCamera(const float in[3], float out[3])
{
    if (!g_haveCameraViews) return 0;
    const XrQuaternionf& h = g_cameraViews[0].pose.orientation;
    if (h.x == 0.0f && h.y == 0.0f && h.z == 0.0f && h.w == 0.0f) return 0;
    const float qx = -h.x, qy = -h.y, qz = -h.z, qw = h.w;
    const float tx = 2.0f * (qy * in[2] - qz * in[1]);
    const float ty = 2.0f * (qz * in[0] - qx * in[2]);
    const float tz = 2.0f * (qx * in[1] - qy * in[0]);
    out[0] = in[0] + qw * tx + (qy * tz - qz * ty);
    out[1] = in[1] + qw * ty + (qz * tx - qx * tz);
    out[2] = in[2] + qw * tz + (qx * ty - qy * tx);
    return 1;
}

extern "C" int gevrVrFrameHeadPose(XrPosef *out)
{
    const XrQuaternionf& q = g_frameViews[0].pose.orientation;
    if (!(g_frameStarted || g_posesEarly) || (q.x == 0.0f && q.y == 0.0f && q.z == 0.0f && q.w == 0.0f)) return 0;
    out->orientation = q;
    out->position = { (g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x) * 0.5f,
                      (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f,
                      (g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z) * 0.5f };
    return 1;
}

// gfx_run finished drawing a frame into the eye buffers: stereo (the camera
// views above) or not (the screen pass; the eyes hold nothing pose-dependent).
/*
 * GoldenEye: troubleshooting stats (launcher "Show stats", goldeneye-vr.ini
 * ShowStats), drawn by the game (bondview2.c gevrDrawStats). Once a second:
 * game frames and the slowest gap between two, XR frames and the display's
 * refresh rate, the eye (and screen) render size, the build.
 */
extern const char gevrBuildId[];              // generated, port/cmake/buildid.cmake
static uint32_t s_statXr, s_statGame, s_statSim, s_statRedraw, s_statClamps;
static double s_statWorstMs, s_statWorstXrMs;
static std::chrono::steady_clock::time_point s_statT0, s_statLastGame, s_statLastXr;
static bool s_statInit, s_statHaveGame;
static char s_statText[896] = "";
static GevrLocomotionHistory s_locomotion;
static GevrLocomotionStats s_locomotionStats;
static GevrPresentationCamera s_sourceCamera, s_recordedCamera, s_presentedCamera, s_recordedPresentation;
static GevrLocomotionPose s_recordedLocomotion;
static float s_sourceCeilingDrop, s_recordedCeilingDrop;
static bool s_haveSourceCamera, s_haveRecordedCamera;
static XrTime s_lastPresentationTime;
static GevrLocomotionPose s_evaluatedLocomotion;
static bool s_collisionContact;
static float s_collisionNormal[3], s_collisionHead[3];

extern "C" void gevrVrStatsSimulation(unsigned ticks) { s_statSim += ticks; }
extern "C" void gevrVrLocomotionReset(void)
{
    gevrVrLocomotionResetReason(GEVR_LOCO_RESET_OTHER);
}

extern "C" void gevrVrLocomotionResetReason(GevrLocomotionResetReason reason)
{
    /* Count effective history resets, not repeated calls while on a screen. */
    if (s_locomotion.count && reason > GEVR_LOCO_RESET_NONE && reason < GEVR_LOCO_RESET_COUNT)
        s_locomotionStats.resets[reason]++;
    gevrFrameTimingResetMotion((unsigned)reason, reason != GEVR_LOCO_RESET_PHYSICAL);
    gevrLocomotionReset(&s_locomotion);
    s_haveSourceCamera = s_haveRecordedCamera = false;
    s_lastPresentationTime = 0;
    s_collisionContact = false;
}

extern "C" void gevrVrLocomotionCollision(const float step[3], const float requested[3], const float actual[3])
{
    if (!(g_frameStarted || g_posesEarly) || !g_frameState.shouldRender || !positionValid || !orientationValid) {
        s_collisionContact = false;
        return;
    }
    float correction[3];
    s_collisionContact = gevrLocomotionCollision(step, requested, actual, correction, s_collisionNormal) != 0;
    if (!s_collisionContact) return;
    gevrLocomotionRebase(&s_locomotion, correction);
    s_lastPresentationTime = 0;
    s_collisionHead[0] = (g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x) * 0.5f;
    s_collisionHead[1] = (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f;
    s_collisionHead[2] = (g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z) * 0.5f;
}

extern "C" void gevrVrLocomotionSnapshot(const float position[3], const float tracking[3],
                                        float yaw, uint64_t sequence)
{
    if (!(g_frameStarted || g_posesEarly) || !g_frameState.shouldRender || !positionValid || !orientationValid) {
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TRACKING);
        return;
    }
    const bool hadHistory = s_locomotion.count != 0;
    const int result = gevrLocomotionSnapshot(&s_locomotion, position, tracking, yaw, sequence,
        g_frameState.predictedDisplayTime, g_frameState.predictedDisplayPeriod);
    if (hadHistory && s_locomotion.resetReason != GEVR_LOCO_RESET_NONE)
        s_locomotionStats.resets[s_locomotion.resetReason]++;
    if (result == 2) gevrFrameTimingResetMotion((unsigned)s_locomotion.resetReason, 1);
    if (result && s_locomotion.count) {
        gevrFrameTimingSnapshot(position, s_locomotion.poses[s_locomotion.count - 1].position);
        if (!hadHistory || result == 2) s_locomotionStats.seeds++;
        s_locomotionStats.lastPhase = g_frameState.predictedDisplayTime - s_locomotion.poses[s_locomotion.count - 1].time;
        s_locomotionStats.maxPhase = std::max(s_locomotionStats.maxPhase, s_locomotionStats.lastPhase);
    }
    if (result == 2) s_haveRecordedCamera = false;
    if (result) s_lastPresentationTime = 0;
    s_haveSourceCamera = false; // supplied only by the local head's world-camera pass
}

extern "C" void gevrVrCameraWorld(const float position[3], const float look[3], const float up[3])
{
    if (!s_locomotion.count) return;
    float back[3], right[3], correctedUp[3];
    float len = std::sqrt(look[0]*look[0] + look[1]*look[1] + look[2]*look[2]);
    if (!std::isfinite(len) || len < 1e-6f) return;
    for (int i = 0; i < 3; i++) back[i] = -look[i] / len;
    right[0] = up[1]*back[2] - up[2]*back[1];
    right[1] = up[2]*back[0] - up[0]*back[2];
    right[2] = up[0]*back[1] - up[1]*back[0];
    len = std::sqrt(right[0]*right[0] + right[1]*right[1] + right[2]*right[2]);
    if (!std::isfinite(len) || len < 1e-6f) return;
    for (int i = 0; i < 3; i++) right[i] /= len;
    correctedUp[0] = back[1]*right[2] - back[2]*right[1];
    correctedUp[1] = back[2]*right[0] - back[0]*right[2];
    correctedUp[2] = back[0]*right[1] - back[1]*right[0];
    for (int i = 0; i < 3; i++) {
        s_sourceCamera.position[i] = position[i];
        s_sourceCamera.rotation[i*3] = right[i];
        s_sourceCamera.rotation[i*3+1] = correctedUp[i];
        s_sourceCamera.rotation[i*3+2] = back[i];
    }
    s_sourceCeilingDrop = gevrCameraCeilingDrop();
    s_haveSourceCamera = true;
}
extern "C" const char *gevrPerfText(void);   // gevr_engine_shim.c: CPU time per frame
extern "C" int VrShowStats;
extern "C" const char *gevrVrStatsText(void) { return s_statText; }

static void vr_stats_game_frame(void)
{
    const auto now = std::chrono::steady_clock::now();
    if (s_statHaveGame) {
        const double ms = std::chrono::duration<double, std::milli>(now - s_statLastGame).count();
        if (ms > s_statWorstMs) s_statWorstMs = ms;
    }
    s_statLastGame = now;
    s_statHaveGame = true;
    s_statGame++;
}

extern "C" void sysLogPrintf(int level, const char *fmt, ...);   // system.c: the game's log

extern "C" float g_gevrDisplayHz;   // vr_settings_defaults.c: for the debrief's stamp (gevr_speedrun.c)
extern "C" int g_gevrSpaceWarpOn;
static void vr_stats_xr_frame(void)
{
    const auto now = std::chrono::steady_clock::now();
    if (s_statInit) {
        const double ms = std::chrono::duration<double, std::milli>(now - s_statLastXr).count();
        s_statWorstXrMs = std::max(s_statWorstXrMs, ms);
    }
    s_statLastXr = now;
    if (!s_statInit) {
        s_statT0 = now;
        s_statInit = true;
    }
    s_statXr++;
    g_gevrSpaceWarpOn = vr_spacewarp_wanted() ? 1 : 0;
    const double el = std::chrono::duration<double, std::milli>(now - s_statT0).count();
    if (el < 1000.0) {
        return;
    }
    float hz = 0.0f;
    if (g_refreshRateSupported) {
        PFN_xrVoidFunction proc = nullptr;
        const XrResult lookup = xrGetInstanceProcAddr(g_vrState.instance, "xrGetDisplayRefreshRateFB", &proc);
        const auto get = reinterpret_cast<PFN_xrGetDisplayRefreshRateFB>(proc);
        float actual = 0.0f;
        if (XR_SUCCEEDED(lookup) && get && XR_SUCCEEDED(get(g_vrState.session, &actual)) &&
            std::isfinite(actual) && actual > 0.0f) {
            hz = actual;
            static float lastHz = 0.0f;
            if (hz != lastHz) LOGI("display: actual %.2f Hz", hz);
            g_gevrDisplayHz = hz;
            lastHz = hz;
        }
        vr_follow_refresh_rate();
    }
    char build[16];
    snprintf(build, sizeof(build), "%s", gevrBuildId);
    for (char *c = build; *c; c++) {
        if (*c == ' ') { *c = 0; break; }
    }
    char screen[40] = "";
    if (g_screenVisible && g_screenW) {
        snprintf(screen, sizeof(screen), "\nSCREEN %uX%u", (unsigned)g_screenW, (unsigned)g_screenH);
    }
    unsigned resets = 0;
    GevrLocomotionResetReason topReset = GEVR_LOCO_RESET_NONE;
    for (int i = 1; i < GEVR_LOCO_RESET_COUNT; i++) {
        resets += s_locomotionStats.resets[i];
        if (s_locomotionStats.resets[i] > s_locomotionStats.resets[topReset])
            topReset = (GevrLocomotionResetReason)i;
    }
    GevrFrameTimingWindow timing = {};
    gevrFrameTimingTake(&timing);
    char gpuFresh[20] = "N/A", gpuRedraw[20] = "N/A";
    if (timing.gpuCount[0]) snprintf(gpuFresh, sizeof(gpuFresh), "%.1f", timing.gpuPeak[0]);
    if (timing.gpuCount[1]) snprintf(gpuRedraw, sizeof(gpuRedraw), "%.1f", timing.gpuPeak[1]);
    char timingText[192];
    snprintf(timingText, sizeof(timingText), "XR CPU WORK MAX %.1f MS\nGPU EYE MAX F %s R %s MS\nMOVE CLIP %u STOP %u / %u",
        timing.workFrame.work / 1e6, gpuFresh, gpuRedraw, timing.clippedTicks, timing.stoppedTicks, timing.moveTicks);
    snprintf(s_statText, sizeof(s_statText),
             "BUILD %s\nSIM %.0f HZ  RENDER %.0f FPS\nWORST RENDER GAP %.1f MS\nDISPLAY %.0f HZ  XR %.0f FPS\nWORST XR GAP %.1f MS\nREDRAW %.0f/S  LOCO %.1f MS\nCLAMP %u E %u L %u S %u\nRESET %u %s %u\nAHEAD %.1f PHASE %.1f MS\nEYE %dX%d%s\n%s\n%s",
             build, s_statSim * 1000.0 / el, s_statGame * 1000.0 / el, s_statWorstMs,
             hz, s_statXr * 1000.0 / el, s_statWorstXrMs, s_statRedraw * 1000.0 / el,
             s_locomotion.delay / 1e6, s_statClamps,
             s_locomotionStats.clamps[GEVR_LOCO_CLAMP_EARLY], s_locomotionStats.clamps[GEVR_LOCO_CLAMP_LATE],
             s_locomotionStats.clamps[GEVR_LOCO_CLAMP_STALE], resets, gevrLocomotionResetName(topReset),
             s_locomotionStats.resets[topReset], s_locomotionStats.maxLead / 1e6, s_locomotionStats.maxPhase / 1e6,
             (int)g_internalRenderWidth, (int)g_internalRenderHeight, screen, timingText, gevrPerfText());
    if (VrShowStats) {
        LOGI("cadence: %s", s_statText);
        /* also in the game's log, which a player's report carries (its logcat
         * starts at the relaunch): why walking lost its smoothing */
        sysLogPrintf(0, "loco: clamps %u (early %u late %u stale %u), resets %u, most %s %u",
            s_statClamps, s_locomotionStats.clamps[GEVR_LOCO_CLAMP_EARLY],
            s_locomotionStats.clamps[GEVR_LOCO_CLAMP_LATE], s_locomotionStats.clamps[GEVR_LOCO_CLAMP_STALE],
            resets, gevrLocomotionResetName(topReset), s_locomotionStats.resets[topReset]);
        char sample[1024];
        gevrFrameTimingFormatSample(&timing.gapFrame, sample, sizeof(sample));
        LOGI("xr-gap: max_ms=%.3f %s", timing.worstGap / 1e6, sample);
        gevrFrameTimingFormatSample(&timing.gapPrevious, sample, sizeof(sample));
        LOGI("xr-gap-prev: %s", sample);
        gevrFrameTimingFormatSample(&timing.workFrame, sample, sizeof(sample));
        LOGI("xr-work: %s", sample);
        gevrFrameTimingFormatMotion(&timing.gapFrame, sample, sizeof(sample));
        LOGI("xr-gap-motion: %s", sample);
        gevrFrameTimingFormatMotion(&timing.gapPrevious, sample, sizeof(sample));
        LOGI("xr-gap-prev-motion: %s", sample);
        gevrFrameTimingFormatMotion(&timing.workFrame, sample, sizeof(sample));
        LOGI("xr-work-motion: %s", sample);
        gevrFrameTimingFormatMotion(&timing.motionFrame, sample, sizeof(sample));
        LOGI("xr-motion-max: kind=%s %s", timing.motionFrame.kind == 1 ? "fresh" : timing.motionFrame.kind == 2 ? "redraw" : "other", sample);
        LOGI("xr-collision-summary: ticks=%u moving=%u clipped=%u stop=%u overflow=%u; trace=[index dt_ms requested_x,z actual_x,z edge_x,z paths_tried/accepted calls/scoot] paths_hex=1:simple,2:fraction,4:edge,8:end,10:precision",
            timing.collisionCount, timing.moveTicks, timing.clippedTicks, timing.stoppedTicks, timing.collisionOverflow);
        for (unsigned i = 0; i < timing.collisionCount; i += 8) {
            gevrFrameTimingFormatCollision(&timing, i, sample, sizeof(sample));
            LOGI("xr-collision: %s", sample);
        }
        LOGI("xr-timing: frames=%u predicted_skips=%u GPU_eye_fresh_max_ms=%s n=%u GPU_eye_redraw_max_ms=%s n=%u disjoint=%u busy=%u",
            timing.frames, timing.predictedSkips, gpuFresh, timing.gpuCount[0],
            gpuRedraw, timing.gpuCount[1], timing.gpuDisjoint, timing.gpuBusy);
        LOGI("loco: samples=%u seeds=%u lead_last_ms=%.3f lead_max_ms=%.3f phase_last_ms=%.3f phase_max_ms=%.3f display=%lld newest=%lld delay_ms=%.3f period_ns=%lld history_period_ns=%lld anchor_time=%lld anchor_seq=%llu newest_seq=%llu",
            s_locomotion.count, s_locomotionStats.seeds, s_locomotionStats.lastLead / 1e6,
            s_locomotionStats.maxLead / 1e6, s_locomotionStats.lastPhase / 1e6, s_locomotionStats.maxPhase / 1e6,
            (long long)g_frameState.predictedDisplayTime,
            (long long)(s_locomotion.count ? s_locomotion.poses[s_locomotion.count - 1].time : 0), s_locomotion.delay / 1e6,
            (long long)g_frameState.predictedDisplayPeriod, (long long)s_locomotion.period,
            (long long)s_locomotion.anchorTime, (unsigned long long)s_locomotion.anchorSequence,
            (unsigned long long)(s_locomotion.count ? s_locomotion.poses[s_locomotion.count - 1].sequence : 0));
        for (int i = 1; i < GEVR_LOCO_RESET_COUNT; i++) {
            if (s_locomotionStats.resets[i]) LOGI("loco-reset: %s %u",
                gevrLocomotionResetName((GevrLocomotionResetReason)i), s_locomotionStats.resets[i]);
        }
    }
    s_statT0 = now;
    s_statXr = s_statGame = s_statSim = s_statRedraw = s_statClamps = 0;
    s_statWorstMs = s_statWorstXrMs = 0.0;
    s_locomotionStats = {};
}

// The views the last stereo game frame's camera was built from (issue #53).
static std::array<XrView, 2> g_recordedViews = { XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW} };
static bool g_haveRecordedViews = false;

static bool g_eyesHoldStereo = false;

extern "C" void gevrVrMarkEyesRendered(int stereo)
{
    vr_stats_game_frame();
    g_eyesHoldStereo = (stereo != 0);
    if (stereo && g_haveCameraViews) {
        g_renderedViews = g_cameraViews;
        g_haveRenderedViews = true;
        g_recordedViews = g_cameraViews;
        g_haveRecordedViews = true;
        s_haveRecordedCamera = s_haveSourceCamera && s_locomotion.count != 0;
        if (s_haveRecordedCamera) {
            s_recordedCamera = s_sourceCamera; // retained vertices stay in the simulation camera
            s_recordedCeilingDrop = s_sourceCeilingDrop;
            s_recordedPresentation = s_presentedCamera;
            s_recordedLocomotion = s_locomotion.poses[s_locomotion.count - 1];
        }
    } else {
        g_haveRenderedViews = false;
        g_haveRecordedViews = false;
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SCREEN);
    }
}

// A 2D virtual screen drawn over an empty void (launcher, menus, 2D play, 2D pause).
static inline bool vr_screen_on_void(void) {
    return g_screenVisible && (!g_screenOverlay || !g_eyesHoldStereo);
}

// The pause panel over the stereo game: over the eye buffers, with the
// laser's own layer over it (vr_pointer_layer_render).
static bool vr_screen_over_stereo(void) {
    return g_screenVisible && g_screenOverlay && g_eyesHoldStereo;
}

/*
 * Issue #53: an XR frame between game frames draws the last game frame again
 * from this frame's head pose (gfx_pc.cpp gfx_vr_redraw_frame). Its camera
 * space is the head's at the game frame (x right, y up, -z ahead; the body's
 * yaw and the recentre are the same for both and cancel), in view units
 * (vr_world_scale to the metre), so a point there moves to
 *   R_new^T R_old c + R_new^T (p_old - p_new) * scale
 * with each head at its eyes' midpoint. out: that, a GL matrix.
 */
static void vr_quat_to_mat3(const XrQuaternionf& q, float m[9])   // row-major
{
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    m[0] = 1.0f - 2.0f * (y * y + z * z); m[1] = 2.0f * (x * y - w * z);        m[2] = 2.0f * (x * z + w * y);
    m[3] = 2.0f * (x * y + w * z);        m[4] = 1.0f - 2.0f * (x * x + z * z); m[5] = 2.0f * (y * z - w * x);
    m[6] = 2.0f * (x * z - w * y);        m[7] = 2.0f * (y * z + w * x);        m[8] = 1.0f - 2.0f * (x * x + y * y);
}

/* Shared by fresh draws and redraws. Head tracking is evaluated now; only
 * confirmed locomotion uses the delayed timeline. The GL ring still contains
 * simulation-camera vertices, so the correction is absolute, never cumulative. */
static bool vr_locomotion_camera(const GevrPresentationCamera& source, float ceilingDrop,
                                const GevrLocomotionPose& confirmed,
                                const std::array<XrView, 2>& sourceViews)
{
    if (!s_locomotion.count || !(g_frameStarted || g_posesEarly) || !g_frameState.shouldRender || vr_world_scale <= 0) return false;
    if (s_lastPresentationTime != g_frameState.predictedDisplayTime) {
        const unsigned before = s_locomotion.clamps;
        if (!gevrLocomotionQuery(&s_locomotion, g_frameState.predictedDisplayTime, &s_evaluatedLocomotion)) return false;
        s_statClamps += s_locomotion.clamps - before;
        s_locomotionStats.clamps[s_locomotion.clampReason]++;
        s_locomotionStats.lastLead = s_locomotion.targetLead;
        s_locomotionStats.maxLead = std::max(s_locomotionStats.maxLead, s_locomotion.targetLead);
        s_lastPresentationTime = g_frameState.predictedDisplayTime;
    }
    float oldR[9], newR[9], headR[9], headT[3] = {0};
    vr_quat_to_mat3(sourceViews[0].pose.orientation, oldR);
    vr_quat_to_mat3(g_frameViews[0].pose.orientation, newR);
    const float d[3] = {
        (g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x - sourceViews[0].pose.position.x - sourceViews[1].pose.position.x) * 50.0f,
        (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y - sourceViews[0].pose.position.y - sourceViews[1].pose.position.y) * 50.0f,
        (g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z - sourceViews[0].pose.position.z - sourceViews[1].pose.position.z) * 50.0f
    };
    for (int y = 0; y < 3; y++) {
        for (int k = 0; k < 3; k++) headT[y] += oldR[k*3+y] * d[k];
        for (int x = 0; x < 3; x++) {
            headR[y*3+x] = 0;
            for (int k = 0; k < 3; k++) headR[y*3+x] += oldR[k*3+y] * newR[k*3+x];
        }
    }
    if (s_collisionContact) {
        const float contactD[3] = {
            ((g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x) * 0.5f - s_collisionHead[0]) * 100.0f,
            ((g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f - s_collisionHead[1]) * 100.0f,
            ((g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z) * 0.5f - s_collisionHead[2]) * 100.0f
        };
        float contactT[3] = {0};
        for (int y = 0; y < 3; y++) for (int k = 0; k < 3; k++) contactT[y] += oldR[k*3+y] * contactD[k];
        /* Clip only motion newer than the contact pose. Older raw head travel
         * must still cancel history rebases when evaluating cached geometry. */
        gevrLocomotionClipHead(source.rotation, contactT, s_collisionNormal, headT);
    }
    gevrLocomotionCamera(&source, &confirmed, &s_evaluatedLocomotion, headR, headT, &s_presentedCamera);
    /* Undo the source camera clamp before applying current tracking. Small
     * ducks must stay at the lintel until the raw eye clears it, and leaving
     * the doorway must restore the character's actual height. */
    s_presentedCamera.position[1] += ceilingDrop;
    /* Tracking newer than the simulation camera must respect the same
     * lintel clearance on fresh draws and retained-geometry redraws. */
    gevrClampCameraCeiling(s_presentedCamera.position);
    gevrFrameTimingCamera(s_presentedCamera.position);
    return true;
}

/* Frames between ticks (gevr_interp.h, docs/high-refresh.md): the XR frame's display
 * time and period, and when the walk's newest pose is shown (0: no walk history), so
 * what moves on its own is shown on the head's own delayed timeline. */
extern "C" int gevrVrInterpClock(int64_t* now, int64_t* period, int64_t* latestPose)
{
    *now = (int64_t)g_frameState.predictedDisplayTime;
    *period = (int64_t)g_frameState.predictedDisplayPeriod;
    *latestPose = s_locomotion.count ? s_locomotion.poses[s_locomotion.count - 1].time : 0;
    return *now > 0 && *period > 0;
}

extern "C" int gevrVrPresentationDelta(float out[16])
{
    if (!s_haveSourceCamera || !g_haveCameraViews || !s_locomotion.count) return 0;
    if (!vr_locomotion_camera(s_sourceCamera, s_sourceCeilingDrop, s_locomotion.poses[s_locomotion.count - 1], g_cameraViews)) return 0;
    gevrCameraDelta(&s_sourceCamera, &s_presentedCamera, vr_world_scale / 100.0f, out);
    return 1;
}

extern "C" int gevrVrRedrawDelta(float out[16])
{
    if (!g_haveRecordedViews || !g_frameStarted || !g_frameState.shouldRender || vr_world_scale <= 0.0f) {
        return 0;
    }
    if (s_haveRecordedCamera && vr_locomotion_camera(s_recordedCamera, s_recordedCeilingDrop, s_recordedLocomotion, g_recordedViews)) {
        float recorded[16], current[16];
        gevrCameraDelta(&s_recordedCamera, &s_recordedPresentation, vr_world_scale / 100.0f, recorded);
        gevrCameraDelta(&s_recordedPresentation, &s_presentedCamera, vr_world_scale / 100.0f, current);
        gevrMat4Multiply(current, recorded, out);
        return 1;
    }
    const XrView* o = g_recordedViews.data();
    const XrView* n = g_frameViews.data();
    float Ro[9], Rn[9];
    vr_quat_to_mat3(o[0].pose.orientation, Ro);
    vr_quat_to_mat3(n[0].pose.orientation, Rn);
    const float po[3] = { (o[0].pose.position.x + o[1].pose.position.x) * 0.5f,
                          (o[0].pose.position.y + o[1].pose.position.y) * 0.5f,
                          (o[0].pose.position.z + o[1].pose.position.z) * 0.5f };
    const float pn[3] = { (n[0].pose.position.x + n[1].pose.position.x) * 0.5f,
                          (n[0].pose.position.y + n[1].pose.position.y) * 0.5f,
                          (n[0].pose.position.z + n[1].pose.position.z) * 0.5f };
    const float d[3] = { po[0] - pn[0], po[1] - pn[1], po[2] - pn[2] };

    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            // (R_new^T R_old)[r][c] = sum_k Rn[k][r] Ro[k][c]
            out[c * 4 + r] = Rn[0 * 3 + r] * Ro[0 * 3 + c] + Rn[1 * 3 + r] * Ro[1 * 3 + c] + Rn[2 * 3 + r] * Ro[2 * 3 + c];
        }
        out[12 + r] = (Rn[0 * 3 + r] * d[0] + Rn[1 * 3 + r] * d[1] + Rn[2 * 3 + r] * d[2]) * vr_world_scale;
        out[r * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

/*
 * ... and what a controller holds (gunfire.c gevrHandTag) moves with that
 * controller instead: from its pose relative to the head when the game frame's
 * camera was taken (the one the gun was placed from, vr_input.cpp
 * gevrVrGripPoseCamera) to its newest one relative to the head now. In the
 * game frame's camera space a held point c = G_old m becomes G_new m, so
 *   c' = R_new R_old^T c + (p_new - R_new R_old^T p_old) * scale.
 * The hand is placed relative to the head, so the head's own move is in it.
 */
extern "C" int gevrVrGripPoseCamera(int hand, float pos[3], float quat[4]);   // vr_input.cpp
extern "C" int gevrVrGripPoseSteady(int hand, float pos[3], float quat[4]);   // vr_input.cpp: its turn steadied

extern "C" int gevrVrRedrawHandDelta(int hand, float out[16])
{
    float po[3], qo[4], pn[3], qn[4];
    // the newest pose steadied as the game frame's was (aim and grip steadying)
    if (!g_haveRecordedViews || vr_world_scale <= 0.0f
        || !gevrVrGripPoseCamera(hand, po, qo) || !gevrVrGripPoseSteady(hand, pn, qn)) {
        return 0;
    }
    float Ro[9], Rn[9], R[9];
    vr_quat_to_mat3(XrQuaternionf{qo[0], qo[1], qo[2], qo[3]}, Ro);
    vr_quat_to_mat3(XrQuaternionf{qn[0], qn[1], qn[2], qn[3]}, Rn);
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            // (R_new R_old^T)[r][c] = sum_k Rn[r][k] Ro[c][k]
            R[r * 3 + c] = Rn[r * 3 + 0] * Ro[c * 3 + 0] + Rn[r * 3 + 1] * Ro[c * 3 + 1] + Rn[r * 3 + 2] * Ro[c * 3 + 2];
        }
    }
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            out[c * 4 + r] = R[r * 3 + c];
        }
        out[12 + r] = (pn[r] - (R[r * 3 + 0] * po[0] + R[r * 3 + 1] * po[1] + R[r * 3 + 2] * po[2])) * vr_world_scale;
        out[r * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

/*
 * SpaceWarp's motion vectors: where each pixel of this frame's eye image was
 * on the frame shown before it. The same deltas as the replay's (above), to
 * the previous frame's presented camera, views and newest hand poses, which
 * gevrVrMotionRemember keeps after each eye image. 0: no previous frame just
 * before this one (the motion vector is then zero).
 */
static GevrPresentationCamera s_prevPresentedCamera;
static std::array<XrView, 2> s_prevFrameViews;
static bool s_prevValid, s_prevCameraValid, s_prevHandValid[2];
static float s_prevHandP[2][3], s_prevHandQ[2][4];
static XrTime s_prevDisplayTime;

static bool vr_motion_prev_usable(void)
{
    if (!s_prevValid || !g_haveRecordedViews || !g_frameStarted || vr_world_scale <= 0.0f) return false;
    const XrTime gap = g_frameState.predictedDisplayTime - s_prevDisplayTime;
    const XrTime period = g_frameState.predictedDisplayPeriod > 0 ? g_frameState.predictedDisplayPeriod : 8333333;
    return gap > 0 && gap <= period * 5 / 2;
}

extern "C" int gevrVrMotionPrevDelta(float out[16])
{
    if (!vr_motion_prev_usable()) return 0;
    if (s_haveRecordedCamera && s_prevCameraValid
        && vr_locomotion_camera(s_recordedCamera, s_recordedCeilingDrop, s_recordedLocomotion, g_recordedViews)) {
        float recorded[16], previous[16];
        gevrCameraDelta(&s_recordedCamera, &s_recordedPresentation, vr_world_scale / 100.0f, recorded);
        gevrCameraDelta(&s_recordedPresentation, &s_prevPresentedCamera, vr_world_scale / 100.0f, previous);
        gevrMat4Multiply(previous, recorded, out);
        return 1;
    }
    const XrView* o = g_recordedViews.data();
    const XrView* n = s_prevFrameViews.data();
    float Ro[9], Rn[9];
    vr_quat_to_mat3(o[0].pose.orientation, Ro);
    vr_quat_to_mat3(n[0].pose.orientation, Rn);
    const float d[3] = {
        (o[0].pose.position.x + o[1].pose.position.x - n[0].pose.position.x - n[1].pose.position.x) * 0.5f,
        (o[0].pose.position.y + o[1].pose.position.y - n[0].pose.position.y - n[1].pose.position.y) * 0.5f,
        (o[0].pose.position.z + o[1].pose.position.z - n[0].pose.position.z - n[1].pose.position.z) * 0.5f };
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++)
            out[c * 4 + r] = Rn[0 * 3 + r] * Ro[0 * 3 + c] + Rn[1 * 3 + r] * Ro[1 * 3 + c] + Rn[2 * 3 + r] * Ro[2 * 3 + c];
        out[12 + r] = (Rn[0 * 3 + r] * d[0] + Rn[1 * 3 + r] * d[1] + Rn[2 * 3 + r] * d[2]) * vr_world_scale;
        out[r * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

/* gevrVrRedrawHandDelta to the previous frame's newest hand pose. */
extern "C" int gevrVrMotionPrevHandDelta(int hand, float out[16])
{
    float po[3], qo[4];
    if (hand < 0 || hand > 1 || !vr_motion_prev_usable() || !s_prevHandValid[hand]
        || !gevrVrGripPoseCamera(hand, po, qo)) {
        return 0;
    }
    const float* pn = s_prevHandP[hand];
    const float* qn = s_prevHandQ[hand];
    float Ro[9], Rn[9], R[9];
    vr_quat_to_mat3(XrQuaternionf{qo[0], qo[1], qo[2], qo[3]}, Ro);
    vr_quat_to_mat3(XrQuaternionf{qn[0], qn[1], qn[2], qn[3]}, Rn);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            R[r * 3 + c] = Rn[r * 3 + 0] * Ro[c * 3 + 0] + Rn[r * 3 + 1] * Ro[c * 3 + 1] + Rn[r * 3 + 2] * Ro[c * 3 + 2];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) out[c * 4 + r] = R[r * 3 + c];
        out[12 + r] = (pn[r] - (R[r * 3 + 0] * po[0] + R[r * 3 + 1] * po[1] + R[r * 3 + 2] * po[2])) * vr_world_scale;
        out[r * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

/* gfx_pc.cpp, after each eye image (fresh or redrawn): what the next frame's
 * motion vectors measure from. */
extern "C" void gevrVrMotionRemember(void)
{
    if (!g_frameStarted) return;
    s_prevFrameViews = g_frameViews;
    s_prevPresentedCamera = s_presentedCamera;
    s_prevCameraValid = s_locomotion.count && s_lastPresentationTime == g_frameState.predictedDisplayTime;
    for (int h = 0; h < 2; h++)
        s_prevHandValid[h] = gevrVrGripPoseSteady(h, s_prevHandP[h], s_prevHandQ[h]) != 0;
    s_prevDisplayTime = g_frameState.predictedDisplayTime;
    s_prevValid = true;
}

/* The stored scope axes include two-hand aim. Move that frame by the same
 * absolute controller delta as the retained gun/sight vertices; the stored
 * camera-relative origin alone would lock the lens to the headset on redraws. */
static bool vr_scope_gun_pose(int ctrl, const GevrScopeState& sc, float origin[3], float axes[3][3])
{
    float delta[16];
    if (!sc.gunValid || vr_world_scale <= 0.0f || !gevrVrRedrawHandDelta(ctrl, delta)) return false;
    for (int r = 0; r < 3; r++) {
        origin[r] = delta[12 + r] / vr_world_scale;
        for (int k = 0; k < 3; k++) origin[r] += delta[k * 4 + r] * sc.gunOrigin[k];
        for (int a = 0; a < 3; a++) {
            axes[a][r] = 0.0f;
            for (int k = 0; k < 3; k++) axes[a][r] += delta[k * 4 + r] * sc.gunAxes[a][k];
        }
    }
    return true;
}

/*
 * ... and what sits on the body (gevr_bodyslots.c, VR_HAND_DRAW 3): the body
 * stands under the head, so between game frames it goes with the head's
 * position, the stick's locomotion included, but not with its turn (the
 * torso's yaw follows the head slowly). A body point c in the game frame's
 * camera space is then R_new^T R_old c: the head's rotation only.
 */
extern "C" int gevrVrRedrawBodyDelta(float out[16])
{
    if (!g_haveRecordedViews || !g_frameStarted || !g_frameState.shouldRender) {
        return 0;
    }
    float Ro[9], Rn[9];
    vr_quat_to_mat3(g_recordedViews[0].pose.orientation, Ro);
    vr_quat_to_mat3(g_frameViews[0].pose.orientation, Rn);
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            // (R_new^T R_old)[r][c] = sum_k Rn[k][r] Ro[k][c], as gevrVrRedrawDelta's
            out[c * 4 + r] = Rn[0 * 3 + r] * Ro[0 * 3 + c] + Rn[1 * 3 + r] * Ro[1 * 3 + c] + Rn[2 * 3 + r] * Ro[2 * 3 + c];
        }
        out[12 + r] = 0.0f;
        out[r * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

// the in-between frame was drawn for this XR frame's own views
extern "C" void gevrVrMarkRedrawn(void)
{
    s_statRedraw++;
    g_renderedViews = g_frameViews;
    g_haveRenderedViews = true;
}

// int, not bool: GoldenEye's game files see bool as a 32-bit int, and a C++
// bool return leaves the upper bits of w0 undefined.
extern "C" int gevrVrReady(void) { return (vr_is_initialized() && XrFov > 1.0f) ? 1 : 0; }

// The head rotation Perfect Dark's vr_player_rot applies to the look vector:
// the runtime's orientation with the recentre yaw folded in. {x, y, z, w}.
extern "C" void gevrVrHeadQuat(float out[4])
{
    out[0] = vr_HMD_rot_Q.x;
    out[1] = vr_HMD_rot_Q.y;
    out[2] = vr_HMD_rot_Q.z;
    out[3] = vr_HMD_rot_Q.w;
}

// The single symmetric frustum both eyes share (degrees, width/height); the
// multiview shader shears it per eye. Zero until the first frame is located.
extern "C" float gevrVrFov(void) { return XrFov; }

// Perfect Dark's head position (vr_update_head_tracking): centimetres, in the
// frame its look vector uses (OpenXR with X and Z mirrored, recentre yaw applied).
extern "C" void gevrVrHeadPosCm(float out[3])
{
    out[0] = gHeadPos.x;
    out[1] = gHeadPos.y;
    out[2] = gHeadPos.z;
}
/* the yaw vr_align_with_game_angle adds to the play space: "Your House" keeps the body
 * yaw 180 degrees from it, so the house lines up with the room (bondview2.c) */
extern "C" float gevrVrYawOffset(void) { return g_yawOffsetDegrees; }
extern "C" float gevrVrAspect(void) { return XrAspect; }

// Game units per metre: scales the eye separation (vr_get_eye_view_offset).
extern "C" void gevrVrSetWorldScale(float unitsPerMetre) { vr_world_scale = unitsPerMetre; }

/* vr_menus.cpp: Anti-aliasing is offered where the driver can multisample
 * the multiview eye images. */
#ifdef GEVR_XR_ES
extern "C" int vr_eye_msaa_supported(void) { return use_multiview && pfnFramebufferTextureMultisampleMultiviewOVR != nullptr; }
#endif
/* gevr_settings.c's Resolution row: the eye images' scale this session, which
 * a changed setting reaches at the next start. */
extern "C" float vr_render_scale(void) { return RENDER_SCALE; }

/* The most Resolution this headset offers, and the most the eye images start at
 * (vr_configure_resolution). A standalone headset's GPU runs out long before its
 * runtime's image limits: on the owner's Quest 3 (2026-11-23, Dam with Bean, plugged
 * in, SpaceWarp off) 1.5x at 90 Hz held, 7.6 ms a frame with the GPU 83% busy, and 2x
 * at 90 Hz did not, 97% busy and 1,596 frames dropped in 2.5 minutes. Quest 3 and 3S
 * share that chip; Quest 2, Pro and other standalone headsets have about half its GPU
 * and stop at 1.25x. PC VR offers the full list (owner: "PC would get the full suite
 * of ... super resolution"). */
extern "C" float vr_render_scale_max(void)
{
    switch (vr_headset_class()) {
        case GEVR_HMD_PC: return 2.0f;
        case GEVR_HMD_QUEST3: return 1.5f;
        default: return 1.25f;
    }
}

/* The class of headset, for the graphics defaults (gevr_settings.c gevrAutoRefreshHz,
 * gevrAutoRenderScale, gevrAutoAniso) and Resolution's most: by the runtime's name,
 * "Meta Quest 3" and "Meta Quest 3S" (XR2 Gen 2), "Oculus Quest2" and "Meta Quest Pro"
 * (XR2 Gen 1). Known once vr_get_system has read it, before the eye images are made. */
extern "C" int vr_headset_class(void)
{
#ifdef GEVR_PCVR
    return GEVR_HMD_PC;
#else
    char name[sizeof(g_hmdName)];
    size_t n = 0;
    for (const char *c = g_hmdName; *c && n + 1 < sizeof(name); c++) {
        if (*c != ' ') name[n++] = *c >= 'A' && *c <= 'Z' ? (char)(*c - 'A' + 'a') : *c;
    }
    name[n] = 0;
    if (std::strstr(name, "quest3")) return GEVR_HMD_QUEST3;
    if (std::strstr(name, "quest2") || std::strstr(name, "questpro")) return GEVR_HMD_QUEST2;
    return GEVR_HMD_OTHER;
#endif
}

// ============================================================================
// FBOs - Render Targets
// ============================================================================

static bool vr_ensure_swapchain_images();

#ifndef GEVR_XR_ES
/*
 * Desktop GL (PC VR): anti-aliasing without the mobile extension (drivers
 * don't list OVR_multiview_multisampled_render_to_texture). The eyes draw
 * into a multisampled texture array through ordinary multiview, which takes
 * one, and each layer is resolved into the swapchain image before the frame is
 * submitted, and whenever something reads that image mid-frame
 * (vr_get_current_multiview_swapchain_tex: the framebuffer copies, the mirror).
 */
static GLuint g_msColor, g_msDepth, g_msReadFbo, g_msDrawFbo;
static GLsizei g_msSamples;   // of g_msColor/g_msDepth
static GLuint g_msTarget;     // the swapchain image this frame resolves into; 0 none
static bool g_msFailed;       // refused by the driver: single-sampled from then on
static bool g_msChecked;      // the attachment was checked once since the allocation

static void vr_desktop_ms_free(void)
{
    if (g_msColor) glDeleteTextures(1, &g_msColor);
    if (g_msDepth) glDeleteTextures(1, &g_msDepth);
    g_msColor = g_msDepth = 0;
    g_msSamples = 0;
    g_msTarget = 0;
}

static bool vr_desktop_ms_alloc(GLsizei samples, GLuint swapchainTex)
{
    if (g_msColor && g_msSamples == samples) return true;
    vr_desktop_ms_free();
    if (!glTexImage3DMultisample || !glBlitFramebuffer || !glFramebufferTextureLayer) return false;
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    GLint prevArray = 0, prevMs = 0, format = GL_SRGB8_ALPHA8;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prevArray);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_MULTISAMPLE_ARRAY, &prevMs);
    glBindTexture(GL_TEXTURE_2D_ARRAY, swapchainTex);   // the same format as the image it resolves into
    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
    glBindTexture(GL_TEXTURE_2D_ARRAY, (GLuint)prevArray);
    GLint maxSamples = 4;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    if (samples > maxSamples) samples = maxSamples;
    glGenTextures(1, &g_msColor);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, g_msColor);
    glTexImage3DMultisample(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, samples, (GLenum)format,
                            g_internalRenderWidth, g_internalRenderHeight, 2, GL_TRUE);
    glGenTextures(1, &g_msDepth);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, g_msDepth);
    glTexImage3DMultisample(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, samples, GL_DEPTH24_STENCIL8,
                            g_internalRenderWidth, g_internalRenderHeight, 2, GL_TRUE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE_ARRAY, (GLuint)prevMs);
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        LOGE("Eye MSAA (desktop): %d samples of 0x%x refused, error 0x%x", (int)samples, format, error);
        vr_desktop_ms_free();
        return false;
    }
    g_msSamples = samples;
    g_msChecked = false;
    LOGI("Eye MSAA (desktop): %d samples, %d x %d, format 0x%x", (int)samples,
         g_internalRenderWidth, g_internalRenderHeight, format);
    return true;
}

// Into the bound eye framebuffer; false: single-sampled from now on
static bool vr_desktop_ms_attach(GLsizei samples, GLuint swapchainTex)
{
    if (g_msFailed || !glFramebufferTextureMultiviewOVR) return false;
    if (!vr_desktop_ms_alloc(samples, swapchainTex)) {
        g_msFailed = true;
        return false;
    }
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, g_msColor, 0, 0, 2);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, g_msDepth, 0, 0, 2);
    if (!g_msChecked) {
        g_msChecked = true;
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            LOGE("Eye MSAA (desktop): multiview framebuffer incomplete (0x%x), single-sampled", status);
            vr_desktop_ms_free();
            g_msFailed = true;
            return false;
        }
    }
    g_msTarget = swapchainTex;
    return true;
}

// The multisampled eyes into the swapchain image, layer by layer
static void vr_desktop_ms_resolve(void)
{
    if (!g_msTarget || !g_msColor || g_msTarget != g_currentMultiviewSwapchainTex) return;
    GLint prevRead = 0, prevDraw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    if (!g_msReadFbo) glGenFramebuffers(1, &g_msReadFbo);
    if (!g_msDrawFbo) glGenFramebuffers(1, &g_msDrawFbo);
    for (int layer = 0; layer < 2; layer++) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_msReadFbo);
        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, g_msColor, 0, layer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_msDrawFbo);
        glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, g_msTarget, 0, layer);
        glBlitFramebuffer(0, 0, g_internalRenderWidth, g_internalRenderHeight,
                          0, 0, g_internalRenderWidth, g_internalRenderHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

extern "C" int vr_eye_msaa_supported(void) { return use_multiview && !g_msFailed; }
#endif

/* The eye images' samples: the launcher's Anti-aliasing, or the game's
 * Video.MSAA; read every frame. 1 when the runtime has no multisampled
 * multiview, which then renders single-sampled. */
static GLsizei vr_eye_samples(void)
{
    GLsizei samples = (GLsizei)std::max<uint32_t>((uint32_t)VrEyeMsaa, gfx_msaa_level);
#ifdef GEVR_XR_ES
    samples = std::min<GLsizei>(samples, 4);
    return samples > 1 && pfnFramebufferTextureMultisampleMultiviewOVR ? samples : 1;
#else
    samples = std::min<GLsizei>(samples, 8);
    return samples > 1 && !g_msFailed && use_multiview ? samples : 1;
#endif
}

/* gfx_pc.cpp gfx_run: a multisampled eye image must be drawn in one pass */
extern "C" int vr_eye_multisampled(void)
{
    return vr_eye_samples() > 1;
}

static GLenum g_eyeFboStatus;       // the status a refused eye framebuffer had (the fatal message)
static bool g_eyeFboRefused;        // start-up failed there
static bool g_eyeFboCheckAcquired;  // the runtime's image is checked once it has been acquired

static bool vr_attach_eye_fbo(GLuint colorTexture, bool validate)
{
    GLsizei samples = vr_eye_samples();
    bool attached = false;
#ifndef GEVR_XR_ES
    g_msTarget = 0;
    if (samples > 1) {
        attached = vr_desktop_ms_attach(samples, colorTexture);
        if (!attached) {
            samples = 1;
            // the refused attach's errors are not the single-sampled one's (report 976b1e15)
            for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
        }
    }
#endif
    if (attached) {
        if (!validate) return true;
    } else if (samples > 1) {
        pfnFramebufferTextureMultisampleMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                                    colorTexture, 0, samples, 0, 2);
        pfnFramebufferTextureMultisampleMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                                    g_multiviewDepthArray, 0, samples, 0, 2);
    } else if (glFramebufferTextureMultiviewOVR) {
        glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, colorTexture, 0, 0, 2);
        glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                        g_multiviewDepthArray, 0, 0, 2);
    } else {
        LOGE("No multiview framebuffer attachment function");
        return false;
    }
    if (!validate) return true;
    const GLenum error = glGetError();
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (error != GL_NO_ERROR || status != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("Eye framebuffer incomplete: error=0x%x, status=0x%x", error, status);
        g_eyeFboStatus = status;
        return false;
    }
    return true;
}

#ifndef GEVR_XR_ES
/*
 * Report 976b1e15 (v0.5.22 to v0.5.24, SteamVR 2.18.4 on a Windows PC, 22 starts, none
 * worked): the runtime's eye image attached without a GL error and the framebuffer was
 * FRAMEBUFFER_INCOMPLETE_ATTACHMENT, at start-up, before any image had been acquired. The
 * same SteamVR completes it on the PC this was written on, so it is the graphics driver's
 * answer. A runtime may hand out images the driver only lets a framebuffer use between
 * xrWaitSwapchainImage and xrReleaseSwapchainImage (a Direct3D texture shared into GL is
 * such a one, WGL_NV_DX_interop: unlocked, its framebuffer is incomplete), and start-up
 * checked image 0 outside them. Not confirmed: the report doesn't name the GPU.
 *
 * So the start-up check falls back on a texture of the game's own, of the image's format
 * and size: that tells whether the driver takes a two-view framebuffer with this depth
 * buffer at all. If it does, the runtime's image is checked once it has been acquired
 * (vr_begin_eye_render); if not, VR can't start and the log says which part was refused.
 */
static bool vr_eye_fbo_own_image_completes(GLuint swapchainTex)
{
    if (!glFramebufferTextureMultiviewOVR || !glFramebufferTextureLayer) return false;
    const char *vendor = (const char *)glGetString(GL_VENDOR);
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    const char *version = (const char *)glGetString(GL_VERSION);
    LOGI("GL: %s / %s / %s", vendor ? vendor : "?", renderer ? renderer : "?", version ? version : "?");
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    GLint prevArray = 0, format = 0, w = 0, h = 0, layers = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prevArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, swapchainTex);
    const GLenum bindError = glGetError();   // not an array texture: GL_INVALID_OPERATION
    if (bindError == GL_NO_ERROR) {
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &h);
        glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
    }
    LOGI("Eye image as GL sees it before it is acquired: bind error 0x%x, format 0x%x, %d x %d, %d layers",
         bindError, format, w, h, layers);
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    GLuint own = 0;
    glGenTextures(1, &own);
    glBindTexture(GL_TEXTURE_2D_ARRAY, own);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, format ? format : GL_SRGB8_ALPHA8,
                 g_internalRenderWidth, g_internalRenderHeight, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    const GLenum allocError = glGetError();
    glBindTexture(GL_TEXTURE_2D_ARRAY, (GLuint)prevArray);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, own, 0, 0, 2);
    glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, g_multiviewDepthArray, 0, 0, 2);
    const GLenum attachError = glGetError();
    const GLenum both = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, 0, 0, 0);
    const GLenum colourOnly = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, 0, 0, 0);
    glDeleteTextures(1, &own);
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    LOGI("Eye framebuffer on the game's own image: allocation error 0x%x, attach error 0x%x, status 0x%x "
         "(without the depth buffer 0x%x)", allocError, attachError, both, colourOnly);
    return allocError == GL_NO_ERROR && both == GL_FRAMEBUFFER_COMPLETE;
}
#endif

static bool vr_create_eye_fbos()
{
    if (use_multiview) {
        if (!vr_ensure_swapchain_images() || g_swapchainImages[0].empty()) return false;
        g_eyeFboRefused = g_eyeFboCheckAcquired = false;
        g_eyeFboStatus = 0;
        // Discard errors from earlier setup before checking this allocation.
        for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
        GLint previousTexture = 0, previousFbo = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previousTexture);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
        glGenTextures(1, &g_multiviewDepthArray);
        glBindTexture(GL_TEXTURE_2D_ARRAY, g_multiviewDepthArray);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH24_STENCIL8,
                     g_internalRenderWidth, g_internalRenderHeight, 2,
                     0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
        const GLenum error = glGetError();
        glBindTexture(GL_TEXTURE_2D_ARRAY, (GLuint)previousTexture);
        if (!g_multiviewDepthArray || error != GL_NO_ERROR) {
            LOGE("Eye depth allocation failed: %d x %d, error=0x%x",
                 g_internalRenderWidth, g_internalRenderHeight, error);
            return false;
        }

        glGenFramebuffers(1, &g_multiviewFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, g_multiviewFBO);
        bool complete = g_multiviewFBO && vr_attach_eye_fbo(g_swapchainImages[0][0].image, true);
#ifndef GEVR_XR_ES
        if (g_multiviewFBO && !complete && vr_eye_fbo_own_image_completes(g_swapchainImages[0][0].image)) {
            LOGI("Eye framebuffer: complete on the game's own image; the runtime's is checked once acquired");
            g_eyeFboCheckAcquired = true;
            complete = true;
        }
#endif
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)previousFbo);
        if (!complete) {
            g_eyeFboRefused = true;
            return false;
        }
        gfx_opengl_connect_multiview_fbo(g_multiviewFBO, g_internalRenderWidth, g_internalRenderHeight);
        return true;
    }
    else{
        return false;
    }

}

// ============================================================================
// CONTROLLERS - VR Controller Initialization
// ============================================================================

static bool vr_init_controllers()
{
    LOGI("Initializing VR controllers");
    XrResult result = create_vr_controllers_complete();
    if (XR_FAILED(result)) {
        LOGE("Failed to initialize controllers");
        return false;
    }
    return true;
}

// ============================================================================
// HELPERS - Swapchain Image Management
// ============================================================================

static bool vr_ensure_swapchain_images()
{
    if (g_swapchainImagesInit[0]) return true;
    if (g_vrState.swapchains[0] == XR_NULL_HANDLE) return false;

    uint32_t count = 0;
    XrResult r0 = xrEnumerateSwapchainImages(g_vrState.swapchains[0], 0, &count, nullptr);
    if (XR_FAILED(r0) || count == 0) {
        LOGE("xrEnumerateSwapchainImages(count) failed: %d", (int)r0);
        return false;
    }

    g_swapchainImages[0].resize(count);
    for (auto& img : g_swapchainImages[0]) {
#ifdef GEVR_XR_ES
        img.type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
#else
        img.type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR;
#endif
        img.next = nullptr;
    }

    XrResult r1 = xrEnumerateSwapchainImages(
            g_vrState.swapchains[0],
            count, &count,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(g_swapchainImages[0].data())
    );
    if (XR_FAILED(r1) || count == 0 || count > g_swapchainImages[0].size()) {
        LOGE("xrEnumerateSwapchainImages(data) failed: %d", (int)r1);
        g_swapchainImages[0].clear();
        return false;
    }

    g_swapchainImages[0].resize(count);
    g_swapchainImagesInit[0] = true;
    return true;
}

// ============================================================================
// HEAD TRACKING - Math Helpers
// ============================================================================

/* the rotation whose columns are x, y, z (an orthonormal right-handed basis) */
static XrQuaternionf vr_quat_from_basis(const float x[3], const float y[3], const float z[3])
{
    const float m00 = x[0], m01 = y[0], m02 = z[0];
    const float m10 = x[1], m11 = y[1], m12 = z[1];
    const float m20 = x[2], m21 = y[2], m22 = z[2];
    const float tr = m00 + m11 + m22;
    XrQuaternionf q;
    if (tr > 0.0f) {
        const float s = sqrtf(tr + 1.0f) * 2.0f;
        q.w = 0.25f * s; q.x = (m21 - m12) / s; q.y = (m02 - m20) / s; q.z = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = sqrtf(1.0f + m00 - m11 - m22) * 2.0f;
        q.w = (m21 - m12) / s; q.x = 0.25f * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = sqrtf(1.0f + m11 - m00 - m22) * 2.0f;
        q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25f * s; q.z = (m12 + m21) / s;
    } else {
        const float s = sqrtf(1.0f + m22 - m00 - m11) * 2.0f;
        q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25f * s;
    }
    return q;
}

XrQuaternionf MultiplyQuaternions(XrQuaternionf q1, XrQuaternionf q2) {
    XrQuaternionf result;
    result.x =  q1.x * q2.w + q1.y * q2.z - q1.z * q2.y + q1.w * q2.x;
    result.y = -q1.x * q2.z + q1.y * q2.w + q1.z * q2.x + q1.w * q2.y;
    result.z =  q1.x * q2.y - q1.y * q2.x + q1.z * q2.w + q1.w * q2.z;
    result.w = -q1.x * q2.x - q1.y * q2.y - q1.z * q2.z + q1.w * q2.w;
    return result;
}

XrQuaternionf YawToQuaternion(float angleDegrees) {
    float rad = angleDegrees * (3.14159265f / 180.0f) * 0.5f;
    return { 0.0f, sinf(rad), 0.0f, cosf(rad) };
}

static float GetYawDegreesFromQuaternion(XrQuaternionf q) {
    float siny_cosp = 2.0f * (q.w * q.y + q.x * q.z);
    float cosy_cosp = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    return vr_atan2f(siny_cosp, cosy_cosp) * (180.0f / 3.14159265f);
}

extern "C" void vr_align_with_game_angle(float target_game_angle) {
    float current_physical_yaw = GetYawDegreesFromQuaternion(gRawHeadQ);
    g_yawOffsetDegrees = target_game_angle - current_physical_yaw;
    while (g_yawOffsetDegrees >  180.0f) g_yawOffsetDegrees -= 360.0f;
    while (g_yawOffsetDegrees < -180.0f) g_yawOffsetDegrees += 360.0f;
//    LOGI("Recenter: Target=%.2f, Physical=%.2f -> Offset=%.2f",
//         target_game_angle, current_physical_yaw, g_yawOffsetDegrees);
}

XrVector3f RotateVectorY(XrVector3f v, float angleDegrees) {
    float rad = angleDegrees * (3.14159265f / 180.0f);
    float s = sinf(rad), c = cosf(rad);
    return { v.x * c + v.z * s, v.y, -v.x * s + v.z * c };
}

// ============================================================================
// HEAD TRACKING - HMD Position & Rotation
// ============================================================================

static XrQuaternionf SlerpQuaternions(XrQuaternionf a, XrQuaternionf b, float t)
{
    const float qa[4] = {a.w, a.x, a.y, a.z};  // → [w,x,y,z]
    const float qb[4] = {b.w, b.x, b.y, b.z};
    float out[4];
    QuatSlerp(qa, qb, t, out);
    return {out[1], out[2], out[3], out[0]};    // → {x,y,z,w}
}

// Turn the runtime's head Y into a height above the physical floor, in cm.
static void vr_update_head_height()
{
    if (gVrFloorRelativeSpace) {
        gVrHeadHeightCm = gHeadPos.y;
        return;
    }

    if (!sHeightCalibDone) {
        sHeightCalibSamples[sHeightCalibCount++] = gHeadPos.y;

        if (sHeightCalibCount >= VR_HEIGHT_CALIB_SAMPLES) {
            std::sort(sHeightCalibSamples, sHeightCalibSamples + VR_HEIGHT_CALIB_SAMPLES);

            float median = sHeightCalibSamples[VR_HEIGHT_CALIB_SAMPLES / 2];
            sHeightCalibOffset = VrPlayerHeight - median;
            sHeightCalibDone   = true;

            LOGI("Head height calibrated (LOCAL space): median %.1f cm, offset %.1f cm",
                 median, sHeightCalibOffset);
        }
    }

    gVrHeadHeightCm = gHeadPos.y + sHeightCalibOffset;
}

// Start a fresh calibration. No-op under a floor-relative space, where the
// runtime already gives us absolute height.
extern "C" void vr_recalibrate_head_height(void)
{
    sHeightCalibCount  = 0;
    sHeightCalibDone   = false;
    // Until the median lands, assume the head is at standing height, which is
    // where a LOCAL space puts its own origin anyway.
    sHeightCalibOffset = VrPlayerHeight;
}

static void vr_update_head_tracking(XrTime predictedDisplayTime)
{
    if (!g_vrState.sessionRunning || g_vrState.session == XR_NULL_HANDLE) return;

    XrSpaceLocation headLocation = {XR_TYPE_SPACE_LOCATION};
    XrSpaceVelocity headVelocity = {XR_TYPE_SPACE_VELOCITY};
    headLocation.next = &headVelocity;

    XrResult result = xrLocateSpace(
            g_vrState.viewSpace, g_vrState.playSpace,
            predictedDisplayTime, &headLocation);

    if (XR_FAILED(result)) {
        LOGE("xrLocateSpace failed %d", (int)result);
        positionValid = orientationValid = false;
        return;
    }

    positionValid    = (headLocation.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)    != 0;
    orientationValid = (headLocation.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0;

    if (positionValid && orientationValid) {
        // Raw position and rotation (with yaw offset) — same calculation as the original
        XrVector3f rawPos = {
                -headLocation.pose.position.x * 100.0f,
                headLocation.pose.position.y * 100.0f,
                -headLocation.pose.position.z * 100.0f
        };
        gRawHeadQ = headLocation.pose.orientation;
        XrQuaternionf offsetQ = YawToQuaternion(g_yawOffsetDegrees);
        XrQuaternionf rawQ    = MultiplyQuaternions(offsetQ, gRawHeadQ);
        XrVector3f    rawHead = RotateVectorY(rawPos, g_yawOffsetDegrees);

        vr_recenter_rot_Q = offsetQ;

        if (headVelocity.velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
            vr_head_velocity_play[0] = headVelocity.linearVelocity.x;
            vr_head_velocity_play[1] = headVelocity.linearVelocity.y;
            vr_head_velocity_play[2] = headVelocity.linearVelocity.z;
        }

        // --- Grip pressed on either controller ---
        bool gripAny = (vr_button_R_grip != 0) || (vr_button_L_grip != 0);

        if (gripAny && WepCanZoom) {
            // Initialize the buffer on the first frame with grip
            if (!sSmoothedHeadInit) {
                sSmoothedHeadPos[0] = rawHead.x;
                sSmoothedHeadPos[1] = rawHead.y;
                sSmoothedHeadPos[2] = rawHead.z;
                sSmoothedHeadQ      = rawQ;
                sSmoothedHeadInit   = true;
            }

            // POSITION smoothing (EMA)
            sSmoothedHeadPos[0] = HMD_SMOOTH_ALPHA_POS * rawHead.x + (1.0f - HMD_SMOOTH_ALPHA_POS) * sSmoothedHeadPos[0];
            sSmoothedHeadPos[1] = HMD_SMOOTH_ALPHA_POS * rawHead.y + (1.0f - HMD_SMOOTH_ALPHA_POS) * sSmoothedHeadPos[1];
            sSmoothedHeadPos[2] = HMD_SMOOTH_ALPHA_POS * rawHead.z + (1.0f - HMD_SMOOTH_ALPHA_POS) * sSmoothedHeadPos[2];

            gHeadPos = {sSmoothedHeadPos[0], sSmoothedHeadPos[1], sSmoothedHeadPos[2]};

            // ROTATION smoothing (SLERP)
            sSmoothedHeadQ = SlerpQuaternions(sSmoothedHeadQ, rawQ, HMD_SMOOTH_ALPHA_ROT);
            vr_HMD_rot_Q      = sSmoothedHeadQ;


        } else {
            // Grip released: raw values + reset initialization
            sSmoothedHeadInit = false;
            gHeadPos          = rawHead;
            vr_HMD_rot_Q         = rawQ;
        }

        vr_update_head_height();
    }
}



// ============================================================================
// PC miroir - Layers
// ============================================================================

static void QuatToMat4(const XrQuaternionf& q, float* m) {
    float x = q.x, y = q.y, z = q.z, w = q.w;

    float xx = x * x;
    float yy = y * y;
    float zz = z * z;
    float xy = x * y;
    float xz = x * z;
    float yz = y * z;
    float wx = w * x;
    float wy = w * y;
    float wz = w * z;

    m[0]  = 1.0f - 2.0f * (yy + zz);
    m[1]  = 2.0f * (xy + wz);
    m[2]  = 2.0f * (xz - wy);
    m[3]  = 0.0f;

    m[4]  = 2.0f * (xy - wz);
    m[5]  = 1.0f - 2.0f * (xx + zz);
    m[6]  = 2.0f * (yz + wx);
    m[7]  = 0.0f;

    m[8]  = 2.0f * (xz + wy);
    m[9]  = 2.0f * (yz - wx);
    m[10] = 1.0f - 2.0f * (xx + yy);
    m[11] = 0.0f;

    m[12] = 0.0f;
    m[13] = 0.0f;
    m[14] = 0.0f;
    m[15] = 1.0f;
}
static void Mat4Mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int c = 0; c < 4; ++c) {
        for (int rIdx = 0; rIdx < 4; ++rIdx) {
            r[c * 4 + rIdx] =
                    a[0 * 4 + rIdx] * b[c * 4 + 0] +
                    a[1 * 4 + rIdx] * b[c * 4 + 1] +
                    a[2 * 4 + rIdx] * b[c * 4 + 2] +
                    a[3 * 4 + rIdx] * b[c * 4 + 3];
        }
    }
    memcpy(out, r, sizeof(r));
}

static void ProjectionFromFov(const XrFovf& fov, float nearZ, float farZ, float* m) {
    float l = tanf(fov.angleLeft);
    float r = tanf(fov.angleRight);
    float u = tanf(fov.angleUp);
    float d = tanf(fov.angleDown);

    float w = r - l;
    float h = u - d;

    memset(m, 0, 16 * sizeof(float));
    m[0]  = 2.0f / w;
    m[5]  = 2.0f / h;
    m[8]  = (r + l) / w;
    m[9]  = (u + d) / h;
    m[10] = -(farZ + nearZ) / (farZ - nearZ);
    m[11] = -1.0f;
    m[14] = -(farZ * (nearZ + nearZ)) / (farZ - nearZ);
}

// Inverse of a rigid pose matrix (rotation + translation only)
static void InvertRigidMat4(const float* m, float* out) {

    out[0] = m[0]; out[1] = m[4]; out[2] = m[8];
    out[4] = m[1]; out[5] = m[5]; out[6] = m[9];
    out[8] = m[2]; out[9] = m[6]; out[10] = m[10];
    out[3] = 0.0f; out[7] = 0.0f; out[11] = 0.0f; out[15] = 1.0f;

    float tx = m[12], ty = m[13], tz = m[14];
    out[12] = -(out[0] * tx + out[4] * ty + out[8]  * tz);
    out[13] = -(out[1] * tx + out[5] * ty + out[9]  * tz);
    out[14] = -(out[2] * tx + out[6] * ty + out[10] * tz);
}

#ifdef GEVR_XR_PC   // the PC mirror window

enum VrMirrorMenuSource {
    VR_MIRROR_MENU_L = 0,
    VR_MIRROR_MENU_R = 1,
    VR_MIRROR_MENU_H = 2,
};

struct VrMirrorMenuEntry {
    VrMirrorMenuSource source;
    float mvp[16];
};

// Compute the MVP for a given quad (factored out from your existing code)
static void ComputeQuadMirrorMVP(const XrCompositionLayerQuad* quad,
                                 const XrView& view,
                                 float* outMvp) {
    // Model (rotation + translation + scale)
    float rot[16];
    QuatToMat4(quad->pose.orientation, rot);

    float model[16];
    memcpy(model, rot, sizeof(rot));
    model[12] = quad->pose.position.x;
    model[13] = quad->pose.position.y;
    model[14] = quad->pose.position.z;

    // Quad size in meters
    model[0] *= quad->size.width;
    model[1] *= quad->size.width;
    model[2] *= quad->size.width;

    model[4] *= quad->size.height;
    model[5] *= quad->size.height;
    model[6] *= quad->size.height;

    float proj[16];
    ProjectionFromFov(view.fov, 0.05f, 100.0f, proj);

    // If the quad is in viewSpace (head-locked), its pose is already in
    // camera space: no View transform needs to be applied.
    if (quad->space == g_vrState.viewSpace) {
        Mat4Mul(proj, model, outMvp);
        return;
    }

    // Quad in playSpace (hands): Proj * View * Model
    float eyeRot[16];
    QuatToMat4(view.pose.orientation, eyeRot);
    eyeRot[12] = view.pose.position.x;
    eyeRot[13] = view.pose.position.y;
    eyeRot[14] = view.pose.position.z;

    float viewMat[16];
    InvertRigidMat4(eyeRot, viewMat);

    float vm[16];
    Mat4Mul(viewMat, model, vm);
    Mat4Mul(proj, vm, outMvp);
}

// Returns the number of quads to draw in the mirror, and fills outEntries
// (outEntries must point to an array of at least 3 elements)
extern "C" int vrGetMenuMirrorMVPList(int eyeIndex, VrMirrorMenuEntry* outEntries) {
    int count = 0;
    const XrView& view = g_lastViews[eyeIndex];

    if (g_lastSubmitMenuL) {
        outEntries[count].source = VR_MIRROR_MENU_L;
        ComputeQuadMirrorMVP(&g_lastMenuLayerL, view, outEntries[count].mvp);
        count++;
    }
    if (g_lastSubmitMenuR) {
        outEntries[count].source = VR_MIRROR_MENU_R;
        ComputeQuadMirrorMVP(&g_lastMenuLayerR, view, outEntries[count].mvp);
        count++;
    }
    if (g_lastSubmitMenuH) {
        outEntries[count].source = VR_MIRROR_MENU_H;
        ComputeQuadMirrorMVP(&g_lastMenuLayerH, view, outEntries[count].mvp);
        count++;
    }

    return count;
}
#endif



// ============================================================================
// COMPOSITION - Layer Submission
// ============================================================================
// GoldenEye: the ammo capture is the whole eye buffer; only the ammo counts are
// drawn into it, wherever fast3d's VR mapping puts them. A panel shows one box
// of it (gfx_opengl.cpp gevr_measure_R_capture) plus a margin, at 2.5 mm a
// texel-row-of-128 so the digits read about 2 cm tall. It goes from the raw grip
// pose of its controller (view space, as the gun is placed: bondview2.c
// gevrGripAxes), 7 cm up along the fist's thumb side (grip -Z), turned to face
// the eyes so it reads from any hand angle. PD's facing test (mirrored gCtrl*
// conventions) hid it.
/*
 * A sub-image's rectangle, from a box whose y runs bottom-up (OpenGL's texel
 * order): the Quest's runtime reads the rectangle bottom-up too, the PC
 * runtimes (Virtual Desktop's VDXR, SteamVR) from the top. With the bottom-up
 * offset the ammo count, low in its capture, came out as an empty strip at
 * the top on PC (2026-11-09; the weapon wheel, mid-image, hardly moved).
 */
static int32_t vr_subimage_y(float y0, float y1, int32_t h)
{
#ifdef GEVR_XR_PC
    return (int32_t)((1.0f - y1) * h);
#else
    (void)y1;
    return (int32_t)(y0 * h);
#endif
}

static bool vr_ammo_panel(XrCompositionLayerQuad *layer, int ctrl, const float box[4])
{
    const int32_t w = (int32_t)g_menuSwapchainWidth, h = (int32_t)g_menuSwapchainHeight;
    const float m = 0.02f;
    float bx0 = box[0] - m, by0 = box[1] - m, bx1 = box[2] + m, by1 = box[3] + m;
    if (bx0 < 0.0f) bx0 = 0.0f;
    if (by0 < 0.0f) by0 = 0.0f;
    if (bx1 > 1.0f) bx1 = 1.0f;
    if (by1 > 1.0f) by1 = 1.0f;
    // the box is bottom-up, as OpenGL's texels (vr_subimage_y: the runtime's order)
    layer->subImage.imageRect.offset = {(int32_t)(bx0 * w), vr_subimage_y(by0, by1, h)};
    layer->subImage.imageRect.extent = {(int32_t)((bx1 - bx0) * w), (int32_t)((by1 - by0) * h)};
    const float width = (bx1 - bx0) * 0.6f;   // the whole capture would be 0.6 m wide
    layer->size = {width, width * ((by1 - by0) * h) / ((bx1 - bx0) * w)};

    float gp[3], gq[4];
    if (!gevrVrGripPose(ctrl, gp, gq)) return false;
    const float x = gq[0], y = gq[1], z = gq[2], ww = gq[3];
    const float upx = -(2.0f * (x * z + ww * y));
    const float upy = -(2.0f * (y * z - ww * x));
    const float upz = -(1.0f - 2.0f * (x * x + y * y));
    const float px = gp[0] + upx * 0.07f, py = gp[1] + upy * 0.07f, pz = gp[2] + upz * 0.07f;
    layer->pose.position = {px, py, pz};

    // yaw/pitch so the quad's +Z points back at the eye (origin)
    const float len = sqrtf(px * px + py * py + pz * pz);
    if (len > 0.01f) {
        const float yaw = vr_atan2f(-px, -pz);
        const float pitch = vr_asinf(py / len);
        const XrQuaternionf qy = {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)};
        const XrQuaternionf qx = {sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f)};
        layer->pose.orientation = MultiplyQuaternions(qy, qx);
    }
    return true;
}

static void rotvec(float *vx, float *vy, float *vz,
                   float qw, float qx, float qy, float qz)
{
    float tx = 2.0f*(qy*(*vz) - qz*(*vy));
    float ty = 2.0f*(qz*(*vx) - qx*(*vz));
    float tz = 2.0f*(qx*(*vy) - qy*(*vx));
    *vx += qw*tx + qy*tz - qz*ty;
    *vy += qw*ty + qz*tx - qx*tz;
    *vz += qw*tz + qx*ty - qy*tx;
}
static void quaternionMul_XR(const XrQuaternionf *a, const XrQuaternionf *b, XrQuaternionf *out)
{
    out->x = a->w * b->x + a->x * b->w + a->y * b->z - a->z * b->y;
    out->y = a->w * b->y - a->x * b->z + a->y * b->w + a->z * b->x;
    out->z = a->w * b->z + a->x * b->y - a->y * b->x + a->z * b->w;
    out->w = a->w * b->w - a->x * b->x - a->y * b->y - a->z * b->z;
}

extern bool gfx_vr_menu_L_dirty_and_clear(void);
extern bool gfx_vr_menu_R_dirty_and_clear(void);
extern bool gfx_vr_menu_H_dirty_and_clear(void);
extern bool gfx_vr_menu_P_dirty_and_clear(void);
/* bondview2.c gevrDrawWeaponPanel: the panel's box in the game's screen, 0..1 */
extern "C" float gevrWeaponPanelRect[4];
extern "C" float gevrWeaponPanelAspect;   /* bondview2.c: its width over height in screen units */
extern "C" int gevrWeaponPanelInFront;   /* bondview2.c tuning: before the eyes */
extern "C" int gevrWeaponPanelLeft;      /* bondview2.c: the left hand's panel (#56) */
extern "C" int gevrWeaponPanelBody;      /* the body-slot category wheel */

static const float VR_MENU_FACING_THRESHOLD = 0.8f;

struct VrMenuResult {
    XrPosef pose;
    bool facingPlayer;
};


static VrMenuResult vr_compute_weapon_menu(int ctrlIndex, bool mirror,
                                           float offsetX, float offsetY, float offsetZ) {

    XrQuaternionf qRaw;
    qRaw.x = -gCtrlQuatRaw[ctrlIndex][1];
    qRaw.y =  gCtrlQuatRaw[ctrlIndex][2];
    qRaw.z = -gCtrlQuatRaw[ctrlIndex][3];
    qRaw.w =  gCtrlQuatRaw[ctrlIndex][0];

    float yawAngle = 0.0f;
    if(!VrLeftHandedMode) {
         yawAngle = mirror ? M_PI : -M_PI;
    }
    else{
         yawAngle = mirror ? -M_PI : M_PI;
    }

    XrQuaternionf qYaw = {0.0f, sinf(yawAngle * 0.25f), 0.0f, cosf(yawAngle * 0.25f)};
    XrQuaternionf qFinal;
    quaternionMul_XR(&qRaw, &qYaw, &qFinal);

    VrMenuResult r;
    r.pose.position = {
            gCtrlPos[ctrlIndex][0] / 100 + offsetX,
            gCtrlPos[ctrlIndex][1] / 100 + offsetY,
            gCtrlPos[ctrlIndex][2] / 100 + offsetZ
    };
    r.pose.orientation = qFinal;

    float fwdX = 0.0f, fwdY = 0.0f, fwdZ = 1.0f;
    rotvec(&fwdX, &fwdY, &fwdZ, qFinal.w, qFinal.x, qFinal.y, qFinal.z);

    float lx = r.pose.position.x, ly = r.pose.position.y, lz = r.pose.position.z;
    float len = sqrtf(lx*lx + ly*ly + lz*lz);
    if (len < 0.0001f) len = 0.0001f;

    float dot = (fwdX * -lx + fwdY * -ly + fwdZ * -lz) / len;
    r.facingPlayer = dot > VR_MENU_FACING_THRESHOLD;
    return r;
}




// Initialize the common fields of a menu quad (everything except pose/size/facing)
static XrCompositionLayerQuad vr_init_menu_quad(XrSwapchain swapchain) {
    XrCompositionLayerQuad q = {XR_TYPE_COMPOSITION_LAYER_QUAD};

    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = g_vrState.viewSpace;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = swapchain;
    q.subImage.imageArrayIndex = 0;
    q.subImage.imageRect.offset = {0, 0};
    q.subImage.imageRect.extent = {(int32_t)g_menuSwapchainWidth, (int32_t)g_menuSwapchainHeight};
    return q;
}

/*
 * SteamVR: the in-game quads (the hands' HUDs, the head HUD, the weapon panel
 * and its wheel, the scope lenses) drawn into eye buffers of their own, a
 * projection layer over the game's, on every XR frame. As quads SteamVR
 * showed neither the wheel nor the scope (user, 2026-11-10; the log had both
 * open and drawn): it reads a quad's sub-rectangle its own way (the wheel's is
 * the panel's box in its capture, vr_subimage_y) and showed some quads with
 * another's picture (the stable slots below). Here each is drawn from the
 * game's own capture at the pose its quad would have had, so nothing is left
 * to SteamVR's quads in game. Other runtimes keep the quads.
 */
struct VrHudQuad {
    XrCompositionLayerQuad layer;   // where, and which part of the image
    GLuint tex;                     // the capture the quad's swapchain is copied from
    int32_t texW, texH;             // the image the rectangle is in
    bool round;                     // the scope's lens: cut round with a dark rim (vr_scope_copy_init)
};
static XrSwapchain g_hudLayerSwapchain = XR_NULL_HANDLE;
#ifdef GEVR_XR_ES
static std::vector<XrSwapchainImageOpenGLESKHR> g_hudLayerImages;
#else
static std::vector<XrSwapchainImageOpenGLKHR> g_hudLayerImages;
#endif
static GLuint g_hudLayerFbo, s_hudProg, s_hudVao, s_hudVbo;
static GLint s_hudVpLoc = -1, s_hudRoundLoc = -1;
static int32_t g_hudLayerW, g_hudLayerH;
static bool g_hudLayerFailed;

// A sub-image's rows as GL texture v, bottom-up: vr_subimage_y's inverse
static void vr_subimage_v(const XrRect2Di &r, int32_t h, float *v0, float *v1)
{
#ifdef GEVR_XR_PC
    *v0 = 1.0f - (float)(r.offset.y + r.extent.height) / (float)h;
    *v1 = 1.0f - (float)r.offset.y / (float)h;
#else
    *v0 = (float)r.offset.y / (float)h;
    *v1 = (float)(r.offset.y + r.extent.height) / (float)h;
#endif
}

static bool vr_hud_layer_render(const std::array<XrView, 2> &views, XrTime time, const VrHudQuad *quads, int n)
{
    if (n <= 0 || g_hudLayerFailed || !glFramebufferTextureLayer) {
        return false;
    }
    if (g_hudLayerSwapchain == XR_NULL_HANDLE) {
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        info.usageFlags  = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        info.format      = vr_pick_swapchain_format();
        info.sampleCount = 1;
        info.width       = (uint32_t)g_internalRenderWidth;   // the eyes' size: the HUD's text stays sharp
        info.height      = (uint32_t)g_internalRenderHeight;
        info.faceCount   = 1;
        info.arraySize   = 2;
        info.mipCount    = 1;
        if (XR_FAILED(xrCreateSwapchain(g_vrState.session, &info, &g_hudLayerSwapchain)) ||
            !vr_load_swapchain_images(g_hudLayerSwapchain, g_hudLayerImages)) {
            LOGE("hud layer: no %u x %u swapchain; the quads stay quads", info.width, info.height);
            if (g_hudLayerSwapchain != XR_NULL_HANDLE) xrDestroySwapchain(g_hudLayerSwapchain);
            g_hudLayerSwapchain = XR_NULL_HANDLE;
            g_hudLayerFailed = true;
            return false;
        }
        g_hudLayerW = (int32_t)info.width;
        g_hudLayerH = (int32_t)info.height;
        LOGI("hud layer: %d x %d (SteamVR: the in-game quads as eye buffers)", g_hudLayerW, g_hudLayerH);
    }
    if (s_hudProg == 0) {
        // Plain single-view shader rendered once per eye via glFramebufferTextureLayer
        // (issue #321: avoids Mesa/Zink GL_OVR_multiview2 dynamic mat4[] indexing bugs
        // that displaced the scope and HUD quads in the right eye on Steam Frame).
        const char *vs =
            "#version 300 es\n"
            "uniform mat4 uVP;\n"
            "layout(location = 0) in vec3 aPos;\n"
            "layout(location = 1) in vec2 aUV;\n"
            "out vec2 vUV;\n"
            "void main() { vUV = aUV; gl_Position = uVP * vec4(aPos, 1.0); }\n";
        // the scope's: vr_scope_copy_init's lens, its uv across the quad
        const char *fs =
            "#version 300 es\n"
            "precision highp float;\n"
            "uniform sampler2D uTex;\n"
            "uniform int uRound;\n"
            "in vec2 vUV;\n"
            "out vec4 o;\n"
            "void main() {\n"
            "    if (uRound == 1) {\n"
            "        float r = length(vUV * 2.0 - 1.0);\n"
            "        float a = 1.0 - smoothstep(1.0 - 4.0 / 512.0, 1.0, r);\n"
            "        if (a <= 0.0) { o = vec4(0.0); return; }\n"
            "        vec3 c = texture(uTex, vUV).rgb * (1.0 - 0.6 * smoothstep(0.9, 1.0, r));\n"
            "        o = vec4(c * a, a);\n"
            "    } else {\n"
            "        o = texture(uTex, vUV);\n"   // premultiplied, as the quads were taken
            "    }\n"
            "}\n";
        GLuint v = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(v, 1, &vs, nullptr);
        glCompileShader(v);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(f, 1, &fs, nullptr);
        glCompileShader(f);
        GLuint prog = glCreateProgram();
        glAttachShader(prog, v);
        glAttachShader(prog, f);
        glLinkProgram(prog);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512] = {0};
            glGetProgramInfoLog(prog, sizeof(log) - 1, nullptr, log);
            LOGE("hud layer: program failed: %s", log);
            glDeleteProgram(prog);
            g_hudLayerFailed = true;
            return false;
        }
        s_hudProg = prog;
        s_hudVpLoc = glGetUniformLocation(prog, "uVP");
        s_hudRoundLoc = glGetUniformLocation(prog, "uRound");
        GLint prevProg = 0, prevVao = 0, prevBuf = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
        glGenVertexArrays(1, &s_hudVao);
        glGenBuffers(1, &s_hudVbo);
        glBindVertexArray(s_hudVao);
        glBindBuffer(GL_ARRAY_BUFFER, s_hudVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)(3 * sizeof(float)));
        glBindVertexArray((GLuint)prevVao);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
        glUseProgram((GLuint)prevProg);
    }

    // the head in play space, for the quads in view space
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
    const XrSpaceLocationFlags need = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if (XR_FAILED(xrLocateSpace(g_vrState.viewSpace, g_vrState.playSpace, time, &head)) ||
        (head.locationFlags & need) != need) {
        head.pose.orientation = views[0].pose.orientation;   // between the eyes, looking as they do
        head.pose.position = { (views[0].pose.position.x + views[1].pose.position.x) * 0.5f,
                               (views[0].pose.position.y + views[1].pose.position.y) * 0.5f,
                               (views[0].pose.position.z + views[1].pose.position.z) * 0.5f };
    }
    const XrQuaternionf &hq = head.pose.orientation;

    // two triangles a quad: play-space corners, and the image's part as GL texture coordinates
    float verts[8 * 6][5];
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) {
        const XrCompositionLayerQuad &l = quads[i].layer;
        const XrQuaternionf &q = l.pose.orientation;
        float ax[3] = { l.size.width * 0.5f, 0.0f, 0.0f }, ay[3] = { 0.0f, l.size.height * 0.5f, 0.0f };
        rotvec(&ax[0], &ax[1], &ax[2], q.w, q.x, q.y, q.z);
        rotvec(&ay[0], &ay[1], &ay[2], q.w, q.x, q.y, q.z);
        const bool inView = l.space == g_vrState.viewSpace;
        const float u0 = (float)l.subImage.imageRect.offset.x / (float)quads[i].texW;
        const float u1 = (float)(l.subImage.imageRect.offset.x + l.subImage.imageRect.extent.width) / (float)quads[i].texW;
        float v0, v1;
        vr_subimage_v(l.subImage.imageRect, quads[i].texH, &v0, &v1);
        const float corner[6][4] = {   // across, up, u, v
            { -1, -1, u0, v0 }, { 1, -1, u1, v0 }, { 1, 1, u1, v1 },
            { -1, -1, u0, v0 }, { 1, 1, u1, v1 }, { -1, 1, u0, v1 },
        };
        for (int k = 0; k < 6; k++) {
            float px = l.pose.position.x + corner[k][0] * ax[0] + corner[k][1] * ay[0];
            float py = l.pose.position.y + corner[k][0] * ax[1] + corner[k][1] * ay[1];
            float pz = l.pose.position.z + corner[k][0] * ax[2] + corner[k][1] * ay[2];
            if (inView) {
                rotvec(&px, &py, &pz, hq.w, hq.x, hq.y, hq.z);
                px += head.pose.position.x;
                py += head.pose.position.y;
                pz += head.pose.position.z;
            }
            float *out = verts[i * 6 + k];
            out[0] = px; out[1] = py; out[2] = pz; out[3] = corner[k][2]; out[4] = corner[k][3];
        }
    }

    // the eyes' view-projections, play space (vr_pointer_paint's, nearer: the scope comes close)
    float vp[32];
    for (int eye = 0; eye < 2; eye++) {
        float pose[16], view[16], proj[16];
        QuatToMat4(views[eye].pose.orientation, pose);
        pose[12] = views[eye].pose.position.x;
        pose[13] = views[eye].pose.position.y;
        pose[14] = views[eye].pose.position.z;
        InvertRigidMat4(pose, view);
        ProjectionFromFov(views[eye].fov, 0.01f, 100.0f, proj);
        Mat4Mul(proj, view, vp + eye * 16);
    }

    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquireInfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(g_hudLayerSwapchain, &acquireInfo, &index))) {
        return false;
    }
    XrSwapchainImageWaitInfo waitInfo{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    waitInfo.timeout = XR_INFINITE_DURATION;
    xrWaitSwapchainImage(g_hudLayerSwapchain, &waitInfo);

    GLint prevDraw = 0, prevRead = 0, vpRect[4], prevProg = 0, prevVao = 0, prevBuf = 0, prevActive = 0, prevTex = 0;
    GLint srcRGB, dstRGB, srcA, dstA;
    GLfloat clearCol[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glGetIntegerv(GL_VIEWPORT, vpRect);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearCol);
    const GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST),
                    cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST);

    if (!g_hudLayerFbo) {
        glGenFramebuffers(1, &g_hudLayerFbo);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_hudLayerFbo);
    glViewport(0, 0, g_hudLayerW, g_hudLayerH);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // premultiplied, as the runtime takes the quads
    glUseProgram(s_hudProg);
    glBindVertexArray(s_hudVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_hudVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 6 * 5 * sizeof(float)), verts, GL_STREAM_DRAW);
    for (int eye = 0; eye < 2; eye++) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  g_hudLayerImages[index].image, 0, eye);
        glClear(GL_COLOR_BUFFER_BIT);
        glUniformMatrix4fv(s_hudVpLoc, 1, GL_FALSE, vp + eye * 16);
        for (int i = 0; i < n; i++) {
            // smooth and clamped while drawn here; the capture keeps its own filtering
            GLint minF = 0, magF = 0, wrapS = 0, wrapT = 0;
            glBindTexture(GL_TEXTURE_2D, quads[i].tex);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magF);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glUniform1i(s_hudRoundLoc, quads[i].round ? 1 : 0);
            glDrawArrays(GL_TRIANGLES, i * 6, 6);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
        }
    }

    glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
    glActiveTexture((GLenum)prevActive);
    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    glUseProgram((GLuint)prevProg);
    glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
    if (!blend) glDisable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (cull) glEnable(GL_CULL_FACE);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glClearColor(clearCol[0], clearCol[1], clearCol[2], clearCol[3]);
    glViewport(vpRect[0], vpRect[1], vpRect[2], vpRect[3]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);

    XrSwapchainImageReleaseInfo releaseInfo{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_hudLayerSwapchain, &releaseInfo);
    static bool logged;
    if (!logged) {
        logged = true;
        LOGI("hud layer: first frame, %d quad%s", n, n == 1 ? "" : "s");
    }
    return true;
}

static void vr_hud_layer_destroy(void)
{
    if (g_hudLayerSwapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_hudLayerSwapchain);
        g_hudLayerSwapchain = XR_NULL_HANDLE;
    }
    g_hudLayerImages.clear();
    if (g_hudLayerFbo) {
        glDeleteFramebuffers(1, &g_hudLayerFbo);
        g_hudLayerFbo = 0;
    }
    g_hudLayerFailed = false;
}

static void vr_submit_frame(XrFrameState& frameState, const std::array<XrView, 2>& views) {
    const uint64_t layerTimingStart = gevrFrameTimingNow();
#ifdef ANDROID
    {
        /*
         * The sniper scope's lens shader and target (issue #40), made on the
         * first frame instead of the moment the rifle comes out: compiled
         * then, with the rifle's model loading, the swap was a big stutter
         * (user).
         */
        static bool warmed;
        if (!warmed && g_scopeSwapchain[0] != XR_NULL_HANDLE) {
            extern void gfx_vr_scope_prepare(void);   // gfx_opengl.cpp
            warmed = true;
            vr_scope_copy_init();
            gfx_vr_scope_prepare();
        }
    }
#endif
    std::array<XrCompositionLayerProjectionView, 2> projViews;
    bool is_mv = gfx_get_current_rendering_api()->is_multiview();

    for (int eye = 0; eye < 2; ++eye) {
        projViews[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        projViews[eye].pose = views[eye].pose;
        projViews[eye].fov = views[eye].fov;

        if (is_mv) {
            projViews[eye].subImage.swapchain = g_vrState.swapchains[0];
            projViews[eye].subImage.imageArrayIndex = eye;
        } else {
            projViews[eye].subImage.swapchain = g_vrState.swapchains[eye];
            projViews[eye].subImage.imageArrayIndex = 0;
        }

        projViews[eye].subImage.imageRect.offset = {0, 0};
        projViews[eye].subImage.imageRect.extent = {
                (int32_t) g_internalRenderWidth,
                (int32_t) g_internalRenderHeight
        };
    }

    // SpaceWarp: the motion vectors and depth drawn for this frame's eye image
    // (identity app-space delta: the motion vectors carry the stick's moves).
    XrCompositionLayerSpaceWarpInfoFB spaceWarp[2];
    if (g_swFrameReady && g_swOn && is_mv) {
        for (int eye = 0; eye < 2; ++eye) {
            spaceWarp[eye] = { XR_TYPE_COMPOSITION_LAYER_SPACE_WARP_INFO_FB };
            spaceWarp[eye].motionVectorSubImage.swapchain = g_swMotionSwapchain;
            spaceWarp[eye].motionVectorSubImage.imageArrayIndex = eye;
            spaceWarp[eye].motionVectorSubImage.imageRect = { {0, 0}, {(int32_t)g_spaceWarpWidth, (int32_t)g_spaceWarpHeight} };
            spaceWarp[eye].depthSubImage = spaceWarp[eye].motionVectorSubImage;
            spaceWarp[eye].depthSubImage.swapchain = g_swDepthSwapchain;
            spaceWarp[eye].appSpaceDeltaPose = { {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f} };
            spaceWarp[eye].minDepth = 0.0f;
            spaceWarp[eye].maxDepth = 1.0f;
            spaceWarp[eye].nearZ = 0.1f;
            spaceWarp[eye].farZ = INFINITY;
            projViews[eye].next = &spaceWarp[eye];
        }
    }
    g_swFrameReady = false;
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space = g_vrState.playSpace;
    layer.viewCount = 2;
    layer.views = projViews.data();

    const int ctrlL = 0;
    const int ctrlR = 1;

    // --- HUD Left Hand ---
    bool submitMenuL = (g_menuSwapchain != XR_NULL_HANDLE) && gfx_vr_menu_L_dirty_and_clear();

    if (submitMenuL) vr_update_menu_swapchain_L();

    XrCompositionLayerQuad menuLayerL = vr_init_menu_quad(g_menuSwapchain);

    if (is_weapon_hud) {
        VrMenuResult res = vr_compute_weapon_menu(ctrlL, /*mirror=*/true, 0.0f, 0.0f, 0.0f);
        menuLayerL.pose = res.pose;
        menuLayerL.size = {1.0f * XrAspect * 0.8f, 1.0f * 0.8f};
        submitMenuL = submitMenuL && res.facingPlayer;
    } else {
        XrQuaternionf qRaw;
        qRaw.x = -gCtrlQuatRaw[ctrlL][1];
        qRaw.y =  gCtrlQuatRaw[ctrlL][2];
        qRaw.z = -gCtrlQuatRaw[ctrlL][3];
        qRaw.w =  gCtrlQuatRaw[ctrlL][0];
        menuLayerL.pose.orientation = qRaw;
        menuLayerL.pose.position = {
                gCtrlPos[ctrlL][0] / 100 + 0.2f,
                gCtrlPos[ctrlL][1] / 100 + 0.2f,
                gCtrlPos[ctrlL][2] / 100 - 0.2f
        };
        menuLayerL.size = {1.0f * XrAspect, 1.0f};
    }

    // --- HUD Right hand ---
    bool submitMenuR = (g_menuSwapchainR != XR_NULL_HANDLE) && gfx_vr_menu_R_dirty_and_clear();

    if (submitMenuR) vr_update_menu_swapchain_R();

    XrCompositionLayerQuad menuLayerR = vr_init_menu_quad(g_menuSwapchainR);
    // the off hand's gun count: the same capture, its left half
    XrCompositionLayerQuad menuLayerAmmoL = vr_init_menu_quad(g_menuSwapchainR);
    bool submitAmmoL = false;

    if (is_weapon_hud) {
        VrMenuResult res = vr_compute_weapon_menu(ctrlR, /*mirror=*/false, 0.0f, 0.0f, 0.0f);
        menuLayerR.pose = res.pose;
        menuLayerR.size = {1.0f * XrAspect * 0.8f, 1.0f * 0.8f};
        submitMenuR = submitMenuR && res.facingPlayer;

        // Each hand's gun count on its own hand: the game draws the off
        // hand's (GUNLEFT, controller 0) at the screen's left and the gun
        // hand's at the right. Until the capture is measured, the whole of it
        // at the gun hand.
        const bool dirty = (g_menuSwapchainR != XR_NULL_HANDLE) && gfx_vr_menu_R_dirty_and_clear();
        float box[4];
        if (gfx_vr_menu_R_bbox(box)) {
            float half[4];
            if (!gfx_vr_menu_R_bbox_side(1, half)) submitMenuR = false;
            else if (vr_ammo_panel(&menuLayerR, ctrlR, half)) submitMenuR = dirty;
            submitAmmoL = gfx_vr_menu_R_bbox_side(0, half) && vr_ammo_panel(&menuLayerAmmoL, ctrlL, half) && dirty;
        } else if (vr_ammo_panel(&menuLayerR, ctrlR, box)) {
            submitMenuR = dirty;
        }
    } else {
        submitMenuR = false;
    }

    // --- HUD head-locked ---
    bool submitMenuH = (g_menuSwapchainH != XR_NULL_HANDLE) && gfx_vr_menu_H_dirty_and_clear();
    if (submitMenuH) vr_update_menu_swapchain_H();

    XrCompositionLayerQuad menuLayerH = vr_init_menu_quad(g_menuSwapchainH);

    menuLayerH.pose.orientation = {0.f, 0.f, 0.f, 1.f};

    // GoldenEye: 1.4 m out and 44 degrees tall. At PD's 0.8 m the health and
    // armour arcs sat so close that, with the eyes on the world, each eye saw
    // them in a different place (doubled); further out they fuse, and a
    // fixed angular size keeps them clear of the lens edges.
    {
        const float d = 1.4f;   // 2 m read as a bit too far (user)
        const float hgt = 2.0f * d * tanf(22.0f * 3.14159265f / 180.0f);
        menuLayerH.pose.position = {0.f, 0.f, -d};
        // The texture was allocated with fixed dimensions; optical FOV changes
        // must not stretch its pixels into rectangles.
        menuLayerH.size = {hgt * (float)g_menuSwapchainWidth / (float)g_menuSwapchainHeight, hgt};
    }

    // --- The weapon panel (issue #10): above the weapon hand, facing the eyes ---
    // (the left hand's panel, issue #56: above the off hand)
    bool submitMenuP = (g_menuSwapchainP != XR_NULL_HANDLE) && gfx_vr_menu_P_dirty_and_clear();
    if (submitMenuP) vr_update_menu_swapchain_P();

    XrCompositionLayerQuad menuLayerP = vr_init_menu_quad(g_menuSwapchainP);
    if (submitMenuP) {
        const int hand = ((VrLeftHandedMode != 0) != (gevrWeaponPanelLeft != 0)) ? ctrlL : ctrlR;
        const float W = (float)g_menuSwapchainWidth, H = (float)g_menuSwapchainHeight;
        // only the panel's box of the capture (the game draws it in screen space)
        float x0 = gevrWeaponPanelRect[0], y0 = gevrWeaponPanelRect[1];
        float x1 = gevrWeaponPanelRect[2], y1 = gevrWeaponPanelRect[3];
        // a rect outside the swapchain makes the runtime drop the whole frame (black)
        x0 = std::clamp(x0, 0.f, 1.f); y0 = std::clamp(y0, 0.f, 1.f);
        x1 = std::clamp(x1, 0.f, 1.f); y1 = std::clamp(y1, 0.f, 1.f);
        if (!(x1 > x0 && y1 > y0)) { x0 = 0.f; y0 = 0.f; x1 = 1.f; y1 = 1.f; }
        // the panel's rect runs top-down (screen units): bottom-up first
        menuLayerP.subImage.imageRect.offset = {(int32_t)(x0 * W), vr_subimage_y(1.0f - y1, 1.0f - y0, (int32_t)H)};
        menuLayerP.subImage.imageRect.extent = {(int32_t)((x1 - x0) * W), (int32_t)((y1 - y0) * H)};

        // the shape in the game's screen units: the capture's pixels aren't square (an oval)
        const float hgt = 0.30f;   // metres (bondview2.c draws the wheel's text at 0.64)
        menuLayerP.size = {hgt * (gevrWeaponPanelAspect > 0.f ? gevrWeaponPanelAspect : 1.f), hgt};

        // the world's up in head space, so tilting the head doesn't swing the panel round the hand
        const XrQuaternionf hq = views[0].pose.orientation;
        float wx = 0.f, wy = 1.f, wz = 0.f;
        rotvec(&wx, &wy, &wz, hq.w, -hq.x, -hq.y, -hq.z);

        // 22 cm above the controller and 6 cm beyond it from the eyes, turned to face them
        const float cx = gCtrlPos[hand][0] / 100.f, cy = gCtrlPos[hand][1] / 100.f, cz = gCtrlPos[hand][2] / 100.f;
        float cl = sqrtf(cx * cx + cy * cy + cz * cz);
        if (cl < 1e-4f) cl = 1e-4f;
        float px = cx + wx * 0.22f + cx / cl * 0.06f;
        float py = cy + wy * 0.22f + cy / cl * 0.06f;
        float pz = cz + wz * 0.22f + cz / cl * 0.06f;
        if (gevrWeaponPanelInFront || gevrWeaponPanelBody) { px = 0.f; py = -0.05f; pz = -0.45f; }
        menuLayerP.pose.position = {px, py, pz};
        float fx = -px, fy = -py, fz = -pz;
        float fl = sqrtf(fx * fx + fy * fy + fz * fz);
        if (fl < 1e-4f) fl = 1e-4f;
        fx /= fl; fy /= fl; fz /= fl;
        // right = world up x forward, up' = forward x right (the panel stays upright)
        float rx = wy * fz - wz * fy, ry = wz * fx - wx * fz, rz = wx * fy - wy * fx;
        float rl = sqrtf(rx * rx + ry * ry + rz * rz);
        if (rl < 1e-4f) { rx = 1.f; ry = 0.f; rz = 0.f; rl = 1.f; }
        rx /= rl; ry /= rl; rz /= rl;
        float ux = fy * rz - fz * ry, uy = fz * rx - fx * rz, uz = fx * ry - fy * rx;
        // rotation matrix columns (right, up, forward) -> quaternion
        float m00 = rx, m01 = ux, m02 = fx;
        float m10 = ry, m11 = uy, m12 = fy;
        float m20 = rz, m21 = uz, m22 = fz;
        float tr = m00 + m11 + m22;
        XrQuaternionf q;
        if (tr > 0.f) {
            float s = sqrtf(tr + 1.f) * 2.f;
            q.w = 0.25f * s; q.x = (m21 - m12) / s; q.y = (m02 - m20) / s; q.z = (m10 - m01) / s;
        } else if (m00 > m11 && m00 > m22) {
            float s = sqrtf(1.f + m00 - m11 - m22) * 2.f;
            q.w = (m21 - m12) / s; q.x = 0.25f * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s;
        } else if (m11 > m22) {
            float s = sqrtf(1.f + m11 - m00 - m22) * 2.f;
            q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25f * s; q.z = (m12 + m21) / s;
        } else {
            float s = sqrtf(1.f + m22 - m00 - m11) * 2.f;
            q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25f * s;
        }
        menuLayerP.pose.orientation = q;
    }

    // --- The sniper scope's lens (issue #40): on the gun, to both eyes ---
    // Placed from the gun hand's newest pose (view space), at the lens's
    // offset from the grip along the gun's up/back/right (bondview2.c
    // gevrGripAxes: right grip +X, up -Z, back +Y), facing back along the gun
    // so it turns with it. Both eyes see it, as a screen on the scope's back
    // at its own depth: shown to the aiming eye only, the two eyes disagreed
    // and it looked wrong with both open (user).
    // One lens per hand (gevr_scope.h): the game's GUNRIGHT (0) is controller
    // 1, the gun hand, and GUNLEFT (1) controller 0, the off hand.
    XrCompositionLayerQuad scopeLayer[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
    bool submitScope[2] = { false, false };
    for (int hand = 0; hand < 2; hand++) {
        const int ctrl = hand == 0 ? 1 : 0;
        const GevrScopeState& sc = gevrScope[hand];
        XrCompositionLayerQuad& layerQ = scopeLayer[hand];
        const GLuint scopeTex = gfx_vr_scope_texture(hand);
        float gp[3], gq[4];
        // steadied as the gun is (vr_input.cpp gevrVrGripPoseSteady), or it slides off its eyepiece
        if (g_scopeSwapchain[hand] != XR_NULL_HANDLE && scopeTex != 0 && gevrVrGripPoseSteady(ctrl, gp, gq)) {
            vr_update_scope_swapchain(hand, scopeTex);
            float rx, ry, rz;
            float ux, uy, uz;
            float bx, by, bz;
            if (sc.gunValid) {
                float axes[3][3];
                if (!vr_scope_gun_pose(ctrl, sc, gp, axes)) continue;
                rx = axes[0][0]; ry = axes[0][1]; rz = axes[0][2];
                ux = axes[1][0]; uy = axes[1][1]; uz = axes[1][2];
                bx = axes[2][0]; by = axes[2][1]; bz = axes[2][2];
            } else {
                const float x = gq[0], y = gq[1], z = gq[2], w = gq[3];
                rx = 1.0f - 2.0f * (y * y + z * z); ry = 2.0f * (x * y + w * z); rz = 2.0f * (x * z - w * y);
                ux = -(2.0f * (x * z + w * y));     uy = -(2.0f * (y * z - w * x)); uz = -(1.0f - 2.0f * (x * x + y * y));
                bx = 2.0f * (x * y - w * z);         by = 1.0f - 2.0f * (x * x + z * z); bz = 2.0f * (y * z + w * x);
            }
            // bondview2.c gevrScopeLensPlace: on the model's eyepiece, mirrored with the gun
            const float side = sc.lens[0], up = sc.lens[1], back = sc.lens[2];
            bool lensHidden = false;
            layerQ.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            layerQ.space = g_vrState.viewSpace;
            layerQ.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            layerQ.subImage.swapchain = g_scopeSwapchain[hand];
            layerQ.subImage.imageArrayIndex = 0;
            layerQ.subImage.imageRect.offset = {0, 0};
            layerQ.subImage.imageRect.extent = {GEVR_SCOPE_RES, GEVR_SCOPE_RES};
            layerQ.pose.position = { gp[0] + ux * up + bx * back + rx * side,
                                     gp[1] + uy * up + by * back + ry * side,
                                     gp[2] + uz * up + bz * back + rz * side };
            // the quad's +X/+Y/+Z onto the gun's right/up/back basis
            const float r_axis[3] = { rx, ry, rz };
            const float u_axis[3] = { ux, uy, uz };
            const float b_axis[3] = { bx, by, bz };
            layerQ.pose.orientation = vr_quat_from_basis(r_axis, u_axis, b_axis);
            layerQ.size = {sc.lens[3], sc.lens[3]};
            /*
             * Near the eyes the compositor clips a layer at its near plane.
             * Held up to the face, tilted along the gun, the lens lost the
             * part nearest the eyes along a straight line (user, screenshots).
             * The eyepiece sits 23 cm behind the controller, so it can reach
             * the eyes themselves. So as its nearest edge comes within
             * GEVR_SCOPE_TURN_M of GEVR_SCOPE_MIN_DEPTH_M (depth along the
             * view, the same for both eyes), it turns toward the eyes. Still
             * nearer, it is moved out along its line of sight and grown to
             * the same size. The gun's up stays its up.
             */
            {
                XrVector3f c = layerQ.pose.position;
                const float r = sc.lens[3] * 0.5f;
                {
                    // moved out and grown below, it fills the same angle
                    const float cd = sqrtf(c.x * c.x + c.y * c.y + c.z * c.z);
                    gevrScope[hand].lensTan = cd > 0.01f ? r / cd : 0.0f;
                }
                float n[3] = { bx, by, bz };
                const float nearAligned = -c.z - r * sqrtf(fmaxf(0.0f, 1.0f - bz * bz));
                float t = (GEVR_SCOPE_MIN_DEPTH_M + GEVR_SCOPE_TURN_M - nearAligned) / GEVR_SCOPE_TURN_M;
                t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                const float cl = sqrtf(c.x * c.x + c.y * c.y + c.z * c.z);
                if (t > 0.0f && cl > 1e-4f) {
                    const float f[3] = { -c.x / cl, -c.y / cl, -c.z / cl };   // toward the eyes
                    for (int i = 0; i < 3; i++) n[i] += (f[i] - n[i]) * t;
                }
                const float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (nl > 1e-4f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; }
                // +Z the lens's face, +Y the gun's up square to it, +X = Y x Z
                const float ud = ux * n[0] + uy * n[1] + uz * n[2];
                float yv[3] = { ux - ud * n[0], uy - ud * n[1], uz - ud * n[2] };
                const float yl = sqrtf(yv[0] * yv[0] + yv[1] * yv[1] + yv[2] * yv[2]);
                if (yl > 1e-4f) {
                    yv[0] /= yl; yv[1] /= yl; yv[2] /= yl;
                    const float xv[3] = { yv[1] * n[2] - yv[2] * n[1], yv[2] * n[0] - yv[0] * n[2], yv[0] * n[1] - yv[1] * n[0] };
                    layerQ.pose.orientation = vr_quat_from_basis(xv, yv, n);
                }
                float nearest = -c.z - r * sqrtf(fmaxf(0.0f, 1.0f - n[2] * n[2]));
                if (-c.z < 0.02f) {
                    nearest = -1.0f;   // beside or behind the eyes: out of sight
                }
                if (nearest < GEVR_SCOPE_MIN_DEPTH_M) {
                    if (nearest > 0.005f) {
                        const float k = GEVR_SCOPE_MIN_DEPTH_M / nearest;
                        layerQ.pose.position = {c.x * k, c.y * k, c.z * k};
                        layerQ.size = {sc.lens[3] * k, sc.lens[3] * k};
                    } else {
                        lensHidden = true;
                    }
                }
            }
            submitScope[hand] = !lensHidden;
            static unsigned n[2];
            if ((n[hand]++ % 180) == 0) {
                LOGI("scope: hand %d lens at (%.3f %.3f %.3f) m, facing (%.2f %.2f %.2f)%s", hand,
                     layerQ.pose.position.x, layerQ.pose.position.y, layerQ.pose.position.z,
                     bx, by, bz, VrLeftHandedMode ? ", left-handed" : "");
            }
        }
    }

    // A scoped gun's ammo count beside its lens (user, 2026-11-18, headset: "the
    // scope view is covering up the ammo HUD more on the KFV, but a little bit
    // on the sniper rifle too"). The count is a layer 7 cm over the grip and the
    // lens another, later one, so with the magnifier now shown all the time it
    // sat under the lens. With a lens on its hand's gun the count goes level
    // with the lens instead, a centimetre clear of its rim on the hand's own
    // side (away from the other hand), facing the eyes as before.
    for (int hand = 0; hand < 2; hand++) {
        if (!submitScope[hand]) continue;
        const int ctrl = hand == 0 ? 1 : 0;
        const XrCompositionLayerQuad& lens = scopeLayer[hand];
        const XrQuaternionf& lq = lens.pose.orientation;
        float ax = ((ctrl == 1) != (VrLeftHandedMode != 0)) ? 1.0f : -1.0f, ay = 0.0f, az = 0.0f;
        rotvec(&ax, &ay, &az, lq.w, lq.x, lq.y, lq.z);
        XrCompositionLayerQuad *panel = nullptr;
        if (is_weapon_hud && ctrl == ctrlR && submitMenuR) panel = &menuLayerR;
        if (is_weapon_hud && ctrl == ctrlL && submitAmmoL) panel = &menuLayerAmmoL;
        if (panel == nullptr) continue;
        const float reach = lens.size.width * 0.5f + panel->size.width * 0.5f + 0.01f;
        const float px = lens.pose.position.x + ax * reach;
        const float py = lens.pose.position.y + ay * reach;
        const float pz = lens.pose.position.z + az * reach;
        const float len = sqrtf(px * px + py * py + pz * pz);
        panel->pose.position = {px, py, pz};
        if (len > 0.01f) {
            const float yaw = vr_atan2f(-px, -pz);
            const float pitch = vr_asinf(py / len);
            const XrQuaternionf qy = {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)};
            const XrQuaternionf qx = {sinf(pitch * 0.5f), 0.0f, 0.0f, cosf(pitch * 0.5f)};
            panel->pose.orientation = MultiplyQuaternions(qy, qx);
        }
    }

    // --- Virtual screen (world-locked) ---
    // Once the screen exists it is submitted on every frame, including the
    // XR frames the pump closes without a game frame (72 Hz display, 60 Hz
    // game): the swapchain keeps its last image, and a frame without the
    // layer is a visible flicker.
#ifdef GEVR_XR_PC
    g_dumpMenuSwapchains = false;   // after the menus' and the scopes' images (the eye dump's)
#endif
    const bool submitScreen = g_screenVisible && g_screenPlaced && g_screenSwapchain != XR_NULL_HANDLE;
    g_screenPending = false;
    XrCompositionLayerQuad screenLayer = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerCylinderKHR screenCyl = {XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
    const bool screenCurved = vr_screen_curved();
    if (submitScreen) {
        screenLayer.layerFlags    = 0; // opaque
        screenLayer.space         = g_vrState.playSpace;
        screenLayer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        screenLayer.subImage.swapchain        = g_screenSwapchain;
        screenLayer.subImage.imageArrayIndex  = 0;
        // the whole image (the picture stretched over it on PC VR); the size below keeps the picture's shape
        screenLayer.subImage.imageRect.offset = {0, 0};
        screenLayer.subImage.imageRect.extent = {(int32_t)g_screenCapW, (int32_t)g_screenCapH};
        screenLayer.pose = g_screenPose;
        const float width = vr_screen_shown_width();
        screenLayer.size = { width, width * (float)g_screenH / (float)g_screenW };

        if (screenCurved) {
            // The same view angle as an arc around a centre VrScreenDistance
            // back toward the viewer; the cylinder shows its inside, centred
            // on its pose's -Z (the direction the flat quad faces away from).
            screenCyl.layerFlags    = 0;
            screenCyl.space         = g_vrState.playSpace;
            screenCyl.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            screenCyl.subImage      = screenLayer.subImage;
            // the arc's centre: VrScreenDistance behind the quad's pose along
            // its +Z (for the room screen, sin/cos of its yaw)
            screenCyl.pose = screenLayer.pose;
            float arcR, arcAngle;
            vr_screen_arc(&arcR, &arcAngle);
            {
                float cx = 0.0f, cyy = 0.0f, cz = arcR;
                const XrQuaternionf& sq = screenLayer.pose.orientation;
                rotvec(&cx, &cyy, &cz, sq.w, sq.x, sq.y, sq.z);
                screenCyl.pose.position.x += cx;
                screenCyl.pose.position.y += cyy;
                screenCyl.pose.position.z += cz;
            }
            screenCyl.radius       = arcR;
            screenCyl.centralAngle = arcAngle;
            screenCyl.aspectRatio  = (float)g_screenW / (float)g_screenH;
        }
    }

    // SteamVR: the in-game quads as a projection layer of their own (vr_hud_layer_render)
    const bool shownMenuL = submitMenuL, shownMenuR = submitMenuR, shownMenuH = submitMenuH;   // the PC mirror's
    std::array<XrCompositionLayerProjectionView, 2> hudViews;
    XrCompositionLayerProjection hudLayer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    bool submitHud = false;
    if (gActiveRuntime == XrRuntimeType::SteamVR) {
        VrHudQuad hud[8];
        int n = 0;
        const int32_t mw = (int32_t)g_menuSwapchainWidth, mh = (int32_t)g_menuSwapchainHeight;
        auto add = [&](bool on, const XrCompositionLayerQuad &l, GLuint tex, int32_t w, int32_t h, bool round) {
            if (on && tex != 0 && n < 8) hud[n++] = { l, tex, w, h, round };
        };
        add(submitMenuL, menuLayerL, gfx_opengl_get_vr_menu_texture(), mw, mh, false);
        add(submitMenuR, menuLayerR, gfx_opengl_get_vr_menu_texture_R(), mw, mh, false);
        add(submitAmmoL, menuLayerAmmoL, gfx_opengl_get_vr_menu_texture_R(), mw, mh, false);
        add(submitMenuH, menuLayerH, gfx_opengl_get_vr_menu_texture_H(), mw, mh, false);
        add(submitMenuP, menuLayerP, gfx_opengl_get_vr_menu_texture_P(), mw, mh, false);
        for (int hand = 0; hand < 2; hand++) {
            add(submitScope[hand], scopeLayer[hand], gfx_vr_scope_texture(hand), GEVR_SCOPE_RES, GEVR_SCOPE_RES, true);
        }
        if (n > 0 && vr_hud_layer_render(g_frameViews, frameState.predictedDisplayTime, hud, n)) {
            submitMenuL = submitMenuR = submitAmmoL = submitMenuH = submitMenuP = false;
            submitScope[0] = submitScope[1] = false;
            for (int eye = 0; eye < 2; ++eye) {
                hudViews[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
                hudViews[eye].pose = g_frameViews[eye].pose;
                hudViews[eye].fov = g_frameViews[eye].fov;
                hudViews[eye].subImage.swapchain = g_hudLayerSwapchain;
                hudViews[eye].subImage.imageArrayIndex = eye;
                hudViews[eye].subImage.imageRect.offset = {0, 0};
                hudViews[eye].subImage.imageRect.extent = {g_hudLayerW, g_hudLayerH};
            }
            hudLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            hudLayer.space = g_vrState.playSpace;
            hudLayer.viewCount = 2;
            hudLayer.views = hudViews.data();
            submitHud = true;
        }
    }

    // --- Layer submission ---
    // With the virtual screen up, the screen goes first and the eye buffers
    // (cleared transparent, holding only the laser pointer) over it, so the
    // beam and its spot show in front of the screen; otherwise the eye
    // buffers are the scene.
    // If passthrough is active behind the screen, the passthrough layer is placed
    // at the very bottom (first layer).
    int numLayers = 0;
    const XrCompositionLayerBaseHeader* layers[20];   // passthrough, screen, eyes, five menus, two scopes, overlay, pointer, beam, spot, hud, room to spare

    const bool isScreenOnVoid = vr_screen_on_void();
    const bool mrPassthrough = vr_mr_wants_passthrough() != 0;
    const bool usePassthrough = (mrPassthrough || (VrScreenPassthrough && isScreenOnVoid))
                                && g_passthroughSupported && (g_passthroughLayer != XR_NULL_HANDLE);
    const bool useAlphaBlendEnv = (mrPassthrough || (VrScreenPassthrough && isScreenOnVoid)) && !usePassthrough
                                  && vr_mr_backend() == GEVR_MR_BACKEND_ALPHA_BLEND;
    vr_passthrough_set_active(usePassthrough);
    vr_boundary_tick(usePassthrough && g_passthroughRunning && vr_mr_house_round());
    gevrHouseFadeNoDepth = vr_mr_house_round();

    XrCompositionLayerPassthroughFB passLayer{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB};
    if (usePassthrough) {
        passLayer.flags = 0;
        passLayer.space = XR_NULL_HANDLE;
        passLayer.layerHandle = g_passthroughLayer;
        layers[numLayers++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&passLayer);
    }

    // The pause panel over the stereo game goes over the game's eye buffers,
    // and the laser's own eye buffers over it (vr_pointer_layer_render).
    const bool screenAsOverlay = submitScreen && vr_screen_over_stereo();
    std::array<XrCompositionLayerProjectionView, 2> ptrViews;
    XrCompositionLayerProjection ptrLayer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    const bool submitPointer = screenAsOverlay && vr_pointer_layer_render(g_frameViews);
    if (submitPointer) {
        for (int eye = 0; eye < 2; ++eye) {
            ptrViews[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
            ptrViews[eye].pose = g_frameViews[eye].pose;
            ptrViews[eye].fov = g_frameViews[eye].fov;
            ptrViews[eye].subImage.swapchain = g_ptrLayerSwapchain;
            ptrViews[eye].subImage.imageArrayIndex = eye;
            ptrViews[eye].subImage.imageRect.offset = {0, 0};
            ptrViews[eye].subImage.imageRect.extent = {g_ptrLayerW, g_ptrLayerH};
        }
        ptrLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        ptrLayer.space = g_vrState.playSpace;
        ptrLayer.viewCount = 2;
        ptrLayer.views = ptrViews.data();
    }
    /*
     * SteamVR: every quad in the same place in the list, every frame. It
     * showed a layer with the picture of whatever had been in its place in
     * the list before (a scope lens with the weapon wheel's picture until the
     * wheel first opened, the screen upside down or cut off until a grip or a
     * recenter), though the game's own images were right (the eye dump: the
     * scope's swapchain held the scope's view). The menus come and go from
     * frame to frame (submitted when redrawn), so a layer missing this frame
     * goes in as its last copy, a speck behind the head. Other runtimes get
     * the list as before.
     */
    const bool stableSlots = gActiveRuntime == XrRuntimeType::SteamVR;
    enum { SLOT_SCREEN, SLOT_L, SLOT_R, SLOT_AMMO_L, SLOT_H, SLOT_P, SLOT_SCOPE0, SLOT_SCOPE1, SLOT_BEAM, SLOT_DOT, SLOT_COUNT };
    static XrCompositionLayerQuad s_slotLast[SLOT_COUNT];
    static bool s_slotSeen[SLOT_COUNT];
    static XrCompositionLayerQuad s_slotHidden[SLOT_COUNT];
    auto quadSlot = [&](int slot, bool submit, const XrCompositionLayerQuad *quad,
                        const XrCompositionLayerBaseHeader *shown) {
        if (submit) {
            layers[numLayers++] = shown;
            if (quad) {
                s_slotLast[slot] = *quad;
                s_slotSeen[slot] = true;
            }
        } else if (stableSlots && s_slotSeen[slot]) {
            XrCompositionLayerQuad &h = s_slotHidden[slot];
            h = s_slotLast[slot];
            h.next = nullptr;
            h.space = g_vrState.viewSpace;
            h.pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
            h.pose.position = {0.0f, 0.0f, 50.0f};   // behind the head, facing away
            h.size = {0.001f, 0.001f};
            layers[numLayers++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&h);
        }
    };
    if (submitScreen && !screenAsOverlay) {
        quadSlot(SLOT_SCREEN, true, screenCurved ? nullptr : &screenLayer,
                 screenCurved ? reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screenCyl)
                              : reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screenLayer));
        layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    } else {
        quadSlot(SLOT_SCREEN, false, nullptr, nullptr);
        if (isScreenOnVoid || vr_mr_needs_transparent_eye())
            layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    }
    layers[numLayers++] = reinterpret_cast<const XrCompositionLayerBaseHeader *>(&layer);

    quadSlot(SLOT_L, submitMenuL, &menuLayerL, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayerL));
    quadSlot(SLOT_R, submitMenuR, &menuLayerR, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayerR));
    quadSlot(SLOT_AMMO_L, submitAmmoL, &menuLayerAmmoL, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayerAmmoL));
    quadSlot(SLOT_H, submitMenuH, &menuLayerH, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayerH));
    quadSlot(SLOT_P, submitMenuP, &menuLayerP, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayerP));
    for (int hand = 0; hand < 2; hand++) {
        quadSlot(SLOT_SCOPE0 + hand, submitScope[hand], &scopeLayer[hand],
                 reinterpret_cast<const XrCompositionLayerBaseHeader*>(&scopeLayer[hand]));
    }

#ifndef ANDROID // if PC
    // for miroir PC
    g_lastMenuLayerL   = menuLayerL;
    g_lastMenuLayerR   = menuLayerR;
    g_lastMenuLayerH   = menuLayerH;
    g_lastSubmitMenuL  = shownMenuL;
    g_lastSubmitMenuR  = shownMenuR;
    g_lastSubmitMenuH  = shownMenuH;
    g_lastViews        = views;
#endif

    XrFrameEndInfo endInfo = {XR_TYPE_FRAME_END_INFO};
    endInfo.displayTime          = frameState.predictedDisplayTime;
    endInfo.environmentBlendMode = useAlphaBlendEnv
        ? XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND
        : XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    if (screenAsOverlay) {
        layers[numLayers++] = screenCurved
            ? reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screenCyl)
            : reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screenLayer);
    }
    if (submitPointer) {
        layers[numLayers++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&ptrLayer);
    }
    // SteamVR: the beam and its spot over everything, the screen included (vr_beam_as_quad)
    XrCompositionLayerQuad beamLayer, dotLayer;
    if (gActiveRuntime == XrRuntimeType::SteamVR) {
        const bool submitBeam = submitScreen && vr_beam_quad(&beamLayer);
        quadSlot(SLOT_BEAM, submitBeam, &beamLayer, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&beamLayer));
        const bool submitDot = submitBeam && vr_dot_quad(&dotLayer);
        quadSlot(SLOT_DOT, submitDot, &dotLayer, reinterpret_cast<const XrCompositionLayerBaseHeader*>(&dotLayer));
    }
    // last, so the quads keep their places in the list (the stable slots above)
    if (submitHud) {
        layers[numLayers++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&hudLayer);
    }
    endInfo.layerCount           = numLayers;
    endInfo.layers               = layers;

    gevrFrameTimingAdd(GEVR_TIME_LAYERS, layerTimingStart);
    const uint64_t timingStart = gevrFrameTimingNow();
    XrResult re = xrEndFrame(g_vrState.session, &endInfo);
    gevrFrameTimingAdd(GEVR_TIME_SUBMIT, timingStart);
    gevrFrameTimingSubmit(gevrFrameTimingNow(), XR_SUCCEEDED(re));
    gevrXrMetricsPoll(XR_SUCCEEDED(re) && g_frameState.shouldRender);
    if (XR_SUCCEEDED(re)) vr_stats_xr_frame();
    if (XR_FAILED(re))
        LOGE("xrEndFrame failed %d", (int)re);

}



// ============================================================================
// EVENTS - Session State Management
// ============================================================================

extern "C" void vr_poll_events(void)
{
    if (!g_vrState.instance) return;

    while (true) {
        XrEventDataBuffer event;
        std::memset(&event, 0, sizeof(event));
        event.type = XR_TYPE_EVENT_DATA_BUFFER;

        XrResult r = xrPollEvent(g_vrState.instance, &event);
        if (r == XR_EVENT_UNAVAILABLE) break;
        if (XR_FAILED(r)) {
            LOGE("xrPollEvent failed: %d", (int)r);
            break;
        }

        const XrEventDataBaseHeader* baseEvent = (const XrEventDataBaseHeader*)&event;

        switch (baseEvent->type) {
            case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: {
                const XrEventDataSessionStateChanged* ssEvent =
                        (const XrEventDataSessionStateChanged*)baseEvent;
                if (ssEvent->session != g_vrState.session) break;
                LOGI("Session state changed: %d", (int)ssEvent->state);
#if !defined(ANDROID) && !defined(GEVR_VISIONOS)
                // PC VR: the crash-report foreground marker follows the headset's
                // focus, as the Quest's onResume/onPause (MainActivity) and
                // Klepton's below. Out of focus (the runtime's menu, the headset
                // off) a run ended from outside is no crash (report 33ea72b8: the
                // launcher left over Virtual Desktop, VISIBLE, then gone). A real
                // crash still writes its own record (pcCrashRecord).
                {
                    const bool focused = ssEvent->state == XR_SESSION_STATE_FOCUSED;
                    if (focused != g_sessionFocused) pcReportForeground(focused ? 1 : 0);
                }
#endif
                g_sessionFocused = ssEvent->state == XR_SESSION_STATE_FOCUSED;
                if (!g_sessionFocused) gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
#if defined(ANDROID) && defined(GEVR_NATIVE_SERVICES)
                // No MainActivity (Klepton on Vision Pro): the session stands in for
                // onResume/onPause's crash-report foreground marker (pc_reports.cpp), so
                // a player closing the app is not offered a crash on the next start.
                if (!gevrAndroidJava) {
                    if (ssEvent->state == XR_SESSION_STATE_FOCUSED) pcReportForeground(1);
                    else if (ssEvent->state == XR_SESSION_STATE_STOPPING || ssEvent->state == XR_SESSION_STATE_EXITING
                             || ssEvent->state == XR_SESSION_STATE_LOSS_PENDING) pcReportForeground(0);
                }
#endif

                switch (ssEvent->state) {
                    case XR_SESSION_STATE_READY:
                        if (!g_vrState.sessionRunning) {
                            XrSessionBeginInfo begin{ XR_TYPE_SESSION_BEGIN_INFO };
                            begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                            XrResult br = xrBeginSession(g_vrState.session, &begin);
                            if (br == XR_SUCCESS) {
                                g_vrState.sessionRunning = true;
                                LOGI("Session begun");
                                vr_request_refresh_rate();
                                vr_request_cpu_level();
                            }
                        }
                        break;
                    case XR_SESSION_STATE_STOPPING:
                        if (g_vrState.sessionRunning) {
                            xrEndSession(g_vrState.session);
                            g_vrState.sessionRunning = false;
                            LOGI("Session ended");
                        }
                        break;
                    case XR_SESSION_STATE_EXITING:
                    case XR_SESSION_STATE_LOSS_PENDING:
                        g_vrState.sessionRunning = false;
                        LOGI("Session exiting/loss pending");
#if !defined(ANDROID) && !defined(GEVR_VISIONOS)
                        // PC VR: the runtime is closing the game (quit from the
                        // SteamVR dashboard, or the runtime itself going away). Quit
                        // as the mirror window's close does: exit() runs the atexit
                        // that clears the crash marker. Waiting with no session got
                        // the process ended by the runtime and offered a crash on
                        // the next start (report fa49c715).
                        LOGI("Session exiting: the runtime closed the game; quitting");
                        exit(0);
#endif
                        break;
                    case XR_SESSION_STATE_VISIBLE:
                    default: break;
                }
                break;
            }
            case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
                g_vrState.sessionRunning = false;
                LOGI("Instance loss pending");
                break;
            case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING: {
                const auto* change = reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event);
                // Existing reference-space handles follow the runtime's new origin.
                // Re-place the cinema screen only after views use that origin;
                // poses located before changeTime are still in the old space.
                if (change->session == g_vrState.session &&
                    (change->referenceSpaceType == gPlaySpaceType ||
                     (gPlaySpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT &&
                      change->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL))) {
                    g_screenRecenterTimes.push_back(change->changeTime);
                    LOGI("screen: reference change queued type=%d time=%lld",
                        (int)change->referenceSpaceType, (long long)change->changeTime);
                    g_housePlayMoves.push_back({ change->changeTime, change->poseInPreviousSpace, change->poseValid != XR_FALSE,
                                                 change->referenceSpaceType != gPlaySpaceType });
                }
                break;
            }
            default:
                vr_scene_on_event(baseEvent);
                break;
        }
    }
}

// ============================================================================
// INITIALIZATION - Complete VR Setup Pipeline
// ============================================================================

#ifdef ANDROID
extern "C" bool openxr_initialize_vr(JavaVM* vm, jobject activity, ANativeWindow* window)
{
    LOGI("========== OPENXR INIT (Android) START ==========");
    g_vrState = VRState{};
    g_sessionRefreshPreference = 0.0f;
    g_refreshRatesEnumerated = false;
    g_supportedRefreshRates.clear();

    auto extensions = vr_enumerate_extensions();
    if (extensions.size() < 2) {
        LOGE("Missing required extensions");
        return false;
    }

    if (!vr_create_instance(vm, activity, extensions)) return false;
    if (!vr_get_system()) return false;
    if (!vr_capture_egl_context()) return false;
    if (!vr_verify_graphics_requirements()) return false;
    if (!vr_configure_resolution()) return false;
    if (!vr_create_session()) return false;
    gevrXrMetricsInit(g_vrState.instance,g_vrState.session);
    vr_setup_color_space();
    vr_passthrough_create();
    if (!vr_init_controllers()) return false;
    if (!vr_create_play_space()) return false;
    if (!vr_create_view_space()) return false;
    if (!vr_create_swapchains()) return false;
    if (!vr_create_eye_fbos()) return false;
    vr_spacewarp_create();

    // Swapchain dedicated to the menu quad panel
    if (!vr_create_menu_swapchain()) {
        vr_log("vr_create_menu_swapchain failed (non-fatal, menu quad disabled)");
        vr_destroy_menu_swapchains();
    // non-fatal: continue without the panel
    }

    LOGI("========== OPENXR INIT (Android) COMPLETE ==========");
    return true;
}
#else


extern "C" bool vrWaitForRuntime(int waitSeconds) {
    return vrEnsureDefaultRuntimeRunning();
}


static bool openxrInitializeVRwindowsInternal(void) {
    auto extensions = vr_enumerate_extensions();
    if (extensions.empty())              return false;
    if (!vr_create_instance(extensions)) return false;
    if (!vr_get_system())                  return false;
#ifdef GEVR_VISIONOS
    if (!vr_capture_egl_context())         return false;
#endif
    if (!vr_configure_resolution())        return false;
    if (!vr_verify_graphics_requirements()) return false;
    if (!vr_create_session())              return false;
    vr_setup_color_space();
    vr_passthrough_create();
    if (!vr_init_controllers()) return false;
    if (!vr_create_play_space())            return false;
    if (!vr_create_view_space())            return false;
    if (!vr_create_swapchains())           return false;
    if (!vr_create_eye_fbos())              return false;
    vr_spacewarp_create();

    // Swapchain dedicated to the menu quad panel
    if (!vr_create_menu_swapchain()) {
        LOGE("vr_create_menu_swapchain failed (non-fatal, menu quad disabled)");
        vr_destroy_menu_swapchains();
     // non-fatal: continue without the panel
    }

    return true;
}

extern "C" bool openxr_initialize_vr_windows(void) {
    LOGI("========== OPENXR INIT (Windows) START ==========");
    g_vrState = VRState{};
    g_sessionRefreshPreference = 0.0f;
    g_refreshRatesEnumerated = false;
    g_supportedRefreshRates.clear();

    if (!openxrInitializeVRwindowsInternal()) {
        LOGE("OpenXR init failed, cleanup...");
        return false;
    }

    LOGI("========== OPENXR INIT (Windows) COMPLETE ==========");
    return true;
}

#endif

// ============================================================================
// LIFECYCLE - Entry Point
// ============================================================================

extern "C" void vr_initialize()
{
#ifdef ANDROID
    if (!g_vrInitialized) vr_android_context_from_sdl();
    if (g_vrInitialized || !g_activity || !g_window) return;

    EGLDisplay display = eglGetCurrentDisplay();
    EGLContext context  = eglGetCurrentContext();
    if (display == EGL_NO_DISPLAY || context == EGL_NO_CONTEXT) {
        LOGE("No OpenGL context available");
        return;
    }

    LOGI("Initializing from OpenGL thread (Android)");
    const bool initialized = openxr_initialize_vr(g_vm, g_activity, g_window);
#else
    if (g_vrInitialized) return;

    LOGI("Initializing VR (Windows)");
    const bool initialized = openxr_initialize_vr_windows();
#endif

    if (!initialized) {
        LOGE("vr_initialize: Failed to initialize OpenXR");
        const int width = g_internalRenderWidth, height = g_internalRenderHeight;
        const bool refused = g_eyeFboRefused;
        const unsigned status = (unsigned)g_eyeFboStatus;
        vr_shutdown();
        if (refused) {
            // not the render scale's doing: say what was refused (report 976b1e15)
            sysFatalError("VR could not start: the graphics driver refused the headset's eye image "
                          "(framebuffer status 0x%x at %d x %d). Updating the graphics driver may help. "
                          "Please send a report from the launcher so this can be fixed.",
                          status, width, height);
        } else
        sysFatalError("OpenXR initialization failed at %d x %d (requested scale %.2f). "
                      "Check the VR log and lower Video.VRRenderScale or the external resolution profile.",
                      width, height, RENDER_SCALE);
    }

    g_vrInitialized = true;
    LOGI("VR system ready");

}



// ----------------------------------------------------------------------
// STEREO: Actual horizontal lens offset ratio (NDC offset),
// derived from the asymmetric FOV reported by the OpenXR runtime for this eye.
// Replaces any fixed constant used to expand the scissor box.
// ----------------------------------------------------------------------
float vr_get_horizontal_fov_offset_ratio(int eye) {
    if (!g_vrInitialized || eye < 0 || eye > 1) return 0.0f;

    XrFovf& fov = g_frameViews[eye].fov;
    const float tanLeft  = std::tan(fov.angleLeft);
    const float tanRight = std::tan(fov.angleRight);
    const float denom = tanRight - tanLeft;
    if (std::fabs(denom) < 0.0001f) return 0.0f;

    // Fraction [-1, 1] indicating the optical center offset relative
    // to the geometric center of the image (0 = symmetric FOV)
    return (tanRight + tanLeft) / denom;
}

struct VrEyeFovTan {
    float tanLeft, tanRight, tanCenter, tanHalfWidth;
};

// Helper to compute the tangent of FOV angles for a given eye
VrEyeFovTan vr_get_eye_fov_tan(int eye) {
    XrFovf& fov = g_frameViews[eye].fov;
    VrEyeFovTan out;
    out.tanLeft  = tanf(fov.angleLeft);
    out.tanRight = tanf(fov.angleRight);
    out.tanCenter    = (out.tanLeft + out.tanRight) * 0.5f;
    out.tanHalfWidth = (out.tanRight - out.tanLeft) * 0.5f;
    return out;
}

extern float s_eye_offsets[8];

// -----------------------------------------------------------------------
// STEREO: Asymmetric projection from XrFovf angles
// -----------------------------------------------------------------------
int shaders_build_xr_projection(
        float tanLeft, float tanRight,
        float tanUp, float tanDown,
        float znear, float zfar,
        float outP[16])
{
    if (!outP) return 0;

    float rw = 1.0f / (tanRight - tanLeft);
    float rh = 1.0f / (tanUp - tanDown);
    float rz = 1.0f / (znear - zfar);

    // Reset to 0
    memset(outP, 0, 16 * sizeof(float));

    // DIRECT generation in N64 Row-Major format (transposed from OpenGL)
    outP[0 * 4 + 0] = 2.0f * rw;                    // P_n64[0][0]
    outP[1 * 4 + 1] = 2.0f * rh;                    // P_n64[1][1]

    outP[2 * 4 + 0] = (tanRight + tanLeft) * rw;    // P_n64[2][0] — offset X
    outP[2 * 4 + 1] = (tanUp + tanDown) * rh;       // P_n64[2][1] — offset Y
    outP[2 * 4 + 2] = (znear + zfar) * rz;          // P_n64[2][2] — scale Z
    outP[2 * 4 + 3] = -1.0f;                        // P_n64[2][3] — w_clip = -z

    outP[3 * 4 + 2] = 2.0f * znear * zfar * rz;     // P_n64[3][2] — offset Z

    g_camZNear = znear;
    g_camZFar = zfar;
    return 1;
}

// -----------------------------------------------------------------------
// STEREO: View matrix from XrPosef (position + quaternion)
// -----------------------------------------------------------------------
int shaders_build_xr_view(
        float px, float py, float pz,          // XrVector3f position
        float qx, float qy, float qz, float qw,// XrQuaternionf orientation
        float outV[16])
{
    if (!outV) return 0;

    // Convert the quaternion into a 3x3 rotation matrix
    float x2 = qx*qx, y2 = qy*qy, z2 = qz*qz;
    float xy = qx*qy, xz = qx*qz, yz = qy*qz;
    float wx = qw*qx, wy = qw*qy, wz = qw*qz;

    // Camera axes (row-major first, then transpose for the View matrix)
    float rx = 1 - 2*(y2+z2),  ux = 2*(xy-wz), fx = 2*(xz+wy);
    float ry = 2*(xy+wz),      uy = 1 - 2*(x2+z2), fy = 2*(yz-wx);
    float rz = 2*(xz-wy),      uz = 2*(yz+wx), fz = 1 - 2*(x2+y2);

    // Translations: -dot(axis, position)
    float tx = -(rx*px + ry*py + rz*pz);
    float ty = -(ux*px + uy*py + uz*pz);
    float tz = -(fx*px + fy*py + fz*pz);

    // Col-major for OpenGL
    outV[0]=rx; outV[1]=ry; outV[2]=rz; outV[3]=tx;
    outV[4]=ux; outV[5]=uy; outV[6]=uz; outV[7]=ty;
    outV[8]=fx; outV[9]=fy; outV[10]=fz;outV[11]=tz;
    outV[12]=0; outV[13]=0; outV[14]=0; outV[15]=1;
    return 1;
}

// ============================================================================
// FRAME LIFECYCLE - Begin Frame & Update Poses
// ============================================================================

// Sleep out the remainder of a nominal frame interval.
//
// xrWaitFrame below is the ONLY thing pacing the game's tick: the desktop mirror forces
// swap interval 0 every frame and Video.FramerateLimit defaults to 0, so nothing else
// throttles it. If the session dies and we just return early, mainTick free-runs -- it
// pegs a core and floods the GPU queue, which starves the desktop compositor and any
// streaming runtime alongside it. That is a whole-machine hang, not just a dead game.
static void vr_idle_pace()
{
    static uint64_t sLastTick = 0;

    const uint64_t freq = SDL_GetPerformanceFrequency();
    const uint64_t now  = SDL_GetPerformanceCounter();

    if (sLastTick != 0 && freq != 0) {
        const double elapsedMs = (double)(now - sLastTick) * 1000.0 / (double)freq;
        const double targetMs  = 1000.0 / 72.0;
        if (elapsedMs < targetMs) {
            SDL_Delay((Uint32)(targetMs - elapsedMs));
        }
    }

    sLastTick = SDL_GetPerformanceCounter();
}

extern "C" bool vr_begin_frame_and_update_poses()
{
    const bool early = g_posesEarly;   // vr_prepare_next_frame located this frame's poses
    g_posesEarly = false;
    if (!g_vrState.sessionRunning || g_vrState.session == XR_NULL_HANDLE) {
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
        gevrFrameTimingEnable(0);
        vr_idle_pace();
        return false;
    }

#ifdef ANDROID
    gevrFrameTimingTracePoll("/sdcard/Android/data/com.gevr.port/files/gevr_profile.txt");
#endif
    gevrFrameTimingEnable(VrShowStats || gevrFrameTimingTracing());
    uint64_t timingStart = gevrFrameTimingNow();
    gevrFrameTimingBegin(timingStart);
    XrFrameWaitInfo waitInfo{ XR_TYPE_FRAME_WAIT_INFO };
    g_frameState = { XR_TYPE_FRAME_STATE };
    XrResult r = xrWaitFrame(g_vrState.session, &waitInfo, &g_frameState);
    gevrFrameTimingAdd(GEVR_TIME_WAIT, timingStart);
    gevrFrameTimingPredicted(g_frameState.predictedDisplayTime, g_frameState.predictedDisplayPeriod);
    if (XR_FAILED(r)) {
        LOGE("xrWaitFrame failed: %d", (int)r);
        gevrFrameTimingSubmit(0, 0);
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
        return false;
    }


    XrFrameBeginInfo beginInfo{ XR_TYPE_FRAME_BEGIN_INFO };
    timingStart = gevrFrameTimingNow();
    r = xrBeginFrame(g_vrState.session, &beginInfo);
    gevrFrameTimingAdd(GEVR_TIME_BEGIN, timingStart);
    if (XR_FAILED(r)) {
        LOGE("xrBeginFrame failed: %d", (int)r);
        gevrFrameTimingSubmit(0, 0);
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
        return false;
    }

    g_frameStarted = true;

    if (!g_frameState.shouldRender) {
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
        vr_end_empty_frame(g_frameState.predictedDisplayTime);
        g_frameStarted = false;
        return false;
    }
    g_lastWaitDisplayTime = g_frameState.predictedDisplayTime;

    /* A game frame whose tick ran before this wait (vr_prepare_next_frame)
     * keeps the poses located for it: the camera the game built, its hands and
     * the views submitted then agree, and the compositor's timewarp turns the
     * head from those views to the displayed pose. */
    const bool relocate = g_posesRelocate;
    g_posesRelocate = false;
    const bool sameTime = early && std::llabs((long long)(g_frameState.predictedDisplayTime - g_posesEarlyTime)) <
                                       (long long)(g_frameState.predictedDisplayPeriod / 4);
    if (sameTime && !relocate) {
        return true;
    }
    if (early && !sameTime) g_posesEarlyMissed++;
    if (!vr_locate_frame_poses(g_frameState.predictedDisplayTime, false)) {
        vr_end_empty_frame(g_frameState.predictedDisplayTime);
        g_frameStarted = false;
        return false;
    }
    return true;
}

/*
 * The frame pump's early game tick: the next frame's head, views and
 * controllers, located for its display time (the last frame's plus one
 * period) before its xrWaitFrame, so the game's tick and display-list build
 * run in the time the pump would otherwise spend waiting. xrLocate* take any
 * display time; xrSyncActions needs no open frame. 0: take the ordinary path.
 */
// The headset test for a recenter (adb cannot hold the Meta button): data/gevr_recenter.txt
// "yaw x z [event]" moves the play space as a recenter does, its new origin at that pose
// (degrees, metres) in the old one, by making the play space again there; "event" also queues
// the runtime's event for it, as the specification has it. Read every 2 s, removed once read.
// It logs the head in the house and the game camera's look before and a second after: the
// same spot and the same heading while the headset keeps still, whatever the play space did.
extern "C" void gevrHouseLevelFromPlay(const float play[3], float house[3]);   // gevr_house_level.c
extern "C" void gevrVoiceListenerBasis(float forward[3], float up[3]);         // bondview2.c: the camera's
static void vr_recenter_test_head(const char* when)
{
    const float play[3] = { (g_frameViews[0].pose.position.x + g_frameViews[1].pose.position.x) * 0.5f,
                            (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f,
                            (g_frameViews[0].pose.position.z + g_frameViews[1].pose.position.z) * 0.5f };
    float house[3];
    gevrHouseLevelFromPlay(play, house);
    float look[3], up[3];
    gevrVoiceListenerBasis(look, up);
    LOGI("house: recenter test %s: head in the play space %.3f %.3f %.3f, in the house %.3f %.3f %.3f; the camera looks %.3f %.3f %.3f",
         when, play[0], play[1], play[2], house[0], house[1], house[2], look[0], look[1], look[2]);
}
static void vr_recenter_test_hook(XrTime t)
{
    static int s_frames = 0, s_reportIn = 0;
    static float s_yaw = 0.0f, s_pos[3] = { 0.0f, 0.0f, 0.0f };   // the test's moves so far, in the natural space
    if (s_reportIn > 0 && --s_reportIn == 0) vr_recenter_test_head("after");
    if (++s_frames < 144) return;
    s_frames = 0;
    FILE* f = gevrControlOpen("gevr_recenter.txt", "rb");
    if (!f) return;
    char line[96] = { 0 };
    const size_t n = std::fread(line, 1, sizeof(line) - 1, f);
    std::fclose(f);
    std::remove("gevr_recenter.txt");
    line[n] = 0;
    float yaw = 0.0f, x = 0.0f, z = 0.0f;
    char word[16] = { 0 };
    if (std::sscanf(line, "%f %f %f %15s", &yaw, &x, &z, word) < 3) {
        LOGE("house: gevr_recenter.txt wants \"yaw x z [event]\"");
        return;
    }
    vr_recenter_test_head("before");
    const XrVector3f step = RotateVectorY({ x, 0.0f, z }, s_yaw);
    s_pos[0] += step.x;
    s_pos[2] += step.z;
    s_yaw += yaw;
    XrReferenceSpaceCreateInfo info{ XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    info.referenceSpaceType = gPlaySpaceType;
    info.poseInReferenceSpace.orientation = YawToQuaternion(s_yaw);
    info.poseInReferenceSpace.position = { s_pos[0], s_pos[1], s_pos[2] };
    XrSpace moved = XR_NULL_HANDLE;
    const XrResult r = xrCreateReferenceSpace(g_vrState.session, &info, &moved);
    if (XR_FAILED(r)) {
        LOGE("house: recenter test: the moved play space could not be made (%d)", (int)r);
        return;
    }
    // the old space is left as it is: this frame's layers may still name it (a test's leak)
    g_vrState.playSpace = moved;
    if (std::strcmp(word, "event") == 0) {
        XrPosef pose{};
        pose.orientation = YawToQuaternion(yaw);
        pose.position = { x, 0.0f, z };
        g_housePlayMoves.push_back({ t, pose, true, false });
        g_screenRecenterTimes.push_back(t);
    }
    LOGI("house: recenter test: the play space moved %.2f 0 %.2f m and turned %.1f deg%s",
         x, z, yaw, word[0] ? " (with its event)" : " (no event)");
    s_reportIn = 72;
}

extern "C" int vr_prepare_next_frame(void)
{
    g_posesEarly = false;
    if (!g_vrState.sessionRunning || g_vrState.session == XR_NULL_HANDLE || g_frameStarted ||
        g_lastWaitDisplayTime == 0 || g_frameState.predictedDisplayPeriod <= 0) {
        return 0;
    }
    const XrTime t = g_lastWaitDisplayTime + g_frameState.predictedDisplayPeriod;
    g_frameState.predictedDisplayTime = t;
    g_frameState.shouldRender = XR_TRUE;
    if (!vr_locate_frame_poses(t, true)) {
        return 0;
    }
    g_posesEarly = true;
    g_posesEarlyTime = t;
    return 1;
}

/* gfx_pc.cpp: the early tick's eye pass was kept for the replay, which corrects the
 * head, hands and body from the poses its draws were made with to the frame's own,
 * as for every frame between game frames: locate them again at the begin. */
extern "C" void vr_relocate_on_begin(void)
{
    g_posesRelocate = true;
}

/* The pump found the game drew nothing on its early poses: no frame began. */
extern "C" void vr_cancel_next_frame(void)
{
    g_posesEarly = false;
}

extern "C" long long vr_display_period_ns(void)
{
    return (long long)g_frameState.predictedDisplayPeriod;
}

extern "C" int vr_eyes_hold_stereo(void)
{
    return g_eyesHoldStereo ? 1 : 0;
}

extern "C" unsigned vr_early_poses_missed(void)
{
    return g_posesEarlyMissed;
}

/* The views, head and controllers for display time t (the frame just begun,
 * or the next one before its wait). outside: between XR frames. */
static bool vr_locate_frame_poses(XrTime t, bool outside)
{
    uint64_t timingStart = gevrFrameTimingNow();
    // Located aside and kept only when the head is known: a locate without a position (the
    // headset put back on, tracking lost a moment) wrote its blank poses into the views, and
    // whatever read them next - the screen placed when the pause opens (vr_screen_recenter) -
    // took the play space's origin for the head (owner 2026-12-09, Your House: the pause after
    // he died came up where he had stood at the start, not in front of him).
    std::array<XrView, 2> located = { XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW} };

    XrViewLocateInfo viewLocate{ XR_TYPE_VIEW_LOCATE_INFO };
    viewLocate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    viewLocate.displayTime           = t;
    viewLocate.space                 = g_vrState.playSpace;

    XrViewState viewState{ XR_TYPE_VIEW_STATE };
    uint32_t viewCount = 2;
    g_viewsLocates++;
    XrResult r = xrLocateViews(g_vrState.session, &viewLocate, &viewState, 2, &viewCount, located.data());
    if (XR_FAILED(r) || viewCount < 2) {
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TRACKING);
        LOGE("xrLocateViews failed: %d", (int)r);
        return false;
    }

    const XrViewStateFlags needed = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if ((viewState.viewStateFlags & needed) != needed) {
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TRACKING);
        LOGE("viewStateFlags missing position/orientation");
        return false;
    }
    g_frameViews = located;
    g_viewsLocatedAt = g_viewsLocates;

    {
        const float lp[3] = { g_frameViews[0].pose.position.x, g_frameViews[0].pose.position.y, g_frameViews[0].pose.position.z };
        const float lq[4] = { g_frameViews[0].pose.orientation.x, g_frameViews[0].pose.orientation.y, g_frameViews[0].pose.orientation.z, g_frameViews[0].pose.orientation.w };
        const float rp[3] = { g_frameViews[1].pose.position.x, g_frameViews[1].pose.position.y, g_frameViews[1].pose.position.z };
        const float rq[4] = { g_frameViews[1].pose.orientation.x, g_frameViews[1].pose.orientation.y, g_frameViews[1].pose.orientation.z, g_frameViews[1].pose.orientation.w };
        vr_mr_update_head(lp, lq, rp, rq);
        vr_scene_tick(g_frameState.predictedDisplayTime);
    }

    if (g_screenProvisional && g_screenPlaced &&
        (g_frameViews[0].pose.position.y + g_frameViews[1].pose.position.y) * 0.5f >= 0.3f) {
        g_screenProvisional = false;
        g_screenPlaced = false;   // vr_screen_recenter, in front of the head now
        LOGI("screen: the head is up now; placing it again");
    }
    const bool houseAnchored = vr_house_anchor_tick(t);
    for (auto it = g_housePlayMoves.begin(); it != g_housePlayMoves.end();) {
        if (t < it->time) { ++it; continue; }
        if (houseAnchored) {
            // the scan's anchors moved the house already (vr_house_anchor_tick): the event's
            // pose is logged only, to compare
            LOGI("house: the runtime's recenter event (%s, %s) %.2f %.2f %.2f m, %.1f deg; the anchors place the house",
                 it->other ? "LOCAL" : "the play space", it->valid ? "pose valid" : "no pose",
                 it->pose.position.x, it->pose.position.y, it->pose.position.z, GetYawDegreesFromQuaternion(it->pose.orientation));
            it = g_housePlayMoves.erase(it);
            continue;
        }
        long long ownAt[17];
        int nOwn = 0;
        ownAt[nOwn++] = (long long)g_housePlayMovedAt;
        for (const HousePlayMove& m : g_housePlayMoves) if (!m.other && nOwn < 17) ownAt[nOwn++] = (long long)m.time;
        if (!gevrHouseMoveTaken(!it->other, (long long)it->time, ownAt, nOwn)) {
            LOGI("house: LOCAL's move for the same recenter left out (the floor space's moved the house)");
        } else if (it->valid) {
            XrPosef p = it->pose;
            if (it->other) p.position.y = 0.0f;   // LOCAL's height is the head's
            else g_housePlayMovedAt = it->time;
            const float yaw = GetYawDegreesFromQuaternion(p.orientation);
            gevrHousePlaySpaceMoved(yaw, p.position.x, p.position.y, p.position.z);
            LOGI("house: the play space moved %.2f %.2f %.2f m and turned %.1f deg; the house follows the room",
                 p.position.x, p.position.y, p.position.z, yaw);
        } else {
            LOGE("house: the play space moved, but the runtime did not say where; a scanned house is out of line until the next scan");
        }
        it = g_housePlayMoves.erase(it);
    }
    for (auto it = g_screenRecenterTimes.begin(); it != g_screenRecenterTimes.end();) {
        if (t >= *it) {
            g_screenProvisional = false;
            g_screenPlaced = false;
            if (vr_mr_active()) vr_mr_recenter();
            gevrVrLocomotionResetReason(GEVR_LOCO_RESET_RECENTER);
            it = g_screenRecenterTimes.erase(it);
        } else {
            ++it;
        }
    }
    vr_recenter_test_hook(t);

    // Build the symmetric projection used by the original game from the
    // average OpenXR tangent extents.  Using the angular span directly is
    // only correct for a perfectly symmetric frustum, and using the render
    // target dimensions is not guaranteed to match the optical frustum.
    // The per-eye centre offsets are applied later by the multiview shader.
    float tanHalfWidthSum = 0.0f;
    float tanHalfHeightSum = 0.0f;

    for (int eye = 0; eye < 2; eye++) {
        XrFovf& fov = g_frameViews[eye].fov;
        tanHalfWidthSum += (tanf(fov.angleRight) - tanf(fov.angleLeft)) * 0.5f;
        tanHalfHeightSum += (tanf(fov.angleUp) - tanf(fov.angleDown)) * 0.5f;
    }

    const float tanHalfWidth = tanHalfWidthSum * 0.5f;
    const float tanHalfHeight = tanHalfHeightSum * 0.5f;

    if (tanHalfWidth > 0.001f && tanHalfHeight > 0.001f) {
        XrFov = 2.0f * atanf(tanHalfHeight) * (180.0f / 3.14159265f);
        XrAspect = tanHalfWidth / tanHalfHeight;
    }

    static bool projectionLogged = false;
    if (!projectionLogged) {
        for (int eye = 0; eye < 2; eye++) {
            XrFovf& fov = g_frameViews[eye].fov;
            LOGI("OpenXR eye %d FOV radians: left=%.6f right=%.6f up=%.6f down=%.6f",
                 eye, fov.angleLeft, fov.angleRight, fov.angleUp, fov.angleDown);
        }
        LOGI("OpenXR game projection: vertical_fov=%.4f aspect=%.6f",
             XrFov, XrAspect);
        for (int eye = 0; eye < 2; eye++) {
            XrFovf& fov = g_frameViews[eye].fov;
            const float tanLeft = tanf(fov.angleLeft);
            const float tanRight = tanf(fov.angleRight);
            const float tanUp = tanf(fov.angleUp);
            const float tanDown = tanf(fov.angleDown);
            LOGI("OpenXR eye %d projection: scale_x=%.6f center_x=%.6f scale_y=%.6f center_y=%.6f",
                 eye,
                 2.0f / (tanRight - tanLeft),
                 (tanRight + tanLeft) / (tanRight - tanLeft),
                 2.0f / (tanUp - tanDown),
                 (tanUp + tanDown) / (tanUp - tanDown));
        }
        projectionLogged = true;
    }

    for (int eye = 0; eye < 2; eye++) {
        XrFovf&  fov  = g_frameViews[eye].fov;
        const XrPosef& pose = g_frameViews[eye].pose;

        float projMtx[16], viewMtx[16];

        shaders_build_xr_projection(
                tanf(fov.angleLeft),  tanf(fov.angleRight),
                tanf(fov.angleUp),    tanf(fov.angleDown),
                g_camZNear, g_camZFar, projMtx
        );
        shaders_build_xr_view(
                pose.position.x,    pose.position.y,    pose.position.z,
                pose.orientation.x, pose.orientation.y, pose.orientation.z, pose.orientation.w,
                viewMtx
        );

        std::memcpy(g_eyeProjMtx[eye], projMtx, 16 * sizeof(float));
        std::memcpy(g_eyeViewMtx[eye], viewMtx, 16 * sizeof(float));

        VrEyeFovTan fovTan = vr_get_eye_fov_tan(eye);
        float tanFovHalf = fovTan.tanHalfWidth;

        g_eyeTanHalfFov[eye] = tanFovHalf;

    }



    vr_update_head_tracking(t);
    if (!positionValid || !orientationValid)
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_TRACKING);
    else if (s_locomotion.count && std::abs(g_frameState.predictedDisplayPeriod - s_locomotion.period) > 1000)
        gevrVrLocomotionResetReason(GEVR_LOCO_RESET_REFRESH);
    update_vr_controllers(t);
    gevrVrSteadyControllers(t, g_sessionFocused ? 1 : 0);
    controller_pose();
    vr_pointer_update();
    if (!outside) vr_envdepth_frame(t);   /* the frame's own display time: an early one goes back in time */
    if (outside) {
        if (timingStart) gevrFrameTimingOutside(GEVR_TIME_POSES, gevrFrameTimingNow() - timingStart);
    } else {
        gevrFrameTimingAdd(GEVR_TIME_POSES, timingStart);
    }

    return true;
}


// ============================================================================
// STEREO API
// ============================================================================


float* vr_get_eye_proj_mtx(int eye) { return g_eyeProjMtx[eye]; }

// Standard OpenGL-convention combined Proj*View for one eye, in play space.
// Used by anything that draws with plain GLSL (mat4 * vec4) instead of the
// game's own fast3d vertex shader convention — e.g. the pause-menu hub.
extern "C" void vr_get_eye_view_proj_gl(int eye, float outVP[16]) {
    if (eye < 0 || eye > 1) { std::memset(outVP, 0, 16 * sizeof(float)); outVP[0]=outVP[5]=outVP[10]=outVP[15]=1.0f; return; }

    const XrView& view = g_frameViews[eye];

    float proj[16];
    ProjectionFromFov(view.fov, 0.05f, 2000.0f, proj);   // <-- far: 100 -> 2000

    float rot[16];
    QuatToMat4(view.pose.orientation, rot);
    rot[12] = view.pose.position.x;
    rot[13] = view.pose.position.y;
    rot[14] = view.pose.position.z;

    float viewMat[16];
    InvertRigidMat4(rot, viewMat);

    Mat4Mul(proj, viewMat, outVP);
}

extern "C" GLuint vr_get_current_multiview_swapchain_tex() {
#ifndef GEVR_XR_ES
    vr_desktop_ms_resolve();   // a reader wants what is drawn so far
#endif
    return g_currentMultiviewSwapchainTex;
}

// Begin OpenGL rendering for the current eye in multiview.
// Returns false when there is nothing valid to render into, in which case the caller must
// skip the display list rather than submit it against a dead swapchain.
static uint64_t gevrImageAcquiredAt;
bool vr_begin_eye_render()
{
    if (!gfx_get_current_rendering_api()->is_multiview()) return false;
    if (!vr_ensure_swapchain_images()) return false;


    uint64_t timingStart = gevrFrameTimingNow();
    XrSwapchainImageAcquireInfo acquireInfo = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
    if (XR_FAILED(xrAcquireSwapchainImage(g_vrState.swapchains[0], &acquireInfo, &g_acquiredSwapchainImageIndex))) {
        return false;
    }
    g_swapchainImageAcquired = true;
    gevrImageAcquiredAt=gevrFrameTimingNow();
    gevrFrameTimingAdd(GEVR_TIME_ACQUIRE, timingStart);
    timingStart = gevrFrameTimingNow();

    XrSwapchainImageWaitInfo waitInfo = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, nullptr, XR_INFINITE_DURATION };
    xrWaitSwapchainImage(g_vrState.swapchains[0], &waitInfo);
    gevrFrameTimingAdd(GEVR_TIME_IMAGE_WAIT, timingStart);
    timingStart = gevrFrameTimingNow();


    GLuint swapchainTex = g_swapchainImages[0][g_acquiredSwapchainImageIndex].image;
    g_currentMultiviewSwapchainTex = swapchainTex;

    // For menu blur under the Oculus/Meta PC runtime
    if (is_meta_runtime && copy_fbo_menu) {
        gfx_copy_framebuffer(25, 0, 0, 0, true);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, g_multiviewFBO);

    if (!vr_attach_eye_fbo(swapchainTex, false)) {
        vr_shutdown();
        sysFatalError("Could not attach the VR eye framebuffer. Lower the render scale or external resolution profile.");
    }
    if (g_eyeFboCheckAcquired) {
        // start-up could not check the runtime's image before it was acquired (vr_eye_fbo_own_image_completes)
        g_eyeFboCheckAcquired = false;
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        LOGI("Eye framebuffer on the runtime's acquired image: status 0x%x", status);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            vr_shutdown();
            sysFatalError("VR could not start: the graphics driver refused the headset's eye image "
                          "(framebuffer status 0x%x, acquired). Updating the graphics driver may help. "
                          "Please send a report from the launcher so this can be fixed.", (unsigned)status);
        }
    }

    glViewport(0, 0, g_internalRenderWidth, g_internalRenderHeight);
    glScissor(0, 0, g_internalRenderWidth, g_internalRenderHeight);
    // glClear honours the depth write mask: with the last draw of the previous
    // frame leaving it off, the depth buffer was never cleared and every
    // depth-tested draw failed against stale values (GoldenEye's rooms vanished
    // in stereo; the screen target, vr_screen.cpp, already set it). Restore it
    // afterwards so fast3d's cached depth state stays true.
    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glDepthMask(GL_TRUE);
    GLfloat clearCol[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearCol);
    if (vr_screen_on_void() || vr_mr_needs_transparent_eye()) {
        // Transparent clear for virtual-screen overlay or stereo Mixed Reality passthrough.
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    }
    glStencilMask(0xff);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);   // stencil: fast3d decals (0x01)
    glClearColor(clearCol[0], clearCol[1], clearCol[2], clearCol[3]);
    glDepthMask(depthMask);
    gevrFrameTimingAdd(GEVR_TIME_EYE_SETUP, timingStart);
    return true;
}

#ifdef GEVR_XR_PC
static void vr_pc_eye_dump(void);   // below: the test dump of the eyes
#endif

#ifdef ANDROID
/*
 * Diagnosis on the headset (a house round's see-through hands, 2026-12-07): files/gevr_eyedump.txt
 * asks for the eye images this frame submits, as the PC's vr_pc_eye_dump does: eye0.bmp and
 * eye1.bmp (colour) and eye0a.bmp and eye1a.bmp (alpha: white is the game, black is what the
 * compositor shows of the room through it), half size, read back before the image goes to the
 * runtime. Looked for twice a second.
 */
static void vr_quest_eye_dump(void)
{
    static unsigned frames;
    if (++frames % 36) return;
    FILE *trigger = gevrControlOpen("gevr_eyedump.txt", "rb");
    if (!trigger) return;
    fclose(trigger);
    remove("gevr_eyedump.txt");
    const GLuint tex = g_currentMultiviewSwapchainTex;
    if (!tex) return;
    // the eye swapchain's size (vr_create_swapchains): ES 3.0 has no texture level queries
    GLint prevRead = 0;
    const int w = g_internalRenderWidth, h = g_internalRenderHeight, layers = use_multiview ? 2 : 1;
    if (w <= 0 || h <= 0) return;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    std::vector<uint8_t> px((size_t)w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    const int ow = w / 2, oh = h / 2, stride = (ow * 3 + 3) & ~3;
    size_t clear = 0, part = 0, total = 0;
    for (int layer = 0; layer < layers && layer < 2; layer++) {
        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex, 0, layer);
        if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) continue;
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (int pass = 0; pass < 2; pass++) {
            char name[32];
            snprintf(name, sizeof(name), pass ? "eye%da.bmp" : "eye%d.bmp", layer);
            FILE *f = fopen(name, "wb");
            if (!f) continue;
            const uint32_t size = 54u + (uint32_t)stride * oh;
            uint8_t hdr[54] = {'B', 'M'};
            auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) hdr[at + i] = (uint8_t)(v >> (8 * i)); };
            put32(2, size); put32(10, 54); put32(14, 40); put32(18, (uint32_t)ow); put32(22, (uint32_t)oh);
            hdr[26] = 1; hdr[28] = 24;
            fwrite(hdr, 1, 54, f);
            std::vector<uint8_t> row(stride, 0);
            for (int y = 0; y < oh; y++) {   // GL rows run bottom-up, as BMP's
                const uint8_t *src = px.data() + (size_t)(y * 2) * w * 4;
                for (int x = 0; x < ow; x++) {
                    const uint8_t *q = src + (size_t)(x * 2) * 4;
                    row[x * 3 + 0] = pass ? q[3] : q[2];
                    row[x * 3 + 1] = pass ? q[3] : q[1];
                    row[x * 3 + 2] = pass ? q[3] : q[0];
                    if (pass && layer == 0) { total++; clear += q[3] == 0; part += q[3] != 0 && q[3] != 255; }
                }
                fwrite(row.data(), 1, stride, f);
            }
            fclose(f);
        }
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    glDeleteFramebuffers(1, &fbo);
    LOGI("eye dump: %dx%d, %d layers; eye 0 alpha: %zu of %zu pixels clear, %zu partly", w, h, layers, clear, total, part);
}
#endif

// End OpenGL rendering for the current eye and release swapchain image
void vr_end_eye_render()
{
    if (!gfx_get_current_rendering_api()->is_multiview()) return;
    if (!g_swapchainImageAcquired) return;
    uint64_t timingStart = gevrFrameTimingNow();
    if (vr_mr_active()) {
        float vp[32];
        for (int eye = 0; eye < 2; ++eye) {
            float pose[16], view[16], proj[16];
            QuatToMat4(g_frameViews[eye].pose.orientation, pose);
            pose[12] = g_frameViews[eye].pose.position.x;
            pose[13] = g_frameViews[eye].pose.position.y;
            pose[14] = g_frameViews[eye].pose.position.z;
            InvertRigidMat4(pose, view);
            ProjectionFromFov(g_frameViews[eye].fov, 0.05f, 100.0f, proj);
            Mat4Mul(proj, view, vp + eye * 16);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, g_multiviewFBO);
        vr_mr_end_eye_pass(vp, vp + 16);
    }
#if defined(ANDROID) || defined(GEVR_PCVR)   /* the in-game panel (hold Menu) */
    gevrNativePauseRender();
#endif
    gevrFrameTimingAdd(GEVR_TIME_LAYERS, timingStart);
    timingStart = gevrFrameTimingNow();
#ifndef GEVR_XR_ES
    // The multisampled eyes into the image before it goes back to the runtime:
    // resolved after the release (at the submit), a streaming runtime was
    // already copying it - torn eye images, edges cut as the head moved
    // (Virtual Desktop, 2026-11-09).
    vr_desktop_ms_resolve();
    g_msTarget = 0;
#endif
#ifdef GEVR_XR_PC
    vr_pc_eye_dump();
#endif
#ifdef ANDROID
    vr_quest_eye_dump();   // files/gevr_eyedump.txt: the eyes and their alpha, for a diagnosis
#endif

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    XrSwapchainImageReleaseInfo releaseInfo = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
    xrReleaseSwapchainImage(g_vrState.swapchains[0], &releaseInfo);
    gevrFrameTimingAdd(GEVR_TIME_RELEASE, timingStart);
    if(gevrImageAcquiredAt) gevrFrameTimingImageLifetime(gevrFrameTimingNow()-gevrImageAcquiredAt);
    gevrImageAcquiredAt=0;
    g_swapchainImageAcquired = false;

}

void vr_get_eye_view_offset(int eye, float* out_tx, float* out_ty, float* out_tz, float* out_tx_HUD)
{
    if (!g_vrInitialized || eye < 0 || eye > 1) {
        if (out_tx)     *out_tx     = 0.0f;
        if (out_ty)     *out_ty     = 0.0f;
        if (out_tz)     *out_tz     = 0.0f;
        if (out_tx_HUD) *out_tx_HUD = 0.0f;
        return;
    }

    // Actual distance between the two eyes, measured by the OpenXR runtime
    const XrVector3f& posL = g_frameViews[0].pose.position;
    const XrVector3f& posR = g_frameViews[1].pose.position;

    float dx = posR.x - posL.x;
    float dy = posR.y - posL.y;
    float dz = posR.z - posL.z;

    ipd_meters = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (ipd_meters < 0.01f || ipd_meters > 0.10f)
        ipd_meters = 0.064f;

    float localEyeX = (eye == 0 ? -ipd_meters * 0.5f : ipd_meters * 0.5f);

    if (out_tx)   *out_tx   = localEyeX * vr_world_scale;
    if (out_ty)   *out_ty   = 0.0f;
    if (out_tz)   *out_tz   = 0.0f;


    if (out_tx_HUD) {
        VrEyeFovTan fovTan = vr_get_eye_fov_tan(eye);

        // CORRECTION: Use division to correctly project the distance.
        // Use 'VrHudDistance' (already set to 0.8f) to place the HUD at 80 cm.
        float parallaxOffset = (localEyeX / VrHudDistance) / fovTan.tanHalfWidth;

        // Canting managed separately via vr_get_horizontal_fov_offset_ratio
        float cantingOffset = vr_get_horizontal_fov_offset_ratio(eye);

        *out_tx_HUD = parallaxOffset + cantingOffset;
    }
}


// ============================================================================
// FRAME LIFECYCLE - Submit
// ============================================================================

#ifdef GEVR_XR_PC
/*
 * Tests: gevr_eyedump.txt beside the exe asks for the eye images this frame
 * submits: eye0.bmp and eye1.bmp (half size), read back from the swapchain's
 * texture array before it goes to the runtime. Looked for twice a second.
 */
static void vr_pc_eye_dump(void)
{
    static unsigned frames;
    if (++frames % 36) return;
    FILE *trigger = gevrControlOpen("gevr_eyedump.txt", "rb");
    if (!trigger) return;
    fclose(trigger);
    remove("gevr_eyedump.txt");
    const GLuint tex = vr_get_current_multiview_swapchain_tex();
    if (!tex) return;
    GLint prev = 0, w = 0, h = 0, layers = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prev);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_HEIGHT, &h);
    glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_DEPTH, &layers);
    if (w <= 0 || h <= 0 || layers < 1) { glBindTexture(GL_TEXTURE_2D_ARRAY, prev); return; }
    std::vector<uint8_t> px((size_t)w * h * layers * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindTexture(GL_TEXTURE_2D_ARRAY, prev);
    const int ow = w / 2, oh = h / 2, stride = (ow * 3 + 3) & ~3;
    for (int layer = 0; layer < layers && layer < 2; layer++) {
        char name[32];
        snprintf(name, sizeof(name), "eye%d.bmp", layer);
        FILE *f = fopen(name, "wb");
        if (!f) continue;
        const uint32_t size = 54u + (uint32_t)stride * oh;
        uint8_t hdr[54] = {'B', 'M'};
        auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) hdr[at + i] = (uint8_t)(v >> (8 * i)); };
        put32(2, size); put32(10, 54); put32(14, 40); put32(18, (uint32_t)ow); put32(22, (uint32_t)oh);
        hdr[26] = 1; hdr[28] = 24;
        fwrite(hdr, 1, 54, f);
        std::vector<uint8_t> row(stride, 0);
        const uint8_t *base = px.data() + (size_t)layer * w * h * 4;
        for (int y = 0; y < oh; y++) {   // GL rows run bottom-up, as BMP's
            const uint8_t *src = base + (size_t)(y * 2) * w * 4;
            for (int x = 0; x < ow; x++) {
                const uint8_t *p = src + (size_t)(x * 2) * 4;
                row[x * 3 + 0] = p[2];
                row[x * 3 + 1] = p[1];
                row[x * 3 + 2] = p[0];
            }
            fwrite(row.data(), 1, stride, f);
        }
        fclose(f);
    }
    LOGI("eye dump: %dx%d, %d layers", w, h, layers);
    g_dumpMenuSwapchains = true;   // this frame's submit writes swR/swP.bmp
    // the weapon wheel's and the head HUD's captures (2D views), with how much of each is drawn
    const GLuint captures[3] = { gfx_opengl_get_vr_menu_texture_P(), gfx_opengl_get_vr_menu_texture_H(),
                                 gfx_opengl_get_vr_menu_texture_R() };
    {
        float box[4] = {0, 0, 0, 0}, side0[4] = {0, 0, 0, 0}, side1[4] = {0, 0, 0, 0};
        const bool hasBox = gfx_vr_menu_R_bbox(box);
        const bool has0 = gfx_vr_menu_R_bbox_side(0, side0), has1 = gfx_vr_menu_R_bbox_side(1, side1);
        LOGI("eye dump: ammo hud %d dirty %d box %d (%.3f %.3f %.3f %.3f) side0 %d side1 %d (%.3f %.3f %.3f %.3f)",
             is_weapon_hud ? 1 : 0, gfx_vr_menu_R_dirty_and_clear() ? 1 : 0, hasBox ? 1 : 0,
             box[0], box[1], box[2], box[3], has0 ? 1 : 0, has1 ? 1 : 0, side1[0], side1[1], side1[2], side1[3]);
    }
    for (int c = 0; c < 3; c++) {
        GLint prev2d = 0, cw = 0, ch = 0;
        if (!captures[c]) continue;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev2d);
        glBindTexture(GL_TEXTURE_2D, captures[c]);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &cw);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &ch);
        if (cw <= 1 || ch <= 1) { glBindTexture(GL_TEXTURE_2D, prev2d); continue; }
        std::vector<uint8_t> cp((size_t)cw * ch * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, cp.data());
        glBindTexture(GL_TEXTURE_2D, prev2d);
        size_t drawn = 0;
        for (size_t i = 3; i < cp.size(); i += 4) drawn += cp[i] != 0;
        const char *name = c == 2 ? "capR.bmp" : c ? "capH.bmp" : "capP.bmp";
        FILE *f = fopen(name, "wb");
        if (!f) continue;
        const int ow = cw / 2, oh = ch / 2, stride = (ow * 3 + 3) & ~3;
        uint8_t hdr[54] = {'B', 'M'};
        auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) hdr[at + i] = (uint8_t)(v >> (8 * i)); };
        put32(2, 54u + (uint32_t)stride * oh); put32(10, 54); put32(14, 40); put32(18, (uint32_t)ow); put32(22, (uint32_t)oh);
        hdr[26] = 1; hdr[28] = 24;
        fwrite(hdr, 1, 54, f);
        std::vector<uint8_t> row(stride, 0);
        for (int y = 0; y < oh; y++) {
            const uint8_t *src = cp.data() + (size_t)(y * 2) * cw * 4;
            for (int x = 0; x < ow; x++) {
                const uint8_t *q = src + (size_t)(x * 2) * 4;
                row[x * 3 + 0] = q[2]; row[x * 3 + 1] = q[1]; row[x * 3 + 2] = q[0];
            }
            fwrite(row.data(), 1, stride, f);
        }
        fclose(f);
        LOGI("eye dump: %s %dx%d, %zu pixels drawn", name, cw, ch, drawn);
    }
}
#endif

extern "C" bool vr_end_frame_and_submit()
{
    if (!g_vrState.sessionRunning || g_vrState.session == XR_NULL_HANDLE)
        return false;
    if (!g_frameStarted)
        return false;

    bool submitted = false;
    if (gfx_get_current_rendering_api()->is_multiview()) {
        vr_submit_frame(g_frameState, g_haveRenderedViews ? g_renderedViews : g_frameViews);
        submitted = true;
    }

    // xrEndFrame has run (or there was nothing to submit), so the frame is closed. This
    // used to be left set on the success path, which meant g_frameStarted was stuck true
    // for the rest of the process: the "called during open frame" guard in vr_shutdown
    // fired unconditionally and could not distinguish a genuine mid-frame teardown.
    g_frameStarted = false;

    return submitted;
}

// ============================================================================
// VR Shutdown
// ============================================================================
extern "C" void vr_shutdown()
{
    gevrVrLocomotionResetReason(GEVR_LOCO_RESET_SESSION);
    LOGI("========== VR SHUTDOWN START ==========");
    gfx_vr_gpu_reset();
    gfx_vr_hud_bounds_reset();
    gevrXrMetricsReset();
    gevrFrameTimingEnable(0);

    // 1. Ensure no frame is currently in progress
    // (if we are between begin/end, we cannot destroy cleanly)
    if (g_frameStarted) {
        LOGI("vr_shutdown: called during open frame! Forcing end.");
        // Submit an empty frame to release the runtime
        vr_end_empty_frame(g_frameState.predictedDisplayTime);
        g_frameStarted = false;
    }
    // 2. FBOs OpenGL
    if (g_multiviewFBO) {
        glDeleteFramebuffers(1, &g_multiviewFBO);
        g_multiviewFBO = 0;
    }
    if (g_multiviewDepthArray) {
        glDeleteTextures(1, &g_multiviewDepthArray);
        g_multiviewDepthArray = 0;
    }
#ifndef GEVR_XR_ES
    vr_desktop_ms_free();
#endif
    g_currentMultiviewSwapchainTex = 0;

    // 3. Swapchains. Hand back any image still checked out before destroying anything --
    // tearing down a swapchain while the runtime thinks we hold one of its images is how a
    // teardown that lands mid-frame leaves an out-of-process runtime in a bad state.
    if (g_swapchainImageAcquired && g_vrState.swapchains[0] != XR_NULL_HANDLE) {
        XrSwapchainImageReleaseInfo releaseInfo = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
        xrReleaseSwapchainImage(g_vrState.swapchains[0], &releaseInfo);
    }
    g_swapchainImageAcquired = false;

    vr_spacewarp_destroy();
    // Destroy both handles: [1] only exists when multiview is off, and is XR_NULL_HANDLE
    // otherwise. Only [0] is ever enumerated, so only its image cache needs clearing.
    for (int eye = 0; eye < 2; eye++) {
        if (g_vrState.swapchains[eye] != XR_NULL_HANDLE) {
            xrDestroySwapchain(g_vrState.swapchains[eye]);
            g_vrState.swapchains[eye] = XR_NULL_HANDLE;
        }
    }
    g_swapchainImagesInit[0] = false;
    g_swapchainImages[0].clear();

    vr_destroy_menu_swapchains();
    for (int hand = 0; hand < 2; hand++) {
        if (g_scopeSwapchain[hand] != XR_NULL_HANDLE) {
            xrDestroySwapchain(g_scopeSwapchain[hand]);
            g_scopeSwapchain[hand] = XR_NULL_HANDLE;
            g_scopeSwapchainImages[hand].clear();
        }
    }
    vr_screen_destroy_swapchain();
    vr_pointer_layer_destroy();
    vr_beam_quad_destroy();
    vr_hud_layer_destroy();
    g_screenRecenterTimes.clear();
    g_housePlayMoves.clear();
    vr_mr_gl_shutdown();
    vr_passthrough_destroy();

    // 4. Reference spaces
    if (g_vrState.viewSpace != XR_NULL_HANDLE) {
        xrDestroySpace(g_vrState.viewSpace);
        g_vrState.viewSpace = XR_NULL_HANDLE;
    }
    if (g_vrState.playSpace != XR_NULL_HANDLE) {
        xrDestroySpace(g_vrState.playSpace);
        g_vrState.playSpace = XR_NULL_HANDLE;
    }
    // 5. Session
    if (g_vrState.session != XR_NULL_HANDLE) {
        if (g_vrState.sessionRunning) {
            xrEndSession(g_vrState.session);
            g_vrState.sessionRunning = false;
        }
        xrDestroySession(g_vrState.session);
        g_vrState.session = XR_NULL_HANDLE;
    }
    // 6. Instance
    if (g_vrState.instance != XR_NULL_HANDLE) {
        xrDestroyInstance(g_vrState.instance);
        g_vrState.instance = XR_NULL_HANDLE;
    }
    // 7. Reset globals
    g_vrInitialized = false;
    g_internalRenderWidth  = 0;
    g_internalRenderHeight = 0;
    g_systemMaxRenderWidth = g_systemMaxRenderHeight = 0;
    g_maxRenderWidth = g_maxRenderHeight = 0;
    g_supportedRefreshRates.clear();
    g_refreshRatesEnumerated = false;
    g_sessionRefreshPreference = 0.0f;
    g_frameStarted = false;

    LOGI("========== VR SHUTDOWN COMPLETE ==========");
}

// PC VR: an intentional exit (main.c cleanup, or the atexit hooked at the
// instance's creation for the launcher's exits). The run ended cleanly, so the
// crash marker goes first: Virtual Desktop's runtime has aborted exits it was
// still running in (c0000409, 9a371078), before the reporter's own atexit could
// clear it (report 33ea72b8). Then the session ends, which keeps that abort away.
extern "C" void vr_exit_teardown(void)
{
    if (g_vrState.instance == XR_NULL_HANDLE && g_vrState.session == XR_NULL_HANDLE) return;
#if !defined(ANDROID) && !defined(GEVR_VISIONOS)
    pcReportCleanExit();
#endif
    sysLogPrintf(0, "exit: ending the XR session before the process goes");
    vr_shutdown();
}

// ============================================================================
// Restart VR with new scale
// ============================================================================

extern "C" bool vr_restart_with_new_scale(float new_scale) {
    LOGI("vr_restart_with_new_scale: %.2f -> %.2f", RENDER_SCALE, new_scale);
    RENDER_SCALE = new_scale;
    vr_shutdown();

    vr_initialize();
    if (!g_vrInitialized) {
        LOGE("vr_restart_with_new_scale: re-init FAILED at scale %.2f", new_scale);
    }
    return g_vrInitialized;
}

// A resolution change arrives from the options menu, which the game ticks with an OpenXR
// frame open. Rebuilding the instance there is what wedges the runtime, so the request is
// parked here and acted on from vr_apply_pending_scale() once the frame has been submitted.
static float g_pendingRenderScale = 0.0f;

extern "C" void vr_request_scale(float new_scale) {
    if (new_scale > 0.0f) {
        g_pendingRenderScale = new_scale;
    }
}

// Called from mainTick after vr_end_frame_and_submit(), where no frame is open.
extern "C" bool vr_apply_pending_scale(void) {
    const float scale = g_pendingRenderScale;
    if (scale <= 0.0f) {
        return true;
    }
    g_pendingRenderScale = 0.0f;

    if (scale == RENDER_SCALE) {
        return true;
    }
#ifdef GEVR_XR_ES
    int32_t width = 0, height = 0;
    if (vr_get_render_dimensions_for_scale(scale, &width, &height) &&
        width == g_internalRenderWidth && height == g_internalRenderHeight) {
        RENDER_SCALE = scale; // Different preferences can reach the same device limit.
        return true;
    }
#endif

    return vr_restart_with_new_scale(scale);
}

