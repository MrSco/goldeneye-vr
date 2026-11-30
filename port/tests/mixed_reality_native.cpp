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
    check(vr_mr_stencil_mask_active() == 1, "Stencil mask active when outside window");
    check(vr_mr_suppress_head_walk() == 1, "Suppresses Bond head walk while outside window");

    /* On virtual screen (g_gevrStereo = 0), passthrough stays alive while MR is on */
    g_gevrStereo = 0;
    check(vr_mr_active() == 0, "MR stereo inactive on virtual screen");
    check(vr_mr_wants_passthrough() == 1, "Passthrough stays on behind virtual screen while MR enabled");
    g_gevrStereo = 1;

    /* Window always forces third-person Bond regardless of VrThirdPerson */
    VrThirdPerson = 0;
    check(vr_mr_wants_third_person() == 1, "Window forces 3P even when VrThirdPerson=0");
    VrThirdPerson = 1;
    check(vr_mr_wants_third_person() == 1, "Window forces 3P when VrThirdPerson=1");
    VrThirdPerson = 0;

    /* Lean right up to glass (lz = +0.01): still outside (no flicker) */
    updateHeadAt(0.0f, 1.6f, -1.19f);
    check(vr_mr_window_inside() == 0, "Hysteresis keeps outside right at glass");

    /* Lean 6 cm past the window plane (z = -1.26 -> lz = -0.06 < -0.04): enters full VR */
    updateHeadAt(0.0f, 1.6f, -1.26f);
    check(vr_mr_window_inside() == 1, "Leaning past plane enters portal");
    check(vr_mr_stencil_mask_active() == 0, "Stencil mask disabled once inside portal");
    check(vr_mr_suppress_head_walk() == 0, "Normal VR head walk restored inside portal");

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

    /* Now verify plucking directly through the Window portal with off-hand + quick scene reset! */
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
    check(vr_mr_room_bond_active() == 1, "Pointing through Window + off-hand grip plucks Bond out into room");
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
    test_diorama_camera_and_cutaway();
    test_scene_surfaces();
    test_pluck_room_diorama_and_window();
    test_spectator_read_only_and_overview();
    std::printf("PASS: Mixed Reality (Quest 3 gating, Window + Diorama, Space Setup surfaces, Pluck & Room Combat, Spectator Read-Only & Overview)\n");
    return 0;
}
