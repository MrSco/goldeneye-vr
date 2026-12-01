/*
 * Mixed Reality (MR) mode implementation for GoldenEye VR.
 *
 * Handles:
 *  - Quest 3 / 3S capability gating + future-proof passthrough backend abstraction
 *  - Stereo Portal Window (room-anchored stencil mask, 3D frame bezel,
 *    head-through-window transition with hysteresis, and reverse room-hole)
 *  - Tabletop Diorama (miniature stereo world camera, cutaway bounding box,
 *    indoor roof slice, camera-to-Bond occlusion cutaway, and glowing tabletop rim)
 *  - Two-grip grab, move, resize, and rotate for Window and Diorama poses
 */

#include "vr_mr.h"
#include "gevr_settings.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#if !defined(GEVR_HEADLESS) && !defined(GEVR_MR_NO_GL)
#ifdef ANDROID
#include <GLES3/gl3.h>
#include <android/log.h>
#define MR_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#define MR_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GoldenEye-VR", __VA_ARGS__)
#else
#include "../fast3d/glad/glad.h"
#define MR_LOGI(...) do { fprintf(stderr, "[MR] " __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#define MR_LOGE(...) do { fprintf(stderr, "[MR ERR] " __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#endif
#else
#define MR_LOGI(...) ((void)0)
#define MR_LOGE(...) ((void)0)
#endif

/* Headset & game state queries */
extern "C" {
extern int vr_passthrough_supported(void);
extern int vr_headset_class(void); /* gevr_settings.h: GEVR_HMD_* */
extern int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]);
extern int g_gevrStereo;
extern int VrPlayMode;
extern int VrThirdPerson;
extern int VrScreenPassthrough;
#if !defined(GEVR_HEADLESS) && !defined(GEVR_MR_NO_GL)
extern void gfx_opengl_set_mr_portal_stencil(int active);
extern void gfx_opengl_set_mr_window(int on, const float mat[16], const float eyes[6], const float rect[4], const float fx[4], const float scr[32]);
#endif
}

static constexpr float MR_PI = 3.14159265358979323846f;
static constexpr float MR_UNITS_PER_METRE = 100.0f;

/* Window aspect ratio (height / width) */
static constexpr float MR_WIN_ASPECT = 0.68f;
/* Hysteresis thresholds (metres along window +Z normal, where +Z faces viewer) */
static constexpr float MR_WIN_ENTER_Z = -0.04f;
static constexpr float MR_WIN_EXIT_Z  =  0.06f;
/* Diorama vertical cutaway heights above Bond's floor (world units) */
static constexpr float MR_INDOOR_ROOF_SLICE_UNITS  = 255.0f; /* ~2.55 m: cleanly slices indoor ceilings */
static constexpr float MR_OUTDOOR_TOP_UNITS        = 3500.0f; /* outdoor scenery stays full height; sightline dissolves foreground */
static constexpr float MR_DIORAMA_BELOW_FLOOR      = 140.0f;

/* Always use double atan2: src/game/math_atan2f.c replaces atan2f with N64 0..2pi. */
static inline float mr_atan2(float y, float x) {
    return (float)std::atan2((double)y, (double)x);
}

static void mr_window_curve_update(void);    /* the Window's curve (VrScreenCurve), below */
static float mr_window_surface_z(float lx);
static inline float mr_clamp(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline void mr_quat_rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2.0f * (y * v[2] - z * v[1]);
    const float ty = 2.0f * (z * v[0] - x * v[2]);
    const float tz = 2.0f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

static inline void mr_quat_mul(const float a[4], const float b[4], float out[4]) {
    const float ax = a[0], ay = a[1], az = a[2], aw = a[3];
    const float bx = b[0], by = b[1], bz = b[2], bw = b[3];
    out[0] = aw * bx + ax * bw + ay * bz - az * by;
    out[1] = aw * by - ax * bz + ay * bw + az * bx;
    out[2] = aw * bz + ax * by - ay * bx + az * bw;
    out[3] = aw * bw - ax * bx - ay * by - az * bz;
}

static inline void mr_quat_norm(float q[4]) {
    const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l > 1e-6f) {
        q[0] /= l; q[1] /= l; q[2] /= l; q[3] /= l;
    } else {
        q[0] = q[1] = q[2] = 0.0f; q[3] = 1.0f;
    }
}

static inline void mr_quat_from_yaw(float yaw, float out[4]) {
    /* GoldenEye character basis: +X=(cos(y),0,sin(y)), +Y=(0,1,0), +Z=(-sin(y),0,cos(y)) */
    const float half = -0.5f * yaw;
    out[0] = 0.0f;
    out[1] = std::sin(half);
    out[2] = 0.0f;
    out[3] = std::cos(half);
}

/* ============================================================================
 * Persisted Settings
 * ============================================================================ */
int   VrMixedReality     = GEVR_MR_OFF;
float VrMrWindowDist     = 1.20f;
float VrMrWindowWidth    = 1.10f;
float VrMrWindowHeight   = 0.00f;
float VrMrDioramaScale      = 30.0f;
float VrMrDioramaRadius     = 1.15f;
int   VrMrDioramaRoofCut    = 1;
float VrMrDioramaRoofHeight = 2.5f;
int   VrMrSpectatorOverview = 1;
int   VrMrSpectatorCleanHud = 0;
int   VrMrWindowThirdPerson = 0;
int   VrMrDioramaAimLine = 1;      /* owner, 2026-12-01: a faint line shows the aim and the fire path */
static bool  s_aimLineOn = false;
static float s_aimLine[2][3];   /* owner, 2026-11-30: first person by default, third person kept */

/* ============================================================================
 * Runtime MR State
 * ============================================================================ */
static int   s_alphaBlendSupported = 0;
static int   s_mrBlockedMp         = 0; /* 1 while in online or splitscreen multiplayer (non-spectator) */
static int   s_mrReadOnly          = 0; /* 1 online: disables character plucking & room combat */

/* Live head pose in OpenXR play space (metres, +Y up, -Z forward) */
static bool  s_headValid = false;
static float s_headPos[3]  = { 0.0f, 1.5f, 0.0f };
static float s_headQuat[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static float s_eyePos[2][3] = { { -0.032f, 1.5f, 0.0f }, { 0.032f, 1.5f, 0.0f } };   /* this frame's eyes */
static bool  s_camHeadValid = false;
static float s_camHeadPos[3]  = { 0.0f, 1.5f, 0.0f };
static float s_camHeadQuat[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

/* Portal Window state in OpenXR play space */
static bool  s_winPlaced = false;
static float s_winPos[3] = { 0.0f, 1.45f, -1.20f };
static float s_winYaw    = 0.0f; /* radians: quad +Z faces viewer */
static bool  s_winInside = false;

/* The Window's curve (VrScreenCurve, the virtual screen's): its width bent round an
 * arc of up to half a circle, its edges toward the viewer, so it wraps around them
 * like a panoramic screen. The radius for a width, or 0 flat. */
static constexpr int MR_WIN_COLUMNS = 24;   /* a curved Window's surface: this many flat strips */
static float mr_window_curve_radius(float halfW) {
    extern float VrScreenCurve;
    const float c = VrScreenCurve < 0.0f ? 0.0f : VrScreenCurve > 1.0f ? 1.0f : VrScreenCurve;
    if (c < 0.02f || halfW <= 0.0f) return 0.0f;
    return (2.0f * halfW) / (c * 3.14159265f);   /* the arc: c x 180 degrees across */
}
static float s_winCurveR = 0.0f;   /* this frame's radius (mr_window_curve_update) */
static void mr_window_curve_update(void) {
    const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
    s_winCurveR = mr_window_curve_radius(halfW);
}
/* How far toward the viewer the curved surface is at lx (0 flat): the planar tests
 * (head through the portal, a point inside it) measure lz from there. */
static float mr_window_surface_z(float lx) {
    if (s_winCurveR <= 0.0f) return 0.0f;
    return s_winCurveR * (1.0f - std::cos(lx / s_winCurveR));
}


/* Tabletop Diorama state in OpenXR play space + GoldenEye world */
static bool  s_dioPlaced      = false;
static float s_dioPos[3]      = { 0.0f, 1.05f, -0.75f };
static float s_dioYaw         = 0.0f; /* tabletop yaw in play space (radians) */
static float s_dioFocus[3]    = { 0.0f, 0.0f, 0.0f };
static float s_dioLastBond[3] = { 0.0f, 0.0f, 0.0f };
static float s_dioFloorY      = 0.0f;
static bool  s_dioFocusValid  = false;
static int   s_dioIndoor      = 0;
static float s_dioWorldYaw    = 0.0f; /* fixed stage world yaw (captured on spawn/recenter) */
static bool  s_dioStageYawSet = false;
static float s_dioUserYaw     = 0.0f; /* extra tabletop spin from grab */
static bool  s_dioStageBoundsValid = false;
static float s_dioStageMinX = 0.0f, s_dioStageMaxX = 0.0f;
static float s_dioStageMinZ = 0.0f, s_dioStageMaxZ = 0.0f;
static int   s_dioSpecOverview    = 0;
static bool  s_dioSpecAutoFitDone = false;
static float s_dioSpecPanX        = 0.0f;
static float s_dioSpecPanZ        = 0.0f;

/* Grab state */
static bool  s_grabbing = false;
static int   s_lastMode = GEVR_MR_OFF;

/* ============================================================================
 * Capability & Backend Selection
 * ============================================================================ */
extern "C" void vr_mr_set_alpha_blend_supported(int supported) {
    s_alphaBlendSupported = supported ? 1 : 0;
}

extern "C" void vr_mr_set_multiplayer(int isMp) {
    const int blocked = isMp ? 1 : 0;
    if (blocked && !s_mrBlockedMp) {
        vr_mr_room_clear();
        s_grabbing = false;
    }
    s_mrBlockedMp = blocked;
}

extern "C" void vr_mr_set_read_only(int readOnly) {
    const int ro = readOnly ? 1 : 0;
    if (ro && !s_mrReadOnly) {
        vr_mr_room_clear();
    }
    s_mrReadOnly = ro;
}

extern "C" int vr_mr_is_read_only(void) {
    return s_mrReadOnly;
}

extern "C" int vr_mr_backend(void) {
#if defined(GEVR_VISIONOS)
    return GEVR_MR_BACKEND_VISIONOS;
#else
    if (vr_passthrough_supported()) {
        return GEVR_MR_BACKEND_FB_PASSTHROUGH;
    }
    if (s_alphaBlendSupported) {
        return GEVR_MR_BACKEND_ALPHA_BLEND;
    }
    return GEVR_MR_BACKEND_NONE;
#endif
}

extern "C" int vr_mr_supported(void) {
    /* Window and Diorama are pure stereo view modes: they work on every VR
     * headset (over live passthrough when VrScreenPassthrough is on and the
     * headset supports it, or floating in a clean black void otherwise). */
    return 1;
}

extern "C" const char *vr_mr_blocked_reason(void) {
    return nullptr;
}

extern "C" int vr_mr_mode(void) {
    /* Never allow Window/Diorama in online or splitscreen multiplayer: prevents
     * dollhouse ceiling X-ray / third-person wall peeking in PvP and keeps
     * multiplayer cameras & bodies 100% synced. Saved preference stays intact for Solo. */
    if (s_mrBlockedMp != 0) return GEVR_MR_OFF;
    if (VrPlayMode == 0) return GEVR_MR_OFF;
    if (VrMixedReality <= GEVR_MR_OFF || VrMixedReality >= GEVR_MR_COUNT) {
        return GEVR_MR_OFF;
    }
    return VrMixedReality;
}

extern "C" int vr_mr_active(void) {
    return (g_gevrStereo != 0 && vr_mr_mode() != GEVR_MR_OFF) ? 1 : 0;
}

extern "C" int vr_mr_wants_passthrough(void) {
    /* Respect the user's Passthrough toggle (VrScreenPassthrough): when on,
     * keep passthrough live in Window/Diorama and on pause panels; when off,
     * render over a clean black void. */
    return (VrPlayMode != 0 && vr_mr_mode() != GEVR_MR_OFF && VrScreenPassthrough != 0) ? 1 : 0;
}

extern "C" int vr_mr_needs_transparent_eye(void) {
    return vr_mr_active();
}

extern "C" int vr_mr_skip_sky(void) {
    return vr_mr_diorama_active();
}

extern "C" int vr_mr_window_active(void) {
    return (vr_mr_active() && vr_mr_mode() == GEVR_MR_WINDOW) ? 1 : 0;
}

extern "C" int vr_mr_window_inside(void) {
    return (vr_mr_window_active() && s_winInside) ? 1 : 0;
}

extern "C" int vr_mr_diorama_active(void) {
    return (vr_mr_active() && vr_mr_mode() == GEVR_MR_DIORAMA) ? 1 : 0;
}

extern "C" int vr_mr_suppress_head_walk(void) {
    if (vr_mr_diorama_active()) return 1;
    /* the Window is a fixed portal: the head looks through it, the stick walks Bond */
    if (vr_mr_window_active()) return 1;
    return 0;
}

extern "C" int vr_mr_wants_third_person(void) {
    /* The Diorama is always seen from outside (Bond on the table, ready to pluck).
     * The Window is first person by default: your hands and guns in your room, the
     * level through the portal (docs/mr-window-rework.md); third person on its setting. */
    if (vr_mr_diorama_active()) return 1;
    return (vr_mr_window_active() && VrMrWindowThirdPerson) ? 1 : 0;
}

extern "C" int vr_mr_stencil_mask_active(void) {
    return (vr_mr_window_active() && !s_winInside && s_winPlaced) ? 1 : 0;
}

/* ============================================================================
 * Placement, Head-In-Window Hysteresis & Two-Grip Grab
 * ============================================================================ */
static void mr_head_forward_xz(float &fx, float &fz) {
    const float fwdLocal[3] = { 0.0f, 0.0f, -1.0f };
    float fwd[3];
    mr_quat_rotate(s_headQuat, fwdLocal, fwd);
    const float len = std::sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
    if (len < 0.05f) {
        fx = 0.0f;
        fz = -1.0f;
    } else {
        fx = fwd[0] / len;
        fz = fwd[2] / len;
    }
}

static void mr_place_window(void) {
    float fx, fz;
    mr_head_forward_xz(fx, fz);
    const float dist = mr_clamp(VrMrWindowDist, VR_MR_WINDOW_DIST_MIN, VR_MR_WINDOW_DIST_MAX);
    const float hOff = mr_clamp(VrMrWindowHeight, -VR_MR_WINDOW_HEIGHT_MAX, VR_MR_WINDOW_HEIGHT_MAX);
    s_winPos[0] = s_headPos[0] + fx * dist;
    s_winPos[1] = s_headPos[1] + hOff;
    s_winPos[2] = s_headPos[2] + fz * dist;
    s_winYaw    = mr_atan2(-fx, -fz);
    s_winPlaced = true;
    s_winInside = false;
    MR_LOGI("window placed at (%.2f, %.2f, %.2f) yaw=%.1f deg w=%.2f m",
            s_winPos[0], s_winPos[1], s_winPos[2], s_winYaw * 180.0f / MR_PI, VrMrWindowWidth);
}

static void mr_place_diorama(void) {
    float fx, fz;
    mr_head_forward_xz(fx, fz);
    const float radM = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    /* Place the tabletop ahead and below eye level (~35-42 deg downward vantage) so
     * you start comfortably outside the near rim looking down across the whole level
     * instead of buried inside near-edge cliffs/mountains. */
    const float dist = mr_clamp(radM * 0.82f + 0.25f, 0.80f, 1.35f);
    s_dioPos[0] = s_headPos[0] + fx * dist;
    s_dioPos[1] = s_headPos[1] - 0.65f;
    if (s_dioPos[1] < 0.20f) s_dioPos[1] = 0.20f;
    s_dioPos[2] = s_headPos[2] + fz * dist;
    s_dioYaw    = mr_atan2(-fx, -fz);
    s_dioUserYaw = 0.0f;
    s_dioPlaced = true;
    MR_LOGI("diorama placed at (%.2f, %.2f, %.2f) dist=%.2f scale=1:%.0f r=%.2f m",
            s_dioPos[0], s_dioPos[1], s_dioPos[2], dist, VrMrDioramaScale, VrMrDioramaRadius);
}

extern "C" void vr_mr_recenter(void) {
    vr_mr_room_clear();
    s_dioUserYaw = 0.0f;
    s_dioStageYawSet = false;
    s_dioFocusValid = false;
    s_dioSpecPanX = 0.0f;
    s_dioSpecPanZ = 0.0f;
    s_dioSpecAutoFitDone = false;
    if (!s_headValid) {
        s_winPlaced = false;
        s_dioPlaced = false;
        return;
    }
    const int m = vr_mr_mode();
    if (m == GEVR_MR_WINDOW) {
        mr_place_window();
    } else if (m == GEVR_MR_DIORAMA) {
        mr_place_diorama();
    }
}

static void mr_update_window_crossing(void) {
    if (!s_winPlaced || !s_headValid) {
        s_winInside = false;
        return;
    }
    const float c = std::cos(s_winYaw);
    const float s = std::sin(s_winYaw);
    /* Window basis in play space:
     *   right = ( c, 0, -s)
     *   up    = ( 0, 1,  0)
     *   front = ( s, 0,  c)  (+Z facing viewer on the room side) */
    const float dx = s_headPos[0] - s_winPos[0];
    const float dy = s_headPos[1] - s_winPos[1];
    const float dz = s_headPos[2] - s_winPos[2];
    const float lx =  dx * c - dz * s;
    const float ly =  dy;
    const float lz =  dx * s + dz * c - mr_window_surface_z(dx * c - dz * s);   /* from the (curved) surface */

    const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
    const float halfH = halfW * MR_WIN_ASPECT;

    if (!s_winInside) {
        const bool inOpening = (std::fabs(lx) <= halfW + 0.04f) && (std::fabs(ly) <= halfH + 0.04f);
        if (inOpening && lz < MR_WIN_ENTER_Z) {
            s_winInside = true;
            MR_LOGI("window: head entered portal (lz=%.3f)", lz);
        }
    } else {
        const bool inExitOpening = (std::fabs(lx) <= halfW + 0.18f) && (std::fabs(ly) <= halfH + 0.18f);
        if (inExitOpening && lz > MR_WIN_EXIT_Z) {
            s_winInside = false;
            MR_LOGI("window: head exited portal (lz=%.3f)", lz);
        }
    }
}

extern "C" void vr_mr_set_camera_head_pose(const float pos[3], const float quat[4]) {
    if (!pos || !quat) return;
    s_camHeadPos[0] = pos[0]; s_camHeadPos[1] = pos[1]; s_camHeadPos[2] = pos[2];
    s_camHeadQuat[0] = quat[0]; s_camHeadQuat[1] = quat[1];
    s_camHeadQuat[2] = quat[2]; s_camHeadQuat[3] = quat[3];
    s_camHeadValid = true;
}

extern "C" void vr_mr_update_head(const float leftPos[3], const float leftQuat[4],
                                  const float rightPos[3], const float rightQuat[4]) {
    (void)rightQuat;
    for (int i = 0; i < 3; i++) {
        s_eyePos[0][i] = leftPos[i];
        s_eyePos[1][i] = rightPos[i];
    }
    s_headPos[0] = 0.5f * (leftPos[0] + rightPos[0]);
    s_headPos[1] = 0.5f * (leftPos[1] + rightPos[1]);
    s_headPos[2] = 0.5f * (leftPos[2] + rightPos[2]);
    s_headQuat[0] = leftQuat[0];
    s_headQuat[1] = leftQuat[1];
    s_headQuat[2] = leftQuat[2];
    s_headQuat[3] = leftQuat[3];
    s_headValid = true;
    mr_window_curve_update();   /* the Window's curve for this frame's width */

    const int m = vr_mr_mode();
    if (m != s_lastMode) {
        s_lastMode = m;
        if (m == GEVR_MR_WINDOW) {
            s_winPlaced = false;
            s_winInside = false;
            vr_mr_room_clear();   /* the Diorama's plucked figures go back: no plucking here */
        } else if (m == GEVR_MR_DIORAMA) {
            s_dioPlaced = false;
            s_dioStageYawSet = false;
        }
    }

    if (m == GEVR_MR_WINDOW) {
        /* placed in the menus too: the flat screens show on it (vr_mr_window_screen) */
        if (!s_winPlaced) mr_place_window();
        mr_update_window_crossing();
    } else if (vr_mr_diorama_active()) {
        if (!s_dioPlaced) mr_place_diorama();
    }
}

extern "C" int vr_mr_is_grabbing(void) {
    return s_grabbing ? 1 : 0;
}

extern "C" void vr_mr_grab(int active, float stickX, float stickY, float dt) {
    static float s_mid0[3];
    static float s_pos0[3];
    static float s_handSpan0 = 0.0f;
    static float s_handAngle0 = 0.0f;
    static float s_dioYaw0 = 0.0f;
    static float s_val0 = 0.0f;

    const int m = vr_mr_mode();
    /* the Window also in the menus, the launcher and cutscenes: the screens are on it
     * (vr_mr_window_screen), so its grab is theirs; the Diorama only in stereo play */
    const bool usable = m == GEVR_MR_WINDOW || (vr_mr_active() && m == GEVR_MR_DIORAMA);
    float a[3], b[3], qa[4], qb[4];

    if (!usable || !active || !gevrVrGripPosePlay(0, a, qa) || !gevrVrGripPosePlay(1, b, qb)) {
        if (s_grabbing) {
            if (m == GEVR_MR_WINDOW && s_headValid) {
                VrMrWindowHeight = mr_clamp(s_winPos[1] - s_headPos[1], -VR_MR_WINDOW_HEIGHT_MAX, VR_MR_WINDOW_HEIGHT_MAX);
                const float dx = s_winPos[0] - s_headPos[0];
                const float dz = s_winPos[2] - s_headPos[2];
                const float horiz = std::sqrt(dx * dx + dz * dz);
                VrMrWindowDist = mr_clamp(horiz, VR_MR_WINDOW_DIST_MIN, VR_MR_WINDOW_DIST_MAX);
            }
            s_grabbing = false;
        }
        return;
    }

    const float mid[3] = { 0.5f * (a[0] + b[0]), 0.5f * (a[1] + b[1]), 0.5f * (a[2] + b[2]) };
    const float span = std::sqrt((a[0] - b[0]) * (a[0] - b[0]) +
                                 (a[1] - b[1]) * (a[1] - b[1]) +
                                 (a[2] - b[2]) * (a[2] - b[2]));
    const float handAngle = mr_atan2(b[2] - a[2], b[0] - a[0]);

    if (!s_grabbing) {
        s_grabbing = true;
        s_mid0[0] = mid[0]; s_mid0[1] = mid[1]; s_mid0[2] = mid[2];
        s_handSpan0 = span > 0.08f ? span : 0.08f;
        s_handAngle0 = handAngle;
        if (m == GEVR_MR_WINDOW) {
            if (!s_winPlaced) mr_place_window();
            s_pos0[0] = s_winPos[0]; s_pos0[1] = s_winPos[1]; s_pos0[2] = s_winPos[2];
            s_val0 = VrMrWindowWidth;
        } else {
            if (!s_dioPlaced) mr_place_diorama();
            s_pos0[0] = s_dioPos[0]; s_pos0[1] = s_dioPos[1]; s_pos0[2] = s_dioPos[2];
            s_dioYaw0 = s_dioYaw;
            s_val0 = VrMrDioramaScale;
        }
        return;
    }

    const float gain = (m == GEVR_MR_WINDOW) ? 1.8f : 1.2f;
    if (m == GEVR_MR_WINDOW) {
        s_winPos[0] = s_pos0[0] + (mid[0] - s_mid0[0]) * gain;
        s_winPos[1] = s_pos0[1] + (mid[1] - s_mid0[1]) * gain;
        s_winPos[2] = s_pos0[2] + (mid[2] - s_mid0[2]) * gain;

        /* Face back toward the viewer (level yaw) */
        const float dx = s_winPos[0] - s_headPos[0];
        const float dz = s_winPos[2] - s_headPos[2];
        if (dx * dx + dz * dz > 0.02f) {
            s_winYaw = mr_atan2(-dx, -dz);
        }

        /* Two-hand spread scales width; right stick also adjusts distance & width */
        if (span > 0.08f && std::fabs(span - s_handSpan0) > 0.03f) {
            const float ratio = span / s_handSpan0;
            VrMrWindowWidth = mr_clamp(s_val0 * ratio, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
        }
        if (dt > 0.0f) {
            if (std::fabs(stickX) > 0.2f) {
                VrMrWindowWidth = mr_clamp(VrMrWindowWidth + stickX * 0.9f * dt,
                                           VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
            }
            if (std::fabs(stickY) > 0.2f) {
                const float len = std::sqrt(dx * dx + dz * dz);
                if (len > 0.05f) {
                    const float newDist = mr_clamp(len + stickY * 1.4f * dt,
                                                   VR_MR_WINDOW_DIST_MIN, VR_MR_WINDOW_DIST_MAX);
                    const float scaleD = newDist / len;
                    s_winPos[0] = s_headPos[0] + dx * scaleD;
                    s_winPos[2] = s_headPos[2] + dz * scaleD;
                    s_pos0[0] = s_winPos[0];
                    s_pos0[2] = s_winPos[2];
                    s_mid0[0] = mid[0];
                    s_mid0[2] = mid[2];
                }
            }
        }
    } else if (m == GEVR_MR_DIORAMA) {
        s_dioPos[0] = s_pos0[0] + (mid[0] - s_mid0[0]) * gain;
        s_dioPos[1] = s_pos0[1] + (mid[1] - s_mid0[1]) * gain;
        s_dioPos[2] = s_pos0[2] + (mid[2] - s_mid0[2]) * gain;

        /* Two-hand twist rotates the diorama tabletop directly like a board game! */
        const float horizSpan = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[2] - a[2]) * (b[2] - a[2]));
        if (horizSpan > 0.10f) {
            float dAng = handAngle - s_handAngle0;
            while (dAng >  MR_PI) dAng -= 2.0f * MR_PI;
            while (dAng < -MR_PI) dAng += 2.0f * MR_PI;
            s_dioYaw = s_dioYaw0 - dAng;
        }

        /* Spread hands apart to zoom IN (smaller scale divisor), pinch to zoom OUT */
        if (span > 0.08f && std::fabs(span - s_handSpan0) > 0.03f) {
            const float ratio = s_handSpan0 / span;
            VrMrDioramaScale = mr_clamp(s_val0 * ratio, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        }
        if (dt > 0.0f) {
            if (std::fabs(stickY) > 0.2f) {
                VrMrDioramaRadius = mr_clamp(VrMrDioramaRadius + stickY * 0.85f * dt,
                                             VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            }
        }
    }
}

static void mr_queue_haptic(int hand, float amp, float dur);
static float s_dioViewScale = 1.0f; /* View-mode sightline tunnel scale [0.4, 2.2] */

extern "C" float vr_mr_diorama_view_scale(void) {
    return s_dioViewScale;
}

extern "C" int vr_mr_cycle_roof_cut(void) {
    /* Cycle Dollhouse (1) -> View (2) -> Off (0) -> Dollhouse (1) */
    if (VrMrDioramaRoofCut == 1) VrMrDioramaRoofCut = 2;
    else if (VrMrDioramaRoofCut == 2) VrMrDioramaRoofCut = 0;
    else VrMrDioramaRoofCut = 1;
    mr_queue_haptic(0, 0.30f, 0.03f);
    return VrMrDioramaRoofCut;
}

extern "C" void vr_mr_grab_roof_height(float stickY, float dt) {
    if (!s_grabbing || !vr_mr_diorama_active() || dt <= 0.0f) return;
    if (std::fabs(stickY) <= 0.22f) return;
    if (VrMrDioramaRoofCut == 1) {
        /* Dollhouse mode: adjust global ceiling slice height (metres above Bond) */
        const float prev = mr_clamp(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX);
        const float next = mr_clamp(prev + stickY * 3.4f * dt, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX);
        VrMrDioramaRoofHeight = next;
        const bool hitDefault = (prev < 2.5f && next >= 2.5f) || (prev > 2.5f && next <= 2.5f);
        const bool hitBound   = (next <= VR_MR_DIORAMA_ROOF_MIN && prev > VR_MR_DIORAMA_ROOF_MIN)
                             || (next >= VR_MR_DIORAMA_ROOF_MAX && prev < VR_MR_DIORAMA_ROOF_MAX);
        if (hitDefault || hitBound) {
            mr_queue_haptic(0, 0.28f, 0.025f);
        }
    } else if (VrMrDioramaRoofCut == 2) {
        /* View mode: adjust headset sightline tunnel cutaway scale without hijacking back to Dollhouse */
        const float prev = s_dioViewScale;
        const float next = mr_clamp(prev + stickY * 0.90f * dt, 0.40f, 2.20f);
        s_dioViewScale = next;
        const bool hitDefault = (prev < 1.0f && next >= 1.0f) || (prev > 1.0f && next <= 1.0f);
        const bool hitBound   = (next <= 0.40f && prev > 0.40f) || (next >= 2.20f && prev < 2.20f);
        if (hitDefault || hitBound) {
            mr_queue_haptic(0, 0.28f, 0.025f);
        }
    }
}

/* ============================================================================
 * Tabletop Diorama Camera, Room Bounds & GPU Cutaway Clip Matrix
 * ============================================================================ */
static void mr_diorama_world_basis(float wRight[3], float wBack[3]);

extern "C" void vr_mr_diorama_set_stage_bounds(float minX, float maxX, float minZ, float maxZ) {
    if (maxX > minX + 10.0f && maxZ > minZ + 10.0f) {
        const bool changed = !s_dioStageBoundsValid
            || std::fabs(minX - s_dioStageMinX) > 20.0f || std::fabs(maxX - s_dioStageMaxX) > 20.0f
            || std::fabs(minZ - s_dioStageMinZ) > 20.0f || std::fabs(maxZ - s_dioStageMaxZ) > 20.0f;
        s_dioStageMinX = minX;
        s_dioStageMaxX = maxX;
        s_dioStageMinZ = minZ;
        s_dioStageMaxZ = maxZ;
        s_dioStageBoundsValid = true;
        if (changed) {
            s_dioSpecPanX = 0.0f;
            s_dioSpecPanZ = 0.0f;
            s_dioSpecAutoFitDone = false;
        }
    } else {
        s_dioStageBoundsValid = false;
    }
}

extern "C" void vr_mr_diorama_set_spectator_overview(int active) {
    const int on = active ? 1 : 0;
    if (on != s_dioSpecOverview) {
        s_dioSpecOverview = on;
        if (on) {
            s_dioSpecPanX = 0.0f;
            s_dioSpecPanZ = 0.0f;
            s_dioSpecAutoFitDone = false;
        }
    }
}

extern "C" int vr_mr_diorama_spectator_overview(void) {
    return s_dioSpecOverview;
}

extern "C" void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt) {
    if (!vr_mr_diorama_active() || s_grabbing || dt <= 0.0f) return;
    if (dt > 0.1f) dt = 0.1f;
    const float dz = 0.16f;
    auto shape = [dz](float v) -> float {
        const float a = std::fabs(v);
        if (a <= dz) return 0.0f;
        const float s = (a - dz) / (1.0f - dz);
        return v < 0.0f ? -s : s;
    };
    const float rx = shape(rightX);
    const float ry = shape(rightY);
    if (rx != 0.0f) {
        vr_mr_diorama_orbit(rx * 1.9f * dt);
    }
    if (ry != 0.0f) {
        const float cur = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        VrMrDioramaScale = mr_clamp(cur * std::exp(-ry * 1.15f * dt),
                                    VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    }
    if (s_dioSpecOverview != 0) {
        const float lx = shape(leftX);
        const float ly = shape(leftY);
        if (lx != 0.0f || ly != 0.0f) {
            float wRight[3], wBack[3];
            mr_diorama_world_basis(wRight, wBack);
            /* Viewer-aligned horizontal basis across the tabletop */
            float fwdX = -wBack[0], fwdZ = -wBack[2];
            float rightVx = wRight[0], rightVz = wRight[2];
            float yawDeg = 0.0f;
            if (vr_mr_diorama_viewer_yaw(&yawDeg)) {
                const float rad = yawDeg * (MR_PI / 180.0f);
                fwdX = -std::sin(rad);
                fwdZ =  std::cos(rad);
                /* Right vector = fwd x up(-Y? no, fwd x +Y in RH coords: (fwdZ, 0, -fwdX)) ->
                 * GoldenEye bondFwd=(-sin,0,cos), wRight=bondFwd x up=(-cos,0,-sin). */
                rightVx = -std::cos(rad);
                rightVz = -std::sin(rad);
            }
            const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
            const float speed = scale * MR_UNITS_PER_METRE * 1.4f;
            s_dioSpecPanX += (rightVx * lx + fwdX * ly) * speed * dt;
            s_dioSpecPanZ += (rightVz * lx + fwdZ * ly) * speed * dt;
            if (s_dioStageBoundsValid) {
                const float midX = 0.5f * (s_dioStageMinX + s_dioStageMaxX);
                const float midZ = 0.5f * (s_dioStageMinZ + s_dioStageMaxZ);
                const float halfX = 0.5f * (s_dioStageMaxX - s_dioStageMinX);
                const float halfZ = 0.5f * (s_dioStageMaxZ - s_dioStageMinZ);
                s_dioSpecPanX = mr_clamp(s_dioSpecPanX, -halfX, halfX);
                s_dioSpecPanZ = mr_clamp(s_dioSpecPanZ, -halfZ, halfZ);
                (void)midX; (void)midZ;
            }
        }
    }
}

extern "C" void vr_mr_diorama_set_focus(const float bondPos[3], float floorY,
                                        int isIndoor, float worldYawDeg) {
    bool snapped = false;
    if (!s_dioFocusValid) {
        snapped = true;
    } else {
        const float bdx = bondPos[0] - s_dioLastBond[0];
        const float bdy = floorY     - s_dioLastBond[1];
        const float bdz = bondPos[2] - s_dioLastBond[2];
        snapped = (bdx * bdx + bdy * bdy + bdz * bdz > 600.0f * 600.0f);
    }
    s_dioLastBond[0] = bondPos[0];
    s_dioLastBond[1] = floorY;
    s_dioLastBond[2] = bondPos[2];

    /* Keep the Diorama stage FIXED in space while playing twin-stick! Only capture
     * Bond's facing on initial entry, recenter, or stage spawn/teleport so pushing
     * the stick up starts pointing straight ahead down the level. */
    if (!s_dioStageYawSet || snapped) {
        s_dioWorldYaw = worldYawDeg * (MR_PI / 180.0f);
        s_dioStageYawSet = true;
    }

    float targetX = bondPos[0];
    float targetZ = bondPos[2];
    if (s_dioSpecOverview != 0 && s_dioStageBoundsValid) {
        const float midX = 0.5f * (s_dioStageMinX + s_dioStageMaxX);
        const float midZ = 0.5f * (s_dioStageMinZ + s_dioStageMaxZ);
        if (!s_dioSpecAutoFitDone) {
            const float radM = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            const float spanX = s_dioStageMaxX - s_dioStageMinX;
            const float spanZ = s_dioStageMaxZ - s_dioStageMinZ;
            const float maxSpan = std::max(spanX, spanZ);
            const float denom = 2.0f * radM * 0.90f * MR_UNITS_PER_METRE;
            if (denom > 1.0f && maxSpan > 10.0f) {
                VrMrDioramaScale = mr_clamp(maxSpan / denom, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
            }
            s_dioSpecPanX = 0.0f;
            s_dioSpecPanZ = 0.0f;
            s_dioSpecAutoFitDone = true;
            snapped = true;
        }
        targetX = midX + s_dioSpecPanX;
        targetZ = midZ + s_dioSpecPanZ;
    } else if (s_dioStageBoundsValid) {
        float wRight[3], wBack[3];
        mr_diorama_world_basis(wRight, wBack);
        const float scale  = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        const float radM   = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
        const float halfXZ = radM * scale * MR_UNITS_PER_METRE;

        /* Project the 4 stage XZ corners onto diorama Right and Back axes so clamping
         * works cleanly at any stage orientation or user orbit angle. */
        const float cx[2] = { s_dioStageMinX, s_dioStageMaxX };
        const float cz[2] = { s_dioStageMinZ, s_dioStageMaxZ };
        float sMinR = 1e30f, sMaxR = -1e30f, sMinB = 1e30f, sMaxB = -1e30f;
        for (int ix = 0; ix < 2; ix++) {
            for (int iz = 0; iz < 2; iz++) {
                const float pr = cx[ix] * wRight[0] + cz[iz] * wRight[2];
                const float pb = cx[ix] * wBack[0]  + cz[iz] * wBack[2];
                if (pr < sMinR) sMinR = pr;
                if (pr > sMaxR) sMaxR = pr;
                if (pb < sMinB) sMinB = pb;
                if (pb > sMaxB) sMaxB = pb;
            }
        }
        const float bondR = bondPos[0] * wRight[0] + bondPos[2] * wRight[2];
        const float bondB = bondPos[0] * wBack[0]  + bondPos[2] * wBack[2];
        const float padEdge  = halfXZ * 0.88f;
        const float keepBond = halfXZ * 0.72f;

        /* Center smaller stages completely; on larger stages, bias forward into the
         * level (-wBack) and clamp against stage edges so empty void never wastes half
         * the diorama tabletop while keeping Bond comfortably inside the active area. */
        float fR = bondR;
        if (sMaxR - sMinR <= 2.0f * padEdge) {
            fR = 0.5f * (sMinR + sMaxR);
        } else {
            fR = mr_clamp(fR, sMinR + padEdge, sMaxR - padEdge);
        }
        fR = mr_clamp(fR, bondR - keepBond, bondR + keepBond);

        float fB = bondB - halfXZ * 0.35f;
        if (sMaxB - sMinB <= 2.0f * padEdge) {
            fB = 0.5f * (sMinB + sMaxB);
        } else {
            fB = mr_clamp(fB, sMinB + padEdge, sMaxB - padEdge);
        }
        fB = mr_clamp(fB, bondB - keepBond, bondB + keepBond);

        targetX = fR * wRight[0] + fB * wBack[0];
        targetZ = fR * wRight[2] + fB * wBack[2];
    }

    if (!s_dioFocusValid || snapped) {
        s_dioFocus[0] = targetX;
        s_dioFocus[1] = floorY;
        s_dioFocus[2] = targetZ;
        s_dioFocusValid = true;
    } else {
        const float alpha = 0.16f;
        s_dioFocus[0] += (targetX - s_dioFocus[0]) * alpha;
        s_dioFocus[1] += (floorY  - s_dioFocus[1]) * alpha;
        s_dioFocus[2] += (targetZ - s_dioFocus[2]) * alpha;
    }
    s_dioFloorY = s_dioFocus[1];
    s_dioIndoor = isIndoor ? 1 : 0;
}

static void mr_diorama_world_basis(float wRight[3], float wBack[3]) {
    const float yaw = s_dioWorldYaw + s_dioUserYaw;
    const float cw = std::cos(yaw);
    const float sw = std::sin(yaw);
    /* GoldenEye Bond forward is (-sin(yaw), 0, +cos(yaw)).
     * Viewer stands behind Bond (+wBack = -bondFwd) looking over his back into
     * the level; right-handed basis wRight = bondFwd x up = (-cos(yaw), 0, -sin(yaw)). */
    wRight[0] = -cw; wRight[1] = 0.0f; wRight[2] = -sw;
    wBack[0]  =  sw; wBack[1]  = 0.0f; wBack[2]  = -cw;
}

extern "C" int vr_mr_diorama_viewer_yaw(float *yawDegOut) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid || !yawDegOut) {
        return 0;
    }
    if (!s_dioPlaced && s_headValid) {
        mr_place_diorama();
    }
    /* Direction across the tabletop away from the viewer (head -> diorama center,
     * falling back to headset horizontal forward if leaning directly overhead). */
    float vx = 0.0f, vz = -1.0f;
    if (s_headValid) {
        const float dx = s_dioPos[0] - s_headPos[0];
        const float dz = s_dioPos[2] - s_headPos[2];
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.14f) {
            vx = dx / len;
            vz = dz / len;
        } else {
            mr_head_forward_xz(vx, vz);
        }
    }
    const float cd = std::cos(s_dioYaw);
    const float sd = std::sin(s_dioYaw);
    const float lx =  vx * cd - vz * sd;
    const float lz =  vx * sd + vz * cd;

    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);
    const float wx = lx * wRight[0] + lz * wBack[0];
    const float wz = lx * wRight[2] + lz * wBack[2];

    float deg = mr_atan2(-wx, wz) * (180.0f / MR_PI);
    while (deg < 0.0f)    deg += 360.0f;
    while (deg >= 360.0f) deg -= 360.0f;
    *yawDegOut = deg;
    return 1;
}

extern "C" void vr_mr_diorama_orbit(float deltaRad) {
    if (!vr_mr_diorama_active()) return;
    s_dioUserYaw += deltaRad;
    while (s_dioUserYaw >  MR_PI) s_dioUserYaw -= 2.0f * MR_PI;
    while (s_dioUserYaw < -MR_PI) s_dioUserYaw += 2.0f * MR_PI;
}

extern "C" int vr_mr_diorama_camera(float camPos[3], float camLook[3], float camUp[3],
                                    float *worldScaleOut) {
    if (!vr_mr_diorama_active() || !s_headValid || !s_dioFocusValid) {
        return 0;
    }
    if (!s_dioPlaced) mr_place_diorama();

    const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float unitsPerRealMetre = scale * MR_UNITS_PER_METRE;

    /* Tabletop basis in OpenXR play space */
    const float cd = std::cos(s_dioYaw);
    const float sd = std::sin(s_dioYaw);
    /* dx_xr = (cd, 0, -sd), dy_xr = (0, 1, 0), dz_xr = (sd, 0, cd) */
    const float rx = s_headPos[0] - s_dioPos[0];
    const float ry = s_headPos[1] - s_dioPos[1];
    const float rz = s_headPos[2] - s_dioPos[2];
    const float tx =  rx * cd - rz * sd;
    const float ty =  ry;
    const float tz =  rx * sd + rz * cd;

    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);

    camPos[0] = s_dioFocus[0] + unitsPerRealMetre * (tx * wRight[0] + tz * wBack[0]);
    camPos[1] = s_dioFloorY   + unitsPerRealMetre * ty;
    camPos[2] = s_dioFocus[2] + unitsPerRealMetre * (tx * wRight[2] + tz * wBack[2]);

    /* Transform raw OpenXR head forward (-Z) and up (+Y) into tabletop-local, then world */
    const float fwdLocal[3] = { 0.0f, 0.0f, -1.0f };
    const float upLocal[3]  = { 0.0f, 1.0f,  0.0f };
    float fwdXr[3], upXr[3];
    mr_quat_rotate(s_headQuat, fwdLocal, fwdXr);
    mr_quat_rotate(s_headQuat, upLocal,  upXr);

    const float fxL =  fwdXr[0] * cd - fwdXr[2] * sd;
    const float fyL =  fwdXr[1];
    const float fzL =  fwdXr[0] * sd + fwdXr[2] * cd;

    const float uxL =  upXr[0] * cd - upXr[2] * sd;
    const float uyL =  upXr[1];
    const float uzL =  upXr[0] * sd + upXr[2] * cd;

    camLook[0] = fxL * wRight[0] + fzL * wBack[0];
    camLook[1] = fyL;
    camLook[2] = fxL * wRight[2] + fzL * wBack[2];

    camUp[0] = uxL * wRight[0] + uzL * wBack[0];
    camUp[1] = uyL;
    camUp[2] = uxL * wRight[2] + uzL * wBack[2];

    if (worldScaleOut) {
        *worldScaleOut = unitsPerRealMetre;
    }
    return 1;
}

extern "C" int vr_mr_diorama_bounds(float minWorld[3], float maxWorld[3]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid) {
        return 0;
    }
    const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float radM  = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    /* Rotated square half-extent expanded by sqrt(2) for conservative world AABB */
    const float halfXZ = radM * scale * MR_UNITS_PER_METRE * 1.42f;
    const float roofTopU = std::max(MR_INDOOR_ROOF_SLICE_UNITS,
                                    mr_clamp(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) * MR_UNITS_PER_METRE + 25.0f);
    const float topY   = (s_dioIndoor && VrMrDioramaRoofCut == 1)
        ? roofTopU
        : MR_OUTDOOR_TOP_UNITS;

    minWorld[0] = s_dioFocus[0] - halfXZ;
    minWorld[1] = s_dioFloorY   - MR_DIORAMA_BELOW_FLOOR;
    minWorld[2] = s_dioFocus[2] - halfXZ;

    maxWorld[0] = s_dioFocus[0] + halfXZ;
    maxWorld[1] = s_dioFloorY   + topY;
    maxWorld[2] = s_dioFocus[2] + halfXZ;
    return 1;
}

extern "C" int vr_mr_clip_matrix(const float camPos[3], const float camLook[3], const float camUp[3],
                                 float visScale, float outMat[16]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid || visScale <= 1e-6f) {
        return 0;
    }
    /* Reconstruct camera orthonormal basis in GoldenEye world space:
     *   cam_right = normalize(camLook x camUp)
     *   cam_up_o  = cam_right x camLook
     *   cam_back  = -normalize(camLook)
     * View-space point V = (Vx, Vy, Vz) maps back to world space:
     *   P = camPos + (Vx * cam_right + Vy * cam_up_o + Vz * cam_back) / visScale */
    float fLen = std::sqrt(camLook[0] * camLook[0] + camLook[1] * camLook[1] + camLook[2] * camLook[2]);
    if (fLen < 1e-6f) return 0;
    const float f[3] = { camLook[0] / fLen, camLook[1] / fLen, camLook[2] / fLen };

    float r[3] = {
        f[1] * camUp[2] - f[2] * camUp[1],
        f[2] * camUp[0] - f[0] * camUp[2],
        f[0] * camUp[1] - f[1] * camUp[0]
    };
    float rLen = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (rLen < 1e-6f) return 0;
    r[0] /= rLen; r[1] /= rLen; r[2] /= rLen;

    const float u[3] = {
        r[1] * f[2] - r[2] * f[1],
        r[2] * f[0] - r[0] * f[2],
        r[0] * f[1] - r[1] * f[0]
    };
    const float b[3] = { -f[0], -f[1], -f[2] };

    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);

    const float scale   = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float radM    = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    const float halfXZ  = radM * scale * MR_UNITS_PER_METRE;
    const float yMin    = s_dioFloorY - MR_DIORAMA_BELOW_FLOOR;
    const float roofTopU = std::max(MR_INDOOR_ROOF_SLICE_UNITS,
                                    mr_clamp(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) * MR_UNITS_PER_METRE + 25.0f);
    const float yMax    = s_dioFloorY + ((s_dioIndoor && VrMrDioramaRoofCut == 1)
        ? roofTopU
        : MR_OUTDOOR_TOP_UNITS);
    const float yMid    = 0.5f * (yMin + yMax);
    const float yHalf   = 0.5f * (yMax - yMin);
    if (halfXZ < 1.0f || yHalf < 1.0f) return 0;

    const float invXZ = 1.0f / (halfXZ * visScale);
    const float invY  = 1.0f / (yHalf  * visScale);
    const float ox = camPos[0] - s_dioFocus[0];
    const float oy = camPos[1] - yMid;
    const float oz = camPos[2] - s_dioFocus[2];

    auto dot3 = [](const float a[3], const float c[3]) {
        return a[0] * c[0] + a[1] * c[1] + a[2] * c[2];
    };

    /* Column-major 4x4 matrix for GLSL: clip = outMat * vec4(V, 1.0)
     *   clip.x = dot(P - focus, wRight) / halfXZ
     *   clip.y = (P.y - yMid) / yHalf
     *   clip.z = dot(P - focus, wBack) / halfXZ */
    outMat[0]  = dot3(r, wRight) * invXZ;
    outMat[1]  = r[1] * invY;
    outMat[2]  = dot3(r, wBack) * invXZ;
    outMat[3]  = 0.0f;

    outMat[4]  = dot3(u, wRight) * invXZ;
    outMat[5]  = u[1] * invY;
    outMat[6]  = dot3(u, wBack) * invXZ;
    outMat[7]  = 0.0f;

    outMat[8]  = dot3(b, wRight) * invXZ;
    outMat[9]  = b[1] * invY;
    outMat[10] = dot3(b, wBack) * invXZ;
    outMat[11] = 0.0f;

    outMat[12] = (ox * wRight[0] + oz * wRight[2]) / halfXZ;
    outMat[13] = oy / yHalf;
    outMat[14] = (ox * wBack[0]  + oz * wBack[2])  / halfXZ;
    outMat[15] = 1.0f;
    return 1;
}

extern "C" int vr_mr_diorama_occlusion(const float camPos[3], const float bondPos[3],
                                       float outCam[4], float outBond[4]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid || !camPos || !bondPos || !outCam || !outBond) {
        return 0;
    }
    if (VrMrDioramaRoofCut == 0) {
        return 0;
    }
    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);

    const float scale  = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float radM   = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    const float halfXZ = radM * scale * MR_UNITS_PER_METRE;
    const float yMin   = s_dioFloorY - MR_DIORAMA_BELOW_FLOOR;
    const float roofTopU = std::max(MR_INDOOR_ROOF_SLICE_UNITS,
                                    mr_clamp(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) * MR_UNITS_PER_METRE + 25.0f);
    const float yMax   = s_dioFloorY + ((s_dioIndoor && VrMrDioramaRoofCut == 1) ? roofTopU : MR_OUTDOOR_TOP_UNITS);
    const float yMid   = 0.5f * (yMin + yMax);
    const float yHalf  = 0.5f * (yMax - yMin);
    if (halfXZ < 1.0f || yHalf < 1.0f) return 0;

    const float cx = camPos[0] - s_dioFocus[0];
    const float cz = camPos[2] - s_dioFocus[2];
    const float bx = bondPos[0] - s_dioFocus[0];
    const float bz = bondPos[2] - s_dioFocus[2];

    outCam[0]  = (cx * wRight[0] + cz * wRight[2]) / halfXZ;
    outCam[1]  = (camPos[1] - yMid) / yHalf;
    outCam[2]  = (cx * wBack[0]  + cz * wBack[2])  / halfXZ;
    outCam[3]  = yHalf / halfXZ; /* isotropic Y ratio; > 0 enables sightline fade */

    /* Pass Bond's floor point + exact 1.0-game-metre scale (100 / halfXZ) so the
     * fragment shader can run dollhouse ceiling slicing + view-facing cutaway on
     * room/mountain geometry without ever clipping Bond, guards, or props. */
    outBond[0] = (bx * wRight[0] + bz * wRight[2]) / halfXZ;
    outBond[1] = (s_dioFloorY - yMid) / yHalf;
    outBond[2] = (bx * wBack[0]  + bz * wBack[2])  / halfXZ;
    outBond[3] = MR_UNITS_PER_METRE / halfXZ;
    /* 2 = Dollhouse (global ceiling cutoff + view cutaway), 1 = View-facing cutaway only */
    return (VrMrDioramaRoofCut == 1) ? 2 : 1;
}

/* ============================================================================
 * Room-Space Scene Surfaces (Meta Quest Space Setup / XR_FB_scene)
 * ============================================================================ */
struct MrScenePlatform {
    float cx, topY, cz;
    float halfX, halfZ;
    float cosY, sinY;
    float height;
    int   isFloor;
};

struct MrSceneWall {
    float x0, z0, x1, z1;
    float minY, maxY;
};

static constexpr int MR_SCENE_MAX_PLATFORMS = 64;
static constexpr int MR_SCENE_MAX_WALLS     = 64;
static MrScenePlatform s_platforms[MR_SCENE_MAX_PLATFORMS];
static int             s_platformCount = 0;
static MrSceneWall     s_walls[MR_SCENE_MAX_WALLS];
static int             s_wallCount = 0;
static float           s_sceneFloorY = 0.0f;
static bool            s_sceneHasFloor = false;
static unsigned int    s_sceneVersion = 1u;

extern "C" void vr_mr_scene_clear(void) {
    s_platformCount = 0;
    s_wallCount = 0;
    s_sceneHasFloor = false;
    s_sceneFloorY = 0.0f;
    s_sceneVersion++;
}

extern "C" void vr_mr_scene_set_floor_y(float floorY) {
    s_sceneFloorY = floorY;
    s_sceneHasFloor = true;
    s_sceneVersion++;
}

extern "C" void vr_mr_scene_add_platform(float cx, float topY, float cz,
                                         float halfX, float halfZ, float yawRad,
                                         float height, int isFloor) {
    if (halfX < 0.04f || halfZ < 0.04f) return;
    if (isFloor && !s_sceneHasFloor) {
        s_sceneFloorY = topY;
        s_sceneHasFloor = true;
    }
    if (s_platformCount >= MR_SCENE_MAX_PLATFORMS) return;
    MrScenePlatform &p = s_platforms[s_platformCount++];
    p.cx = cx; p.topY = topY; p.cz = cz;
    p.halfX = halfX; p.halfZ = halfZ;
    p.cosY = std::cos(yawRad);
    p.sinY = std::sin(yawRad);
    p.height = height > 0.02f ? height : 0.05f;
    p.isFloor = isFloor ? 1 : 0;
    s_sceneVersion++;
}

extern "C" void vr_mr_scene_add_wall(float x0, float z0, float x1, float z1,
                                     float minY, float maxY) {
    const float dx = x1 - x0, dz = z1 - z0;
    if (dx * dx + dz * dz < 0.01f) return;
    if (s_wallCount >= MR_SCENE_MAX_WALLS) return;
    MrSceneWall &w = s_walls[s_wallCount++];
    w.x0 = x0; w.z0 = z0; w.x1 = x1; w.z1 = z1;
    w.minY = minY; w.maxY = maxY;
    s_sceneVersion++;
}

extern "C" int vr_mr_scene_platform_count(void) { return s_platformCount; }
extern "C" int vr_mr_scene_wall_count(void)     { return s_wallCount; }
extern "C" unsigned int vr_mr_scene_version(void) { return s_sceneVersion; }

extern "C" int vr_mr_scene_export_mesh(float unitsPerPlayM,
                                       float *outVerts, int maxVerts,
                                       int *outIndices, int maxTris,
                                       int *outVertCount, int *outTriCount) {
    if (!outVerts || !outIndices || !outVertCount || !outTriCount || unitsPerPlayM <= 1e-3f) {
        return 0;
    }
    int nv = 0, nt = 0;
    auto pushQuad = [&](const float a[3], const float b[3], const float c[3], const float d[3]) {
        if (nv + 4 > maxVerts || nt + 2 > maxTris) return;
        const int base = nv;
        const float *pts[4] = { a, b, c, d };
        for (int k = 0; k < 4; k++) {
            outVerts[(nv + k) * 3 + 0] = pts[k][0] * unitsPerPlayM;
            outVerts[(nv + k) * 3 + 1] = pts[k][1] * unitsPerPlayM;
            outVerts[(nv + k) * 3 + 2] = pts[k][2] * unitsPerPlayM;
        }
        nv += 4;
        outIndices[nt * 3 + 0] = base + 0;
        outIndices[nt * 3 + 1] = base + 1;
        outIndices[nt * 3 + 2] = base + 2;
        nt++;
        outIndices[nt * 3 + 0] = base + 0;
        outIndices[nt * 3 + 1] = base + 2;
        outIndices[nt * 3 + 2] = base + 3;
        nt++;
    };

    /* Always emit a wide physical room floor plane so Jolt ragdolls always land cleanly */
    const float fx = s_headValid ? s_headPos[0] : 0.0f;
    const float fz = s_headValid ? s_headPos[2] : 0.0f;
    const float fExt = 8.0f;
    const float fa[3] = { fx - fExt, s_sceneFloorY, fz - fExt };
    const float fb[3] = { fx - fExt, s_sceneFloorY, fz + fExt };
    const float fc[3] = { fx + fExt, s_sceneFloorY, fz + fExt };
    const float fd[3] = { fx + fExt, s_sceneFloorY, fz - fExt };
    pushQuad(fa, fb, fc, fd);

    /* Export Quest Space Setup furniture boxes (desks, tables, couches, beds) */
    for (int i = 0; i < s_platformCount; i++) {
        const MrScenePlatform &p = s_platforms[i];
        const float yTop = p.topY;
        const float yBot = p.topY - (p.height > 0.02f ? p.height : 0.05f);
        auto corner = [&](float sx, float sz, float y, float out[3]) {
            const float lx = sx * p.halfX;
            const float lz = sz * p.halfZ;
            out[0] = p.cx + lx * p.cosY - lz * p.sinY;
            out[1] = y;
            out[2] = p.cz + lx * p.sinY + lz * p.cosY;
        };
        float t0[3], t1[3], t2[3], t3[3];
        corner(-1.0f, -1.0f, yTop, t0);
        corner(-1.0f,  1.0f, yTop, t1);
        corner( 1.0f,  1.0f, yTop, t2);
        corner( 1.0f, -1.0f, yTop, t3);
        pushQuad(t0, t1, t2, t3);

        if (!p.isFloor) {
            float b0[3], b1[3], b2[3], b3[3];
            corner(-1.0f, -1.0f, yBot, b0);
            corner(-1.0f,  1.0f, yBot, b1);
            corner( 1.0f,  1.0f, yBot, b2);
            corner( 1.0f, -1.0f, yBot, b3);
            pushQuad(b0, b1, t1, t0);
            pushQuad(b1, b2, t2, t1);
            pushQuad(b2, b3, t3, t2);
            pushQuad(b3, b0, t0, t3);
        }
    }

    /* Export Quest Space Setup room walls */
    for (int i = 0; i < s_wallCount; i++) {
        const MrSceneWall &w = s_walls[i];
        const float wa[3] = { w.x0, w.minY, w.z0 };
        const float wb[3] = { w.x1, w.minY, w.z1 };
        const float wc[3] = { w.x1, w.maxY, w.z1 };
        const float wd[3] = { w.x0, w.maxY, w.z0 };
        pushQuad(wa, wb, wc, wd);
    }

    *outVertCount = nv;
    *outTriCount  = nt;
    return nt > 0 ? 1 : 0;
}

extern "C" float vr_mr_scene_support_y(float x, float z, float footY, float maxStepUp) {
    float best = s_sceneFloorY;
    const float ceiling = footY + maxStepUp;
    for (int i = 0; i < s_platformCount; i++) {
        const MrScenePlatform &p = s_platforms[i];
        if (p.topY > ceiling || p.topY < best) continue;
        const float dx = x - p.cx;
        const float dz = z - p.cz;
        const float lx =  dx * p.cosY + dz * p.sinY;
        const float lz = -dx * p.sinY + dz * p.cosY;
        if (std::fabs(lx) <= p.halfX + 0.03f && std::fabs(lz) <= p.halfZ + 0.03f) {
            best = p.topY;
        }
    }
    return best;
}

extern "C" void vr_mr_scene_resolve_walls(float pos[3], float radius, float maxStepUp) {
    if (!pos) return;
    const float r = radius > 0.02f ? radius : 0.06f;

    /* Push out of vertical wall segments */
    for (int i = 0; i < s_wallCount; i++) {
        const MrSceneWall &w = s_walls[i];
        if (pos[1] + 0.25f < w.minY || pos[1] > w.maxY) continue;
        const float vx = w.x1 - w.x0;
        const float vz = w.z1 - w.z0;
        const float len2 = vx * vx + vz * vz;
        if (len2 < 1e-5f) continue;
        float t = ((pos[0] - w.x0) * vx + (pos[2] - w.z0) * vz) / len2;
        t = mr_clamp(t, 0.0f, 1.0f);
        const float cx = w.x0 + vx * t;
        const float cz = w.z0 + vz * t;
        const float dx = pos[0] - cx;
        const float dz = pos[2] - cz;
        const float d2 = dx * dx + dz * dz;
        if (d2 < r * r && d2 > 1e-8f) {
            const float d = std::sqrt(d2);
            const float push = (r - d);
            pos[0] += (dx / d) * push;
            pos[2] += (dz / d) * push;
        }
    }

    /* Push out of sides of solid furniture boxes taller than step-up height */
    for (int i = 0; i < s_platformCount; i++) {
        const MrScenePlatform &p = s_platforms[i];
        if (p.isFloor) continue;
        const float botY = p.topY - p.height;
        if (pos[1] >= p.topY - maxStepUp || pos[1] + 0.25f <= botY) continue;
        const float dx = pos[0] - p.cx;
        const float dz = pos[2] - p.cz;
        const float lx =  dx * p.cosY + dz * p.sinY;
        const float lz = -dx * p.sinY + dz * p.cosY;
        const float ex = p.halfX + r;
        const float ez = p.halfZ + r;
        if (std::fabs(lx) < ex && std::fabs(lz) < ez) {
            const float penX = ex - std::fabs(lx);
            const float penZ = ez - std::fabs(lz);
            float nlx = lx, nlz = lz;
            if (penX < penZ) nlx = (lx >= 0.0f ? ex : -ex);
            else             nlz = (lz >= 0.0f ? ez : -ez);
            pos[0] = p.cx + nlx * p.cosY - nlz * p.sinY;
            pos[2] = p.cz + nlx * p.sinY + nlz * p.cosY;
        }
    }

    /* Soft play-area tether when no walls enclose the room */
    if (s_wallCount == 0 && s_headValid) {
        const float dx = pos[0] - s_headPos[0];
        const float dz = pos[2] - s_headPos[2];
        const float d2 = dx * dx + dz * dz;
        const float maxR = 3.5f;
        if (d2 > maxR * maxR) {
            const float inv = maxR / std::sqrt(d2);
            pos[0] = s_headPos[0] + dx * inv;
            pos[2] = s_headPos[2] + dz * inv;
        }
    }
}

/* ============================================================================
 * Plucked Room-Space Characters (Bond + Enemies) & Visual Tracers
 * ============================================================================ */
static constexpr int MR_MAX_CANDIDATES = 48;
static constexpr int MR_MAX_TRACERS    = 16;

struct MrPluckCandidate {
    int   entityId;
    int   isBond;
    float playPos[3];
    float heightM;   /* full body height in play-space metres for full-body capsule targeting */
    float winDir[3]; /* unit ray direction in play space from head (Window mode) */
    int   hasPlayPos;
    int   hasWinDir;
};

struct MrRoomTracer {
    float a[3], b[3];
    float r, g, colB;
    float ttl, maxTtl;
};

static GevrMrRoomActor s_roomActors[VR_MR_ROOM_MAX_ACTORS];
static MrPluckCandidate s_cands[MR_MAX_CANDIDATES];
static int              s_candCount = 0;
static MrRoomTracer     s_tracers[MR_MAX_TRACERS];

static float s_prevTip[2][3];
static bool  s_prevTipValid[2] = { false, false };
static float s_handVel[2][3]   = {};
static int   s_prevGrip[2]     = { 0, 0 };
static int   s_hoverKind[2]    = { 0, 0 }; /* 0 none, 1 candidate, 2 room actor */
static int   s_hoverIdx[2]     = { -1, -1 };
static float s_hoverPos[2][3]  = {};
static float s_hoverRayA[2][3] = {};
static float s_hoverRayB[2][3] = {};
static bool  s_hoverDrawRay[2] = { false, false };
static int   s_lastHoverId[2]  = { -1, -1 };
static float s_hapticAmp[2]    = { 0.0f, 0.0f };
static float s_hapticDur[2]    = { 0.0f, 0.0f };
static bool  s_heldOverReturn[2] = { false, false };
static float s_gripHoldTime[2]   = { 0.0f, 0.0f };
static bool  s_gripPluckDone[2]  = { false, false };
static float s_actorHoldAge[VR_MR_ROOM_MAX_ACTORS] = {};
static float s_actorHoldQuat[VR_MR_ROOM_MAX_ACTORS][4] = {};
static float s_actorGrabRelQuat[VR_MR_ROOM_MAX_ACTORS][4] = {};
static bool  s_actorUseQuat[VR_MR_ROOM_MAX_ACTORS] = {};
static float s_actorMuzzlePos[VR_MR_ROOM_MAX_ACTORS][3] = {};
static bool  s_actorMuzzleValid[VR_MR_ROOM_MAX_ACTORS] = {};
struct MrGuardWeapon {
    int   isAuto;
    float shotInterval;
    int   burstMin;
    int   burstMax;
    float burstPause;
    int   magSize;
    int   ammoInMag;
    int   burstLeft;
    int   burstSeed;
    float actionTimer;
    int   actionMode; /* VR_MR_GUARD_ACT_* */
    float rollDirX, rollDirZ;
};
static MrGuardWeapon s_guardWep[VR_MR_ROOM_MAX_ACTORS] = {};
static unsigned int  s_mrCombatRng = 0x51a7c3d9u;
static inline unsigned int mr_rng_next(void) {
    s_mrCombatRng = s_mrCombatRng * 1664525u + 1013904223u;
    return s_mrCombatRng >> 8;
}
static float s_pluckAimStick[2] = { 0.0f, 0.0f };
static unsigned int s_roomClearCount = 0u;
static float s_offHandCurl       = 0.0f; /* 0 = open, 0.45 = hover pinch, 1 = gripping/holding */

static inline void mr_quat_inv_rotate(const float q[4], const float v[3], float out[3]) {
    const float qi[4] = { -q[0], -q[1], -q[2], q[3] };
    mr_quat_rotate(qi, v, out);
}

static void mr_queue_haptic(int hand, float amp, float dur) {
    if (hand < 0 || hand > 1) return;
    if (amp > s_hapticAmp[hand]) {
        s_hapticAmp[hand] = amp;
        s_hapticDur[hand] = dur;
    }
}

extern "C" int vr_mr_pluck_take_haptic(int hand, float *ampOut, float *durOut) {
    if (hand < 0 || hand > 1 || s_hapticAmp[hand] <= 0.0f) return 0;
    if (ampOut) *ampOut = s_hapticAmp[hand];
    if (durOut) *durOut = s_hapticDur[hand];
    s_hapticAmp[hand] = 0.0f;
    s_hapticDur[hand] = 0.0f;
    return 1;
}

static void mr_spawn_tracer(const float a[3], const float b[3], float r, float g, float bl, float ttl) {
    int slot = 0;
    float minTtl = 1e9f;
    for (int i = 0; i < MR_MAX_TRACERS; i++) {
        if (s_tracers[i].ttl <= 0.0f) { slot = i; break; }
        if (s_tracers[i].ttl < minTtl) { minTtl = s_tracers[i].ttl; slot = i; }
    }
    MrRoomTracer &tr = s_tracers[slot];
    tr.a[0] = a[0]; tr.a[1] = a[1]; tr.a[2] = a[2];
    tr.b[0] = b[0]; tr.b[1] = b[1]; tr.b[2] = b[2];
    tr.r = r; tr.g = g; tr.colB = bl;
    tr.ttl = ttl; tr.maxTtl = ttl;
}

extern "C" void vr_mr_room_clear(void) {
    std::memset(s_roomActors, 0, sizeof(s_roomActors));
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) s_roomActors[i].heldHand = -1;
    std::memset(s_tracers, 0, sizeof(s_tracers));
    s_candCount = 0;
    s_hoverKind[0] = s_hoverKind[1] = 0;
    s_hoverIdx[0]  = s_hoverIdx[1]  = -1;
    s_lastHoverId[0] = s_lastHoverId[1] = -1;
    s_heldOverReturn[0] = s_heldOverReturn[1] = false;
    s_gripHoldTime[0] = s_gripHoldTime[1] = 0.0f;
    s_gripPluckDone[0] = s_gripPluckDone[1] = false;
    std::memset(s_actorHoldAge, 0, sizeof(s_actorHoldAge));
    std::memset(s_actorUseQuat, 0, sizeof(s_actorUseQuat));
    std::memset(s_actorMuzzleValid, 0, sizeof(s_actorMuzzleValid));
    std::memset(s_guardWep, 0, sizeof(s_guardWep));
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        s_actorHoldQuat[i][0] = s_actorHoldQuat[i][1] = s_actorHoldQuat[i][2] = 0.0f;
        s_actorHoldQuat[i][3] = 1.0f;
        s_actorGrabRelQuat[i][0] = s_actorGrabRelQuat[i][1] = s_actorGrabRelQuat[i][2] = 0.0f;
        s_actorGrabRelQuat[i][3] = 1.0f;
    }
    s_offHandCurl = 0.0f;
    s_roomClearCount++;
}

extern "C" unsigned int vr_mr_room_clear_count(void) {
    return s_roomClearCount;
}

extern "C" void vr_mr_reset_scene(void) {
    vr_mr_room_clear();
    s_dioUserYaw = 0.0f;
    s_dioStageYawSet = false;
    s_dioSpecPanX = 0.0f;
    s_dioSpecPanZ = 0.0f;
    s_dioSpecAutoFitDone = false;
    mr_queue_haptic(0, 0.45f, 0.05f);
    MR_LOGI("mr_room: scene reset (all plucked characters returned & diorama spin cleared)");
}

extern "C" void vr_mr_pluck_set_aim(float aimX, float aimY) {
    s_pluckAimStick[0] = aimX;
    s_pluckAimStick[1] = aimY;
}

extern "C" void vr_mr_room_set_muzzle(int slot, const float muzzlePlay[3]) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !muzzlePlay) return;
    s_actorMuzzlePos[slot][0] = muzzlePlay[0];
    s_actorMuzzlePos[slot][1] = muzzlePlay[1];
    s_actorMuzzlePos[slot][2] = muzzlePlay[2];
    s_actorMuzzleValid[slot] = true;
}

extern "C" void vr_mr_room_set_guard_weapon(int slot, int isAuto, float shotIntervalSec,
                                            int burstMin, int burstMax, float burstPauseSec,
                                            int magSize) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS) return;
    MrGuardWeapon &w = s_guardWep[slot];
    const int wantMag = magSize > 0 ? magSize : 30;
    if (w.magSize != wantMag) {
        w.magSize   = wantMag;
        w.ammoInMag = wantMag;
    }
    w.isAuto       = isAuto ? 1 : 0;
    w.shotInterval = mr_clamp(shotIntervalSec, 0.05f, 1.50f);
    w.burstMin     = burstMin > 0 ? burstMin : 1;
    w.burstMax     = burstMax >= w.burstMin ? burstMax : w.burstMin;
    w.burstPause   = mr_clamp(burstPauseSec, 0.40f, 3.0f);
}

extern "C" int vr_mr_world_to_play(const float worldPos[3], float outPlay[3]) {
    if (!vr_mr_diorama_active() || !s_dioPlaced || !s_dioFocusValid || !worldPos || !outPlay) {
        return 0;
    }
    const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float invUnitsPerM = 1.0f / (scale * MR_UNITS_PER_METRE);

    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);

    const float dx = worldPos[0] - s_dioFocus[0];
    const float dy = worldPos[1] - s_dioFloorY;
    const float dz = worldPos[2] - s_dioFocus[2];

    const float tx = (dx * wRight[0] + dz * wRight[2]) * invUnitsPerM;
    const float ty = dy * invUnitsPerM;
    const float tz = (dx * wBack[0]  + dz * wBack[2])  * invUnitsPerM;

    const float cd = std::cos(s_dioYaw);
    const float sd = std::sin(s_dioYaw);
    outPlay[0] = s_dioPos[0] + tx * cd + tz * sd;
    outPlay[1] = s_dioPos[1] + ty;
    outPlay[2] = s_dioPos[2] - tx * sd + tz * cd;
    return 1;
}

static bool mr_point_in_return_zone(const float p[3]) {
    const int m = vr_mr_mode();
    if (m == GEVR_MR_DIORAMA && s_dioPlaced) {
        const float r = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
        const float cd = std::cos(s_dioYaw);
        const float sd = std::sin(s_dioYaw);
        const float dx = p[0] - s_dioPos[0];
        const float dy = p[1] - s_dioPos[1];
        const float dz = p[2] - s_dioPos[2];
        const float lx =  dx * cd - dz * sd;
        const float lz =  dx * sd + dz * cd;
        return std::fabs(lx) <= r + 0.04f && std::fabs(lz) <= r + 0.04f && dy >= -0.10f && dy <= 0.45f;
    }
    if (m == GEVR_MR_WINDOW && s_winPlaced) {
        const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
        const float halfH = halfW * MR_WIN_ASPECT;
        const float c = std::cos(s_winYaw);
        const float s = std::sin(s_winYaw);
        const float dx = p[0] - s_winPos[0];
        const float dy = p[1] - s_winPos[1];
        const float dz = p[2] - s_winPos[2];
        const float lx =  dx * c - dz * s;
        const float lz =  dx * s + dz * c - mr_window_surface_z(lx);   /* from the (curved) surface */
        return std::fabs(lx) <= halfW + 0.05f && std::fabs(dy) <= halfH + 0.05f && lz <= 0.14f && lz >= -0.45f;
    }
    return false;
}

extern "C" void vr_mr_pluck_begin_frame(void) {
    s_candCount = 0;
}

extern "C" void vr_mr_pluck_add_candidate(int entityId, int isBond,
                                          const float worldPos[3], const float viewPos[3],
                                          float visScale) {
    if (s_mrReadOnly || !vr_mr_active() || vr_mr_mode() != GEVR_MR_DIORAMA || s_candCount >= MR_MAX_CANDIDATES) return;
    if (vr_mr_room_is_plucked(entityId)) return;

    MrPluckCandidate &c = s_cands[s_candCount];
    std::memset(&c, 0, sizeof(c));
    c.entityId = entityId;
    c.isBond = isBond ? 1 : 0;

    if (vr_mr_diorama_active() && worldPos) {
        if (vr_mr_world_to_play(worldPos, c.playPos)) {
            /* Keep only candidates inside the visible diorama tabletop */
            const float r = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            const float cd = std::cos(s_dioYaw);
            const float sd = std::sin(s_dioYaw);
            const float dx = c.playPos[0] - s_dioPos[0];
            const float dz = c.playPos[2] - s_dioPos[2];
            const float lx =  dx * cd - dz * sd;
            const float lz =  dx * sd + dz * cd;
            if (std::fabs(lx) <= r + 0.05f && std::fabs(lz) <= r + 0.05f) {
                const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
                c.heightM = mr_clamp(1.90f / scale, 0.05f, 0.45f);
                c.hasPlayPos = 1;
                s_candCount++;
            }
        }
    } else if (vr_mr_window_active() && s_winPlaced && viewPos && visScale > 1e-6f) {
        /* Map view-space character position to an apparent ray in OpenXR play space,
         * intersecting the Window plane so pointing through the Window grabs them. */
        if (viewPos[2] >= -1.0f) return;
        const float vlen = std::sqrt(viewPos[0] * viewPos[0] + viewPos[1] * viewPos[1] + viewPos[2] * viewPos[2]);
        if (vlen < 1e-4f) return;
        const float dirHead[3] = { viewPos[0] / vlen, viewPos[1] / vlen, viewPos[2] / vlen };
        const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
        const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
        mr_quat_rotate(hq, dirHead, c.winDir);
        c.hasWinDir = 1;

        /* Intersect ray (hp, c.winDir) with the Window plane */
        const float cw = std::cos(s_winYaw);
        const float sw = std::sin(s_winYaw);
        const float n[3] = { sw, 0.0f, cw };
        const float denom = c.winDir[0] * n[0] + c.winDir[2] * n[2];
        if (std::fabs(denom) < 0.05f) return;
        const float t = ((s_winPos[0] - hp[0]) * n[0] + (s_winPos[2] - hp[2]) * n[2]) / denom;
        if (t <= 0.05f || t > 5.0f) return;
        const float hit[3] = { hp[0] + c.winDir[0] * t, hp[1] + c.winDir[1] * t, hp[2] + c.winDir[2] * t };
        const float dx = hit[0] - s_winPos[0];
        const float dy = hit[1] - s_winPos[1];
        const float dz = hit[2] - s_winPos[2];
        const float lx = dx * cw - dz * sw;
        const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
        const float halfH = halfW * MR_WIN_ASPECT;
        if (std::fabs(lx) <= halfW + 0.06f && std::fabs(dy) <= halfH + 0.06f) {
            const float depthM = std::max(0.5f, vlen / (MR_UNITS_PER_METRE * visScale));
            c.playPos[0] = hit[0];
            c.playPos[1] = hit[1];
            c.playPos[2] = hit[2];
            c.heightM = mr_clamp(1.90f * (t / depthM), 0.14f, 0.70f);
            c.hasPlayPos = 1;
            s_candCount++;
        }
    }
}

static int mr_alloc_room_actor(int entityId, int isBond, int hand, const float pos[3]) {
    int slot = -1;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].entityId == entityId) {
            slot = i;
            break;
        }
        if (!s_roomActors[i].active && slot < 0) slot = i;
    }
    if (slot < 0) {
        /* Evict oldest dead guard if full */
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            if (!s_roomActors[i].isBond && s_roomActors[i].state == VR_MR_ROOM_ACTOR_DEAD) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) return -1;

    GevrMrRoomActor &a = s_roomActors[slot];
    std::memset(&a, 0, sizeof(a));
    a.active = 1;
    a.isBond = isBond ? 1 : 0;
    a.entityId = entityId;
    a.state = VR_MR_ROOM_ACTOR_HELD;
    a.heldHand = hand;
    a.heightM = 0.30f; /* 30 cm action-figure height in real room */
    a.pos[0] = pos[0];
    a.pos[1] = pos[1] - a.heightM * 0.65f;
    a.pos[2] = pos[2];
    a.hp = 100.0f;
    a.strafeDir = (slot & 1) ? 1.0f : -1.0f;
    a.aiTimer = 0.6f + 0.25f * (float)(slot % 3);
    a.fireCooldown = 0.7f + 0.2f * (float)(slot % 4);
    /* Face viewer when plucked */
    if (s_headValid) {
        const float dx = s_headPos[0] - a.pos[0];
        const float dz = s_headPos[2] - a.pos[2];
        a.yaw = mr_atan2(-dx, dz);
    }
    MR_LOGI("mr_room: plucked %s (id=%d) into hand %d", a.isBond ? "Bond" : "guard", entityId, hand);
    return slot;
}

extern "C" void vr_mr_pluck_input(int leftGrip, int rightGrip,
                                  float moveX, float moveY, float turnX, int fireBtn,
                                  float dt) {
    if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;

    /* Tick tracers */
    for (int i = 0; i < MR_MAX_TRACERS; i++) {
        if (s_tracers[i].ttl > 0.0f) s_tracers[i].ttl -= dt;
    }

    /* Plucking is the Diorama's: the Window is a view into the level, not a table
     * of figures (owner, 2026-11-30; the Window's own rework is docs/mr-window-rework.md) */
    if (s_mrReadOnly || !vr_mr_active() || vr_mr_mode() != GEVR_MR_DIORAMA) {
        s_prevGrip[0] = s_prevGrip[1] = 0;
        s_hoverKind[0] = s_hoverKind[1] = 0;
        return;
    }

    const int grips[2] = { leftGrip ? 1 : 0, rightGrip ? 1 : 0 };
    const bool bothGrips = (grips[0] && grips[1]) || vr_mr_is_grabbing();

    /* 1. Off-hand (hand 0: left by default, right in left-handed mode) plucks/grabs;
     *    main hand (hand 1) stays 100% free for aiming / crosshairs (R_TRIG). */
    s_hoverKind[1] = 0;
    s_hoverIdx[1] = -1;
    s_hoverDrawRay[1] = false;
    s_heldOverReturn[1] = false;
    for (int h = 0; h < 1; h++) {
        s_hoverKind[h] = 0;
        s_hoverIdx[h] = -1;
        s_hoverDrawRay[h] = false;
        s_heldOverReturn[h] = false;

        float gpos[3], gquat[4];
        if (!gevrVrGripPosePlay(h, gpos, gquat)) {
            s_prevTipValid[h] = false;
            s_prevGrip[h] = grips[h];
            continue;
        }
        /* Controller pointing ray: in GoldenEye VR's gevrVrGripPosePlay, local -Y is the
         * barrel / laser pointer forward direction (same as vr_openxr.cpp:3016). */
        const float fwdLocal[3] = { 0.0f, -1.0f, 0.0f };
        float fwd[3];
        mr_quat_rotate(gquat, fwdLocal, fwd);
        const float tip[3] = {
            gpos[0] + fwd[0] * 0.04f,
            gpos[1] + fwd[1] * 0.04f,
            gpos[2] + fwd[2] * 0.04f
        };
        /* Sit held characters dead-center at gpos, matching gevrMrRenderOffHand's
         * anchored 3D palm centre ({1.0, 79.5, 57.5}) 1:1 with zero offset! */
        const float holdTip[3] = {
            gpos[0],
            gpos[1],
            gpos[2]
        };

        if (s_prevTipValid[h]) {
            const float vx = (holdTip[0] - s_prevTip[h][0]) / dt;
            const float vy = (holdTip[1] - s_prevTip[h][1]) / dt;
            const float vz = (holdTip[2] - s_prevTip[h][2]) / dt;
            s_handVel[h][0] = s_handVel[h][0] * 0.55f + vx * 0.45f;
            s_handVel[h][1] = s_handVel[h][1] * 0.55f + vy * 0.45f;
            s_handVel[h][2] = s_handVel[h][2] * 0.55f + vz * 0.45f;
        }
        s_prevTip[h][0] = holdTip[0]; s_prevTip[h][1] = holdTip[1]; s_prevTip[h][2] = holdTip[2];
        s_prevTipValid[h] = true;

        /* Check if this hand is currently holding an actor */
        int heldSlot = -1;
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            if (s_roomActors[i].active && s_roomActors[i].state == VR_MR_ROOM_ACTOR_HELD && s_roomActors[i].heldHand == h) {
                heldSlot = i;
                break;
            }
        }

        if (heldSlot >= 0) {
            GevrMrRoomActor &a = s_roomActors[heldSlot];
            s_actorHoldAge[heldSlot] += dt;
            /* Rotate held figurine 1:1 with the player's hand around his waist inside the palm */
            mr_quat_mul(gquat, s_actorGrabRelQuat[heldSlot], s_actorHoldQuat[heldSlot]);
            mr_quat_norm(s_actorHoldQuat[heldSlot]);
            s_actorUseQuat[heldSlot] = true;

            const float upLocal[3]  = { 0.0f, 1.0f, 0.0f };
            const float fwdLocalZ[3] = { 0.0f, 0.0f, 1.0f };
            float upPlay[3], fwdPlay[3];
            mr_quat_rotate(s_actorHoldQuat[heldSlot], upLocal, upPlay);
            mr_quat_rotate(s_actorHoldQuat[heldSlot], fwdLocalZ, fwdPlay);
            const float pivotH = a.heightM * 0.50f;
            a.pos[0] = holdTip[0] - upPlay[0] * pivotH;
            a.pos[1] = holdTip[1] - upPlay[1] * pivotH;
            a.pos[2] = holdTip[2] - upPlay[2] * pivotH;
            if (fwdPlay[0] * fwdPlay[0] + fwdPlay[2] * fwdPlay[2] > 0.04f) {
                a.yaw = mr_atan2(-fwdPlay[0], fwdPlay[2]);
            }
            a.vel[0] = a.vel[1] = a.vel[2] = 0.0f;
            a.moveSpeed = 0.0f;
            a.moveFwd = 0.0f;
            a.moveSide = 0.0f;
            s_heldOverReturn[h] = mr_point_in_return_zone(holdTip);

            if (!grips[h] || bothGrips) {
                /* Release! If both grips closed right after a pluck, treat it as a two-hand
                 * Window/Diorama grab and silently return the actor to the level. */
                if ((bothGrips && s_actorHoldAge[heldSlot] < 0.22f) || (!bothGrips && s_heldOverReturn[h])) {
                    MR_LOGI("mr_room: returned %s (id=%d) to level", a.isBond ? "Bond" : "guard", a.entityId);
                    a.active = 0;
                    a.heldHand = -1;
                    s_actorUseQuat[heldSlot] = false;
                    if (!bothGrips) mr_queue_haptic(h, 0.35f, 0.04f);
                } else {
                    a.state = (a.hp <= 0.0f) ? VR_MR_ROOM_ACTOR_DEAD : VR_MR_ROOM_ACTOR_FALLING;
                    a.heldHand = -1;
                    float vx = s_handVel[h][0];
                    float vy = s_handVel[h][1];
                    float vz = s_handVel[h][2];
                    const float sp = std::sqrt(vx * vx + vy * vy + vz * vz);
                    if (sp > 4.2f) {
                        const float k = 4.2f / sp;
                        vx *= k; vy *= k; vz *= k;
                    }
                    a.vel[0] = vx; a.vel[1] = vy; a.vel[2] = vz;
                    mr_queue_haptic(h, 0.25f, 0.03f);
                }
                s_gripHoldTime[h] = 0.0f;
                s_gripPluckDone[h] = true;
            }
            s_prevGrip[h] = grips[h];
            continue;
        }

        if (bothGrips) {
            s_gripHoldTime[h] = 0.0f;
            s_gripPluckDone[h] = true;
            s_prevGrip[h] = grips[h];
            continue;
        }
        if (!grips[h]) {
            s_gripHoldTime[h] = 0.0f;
            s_gripPluckDone[h] = false;
        } else {
            s_gripHoldTime[h] += dt;
        }

        /* Find best hoverable target: already-plucked room actors OR un-plucked Diorama/Window candidates.
         * Test against each character's FULL vertical body capsule (boots to head) with a generous
         * grab/pointer cone + sticky hysteresis so aiming anywhere on their body locks on effortlessly! */
        float bestScore = 1e9f;
        int bestKind = 0;
        int bestIdx = -1;
        float bestPt[3] = {};
        bool bestUsedRay = false;

        auto scoreCapsule = [&](const float pBot[3], float heightM, const float centerPt[3],
                                float directRad, float rayRad, float maxRayDist,
                                int kind, int idx, int uniqueId) {
            const float L = std::max(0.04f, heightM);
            const float stickyMul = (uniqueId == s_lastHoverId[h]) ? 1.25f : 1.0f;
            const float stickyBias = (uniqueId == s_lastHoverId[h]) ? -0.03f : 0.0f;

            /* 1. Direct proximity grab against the full vertical segment [pBot, pBot + (0, L, 0)] */
            const float sDirect = mr_clamp(tip[1] - pBot[1], 0.0f, L);
            const float ddx = pBot[0] - tip[0];
            const float ddy = (pBot[1] + sDirect) - tip[1];
            const float ddz = pBot[2] - tip[2];
            const float dist = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz);
            if (dist <= directRad * stickyMul) {
                const float sc = dist + stickyBias;
                if (sc < bestScore) {
                    bestScore = sc; bestKind = kind; bestIdx = idx;
                    bestPt[0] = centerPt[0]; bestPt[1] = centerPt[1]; bestPt[2] = centerPt[2];
                    bestUsedRay = (dist > 0.16f);
                }
                return;
            }

            /* 2. Pointer ray closest distance to full vertical body segment [pBot, pBot + (0, L, 0)] */
            const float wx = tip[0] - pBot[0];
            const float wy = tip[1] - pBot[1];
            const float wz = tip[2] - pBot[2];
            const float b = fwd[1];
            const float d = fwd[0] * wx + fwd[1] * wy + fwd[2] * wz;
            const float e = wy;
            const float denom = 1.0f - b * b;
            float s = 0.0f;
            float t = 0.0f;
            if (denom > 1e-4f) {
                s = mr_clamp((e - b * d) / denom, 0.0f, L);
                t = mr_clamp(b * s - d, 0.04f, maxRayDist);
                s = mr_clamp(e + b * t, 0.0f, L);
            } else {
                t = mr_clamp(-d, 0.04f, maxRayDist);
                s = mr_clamp(e + b * t, 0.0f, L);
            }
            const float rx = (tip[0] + fwd[0] * t) - pBot[0];
            const float ry = (tip[1] + fwd[1] * t) - (pBot[1] + s);
            const float rz = (tip[2] + fwd[2] * t) - pBot[2];
            const float perp = std::sqrt(rx * rx + ry * ry + rz * rz);
            const float coneR = (rayRad + t * 0.085f) * stickyMul;
            if (perp <= coneR) {
                const float sc = 0.30f + perp + t * 0.04f + stickyBias;
                if (sc < bestScore) {
                    bestScore = sc; bestKind = kind; bestIdx = idx;
                    bestPt[0] = centerPt[0]; bestPt[1] = centerPt[1]; bestPt[2] = centerPt[2];
                    bestUsedRay = true;
                }
            }
        };

        /* Already-plucked actors in the room (full standing/crouching figurine capsule) */
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            if (!s_roomActors[i].active || s_roomActors[i].state == VR_MR_ROOM_ACTOR_HELD) continue;
            const float mid[3] = {
                s_roomActors[i].pos[0],
                s_roomActors[i].pos[1] + s_roomActors[i].heightM * 0.5f,
                s_roomActors[i].pos[2]
            };
            scoreCapsule(s_roomActors[i].pos, s_roomActors[i].heightM, mid, 0.25f, 0.16f, 3.5f, 2, i, 2000 + i);
        }

        /* Un-plucked Diorama/Window candidates (full boots-to-head vertical capsule) */
        for (int i = 0; i < s_candCount; i++) {
            if (!s_cands[i].hasPlayPos) continue;
            const float hM = s_cands[i].heightM > 0.02f ? s_cands[i].heightM : 0.10f;
            const float bot[3] = {
                s_cands[i].playPos[0],
                s_cands[i].playPos[1] - hM * 0.5f,
                s_cands[i].playPos[2]
            };
            const float directR = vr_mr_diorama_active() ? 0.23f : 0.25f;
            const float rayR    = vr_mr_diorama_active() ? 0.15f : 0.18f;
            scoreCapsule(bot, hM, s_cands[i].playPos, directR, rayR, 3.8f, 1, i, 1000 + s_cands[i].entityId);
        }

        if (bestKind != 0) {
            s_hoverKind[h] = bestKind;
            s_hoverIdx[h]  = bestIdx;
            s_hoverPos[h][0] = bestPt[0]; s_hoverPos[h][1] = bestPt[1]; s_hoverPos[h][2] = bestPt[2];
            s_hoverRayA[h][0] = tip[0]; s_hoverRayA[h][1] = tip[1]; s_hoverRayA[h][2] = tip[2];
            s_hoverRayB[h][0] = bestPt[0]; s_hoverRayB[h][1] = bestPt[1]; s_hoverRayB[h][2] = bestPt[2];
            s_hoverDrawRay[h] = bestUsedRay;

            const int hoverUnique = (bestKind == 1) ? (1000 + s_cands[bestIdx].entityId) : (2000 + bestIdx);
            if (hoverUnique != s_lastHoverId[h]) {
                s_lastHoverId[h] = hoverUnique;
                mr_queue_haptic(h, 0.15f, 0.02f);
            }

            /* Single-grip pluck after a 65ms debounce so squeezing both grips together
             * for Window/Diorama move+resize never accidentally plucks a character. */
            if (grips[h] && !s_gripPluckDone[h] && s_gripHoldTime[h] >= 0.065f) {
                s_gripPluckDone[h] = true;
                int grabbedSlot = -1;
                if (bestKind == 2) {
                    GevrMrRoomActor &a = s_roomActors[bestIdx];
                    a.state = VR_MR_ROOM_ACTOR_HELD;
                    a.heldHand = h;
                    s_actorHoldAge[bestIdx] = 0.0f;
                    grabbedSlot = bestIdx;
                    mr_queue_haptic(h, 0.55f, 0.05f);
                } else if (bestKind == 1) {
                    const MrPluckCandidate &c = s_cands[bestIdx];
                    const int slot = mr_alloc_room_actor(c.entityId, c.isBond, h, holdTip);
                    if (slot >= 0) {
                        s_actorHoldAge[slot] = 0.0f;
                        grabbedSlot = slot;
                        mr_queue_haptic(h, 0.65f, 0.06f);
                    }
                }
                if (grabbedSlot >= 0) {
                    /* Lock figurine orientation rigidly relative to the grabbing hand so
                     * tilting/twisting/flipping your hand rotates him 1:1 like a statue. */
                    float actorQ[4];
                    if (s_actorUseQuat[grabbedSlot]) {
                        for (int k = 0; k < 4; k++) actorQ[k] = s_actorHoldQuat[grabbedSlot][k];
                    } else {
                        mr_quat_from_yaw(s_roomActors[grabbedSlot].yaw, actorQ);
                    }
                    const float gInv[4] = { -gquat[0], -gquat[1], -gquat[2], gquat[3] };
                    mr_quat_mul(gInv, actorQ, s_actorGrabRelQuat[grabbedSlot]);
                    mr_quat_norm(s_actorGrabRelQuat[grabbedSlot]);
                    for (int k = 0; k < 4; k++) s_actorHoldQuat[grabbedSlot][k] = actorQ[k];
                    s_actorUseQuat[grabbedSlot] = true;
                }
            }
        } else {
            s_lastHoverId[h] = -1;
        }
        s_prevGrip[h] = grips[h];
    }

    /* Smoothly animate the 3D gloved off-hand curl (open -> hover pinch -> closed fist) */
    {
        bool offHolding = false;
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            if (s_roomActors[i].active && s_roomActors[i].state == VR_MR_ROOM_ACTOR_HELD && s_roomActors[i].heldHand == 0) {
                offHolding = true;
                break;
            }
        }
        const float targetCurl = (offHolding || grips[0] || s_grabbing) ? 1.0f : (s_hoverKind[0] != 0 ? 0.42f : 0.0f);
        const float rate = mr_clamp(dt * 14.0f, 0.0f, 1.0f);
        s_offHandCurl += (targetCurl - s_offHandCurl) * rate;
    }

    /* 2. Simulate all plucked actors in room space (physics, Bond controls, guard AI, combat) */
    int bondSlot = -1;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].isBond) {
            bondSlot = i;
            break;
        }
    }

    float headFwdX = 0.0f, headFwdZ = -1.0f;
    if (s_headValid) mr_head_forward_xz(headFwdX, headFwdZ);
    const float headRightX = -headFwdZ;
    const float headRightZ =  headFwdX;

    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        GevrMrRoomActor &a = s_roomActors[i];
        if (!a.active) continue;
        a.firing = 0;
        a.justDamaged = 0;
        a.justDied = 0;
        a.justLostHat = 0;
        a.justReloaded = 0;
        a.justHitBond = 0;
        if (a.hitFlash > 0.0f) a.hitFlash = std::max(0.0f, a.hitFlash - dt);
        if (a.fireCooldown > 0.0f) a.fireCooldown = std::max(0.0f, a.fireCooldown - dt);
        if (a.fireAnim > 0.0f) a.fireAnim = std::max(0.0f, a.fireAnim - dt);

        if (a.state == VR_MR_ROOM_ACTOR_HELD) continue;

        if (a.state == VR_MR_ROOM_ACTOR_DEAD) {
            a.deadTimer += dt;
            /* Settle body on floor/furniture */
            const float supY = vr_mr_scene_support_y(a.pos[0], a.pos[2], a.pos[1], 0.04f);
            if (a.pos[1] > supY) {
                a.vel[1] -= 9.8f * dt;
                a.pos[0] += a.vel[0] * dt;
                a.pos[1] += a.vel[1] * dt;
                a.pos[2] += a.vel[2] * dt;
                if (a.pos[1] <= supY) {
                    a.pos[1] = supY;
                    a.vel[0] = a.vel[1] = a.vel[2] = 0.0f;
                }
            }
            if (a.deadTimer > 10.0f) {
                a.active = 0;
            }
            continue;
        }

        const float stepUp = 0.08f;
        const float actorRad = a.heightM * 0.22f;

        if (a.state == VR_MR_ROOM_ACTOR_FALLING) {
            /* Smoothly right the figurine upright in mid-air if tossed tilted/upside-down */
            if (s_actorUseQuat[i]) {
                float uprightQ[4];
                mr_quat_from_yaw(a.yaw, uprightQ);
                float dot = s_actorHoldQuat[i][0] * uprightQ[0] + s_actorHoldQuat[i][1] * uprightQ[1] +
                            s_actorHoldQuat[i][2] * uprightQ[2] + s_actorHoldQuat[i][3] * uprightQ[3];
                const float sgn = dot < 0.0f ? -1.0f : 1.0f;
                const float k = mr_clamp(dt * 9.0f, 0.0f, 1.0f);
                for (int q = 0; q < 4; q++) {
                    s_actorHoldQuat[i][q] += (uprightQ[q] * sgn - s_actorHoldQuat[i][q]) * k;
                }
                mr_quat_norm(s_actorHoldQuat[i]);
            }
            a.vel[1] -= 9.8f * dt;
            a.pos[0] += a.vel[0] * dt;
            a.pos[1] += a.vel[1] * dt;
            a.pos[2] += a.vel[2] * dt;
            vr_mr_scene_resolve_walls(a.pos, actorRad, stepUp);
            const float supY = vr_mr_scene_support_y(a.pos[0], a.pos[2], a.pos[1] + 0.05f, stepUp);
            if (a.pos[1] <= supY && a.vel[1] <= 0.0f) {
                a.pos[1] = supY;
                a.vel[0] = a.vel[1] = a.vel[2] = 0.0f;
                a.state = VR_MR_ROOM_ACTOR_GROUND;
                s_actorUseQuat[i] = false;
            }
            continue;
        }
        s_actorUseQuat[i] = false;

        /* ON_SURFACE: Bond twin-stick control or Guard combat AI */
        if (a.isBond) {
            /* Right stick aims Bond in 360 degrees relative to your view (twin-stick!) */
            const float aimX = s_pluckAimStick[0];
            const float aimY = s_pluckAimStick[1];
            const float aimMag = std::sqrt(aimX * aimX + aimY * aimY);
            if (aimMag > 0.20f) {
                const float ax = headRightX * (aimX / aimMag) + headFwdX * (aimY / aimMag);
                const float az = headRightZ * (aimX / aimMag) + headFwdZ * (aimY / aimMag);
                const float targetYaw = mr_atan2(-ax, az);
                float d = targetYaw - a.yaw;
                while (d >  MR_PI) d -= 2.0f * MR_PI;
                while (d < -MR_PI) d += 2.0f * MR_PI;
                a.yaw += d * mr_clamp(dt * 18.0f, 0.0f, 1.0f);
            } else if (std::fabs(turnX) > 0.15f) {
                a.yaw += turnX * 2.8f * dt;
            }

            /* Left stick runs Bond across your real room relative to your headset look */
            const float mag = std::sqrt(moveX * moveX + moveY * moveY);
            if (mag > 0.15f) {
                const float clamped = mag > 1.0f ? 1.0f : mag;
                const float nx = moveX / mag, ny = moveY / mag;
                const float wx = headRightX * nx + headFwdX * ny;
                const float wz = headRightZ * nx + headFwdZ * ny;
                const float speed = 0.95f * clamped;
                a.pos[0] += wx * speed * dt;
                a.pos[2] += wz * speed * dt;
                a.moveSpeed = clamped;
                if (aimMag <= 0.20f && std::fabs(turnX) < 0.15f) {
                    const float moveYaw = mr_atan2(-wx, wz);
                    float d = moveYaw - a.yaw;
                    while (d >  MR_PI) d -= 2.0f * MR_PI;
                    while (d < -MR_PI) d += 2.0f * MR_PI;
                    a.yaw += d * mr_clamp(dt * 12.0f, 0.0f, 1.0f);
                }
                const float bFwdX   = -std::sin(a.yaw);
                const float bFwdZ   =  std::cos(a.yaw);
                const float bRightX = -std::cos(a.yaw);
                const float bRightZ = -std::sin(a.yaw);
                a.moveFwd  = (wx * bFwdX   + wz * bFwdZ)   * clamped;
                a.moveSide = (wx * bRightX + wz * bRightZ) * clamped;
            } else {
                a.moveSpeed = 0.0f;
                a.moveFwd   = 0.0f;
                a.moveSide  = 0.0f;
            }

            /* Fire weapon in room! Auto-aims at nearest living plucked guard */
            if (fireBtn && a.fireCooldown <= 0.0f) {
                a.fireCooldown = 0.18f;
                a.fireAnim = 0.45f;
                a.firing = 1;
                float fwdX = -std::sin(a.yaw);
                float fwdZ =  std::cos(a.yaw);
                int bestGuard = -1;
                float bestDist = 4.0f;
                for (int j = 0; j < VR_MR_ROOM_MAX_ACTORS; j++) {
                    if (j == i || !s_roomActors[j].active || s_roomActors[j].isBond ||
                        s_roomActors[j].state == VR_MR_ROOM_ACTOR_DEAD) continue;
                    const float gx = s_roomActors[j].pos[0] - a.pos[0];
                    const float gz = s_roomActors[j].pos[2] - a.pos[2];
                    const float gd = std::sqrt(gx * gx + gz * gz);
                    if (gd < 0.05f || gd > bestDist) continue;
                    const float dot = (gx * fwdX + gz * fwdZ) / gd;
                    if (dot > 0.35f || gd < 1.2f) {
                        bestDist = gd;
                        bestGuard = j;
                    }
                }
                if (bestGuard >= 0) {
                    const GevrMrRoomActor &g = s_roomActors[bestGuard];
                    a.yaw = mr_atan2(-(g.pos[0] - a.pos[0]), g.pos[2] - a.pos[2]);
                    fwdX = -std::sin(a.yaw);
                    fwdZ =  std::cos(a.yaw);
                }
                /* Prefer real gun-barrel muzzle captured from GoldenEye's animated weapon node */
                float muzzle[3];
                if (s_actorMuzzleValid[i]) {
                    muzzle[0] = s_actorMuzzlePos[i][0];
                    muzzle[1] = s_actorMuzzlePos[i][1];
                    muzzle[2] = s_actorMuzzlePos[i][2];
                } else {
                    const float rightX = -std::cos(a.yaw);
                    const float rightZ = -std::sin(a.yaw);
                    const float gunReach = a.heightM * 0.44f;
                    const float gunSide  = a.heightM * 0.13f;
                    muzzle[0] = a.pos[0] + fwdX * gunReach + rightX * gunSide;
                    muzzle[1] = a.pos[1] + a.heightM * 0.74f;
                    muzzle[2] = a.pos[2] + fwdZ * gunReach + rightZ * gunSide;
                }
                if (bestGuard >= 0) {
                    GevrMrRoomActor &g = s_roomActors[bestGuard];
                    const float tgt[3] = { g.pos[0], g.pos[1] + g.heightM * 0.62f, g.pos[2] };
                    mr_spawn_tracer(muzzle, tgt, 1.0f, 0.85f, 0.25f, 0.10f);
                    const float sdx = tgt[0] - muzzle[0];
                    const float sdy = tgt[1] - muzzle[1];
                    const float sdz = tgt[2] - muzzle[2];
                    const float slen = std::sqrt(sdx * sdx + sdy * sdy + sdz * sdz);
                    if (slen > 1e-4f) {
                        g.shotDir[0] = sdx / slen;
                        g.shotDir[1] = sdy / slen;
                        g.shotDir[2] = sdz / slen;
                    }
                    g.hp -= 35.0f;
                    g.hitFlash = 0.18f;
                    g.justDamaged = 1;
                    if (g.hp <= 0.0f) {
                        g.hp = 0.0f;
                        g.state = VR_MR_ROOM_ACTOR_DEAD;
                        g.deadTimer = 0.0f;
                        g.justDied = 1;
                    }
                } else {
                    const float endPt[3] = { muzzle[0] + fwdX * 1.8f, muzzle[1], muzzle[2] + fwdZ * 1.8f };
                    mr_spawn_tracer(muzzle, endPt, 1.0f, 0.85f, 0.25f, 0.09f);
                }
            }
        } else {
            /* Enemy Guard AI in your room: full GoldenEye combat routine (kneel/stand bursts,
             * combat dive rolls, mag reloads, strafing, and real accuracy-checked hits on Bond). */
            float targetPos[3];
            bool targetIsBond = false;
            bool targetMoving = false;
            if (bondSlot >= 0 && s_roomActors[bondSlot].state != VR_MR_ROOM_ACTOR_DEAD) {
                targetPos[0] = s_roomActors[bondSlot].pos[0];
                targetPos[1] = s_roomActors[bondSlot].pos[1] + s_roomActors[bondSlot].heightM * 0.65f;
                targetPos[2] = s_roomActors[bondSlot].pos[2];
                targetIsBond = true;
                targetMoving = (s_roomActors[bondSlot].moveSpeed > 0.25f);
            } else {
                targetPos[0] = s_headPos[0];
                targetPos[1] = s_headPos[1] - 0.15f;
                targetPos[2] = s_headPos[2];
            }
            const float dx = targetPos[0] - a.pos[0];
            const float dz = targetPos[2] - a.pos[2];
            const float dist = std::sqrt(dx * dx + dz * dz);
            MrGuardWeapon &w = s_guardWep[i];
            if (w.shotInterval <= 0.0f) {
                w.isAuto = 1;
                w.shotInterval = 0.11f;
                w.burstMin = 3;
                w.burstMax = 6;
                w.burstPause = 1.05f;
                w.magSize = 30;
                w.ammoInMag = 30;
            }

            if (dist > 0.03f) {
                const float nx = dx / dist, nz = dz / dist;
                a.yaw = mr_atan2(-nx, nz);

                /* Active reload or combat dodge roll takes priority over normal movement */
                if (w.actionTimer > 0.0f) {
                    w.actionTimer = std::max(0.0f, w.actionTimer - dt);
                    if (w.actionMode == VR_MR_GUARD_ACT_ROLL_LEFT || w.actionMode == VR_MR_GUARD_ACT_ROLL_RIGHT) {
                        a.guardAction = w.actionMode;
                        a.pos[0] += w.rollDirX * 0.65f * dt;
                        a.pos[2] += w.rollDirZ * 0.65f * dt;
                        a.moveSpeed = 0.0f;
                        a.moveFwd = 0.0f;
                        a.moveSide = 0.0f;
                    } else if (w.actionMode == VR_MR_GUARD_ACT_RELOAD) {
                        a.guardAction = VR_MR_GUARD_ACT_RELOAD;
                        a.moveSpeed = 0.0f;
                        a.moveFwd = 0.0f;
                        a.moveSide = 0.0f;
                        if (w.actionTimer <= 0.0f) {
                            w.ammoInMag = (w.magSize > 0) ? w.magSize : 30;
                            w.actionMode = VR_MR_GUARD_ACT_IDLE;
                        }
                    } else if (w.actionMode == VR_MR_GUARD_ACT_FIRE_CROUCH) {
                        a.guardAction = VR_MR_GUARD_ACT_FIRE_CROUCH;
                        a.moveSpeed = 0.0f;
                        a.moveFwd = 0.0f;
                        a.moveSide = 0.0f;
                    }
                    if (w.actionTimer <= 0.0f && w.actionMode != VR_MR_GUARD_ACT_RELOAD) {
                        w.actionMode = VR_MR_GUARD_ACT_IDLE;
                    }
                } else {
                    a.aiTimer -= dt;
                    if (a.aiTimer <= 0.0f) {
                        a.aiTimer = 1.1f + 0.35f * (float)((i * 7 + (int)(dist * 10.0f)) % 4);
                        a.strafeDir = -a.strafeDir;
                        /* Occasional classic GoldenEye tactical combat roll sideways! */
                        if (dist < 2.8f && (mr_rng_next() % 100u) < 22u) {
                            const bool rollLeft = (a.strafeDir < 0.0f);
                            w.actionMode = rollLeft ? VR_MR_GUARD_ACT_ROLL_LEFT : VR_MR_GUARD_ACT_ROLL_RIGHT;
                            w.actionTimer = 0.85f;
                            w.rollDirX = -nz * (rollLeft ? -1.0f : 1.0f);
                            w.rollDirZ =  nx * (rollLeft ? -1.0f : 1.0f);
                            w.burstLeft = 0;
                            a.fireCooldown = 0.90f;
                            a.guardAction = w.actionMode;
                        }
                    }
                    if (w.actionTimer <= 0.0f) {
                        const float desiredDist = targetIsBond ? 0.90f : 1.15f;
                        float mx = -nz * a.strafeDir * 0.32f;
                        float mz =  nx * a.strafeDir * 0.32f;
                        if (dist > desiredDist + 0.25f) { mx += nx * 0.52f; mz += nz * 0.52f; }
                        else if (dist < desiredDist - 0.25f) { mx -= nx * 0.40f; mz -= nz * 0.40f; }
                        const float mlen = std::sqrt(mx * mx + mz * mz);
                        /* Pause feet briefly while actively firing a burst like GoldenEye guards */
                        const float moveGain = (a.fireAnim > 0.05f) ? 0.20f : 1.0f;
                        a.pos[0] += mx * moveGain * dt;
                        a.pos[2] += mz * moveGain * dt;
                        a.moveSpeed = mr_clamp((mlen * moveGain) / 0.65f, 0.0f, 1.0f);
                        {
                            const float gFwdX   = -std::sin(a.yaw);
                            const float gFwdZ   =  std::cos(a.yaw);
                            const float gRightX = -std::cos(a.yaw);
                            const float gRightZ = -std::sin(a.yaw);
                            a.moveFwd  = mr_clamp((mx * moveGain * gFwdX   + mz * moveGain * gFwdZ)   / 0.65f, -1.0f, 1.0f);
                            a.moveSide = mr_clamp((mx * moveGain * gRightX + mz * moveGain * gRightZ) / 0.65f, -1.0f, 1.0f);
                        }
                        a.guardAction = (a.fireAnim > 0.0f) ? VR_MR_GUARD_ACT_FIRE_STAND
                                      : (a.moveSpeed > 0.10f ? VR_MR_GUARD_ACT_RUN : VR_MR_GUARD_ACT_IDLE);
                    }
                }

                /* Fire weapon when not rolling or reloading */
                const bool canShoot = (w.actionMode != VR_MR_GUARD_ACT_ROLL_LEFT &&
                                       w.actionMode != VR_MR_GUARD_ACT_ROLL_RIGHT &&
                                       w.actionMode != VR_MR_GUARD_ACT_RELOAD);
                if (canShoot && a.fireCooldown <= 0.0f && dist < 3.5f) {
                    if (w.ammoInMag <= 0) {
                        /* Empty mag -> real GoldenEye reload pause + SFX! */
                        w.actionMode = VR_MR_GUARD_ACT_RELOAD;
                        w.actionTimer = 1.25f;
                        w.burstLeft = 0;
                        a.guardAction = VR_MR_GUARD_ACT_RELOAD;
                        a.justReloaded = 1;
                    } else {
                        if (w.burstLeft <= 0) {
                            w.burstSeed++;
                            const int span = w.burstMax - w.burstMin + 1;
                            w.burstLeft = w.burstMin + ((w.burstSeed * 5 + i * 3) % (span > 0 ? span : 1));
                            if (w.burstLeft > w.ammoInMag) w.burstLeft = w.ammoInMag;
                            /* ~35% of bursts kneel/crouch to fire just like GoldenEye guards */
                            if ((mr_rng_next() % 100u) < 35u) {
                                w.actionMode = VR_MR_GUARD_ACT_FIRE_CROUCH;
                                w.actionTimer = w.burstLeft * w.shotInterval + 0.45f;
                            } else {
                                w.actionMode = VR_MR_GUARD_ACT_FIRE_STAND;
                                w.actionTimer = 0.0f;
                            }
                        }
                        a.firing = 1;
                        a.fireAnim = w.isAuto ? (w.shotInterval + 0.20f) : 0.44f;
                        a.guardAction = (w.actionMode == VR_MR_GUARD_ACT_FIRE_CROUCH)
                            ? VR_MR_GUARD_ACT_FIRE_CROUCH : VR_MR_GUARD_ACT_FIRE_STAND;
                        w.burstLeft--;
                        w.ammoInMag--;
                        if (w.burstLeft > 0 && w.ammoInMag > 0) {
                            a.fireCooldown = w.shotInterval;
                        } else {
                            a.fireCooldown = w.burstPause + 0.18f * (float)((i + w.burstSeed) % 3);
                        }

                        /* Accuracy-checked hit against plucked Bond (real GoldenEye damage!) */
                        if (targetIsBond && bondSlot >= 0) {
                            const unsigned int hitPct = targetMoving ? 24u : 42u;
                            if ((mr_rng_next() % 100u) < hitPct) {
                                GevrMrRoomActor &b = s_roomActors[bondSlot];
                                const float sx = b.pos[0] - a.pos[0];
                                const float sz = b.pos[2] - a.pos[2];
                                const float sl = std::sqrt(sx * sx + sz * sz);
                                const float ux = sl > 1e-4f ? (sx / sl) : 0.0f;
                                const float uz = sl > 1e-4f ? (sz / sl) : 1.0f;
                                a.justHitBond = 1;
                                a.hitBondDir[0] = ux;
                                a.hitBondDir[1] = 0.0f;
                                a.hitBondDir[2] = uz;
                                b.justDamaged = 1;
                                b.lastHitPart = 15; /* HIT_CHEST */
                                b.shotDir[0] = ux; b.shotDir[1] = 0.0f; b.shotDir[2] = uz;
                                b.woundPos[0] = b.pos[0] - ux * 0.04f;
                                b.woundPos[1] = b.pos[1] + b.heightM * 0.64f;
                                b.woundPos[2] = b.pos[2] - uz * 0.04f;
                            }
                        }
                    }
                }
            }
        }

        /* Keep actor on scanned furniture/floor or let them step off a desk edge and fall! */
        vr_mr_scene_resolve_walls(a.pos, actorRad, stepUp);
        const float supY = vr_mr_scene_support_y(a.pos[0], a.pos[2], a.pos[1], stepUp);
        if (a.pos[1] > supY + 0.06f) {
            a.state = VR_MR_ROOM_ACTOR_FALLING;
            a.vel[0] = a.vel[1] = a.vel[2] = 0.0f;
        } else {
            a.pos[1] = supY;
        }
    }
}

static void mr_apply_bond_shot_to_guard(int bondSlot, int guardSlot, float damage) {
    GevrMrRoomActor &a = s_roomActors[bondSlot];
    GevrMrRoomActor &g = s_roomActors[guardSlot];
    a.yaw = mr_atan2(-(g.pos[0] - a.pos[0]), g.pos[2] - a.pos[2]);

    /* Pick a real GoldenEye hit zone (HIT_HEAD=8, HIT_CHEST=15, shoulders/arms/legs)
     * with authentic damage multipliers, wound position, and hat knockoff. */
    const unsigned int roll = mr_rng_next() % 100u;
    int hitPart = 15; /* HIT_CHEST */
    float hFrac = 0.65f;
    float sideOff = 0.0f;
    float dmgMult = 1.0f;
    if (roll < 22u) {
        hitPart = 8; /* HIT_HEAD */
        hFrac = 0.88f;
        dmgMult = 2.2f;
        if (!g.hatShotOff) {
            g.hatShotOff = 1;
            g.justLostHat = 1;
        }
    } else if (roll < 58u) {
        hitPart = 15; /* HIT_CHEST */
        hFrac = 0.65f;
    } else if (roll < 70u) {
        hitPart = 11; /* HIT_LEFT_SHOULDER */
        hFrac = 0.72f;
        sideOff = -0.05f;
        dmgMult = 0.85f;
    } else if (roll < 82u) {
        hitPart = 14; /* HIT_RIGHT_SHOULDER */
        hFrac = 0.72f;
        sideOff = 0.05f;
        dmgMult = 0.85f;
    } else if (roll < 88u) {
        hitPart = 10; /* HIT_LEFT_ARM */
        hFrac = 0.60f;
        sideOff = -0.07f;
        dmgMult = 0.75f;
    } else if (roll < 94u) {
        hitPart = 13; /* HIT_RIGHT_ARM */
        hFrac = 0.60f;
        sideOff = 0.07f;
        dmgMult = 0.75f;
    } else if (roll < 97u) {
        hitPart = 3; /* HIT_LEFT_THIGH */
        hFrac = 0.34f;
        sideOff = -0.04f;
        dmgMult = 0.75f;
    } else {
        hitPart = 6; /* HIT_RIGHT_THIGH */
        hFrac = 0.34f;
        sideOff = 0.04f;
        dmgMult = 0.75f;
    }

    const float muzzle[3] = {
        s_actorMuzzleValid[bondSlot] ? s_actorMuzzlePos[bondSlot][0] : a.pos[0],
        s_actorMuzzleValid[bondSlot] ? s_actorMuzzlePos[bondSlot][1] : (a.pos[1] + a.heightM * 0.72f),
        s_actorMuzzleValid[bondSlot] ? s_actorMuzzlePos[bondSlot][2] : a.pos[2]
    };
    const float gRightX = -std::cos(g.yaw);
    const float gRightZ = -std::sin(g.yaw);
    const float tgt[3] = {
        g.pos[0] + gRightX * sideOff,
        g.pos[1] + g.heightM * hFrac,
        g.pos[2] + gRightZ * sideOff
    };
    const float sdx = tgt[0] - muzzle[0];
    const float sdy = tgt[1] - muzzle[1];
    const float sdz = tgt[2] - muzzle[2];
    const float slen = std::sqrt(sdx * sdx + sdy * sdy + sdz * sdz);
    if (slen > 1e-4f) {
        g.shotDir[0] = sdx / slen;
        g.shotDir[1] = sdy / slen;
        g.shotDir[2] = sdz / slen;
    }
    g.woundPos[0] = tgt[0];
    g.woundPos[1] = tgt[1];
    g.woundPos[2] = tgt[2];
    g.lastHitPart = hitPart;
    g.hp -= (damage > 1.0f ? damage : 35.0f) * dmgMult;
    g.justDamaged = 1;
    if (g.hp <= 0.0f) {
        g.hp = 0.0f;
        g.state = VR_MR_ROOM_ACTOR_DEAD;
        g.deadTimer = 0.0f;
        g.justDied = 1;
    }
}

extern "C" void vr_mr_room_bond_fire_shot(float damage) {
    int bondSlot = -1;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].isBond &&
            s_roomActors[i].state == VR_MR_ROOM_ACTOR_GROUND) {
            bondSlot = i;
            break;
        }
    }
    if (bondSlot < 0) return;

    GevrMrRoomActor &a = s_roomActors[bondSlot];
    a.fireAnim = 0.35f;
    a.firing = 1;
    float fwdX = -std::sin(a.yaw);
    float fwdZ =  std::cos(a.yaw);

    int bestGuard = -1;
    float bestDist = 4.5f;
    for (int j = 0; j < VR_MR_ROOM_MAX_ACTORS; j++) {
        if (j == bondSlot || !s_roomActors[j].active || s_roomActors[j].isBond ||
            s_roomActors[j].state == VR_MR_ROOM_ACTOR_DEAD) continue;
        const float gx = s_roomActors[j].pos[0] - a.pos[0];
        const float gz = s_roomActors[j].pos[2] - a.pos[2];
        const float gd = std::sqrt(gx * gx + gz * gz);
        if (gd < 0.05f || gd > bestDist) continue;
        const float dot = (gx * fwdX + gz * fwdZ) / gd;
        if (dot > 0.35f || gd < 1.2f) {
            bestDist = gd;
            bestGuard = j;
        }
    }
    if (bestGuard >= 0) {
        mr_apply_bond_shot_to_guard(bondSlot, bestGuard, damage);
    }
}

extern "C" void vr_mr_room_kill_bond(void) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].isBond &&
            s_roomActors[i].state != VR_MR_ROOM_ACTOR_DEAD) {
            s_roomActors[i].hp = 0.0f;
            s_roomActors[i].state = VR_MR_ROOM_ACTOR_DEAD;
            s_roomActors[i].deadTimer = 0.0f;
            s_roomActors[i].justDied = 1;
        }
    }
}

extern "C" int vr_mr_room_actor_count(void) {
    int n = 0;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active) n++;
    }
    return n;
}

extern "C" int vr_mr_room_bond_active(void) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].isBond) return 1;
    }
    return 0;
}

extern "C" int vr_mr_room_is_plucked(int entityId) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].entityId == entityId) return 1;
    }
    return 0;
}

extern "C" int vr_mr_room_get_actor(int slot, GevrMrRoomActor *out) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active || !out) return 0;
    *out = s_roomActors[slot];
    return 1;
}

extern "C" int vr_mr_pluck_grip_busy(void) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].state == VR_MR_ROOM_ACTOR_HELD) return 1;
    }
    return (s_hoverKind[0] != 0 || s_hoverKind[1] != 0) ? 1 : 0;
}

extern "C" int vr_mr_offhand_state(float *scaleOut, int *grippingOut) {
    if (!vr_mr_active()) {
        return 0;
    }
    /* Show Bond's virtual left watch arm ONLY while the tracked off-hand is inside the
     * MR game world (Diorama tabletop or Window portal); hide it outside in real passthrough
     * so your real hand is unobstructed. */
    float gpos[3], gquat[4];
    if (!gevrVrGripPosePlay(0, gpos, gquat) || !mr_point_in_return_zone(gpos)) {
        return 0;
    }
    if (scaleOut) {
        *scaleOut = vr_mr_diorama_active()
            ? mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX)
            : 1.0f;
    }
    if (grippingOut) {
        *grippingOut = (s_offHandCurl > 0.55f) ? 1 : 0;
    }
    return 1;
}

extern "C" int vr_mr_room_actor_view_mtx(int slot, float outMtx[16]) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active || !outMtx) {
        return 0;
    }
    const GevrMrRoomActor &a = s_roomActors[slot];
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;

    const float unscaledPerM = vr_mr_diorama_active()
        ? (mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
        : MR_UNITS_PER_METRE;
    const float s = (a.heightM / 1.80f) * (unscaledPerM / 100.0f);

    float mxP[3], myP[3], mzP[3];
    if (s_actorUseQuat[slot]) {
        const float lx[3] = { 1.0f, 0.0f, 0.0f };
        const float ly[3] = { 0.0f, 1.0f, 0.0f };
        const float lz[3] = { 0.0f, 0.0f, 1.0f };
        mr_quat_rotate(s_actorHoldQuat[slot], lx, mxP);
        mr_quat_rotate(s_actorHoldQuat[slot], ly, myP);
        mr_quat_rotate(s_actorHoldQuat[slot], lz, mzP);
    } else {
        const float cy = std::cos(a.yaw);
        const float sy = std::sin(a.yaw);
        /* GoldenEye character local axes: +X left, +Y up, +Z forward (-sin(yaw), 0, cos(yaw)) */
        mxP[0] =  cy; mxP[1] = 0.0f; mxP[2] = sy;
        myP[0] = 0.0f; myP[1] = 1.0f; myP[2] = 0.0f;
        mzP[0] = -sy; mzP[1] = 0.0f; mzP[2] = cy;
    }
    const float dP[3]  = { a.pos[0] - hp[0], a.pos[1] - hp[1], a.pos[2] - hp[2] };

    float ax[3], ay[3], az[3], t[3];
    mr_quat_inv_rotate(hq, mxP, ax);
    mr_quat_inv_rotate(hq, myP, ay);
    mr_quat_inv_rotate(hq, mzP, az);
    mr_quat_inv_rotate(hq, dP,  t);

    /* GoldenEye Mtxf is row-major (v' = v * M): rows 0..2 are basis, row 3 is translation */
    outMtx[0]  = ax[0] * s; outMtx[1]  = ax[1] * s; outMtx[2]  = ax[2] * s; outMtx[3]  = 0.0f;
    outMtx[4]  = ay[0] * s; outMtx[5]  = ay[1] * s; outMtx[6]  = ay[2] * s; outMtx[7]  = 0.0f;
    outMtx[8]  = az[0] * s; outMtx[9]  = az[1] * s; outMtx[10] = az[2] * s; outMtx[11] = 0.0f;
    outMtx[12] = t[0] * unscaledPerM;
    outMtx[13] = t[1] * unscaledPerM;
    outMtx[14] = t[2] * unscaledPerM;
    outMtx[15] = 1.0f;
    return 1;
}

extern "C" int vr_mr_room_space_to_view_mtx(float unitsPerPlayM, float outMtx[16]) {
    if (!vr_mr_active() || !outMtx || unitsPerPlayM <= 1e-3f) return 0;
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    const float unscaledPerM = vr_mr_diorama_active()
        ? (mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
        : MR_UNITS_PER_METRE;
    const float s = unscaledPerM / unitsPerPlayM;

    const float lx[3] = { 1.0f, 0.0f, 0.0f };
    const float ly[3] = { 0.0f, 1.0f, 0.0f };
    const float lz[3] = { 0.0f, 0.0f, 1.0f };
    const float nhp[3] = { -hp[0], -hp[1], -hp[2] };
    float ax[3], ay[3], az[3], t[3];
    mr_quat_inv_rotate(hq, lx, ax);
    mr_quat_inv_rotate(hq, ly, ay);
    mr_quat_inv_rotate(hq, lz, az);
    mr_quat_inv_rotate(hq, nhp, t);

    outMtx[0]  = ax[0] * s; outMtx[1]  = ax[1] * s; outMtx[2]  = ax[2] * s; outMtx[3]  = 0.0f;
    outMtx[4]  = ay[0] * s; outMtx[5]  = ay[1] * s; outMtx[6]  = ay[2] * s; outMtx[7]  = 0.0f;
    outMtx[8]  = az[0] * s; outMtx[9]  = az[1] * s; outMtx[10] = az[2] * s; outMtx[11] = 0.0f;
    outMtx[12] = t[0] * unscaledPerM;
    outMtx[13] = t[1] * unscaledPerM;
    outMtx[14] = t[2] * unscaledPerM;
    outMtx[15] = 1.0f;
    return 1;
}

extern "C" int vr_mr_view_to_play(const float viewPos[3], float outPlay[3]) {
    if (!vr_mr_active() || !viewPos || !outPlay) return 0;
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    const float unscaledPerM = vr_mr_diorama_active()
        ? (mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
        : MR_UNITS_PER_METRE;
    if (unscaledPerM <= 1e-3f) return 0;
    const float vM[3] = { viewPos[0] / unscaledPerM, viewPos[1] / unscaledPerM, viewPos[2] / unscaledPerM };
    float rP[3];
    mr_quat_rotate(hq, vM, rP);
    outPlay[0] = hp[0] + rP[0];
    outPlay[1] = hp[1] + rP[1];
    outPlay[2] = hp[2] + rP[2];
    return 1;
}

/* The Window's portal, as the renderer tests it (gfx_opengl.cpp gevr_mr_win_kind): the level
 * shows where the line from the eye through a point crosses the Window's surface; what is in
 * front of it may come out (docs/mr-window-rework.md). */
static float mr_window_feather(float halfW, float halfH) {
    const float minHalf = (halfW < halfH) ? halfW : halfH;
    return mr_clamp(minHalf * 0.14f, 0.025f, 0.080f);
}

extern "C" int vr_mr_window_shader(float unitsPerM, float mat[16], float eyes[6], float rect[4], float fx[4]) {
    if (!vr_mr_stencil_mask_active() || unitsPerM <= 1e-3f || !mat || !eyes || !rect || !fx) return 0;
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    mr_window_curve_update();
    const float c = std::cos(s_winYaw);
    const float s = std::sin(s_winYaw);
    /* the Window's axes in play space (mr_window_point): right, up, front (toward the viewer) */
    const float axes[3][3] = { { c, 0.0f, -s }, { 0.0f, 1.0f, 0.0f }, { s, 0.0f, c } };
    const float rel[3] = { hp[0] - s_winPos[0], hp[1] - s_winPos[1], hp[2] - s_winPos[2] };
    for (int i = 0; i < 3; i++) {
        /* local_i = axis_i . (head + R cam / units - window) = (R^T axis_i) . cam / units + axis_i . (head - window) */
        float r[3];
        mr_quat_inv_rotate(hq, axes[i], r);
        mat[0 * 4 + i] = r[0] / unitsPerM;
        mat[1 * 4 + i] = r[1] / unitsPerM;
        mat[2 * 4 + i] = r[2] / unitsPerM;
        mat[3 * 4 + i] = axes[i][0] * rel[0] + axes[i][1] * rel[1] + axes[i][2] * rel[2];
        for (int e = 0; e < 2; e++) {
            eyes[e * 3 + i] = axes[i][0] * (s_eyePos[e][0] - s_winPos[0])
                            + axes[i][1] * (s_eyePos[e][1] - s_winPos[1])
                            + axes[i][2] * (s_eyePos[e][2] - s_winPos[2]);
        }
    }
    mat[3] = mat[7] = mat[11] = 0.0f;
    mat[15] = 1.0f;
    const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
    const float halfH = halfW * MR_WIN_ASPECT;
    rect[0] = halfW;
    rect[1] = halfH;
    rect[2] = s_winCurveR;
    rect[3] = VR_MR_WINDOW_POP_OUT_M;
    fx[0] = mr_window_feather(halfW, halfH);
    fx[1] = VR_MR_WINDOW_POP_FADE_M;
    fx[2] = VR_MR_WINDOW_SIDE_M;
    fx[3] = 0.0f;
    return 1;
}

extern "C" int vr_mr_window_cutscene_wanted(void) {
    return (vr_mr_mode() == GEVR_MR_WINDOW && s_winPlaced) ? 1 : 0;
}

extern "C" void vr_mr_set_aim_line(int on, const float from[3], const float to[3]) {
    s_aimLineOn = on && from && to && VrMrDioramaAimLine;
    if (s_aimLineOn) {
        for (int i = 0; i < 3; i++) { s_aimLine[0][i] = from[i]; s_aimLine[1][i] = to[i]; }
    }
}

extern "C" int vr_mr_window_portal(void) {
    return (vr_mr_window_active() && s_winPlaced) ? 1 : 0;
}

/* The cutscene's camera stands where you stood when the Window was placed (its distance in
 * front of it, at its centre's height, looking through it); your head's offset and turn from
 * there move and turn the view, so the scene stays put behind the window as you lean. The
 * world is a turn of play space (bondview2.c gevrStereoLook), so a camera's right is
 * look x up in both. */
extern "C" int vr_mr_window_cutscene_camera(float pos[3], float look[3], float up[3], float unitsPerM) {
    if (!vr_mr_window_cutscene_wanted() || !pos || !look || !up || unitsPerM <= 1e-3f) return 0;
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    /* the cutscene camera's frame in the world */
    float f[3] = { look[0], look[1], look[2] };
    const float lookLen = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (lookLen < 1e-5f) return 0;
    for (float &v : f) v /= lookLen;
    float u[3] = { up[0], up[1], up[2] };
    const float along = u[0] * f[0] + u[1] * f[1] + u[2] * f[2];
    for (int i = 0; i < 3; i++) u[i] -= along * f[i];
    const float uLen = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    if (uLen < 1e-5f) return 0;
    for (float &v : u) v /= uLen;
    const float r[3] = { f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0] };
    /* the spot it stands for: the Window's axes (right, up, front toward you) */
    const float c = std::cos(s_winYaw), s = std::sin(s_winYaw);
    const float ax[3][3] = { { c, 0.0f, -s }, { 0.0f, 1.0f, 0.0f }, { s, 0.0f, c } };
    const float dist = mr_clamp(VrMrWindowDist, VR_MR_WINDOW_DIST_MIN, VR_MR_WINDOW_DIST_MAX);
    const float hOff = mr_clamp(VrMrWindowHeight, -VR_MR_WINDOW_HEIGHT_MAX, VR_MR_WINDOW_HEIGHT_MAX);
    const float spot[3] = { s_winPos[0] + ax[2][0] * dist, s_winPos[1] - hOff, s_winPos[2] + ax[2][2] * dist };
    auto toSpot = [&](const float v[3], float out[3]) {
        for (int i = 0; i < 3; i++) out[i] = ax[i][0] * v[0] + ax[i][1] * v[1] + ax[i][2] * v[2];
    };
    /* ... and from the spot's frame (x right, y up, z back) to the camera's in the world */
    auto toWorld = [&](const float v[3], float out[3]) {
        for (int i = 0; i < 3; i++) out[i] = r[i] * v[0] + u[i] * v[1] - f[i] * v[2];
    };
    const float d[3] = { hp[0] - spot[0], hp[1] - spot[1], hp[2] - spot[2] };
    float rel[3], move[3];
    toSpot(d, rel);
    toWorld(rel, move);
    const float fwdLocal[3] = { 0.0f, 0.0f, -1.0f }, upLocal[3] = { 0.0f, 1.0f, 0.0f };
    float hf[3], hu[3], hfS[3], huS[3];
    mr_quat_rotate(hq, fwdLocal, hf);
    mr_quat_rotate(hq, upLocal, hu);
    toSpot(hf, hfS);
    toSpot(hu, huS);
    /* the view's forward in the spot's frame is -z: the head's forward hfS there is (x, y, z) */
    float nl[3], nu[3];
    toWorld(hfS, nl);
    toWorld(huS, nu);
    for (int i = 0; i < 3; i++) {
        pos[i] += move[i] * unitsPerM;
        look[i] = nl[i] * lookLen;
        up[i] = nu[i];
    }
    return 1;
}

extern "C" void vr_mr_window_resize(float dist, float fovDeg) {
    if (vr_mr_mode() != GEVR_MR_WINDOW) return;
    dist = mr_clamp(dist, VR_MR_WINDOW_DIST_MIN, VR_MR_WINDOW_DIST_MAX);
    const float fov = mr_clamp(fovDeg, 10.0f, 170.0f) * MR_PI / 180.0f;
    VrMrWindowWidth = mr_clamp(2.0f * dist * std::tan(0.5f * fov), VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
    VrMrWindowDist = dist;
    if (s_winPlaced && s_headValid) {
        /* the same facing, at the new distance from the head */
        s_winPos[0] = s_headPos[0] - std::sin(s_winYaw) * dist;
        s_winPos[2] = s_headPos[2] - std::cos(s_winYaw) * dist;
    }
    mr_window_curve_update();
}

static bool mr_mat4_invert(const float m[16], float inv[16]) {
    float t[16];
    t[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    t[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    t[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    t[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    t[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    t[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    t[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    t[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    t[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    t[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    t[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    t[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    t[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    t[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    t[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    t[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    const float det = m[0] * t[0] + m[1] * t[4] + m[2] * t[8] + m[3] * t[12];
    if (std::fabs(det) < 1e-12f) return false;
    for (int i = 0; i < 16; i++) inv[i] = t[i] / det;
    return true;
}

extern "C" int vr_mr_window_screen_mats(const float vp0[16], const float vp1[16], float out[32]) {
    if (!vr_mr_stencil_mask_active() || !vp0 || !vp1 || !out) return 0;
    const float c = std::cos(s_winYaw), s = std::sin(s_winYaw);
    const float ax[3][3] = { { c, 0.0f, -s }, { 0.0f, 1.0f, 0.0f }, { s, 0.0f, c } };
    float w[16] = { 0 };   /* play space to the Window's frame, column-major */
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) w[k * 4 + i] = ax[i][k];
        w[12 + i] = -(ax[i][0] * s_winPos[0] + ax[i][1] * s_winPos[1] + ax[i][2] * s_winPos[2]);
    }
    w[15] = 1.0f;
    for (int e = 0; e < 2; e++) {
        float inv[16];
        if (!mr_mat4_invert(e ? vp1 : vp0, inv)) return 0;
        float *o = out + e * 16;
        for (int col = 0; col < 4; col++)
            for (int row = 0; row < 4; row++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) sum += w[k * 4 + row] * inv[col * 4 + k];
                o[col * 4 + row] = sum;
            }
    }
    return 1;
}

extern "C" int vr_mr_window_screen(float pos[3], float *yaw, float *width, float *height, float *curveR) {
    if (vr_mr_mode() != GEVR_MR_WINDOW || !s_winPlaced) return 0;
    mr_window_curve_update();
    const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
    if (pos) { pos[0] = s_winPos[0]; pos[1] = s_winPos[1]; pos[2] = s_winPos[2]; }
    if (yaw) *yaw = s_winYaw;
    if (width) *width = 2.0f * halfW;
    if (height) *height = 2.0f * halfW * MR_WIN_ASPECT;
    if (curveR) *curveR = s_winCurveR;
    return 1;
}

/* ============================================================================
 * OpenGL ES / Desktop Multiview Portal Mask, 3D Frame & Tabletop Rim Renderer
 * ============================================================================ */
#if !defined(GEVR_HEADLESS) && !defined(GEVR_MR_NO_GL)

static GLuint s_mrProg        = 0;
static GLuint s_mrVao         = 0;
static GLuint s_mrVbo         = 0;
static GLint  s_mrVp0Loc      = -1;
static GLint  s_mrVp1Loc      = -1;
static GLint  s_mrColLoc      = -1;

static bool mr_ensure_gl(void) {
    if (s_mrProg == 0xffffffffu) return false;
    if (s_mrProg != 0) return true;

    const char *vs =
        "#version 300 es\n"
        "#extension GL_OVR_multiview2 : require\n"
        "layout(num_views = 2) in;\n"
        "uniform mat4 uVP0;\n"
        "uniform mat4 uVP1;\n"
        "layout(location = 0) in vec3 aPos;\n"
        "void main() {\n"
        "    gl_Position = ((gl_ViewID_OVR == 0u) ? uVP0 : uVP1) * vec4(aPos, 1.0);\n"
        "}\n";
    const char *fs =
        "#version 300 es\n"
        "precision mediump float;\n"
        "uniform vec4 uColor;\n"
        "out vec4 outColor;\n"
        "void main() { outColor = uColor; }\n";

    GLint prevVao = 0, prevBuf = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);

    GLuint v = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(v, 1, &vs, nullptr);
    glCompileShader(v);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(f, 1, &fs, nullptr);
    glCompileShader(f);

    s_mrProg = glCreateProgram();
    glAttachShader(s_mrProg, v);
    glAttachShader(s_mrProg, f);
    glLinkProgram(s_mrProg);
    glDeleteShader(v);
    glDeleteShader(f);

    GLint ok = 0;
    glGetProgramiv(s_mrProg, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512] = { 0 };
        glGetProgramInfoLog(s_mrProg, sizeof(log) - 1, nullptr, log);
        MR_LOGE("MR shader link failed: %s", log);
        glDeleteProgram(s_mrProg);
        s_mrProg = 0xffffffffu;
        return false;
    }

    s_mrVp0Loc = glGetUniformLocation(s_mrProg, "uVP0");
    s_mrVp1Loc = glGetUniformLocation(s_mrProg, "uVP1");
    s_mrColLoc = glGetUniformLocation(s_mrProg, "uColor");

    glGenVertexArrays(1, &s_mrVao);
    glGenBuffers(1, &s_mrVbo);
    glBindVertexArray(s_mrVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_mrVbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void *)0);

    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    return true;
}

static void mr_window_point(float lx, float ly, float lz, float out[3]) {
    const float c = std::cos(s_winYaw);
    const float s = std::sin(s_winYaw);
    if (s_winCurveR > 0.0f) {
        /* on the arc at lx along it, then lz along its normal (toward its axis) */
        const float th = lx / s_winCurveR;
        const float sn = std::sin(th), cs = std::cos(th);
        const float bx = s_winCurveR * sn - lz * sn;
        const float bz = s_winCurveR * (1.0f - cs) + lz * cs;
        lx = bx;
        lz = bz;
    }
    out[0] = s_winPos[0] + lx * c + lz * s;
    out[1] = s_winPos[1] + ly;
    out[2] = s_winPos[2] - lx * s + lz * c;
}

/* A rectangle of the Window's surface, [x0..x1] x [y0..y1] at depth lz: one quad flat,
 * a strip of quads curved (each a column). Returns the vertices emitted. */
static int mr_emit_window_rect(float *&dst, float x0, float y0, float x1, float y1, float lz) {
    const int n = s_winCurveR > 0.0f ? MR_WIN_COLUMNS : 1;
    float p0[3], p1[3], p2[3], p3[3];
    auto push = [&](const float p[3]) { *dst++ = p[0]; *dst++ = p[1]; *dst++ = p[2]; };
    for (int i = 0; i < n; i++) {
        const float xa = x0 + (x1 - x0) * (float)i / (float)n;
        const float xb = x0 + (x1 - x0) * (float)(i + 1) / (float)n;
        mr_window_point(xa, y0, lz, p0);
        mr_window_point(xb, y0, lz, p1);
        mr_window_point(xb, y1, lz, p2);
        mr_window_point(xa, y1, lz, p3);
        push(p0); push(p1); push(p2);
        push(p0); push(p2); push(p3);
    }
    return n * 6;
}

static void mr_diorama_point(float tx, float ty, float tz, float out[3]) {
    const float c = std::cos(s_dioYaw);
    const float s = std::sin(s_dioYaw);
    out[0] = s_dioPos[0] + tx * c + tz * s;
    out[1] = s_dioPos[1] + ty;
    out[2] = s_dioPos[2] - tx * s + tz * c;
}

static void mr_emit_quad(float *&dst, const float p0[3], const float p1[3],
                         const float p2[3], const float p3[3]) {
    auto push = [&](const float p[3]) {
        *dst++ = p[0]; *dst++ = p[1]; *dst++ = p[2];
    };
    push(p0); push(p1); push(p2);
    push(p0); push(p2); push(p3);
}

static void mr_draw_tris(const float vp0[16], const float vp1[16],
                         const float *verts, int numVerts,
                         float r, float g, float b, float a) {
    glUseProgram(s_mrProg);
    glUniformMatrix4fv(s_mrVp0Loc, 1, GL_FALSE, vp0);
    glUniformMatrix4fv(s_mrVp1Loc, 1, GL_FALSE, vp1);
    glUniform4f(s_mrColLoc, r, g, b, a);
    glBindVertexArray(s_mrVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_mrVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(numVerts * 3 * sizeof(float)), verts, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, numVerts);
}

extern "C" void vr_mr_begin_eye_pass(const float vp0[16], const float vp1[16]) {
    /* The Window's portal is a test in the renderer's fragment shader (gfx_opengl_set_mr_window),
     * no longer a stencil mask: the level only through it, and guards, props and your hands
     * free to come out in front of it (docs/mr-window-rework.md). */
    gfx_opengl_set_mr_portal_stencil(0);
    extern float vr_world_scale;
    float mat[16], eyes[6], rect[4], fx[4], scr[32];
    if (vr_mr_window_shader(vr_world_scale, mat, eyes, rect, fx) && vr_mr_window_screen_mats(vp0, vp1, scr)) {
        gfx_opengl_set_mr_window(1, mat, eyes, rect, fx, scr);
    } else {
        gfx_opengl_set_mr_window(0, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
}

static void mr_draw_window_frame(const float vp0[16], const float vp1[16],
                                 float halfW, float halfH, float border,
                                 float r, float g, float b, float a) {
    /* 4 border strips around [-halfW..+halfW] x [-halfH..+halfH] */
    const float ow = halfW + border;
    const float oh = halfH + border;
    float verts[(2 * MR_WIN_COLUMNS + 2) * 6 * 3];
    float *dst = verts;
    float p0[3], p1[3], p2[3], p3[3];
    int count = 0;

    /* Top and bottom: a strip of columns when curved */
    count += mr_emit_window_rect(dst, -ow, halfH, ow, oh, 0.0f);
    count += mr_emit_window_rect(dst, -ow, -oh, ow, -halfH, 0.0f);

    /* Left */
    mr_window_point(-ow,    -halfH, 0.0f, p0);
    mr_window_point(-halfW, -halfH, 0.0f, p1);
    mr_window_point(-halfW,  halfH, 0.0f, p2);
    mr_window_point(-ow,     halfH, 0.0f, p3);
    mr_emit_quad(dst, p0, p1, p2, p3);

    /* Right */
    mr_window_point(halfW, -halfH, 0.0f, p0);
    mr_window_point(ow,    -halfH, 0.0f, p1);
    mr_window_point(ow,     halfH, 0.0f, p2);
    mr_window_point(halfW,  halfH, 0.0f, p3);
    mr_emit_quad(dst, p0, p1, p2, p3);
    count += 12;

    mr_draw_tris(vp0, vp1, verts, count, r, g, b, a);
}

extern "C" void vr_mr_end_eye_pass(const float vp0[16], const float vp1[16]) {
    gfx_opengl_set_mr_portal_stencil(0);
    if (!vr_mr_active()) return;

    /* Always turn off portal stencil masking before pause panel / borders */
    if (vr_mr_stencil_mask_active()) {
        glDisable(GL_STENCIL_TEST);
        glStencilMask(0xff);
    }

    const int m = vr_mr_mode();
    if (m != GEVR_MR_WINDOW && m != GEVR_MR_DIORAMA) return;
    if (!mr_ensure_gl()) return;

    GLint prevProg = 0, prevVao = 0, prevBuf = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    const GLboolean depthOn   = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean cullOn    = glIsEnabled(GL_CULL_FACE);
    const GLboolean blendOn   = glIsEnabled(GL_BLEND);
    const GLboolean scissorOn = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    GLint srcRGB = 0, dstRGB = 0, srcA = 0, dstA = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_FALSE);

    if (m == GEVR_MR_WINDOW && s_winPlaced) {
        const float halfW = 0.5f * mr_clamp(VrMrWindowWidth, VR_MR_WINDOW_WIDTH_MIN, VR_MR_WINDOW_WIDTH_MAX);
        const float halfH = halfW * MR_WIN_ASPECT;

        if (s_winInside) {
            /* Reverse portal: looking back at the window frame punches alpha=0
             * so your real room stays visible behind you like a doorway home. */
            float verts[MR_WIN_COLUMNS * 6 * 3];
            float *dst = verts;
            const int n = mr_emit_window_rect(dst, -halfW, -halfH, halfW, halfH, 0.0f);
            glDisable(GL_BLEND);
            mr_draw_tris(vp0, vp1, verts, n, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        /* (outside, the portal's feather is the renderer's: gfx_opengl.cpp gevr_mr_win_kind) */

        /* Only show the golden frame guide while gripping to move/resize the Window */
        if (s_grabbing) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            const float outerB = 0.020f;
            mr_draw_window_frame(vp0, vp1, halfW, halfH, outerB, 0.85f * 0.9f, 0.68f * 0.9f, 0.22f * 0.9f, 0.9f);
        }
    } else if (m == GEVR_MR_DIORAMA && s_dioPlaced && s_grabbing) {
        /* Only show the golden tabletop rim while gripping to move/resize/rotate the Diorama */
        const float r = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
        const float w = 0.012f;
        const float ro = r + w;
        float verts[4 * 6 * 3];
        float *dst = verts;
        float p0[3], p1[3], p2[3], p3[3];

        /* Front (+Z) edge */
        mr_diorama_point(-ro, 0.0f,  r, p0);
        mr_diorama_point( ro, 0.0f,  r, p1);
        mr_diorama_point( ro, 0.0f, ro, p2);
        mr_diorama_point(-ro, 0.0f, ro, p3);
        mr_emit_quad(dst, p0, p1, p2, p3);

        /* Back (-Z) edge */
        mr_diorama_point(-ro, 0.0f, -ro, p0);
        mr_diorama_point( ro, 0.0f, -ro, p1);
        mr_diorama_point( ro, 0.0f, -r,  p2);
        mr_diorama_point(-ro, 0.0f, -r,  p3);
        mr_emit_quad(dst, p0, p1, p2, p3);

        /* Left (-X) edge */
        mr_diorama_point(-ro, 0.0f, -r, p0);
        mr_diorama_point(-r,  0.0f, -r, p1);
        mr_diorama_point(-r,  0.0f,  r, p2);
        mr_diorama_point(-ro, 0.0f,  r, p3);
        mr_emit_quad(dst, p0, p1, p2, p3);

        /* Right (+X) edge */
        mr_diorama_point(r,  0.0f, -r, p0);
        mr_diorama_point(ro, 0.0f, -r, p1);
        mr_diorama_point(ro, 0.0f,  r, p2);
        mr_diorama_point(r,  0.0f,  r, p3);
        mr_emit_quad(dst, p0, p1, p2, p3);

        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const float a = 0.85f;
        mr_draw_tris(vp0, vp1, verts, 24, 0.78f * a, 0.62f * a, 0.22f * a, a);

        /* Subtle upper ceiling-slice plane guide while gripping in Dollhouse mode so you
         * can see the exact cut height rise and fall over tunnels & mountains in real time. */
        if (VrMrDioramaRoofCut == 1) {
            const float scale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
            const float sliceY = mr_clamp(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) / scale;
            const float rw = 0.005f;
            const float rro = r + rw;
            float rverts[4 * 6 * 3];
            float *rdst = rverts;
            mr_diorama_point(-rro, sliceY,  r,   p0); mr_diorama_point( rro, sliceY,  r,   p1);
            mr_diorama_point( rro, sliceY,  rro, p2); mr_diorama_point(-rro, sliceY,  rro, p3);
            mr_emit_quad(rdst, p0, p1, p2, p3);
            mr_diorama_point(-rro, sliceY, -rro, p0); mr_diorama_point( rro, sliceY, -rro, p1);
            mr_diorama_point( rro, sliceY, -r,   p2); mr_diorama_point(-rro, sliceY, -r,   p3);
            mr_emit_quad(rdst, p0, p1, p2, p3);
            mr_diorama_point(-rro, sliceY, -r,   p0); mr_diorama_point(-r,   sliceY, -r,   p1);
            mr_diorama_point(-r,   sliceY,  r,   p2); mr_diorama_point(-rro, sliceY,  r,   p3);
            mr_emit_quad(rdst, p0, p1, p2, p3);
            mr_diorama_point( r,   sliceY, -r,   p0); mr_diorama_point( rro, sliceY, -r,   p1);
            mr_diorama_point( rro, sliceY,  r,   p2); mr_diorama_point( r,   sliceY,  r,   p3);
            mr_emit_quad(rdst, p0, p1, p2, p3);
            const float ra = 0.45f;
            mr_draw_tris(vp0, vp1, rverts, 24, 0.35f * ra, 0.88f * ra, 0.95f * ra, ra);
        }
    }

    /* Room-space visuals: return-to-map indicator, pluck hover ring, and off-hand pointer ray.
     * Shadows are rendered natively by GoldenEye's depth-tested doshadow() inside gevrMrRoomRender
     * (no duplicate depth-less GL disc overlapping characters' boots/legs). */
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        auto drawBeam = [&](const float pA[3], const float pB[3], float halfW, float r, float g, float b, float a) {
            const float dx = pB[0] - pA[0], dy = pB[1] - pA[1], dz = pB[2] - pA[2];
            const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len < 1e-4f) return;
            const float dir[3] = { dx / len, dy / len, dz / len };
            /* Camera-facing side vector */
            const float toH[3] = {
                s_headPos[0] - 0.5f * (pA[0] + pB[0]),
                s_headPos[1] - 0.5f * (pA[1] + pB[1]),
                s_headPos[2] - 0.5f * (pA[2] + pB[2])
            };
            float side[3] = {
                dir[1] * toH[2] - dir[2] * toH[1],
                dir[2] * toH[0] - dir[0] * toH[2],
                dir[0] * toH[1] - dir[1] * toH[0]
            };
            float sl = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
            if (sl < 1e-4f) { side[0] = 0.0f; side[1] = 1.0f; side[2] = 0.0f; sl = 1.0f; }
            side[0] = side[0] / sl * halfW;
            side[1] = side[1] / sl * halfW;
            side[2] = side[2] / sl * halfW;
            const float q0[3] = { pA[0] - side[0], pA[1] - side[1], pA[2] - side[2] };
            const float q1[3] = { pA[0] + side[0], pA[1] + side[1], pA[2] + side[2] };
            const float q2[3] = { pB[0] + side[0], pB[1] + side[1], pB[2] + side[2] };
            const float q3[3] = { pB[0] - side[0], pB[1] - side[1], pB[2] - side[2] };
            float v[6 * 3];
            float *d = v;
            mr_emit_quad(d, q0, q1, q2, q3);
            mr_draw_tris(vp0, vp1, v, 6, r * a, g * a, b * a, a);
        };

        auto drawRingFace = [&](const float center[3], float rIn, float rOut, float r, float g, float b, float a) {
            float toH[3] = { s_headPos[0] - center[0], s_headPos[1] - center[1], s_headPos[2] - center[2] };
            float tl = std::sqrt(toH[0] * toH[0] + toH[1] * toH[1] + toH[2] * toH[2]);
            if (tl < 1e-4f) return;
            toH[0] /= tl; toH[1] /= tl; toH[2] /= tl;
            const float upRef[3] = { 0.0f, 1.0f, 0.0f };
            float u[3] = {
                upRef[1] * toH[2] - upRef[2] * toH[1],
                upRef[2] * toH[0] - upRef[0] * toH[2],
                upRef[0] * toH[1] - upRef[1] * toH[0]
            };
            float ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            if (ul < 1e-4f) { u[0] = 1.0f; u[1] = 0.0f; u[2] = 0.0f; ul = 1.0f; }
            u[0] /= ul; u[1] /= ul; u[2] /= ul;
            const float wv[3] = {
                toH[1] * u[2] - toH[2] * u[1],
                toH[2] * u[0] - toH[0] * u[2],
                toH[0] * u[1] - toH[1] * u[0]
            };
            constexpr int SEG = 16;
            float v[SEG * 6 * 3];
            float *d = v;
            for (int k = 0; k < SEG; k++) {
                const float a0 = (2.0f * MR_PI * k) / SEG;
                const float a1 = (2.0f * MR_PI * (k + 1)) / SEG;
                const float c0 = std::cos(a0), s0 = std::sin(a0);
                const float c1 = std::cos(a1), s1 = std::sin(a1);
                const float p0[3] = { center[0] + (u[0] * c0 + wv[0] * s0) * rIn,  center[1] + (u[1] * c0 + wv[1] * s0) * rIn,  center[2] + (u[2] * c0 + wv[2] * s0) * rIn };
                const float p1[3] = { center[0] + (u[0] * c0 + wv[0] * s0) * rOut, center[1] + (u[1] * c0 + wv[1] * s0) * rOut, center[2] + (u[2] * c0 + wv[2] * s0) * rOut };
                const float p2[3] = { center[0] + (u[0] * c1 + wv[0] * s1) * rOut, center[1] + (u[1] * c1 + wv[1] * s1) * rOut, center[2] + (u[2] * c1 + wv[2] * s1) * rOut };
                const float p3[3] = { center[0] + (u[0] * c1 + wv[0] * s1) * rIn,  center[1] + (u[1] * c1 + wv[1] * s1) * rIn,  center[2] + (u[2] * c1 + wv[2] * s1) * rIn };
                mr_emit_quad(d, p0, p1, p2, p3);
            }
            mr_draw_tris(vp0, vp1, v, SEG * 6, r * a, g * a, b * a, a);
        };

        /* Return-to-map indicator when holding a character back over the Diorama/Window.
         * Use the held actor's rotated up axis (matching ac.pos = holdTip - upPlay * pivotH)
         * so the ring stays rock-solid centered on Bond's waist when twisting your wrist. */
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            const GevrMrRoomActor &ac = s_roomActors[i];
            if (!ac.active) continue;
            if (ac.state == VR_MR_ROOM_ACTOR_HELD && ac.heldHand >= 0 && ac.heldHand <= 1 && s_heldOverReturn[ac.heldHand]) {
                float upPlay[3] = { 0.0f, 1.0f, 0.0f };
                if (s_actorUseQuat[i]) {
                    const float upLocal[3] = { 0.0f, 1.0f, 0.0f };
                    mr_quat_rotate(s_actorHoldQuat[i], upLocal, upPlay);
                }
                const float pivotH = ac.heightM * 0.50f;
                const float mid[3] = {
                    ac.pos[0] + upPlay[0] * pivotH,
                    ac.pos[1] + upPlay[1] * pivotH,
                    ac.pos[2] + upPlay[2] * pivotH
                };
                drawRingFace(mid, 0.044f, 0.055f, 0.25f, 0.95f, 0.72f, 0.72f);
            }
        }

        /* The Diorama's aim line: faint, from Bond along his aim to where the shot lands */
        if (m == GEVR_MR_DIORAMA && s_aimLineOn) {
            drawBeam(s_aimLine[0], s_aimLine[1], 0.0016f, 1.0f, 0.30f, 0.22f, 0.32f);
            drawRingFace(s_aimLine[1], 0.0f, 0.007f, 1.0f, 0.30f, 0.22f, 0.55f);
        }

        /* Pluck hover highlight ring & subtle pointer beam (James Bond's real 3D hand
         * is rendered in gevrMrRenderOffHand via Fast3D in gunfire.c — no custom box hand).
         * Gunfire muzzle flashes use GoldenEye's real 3D barrel flash (gevr_heldgun.c)
         * rather than fake GL circles or laser lines! */
        if (s_hoverKind[0] != 0) {
            drawRingFace(s_hoverPos[0], 0.042f, 0.056f, 0.95f, 0.78f, 0.22f, 0.88f);
            if (s_hoverDrawRay[0]) {
                drawBeam(s_hoverRayA[0], s_hoverPos[0], 0.0018f, 0.98f, 0.82f, 0.25f, 0.48f);
            }
        }
    }

    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    glUseProgram((GLuint)prevProg);
    glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
    glDepthMask(depthMask);
    if (!blendOn)  glDisable(GL_BLEND);
    if (depthOn)   glEnable(GL_DEPTH_TEST);
    if (cullOn)    glEnable(GL_CULL_FACE);
    if (scissorOn) glEnable(GL_SCISSOR_TEST);
}

extern "C" void vr_mr_gl_shutdown(void) {
    if (s_mrProg && s_mrProg != 0xffffffffu) glDeleteProgram(s_mrProg);
    if (s_mrVao) glDeleteVertexArrays(1, &s_mrVao);
    if (s_mrVbo) glDeleteBuffers(1, &s_mrVbo);
    s_mrProg = s_mrVao = s_mrVbo = 0;
}

#else /* GEVR_HEADLESS || GEVR_MR_NO_GL */

extern "C" void vr_mr_begin_eye_pass(const float vp0[16], const float vp1[16]) {
    (void)vp0; (void)vp1;
}
extern "C" void vr_mr_end_eye_pass(const float vp0[16], const float vp1[16]) {
    (void)vp0; (void)vp1;
}
extern "C" void vr_mr_gl_shutdown(void) { }

#endif
