#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>   // std::exit (MinGW pulls it in by itself, glibc does not)
#include <cstring>

#include "vr_mr.h"
#include "gevr_settings.h"
#include <initializer_list>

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
int VrLeftHandedMode    = 0;
int VrThirdPerson       = 0;
int VrScreenPassthrough = 1;

/* vr_openxr.cpp: Meta's passthrough layer, live */
int vr_fb_passthrough_live(void) { return s_passthrough; }
/* vr_openxr.cpp's vr_passthrough_supported as it is: Meta's layer, else whether
 * vr_mr_backend chose alpha blend. vr_mr_backend asking it back recursed until the
 * stack ran out on every headset without Meta's layer (report ce009aee, Quest 3S
 * on the Frame APK; PC VR on SteamVR): the depth check names that instead. */
int vr_mr_backend(void);
int vr_passthrough_supported(void) {
    static int depth;
    if (depth > 0) {
        std::fprintf(stderr, "FAIL: vr_mr_backend asks vr_passthrough_supported, which asks vr_mr_backend\n");
        std::exit(1);
    }
    depth++;
    const int ok = vr_fb_passthrough_live() || vr_mr_backend() == GEVR_MR_BACKEND_ALPHA_BLEND;
    depth--;
    return ok;
}
static int s_vrReady = 1;   /* vr_openxr.cpp: a headset session */
int gevrVrReady(void) { return s_vrReady; }
/* gevr_house_level.c: a "Your House" Horde round is loaded (test_house_round) */
static int s_houseRound = 0;
int gevrHouseRoundLive(void) { return s_houseRound; }
int gevrHouseLevelLoaded(void) { return s_houseRound; }
/* net_core.c: this machine's player watches (a spectator) */
static int s_localWatches = 0;
extern "C" int gevrLocalWatches(void) { return s_localWatches; }
/* the figures' house (step 7): none here, so no Bond plays in the room */
void gevrHouseLevelFromPlay(const float play[3], float house[3]) { house[0] = play[0]; house[1] = play[1]; house[2] = play[2]; }
int vr_headset_class(void) { return s_hmdClass; }
int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]) {
    if (!s_gripValid || hand < 0 || hand > 1) return 0;
    std::memcpy(pos, s_gripPos[hand], sizeof(float) * 3);
    std::memcpy(quat, s_gripQuat[hand], sizeof(float) * 4);
    return 1;
}
}

/* a figure let go: the toy slot holding entity id, or -1 */
static int toy_slot(int id) {
    for (int s = 2; s < VR_MR_COPY_SLOTS; s++) if (vr_mr_copy_held(s) == id) return s;
    return -1;
}
/* a figure's up in the play space */
static void copy_up(int slot, float up[3], float feet[3]) {
    float q[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    vr_mr_copy_pose(slot, feet, q);
    /* v' = v + 2w(q x v) + 2 q x (q x v), v = (0, 1, 0) */
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    up[0] = 2.0f * (x * y - w * z);
    up[1] = 1.0f - 2.0f * (x * x + z * z);
    up[2] = 2.0f * (y * z + w * x);
}
/* the game's ragdoll reporting a slot's body (gevr_house_figures.c does, each tick): his feet
 * there, his up tipped from upright towards +X to upY, his head 30 cm along it */
static void body(int slot, const float feet[3], float upY, int still = 0) {
    const float ux = std::sqrt(std::fmax(0.0f, 1.0f - upY * upY));
    const float up[3] = { ux, upY, 0.0f };
    const float head[3] = { feet[0] + up[0] * 0.30f, feet[1] + up[1] * 0.30f, feet[2] + up[2] * 0.30f };
    vr_mr_figure_body(slot, feet, head, up, 0.0f, still);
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
    check(vr_mr_supported() == 1, "Diorama supported on Quest 3");
    check(vr_mr_blocked_reason() == nullptr, "No blocked reason");

    s_hmdClass = GEVR_HMD_QUEST2;
    check(vr_mr_supported() == 1, "Diorama works on Quest 2 too (void or passthrough)");

    s_passthrough = 0;
    s_hmdClass = GEVR_HMD_PC;
    vr_mr_set_alpha_blend_supported(1);
    check(vr_mr_backend() == GEVR_MR_BACKEND_ALPHA_BLEND, "ALPHA_BLEND backend detected when runtime supports it");
    check(vr_passthrough_supported() == 1, "alpha blend counts as passthrough (the Passthrough row)");
    check(vr_mr_supported() == 1, "Diorama works on PCVR headsets too");

    /* SteamVR on a Lighthouse headset: neither (reports #70/#71's runtime) */
    vr_mr_set_alpha_blend_supported(0);
    check(vr_mr_backend() == GEVR_MR_BACKEND_NONE, "no passthrough at all: no backend");
    check(vr_passthrough_supported() == 0, "no passthrough at all: the Passthrough row is blocked");
    vr_mr_set_alpha_blend_supported(1);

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

/* The Window (a portal in your room) was scrapped on 2026-12-01: a saved Window plays as
 * Stereo VR, with nothing of mixed reality on */
static void test_window_scrapped() {
    g_gevrStereo = 1;
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_WINDOW;
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();
    check(vr_mr_mode() == GEVR_MR_OFF, "A saved Window is not a mixed reality mode");
    check(vr_mr_active() == 0, "...so nothing of mixed reality runs");
    check(vr_mr_wants_passthrough() == 0 && vr_mr_needs_transparent_eye() == 0, "...no passthrough, an opaque eye");
    check(vr_mr_wants_third_person() == 0 && vr_mr_suppress_head_walk() == 0, "...first person, walking with the head");
    s_gripPos[0][0] = -0.20f; s_gripPos[1][0] = 0.20f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    check(vr_mr_is_grabbing() == 0, "...and both grips grab nothing");
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
    VrMixedReality = GEVR_MR_DIORAMA;
    check(vr_mr_mode() == GEVR_MR_DIORAMA && vr_mr_active() == 1, "The Diorama is unchanged");
    VrMixedReality = GEVR_MR_OFF;
}

/* "Your House" (docs/house-mixed-reality.md): its Horde round is played over the real
 * room in the headset, whatever the Diorama and Passthrough rows say, and never flat */
/* the Diorama's figures' room goes into every solo headset stage (gevr_house_level.c), so a
 * Diorama switched on mid-mission plucks at once: reachable in a headset, never in multiplayer */
extern "C" int vr_mr_diorama_reachable(void);
static void test_diorama_reachable() {
    VrMixedReality = GEVR_MR_OFF;
    s_vrReady = 1;
    check(vr_mr_diorama_reachable() == 1, "A headset with the Diorama off can switch to it mid-mission");
    vr_mr_set_multiplayer(1);
    check(vr_mr_diorama_reachable() == 0, "...not in multiplayer");
    vr_mr_set_multiplayer(0);
    s_vrReady = 0;
    check(vr_mr_diorama_reachable() == 0, "...nor without a headset");
    s_vrReady = 1;
}

static void test_house_round() {
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_OFF;
    VrScreenPassthrough = 0;
    g_gevrStereo = 1;
    check(vr_mr_wants_passthrough() == 0 && vr_mr_needs_transparent_eye() == 0 && vr_mr_skip_sky() == 0,
          "No house round: Stereo VR as it is");
    s_houseRound = 1;
    check(vr_mr_wants_passthrough() == 1, "A house round: passthrough, the Passthrough row off");
    check(vr_mr_needs_transparent_eye() == 1 && vr_mr_skip_sky() == 1, "...a clear eye and no sky");
    check(vr_mr_active() == 0 && vr_mr_suppress_head_walk() == 0, "...and no Diorama (Bond is the head)");
    check(vr_mr_house_holes() == 1, "...and the scanned walls and furniture cut the guards behind them");
    g_gevrStereo = 0;
    check(vr_mr_wants_passthrough() == 0 && vr_mr_needs_transparent_eye() == 0 && vr_mr_skip_sky() == 0,
          "...but a flat screen draws it as it is");
    check(vr_mr_house_holes() == 0, "...with nothing cut");
    g_gevrStereo = 1;
    s_passthrough = 0;
    check(vr_mr_wants_passthrough() == 0 && vr_mr_needs_transparent_eye() == 0 && vr_mr_skip_sky() == 0,
          "...a headset without passthrough draws it as it is, not a black void");
    check(vr_mr_house_holes() == 0, "...the house plain and opaque, nothing cut");
    s_passthrough = 1;
    /* the headset's own player watching (owner, 2026-12-09: the Quest host watching its house):
     * a spectator's Diorama as anywhere, the house drawn plain */
    s_localWatches = 1;
    check(vr_mr_house_round() == 0 && vr_mr_house_holes() == 0, "...a headset watching it: no house round over passthrough, nothing cut");
    s_localWatches = 0;
    s_houseRound = 0;
    VrScreenPassthrough = 1;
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
}

static void mr_frame(int g0, int g1) {
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(g0, g1, 0.016f);
}
/* hand h holding a figure that hangs from it (no body yet), moved so his feet are at `to`,
 * then held still a quarter second (a put-down is gentle) */
static void hold_feet_at(int h, const float to[3]) {
    const int g0 = h == 0, g1 = h == 1;
    for (int it = 0; it < 2; it++) {
        mr_frame(g0, g1);
        float feet[3];
        vr_mr_copy_pose(h, feet, nullptr);
        for (int k = 0; k < 3; k++) s_gripPos[h][k] += to[k] - feet[k];
    }
    for (int f = 0; f < 15; f++) mr_frame(g0, g1);
}

static void test_pluck_room_diorama() {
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

    /* The main hand's grip plucks too (owner, 2026-12-21: "we should be able to pluck with
     * both hands"); its trigger still aims. Let go over the table, he goes back. */
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(0, 1, 0.016f);
    }
    check(vr_mr_room_bond_active() == 1 && vr_mr_hand_holding(1) == 1, "The main hand's grip plucks Bond");
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.016f);
    check(vr_mr_hand_holding(1) == 0 && vr_mr_room_bond_active() == 0 && toy_slot(0) < 0,
          "...let go over the table, he is back in the level");

    /* Squeezing off-hand grip 2 frames before main-hand grip (realistic two-hand grab)
     * must NOT pluck a character — debounce lets two-hand Window/Diorama resize win. */
    for (int f = 0; f < 2; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
    vr_mr_pluck_input(1, 1, 0.016f);
    check(vr_mr_hand_holding(0) == 0 && vr_mr_hand_holding(1) == 0, "Staggered two-hand grip never plucks a character");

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
    vr_mr_pluck_input(0, 0, 0.016f);
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_room_bond_active() == 1 && vr_mr_hand_holding(0) == 1, "Off-hand grip plucks Bond from Diorama");
    check(vr_mr_room_actor_count() == 0, "...into the hand's figure slot, solo as online: no room actor while held");
    check(vr_mr_room_is_plucked(0) == 1, "Bond entityId=0 marked plucked");
    check(vr_mr_pluck_grip_busy() == 1, "Grip busy while holding Bond");

    /* held by the collar on the game's ragdoll (owner, 2026-12-21: "ragdoll while plucked with
     * grip"): the hand's slot is HELD for gevr_house_figures.c, his collar at the pinch (the
     * drawn hand's thumb and index, 4 cm along the pointer); before his body reports he hangs
     * straight down from it, his feet 82% of his height below */
    mr_frame(1, 0);
    {
        int id = -1;
        float collar[3], feet[3], yaw = 9.0f, m[16];
        check(vr_mr_figure_state(0, &id, collar, feet, &yaw) == VR_MR_FIG_HELD && id == 0, "A plucked figure is held for the game's ragdoll");
        check(nearf(collar[0], s_gripPos[0][0], 1e-3f) && nearf(collar[1], s_gripPos[0][1], 1e-3f)
              && nearf(collar[2], s_gripPos[0][2] - 0.04f, 1e-3f), "...his collar held at the pinch");
        check(nearf(feet[1], collar[1] - 0.30f * 0.82f, 0.01f) && nearf(feet[0], collar[0], 1e-3f),
              "...hanging straight down from it by the collar until his body reports");
        check(vr_mr_copy_held_view_mtx(0, nullptr, m) == 1,
              "...until a body reports (none could be made: no figures' house), drawn hanging there, never an empty hand");
        check(vr_mr_figure_take_fresh(0) == 1 && vr_mr_figure_take_fresh(0) == 0, "...a fresh pluck, once: a new body for him");
        {
            const float up[3] = { 0.0f, 1.0f, 0.0f };
            vr_mr_figure_body(0, feet, collar, up, 0.0f, 0);
            check(vr_mr_copy_held_view_mtx(0, nullptr, m) == 0, "...his body reported: the body in the hand, not the live figure standing");
        }
        {
            /* the hand turned a quarter about the vertical: his heading for the ragdoll turns a
             * quarter with it (owner: "they should follow my wrist twist"), whatever his body's */
            float y0 = 0.0f, y1 = 0.0f;
            vr_mr_figure_state(0, nullptr, nullptr, nullptr, &y0);
            const float qs[4] = { s_gripQuat[0][0], s_gripQuat[0][1], s_gripQuat[0][2], s_gripQuat[0][3] };
            const float s = 0.70710678f;   /* (0, s, 0, s) * q */
            s_gripQuat[0][0] = s * qs[0] + s * qs[2];
            s_gripQuat[0][1] = s * qs[3] + s * qs[1];
            s_gripQuat[0][2] = s * qs[2] - s * qs[0];
            s_gripQuat[0][3] = s * qs[3] - s * qs[1];
            vr_mr_figure_state(0, nullptr, nullptr, nullptr, &y1);
            float dy = std::fmod(y1 - y0 + 31.415927f, 6.2831853f);
            if (dy > 3.1415927f) dy -= 6.2831853f;
            check(nearf(std::fabs(dy), 1.5707963f, 0.02f), "...the wrist turned a quarter about the vertical: his heading turns a quarter (the ragdoll turns to it)");
            std::memcpy(s_gripQuat[0], qs, sizeof(qs));
            vr_mr_figure_state(0, nullptr, nullptr, nullptr, &y1);
            check(nearf(y1, y0, 1e-3f), "...turned back, back");
        }
        check(vr_mr_figure_state(2, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_NONE, "...and no toy");
    }
    {
        /* his body reports, swung out by the hand: he is where it is, tipped as it is */
        const float f0[3] = { s_gripPos[0][0] - 0.05f, s_gripPos[0][1] - 0.24f, s_gripPos[0][2] - 0.04f };
        body(0, f0, 0.6f);
        mr_frame(1, 0);
        float up[3], feet[3];
        copy_up(0, up, feet);
        check(nearf(feet[0], f0[0], 1e-4f) && nearf(feet[1], f0[1], 1e-4f) && nearf(up[1], 0.6f, 1e-3f) && up[0] > 0.79f,
              "...then where his body is, tipped as it swings (the ragdoll's, not a pendulum of our own)");
    }

    /* Carry Bond over the real desk, his feet on its top, held still: let go upright and
     * gently, he stands there (owner, 2026-12-21: "if placed on other hand or surface gently,
     * they stand up and play animations like normal"): solo, his own chr on the game's AI */
    s_gripPos[0][0] = 0.70f; s_gripPos[0][1] = 1.05f; s_gripPos[0][2] = -0.68f;
    const float onDesk[3] = { 0.70f, 0.77f, -0.72f };
    for (int f = 0; f < 15; f++) { body(0, onDesk, 0.98f); mr_frame(1, 0); }
    mr_frame(0, 0);
    GevrMrRoomActor bondAct;
    check(vr_mr_room_get_actor(0, &bondAct) == 1 && bondAct.state == VR_MR_ROOM_ACTOR_GROUND && bondAct.isBond,
          "Put down upright and gently on the desk, Bond stands there");
    check(nearf(bondAct.pos[1], 0.75f, 0.005f) && nearf(bondAct.pos[0], 0.70f, 1e-3f), "...on its top, where his feet were");
    check(vr_mr_hand_holding(0) == 0 && vr_mr_figure_state(0, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_NONE
          && vr_mr_room_is_plucked(0) == 1, "...out of the hand, still out of the level");

    /* Verify vr_mr_room_actor_view_mtx places Bond at exact real-world desk coordinates & 0.30m height */
    float viewMtx[16];
    check(vr_mr_room_actor_view_mtx(0, viewMtx) == 1, "Room actor view matrix generated");
    const float unscaledPerM = 10.0f * 100.0f;
    check(nearf(viewMtx[12], (bondAct.pos[0] - camHp[0]) * unscaledPerM, 1.0f), "View mtx X matches real desk");
    check(nearf(viewMtx[13], (bondAct.pos[1] - camHp[1]) * unscaledPerM, 1.0f), "View mtx Y matches real desk");
    check(nearf(viewMtx[14], (bondAct.pos[2] - camHp[2]) * unscaledPerM, 1.0f), "View mtx Z matches real desk");
    const float basisScale = std::sqrt(viewMtx[4] * viewMtx[4] + viewMtx[5] * viewMtx[5] + viewMtx[6] * viewMtx[6]);
    check(nearf(basisScale, (0.30f / 1.80f) * (unscaledPerM / 100.0f), 1e-2f), "View mtx scales Bond to 30cm tall");
    check(nearf(viewMtx[5], basisScale, 1e-3f), "...standing upright");

    /* A guard plucked and let go tipped over the desk: he falls, a toy on the ragdoll (owner:
     * "if they get dropped then they go ragdoll until they are placed up right nicely") */
    float guardPlay[3];
    check(vr_mr_world_to_play(guardW, guardPlay) == 1, "Guard diorama play pos");
    s_gripPos[0][0] = guardPlay[0];
    s_gripPos[0][1] = guardPlay[1];
    s_gripPos[0][2] = guardPlay[2] + 0.06f;
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(7, 0, guardW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_copy_held(0) == 7 && vr_mr_room_actor_count() == 1 && vr_mr_figure_take_fresh(0) == 1, "Guard plucked alongside Bond");
    s_gripPos[0][0] = 0.70f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.38f;
    const float guardOnDesk[3] = { 0.70f, 0.76f, -0.45f };
    for (int f = 0; f < 15; f++) { body(0, guardOnDesk, 0.30f); mr_frame(1, 0); }
    mr_frame(0, 0);
    check(vr_mr_room_actor_count() == 1 && toy_slot(7) >= 2
          && vr_mr_figure_state(toy_slot(7), nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE,
          "Let go tipped over, even right on the desk, he falls: free on the ragdoll, not standing");
    {
        /* lying still there, a body: still free, never stood up by us */
        for (int f = 0; f < 120; f++) { body(toy_slot(7), guardOnDesk, 0.05f, 1); mr_frame(0, 0); }
        check(toy_slot(7) >= 2 && vr_mr_figure_state(toy_slot(7), nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE,
              "...lying still, he stays a body until a hand puts him upright");
    }
    /* picked up off the desk (the hand on him), dropped upright but with the hand swinging:
     * not gentle, a toy again */
    s_gripPos[0][0] = guardOnDesk[0]; s_gripPos[0][1] = guardOnDesk[1] + 0.10f; s_gripPos[0][2] = guardOnDesk[2] + 0.04f;
    for (int f = 0; f < 30; f++) mr_frame(0, 0);
    for (int f = 0; f < 9 && vr_mr_copy_held(0) != 7; f++) mr_frame(1, 0);
    check(vr_mr_copy_held(0) == 7 && toy_slot(7) < 0 && vr_mr_figure_take_fresh(0) == 0,
          "...a hand on the lying toy picks him up, the same body");
    for (int f = 0; f < 6; f++) { s_gripPos[0][0] += 0.03f; body(0, guardOnDesk, 0.99f); mr_frame(1, 0); }   /* 1.9 m/s */
    mr_frame(0, 0);
    check(toy_slot(7) >= 2 && vr_mr_room_actor_count() == 1, "Let go upright but with the hand swinging: dropped, a toy");
    /* ...picked up again, put down upright and gently: he stands, his own chr on the AI */
    s_gripPos[0][0] = guardOnDesk[0]; s_gripPos[0][1] = guardOnDesk[1] + 0.10f; s_gripPos[0][2] = guardOnDesk[2] + 0.04f;
    for (int f = 0; f < 6; f++) { body(toy_slot(7), guardOnDesk, 0.05f, 1); mr_frame(0, 0); }
    for (int f = 0; f < 9 && vr_mr_copy_held(0) != 7; f++) mr_frame(1, 0);
    check(vr_mr_copy_held(0) == 7, "...picked up again");
    for (int f = 0; f < 15; f++) { body(0, guardOnDesk, 0.97f); mr_frame(1, 0); }
    mr_frame(0, 0);
    GevrMrRoomActor guardAct;
    check(vr_mr_room_get_actor(1, &guardAct) == 1 && guardAct.state == VR_MR_ROOM_ACTOR_GROUND && guardAct.entityId == 7
          && nearf(guardAct.pos[1], 0.75f, 0.005f) && toy_slot(7) < 0,
          "...put down upright and gently, the guard stands on the desk");
    check(guardAct.real == 0 && guardAct.onPalm == 0, "...still, no AI of the room's own");
    for (int f = 0; f < 60; f++) mr_frame(0, 0);
    GevrMrRoomActor guardLater;
    check(vr_mr_room_get_actor(1, &guardLater) == 1 && nearf(guardLater.pos[0], guardAct.pos[0], 1e-4f)
          && nearf(guardLater.pos[2], guardAct.pos[2], 1e-4f) && nearf(guardLater.yaw, guardAct.yaw, 1e-4f),
          "...a second later he has neither moved nor turned");

    /* Grab Bond off the desk (into the hand's slot, his room actor gone) and put him back on
     * the Diorama, gently: back in the level */
    s_gripPos[0][0] = bondAct.pos[0];
    s_gripPos[0][1] = bondAct.pos[1] + bondAct.heightM * 0.5f;
    s_gripPos[0][2] = bondAct.pos[2] + 0.06f;
    for (int f = 0; f < 30; f++) mr_frame(0, 0);
    for (int f = 0; f < 9 && vr_mr_copy_held(0) != 0; f++) mr_frame(1, 0);
    check(vr_mr_copy_held(0) == 0 && vr_mr_room_actor_count() == 1 && vr_mr_room_bond_active() == 1,
          "A hand on Bond standing in the room picks him up off the game's AI, into the hand");
    s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 0.98f; s_gripPos[0][2] = -0.68f;
    for (int f = 0; f < 15; f++) mr_frame(1, 0);
    mr_frame(0, 0);
    check(vr_mr_room_bond_active() == 0 && vr_mr_room_is_plucked(0) == 0 && toy_slot(0) < 0,
          "Put back on the Diorama gently, Bond returns to the level");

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

    /* the followed player dies and another, turned another way, is followed: the arena stays put */
    float specYaw0 = -1.0f, specYaw1 = -2.0f;
    vr_mr_diorama_viewer_yaw(&specYaw0);
    const float otherCorner[3] = { 7500.0f, 165.0f, 5000.0f };
    vr_mr_diorama_set_focus(otherCorner, 0.0f, 1, 137.0f);
    vr_mr_diorama_viewer_yaw(&specYaw1);
    check(nearf(specYaw0, specYaw1, 0.01f), "Full-Arena Overview does not turn when the followed player changes");
    vr_mr_diorama_set_focus(cornerBond, 0.0f, 1, 0.0f);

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
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_room_actor_count() == 0 && vr_mr_room_bond_active() == 0 && vr_mr_room_is_plucked(0) == 0,
          "Online, a pluck takes nobody out of the game: no room actor, Bond not plucked");
    /* ...but a copy in the hand (owner, 2026-12-21: "only the one plucking sees anything
     * different"): the hand holds it, its arm drawn, its panel over it */
    check(vr_mr_copy_held(0) == 0 && vr_mr_copy_held(1) == -1, "Online, the off hand's pluck holds a copy of Bond");
    float copyMtx[16];
    int copyId = -1;
    check(vr_mr_figure_state(0, &copyId, nullptr, nullptr, nullptr) == VR_MR_FIG_HELD && copyId == 0,
          "...held as a solo pluck is: the game's ragdoll by the collar, not a statue");
    {
        float cf[3];
        const float up[3] = { 0.0f, 1.0f, 0.0f };
        vr_mr_copy_pose(0, cf, nullptr);
        vr_mr_figure_body(0, cf, cf, up, 0.0f, 0);
        check(vr_mr_copy_held_view_mtx(0, &copyId, copyMtx) == 0, "...its body reported, no statue drawn over it");
    }
    float armScale = 0.0f;
    int armGrip = 0;
    check(vr_mr_hand_state(0, &armScale, &armGrip) == 1 && armGrip == 1, "...the off hand's arm drawn, gripping");
    check(vr_mr_pluck_grip_busy() == 1 && vr_mr_hand_holding(0) == 1, "...the grip busy while it holds the copy");
    vr_mr_copy_tags_begin();
    vr_mr_copy_tag(0, "Guard", "HEALTH 50%", 0.5f, 0.0f);
    check(vr_mr_spectator_tag_count() == 1, "...with its panel of health and stats");
    /* the flicker (owner, 2026-12-21): a player's input frame runs the spectator's hands
     * idle, which cleared every panel between the ticks that add them */
    vr_mr_spectator_tags_clear();
    check(vr_mr_spectator_tag_count() == 1, "...and the spectator's idle hands leave its panel up");
    s_gripPos[0][0] = 0.6f; s_gripPos[0][2] = -0.2f;   /* carried off the table */
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(1, 0, 0.016f);
    check(vr_mr_copy_held(0) == 0 && vr_mr_room_actor_count() == 0, "...held off the table it is still only a copy");
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.016f);
    /* let go, a toy (owner, 2026-12-21: "they shouldn't just immediately disappear after you
     * let them go... You should be able to throw them around and have them fade out") */
    check(vr_mr_copy_held(0) == -1 && vr_mr_room_actor_count() == 0 && toy_slot(0) >= 2,
          "...let go, the copy is a toy in the room (nothing of the game's lands there)");
    vr_mr_copy_tags_begin();
    vr_mr_copy_tag(toy_slot(0), "Bond", "1 K", 1.0f, 0.0f);
    check(vr_mr_spectator_tag_count() == 1, "...his panel with him");
    {
        /* the toy is the game's ragdoll (gevr_house_figures.c reports his body): lying where it
         * fell, his panel over his head, never drawn standing; it stays while the game's clock
         * stands still (no rest given), until a fifth toy takes its place (owner, 2026-12-21:
         * "up to four ragdoll toys... replace it") */
        const int s = toy_slot(0);
        const float lying[3] = { 0.40f, 0.02f, -0.30f };
        float m[16];
        for (int f = 0; f < 600; f++) { body(s, lying, 0.05f, f > 60); mr_frame(0, 0); }
        float up[3], feet[3];
        copy_up(s, up, feet);
        check(toy_slot(0) == s && vr_mr_figure_state(s, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE
              && nearf(feet[0], 0.40f, 1e-4f) && std::fabs(up[1]) < 0.1f && vr_mr_copy_held_view_mtx(s, nullptr, m) == 0,
              "...he lies where his body fell, a body (never stood up by us), ten seconds on");
        vr_mr_copy_tags_begin();
        vr_mr_copy_tag(s, "Bond", "1 K", 1.0f, 0.0f);
        check(vr_mr_spectator_tag_count() == 1, "...his panel over his head where he lies");
        /* four toys at most: each new one let go takes the oldest's place */
        for (int id = 11; id <= 15; id++) {
            s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.80f;
            for (int f = 0; f < 30; f++) {
                vr_mr_pluck_begin_frame();
                vr_mr_pluck_add_candidate(id, 0, bondW, nullptr, 1.0f);
                vr_mr_pluck_input(0, 0, 0.016f);
            }
            for (int f = 0; f < 9 && vr_mr_copy_held(0) != id; f++) {
                vr_mr_pluck_begin_frame();
                vr_mr_pluck_add_candidate(id, 0, bondW, nullptr, 1.0f);
                vr_mr_pluck_input(1, 0, 0.016f);
            }
            s_gripPos[0][0] = 0.6f; s_gripPos[0][2] = -0.2f;   /* swung off the table */
            mr_frame(1, 0);
            mr_frame(0, 0);
            check(toy_slot(id) >= 2, "...each figure let go is a toy");
        }
        int toys = 0;
        for (int t = 2; t < VR_MR_COPY_SLOTS; t++) toys += vr_mr_copy_held(t) >= 0;
        check(toys == 4 && toy_slot(0) < 0 && toy_slot(11) < 0 && toy_slot(12) >= 2 && toy_slot(15) >= 2,
              "...four toys at most: the fifth and the sixth each took the oldest's place");
        /* lying still he gets up (owner, 2026-12-22: "unless they're dead, they will eventually get
         * back up"; and "is it because the ragdoll is kind of still moving slightly?") */
        const float tick = 1.0f / 60.0f;
        const auto lie = [&](int id, float seconds, const float at[3], float dx, float shake, int wakes) {
            int up2 = 0;
            for (int f = 0; f < (int)(seconds * 60.0f + 0.5f) && toy_slot(id) >= 0 && !up2; f++) {
                const float feet2[3] = { at[0] + dx * f, at[1] + (f & 1 ? shake : 0.0f), at[2] };
                body(toy_slot(id), feet2, 0.05f, wakes > 0 && f % wakes != 0);
                up2 = vr_mr_toy_rested(toy_slot(id), tick);
            }
            return up2;
        };
        check(!lie(12, 10.0f, lying, 0.01f, 0.0f, 0) && toy_slot(12) >= 2, "a toy flying or rolling on does not get up");
        check(!lie(12, 1.4f, lying, 0.0f, 0.0f, 0), "...lying still he lies 1.5 s");
        check(lie(12, 0.3f, lying, 0.0f, 0.0f, 0), "...then he gets up");
        check(lie(13, 2.2f, lying, 0.0f, 0.004f, 0), "a toy never quite still (4 mm a tick) as well");
        check(lie(14, 2.2f, lying, 0.0f, 0.0f, 20), "...and one waking and settling three times a second");
        check(!lie(15, 2.2f, lying, 0.002f, 0.0f, 0), "one sliding across the room (12 cm/s) not yet");
        {
            /* ...unless it is the table's map that carries him: still on it as the table slides */
            float spot[3], first[3], walk[3] = { bondW[0], bondW[1], bondW[2] };
            int up2 = 0;
            check(vr_mr_world_to_play(bondW, first) == 1, "a spot on the map");
            for (int f = 0; f < 190 && !up2; f++) {
                walk[0] += 14.0f;   /* Bond walking on, the map under the toy going the other way */
                vr_mr_diorama_set_focus(walk, 0.0f, 0, tick);
                vr_mr_world_to_play(bondW, spot);
                body(toy_slot(15), spot, 0.05f, 0);
                up2 = vr_mr_toy_rested(toy_slot(15), tick);
            }
            check(std::fabs(spot[0] - first[0]) + std::fabs(spot[2] - first[2]) > 0.15f, "...the map slid away under him");
            check(up2, "...but carried by the map as Bond walks, he gets up too");
            vr_mr_diorama_set_focus(bondW, 0.0f, 0, 0.0f);
        }
        /* where: on the room's floor he stands there at the end, his own (a copy, gevr_toys.c) a room
         * actor on the game's AI; on the table's level he goes back; on an open palm he stands on it */
        {
            float st[3], yaw2 = 0.0f, mtx[16];
            int id2 = -1, s2 = toy_slot(13);
            const float hips[3] = { 1.6f, 0.05f, 0.9f }, up3[3] = { 1.7f, 0.0f, 0.9f };
            body(s2, hips, 0.05f, 0);
            check(vr_mr_fig_rise(s2, hips, 0.4f) == s2 && vr_mr_figure_state(s2, &id2, nullptr, st, &yaw2) == VR_MR_FIG_RISE && id2 == 13
                  && nearf(st[1], vr_mr_scene_support_y(1.6f, 0.9f, 0.1f, 0.0f), 1e-3f) && nearf(yaw2, 0.4f, 1e-4f),
                  "he gets up on the floor under his hips");
            check(vr_mr_copy_held_view_mtx(s2, nullptr, mtx) == 0, "...his body drawing it, not the live figure too");
            check(vr_mr_fig_risen(s2, up3, 0.5f) == 1 && vr_mr_figure_state(s2, nullptr, nullptr, st, nullptr) == VR_MR_FIG_STAND
                  && nearf(st[0], 1.7f, 1e-4f) && vr_mr_room_actor_count() == 0, "...and a picture of a live figure stands there");
            s2 = toy_slot(14);
            vr_mr_copy_become(s2, VR_MR_TOY_ENTITY + 3);
            check(vr_mr_room_is_plucked(VR_MR_TOY_ENTITY + 3) == 1 && vr_mr_room_is_plucked(14) == 0, "a copy is out of the table, whom he was made from not");
            body(s2, hips, 0.05f, 0);
            vr_mr_fig_rise(s2, hips, 0.4f);
            check(vr_mr_fig_risen(s2, up3, 0.5f) == 1 && toy_slot(VR_MR_TOY_ENTITY + 3) < 0 && vr_mr_room_actor_count() == 1,
                  "a copy up on the floor: a room actor, online as solo");
            vr_mr_room_release(0);
            s2 = toy_slot(15);
            vr_mr_world_to_play(bondW, st);
            st[1] += 0.03f;
            body(s2, st, 0.05f, 0);
            vr_mr_fig_rise(s2, st, 0.0f);
            check(vr_mr_figure_state(s2, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_RISE && vr_mr_fig_risen(s2, st, 0.0f) == 0,
                  "up on the table's level: he goes back into it");
        }
        vr_mr_copy_release(-1);
    }
    /* a guard's copy in the off hand; the main hand then plucks nothing (owner, 2026-12-21:
     * "you should only be able to grab with one hand at a time... You can pluck the same
     * character with both hands and have a copy in each hand, and it doesn't make any sense") */
    s_gripPos[0][0] = 0.0f; s_gripPos[0][2] = -0.80f;
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_copy_held(0) == 5 && vr_mr_room_is_plucked(5) == 0, "Online, a guard's copy; the guard plays on");
    s_gripPos[1][0] = 0.0f; s_gripPos[1][1] = 1.00f; s_gripPos[1][2] = -0.80f;
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 1, 0.016f);
    }
    check(vr_mr_copy_held(0) == 5 && vr_mr_copy_held(1) == -1 && vr_mr_pluck_hovering() == 0,
          "...the other hand on the same guard neither points nor plucks: one at a time");
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 1, 0.016f);
    check(vr_mr_copy_held(0) == -1 && vr_mr_copy_held(1) == -1,
          "...the off hand lets go; the main grip, squeezed while it was busy, plucks nothing");
    for (int f = 0; f < 9; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(0, f < 2 ? 0 : 1, 0.016f);
    }
    check(vr_mr_copy_held(1) == 5, "...a fresh grip of the main hand then plucks him (both hands pluck)");
    vr_mr_room_clear();
    check(vr_mr_copy_held(0) == -1 && vr_mr_copy_held(1) == -1, "...a cleared room lets the copies go");
    /* playing (owner, 2026-12-21: "plucking should be disabled while you're like moving the
     * joysticks around and like playing the game, like shooting"): a stick or trigger in use,
     * no hand points or plucks, until a quiet moment after */
    s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.80f;
    vr_mr_pluck_note_play(1);
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(f < 2 ? 0 : 1, 0, 0.016f);
    }
    check(vr_mr_copy_held(0) == -1 && vr_mr_pluck_hovering() == 0, "While playing, a hand on a guard neither points nor plucks");
    vr_mr_pluck_note_play(0);
    for (int f = 0; f < 20; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_copy_held(0) == -1 && vr_mr_pluck_hovering() == 0,
          "...just after, still not: and the grip squeezed during play plucks nothing");
    for (int f = 0; f < 60; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(0, 0, 0.016f);
    }
    check(vr_mr_pluck_hovering() == 1, "...a quiet moment after, the hand points at him again");
    for (int f = 0; f < 6; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_copy_held(0) == 5, "...and a fresh grip plucks");
    {
        /* put down upright and gently on the other hand's open, level palm (owner, 2026-12-21:
         * "if placed on other hand or surface gently, they stand up and play animations like
         * normal"): the copy stands there, rides it, is picked up by that hand closing on him,
         * and falls off when the palm tilts */
        float q0[4], q1[4], p1[3];
        std::memcpy(q0, s_gripQuat[0], sizeof(q0));
        std::memcpy(q1, s_gripQuat[1], sizeof(q1));
        std::memcpy(p1, s_gripPos[1], sizeof(p1));
        const float level[4] = { 0.0f, 0.0f, -0.70710678f, 0.70710678f };   /* the right palm (-X) up */
        const float ident[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        std::memcpy(s_gripQuat[1], level, sizeof(level));
        s_gripPos[1][0] = 0.0f; s_gripPos[1][1] = 0.70f; s_gripPos[1][2] = -0.80f;   /* palm at 0.735 */
        for (int f = 0; f < 3; f++) mr_frame(1, 0);
        float palmC[3], palmQ[4];
        check(vr_mr_palm_pose(1, palmC, palmQ) == 1, "The open, level palm is a place to stand");
        {
            /* let go over it with the hand swinging: dropped, he falls (a toy), never stood up
             * (and over the table, not put back on it: that is a gentle put-down's) */
            const float over[3] = { palmC[0], palmC[1] + 0.05f, palmC[2] };
            hold_feet_at(0, over);
            for (int f = 0; f < 4; f++) { s_gripPos[0][0] += 0.02f; mr_frame(1, 0); }   /* 1.25 m/s */
            mr_frame(0, 0);
            check(vr_mr_copy_held(1) == -1 && toy_slot(5) >= 2, "Let go over the palm with the hand swinging, he falls: a toy");
            /* the toy taken again by the off hand (closing on him) */
            s_gripPos[0][0] = palmC[0]; s_gripPos[0][1] = palmC[1] + 0.25f; s_gripPos[0][2] = palmC[2] + 0.04f;
            for (int f = 0; f < 30; f++) mr_frame(0, 0);
            for (int f = 0; f < 9 && vr_mr_copy_held(0) != 5; f++) mr_frame(1, 0);
            check(vr_mr_copy_held(0) == 5, "...taken up again");
            vr_mr_copy_release(0);
            for (int f = 0; f < 30; f++) {
                vr_mr_pluck_begin_frame();
                vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
                vr_mr_pluck_input(0, 0, 0.016f);
            }
            s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.80f;
            for (int f = 0; f < 9 && vr_mr_copy_held(0) != 5; f++) {
                vr_mr_pluck_begin_frame();
                vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
                vr_mr_pluck_input(1, 0, 0.016f);
            }
            check(vr_mr_copy_held(0) == 5, "...(plucked fresh, hanging)");
        }
        hold_feet_at(0, palmC);
        mr_frame(0, 0);
        check(vr_mr_copy_held(0) == -1 && vr_mr_copy_held(1) == 5
              && vr_mr_figure_state(1, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_STAND,
              "Put down on the open palm, upright and gently, the copy stands on it");
        float pm[16];
        int pid = -1;
        check(vr_mr_copy_held_view_mtx(1, &pid, pm) == 1 && pid == 5, "...drawn there, the live figure");
        s_gripPos[1][0] += 0.10f;
        for (int f = 0; f < 30; f++) mr_frame(0, 0);
        float pm2[16], sc = 0.0f;
        int gripping = 1;
        vr_mr_copy_held_view_mtx(1, &pid, pm2);
        check(vr_mr_copy_held(1) == 5 && pm2[12] > pm[12], "...and rides the hand as it moves");
        check(vr_mr_hand_state(1, &sc, &gripping) == 1 && gripping == 0, "...that hand drawn open, not a fist");
        for (int f = 0; f < 9; f++) mr_frame(0, f < 1 ? 0 : 1);
        check(vr_mr_copy_held(1) == 5 && vr_mr_figure_state(1, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_HELD,
              "...the hand closed on him pinches him up again, on the ragdoll");
        /* onto the off hand's palm (the left palm, +X, up) this time, then that palm tilted */
        std::memcpy(s_gripQuat[1], q1, sizeof(q1));
        const float levelL[4] = { 0.0f, 0.0f, 0.70710678f, 0.70710678f };
        std::memcpy(s_gripQuat[0], levelL, sizeof(levelL));
        s_gripPos[0][0] = 0.30f; s_gripPos[0][1] = 0.70f; s_gripPos[0][2] = -0.80f;
        for (int f = 0; f < 3; f++) mr_frame(0, 1);
        check(vr_mr_palm_pose(0, palmC, palmQ) == 1, "...the off hand's open palm");
        hold_feet_at(1, palmC);
        mr_frame(0, 0);
        check(vr_mr_copy_held(0) == 5 && vr_mr_copy_held(1) == -1, "...set on the other palm, he stands there");
        std::memcpy(s_gripQuat[0], ident, sizeof(ident));   /* that palm turned on its side */
        for (int f = 0; f < 3; f++) mr_frame(0, 0);
        check(vr_mr_copy_held(0) == -1 && vr_mr_copy_held(1) == -1 && toy_slot(5) >= 2
              && vr_mr_figure_state(toy_slot(5), nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE,
              "...the palm tilted, he falls off it, a ragdoll toy (owner: \"snap out of existence instantly\")");
        vr_mr_copy_release(-1);
        std::memcpy(s_gripQuat[0], q0, sizeof(q0));
        std::memcpy(s_gripPos[1], p1, sizeof(p1));
        std::memcpy(s_gripQuat[1], q1, sizeof(q1));
    }
    {
        /* the toy (owner, 2026-12-21: "I want to be able to pluck them and then toss them to one
         * hand and grab them with the other... They're a ragdoll toy that I just plucked out"),
         * and the pinch always the same ("always pinch him... by the index and thumb of the
         * hand model, and then the user will just naturally turn their hand to hold them") */
        const float ident[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        const float rolled[4] = { 0.70710678f, 0.0f, 0.0f, 0.70710678f };    /* the hand turned 90 degrees */
        float savedPos[2][3], savedQuat[2][4];
        std::memcpy(savedPos, s_gripPos, sizeof(savedPos));
        std::memcpy(savedQuat, s_gripQuat, sizeof(savedQuat));
        vr_mr_room_clear();
        auto frame = [&](int g0, int g1, bool cand) {
            vr_mr_pluck_begin_frame();
            if (cand) vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
            vr_mr_pluck_input(g0, g1, 0.016f);
        };
        std::memcpy(s_gripQuat[0], rolled, sizeof(rolled));
        std::memcpy(s_gripQuat[1], ident, sizeof(ident));
        s_gripPos[0][0] = 0.0f; s_gripPos[0][1] = 1.00f; s_gripPos[0][2] = -0.80f;
        s_gripPos[1][0] = 0.6f; s_gripPos[1][1] = 1.00f; s_gripPos[1][2] = -0.20f;
        vr_mr_set_pinch_reach(0.06f);   /* as the drawn hand measured it: its thumb on its index 6 cm on */
        for (int f = 0; f < 30; f++) frame(0, 0, true);
        int f = 0;
        for (; f < 12 && vr_mr_copy_held(0) != 5; f++) frame(1, 0, true);
        {
            float up[3], feet[3], collar[3];
            copy_up(0, up, feet);
            /* the pinch: 6 cm along the pointer (local -Y), here turned to -Z */
            check(vr_mr_copy_held(0) == 5 && vr_mr_figure_state(0, nullptr, collar, nullptr, nullptr) == VR_MR_FIG_HELD
                  && up[1] > 0.98f && std::fabs(collar[0]) < 0.02f && std::fabs(collar[1] - 1.00f) < 0.02f
                  && std::fabs(collar[2] + 0.86f) < 0.01f,
                  "A grab with the hand turned still holds his collar at the hand's thumb and index, hanging straight down");
        }
        vr_mr_set_pinch_reach(0.04f);
        {
            /* a taller figure (owner: "Jaws versus Oddjob versus Bond"), as chr.c measures him
             * drawn: his collar, at the pinch, sits higher on him, so his feet hang lower */
            float fa[3], fb[3];
            vr_mr_copy_pose(0, fa, nullptr);
            vr_mr_copy_set_tall(5, 1.25f);
            frame(1, 0, false);
            vr_mr_copy_pose(0, fb, nullptr);
            check(nearf(fa[1] - fb[1], 0.30f * 0.82f * 0.25f, 0.01f), "A figure measured 25% taller hangs lower by his own collar");
            vr_mr_copy_set_tall(5, 0.8f);
            for (int k = 0; k < 2000; k++) vr_mr_copy_set_tall(5, 0.8f);   /* back to Bond's size, in time */
            vr_mr_copy_set_tall(5, 1.0f);
        }
        /* thrown: the hand swung along +X at 2 m/s, let go: free on the ragdoll, which flies on
         * with the hand's speed (the pull held him at the hand: gevr_ragdoll.c) */
        std::memcpy(s_gripQuat[0], ident, sizeof(ident));
        for (int k = 0; k < 120; k++) frame(1, 0, false);
        for (int k = 0; k < 10; k++) { s_gripPos[0][0] += 0.032f; frame(1, 0, false); }
        frame(0, 0, false);
        const int ts = toy_slot(5);
        check(ts >= 2 && vr_mr_figure_state(ts, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE && vr_mr_copy_held(0) == -1,
              "Thrown, the figure is free on the ragdoll");
        /* the other hand plucks the toy (owner: "toss them to one hand and grab them with the other") */
        const float lyingAt[3] = { 0.60f, 0.90f, -0.80f };
        s_gripPos[1][0] = 0.60f; s_gripPos[1][1] = 1.10f; s_gripPos[1][2] = -0.80f;
        for (int k = 0; k < 30; k++) { body(ts, lyingAt, 0.05f, 1); frame(0, 0, false); }
        check(vr_mr_pluck_pointing(1) == 1 && vr_mr_pluck_pointing(0) == 0, "...the other hand points at him lying there");
        for (int k = 0; k < 9 && vr_mr_copy_held(1) != 5; k++) { if (toy_slot(5) >= 0) body(toy_slot(5), lyingAt, 0.05f, 1); frame(0, 1, false); }
        check(vr_mr_copy_held(1) == 5 && toy_slot(5) < 0, "...and plucks him");
        /* caught: let go over the other hand, that hand closing as his body falls past it */
        s_gripPos[0][0] = 0.13f; s_gripPos[0][1] = 0.80f; s_gripPos[0][2] = -0.80f;
        s_gripPos[1][0] = 0.10f; s_gripPos[1][1] = 1.30f; s_gripPos[1][2] = -0.80f;
        for (int k = 0; k < 120; k++) frame(0, 1, false);
        frame(0, 0, false);
        const int fall = toy_slot(5);
        bool caught = false;
        int squeezed = 0;   /* frames the grip has been closed: caught at once, not a pluck's 65 ms later */
        float fy = 1.00f;
        for (int k = 0; k < 60 && !caught && fall >= 2; k++) {
            const float at[3] = { 0.12f, fy, -0.80f };
            if (toy_slot(5) >= 2) body(toy_slot(5), at, 0.95f);
            fy -= 0.02f;
            const bool there = squeezed || fy < 0.62f;
            if (there) squeezed++;
            frame(there ? 1 : 0, 0, false);
            caught = vr_mr_copy_held(0) == 5;
        }
        check(fall >= 2 && caught && squeezed <= 2 && toy_slot(5) < 0,
              "...and the other hand closing on his falling body catches him at once");
        {
            /* one copy of a figure at a time (owner, 2026-12-21: "don't make duplicate copies of
             * the same character... If you pull out the same one and it's already out, just
             * replace it with the new one"): let him go, a toy, then pluck him again from the table */
            s_gripPos[0][0] = 0.6f; s_gripPos[0][2] = -0.2f;
            frame(1, 0, false);
            frame(0, 0, false);
            const bool toy = toy_slot(5) >= 2 && vr_mr_copy_held(0) == -1;
            s_gripPos[1][0] = 0.0f; s_gripPos[1][1] = 1.00f; s_gripPos[1][2] = -0.80f;
            for (int k = 0; k < 30; k++) frame(0, 0, true);
            for (int k = 0; k < 12 && vr_mr_copy_held(1) != 5; k++) frame(0, 1, true);
            int copies = 0;
            for (int s = 0; s < VR_MR_COPY_SLOTS; s++) copies += vr_mr_copy_held(s) == 5;
            check(toy && vr_mr_copy_held(1) == 5 && copies == 1,
                  "Plucking a figure already out as a toy takes the new one and the toy goes: never two of him");
        }
        vr_mr_room_clear();
        std::memcpy(s_gripPos, savedPos, sizeof(savedPos));
        std::memcpy(s_gripQuat, savedQuat, sizeof(savedQuat));
    }
    {
        /* one pointing hand (owner, 2026-12-21: "it's still letting me point both hands at one
         * character... like how we only have one laser pointer in the menus, the active one"):
         * the last squeezed, or the one moving while the other is still */
        const float ident[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        float savedPos[2][3], savedQuat[2][4];
        std::memcpy(savedPos, s_gripPos, sizeof(savedPos));
        std::memcpy(savedQuat, s_gripQuat, sizeof(savedQuat));
        for (int h = 0; h < 2; h++) {
            std::memcpy(s_gripQuat[h], ident, sizeof(ident));
            s_gripPos[h][0] = 0.0f; s_gripPos[h][1] = 1.00f; s_gripPos[h][2] = -0.80f;
        }
        auto frame = [&](int g0, int g1) {
            vr_mr_pluck_begin_frame();
            vr_mr_pluck_add_candidate(5, 0, bondW, nullptr, 1.0f);
            vr_mr_pluck_input(g0, g1, 0.016f);
        };
        for (int f = 0; f < 60; f++) frame(0, 0);
        frame(0, 1);   /* a tap of the main grip: too short to pluck */
        for (int f = 0; f < 3; f++) frame(0, 0);
        check(vr_mr_copy_held(1) == -1 && vr_mr_pluck_pointing(1) == 1 && vr_mr_pluck_pointing(0) == 0,
              "Both hands on one guard: only the last squeezed points at him");
        for (int f = 0; f < 6; f++) { s_gripPos[0][0] += 0.012f; frame(0, 0); }   /* 0.75 m/s */
        check(vr_mr_pluck_pointing(0) == 1 && vr_mr_pluck_pointing(1) == 0,
              "...the off hand moving while the main one is still takes the pointer");
        for (int f = 0; f < 6; f++) frame(0, 0);
        frame(0, 1);
        check(vr_mr_pluck_pointing(1) == 1 && vr_mr_pluck_pointing(0) == 0, "...a squeeze of the main grip takes it back at once");
        for (int f = 0; f < 6; f++) frame(0, 1);
        check(vr_mr_copy_held(1) == 5, "...and that hand plucks");
        vr_mr_room_clear();
        std::memcpy(s_gripPos, savedPos, sizeof(savedPos));
        std::memcpy(s_gripQuat, savedQuat, sizeof(savedQuat));
    }
    vr_mr_room_clear();
    s_gripPos[1][0] = 0.25f; s_gripPos[1][1] = 1.2f; s_gripPos[1][2] = -0.5f;

    vr_mr_set_read_only(0);
    vr_mr_diorama_set_stage_bounds(0.0f, 0.0f, 0.0f, 0.0f);
    vr_mr_room_clear();
}

extern "C" float vr_mr_diorama_roof_height(void);
/* A player's Diorama on a flat screen (owner, 2026-12-22), and the roofs' cut under a low ceiling */
static void test_flat_play() {
    const int stereoWas = g_gevrStereo, playWas = VrPlayMode, mrWas = VrMixedReality;
    const float tableWas = VrMrDioramaScale;
    g_gevrStereo = 0; VrPlayMode = 0; VrMixedReality = GEVR_MR_OFF;
    vr_mr_diorama_set_stage_bounds(-29747.0f, 27153.0f, -44680.0f, 36047.0f);
    check(!vr_mr_diorama_active() && !vr_mr_diorama_playing(), "a flat screen, no Diorama");
    vr_mr_flat_play(2);
    check(vr_mr_diorama_active() && vr_mr_diorama_playing() && vr_mr_flat_diorama_active() && !vr_mr_wants_passthrough()
          && !vr_mr_diorama_chosen(), "played in on a flat screen: the Diorama, no headset's things");
    const float bond[3] = { 20167.0f, 165.0f, 16893.0f };   /* Dam's start, by the stage's edge */
    float at[3], from[3], cam[3], look[3], up[3];
    vr_mr_diorama_set_focus(bond, 0.0f, 0, 30.0f);
    check(vr_mr_diorama_camera(cam, look, up, nullptr) == 1 && look[1] < -0.7f, "seen from over it");
    check(vr_mr_world_to_play(bond, from) == 1 && std::hypot(from[0], from[2]) < 0.2f, "Bond near the picture's middle");
    for (int f = 0; f < 200; f++) { vr_mr_diorama_orbit(0.03f); vr_mr_flat_play(1); vr_mr_diorama_set_focus(bond, 0.0f, 0, 30.0f); }
    vr_mr_world_to_play(bond, at);
    check(std::hypot(at[0] - from[0], at[2] - from[2]) < 0.01f, "...and there as the table turns");
    float yaw = 0.0f, back = 0.0f;
    vr_mr_diorama_viewer_yaw(&yaw);
    vr_mr_flat_play(0);
    check(!vr_mr_diorama_active(), "the watch: the ordinary screen");
    vr_mr_flat_play(1);
    vr_mr_diorama_set_focus(bond, 0.0f, 0, 200.0f);
    vr_mr_diorama_viewer_yaw(&back);
    check(nearf(yaw, back, 0.5f), "...and back: the table as it was left");
    VrFlatDioramaZoom = 500.0f;
    vr_mr_flat_play(1);
    check(VrFlatDioramaZoom == VR_MR_DIORAMA_SCALE_MAX && VrMrDioramaScale == tableWas, "its zoom is its own, clamped");
    VrFlatDioramaZoom = 12.0f;
    float box[10];
    vr_mr_diorama_set_focus(bond, 0.0f, 0, 30.0f);
    vr_mr_diorama_solid(box);
    check(nearf(box[9], 250.0f, 1.0f) && box[8] > 1000.0f, "outdoors the level's roofs and cliffs cut 2.5 m over his floor");
    for (int f = 0; f < 60; f++) vr_mr_diorama_set_ceiling(1.07f);
    vr_mr_diorama_solid(box);
    check(nearf(box[9], 99.0f, 2.0f) && nearf(vr_mr_diorama_roof_height(), 0.99f, 0.02f), "in a vent, under its ceiling");
    vr_mr_diorama_set_focus(bond, 0.0f, 1, 30.0f);
    vr_mr_diorama_solid(box);
    check(box[8] < 105.0f, "...indoors the box too");
    for (int f = 0; f < 60; f++) vr_mr_diorama_set_ceiling(0.0f);
    vr_mr_diorama_solid(box);
    check(nearf(box[9], 250.0f, 1.0f), "...and out of it again as before");
    vr_mr_spectator_diorama(0, 1);
    check(vr_mr_diorama_active() && !vr_mr_diorama_playing(), "a flat spectator's is watched, not played in");
    vr_mr_spectator_diorama(0, 0);
    g_gevrStereo = stereoWas; VrPlayMode = playWas; VrMixedReality = mrWas;
    vr_mr_diorama_set_stage_bounds(0.0f, 0.0f, 0.0f, 0.0f);
    vr_mr_recenter();
}

/* Turning the table (right grip and stick): about Bond in his usual place on it; about its own
 * middle where a stage's edge has him elsewhere. Zoomed far out there the framing threw him
 * across it (owner, 2026-12-22, on Dam: "it would bump into invisible geometry or something,
 * and... jut way out"); turned about him, the map swung off it (seen on the headset at Dam's
 * start). Dam's own bounds and start, and the zoom played at. */
static void test_table_turn() {
    const float dam[4] = { -29747.0f, 27153.0f, -44680.0f, 36047.0f };
    const float spots[][2] = { { 14610.0f, 2015.0f }, { 0.0f, 0.0f }, { -20000.0f, 30000.0f }, { 20000.0f, -30000.0f },
                               { 20167.0f, 16893.0f } };
    /* how much of the table's square has the stage under it */
    const auto covered = [&]() {
        float q[10];
        vr_mr_diorama_solid(q);
        int in = 0;
        for (int i = 0; i < 400; i++) {
            const float a = ((i % 20) - 9.5f) / 10.0f * q[6], b = ((i / 20) - 9.5f) / 10.0f * q[6];
            const float x = q[0] + a * q[2] + b * q[4], z = q[1] + a * q[3] + b * q[5];
            in += x > dam[0] && x < dam[1] && z > dam[2] && z < dam[3];
        }
        return in / 400.0f;
    };
    const float scaleWas = VrMrDioramaScale, radiusWas = VrMrDioramaRadius;
    const int modeWas = VrMixedReality;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaRadius = 2.15f;
    updateHeadAt(0.0f, 1.6f, 0.0f);
    for (float scale : { 23.0f, 92.0f, 150.0f }) for (const auto &spot : spots) {
        VrMrDioramaScale = scale;
        vr_mr_recenter();
        vr_mr_diorama_set_stage_bounds(dam[0], dam[1], dam[2], dam[3]);
        float bond[3] = { spot[0], 165.0f, spot[1] }, at[3], from[3], last[3], drift = 0.0f, quick = 0.0f, least = 1.0f;
        vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
        check(vr_mr_world_to_play(bond, from) == 1, "Bond is on the table");
        std::memcpy(last, from, sizeof(last));
        const float before = covered();
        for (int f = 0; f < 72 * 3; f++) {
            vr_mr_diorama_orbit(2.2f / 72.0f);
            vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
            vr_mr_world_to_play(bond, at);
            drift = std::fmax(drift, std::hypot(at[0] - from[0], at[2] - from[2]));
            quick = std::fmax(quick, std::hypot(at[0] - last[0], at[2] - last[2]) * 72.0f);
            least = std::fmin(least, covered());
            std::memcpy(last, at, sizeof(last));
        }
        if (scale == 23.0f && spot[0] >= 0.0f) check(drift < 0.01f, "zoomed in, the table turns about Bond: he keeps his place");
        /* a turntable's rim goes at the turn's rate times the radius; a corner is drawn in as it turns */
        check(quick < 2.2f * VrMrDioramaRadius * 1.1f, "the table turned all the way round: nobody thrown across it");
        check(least > before * 0.85f, "...and the map stays on it");
        /* he walks on: the framing comes back, never faster than he moves by much */
        float fast = 0.0f, was[3];
        std::memcpy(was, at, sizeof(was));
        for (int f = 0; f < 72 * 200; f++) {
            const float step = f < 72 * 100 ? 20.0f : -20.0f;
            bond[0] += step * 0.1f; bond[2] += step * (bond[2] > 0.0f ? -1.0f : 1.0f) * 0.1f;
            vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
            vr_mr_world_to_play(bond, at);
            fast = std::fmax(fast, std::hypot(at[0] - was[0], at[2] - was[2]) * scale * 100.0f / (20.0f * 0.1f * 1.4143f));
            std::memcpy(was, at, sizeof(was));
        }
        check(fast < 2.6f, "...walking on, he moves over the table no faster than he walks by much");
        /* zoomed out and in where he stands: still well inside the square the table shows */
        for (float z : { scale * 1.5f, 15.0f, scale }) for (int f = 0; f < 200; f++) {
            VrMrDioramaScale += (z - VrMrDioramaScale) * 0.05f;
            vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
        }
        float focus[3];
        vr_mr_diorama_focus(focus);
        check(std::hypot(bond[0] - focus[0], bond[2] - focus[2]) < 0.75f * 1.4143f * VrMrDioramaRadius * VrMrDioramaScale * 100.0f,
              "...and still on the table after a zoom");
        /* never turned, a walk to the edge frames as a table placed there anew: no empty void */
        vr_mr_recenter();
        for (int f = 0; f < 2000; f++) {
            if (f < 1500) bond[0] -= 25.0f;
            vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
        }
        vr_mr_diorama_focus(focus);
        vr_mr_recenter();
        vr_mr_diorama_set_focus(bond, 0.0f, 0, 0.0f);
        float anew[3];
        vr_mr_diorama_focus(anew);
        check(std::hypot(anew[0] - focus[0], anew[2] - focus[2]) < 0.01f * VrMrDioramaScale * 100.0f,
              "a walk without a turn is framed as ever");
    }
    VrMrDioramaScale = scaleWas;
    VrMrDioramaRadius = radiusWas;
    VrMixedReality = modeWas;
    vr_mr_diorama_set_stage_bounds(0.0f, 0.0f, 0.0f, 0.0f);
    vr_mr_recenter();
}

/* ---- The room's scanned mesh, the table snap and the palm (docs/mixed-reality.md) ---- */
#include <vector>

struct FixtureMesh {
    std::vector<float> v;
    std::vector<uint32_t> idx;
    void quad(const float a[3], const float b[3], const float c[3], const float d[3]) {
        const uint32_t base = (uint32_t)(v.size() / 3);
        const float *p[4] = { a, b, c, d };
        for (int k = 0; k < 4; k++) { v.push_back(p[k][0]); v.push_back(p[k][1]); v.push_back(p[k][2]); }
        const uint32_t t[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k = 0; k < 6; k++) idx.push_back(base + t[k]);
    }
    /* a closed box's top and four sides */
    void box(float x0, float x1, float y0, float y1, float z0, float z1) {
        const float t0[3] = { x0, y1, z0 }, t1[3] = { x1, y1, z0 }, t2[3] = { x1, y1, z1 }, t3[3] = { x0, y1, z1 };
        const float b0[3] = { x0, y0, z0 }, b1[3] = { x1, y0, z0 }, b2[3] = { x1, y0, z1 }, b3[3] = { x0, y0, z1 };
        quad(t0, t1, t2, t3);
        quad(b0, b1, t1, t0);
        quad(b1, b2, t2, t1);
        quad(b2, b3, t3, t2);
        quad(b3, b0, t0, t3);
    }
    void load() { vr_mr_scene_set_mesh(v.data(), (int)(v.size() / 3), idx.data(), (int)idx.size()); }
};

/* a floor, a sloped cushion (a ramp up 20 cm), a table with a lamp on it */
static void build_room(FixtureMesh &m) {
    const float f0[3] = { -2.0f, 0.0f, -2.0f }, f1[3] = { 2.0f, 0.0f, -2.0f }, f2[3] = { 2.0f, 0.0f, 2.0f }, f3[3] = { -2.0f, 0.0f, 2.0f };
    m.quad(f0, f1, f2, f3);
    const float r0[3] = { 0.5f, 0.0f, -0.5f }, r1[3] = { 1.0f, 0.2f, -0.5f }, r2[3] = { 1.0f, 0.2f, 0.0f }, r3[3] = { 0.5f, 0.0f, 0.0f };
    m.quad(r0, r1, r2, r3);
    m.box(-1.0f, -0.4f, 0.0f, 0.75f, -1.0f, -0.4f);      /* the table */
    m.box(-0.75f, -0.65f, 0.75f, 0.78f, -0.75f, -0.65f); /* the lamp's base, 3 cm */
    m.box(-0.72f, -0.68f, 0.78f, 1.10f, -0.72f, -0.68f); /* its stem */
}

static void test_room_mesh() {
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    FixtureMesh m;
    build_room(m);
    m.load();
    check(vr_mr_scene_mesh_tri_count() == 2 + 2 + 3 * 10, "The fixture room loads as a mesh");

    /* the cushion's slope */
    check(nearf(vr_mr_scene_support_y(0.75f, -0.25f, 0.05f, 0.08f), 0.10f, 0.01f), "A figure stands on the sloped cushion");
    float y = 0.0f;
    for (float x = 0.45f; x <= 0.95f; x += 0.02f) y = vr_mr_scene_support_y(x, -0.25f, y, 0.08f);
    check(nearf(y, 0.18f, 0.02f), "...and walks up it");

    /* the table, the lamp's base, its stem */
    check(nearf(vr_mr_scene_support_y(-0.90f, -0.90f, 0.76f, 0.08f), 0.75f, 1e-3f), "A figure stands on the table");
    check(nearf(vr_mr_scene_support_y(-0.74f, -0.74f, 0.75f, 0.08f), 0.78f, 1e-3f), "It steps onto the lamp's 3 cm base");
    check(nearf(vr_mr_scene_support_y(-0.70f, -0.70f, 0.78f, 0.08f), 0.78f, 1e-3f), "The stem's top is out of reach");
    float atStem[3] = { -0.66f, 0.78f, -0.70f };
    vr_mr_scene_resolve_walls(atStem, 0.066f, 0.08f);
    check(atStem[0] > -0.62f, "The lamp's stem stops it");
    float onBase[3] = { -0.60f, 0.75f, -0.70f };
    vr_mr_scene_resolve_walls(onBase, 0.066f, 0.08f);
    check(nearf(onBase[0], -0.60f, 1e-4f), "The 3 cm base is a step, not a wall");
    float bySide[3] = { -0.37f, 0.0f, -0.70f };
    vr_mr_scene_resolve_walls(bySide, 0.066f, 0.08f);
    check(bySide[0] > -0.34f, "The table's side stops a figure on the floor");
    check(nearf(vr_mr_scene_support_y(-0.70f, -0.90f, 0.0f, 0.08f), 0.0f, 1e-3f), "Under the table is the floor");
    float onTop[3] = { -0.45f, 0.75f, -0.70f };
    vr_mr_scene_resolve_walls(onTop, 0.066f, 0.08f);
    check(nearf(onTop[0], -0.45f, 1e-4f), "The table's own sides leave a figure on its top alone");

    /* two rooms a floor apart: the floor is ours, not the one downstairs */
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.02f);
    vr_mr_scene_add_platform(0.0f, 0.02f, 0.0f, 3.0f, 3.0f, 0.0f, 0.06f, 1);
    vr_mr_scene_set_floor_y(-3.40f);
    vr_mr_scene_add_platform(0.0f, -3.40f, -6.0f, 3.0f, 3.0f, 0.0f, 0.06f, 1);
    vr_mr_scene_add_platform(1.0f, -2.60f, 0.0f, 0.5f, 0.5f, 0.0f, 0.8f, 0);   /* a desk downstairs */
    check(nearf(vr_mr_scene_support_y(1.0f, 0.0f, 0.5f, 0.08f), 0.02f, 1e-3f), "Two rooms a floor apart: figures stand on our floor");
    check(nearf(vr_mr_scene_support_y(0.0f, -6.0f, 0.5f, 0.08f), 0.02f, 1e-3f), "...not the one downstairs");

    /* no mesh: the Space Setup boxes answer again */
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    check(vr_mr_scene_mesh_tri_count() == 0, "Clearing the scene drops the mesh");
    vr_mr_scene_add_platform(-0.70f, 0.75f, -0.70f, 0.30f, 0.30f, 0.0f, 0.75f, 0);
    check(nearf(vr_mr_scene_support_y(-0.70f, -0.70f, 0.80f, 0.08f), 0.75f, 1e-3f), "Without a mesh the boxes still answer");
    vr_mr_scene_clear();
}

static void test_table_snap() {
    g_gevrStereo = 1;
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaRadius = 1.15f;
    vr_mr_room_clear();
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();
    float base[3];
    int onTable = 1;
    check(vr_mr_diorama_base(base, &onTable) == 1 && onTable == 0, "No table: the Diorama floats in front");
    check(nearf(base[1], 1.6f - 0.65f, 1e-3f), "...65 cm below the eyes");

    /* the scene arrives: a table ahead, 72 cm high, from 0.6 m to 1.3 m away */
    FixtureMesh m;
    const float f0[3] = { -2.0f, 0.0f, -2.0f }, f1[3] = { 2.0f, 0.0f, -2.0f }, f2[3] = { 2.0f, 0.0f, 2.0f }, f3[3] = { -2.0f, 0.0f, 2.0f };
    m.quad(f0, f1, f2, f3);
    m.box(-0.5f, 0.5f, 0.0f, 0.72f, -1.3f, -0.6f);
    m.box(0.30f, 0.34f, 0.72f, 1.00f, -0.70f, -0.66f);   /* a bottle on it */
    m.box(-0.02f, 0.02f, 0.0f, 1.00f, -0.42f, -0.38f);   /* a floor lamp before it: too small to hold it */
    m.load();
    updateHeadAt(0.0f, 1.6f, 0.0f);
    check(vr_mr_diorama_base(base, &onTable) == 1 && onTable == 1, "The untouched Diorama moves onto the table when the scene arrives");
    check(nearf(base[1], 0.72f, 1e-3f) && base[2] < -0.6f && base[2] > -1.3f, "...on its top, in front of you");
    check(nearf(base[0], 0.0f, 1e-3f), "...straight ahead");

    /* two grips lift it off and carry it over the floor: no ring, it stays in the air */
    s_gripPos[0][0] = -0.25f; s_gripPos[0][1] = 1.0f; s_gripPos[0][2] = -0.9f;
    s_gripPos[1][0] =  0.25f; s_gripPos[1][1] = 1.0f; s_gripPos[1][2] = -0.9f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    s_gripPos[0][0] = -1.25f; s_gripPos[1][0] = -0.75f;
    s_gripPos[0][1] = s_gripPos[1][1] = 1.2f;
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
    check(vr_mr_diorama_base(base, &onTable) == 1 && onTable == 0, "Let go over the floor: it stays where it is");
    check(base[1] > 0.9f, "...in the air");

    /* back over the table, a little above it: let go and it settles on the top */
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    s_gripPos[0][0] = -0.05f; s_gripPos[1][0] = 0.45f;
    s_gripPos[0][1] = s_gripPos[1][1] = 1.1f;   /* 12 cm over the top */
    vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
    vr_mr_diorama_base(base, nullptr);
    check(base[1] > 0.80f, "Held over the table, it is above the top");
    vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
    check(vr_mr_diorama_base(base, &onTable) == 1 && onTable == 1 && nearf(base[1], 0.72f, 1e-3f),
          "Let go over the table: it settles on the top"); 

    /* one hand on the base ring slides it along the table; the ring shows only near it */
    const float rr = 0.45f;   /* the ring for a 1.15 m Diorama */
    float start[3];
    vr_mr_diorama_base(start, nullptr);
    s_gripPos[0][0] = start[0]; s_gripPos[0][1] = start[1] + 0.40f; s_gripPos[0][2] = start[2];
    check(vr_mr_base_ring_nearness() == 0.0f, "The base ring hides while the hand is away");
    s_gripPos[0][0] = start[0] + rr + 0.14f; s_gripPos[0][1] = start[1] + 0.03f;
    check(vr_mr_base_ring_nearness() > 0.0f && vr_mr_base_ring_nearness() < 1.0f, "...fades in as it comes near");
    s_gripPos[0][0] = start[0] + rr; s_gripPos[0][1] = start[1] + 0.03f; s_gripPos[0][2] = start[2];
    s_gripPos[1][0] = 1.5f; s_gripPos[1][1] = 1.0f; s_gripPos[1][2] = 0.5f;
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.016f);
    for (int f = 0; f <= 10; f++) {
        s_gripPos[0][0] = start[0] + rr - 0.02f * (float)f;
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_pluck_grip_busy() == 1, "A grip on the base ring holds it");
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_input(0, 0, 0.016f);
    vr_mr_diorama_base(base, &onTable);
    check(nearf(base[0], start[0] - 0.20f, 0.01f) && nearf(base[2], start[2], 0.01f), "...and slides it with the hand");
    check(onTable == 1 && nearf(base[1], 0.72f, 1e-3f), "...along the top");
    check(vr_mr_room_actor_count() == 0, "...plucking nobody");

    VrMixedReality = GEVR_MR_OFF;
    vr_mr_scene_clear();
    vr_mr_room_clear();
}

/* the right hand, palm up: -X up (a -90 degree turn about Z), and more quats from it */
static void quat_mul(const float a[4], const float b[4], float out[4]) {
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

static void test_palm() {
    g_gevrStereo = 1;
    VrPlayMode = 1;
    VrMixedReality = GEVR_MR_DIORAMA;
    VrMrDioramaScale = 10.0f;
    VrMrDioramaRadius = 0.50f;
    VrLeftHandedMode = 0;
    vr_mr_room_clear();
    vr_mr_scene_clear();
    vr_mr_scene_set_floor_y(0.0f);
    vr_mr_scene_add_platform(0.30f, 0.72f, -0.50f, 0.60f, 0.60f, 0.0f, 0.72f, 0);   /* a big table under it all */
    updateHeadAt(0.0f, 1.6f, 0.0f);
    vr_mr_recenter();

    const float level[4] = { 0.0f, 0.0f, -0.70710678f, 0.70710678f };
    for (int k = 0; k < 4; k++) s_gripQuat[1][k] = level[k];
    s_gripPos[1][0] = 0.30f; s_gripPos[1][1] = 1.00f; s_gripPos[1][2] = -0.50f;
    const float palmY = 1.00f + 0.035f;

    /* a fist is not a platform; an open level palm is, and drops land on it */
    mr_frame(0, 1);
    check(nearf(vr_mr_scene_support_y(0.30f, -0.50f, 1.10f, 0.08f), 0.72f, 1e-3f), "A closed fist (grip) is not a platform");
    mr_frame(0, 0);
    check(nearf(vr_mr_scene_support_y(0.30f, -0.50f, 1.10f, 0.08f), palmY, 1e-3f), "An open level palm is ground");
    check(nearf(vr_mr_scene_support_y(0.42f, -0.50f, 1.10f, 0.08f), 0.72f, 1e-3f), "...palm-sized");
    float palmC[3], palmQ[4];
    check(vr_mr_palm_pose(1, palmC, palmQ) == 1 && nearf(palmC[1], palmY, 1e-3f), "...its pose for the game's ragdoll to land on");

    {
        /* one fallen on the open palm gets up on it, and stands in its middle (gevr_ragdoll_rise.c) */
        const int t = vr_mr_fig_test_let_go(21, palmC);
        const float lies[3] = { palmC[0] + 0.03f, palmC[1] + 0.02f, palmC[2] }, side[3] = { 0.0f, 0.0f, 1.0f };
        float at[3], yaw = 0.0f;
        int rested = 0, id = -1;
        for (int f = 0; f < 120 && !rested; f++) {
            vr_mr_figure_body(t, lies, lies, side, 0.0f, 0);   /* never still: a hand is not */
            rested = vr_mr_toy_rested(t, 1.0f / 60.0f);
        }
        check(rested && vr_mr_fig_rise(t, lies, 0.3f) == 1, "Fallen on an open palm, he gets up on it");
        check(vr_mr_figure_state(1, &id, nullptr, at, &yaw) == VR_MR_FIG_RISE && id == 21 && nearf(at[0], palmC[0], 1e-3f)
              && nearf(at[1], palmC[1], 1e-3f), "...in the palm's middle");
        s_gripPos[1][0] = 0.35f;
        mr_frame(0, 0);
        check(vr_mr_figure_state(1, nullptr, nullptr, at, nullptr) == VR_MR_FIG_RISE && nearf(at[0], 0.35f, 0.005f), "...riding it as he does");
        check(vr_mr_fig_risen(1, at, yaw) == 1 && vr_mr_figure_state(1, nullptr, nullptr, at, nullptr) == VR_MR_FIG_STAND, "...and stands there");
        s_gripPos[1][0] = 0.30f;
        mr_frame(0, 0);
        vr_mr_copy_release(-1);
    }

    /* pluck Bond with the off hand and put him on the palm, upright and gently */
    const float bondW[3] = { 100.0f, 100.0f, 200.0f };
    vr_mr_diorama_set_focus(bondW, 0.0f, 0, 0.0f);
    float bondPlay[3];
    check(vr_mr_world_to_play(bondW, bondPlay) == 1, "Bond on the Diorama");
    s_gripQuat[0][0] = 0.70710678f; s_gripQuat[0][1] = 0.0f; s_gripQuat[0][2] = 0.0f; s_gripQuat[0][3] = 0.70710678f;
    s_gripPos[0][0] = bondPlay[0]; s_gripPos[0][1] = bondPlay[1]; s_gripPos[0][2] = bondPlay[2] + 0.04f;
    vr_mr_pluck_begin_frame();
    vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
    vr_mr_pluck_input(0, 0, 0.016f);
    for (int f = 0; f < 5; f++) {
        vr_mr_pluck_begin_frame();
        vr_mr_pluck_add_candidate(0, 1, bondW, nullptr, 1.0f);
        vr_mr_pluck_input(1, 0, 0.016f);
    }
    check(vr_mr_room_bond_active() == 1 && vr_mr_copy_held(0) == 0, "Bond plucked");
    hold_feet_at(0, palmC);
    mr_frame(0, 0);   /* the off hand lets go */
    s_gripPos[0][0] = -0.60f; s_gripPos[0][1] = 1.30f; s_gripPos[0][2] = 0.40f;   /* and moves away */
    for (int f = 0; f < 60; f++) mr_frame(0, 0);
    float feet[3], yaw0 = 0.0f;
    check(vr_mr_copy_held(1) == 0 && vr_mr_figure_state(1, nullptr, nullptr, feet, &yaw0) == VR_MR_FIG_STAND,
          "Put on the palm upright and gently, Bond stands on it");
    check(nearf(feet[1], palmY, 0.005f) && nearf(feet[0], 0.30f, 0.01f), "...on the palm");
    check(vr_mr_room_actor_count() == 0 && vr_mr_room_bond_active() == 1, "...out of the level, not on the game's AI");

    /* the palm moves and turns: he goes with it */
    const float x0 = feet[0];
    for (int f = 1; f <= 10; f++) {
        s_gripPos[1][0] = 0.30f + 0.01f * (float)f;
        s_gripPos[1][1] = 1.00f + 0.005f * (float)f;
        mr_frame(0, 0);
    }
    check(vr_mr_figure_state(1, nullptr, nullptr, feet, nullptr) == VR_MR_FIG_STAND, "Bond rides the moving palm");
    check(nearf(feet[0], x0 + 0.10f, 0.01f) && nearf(feet[1], palmY + 0.05f, 0.01f), "...moved with it");
    for (int f = 1; f <= 9; f++) {
        const float ang = (float)f * (3.14159265f / 2.0f) / 9.0f;   /* 90 degrees about the vertical */
        const float qy[4] = { 0.0f, std::sin(ang * 0.5f), 0.0f, std::cos(ang * 0.5f) };
        quat_mul(qy, level, s_gripQuat[1]);
        mr_frame(0, 0);
    }
    float yaw1 = 0.0f;
    check(vr_mr_figure_state(1, nullptr, nullptr, feet, &yaw1) == VR_MR_FIG_STAND && nearf(feet[1], palmY + 0.05f, 0.01f), "...still on it");
    float dyaw = yaw1 - yaw0;
    while (dyaw > 3.14159265f) dyaw -= 6.2831853f;
    while (dyaw < -3.14159265f) dyaw += 6.2831853f;
    check(std::fabs(std::fabs(dyaw) - 3.14159265f / 2.0f) < 0.1f, "...and turned with it");

    /* tilt it 45 degrees: he falls off it, free on the game's ragdoll */
    const float tilt[4] = { 0.0f, 0.0f, -0.38268343f, 0.92387953f };
    {   /* a hand tilts over a quarter second, not in a frame */
        float from[4];
        for (int k = 0; k < 4; k++) from[k] = s_gripQuat[1][k];
        const float sg = (from[0] * tilt[0] + from[1] * tilt[1] + from[2] * tilt[2] + from[3] * tilt[3]) < 0.0f ? -1.0f : 1.0f;
        for (int f = 1; f <= 15; f++) {
            const float t = f / 15.0f;
            float l = 0.0f;
            for (int k = 0; k < 4; k++) { s_gripQuat[1][k] = from[k] * (1.0f - t) + tilt[k] * sg * t; l += s_gripQuat[1][k] * s_gripQuat[1][k]; }
            for (int k = 0; k < 4; k++) s_gripQuat[1][k] /= std::sqrt(l);
            mr_frame(0, 0);
        }
    }
    check(vr_mr_copy_held(1) == -1 && toy_slot(0) >= 2
          && vr_mr_figure_state(toy_slot(0), nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE,
          "A tilted palm drops him: he falls off it, a ragdoll toy");
    vr_mr_copy_release(-1);

    /* Bond standing in the room on the game's AI (gevr_house_figures.c), picked up and put on
     * the palm: off the AI there, standing still on the hand, not live in the level */
    for (int k = 0; k < 4; k++) s_gripQuat[1][k] = level[k];
    s_gripPos[1][0] = 0.30f; s_gripPos[1][1] = 1.00f; s_gripPos[1][2] = -0.50f;
    const float onTable[3] = { 0.10f, 0.72f, -0.30f };
    check(vr_mr_room_test_drop(0, 1, onTable, 0) == 0, "Bond put in the room");
    GevrMrRoomActor b;
    vr_mr_room_set_real_pose(0, onTable, 0.0f, 0);
    check(vr_mr_room_get_actor(0, &b) == 1 && b.real == 1 && b.state == VR_MR_ROOM_ACTOR_GROUND && vr_mr_room_bond_active() == 0,
          "Bond on the game's AI");
    s_gripPos[0][0] = b.pos[0]; s_gripPos[0][1] = b.pos[1] + b.heightM * 0.5f; s_gripPos[0][2] = b.pos[2] + 0.06f;
    for (int f = 0; f < 30; f++) mr_frame(0, 0);
    for (int f = 0; f < 9 && vr_mr_copy_held(0) != 0; f++) mr_frame(1, 0);
    check(vr_mr_copy_held(0) == 0 && vr_mr_room_actor_count() == 0 && vr_mr_room_bond_active() == 1,
          "...picked up again: into the hand, off the AI");
    check(vr_mr_palm_pose(1, palmC, palmQ) == 1, "...the palm");
    hold_feet_at(0, palmC);
    mr_frame(0, 0);
    s_gripPos[0][0] = -0.60f; s_gripPos[0][1] = 1.30f; s_gripPos[0][2] = 0.40f;
    for (int f = 0; f < 60; f++) mr_frame(0, 0);
    check(vr_mr_copy_held(1) == 0 && vr_mr_figure_state(1, nullptr, nullptr, feet, nullptr) == VR_MR_FIG_STAND
          && nearf(feet[1], palmY, 0.01f), "...and put on the palm");
    check(vr_mr_room_actor_count() == 0 && vr_mr_room_bond_active() == 1, "...off the game's AI there, not live in the level");
    for (int f = 1; f <= 5; f++) {
        s_gripPos[1][0] = 0.30f + 0.01f * (float)f;
        mr_frame(0, 0);
    }
    check(vr_mr_figure_state(1, nullptr, nullptr, feet, nullptr) == VR_MR_FIG_STAND && nearf(feet[0], 0.35f, 0.02f),
          "...and the palm carries him");

    for (int k = 0; k < 4; k++) s_gripQuat[1][k] = (k == 0 || k == 3) ? 0.70710678f : 0.0f;
    s_gripPos[0][0] = -0.2f; s_gripPos[0][1] = 1.3f; s_gripPos[0][2] = -0.4f;
    s_gripPos[1][0] =  0.2f; s_gripPos[1][1] = 1.3f; s_gripPos[1][2] = -0.4f;
    VrMixedReality = GEVR_MR_OFF;
    vr_mr_scene_clear();
    vr_mr_room_clear();
}
/*
 * A spectator's Diorama (docs/spectator.md): whatever the Play mode and the
 * multiplayer block, in a headset or on a flat screen, where a virtual head looks
 * down onto the table from vr_mr_flat_view; and when it ends, back as it was.
 */
extern "C" float vr_mr_diorama_roof_height(void);
extern "C" void vr_mr_spectator_eyes(int on);
static void test_spectator_any_screen() {
    VrMixedReality = GEVR_MR_OFF;
    /* the viewer's own Diorama roofs: Off, and a high Dollhouse cut (the Quest that
     * watched on 2026-12-02 had View at 6.6 m, and its spectator table kept roofs on) */
    VrMrDioramaRoofCut = 0;
    VrMrDioramaRoofHeight = 6.6f;
    VrPlayMode = 0;
    vr_mr_set_multiplayer(1);   /* online: no Diorama for a player */
    vr_mr_set_read_only(1);
    g_gevrStereo = 0;
    check(vr_mr_mode() == GEVR_MR_OFF && !vr_mr_active(), "a player online has no Diorama");

    /* a flat screen's spectator */
    const float ownScale = VrMrDioramaScale, ownRadius = VrMrDioramaRadius;
    vr_mr_spectator_session(1);
    vr_mr_spectator_diorama(0, 1);
    check(vr_mr_mode() == GEVR_MR_DIORAMA && vr_mr_active() && vr_mr_diorama_active() && vr_mr_flat_diorama_active(),
          "a flat screen's spectator has the Diorama, the Play mode and the multiplayer block notwithstanding");
    check(!vr_mr_wants_passthrough(), "a flat screen has no passthrough");
    vr_mr_diorama_set_stage_bounds(-4000.0f, 4000.0f, -3000.0f, 3000.0f);
    vr_mr_diorama_set_spectator_overview(1);
    vr_mr_flat_view(0.86f, 2.5f);
    const float bond[3] = { 1000.0f, 165.0f, 500.0f };
    vr_mr_diorama_set_focus(bond, 0.0f, 1, 0.0f);
    float cam[3], look[3], up[3], unitsPerM = 0.0f;
    check(vr_mr_diorama_camera(cam, look, up, &unitsPerM) == 1, "the flat view has a camera");
    /* from the camera toward the table's middle (the stage's, the overview) */
    float minW[3], maxW[3];
    check(vr_mr_diorama_bounds(minW, maxW) == 1, "the flat view has a cutaway box");
    const float mid[3] = { 0.5f * (minW[0] + maxW[0]), 0.0f, 0.5f * (minW[2] + maxW[2]) };
    const float to[3] = { mid[0] - cam[0], mid[1] - cam[1], mid[2] - cam[2] };
    const float len = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    const float lookLen = std::sqrt(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]);
    const float cosAng = (to[0] * look[0] + to[1] * look[1] + to[2] * look[2]) / (len * lookLen);
    check(cosAng > 0.99f, "the virtual head looks at the middle of the table");
    check(cam[1] > mid[1] + 1000.0f && look[1] < -0.5f, "from above, looking down onto it");
    /* nearer the table, nearer the arena */
    vr_mr_flat_view(0.86f, 1.0f);
    float cam2[3], look2[3], up2[3];
    vr_mr_diorama_camera(cam2, look2, up2, nullptr);
    const float d1 = std::sqrt((cam[0] - mid[0]) * (cam[0] - mid[0]) + (cam[1] - mid[1]) * (cam[1] - mid[1]) + (cam[2] - mid[2]) * (cam[2] - mid[2]));
    const float d2 = std::sqrt((cam2[0] - mid[0]) * (cam2[0] - mid[0]) + (cam2[1] - mid[1]) * (cam2[1] - mid[1]) + (cam2[2] - mid[2]) * (cam2[2] - mid[2]));
    check(d2 < d1 * 0.5f, "a nearer virtual head is nearer the arena");
    /* the table follows a point (the player followed) */
    vr_mr_diorama_spectator_pan_to(2500.0f, -1000.0f);
    for (int i = 0; i < 60; i++) vr_mr_diorama_set_focus(bond, 0.0f, 1, 0.0f);
    vr_mr_diorama_bounds(minW, maxW);
    check(nearf(0.5f * (minW[0] + maxW[0]), 2500.0f, 25.0f) && nearf(0.5f * (minW[2] + maxW[2]), -1000.0f, 25.0f),
          "pan_to moves the table's middle to the point");
    check(vr_mr_diorama_spectator_fit_scale() > 0.0f, "the whole stage's fit is known");
    check(VrMrDioramaScale == ownScale && VrMrDioramaRadius == ownRadius,
          "the stage fit while watching leaves the viewer's own table size alone (the ini keeps it)");

    /* a headset's spectator: stereo, passthrough as its setting says */
    g_gevrStereo = 1;
    vr_mr_spectator_diorama(1, 0);
    check(vr_mr_active() && !vr_mr_flat_diorama_active() && vr_mr_wants_passthrough() == (VrScreenPassthrough != 0),
          "a headset's spectator has the table over the room");
    {
        /* a spectator's roofs are the browser's, whatever the viewer's own are */
        float oc[4], ob[4], mn[3], mx[3];
        const float camP[3] = { 1000.0f, 3000.0f, 3000.0f };
        vr_mr_diorama_set_focus(bond, 0.0f, 1, 0.0f);
        check(vr_mr_diorama_occlusion(camP, bond, oc, ob) == 2 && nearf(vr_mr_diorama_roof_height(), 2.5f, 1e-4f),
              "watching: every ceiling cut, Dollhouse at the default height");
        check(vr_mr_diorama_bounds(mn, mx) == 1 && nearf(mx[1], 275.0f, 1.0f), "the cutaway box tops out at it too");
        check(vr_mr_cycle_roof_cut() == 2 && VrMrDioramaRoofCut == 0, "the roof control while watching leaves the viewer's own alone");
    }
    {
        /* a spectator plucks as anyone at the Diorama does (owner, 2026-12-21: "everything's the
         * same, except for slight variations"): vr_mr_pluck_input from chr.c gevrMrRoomTick, the
         * pluck's ring on the player pointed at (vr_mr_pluck_pointed, whom gevr_spectator.c's
         * trigger follows), a copy of them in the fist as online (the one in the game plays on),
         * the game's ragdoll held by the collar at the pinch; let go, put down as any figure is.
         * The spectator's one say in it: a hand on its board is busy and plucks no one. */
        float keepP1[3], keepQ1[4], p2[3];
        std::memcpy(keepP1, s_gripPos[1], sizeof(keepP1));
        std::memcpy(keepQ1, s_gripQuat[1], sizeof(keepQ1));
        const float ident[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        const int player2 = VR_MR_COPY_PLAYER + 2;
        auto specFrame = [&](int g0, int g1) {
            vr_mr_pluck_begin_frame();
            vr_mr_pluck_add_candidate(player2, 0, bond, nullptr, 1.0f);
            vr_mr_pluck_input(g0, g1, 0.016f);
        };
        vr_mr_copy_release(-1);
        vr_mr_pluck_note_play(0);
        vr_mr_recenter();   /* the table placed before the spectator's head, as solo's pluck test does */
        vr_mr_diorama_set_focus(bond, 0.0f, 1, 0.0f);
        check(vr_mr_world_to_play(bond, p2) == 1, "the player's spot on the spectator's table");
        std::memcpy(s_gripQuat[1], ident, sizeof(ident));
        s_gripPos[1][0] = p2[0]; s_gripPos[1][1] = p2[1]; s_gripPos[1][2] = p2[2] + 0.06f;   /* its tip on him */
        for (int f = 0; f < 60; f++) specFrame(0, 0);
        float at[3];
        check(vr_mr_copy_held(1) == -1 && vr_mr_pluck_pointed(1, at) == player2,
              "a spectator's hand on a player: the pluck's ring on them (vr_mr_pluck_pointed)");
        {
            int gripping = 0;
            float sc = 0.0f;
            check(vr_mr_hand_state(1, &sc, &gripping) == 1 && gripping == 0, "...and the pointing hand has its arm");
        }
        {
            /* the board on that pointer (vr_mr_pluck_hand_board): before the player it hides
             * them; past them they are still the ones pointed at, from the board straight onto
             * them too; and then only a figure the pointer really meets, not the wide cone's */
            const float gz = s_gripPos[1][2], gx = s_gripPos[1][0], gy = s_gripPos[1][1];
            const float fwdZ[4] = { 0.70710678f, 0.0f, 0.0f, 0.70710678f };   /* local -Y along -Z */
            std::memcpy(s_gripQuat[1], fwdZ, sizeof(fwdZ));
            s_gripPos[1][2] = p2[2] + 0.60f;
            for (int f = 0; f < 3; f++) specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == player2, "60 cm back, the pointer on the player");
            vr_mr_pluck_hand_board(1, 0.30f);
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == -1, "the board before the player hides them");
            vr_mr_pluck_hand_board(1, 0.90f);
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == player2, "the board past the player: the player, straight from the board");
            s_gripPos[1][0] = gx + 0.055f;
            specFrame(0, 0);
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == -1, "5.5 cm off the player with the board on the pointer: the board's");
            vr_mr_pluck_hand_board(1, 0.0f);
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == player2, "...no board there: the pluck's own wide cone");
            for (int f = 0; f < 15; f++) specFrame(0, 0);   /* the hands still: motion picks no hand */
            /* a spectator's trigger makes a hand the pointing one */
            vr_mr_pluck_point(0);
            check(vr_mr_pluck_active_hand() == 0, "vr_mr_pluck_point: that hand points");
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == -1, "...and the other no more");
            vr_mr_pluck_point(1);
            s_gripPos[1][0] = gx; s_gripPos[1][1] = gy; s_gripPos[1][2] = gz;
            std::memcpy(s_gripQuat[1], ident, sizeof(ident));
            for (int f = 0; f < 3; f++) specFrame(0, 0);
        }
        vr_mr_pluck_hand_busy(1, 1);
        for (int f = 0; f < 8; f++) specFrame(0, 1);
        check(vr_mr_copy_held(1) == -1, "a hand the spectator gave to its board plucks no one");
        for (int f = 0; f < 2; f++) specFrame(0, 0);
        vr_mr_pluck_hand_busy(1, 0);
        for (int f = 0; f < 8; f++) specFrame(0, 1);
        int id = -1;
        float collar[3], feet[3];
        check(vr_mr_copy_held(1) == player2 && vr_mr_figure_state(1, &id, collar, feet, nullptr) == VR_MR_FIG_HELD && id == player2,
              "the spectator's grip plucks a copy of the player into that fist, held for the game's ragdoll");
        float gp[3], gq[4], pinchDir[3];
        gevrVrGripPosePlay(1, gp, gq);
        {
            /* the pointer, local -Y */
            const float x = gq[0], y = gq[1], z = gq[2], w = gq[3];
            pinchDir[0] = -(2.0f * (x * y - w * z));
            pinchDir[1] = -(1.0f - 2.0f * (x * x + z * z));
            pinchDir[2] = -(2.0f * (y * z + w * x));
        }
        check(nearf(collar[0], gp[0] + pinchDir[0] * 0.04f, 1e-3f) && nearf(collar[1], gp[1] + pinchDir[1] * 0.04f, 1e-3f)
              && nearf(collar[2], gp[2] + pinchDir[2] * 0.04f, 1e-3f), "...their collar at the pinch, as a player's pluck holds it");
        for (int f = 0; f < 30; f++) specFrame(0, 1);
        int copies = 0;
        for (int s = 0; s < VR_MR_COPY_SLOTS; s++) copies += vr_mr_copy_held(s) == player2;
        check(vr_mr_copy_held(1) == player2 && copies == 1, "...held on, one figure, tick after tick");
        {
            /* a spectator's other hand, open and level, is a palm to put the player on; a flick
             * as the grip opens is no gentle put-down; let go gently over it they stand, ride
             * it, and a grip pinches them up again */
            const float levelL[4] = { 0.0f, 0.0f, 0.70710678f, 0.70710678f };
            float keepP0[3], keepQ0[4], c[3], n[3];
            std::memcpy(keepP0, s_gripPos[0], sizeof(keepP0));
            std::memcpy(keepQ0, s_gripQuat[0], sizeof(keepQ0));
            vr_mr_copy_pose(1, feet, nullptr);
            std::memcpy(s_gripQuat[0], levelL, sizeof(levelL));
            s_gripPos[0][0] = feet[0]; s_gripPos[0][1] = feet[1] - 0.035f; s_gripPos[0][2] = feet[2];
            for (int f = 0; f < 3; f++) specFrame(0, 1);
            check(vr_mr_palm_pose(0, c, n) == 1 && nearf(c[1], feet[1], 1e-3f), "a spectator's open level hand is a palm");
            s_gripPos[1][1] += 0.06f;
            specFrame(0, 0);
            s_gripPos[1][1] -= 0.06f;
            check(vr_mr_copy_held(0) == -1 && toy_slot(player2) >= 2
                  && vr_mr_figure_state(toy_slot(player2), nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_FREE,
                  "flicked as the grip opens: not put down, a ragdoll toy that falls");
            for (int f = 0; f < 2; f++) specFrame(0, 0);
            for (int f = 0; f < 8; f++) specFrame(0, 1);
            copies = 0;
            for (int s = 0; s < VR_MR_COPY_SLOTS; s++) copies += vr_mr_copy_held(s) == player2;
            check(vr_mr_copy_held(1) == player2 && copies == 1, "plucked again, the toy goes for the new one");
            vr_mr_copy_pose(1, feet, nullptr);
            s_gripPos[0][0] = feet[0]; s_gripPos[0][1] = feet[1] - 0.035f; s_gripPos[0][2] = feet[2];
            for (int f = 0; f < 30; f++) specFrame(0, 1);
            specFrame(0, 0);
            check(vr_mr_copy_held(0) == player2 && vr_mr_figure_state(0, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_STAND,
                  "let go gently over the spectator's open palm: the player stands on it");
            float f0[3], f1[3];
            vr_mr_copy_pose(0, f0, nullptr);
            s_gripPos[0][0] += 0.10f;
            specFrame(0, 0);
            vr_mr_copy_pose(0, f1, nullptr);
            check(nearf(f1[0] - f0[0], 0.10f, 1e-3f), "...and rides it where the hand goes");
            for (int f = 0; f < 8; f++) specFrame(1, 0);
            check(vr_mr_figure_state(0, nullptr, nullptr, nullptr, nullptr) == VR_MR_FIG_HELD, "...closed on, pinched up again");
            {
                /* the arm on the hand that works (gunfire.c gevrMrRenderOffHand): the holding one */
                int gripping = 0;
                float sc = 0.0f;
                check(vr_mr_hand_state(0, &sc, &gripping) == 1 && gripping == 1, "the hand holding a player has its arm, gripping");
            }
            for (int f = 0; f < 2; f++) specFrame(0, 0);
            std::memcpy(s_gripPos[0], keepP0, sizeof(keepP0));
            std::memcpy(s_gripQuat[0], keepQ0, sizeof(keepQ0));
        }
        {
            /* away from the table and pointing at nothing: no arm; its laser: the arm */
            int gripping = 0;
            float sc = 0.0f;
            const float far[3] = { 9.0f, 9.0f, 9.0f };
            vr_mr_copy_release(-1);
            std::memcpy(s_gripPos[1], far, sizeof(far));
            specFrame(0, 0);
            check(vr_mr_pluck_pointed(1, at) == -1 && vr_mr_hand_state(1, &sc, &gripping) == 0,
                  "away from the table and pointing at nothing: no arm");
            const float a[3] = { 9.0f, 9.0f, 9.0f }, b[3] = { 9.0f, 8.0f, 9.0f };
            vr_mr_spectator_pointer(1, 1, a, b);
            check(vr_mr_hand_state(1, &sc, &gripping) == 1 && gripping == 0, "the pointing hand (its laser) has its arm");
            vr_mr_spectator_pointer(1, 0, nullptr, nullptr);
        }
        std::memcpy(s_gripPos[1], p2, sizeof(p2));
        s_gripPos[1][2] += 0.06f;
        for (int f = 0; f < 8; f++) specFrame(0, 1);
        check(vr_mr_copy_held(1) == player2, "one more in the fist");
        vr_mr_spectator_diorama(0, 0);
        specFrame(0, 1);
        check(vr_mr_copy_held(1) == -1 && toy_slot(player2) < 0, "off the table (a player's eyes), no figures");
        check(vr_mr_hand_state(1, nullptr, nullptr) == 0, "not watching: the main hand has no such arm (solo's holds the gun)");
        vr_mr_spectator_diorama(1, 0);
        std::memcpy(s_gripPos[1], keepP1, sizeof(keepP1));
        std::memcpy(s_gripQuat[1], keepQ1, sizeof(keepQ1));
    }
    {
        /* in a player's eyes: never the viewer's own Diorama (a Quest with it on saw a
         * table at its own size round the player, 2026-12-02). A spectator is not under
         * the multiplayer block (input.c), so the viewer's Diorama would play. */
        vr_mr_set_multiplayer(0);
        VrPlayMode = 1;
        VrMixedReality = GEVR_MR_DIORAMA;
        vr_mr_spectator_diorama(0, 0);
        vr_mr_spectator_eyes(1);
        check(vr_mr_mode() == GEVR_MR_OFF && !vr_mr_active(), "a spectator in a player's eyes has no Diorama of its own");
        vr_mr_spectator_eyes(0);
        check(vr_mr_mode() == GEVR_MR_DIORAMA, "after watching, the viewer's own Diorama is theirs again (solo)");
        VrMixedReality = GEVR_MR_OFF;
        VrPlayMode = 0;
        vr_mr_set_multiplayer(1);
    }

    /* watching ends: as before */
    vr_mr_spectator_diorama(0, 0);
    vr_mr_spectator_session(0);
    check(VrMrDioramaScale == ownScale && VrMrDioramaRadius == ownRadius, "and their own table size is as it was");
    check(vr_mr_mode() == GEVR_MR_OFF && !vr_mr_active(), "after watching, a player online has no Diorama again");
    check(VrMrDioramaRoofCut == 0 && nearf(vr_mr_diorama_roof_height(), 6.6f, 1e-4f), "and their own roofs are theirs again");
    VrMrDioramaRoofCut = 1;
    VrMrDioramaRoofHeight = 2.5f;
    vr_mr_set_multiplayer(0);
    vr_mr_set_read_only(0);
    VrPlayMode = 1;
}

/* The standings' board beside a headset spectator's table (vr_mr_spectator_board_*): the
 * table's one HUD (owner, 2026-12-10: "the grey with yellow accent should be the standard
 * and the green text hud should be moved into it"). */
extern "C" void vr_mr_spectator_board_title(const char *title, const char *clock);
extern "C" void vr_mr_spectator_board_hide(void);
extern "C" void vr_mr_spectator_board_tips(const char *text);
extern "C" int vr_mr_spectator_board_tip_count(void);
extern "C" const char *vr_mr_spectator_board_tip(int i);
extern "C" void vr_mr_spectator_board_row(const char *name, int kills, int losses, int points, int style, int team,
                                          float health, float armour);
extern "C" int vr_mr_spectator_board_hit(const float from[3], const float dir[3], float at[3], float *t);
extern "C" int vr_mr_spectator_board_hold(int hand, const float from[3], const float dir[3], int grip);
extern "C" int vr_mr_spectator_board_held(void);
extern "C" int vr_mr_spectator_board_place(float top[3]);
static void test_spectator_board() {
    g_gevrStereo = 1;
    vr_mr_spectator_session(1);
    vr_mr_spectator_diorama(1, 0);
    vr_mr_spectator_board_title("FACILITY", "2:51 PLAYED");
    vr_mr_spectator_board_tips("THE WHOLE ARENA\nPOINT + TRIGGER: FOLLOW\nMENU: PLAY NOW");
    check(vr_mr_spectator_board_tip_count() == 3 && !std::strcmp(vr_mr_spectator_board_tip(0), "THE WHOLE ARENA")
          && !std::strcmp(vr_mr_spectator_board_tip(2), "MENU: PLAY NOW"), "the board takes the controls, a line each");
    vr_mr_spectator_board_title("FACILITY", "2:52 PLAYED");
    check(vr_mr_spectator_board_tip_count() == 0, "each frame's board starts without them (the view's own come again)");
    {
        /* owner, 2026-12-10: "you should also be able to grab with a grip and move the hud panel
         * around maybe since it could hinder users view of map at times": a grip on it holds it on
         * the pointer; let go, it stays where it was put in the room (never on the head) */
        VrMrSpectatorBoardPlaced = 0;
        updateHeadAt(0.0f, 1.6f, 0.0f);
        vr_mr_spectator_board_row("ALPHA", 1, 0, 1, VR_MR_TAG_PLAIN, -1, 1.0f, 0.0f);
        float top0[3], top1[3], top2[3], at[3], t = 0.0f;
        check(vr_mr_spectator_board_place(top0), "the board stands beside the table");
        const float head[3] = { 0.0f, 1.6f, 0.0f };
        auto aim = [&](const float to[3], float dir[3]) {
            float l = 0.0f;
            for (int i = 0; i < 3; i++) { dir[i] = to[i] - head[i]; l += dir[i] * dir[i]; }
            l = std::sqrt(l);
            for (int i = 0; i < 3; i++) dir[i] /= l;
        };
        const float onIt[3] = { top0[0], top0[1] - 0.03f, top0[2] };
        float dir[3], away[3] = { 0.0f, 0.0f, 1.0f };
        aim(onIt, dir);
        check(vr_mr_spectator_board_hit(head, dir, at, &t) && t > 0.3f && t < 3.0f, "a pointer on the board meets it");
        check(!vr_mr_spectator_board_hit(head, away, at, &t), "one pointing away does not");
        {
            float behind[3], back[3];
            for (int i = 0; i < 3; i++) behind[i] = onIt[i] + (onIt[i] - head[i]) * 0.5f;
            for (int i = 0; i < 3; i++) back[i] = -dir[i];
            check(!vr_mr_spectator_board_hit(behind, back, at, &t), "nor one from behind it (its face turns to the head)");
            float farFrom[3];
            for (int i = 0; i < 3; i++) farFrom[i] = onIt[i] - dir[i] * 3.5f;
            check(!vr_mr_spectator_board_hit(farFrom, dir, at, &t), "nor one beyond a pointer's reach");
        }
        check(vr_mr_spectator_board_hold(1, head, dir, 1) && vr_mr_spectator_board_held() == 1, "a grip on it holds it");
        check(!vr_mr_spectator_board_hold(0, head, dir, 1), "the other hand cannot take it meanwhile");
        const float right[3] = { onIt[0] + 0.30f, onIt[1], onIt[2] };
        aim(right, dir);
        check(vr_mr_spectator_board_hold(1, head, dir, 1) && vr_mr_spectator_board_place(top1), "held, it follows the pointer");
        auto far = [&](const float p[3]) {
            const float d[3] = { p[0] - head[0], p[1] - head[1], p[2] - head[2] };
            return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        };
        const float moved = std::sqrt((top1[0] - top0[0]) * (top1[0] - top0[0]) + (top1[2] - top0[2]) * (top1[2] - top0[2]));
        check(moved > 0.15f && top1[0] > top0[0] && std::fabs(top1[1] - top0[1]) < 0.02f && std::fabs(far(top1) - far(top0)) < 0.03f,
              "the point taken stays on the pointer, at the distance it was taken");
        check(!vr_mr_spectator_board_hold(1, head, dir, 0) && vr_mr_spectator_board_held() == -1 && VrMrSpectatorBoardPlaced,
              "let go, it is placed");
        updateHeadAt(0.6f, 1.6f, 0.3f);
        check(vr_mr_spectator_board_place(top2) && std::fabs(top2[0] - top1[0]) < 1e-4f && std::fabs(top2[2] - top1[2]) < 1e-4f,
              "the head moves, the board stays where it was put (room-placed)");
        VrMrSpectatorBoardPlaced = 0;
        float def[3];
        check(vr_mr_spectator_board_place(def) && std::fabs(def[0] - top0[0]) > 0.05f, "(unplaced, it would have moved with the head)");
        VrMrSpectatorBoardPlaced = 1;
        {   /* both grips move the table: the board placed beside it goes with it */
            float a[3], b[3], t0[3], t1[3];
            s_gripPos[0][0] = -0.25f; s_gripPos[0][1] = 1.2f; s_gripPos[0][2] = -0.5f;
            s_gripPos[1][0] =  0.25f; s_gripPos[1][1] = 1.2f; s_gripPos[1][2] = -0.5f;
            vr_mr_spectator_board_place(a);
            vr_mr_diorama_base(t0, nullptr);
            vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
            s_gripPos[0][0] += 0.20f; s_gripPos[1][0] += 0.20f;
            vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
            vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
            vr_mr_spectator_board_place(b);
            vr_mr_diorama_base(t1, nullptr);
            check(t1[0] - t0[0] > 0.1f && std::fabs((b[0] - a[0]) - (t1[0] - t0[0])) < 0.005f && std::fabs(b[2] - a[2]) < 0.005f,
                  "both grips move the table, and the board placed by it moves with it");
            s_gripPos[0][0] = -0.25f; s_gripPos[1][0] = 0.25f;
            vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
            s_gripPos[0][0] -= 0.20f; s_gripPos[1][0] -= 0.20f;
            vr_mr_grab(1, 0.0f, 0.0f, 0.016f);
            vr_mr_grab(0, 0.0f, 0.0f, 0.016f);
        }
        updateHeadAt(0.0f, 1.6f, 0.0f);
        aim(top2, dir);
        vr_mr_spectator_board_hold(1, head, dir, 1);
        vr_mr_spectator_board_hide();
        check(vr_mr_spectator_board_held() == -1 && !vr_mr_spectator_board_hit(head, dir, at, &t), "no board: nothing to hold or point at");
        vr_mr_spectator_board_hold(1, head, dir, 0);
        VrMrSpectatorBoardPlaced = 0;
    }
    vr_mr_spectator_board_hide();
    vr_mr_spectator_board_tips("X");
    check(vr_mr_spectator_board_tip_count() == 0, "no board, no lines on it");
    vr_mr_spectator_diorama(0, 0);
    vr_mr_spectator_session(0);
}

int main() {
    test_gating_and_backends();
    test_window_scrapped();
    test_house_round();
    test_diorama_camera_and_cutaway();
    test_scene_surfaces();
    test_diorama_reachable();
    test_pluck_room_diorama();
    test_room_mesh();
    test_table_snap();
    test_palm();
    test_table_turn();
    test_flat_play();
    test_spectator_read_only_and_overview();
    test_spectator_any_screen();
    test_spectator_board();
    std::printf("PASS: Mixed Reality (Quest 3 gating, Diorama, the Window scrapped, Space Setup surfaces, the room mesh, the table snap, the palm, the pluck (no AI of the room's own), Spectator Read-Only & Overview, a spectator's Diorama on any screen)\n");
    return 0;
}
