#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "vr_mr.h"
#include "gevr_settings.h"

/* Controllable stubs for vr_mr.cpp's external queries */
static int s_passthrough = 1;
static int s_hmdClass    = GEVR_HMD_QUEST3;
static int s_gripValid   = 1;
static float s_gripPos[2][3] = { { -0.2f, 1.3f, -0.4f }, { 0.2f, 1.3f, -0.4f } };
static float s_gripQuat[2][4] = {
    { 0.70710678f, 0.0f, 0.0f, 0.70710678f },
    { 0.70710678f, 0.0f, 0.0f, 0.70710678f }
};

extern "C" {
int g_gevrStereo        = 1;
int VrPlayMode          = 1;
int VrThirdPerson       = 0;
int VrScreenPassthrough = 1;
float VrScreenCurve = 0.0f;   /* the Window flat, as these checks expect */

int vr_passthrough_supported(void) { return s_passthrough; }
int vr_headset_class(void) { return s_hmdClass; }
int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]) {
    if (!s_gripValid || hand < 0 || hand > 1) return 0;
    std::memcpy(pos, s_gripPos[hand], sizeof(float) * 3);
    std::memcpy(quat, s_gripQuat[hand], sizeof(float) * 4);
    return 1;
}
}

static void check(bool ok, const char *msg) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::exit(1);
    }
}

static bool nearf(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

static void updateHeadAt(float x, float y, float z) {
    const float lp[3] = { x - 0.032f, y, z };
    const float rp[3] = { x + 0.032f, y, z };
    const float q[4]  = { 0.0f, 0.0f, 0.0f, 1.0f }; /* facing -Z, +Y up */
    vr_mr_update_head(lp, q, rp, q);
}

static void test_gating_and_backends() {
    s_passthrough = 1;
    s_hmdClass = GEVR_HMD_QUEST3;
    vr_mr_set_alpha_blend_supported(0);
    check(vr_mr_backend() == GEVR_MR_BACKEND_FB_PASSTHROUGH, "Quest 3 uses FB passthrough backend");
    check(vr_mr_supported() == 1, "Window/Diorama supported on Quest 3");
    check(vr_mr_blocked_reason() == nullptr, "No blocked reason");

    s_hmdClass = GEVR_HMD_QUEST2;
    check(vr_mr_supported() == 1, "Window/Diorama work on Quest 2 too (void or passthrough)");

    s_passthrough = 0;
    s_hmdClass = GEVR_HMD_PC;
    vr_mr_set_alpha_blend_supported(1);
    check(vr_mr_backend() == GEVR_MR_BACKEND_ALPHA_BLEND, "ALPHA_BLEND backend detected when runtime supports it");
    check(vr_mr_supported() == 1, "Window/Diorama work on PCVR headsets too");

    /* Optional passthrough toggle: off -> black void, on -> room passthrough */
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrScreenPassthrough = 0;
    check(vr_mr_wants_passthrough() == 0, "Passthrough off -> black void in Diorama");
    VrScreenPassthrough = 1;
    check(vr_mr_wants_passthrough() == 1, "Passthrough on -> room feed in Diorama");
    VrPlayMode = 0;
    check(vr_mr_mode() == GEVR_MR_OFF, "Flat screen mode disables MR view mode");
    VrPlayMode = 1;

    /* Restore Quest 3 for remaining tests */
    s_passthrough = 1;
    s_hmdClass = GEVR_HMD_QUEST3;
    vr_mr_set_alpha_blend_supported(0);
}

static void test_window_and_lean_through() {
    g_gevrStereo = 1;
    VrMixedReality = GEVR_MR_WINDOW;
    VrMrWindowDist = 1.20f;
    VrMrWindowWidth = 1.10f;
    VrMrWindowHeight = 0.0f;
    VrThirdPerson = 0;

    /* Standing at origin facing -Z -> window placed at (0, 1.6, -1.2) */
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();
    check(vr_mr_window_active() == 1, "Window mode active");
    check(vr_mr_wants_passthrough() == 1, "Window wants passthrough");
    check(vr_mr_needs_transparent_eye() == 1, "Window clears eye alpha=0");
    check(vr_mr_skip_sky() == 0, "Window keeps GoldenEye sky inside portal");
    check(vr_mr_window_inside() == 0, "Starts outside window");
    check(vr_mr_stencil_mask_active() == 1, "Portal test active when outside window");
    /* First person by default (owner, 2026-11-30): Stereo VR through the portal */
    /* a fixed portal in both views: the head looks through it, the stick walks Bond */
    VrMrWindowThirdPerson = 0;
    check(vr_mr_suppress_head_walk() == 1, "First-person Window: the head never walks Bond");
    check(vr_mr_window_portal() == 1, "The Window is a fixed portal in play");
    VrMrWindowThirdPerson = 1;
    check(vr_mr_suppress_head_walk() == 1, "Third-person Window: the same");
    VrMrWindowThirdPerson = 0;

    /* On virtual screen (g_gevrStereo = 0), passthrough stays alive while MR is on */
    g_gevrStereo = 0;
    check(vr_mr_active() == 0, "MR stereo inactive on virtual screen");
    check(vr_mr_wants_passthrough() == 1, "Passthrough stays on behind virtual screen while MR enabled");
    g_gevrStereo = 1;

    /* The Window's own view setting decides, never the flat screen's VrThirdPerson */
    VrThirdPerson = 1;
    VrMrWindowThirdPerson = 0;
    check(vr_mr_wants_third_person() == 0, "Window is first person by default, even with flat 3P on");
    VrThirdPerson = 0;
    VrMrWindowThirdPerson = 1;
    check(vr_mr_wants_third_person() == 1, "Window view: Third person");
    VrMrWindowThirdPerson = 0;

    /* Lean right up to glass (lz = +0.01): still outside (no flicker) */
    updateHeadAt(0.0f, 1.6f, -1.19f);
    check(vr_mr_window_inside() == 0, "Hysteresis keeps outside right at glass");

    /* Lean 6 cm past the window plane (z = -1.26 -> lz = -0.06 < -0.04): enters full VR */
    updateHeadAt(0.0f, 1.6f, -1.26f);
    check(vr_mr_window_inside() == 1, "Leaning past plane enters portal");
    check(vr_mr_stencil_mask_active() == 0, "Portal test off once inside portal");
    check(vr_mr_suppress_head_walk() == 1, "Head through the window: still the portal's view, no walking");

    /* Pull back to lz = +0.02 (z = -1.18): stays inside due to +0.06 exit hysteresis */
    updateHeadAt(0.0f, 1.6f, -1.18f);
    check(vr_mr_window_inside() == 1, "Hysteresis keeps inside until +6cm past plane");

    /* Pull back to z = -1.10 (lz = +0.10 > +0.06): exits back to room */
    updateHeadAt(0.0f, 1.6f, -1.10f);
    check(vr_mr_window_inside() == 0, "Pulling back exits portal back into room");

    /* Two-grip grab & stick resize */
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();
    s_gripPos[0][0] = -0.20f; s_gripPos[1][0] = 0.20f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    check(vr_mr_is_grabbing() == 1, "Grab starts");
    /* Spread hands 1.5x wider */
    s_gripPos[0][0] = -0.30f; s_gripPos[1][0] = 0.30f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    check(VrMrWindowWidth > 1.5f && VrMrWindowWidth <= VR_MR_WINDOW_WIDTH_MAX, "Two-hand spread widens window");
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
    check(vr_mr_is_grabbing() == 0, "Grab releases cleanly");
}

/* The shader's portal test (gfx_opengl.cpp s_mrWinGlsl gevrMrWin), line for line in C++:
 * the draw's share at P seen from E, 0 hidden. kind 1 the level, 2 the rest, 3 your own. */
static float mr_win_share(int kind, const float P[3], const float E[3], const float rect[4], const float fx[4]) {
    auto smooth = [](float a, float b, float x) {
        float t = (x - a) / (b - a);
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        return t * t * (3.0f - 2.0f * t);
    };
    const float D[3] = { P[0] - E[0], P[1] - E[1], P[2] - E[2] };
    const float R = rect[2];
    float edge = -1.0f;
    bool front;
    if (R <= 0.0f) {
        front = P[2] > 0.0f;
        if (std::fabs(D[2]) > 1e-6f) {
            const float t = -E[2] / D[2];
            if (t > 0.0f) {
                const float x = E[0] + D[0] * t, y = E[1] + D[1] * t;
                edge = std::fmin(rect[0] - std::fabs(x), rect[1] - std::fabs(y));
            }
        }
    } else {
        const float o[2] = { E[0], E[2] - R }, d[2] = { D[0], D[2] }, pc[2] = { P[0], P[2] - R };
        front = P[2] > R || pc[0] * pc[0] + pc[1] * pc[1] < R * R;
        const float a = d[0] * d[0] + d[1] * d[1], b = o[0] * d[0] + o[1] * d[1];
        const float disc = b * b - a * (o[0] * o[0] + o[1] * o[1] - R * R);
        if (a > 1e-10f && disc >= 0.0f) {
            const float s = std::sqrt(disc);
            for (int k = 0; k < 2; k++) {
                const float t = (-b + (k == 0 ? -s : s)) / a;
                const float q[2] = { o[0] + d[0] * t, o[1] + d[1] * t };
                if (t > 0.0f && q[1] < 0.0f) {
                    const float ax = std::fabs(std::atan2(q[0], -q[1])) * R;
                    edge = std::fmax(edge, std::fmin(rect[0] - ax, rect[1] - std::fabs(E[1] + D[1] * t)));
                }
            }
        }
    }
    if (kind == 1 || !front) return edge > 0.0f ? smooth(0.0f, fx[0], edge) : 0.0f;
    if (kind == 3) return 1.0f;
    const float side = std::fmax(std::fabs(P[0]) - rect[0], std::fabs(P[1]) - rect[1]);
    const float f = (1.0f - smooth(rect[3] - fx[1], rect[3], P[2])) * (1.0f - smooth(fx[2] - fx[1], fx[2], side));
    return edge > 0.0f ? std::fmax(f, smooth(0.0f, fx[0], edge)) : f;
}

static void mul_point(const float m[16], const float v[3], float out[3]) {
    for (int i = 0; i < 3; i++) out[i] = m[0 * 4 + i] * v[0] + m[1 * 4 + i] * v[1] + m[2 * 4 + i] * v[2] + m[3 * 4 + i];
}

/* The Window rework (docs/mr-window-rework.md): the portal the renderer tests, what may come
 * out of it, cutscenes through it and the flat screens on it */
static void test_window_portal_popout_cutscene_screen() {
    g_gevrStereo = 1;
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_WINDOW;
    VrMrWindowThirdPerson = 0;
    VrMrWindowDist = 1.20f;
    VrMrWindowWidth = 1.10f;
    VrMrWindowHeight = 0.0f;
    VrScreenCurve = 0.0f;
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();
    const float hp[3] = { 0.0f, 1.6f, 0.0f }, hq[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    vr_mr_set_camera_head_pose(hp, hq);

    float mat[16], eyes[6], rect[4], fx[4];
    check(vr_mr_window_shader(100.0f, mat, eyes, rect, fx) == 1, "Portal parameters while outside the Window");
    check(nearf(rect[0], 0.55f) && nearf(rect[1], 0.55f * 0.68f) && rect[2] == 0.0f, "Portal is the Window's half size, flat");
    check(nearf(rect[3], VR_MR_WINDOW_POP_OUT_M), "Pop-out limit is about a metre");
    check(nearf(eyes[0], -0.032f) && nearf(eyes[2], 1.2f) && nearf(eyes[3], 0.032f) && nearf(eyes[5], 1.2f),
          "Eyes 1.2 m in front of the Window");
    /* a point 2 m straight ahead of the camera (game units, 100 to the metre) is 0.8 m behind the Window */
    const float ahead[3] = { 0.0f, 0.0f, -200.0f };
    float w[3];
    mul_point(mat, ahead, w);
    check(nearf(w[0], 0.0f) && nearf(w[1], 0.0f) && nearf(w[2], -0.8f), "Camera space to the Window's frame");
    const float right[3] = { 50.0f, 0.0f, 0.0f };
    mul_point(mat, right, w);
    check(nearf(w[0], 0.5f) && nearf(w[2], 1.2f), "The camera's right is the Window's right");

    const float E[3] = { 0.0f, 0.0f, 1.2f };
    const float behindIn[3] = { 0.0f, 0.0f, -3.0f };     /* the level through the window */
    const float behindOut[3] = { 4.0f, 0.0f, -3.0f };    /* off to the side, behind the wall */
    const float frontNear[3] = { 0.0f, -0.1f, 0.5f };    /* a guard leaning out 0.5 m */
    const float frontFar[3] = { 0.0f, 0.0f, 1.15f };     /* past the 1 m limit, beside your face */
    const float frontSide[3] = { 1.5f, 0.0f, 0.5f };     /* in front, but well past the window's side */
    const float hand[3] = { 0.9f, -0.5f, 1.0f };         /* your gun hand, off to the side */
    check(mr_win_share(1, behindIn, E, rect, fx) > 0.99f, "The level shows through the window");
    check(mr_win_share(1, behindOut, E, rect, fx) == 0.0f, "The level is hidden outside the window");
    check(mr_win_share(1, frontNear, E, rect, fx) > 0.99f, "The level in front shows only where seen through it");
    check(mr_win_share(2, behindOut, E, rect, fx) == 0.0f, "A guard behind the wall stays hidden");
    check(mr_win_share(2, frontNear, E, rect, fx) > 0.99f, "A guard comes out of the window");
    check(mr_win_share(2, frontSide, E, rect, fx) == 0.0f, "...but not far past its sides");
    const float frontNearSide[3] = { 1.0f, 0.0f, 0.5f };
    check(mr_win_share(2, frontNearSide, E, rect, fx) == 0.0f, "Nothing pops beside the frame (outside the side margin)");
    const float frontOutLimit[3] = { 0.62f, 0.0f, 1.1f };
    check(mr_win_share(2, frontOutLimit, E, rect, fx) == 0.0f, "Nothing past the pop-out limit outside the window's view");
    (void)frontFar;
    check(mr_win_share(3, hand, E, rect, fx) == 1.0f, "Your own hand shows anywhere in front");
    check(mr_win_share(3, behindOut, E, rect, fx) == 0.0f, "...but not behind the wall");
    /* feathered at the edge */
    const float edgeIn[3] = { 0.54f * 4.0f / 1.2f * 0.3f, 0.0f, -3.0f };
    const float share = mr_win_share(1, edgeIn, E, rect, fx);
    check(share >= 0.0f && share <= 1.0f, "Edge feather stays within 0..1");

    /* curved: the arc's axis toward the viewer; straight through stays in, far side stays out */
    VrScreenCurve = 1.0f;
    updateHeadAt(0.0f, 1.6f, 0.0f);
    check(vr_mr_window_shader(100.0f, mat, eyes, rect, fx) == 1 && rect[2] > 0.3f, "Curved portal has its radius");
    check(mr_win_share(1, behindIn, E, rect, fx) > 0.99f, "Curved: the level through it");
    check(mr_win_share(1, behindOut, E, rect, fx) == 0.0f, "Curved: hidden past its edge");
    check(mr_win_share(2, frontNear, E, rect, fx) > 0.99f, "Curved: a guard comes out");
    VrScreenCurve = 0.0f;
    updateHeadAt(0.0f, 1.6f, 0.0f);

    /* the flat screens on the Window */
    float sp[3], syaw, sw, sh, sr;
    check(vr_mr_window_screen(sp, &syaw, &sw, &sh, &sr) == 1, "Flat screens go on the Window");
    check(nearf(sp[0], 0.0f) && nearf(sp[1], 1.6f) && nearf(sp[2], -1.2f) && nearf(sw, 1.1f) && nearf(sh, 1.1f * 0.68f),
          "Screen at the Window's centre and size");
    g_gevrStereo = 0;   /* menus: not stereo, still on the Window */
    check(vr_mr_window_screen(sp, &syaw, &sw, &sh, &sr) == 1, "...in the menus too");
    check(vr_mr_window_cutscene_wanted() == 1, "Cutscenes play through the Window");
    g_gevrStereo = 1;

    /* a cutscene's camera from the head: at the spot, unchanged */
    float pos[3] = { 1000.0f, 50.0f, -400.0f }, look[3] = { 0.0f, 0.0f, 300.0f }, up[3] = { 0.0f, 1.0f, 0.0f };
    const float spot[3] = { 0.0f, 1.6f, 0.0f };
    vr_mr_set_camera_head_pose(spot, hq);
    check(vr_mr_window_cutscene_camera(pos, look, up, 100.0f) == 1, "Cutscene camera through the Window");
    check(nearf(pos[0], 1000.0f) && nearf(pos[1], 50.0f) && nearf(pos[2], -400.0f), "At the spot the camera stays");
    check(nearf(look[2], 300.0f) && nearf(up[1], 1.0f), "...and looks where it looked");
    /* lean 10 cm left and 20 cm up: the camera moves the same in its own frame */
    float pos2[3] = { 1000.0f, 50.0f, -400.0f }, look2[3] = { 0.0f, 0.0f, 300.0f }, up2[3] = { 0.0f, 1.0f, 0.0f };
    const float lean[3] = { -0.10f, 1.8f, 0.0f };
    vr_mr_set_camera_head_pose(lean, hq);
    vr_mr_window_cutscene_camera(pos2, look2, up2, 100.0f);
    /* the camera looks +Z with +Y up: its right is look x up = -X, so a lean left is +X */
    check(nearf(pos2[0], 1010.0f) && nearf(pos2[1], 70.0f) && nearf(pos2[2], -400.0f), "Leaning moves the cutscene camera");
    /* turn the head 90 degrees left: the camera looks along its own left (+X here) */
    const float turned[4] = { 0.0f, 0.70710678f, 0.0f, 0.70710678f };
    float pos3[3] = { 0.0f, 0.0f, 0.0f }, look3[3] = { 0.0f, 0.0f, 1.0f }, up3[3] = { 0.0f, 1.0f, 0.0f };
    vr_mr_set_camera_head_pose(spot, turned);
    vr_mr_window_cutscene_camera(pos3, look3, up3, 100.0f);
    check(nearf(look3[0], 1.0f) && nearf(look3[2], 0.0f), "Turning the head turns the cutscene's view");
    vr_mr_set_camera_head_pose(hp, hq);

    /* screen-space draws (the background fill, the HUD) at infinity: kept inside the window
     * (owner, 2026-11-30: the level's fill colour covered the whole view, blue all round) */
    {
        /* an eye at the head looking -Z: a symmetric 90-degree projection, 0.05..100 m */
        const float n = 0.05f, f = 100.0f;
        float proj[16] = { 1,0,0,0, 0,1,0,0, 0,0,-(f + n) / (f - n),-1, 0,0,-2.0f * f * n / (f - n),0 };
        float view[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,-1.6f,0,1 };   /* the eye at (0, 1.6, 0) */
        float vp[16];
        for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) {
            float s = 0; for (int k = 0; k < 4; k++) s += proj[k * 4 + r] * view[c * 4 + k]; vp[c * 4 + r] = s;
        }
        float scr[32];
        check(vr_mr_window_screen_mats(vp, vp, scr) == 1, "Screen-space draws get the portal too");
        auto farPoint = [&](float ndcX, float ndcY, float out[3]) {
            const float v[4] = { ndcX, ndcY, 1.0f, 1.0f };
            float h[4];
            for (int r = 0; r < 4; r++) { h[r] = 0; for (int k = 0; k < 4; k++) h[r] += scr[k * 4 + r] * v[k]; }
            for (int i = 0; i < 3; i++) out[i] = h[i] / h[3];
        };
        const float Ec[3] = { 0.0f, 0.0f, 1.2f };
        float p[3];
        farPoint(0.0f, 0.0f, p);
        check(p[2] < -50.0f && std::fabs(p[0]) < 0.5f, "The middle of the view is far behind the window");
        check(mr_win_share(1, p, Ec, rect, fx) > 0.99f, "The fill shows through the window");
        farPoint(0.95f, 0.0f, p);   /* about 43 degrees right: past the window's edge */
        check(mr_win_share(1, p, Ec, rect, fx) == 0.0f, "The fill is cut outside the window (passthrough there)");
    }

    /* the screen's size and distance rows size the Window while the screens are on it */
    vr_mr_window_resize(1.5f, 40.0f);
    check(nearf(VrMrWindowDist, 1.5f) && nearf(VrMrWindowWidth, 2.0f * 1.5f * std::tan(20.0f * 3.14159265f / 180.0f)),
          "Screen size and distance set the Window's width and distance");
    float rp[3], ry, rw, rh, rr;
    vr_mr_window_screen(rp, &ry, &rw, &rh, &rr);
    check(nearf(rp[2], -1.5f) && nearf(rp[0], 0.0f), "...and move it to that distance, facing the same way");
    vr_mr_window_resize(1.20f, 49.0f);

    /* third person keeps every one of these */
    VrMrWindowThirdPerson = 1;
    check(vr_mr_window_shader(100.0f, mat, eyes, rect, fx) == 1, "Third person: the same portal");
    VrMrWindowThirdPerson = 0;

    /* not in the Diorama */
    VrMixedReality = GEVR_MR_DIORAMA;
    updateHeadAt(0.0f, 1.6f, 0.0f);
    check(vr_mr_window_shader(100.0f, mat, eyes, rect, fx) == 0, "No portal in the Diorama");
    check(vr_mr_window_screen(sp, &syaw, &sw, &sh, &sr) == 0, "Diorama keeps its own screen");
    check(vr_mr_window_cutscene_wanted() == 0, "Diorama cutscenes stay on the screen");
    VrMixedReality = GEVR_MR_WINDOW;
    updateHeadAt(0.0f, 1.6f, 0.0f);
}

static void test_diorama_camera_and_cutaway() {
    g_gevrStereo = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaScale = 25.0f;  /* 1:25 -> 2500 world units per real metre */
    VrMrDioramaRadius = 0.50f; /* half-width = 1250 world units */
    VrMrDioramaRoofCut = 1;

    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter(); /* tabletop at (0, 1.22, -0.80), yaw = 0 */

    check(vr_mr_diorama_active() == 1, "Diorama mode active");
    check(vr_mr_skip_sky() == 1, "Diorama skips sky");
    check(vr_mr_wants_third_person() == 1, "Diorama forces third-person Bond body");
    check(vr_mr_suppress_head_walk() == 1, "Diorama suppresses physical head walk");

    const float bondPos[3] = { 1000.0f, 200.0f, -500.0f };
    const float floorY = 25.0f;
    /* Indoor map with roof slice ON */
    vr_mr_diorama_set_focus(bondPos, floorY, 1 /* indoor */, 0.0f /* yaw */);

    float minW[3], maxW[3];
    check(vr_mr_diorama_bounds(minW, maxW) == 1, "Diorama bounds available");
    check(maxW[1] - floorY < 300.0f, "Indoor roof slice caps ceiling height near ~2.55m above floor");

    /* Outdoor map with roof slice ON: preserves full mountain height (view-only sightline dissolves foreground) */
    vr_mr_diorama_set_focus(bondPos, floorY, 0 /* outdoor */, 0.0f);
    check(vr_mr_diorama_bounds(minW, maxW) == 1, "Outdoor diorama bounds available");
    check(maxW[1] - floorY > 3000.0f, "Outdoor diorama preserves mountain heights for view-only sightline cutaway");

    /* Back to indoor for exact camera & clip matrix round-trip check */
    vr_mr_diorama_set_focus(bondPos, floorY, 1, 0.0f);
    float camPos[3], camLook[3], camUp[3], unitsPerM = 0.0f;
    check(vr_mr_diorama_camera(camPos, camLook, camUp, &unitsPerM) == 1, "Diorama camera computed");
    check(nearf(unitsPerM, 2500.0f, 0.1f), "World scale matches 1:25 miniature (2500 units/m)");
    /* Head is at (0, 1.6, 0), tabletop at (0, 0.95, -0.80) -> delta = (0, +0.65, +0.80) m.
     * At yaw=0 Bond faces +Z, so viewer stands BEHIND Bond at -Z looking down along +Z:
     *   camPos = focus + (0, +1625, -2000), camLook = (0, 0, +1), camRight = (-1, 0, 0) */
    check(nearf(camPos[0], 1000.0f, 1.0f), "Diorama camPos X matches tabletop offset");
    check(nearf(camPos[1], floorY + 0.65f * 2500.0f, 1.0f), "Diorama camPos Y matches head height above table");
    check(nearf(camPos[2], -500.0f - 0.80f * 2500.0f, 1.0f), "Diorama camPos Z stands behind Bond (-Z)");
    check(nearf(camLook[0], 0.0f, 1e-3f) && nearf(camLook[2], 1.0f, 1e-3f), "Diorama looks over Bond's back along +Z");

    /* Verify GPU cutaway clip matrix maps Bond's floor focus to (0, y, 0) inside [-1,1]^3
     * and maps points past halfXZ = 1250 outside [-1, 1] */
    const float visScale = 0.2f; /* like Dam */
    float clipMat[16];
    check(vr_mr_clip_matrix(camPos, camLook, camUp, visScale, clipMat) == 1, "Clip matrix computed");

    auto evalWorldPoint = [&](const float P[3], float outClip[3]) {
        /* World -> camera view space (scaled by visScale) */
        const float dx = (P[0] - camPos[0]) * visScale;
        const float dy = (P[1] - camPos[1]) * visScale;
        const float dz = (P[2] - camPos[2]) * visScale;
        /* camLook=(0,0,+1), camUp=(0,1,0), camRight=(-1,0,0), camBack=(0,0,-1) */
        const float vx = -dx;
        const float vy =  dy;
        const float vz = -dz;
        outClip[0] = clipMat[0] * vx + clipMat[4] * vy + clipMat[8]  * vz + clipMat[12];
        outClip[1] = clipMat[1] * vx + clipMat[5] * vy + clipMat[9]  * vz + clipMat[13];
        outClip[2] = clipMat[2] * vx + clipMat[6] * vy + clipMat[10] * vz + clipMat[14];
    };

    float cFocus[3];
    const float pFocus[3] = { 1000.0f, floorY + 100.0f, -500.0f };
    evalWorldPoint(pFocus, cFocus);
    check(nearf(cFocus[0], 0.0f, 1e-2f) && nearf(cFocus[2], 0.0f, 1e-2f), "Focus maps to X=0, Z=0 in clip box");
    check(cFocus[1] > -1.0f && cFocus[1] < 1.0f, "Bond body height is inside vertical cutaway box");

    float cEdge[3];
    const float pEdge[3] = { 1000.0f - 1250.0f, floorY + 100.0f, -500.0f };
    evalWorldPoint(pEdge, cEdge);
    check(nearf(cEdge[0], 1.0f, 1e-2f), "Tabletop right boundary (Bond's right = -X) maps to clip.x = +1.0");

    float cCeiling[3];
    const float pCeiling[3] = { 1000.0f, floorY + 350.0f, -500.0f };
    evalWorldPoint(pCeiling, cCeiling);
    check(cCeiling[1] > 1.0f, "Indoor ceiling above slice height maps > 1.0 (discarded)");

    /* Verify sightline occlusion + dollhouse roof-cut modes match clip box coordinates */
    float occCam[4], occBond[4];
    check(vr_mr_diorama_occlusion(camPos, bondPos, occCam, occBond) == 2, "Dollhouse roof-cut mode returns 2");
    check(occCam[3] > 0.0f, "Occlusion isotropic Y ratio > 0");
    check(nearf(occBond[0], 0.0f, 1e-2f) && nearf(occBond[2], 0.0f, 1e-2f), "Bond floor centered at X=0, Z=0");
    check(nearf(occBond[3], 100.0f / 1250.0f, 1e-3f), "Occlusion 1m scale matches 100 / halfXZ");
    check(occCam[2] > 1.0f, "Camera sits in front of tabletop along +Z");
    VrMrDioramaRoofCut = 2; /* View-only cutaway */
    check(vr_mr_diorama_occlusion(camPos, bondPos, occCam, occBond) == 1, "View-only roof-cut mode returns 1");
    VrMrDioramaRoofCut = 0; /* Off */
    check(vr_mr_diorama_occlusion(camPos, bondPos, occCam, occBond) == 0, "Roof-cut Off returns 0");
    VrMrDioramaRoofCut = 1;

    /* Stage-bounds centering: when Bond spawns at the near edge of a stage, the
     * tabletop focus shifts forward into the level instead of wasting half the board on void. */
    vr_mr_recenter();
    vr_mr_diorama_set_stage_bounds(500.0f, 1500.0f, -500.0f, 4500.0f);
    vr_mr_diorama_set_focus(bondPos, floorY, 0, 0.0f);
    float edgeCam[3], edgeLook[3], edgeUp[3];
    check(vr_mr_diorama_camera(edgeCam, edgeLook, edgeUp, nullptr) == 1, "Stage-bounded diorama camera computed");
    check(edgeCam[2] > -500.0f - 0.80f * 2500.0f + 300.0f, "Stage-bounds centering shifts diorama forward off empty void");
    vr_mr_diorama_set_stage_bounds(0.0f, 0.0f, 0.0f, 0.0f); /* clear for subsequent tests */
    vr_mr_recenter();
    vr_mr_diorama_set_focus(bondPos, floorY, 1, 0.0f);

    /* Fixed-stage Twin-Stick check: turning Bond's worldYawDeg during gameplay must NOT spin the stage! */
    float viewYaw0 = -1.0f, viewYaw1 = -1.0f;
    check(vr_mr_diorama_viewer_yaw(&viewYaw0) == 1, "Viewer yaw computed");
    check(nearf(viewYaw0, 0.0f, 1.0f) || nearf(viewYaw0, 360.0f, 1.0f), "Viewer yaw matches initial stage yaw (0 deg)");
    vr_mr_diorama_set_focus(bondPos, floorY, 1, 90.0f /* Bond turned 90 deg right */);
    check(vr_mr_diorama_viewer_yaw(&viewYaw1) == 1, "Viewer yaw after Bond turns");
    check(nearf(viewYaw1, viewYaw0, 1.0f), "Stage stays fixed when Bond turns (twin-stick mode)");
    /* Recentering recaptures Bond's current facing behind him */
    vr_mr_recenter();
    vr_mr_diorama_set_focus(bondPos, floorY, 1, 90.0f);
    check(vr_mr_diorama_viewer_yaw(&viewYaw1) == 1, "Viewer yaw after recenter");
    check(nearf(viewYaw1, 90.0f, 1.0f), "Recenter aligns diorama behind Bond's new facing (90 deg)");
    /* Right-grip orbit rotates the stage smoothly around Bond */
    vr_mr_diorama_orbit(0.78539816f); /* +45 deg */
    check(vr_mr_diorama_viewer_yaw(&viewYaw1) == 1, "Viewer yaw after orbit");
    check(nearf(viewYaw1, 135.0f, 1.0f), "vr_mr_diorama_orbit rotates diorama smoothly around Bond");

    /* Live two-grip ceiling-cut height adjustment (Left Stick Y) + bounds clamping */
    VrMrDioramaRoofCut = 1;
    VrMrDioramaRoofHeight = 2.5f;
    s_gripPos[0][0] = -0.25f; s_gripPos[0][1] = 1.2f; s_gripPos[0][2] = -0.5f;
    s_gripPos[1][0] =  0.25f; s_gripPos[1][1] = 1.2f; s_gripPos[1][2] = -0.5f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    vr_mr_grab_roof_height(1.0f, 0.50f); /* raise roof cutoff by ~1.7m */
    check(VrMrDioramaRoofHeight > 3.8f && VrMrDioramaRoofHeight <= VR_MR_DIORAMA_ROOF_MAX, "Two-grip L-stick raises dollhouse ceiling height live");
    vr_mr_grab_roof_height(-1.0f, 3.0f); /* lower down to min clamp */
    check(nearf(VrMrDioramaRoofHeight, VR_MR_DIORAMA_ROOF_MIN, 1e-3f), "Dollhouse ceiling height clamps cleanly at min");
    VrMrDioramaRoofHeight = 2.5f;
    /* Quick roof-mode cycle (Dollhouse -> View -> Off -> Dollhouse) and non-hijacking View tunnel scale */
    check(vr_mr_cycle_roof_cut() == 2 && VrMrDioramaRoofCut == 2, "vr_mr_cycle_roof_cut switches Dollhouse -> View");
    const float viewScale0 = vr_mr_diorama_view_scale();
    vr_mr_grab_roof_height(1.0f, 0.50f);
    check(VrMrDioramaRoofCut == 2 && vr_mr_diorama_view_scale() > viewScale0 + 0.3f,
          "L-stick in View mode widens view cutaway without hijacking back to Dollhouse");
    check(vr_mr_cycle_roof_cut() == 0 && VrMrDioramaRoofCut == 0, "vr_mr_cycle_roof_cut switches View -> Off");
    vr_mr_grab_roof_height(1.0f, 0.50f);
    check(VrMrDioramaRoofCut == 0, "L-stick in Off mode keeps roofs Off");
    check(vr_mr_cycle_roof_cut() == 1 && VrMrDioramaRoofCut == 1, "vr_mr_cycle_roof_cut cycles Off -> Dollhouse");
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);

    /* Online / multiplayer lockout: disables Window & Diorama immediately while preserving saved pref */
    vr_mr_set_multiplayer(1);
    check(vr_mr_mode() == GEVR_MR_OFF && vr_mr_active() == 0, "Online/MP locks out Diorama wallhack & forces Stereo VR");
    check(VrMixedReality == GEVR_MR_DIORAMA, "Saved MR preference stays intact for returning to Solo");
    vr_mr_set_multiplayer(0);
    check(vr_mr_mode() == GEVR_MR_DIORAMA && vr_mr_active() == 1, "Returning to Solo restores Diorama mode");
}

static void test_scene_surfaces() {
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    check(vr_mr_scene_platform_count() == 0, "Cleared scene has 0 platforms");
    check(vr_mr_scene_wall_count() == 0, "Cleared scene has 0 walls");

    /* Add a desk at (0, topY=0.75, -0.8), 1.0m wide x 0.6m deep, height 0.75m */
    vr_mr_scene_add_platform(0.0f, 0.75f, -0.8f, 0.50f, 0.30f, 0.0f, 0.75f, 0);
    /* Add a room wall along z = -1.5, from x = -1.5 to +1.5, height 0..2.5m */
    vr_mr_scene_add_wall(-1.5f, -1.5f, 1.5f, -1.5f, 0.0f, 2.5f);
    check(vr_mr_scene_platform_count() == 1, "Added desk platform");
    check(vr_mr_scene_wall_count() == 1, "Added room wall");

    /* Above desk -> supports at 0.75m */
    check(nearf(vr_mr_scene_support_y(0.0f, -0.8f, 0.90f, 0.08f), 0.75f, 1e-3f), "Actor above desk lands on desk top");
    /* Below desk top (under desk) -> supports on floor y = 0.0m */
    check(nearf(vr_mr_scene_support_y(0.0f, -0.8f, 0.20f, 0.08f), 0.0f, 1e-3f), "Actor under desk lands on floor");
    /* Off desk -> supports on floor y = 0.0m */
    check(nearf(vr_mr_scene_support_y(0.90f, -0.8f, 0.90f, 0.08f), 0.0f, 1e-3f), "Actor off desk lands on floor");

    /* Wall push-out */
    float pos[3] = { 0.0f, 0.0f, -1.48f };
    vr_mr_scene_resolve_walls(pos, 0.06f, 0.08f);
    check(pos[2] >= -1.44f - 1e-3f, "Wall pushes actor out to radius clearance");

    /* Desk side push-out when walking on floor into desk side */
    float sidePos[3] = { 0.52f, 0.0f, -0.8f };
    vr_mr_scene_resolve_walls(sidePos, 0.06f, 0.08f);
    check(sidePos[0] >= 0.56f - 1e-3f, "Desk side blocks actor walking on floor into it");

    /* Scene collision mesh export for Jolt Physics MR ragdolls */
    float verts[512 * 3];
    int indices[512 * 3];
    int nv = 0, nt = 0;
    check(vr_mr_scene_export_mesh(600.0f, verts, 512, indices, 512, &nv, &nt) == 1, "Exported room collision mesh");
    check(nv >= 28 && nt >= 14, "Exported floor + desk box + wall triangles for Jolt ragdolls");
}

static void test_pluck_room_diorama_and_window() {
    g_gevrStereo = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaScale = 10.0f;
    VrMrDioramaRadius = 0.50f;
    vr_mr_room_clear();
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    /* Real desk to the right of the diorama: center (0.70, topY=0.75, -0.80), half-extents 0.35 x 0.35 */
    vr_mr_scene_add_platform(0.70f, 0.75f, -0.80f, 0.35f, 0.35f, 0.0f, 0.75f, 0);

    updateHeadAt(0.0f, 1.6f, 0.0f);
    const float camHp[3] = { 0.0f, 1.6f, 0.0f };
    const float camHq[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    vr_mr_set_camera_head_pose(camHp, camHq);
    vr_mr_recenter(); /* diorama at (0, 1.22, -0.80) */

    const float bondW[3]  = { 100.0f, 100.0f, 200.0f };
    const float guardW[3] = { 100.0f, 100.0f, 350.0f }; /* 15cm further away on tabletop */
    vr_mr_diorama_set_focus(bondW, 0.0f, 0, 0.0f);

    /* Place off-hand (hand 0) right at Bond's tabletop spot */
    float bondPlay[3];
    check(vr_mr_world_to_play(bondW, bondPlay) == 1, "vr_mr_world_to_play converts diorama world pos");
    s_gripPos[0][0] = bondPlay[0];
    s_gripPos[0][1] = bondPlay[1];
    s_gripPos[0][2] = bondPlay[2] + 0.06f; /* tip = gpos + (0,0,-0.06) == bondPlay */
    s_gripPos[1][0] = bondPlay[0];
    s_gripPos[1][1] = bondPlay[1];
    s_gripPos[1][2] = bondPlay[2] + 0.06f;

    /* Main-hand (right) grip alone must NEVER pluck (stays free for crosshair aim R_TRIG) */
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(0, 1, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_actor_count() == 0, "Main-hand grip never plucks (reserved for aiming)");

    /* Squeezing off-hand grip 2 frames before main-hand grip (realistic two-hand grab)
     * must NOT pluck a character — debounce lets two-hand Window/Diorama resize win. */
    for (int f = 0; f < 2; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
    vr_mr_pluck_input(1, 1, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    check(vr_mr_room_actor_count() == 0, "Staggered two-hand grip never plucks a character");

    /* Verify two-hand twist rotates Diorama tabletop smoothly */
    s_gripPos[0][0] = -0.25f; s_gripPos[0][1] = 1.25f; s_gripPos[0][2] = -0.50f;
    s_gripPos[1][0] =  0.25f; s_gripPos[1][1] = 1.25f; s_gripPos[1][2] = -0.50f;
    float camBefore[3], lookBefore[3], upBefore[3];
    check(vr_mr_diorama_camera(camBefore, lookBefore, upBefore, nullptr) == 1, "Diorama camera before twist");
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    /* Twist hands 45 deg CCW from above (left back +Z, right forward -Z) */
    s_gripPos[0][0] = -0.18f; s_gripPos[0][2] = -0.32f;
    s_gripPos[1][0] =  0.18f; s_gripPos[1][2] = -0.68f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
    float camAfter[3], lookAfter[3], upAfter[3];
    check(vr_mr_diorama_camera(camAfter, lookAfter, upAfter, nullptr) == 1, "Diorama camera after twist");
    check(std::fabs(lookAfter[0] - lookBefore[0]) > 0.25f, "Two-hand twist rotates Diorama tabletop");
    vr_mr_recenter(); /* restore default orientation for pluck test */
    vr_mr_diorama_set_focus(bondW, 0.0f, 0, 0.0f);
    check(vr_mr_world_to_play(bondW, bondPlay) == 1, "Bond play pos after recenter");
    s_gripPos[0][0] = bondPlay[0];
    s_gripPos[0][1] = bondPlay[1];
    s_gripPos[0][2] = bondPlay[2] + 0.06f;

    /* Release grips, then hold off-hand (left) grip past 65ms debounce -> plucks Bond! */
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
    vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_bond_active() == 1, "Off-hand grip plucks Bond from Diorama");
    check(vr_mr_room_is_plucked(0) == 1, "Bond entityId=0 marked plucked");
    check(vr_mr_pluck_grip_busy() == 1, "Grip busy while holding Bond");

    /* Verify held character rotates 1:1 with the player's hand like a physical figurine! */
    float heldMtxBefore[16], heldMtxTilted[16];
    check(vr_mr_room_actor_view_mtx(0, heldMtxBefore) == 1, "Held actor view mtx before hand tilt");
    /* Roll off-hand 90 deg around world Z: delta=(0,0,s,s) * old=(s,0,0,s) = (0.5,0.5,0.5,0.5) */
    s_gripQuat[0][0] = 0.5f; s_gripQuat[0][1] = 0.5f; s_gripQuat[0][2] = 0.5f; s_gripQuat[0][3] = 0.5f;
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    check(vr_mr_room_actor_view_mtx(0, heldMtxTilted) == 1, "Held actor view mtx after hand tilt");
    /* Local +Y axis (row 1: m[4..6]) must tilt away from pure vertical +Y */
    check(std::fabs(heldMtxTilted[5] - heldMtxBefore[5]) > 0.5f, "Tilting hand rotates held figurine 1:1");
    /* Restore hand orientation */
    s_gripQuat[0][0] = 0.70710678f; s_gripQuat[0][1] = 0.0f; s_gripQuat[0][2] = 0.0f; s_gripQuat[0][3] = 0.70710678f;

    /* Carry Bond over the real desk at (0.70, 1.05, -0.80), hold steady, and set him down */
    s_gripPos[0][0] = 0.70f;
    s_gripPos[0][1] = 1.05f;
    s_gripPos[0][2] = -0.68f; /* holdTip = gpos + (0,0,-0.12) == (0.70, 1.05, -0.80) */
    for (int f = 0; f < 12; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);

    /* Simulate falling onto the desk (0.75m high) */
    for (int f = 0; f < 60; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    GevrMrRoomActor bondAct;
    check(vr_mr_room_get_actor(0, &bondAct) == 1, "Bond actor still active after landing");
    check(bondAct.state == VR_MR_ROOM_ACTOR_GROUND, "Bond grounded on scanned desk");
    check(nearf(bondAct.pos[1], 0.75f, 0.02f), "Bond landed on desk surface y = 0.75m");

    /* Verify vr_mr_room_actor_view_mtx places Bond at exact real-world desk coordinates & 0.30m height */
    float viewMtx[16];
    check(vr_mr_room_actor_view_mtx(0, viewMtx) == 1, "Room actor view matrix generated");
    const float unscaledPerM = 10.0f * 100.0f;
    check(nearf(viewMtx[12], (bondAct.pos[0] - camHp[0]) * unscaledPerM, 1.0f), "View mtx X matches real desk");
    check(nearf(viewMtx[13], (bondAct.pos[1] - camHp[1]) * unscaledPerM, 1.0f), "View mtx Y matches real desk");
    check(nearf(viewMtx[14], (bondAct.pos[2] - camHp[2]) * unscaledPerM, 1.0f), "View mtx Z matches real desk");
    const float basisScale = std::sqrt(viewMtx[4] * viewMtx[4] + viewMtx[5] * viewMtx[5] + viewMtx[6] * viewMtx[6]);
    check(nearf(basisScale, (0.30f / 1.80f) * (unscaledPerM / 100.0f), 1e-2f), "View mtx scales Bond to 30cm tall");

    /* Pluck a guard too, drop him on the desk in front of Bond, and shoot him down! */
    float guardPlay[3];
    check(vr_mr_world_to_play(guardW, guardPlay) == 1, "Guard diorama play pos");
    s_gripPos[0][0] = guardPlay[0];
    s_gripPos[0][1] = guardPlay[1];
    s_gripPos[0][2] = guardPlay[2] + 0.06f;
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(7, 0, guardW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_actor_count() == 2, "Guard plucked alongside Bond");
    /* Place guard on desk 0.30m in front of Bond, hold steady, and release */
    s_gripPos[0][0] = 0.70f;
    s_gripPos[0][1] = 1.00f;
    s_gripPos[0][2] = -0.38f;
    for (int f = 0; f < 12; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    for (int f = 0; f < 45; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }

    /* Verify plucked guard with automatic weapon (AK-47) fires multi-round bursts,
     * reloads when its magazine empties, and lands accuracy-checked hits! */
    vr_mr_room_set_guard_weapon(1, 1, 0.10f, 3, 5, 0.60f, 6);
    int guardShots = 0;
    int guardReloaded = 0;
    for (int f = 0; f < 160; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
        GevrMrRoomActor gAct;
        if (vr_mr_room_get_actor(1, &gAct)) {
            if (gAct.firing) guardShots++;
            if (gAct.justReloaded) guardReloaded++;
        }
    }
    check(guardShots >= 3, "Plucked guard with AK-47 fires multi-round automatic bursts");
    check(guardReloaded >= 1, "Plucked guard reloads when magazine runs dry");

    /* Fire repeatedly via real vr_mr_room_bond_fire_shot() until the room guard is defeated
     * and verify real GoldenEye hit zones (lastHitPart) + woundPos are populated! */
    bool killed = false;
    bool gotHitPart = false;
    for (int f = 0; f < 40; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
        vr_mr_room_bond_fire_shot(35.0f);
        GevrMrRoomActor gAct;
        if (vr_mr_room_get_actor(1, &gAct)) {
            if (gAct.lastHitPart > 0) gotHitPart = true;
            if (gAct.state == VR_MR_ROOM_ACTOR_DEAD) {
                killed = true;
                break;
            }
        }
    }
    check(gotHitPart, "Bond shots record real GoldenEye body-part hit zones for blood & flinches");
    check(killed, "Plucked Bond shoots and defeats plucked guard in real room");

    /* Walk Bond off the edge of the desk (X > 1.05m) so he falls to the real floor y = 0 */
    for (int f = 0; f < 140; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(0, 0, 1.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_get_actor(0, &bondAct) == 1, "Bond still active after stepping off desk");
    check(nearf(bondAct.pos[1], 0.0f, 0.03f), "Bond falls from desk edge down to real floor y = 0");

    /* Grab Bond with off-hand and drop him back inside the Diorama to return him */
    s_gripPos[0][0] = bondAct.pos[0];
    s_gripPos[0][1] = bondAct.pos[1] + bondAct.heightM * 0.5f;
    s_gripPos[0][2] = bondAct.pos[2] + 0.06f;
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    /* Move hand inside diorama center (0, 0.98, -0.80) and release */
    s_gripPos[0][0] = 0.0f;
    s_gripPos[0][1] = 0.98f;
    s_gripPos[0][2] = -0.68f;
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    check(vr_mr_room_bond_active() == 0, "Dropping Bond back inside Diorama returns him to level");

    /* The Window plucks nothing (owner, 2026-11-30: plucking is the Diorama's) */
    VrMixedReality = GEVR_MR_WINDOW;
    VrMrWindowDist = 1.20f;
    VrMrWindowWidth = 1.10f;
    vr_mr_room_clear();
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_set_camera_head_pose(camHp, camHq);
    vr_mr_recenter(); /* window plane at z = -1.20, y = 1.60 */

    /* Point off-hand controller straight at the center of the Window where Bond is in view space */
    s_gripPos[0][0] = 0.0f;
    s_gripPos[0][1] = 1.60f;
    s_gripPos[0][2] = -0.40f;
    const float viewCenter[3] = { 0.0f, 0.0f, -200.0f };
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_add_candidate(0, 1, nullptr, viewCenter, 1.0f);
    vr_mr_pluck_input(0, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, nullptr, viewCenter, 1.0f);
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_bond_active() == 0, "Pointing through the Window with the off-hand grip plucks nothing");
    vr_mr_reset_scene();
    check(vr_mr_room_actor_count() == 0, "vr_mr_reset_scene returns all plucked characters at once");

    vr_mr_room_clear();
    vr_mr_scene_clear();
}

static void test_spectator_read_only_and_overview() {
    g_gevrStereo = 1;
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaRadius = 1.00f;
    VrMrDioramaScale = 30.0f;
    VrMrDioramaRoofCut = 1;
    vr_mr_set_multiplayer(0);
    vr_mr_set_read_only(0);
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();

    /* Scale cap raised to 180 for large multiplayer arenas */
    check(nearf(VR_MR_DIORAMA_SCALE_MAX, 180.0f, 1e-3f), "VR_MR_DIORAMA_SCALE_MAX raised to 180");

    /* Full-Arena Overview centers on stage bounds midpoint and auto-fits scale */
    vr_mr_diorama_set_stage_bounds(-9000.0f, 9000.0f, -6000.0f, 6000.0f); /* 180 m wide arena */
    vr_mr_diorama_set_spectator_overview(1);
    check(vr_mr_diorama_spectator_overview() == 1, "Spectator overview flag enabled");
    const float cornerBond[3] = { -7500.0f, 165.0f, -5000.0f };
    vr_mr_diorama_set_focus(cornerBond, 0.0f, 1, 0.0f);
    check(VrMrDioramaScale >= 90.0f && VrMrDioramaScale <= VR_MR_DIORAMA_SCALE_MAX,
          "Full-Arena Overview auto-fits large multiplayer arena scale (above old 80 cap)");

    float minW[3], maxW[3];
    check(vr_mr_diorama_bounds(minW, maxW) == 1, "Overview diorama bounds available");
    const float centerX = 0.5f * (minW[0] + maxW[0]);
    const float centerZ = 0.5f * (minW[2] + maxW[2]);
    check(nearf(centerX, 0.0f, 5.0f) && nearf(centerZ, 0.0f, 5.0f),
          "Full-Arena Overview centers on stage bounds midpoint instead of corner player");

    /* Left Stick pans tabletop focus; Right Stick X orbits; Right Stick Y scales */
    const float scaleBefore = VrMrDioramaScale;
    float camBefore[3], lookBefore[3], upBefore[3];
    check(vr_mr_diorama_camera(camBefore, lookBefore, upBefore, nullptr) == 1, "Overview camera before stick input");
    for (int f = 0; f < 15; f++) {
        vr_mr_diorama_spectator_input(1.0f, 0.0f, 1.0f, 1.0f, 0.016f);
        vr_mr_diorama_set_focus(cornerBond, 0.0f, 1, 0.0f);
    }
    check(VrMrDioramaScale < scaleBefore - 5.0f, "Right stick up zooms in (reduces diorama scale divisor)");
    float camAfter[3], lookAfter[3], upAfter[3];
    check(vr_mr_diorama_camera(camAfter, lookAfter, upAfter, nullptr) == 1, "Overview camera after stick input");
    check(std::fabs(lookAfter[0] - lookBefore[0]) > 0.05f, "Right stick X orbits diorama smoothly");
    check(vr_mr_diorama_bounds(minW, maxW) == 1, "Overview bounds after pan");
    check(std::fabs(0.5f * (minW[0] + maxW[0])) > 100.0f || std::fabs(0.5f * (minW[2] + maxW[2])) > 100.0f,
          "Left stick pans tabletop focus across the arena");

    /* Online read-only enforcement: clears actors and disables all plucking */
    vr_mr_diorama_set_spectator_overview(0);
    vr_mr_set_read_only(1);
    check(vr_mr_is_read_only() == 1, "Read-only mode active online");
    const float bondW[3] = { 0.0f, 0.0f, 0.0f };
    vr_mr_diorama_set_focus(bondW, 0.0f, 0, 0.0f);
    s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.80f;
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.0f, 0.0f, 0.0f, 0, 0.016f);
    }
    check(vr_mr_room_actor_count() == 0 && vr_mr_room_bond_active() == 0,
          "Read-only online mode completely disables Diorama character plucking");

    vr_mr_set_read_only(0);
    vr_mr_diorama_set_stage_bounds(0.0f, 0.0f, 0.0f, 0.0f);
    vr_mr_room_clear();
}

int main() {
    test_gating_and_backends();
    test_window_and_lean_through();
    test_window_portal_popout_cutscene_screen();
    test_diorama_camera_and_cutaway();
    test_scene_surfaces();
    test_pluck_room_diorama_and_window();
    test_spectator_read_only_and_overview();
    std::printf("PASS: Mixed Reality (Quest 3 gating, Window + Diorama, Space Setup surfaces, Pluck & Room Combat, Spectator Read-Only & Overview)\n");
    return 0;
}
