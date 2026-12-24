/*
 * Mixed Reality (MR) mode implementation for GoldenEye VR.
 *
 * Handles:
 *  - Quest 3 / 3S capability gating + future-proof passthrough backend abstraction
 *  - Tabletop Diorama (miniature stereo world camera, cutaway bounding box,
 *    indoor roof slice, camera-to-Bond occlusion cutaway, and glowing tabletop rim)
 *  - Two-grip grab, move, resize, and rotate for the Diorama
 *
 * The Window mode (a portal in your room) was scrapped on 2026-12-01 (owner: nauseating,
 * "Stereo VR with a permanent vignette"); a saved Window opens as Stereo VR (vr_mr_mode).
 */

#include "vr_mr.h"
#include "gevr_settings.h"

/* A flat game (PC flat, a phone, the browser, Apple TV) has the Diorama for its
 * spectators (docs/spectator.md) but none of its headset drawing: no GL here. */
#if defined(GEVR_FLAT) && !defined(GEVR_MR_NO_GL)
#define GEVR_MR_NO_GL 1
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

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
/* a GL without GL_OVR_multiview2 draws each eye in its own pass: the Diorama's two-view shader
 * and draws go through the emulation as the game's do (report f9350c94, 2026-12-07) */
#include "../fast3d/gevr_mv_emu.h"
#else
#define MR_LOGI(...) ((void)0)
#define MR_LOGE(...) ((void)0)
#endif

/* Headset & game state queries */
extern "C" {
extern int vr_passthrough_supported(void);
extern int vr_fb_passthrough_live(void); /* vr_openxr.cpp: Meta's layer, live */
extern int vr_headset_class(void); /* gevr_settings.h: GEVR_HMD_* */
extern int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]);
extern int g_gevrStereo;
extern int VrPlayMode;
extern int VrThirdPerson;
extern int VrScreenPassthrough;
extern int VrLeftHandedMode;   /* vr_settings.h: the physical controllers swap roles */
extern int VrSwapJoysticks;    /* vr_settings.h: the sticks swap hands */
}

static constexpr float MR_PI = 3.14159265358979323846f;
static constexpr float MR_UNITS_PER_METRE = 100.0f;

/* Diorama vertical cutaway heights above Bond's floor (world units) */
static constexpr float MR_INDOOR_ROOF_SLICE_UNITS  = 255.0f; /* ~2.55 m: cleanly slices indoor ceilings */
static constexpr float MR_OUTDOOR_TOP_UNITS        = 3500.0f; /* outdoor scenery stays full height; sightline dissolves foreground */
static constexpr float MR_DIORAMA_BELOW_FLOOR      = 140.0f;

/* Always use double atan2: src/game/math_atan2f.c replaces atan2f with N64 0..2pi. */
static inline float mr_atan2(float y, float x) {
    return (float)std::atan2((double)y, (double)x);
}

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
float VrMrDioramaScale      = 30.0f;
float VrMrDioramaRadius     = 1.15f;
int   VrMrDioramaRoofCut    = 1;
float VrMrDioramaRoofHeight = 2.5f;
int   VrFlatDiorama         = 0;       /* play in the Diorama on a flat screen (bondview2.c) */
float VrFlatDioramaZoom     = FLAT_DIORAMA_ZOOM_DEFAULT;   /* its scale, 1 to this */
float VrFlatDioramaTilt     = FLAT_DIORAMA_TILT_DEFAULT;   /* how far down it looks, degrees */
int   VrMrSpectatorCleanHud = 0;
/* the spectator's board where they put it: its top middle from the table's middle, in the
 * table's own turn (metres); 0 placed = beside the table as the head sees it */
int   VrMrSpectatorBoardPlaced = 0;
float VrMrSpectatorBoard[3] = { 0.0f, 0.0f, 0.0f };
int   VrMrDioramaAimLine = 1;      /* owner, 2026-12-01: a faint line shows the aim and the fire path */
static bool  s_aimLineOn = false;
static float s_aimLine[2][3];

/* ============================================================================
 * Runtime MR State
 * ============================================================================ */
static int   s_alphaBlendSupported = 0;
static int   s_mrBlockedMp         = 0; /* 1 while in online or splitscreen multiplayer (non-spectator) */
static int   s_mrReadOnly          = 0; /* 1 online: the level's own figures stay in the game, a pluck takes a copy */
static int   s_specStereo          = 0; /* a spectator's Diorama in the headset (vr_mr_spectator_diorama) */
static int   s_specFlat            = 0; /* a spectator's Diorama on a flat screen */
static int   s_flatPlay            = 0; /* a player's Diorama on a flat screen (vr_mr_flat_play) */
static int   s_specEyes            = 0; /* a spectator in a player's eyes: no Diorama at all */
/* A spectator's roofs (owner, 2026-12-02: the headset's spectator Diorama should look
 * like the browser's, "just cut off ceilings so it's easy to see everything"): every
 * ceiling cut at the arena's floor plus the default height, whatever the viewer's own
 * Diorama roofs are (the Quest that watched had View at 6.6 m, so roofs stayed on).
 * The two-grip roof controls change these while watching, for that match only. */
static int   s_specRoofCut         = 1;
static float s_specRoofHeight      = 2.5f;
/* A spectator's table size and width (review, 2026-12-02): the arena's framing, the
 * sticks and the stage fit changed the viewer's own MrDioramaScale/MrDioramaRadius,
 * which the ini (and the cloud sync) then kept for their next solo Diorama. A watch
 * starts from the viewer's own and changes only these copies (vr_mr_spectator_session),
 * kept through trips into a player's eyes. */
static int   s_specSession         = 0;
static float s_specScale           = 30.0f;
static float s_specRadius          = 1.15f;
/* A player's on a flat screen: its own zoom (VrFlatDioramaZoom), a table as wide as the picture
 * seen from FLAT_PLAY_DIST_M, and the Dollhouse roofs (nobody leans round them here) */
#define FLAT_PLAY_DIST_M 1.0f
static int   s_flatRoofCut         = 1;
static float s_flatRoofHeight      = 2.5f;
static float s_flatRadius          = 2.0f;
static inline int &mr_roof_cut(void) { return s_specSession ? s_specRoofCut : s_flatPlay ? s_flatRoofCut : VrMrDioramaRoofCut; }
static inline float &mr_roof_height(void) { return s_specSession ? s_specRoofHeight : s_flatPlay ? s_flatRoofHeight : VrMrDioramaRoofHeight; }
/* A ceiling low over Bond, metres over his floor (vr_mr_diorama_set_ceiling; none: high): the cut
 * goes under it, or a vent's own roof hid him (Facility's start, 2026-12-22) */
#define MR_NO_CEILING 99.0f
static float s_dioCeiling          = MR_NO_CEILING;
static int   s_dioSpecOverview     = 0;   /* the whole arena framed, not Bond */
static inline float mr_roof_cut_height(void) { return std::fmin(mr_roof_height(), std::fmax(s_dioCeiling - 0.08f, 0.5f)); }
static inline float &mr_scale(void) { return s_specSession ? s_specScale : s_flatPlay ? VrFlatDioramaZoom : VrMrDioramaScale; }
static inline float &mr_radius(void) { return s_specSession ? s_specRadius : s_flatPlay ? s_flatRadius : VrMrDioramaRadius; }
/* A headset spectator's pointer (gevr_spectator.c gevrSpecVrHands): per hand 0 off,
 * 1 pointing at nothing or the board, 4 at the arena's floor; from the hand to where it ends */
static int   s_specPtrMode[2];
/* the names over the figures (vr_mr_spectator_tag_add): this frame's, drawn in vr_mr_end_eye_pass */
struct MrSpecTag {
    float at[3];        /* the panel's foot, play space */
    char  name[28];
    char  stats[28];    /* a second, smaller line ("" none) */
    int   style;        /* VR_MR_TAG_* */
    int   team;         /* 0 red, 1 blue, -1 none: the plain panel's edge */
    float health, armour;   /* 0..1, bars along the foot; health < 0 none */
};
static MrSpecTag s_specTags[8];
static int   s_specTagCount;
/* the standings beside the table (vr_mr_spectator_board_*): the browser's scoreboard */
struct MrSpecBoardRow { char name[20]; int kills, losses, points, style, team; float health, armour; };
static MrSpecBoardRow s_specBoard[8];
static int   s_specBoardRows = -1;   /* -1: no board */
static char  s_specBoardTitle[24], s_specBoardClock[16], s_specBoardFloor[16];
/* the view's controls under the standings (vr_mr_spectator_board_tips): the table's one HUD */
static char  s_specBoardTips[16][48];
static int   s_specBoardTipCount;
/*
 * The figures out of the table (owner, 2026-12-21), one way for every player: a figure plucked
 * solo, online or by a spectator is in one of these slots. Slots 0 and 1 are the hands': held
 * at the pinch, or standing on that hand's open palm. Slots 2 on are let go (toys): free, or
 * standing where he was put down. Held or free he is the game's own ragdoll (gevr_ragdoll.c,
 * through gevr_house_figures.c), at life size in the figures' house: he hangs by his collar
 * from the pinch, and let go he falls, tumbles and lies where he lands until a hand picks him
 * up again or he gets up by himself (gevr_ragdoll_rise.c) (owner: "ragdoll while plucked with grip but if placed on other hand or surface
 * gently, they stand up and play animations like normal. if they get dropped then they go
 * ragdoll"). Standing on a palm he plays as the game plays him (chr.c gevrMrCopyHeldRender);
 * on his feet in the room he is a room actor, his own chr on the game's AI there (step 7).
 * Solo the figure is the level's own, out of it while he is here (vr_mr_room_is_plucked);
 * online and spectating the pluck takes a copy with a character of his own on this machine
 * alone (gevr_toys.c), and all the rest is the same (owner, 2026-12-22: "it should just work
 * just like solo").
 */
static_assert(VR_MR_COPY_SLOTS == 6, "the slots' initialisers below");
static int   s_copyEntity[VR_MR_COPY_SLOTS] = { -1, -1, -1, -1, -1, -1 };
static float s_copyQuat[VR_MR_COPY_SLOTS][4];   /* standing: upright facing s_figYaw; else his body's */
static float s_copyFeet[VR_MR_COPY_SLOTS][3];
static float s_copyAge[VR_MR_COPY_SLOTS];
static unsigned s_copySeq[VR_MR_COPY_SLOTS], s_copySeqNext;   /* when each toy was let go: the oldest goes first */
static int   s_figStand[VR_MR_COPY_SLOTS];      /* standing: a hand's slot on its palm, a toy's where put down */
/* getting up, and on what: his body's own animation, standing for everything else here */
enum { MR_RISE_NONE = 0, MR_RISE_PALM, MR_RISE_ROOM, MR_RISE_LEVEL, MR_RISE_AWAY };
static int   s_figRise[VR_MR_COPY_SLOTS];
static float s_figYaw[VR_MR_COPY_SLOTS];        /* his heading (mr_quat_from_yaw's) */
static float s_figPalmYawRel[2];                /* on a palm: his heading against the hand's */
static float s_figHoldYawRel[2];                /* held: his heading against the hand's, from the hold's start */
static int   s_figHoldEntity[2] = { -1, -1 };   /* whose hold that is: a new hold measures afresh */
/* his body as the game's ragdoll last reported it (vr_mr_figure_body): his head and his up */
static int   s_figBody[VR_MR_COPY_SLOTS];
static float s_figHead[VR_MR_COPY_SLOTS][3];
static float s_figUp[VR_MR_COPY_SLOTS][3];
static int   s_figStill[VR_MR_COPY_SLOTS];
static int   s_figFresh[VR_MR_COPY_SLOTS];   /* plucked anew: a new body, not the old one's */
#define VR_MR_TOY_FIRST    2
/* a toy lying still this long gets up again (owner, 2026-12-22: "unless they're dead, they will
 * eventually get back up", after 2026-12-21's "have them fade out"). Still within VR_MR_TOY_STRAY_M of
 * where he lay, in the room or on the table's map: a body asleep wakes and settles again each
 * time the map moves or something steps by it (headset log, 2026-12-22: 17 times in three
 * minutes, the same spot), and a map sliding with Bond carries him along */
#define VR_MR_TOY_REST_S   1.5f
#define VR_MR_TOY_STRAY_M  0.05f
#define VR_MR_TOY_PALM_M   0.10f   /* this near an open palm he lies in the hand: he gets up on it */
static float s_toyRest[VR_MR_COPY_SLOTS];        /* seconds he has lain still */
static float s_toyRoomAt[VR_MR_COPY_SLOTS][6];   /* where: his feet and head in the room, */
static float s_toyLevelAt[VR_MR_COPY_SLOTS][6];  /* and on the table, in the level */
#define VR_MR_TOY_CATCH_M  0.10f   /* a closing hand's pinch this near his body catches him */
#define VR_MR_TOY_CATCH_S  0.35f   /* ...this soon after the grip closed */
#define VR_MR_PLACE_MPS    0.6f    /* put down: the hand slower than this as it lets go, */
#define VR_MR_PLACE_UP     0.8f    /* him upright (his up within 37 degrees of the vertical), */
#define VR_MR_PLACE_GAP_M  0.04f   /* and his feet this near what is under them */
#define VR_MR_RISE_GAP_M   0.12f   /* a body lying: his lowest this near it (the scan's mesh and its boxes differ) */
static float s_gripSqueezeAge[2] = { 1.0f, 1.0f };   /* seconds since each grip last closed */
/* each plucked figure's drawn height against a 30 cm Bond's (1), by entity id: chr.c measures
 * his posed model as it draws him (gevrMrLiveCopyRender). Jaws is taller, Oddjob shorter:
 * their collars, the pinch, sit higher or lower on them. */
static int   s_tallId[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static float s_tallVal[8];
static int   s_tallNext;
static float mr_copy_tall(int id) {
    for (int i = 0; i < 8; i++) if (s_tallId[i] == id && id >= 0) return s_tallVal[i];
    return 1.0f;
}
extern "C" void vr_mr_copy_set_tall(int entityId, float ratio) {
    if (entityId < 0 || !(ratio > 0.5f && ratio < 1.8f)) return;
    for (int i = 0; i < 8; i++) {
        if (s_tallId[i] != entityId) continue;
        /* his tallest pose at once, a crouch only slowly: the collar keeps its place */
        s_tallVal[i] = ratio > s_tallVal[i] ? ratio : s_tallVal[i] + (ratio - s_tallVal[i]) * 0.01f;
        return;
    }
    s_tallId[s_tallNext] = entityId;
    s_tallVal[s_tallNext] = ratio;
    MR_LOGI("mr_room: figure %d drawn %.2f of Bond's height: pinched at his collar", entityId, ratio);
    s_tallNext = (s_tallNext + 1) % 8;
}
#define MR_COPY_H(slot) (VR_MR_HELD_FIGURE_M * mr_copy_tall(s_copyEntity[slot]))
static bool mr_copy_any(void) {
    for (int i = 0; i < VR_MR_COPY_SLOTS; i++) if (s_copyEntity[i] >= 0) return true;
    return false;
}
static float s_specPtrA[2][3], s_specPtrB[2][3];

/* Live head pose in OpenXR play space (metres, +Y up, -Z forward) */
static bool  s_headValid = false;
static float s_headPos[3]  = { 0.0f, 1.5f, 0.0f };
static float s_headQuat[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static bool  s_camHeadValid = false;
static float s_camHeadPos[3]  = { 0.0f, 1.5f, 0.0f };
static float s_camHeadQuat[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

/* Tabletop Diorama state in OpenXR play space + GoldenEye world */
static bool  s_dioPlaced      = false;
static float s_dioPos[3]      = { 0.0f, 1.05f, -0.75f };
static float s_dioYaw         = 0.0f; /* tabletop yaw in play space (radians) */
static float s_dioFocus[3]    = { 0.0f, 0.0f, 0.0f };
static float s_dioLastBond[3] = { 0.0f, 0.0f, 0.0f };
/* where the focus is from Bond, in metres on the table's axes: his place on the table
 * (vr_mr_diorama_set_focus), and the zoom and radius it was last framed at */
/* his usual place, this much of the radius behind the middle, and by a stage's edge no further
 * than so much from it; a flat screen's picture is smaller than its table: always near its middle */
static inline float mr_bias(void) { return s_flatPlay ? 0.06f : 0.35f; }
static inline float mr_keep(void) { return s_flatPlay ? 0.06f : 0.72f; }
static float s_dioPlaceR = 0.0f, s_dioPlaceB = 0.0f, s_dioPlaceScale = 1.0f, s_dioPlaceRad = 1.0f;
static bool  s_dioPlaceSet    = false;
static float s_dioFloorY      = 0.0f;
static bool  s_dioFocusValid  = false;
static int   s_dioIndoor      = 0;
static float s_dioWorldYaw    = 0.0f; /* fixed stage world yaw (captured on spawn/recenter) */
static bool  s_dioStageYawSet = false;
static float s_dioUserYaw     = 0.0f; /* extra tabletop spin from grab */
static bool  s_dioStageBoundsValid = false;
static float s_dioStageMinX = 0.0f, s_dioStageMaxX = 0.0f;
static float s_dioStageMinZ = 0.0f, s_dioStageMaxZ = 0.0f;
static bool  s_dioSpecAutoFitDone = false;
static float s_dioSpecPanX        = 0.0f;
static float s_dioSpecPanZ        = 0.0f;
static float s_dioSpecFitScale    = 0.0f;   /* the scale the whole stage fitted the table at */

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
    /* Meta's layer itself: vr_passthrough_supported asks this function back */
    if (vr_fb_passthrough_live()) {
        return GEVR_MR_BACKEND_FB_PASSTHROUGH;
    }
    if (s_alphaBlendSupported) {
        return GEVR_MR_BACKEND_ALPHA_BLEND;
    }
    return GEVR_MR_BACKEND_NONE;
#endif
}

extern "C" int vr_mr_supported(void) {
    /* The Diorama is a pure stereo view mode: it works on every VR
     * headset (over live passthrough when VrScreenPassthrough is on and the
     * headset supports it, or floating in a clean black void otherwise). */
    return 1;
}

extern "C" const char *vr_mr_blocked_reason(void) {
    return nullptr;
}

extern "C" int vr_mr_mode(void) {
    if (s_specStereo || s_specFlat) return GEVR_MR_DIORAMA;
    /* a spectator in a player's eyes sees what they see, never the viewer's own
     * Diorama round them (vr_mr_spectator_eyes) */
    if (s_specEyes) return GEVR_MR_OFF;
    if (s_flatPlay) return GEVR_MR_DIORAMA;
    /* Never where online players fight each other: the dollhouse's X-ray of
     * ceilings and walls is an edge in PvP. Since 2026-12-21 online co-op and Horde have it
     * (owner), as solo does; never a split screen (one table cannot stand for
     * several views). input.c decides; the saved preference stays intact. */
    if (s_mrBlockedMp != 0) return GEVR_MR_OFF;
    if (VrPlayMode == 0) return GEVR_MR_OFF;
    /* the Diorama only: a saved Window (scrapped 2026-12-01) plays as Stereo VR */
    return VrMixedReality == GEVR_MR_DIORAMA ? GEVR_MR_DIORAMA : GEVR_MR_OFF;
}

extern "C" int vr_mr_active(void) {
    return ((g_gevrStereo != 0 || s_specFlat || s_flatPlay) && vr_mr_mode() != GEVR_MR_OFF) ? 1 : 0;
}

/* "Your House" (docs/house-mixed-reality.md): a Horde round in the scanned home is
 * played over the real room, whatever the Diorama and Passthrough rows say */
extern "C" int gevrHouseRoundLive(void);   /* gevr_house_level.c */
extern "C" int gevrHouseLevelLoaded(void);  /* the house went into this level (--house too) */
extern "C" void gevrHouseLevelFromPlay(const float play[3], float house[3]);
/* ...and only where the headset has passthrough: a stereo guest without it (PC VR) draws the
 * house plain and opaque with the sky, as a flat screen does, not guards in a black void
 * (review, 2026-12-05) */
/* this headset's own house round over passthrough: not while its player watches (owner, 2026-12-09:
 * the Quest host watching its house's run), when it is a spectator's Diorama and eyes as anywhere,
 * the house drawn plain as a screen without passthrough has it (gevr_house_setup.c) */
extern "C" int gevrLocalWatches(void);
static int mr_house_round(void) { return g_gevrStereo != 0 && gevrHouseRoundLive() && vr_passthrough_supported() && !gevrLocalWatches(); }

extern "C" int vr_mr_wants_passthrough(void) {
    if (mr_house_round()) return 1;
    /* Respect the user's Passthrough toggle (VrScreenPassthrough): when on,
     * keep passthrough live in the Diorama and on pause panels; when off,
     * render over a clean black void. */
    return ((VrPlayMode != 0 || s_specStereo) && !s_specFlat && !s_flatPlay && vr_mr_mode() != GEVR_MR_OFF && VrScreenPassthrough != 0) ? 1 : 0;
}

extern "C" int vr_mr_house_round(void) { return mr_house_round(); }

extern "C" int vr_mr_needs_transparent_eye(void) {
    return vr_mr_active() || mr_house_round();
}

extern "C" int vr_mr_skip_sky(void) {
    return vr_mr_diorama_active() || mr_house_round();
}

/* The scanned walls, floors and furniture cut guards behind them (gevr_house_setup.c
 * gevrHouseOccludeDraw): in a house round over passthrough, or on a PC test build with
 * GEVR_HOUSE_HOLES set, where the cut shows as the clear colour */
extern "C" int vr_mr_house_holes(void) {
    static int s_forced = -1;
    if (s_forced < 0) s_forced = getenv("GEVR_HOUSE_HOLES") != nullptr;
    return mr_house_round() || (s_forced && gevrHouseLevelLoaded());
}

extern "C" int vr_mr_diorama_active(void) {
    return (vr_mr_active() && vr_mr_mode() == GEVR_MR_DIORAMA) ? 1 : 0;
}

/* the Diorama a player plays in, a headset's or a flat screen's: Bond on the table steered by the
 * twin stick, his shots from his gun. Not a flat screen's spectator's, who only looks on */
extern "C" int vr_mr_diorama_playing(void) {
    return (g_gevrStereo != 0 || s_flatPlay) && vr_mr_diorama_active() ? 1 : 0;
}

extern "C" int vr_mr_suppress_head_walk(void) {
    return vr_mr_diorama_active();
}

extern "C" int vr_mr_wants_third_person(void) {
    /* The Diorama is always seen from outside (Bond on the table, ready to pluck) */
    return vr_mr_diorama_active();
}

/* ============================================================================
 * Placement & Two-Grip Grab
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

/* The Diorama on a table (docs/mixed-reality.md "The Diorama snaps onto a table") */
static bool     mr_table_at(float x, float z, float maxY, float &outY);
static void     mr_queue_haptic(int hand, float amp, float dur);
static bool     s_dioOnTable    = false;   /* seated on a table top: the base ring shows */
static bool     s_dioAutoPlaced = false;   /* placed by us, not moved since: a late scene re-places it */
static unsigned s_dioSceneVer   = 0u;
static bool     s_dioSnapValid  = false;   /* while it moves: a table top close under it */
static float    s_dioSnapY      = 0.0f;
static bool     s_dioSliding    = false;   /* one hand on the base ring slides it along the table */
static int      s_dioSlideHand  = 0;       /* the hand doing it */
static float    s_dioSlideLast[3] = {};
static constexpr float MR_DIO_SNAP_RANGE = 0.30f;   /* a table this close under (or over) it takes it */

/* the base ring: under Bond, its size from the Diorama's */
static float mr_base_ring_radius(void) {
    const float r = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    return mr_clamp(r * 0.5f, 0.15f, 0.45f);
}

/* how near the off hand is to the base ring: 1 on it (where a grip slides it), fading
 * to 0 at 20 cm; 0 when the Diorama is not on a table */
static float mr_base_ring_nearness(void) {
    float gp[3], gq[4];
    if (!s_dioOnTable || !s_dioPlaced || !gevrVrGripPosePlay(0, gp, gq)) return 0.0f;
    const float rx = gp[0] - s_dioPos[0], rz = gp[2] - s_dioPos[2];
    const float off = std::fabs(std::sqrt(rx * rx + rz * rz) - mr_base_ring_radius());
    const float dy = gp[1] - s_dioPos[1];
    const float d = std::sqrt(off * off + (dy > 0.03f ? (dy - 0.03f) * (dy - 0.03f) : 0.0f));
    if (d <= 0.08f) return 1.0f;
    return d >= 0.20f ? 0.0f : 1.0f - (d - 0.08f) / 0.12f;
}

extern "C" float vr_mr_base_ring_nearness(void) { return mr_base_ring_nearness(); }

/* while the Diorama moves: is there a table to set it on? */
static void mr_dio_find_snap(void) {
    float ty;
    s_dioSnapValid = mr_table_at(s_dioPos[0], s_dioPos[2], s_dioPos[1] + MR_DIO_SNAP_RANGE, ty)
                  && s_dioPos[1] - ty <= MR_DIO_SNAP_RANGE;
    if (s_dioSnapValid) s_dioSnapY = ty;
}

/* let go: onto the table under it, or left where it is */
static void mr_dio_settle(void) {
    if (s_dioSnapValid) {
        s_dioPos[1] = s_dioSnapY;
        s_dioOnTable = true;
        mr_queue_haptic(0, 0.35f, 0.04f);
        mr_queue_haptic(1, 0.35f, 0.04f);
        MR_LOGI("diorama set on a table at y=%.2f", s_dioSnapY);
    } else {
        s_dioOnTable = false;
    }
    s_dioSnapValid = false;
}

static void mr_place_diorama(void) {
    float fx, fz;
    mr_head_forward_xz(fx, fz);
    const float radM = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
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

    /* the nearest table top in front of you, if the room has one: along the view, the
     * first stretch of one flat top below your eyes; the usual distance if it reaches */
    s_dioOnTable = false;
    {
        const float maxTop = s_headPos[1] - 0.30f;
        float firstD = -1.0f, lastD = -1.0f, topY = 0.0f;
        for (int k = 0; k <= 24; k++) {
            const float d = 0.40f + 0.05f * (float)k;
            float y;
            const bool hit = mr_table_at(s_headPos[0] + fx * d, s_headPos[2] + fz * d, maxTop, y);
            if (hit && firstD < 0.0f) { firstD = lastD = d; topY = y; }
            else if (hit && std::fabs(y - topY) < 0.03f) lastD = d;
            else if (firstD >= 0.0f) break;
        }
        if (firstD >= 0.0f) {
            const float d = mr_clamp(dist, firstD, lastD);
            s_dioPos[0] = s_headPos[0] + fx * d;
            s_dioPos[1] = topY;
            s_dioPos[2] = s_headPos[2] + fz * d;
            s_dioOnTable = true;
        }
    }
    s_dioAutoPlaced = true;
    s_dioSceneVer = vr_mr_scene_version();
    s_dioSnapValid = false;
    s_dioSliding = false;
    s_dioPlaced = true;
    MR_LOGI("diorama placed at (%.2f, %.2f, %.2f)%s scale=1:%.0f r=%.2f m",
            s_dioPos[0], s_dioPos[1], s_dioPos[2], s_dioOnTable ? " on a table" : "",
            VrMrDioramaScale, VrMrDioramaRadius);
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
        s_dioPlaced = false;
        return;
    }
    if (vr_mr_mode() == GEVR_MR_DIORAMA) {
        mr_place_diorama();
    }
}

/* ============================================================================
 * A spectator's Diorama (docs/spectator.md)
 *
 * Anyone watching a match starts at the Diorama, whatever their Play mode: in a
 * headset over the table (s_specStereo), on a flat screen (s_specFlat) seen by a
 * virtual head that orbits the table (vr_mr_flat_view). Both are set each frame by
 * the spectator's own code (port/src/gevr_spectator.c).
 * ============================================================================ */
static void mr_spectator_replace(void) {
    s_dioPlaced = false;
    s_dioStageYawSet = false;
    s_dioFocusValid = false;
    s_dioSpecAutoFitDone = false;
    s_dioUserYaw = 0.0f;
}

/* A watch begins (1) or ends (0) (gevr_spectator.c): the roofs cut as everywhere else
 * (see mr_roof_cut), the table's size and width the viewer's own to start with, and
 * the table placed and fitted again; at the end the viewer's own Diorama is again */
extern "C" void vr_mr_spectator_session(int on) {
    on = on ? 1 : 0;
    if (on == s_specSession) return;
    if (on) {
        s_specRoofCut = 1;
        s_specRoofHeight = 2.5f;
        s_specScale = mr_clamp(VrMrDioramaScale, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        s_specRadius = mr_clamp(VrMrDioramaRadius, VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    }
    s_specSession = on;
    mr_spectator_replace();
}

/* the size the table is drawn at: the watch's own while watching (gevr_spectator.c) */
extern "C" float *vr_mr_diorama_scale_ref(void) { return &mr_scale(); }
extern "C" float *vr_mr_diorama_radius_ref(void) { return &mr_radius(); }

static void mr_copy_drop_all(void);
static bool s_flatTable;   /* the table stands as a flat screen's player last had it (vr_mr_flat_play) */
extern "C" void vr_mr_spectator_diorama(int stereo, int flat) {
    const int st = stereo ? 1 : 0;
    const int fl = (flat && !st) ? 1 : 0;
    if (!st) { s_specPtrMode[0] = s_specPtrMode[1] = s_specTagCount = 0; s_specBoardRows = -1; mr_copy_drop_all(); }
    /* the headset's table and the flat one are placed differently: a switch between
     * them places and fits it again; a trip into a player's eyes (both off) and back
     * keeps the table as the spectator left it */
    if ((fl || st) && (s_specFlat || s_specStereo) && (fl != s_specFlat || st != s_specStereo))
        mr_spectator_replace();
    s_specStereo = st;
    s_specFlat = fl;
    if (st || fl) s_flatTable = false, s_flatPlay = 0;
}

/* A player's Diorama on a flat screen, on (1; 2 the first of a stage) or off (0) each frame (bondview2.c
 * gevrFlatDioramaFrame): the spectator's flat view of the table (vr_mr_flat_view), framed on Bond
 * as the headset's is */
extern "C" void vr_mr_flat_play(int on) {
    const bool anew = on > 1;
    on = on && !s_specFlat && !g_gevrStereo ? 1 : 0;
    s_flatPlay = on;
    if (anew || (on && !s_flatTable)) mr_spectator_replace();   /* not back from the watch: as it was left */
    if (on) s_flatTable = true;
    if (on) {
        VrFlatDioramaZoom = mr_clamp(VrFlatDioramaZoom, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        VrFlatDioramaTilt = mr_clamp(VrFlatDioramaTilt, FLAT_DIORAMA_TILT_MIN, FLAT_DIORAMA_TILT_MAX);
        vr_mr_flat_view(VrFlatDioramaTilt * (MR_PI / 180.0f), FLAT_PLAY_DIST_M);
    }
}

/* its table as it first is (a pad's two grips and B, as the headset's) */
extern "C" void vr_mr_flat_reset(void) {
    if (!s_flatPlay) return;
    vr_mr_reset_scene();
    VrFlatDioramaZoom = FLAT_DIORAMA_ZOOM_DEFAULT;
    VrFlatDioramaTilt = FLAT_DIORAMA_TILT_DEFAULT;
    s_flatRoofCut = 1;
    s_flatRoofHeight = 2.5f;
    mr_spectator_replace();
}

extern "C" int vr_mr_flat_diorama_active(void) { return s_specFlat || s_flatPlay; }

/* a permanent spectator in a player's eyes (gevr_spectator.c, each frame) */
extern "C" void vr_mr_spectator_eyes(int on) { s_specEyes = on ? 1 : 0; }

/* the Dollhouse cut's height in game metres, the spectator's own while watching
 * (bondview2.c hands it to the shaders) */
extern "C" float vr_mr_diorama_roof_height(void) { return mr_roof_cut_height(); }
/* each frame before the camera (bondview2.c): the ceiling just over Bond, 0 for none so low; eased,
 * so the walls' tops do not jump as he passes under one */
extern "C" void vr_mr_diorama_set_ceiling(float metresOverFloor) {
    const float want = metresOverFloor > 0.0f && s_dioSpecOverview == 0 ? metresOverFloor : MR_NO_CEILING;
    const float now = std::fmin(s_dioCeiling, mr_roof_height() + 0.08f), to = std::fmin(want, mr_roof_height() + 0.08f);
    s_dioCeiling = std::fabs(to - now) < 0.01f ? want : now + (to - now) * 0.2f;
}

/* a spectator's laser where no figure is pointed at (gevr_spectator.c): 1 to its board, 4 to the
 * arena's floor with a dot. A figure pointed at has the one pluck's ring and ray, as anyone's. */
extern "C" void vr_mr_spectator_pointer(int hand, int mode, const float from[3], const float to[3]) {
    if (hand < 0 || hand > 1) return;
    s_specPtrMode[hand] = (s_specStereo && (mode == 1 || mode == 4) && from && to) ? mode : 0;
    if (!s_specPtrMode[hand]) return;
    for (int i = 0; i < 3; i++) { s_specPtrA[hand][i] = from[i]; s_specPtrB[hand][i] = to[i]; }
}

/* The names over the figures' heads (owner, 2026-12-02: "a little panel that shows their
 * name... above their head", not a HUD line that moves the rest; then "its nice seeing
 * the player names all the time", as the browser's): each frame cleared, then one per
 * player, a dark panel facing the head, its foot at `at` (play space). The one pointed at
 * or followed carries their stats on a second line. */
extern "C" void vr_mr_spectator_tags_clear(void) {
    /* a player's held copies keep their panels (vr_mr_copy_tags_begin): the spectator's hands
     * run idle each input frame and cleared them between ticks, a flicker (owner, 2026-12-21) */
    if (!s_specStereo && mr_copy_any()) return;
    s_specTagCount = 0;
}
extern "C" void vr_mr_spectator_tag_add(const float at[3], const char *name, const char *stats, int style, int team,
                                        float health, float armour) {
    if ((!s_specStereo && !mr_copy_any()) || !at || !name || !name[0] || s_specTagCount >= (int)(sizeof(s_specTags) / sizeof(s_specTags[0]))) return;
    MrSpecTag &t = s_specTags[s_specTagCount++];
    for (int i = 0; i < 3; i++) t.at[i] = at[i];
    snprintf(t.name, sizeof(t.name), "%s", name);
    snprintf(t.stats, sizeof(t.stats), "%s", stats ? stats : "");
    t.style = style;
    t.team = team;
    t.health = health;
    t.armour = armour;
}
extern "C" int vr_mr_spectator_tag_count(void) { return s_specTagCount; }

/* The standings on a board of their own beside the table, as the browser's scoreboard
 * (owner, 2026-12-02: "i really like the UI of the web spectator mode can we use the
 * same for in vr"). On the headset's HUD panel they ran under its lines and covered the
 * toast below with eight players, and showed only six. Each frame: hidden, or a title
 * and then the rows best first. */
extern "C" void vr_mr_spectator_board_hide(void) { s_specBoardRows = -1; }
extern "C" void vr_mr_spectator_board_title(const char *title, const char *clock) {
    if (!s_specStereo) { s_specBoardRows = -1; return; }
    snprintf(s_specBoardTitle, sizeof(s_specBoardTitle), "%s", title ? title : "");
    snprintf(s_specBoardClock, sizeof(s_specBoardClock), "%s", clock ? clock : "");
    s_specBoardFloor[0] = 0;
    s_specBoardTipCount = 0;
    s_specBoardRows = 0;
}
extern "C" void vr_mr_spectator_board_row(const char *name, int kills, int losses, int points, int style, int team,
                                          float health, float armour) {
    if (s_specBoardRows < 0 || s_specBoardRows >= (int)(sizeof(s_specBoard) / sizeof(s_specBoard[0]))) return;
    MrSpecBoardRow &r = s_specBoard[s_specBoardRows++];
    snprintf(r.name, sizeof(r.name), "%s", name ? name : "");
    r.kills = kills; r.losses = losses; r.points = points; r.style = style; r.team = team;
    r.health = health; r.armour = armour;
}
extern "C" void vr_mr_spectator_board_floor(const char *floor) {
    if (s_specBoardRows < 0) return;
    snprintf(s_specBoardFloor, sizeof(s_specBoardFloor), "%s", floor ? floor : "");
}
/* the controls of the view, a line each, under the rows and the floor's line (owner,
 * 2026-12-10: "we also seem to have two fighting hud styles going on... the grey with yellow
 * accent should be the standard and the green text hud should be moved into it") */
extern "C" void vr_mr_spectator_board_tips(const char *text) {
    s_specBoardTipCount = 0;
    if (s_specBoardRows < 0 || !text) return;
    const int maxLines = (int)(sizeof(s_specBoardTips) / sizeof(s_specBoardTips[0]));
    while (*text && s_specBoardTipCount < maxLines) {
        const char *nl = strchr(text, '\n');
        const int n = nl ? (int)(nl - text) : (int)strlen(text);
        snprintf(s_specBoardTips[s_specBoardTipCount++], sizeof(s_specBoardTips[0]), "%.*s", n, text);
        text += nl ? n + 1 : n;
    }
}
extern "C" int vr_mr_spectator_board_tip_count(void) { return s_specBoardRows < 0 ? 0 : s_specBoardTipCount; }
extern "C" const char *vr_mr_spectator_board_tip(int i) {
    return s_specBoardRows >= 0 && i >= 0 && i < s_specBoardTipCount ? s_specBoardTips[i] : "";
}
extern "C" int vr_mr_spectator_board_rows(void) { return s_specBoardRows; }

/* a plane facing the head from c, upright: rt, up and toward the head; tl its distance */
static bool mr_face_head(const float c[3], float rt[3], float up[3], float toH[3], float *tl) {
    for (int i = 0; i < 3; i++) toH[i] = s_headPos[i] - c[i];
    *tl = std::sqrt(toH[0] * toH[0] + toH[1] * toH[1] + toH[2] * toH[2]);
    if (*tl < 1e-3f) return false;
    for (int i = 0; i < 3; i++) toH[i] /= *tl;
    /* right: up x toward the head; up: toward x right */
    rt[0] = toH[2]; rt[1] = 0.0f; rt[2] = -toH[0];
    const float rl = std::sqrt(rt[0] * rt[0] + rt[2] * rt[2]);
    if (rl < 1e-3f) { rt[0] = 1.0f; rt[2] = 0.0f; } else { rt[0] /= rl; rt[2] /= rl; }
    up[0] = toH[1] * rt[2] - toH[2] * rt[1];
    up[1] = toH[2] * rt[0] - toH[0] * rt[2];
    up[2] = toH[0] * rt[1] - toH[1] * rt[0];
    return true;
}

/* where the board stands (vr_mr_spectator_board_*): to the right of the table as the head
 * sees it, a little below the eyes, facing the head; at most 40 degrees off the line to
 * the table's middle, so it is a glance aside, not a turn. Its top middle. */
static bool mr_board_place(float topMid[3], float *dist) {
    float f[3] = { s_dioPos[0] - s_headPos[0], 0.0f, s_dioPos[2] - s_headPos[2] };
    float d = std::sqrt(f[0] * f[0] + f[2] * f[2]);
    if (d < 0.05f) return false;
    f[0] /= d; f[2] /= d;
    const float r[3] = { -f[2], 0.0f, f[0] };
    const float R = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    const float D = std::max(0.6f, d);
    const float theta = std::min(std::atan2(R * 0.85f + 0.22f, D), 0.70f);
    const float reach = std::max(0.75f, std::min(D, 1.6f));
    for (int i = 0; i < 3; i++) topMid[i] = s_headPos[i] + (f[i] * std::cos(theta) + r[i] * std::sin(theta)) * reach;
    topMid[1] = s_headPos[1] - 0.06f;
    *dist = reach;
    return true;
}

/* The board where the spectator put it (owner, 2026-12-10: "you should also be able to grab
 * with a grip and move the hud panel around maybe since it could hinder users view of map at
 * times"): its top middle from the table's middle in the table's own turn (VrMrSpectatorBoard,
 * metres, kept in goldeneye-vr.ini), so it stays where it was put and goes with the table when
 * both grips move or turn it. Never on the head. */
static void mr_board_from_table(const float local[3], float out[3]) {
    const float c = std::cos(s_dioYaw), s = std::sin(s_dioYaw);
    out[0] = s_dioPos[0] + local[0] * c + local[2] * s;
    out[1] = s_dioPos[1] + local[1];
    out[2] = s_dioPos[2] - local[0] * s + local[2] * c;
}
static void mr_board_to_table(const float at[3], float local[3]) {
    const float c = std::cos(s_dioYaw), s = std::sin(s_dioYaw);
    const float d[3] = { at[0] - s_dioPos[0], at[1] - s_dioPos[1], at[2] - s_dioPos[2] };
    local[0] = d[0] * c - d[2] * s;
    local[1] = d[1];
    local[2] = d[0] * s + d[2] * c;
}

/* the board's plane this frame: its bottom-left o, its axes, the letter's pixel px, its size */
struct MrBoardFrame { float top[3], o[3], rt[3], up[3], toH[3], px, W, H, dist; };
static bool mr_board_frame(MrBoardFrame &f) {
    if (s_specBoardRows < 0 || !s_headValid) return false;
    if (VrMrSpectatorBoardPlaced) {
        mr_board_from_table(VrMrSpectatorBoard, f.top);
        const float d[3] = { f.top[0] - s_headPos[0], f.top[1] - s_headPos[1], f.top[2] - s_headPos[2] };
        f.dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    } else if (!mr_board_place(f.top, &f.dist)) {
        return false;
    }
    float tl;
    if (!mr_face_head(f.top, f.rt, f.up, f.toH, &tl)) return false;
    /* a letter about 1.4 cm tall a metre off */
    f.px = 0.0020f * (f.dist > 1.0f ? f.dist : 1.0f);
    const float px = f.px, cw = 6.0f * px, lh = 11.0f * px, pad = 2.5f * px;
    /* columns (mr_draw_spectator_board): rank 3, name 17, bars 6 and 4, K 4, D 5 */
    const float xP = pad + (3.0f + 17.0f + 6.0f + 4.0f + 4.0f + 5.0f) * cw;
    /* as wide as the columns, or the longest line of the controls under them */
    int tipCols = 0;
    for (int i = 0; i < s_specBoardTipCount; i++) tipCols = std::max(tipCols, (int)strlen(s_specBoardTips[i]));
    const float rows = (float)std::max(s_specBoardRows, 1);
    const float foot = s_specBoardFloor[0] ? 1.0f : 0.0f;   /* the floor line under the rows */
    /* the controls under a rule, half a line below the rows and the floor's line */
    const float tipsH = s_specBoardTipCount > 0 ? lh * ((float)s_specBoardTipCount + 0.5f) : 0.0f;
    f.W = std::max(xP + pad, (float)tipCols * cw + 2.0f * pad);
    f.H = pad * 2.0f + lh * (2.0f + rows + foot) + 2.0f * px + tipsH;
    for (int i = 0; i < 3; i++) f.o[i] = f.top[i] - f.rt[i] * (f.W * 0.5f) - f.up[i] * f.H;   /* bottom-left */
    return true;
}

/* where a hand's pointer (from, along dir: unit) meets the board, within a pointer's reach
 * (3 m): 1 with the point and how far along */
extern "C" int vr_mr_spectator_board_hit(const float from[3], const float dir[3], float at[3], float *t) {
    MrBoardFrame f;
    if (!from || !dir || !mr_board_frame(f)) return 0;
    const float dn = dir[0] * f.toH[0] + dir[1] * f.toH[1] + dir[2] * f.toH[2];
    if (dn > -1e-4f) return 0;   /* along it, or from behind */
    const float along = ((f.o[0] - from[0]) * f.toH[0] + (f.o[1] - from[1]) * f.toH[1] + (f.o[2] - from[2]) * f.toH[2]) / dn;
    if (along <= 0.0f || along > 3.0f) return 0;
    float p[3], q[3];
    for (int i = 0; i < 3; i++) { p[i] = from[i] + dir[i] * along; q[i] = p[i] - f.o[i]; }
    const float x = q[0] * f.rt[0] + q[1] * f.rt[1] + q[2] * f.rt[2];
    const float y = q[0] * f.up[0] + q[1] * f.up[1] + q[2] * f.up[2];
    const float m = 0.01f;   /* a centimetre round its edge */
    if (x < -m || x > f.W + m || y < -m || y > f.H + m) return 0;
    if (at) for (int i = 0; i < 3; i++) at[i] = p[i];
    if (t) *t = along;
    return 1;
}

/* A grip on the board takes it on the pointer, at the distance it was taken, where it was
 * taken; let go, it stays (vr_mr_board_from_table). hand -1 or grip 0 lets go. Returns 1
 * while that hand holds it. */
static int   s_specBoardHand = -1;
static float s_specBoardAlong, s_specBoardGrabOfs[3];
extern "C" int vr_mr_spectator_board_hold(int hand, const float from[3], const float dir[3], int grip) {
    if (hand < 0 || hand > 1 || !grip || !from || !dir || s_specBoardRows < 0) {
        if (hand < 0 || hand == s_specBoardHand || s_specBoardRows < 0) s_specBoardHand = -1;
        return 0;
    }
    if (s_specBoardHand >= 0 && s_specBoardHand != hand) return 0;   /* the other hand has it */
    if (s_specBoardHand < 0) {
        MrBoardFrame f;
        float at[3], along;
        if (!vr_mr_spectator_board_hit(from, dir, at, &along) || !mr_board_frame(f)) return 0;
        s_specBoardHand = hand;
        s_specBoardAlong = along;
        for (int i = 0; i < 3; i++) s_specBoardGrabOfs[i] = f.top[i] - at[i];
        return 1;
    }
    /* held: where the pointer now puts the grabbed point, kept 40 cm to 3 m from the head */
    float top[3];
    for (int i = 0; i < 3; i++) top[i] = from[i] + dir[i] * s_specBoardAlong + s_specBoardGrabOfs[i];
    if (s_headValid) {
        float d[3] = { top[0] - s_headPos[0], top[1] - s_headPos[1], top[2] - s_headPos[2] };
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float want = mr_clamp(len, 0.40f, 3.0f);
        if (len > 1e-3f && want != len)
            for (int i = 0; i < 3; i++) top[i] = s_headPos[i] + d[i] * (want / len);
    }
    mr_board_to_table(top, VrMrSpectatorBoard);
    for (int i = 0; i < 3; i++)   /* as the ini loads it, so a restart puts it back here */
        VrMrSpectatorBoard[i] = mr_clamp(VrMrSpectatorBoard[i], -VR_MR_SPECTATOR_BOARD_MAX, VR_MR_SPECTATOR_BOARD_MAX);
    VrMrSpectatorBoardPlaced = 1;
    return 1;
}
/* where the board's top middle stands now (play space), 0 with no board */
extern "C" int vr_mr_spectator_board_place(float top[3]) {
    MrBoardFrame f;
    if (!top || !mr_board_frame(f)) return 0;
    for (int i = 0; i < 3; i++) top[i] = f.top[i];
    return 1;
}
/* the hand holding the board, -1 none (input.c: both grips then are not the table's) */
extern "C" int vr_mr_spectator_board_held(void) { return s_specBoardRows >= 0 ? s_specBoardHand : -1; }

static inline void mr_quat_inv_rotate(const float q[4], const float v[3], float out[3]);

/*
 * The pinch (owner, 2026-12-21, after a mixed-reality pluck demo: "always pinch him... by the
 * index and thumb of the hand model"; "it should dangle like you're picking them up by the
 * collar, the character's collar"): a held figure's collar is at the drawn hand's thumb and
 * index, the game's ragdoll hanging from it (gevr_ragdoll.c gevrRagdollFigureHold). Until his
 * body reports he hangs straight down from it. The collar is his own: a figure's drawn height
 * (a tall one's measured, vr_mr_copy_set_tall) puts it lower or higher on him (owner: "Jaws
 * versus Oddjob versus Bond").
 */
#define MR_COLLAR_FRAC 0.82f   /* the collar's height, of his height */

/* the hand's heading about the vertical: its pointing axis, or its +Z when that points up or down */
static bool mr_hand_heading(const float q[4], float &yaw) {
    const float axes[2][3] = { { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
    for (int k = 0; k < 2; k++) {
        float v[3];
        mr_quat_rotate(q, axes[k], v);
        if (v[0] * v[0] + v[2] * v[2] > 0.09f) { yaw = mr_atan2(-v[0], v[2]); return true; }
    }
    return false;
}

/* the pinch: where the drawn hand's thumb meets its index, ahead of the palm (on the grip's
 * centre) along the pointer; measured from the hand (bondview2.c gevrMrRenderWatchArm), 4 cm
 * until then */
static float s_pinchReachM = 0.04f;
extern "C" void vr_mr_set_pinch_reach(float metres) {
    if (metres > 0.01f && metres < 0.20f) s_pinchReachM = metres;
}
static void mr_pinch_point(const float grip[3], const float gquat[4], float out[3]) {
    const float fwdLocal[3] = { 0.0f, -1.0f, 0.0f };
    float fwd[3];
    mr_quat_rotate(gquat, fwdLocal, fwd);
    for (int k = 0; k < 3; k++) out[k] = grip[k] + fwd[k] * s_pinchReachM;
}

/* a held figure before his body reports: hanging straight down from the pinch by his collar */
static void mr_fig_hang(int slot, const float pinch[3]) {
    for (int k = 0; k < 3; k++) s_copyFeet[slot][k] = pinch[k];
    s_copyFeet[slot][1] -= MR_COPY_H(slot) * MR_COLLAR_FRAC;
}

/* a turn standing his up on up (the least turn from upright), facing yaw */
static void mr_quat_up_yaw(const float upIn[3], float yaw, float quat[4]) {
    float up[3] = { upIn[0], upIn[1], upIn[2] };
    const float len = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    if (len < 1e-5f) { up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f; }
    else for (int k = 0; k < 3; k++) up[k] /= len;
    float yq[4];
    mr_quat_from_yaw(yaw, yq);
    const float ax[3] = { up[2], 0.0f, -up[0] };   /* (0, 1, 0) x up */
    const float axl = std::sqrt(ax[0] * ax[0] + ax[2] * ax[2]);
    float swing[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    if (axl > 1e-6f) {
        const float ang = std::acos(mr_clamp(up[1], -1.0f, 1.0f));
        const float s = std::sin(ang * 0.5f) / axl;
        swing[0] = ax[0] * s; swing[2] = ax[2] * s; swing[3] = std::cos(ang * 0.5f);
    }
    mr_quat_mul(swing, yq, quat);
    mr_quat_norm(quat);
}

/* a figure's model-to-view matrix (row-major, GoldenEye's: v' = v * M): its feet in the play
 * space, turned by quat (GoldenEye's character axes), or upright facing yaw when quat is
 * NULL, heightM tall. Solo's room actors and a spectator's held copy. */
static void mr_figure_view_mtx(const float feet[3], const float *quat, float yaw, float heightM, float outMtx[16]) {
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    const float unscaledPerM = vr_mr_diorama_active()
        ? (mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
        : MR_UNITS_PER_METRE;
    const float s = (heightM / 1.80f) * (unscaledPerM / 100.0f);
    float mxP[3], myP[3], mzP[3];
    if (quat) {
        const float lx[3] = { 1.0f, 0.0f, 0.0f }, ly[3] = { 0.0f, 1.0f, 0.0f }, lz[3] = { 0.0f, 0.0f, 1.0f };
        mr_quat_rotate(quat, lx, mxP);
        mr_quat_rotate(quat, ly, myP);
        mr_quat_rotate(quat, lz, mzP);
    } else {
        /* GoldenEye character local axes: +X left, +Y up, +Z forward (-sin(yaw), 0, cos(yaw)) */
        const float cy = std::cos(yaw), sy = std::sin(yaw);
        mxP[0] =  cy;  mxP[1] = 0.0f; mxP[2] = sy;
        myP[0] = 0.0f; myP[1] = 1.0f; myP[2] = 0.0f;
        mzP[0] = -sy;  mzP[1] = 0.0f; mzP[2] = cy;
    }
    const float dP[3] = { feet[0] - hp[0], feet[1] - hp[1], feet[2] - hp[2] };
    float ax[3], ay[3], az[3], t[3];
    mr_quat_inv_rotate(hq, mxP, ax);
    mr_quat_inv_rotate(hq, myP, ay);
    mr_quat_inv_rotate(hq, mzP, az);
    mr_quat_inv_rotate(hq, dP,  t);
    outMtx[0]  = ax[0] * s; outMtx[1]  = ax[1] * s; outMtx[2]  = ax[2] * s; outMtx[3]  = 0.0f;
    outMtx[4]  = ay[0] * s; outMtx[5]  = ay[1] * s; outMtx[6]  = ay[2] * s; outMtx[7]  = 0.0f;
    outMtx[8]  = az[0] * s; outMtx[9]  = az[1] * s; outMtx[10] = az[2] * s; outMtx[11] = 0.0f;
    outMtx[12] = t[0] * unscaledPerM;
    outMtx[13] = t[1] * unscaledPerM;
    outMtx[14] = t[2] * unscaledPerM;
    outMtx[15] = 1.0f;
}

/* a figure slot emptied: gone, back on the table, or his figure gone from the game */
static void mr_copy_drop(int slot) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS) return;
    s_copyEntity[slot] = -1;
    s_figStand[slot] = 0;
    s_figRise[slot] = MR_RISE_NONE;
    s_figBody[slot] = 0;
    s_figFresh[slot] = 0;
    s_toyRest[slot] = 0.0f;
    if (!s_specStereo && !mr_copy_any()) s_specTagCount = 0;   /* their panels */
}
/* he is himself out of the table: solo's figures, and a copy with a character of his own
 * (gevr_toys.c). Not a live figure of an online game: that one plays on in the game */
static bool mr_fig_own(int entityId) {
    return !s_mrReadOnly || (entityId >= VR_MR_TOY_ENTITY && entityId < VR_MR_COPY_PLAYER);
}
static void mr_copy_drop_all(void) { for (int i = 0; i < VR_MR_COPY_SLOTS; i++) mr_copy_drop(i); }

/* a figure into another slot, all of him: his body goes on as it was */
static void mr_fig_move(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= VR_MR_COPY_SLOTS || to >= VR_MR_COPY_SLOTS) return;
    s_copyEntity[to] = s_copyEntity[from];
    s_copyAge[to] = s_copyAge[from];
    s_copySeq[to] = s_copySeq[from];
    s_figStand[to] = s_figStand[from];
    s_figRise[to] = s_figRise[from] = MR_RISE_NONE;   /* taken as he got up: he hangs again */
    s_figYaw[to] = s_figYaw[from];
    s_figBody[to] = s_figBody[from];
    s_figStill[to] = s_figStill[from];
    s_figFresh[to] = s_figFresh[from];
    s_figFresh[from] = 0;
    s_toyRest[to] = s_toyRest[from] = 0.0f;   /* caught or let go: he lies anew */
    for (int k = 0; k < 4; k++) s_copyQuat[to][k] = s_copyQuat[from][k];
    for (int k = 0; k < 3; k++) {
        s_copyFeet[to][k] = s_copyFeet[from][k];
        s_figHead[to][k] = s_figHead[from][k];
        s_figUp[to][k] = s_figUp[from][k];
    }
    s_copyEntity[from] = -1;
    s_figStand[from] = 0;
    s_figBody[from] = 0;
}

/* standing at feet facing yaw: no body, the live figure drawn there */
static void mr_fig_stand(int slot, const float feet[3], float yaw) {
    s_figStand[slot] = 1;
    s_figBody[slot] = 0;
    s_figYaw[slot] = yaw;
    mr_quat_from_yaw(yaw, s_copyQuat[slot]);
    for (int k = 0; k < 3; k++) s_copyFeet[slot][k] = feet[k];
}

/* a toy's slot: an empty one, else the oldest toy's (he goes) */
static int mr_toy_slot(void) {
    int best = -1;
    for (int i = VR_MR_TOY_FIRST; i < VR_MR_COPY_SLOTS; i++) {
        if (s_copyEntity[i] < 0) return i;
        if (best < 0 || s_copySeq[i] < s_copySeq[best]) best = i;
    }
    if (best >= 0) {
        MR_LOGI("mr_room: the oldest toy (id=%d, slot %d) goes for a new one", s_copyEntity[best], best);
        mr_copy_drop(best);
    }
    return best;
}

/* hand h's figure let go, not put down: free, his body falling on from the hand */
static void mr_fig_let_go(int h) {
    if (h < 0 || h > 1 || s_copyEntity[h] < 0) return;
    const int t = mr_toy_slot();
    if (t < 0) { mr_copy_drop(h); return; }
    mr_fig_move(h, t);
    s_figStand[t] = 0;
    s_copyAge[t] = 0.0f;
    s_copySeq[t] = ++s_copySeqNext;
    MR_LOGI("mr_room: let go of figure %d (hand %d): free (slot %d), the game's ragdoll", s_copyEntity[t], h, t);
}

/* a fresh pluck into hand h: no other copy of him (owner, 2026-12-21: "don't make duplicate
 * copies of the same character... If you pull out the same one and it's already out, just
 * replace it with the new one"), hanging from the pinch facing the head */
static void mr_fig_pluck(int h, int entityId, const float pinch[3]) {
    for (int s = 0; s < VR_MR_COPY_SLOTS; s++) {
        if (s != h && s_copyEntity[s] == entityId) {
            MR_LOGI("mr_room: a new copy of figure %d replaces the one in slot %d", entityId, s);
            mr_copy_drop(s);
        }
    }
    if (s_copyEntity[h] >= 0) mr_fig_let_go(h);
    float yaw = 0.0f;
    if (s_headValid) yaw = mr_atan2(-(s_headPos[0] - pinch[0]), s_headPos[2] - pinch[2]);
    s_copyEntity[h] = entityId;
    s_copyAge[h] = 0.0f;
    s_figStand[h] = 0;
    s_figBody[h] = 0;
    s_figYaw[h] = yaw;
    mr_quat_from_yaw(yaw, s_copyQuat[h]);
    s_figFresh[h] = 1;
    mr_fig_hang(h, pinch);
}

extern "C" void vr_mr_copy_become(int slot, int entityId) {
    if (slot >= 0 && slot < VR_MR_COPY_SLOTS && s_copyEntity[slot] >= 0) s_copyEntity[slot] = entityId;
}
extern "C" void vr_mr_copy_release(int slot) { if (slot < 0) mr_copy_drop_all(); else mr_copy_drop(slot); }
extern "C" int vr_mr_copy_held(int slot) { return slot >= 0 && slot < VR_MR_COPY_SLOTS ? s_copyEntity[slot] : -1; }
/* a standing figure's model-to-view matrix (the live copy's); 0 for one that is a body. A hand's
 * figure no body has reported for (none could be made: no figures' house, the bodies all taken)
 * is drawn so too, hanging from the pinch (mr_fig_hang), never an empty hand */
extern "C" int vr_mr_copy_held_view_mtx(int slot, int *entityId, float outMtx[16]) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0 || !outMtx) return 0;
    if (s_figRise[slot]) return 0;   /* his body getting up is drawn (gevr_ragdoll_rise.c) */
    if (!s_figStand[slot] && (slot >= VR_MR_TOY_FIRST || s_figBody[slot])) return 0;
    mr_figure_view_mtx(s_copyFeet[slot], nullptr, s_figYaw[slot], VR_MR_HELD_FIGURE_M, outMtx);
    if (entityId) *entityId = s_copyEntity[slot];
    return 1;
}
extern "C" int vr_mr_copy_pose(int slot, float feet[3], float quat[4]) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0) return 0;
    if (feet) for (int k = 0; k < 3; k++) feet[k] = s_copyFeet[slot][k];
    if (quat) for (int k = 0; k < 4; k++) quat[k] = s_copyQuat[slot][k];
    return 1;
}
/* their panels, each tick: begun once, then one per figure (the name, a line of stats, health
 * and armour 0..1), over his head, standing or a body */
extern "C" void vr_mr_copy_tags_begin(void) { if (!s_specStereo) s_specTagCount = 0; }
extern "C" void vr_mr_copy_tag(int slot, const char *name, const char *stats, float health, float armour) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0) return;
    float at[3] = { s_copyFeet[slot][0], s_copyFeet[slot][1] + MR_COPY_H(slot) + 0.03f, s_copyFeet[slot][2] };
    if (s_figBody[slot] && !s_figStand[slot]) {
        for (int k = 0; k < 3; k++) at[k] = s_figHead[slot][k];
        at[1] += 0.07f;
    }
    vr_mr_spectator_tag_add(at, name, stats, VR_MR_TAG_HELD, -1, health, armour);
}

/* For the game's ragdoll (gevr_house_figures.c), each tick: what each slot's figure is, his
 * collar's place held (the pinch now), and where he stands or was last (play metres) */
extern "C" int vr_mr_figure_state(int slot, int *entityId, float collar[3], float feet[3], float *yaw) {
    if (slot >= 0 && slot < VR_MR_TOY_FIRST && (s_copyEntity[slot] < 0 || s_figStand[slot])) s_figHoldEntity[slot] = -1;
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0) return VR_MR_FIG_NONE;
    if (entityId) *entityId = s_copyEntity[slot];
    if (feet) for (int k = 0; k < 3; k++) feet[k] = s_copyFeet[slot][k];
    if (yaw) *yaw = s_figYaw[slot];
    if (s_figRise[slot] == MR_RISE_LEVEL) {   /* on the table's level: his spot there goes with the map */
        float at[3];
        if (vr_mr_world_to_play(s_toyLevelAt[slot], at)) for (int k = 0; k < 3; k++) s_copyFeet[slot][k] = at[k];
        if (feet) for (int k = 0; k < 3; k++) feet[k] = s_copyFeet[slot][k];
    }
    if (s_figRise[slot]) return VR_MR_FIG_RISE;
    if (s_figStand[slot]) return VR_MR_FIG_STAND;
    if (slot >= VR_MR_TOY_FIRST) return VR_MR_FIG_FREE;
    float gpos[3], gq[4], hy = 0.0f;
    const bool pose = gevrVrGripPosePlay(slot, gpos, gq);
    if (pose && mr_hand_heading(gq, hy)) {
        /* his heading follows the hand's turn about the vertical (owner: "they should follow
         * my wrist twist"), from where it was as the hold began; the ragdoll turns to it
         * (gevr_ragdoll.c gevrRagdollFigureHold) */
        if (s_figHoldEntity[slot] != s_copyEntity[slot]) {
            s_figHoldEntity[slot] = s_copyEntity[slot];
            s_figHoldYawRel[slot] = s_figYaw[slot] - hy;
        }
        if (yaw) *yaw = hy + s_figHoldYawRel[slot];
    }
    if (collar) {
        if (pose) {
            mr_pinch_point(gpos, gq, collar);
        } else {
            for (int k = 0; k < 3; k++) collar[k] = s_copyFeet[slot][k];
            collar[1] += MR_COPY_H(slot) * MR_COLLAR_FRAC;
        }
    }
    return VR_MR_FIG_HELD;
}

/* once, after a fresh pluck into the slot: his old body (a toy of him) goes, a new one is made */
extern "C" int vr_mr_figure_take_fresh(int slot) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || !s_figFresh[slot]) return 0;
    s_figFresh[slot] = 0;
    return 1;
}

/* ...and his body back (play metres): his feet, head and up, his facing, and whether he lies still */
extern "C" void vr_mr_figure_body(int slot, const float feet[3], const float head[3], const float up[3], float yaw, int still) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0 || s_figStand[slot] || !feet || !head || !up) return;
    s_figBody[slot] = 1;
    s_figStill[slot] = still ? 1 : 0;
    s_figYaw[slot] = yaw;
    for (int k = 0; k < 3; k++) {
        s_copyFeet[slot][k] = feet[k];
        s_figHead[slot][k] = head[k];
        s_figUp[slot][k] = up[k];
    }
    mr_quat_up_yaw(up, yaw, s_copyQuat[slot]);
}

static float mr_fig_reach(int slot, const float p[3]);
static bool mr_point_in_return_zone(const float p[3]);
static void mr_fig_stand_room(int slot, const float at[3], float yaw);
/* the open palm a let-go figure lies on, none on it already: the hand, or -1 */
static int mr_fig_palm(int slot) {
    for (int h = 0; h < 2; h++) {
        float c[3], n[3];
        if (s_copyEntity[h] < 0 && vr_mr_palm_pose(h, c, n) && mr_fig_reach(slot, c) < VR_MR_TOY_PALM_M) return h;
    }
    return -1;
}
static bool mr_play_to_world(const float play[3], float outWorld[3]);
static float mr_dist3(const float a[3], const float b[3]) {
    const float d[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

/* a toy's rest, each tick after his body's report: dt the game's own time (none while it stands
 * still: he may hang in the air). 1 once he has lain still long enough to get up */
extern "C" int vr_mr_toy_rested(int slot, float dt) {
    if (slot < VR_MR_TOY_FIRST || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0 || s_figStand[slot] || !s_figBody[slot]) return 0;
    if (mr_fig_palm(slot) < 0) {   /* (on an open palm he lies as still as the hand can keep him) */
        float now[6], room = 0.0f, level = 0.0f;
        for (int k = 0; k < 3; k++) { now[k] = s_copyFeet[slot][k]; now[3 + k] = s_figHead[slot][k]; }
        for (int e = 0; e < 6; e += 3) {
            float at[3];
            room = std::fmax(room, mr_dist3(now + e, s_toyRoomAt[slot] + e));
            level = std::fmax(level, vr_mr_world_to_play(s_toyLevelAt[slot] + e, at) ? mr_dist3(now + e, at) : 1.0e6f);
        }
        const bool strayed = s_toyRest[slot] <= 0.0f || std::fmin(room, level) > VR_MR_TOY_STRAY_M;
        if (strayed || s_figStill[slot]) {
            for (int k = 0; k < 6; k++) s_toyRoomAt[slot][k] = now[k];
            for (int e = 0; e < 6; e += 3) mr_play_to_world(now + e, s_toyLevelAt[slot] + e);
        }
        if (strayed && !s_figStill[slot]) s_toyRest[slot] = 0.0f;
    }
    s_toyRest[slot] += dt;
    return s_toyRest[slot] > VR_MR_TOY_REST_S;
}

extern "C" int vr_mr_head_play_basis(float fwd[3], float up[3]) {
    const float f[3] = { 0.0f, 0.0f, -1.0f }, u[3] = { 0.0f, 1.0f, 0.0f };
    if (!s_headValid) return 0;
    mr_quat_rotate(s_headQuat, f, fwd);
    mr_quat_rotate(s_headQuat, u, up);
    return 1;
}
/* the head in the play space (metres), as the Diorama last saw it: a spectator's
 * hand brings a figure to the face (gevr_spectator.c) */
extern "C" int vr_mr_head_play(float out[3]) {
    if (!s_headValid || !out) return 0;
    out[0] = s_headPos[0]; out[1] = s_headPos[1]; out[2] = s_headPos[2];
    return 1;
}

/* The flat screen's virtual head: pitched down onto the table from distM metres. The
 * table stands at the play space's origin, its yaw 0, so the head looks along -Z as a
 * headset's does in front of a Diorama it placed (mr_place_diorama). */
extern "C" void vr_mr_flat_view(float pitchRad, float distM) {
    const float p = mr_clamp(pitchRad, 0.05f, 1.50f);
    const float d = mr_clamp(distM, 0.15f, 8.0f);
    s_dioPos[0] = 0.0f; s_dioPos[1] = 0.0f; s_dioPos[2] = 0.0f;
    s_dioYaw = 0.0f;
    s_dioPlaced = true;
    s_dioOnTable = false;
    s_dioAutoPlaced = false;
    s_headPos[0] = 0.0f;
    s_headPos[1] = d * std::sin(p);
    s_headPos[2] = d * std::cos(p);
    /* about +X by -p: -Z forward tips down by p */
    s_headQuat[0] = std::sin(-0.5f * p);
    s_headQuat[1] = 0.0f;
    s_headQuat[2] = 0.0f;
    s_headQuat[3] = std::cos(-0.5f * p);
    s_headValid = true;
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
    s_headPos[0] = 0.5f * (leftPos[0] + rightPos[0]);
    s_headPos[1] = 0.5f * (leftPos[1] + rightPos[1]);
    s_headPos[2] = 0.5f * (leftPos[2] + rightPos[2]);
    s_headQuat[0] = leftQuat[0];
    s_headQuat[1] = leftQuat[1];
    s_headQuat[2] = leftQuat[2];
    s_headQuat[3] = leftQuat[3];
    s_headValid = true;

    const int m = vr_mr_mode();
    if (m != s_lastMode) {
        s_lastMode = m;
        if (m == GEVR_MR_DIORAMA) {
            s_dioPlaced = false;
            s_dioStageYawSet = false;
        }
    }

    if (vr_mr_diorama_active()) {
        if (!s_dioPlaced) mr_place_diorama();
        /* the room's scene arrives a moment after the Diorama appears: an untouched
         * Diorama moves onto the table it finds */
        else if (s_dioAutoPlaced && !s_grabbing && !s_dioSliding && s_dioSceneVer != vr_mr_scene_version()) mr_place_diorama();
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

    (void)stickX;   /* (the Window's width; the Diorama's stick is stickY) */
    const int m = vr_mr_mode();
    const bool usable = vr_mr_active() && m == GEVR_MR_DIORAMA;
    float a[3], b[3], qa[4], qb[4];

    if (!usable || !active || !gevrVrGripPosePlay(0, a, qa) || !gevrVrGripPosePlay(1, b, qb)) {
        if (s_grabbing) {
            s_grabbing = false;
            if (usable) mr_dio_settle();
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
        if (!s_dioPlaced) mr_place_diorama();
        s_dioAutoPlaced = false;
        s_dioSliding = false;
        s_pos0[0] = s_dioPos[0]; s_pos0[1] = s_dioPos[1]; s_pos0[2] = s_dioPos[2];
        s_dioYaw0 = s_dioYaw;
        s_val0 = mr_scale();
        return;
    }

    const float gain = 1.2f;
    if (m == GEVR_MR_DIORAMA) {
        s_dioPos[0] = s_pos0[0] + (mid[0] - s_mid0[0]) * gain;
        s_dioPos[1] = s_pos0[1] + (mid[1] - s_mid0[1]) * gain;
        s_dioPos[2] = s_pos0[2] + (mid[2] - s_mid0[2]) * gain;
        mr_dio_find_snap();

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
            mr_scale() = mr_clamp(s_val0 * ratio, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        }
        if (dt > 0.0f) {
            if (std::fabs(stickY) > 0.2f) {
                mr_radius() = mr_clamp(mr_radius() + stickY * 0.85f * dt,
                                             VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            }
        }
    }
}

static float s_dioViewScale = 1.0f; /* View-mode sightline tunnel scale [0.4, 2.2] */

extern "C" float vr_mr_diorama_view_scale(void) {
    return s_dioViewScale;
}

/* the roofs' view: 0 off, 1 Dollhouse, 2 View; the watch's own while watching (the board's
 * controls name it, gevr_spectator.c) */
extern "C" int vr_mr_diorama_roof_cut(void) { return mr_roof_cut(); }

extern "C" int vr_mr_cycle_roof_cut(void) {
    /* Cycle Dollhouse (1) -> View (2) -> Off (0) -> Dollhouse (1); a flat screen's has no View, which
     * cuts along a head's own line of sight */
    if (mr_roof_cut() == 1) mr_roof_cut() = s_flatPlay ? 0 : 2;
    else if (mr_roof_cut() == 2) mr_roof_cut() = 0;
    else mr_roof_cut() = 1;
    mr_queue_haptic(0, 0.30f, 0.03f);
    return mr_roof_cut();
}

extern "C" void vr_mr_grab_roof_height(float stickY, float dt) {
    if ((!s_grabbing && !s_flatPlay) || !vr_mr_diorama_active() || dt <= 0.0f) return;
    if (std::fabs(stickY) <= 0.22f) return;
    if (mr_roof_cut() == 1) {
        /* Dollhouse mode: adjust global ceiling slice height (metres above Bond) */
        const float prev = mr_clamp(mr_roof_height(), VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX);
        const float next = mr_clamp(prev + stickY * 3.4f * dt, VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX);
        mr_roof_height() = next;
        const bool hitDefault = (prev < 2.5f && next >= 2.5f) || (prev > 2.5f && next <= 2.5f);
        const bool hitBound   = (next <= VR_MR_DIORAMA_ROOF_MIN && prev > VR_MR_DIORAMA_ROOF_MIN)
                             || (next >= VR_MR_DIORAMA_ROOF_MAX && prev < VR_MR_DIORAMA_ROOF_MAX);
        if (hitDefault || hitBound) {
            mr_queue_haptic(0, 0.28f, 0.025f);
        }
    } else if (mr_roof_cut() == 2) {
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
            s_dioPlaceSet = false;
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

/* A spectator's framing (gevr_spectator.c): the arena's middle moved to a world
 * point (the player followed, where the players are), clamped to the stage */
extern "C" void vr_mr_diorama_spectator_pan_to(float worldX, float worldZ) {
    if (!s_dioStageBoundsValid) return;
    const float midX = 0.5f * (s_dioStageMinX + s_dioStageMaxX);
    const float midZ = 0.5f * (s_dioStageMinZ + s_dioStageMaxZ);
    const float halfX = 0.5f * (s_dioStageMaxX - s_dioStageMinX);
    const float halfZ = 0.5f * (s_dioStageMaxZ - s_dioStageMinZ);
    s_dioSpecPanX = mr_clamp(worldX - midX, -halfX, halfX);
    s_dioSpecPanZ = mr_clamp(worldZ - midZ, -halfZ, halfZ);
}

/* the scale the whole stage fits the table at (0 before the first fit) */
extern "C" float vr_mr_diorama_spectator_fit_scale(void) {
    return s_dioSpecAutoFitDone ? s_dioSpecFitScale : 0.0f;
}

extern "C" int vr_mr_diorama_spectator_overview(void) {
    return s_dioSpecOverview;
}

/* the table's middle in the world, the floor it stands on (gevr_spectator.c: where a
 * spectator hears the whole arena from) */
extern "C" int vr_mr_diorama_focus(float out[3]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid) return 0;
    out[0] = s_dioFocus[0];
    out[1] = s_dioFocus[1];
    out[2] = s_dioFocus[2];
    return 1;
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
        const float cur = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        mr_scale() = mr_clamp(cur * std::exp(-ry * 1.15f * dt),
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
            const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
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

static bool mr_room_bond_live(void);

extern "C" void vr_mr_diorama_set_focus(const float bondPos[3], float floorY,
                                        int isIndoor, float worldYawDeg) {
    bool snapped = false;
    float walked = 0.0f;
    /* Bond plays in the room (step 7): the table keeps showing where he was plucked from */
    if (mr_room_bond_live() && s_dioFocusValid) return;
    if (!s_dioFocusValid) {
        snapped = true;
    } else {
        const float bdx = bondPos[0] - s_dioLastBond[0];
        const float bdy = floorY     - s_dioLastBond[1];
        const float bdz = bondPos[2] - s_dioLastBond[2];
        snapped = (bdx * bdx + bdy * bdy + bdz * bdz > 600.0f * 600.0f);
        walked = std::sqrt(bdx * bdx + bdz * bdz);
    }
    s_dioLastBond[0] = bondPos[0];
    s_dioLastBond[1] = floorY;
    s_dioLastBond[2] = bondPos[2];

    /* Keep the Diorama stage FIXED in space while playing twin-stick! Only capture
     * Bond's facing on initial entry, recenter, or stage spawn/teleport so pushing
     * the stick up starts pointing straight ahead down the level. */
    /* (watching, the one followed is another player at any death or step: the arena stays put) */
    if (!s_dioStageYawSet || !s_dioFocusValid || (snapped && s_dioSpecOverview == 0)) {
        s_dioWorldYaw = worldYawDeg * (MR_PI / 180.0f);
        s_dioStageYawSet = true;
    }

    float targetX = bondPos[0];
    float targetZ = bondPos[2];
    if (s_dioSpecOverview != 0 || !s_dioStageBoundsValid) s_dioPlaceSet = false;
    if (s_dioSpecOverview != 0 && s_dioStageBoundsValid) {
        const float midX = 0.5f * (s_dioStageMinX + s_dioStageMaxX);
        const float midZ = 0.5f * (s_dioStageMinZ + s_dioStageMaxZ);
        if (!s_dioSpecAutoFitDone) {
            const float radM = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            const float spanX = s_dioStageMaxX - s_dioStageMinX;
            const float spanZ = s_dioStageMaxZ - s_dioStageMinZ;
            const float maxSpan = std::max(spanX, spanZ);
            const float denom = 2.0f * radM * 0.90f * MR_UNITS_PER_METRE;
            if (denom > 1.0f && maxSpan > 10.0f) {
                mr_scale() = mr_clamp(maxSpan / denom, VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
                s_dioSpecFitScale = mr_scale();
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
        const float scale  = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
        const float radM   = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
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
        const float keepBond = halfXZ * mr_keep();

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

        float fB = bondB - halfXZ * mr_bias();
        if (sMaxB - sMinB <= 2.0f * padEdge) {
            fB = 0.5f * (sMinB + sMaxB);
        } else {
            fB = mr_clamp(fB, sMinB + padEdge, sMaxB - padEdge);
        }
        fB = mr_clamp(fB, bondB - keepBond, bondB + keepBond);

        /* That framing changes as the table turns: zoomed far out by a stage's edge, turning it
         * threw Bond up to 2.4 m across the table at 12 m/s (owner, 2026-12-22: "it would bump
         * into invisible geometry... jut way out of whack"). So his place on the table only turns
         * with it (vr_mr_diorama_orbit), and moves to the framing only as he walks or the table is
         * resized, no faster than that (a clamp moves no faster than he does: walking without a
         * turn frames as ever). */
        const float units = scale * MR_UNITS_PER_METRE;
        const float wantR = (fR - bondR) / units, wantB = (fB - bondB) / units;
        if (snapped || !s_dioPlaceSet) {
            s_dioPlaceR = wantR;
            s_dioPlaceB = wantB;
            s_dioPlaceSet = true;
        } else {
            const float dr = wantR - s_dioPlaceR, db = wantB - s_dioPlaceB;
            const float left = std::sqrt(dr * dr + db * db);
            const float step = 1.5f * walked / units + 2.5f * radM * std::fabs(std::log(scale / s_dioPlaceScale))
                             + 3.0f * std::fabs(radM - s_dioPlaceRad);
            const float f = left > step ? step / left : 1.0f;
            s_dioPlaceR += dr * f;
            s_dioPlaceB += db * f;
        }
        s_dioPlaceR = mr_clamp(s_dioPlaceR, -0.95f * radM, 0.95f * radM);
        s_dioPlaceB = mr_clamp(s_dioPlaceB, -0.95f * radM, 0.95f * radM);
        s_dioPlaceScale = scale;
        s_dioPlaceRad = radM;
        fR = bondR + s_dioPlaceR * units;
        fB = bondB + s_dioPlaceB * units;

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
    /* Bond in the room (step 7): the way the head faces, in the room's house's axes */
    if (mr_room_bond_live() && s_headValid) {
        float fx = 0.0f, fz = -1.0f;
        mr_head_forward_xz(fx, fz);
        const float a[3] = { s_headPos[0], 0.0f, s_headPos[2] };
        const float b[3] = { s_headPos[0] + fx, 0.0f, s_headPos[2] + fz };
        float ha[3], hb[3];
        gevrHouseLevelFromPlay(a, ha);
        gevrHouseLevelFromPlay(b, hb);
        float deg = mr_atan2(-(hb[0] - ha[0]), hb[2] - ha[2]) * (180.0f / MR_PI);
        while (deg < 0.0f)    deg += 360.0f;
        while (deg >= 360.0f) deg -= 360.0f;
        *yawDegOut = deg;
        return 1;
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
    if (!s_dioFocusValid || s_dioSpecOverview != 0 || !s_dioPlaceSet) return;
    /* About Bond where he has his usual place on the table, a little behind its middle: he stays
     * there. Where a stage's edge has him elsewhere (zoomed far out), about the table's middle,
     * a turntable: the map shown stays on the table, which turned about him swung off it. */
    const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE;
    const float radM  = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    const float off   = std::hypot(s_dioPlaceR, s_dioPlaceB + mr_bias() * radM);
    const float t     = mr_clamp(off / (mr_bias() * radM), 0.0f, 1.0f);
    const float c = std::cos(deltaRad), s = std::sin(deltaRad);
    /* the focus about the pivot, t of the way from him to it */
    const float x = (s_dioFocus[0] - s_dioLastBond[0]) * (1.0f - t), z = (s_dioFocus[2] - s_dioLastBond[2]) * (1.0f - t);
    s_dioFocus[0] += x * c - z * s - x;
    s_dioFocus[2] += x * s + z * c - z;
    /* and his place on the table with it (its axes turned by as much: about its middle the place
     * turns the other way), drawn in from a corner, which would turn out past the table's side */
    const float r = s_dioPlaceR * t, b = s_dioPlaceB * t;
    s_dioPlaceR += r * c + b * s - r;
    s_dioPlaceB += b * c - r * s - b;
    const float len = std::hypot(s_dioPlaceR, s_dioPlaceB), most = mr_keep() * radM;
    if (len > most) {
        const float in = std::max(most, len - 0.5f * radM * std::fabs(deltaRad)) / len;
        const float dr = s_dioPlaceR * (in - 1.0f) * scale, db = s_dioPlaceB * (in - 1.0f) * scale;
        float wRight[3], wBack[3];
        mr_diorama_world_basis(wRight, wBack);
        s_dioPlaceR *= in;
        s_dioPlaceB *= in;
        s_dioFocus[0] += dr * wRight[0] + db * wBack[0];
        s_dioFocus[2] += dr * wRight[2] + db * wBack[2];
    }
}

extern "C" int vr_mr_diorama_camera(float camPos[3], float camLook[3], float camUp[3],
                                    float *worldScaleOut) {
    if (!vr_mr_diorama_active() || !s_headValid || !s_dioFocusValid) {
        return 0;
    }
    if (!s_dioPlaced) mr_place_diorama();

    const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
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

/* the cutaway the table shows, in level units: the square's half width about the focus (on
 * mr_diorama_world_basis's axes) and its bottom and top; one place for the renderer's clip
 * (vr_mr_clip_matrix, vr_mr_diorama_occlusion), the rooms drawn (vr_mr_diorama_bounds) and the
 * figures' ragdolls (vr_mr_diorama_solid) */
static void mr_dio_region(float *halfXZ, float *yMin, float *yMax) {
    const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
    const float radM  = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
    const float roofTopU = std::min(std::max(MR_INDOOR_ROOF_SLICE_UNITS,
                                             mr_clamp(mr_roof_height(), VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) * MR_UNITS_PER_METRE + 25.0f),
                                    std::max(s_dioCeiling - 0.08f, 0.5f) * MR_UNITS_PER_METRE);
    *halfXZ = radM * scale * MR_UNITS_PER_METRE;
    *yMin = s_dioFloorY - MR_DIORAMA_BELOW_FLOOR;
    *yMax = s_dioFloorY + ((s_dioIndoor && mr_roof_cut() == 1) ? roofTopU : MR_OUTDOOR_TOP_UNITS);
}

extern "C" int vr_mr_diorama_bounds(float minWorld[3], float maxWorld[3]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid) {
        return 0;
    }
    float halfXZ, yMin, yMax;
    mr_dio_region(&halfXZ, &yMin, &yMax);
    halfXZ *= 1.42f;   /* the turned square's half width, by sqrt(2): a world box round it */

    minWorld[0] = s_dioFocus[0] - halfXZ;
    minWorld[1] = yMin;
    minWorld[2] = s_dioFocus[2] - halfXZ;

    maxWorld[0] = s_dioFocus[0] + halfXZ;
    maxWorld[1] = yMax;
    maxWorld[2] = s_dioFocus[2] + halfXZ;
    return 1;
}

extern "C" int vr_mr_diorama_solid(float out[10]) {
    if (!vr_mr_diorama_active() || !s_dioFocusValid || !out) {
        return 0;
    }
    float halfXZ, yMin, yMax, wRight[3], wBack[3];
    mr_dio_region(&halfXZ, &yMin, &yMax);
    mr_diorama_world_basis(wRight, wBack);
    out[0] = s_dioFocus[0]; out[1] = s_dioFocus[2];
    out[2] = wRight[0];     out[3] = wRight[2];
    out[4] = wBack[0];      out[5] = wBack[2];
    out[6] = halfXZ;
    out[7] = yMin;          out[8] = yMax;
    /* the dollhouse cut (gfx_opengl.cpp, roof cut 1): room geometry over the floor's roof
     * height (at least 1.8 m) is not drawn */
    out[9] = mr_roof_cut() == 1
        ? s_dioFloorY + MR_UNITS_PER_METRE * std::min(std::max(mr_roof_height(), 1.8f), mr_roof_cut_height())
        : yMax;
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

    float halfXZ, yMin, yMax;
    mr_dio_region(&halfXZ, &yMin, &yMax);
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
    if (mr_roof_cut() == 0) {
        return 0;
    }
    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);

    float halfXZ, yMin, yMax;
    mr_dio_region(&halfXZ, &yMin, &yMax);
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
    return (mr_roof_cut() == 1) ? 2 : 1;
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

/* The room's scanned mesh (Quest 3 Space Setup, XR_META_spatial_entity_mesh), in play
 * space: what figures stand on and bump into when there is one, the Space Setup boxes
 * when there is not. Gently sloped triangles are ground (a cushion, a pile of books),
 * steep ones are sides (a table edge, a lamp, a wall). Kept in a coarse XZ grid. */
struct MrMeshTri {
    float v[3][3];
    float n[3];        /* unit normal, turned to face up (n[1] >= 0) */
    float minX, maxX, minY, maxY, minZ, maxZ;
};
static constexpr int   MR_MESH_MAX_TRIS    = 60000;
static constexpr float MR_MESH_WALKABLE_NY = 0.55f;   /* up to ~56 degrees is ground */
static std::vector<MrMeshTri> s_meshTris;
static std::vector<int>       s_meshCellStart;          /* CSR grid: cell -> [start, end) */
static std::vector<int>       s_meshCellItems;
static std::vector<unsigned>  s_meshStamp;              /* one visit per tri per query */
static unsigned               s_meshStampNow = 0u;
static float                  s_meshCell = 0.25f;
static float                  s_meshGridX0 = 0.0f, s_meshGridZ0 = 0.0f;
static int                    s_meshGridW = 0, s_meshGridH = 0;

static void mr_mesh_reset(void) {
    s_meshTris.clear();
    s_meshCellStart.clear();
    s_meshCellItems.clear();
    s_meshStamp.clear();
    s_meshGridW = s_meshGridH = 0;
}

static inline bool mr_mesh_present(void) { return !s_meshTris.empty() && s_meshGridW > 0; }

static inline int mr_mesh_cell_x(float x) { return (int)std::floor((x - s_meshGridX0) / s_meshCell); }
static inline int mr_mesh_cell_z(float z) { return (int)std::floor((z - s_meshGridZ0) / s_meshCell); }

/* calls fn(tri index) once for every triangle whose box meets [x0,x1] x [z0,z1] */
template <typename Fn>
static void mr_mesh_visit(float x0, float z0, float x1, float z1, Fn fn) {
    if (!mr_mesh_present()) return;
    int cx0 = mr_mesh_cell_x(x0), cx1 = mr_mesh_cell_x(x1);
    int cz0 = mr_mesh_cell_z(z0), cz1 = mr_mesh_cell_z(z1);
    if (cx1 < 0 || cz1 < 0 || cx0 >= s_meshGridW || cz0 >= s_meshGridH) return;
    cx0 = std::max(cx0, 0); cz0 = std::max(cz0, 0);
    cx1 = std::min(cx1, s_meshGridW - 1); cz1 = std::min(cz1, s_meshGridH - 1);
    if (++s_meshStampNow == 0u) {
        std::fill(s_meshStamp.begin(), s_meshStamp.end(), 0u);
        s_meshStampNow = 1u;
    }
    for (int cz = cz0; cz <= cz1; cz++) {
        for (int cx = cx0; cx <= cx1; cx++) {
            const int c = cz * s_meshGridW + cx;
            for (int k = s_meshCellStart[c]; k < s_meshCellStart[c + 1]; k++) {
                const int t = s_meshCellItems[k];
                if (s_meshStamp[t] == s_meshStampNow) continue;
                s_meshStamp[t] = s_meshStampNow;
                const MrMeshTri &tr = s_meshTris[t];
                if (tr.maxX < x0 || tr.minX > x1 || tr.maxZ < z0 || tr.minZ > z1) continue;
                fn(t);
            }
        }
    }
}

/* height of a ground triangle under (x, z), or false when (x, z) is outside it */
static bool mr_mesh_tri_height(const MrMeshTri &t, float x, float z, float &y) {
    if (t.n[1] < MR_MESH_WALKABLE_NY) return false;
    const float *a = t.v[0], *b = t.v[1], *c = t.v[2];
    const float d1 = (x - b[0]) * (a[2] - b[2]) - (a[0] - b[0]) * (z - b[2]);
    const float d2 = (x - c[0]) * (b[2] - c[2]) - (b[0] - c[0]) * (z - c[2]);
    const float d3 = (x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2]);
    const float eps = 1e-7f;
    const bool hasNeg = (d1 < -eps) || (d2 < -eps) || (d3 < -eps);
    const bool hasPos = (d1 >  eps) || (d2 >  eps) || (d3 >  eps);
    if (hasNeg && hasPos) return false;
    y = a[1] - (t.n[0] * (x - a[0]) + t.n[2] * (z - a[2])) / t.n[1];
    return true;
}

/* the highest ground of the mesh under (x, z) between minY and maxY */
static bool mr_mesh_ground_at(float x, float z, float minY, float maxY, float &outY) {
    bool found = false;
    float best = minY;
    mr_mesh_visit(x, z, x, z, [&](int ti) {
        float y;
        if (mr_mesh_tri_height(s_meshTris[ti], x, z, y) && y <= maxY && y >= best) {
            best = y;
            found = true;
        }
    });
    if (found) outY = best;
    return found;
}

/* closest point on triangle abc to p (Ericson, Real-Time Collision Detection 5.1.5) */
static void mr_closest_on_tri(const float p[3], const float a[3], const float b[3], const float c[3], float out[3]) {
    float ab[3], ac[3], ap[3];
    for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
    auto dot = [](const float u[3], const float v[3]) { return u[0] * v[0] + u[1] * v[1] + u[2] * v[2]; };
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) { for (int k = 0; k < 3; k++) out[k] = a[k]; return; }
    float bp[3];
    for (int k = 0; k < 3; k++) bp[k] = p[k] - b[k];
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) { for (int k = 0; k < 3; k++) out[k] = b[k]; return; }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float v = d1 / (d1 - d3);
        for (int k = 0; k < 3; k++) out[k] = a[k] + ab[k] * v;
        return;
    }
    float cp[3];
    for (int k = 0; k < 3; k++) cp[k] = p[k] - c[k];
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) { for (int k = 0; k < 3; k++) out[k] = c[k]; return; }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float w = d2 / (d2 - d6);
        for (int k = 0; k < 3; k++) out[k] = a[k] + ac[k] * w;
        return;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int k = 0; k < 3; k++) out[k] = b[k] + (c[k] - b[k]) * w;
        return;
    }
    const float denom = 1.0f / (va + vb + vc);
    const float v = vb * denom, w = vc * denom;
    for (int k = 0; k < 3; k++) out[k] = a[k] + ab[k] * v + ac[k] * w;
}

extern "C" void vr_mr_scene_set_mesh(const float *verts, int numVerts,
                                     const uint32_t *indices, int numIndices) {
    mr_mesh_reset();
    s_sceneVersion++;
    if (!verts || !indices || numVerts < 3 || numIndices < 3) return;
    const int numTris = numIndices / 3;
    s_meshTris.reserve((size_t)std::min(numTris, MR_MESH_MAX_TRIS));
    float bx0 = 1e9f, bz0 = 1e9f, bx1 = -1e9f, bz1 = -1e9f;
    for (int i = 0; i < numTris && (int)s_meshTris.size() < MR_MESH_MAX_TRIS; i++) {
        const uint32_t ia = indices[i * 3 + 0], ib = indices[i * 3 + 1], ic = indices[i * 3 + 2];
        if (ia >= (uint32_t)numVerts || ib >= (uint32_t)numVerts || ic >= (uint32_t)numVerts) continue;
        MrMeshTri t;
        for (int k = 0; k < 3; k++) {
            t.v[0][k] = verts[ia * 3 + k];
            t.v[1][k] = verts[ib * 3 + k];
            t.v[2][k] = verts[ic * 3 + k];
        }
        const float e1[3] = { t.v[1][0] - t.v[0][0], t.v[1][1] - t.v[0][1], t.v[1][2] - t.v[0][2] };
        const float e2[3] = { t.v[2][0] - t.v[0][0], t.v[2][1] - t.v[0][1], t.v[2][2] - t.v[0][2] };
        float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-7f) continue;   /* degenerate */
        const float sgn = n[1] < 0.0f ? -1.0f : 1.0f;
        t.n[0] = n[0] / len * sgn; t.n[1] = n[1] / len * sgn; t.n[2] = n[2] / len * sgn;
        t.minX = std::min({ t.v[0][0], t.v[1][0], t.v[2][0] }); t.maxX = std::max({ t.v[0][0], t.v[1][0], t.v[2][0] });
        t.minY = std::min({ t.v[0][1], t.v[1][1], t.v[2][1] }); t.maxY = std::max({ t.v[0][1], t.v[1][1], t.v[2][1] });
        t.minZ = std::min({ t.v[0][2], t.v[1][2], t.v[2][2] }); t.maxZ = std::max({ t.v[0][2], t.v[1][2], t.v[2][2] });
        bx0 = std::min(bx0, t.minX); bx1 = std::max(bx1, t.maxX);
        bz0 = std::min(bz0, t.minZ); bz1 = std::max(bz1, t.maxZ);
        s_meshTris.push_back(t);
    }
    if (s_meshTris.empty()) return;
    if (numTris > MR_MESH_MAX_TRIS) {
        MR_LOGI("room mesh: %d triangles, kept the first %d", numTris, MR_MESH_MAX_TRIS);
    }

    /* the grid: 25 cm cells, coarser for a big space so it stays within 256 x 256 */
    s_meshCell = 0.25f;
    while ((bx1 - bx0) / s_meshCell > 255.0f || (bz1 - bz0) / s_meshCell > 255.0f) s_meshCell *= 2.0f;
    s_meshGridX0 = bx0; s_meshGridZ0 = bz0;
    s_meshGridW = (int)((bx1 - bx0) / s_meshCell) + 1;
    s_meshGridH = (int)((bz1 - bz0) / s_meshCell) + 1;
    const int cells = s_meshGridW * s_meshGridH;
    s_meshCellStart.assign((size_t)cells + 1, 0);
    for (const MrMeshTri &t : s_meshTris) {
        for (int cz = mr_mesh_cell_z(t.minZ); cz <= mr_mesh_cell_z(t.maxZ); cz++)
            for (int cx = mr_mesh_cell_x(t.minX); cx <= mr_mesh_cell_x(t.maxX); cx++)
                s_meshCellStart[(size_t)cz * s_meshGridW + cx + 1]++;
    }
    for (int c = 0; c < cells; c++) s_meshCellStart[c + 1] += s_meshCellStart[c];
    s_meshCellItems.assign((size_t)s_meshCellStart[cells], 0);
    std::vector<int> fill(s_meshCellStart.begin(), s_meshCellStart.end() - 1);
    for (int i = 0; i < (int)s_meshTris.size(); i++) {
        const MrMeshTri &t = s_meshTris[i];
        for (int cz = mr_mesh_cell_z(t.minZ); cz <= mr_mesh_cell_z(t.maxZ); cz++)
            for (int cx = mr_mesh_cell_x(t.minX); cx <= mr_mesh_cell_x(t.maxX); cx++)
                s_meshCellItems[(size_t)fill[(size_t)cz * s_meshGridW + cx]++] = i;
    }
    s_meshStamp.assign(s_meshTris.size(), 0u);
    s_meshStampNow = 0u;
    MR_LOGI("room mesh: %d triangles, grid %dx%d of %.2f m", (int)s_meshTris.size(), s_meshGridW, s_meshGridH, s_meshCell);
}

extern "C" int vr_mr_scene_mesh_tri_count(void) { return (int)s_meshTris.size(); }

extern "C" void vr_mr_scene_clear(void) {
    s_platformCount = 0;
    s_wallCount = 0;
    s_sceneHasFloor = false;
    s_sceneFloorY = 0.0f;
    mr_mesh_reset();
    s_sceneVersion++;
}

/* Space Setup can hold several rooms, a floor apart (one seen 3.4 m below on a Quest 3):
 * the floor is the one nearest the play space's own, y = 0 */
static void mr_scene_take_floor(float floorY) {
    if (!s_sceneHasFloor || std::fabs(floorY) < std::fabs(s_sceneFloorY)) s_sceneFloorY = floorY;
    s_sceneHasFloor = true;
}

extern "C" void vr_mr_scene_set_floor_y(float floorY) {
    mr_scene_take_floor(floorY);
    s_sceneVersion++;
}

extern "C" void vr_mr_scene_add_platform(float cx, float topY, float cz,
                                         float halfX, float halfZ, float yawRad,
                                         float height, int isFloor) {
    if (halfX < 0.04f || halfZ < 0.04f) return;
    if (isFloor) mr_scene_take_floor(topY);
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

static float mr_scene_support_room(float x, float z, float footY, float maxStepUp);

/* Open, level palms are platforms (docs/mixed-reality.md "Standing on your palm"): a
 * palm-sized disc at each hand, its normal the palm's. A fist (the grip) is not one,
 * nor a hand holding a figure, nor one tilted past 35 degrees. */
struct MrPalm {
    bool  has, prevHas, valid;
    float c[3], n[3], q[4];
    float prevC[3], prevQ[4];
    float vel[3];
};
static MrPalm s_palm[2];
static constexpr float MR_PALM_RADIUS   = 0.075f;
static constexpr float MR_PALM_OFFSET   = 0.035f;   /* palm skin from the grip's centre */
static constexpr float MR_PALM_LEVEL_NY = 0.819f;   /* cos 35 degrees */

/* the highest open palm under (x, z) no higher than footY + maxStepUp: the hand, or -1 */
static int mr_palm_support(float x, float z, float footY, float maxStepUp, float &outY) {
    int best = -1;
    for (int h = 0; h < 2; h++) {
        const MrPalm &p = s_palm[h];
        if (!p.valid) continue;
        const float y = p.c[1] - (p.n[0] * (x - p.c[0]) + p.n[2] * (z - p.c[2])) / p.n[1];
        const float dx = x - p.c[0], dy = y - p.c[1], dz = z - p.c[2];
        if (dx * dx + dy * dy + dz * dz > MR_PALM_RADIUS * MR_PALM_RADIUS) continue;
        if (y > footY + maxStepUp) continue;
        if (best < 0 || y > outY) { best = h; outY = y; }
    }
    return best;
}

/* the highest table-like top under (x, z) no higher than maxY: the scanned mesh, else
 * Space Setup's boxes; 25 cm over the floor at least, and flat round the point */
static bool mr_table_at(float x, float z, float maxY, float &outY) {
    const float minY = s_sceneFloorY + 0.25f;
    auto topAt = [&](float px, float pz, float &y) -> bool {
        if (mr_mesh_present()) return mr_mesh_ground_at(px, pz, minY, maxY, y);
        bool found = false;
        for (int i = 0; i < s_platformCount; i++) {
            const MrScenePlatform &p = s_platforms[i];
            if (p.isFloor || p.topY > maxY || p.topY < minY || (found && p.topY <= y)) continue;
            const float dx = px - p.cx, dz = pz - p.cz;
            const float lx =  dx * p.cosY + dz * p.sinY;
            const float lz = -dx * p.sinY + dz * p.cosY;
            if (std::fabs(lx) <= p.halfX && std::fabs(lz) <= p.halfZ) { y = p.topY; found = true; }
        }
        return found;
    };
    float y0;
    if (!topAt(x, z, y0)) return false;
    /* not a lamp or a bottle: three of four points 8 cm round it are the same top */
    static const float off[4][2] = { { 0.08f, 0.0f }, { -0.08f, 0.0f }, { 0.0f, 0.08f }, { 0.0f, -0.08f } };
    int flat = 0;
    for (int k = 0; k < 4; k++) {
        float y;
        if (topAt(x + off[k][0], z + off[k][1], y) && std::fabs(y - y0) < 0.03f) flat++;
    }
    if (flat < 3) return false;
    outY = y0;
    return true;
}

extern "C" float vr_mr_scene_support_y(float x, float z, float footY, float maxStepUp) {
    float best = mr_scene_support_room(x, z, footY, maxStepUp);
    float py;
    if (mr_palm_support(x, z, footY, maxStepUp, py) >= 0 && py > best) best = py;
    return best;
}

static float mr_scene_support_room(float x, float z, float footY, float maxStepUp) {
    float best = s_sceneFloorY;
    const float ceiling = footY + maxStepUp;
    if (mr_mesh_present()) {
        /* the feet: the middle and four points 2 cm round it, so a figure on an edge
         * or over a crack in the scan keeps its footing */
        static const float off[5][2] = { { 0.0f, 0.0f }, { 0.02f, 0.0f }, { -0.02f, 0.0f }, { 0.0f, 0.02f }, { 0.0f, -0.02f } };
        for (int k = 0; k < 5; k++) {
            float y;
            if (mr_mesh_ground_at(x + off[k][0], z + off[k][1], best, ceiling, y)) best = y;
        }
        return best;
    }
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

    /* The scanned mesh: push out of steep triangles (furniture sides, lamps, walls)
     * between the knees and the head; anything lower is a step the figure walks up */
    if (mr_mesh_present()) {
        const float kneeY = pos[1] + maxStepUp;
        const float sampleY[2] = { kneeY + 0.02f, pos[1] + std::max(maxStepUp + 0.04f, r * 3.0f) };
        for (int iter = 0; iter < 2; iter++) {
            mr_mesh_visit(pos[0] - r, pos[2] - r, pos[0] + r, pos[2] + r, [&](int ti) {
                const MrMeshTri &t = s_meshTris[ti];
                if (t.n[1] >= MR_MESH_WALKABLE_NY || t.maxY <= kneeY || t.minY > sampleY[1] + r) return;
                for (int s = 0; s < 2; s++) {
                    const float p[3] = { pos[0], sampleY[s], pos[2] };
                    float q[3];
                    mr_closest_on_tri(p, t.v[0], t.v[1], t.v[2], q);
                    if (q[1] <= kneeY) continue;
                    float dx = p[0] - q[0], dz = p[2] - q[2];
                    const float dy = p[1] - q[1];
                    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d >= r) continue;
                    float hl = std::sqrt(dx * dx + dz * dz);
                    if (hl < 1e-4f) {
                        /* right on the surface: out along the side's own facing */
                        const float nl = std::sqrt(t.n[0] * t.n[0] + t.n[2] * t.n[2]);
                        if (nl < 1e-4f) continue;
                        dx = t.n[0] / nl; dz = t.n[2] / nl; hl = 1.0f;
                    } else {
                        dx /= hl; dz /= hl;
                    }
                    const float push = r - d;
                    pos[0] += dx * push;
                    pos[2] += dz * push;
                    break;
                }
            });
        }
    }

    /* Push out of sides of solid furniture boxes taller than step-up height */
    for (int i = 0; !mr_mesh_present() && i < s_platformCount; i++) {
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

struct MrPluckCandidate {
    int   entityId;
    int   isBond;
    float playPos[3];
    float heightM;   /* full body height in play-space metres for full-body capsule targeting */
    int   hasPlayPos;
};

static GevrMrRoomActor s_roomActors[VR_MR_ROOM_MAX_ACTORS];
static MrPluckCandidate s_cands[MR_MAX_CANDIDATES];
static int              s_candCount = 0;

static float s_prevTip[2][3];
static bool  s_prevTipValid[2] = { false, false };
static float s_handVel[2][3]   = {};
/* a hand's speed (play metres a second), smoothed: a put-down is gentle under VR_MR_PLACE_MPS */
static void mr_hand_track(int h, const float at[3], float dt) {
    if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;
    for (int k = 0; k < 3; k++) {
        s_handVel[h][k] = s_prevTipValid[h] ? s_handVel[h][k] * 0.55f + (at[k] - s_prevTip[h][k]) / dt * 0.45f : 0.0f;
        s_prevTip[h][k] = at[k];
    }
    s_prevTipValid[h] = true;
}
static int   s_prevGrip[2]     = { 0, 0 };
static int   s_hoverKind[2]    = { 0, 0 }; /* 0 none, 1 candidate, 2 room actor, 3 a toy, 4 the copy on the other palm */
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
static unsigned int s_roomClearCount = 0u;
static float s_handCurl[2]       = { 0.0f, 0.0f }; /* each hand: 0 = open, 0.45 = hover pinch, 1 = gripping/holding */
/* playing (input.c: a stick pushed or a trigger held), and how long since: the hands point and
 * pluck only after a quiet moment (owner, 2026-12-21: pointing at characters "seems to interfere
 * and distract while you're trying to actually play the game in diorama mode") */
#define VR_MR_PLUCK_QUIET_S 0.75f
static int   s_playBusy  = 0;
static float s_playQuiet = VR_MR_PLUCK_QUIET_S;
extern "C" void vr_mr_pluck_note_play(int busy) { s_playBusy = busy ? 1 : 0; }
/* the one hand that points (owner, 2026-12-21: "we only have one laser pointer in the menus,
 * the active one... maybe it's based on motion and button presses"): the hand whose grip was
 * last squeezed, or the one moving while the other is still. The other hand neither points
 * nor plucks; squeezing its grip makes it the pointing one at once. */
static int   s_activeHand = 0;
#define VR_MR_ACTIVE_MOVE_MPS 0.45f
/* a hand points at a figure now (its ring and ray drawn) */
extern "C" int vr_mr_pluck_hovering(void) { return (s_hoverKind[0] != 0 || s_hoverKind[1] != 0) ? 1 : 0; }
extern "C" int vr_mr_pluck_pointing(int hand) { return hand >= 0 && hand <= 1 && s_hoverKind[hand] != 0 ? 1 : 0; }
extern "C" int vr_mr_pluck_active_hand(void) { return s_activeHand; }
/* A spectator's variation on the one pluck (gevr_spectator.c): its trigger makes a hand the
 * pointing one, as a squeeze does; a hand holding its board beside the table neither points nor
 * plucks nor catches; and the board a hand's pointer meets hides the figures past it */
extern "C" void vr_mr_pluck_point(int hand) { if (hand >= 0 && hand <= 1) s_activeHand = hand; }
static int s_handBusy[2];
static float s_handBoard[2];   /* metres along the pointer, 0 not on the board */
extern "C" void vr_mr_pluck_hand_board(int hand, float metres) { if (hand >= 0 && hand <= 1) s_handBoard[hand] = metres > 0.0f ? metres : 0.0f; }
extern "C" void vr_mr_pluck_hand_busy(int hand, int busy) { if (hand >= 0 && hand <= 1) s_handBusy[hand] = busy ? 1 : 0; }
static bool mr_hand_busy(int h) { return s_specStereo && s_handBusy[h]; }

static inline void mr_quat_inv_rotate(const float q[4], const float v[3], float out[3]) {
    const float qi[4] = { -q[0], -q[1], -q[2], q[3] };
    mr_quat_rotate(qi, v, out);
}

/* a hand closed on a figure (not one standing on its palm) */
static bool mr_hand_fist(int h) {
    return h >= 0 && h <= 1 && s_copyEntity[h] >= 0 && !s_figStand[h];
}

/* each frame: where the palms are, and which can carry a figure */
static void mr_update_palms(const int grips[2], float dt) {
    for (int h = 0; h < 2; h++) {
        MrPalm &p = s_palm[h];
        p.prevHas = p.has;
        for (int k = 0; k < 3; k++) p.prevC[k] = p.c[k];
        for (int k = 0; k < 4; k++) p.prevQ[k] = p.q[k];
        p.valid = false;
        float gpos[3], gq[4];
        if (!gevrVrGripPosePlay(h, gpos, gq)) {
            p.has = false;
            continue;
        }
        /* the palm is the controller's +X side on a left hand, -X on a right one
         * (vr_input.cpp, the watch raise); h is a role, so ask which hand plays it */
        const int phys = VrLeftHandedMode ? 1 - h : h;
        const float nLocal[3] = { phys == 0 ? 1.0f : -1.0f, 0.0f, 0.0f };
        mr_quat_rotate(gq, nLocal, p.n);
        const float c[3] = { gpos[0] + p.n[0] * MR_PALM_OFFSET, gpos[1] + p.n[1] * MR_PALM_OFFSET, gpos[2] + p.n[2] * MR_PALM_OFFSET };
        for (int k = 0; k < 3; k++) {
            const float v = (p.has && dt > 0.0f) ? (c[k] - p.c[k]) / dt : 0.0f;
            p.vel[k] = p.vel[k] * 0.5f + v * 0.5f;
            p.c[k] = c[k];
        }
        for (int k = 0; k < 4; k++) p.q[k] = gq[k];
        p.has = true;
        p.valid = !grips[h] && !mr_hand_fist(h) && !s_grabbing && p.n[1] >= MR_PALM_LEVEL_NY;
    }
}

/* the palms for the game's ragdoll to land on (gevr_house_figures.c): hand h's open palm, its
 * middle and turn (play space), when it can carry a figure */
extern "C" int vr_mr_palm_pose(int hand, float c[3], float n[3]) {
    if (hand < 0 || hand > 1 || !s_palm[hand].has || !s_palm[hand].valid) return 0;
    for (int k = 0; k < 3; k++) c[k] = s_palm[hand].c[k];
    for (int k = 0; k < 3; k++) n[k] = s_palm[hand].n[k];
    return 1;
}

static void mr_queue_haptic(int hand, float amp, float dur) {
    if (hand < 0 || hand > 1) return;
    if (amp > s_hapticAmp[hand]) {
        s_hapticAmp[hand] = amp;
        s_hapticDur[hand] = dur;
    }
}

/* a figure between a hand's pinch and his body, feet to head (or his height up, standing) */
static float mr_fig_reach(int slot, const float p[3]) {
    float top[3] = { s_copyFeet[slot][0], s_copyFeet[slot][1] + MR_COPY_H(slot), s_copyFeet[slot][2] };
    if (s_figBody[slot] && !s_figStand[slot]) for (int k = 0; k < 3; k++) top[k] = s_figHead[slot][k];
    const float *a = s_copyFeet[slot];
    const float ab[3] = { top[0] - a[0], top[1] - a[1], top[2] - a[2] };
    const float abab = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2];
    const float s = abab > 1e-9f ? mr_clamp(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1] + (p[2] - a[2]) * ab[2]) / abab, 0.0f, 1.0f) : 0.0f;
    const float d[3] = { p[0] - a[0] - ab[0] * s, p[1] - a[1] - ab[1] * s, p[2] - a[2] - ab[2] * s };
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

/* a toy, or the figure standing on the other hand's palm, into hand h: pinched as any grab,
 * his body going on from where it is (a standing one's made where he stands) */
static void mr_fig_take(int h, int from) {
    if (h < 0 || h > 1 || from < 0 || from >= VR_MR_COPY_SLOTS || from == h || s_copyEntity[from] < 0) return;
    if (s_copyEntity[h] >= 0) mr_fig_let_go(h);
    mr_fig_move(from, h);
    s_figStand[h] = 0;
    s_copyAge[h] = 0.0f;
    mr_queue_haptic(h, 0.55f, 0.05f);
    MR_LOGI("mr_room: hand %d took figure %d from %s %d", h, s_copyEntity[h], from < 2 ? "the palm of hand" : "toy slot", from);
}

static int mr_alloc_room_actor(int entityId, int isBond, const float pos[3], float yaw);

/* a slot's figure on his feet in the room at at facing yaw, put down or got up: his own chr on
 * the game's AI in the room's house (gevr_house_figures.c), solo's or a copy (gevr_toys.c); a
 * live figure the copies had no room for stands as he is in the game */
static void mr_fig_stand_room(int slot, const float at[3], float yaw) {
    const int id = s_copyEntity[slot];
    if (mr_fig_own(id) && mr_alloc_room_actor(id, id == 0, at, yaw) >= 0) {
        MR_LOGI("mr_room: figure %d on his feet in the room: his own chr there", id);
        mr_copy_drop(slot);
        return;
    }
    const int t = slot >= VR_MR_TOY_FIRST ? slot : mr_toy_slot();
    if (t < 0) { mr_copy_drop(slot); return; }
    mr_fig_move(slot, t);
    mr_fig_stand(t, at, yaw);
    s_copyAge[t] = 0.0f;
    s_copySeq[t] = ++s_copySeqNext;
    MR_LOGI("mr_room: figure %d stands where he was put down (slot %d)", id, t);
}

/* he gets up where he lay (vr_mr.h): his spot is under his hips, on what holds him there. He
 * stands for all the rest of this file (a hand takes him as one standing) and his body draws */
extern "C" int vr_mr_fig_rise(int slot, const float hips[3], float yaw) {
    if (slot < VR_MR_TOY_FIRST || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0 || !hips) return slot;
    const int palm = mr_fig_palm(slot);
    if (palm >= 0) {
        float py = 0.0f;
        mr_fig_move(slot, palm);
        mr_fig_stand(palm, s_palm[palm].c, yaw);
        s_figPalmYawRel[palm] = mr_hand_heading(s_palm[palm].q, py) ? yaw - py : 0.0f;
        s_figRise[palm] = MR_RISE_PALM;
        MR_LOGI("mr_room: figure %d gets up on hand %d", s_copyEntity[palm], palm);
        return palm;
    }
    float at[3] = { hips[0], hips[1], hips[2] };
    const float low = std::fmin(hips[1], std::fmin(s_copyFeet[slot][1], s_figHead[slot][1]));
    const float sup = mr_scene_support_room(hips[0], hips[2], hips[1], 0.0f);
    int on = MR_RISE_AWAY;
    if (mr_point_in_return_zone(hips) && low - sup > VR_MR_PLACE_GAP_M) on = MR_RISE_LEVEL;   /* on the map, over the table */
    else if (low - sup < VR_MR_RISE_GAP_M) on = MR_RISE_ROOM;
    at[1] = on == MR_RISE_ROOM ? sup : low;
    mr_fig_stand(slot, at, yaw);
    s_figRise[slot] = on;
    if (on == MR_RISE_LEVEL) mr_play_to_world(at, s_toyLevelAt[slot]);
    MR_LOGI("mr_room: figure %d gets up %s (slot %d)", s_copyEntity[slot],
            on == MR_RISE_ROOM ? "in the room" : on == MR_RISE_LEVEL ? "on the table's level" : "where he lay", slot);
    return slot;
}

extern "C" int vr_mr_fig_risen(int slot, const float feet[3], float yaw) {
    if (slot < 0 || slot >= VR_MR_COPY_SLOTS || s_copyEntity[slot] < 0 || !s_figRise[slot] || !feet) return 1;
    const int on = s_figRise[slot];
    if (on == MR_RISE_LEVEL || on == MR_RISE_AWAY) return 0;
    s_figRise[slot] = MR_RISE_NONE;
    if (on == MR_RISE_PALM) return 1;   /* he stands in the palm's middle, as one put there */
    const float at[3] = { feet[0], s_copyFeet[slot][1], feet[2] };
    mr_fig_stand_room(slot, at, yaw);
    return 1;
}

/* hand h lets go of its figure, his feet where they are: put down gently and upright on the
 * other hand's open palm or on something in the room, he stands there (solo on the room's
 * floor: his own chr on the game's AI); over the table, back on it; else he falls, a body */
static void mr_fig_put_down(int h, const float holdTip[3]) {
    const float *v = s_handVel[h];
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const bool upright = !s_figBody[h] || s_figUp[h][1] > VR_MR_PLACE_UP;
    const bool gentle = upright && speed < VR_MR_PLACE_MPS;
    const float *feet = s_copyFeet[h];
    const int o = 1 - h;
    const MrPalm &pm = s_palm[o];
    const float fx = feet[0] - pm.c[0], fz = feet[2] - pm.c[2], fy = feet[1] - pm.c[1];
    if (gentle && pm.has && pm.valid && s_copyEntity[o] < 0
        && fx * fx + fz * fz < (MR_PALM_RADIUS + 0.03f) * (MR_PALM_RADIUS + 0.03f) && fy > -VR_MR_PLACE_GAP_M && fy < VR_MR_PLACE_GAP_M) {
        float py = 0.0f;
        const float yaw = s_figYaw[h];
        mr_fig_move(h, o);
        mr_fig_stand(o, pm.c, yaw);
        s_figPalmYawRel[o] = mr_hand_heading(pm.q, py) ? yaw - py : 0.0f;
        mr_queue_haptic(o, 0.35f, 0.04f);
        MR_LOGI("mr_room: figure %d stands on hand %d", s_copyEntity[o], o);
        return;
    }
    if (gentle && mr_point_in_return_zone(holdTip)) {
        MR_LOGI("mr_room: figure %d put back on the table", s_copyEntity[h]);
        mr_copy_drop(h);
        mr_queue_haptic(h, 0.35f, 0.04f);
        return;
    }
    const float sup = mr_scene_support_room(feet[0], feet[2], feet[1], VR_MR_PLACE_GAP_M);   /* within 4 cm over his feet */
    if (gentle && feet[1] - sup < VR_MR_PLACE_GAP_M) {
        const float at[3] = { feet[0], sup, feet[2] };
        const float yaw = s_figYaw[h];
        mr_fig_stand_room(h, at, yaw);
        mr_queue_haptic(h, 0.30f, 0.04f);
        return;
    }
    mr_fig_let_go(h);
    mr_queue_haptic(h, 0.25f, 0.03f);
}

extern "C" int vr_mr_pluck_take_haptic(int hand, float *ampOut, float *durOut) {
    if (hand < 0 || hand > 1 || s_hapticAmp[hand] <= 0.0f) return 0;
    if (ampOut) *ampOut = s_hapticAmp[hand];
    if (durOut) *durOut = s_hapticDur[hand];
    s_hapticAmp[hand] = 0.0f;
    s_hapticDur[hand] = 0.0f;
    return 1;
}

extern "C" void vr_mr_room_clear(void) {
    mr_copy_drop_all();
    std::memset(s_roomActors, 0, sizeof(s_roomActors));
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) s_roomActors[i].heldHand = -1;
    s_candCount = 0;
    s_hoverKind[0] = s_hoverKind[1] = 0;
    s_hoverIdx[0]  = s_hoverIdx[1]  = -1;
    s_lastHoverId[0] = s_lastHoverId[1] = -1;
    s_heldOverReturn[0] = s_heldOverReturn[1] = false;
    s_gripHoldTime[0] = s_gripHoldTime[1] = 0.0f;
    s_gripPluckDone[0] = s_gripPluckDone[1] = false;
    s_handCurl[0] = s_handCurl[1] = 0.0f;
    s_palm[0].has = s_palm[0].prevHas = s_palm[0].valid = false;
    s_palm[1].has = s_palm[1].prevHas = s_palm[1].valid = false;
    s_dioSliding = false;
    s_roomClearCount++;
}

extern "C" unsigned int vr_mr_room_clear_count(void) {
    return s_roomClearCount;
}

extern "C" void vr_mr_reset_scene(void) {
    vr_mr_room_clear();
    s_dioPlaceSet = false;
    s_dioUserYaw = 0.0f;
    s_dioStageYawSet = false;
    s_dioSpecPanX = 0.0f;
    s_dioSpecPanZ = 0.0f;
    s_dioSpecAutoFitDone = false;
    mr_queue_haptic(0, 0.45f, 0.05f);
    MR_LOGI("mr_room: scene reset (all plucked characters returned & diorama spin cleared)");
}

extern "C" int vr_mr_world_to_play(const float worldPos[3], float outPlay[3]) {
    if (!vr_mr_diorama_active() || !s_dioPlaced || !s_dioFocusValid || !worldPos || !outPlay) {
        return 0;
    }
    const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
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

/* ...and back: the level's spot shown at a play-space point */
static bool mr_play_to_world(const float play[3], float outWorld[3]) {
    if (!vr_mr_diorama_active() || !s_dioPlaced || !s_dioFocusValid) return false;
    const float units = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE;
    float wRight[3], wBack[3];
    mr_diorama_world_basis(wRight, wBack);
    const float cd = std::cos(s_dioYaw), sd = std::sin(s_dioYaw);
    const float px = play[0] - s_dioPos[0], pz = play[2] - s_dioPos[2];
    const float tx = (px * cd - pz * sd) * units, tz = (px * sd + pz * cd) * units;
    outWorld[0] = s_dioFocus[0] + tx * wRight[0] + tz * wBack[0];
    outWorld[1] = s_dioFloorY + (play[1] - s_dioPos[1]) * units;
    outWorld[2] = s_dioFocus[2] + tx * wRight[2] + tz * wBack[2];
    return true;
}

static bool mr_point_in_return_zone(const float p[3]) {
    const int m = vr_mr_mode();
    if (m == GEVR_MR_DIORAMA && s_dioPlaced) {
        const float r = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
        const float cd = std::cos(s_dioYaw);
        const float sd = std::sin(s_dioYaw);
        const float dx = p[0] - s_dioPos[0];
        const float dy = p[1] - s_dioPos[1];
        const float dz = p[2] - s_dioPos[2];
        const float lx =  dx * cd - dz * sd;
        const float lz =  dx * sd + dz * cd;
        return std::fabs(lx) <= r + 0.04f && std::fabs(lz) <= r + 0.04f && dy >= -0.10f && dy <= 0.45f;
    }
    return false;
}

extern "C" void vr_mr_pluck_begin_frame(void) {
    s_candCount = 0;
}

extern "C" void vr_mr_pluck_add_candidate(int entityId, int isBond,
                                          const float worldPos[3], const float viewPos[3],
                                          float visScale) {
    /* online (read-only) too: there a pluck takes a copy (s_copyEntity), chr.c gevrMrRoomTick */
    if (!vr_mr_active() || vr_mr_mode() != GEVR_MR_DIORAMA || s_candCount >= MR_MAX_CANDIDATES) return;
    if (vr_mr_room_is_plucked(entityId)) return;

    MrPluckCandidate &c = s_cands[s_candCount];
    std::memset(&c, 0, sizeof(c));
    c.entityId = entityId;
    c.isBond = isBond ? 1 : 0;

    if (vr_mr_diorama_active() && worldPos) {
        if (vr_mr_world_to_play(worldPos, c.playPos)) {
            /* Keep only candidates inside the visible diorama tabletop */
            const float r = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
            const float cd = std::cos(s_dioYaw);
            const float sd = std::sin(s_dioYaw);
            const float dx = c.playPos[0] - s_dioPos[0];
            const float dz = c.playPos[2] - s_dioPos[2];
            const float lx =  dx * cd - dz * sd;
            const float lz =  dx * sd + dz * cd;
            if (std::fabs(lx) <= r + 0.05f && std::fabs(lz) <= r + 0.05f) {
                const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
                c.heightM = mr_clamp(1.90f / scale, 0.05f, 0.45f);
                c.hasPlayPos = 1;
                s_candCount++;
            }
        }
    }
    (void)viewPos;
    (void)visScale;
}

/* a figure put down on the room's floor, solo: a room actor there, his own chr on the game's
 * AI once gevr_house_figures.c has him in the room's house */
static int mr_alloc_room_actor(int entityId, int isBond, const float pos[3], float yaw) {
    int slot = -1;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].entityId == entityId) {
            slot = i;
            break;
        }
        if (!s_roomActors[i].active && slot < 0) slot = i;
    }
    if (slot < 0) {
        /* the oldest dead guard's place, if they are all out */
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
    a.state = VR_MR_ROOM_ACTOR_GROUND;
    a.heldHand = -1;
    a.heightM = VR_MR_HELD_FIGURE_M; /* 30 cm action-figure height in real room */
    a.pos[0] = pos[0]; a.pos[1] = pos[1]; a.pos[2] = pos[2];
    a.hp = 100.0f;
    a.yaw = yaw;
    return slot;
}

/* the hands off the table: their grips, speeds and palms forgotten */
static void mr_hands_forget(void) {
    for (int h = 0; h < 2; h++) {
        s_prevGrip[h] = 0;
        s_hoverKind[h] = 0;
        s_prevTipValid[h] = false;
        s_palm[h].valid = s_palm[h].has = false;
    }
}

/* seconds since hand h's grip last closed (a toy is caught only by a fresh squeeze) */
static void mr_grip_squeeze_age(int h, const int grips[2], float dt) {
    s_gripSqueezeAge[h] = (grips[h] && !s_prevGrip[h]) ? 0.0f : std::min(s_gripSqueezeAge[h] + dt, 10.0f);
}

/* Hand h's figure, the same for a player's hands and a spectator's (owner, 2026-12-21:
 * "consistency, polish, no duplication of code"): one standing on its open palm, one held, or a
 * toy caught by the empty hand closing on him. True when that was the hand's frame. */
static bool mr_hand_figure(int h, const int grips[2], bool bothGrips, float dt, const float holdTip[3], const float pinch[3]) {
    if (s_copyEntity[h] >= 0 && s_figStand[h]) {
        /* standing on this open hand: closed on him, he is pinched up again; the palm
         * tilted or gone, he falls off it (owner, 2026-12-21: "there's snap out of
         * existence instantly"); else he rides it, turning with it (mr_hands_finish) */
        s_copyAge[h] += dt;
        const MrPalm &pm = s_palm[h];
        if (grips[h] && !s_prevGrip[h]) {
            s_figStand[h] = 0;
            s_figRise[h] = MR_RISE_NONE;
            s_gripPluckDone[h] = true;
            mr_queue_haptic(h, 0.55f, 0.05f);
        } else if (!pm.has || !pm.valid) {
            MR_LOGI("mr_room: figure %d slid off the palm of hand %d", s_copyEntity[h], h);
            s_figStand[h] = 0;
            s_figRise[h] = MR_RISE_NONE;
            mr_fig_let_go(h);
        }
        return true;
    }
    if (s_copyEntity[h] >= 0) {
        /* held: the game's ragdoll hangs from the pinch (vr_mr_figure_state) */
        s_copyAge[h] += dt;
        s_heldOverReturn[h] = mr_point_in_return_zone(holdTip);
        if (!grips[h] || bothGrips) {
            /* both grips right after a pluck: the two-hand grab of the table, and he goes
             * back; later, let go of as he is */
            if (bothGrips && s_copyAge[h] < 0.22f) mr_copy_drop(h);
            else if (bothGrips) mr_fig_let_go(h);
            else mr_fig_put_down(h, holdTip);
            s_gripHoldTime[h] = 0.0f;
            s_gripPluckDone[h] = bothGrips;   /* an open grip may pluck again at once */
        } else if (!s_figBody[h]) {
            mr_fig_hang(h, pinch);
        }
        return true;
    }
    /* a toy caught: this empty hand closing on him, in the air or lying, the other hand not
     * closed on a figure */
    if (grips[h] && !s_gripPluckDone[h] && s_gripSqueezeAge[h] < VR_MR_TOY_CATCH_S && !bothGrips && !mr_hand_fist(1 - h)) {
        int best = -1;
        float bestD = VR_MR_TOY_CATCH_M;
        for (int t = VR_MR_TOY_FIRST; t < VR_MR_COPY_SLOTS; t++) {
            if (s_copyEntity[t] < 0) continue;
            const float dist = mr_fig_reach(t, pinch);
            if (dist < bestD) { bestD = dist; best = t; }
        }
        if (best >= 0) {
            mr_fig_take(h, best);
            s_gripPluckDone[h] = true;
            s_lastHoverId[h] = -1;
            return true;
        }
    }
    return false;
}

/* after the hands' figures, each frame: each glove's curl, the palms, and a figure standing on
 * an open palm riding it, turning with it */
static void mr_hands_finish(const int grips[2], float dt) {
    /* Smoothly animate each gloved hand's curl (open -> hover pinch -> closed fist) */
    for (int h = 0; h < 2; h++) {
        const float targetCurl = (mr_hand_fist(h) || grips[h] || s_grabbing) ? 1.0f : (s_hoverKind[h] != 0 ? 0.42f : 0.0f);
        const float rate = mr_clamp(dt * 14.0f, 0.0f, 1.0f);
        s_handCurl[h] += (targetCurl - s_handCurl[h]) * rate;
    }
    mr_update_palms(grips, dt);
    for (int h = 0; h < 2; h++) {
        const MrPalm &pm = s_palm[h];
        if (s_copyEntity[h] < 0 || !s_figStand[h] || !pm.has || !pm.valid) continue;
        float py, yaw = s_figYaw[h];
        if (mr_hand_heading(pm.q, py)) yaw = py + s_figPalmYawRel[h];
        mr_fig_stand(h, pm.c, yaw);
    }
}

/* what hand h points at (the figure its ring is on): his entity (vr_mr.h vr_mr_copy_held's), and
 * where its ring is; -1 at nothing. A spectator's trigger follows the player pointed at. */
extern "C" int vr_mr_pluck_pointed(int hand, float at[3]) {
    if (hand < 0 || hand > 1 || s_hoverKind[hand] == 0) return -1;
    const int i = s_hoverIdx[hand];
    int id = -1;
    if (s_hoverKind[hand] == 1 && i >= 0 && i < s_candCount) id = s_cands[i].entityId;
    else if (s_hoverKind[hand] == 2 && i >= 0 && i < VR_MR_ROOM_MAX_ACTORS) id = s_roomActors[i].entityId;
    else if ((s_hoverKind[hand] == 3 || s_hoverKind[hand] == 4) && i >= 0 && i < VR_MR_COPY_SLOTS) id = s_copyEntity[i];
    if (id >= 0 && at) for (int k = 0; k < 3; k++) at[k] = s_hoverPos[hand][k];
    return id;
}

extern "C" void vr_mr_pluck_input(int leftGrip, int rightGrip, float dt) {
    if (dt <= 0.0f || dt > 0.1f) dt = 1.0f / 60.0f;


    if (!vr_mr_active() || vr_mr_mode() != GEVR_MR_DIORAMA) {
        mr_copy_drop_all();
        mr_hands_forget();
        s_dioSliding = false;
        return;
    }

    const int grips[2] = { leftGrip ? 1 : 0, rightGrip ? 1 : 0 };
    s_playQuiet = s_playBusy ? 0.0f : std::min(s_playQuiet + dt, 10.0f);
    {
        float sp[2];
        for (int h = 0; h < 2; h++)
            sp[h] = std::sqrt(s_handVel[h][0] * s_handVel[h][0] + s_handVel[h][1] * s_handVel[h][1] + s_handVel[h][2] * s_handVel[h][2]);
        for (int h = 0; h < 2; h++) {
            /* motion picks the hand only while no grip is squeezed: a squeezed one keeps it */
            if (!grips[0] && !grips[1] && sp[h] > VR_MR_ACTIVE_MOVE_MPS && sp[h] > 2.5f * sp[1 - h]) s_activeHand = h;
        }
        for (int h = 0; h < 2; h++) {
            if (grips[h] && !s_prevGrip[h]) s_activeHand = h;   /* a squeeze wins over motion */
            mr_grip_squeeze_age(h, grips, dt);
        }
    }
    /* both grips move the table, unless a hand already holds a figure (owner, 2026-12-21:
     * "we should be able to pluck with both hands"): a figure in each hand is two plucks */
    const bool bothGrips = (grips[0] && grips[1] && !vr_mr_hand_holding(0) && !vr_mr_hand_holding(1))
                           || vr_mr_is_grabbing();

    /* 1. Either hand plucks (owner, 2026-12-21: both hands drawn, both pluck). The main
     *    hand's trigger still aims and fires; its grip takes a figure only when it is on one. */
    for (int h = 0; h < 2; h++) {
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
        /* the grip's centre, where the drawn hand's palm is (gevrMrRenderOffHand) */
        const float holdTip[3] = { gpos[0], gpos[1], gpos[2] };
        float pinch[3];
        mr_pinch_point(holdTip, gquat, pinch);

        mr_hand_track(h, holdTip, dt);
        if (mr_hand_busy(h) && grips[h]) s_gripPluckDone[h] = true;   /* its grip is the board's */

        if (mr_hand_figure(h, grips, bothGrips, dt, holdTip, pinch)) {
            s_prevGrip[h] = grips[h];
            continue;
        }

        /* one hand on the base ring slides the Diorama along the table (that hand's alone) */
        if (s_dioSliding && s_dioSlideHand == h) {
            if (bothGrips) {
                s_dioSliding = false;   /* the two-grip grab takes over */
            } else if (!grips[h]) {
                s_dioSliding = false;
                mr_dio_settle();
            } else {
                s_dioPos[0] += holdTip[0] - s_dioSlideLast[0];
                s_dioPos[2] += holdTip[2] - s_dioSlideLast[2];
                mr_dio_find_snap();
                if (s_dioSnapValid) s_dioPos[1] = s_dioSnapY;   /* it rides the top */
            }
            for (int k = 0; k < 3; k++) s_dioSlideLast[k] = holdTip[k];
            s_gripPluckDone[h] = true;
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

        /* one pluck at a time (owner, 2026-12-21: "you should only be able to grab with one
         * hand at a time... You can pluck the same character with both hands and have a copy
         * in each hand"): while the other hand holds a figure, this one neither points nor
         * plucks. Nor while playing: a grip squeezed then plucks nothing until it opens again. */
        if (mr_hand_fist(1 - h) || s_playQuiet < VR_MR_PLUCK_QUIET_S || h != s_activeHand || mr_hand_busy(h)) {
            if (grips[h]) s_gripPluckDone[h] = true;
            s_lastHoverId[h] = -1;
            s_prevGrip[h] = grips[h];
            continue;
        }

        /* Find best hoverable target: already-plucked room actors OR un-plucked Diorama/Window candidates.
         * Test against each character's FULL vertical body capsule (boots to head) with a generous
         * grab/pointer cone + sticky hysteresis so aiming anywhere on their body locks on effortlessly! */
        float bestScore = 1e9f;
        int bestKind = 0;
        int bestIdx = -1;
        float bestPt[3] = {};
        bool bestUsedRay = false;
        const float boardM = s_specStereo ? s_handBoard[h] : 0.0f;

        auto scoreCapsule = [&](const float pBot[3], float heightM, const float centerPt[3],
                                float directRad, float rayRad, float maxRayDist,
                                int kind, int idx, int uniqueId) {
            const float L = std::max(0.04f, heightM);
            if (boardM > 0.0f) {
                /* the pointer is on a spectator's board: only a figure before it (measured as
                 * gevr_spectator.c does, hand to ring), and one the pointer really meets */
                const float bx = centerPt[0] - gpos[0], by = centerPt[1] - gpos[1], bz = centerPt[2] - gpos[2];
                if (std::sqrt(bx * bx + by * by + bz * bz) >= boardM) return;
                directRad = std::min(directRad, 0.05f);
                rayRad = 0.015f;
            }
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
            const float coneR = (rayRad + t * (boardM > 0.0f ? 0.035f : 0.085f)) * stickyMul;
            if (perp <= coneR) {
                const float sc = 0.30f + perp + t * 0.04f + stickyBias;
                if (sc < bestScore) {
                    bestScore = sc; bestKind = kind; bestIdx = idx;
                    bestPt[0] = centerPt[0]; bestPt[1] = centerPt[1]; bestPt[2] = centerPt[2];
                    bestUsedRay = true;
                }
            }
        };

        /* Figures standing in the room on the game's AI (solo's room actors) */
        for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
            if (!s_roomActors[i].active || s_roomActors[i].state != VR_MR_ROOM_ACTOR_GROUND) continue;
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

        /* the toys, lying, standing or flying (3), and the figure standing on the other hand's
         * palm (4) (owner, 2026-12-21: "once I put a character on my hand... I can't pluck him
         * from my hand") */
        for (int t = VR_MR_TOY_FIRST; t < VR_MR_COPY_SLOTS; t++) {
            if (s_copyEntity[t] < 0) continue;
            const float *f = s_copyFeet[t];
            const float top = (s_figBody[t] && !s_figStand[t]) ? std::max(s_figHead[t][1], f[1] + 0.06f) : f[1] + MR_COPY_H(t);
            const float mid[3] = { f[0], 0.5f * (f[1] + top), f[2] };
            scoreCapsule(f, top - f[1], mid, 0.20f, 0.14f, 3.5f, 3, t, 3000 + t);
        }
        if (s_copyEntity[1 - h] >= 0 && s_figStand[1 - h]) {
            const int o = 1 - h;
            const float mid[3] = { s_copyFeet[o][0], s_copyFeet[o][1] + MR_COPY_H(o) * 0.5f, s_copyFeet[o][2] };
            scoreCapsule(s_copyFeet[o], MR_COPY_H(o), mid, 0.20f, 0.14f, 3.5f, 4, o, 4000 + o);
        }

        /* a fresh grip on the base ring, nothing under the hand itself: slide it */
        if (grips[h] && !s_prevGrip[h] && s_dioOnTable && s_dioPlaced && (bestKind == 0 || bestUsedRay)) {
            const float rx = holdTip[0] - s_dioPos[0], rz = holdTip[2] - s_dioPos[2];
            const float rdist = std::sqrt(rx * rx + rz * rz);
            const float dy = holdTip[1] - s_dioPos[1];
            if (std::fabs(rdist - mr_base_ring_radius()) < 0.08f && dy > -0.06f && dy < 0.12f) {
                s_dioSliding = true;
                s_dioSlideHand = h;
                s_dioAutoPlaced = false;
                for (int k = 0; k < 3; k++) s_dioSlideLast[k] = holdTip[k];
                s_gripPluckDone[h] = true;
                s_lastHoverId[h] = -1;
                mr_queue_haptic(h, 0.30f, 0.03f);
                s_prevGrip[h] = grips[h];
                continue;
            }
        }

        if (bestKind != 0) {
            s_hoverKind[h] = bestKind;
            s_hoverIdx[h]  = bestIdx;
            s_hoverPos[h][0] = bestPt[0]; s_hoverPos[h][1] = bestPt[1]; s_hoverPos[h][2] = bestPt[2];
            s_hoverRayA[h][0] = tip[0]; s_hoverRayA[h][1] = tip[1]; s_hoverRayA[h][2] = tip[2];
            s_hoverRayB[h][0] = bestPt[0]; s_hoverRayB[h][1] = bestPt[1]; s_hoverRayB[h][2] = bestPt[2];
            s_hoverDrawRay[h] = bestUsedRay;

            const int hoverUnique = (bestKind == 1) ? (1000 + s_cands[bestIdx].entityId) : (bestKind * 1000 + bestIdx);
            if (hoverUnique != s_lastHoverId[h]) {
                s_lastHoverId[h] = hoverUnique;
                mr_queue_haptic(h, 0.15f, 0.02f);
            }

            /* Single-grip pluck after a 65ms debounce so squeezing both grips together
             * for Window/Diorama move+resize never accidentally plucks a character. */
            if (grips[h] && !s_gripPluckDone[h] && s_gripHoldTime[h] >= 0.065f) {
                s_gripPluckDone[h] = true;
                if (bestKind == 2) {
                    /* off the game's AI and out of the room's house (gevr_house_figures.c sends
                     * his chr home): his body made where he stood, pinched up */
                    GevrMrRoomActor &a = s_roomActors[bestIdx];
                    if (s_copyEntity[h] >= 0) mr_fig_let_go(h);
                    s_copyEntity[h] = a.entityId;
                    s_copyAge[h] = 0.0f;
                    s_figStand[h] = 0;
                    s_figBody[h] = 0;
                    s_figYaw[h] = a.yaw;
                    mr_quat_from_yaw(a.yaw, s_copyQuat[h]);
                    for (int k = 0; k < 3; k++) s_copyFeet[h][k] = a.pos[k];
                    s_figFresh[h] = 1;
                    a.active = 0;
                    mr_queue_haptic(h, 0.55f, 0.05f);
                    MR_LOGI("mr_room: hand %d picked figure %d up off the room's floor", h, s_copyEntity[h]);
                } else if (bestKind == 3 || bestKind == 4) {
                    mr_fig_take(h, bestIdx);   /* a toy, or the figure on the other palm */
                } else if (bestKind == 1) {
                    const MrPluckCandidate &c = s_cands[bestIdx];
                    mr_fig_pluck(h, c.entityId, pinch);
                    mr_queue_haptic(h, 0.65f, 0.06f);
                    MR_LOGI("mr_room: plucked %s (id=%d) into hand %d%s", c.isBond ? "Bond" : "a figure", c.entityId, h,
                            s_mrReadOnly ? ", a copy: the game keeps him" : "");
                }
            }
        } else {
            s_lastHoverId[h] = -1;
        }
        s_prevGrip[h] = grips[h];
    }

    mr_hands_finish(grips, dt);

    /* 2. Room actors: figures put down on the room's floor, the game's own there (step 7).
     * A dead one the house never took goes after a while. */
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        GevrMrRoomActor &a = s_roomActors[i];
        if (!a.active || a.real || a.state != VR_MR_ROOM_ACTOR_DEAD) continue;
        a.deadTimer += dt;
        if (a.deadTimer > 10.0f) a.active = 0;
    }
}

extern "C" int vr_mr_room_actor_count(void) {
    int n = 0;
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active) n++;
    }
    return n;
}

/* Bond held or thrown here; a Bond landed in the room's house plays as himself there (step 7:
 * playerTick, his own controls and gunfire), so not "active" */
static bool mr_room_bond_live(void) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        const GevrMrRoomActor &a = s_roomActors[i];
        if (a.active && a.isBond)
            return a.real && (a.state == VR_MR_ROOM_ACTOR_GROUND || a.state == VR_MR_ROOM_ACTOR_DEAD);
    }
    return false;
}

extern "C" int vr_mr_room_bond_active(void) {
    if (!s_mrReadOnly) {   /* solo Bond in a hand, on a palm or a toy */
        for (int s = 0; s < VR_MR_COPY_SLOTS; s++) if (s_copyEntity[s] == 0) return 1;
    }
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].isBond) return mr_room_bond_live() ? 0 : 1;
    }
    return 0;
}

extern "C" int vr_mr_diorama_chosen(void) {
    return !s_specStereo && !s_specFlat && !s_flatPlay && vr_mr_mode() == GEVR_MR_DIORAMA ? 1 : 0;
}

/* a solo player can switch to the Diorama mid-mission: in a headset (the Play mode row and the
 * stick hold are the headset's), outside multiplayer. GEVR_HOUSE_FIGURES=live: the PC rig's
 * stand-in for a headset whose Diorama is off at the load (test_house_figures.py) */
extern "C" int gevrVrReady(void);
extern "C" int vr_mr_diorama_reachable(void) {
    if (s_mrBlockedMp || s_specStereo || s_specFlat) return 0;
    if (gevrVrReady()) return 1;
    const char *e = getenv("GEVR_HOUSE_FIGURES");
    return e && std::strcmp(e, "live") == 0;
}

extern "C" void vr_mr_room_set_real_pose(int slot, const float pos[3], float yaw, int dead) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active || !pos) return;
    GevrMrRoomActor &a = s_roomActors[slot];
    if (a.state == VR_MR_ROOM_ACTOR_HELD || a.state == VR_MR_ROOM_ACTOR_FALLING) return;
    a.real = 1;
    a.pos[0] = pos[0]; a.pos[1] = pos[1]; a.pos[2] = pos[2];
    a.vel[0] = a.vel[1] = a.vel[2] = 0.0f;
    a.yaw = yaw;
    if (dead && a.state != VR_MR_ROOM_ACTOR_DEAD) {
        a.state = VR_MR_ROOM_ACTOR_DEAD;
        a.hp = 0.0f;
        a.deadTimer = 0.0f;
    } else if (!dead) {
        a.state = VR_MR_ROOM_ACTOR_GROUND;
    }
}

extern "C" void vr_mr_room_release(int slot) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active) return;
    MR_LOGI("mr_room: %s (id=%d) let go of", s_roomActors[slot].isBond ? "Bond" : "guard", s_roomActors[slot].entityId);
    s_roomActors[slot].active = 0;
}

extern "C" int vr_mr_room_actor_live(int entityId) {
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        const GevrMrRoomActor &a = s_roomActors[i];
        if (a.active && a.entityId == entityId)
            return a.real && (a.state == VR_MR_ROOM_ACTOR_GROUND || a.state == VR_MR_ROOM_ACTOR_DEAD);
    }
    return 0;
}

extern "C" int vr_mr_room_test_drop(int entityId, int isBond, const float play[3], int falling) {
    if (!play) return -1;
    (void)falling;   /* a figure lands on his feet in the room: a fall is the ragdoll's (gevr_house_figures.c) */
    float yaw = 0.0f;
    if (s_headValid) yaw = mr_atan2(-(s_headPos[0] - play[0]), s_headPos[2] - play[2]);   /* facing you, as a pluck */
    return mr_alloc_room_actor(entityId, isBond, play, yaw);
}

extern "C" int vr_mr_fig_test_let_go(int entityId, const float play[3]) {
    const int t = play ? mr_toy_slot() : -1;
    if (t < 0) return -1;
    s_copyEntity[t] = entityId;
    s_copyAge[t] = 0.0f;
    s_copySeq[t] = ++s_copySeqNext;
    s_figStand[t] = s_figBody[t] = 0;
    s_figFresh[t] = 1;
    s_figYaw[t] = 0.0f;
    s_toyRest[t] = 0.0f;
    mr_quat_from_yaw(0.0f, s_copyQuat[t]);
    for (int k = 0; k < 3; k++) s_copyFeet[t][k] = play[k];
    return t;
}

extern "C" int vr_mr_room_is_plucked(int entityId) {
    if (mr_fig_own(entityId)) {   /* a figure in a hand or a toy left the game; online the game keeps the live one */
        for (int s = 0; s < VR_MR_COPY_SLOTS; s++) if (s_copyEntity[s] == entityId) return 1;
    }
    for (int i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        if (s_roomActors[i].active && s_roomActors[i].entityId == entityId) return 1;
    }
    return 0;
}

extern "C" int vr_mr_room_get_actor(int slot, GevrMrRoomActor *out) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active || !out) return 0;
    *out = s_roomActors[slot];
    out->onPalm = 0;
    return 1;
}

extern "C" int vr_mr_diorama_base(float pos[3], int *onTable) {
    if (!s_dioPlaced) return 0;
    if (pos) { pos[0] = s_dioPos[0]; pos[1] = s_dioPos[1]; pos[2] = s_dioPos[2]; }
    if (onTable) *onTable = s_dioOnTable ? 1 : 0;
    return 1;
}

/* a hand holding a figure (solo, online or spectating: one slot each hand) */
extern "C" int vr_mr_hand_holding(int hand) {
    return hand >= 0 && hand <= 1 && s_copyEntity[hand] >= 0 ? 1 : 0;
}

extern "C" int vr_mr_pluck_grip_busy(void) {
    if (s_dioSliding || s_copyEntity[0] >= 0 || s_copyEntity[1] >= 0) return 1;   /* a hand's figure; a toy leaves the grips free */
    return (s_hoverKind[0] != 0 || s_hoverKind[1] != 0) ? 1 : 0;
}

/*
 * Which hands draw an arm in the Diorama (gunfire.c gevrMrRenderOffHand). Bond's left watch
 * arm on the off hand (0) ONLY while it is inside the MR game world (the Diorama's
 * tabletop), hidden outside in real passthrough so the real hand is unobstructed. A
 * spectator plucks with either hand (owner, 2026-12-03: "whichever hand I have it activated
 * on, that one should have the arm model showing the gripping... the same R model, just
 * flipped and mirrored without the watch"): each of its hands also while it points (its
 * laser) or holds a player. A player's two hands both, over the table or holding a figure
 * (owner, 2026-12-21: "we should probably draw both hands"; Bond on the table holds the gun).
 */
extern "C" int vr_mr_hand_state(int hand, float *scaleOut, int *grippingOut) {
    if (!vr_mr_active() || hand < 0 || hand > 1) {
        return 0;
    }
    float gpos[3], gquat[4];
    if (!gevrVrGripPosePlay(hand, gpos, gquat)) {
        return 0;
    }
    const bool working = (s_specStereo && (s_specPtrMode[hand] != 0 || s_hoverKind[hand] != 0))
                         || vr_mr_hand_holding(hand);   /* a figure or a copy, wherever the hand is */
    if (!working && !mr_point_in_return_zone(gpos)) {
        return 0;
    }
    if (scaleOut) {
        *scaleOut = vr_mr_diorama_active()
            ? mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX)
            : 1.0f;
    }
    if (grippingOut) {
        *grippingOut = (vr_mr_hand_holding(hand) && !s_figStand[hand]) || s_handCurl[hand] > 0.55f ? 1 : 0;
    }
    return 1;
}

extern "C" int vr_mr_offhand_state(float *scaleOut, int *grippingOut) {
    return vr_mr_hand_state(0, scaleOut, grippingOut);
}

extern "C" int vr_mr_room_actor_view_mtx(int slot, float outMtx[16]) {
    if (slot < 0 || slot >= VR_MR_ROOM_MAX_ACTORS || !s_roomActors[slot].active || !outMtx) {
        return 0;
    }
    const GevrMrRoomActor &a = s_roomActors[slot];
    mr_figure_view_mtx(a.pos, nullptr, a.yaw, a.heightM, outMtx);
    return 1;
}

extern "C" int vr_mr_room_space_to_view_mtx(float unitsPerPlayM, float outMtx[16]) {
    if (!vr_mr_active() || !outMtx || unitsPerPlayM <= 1e-3f) return 0;
    const float *hp = s_camHeadValid ? s_camHeadPos  : s_headPos;
    const float *hq = s_camHeadValid ? s_camHeadQuat : s_headQuat;
    const float unscaledPerM = vr_mr_diorama_active()
        ? (mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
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
        ? (mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX) * MR_UNITS_PER_METRE)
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

extern "C" void vr_mr_set_aim_line(int on, const float from[3], const float to[3]) {
    s_aimLineOn = on && from && to && VrMrDioramaAimLine;
    if (s_aimLineOn) {
        for (int i = 0; i < 3; i++) { s_aimLine[0][i] = from[i]; s_aimLine[1][i] = to[i]; }
    }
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

#include "gevr_bitmap_font.h"

/* Text in the 5x7 font on a plane: `o` the left end of the baseline's bottom row, rt
 * and up the plane's axes, px one font pixel (metres). Appends two triangles a lit pixel. */
static void mr_emit_text(std::vector<float> &out, const char *s, const float o[3], const float rt[3],
                         const float up[3], const float nrm[3], float px) {
    for (int k = 0; s[k]; k++) {
        if (s[k] == ' ') continue;
        const unsigned char *g = mr_font_glyph(s[k]);
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (!(g[row] & (0x10 >> col))) continue;
                const float x0 = (float)(k * 6 + col) * px, y0 = (float)(6 - row) * px;
                float p[4][3];
                const float xs[4] = { x0, x0 + px, x0 + px, x0 }, ys[4] = { y0, y0, y0 + px, y0 + px };
                for (int q = 0; q < 4; q++)
                    for (int i = 0; i < 3; i++) p[q][i] = o[i] + rt[i] * xs[q] + up[i] * ys[q] + nrm[i] * 0.001f;
                const int order[6] = { 0, 1, 2, 0, 2, 3 };
                for (int j = 0; j < 6; j++) out.insert(out.end(), p[order[j]], p[order[j]] + 3);
            }
        }
    }
}

/* a flat rectangle on a plane, x0..x1 along rt and y0..y1 along up from o */
static void mr_emit_rect(std::vector<float> &out, const float o[3], const float rt[3], const float up[3],
                         float x0, float y0, float x1, float y1) {
    float p[4][3];
    const float xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
    for (int q = 0; q < 4; q++)
        for (int i = 0; i < 3; i++) p[q][i] = o[i] + rt[i] * xs[q] + up[i] * ys[q];
    const int order[6] = { 0, 1, 2, 0, 2, 3 };
    for (int j = 0; j < 6; j++) out.insert(out.end(), p[order[j]], p[order[j]] + 3);
}

/* a rectangle's edge, w thick, inside x0..x1, y0..y1 */
static void mr_emit_frame(std::vector<float> &out, const float o[3], const float rt[3], const float up[3],
                          float x0, float y0, float x1, float y1, float w) {
    mr_emit_rect(out, o, rt, up, x0, y0, x1, y0 + w);
    mr_emit_rect(out, o, rt, up, x0, y1 - w, x1, y1);
    mr_emit_rect(out, o, rt, up, x0, y0 + w, x0 + w, y1 - w);
    mr_emit_rect(out, o, rt, up, x1 - w, y0 + w, x1, y1 - w);
}

/* The names over the figures (vr_mr_spectator_tag_add): dark panels facing the head and
 * turned upright, a letter about 1.2 cm tall at arm's length (larger further off); the
 * pointed and followed ones drawn last, on top. Two close together stack, as the
 * browser's labels do (flat_spectator.cpp drawLabels): seen from the head, a panel that
 * would cover one already placed goes up over it. One draw a colour, both eyes. */
static void mr_draw_spectator_board(const float vp0[16], const float vp1[16]) {
    MrBoardFrame f;
    if (!mr_board_frame(f)) return;   /* where it stands, its size (beside the table, or where put) */
    const float *rt = f.rt, *up = f.up, *toH = f.toH, *o = f.o;
    const float px = f.px, W = f.W, H = f.H;
    const float cw = 6.0f * px, lh = 11.0f * px, pad = 2.5f * px;
    const int nameCols = 16;
    /* columns: rank 2, name 16, their health and armour bars 6, then K D PTS right-aligned
     * in 4, 4, 5 (owner, 2026-12-09: the health "seems like an important stat about their
     * status (armor too)") */
    const float xRank = pad, xName = pad + 3.0f * cw, xBar = xName + (nameCols + 1) * cw, barW = 6.0f * cw;
    const float xK = xBar + barW + 4.0f * cw, xD = xK + 4.0f * cw, xP = xD + 5.0f * cw;
    const float rows = (float)std::max(s_specBoardRows, 1);
    const float foot = s_specBoardFloor[0] ? 1.0f : 0.0f;   /* the floor line under the rows */
    static std::vector<float> panel, bar, barHi, edge, red, blue, txtW, txtG, txtD, track, hp, hpLow, ar;
    for (auto *b : { &panel, &bar, &barHi, &edge, &red, &blue, &txtW, &txtG, &txtD, &track, &hp, &hpLow, &ar }) b->clear();
    mr_emit_rect(panel, o, rt, up, 0.0f, 0.0f, W, H);
    mr_emit_frame(edge, o, rt, up, 0.0f, 0.0f, W, H, 0.5f * px);
    auto put = [&](std::vector<float> &v, const char *s, float x, float y) {
        float p[3];
        for (int i = 0; i < 3; i++) p[i] = o[i] + rt[i] * x + up[i] * y;
        mr_emit_text(v, s, p, rt, up, toH, px);
    };
    auto putRight = [&](std::vector<float> &v, const char *s, float xRightEdge, float y) {
        put(v, s, xRightEdge - (float)((int)strlen(s) * 6 - 1) * px, y);
    };
    /* title line: the stage in gold, the clock on the right */
    float y = H - pad - lh + 2.0f * px;
    put(txtG, s_specBoardTitle, xRank, y);
    if (s_specBoardClock[0]) putRight(txtW, s_specBoardClock, W - pad, y);
    y -= lh;
    put(txtD, "HEALTH", xBar, y);
    putRight(txtD, "K", xK, y);
    putRight(txtD, "D", xD, y);
    putRight(txtD, "PTS", xP, y);
    if (s_specBoardRows == 0) put(txtD, "WAITING FOR PLAYERS", xRank, y - lh);
    for (int i = 0; i < s_specBoardRows; i++) {
        const MrSpecBoardRow &r = s_specBoard[i];
        y -= lh;
        const bool followed = r.style == VR_MR_TAG_FOLLOWED, pointed = r.style == VR_MR_TAG_POINTED;
        if (followed || pointed)
            mr_emit_rect(followed ? barHi : bar, o, rt, up, px, y - 2.0f * px, W - px, y + 9.0f * px);
        /* the team's mark at the row's left */
        if (r.team == 0 || r.team == 1)
            mr_emit_rect(r.team == 0 ? red : blue, o, rt, up, px * 1.2f, y - 1.0f * px, px * 2.0f, y + 8.0f * px);
        std::vector<float> &nameV = followed ? txtG : r.style == VR_MR_TAG_OFF_FLOOR ? txtD : txtW;
        char buf[24];
        snprintf(buf, sizeof(buf), "%d", i + 1);
        put(txtD, buf, xRank + px, y);
        snprintf(buf, sizeof(buf), "%.*s", nameCols, r.name);
        put(nameV, buf, xName, y);
        /* health over armour, a bar each: the upper the health (red when low), the lower armour */
        if (r.health >= 0.0f) {
            mr_emit_rect(track, o, rt, up, xBar, y, xBar + barW, y + 7.0f * px);
            if (r.health > 0.0f)
                mr_emit_rect(r.health <= 0.25f ? hpLow : hp, o, rt, up, xBar, y + 3.5f * px, xBar + barW * r.health, y + 7.0f * px);
            if (r.armour > 0.0f)
                mr_emit_rect(ar, o, rt, up, xBar, y, xBar + barW * r.armour, y + 2.5f * px);
        }
        snprintf(buf, sizeof(buf), "%d", r.kills);
        putRight(txtD, buf, xK, y);
        snprintf(buf, sizeof(buf), "%d", r.losses);
        putRight(txtD, buf, xD, y);
        snprintf(buf, sizeof(buf), "%d", r.points);
        putRight(followed ? txtG : txtW, buf, xP, y);
    }
    if (foot > 0.0f) {
        /* the stick its short click is read from (input.c: hand 1's, which goes with its stick
         * under SwapJoysticks): the right one unless exactly one of the swaps is on */
        char line[48];
        snprintf(line, sizeof(line), "%s   %s-STICK CLICK: NEXT", s_specBoardFloor,
                 (VrSwapJoysticks != 0) == (VrLeftHandedMode != 0) ? "R" : "L");
        put(txtD, line, xRank, H - pad - lh * (3.0f + rows) + 2.0f * px);
    }
    if (s_specBoardTipCount > 0) {
        /* the last line above them (the floor's, or the last row), a rule, then the lines:
         * the view's name in white, its controls in the board's grey */
        const float yLast = H - pad - lh * (2.0f + rows + foot) + 2.0f * px;
        mr_emit_rect(edge, o, rt, up, pad, yLast - lh * 0.55f, W - pad, yLast - lh * 0.55f + 0.5f * px);
        for (int i = 0; i < s_specBoardTipCount; i++)
            put(i == 0 ? txtW : txtD, s_specBoardTips[i], xRank, yLast - lh * (1.5f + (float)i));
    }
    auto draw = [&](const std::vector<float> &v, float rr, float g, float b, float a) {
        if (!v.empty()) mr_draw_tris(vp0, vp1, v.data(), (int)(v.size() / 3), rr * a, g * a, b * a, a);
    };
    draw(panel, 0.035f, 0.043f, 0.059f, 0.80f);
    draw(edge, 0.96f, 0.80f, 0.29f, s_specBoardHand >= 0 ? 0.95f : 0.45f);   /* held: its edge lit */
    draw(bar, 1.0f, 1.0f, 1.0f, 0.14f);
    draw(barHi, 0.96f, 0.80f, 0.29f, 0.24f);
    draw(red, 0.87f, 0.27f, 0.24f, 1.0f);
    draw(blue, 0.27f, 0.52f, 0.91f, 1.0f);
    draw(track, 1.0f, 1.0f, 1.0f, 0.12f);
    draw(hp, 0.38f, 0.82f, 0.40f, 1.0f);
    draw(hpLow, 0.92f, 0.30f, 0.22f, 1.0f);
    draw(ar, 0.36f, 0.62f, 1.0f, 1.0f);
    draw(txtD, 0.67f, 0.67f, 0.69f, 1.0f);
    draw(txtW, 0.94f, 0.94f, 0.92f, 1.0f);
    draw(txtG, 0.98f, 0.82f, 0.25f, 1.0f);
}

static void mr_draw_spectator_tags(const float vp0[16], const float vp1[16]) {
    if (s_specTagCount <= 0 || !s_headValid) return;
    static std::vector<float> panel, panelHi, edgeGold, edgeWhite, edgeRed, edgeBlue, txtWhite, txtGold, txtDim, txtStats,
                              track, hp, hpLow, ar;
    for (auto *b : { &panel, &panelHi, &edgeGold, &edgeWhite, &edgeRed, &edgeBlue, &txtWhite, &txtGold, &txtDim, &txtStats,
                     &track, &hp, &hpLow, &ar })
        b->clear();
    int order[8], n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < s_specTagCount; i++)
            if ((s_specTags[i].style == VR_MR_TAG_POINTED || s_specTags[i].style == VR_MR_TAG_FOLLOWED
                 || s_specTags[i].style == VR_MR_TAG_HELD) == (pass == 0)) order[n++] = i;
    /* the head's own frame for the stacking: angles across and up */
    float placedA[8][2], placedB[8][2];
    int placed = 0;
    for (int oi = 0; oi < n; oi++) {
        const MrSpecTag &t = s_specTags[order[oi]];
        float c[3] = { t.at[0], t.at[1], t.at[2] }, rt[3], up[3], toH[3], tl;
        if (!mr_face_head(c, rt, up, toH, &tl)) continue;
        const bool big = t.style == VR_MR_TAG_POINTED || t.style == VR_MR_TAG_FOLLOWED || t.style == VR_MR_TAG_HELD;
        const float px = 0.0017f * (tl > 0.6f ? tl / 0.6f : 1.0f) * (big ? 1.15f : 1.0f);
        const float spx = px * 0.8f;
        const int nn = (int)strlen(t.name), ns = big ? (int)strlen(t.stats) : 0;
        const float nameW = (float)(nn * 6 - 1) * px, statW = ns ? (float)(ns * 6 - 1) * spx : 0.0f;
        const float w = std::max(nameW, statW), pad = 2.0f * px;
        /* their health and armour along the foot, every tag (the browser's labels too) */
        const float vb = t.health >= 0.0f ? 4.0f * px : 0.0f;
        const float h = 7.0f * px + (ns ? 9.0f * spx : 0.0f) + 2.0f * pad + vb;
        /* stack: from the head, the panel's angles across (az) and up (el) */
        const float d[3] = { -toH[0], -toH[1], -toH[2] };
        const float az = std::atan2(d[0], -d[2]), el = std::asin(mr_clamp(d[1], -1.0f, 1.0f));
        const float hw = (w * 0.5f + pad) / tl, ht = h / tl, gap = 1.5f * px / tl;
        float a[2] = { az - hw, el }, b[2] = { az + hw, el + ht };
        for (int tries = 0; tries < 8; tries++) {
            bool moved = false;
            for (int k = 0; k < placed; k++) {
                if (a[0] < placedB[k][0] && b[0] > placedA[k][0] && a[1] < placedB[k][1] && b[1] > placedA[k][1]) {
                    const float lift = placedB[k][1] - a[1] + gap;
                    a[1] += lift; b[1] += lift;
                    moved = true;
                }
            }
            if (!moved) break;
        }
        if (placed < 8) { placedA[placed][0] = a[0]; placedA[placed][1] = a[1]; placedB[placed][0] = b[0]; placedB[placed][1] = b[1]; placed++; }
        const float liftM = (a[1] - el) * tl;
        for (int i = 0; i < 3; i++) c[i] += up[i] * liftM;
        /* the panel, its edge, the name, the stats */
        mr_emit_rect(big ? panelHi : panel, c, rt, up, -w * 0.5f - pad, 0.0f, w * 0.5f + pad, h);
        std::vector<float> *edge = t.style == VR_MR_TAG_FOLLOWED ? &edgeGold : (t.style == VR_MR_TAG_POINTED || t.style == VR_MR_TAG_HELD) ? &edgeWhite
                                 : t.team == 0 ? &edgeRed : t.team == 1 ? &edgeBlue : nullptr;
        if (edge) mr_emit_frame(*edge, c, rt, up, -w * 0.5f - pad, 0.0f, w * 0.5f + pad, h, big ? 0.6f * px : 0.45f * px);
        float o[3];
        const float nameY = h - pad - 7.0f * px;
        for (int i = 0; i < 3; i++) o[i] = c[i] + rt[i] * (-nameW * 0.5f) + up[i] * nameY;
        mr_emit_text(big ? txtGold
                     : t.style == VR_MR_TAG_OFF_FLOOR ? txtDim : txtWhite, t.name, o, rt, up, toH, px);
        if (ns) {
            for (int i = 0; i < 3; i++) o[i] = c[i] + rt[i] * (-statW * 0.5f) + up[i] * (pad + vb);
            mr_emit_text(txtStats, t.stats, o, rt, up, toH, spx);
        }
        if (vb > 0.0f) {
            const float x0 = -w * 0.5f, y0 = pad * 0.75f;
            mr_emit_rect(track, c, rt, up, x0, y0, x0 + w, y0 + 3.2f * px);
            if (t.health > 0.0f)
                mr_emit_rect(t.health <= 0.25f ? hpLow : hp, c, rt, up, x0, y0 + 1.4f * px, x0 + w * t.health, y0 + 3.2f * px);
            if (t.armour > 0.0f)
                mr_emit_rect(ar, c, rt, up, x0, y0, x0 + w * t.armour, y0 + 1.0f * px);
        }
        /* a stem down to the head when the panel went up */
        if (liftM > px) {
            float s0[3], s1[3];
            for (int i = 0; i < 3; i++) { s0[i] = t.at[i]; s1[i] = c[i]; }
            const float sw = 0.35f * px;
            float q0[3], q1[3], q2[3], q3[3];
            for (int i = 0; i < 3; i++) {
                q0[i] = s0[i] - rt[i] * sw; q1[i] = s0[i] + rt[i] * sw;
                q2[i] = s1[i] + rt[i] * sw; q3[i] = s1[i] - rt[i] * sw;
            }
            std::vector<float> &stem = big ? edgeGold : txtDim;
            const float *qs[6] = { q0, q1, q2, q0, q2, q3 };
            for (int j = 0; j < 6; j++) stem.insert(stem.end(), qs[j], qs[j] + 3);
        }
    }
    auto draw = [&](const std::vector<float> &v, float r, float g, float bl, float al) {
        if (!v.empty()) mr_draw_tris(vp0, vp1, v.data(), (int)(v.size() / 3), r, g, bl, al);
    };
    draw(panel, 0.04f * 0.66f, 0.05f * 0.66f, 0.06f * 0.66f, 0.66f);
    draw(panelHi, 0.16f * 0.84f, 0.12f * 0.84f, 0.03f * 0.84f, 0.84f);
    draw(track, 0.12f, 0.12f, 0.12f, 0.12f);
    draw(hp, 0.38f, 0.82f, 0.40f, 1.0f);
    draw(hpLow, 0.92f, 0.30f, 0.22f, 1.0f);
    draw(ar, 0.36f, 0.62f, 1.0f, 1.0f);
    draw(edgeRed, 0.90f * 0.8f, 0.28f * 0.8f, 0.24f * 0.8f, 0.8f);
    draw(edgeBlue, 0.30f * 0.8f, 0.55f * 0.8f, 0.95f * 0.8f, 0.8f);
    draw(edgeWhite, 0.95f, 0.95f, 0.95f, 1.0f);
    draw(edgeGold, 0.98f, 0.82f, 0.25f, 1.0f);
    draw(txtWhite, 0.94f, 0.94f, 0.92f, 1.0f);
    draw(txtDim, 0.55f * 0.85f, 0.57f * 0.85f, 0.60f * 0.85f, 0.85f);
    draw(txtGold, 0.98f, 0.82f, 0.25f, 1.0f);
    draw(txtStats, 0.86f, 0.88f, 0.90f, 1.0f);
}

extern "C" void vr_mr_end_eye_pass(const float vp0[16], const float vp1[16]) {
    if (!vr_mr_active()) return;

    const int m = vr_mr_mode();
    if (m != GEVR_MR_DIORAMA) return;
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

    if (m == GEVR_MR_DIORAMA && s_dioPlaced && s_grabbing) {
        /* Only show the golden tabletop rim while gripping to move/resize/rotate the Diorama */
        const float r = mr_clamp(mr_radius(), VR_MR_DIORAMA_RADIUS_MIN, VR_MR_DIORAMA_RADIUS_MAX);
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
        if (mr_roof_cut() == 1) {
            const float scale = mr_clamp(mr_scale(), VR_MR_DIORAMA_SCALE_MIN, VR_MR_DIORAMA_SCALE_MAX);
            const float sliceY = mr_clamp(mr_roof_height(), VR_MR_DIORAMA_ROOF_MIN, VR_MR_DIORAMA_ROOF_MAX) / scale;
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

        /* Return-to-map indicator: a figure held back over the Diorama, ringed at his middle
         * (between his body's feet and head; hanging from the pinch before it reports) */
        for (int h = 0; h < 2; h++) {
            if (s_copyEntity[h] < 0 || s_figStand[h] || !s_heldOverReturn[h]) continue;
            float mid[3] = { s_copyFeet[h][0], s_copyFeet[h][1] + MR_COPY_H(h) * 0.5f, s_copyFeet[h][2] };
            if (s_figBody[h]) for (int k = 0; k < 3; k++) mid[k] = 0.5f * (s_copyFeet[h][k] + s_figHead[h][k]);
            drawRingFace(mid, 0.044f, 0.055f, 0.25f, 0.95f, 0.72f, 0.72f);
        }

        /* The Diorama on a table: a glowing ring on the top under it while it moves; the
         * base ring only while the off hand comes near it, to slide it (owner, 2026-12-01:
         * a ring always round it was clutter) */
        {
            auto drawRingFlat = [&](float cx, float cy, float cz, float rIn, float rOut, float r, float g, float b, float a) {
                constexpr int SEG = 48;
                float v[SEG * 6 * 3];
                float *d = v;
                for (int k = 0; k < SEG; k++) {
                    const float a0 = (2.0f * MR_PI * k) / SEG;
                    const float a1 = (2.0f * MR_PI * (k + 1)) / SEG;
                    const float c0 = std::cos(a0), s0 = std::sin(a0);
                    const float c1 = std::cos(a1), s1 = std::sin(a1);
                    const float p0[3] = { cx + c0 * rIn,  cy, cz + s0 * rIn };
                    const float p1[3] = { cx + c0 * rOut, cy, cz + s0 * rOut };
                    const float p2[3] = { cx + c1 * rOut, cy, cz + s1 * rOut };
                    const float p3[3] = { cx + c1 * rIn,  cy, cz + s1 * rIn };
                    mr_emit_quad(d, p0, p1, p2, p3);
                }
                mr_draw_tris(vp0, vp1, v, SEG * 6, r * a, g * a, b * a, a);
            };
            const float rr = mr_base_ring_radius();
            if ((s_grabbing || s_dioSliding) && s_dioSnapValid) {
                const float y = s_dioSnapY + 0.003f;
                drawRingFlat(s_dioPos[0], y, s_dioPos[2], rr - 0.035f, rr + 0.035f, 0.35f, 0.88f, 0.95f, 0.22f);
                drawRingFlat(s_dioPos[0], y, s_dioPos[2], rr - 0.008f, rr + 0.008f, 0.55f, 0.95f, 1.00f, 0.85f);
            } else if (s_dioOnTable && s_dioPlaced && !s_grabbing) {
                const float near = mr_base_ring_nearness();
                if (s_dioSliding || near > 0.0f) {
                    drawRingFlat(s_dioPos[0], s_dioPos[1] + 0.002f, s_dioPos[2], rr - 0.006f, rr + 0.006f,
                                 0.55f, 0.95f, 1.00f, s_dioSliding ? 0.60f : 0.45f * near);
                }
            }
        }

        /* The Diorama's aim line: faint, from Bond's gun to where the shot lands; no dot
         * at the end, the crosshair is there (owner, 2026-12-01) */
        if (m == GEVR_MR_DIORAMA && s_aimLineOn) {
            drawBeam(s_aimLine[0], s_aimLine[1], 0.0013f, 1.0f, 0.30f, 0.22f, 0.20f);
        }

        /* Pluck hover highlight ring & subtle pointer beam (James Bond's real 3D hand
         * is rendered in gevrMrRenderOffHand via Fast3D in gunfire.c — no custom box hand).
         * Gunfire muzzle flashes use GoldenEye's real 3D barrel flash (gevr_heldgun.c)
         * rather than fake GL circles or laser lines! */
        /* A spectator's laser pointing at no figure: from the pointing hand to its board,
         * or to the arena's floor with a dot (owner, 2026-12-02; gevr_spectator.c). A figure
         * pointed at has the pluck's ring and ray below, a spectator's as anyone's. */
        for (int h = 0; h < 2; h++) {
            const int pm = s_specPtrMode[h];
            if (pm == 1 || pm == 4) {
                drawBeam(s_specPtrA[h], s_specPtrB[h], 0.0014f, 0.75f, 0.92f, 1.00f, 0.50f);
                if (pm == 4) drawRingFace(s_specPtrB[h], 0.0f, 0.007f, 0.80f, 0.94f, 1.00f, 0.90f);
            }
        }
        mr_draw_spectator_tags(vp0, vp1);
        mr_draw_spectator_board(vp0, vp1);

        for (int h = 0; h < 2; h++) {
            if (s_hoverKind[h] == 0) continue;
            drawRingFace(s_hoverPos[h], 0.042f, 0.056f, 0.95f, 0.78f, 0.22f, 0.88f);
            if (s_hoverDrawRay[h]) {
                drawBeam(s_hoverRayA[h], s_hoverPos[h], 0.0018f, 0.98f, 0.82f, 0.25f, 0.48f);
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

extern "C" void vr_mr_end_eye_pass(const float vp0[16], const float vp1[16]) {
    (void)vp0; (void)vp1;
}
extern "C" void vr_mr_gl_shutdown(void) { }

#endif
